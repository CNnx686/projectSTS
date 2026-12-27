#include "MapScene.h"
#include "Audio/GameAudio.h"

#include "BattleScene.h"
#include "ExpeditionUI.h"
#include "RewardScene.h"
#include "RestScene.h"
#include "ResultScene.h"
#include "RelicView.h"
#include "adapters/BattleGameData.h"

#include <algorithm>
#include <utility>

using namespace cocos2d;

namespace {
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
constexpr auto mapHint = u8"长按预览路线，轻点前往";
#else
constexpr auto mapHint = u8"悬停节点查看详情";
#endif

RelicView::Item relicInfo(const sts::GameData& data, const std::string& id) {
    const auto key = data.canonicalRelicId(id).value_or(id);
    const auto source = data.battleContent();
    const auto catalog = source ? source->battleCatalog() : nullptr;
    const auto definition = catalog ? catalog->findRelic(key) : nullptr;
    return {key, data.relicName(key).value_or(key),
            definition && !definition->description.empty() ? definition->description : u8"暂无效果说明"};
}

Vec2 mapPosition(const sts::Node& node, const Vec2& center) {
    const bool middle = node.kind == sts::NodeKind::Start || node.kind == sts::NodeKind::Boss;
    return center + Vec2(159 + (middle ? 0.f : (static_cast<float>(node.lane) - 2) * 176),
                         257 - static_cast<float>(node.row) * 83);
}

void emblem(cocos2d::Node& parent, sts::NodeKind kind, Vec2 at, Color4F color) {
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

const char* describe(sts::NodeKind type) {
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

const char* nodeName(sts::NodeKind type) {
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

} // namespace

MapScene* MapScene::createScene(std::shared_ptr<AdventureSession> session, std::string message) {
    auto scene = std::make_unique<MapScene>();
    if (!scene->init(std::move(session), std::move(message))) {
        return nullptr;
    }
    scene->autorelease();
    return scene.release();
}

bool MapScene::init(std::shared_ptr<AdventureSession> session, std::string message) {
    if (!session || !Scene::init()) {
        return false;
    }

    session_ = std::move(session);
    setOnEnterCallback([] {
        GameAudio::environment("map");
        GameAudio::cue("map_open", .45f);
    });
    using namespace ExpeditionUI;
    backdrop(*this, 91);
    const auto center = MenuUI::center();
    const auto& run = session_->run;
    const auto& map = run.map();
    const auto reachable = run.reachableNodes();
    const auto& visited = run.visitedNodes();
    const Vec2 side = center + Vec2(-453, 0);
    bevel(*pen(*this, side + Vec2(0, 24)), {298, 592}, shade, brass, 19);
    text(*this, u8"冒险地图", 41, side + Vec2(0, 266), paper, true)->enableBold();
    rule(*this, side + Vec2(0, 222), 99);
    halo(*this, side + Vec2(0, 100), 93);
    const auto hero = run.character();
    if (hero)
        portrait(*this, hero->id, side + Vec2(0, 101), 224);
    text(*this, hero ? hero->name : u8"冒险者", 23, side + Vec2(0, -35), gold);
    const int maximum = hero ? (std::max)(1, hero->maxHp) : (std::max)(1, run.hp());
    auto bar = pen(*this, side + Vec2(-111, -107));
    bar->drawSolidRect({0, 0}, {222, 7}, Color4F(.25f, .16f, .16f, 1));
    bar->drawSolidRect({0, 0}, {222.f * std::clamp(static_cast<float>(run.hp()) / maximum, 0.f, 1.f), 7},
                       Color4F(.94f, .43f, .32f, 1));
    text(*this, u8"生命   " + std::to_string(run.hp()) + " / " + std::to_string(maximum), 20,
         side + Vec2(0, -77));
    text(*this, u8"牌组   " + std::to_string(run.deck().size()) + u8" 张", 20, side + Vec2(0, -142));
    const auto& relics = run.relics();
    // A hero starts with one relic and can collect up to three chest rewards.
    const float pitch = (std::min)(64.f, 264.f / (std::max)(1.f, static_cast<float>(relics.size())));
    for (std::size_t i = 0; i < relics.size(); ++i) {
        const auto item = relicInfo(*session_->data, relics[i]);
        auto slot = ui::Button::create();
        slot->ignoreContentAdaptWithSize(false);
        slot->setContentSize({pitch, 64});
        slot->setPosition(side + Vec2((i - (relics.size() - 1) * .5f) * pitch, -194));
        addChild(slot);
        const Vec2 mid(pitch / 2, 32);
        bevel(*pen(*slot, mid), {pitch - 5, 56}, shade, brass, 9);
        auto shine = pen(*slot, mid);
        bevel(*shine, {pitch - 5, 56}, {1, .73f, .3f, .15f}, Color4F(gold), 9);
        shine->setVisible(false);
        hover(slot, shine);
        RelicView::illustration(*slot, RelicView::cell(item.id), mid, pitch * .77f);
        slot->addClickEventListener([this, item](Ref*) {
            if (opening_ || overlay_ || !isRunning() || session_->run.phase() != sts::Phase::MapSelect)
                return;
            GameAudio::playMenuEffect();
            overlay_ = RelicView::display(*this, item, true);
            auto close = ExpeditionUI::button(*overlay_, u8"返回地图", RelicView::controls(*overlay_),
                                              {274, 66}, Style::Gold);
            close->addClickEventListener([this, layer = overlay_](Ref*) {
                if (overlay_ != layer)
                    return;
                GameAudio::cue("ui_back");
                overlay_ = nullptr;
                layer->removeFromParent();
            });
        });
    }
    auto detail =
        text(*this, relics.empty() ? mapHint : u8"点击遗物查看效果", 18, side + Vec2(0, -248), teal);
    constrain(detail, 266, 43);
    auto owner = std::make_shared<int>(-1);
    text(*this, u8"当前位置", 19, center + Vec2(-155, 313), gold);
    text(*this, u8"↓ 可前往", 19, center + Vec2(-32, 313), teal);
    text(*this, u8"未开放", 19, center + Vec2(88, 313), quiet);
    const auto level = map.at(run.currentNode()).row;
    text(*this,
         (level ? u8"第 " + std::to_string(level) + u8" 层" : u8"起点") + u8"  /  共 " +
             std::to_string(map.back().row) + u8" 层",
         21, center + Vec2(485, 313), paper);
    auto edges = DrawNode::create();
    guide_ = DrawNode::create();
    for (const auto& node : map) {
        for (const int next : node.next) {
            const auto& destination = map.at(static_cast<std::size_t>(next));
            const Color4F color(.31f, .43f, .46f, 1.f);
            const auto source = mapPosition(node, center);
            const auto target = mapPosition(destination, center);
            const bool active = node.id == run.currentNode();
            if (active)
                edges->drawSegment(source, target, 4.f, {.1f, .66f, .58f, .29f});
            edges->drawSegment(source, target, active ? 1.65f : 1.f, active ? Color4F(teal) : color);
            if (node.id == run.currentNode() &&
                std::find(reachable.begin(), reachable.end(), next) != reachable.end()) {
                guide_->drawSegment(source, target, 4.f, Color4F(1.f, 0.88f, 0.59f, 1.f));
            }
        }
    }
    addChild(edges);
    guide_->setVisible(false);
    addChild(guide_);
    auto preview = pen(*this, {});

    for (const auto& node : map) {
        const bool current = node.id == run.currentNode();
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
        addChild(button);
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
        const auto tag = current ? u8"当前" : canEnter ? u8"↓ 可前往" : cleared ? u8"已访问" : "";
        const bool marked = current || canEnter || cleared;
        text(*button, nodeName(node.kind), 21, {88, marked ? 39.f : 29.f}, tint);
        if (marked)
            text(*button, tag, 16, {88, 17}, tint);
        auto focus = pen(*button, mid);
        bevel(*focus, {144, 56}, {1, .75f, .4f, .1f}, Color4F(gold), 18);
        focus->setVisible(false);
        auto inspect = [this, detail, owner, preview, center, id = node.id, p](bool enter) {
            if (overlay_ || opening_)
                return;
            if (!enter && *owner != id)
                return;
            *owner = enter ? id : -1;
            preview->clear();
            const auto& route = session_->run.map();
            const auto& here = route.at(id);
            detail->setString(enter ? describe(here.kind) : mapHint);
            if (enter)
                for (int next : here.next)
                    preview->drawSegment(p, mapPosition(route.at(next), center), 2.5f, Color4F(gold));
        };
#if CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID
        MenuUI::holdToInspect(
            button,
            [focus, inspect](bool active) {
                focus->setVisible(active);
                inspect(active);
            },
            [this, id = node.id] { selectNode(id); });
#else
        hover(button, focus, inspect);
        button->addClickEventListener([this, id = node.id](Ref*) { selectNode(id); });
#endif
        nodeButtons_.push_back(button);
    }

    if (message.empty()) {
        message = reachable.empty() ? u8"暂无可前往的节点。" : u8"请选择标有「↓ 可前往」的节点。";
    }
    if (run.phase() == sts::Phase::Won) {
        message = u8"冒险完成。";
    } else if (run.phase() == sts::Phase::Lost) {
        message = u8"冒险结束。";
    }
    feedback_ = text(*this, message, 19, center + Vec2(159, -286), paper);
    feedback_->setDimensions(870.f, 38.f);
    feedback_->setOverflow(Label::Overflow::SHRINK);
    feedback_->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
    auto back = button(*this, u8"返回主菜单", side + Vec2(0, -313), {218, 48}, Style::Plain, 20);
    back->addClickEventListener([this](Ref*) {
        if (!opening_ && !overlay_ && Director::getInstance()->getRunningScene() == this) {
            opening_ = true;
            GameAudio::cue("ui_back");
            Director::getInstance()->popScene();
        }
    });

    retry_ = MenuUI::addButton(*this, u8"重试进入节点", center + Vec2(-55.f, -335.f));
    retry_->setContentSize({264, 40});
    retry_->setVisible(run.phase() == sts::Phase::Battle || run.phase() == sts::Phase::Rest ||
                       run.phase() == sts::Phase::Chest);
    retry_->addClickEventListener([this](Ref*) { openNode(); });

    retrySave_ = MenuUI::addButton(*this, u8"存档失败 · 重试写档", center + Vec2(404.f, -335.f));
    retrySave_->setContentSize({230.f, 44.f});
    retrySave_->setTitleFontSize(18);
    retrySave_->setVisible(session_->savePending());
    retrySave_->addClickEventListener([this](Ref*) {
        if (session_->retrySave()) {
            retrySave_->setVisible(false);
            feedback_->setString(u8"进度已保存。");
        } else {
            feedback_->setString(u8"写档失败，原存档仍保留。");
        }
    });
    return true;
}

void MapScene::selectNode(int id) {
    const auto reachable = session_->run.reachableNodes();
    if (opening_ || overlay_ || !isRunning() || session_->run.phase() != sts::Phase::MapSelect) {
        return;
    }
    if (std::find(reachable.begin(), reachable.end(), id) == reachable.end()) {
        GameAudio::cue("ui_deny");
        guide_->setVisible(!reachable.empty());
        feedback_->setString(reachable.empty() ? u8"此处不可达，当前没有可前往的节点。"
                                               : u8"此处不可达。请沿加粗路线选择标有「↓ 可前往」的节点。");
        return;
    }
    guide_->setVisible(false);

    const auto type = session_->run.map().at(static_cast<std::size_t>(id)).kind;
    if (type == sts::NodeKind::Boss && !session_->saveCheckpoint()) {
        retrySave_->setVisible(session_->savePending());
        feedback_->setString(u8"未能保存首领战前的进度，请重试。");
        return;
    }

    const auto entered = session_->run.enterNode(id);
    if (entered.code != sts::Error::Ok) {
        feedback_->setString(entered.message);
        return;
    }
    GameAudio::cue(type == sts::NodeKind::Chest ? "chest" : "map_step");
    for (auto button : nodeButtons_) {
        button->setEnabled(false);
    }
    openNode();
}

void MapScene::openNode() {
    if (opening_ || overlay_ || !isRunning()) {
        return;
    }
    try {
        switch (session_->run.phase()) {
        case sts::Phase::Battle:
            openBattle();
            break;
        case sts::Phase::Rest:
            if (auto rest = RestScene::createScene(session_)) {
                opening_ = true;
                Director::getInstance()->replaceScene(rest);
            } else {
                feedback_->setString(u8"无法打开篝火。");
                retry_->setVisible(true);
            }
            break;
        case sts::Phase::Chest:
            showChest();
            break;
        default:
            break;
        }
    } catch (...) {
        // enterNode already succeeded. Retry that phase without advancing again.
        if (overlay_) {
            overlay_->removeFromParent();
            overlay_ = nullptr;
        }
        chestFeedback_ = nullptr;
        opening_ = false;
        retry_->setVisible(true);
        feedback_->setString(u8"无法打开当前节点，请重试或返回主菜单。");
    }
}

void MapScene::openBattle() {
    if (opening_ || !isRunning()) {
        return;
    }

    opening_ = true;
    retry_->setVisible(false);
    const auto input = session_->run.battleInput();
    if (!input) {
        feedback_->setString(u8"暂无可进入的战斗，请重试或返回主菜单。");
        retry_->setVisible(true);
        opening_ = false;
        return;
    }

    const auto begun = session_->data->beginBattle(*input);
    if (begun.code != sts::Error::Ok) {
        feedback_->setString(begun.message);
        retry_->setVisible(true);
        opening_ = false;
        return;
    }

    auto battle = BattleScene::createScene(
        session_->data,
        [session = session_](const sts::BattleResult& result) {
            if (session->run.phase() == sts::Phase::Battle) {
                const auto finished = session->run.finishBattle(result);
                if (finished.code != sts::Error::Ok) {
                    return finished;
                }
            }

            Scene* next = nullptr;
            switch (session->run.phase()) {
            case sts::Phase::Reward:
                next = MenuUI::prepareScene([session] { return RewardScene::createScene(session); });
                break;
            case sts::Phase::Won:
            case sts::Phase::Lost: {
                const auto& run = session->run;
                const auto won = run.phase() == sts::Phase::Won;
                const auto character = run.character();
                ResultScene::Summary summary{won,
                                             character ? character->name : u8"未知角色",
                                             run.currentNode(),
                                             0,
                                             run.deck().size(),
                                             {},
                                             character ? character->id : ""};
                for (const auto nodeId : run.visitedNodes()) {
                    const auto kind = run.map().at(static_cast<std::size_t>(nodeId)).kind;
                    if ((kind == sts::NodeKind::Fight || kind == sts::NodeKind::Elite ||
                         kind == sts::NodeKind::Boss) &&
                        (won || nodeId != run.currentNode())) {
                        ++summary.wins;
                    }
                }
                for (const auto& relic : run.relics()) {
                    summary.relics.push_back(session->data->relicName(relic).value_or(relic));
                }
                next = MenuUI::prepareScene([&summary, session] {
                    return ResultScene::createScene(summary, [session] {
                        return session->clearOwnedSave()
                                   ? std::string{}
                                   : std::string(u8"无法清除已结束对局的存档，请重试。");
                    });
                });
                break;
            }
            default:
                break;
            }
            if (!next) {
                return sts::Result{sts::Error::BadResult, u8"无法打开战斗后续场景。"};
            }
            Director::getInstance()->replaceScene(next);
            return sts::Result{};
        },
        {input->character.id, input->relics,
         u8"第 " + std::to_string(session_->run.map().at(input->nodeId).row) + u8" 层",
         session_->run.map().at(input->nodeId).kind == sts::NodeKind::Boss});
    if (battle) {
        Director::getInstance()->replaceScene(battle);
    } else {
        feedback_->setString(u8"无法打开战斗界面。");
        retry_->setVisible(true);
        opening_ = false;
    }
}

void MapScene::showChest() {
    const auto offer = session_->run.chestOffer();
    if (!offer) {
        feedback_->setString(u8"无法加载宝箱。");
        retry_->setVisible(true);
        return;
    }

    retry_->setVisible(false);
    using namespace ExpeditionUI;
    const auto item = offer->relic ? relicInfo(*session_->data, *offer->relic)
                                   : RelicView::Item{"", u8"已集齐", u8"宝箱中没有新的遗物。"};
    overlay_ = RelicView::display(*this, item, false);
    const auto at = RelicView::controls(*overlay_);
    if (offer->relic) {
        auto claim = button(*overlay_, u8"领取遗物", at + Vec2(-71, 0), {238, 68}, Style::Gold, 25);
        claim->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, true); });
    }
    auto close =
        button(*overlay_, offer->relic ? u8"跳过" : u8"返回地图", at + Vec2(offer->relic ? 136.f : 0.f, 0),
               {offer->relic ? 120.f : 268.f, 66}, offer->relic ? Style::Plain : Style::Gold);
    close->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, false); });
    chestFeedback_ = text(*overlay_, "", 18, at + Vec2(0, -67), gold);
    constrain(chestFeedback_, 400, 45);
}

void MapScene::resolveChest(const sts::ChestOffer& offer, bool claim) {
    if (opening_ || !isRunning() || Director::getInstance()->getRunningScene() != this) {
        return;
    }
    if (chestResult_.empty()) {
        const auto result = claim && offer.relic ? session_->run.takeRelic(offer.id, *offer.relic)
                                                 : session_->run.skipChest(offer.id);
        if (result.code != sts::Error::Ok) {
            chestFeedback_->setString(result.message);
            return;
        }
        GameAudio::cue(claim && offer.relic ? "relic" : "ui_back");
        chestResult_ =
            claim && offer.relic
                ? u8"已领取遗物「" + session_->data->relicName(*offer.relic).value_or(*offer.relic) + u8"」。"
                : std::string(u8"已离开宝箱。");
        session_->saveCheckpoint();
    }
    if (auto map = MenuUI::prepareScene([this] { return MapScene::createScene(session_, chestResult_); })) {
        opening_ = true;
        Director::getInstance()->replaceScene(map);
        return;
    }
    chestFeedback_->setString(u8"节点已结算，无法打开地图。可点击重试。");
}
