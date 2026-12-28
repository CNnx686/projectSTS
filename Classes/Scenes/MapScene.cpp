#include "MapScene.h"
#include "Audio/GameAudio.h"

#include "BattleScene.h"
#include "Backpack.h"
#include "JourneyMap.h"
#include "RewardScene.h"
#include "RestScene.h"
#include "ResultScene.h"
#include "RelicView.h"
#include "adapters/BattleGameData.h"

#include <algorithm>
#include <utility>

using namespace cocos2d;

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
    halo(*this, side + Vec2(0, 122), 78);
    const auto hero = run.character();
    if (hero)
        portrait(*this, hero->id, side + Vec2(0, 122), 190);
    text(*this, hero ? hero->name : u8"冒险者", 23, side + Vec2(0, 9), gold);
    hpLabel_ = text(*this, "", 20, side + Vec2(0, -24));
    health_ = pen(*this, side + Vec2(-111, -48));
    pack_ = button(*this, u8"背包", side + Vec2(0, -192), {251, 58}, Style::Gold, 20);
    pack_->addClickEventListener([this](Ref*) {
        if (!opening_ && !overlay_ && isRunning() && session_->run.phase() == sts::Phase::MapSelect) {
            GameAudio::playMenuEffect();
            openPack();
        }
    });
    updateVitals();
    text(*this, u8"牌组   " + std::to_string(run.deck().size()) + u8" 张", 19, side + Vec2(0, -71), quiet);
    const auto& relics = run.relics();
    // A hero starts with one relic and can collect up to three chest rewards.
    const float pitch = (std::min)(64.f, 264.f / (std::max)(1.f, static_cast<float>(relics.size())));
    for (std::size_t i = 0; i < relics.size(); ++i) {
        const auto item = Backpack::relicInfo(*session_->data, relics[i]);
        auto slot = ui::Button::create();
        slot->ignoreContentAdaptWithSize(false);
        slot->setContentSize({pitch, 64});
        slot->setPosition(side + Vec2((i - (relics.size() - 1) * .5f) * pitch, -123));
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
    auto detail = text(*this, JourneyMap::mapHint, 18, side + Vec2(0, -246), teal);
    constrain(detail, 266, 38);
    auto board = JourneyMap::draw(
        *this, map, run.currentNode(), visited, reachable, detail, JourneyMap::mapHint,
        [this] { return overlay_ || opening_; }, [this](int id) { selectNode(id); });
    guide_ = board.guide;
    nodeButtons_ = std::move(board.nodes);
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

void MapScene::updateVitals() {
    const auto& run = session_->run;
    const auto hero = run.character();
    const int maximum = std::max(1, hero ? hero->maxHp : run.hp());
    health_->clear();
    health_->drawSolidRect({0, 0}, {222, 7}, Color4F(.25f, .16f, .16f, 1));
    health_->drawSolidRect({0, 0}, {222.f * std::clamp(static_cast<float>(run.hp()) / maximum, 0.f, 1.f), 7},
                           Color4F(.94f, .43f, .32f, 1));
    hpLabel_->setString(u8"生命   " + std::to_string(run.hp()) + " / " + std::to_string(maximum));
    pack_->setTitleText(u8"背包  ·  药剂 " + std::to_string(run.stock()[0] + run.stock()[1]) + u8" 瓶");
}

void MapScene::openPack(const std::string& message) {
    const auto& run = session_->run;
    const auto hero = run.character();
    if (!hero || run.phase() != sts::Phase::MapSelect || overlay_ || opening_)
        return;
    const auto note =
        message.empty() && !run.currentNode() ? u8"起点可先用药，完成首个节点后保存本局进度。" : message;
    auto use = [this](int kind) {
        if (!overlay_ || opening_ || !isRunning())
            return;
        auto result = session_->run.drink(kind);
        if (result.code != sts::Error::Ok)
            return;
        GameAudio::cue("ui_press");
        // The initial map has no checkpoint and must not replace a previous run.
        std::string info = kind ? u8"已用体力药，生命与上限各 +5。" : u8"已用疗伤药，生命已恢复。";
        if (!session_->run.currentNode())
            info += u8"完成首个节点后存档。";
        else if (!session_->saveCheckpoint())
            info += u8"存档失败，请关闭背包后重试写档。";
        retrySave_->setVisible(session_->savePending());
        updateVitals();
        overlay_->removeFromParent();
        overlay_ = nullptr;
        openPack(info);
    };
    overlay_ = Backpack::show(*this, *session_->data, hero->name, run.hp(), hero->maxHp, run.stock(),
                              run.relics(), note, use, [this] {
                                  if (!overlay_)
                                      return;
                                  GameAudio::cue("ui_back");
                                  overlay_->removeFromParent();
                                  overlay_ = nullptr;
                              });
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
    const auto item = offer->relic ? Backpack::relicInfo(*session_->data, *offer->relic)
                                   : RelicView::Item{"", u8"已集齐", u8"宝箱中没有新的遗物。"};
    overlay_ = RelicView::display(*this, item, false);
    const auto at = RelicView::controls(*overlay_) + Vec2(0, 34);
    if (offer->relic) {
        auto claim = button(*overlay_, u8"领取遗物", at + Vec2(-71, 0), {238, 53}, Style::Gold, 25);
        claim->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, true); });
    }
    auto close =
        button(*overlay_, offer->relic ? u8"跳过" : u8"返回地图", at + Vec2(offer->relic ? 136.f : 0.f, 0),
               {offer->relic ? 120.f : 268.f, 53}, offer->relic ? Style::Plain : Style::Gold);
    close->addClickEventListener([this, offer = *offer](Ref*) { resolveChest(offer, false); });
    for (int kind = 0; kind < 2; ++kind) {
        const auto count = session_->run.stock()[kind];
        auto label = std::string(kind ? u8"补体力药" : u8"补疗伤药") + "  " + std::to_string(count) + "/2";
        auto refill =
            button(*overlay_, label, at + Vec2(kind ? 102.f : -102.f, -65), {193, 51}, Style::Slate, 19);
        enabled(refill, count < sts::potions::capacity);
        refill->addClickEventListener(
            [this, offer = *offer, kind](Ref*) { resolveChest(offer, false, kind); });
    }
    chestFeedback_ = text(*overlay_, u8"遗物与补给任选一项", 17, at + Vec2(0, -117), gold);
    constrain(chestFeedback_, 400, 45);
}

void MapScene::resolveChest(const sts::ChestOffer& offer, bool claim, int refill) {
    if (opening_ || !isRunning() || Director::getInstance()->getRunningScene() != this) {
        return;
    }
    if (chestResult_.empty()) {
        const auto result = refill >= 0            ? session_->run.refill(offer.id, refill)
                            : claim && offer.relic ? session_->run.takeRelic(offer.id, *offer.relic)
                                                   : session_->run.skipChest(offer.id);
        if (result.code != sts::Error::Ok) {
            chestFeedback_->setString(result.message);
            return;
        }
        GameAudio::cue(refill >= 0 || (claim && offer.relic) ? "relic" : "ui_back");
        chestResult_ =
            refill >= 0 ? std::string(refill ? u8"已补充体力药。" : u8"已补充疗伤药。")
            : claim && offer.relic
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
