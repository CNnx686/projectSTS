#pragma once

#include "net/CoopSession.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"

#include <array>
#include <stdexcept>
#include <utility>

class LobbyScene : public cocos2d::Scene {
public:
    struct Room {
        explicit Room(std::shared_ptr<sts::GameData> source)
            : catalog(requireCatalog(std::move(source))), connection(*catalog) {}

        std::shared_ptr<sts::GameData> catalog;
        sts::net::CoopSession connection;

    private:
        static std::shared_ptr<sts::GameData> requireCatalog(std::shared_ptr<sts::GameData> source)
        {
            if (!source)
            {
                throw std::invalid_argument("Lobby room requires a game data catalog");
            }
            return source;
        }
    };

    static LobbyScene* createScene(std::shared_ptr<Room> room = {});
    void showResult(bool won);
    static void leaveWithMessage(cocos2d::Scene& scene, std::shared_ptr<Room> room, const std::string& message);

private:
    bool init(std::shared_ptr<Room> room);
    void update(float elapsed) override;
    void updateControls();
    void report(const sts::Result& result);
    void openBattle(const std::vector<sts::net::CoopNotice>& notices);

    std::shared_ptr<Room> room_;
    std::vector<std::pair<std::string, cocos2d::ui::Button*>> characters_;
    std::array<cocos2d::Label*, 2> players_{};
    cocos2d::Label* roomStatus_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
    cocos2d::ui::EditBox* ip_ = nullptr;
    cocos2d::ui::Button* host_ = nullptr;
    cocos2d::ui::Button* join_ = nullptr;
    cocos2d::ui::Button* ready_ = nullptr;
    cocos2d::ui::Button* start_ = nullptr;
    bool transitioning_ = false;
};
