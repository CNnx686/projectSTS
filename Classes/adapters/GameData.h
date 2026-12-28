#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sts {

enum class NodeKind { Start, Fight, Elite, Chest, Rest, Boss };
using CardId = std::string;
struct Pools {
    std::vector<CardId> common, exclusive;
};

enum class Error {
    Ok,
    BadCharacter,
    WrongPhase,
    Unreachable,
    Stale,
    NotOffered,
    WrongActor,
    BadCard,
    LowEnergy,
    BadTarget,
    BadResult
};
struct Result {
    Error code = Error::Ok;
    std::string message;
};

enum class Type { Attack, Skill, Power };
enum class Target { Enemy, Self, AllEnemies, None };
struct Card {
    CardId id;
    std::string name, text;
    int cost = 0;
    Type type = Type::Skill;
    Target target = Target::None;
    std::string pool = "common"; // "common" or the owning character ID
};
struct Character {
    std::string id, name, text;
    int maxHp = 0, energy = 0;
    std::vector<CardId> deck;
    std::vector<std::string> relics;
    // JSON-configured skill-chain behavior; zero disables chaining.
    double chainChance = 0.0;
    int maxChain = 0;
    // False only for legacy callers that construct Character without chain fields.
    bool chainConfigured = false;
};

enum class IntentKind { Attack, Defend, Buff, Debuff, Burrow, Stunned, Unknown };
struct Intent {
    IntentKind kind = IntentKind::Unknown;
    int damage = 0, hits = 0, block = 0, stacks = 0;
    std::string status;
};
struct Unit {
    int id = 0, hp = 0, maxHp = 0, block = 0, persistentBlock = 0;
    std::string name;
    std::unordered_map<std::string, int> statuses;
    std::optional<Intent> intent;
    std::string enemyContentId{}; // Optional catalog key, never a display name or file path.
};
namespace detail {
template <class Enemy>
std::string lookupEnemy(std::uint64_t current, const std::vector<Enemy>& enemies, std::uint64_t battleId,
                        int unitId) {
    if (current && current == battleId)
        for (const auto& enemy : enemies)
            if (enemy.id == unitId)
                return enemy.enemyContentId;
    return {};
}
} // namespace detail
struct HandCard {
    std::uint64_t instance;
    CardId card;
};
enum class EventKind {
    TurnStart,
    TurnEnd,
    CardPlayed,
    Damage,
    Block,
    Heal,
    StatusApplied,
    StatusTick,
    RelicTriggered,
    PowerTriggered,
    ChainCast,
    Death,
    Victory,
    Defeat,
    System
};
struct BattleEvent {
    EventKind kind = EventKind::System;
    int turn = 0, actor = -1, target = -1;
    // Damage.value is actual HP lost. Block.value is the signed change to
    // the affected shield; before and after measure that same shield.
    int value = 0, before = -1, after = -1;
    std::string text, detail;
    std::uint64_t battleId = 0, revision = 0, sequence = 0;
};
struct EventBatch {
    Error code = Error::Stale;
    // On Ok, [firstAvailable, nextCursor] is the retained inclusive range.
    // Use nextCursor as lastSeen on the next poll. 0 means no events yet.
    std::uint64_t battleId = 0, revision = 0, firstAvailable = 0, nextCursor = 0;
    bool gap = false;
    std::vector<BattleEvent> events;
};
struct BattleView {
    std::uint64_t battleId = 0, revision = 0;
    int turn = 0, energy = 0;
    bool playerTurn = false;
    Unit player;
    std::vector<Unit> enemies;
    std::vector<HandCard> hand;
    int drawCount = 0, discardCount = 0, exhaustCount = 0;
    std::uint64_t lastEventSeq = 0;
    std::string enemyContentId(std::uint64_t id, int unitId) const {
        return detail::lookupEnemy(battleId, enemies, id, unitId);
    }
};
struct BattleInput {
    std::uint64_t battleId = 0;
    int nodeId = 0;
    NodeKind kind = NodeKind::Fight;
    Character character;
    int hp = 0;
    std::vector<CardId> deck;
    std::vector<std::string> relics;
    std::uint32_t seed = 0;
    int vigorUsed = 0; // Solo adventure only. The character's maxHp already includes the bonus.
};
struct BattleResult {
    std::uint64_t battleId;
    bool won;
    int hp;
};

class BattleContentSource;
class GameData {
public:
    virtual ~GameData() = default;
    // A room using this adapter must resolve rules from the same directory.
    virtual std::shared_ptr<const BattleContentSource> battleContent() const { return {}; }
    virtual std::vector<Character> characters() const = 0;
    virtual std::optional<Card> card(const CardId&) const = 0;
    virtual Pools rewardPools(const std::string& characterId) const = 0;

    // Use a fresh battleId for each encounter during this adapter's lifetime.
    // Replaying identical active input is idempotent; a completed ID is stale.
    virtual Result beginBattle(const BattleInput&) = 0;
    virtual BattleView battleView() const = 0;
    virtual std::string enemyContentId(std::uint64_t, int) const { return {}; }
    virtual Result playCard(std::uint64_t battleId, std::uint64_t revision, std::uint64_t instance,
                            std::optional<int> targetId) = 0;
    virtual Result endTurn(std::uint64_t battleId, std::uint64_t revision) = 0;
    virtual std::optional<BattleResult> outcome() const = 0;
    // Retire an issued encounter even before its first successful start.
    // An unknown or already abandoned ID is stale; other battles are untouched.
    virtual Result abandonBattle(std::uint64_t) { return {Error::Stale, {}}; }
    // Exclusive cursor; gap returns the entire retained window for log reload.
    // A mismatched battleId returns Stale and no events.
    virtual EventBatch eventsAfter(std::uint64_t id, std::uint64_t lastSeen) const {
        const auto view = battleView();
        EventBatch batch;
        batch.battleId = view.battleId;
        batch.revision = view.revision;
        if (view.revision && view.battleId == id) {
            batch.code = Error::Ok;
            batch.gap = lastSeen != 0;
        }
        return batch;
    }
    // Display name for a catalog ID, or nullopt if the catalog has no entry.
    virtual std::optional<std::string> relicName(const std::string&) const { return std::nullopt; }
    // Resolve legacy aliases to the stable ID used by saves and run state.
    virtual std::optional<std::string> canonicalRelicId(const std::string& id) const {
        if (id.empty())
            return std::nullopt;
        return id;
    }

private:
    friend class RunState;
    // Called when the owner allocates an ID, before publishing BattleInput.
    virtual void registerBattleId(std::uint64_t) {}
};

} // namespace sts
