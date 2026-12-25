#include "LobbyScene.h"

#include "BattleScene.h"
#include "MenuUI.h"
#include "adapters/DefaultContentSource.h"

#include <algorithm>
#include <exception>
#include <random>
#include <utility>

using namespace cocos2d;

namespace {

constexpr std::uint16_t roomPort = 17853;

std::string characterName(const sts::GameData& catalog, const std::string& id)
{
    const auto roster = catalog.characters();
    const auto chosen = std::find_if(roster.begin(), roster.end(),
        [&id](const sts::Character& character) { return character.id == id; });
    return chosen == roster.end() ? u8"待选角色" : chosen->name;
}

} // namespace

LobbyScene* LobbyScene::createScene(std::shared_ptr<Room> room)
{
    auto scene = new LobbyScene();
    try
    {
        if (!scene->init(std::move(room)))
        {
            delete scene;
            return nullptr;
        }
    }
    catch (...)
    {
        // init() can allocate child nodes before a later operation throws.
        // Release the partially initialized scene, then preserve the caller's
        // existing exception/recovery path.
        delete scene;
        throw;
    }
    scene->autorelease();
    return scene;
}
bool LobbyScene::init(std::shared_ptr<Room> room)
{
    if (!Scene::init())
    {
        return false;
    }
    try
    {
        room_ = room ? std::move(room) : std::make_shared<Room>(sts::makeBattleGameData());
    }
    catch (const std::exception& error)
    {
        MenuUI::addBackground(*this);
        const auto center = MenuUI::center();
        MenuUI::addLabel(*this, u8"无法加载联机内容", 34.f, center + Vec2(0.f, 90.f));
        auto details = MenuUI::addLabel(*this, error.what(), 15.f, center + Vec2(0.f, 20.f));
        details->setDimensions(980.f, 90.f);
        details->setOverflow(Label::Overflow::SHRINK);
        details->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -100.f));
        back->addClickEventListener([](Ref*) { Director::getInstance()->popScene(); });
        return true;
    }

    MenuUI::addBackground(*this);
    const auto center = MenuUI::center();
    MenuUI::addLabel(*this, u8"局域网合作", 42.f, center + Vec2(0.f, 252.f));
    roomStatus_ = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, 204.f));
    host_ = MenuUI::addButton(*this, u8"创建房间", center + Vec2(-366.f, 125.f));
    host_->setContentSize({216.f, 48.f});
    host_->addClickEventListener([this](Ref*) { report(room_->connection.host(roomPort)); });

    ip_ = ui::EditBox::create({270.f, 48.f}, ui::Scale9Sprite::create("ui/button-normal.png"));
    ip_->setPosition(center + Vec2(0.f, 125.f));
    ip_->setFont(MenuUI::font, 21);
    ip_->setPlaceholderFont(MenuUI::font, 18);
    ip_->setPlaceHolder(u8"输入房主 IPv4 地址");
    ip_->setInputMode(ui::EditBox::InputMode::SINGLE_LINE);
    ip_->setMaxLength(15);
    addChild(ip_);
    join_ = MenuUI::addButton(*this, u8"加入房间", center + Vec2(366.f, 125.f));
    join_->setContentSize({216.f, 48.f});
    join_->addClickEventListener([this](Ref*) {
        const std::string address = ip_->getText();
        if (address.empty())
        {
            feedback_->setString(u8"请输入房主 IPv4 地址。");
            return;
        }
        report(room_->connection.join(address, roomPort));
    });

    players_[0] = MenuUI::addLabel(*this, "", 19.f, center + Vec2(0.f, 57.f));
    players_[1] = MenuUI::addLabel(*this, "", 19.f, center + Vec2(0.f, 16.f));
    const auto roster = room_->catalog->characters();
    const auto count = static_cast<float>(roster.size());
    for (std::size_t index = 0; index < roster.size(); ++index)
    {
        const auto& character = roster[index];
        const float x = (static_cast<float>(index) - (count - 1.f) / 2.f) * 265.f;
        auto choice = MenuUI::addButton(*this, character.name, center + Vec2(x, -52.f));
        choice->setContentSize({246.f, 47.f});
        choice->setTitleFontSize(18);
        choice->addClickEventListener([this, id = character.id](Ref*) {
            report(room_->connection.selectCharacter(id));
        });
        characters_.emplace_back(character.id, choice);
    }

    ready_ = MenuUI::addButton(*this, u8"准备", center + Vec2(-133.f, -122.f));
    ready_->setContentSize({246.f, 47.f});
    ready_->addClickEventListener([this](Ref*) {
        const auto& state = room_->connection.room();
        if (state.phase != sts::net::RoomPhase::Lobby ||
            state.localSlot < 0 ||
            static_cast<std::size_t>(state.localSlot) >= state.ready.size())
        {
            feedback_->setString(u8"当前玩家槽位无效，请重新加入房间。");
            updateControls();
            return;
        }
        report(room_->connection.ready(!state.ready[static_cast<std::size_t>(state.localSlot)]));
    });

    start_ = MenuUI::addButton(*this, u8"开始战斗", center + Vec2(133.f, -122.f));
    start_->setContentSize({246.f, 47.f});
    start_->addClickEventListener([this](Ref*) {
        if (transitioning_ || Director::getInstance()->getRunningScene() != this)
        {
            return;
        }
        try
        {
            report(room_->connection.startBattle(static_cast<std::uint32_t>(std::random_device{}())));
        }
        catch (...)
        {
            feedback_->setString(u8"无法生成本局随机种子，请重试。");
        }
    });

    feedback_ = MenuUI::addLabel(*this, "", 18.f, center + Vec2(0.f, -188.f));
    auto back = MenuUI::addButton(*this, u8"返回主菜单", center + Vec2(0.f, -258.f));
    back->addClickEventListener([this](Ref*) {
        if (!transitioning_ && Director::getInstance()->getRunningScene() == this)
        {
            transitioning_ = true;
            room_->connection.leave();
            Director::getInstance()->popScene();
        }
    });
    updateControls();
    scheduleUpdate();
    return true;
}

void LobbyScene::updateControls()
{
    using Phase = sts::net::RoomPhase;
    const auto& state = room_->connection.room();
    const auto offline = state.phase == Phase::Offline;
    const auto inLobby = state.phase == Phase::Lobby;
    const auto local = state.localSlot;
    const bool localValid = local >= 0 &&
        static_cast<std::size_t>(local) < state.characters.size() &&
        static_cast<std::size_t>(local) < state.ready.size();
    const bool selected = localValid && !state.characters[local].empty();
    const bool ready = localValid && state.ready[local];

    host_->setEnabled(offline);
    join_->setEnabled(offline);
    ip_->setVisible(offline);
    if (state.phase == Phase::Connecting)
    {
        roomStatus_->setString(u8"正在连接房主…");
    }
    else if (inLobby && state.isHost)
    {
        roomStatus_->setString(u8"房主端口 " + std::to_string(state.port) +
            (state.peerConnected ? u8" · 队友已加入" : u8" · 等待队友连接"));
    }
    else
    {
        roomStatus_->setString(inLobby ? u8"已加入房间" : u8"同一局域网内创建房间或加入房间");
    }
    for (std::size_t slot = 0; slot < players_.size(); ++slot)
    {
        players_[slot]->setString(u8"玩家 " + std::to_string(slot + 1)
            + (static_cast<int>(slot) == local ? u8"（你）" : u8"")
            + u8" · " + characterName(*room_->catalog, state.characters[slot])
            + (state.ready[slot] ? u8" · 已准备" : u8" · 未准备"));
    }
    for (auto& entry : characters_)
    {
        const bool active = inLobby && localValid;
        entry.second->setEnabled(active && !ready);
        entry.second->setTitleText((active && state.characters[local] == entry.first ? u8"✓ " : u8"")
            + characterName(*room_->catalog, entry.first));
    }
    if (inLobby && !localValid)
    {
        feedback_->setString(u8"房间玩家槽位无效，请退出后重新加入。");
    }
    ready_->setEnabled(inLobby && localValid && selected && state.peerConnected);
    ready_->setTitleText(ready ? u8"取消准备" : u8"准备");
    start_->setVisible(inLobby && state.isHost);
    start_->setEnabled(inLobby && state.isHost && state.peerConnected &&
        state.ready[0] && state.ready[1] && !state.characters[0].empty() && !state.characters[1].empty());
}

void LobbyScene::report(const sts::Result& result)
{
    feedback_->setString(result.code == sts::Error::Ok ? "" :
        (result.message.empty() ? u8"操作失败，请重试。" : result.message));
    updateControls();
}

void LobbyScene::update(float)
{
    if (transitioning_)
    {
        return;
    }
    std::vector<sts::net::CoopNotice> notices;
    try
    {
        notices = room_->connection.poll();
    }
    catch (...)
    {
        transitioning_ = true;
        leaveWithMessage(*this, room_, u8"读取房间状态失败，请重新加入房间。");
        return;
    }
    for (const auto& notice : notices)
    {
        using Notice = sts::net::Notice;
        if (notice.kind == Notice::Timeout || notice.kind == Notice::Disconnected)
        {
            transitioning_ = true;
            leaveWithMessage(*this, room_, notice.kind == Notice::Timeout ? u8"对方连接超时。" : u8"与队友的连接已断开。");
            return;
        }
        if (notice.kind == Notice::Rejected)
        {
            report(notice.result);
        }
    }
    if (!notices.empty())
    {
        updateControls();
    }
    // A fast peer may have finished before this poll delivered the opening batch.
    if (std::any_of(notices.begin(), notices.end(), [](const sts::net::CoopNotice& notice) {
        return notice.kind == sts::net::Notice::Started;
    }))
    {
        openBattle(notices);
    }
}

void LobbyScene::showResult(bool won)
{
    feedback_->setString(won ? u8"合作战斗胜利，可以重新准备。" : u8"合作战斗失败，可以重新准备。");
}

void LobbyScene::leaveWithMessage(Scene& scene, std::shared_ptr<Room> room, const std::string& message)
{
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
        if (close->isEnabled() && Director::getInstance()->getRunningScene() == &scene)
        {
            close->setEnabled(false);
            Director::getInstance()->popScene();
        }
    });
}

void LobbyScene::openBattle(const std::vector<sts::net::CoopNotice>& notices)
{
    if (transitioning_)
    {
        return;
    }

    transitioning_ = true;
    try
    {
        if (auto scene = BattleScene::createCoopScene(room_, notices))
        {
            Director::getInstance()->replaceScene(scene);
            return;
        }
    }
    catch (...)
    {
        // Scene preparation and Director replacement are both part of the
        // transition. If either fails, keep the lobby as the recovery screen.
    }
    leaveWithMessage(*this, room_, u8"无法打开联机战斗，请重新加入房间。");
}
