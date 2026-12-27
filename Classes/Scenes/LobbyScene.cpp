#include "LobbyScene.h"
#include "Audio/GameAudio.h"

#include "BattleScene.h"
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
        const auto result = room_->connection.join(address, roomPort);
        report(result);
        if (result.code != sts::Error::Ok)
            feedback_->setString(u8"无法连接，请检查房主 IPv4 地址和房间状态。");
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

    start_ = button(*seats_, u8"开始战斗", center + Vec2(460, -301), {174, 52}, Style::Gold);
    start_->addClickEventListener([this](Ref*) {
        report(room_->connection.startBattle(static_cast<std::uint32_t>(std::random_device{}())));
    });

    feedback_ = text(*this, "", 19, center + Vec2(0, -235), gold);
    constrain(feedback_, 1080, 46);
    auto back = button(*this, u8"返回主菜单", center + Vec2(-493, -301), {205, 52}, Style::Plain, 21);
    back->addClickEventListener([this](Ref*) {
        if (!transitioning_ && Director::getInstance()->getRunningScene() == this) {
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
    hint_->setString(!selected              ? u8"请先选择你的角色"
                     : !state.peerConnected ? u8"等待队友加入后即可准备"
                     : !ready               ? u8"角色已选定，点击准备"
                     : !canStart            ? u8"等待队友准备"
                     : state.isHost         ? u8"双方已就绪，可以开始战斗"
                                            : u8"双方已就绪，等待房主开始");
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

void LobbyScene::update(float) {
    if (transitioning_) {
        return;
    }
    const auto notices = room_->connection.poll();
    for (const auto& notice : notices) {
        using Notice = sts::net::Notice;
        if (notice.kind == Notice::Timeout || notice.kind == Notice::Disconnected) {
            transitioning_ = true;
            leaveWithMessage(*this, room_,
                             notice.kind == Notice::Timeout ? u8"对方连接超时。" : u8"与队友的连接已断开。");
            return;
        }
        if (notice.kind == Notice::Rejected) {
            report(notice.result);
        }
    }
    if (!notices.empty()) {
        updateControls();
    }
    // A fast peer may have finished before this poll delivered the opening batch.
    if (std::any_of(notices.begin(), notices.end(), [](const sts::net::CoopNotice& notice) {
            return notice.kind == sts::net::Notice::Started;
        })) {
        openBattle(notices);
    }
}

void LobbyScene::showResult(bool won) {
    if (!feedback_)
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
