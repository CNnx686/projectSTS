#pragma once

#include "ExpeditionUI.h"
#include "adventure/MapGenerator.h"
#include <functional>
#include <iterator>

namespace JourneyMap {
using namespace cocos2d;
using namespace ExpeditionUI;
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
constexpr auto mapHint = u8"长按预览路线，轻点前往";
#else
constexpr auto mapHint = u8"悬停节点查看详情";
#endif

inline Vec2 mapPosition(const sts::Node& node, const Vec2& center) {
    const bool middle = node.kind == sts::NodeKind::Start || node.kind == sts::NodeKind::Boss;
    return center + Vec2(159 + (middle ? 0.f : (static_cast<float>(node.lane) - 2) * 176),
                         257 - static_cast<float>(node.row) * 83);
}

inline void emblem(cocos2d::Node& parent, sts::NodeKind kind, Vec2 at, Color4F color) {
    using Kind = sts::NodeKind;
    auto d = ExpeditionUI::pen(parent, at);
    auto line = [&](Vec2 a, Vec2 b) { d->drawSegment(a, b, 1.55f, color); };
    switch (kind) {
    case Kind::Chest:
        d->drawRect({-12, -9}, {12, 7}, color);
        line({-12, 2}, {12, 2});
        line({-8, 9}, {8, 9});
        line({0, 2}, {0, -3});
        break;
    case Kind::Rest:
        line({-10, -10}, {10, -10});
        d->drawTriangle({-8, -5}, {2, 14}, {6, -5}, color);
        d->drawTriangle({-9, -5}, {-10, 5}, {2, -5}, color);
        d->drawTriangle({1, -5}, {11, 6}, {8, -5}, color);
        break;
    case Kind::Boss:
        line({-9, -6}, {9, -6});
        line({-8, -10}, {8, -10});
        for (float k : {-1.f, 1.f}) {
            line({9 * k, -6}, {13 * k, 8});
            line({13 * k, 8}, {5 * k, 1});
            line({5 * k, 1}, {0, 12});
        }
        break;
    case Kind::Start:
        ExpeditionUI::star(*d, {}, 14, color);
        break;
    case Kind::Elite:
        d->drawSolidCircle({0, 2}, 10, 0, 20, color);
        line({-6, -8}, {6, -8});
        for (float k : {-1.f, 1.f}) {
            d->drawSolidCircle({4 * k, 2}, 2.8f, 0, 12, ExpeditionUI::shade);
            d->drawTriangle({6 * k, 8}, {14 * k, 13}, {9 * k, 1}, color);
        }
        break;
    case Kind::Fight:
        for (float k : {-1.f, 1.f}) {
            line({-11 * k, -11}, {10 * k, 10});
            line({-10 * k, -2}, {-2 * k, -10});
            d->drawTriangle({12 * k, 12}, {5 * k, 9}, {9 * k, 5}, color);
        }
        break;
    }
}

inline const char* describe(sts::NodeKind type) {
    using Kind = sts::NodeKind;
    switch (type) {
    case Kind::Start:
        return u8"旅途从这里开始";
    case Kind::Fight:
        return u8"迎战敌人，争取卡牌奖励";
    case Kind::Elite:
        return u8"迎战更强的敌人";
    case Kind::Chest:
        return u8"打开宝箱，查看奖励";
    case Kind::Rest:
        return u8"在篝火旁恢复生命或删牌";
    case Kind::Boss:
        return u8"挑战守门者，决战尽头";
    }
    return "";
}

inline const char* nodeName(sts::NodeKind type) {
    using Kind = sts::NodeKind;
    switch (type) {
    case Kind::Start:
        return u8"起点";
    case Kind::Fight:
        return u8"战斗";
    case Kind::Elite:
        return u8"精英";
    case Kind::Chest:
        return u8"宝箱";
    case Kind::Rest:
        return u8"休息";
    case Kind::Boss:
        return u8"首领";
    }
    return "";
}

struct Widgets {
    DrawNode* guide;
    std::vector<ui::Button*> nodes;
};

// Both modes use the same board. No callback retains the caller's temporary
// map or snapshot. Travel is revalidated by the owner of the run.
inline Widgets draw(Node& root, const sts::Map& map, int currentId, const std::vector<int>& visited,
                    const std::vector<int>& reachable, Label* detail, const std::string& hint,
                    std::function<bool()> blocked, std::function<void(int)> selectNode,
                    bool spectator = false) {
    const Vec2 center = MenuUI::center();
    Widgets widgets{};
    auto owner = std::make_shared<int>(-1);
    text(root, u8"当前位置", 19, center + Vec2(-155, 313), gold);
    text(root, spectator ? u8"房主选路" : u8"↓ 可前往", 19, center + Vec2(-32, 313), teal);
    text(root, u8"未开放", 19, center + Vec2(88, 313), quiet);
    const auto level = map.at(currentId).row;
    text(root,
         (level ? u8"第 " + std::to_string(level) + u8" 层" : u8"起点") + u8"  /  共 " +
             std::to_string(map.back().row) + u8" 层",
         21, center + Vec2(485, 313), paper);
    auto edges = DrawNode::create();
    auto guide = DrawNode::create();
    for (const auto& node : map) {
        for (const int next : node.next) {
            const auto& destination = map.at(static_cast<std::size_t>(next));
            const Color4F color(.31f, .43f, .46f, 1.f);
            const auto source = mapPosition(node, center);
            const auto target = mapPosition(destination, center);
            const bool active = node.id == currentId;
            const auto step = std::find(visited.begin(), visited.end(), node.id);
            const bool travelled =
                step != visited.end() && std::next(step) != visited.end() && *std::next(step) == next;
            if (active)
                edges->drawSegment(source, target, 4.f, {.1f, .66f, .58f, .29f});
            edges->drawSegment(source, target, active ? 1.65f : 1.f,
                               active      ? Color4F(teal)
                               : travelled ? brass
                                           : color);
            if (node.id == currentId &&
                std::find(reachable.begin(), reachable.end(), next) != reachable.end()) {
                guide->drawSegment(source, target, 4.f, Color4F(1.f, 0.88f, 0.59f, 1.f));
            }
        }
    }
    root.addChild(edges);
    guide->setVisible(false);
    root.addChild(guide);
    auto preview = pen(root, {});

    for (const auto& node : map) {
        const bool current = node.id == currentId;
        const bool canEnter = std::find(reachable.begin(), reachable.end(), node.id) != reachable.end();
        const bool cleared = std::find(visited.begin(), visited.end(), node.id) != visited.end();

        const auto p = mapPosition(node, center);
        const bool boss = node.kind == sts::NodeKind::Boss;
        const auto tint = current    ? gold
                          : canEnter ? teal
                          : cleared  ? Color4B(203, 174, 122, 255)
                          : boss     ? Color4B(232, 153, 125, 255)
                                     : quiet;
        auto button = ui::Button::create();
        button->ignoreContentAdaptWithSize(false);
        button->setPosition(p);
        button->setContentSize({148, 58});
        root.addChild(button);
        const Vec2 mid(74, 29);
        const Size tile(138, 50);
        auto d = pen(*button, mid);
        bevel(*d, tile,
              current    ? Color4F(.32f, .2f, .09f, 1)
              : canEnter ? Color4F(.045f, .245f, .24f, 1)
                         : Color4F(.052f, .1f, .128f, .99f),
              current || canEnter || boss ? Color4F(tint) : Color4F(.31f, .4f, .42f, 1), 16);
        if (current || canEnter) {
            bevel(*d, {148, 60}, {0, 0, 0, 0}, current ? brass : Color4F(.43f, .86f, .75f, .48f), 19);
        }
        const auto symbol = current || canEnter || cleared      ? tint
                            : node.kind == sts::NodeKind::Chest ? gold
                            : node.kind == sts::NodeKind::Rest  ? Color4B(240, 158, 91, 255)
                            : node.kind == sts::NodeKind::Elite ? Color4B(221, 166, 236, 255)
                                                                : tint;
        emblem(*button, node.kind, {35, 29}, Color4F(symbol));
        const auto tag = current    ? u8"当前"
                         : canEnter ? (spectator ? u8"候选" : u8"↓ 可前往")
                         : cleared  ? u8"已访问"
                                    : "";
        const bool marked = current || canEnter || cleared;
        text(*button, nodeName(node.kind), 21, {88, marked ? 39.f : 29.f}, tint);
        if (marked)
            text(*button, tag, 16, {88, 17}, tint);
        auto focus = pen(*button, mid);
        bevel(*focus, {144, 56}, {1, .75f, .4f, .1f}, Color4F(gold), 18);
        focus->setVisible(false);
        std::vector<Vec2> destinations;
        for (int next : node.next)
            destinations.push_back(mapPosition(map.at(next), center));
        auto inspect = [blocked, detail, owner, preview, id = node.id, kind = node.kind, p, destinations,
                        hint](bool enter) {
            if (blocked())
                return;
            if (!enter && *owner != id)
                return;
            *owner = enter ? id : -1;
            preview->clear();
            detail->setString(enter ? describe(kind) : hint);
            if (enter)
                for (const auto& target : destinations)
                    preview->drawSegment(p, target, 2.5f, Color4F(gold));
        };
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
        MenuUI::holdToInspect(
            button,
            [focus, inspect](bool active) {
                focus->setVisible(active);
                inspect(active);
            },
            [selectNode, id = node.id] { selectNode(id); });
#else
        hover(button, focus, inspect);
        button->addClickEventListener([selectNode, id = node.id](Ref*) { selectNode(id); });
#endif
        widgets.nodes.push_back(button);
    }

    widgets.guide = guide;
    return widgets;
}
} // namespace JourneyMap
