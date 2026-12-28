#pragma once

#include "../adapters/GameData.h"
#include "../adventure/Expedition.h"
#include <array>
#include <functional>
#include <memory>

namespace sts::net {

// Slots are zero-based. Player IDs are 0/1, encounter enemies have stable IDs 2+i.
enum class RoomPhase { Offline, Connecting, Lobby, Battle };
struct RoomView {
    RoomPhase phase = RoomPhase::Offline;
    int localSlot = -1;
    bool isHost = false, peerConnected = false, extended = false, reconnecting = false;
    std::uint16_t port = 0;
    std::array<std::string, 2> characters;
    std::array<bool, 2> ready{};
};
struct CoopPlayer {
    std::string characterId;
    Unit unit;
    bool isDead = false;
    int energy = 0, drawCount = 0, discardCount = 0, exhaustCount = 0;
    std::vector<HandCard> hand;
    std::vector<std::string> relics;
};
struct CoopSnapshot {
    std::uint64_t battleId = 0, revision = 0;
    std::uint32_t seed = 0;
    int round = 1, activeSlot = 0; // -1 at settlement
    std::array<CoopPlayer, 2> players;
    Unit enemy; // first enemy, kept for existing callers
    std::optional<bool> won;
    std::vector<Unit> enemies{}; // encounter order, includes defeated enemies
    std::string enemyContentId(std::uint64_t id, int unitId) const {
        return sts::detail::lookupEnemy(battleId, enemies, id, unitId);
    }
};
struct CoopEvent {
    std::string kind;
    int source = -1, target = -1, amount = 0, absorbed = 0;
    std::string detail;
};
enum class Notice {
    RoomChanged,
    Started,
    Updated,
    Rejected,
    Ended,
    Timeout,
    Disconnected,
    Paused,
    Resumed,
    ChapterChanged
};
struct CoopNotice {
    Notice kind;
    std::uint64_t battleId = 0, revision = 0;
    Result result;
    std::vector<CoopEvent> events;
    // Started/Updated own the state paired with this batch, even across later polls.
    bool gap = false; // Replace the log (possibly empty) without replaying old effects.
    std::shared_ptr<const CoopSnapshot> snapshot{};
};
// Explicit fixed-intent encounters for deterministic sessions.
struct CoopEnemy {
    int baseHp = 17;
    std::string name = "Slime";
    // Debuff: status="strength" with signed stacks; "corrosion" with shield loss in stacks.
    std::vector<Intent> pattern{{IntentKind::Attack, 3, 2, 0, 0, {}}};
};
struct CoopEncounter {
    int baseHp = 17;
    std::string name = "Slime";
    std::vector<Intent> pattern{{IntentKind::Attack, 3, 2, 0, 0, {}}};
    // Nonempty overrides the legacy single-enemy fields above. Supports 1..4 enemies.
    std::vector<CoopEnemy> enemies{};
};
class CoopSession {
public:
    using Clock = std::function<std::uint64_t()>; // monotonic milliseconds
    explicit CoopSession(const GameData& catalog, Clock clock = {}, std::uint64_t timeoutMs = 5000);
    ~CoopSession();
    CoopSession(const CoopSession&) = delete;
    CoopSession& operator=(const CoopSession&) = delete;
    Result host(std::uint16_t port);
    Result join(const std::string& ipv4, std::uint16_t port, bool enhanced = false);
    Result reconnect();
    const Expedition& expedition() const;
    Result startExpedition(std::uint32_t seed);
    Result choose(std::uint64_t chapterId, std::uint64_t revision, Choice action, int argument = -1);
    Result selectCharacter(const std::string& id);
    Result ready(bool value);
    Result startBattle(std::uint32_t seed);
    Result startBattle(std::uint32_t seed, const CoopEncounter& encounter);
    // Client Ok means queued; host verdict arrives via poll(). Read state after polling.
    Result playCard(std::uint64_t battleId, std::uint64_t revision, std::uint64_t instance,
                    std::optional<int> targetId);
    Result endTurn(std::uint64_t battleId, std::uint64_t revision);
    const RoomView& room() const;
    const std::optional<CoopSnapshot>& snapshot() const;
    std::string enemyContentId(std::uint64_t battleId, int unitId) const;
    std::vector<CoopNotice> poll();
    void leave();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace sts::net
