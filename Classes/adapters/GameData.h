#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sts {

enum class NodeKind { Start, Fight, Elite, Chest, Rest, Boss };
using CardId = std::string;
struct Pools { std::vector<CardId> common, exclusive; };

enum class Error { Ok, BadCharacter, WrongPhase, Unreachable, Stale, NotOffered,
                   WrongActor, BadCard, LowEnergy, BadTarget, BadResult };
struct Result { Error code = Error::Ok; std::string message; };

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
};
struct HandCard { std::uint64_t instance; CardId card; };
struct BattleView {
    std::uint64_t battleId = 0, revision = 0;
    int turn = 0, energy = 0;
    bool playerTurn = false;
    Unit player;
    std::vector<Unit> enemies;
    std::vector<HandCard> hand;
    int drawCount = 0, discardCount = 0, exhaustCount = 0;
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
};
struct BattleResult { std::uint64_t battleId; bool won; int hp; };

class GameData {
public:
    virtual ~GameData() = default;
    virtual std::vector<Character> characters() const = 0;
    virtual std::optional<Card> card(const CardId&) const = 0;
    virtual Pools rewardPools(const std::string& characterId) const = 0;

    // Use a fresh battleId for each encounter during this adapter's lifetime.
    // Replaying identical active input is idempotent; a completed ID is stale.
    virtual Result beginBattle(const BattleInput&) = 0;
    virtual BattleView battleView() const = 0;
    virtual Result playCard(std::uint64_t battleId, std::uint64_t revision,
                            std::uint64_t instance, std::optional<int> targetId) = 0;
    virtual Result endTurn(std::uint64_t battleId, std::uint64_t revision) = 0;
    virtual std::optional<BattleResult> outcome() const = 0;
};

} // namespace sts
