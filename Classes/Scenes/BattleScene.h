#pragma once

#include "adapters/GameData.h"
#include "Views/BattleLogView.h"
#include "Views/BattleUI.h"
#include "LobbyScene.h"
#include "cocos2d.h"

#include <functional>
#include <memory>

class CoopBattleData;

class BattleScene : public cocos2d::Scene {
public:
    using Complete = std::function<sts::Result(const sts::BattleResult&)>;

    struct Encounter {
        std::string characterId;
        std::vector<std::string> relics;
        std::string stage;
        bool boss;
    };
    static BattleScene* createScene(std::shared_ptr<sts::GameData> data, Complete onComplete,
                                    Encounter encounter = {});
    static BattleScene* createCoopScene(std::shared_ptr<LobbyScene::Room> room,
                                        const std::vector<sts::net::CoopNotice>& initialNotices);

private:
    struct TurnStamp {
        std::uint64_t battleId;
        std::uint64_t revision;
        std::uint64_t binding;
    };
    struct TargetSelection {
        TurnStamp stamp;
        std::uint64_t instance;
        std::uint64_t generation;
    };

    bool init(std::shared_ptr<sts::GameData> data, Complete onComplete);
    void render();
    void update(float elapsed) override;
    void applyNotice(const sts::net::CoopNotice& notice);
    void drawStage(const sts::BattleView& battle, TurnStamp stamp);
    void drawControls(const sts::BattleView& battle, TurnStamp stamp);
    void portrait(const sts::Unit& unit, const std::string& key, bool enemy, cocos2d::Vec2 feet,
                  cocos2d::Size bounds);
    void consumeEvents(const sts::BattleView& battle, sts::EventBatch batch);
    void showEffect(const sts::BattleEvent& event, float impactDelay = 0);
    void cancelTarget();
    void completeBattle();
    void redraw();
    bool isCurrent(TurnStamp stamp);
    void pickCard(TurnStamp stamp, const sts::HandCard& handCard);
    void confirmTarget(std::uint64_t generation, int target);
    void playCard(TurnStamp stamp, std::uint64_t instance, std::optional<int> target);
    void handleResult(const sts::Result& result);
    void checkOutcome();
    void applyMockCase(cocos2d::EventKeyboard::KeyCode key);

    std::shared_ptr<sts::GameData> data_;
    Complete onComplete_;
    std::shared_ptr<CoopBattleData> coop_;
    bool disconnected_ = false;
    cocos2d::Node* panel_ = nullptr;
    cocos2d::Node* effects_ = nullptr;
    BattleLogView* log_ = nullptr;
    Encounter encounter_{};
    bool celebrated_ = false;
    std::vector<int> secondPhase_;
    cocos2d::Node* actors_ = nullptr;
    std::uint64_t binding_ = 0;
    std::uint64_t drawn_ = 0;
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
    BattleUI::PanelText panelText_;
};
