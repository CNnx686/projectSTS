#include "RestScene.h"
#include "Audio/GameAudio.h"

#include "MapScene.h"
#include "ExpeditionUI.h"

#include <algorithm>
#include <utility>

using namespace cocos2d;

namespace {
void fire(Node& scene, Vec2 at) {
    using namespace ExpeditionUI;
    auto d = pen(scene, at);
    for (int i = 1; i <= 30; ++i)
        d->drawSolidCircle({0, 47}, i * 4.7f, 0, 48, Color4F(1, .38f, .04f, .018f));
    for (float sign : {-1.f, 1.f}) {
        const Vec2 end(63, -sign * 13);
        d->drawSegment(-end, end, 10, {.16f, .08f, .05f, 1});
        d->drawSegment(-end + Vec2(0, 4), end + Vec2(0, 4), 2, brass);
        d->drawSolidCircle(end, 8, 0, 12, {.57f, .31f, .13f, 1});
        d->drawCircle(end, 5, 0, 12, false, {.24f, .09f, .04f, 1});
    }
    auto flame = pen(scene, at);
    // Taper the flame along a curved spine, with a brighter core.
    auto tongue = [flame](float x, float width, float height, float bend, Color4F color) {
        Vec2 prevL, prevR;
        for (int j = 0; j <= 18; ++j) {
            const float t = j / 18.f;
            const float half = width * std::sqrt(1.f - t) * (1.f - .34f * t);
            const Vec2 mid(x + bend * (t - .55f * std::sin(5.f * t)), 9 + height * t);
            const auto l = mid - Vec2(half, 0), r = mid + Vec2(half, 0);
            if (j) {
                flame->drawTriangle(prevL, prevR, l, color);
                flame->drawTriangle(prevR, r, l, color);
            }
            prevL = l;
            prevR = r;
        }
    };
    tongue(-22, 23, 64, -17, {.95f, .27f, .03f, 1});
    tongue(21, 22, 80, 16, {.99f, .37f, .02f, 1});
    tongue(0, 31, 112, -10, {1, .51f, .04f, 1});
    tongue(-8, 22, 73, 11, Color4F(gold));
    tongue(4, 15, 51, -7, Color4F(paper));
    star(*flame, {-21, 111}, 5, Color4F(gold));
    star(*flame, {20, 134}, 7, Color4F(gold));
    flame->runAction(RepeatForever::create(
        Sequence::create(ScaleTo::create(.53f, .97f, .91f), ScaleTo::create(.46f, 1.f, 1.f), nullptr)));
}
} // namespace

RestScene* RestScene::createScene(std::shared_ptr<AdventureSession> session) {
    auto scene = new RestScene();
    if (!scene->init(std::move(session))) {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

bool RestScene::init(std::shared_ptr<AdventureSession> session) {
    if (!session || session->run.phase() != sts::Phase::Rest || !Scene::init()) {
        return false;
    }
    session_ = std::move(session);
    setOnEnterCallback([] { GameAudio::environment("camp"); });
    using namespace ExpeditionUI;
    backdrop(*this, 97);
    const auto center = MenuUI::center();
    const auto left = center + Vec2(-312, 0);
    const auto right = center + Vec2(262, 0);
    const auto& run = session_->run;
    const auto character = run.character();
    const int maxHp = character ? character->maxHp : run.hp();
    const int gain = std::min(maxHp - run.hp(), static_cast<int>(3LL * maxHp / 10));
    const auto actionId = run.nodeActionId();
    const auto& deck = run.deck();
    const bool canRemove = deck.size() > 5;
    halo(*this, left + Vec2(0, 47), 218);
    if (character)
        portrait(*this, character->id, left + Vec2(-40, 16), 545);
    fire(*this, left + Vec2(112, -184));
    bevel(*pen(*this, left + Vec2(0, -257)), {320, 59}, shade, brass);
    text(*this, u8"生命   " + std::to_string(run.hp()) + " / " + std::to_string(maxHp), 24,
         left + Vec2(0, -257), teal);

    bevel(*pen(*this, right), {626, 614}, shade, brass, 24);
    auto options = Node::create();
    auto picker = Node::create();
    addChild(options);
    addChild(picker);
    picker->setVisible(false);
    text(*options, u8"篝火休整", 48, right + Vec2(0, 229), paper, true);
    rule(*options, right + Vec2(0, 177), 198);
    text(*options, u8"离开营地前，可以做一件事", 21, right + Vec2(0, 131), quiet);
    auto heal = button(*options, u8"休息回血", right + Vec2(0, 57), {422, 62}, Style::Gold, 26);
    text(*options, gain ? u8"恢复 30% 最大生命，本次 +" + std::to_string(gain) : u8"生命已满，休息后直接离开",
         20, right + Vec2(0, -5), gold);
    heal->addClickEventListener([this, actionId, gain](Ref*) {
        apply(
            [this, actionId] {
                auto result = session_->run.restHeal(actionId);
                if (result.code == sts::Error::Ok)
                    GameAudio::cue("rest");
                return result;
            },
            u8"已休息，恢复 " + std::to_string(gain) + u8" 点生命。");
    });
    auto remove = button(*options, u8"移除一张牌", right + Vec2(0, -91), {422, 62}, Style::Slate, 26);
    enabled(remove, canRemove);
    text(*options, u8"牌组共 " + std::to_string(deck.size()) + u8" 张，至少保留 5 张", 20,
         right + Vec2(0, -154), quiet);

    feedback_ = text(*this, "", 20, right + Vec2(0, -258), gold);
    constrain(feedback_, 553, 60);
    text(*picker, u8"选择要移除的牌", 33, right + Vec2(0, 246), paper, true);
    auto list = ui::ScrollView::create();
    list->setDirection(ui::ScrollView::Direction::VERTICAL);
    list->setContentSize({526, 348});
    list->setPosition(right + Vec2(-263, -149));
    list->setBounceEnabled(false);
    const float height = std::max(348.f, 58.f * static_cast<float>(deck.size()));
    list->setInnerContainerSize({526, height});
    picker->addChild(list);
    auto cancel = button(*picker, u8"取消", right + Vec2(-130, -197), {222, 50});
    auto confirm = button(*picker, u8"确认删牌", right + Vec2(130, -197), {222, 50}, Style::Gold);
    enabled(confirm, false);
    remove->addClickEventListener([this, options, picker](Ref*) {
        options->setVisible(false);
        picker->setVisible(true);
        feedback_->setString(u8"确认后将永久移除这张牌。");
    });
    cancel->addClickEventListener([this, options, picker, confirm](Ref*) {
        picker->setVisible(false);
        options->setVisible(true);
        if (selectedMark_)
            selectedMark_->setVisible(false);
        selected_.reset();
        selectedName_.clear();
        enabled(confirm, false);
        feedback_->setString("");
    });
    for (std::size_t index = 0; index < deck.size(); ++index) {
        const auto card = session_->data->card(deck[index]);
        const auto name = card ? card->name : deck[index];
        auto item = button(*list, "", {257, height - 29.f - 58.f * index}, {494, 50});
        text(*item, std::to_string(index + 1), 19, {54, 25}, quiet);
        constrain(text(*item, name, 21, {230, 25}), 287, 42);
        if (card)
            text(*item, std::to_string(card->cost) + u8" 费", 19, {421, 25}, teal);
        auto mark = pen(*item, {247, 25}, -1);
        bevel(*mark, {494, 50}, {.85f, .55f, .1f, .22f}, Color4F(gold));
        mark->setVisible(false);
        item->addClickEventListener([this, confirm, index, name, mark](Ref*) {
            if (selectedMark_)
                selectedMark_->setVisible(false);
            selectedMark_ = mark;
            mark->setVisible(true);
            selected_ = index;
            selectedName_ = name;
            enabled(confirm, true);
            feedback_->setString(u8"已选第 " + std::to_string(index + 1) + u8" 张「" + name + u8"」");
        });
    }
    list->jumpToTop();
    confirm->addClickEventListener([this, actionId](Ref*) {
        if (selected_)
            apply([this, actionId] { return session_->run.removeCardAt(actionId, *selected_); },
                  u8"已移除「" + selectedName_ + u8"」。");
    });

    return true;
}

void RestScene::apply(const std::function<sts::Result()>& action, const std::string& message) {
    if (opening_ || !isRunning() || Director::getInstance()->getRunningScene() != this) {
        return;
    }
    if (!committed_) {
        const auto result = action();
        if (result.code != sts::Error::Ok) {
            feedback_->setString(result.message);
            return;
        }
        committed_ = true;
        mapMessage_ = message;
        session_->saveCheckpoint();
    }
    openMap();
}

void RestScene::openMap() {
    opening_ = true;
    if (auto map = MenuUI::prepareScene([this] { return MapScene::createScene(session_, mapMessage_); })) {
        Director::getInstance()->replaceScene(map);
        return;
    }
    opening_ = false;
    feedback_->setString(u8"已完成篝火操作，无法打开地图。可再次点击重试。");
}
