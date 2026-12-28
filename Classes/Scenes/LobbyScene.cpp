#include "LobbyScene.h"
#include "Audio/GameAudio.h"

#include "BattleScene.h"
#include "JourneyMap.h"
#include "Backpack.h"
#include "ExpeditionUI.h"
#include "adapters/DefaultContentSource.h"

#include <algorithm>
#include <random>
#include <utility>

using namespace cocos2d;

namespace {

constexpr std::uint16_t roomPort = 17853;

std::string characterName(const sts::GameData& catalog, const std::string& id) {
    const auto roster = catalog.characters();
    const auto chosen = std::find_if(roster.begin(), roster.end(),
                                     [&id](const sts::Character& character) { return character.id == id; });
    return chosen == roster.end() ? u8"待选角色" : chosen->name;
}

} // namespace

LobbyScene* LobbyScene::createScene(std::shared_ptr<Room> room) {
    auto scene = new LobbyScene();
    if (!scene->init(std::move(room))) {
        delete scene;
        return nullptr;
    }
    scene->autorelease();
    return scene;
}

bool LobbyScene::init(std::shared_ptr<Room> room) {
    if (!Scene::init()) {
        return false;
    }
    try {
        room_ = room ? std::move(room) : std::make_shared<Room>(sts::makeBattleGameData());
        if (!room_->catalog)
            throw std::invalid_argument("Missing lobby catalog");
    } catch (const std::exception& error) {
        MenuUI::showContentError(*this, u8"无法加载联机内容", error.what());
        return true;
    }

    using namespace ExpeditionUI;
    setOnEnterCallback([] { GameAudio::environment("menu"); });
    backdrop(*this, 95);
    const auto center = MenuUI::center();
    text(*this, u8"局域网合作", 48, center + Vec2(0, 294), paper, true)->enableBold();
    roomStatus_ = text(*this, "", 21, center + Vec2(0, 240), teal);
    entrance_ = Node::create();
    seats_ = Node::create();
    addChild(entrance_);
    addChild(seats_);
    for (int i = 0; i < 2; ++i) {
        const auto p = center + Vec2(i ? 262.f : -262.f, 0);
        auto panel = pen(*this, p);
        bevel(*panel, {494, 416}, shade, brass, 20);
        panel->setLocalZOrder(-3);
        auto light = pen(*this, p + Vec2(0, 86), -2);
        light->drawSolidCircle({}, 89, 0, 64, {.12f, .25f, .26f, .57f});
        halo(*entrance_, p + Vec2(0, 86), 91);
        portrait(*entrance_, i ? "lainly" : "hayek", p + Vec2(0, 94), 207);
        text(*entrance_, i ? u8"加入队友" : u8"担任房主", 30, p + Vec2(0, -29), gold, true)->enableBold();
        if (!i)
            text(*entrance_, u8"建房后，将本机 IPv4 地址发给队友", 19, p + Vec2(0, -84), quiet);

        halo(*seats_, p + Vec2(0, 86), 91);
        portraits_[i] = Node::create();
        portraits_[i]->setPosition(p + Vec2(0, 91));
        seats_->addChild(portraits_[i]);
        players_[i] = text(*seats_, "", 24, p + Vec2(0, -49));
        constrain(players_[i], 464, 68);
        rule(*seats_, p + Vec2(0, -93), 111);
        bevel(*pen(*seats_, p + Vec2(0, -147)), {230, 54}, {.07f, .16f, .18f, 1}, brass);
        readiness_[i] = text(*seats_, "", 22, p + Vec2(0, -147));
    }
    // Keep the native edit box at scene level so its Win32 input rectangle
    // follows exactly the same design coordinates as the other controls.
    host_ = button(*entrance_, u8"创建房间", center + Vec2(-262, -153), {320, 56}, Style::Gold);
    host_->addClickEventListener([this](Ref*) {
        const auto result = room_->connection.host(roomPort);
        report(result);
        if (result.code != sts::Error::Ok)
            feedback_->setString(u8"创建房间失败，请检查端口 17853 是否被占用。");
    });

    ip_ = ui::EditBox::create({320.f, 46.f}, ui::Scale9Sprite::create("ui/button-normal.png"));
    ip_->setPosition(center + Vec2(262, -84));
    ip_->setFont(MenuUI::font, 21);
    ip_->setPlaceholderFont(MenuUI::font, 18);
    ip_->setPlaceHolder(u8"输入房主 IPv4 地址");
    ip_->setInputMode(ui::EditBox::InputMode::SINGLE_LINE);
    ip_->setMaxLength(15);
    addChild(ip_);
    join_ = button(*entrance_, u8"加入房间", center + Vec2(262, -153), {320, 56});
    join_->addClickEventListener([this](Ref*) {
        const std::string address = ip_->getText();
        if (address.empty()) {
            feedback_->setString(u8"请输入房主 IPv4 地址。");
            return;
        }
        const auto result = room_->connection.join(address, roomPort, true);
        report(result);
        if (result.code != sts::Error::Ok)
            feedback_->setString(u8"无法连接，请检查房主 IPv4 地址和房间状态。");
    });

    nearby_ = button(*entrance_, u8"正在寻找附近房间…", center + Vec2(45, -301), {472, 52}, Style::Slate, 20);
    nearby_->addClickEventListener([this](Ref*) {
        const auto rooms = discovery_.rooms();
        if (!nearbyAddress_.empty() && std::find(rooms.begin(), rooms.end(), nearbyAddress_) != rooms.end())
            report(room_->connection.join(nearbyAddress_, roomPort, true));
    });
    cycle_ = button(*entrance_, u8"下一间", center + Vec2(393, -301), {184, 52}, Style::Plain, 20);
    cycle_->addClickEventListener([this](Ref*) {
        ++roomIndex_;
        browse(0);
    });
    hint_ = text(*seats_, "", 19, center + Vec2(0, -236), teal);
    const auto roster = room_->catalog->characters();
    const auto count = static_cast<float>(roster.size());
    for (std::size_t index = 0; index < roster.size(); ++index) {
        const auto& character = roster[index];
        const float stride = (std::min)(220.f, 448.f / count);
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * stride;
        auto choice =
            button(*seats_, character.name, center + Vec2(x - 76, -301), {stride - 10, 52}, Style::Slate, 19);
        choice->addClickEventListener(
            [this, id = character.id](Ref*) { report(room_->connection.selectCharacter(id)); });
        characters_.emplace_back(character.id, choice);
    }

    ready_ = button(*seats_, u8"准备", center + Vec2(264, -301), {188, 52}, Style::Gold);
    ready_->addClickEventListener([this](Ref*) {
        const auto& room = room_->connection.room();
        if (room.localSlot >= 0) {
            report(room_->connection.ready(!room.ready.at(room.localSlot)));
        }
    });

    start_ = button(*seats_, u8"单场战斗", center + Vec2(460, -301), {174, 52}, Style::Gold);
    start_->addClickEventListener([this](Ref*) {
        report(room_->connection.startBattle(static_cast<std::uint32_t>(std::random_device{}())));
    });

    journey_ = button(*seats_, u8"整章冒险", center + Vec2(460, -235), {174, 52}, Style::Gold, 21);
    journey_->addClickEventListener([this](Ref*) {
        report(room_->connection.startExpedition(static_cast<std::uint32_t>(std::random_device{}())));
    });
    feedback_ = text(*this, "", 19, center + Vec2(0, -235), gold);
    constrain(feedback_, 706, 46);
    auto back = button(*this, u8"返回主菜单", center + Vec2(-493, -301), {205, 52}, Style::Plain, 21);
    back->addClickEventListener([this](Ref*) {
        if (!transitioning_ && !journeyPanel_ && Director::getInstance()->getRunningScene() == this) {
            transitioning_ = true;
            room_->connection.leave();
            Director::getInstance()->popScene();
        }
    });
    updateControls();
    scheduleUpdate();
    return true;
}

void LobbyScene::updateControls() {
    using Phase = sts::net::RoomPhase;
    const auto& state = room_->connection.room();
    if (journeyPanel_) {
        journeyPanel_->removeFromParent();
        journeyPanel_ = nullptr;
    }
    if (state.reconnecting || room_->connection.expedition().stage != sts::Stop::Route)
        packSlot_ = -1;
    if (state.reconnecting || room_->connection.expedition().active()) {
        entrance_->setVisible(false);
        seats_->setVisible(false);
        ip_->setVisible(false);
        drawChapter();
        return;
    }
    const auto offline = state.phase == Phase::Offline;
    const auto inLobby = state.phase == Phase::Lobby;
    const auto local = state.localSlot;
    const bool selected = local >= 0 && !state.characters.at(local).empty();
    const bool ready = local >= 0 && state.ready.at(local);

    entrance_->setVisible(!inLobby);
    seats_->setVisible(inLobby);
    ExpeditionUI::enabled(host_, offline);
    ExpeditionUI::enabled(join_, offline);
    ip_->setVisible(offline);
    if (state.phase == Phase::Connecting) {
        roomStatus_->setString(u8"正在连接房主…");
    } else if (inLobby && state.isHost) {
        roomStatus_->setString(u8"房主端口 " + std::to_string(state.port) +
                               (state.peerConnected ? u8" · 队友已加入" : u8" · 等待队友连接"));
    } else {
        roomStatus_->setString(inLobby ? u8"已加入房间" : u8"同一局域网内创建房间或加入房间");
    }
    const bool canStart = inLobby && state.peerConnected && state.ready[0] && state.ready[1] &&
                          !state.characters[0].empty() && !state.characters[1].empty();
    std::string hint;
    if (!selected)
        hint = u8"请先选择你的角色";
    else if (!state.peerConnected)
        hint = u8"等待队友加入后即可准备";
    else if (!canStart)
        hint = ready ? u8"等待队友准备" : u8"角色已选定，点击准备";
    else
        hint = state.isHost ? u8"双方已就绪，可以开始战斗" : u8"双方已就绪，等待房主开始";
    if (inLobby && state.extended && selected && state.peerConnected) {
        if (canStart && state.isHost)
            hint = u8"点「整章冒险」，在地图上打开背包用药";
        else
            hint += u8" · 整章地图可打开背包用药";
    }
    hint_->setString(hint);
    hint_->setVisible(feedback_->getString().empty());
    for (std::size_t slot = 0; slot < players_.size(); ++slot) {
        const auto& id = state.characters[slot];
        const bool vacant = !state.peerConnected && static_cast<int>(slot) != local;
        auto container = portraits_[slot];
        if (inLobby && (shown_[slot] != id || !container->getChildrenCount())) {
            container->removeAllChildren();
            shown_[slot] = id;
            if (id.empty())
                ExpeditionUI::star(*ExpeditionUI::pen(*container, {}), {}, 29, ExpeditionUI::brass);
            else
                ExpeditionUI::portrait(*container, id, {}, 209);
        }
        players_[slot]->setString(std::string(slot ? u8"队友" : u8"房主") +
                                  (static_cast<int>(slot) == local ? u8"（你）" : u8"") + u8" · " +
                                  (vacant ? u8"等待加入" : characterName(*room_->catalog, id)));
        readiness_[slot]->setString(vacant ? u8"空席" : state.ready[slot] ? u8"已准备" : u8"未准备");
        readiness_[slot]->setTextColor(state.ready[slot] ? ExpeditionUI::teal : ExpeditionUI::quiet);
    }
    for (auto& entry : characters_) {
        const bool active = inLobby && local >= 0;
        ExpeditionUI::enabled(entry.second, active && !ready);
        entry.second->setTitleText((active && state.characters[local] == entry.first ? u8"已选 · " : u8"") +
                                   characterName(*room_->catalog, entry.first));
    }
    ExpeditionUI::enabled(ready_, inLobby && selected && state.peerConnected);
    ready_->setTitleText(ready ? u8"取消准备" : u8"准备");
    ready_->setPositionX(MenuUI::center().x + (state.isHost ? 264.f : 366.f));
    journey_->setVisible(inLobby && state.isHost && state.extended);
    ExpeditionUI::enabled(journey_, state.extended && state.isHost && canStart);
    start_->setVisible(inLobby && state.isHost);
    ExpeditionUI::enabled(start_, state.isHost && canStart);
}

void LobbyScene::report(const sts::Result& result) {
    GameAudio::cue(result.code == sts::Error::Ok ? "ui_press" : "ui_deny");
    feedback_->setString(result.code == sts::Error::Ok
                             ? ""
                             : (result.message.empty() ? u8"操作失败，请重试。" : result.message));
    updateControls();
}

void LobbyScene::browse(float elapsed) {
    const auto& state = room_->connection.room();
    const bool offline = state.phase == sts::net::RoomPhase::Offline;
    discovery_.update(elapsed, state.isHost && !state.peerConnected && !state.reconnecting, offline);
    if (state.isHost && !state.peerConnected && !state.reconnecting) {
        const auto& address = discovery_.hostAddress();
        const auto caption = address.empty()
                                 ? u8"房主端口 " + std::to_string(state.port) + u8" · 等待队友连接"
                                 : u8"等候队友 · 搜不到房间时，请在另一端输入  " + address;
        if (roomStatus_->getString() != caption)
            roomStatus_->setString(caption);
    }
    if (!offline)
        return;
    const auto rooms = discovery_.rooms();
    roomIndex_ = rooms.empty() ? 0 : roomIndex_ % rooms.size();
    nearbyAddress_ = rooms.empty() ? "" : rooms[roomIndex_];
    const auto caption = rooms.empty()
                             ? std::string(u8"搜寻附近房间中 · 也可手动输入 IP")
                             : u8"加入附近房间  " + nearbyAddress_ + "   " + std::to_string(roomIndex_ + 1) +
                                   "/" + std::to_string(rooms.size());
    if (nearby_->getTitleText() != caption)
        nearby_->setTitleText(caption);
    ExpeditionUI::enabled(nearby_, offline && !rooms.empty());
    cycle_->setVisible(offline && rooms.size() > 1);
}

void LobbyScene::update(float elapsed) {
    if (transitioning_) {
        return;
    }
    const auto notices = room_->connection.poll();
    browse(elapsed);
    for (const auto& notice : notices) {
        using Notice = sts::net::Notice;
        if (notice.kind == Notice::Timeout || notice.kind == Notice::Disconnected) {
            transitioning_ = true;
            leaveWithMessage(*this, room_,
                             notice.kind == Notice::Timeout ? u8"对方连接超时。" : u8"与队友的连接已断开。");
            return;
        }
        if (notice.kind == Notice::ChapterChanged || notice.kind == Notice::Resumed ||
            notice.kind == Notice::Paused) {
            feedback_->setString("");
            waiting_ = false;
        }
        if (notice.kind == Notice::Rejected) {
            waiting_ = false;
            report(notice.result);
        }
    }
    if (refresh_ || !notices.empty()) {
        refresh_ = false;
        updateControls();
    }
    // A fast peer may have finished before this poll delivered the opening batch.
    if (!room_->connection.room().reconnecting &&
        std::any_of(notices.begin(), notices.end(), [](const sts::net::CoopNotice& notice) {
            return notice.kind == sts::net::Notice::Started;
        })) {
        openBattle(notices);
    }
}

void LobbyScene::showResult(bool won) {
    if (room_->connection.expedition().active() || !feedback_)
        return; // A load error already has its own return control.
    hint_->setVisible(false);
    feedback_->setString(won ? u8"合作战斗胜利，可以重新准备。" : u8"合作战斗失败，可以重新准备。");
}

void LobbyScene::leaveWithMessage(Scene& scene, std::shared_ptr<Room> room, const std::string& message) {
    room->connection.leave();
    const auto director = Director::getInstance();
    const auto size = director->getVisibleSize();
    auto shade = ui::Layout::create();
    shade->setContentSize(size);
    shade->setPosition(director->getVisibleOrigin());
    shade->setTouchEnabled(true);
    shade->setSwallowTouches(true);
    shade->setBackGroundColorType(ui::Layout::BackGroundColorType::SOLID);
    shade->setBackGroundColor(Color3B(20, 29, 40));
    shade->setBackGroundColorOpacity(245);
    scene.addChild(shade, 30);
    const Vec2 center(size.width / 2.f, size.height / 2.f);
    MenuUI::addLabel(*shade, message, 25.f, center + Vec2(0.f, 48.f));
    auto close = MenuUI::addButton(*shade, u8"返回主菜单", center + Vec2(0.f, -26.f));
    close->addClickEventListener([&scene, close](Ref*) {
        if (close->isEnabled() && Director::getInstance()->getRunningScene() == &scene) {
            close->setEnabled(false);
            Director::getInstance()->popScene();
        }
    });
}

void LobbyScene::openBattle(const std::vector<sts::net::CoopNotice>& notices) {
    if (auto scene = MenuUI::prepareScene([&] { return BattleScene::createCoopScene(room_, notices); })) {
        transitioning_ = true;
        Director::getInstance()->replaceScene(scene);
    } else {
        transitioning_ = true;
        leaveWithMessage(*this, room_, u8"无法打开联机战斗。");
    }
}

void LobbyScene::drawChapter() {
    using namespace ExpeditionUI;
    using sts::Choice;
    using sts::Stop;
    using std::to_string;
    auto& session = room_->connection;
    const auto& e = session.expedition();
    const auto& state = session.room();
    auto& root = *(journeyPanel_ = Node::create());
    addChild(&root, 10);
    const Vec2 c = MenuUI::center();
    // Keep the exit in the same lower-left position as the regular lobby.
    if (!state.reconnecting && e.stage == Stop::Route)
        backdrop(root, 91);
    else
        pen(root, c)->drawSolidRect({-640, -360}, {640, 360}, {.028f, .065f, .078f, 1});
    auto exit = button(root, u8"离开房间", c + Vec2(e.stage == Stop::Route ? -453.f : -497.f, -304),
                       {216, 52}, Style::Plain, 20);
    exit->addClickEventListener([this](Ref*) {
        if (transitioning_ || packSlot_ >= 0)
            return;
        transitioning_ = true;
        room_->connection.leave();
        Director::getInstance()->popScene();
    });
    if (state.reconnecting) {
        halo(root, c + Vec2(0, 100), 70);
        star(*pen(root, c + Vec2(0, 100)), {}, 32, brass);
        text(root, u8"连接中断 · 进度已暂停", 35, c + Vec2(0, -30), gold, true);
        text(root, u8"正在自动重连，最多等待 30 秒。请保持房主在线。", 22, c + Vec2(0, -96), paper);
        return;
    }
    const auto map = sts::MapGenerator::generate(e.seed);
    if (e.stage == Stop::Route) {
        drawMap(root, map);
        return;
    }
    const auto& node = map[e.node];
    const char* titles[] = {"",           u8"选择路线", u8"进入战斗",     u8"战后奖励",
                            u8"开启宝箱", u8"篝火休整", u8"携手抵达尽头", u8"旅程结束"};
    text(root, titles[static_cast<int>(e.stage)], 38, c + Vec2(0, 306), gold, true)->enableBold();
    text(root, u8"双人远征   /   第 " + to_string(node.row) + u8" 层  ·  共 6 层", 20, c + Vec2(0, 257),
         quiet);
    for (int i = 0; i < 2; ++i) {
        const auto& p = e.players[i];
        const bool mine = i == state.localSlot;
        const auto at = c + Vec2(i ? 279.f : -279.f, 147);
        bevel(*pen(root, at), {534, 158}, {.05f, .113f, .13f, 1}, mine ? Color4F(teal) : brass, 17);
        halo(root, at + Vec2(-183, 0), 53);
        portrait(root, state.characters[i], at + Vec2(-183, 2), 134);
        const auto line = at + Vec2(60, 0);
        text(root, characterName(*room_->catalog, state.characters[i]) + (mine ? u8" · 你" : u8" · 队友"), 23,
             line + Vec2(0, 42), mine ? teal : gold);
        text(root,
             u8"生命 " + to_string(p.hp) + " / " + to_string(p.maxHp) + u8"    牌组 " +
                 to_string(p.deck.size()) + u8"    遗物 " + to_string(p.relics.size()),
             20, line);
        text(root,
             p.done ? u8"已确认"
                    : u8"疗伤药 × " + to_string(p.stock[0]) + u8"     体力药 × " + to_string(p.stock[1]),
             19, line + Vec2(0, -41), p.done ? gold : quiet);
    }
    rule(root, c + Vec2(0, 39), 520);
    const auto& own = e.players[state.localSlot];
    auto option = [&](const std::string& label, float x, float y, float w, Choice action, int arg = -1,
                      bool usable = true, Style style = Style::Gold) {
        auto b = button(root, label, c + Vec2(x, y), {w, 60}, style, 21);
        enabled(b, usable && !waiting_);
        b->addClickEventListener(
            [this, id = e.id, rev = e.revision, action, arg](Ref*) { choose(id, rev, action, arg); });
    };
    const bool end = e.stage == Stop::Won || e.stage == Stop::Lost;
    if (own.done || waiting_) {
        text(root, own.done ? u8"已确认，等待队友完成选择" : u8"等待房主确认…", 27, c + Vec2(0, -95), teal);
    } else if (e.stage == Stop::Reward) {
        text(root, u8"挑选一张牌加入自己的牌组", 22, c, teal);
        for (int i = 0; i < static_cast<int>(own.offers.size()); ++i) {
            const auto card = room_->catalog->card(own.offers[i]);
            const float x = (i - (static_cast<float>(own.offers.size()) - 1) / 2) * 364;
            option(card ? card->name + u8"  ·  " + to_string(card->cost) + u8" 能量" : own.offers[i], x, -68,
                   339, Choice::Pick, i);
            if (card)
                constrain(text(root, card->text, 20, c + Vec2(x, -157), paper), 318, 99);
        }
    } else if (e.stage == Stop::Chest) {
        text(root, u8"领取遗物或补充一瓶药剂 · 每种最多两瓶", 22, c, teal);
        if (!own.offers.empty())
            option(u8"遗物 · " + room_->catalog->relicName(own.offers[0]).value_or(own.offers[0]), 0, -74,
                   336, Choice::Pick, 0);
        option(u8"补充疗伤药", -191, -172, 350, Choice::Refill, 0, own.stock[0] < 2, Style::Slate);
        option(u8"补充体力药", 191, -172, 350, Choice::Refill, 1, own.stock[1] < 2, Style::Slate);
    } else if (e.stage == Stop::Camp) {
        deckIndex_ %= own.deck.size();
        const auto card = room_->catalog->card(own.deck[deckIndex_]);
        text(root, u8"选择休息或移除一张牌 · 至少保留五张", 22, c, teal);
        option(u8"休息 · 恢复 30% 生命", 0, -65, 389, Choice::Heal);
        option(u8"移除 " + (card ? card->name : own.deck[deckIndex_]) + "  " + to_string(deckIndex_ + 1) +
                   "/" + to_string(own.deck.size()),
               0, -167, 380, Choice::Remove, static_cast<int>(deckIndex_), own.deck.size() > 5, Style::Slate);
        for (int step : {-1, 1}) {
            auto turn = button(root, step < 0 ? u8"上一张" : u8"下一张", c + Vec2(step * 305.f, -167),
                               {183, 60}, Style::Slate, 20);
            turn->addClickEventListener([this, step, n = own.deck.size()](Ref*) {
                deckIndex_ = (deckIndex_ + n + step) % n;
                refresh_ = true;
            });
        }
    }
    if (!own.done && !waiting_ && e.stage != Stop::Route && e.stage != Stop::Battle)
        option(end ? u8"确认并返回大厅" : u8"跳过", 0, end ? -90.f : -300.f, 320, Choice::Skip, -1, true,
               end ? Style::Gold : Style::Plain);
    constrain(text(root, feedback_->getString(), 20, c + Vec2(0, -240), gold), 960, 43);
}

void LobbyScene::choose(std::uint64_t id, std::uint64_t revision, sts::Choice action, int arg) {
    if (transitioning_ || waiting_ || refresh_ || !isRunning() || room_->connection.room().reconnecting)
        return;
    const auto result = room_->connection.choose(id, revision, action, arg);
    const bool ok = result.code == sts::Error::Ok;
    GameAudio::cue(!ok ? "ui_deny" : action == sts::Choice::Travel ? "map_step" : "ui_press");
    feedback_->setString(ok ? "" : result.message);
    waiting_ = ok && !room_->connection.room().isHost;
    refresh_ = true;
}

void LobbyScene::drawMap(Node& root, const sts::Map& map) {
    using namespace ExpeditionUI;
    using std::to_string;
    const auto& state = room_->connection.room();
    const auto& e = room_->connection.expedition();
    const int local = state.localSlot;
    if (local < 0 || local > 1)
        return;
    const auto c = MenuUI::center();
    const auto side = c + Vec2(-453, 0);
    bevel(*pen(root, side + Vec2(0, 27)), {298, 590}, shade, brass, 19);
    text(root, u8"双人远征", 37, side + Vec2(0, 277), paper, true)->enableBold();
    rule(root, side + Vec2(0, 237), 102);
    for (int i = 0; i < 2; ++i) {
        const auto& player = e.players[i];
        const bool mine = i == local;
        const auto at = side + Vec2(0, 132 - i * 217.f);
        const auto tint = mine ? teal : gold;
        halo(root, at + Vec2(-92, 40), 33);
        portrait(root, state.characters[i], at + Vec2(-92, 40), 82);
        constrain(
            text(root, characterName(*room_->catalog, state.characters[i]), 21, at + Vec2(37, 61), tint), 183,
            32);
        text(root, u8"生命  " + to_string(player.hp) + " / " + to_string(player.maxHp), 19,
             at + Vec2(37, 23));
        text(root,
             u8"牌组 " + to_string(player.deck.size()) + u8"   遗物 " + to_string(player.relics.size()) +
                 u8"   药剂 " + to_string(player.stock[0] + player.stock[1]),
             18, at + Vec2(0, -18), quiet);
        auto open = button(root, mine ? u8"我的背包" : u8"队友背包", at + Vec2(0, -68), {241, 54},
                           mine ? Style::Gold : Style::Slate, 21);
        open->addClickEventListener([this, i](Ref*) {
            if (packSlot_ != -1 || transitioning_ || refresh_ || waiting_)
                return;
            packSlot_ = i;
            refresh_ = true;
            feedback_->setString("");
            GameAudio::playMenuEffect();
        });
    }
    rule(root, side + Vec2(0, 17), 105);
    const std::string hint = state.isHost ? u8"你是房主，点击可达节点出发" : u8"等待房主选路";
    auto detail = text(root, hint, 18, side + Vec2(0, -230), teal);
    constrain(detail, 271, 42);
    std::string status = feedback_->getString();
    if (waiting_)
        status = u8"等待房主确认用药…";
    else if (status.empty())
        status = state.isHost ? u8"出发前请等队友用药。点击「我的背包」查看遗物和药剂。"
                              : u8"由房主选择路线。点击「我的背包」可在出发前用药。";
    auto note = text(root, status, 20, c + Vec2(159, -308), paper);
    constrain(note, 866, 64);
    const auto id = e.id, rev = e.revision;
    JourneyMap::draw(
        root, map, e.node, e.trail, map.at(e.node).next, detail, hint,
        [this] { return packSlot_ >= 0 || transitioning_ || refresh_ || waiting_; },
        [this, id, rev, host = state.isHost, note, paths = map[e.node].next](int target) {
            if (packSlot_ >= 0 || transitioning_ || refresh_ || waiting_)
                return;
            if (!host || std::find(paths.begin(), paths.end(), target) == paths.end()) {
                note->setString(host ? u8"请沿高亮连线选择下一层的节点。"
                                     : u8"队友可查看地图，路线由房主选择。");
                GameAudio::cue("ui_deny");
                return;
            }
            choose(id, rev, sts::Choice::Travel, target);
        },
        !state.isHost);
    if (packSlot_ < 0)
        return;
    const auto& p = e.players.at(packSlot_);
    const bool mine = packSlot_ == local;
    std::function<void(int)> drink;
    if (mine && !waiting_ && !p.done && state.peerConnected)
        drink = [this, id, rev, local](int kind) {
            if (packSlot_ == local)
                choose(id, rev, sts::Choice::Drink, kind);
        };
    auto message = waiting_ ? std::string(u8"等待房主确认…") : feedback_->getString();
    if (!mine)
        message = u8"这是队友的背包，只有队友本人可以使用药剂。";
    Backpack::show(root, *room_->catalog,
                   characterName(*room_->catalog, state.characters[packSlot_]) +
                       (mine ? u8" · 我" : u8" · 队友"),
                   p.hp, p.maxHp, p.stock, p.relics, message, drink, [this] {
                       packSlot_ = -1;
                       refresh_ = true;
                       GameAudio::cue("ui_back");
                   });
}
