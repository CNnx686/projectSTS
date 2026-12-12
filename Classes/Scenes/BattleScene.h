#pragma once

#include "adapters/GameData.h"
#include "Views/BattleLogView.h"
#include "cocos2d.h"

#include <functional>
#include <memory>

class BattleScene : public cocos2d::Scene {
public:
    using Complete = std::function<sts::Result(const sts::BattleResult&)>;

    static BattleScene* createScene(std::shared_ptr<sts::GameData> data, Complete onComplete);

private:
    struct TurnStamp {
        std::uint64_t battleId;
        std::uint64_t revision;
    };
    struct TargetSelection {
        TurnStamp stamp;
        std::uint64_t instance;
        std::uint64_t generation;
    };

    bool init(std::shared_ptr<sts::GameData> data, Complete onComplete);
    void render();
    void consumeEvents(const sts::BattleView& battle);
    void showHit(const sts::BattleEvent& event, int impactIndex);
    void completeBattle();
    void redraw();
    bool isCurrent(TurnStamp stamp);
    void pickCard(TurnStamp stamp, const sts::HandCard& handCard);
    void confirmTarget(std::uint64_t generation, int target);
    void playCard(TurnStamp stamp, std::uint64_t instance, std::optional<int> target);
    void handleResult(const sts::Result& result);
    void applyMockCase(cocos2d::EventKeyboard::KeyCode key);

    std::shared_ptr<sts::GameData> data_;
    Complete onComplete_;
    cocos2d::Node* panel_ = nullptr;
    cocos2d::Node* effects_ = nullptr;
    BattleLogView* log_ = nullptr;
    std::unordered_map<int, cocos2d::Node*> units_;
    std::uint64_t logBattle_ = 0;
    std::uint64_t lastSeen_ = 0;
    std::optional<TargetSelection> target_;
    std::uint64_t selectionGeneration_ = 0;
    std::string message_;
    std::size_t mockIntent_ = 0;
    int mockEnergy_ = 1;
    int mockShield_ = 0;
    bool finished_ = false;
    bool settling_ = false;
};
