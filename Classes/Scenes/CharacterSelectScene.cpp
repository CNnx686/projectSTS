#include "CharacterSelectScene.h"
#include "Audio/GameAudio.h"

#include "MapScene.h"
#include "MenuUI.h"
#include "Views/BattleUI.h"

#include <algorithm>
#include <random>
#include <sstream>
#include <vector>

using namespace cocos2d;

namespace {

Label* panelLabel(Node& panel, const std::string& text, float size, Vec2 position, Size bounds) {
    auto label = MenuUI::addLabel(panel, text, size, position);
    label->setDimensions(bounds.width, bounds.height);
    label->setOverflow(Label::Overflow::SHRINK);
    label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    return label;
}

std::string characterStrategy(const sts::Character& character) {
    if (character.chainChance > 0.0 && character.maxChain > 0) {
        std::ostringstream percent;
        percent << character.chainChance * 100.0;
        const auto value = character.chainChance < 1.0 && percent.str() == "100" ? "<100" : percent.str();
        return u8"技能自动判定连锁\n" + value + u8"% 概率再结算，最多追加 " +
               std::to_string(character.maxChain) + u8" 次";
    }
    return character.id == "lainly" ? u8"技能无连锁，按单次效果安排出牌"
                                    : u8"先用技能铺垫，\n把首次攻击留给高伤害牌";
}

void addExample(Node& panel, const sts::Character& character, const sts::GameData& data,
                const Color4F& accent) {
    const bool warrior = character.id == "hayek";
    const std::vector<sts::CardId> order =
        warrior ? std::vector<sts::CardId>{"battle_spirit", "break_guard", "heavy_slash"}
                : std::vector<sts::CardId>{"light_strike", "spark"};
    std::vector<sts::Card> examples;
    long long energy = character.energy;
    for (const auto& id : order) {
        if (std::find(character.deck.begin(), character.deck.end(), id) == character.deck.end()) {
            continue;
        }
        if (const auto card = data.card(id)) {
            examples.push_back(*card);
            energy -= card->cost;
        }
    }
    const bool sequence = examples.size() == order.size() && energy >= 0;
    if (!sequence) {
        // A partial or unaffordable combo is only a sample, never a hand prediction.
        examples.clear();
        for (const auto& id : character.deck) {
            if (std::any_of(examples.begin(), examples.end(),
                            [&id](const sts::Card& card) { return card.id == id; })) {
                continue;
            }
            if (const auto card = data.card(id)) {
                examples.push_back(*card);
                if (examples.size() == 3)
                    break;
            }
        }
    }

    const auto caption =
        !sequence ? u8"起始牌组示例 · 按实际手牌出牌"
                  : (warrior ? u8"首回合若抽到这三张，依次打出" : u8"首回合若抽到这两张，依次打出");
    BattleUI::label(panel, examples.empty() ? u8"暂无可用的起始牌资料" : caption, 19.f, {420.f, 150.f},
                    {326.f, 32.f}, Color4B(accent));
    const float step = 110.f;
    for (std::size_t index = 0; index < examples.size(); ++index) {
        const float x =
            420.f + (static_cast<float>(index) - (static_cast<float>(examples.size()) - 1.f) / 2.f) * step;
        const auto& card = examples[index];
        BattleUI::plate(panel, {x, 82.f}, {84.f, 80.f});
        BattleUI::label(panel, card.name, 21.f, {x, 99.f}, {80.f, 30.f});
        BattleUI::label(panel, std::to_string(card.cost) + u8" 费", 18.f, {x, 64.f}, {78.f, 26.f},
                        Color4B(accent));
        if (sequence && index > 0)
            MenuUI::addLabel(panel, u8"→", 22.f, {x - step / 2.f, 82.f})->setTextColor(Color4B(accent));
    }
}

} // namespace

bool CharacterSelectScene::init() {
    if (!Scene::init()) {
        return false;
    }

    try {
        data_ = sts::makeBattleGameData();
        if (!data_)
            throw std::runtime_error("Missing character catalog");
    } catch (const std::exception& error) {
        MenuUI::showContentError(*this, u8"无法加载游戏内容", error.what());
        return true;
    }
    BattleUI::background(*this, "ambience");
    BattleUI::label(*this, u8"选择角色", 40.f, {640.f, 671.f}, {320.f, 58.f}, BattleUI::gold);
    const auto roster = data_->characters();
    for (std::size_t index = 0; index < roster.size(); ++index) {
        const auto& character = roster[index];
        const auto accent = character.id == "hayek" ? BattleUI::gold : BattleUI::mint;
        const float x =
            640.f + (static_cast<float>(index) - (static_cast<float>(roster.size()) - 1.f) / 2.f) * 632.f;
        auto button = ui::Button::create();
        button->ignoreContentAdaptWithSize(false);
        button->setContentSize({600.f, 490.f});
        button->setPosition({x, 379.f});
        button->addClickEventListener([this, index](Ref*) { select(index); });
        addChild(button);
        auto plate = BattleUI::plate(*button, {300.f, 245.f}, {600.f, 490.f}, {0.035f, 0.08f, 0.095f, 0.79f});
        plate->drawSolidRect({244.f, 16.f}, {584.f, 474.f}, {0.04f, 0.10f, 0.12f, 0.84f});
        plate->drawLine({267.f, 180.f}, {562.f, 180.f}, Color4F(accent));
        auto hero = ArtManifest::create(ArtManifest::Category::Character, character.id, {234.f, 388.f});
        hero.node->setPosition({122.f, 240.f});
        button->addChild(hero.node);

        BattleUI::label(*button, character.name, 32.f, {420.f, 430.f}, {316.f, 46.f}, accent);
        const bool chain = character.chainChance > 0.0 && character.maxChain > 0;
        BattleUI::label(
            *button, character.id == "hayek" ? u8"铺垫后重击" : (chain ? u8"低费技能与连锁" : u8"低费技能"),
            21.f, {420.f, 384.f}, {312.f, 34.f}, accent);
        BattleUI::label(*button,
                        u8"生命 " + std::to_string(character.maxHp) + u8"　起始牌组 " +
                            std::to_string(character.deck.size()) + u8" 张",
                        20.f, {420.f, 335.f}, {312.f, 32.f});
        std::string relics = character.relics.empty() ? u8"初始遗物 · 无" : u8"初始遗物";
        for (const auto& id : character.relics)
            relics += u8" · " + data_->relicName(id).value_or(id);
        BattleUI::label(*button, relics, 19.f, {420.f, 294.f}, {312.f, 38.f});
        BattleUI::label(*button, characterStrategy(character), 19.f, {420.f, 233.f}, {322.f, 64.f},
                        BattleUI::ink, true);
        addExample(*button, character, *data_, Color4F(accent));

        auto frame = DrawNode::create();
        frame->drawRect({2.f, 2.f}, {598.f, 488.f}, Color4F(accent));
        frame->drawRect({5.f, 5.f}, {595.f, 485.f}, Color4F(accent));
        frame->drawSolidRect({14.f, 435.f}, {120.f, 477.f}, Color4F(accent));
        frame->setVisible(false);
        button->addChild(frame);
        auto badge = MenuUI::addLabel(*button, u8"可选择", 19.f, {67.f, 456.f});
        choices_.push_back({character.id, character.name, frame, badge});
    }

    BattleUI::plate(*this, {553.f, 70.f}, {674.f, 60.f});
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
    constexpr auto hint = u8"轻点角色，确认开局。战斗中长按手牌可查看详情。";
#else
    constexpr auto hint = u8"点击角色或按左右键选择，按回车确认。";
#endif
    feedback_ =
        panelLabel(*this, roster.empty() ? u8"暂无可选角色。" : hint, 19.f, {553.f, 70.f}, {660.f, 55.f});
    start_ = MenuUI::addButton(*this, u8"确认开局", {1080.f, 70.f});
    start_->setContentSize({352.f, 60.f});
    start_->setEnabled(false);
    start_->addClickEventListener([this](Ref*) { startRun(); });

    auto back = MenuUI::addButton(*this, u8"返回主菜单", {110.f, 70.f});
    back->setContentSize({172.f, 60.f});
    back->addClickEventListener([this](Ref*) {
        if (!starting_ && Director::getInstance()->getRunningScene() == this) {
            starting_ = true;
            GameAudio::cue("ui_back");
            Director::getInstance()->popScene();
        }
    });

    auto keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode key, Event*) {
        using Key = EventKeyboard::KeyCode;
        if (choices_.empty() || starting_) {
            return;
        }
        if (key == Key::KEY_LEFT_ARROW || key == Key::KEY_RIGHT_ARROW) {
            const auto current = std::find_if(choices_.begin(), choices_.end(), [this](const Choice& choice) {
                return choice.id == selected_;
            });
            const auto index = static_cast<std::size_t>(current - choices_.begin());
            const auto count = choices_.size();
            select(index == count ? (key == Key::KEY_LEFT_ARROW ? count - 1 : 0)
                                  : (index + (key == Key::KEY_LEFT_ARROW ? count - 1 : 1)) % count);
        } else if (key == Key::KEY_ENTER) {
            startRun();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
    return true;
}

void CharacterSelectScene::select(std::size_t index) {
    if (starting_ || index >= choices_.size()) {
        return;
    }

    if (isRunning())
        GameAudio::playMenuEffect();
    const auto& selected = choices_[index];
    selected_ = selected.id;
    for (auto& choice : choices_) {
        const auto checked = choice.id == selected_;
        choice.frame->setVisible(checked);
        choice.badge->setTextColor(checked ? Color4B(15, 35, 40, 255) : BattleUI::ink);
        choice.badge->setString(checked ? u8"已选中" : u8"可选择");
    }
    start_->setTitleText(u8"确认开局 · " + selected.name);
    start_->setEnabled(true);
    feedback_->setString(u8"已选 " + selected.name + u8"，确认后进入地图。");
}

void CharacterSelectScene::startRun() {
    if (starting_ || selected_.empty() || !isRunning() ||
        Director::getInstance()->getRunningScene() != this) {
        return;
    }

    starting_ = true;
    start_->setEnabled(false);
    const auto fail = [this](const std::string& message) {
        starting_ = false;
        start_->setEnabled(true);
        feedback_->setString(message);
    };

    MapScene* map = nullptr;
    try {
        // Use the exact catalog shown above, with no pending save or previous slot owner.
        auto candidate = std::make_shared<AdventureSession>(data_);
        const auto started =
            candidate->run.startRun(selected_, static_cast<std::uint32_t>(std::random_device{}()));
        if (started.code != sts::Error::Ok) {
            fail(started.message.empty() ? u8"开局失败，请重试。" : started.message);
            return;
        }
        map = MapScene::createScene(candidate);
        if (!map) {
            fail(u8"无法打开地图，原存档未更改。请重试。");
            return;
        }

        // Clear only once the destination exists, before the first possible defeat.
        if (AdventureSession::saveSlot().clearSlot() != sts::SaveStatus::Ok) {
            fail(u8"无法清理上一局存档，请检查文件占用或权限后重试。");
            return;
        }
    } catch (...) {
        fail(u8"开局失败，请检查游戏资源后重试。");
        return;
    }
    Director::getInstance()->replaceScene(map);
}
