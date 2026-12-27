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
            : catalog(std::move(source)),
              connection(catalog ? *catalog : throw std::invalid_argument("Missing lobby catalog")) {}

        std::shared_ptr<sts::GameData> catalog;
        sts::net::CoopSession connection;
    };

    static LobbyScene* createScene(std::shared_ptr<Room> room = {});
    void showResult(bool won);
    static void leaveWithMessage(cocos2d::Scene& scene, std::shared_ptr<Room> room,
                                 const std::string& message);

private:
    bool init(std::shared_ptr<Room> room);
    void update(float elapsed) override;
    void updateControls();
    void report(const sts::Result& result);
    void openBattle(const std::vector<sts::net::CoopNotice>& notices);

    std::shared_ptr<Room> room_;
    std::vector<std::pair<std::string, cocos2d::ui::Button*>> characters_;
    std::array<cocos2d::Label*, 2> players_{};
    std::array<cocos2d::Label*, 2> readiness_{};
    cocos2d::Node* entrance_ = nullptr;
    cocos2d::Node* seats_ = nullptr;
    std::array<cocos2d::Node*, 2> portraits_{};
    std::array<std::string, 2> shown_{};
    cocos2d::Label* hint_ = nullptr;
    cocos2d::Label* roomStatus_ = nullptr;
    cocos2d::Label* feedback_ = nullptr;
    cocos2d::ui::EditBox* ip_ = nullptr;
    cocos2d::ui::Button* host_ = nullptr;
    cocos2d::ui::Button* join_ = nullptr;
    cocos2d::ui::Button* ready_ = nullptr;
    cocos2d::ui::Button* start_ = nullptr;
    bool transitioning_ = false;
};
