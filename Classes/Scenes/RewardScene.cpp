#include "RewardScene.h"
#include "Audio/GameAudio.h"

#include "MapScene.h"
#include "ExpeditionUI.h"

#include <utility>

using namespace cocos2d;

namespace {
const char* emblem(const sts::Card& card) {
    if (card.id == "battle_spirit")
        return "strength";
    if (card.id == "insight")
        return "draw_pile";
    if (card.id == "weaken")
        return "weak";
    if (card.id == "corrode")
        return "corrosion";
    if (card.id == "poison_blade")
        return "poison";
    if (card.id == "armor_break" || card.id == "break_guard")
        return "vulnerable";
    if (card.id == "spark")
        return "energy";
    if (card.type == sts::Type::Attack)
        return "attack";
    return card.type == sts::Type::Power ? "buff" : "defend";
}

ui::Layout* rewardCard(const sts::Card& card, bool available) {
    using namespace ExpeditionUI;
    auto view = ui::Layout::create();
    view->setContentSize({256, 384});
    view->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    view->setTouchEnabled(available);
    auto face = Node::create();
    view->addChild(face);
    const bool attack = card.type == sts::Type::Attack;
    const bool power = card.type == sts::Type::Power;
    const auto accent = attack ? Color4B(255, 171, 137, 255) : power ? gold : teal;
    bevel(*pen(*face, {128, 192}), {242, 366}, shade, brass, 16);
    auto frame = ArtManifest::create(ArtManifest::Category::CardFrame,
                                     attack  ? "card_frame_attack"
                                     : power ? "card_frame_power"
                                             : "card_frame_skill",
                                     {256, 384});
    frame.node->setPosition({128, 192});
    face->addChild(frame.node);
    if (!available) {
        text(*face, u8"卡牌资料不可用", 21, {128, 192}, quiet);
        return view;
    }

    icon(*face, "energy", {38, 343}, 58);
    text(*face, std::to_string(card.cost), 25, {38, 343});
    constrain(text(*face, card.name, 27, {143, 339}, paper, true), 151, 40);
    halo(*face, {128, 242}, 57);
    icon(*face, emblem(card), {128, 242}, 96);
    text(*face, attack ? u8"打击" : power ? u8"能力 · 消耗" : u8"技能", 19, {128, 163}, accent);
    rule(*face, {128, 139}, 84);
    constrain(text(*face, card.text, 21, {128, 83}), 202, 90);

    // Only lift the artwork. The hit rectangle stays fixed while hovering.
    auto focus = pen(*face, {128, 192});
    bevel(*focus, {252, 378}, {1, .75f, .35f, .06f}, Color4F(gold), 14);
    focus->setVisible(false);
    hover(view, focus, [face](bool active) {
        face->stopAllActions();
        face->runAction(EaseSineOut::create(MoveTo::create(.1f, {0, active ? 12.f : 0.f})));
    });
    return view;
}
} // namespace

RewardScene* RewardScene::createScene(std::shared_ptr<AdventureSession> session) {
    auto scene = new RewardScene();
    if (!scene->init(std::move(session))) {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

bool RewardScene::init(std::shared_ptr<AdventureSession> session) {
    if (!session || !Scene::init()) {
        return false;
    }

    session_ = std::move(session);
    setOnEnterCallback([] { GameAudio::environment("map"); });
    using namespace ExpeditionUI;
    backdrop(*this, 124);
    const auto center = MenuUI::center();
    text(*this, u8"战斗奖励", 51, center + Vec2(0, 297), paper, true);
    rule(*this, center + Vec2(0, 254), 216);
    feedback_ = text(*this, "", 20, center + Vec2(0, -208), gold);
    constrain(feedback_, 1040, 40);
    retryMap_ = button(*this, u8"重试返回地图", center + Vec2(0, -319), {292, 50}, Style::Gold);
    retryMap_->setVisible(false);
    retryMap_->addClickEventListener([this](Ref*) { openMap(); });

    const auto offer = session_->run.currentOffer();
    if (!offer) {
        feedback_->setString(u8"无法加载当前奖励。");
        auto retry = button(*this, u8"重新读取奖励", center, {272, 56});
        retry->addClickEventListener([this](Ref*) {
            if (auto scene = RewardScene::createScene(session_)) {
                Director::getInstance()->replaceScene(scene);
            }
        });
        return true;
    }

    const float count = static_cast<float>(offer->cards.size());
    text(*this, count == 0 ? u8"暂无可选奖励" : u8"选择一张牌加入牌组", 22, center + Vec2(0, 219), teal);
    for (std::size_t index = 0; index < offer->cards.size(); ++index) {
        const auto& id = offer->cards[index];
        const auto card = session_->data->card(id);
        auto view = rewardCard(card.value_or(sts::Card{}), card.has_value());
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 313.f;
        view->setPosition(center + Vec2(x, -2));
        if (card) {
            view->addClickEventListener([this, offerId = offer->id, id](Ref*) { resolve(offerId, id); });
        }
        addChild(view);
    }

    auto skip = button(*this, u8"跳过", center + Vec2(0, -258), {256, 54});
    skip->addClickEventListener([this, offerId = offer->id](Ref*) { resolve(offerId, std::nullopt); });
    return true;
}

void RewardScene::resolve(sts::OfferId id, const std::optional<sts::CardId>& card) {
    if (resolving_ || Director::getInstance()->getRunningScene() != this) {
        return;
    }

    const auto current = session_->run.currentOffer();
    if (!current || current->id != id) {
        feedback_->setString(u8"奖励已经更新，请重新进入。");
        return;
    }

    const auto before = session_->run.deck().size();
    const auto chosen = card ? session_->data->card(*card) : std::nullopt;
    resolving_ = true;
    const auto result = card ? session_->run.chooseReward(id, *card) : session_->run.skipReward(id);
    if (result.code != sts::Error::Ok) {
        resolving_ = false;
        feedback_->setString(result.message);
        return;
    }

    GameAudio::cue(card ? "draw" : "ui_back");
    session_->saveCheckpoint();
    const auto after = std::to_string(session_->run.deck().size());
    mapMessage_ = card ? u8"已获得「" + (chosen ? chosen->name : *card) + u8"」，牌组 " +
                             std::to_string(before) + u8" → " + after + u8" 张。"
                       : u8"已跳过奖励，牌组保持 " + after + u8" 张。";
    openMap();
}

void RewardScene::openMap() {
    if (openingMap_ || mapMessage_.empty() || Director::getInstance()->getRunningScene() != this) {
        return;
    }
    // replaceScene queues the destination. Keep this lock through the rest of the frame.
    openingMap_ = true;
    retryMap_->setVisible(false);
    if (auto map = MenuUI::prepareScene([this] { return MapScene::createScene(session_, mapMessage_); })) {
        Director::getInstance()->replaceScene(map);
        return;
    }
    openingMap_ = false;
    feedback_->setString(mapMessage_ + u8" 暂时无法打开地图，请重试。");
    retryMap_->setVisible(true);
}
