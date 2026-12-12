#pragma once

#include "adapters/GameData.h"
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
    std::optional<TargetSelection> target_;
    std::uint64_t selectionGeneration_ = 0;
    std::string message_;
    std::size_t mockIntent_ = 0;
    int mockEnergy_ = 1;
    int mockShield_ = 0;
    bool finished_ = false;
};
