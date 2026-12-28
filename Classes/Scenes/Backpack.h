#pragma once

#include "RelicView.h"
#include "adapters/BattleGameData.h"
#include "adventure/Potions.h"
#include <functional>

// The inventory is a view. Only RunState or the host may commit an action.
namespace Backpack {
using namespace cocos2d;
using namespace ExpeditionUI;
using std::to_string;

inline RelicView::Item relicInfo(const sts::GameData& data, const std::string& id) {
    const auto key = data.canonicalRelicId(id).value_or(id);
    const auto source = data.battleContent();
    const auto catalog = source ? source->battleCatalog() : nullptr;
    const auto definition = catalog ? catalog->findRelic(key) : nullptr;
    return {key, data.relicName(key).value_or(key),
            definition && !definition->description.empty() ? definition->description : u8"暂无效果说明"};
}

inline void flask(Node& parent, Vec2 at, int kind, float scale = 1.f) {
    auto d = pen(parent, at);
    d->setScale(scale);
    const bool red = kind == sts::potions::heal;
    const Color4F glow = red ? Color4F(1, .34f, .26f, 1) : Color4F(.26f, .94f, .81f, 1);
    for (int i = 0; i < 5; ++i)
        d->drawSolidCircle({}, 48 - i * 4.f, 0, 40, {glow.r, glow.g, glow.b, .045f});
    const Vec2 outline[] = {{-10, 21}, {-25, 7}, {-27, -12}, {-17, -29}, {17, -29},
                            {27, -12}, {25, 7},  {10, 21},   {10, 30},   {-10, 30}};
    const Vec2 liquid[] = {{-21, 4}, {-23, -11}, {-14, -25}, {14, -25}, {23, -11}, {21, 4}};
    d->drawSolidPoly(outline, 10, {.08f, .14f, .17f, 1});
    d->drawSolidPoly(liquid, 6, red ? Color4F(.68f, .12f, .16f, 1) : Color4F(.04f, .5f, .48f, 1));
    for (int i = 0; i < 10; ++i)
        d->drawSegment(outline[i], outline[(i + 1) % 10], 1.6f, Color4F(paper));
    d->drawSegment({-21, 4}, {21, 4}, 1.8f, glow);
    d->drawSolidRect({-8, 32}, {8, 40}, brass);
    d->drawSegment({-13, 29}, {13, 29}, 3, Color4F(gold));
    d->drawSegment({-16, 12}, {-11, 17}, 1.7f, Color4F(paper));
    if (red) {
        d->drawSegment({-8, -10}, {8, -10}, 2.7f, Color4F(paper));
        d->drawSegment({0, -18}, {0, -2}, 2.7f, Color4F(paper));
    } else
        star(*d, {0, -10}, 12, Color4F(paper));
}

inline void left(Node& parent, const std::string& label, Vec2 p, float width, float height, float font,
                 Color4B colour) {
    auto line = text(parent, label, font, p, colour);
    constrain(line, width, height);
    line->setAnchorPoint({0, .5f});
    line->setAlignment(TextHAlignment::LEFT, TextVAlignment::CENTER);
}

inline void relicList(Node& panel, const sts::GameData& data, const std::vector<std::string>& ids) {
    if (ids.empty()) {
        text(panel, u8"尚未获得遗物", 22, {237, -15}, quiet);
        return;
    }
    std::vector<Node*> pages;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i % 4 == 0) {
            auto page = Node::create();
            panel.addChild(page);
            page->setVisible(i == 0);
            pages.push_back(page);
        }
        auto& page = *pages.back();
        const Vec2 at(238, 115.f - 95.f * (i % 4));
        bevel(*pen(page, at), {490, 87}, {.052f, .12f, .134f, 1}, {.53f, .44f, .28f, .54f}, 11);
        const auto item = relicInfo(data, ids[i]);
        RelicView::illustration(page, RelicView::cell(item.id), at + Vec2(-197, 0), 77);
        left(page, item.name, at + Vec2(-145, 19), 369, 29, 22, gold);
        left(page, item.description, at + Vec2(-145, -16), 373, 45, 18, paper);
    }
    if (pages.size() > 1) {
        auto turn = button(panel, u8"下一页  1 / " + to_string(pages.size()), {353, 194}, {245, 48},
                           Style::Plain, 18);
        turn->addClickEventListener([pages, turn, page = std::size_t{0}](Ref*) mutable {
            pages[page]->setVisible(false);
            page = (page + 1) % pages.size();
            pages[page]->setVisible(true);
            turn->setTitleText(u8"下一页  " + to_string(page + 1) + " / " + to_string(pages.size()));
        });
    }
}

inline ui::Layout* show(Node& parent, const sts::GameData& data, const std::string& name, int hp, int maxHp,
                        const sts::potions::Stock& stock, const std::vector<std::string>& ids,
                        const std::string& message, std::function<void(int)> use,
                        std::function<void()> close) {
    auto view = Director::getInstance();
    auto screen = ui::Layout::create();
    screen->setContentSize(view->getVisibleSize());
    screen->setPosition(view->getVisibleOrigin());
    screen->setTouchEnabled(true);
    screen->setSwallowTouches(true);
    screen->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    screen->setBackGroundColor({3, 9, 13});
    screen->setBackGroundColorOpacity(192);
    parent.addChild(screen, 20);
    auto panel = Node::create();
    screen->addChild(panel);
    panel->setPosition(screen->getContentSize() / 2);
    auto& root = *panel;
    auto frame = pen(root, {});
    bevel(*frame, {1080, 608}, {.026f, .062f, .083f, 1}, brass, 33);
    bevel(*frame, {1066, 594}, {.035f, .09f, .11f, 1}, {.58f, .45f, .26f, .6f}, 30);
    for (float y : {-1.f, 1.f}) {
        frame->drawSegment({-31, y * 18}, {-31, y * 202}, .85f, brass);
        star(*frame, {-31, y * 211}, 5, brass);
    }
    star(*frame, {-31, 0}, 12, Color4F(gold));
    left(root, u8"行囊  /  " + name, {-485, 254}, 626, 52, 32, paper);
    text(root, u8"生命  " + to_string(hp) + " / " + to_string(maxHp), 22, {218, 255}, teal);
    auto done = button(root, u8"关闭背包", {407, 255}, {174, 53}, Style::Slate, 20);
    done->addClickEventListener([close](Ref*) { close(); });
    left(root, u8"药剂   ·   每种最多两瓶", {-482, 194}, 393, 42, 21, teal);
    left(root, u8"遗物   ·   " + to_string(ids.size()) + u8" 件", {-3, 194}, 226, 42, 21, gold);
    for (int k = 0; k < 2; ++k) {
        const Vec2 at(-269, 68.f - k * 194.f);
        bevel(*pen(root, at), {429, 181}, {.058f, .134f, .158f, 1}, {.32f, .52f, .52f, .8f}, 15);
        flask(root, at + Vec2(-145, 7), k, 1.12f);
        left(root, (k ? u8"体力药" : u8"疗伤药") + std::string("  × ") + to_string(stock[k]),
             at + Vec2(-73, 51), 271, 36, 26, k ? teal : Color4B(255, 169, 143, 255));
        left(root, k ? u8"本章生命与上限各 +5" : u8"恢复 12 点生命，不超过上限", at + Vec2(-73, 9), 278, 38,
             19, paper);
        const bool active = use && sts::potions::canDrink(stock, k, hp, maxHp);
        auto action = button(root,
                             !use        ? u8"仅查看"
                             : !stock[k] ? u8"已用完"
                             : active    ? u8"使用"
                             : k         ? u8"已达上限"
                                         : u8"生命已满",
                             at + Vec2(56, -47), {251, 54}, active ? Style::Gold : Style::Slate, 21);
        enabled(action, active);
        if (active)
            action->addClickEventListener([use, k](Ref*) { use(k); });
    }
    relicList(root, data, ids);
    constrain(text(root, message.empty() ? u8"药剂可在选路时使用，宝箱可补充一瓶。遗物会自动生效。" : message,
                   20, {0, -254}, message.empty() ? quiet : gold),
              963, 47);
    return screen;
}
} // namespace Backpack
