#include "CoopSession.h"
#include "../adapters/CoopNetworkBridge.h"
#include "../adapters/DefaultContentSource.h"
#include "TcpClient.h"
#include "TcpServer.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <exception>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>
#include <unordered_set>

namespace sts::net {
namespace {
using Fields = std::vector<std::string>;
using U64 = std::uint64_t;
using std::to_string;
constexpr int cap = 1000000;
constexpr int firstEnemyId = 2;
constexpr int maxEnemies = 4;
struct BadMessage {};

struct Reader {
    const Fields& fields;
    std::size_t pos = 0;
    const std::string& next() {
        if (pos >= fields.size()) throw BadMessage{};
        return fields[pos++];
    }
    template<class T> T number(T lo, T hi) {
        const auto& field = next();
        T n{};
        const char* end = field.data() + field.size();
        auto r = std::from_chars(field.data(), end, n);
        if (r.ec != std::errc{} || r.ptr != end || n < lo || n > hi) throw BadMessage{};
        return n;
    }
    int integer(int low = 0, int high = cap) { return number(low, high); }
    U64 id() { return number(U64{1}, std::numeric_limits<U64>::max()); }
    std::string str(bool allowEmpty = false) {
        const auto& s = next();
        if ((!allowEmpty && s.empty()) || s.size() > 256) throw BadMessage{};
        return s;
    }
    void done() const { if (pos != fields.size()) throw BadMessage{}; }
};
Result fail(Error code, const char* why) { return {code, why}; }
void require(bool valid) { if (!valid) throw BadMessage{}; }

bool validStatusKey(const std::string& key) {
    return key == "strength" || key == "weak" ||
        key == "vulnerable" || key == "poison";
}
void validateWireUnit(const Unit& u, int expectedId) {
    if (u.id != expectedId || u.name.empty() || u.name.size() > 256 ||
        u.maxHp < 1 || u.maxHp > cap || u.hp < 0 || u.hp > u.maxHp ||
        u.block < 0 || u.block > cap || u.persistentBlock < 0 ||
        u.persistentBlock > cap || u.statuses.size() > 4)
        throw std::invalid_argument("Invalid unit for network snapshot");
    for (const auto& status : u.statuses) {
        if (!validStatusKey(status.first) ||
            status.second == 0 ||
            status.second < (status.first == "strength" ? -3 : 1) ||
            status.second > cap)
            throw std::invalid_argument("Invalid unit status for network snapshot");
    }
}
bool validWireIntent(const Intent& i) {
    if (i.damage < 0 || i.damage > cap || i.hits < 0 || i.hits > 100 ||
        i.block < 0 || i.block > cap || i.stacks < -cap || i.stacks > cap ||
        i.status.size() > 256)
        return false;

    // Validate the complete tagged-union shape, not only numeric bounds.
    // The bridge normalizes shield-loss debuffs to status="corrosion".
    switch (i.kind) {
    case IntentKind::Attack:
        return i.hits > 0 && i.block == 0 &&
            (i.stacks == 0 ? i.status.empty()
                           : i.stacks > 0 && i.status == "vulnerable");
    case IntentKind::Defend:
        return i.damage == 0 && i.hits == 0 && i.stacks == 0 && i.status.empty();
    case IntentKind::Buff:
        return i.damage == 0 && i.hits == 0 && i.block == 0 &&
            i.status == "strength" && i.stacks >= 0;
    case IntentKind::Debuff:
        if (i.damage != 0 || i.hits != 0 || i.block != 0) return false;
        if (i.status == "strength") return i.stacks <= 0;
        if (i.status == "corrosion") return i.stacks > 0;
        return (i.status == "weak" || i.status == "vulnerable" ||
                i.status == "poison") && i.stacks >= 0;
    case IntentKind::Burrow:
        return i.damage == 0 && i.hits == 0 && i.stacks == 0 && i.status.empty();
    case IntentKind::Stunned:
    case IntentKind::Unknown:
        return i.damage == 0 && i.hits == 0 && i.block == 0 &&
            i.stacks == 0 && i.status.empty();
    }
    return false;
}
void validateWireIntent(const Intent& i) {
    if (!validWireIntent(i))
        throw std::invalid_argument("Invalid enemy intent for network snapshot");
}
bool validSnapshotState(const CoopSnapshot& s) {
    bool anyPlayerAlive = false;
    bool anyEnemyAlive = false;
    for (const auto& player : s.players) {
        if (player.isDead != (player.unit.hp == 0)) return false;
        anyPlayerAlive = anyPlayerAlive || player.unit.hp > 0;
    }
    for (const auto& enemy : s.enemies)
        anyEnemyAlive = anyEnemyAlive || enemy.hp > 0;

    if (s.won.has_value()) {
        if (s.activeSlot != -1) return false;
        // The core gives defeat priority when both sides die simultaneously.
        return *s.won ? (anyPlayerAlive && !anyEnemyAlive) : !anyPlayerAlive;
    }
    return s.activeSlot >= 0 && s.activeSlot < 2 &&
        s.players[s.activeSlot].unit.hp > 0 && anyPlayerAlive && anyEnemyAlive;
}
void putUnit(Fields& f, const Unit& u) {
    f.insert(f.end(), {to_string(u.id), u.name, to_string(u.maxHp), to_string(u.hp),
             to_string(u.block), to_string(u.persistentBlock), to_string(u.statuses.size())});
    for (const auto& kv : u.statuses) f.insert(f.end(), {kv.first, to_string(kv.second)});
}
Unit readUnit(Reader& r, int id) {
    Unit u;
    u.id = r.integer(id, id);
    u.name = r.str();
    u.maxHp = r.integer(1, cap);
    u.hp = r.integer(0, u.maxHp);
    u.block = r.integer();
    u.persistentBlock = r.integer();
    for (int n = r.integer(0, 4); n > 0; --n) {
        auto key = r.str();
        require(validStatusKey(key));
        const int value = r.integer(key == "strength" ? -3 : 1, cap);
        require(value != 0 && u.statuses.emplace(key, value).second);
    }
    return u;
}
void putEnemy(Fields& f, const Unit& enemy) {
    if (!enemy.intent) throw std::invalid_argument("Enemy intent missing from network snapshot");
    validateWireIntent(*enemy.intent);
    putUnit(f,enemy);
    const auto& i = *enemy.intent;
    f.insert(f.end(), {to_string(static_cast<int>(i.kind)), to_string(i.damage),
             to_string(i.hits), to_string(i.block), to_string(i.stacks), i.status});
}
Unit readEnemy(Reader& r, int id) {
    auto enemy = readUnit(r,id);
    Intent i;
    i.kind = static_cast<IntentKind>(r.integer(0, static_cast<int>(IntentKind::Unknown)));
    i.damage = r.integer(); i.hits = r.integer(0,100);
    i.block = r.integer(); i.stacks = r.integer(-cap,cap); i.status = r.str(true);
    require(validWireIntent(i));
    enemy.intent = std::move(i);
    return enemy;
}
Fields pack(const CoopSnapshot& s) {
    if (!s.battleId || !s.revision || s.round < 1 ||
        s.activeSlot < -1 || s.activeSlot > 1 ||
        ((s.activeSlot < 0) != s.won.has_value()) ||
        s.enemies.empty() || s.enemies.size() > maxEnemies)
        throw std::invalid_argument("Invalid battle metadata for network snapshot");
    if (!validSnapshotState(s))
        throw std::invalid_argument("Inconsistent battle state for network snapshot");
    Fields f{to_string(s.battleId), to_string(s.revision), to_string(s.seed),
        to_string(s.round), to_string(s.activeSlot), s.won ? (*s.won ? "1" : "0") : "-1"};
    // Card instance IDs are allocated from one battle-wide sequence, not one
    // sequence per player. Enforce that invariant across both hands.
    std::unordered_set<U64> instances;
    for (int slot = 0; slot < 2; ++slot) {
        const auto& p = s.players[slot];
        if (p.characterId.empty() || p.characterId.size() > 256 ||
            p.energy < 0 || p.energy > cap || p.drawCount < 0 || p.drawCount > 128 ||
            p.discardCount < 0 || p.discardCount > 128 || p.exhaustCount < 0 ||
            p.exhaustCount > 128 || p.hand.size() > 10 || p.relics.size() > 16)
            throw std::invalid_argument("Invalid player for network snapshot");
        validateWireUnit(p.unit, slot);
        f.push_back(p.characterId);
        putUnit(f, p.unit);
        f.insert(f.end(), {to_string(p.energy), to_string(p.drawCount), to_string(p.discardCount),
                 to_string(p.exhaustCount), to_string(p.hand.size())});
        for (const auto& card : p.hand) {
            if (!card.instance || card.card.empty() || card.card.size() > 256 ||
                !instances.insert(card.instance).second)
                throw std::invalid_argument("Invalid hand for network snapshot");
            f.insert(f.end(), {to_string(card.instance), card.card});
        }
        for (const auto& relic : p.relics)
            if (relic.empty() || relic.size() > 256)
                throw std::invalid_argument("Invalid relic for network snapshot");
        f.push_back(to_string(p.relics.size()));
        f.insert(f.end(), p.relics.begin(), p.relics.end());
    }
    for (std::size_t i = 0; i < s.enemies.size(); ++i)
        validateWireUnit(s.enemies[i], firstEnemyId + static_cast<int>(i));
    putEnemy(f,s.enemies.front());
    if (s.enemies.size() > 1) {
        f.push_back(to_string(s.enemies.size()-1));
        for (std::size_t i=1; i<s.enemies.size(); ++i) putEnemy(f,s.enemies[i]);
    }
    return f;
}
CoopSnapshot unpack(Reader& r) {
    CoopSnapshot s;
    s.battleId = r.id();
    s.revision = r.id();
    s.seed = r.number(std::uint32_t{0}, std::numeric_limits<std::uint32_t>::max());
    s.round = r.integer(1, std::numeric_limits<int>::max());
    s.activeSlot = r.integer(-1, 1);
    const int won = r.integer(-1, 1);
    if (won >= 0) s.won = won != 0;
    require((s.activeSlot < 0) == s.won.has_value());
    // Reject duplicated IDs before the snapshot becomes actionable. IDs are
    // globally unique in Battle::nextInstanceId_, including across players.
    std::unordered_set<U64> instances;
    for (int slot = 0; slot < 2; ++slot) {
        auto& p = s.players[slot];
        p.characterId = r.str();
        p.unit = readUnit(r, slot);
        p.isDead = p.unit.hp == 0;
        p.energy = r.integer();
        p.drawCount = r.integer(0, 128);
        p.discardCount = r.integer(0, 128);
        p.exhaustCount = r.integer(0, 128);
        for (int n = r.integer(0,10); n > 0; --n) {
            const U64 instance = r.id();
            const std::string card = r.str();
            require(instances.insert(instance).second);
            p.hand.push_back({instance, card});
        }
        for (int n = r.integer(0,16); n > 0; --n) p.relics.push_back(r.str());
    }
    s.enemy = readEnemy(r,firstEnemyId);
    s.enemies.push_back(s.enemy);
    if (r.pos < r.fields.size()) {
        const int extra = r.integer(1,maxEnemies-1);
        for (int i=1; i<=extra; ++i) s.enemies.push_back(readEnemy(r,firstEnemyId+i));
    }
    r.done();
    require(validSnapshotState(s));
    return s;
}
// The session borrows the lobby catalog for its entire lifetime. Keep custom
// rosters (including fixed-encounter test decks), but never infer effects from text.
class RoomContent final : public BattleContentSource {
public:
    explicit RoomContent(const GameData& catalog) : catalog_(catalog) {}
    std::vector<Character> characters() const override { return catalog_.characters(); }
    std::optional<Card> card(const CardId& id) const override { return catalog_.card(id); }
    Pools rewardPools(const std::string& id) const override { return catalog_.rewardPools(id); }
    std::optional<std::string> relicName(const std::string& id) const override {
        return catalog_.relicName(id);
    }
    std::optional<::Card> coreCard(const CardId& id) const override { return rules_->coreCard(id); }
    std::optional<std::vector<CoreEncounterEnemy>> encounter(const BattleInput& in) const override {
        return rules_->encounter(in);
    }
private:
    const GameData& catalog_;
    const std::shared_ptr<const BattleContentSource> rules_ = makeDefaultContentSource();
};

// Shared by every host instance. A randomized process epoch also separates restarts.
U64 newBattleId() {
    static std::atomic<U64> next{[] {
        std::random_device rd;
        return ((static_cast<U64>(rd()) << 32 | rd()) >> 1) + 1;
    }()};
    return next.fetch_add(1, std::memory_order_relaxed);
}
U64 steadyMillis() {
    return static_cast<U64>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
} // namespace

struct CoopSession::Impl {
    Impl(const GameData& g, Clock c, U64 ms)
        : data(g), bridge(std::make_shared<RoomContent>(g)),
          clock(c ? std::move(c) : Clock{steadyMillis}), timeout(std::max<U64>(1,ms)) {}
    const GameData& data;
    CoopNetworkBridge bridge;
    Clock clock;
    const U64 timeout;
    RoomView room;
    // Neither a staged host revision nor an unpaired guest snapshot is observable.
    std::optional<CoopSnapshot> published, pending;
    U64 activeBattle = 0, cursor = 0;
    bool pendingStart = false, connected = false;
    bool awaitingRoomAfterBattleEnd = false;
    TcpServer server;
    TcpClient client;
    U64 lastRx = 0, lastPing = 0;
    std::vector<CoopNotice> notices;

    void notice(Notice kind, Result result = {}) {
        notices.push_back({kind, published ? published->battleId : 0,
                           published ? published->revision : 0, std::move(result), {}});
    }
    void commit(CoopSnapshot next, bool start, std::vector<CoopEvent> events, bool gap) {
        published = std::move(next);
        notices.push_back({start ? Notice::Started : Notice::Updated, published->battleId,
                           published->revision, {}, std::move(events), gap,
                           std::make_shared<const CoopSnapshot>(*published)});
    }
    void close() {
        // Tear down the transport and public room state before asking the battle
        // adapter to discard its in-memory battle. Cleanup is shared by leave(),
        // disconnect handling, and the session destructor.
        const U64 abandonedBattle = activeBattle;
        activeBattle = 0;
        server.close();
        client.close();
        room = {};
        pending.reset();
        pendingStart = false;
        awaitingRoomAfterBattleEnd = false;
        connected = false;
        lastRx = lastPing = 0;

        // Socket cleanup must not be skipped if a future battle implementation
        // throws while abandoning its state.
        if (abandonedBattle) {
            try {
                (void)bridge.abandonBattle(abandonedBattle);
            } catch (...) {
                // The session is already offline and its transport is closed.
            }
        }
    }
    void lost(Notice kind, const char* why) {
        // The previous complete publication remains available for display.
        close(); notice(kind, fail(Error::BadResult,why));
    }
    bool send(Msg type, Fields fields = {}) {
        const Message m{type, std::move(fields)};
        if (room.isHost ? server.send(m) : client.send(m)) return true;
        lost(Notice::Disconnected,"Connection closed");
        return false;
    }
    std::optional<Character> character(const std::string& id) const {
        for (const auto& ch : data.characters()) if (ch.id == id) return ch;
        return {};
    }
    bool sendRoom() {
        return !room.peerConnected || send(Msg::Room, {room.characters[0],room.characters[1],
                            to_string(room.ready[0]),to_string(room.ready[1])});
    }
    Result syncRoom() {
        if (!sendRoom()) return fail(Error::BadResult,"Connection closed");
        notice(Notice::RoomChanged);
        return {};
    }
    Result lobbyAction(int slot, Msg type, const std::string& value) {
        if (room.phase != RoomPhase::Lobby) return fail(Error::WrongPhase,"Not in lobby");
        if (type == Msg::SelectCharacter) {
            if (!character(value)) return fail(Error::BadCharacter,"Unknown character");
            if (room.characters[slot] != value) room.ready[slot] = false;
            room.characters[slot] = value;
        } else {
            if (room.characters[slot].empty()) return fail(Error::BadCharacter,"Select a character first");
            room.ready[slot] = value == "1";
        }
        return syncRoom();
    }
    Result queue(Msg m, Fields f) {
        if (!room.peerConnected) return fail(Error::WrongPhase,"Peer unavailable");
        return send(m,std::move(f)) ? Result{} : fail(Error::BadResult,"Connection closed");
    }
    Result queueLobby(Msg m, Fields f) {
        if (room.phase != RoomPhase::Lobby || awaitingRoomAfterBattleEnd)
            return fail(Error::WrongPhase,"Lobby transition is not complete");
        return queue(m,std::move(f));
    }
    Result publish(bool start) {
        auto next = bridge.snapshot();
        if (!next || next->battleId != activeBattle) {
            lost(Notice::Disconnected, "Invalid host snapshot");
            return fail(Error::BadResult, "Invalid host snapshot");
        }
        const auto& s = *next;
        auto batch = bridge.eventsAfter(s.battleId, start ? 0 : cursor);
        const auto& core = batch.core;
        if (core.code != Error::Ok || core.battleId != s.battleId || core.revision != s.revision) {
            lost(Notice::Disconnected, "Invalid host event batch");
            return fail(Error::BadResult, "Invalid host event batch");
        }
        Fields events{to_string(s.battleId), to_string(s.revision), to_string(batch.events.size())};
        for (const auto& e : batch.events)
            events.insert(events.end(), {e.kind, to_string(e.source), to_string(e.target),
                          to_string(e.amount), to_string(e.absorbed), e.detail});
        // Preserve the old fields for ordinary batches. A gap replaces the log,
        // even when no retained events remain.
        if (core.gap) events.push_back("1");

        // send() only queues. The single-threaded transport cannot pump between
        // these calls. On any failure send() closes it and discards the queue.
        if (!send(start ? Msg::StartBattle : Msg::Snapshot, pack(s)) ||
            !send(Msg::EventList, std::move(events)))
            return fail(Error::BadResult, "Connection closed");
        const bool finished = s.won.has_value();
        if (finished) {
            if (!send(Msg::BattleEnd, {to_string(s.battleId), to_string(s.revision), to_string(*s.won)}) ||
                !send(Msg::Room, {room.characters[0], room.characters[1], "0", "0"}))
                return fail(Error::BadResult, "Connection closed");
            activeBattle = 0;
            room.ready = {};
        }
        room.phase = finished ? RoomPhase::Lobby : RoomPhase::Battle;
        commit(std::move(*next), start, std::move(batch.events), core.gap);
        cursor = core.nextCursor;
        if (finished) {
            notice(Notice::Ended);
            notice(Notice::RoomChanged);
        }
        return {};
    }
    Result start(std::uint32_t seed, const std::optional<CoopEncounter>& config) {
        if (!room.isHost) return fail(Error::WrongActor, "Host only");
        if (room.phase != RoomPhase::Lobby || !room.peerConnected || !room.ready[0] || !room.ready[1])
            return fail(Error::WrongPhase, "Both players must be ready");
        for (const auto& id : room.characters)
            if (!character(id)) return fail(Error::BadCharacter, "Unknown character");

        CoopBattleInput in;
        in.battleId = newBattleId();
        in.characterIds = room.characters;
        in.seed = seed;
        // CoopBattleHost validates deck, roster, enemy and wire limits before starting.
        // Treat adapter startup and the first publication as one session transition:
        // if snapshot/event serialization throws after the core battle starts, close()
        // must still know which battle to abandon.
        try {
            auto result = config ? bridge.start(in, config) : bridge.start(in);
            if (result.code != Error::Ok) return result;
            activeBattle = in.battleId;
            return publish(true);
        } catch (const std::exception&) {
            activeBattle = in.battleId;
            lost(Notice::Disconnected, "Battle startup or publication failed");
            return fail(Error::BadResult, "Battle startup or publication failed");
        } catch (...) {
            activeBattle = in.battleId;
            lost(Notice::Disconnected, "Battle startup or publication failed");
            return fail(Error::BadResult, "Battle startup or publication failed");
        }
    }
    Result act(int slot, Msg kind, U64 id, U64 rev, U64 instance, std::optional<int> target) {
        if (!published || id != published->battleId || rev != published->revision || published->won)
            return fail(Error::Stale, "Stale battle or revision");
        if (!room.isHost || !room.peerConnected || room.phase != RoomPhase::Battle)
            return fail(Error::WrongPhase, "Not in battle");
        if (slot != published->activeSlot || published->players[slot].isDead)
            return fail(Error::WrongActor, "Not your turn");
        try {
            const auto result = kind == Msg::PlayCard ? bridge.playCard(slot, id, rev, instance, target)
                                                      : bridge.endTurn(slot, id, rev);
            if (result.code != Error::Ok) return result;
            return publish(false);
        } catch (const std::exception&) {
            lost(Notice::Disconnected, "Battle action or publication failed");
            return fail(Error::BadResult, "Battle action or publication failed");
        } catch (...) {
            lost(Notice::Disconnected, "Battle action or publication failed");
            return fail(Error::BadResult, "Battle action or publication failed");
        }
    }
    Result local(Msg kind,U64 id,U64 rev,U64 instance,std::optional<int> target) {
        if (target && *target < 0) return fail(Error::BadTarget,"Invalid target");
        if (room.isHost) {
            auto result = act(0,kind,id,rev,instance,target);
            if (result.code != Error::Ok && room.phase != RoomPhase::Offline) notice(Notice::Rejected,result);
            return result;
        }
        if (room.phase != RoomPhase::Battle)
            return fail(Error::WrongPhase,"Not in battle");
        if (!published || published->won || id != published->battleId || rev != published->revision)
            return fail(Error::Stale,"Stale battle or revision");
        Fields f{to_string(id),to_string(rev)};
        if (kind == Msg::PlayCard) f.insert(f.end(),{to_string(instance),to_string(target.value_or(-1))});
        return queue(kind,std::move(f));
    }

    void onHost(const Message& m, Reader& r) {
        if (m.type == Msg::Hello) {
            require(!room.peerConnected); r.str(); r.done();
            room.peerConnected = true; syncRoom(); return;
        }
        require(room.peerConnected);
        Result result;
        // Rejection metadata identifies the request, not whatever battle happens
        // to be current when the request is finally processed.
        U64 rejectedBattleId = published ? published->battleId : 0;
        U64 rejectedRevision = published ? published->revision : 0;
        if (m.type == Msg::SelectCharacter || m.type == Msg::Ready) {
            const auto value = m.type == Msg::Ready ? to_string(r.integer(0,1)) : r.str();
            r.done(); result = lobbyAction(1,m.type,value);
        } else {
            require(m.type == Msg::PlayCard || m.type == Msg::EndTurn);
            const U64 id = r.number(U64{0},std::numeric_limits<U64>::max());
            const U64 rev = r.number(U64{0},std::numeric_limits<U64>::max());
            rejectedBattleId = id;
            rejectedRevision = rev;
            U64 instance = 0; std::optional<int> target;
            if (m.type == Msg::PlayCard) {
                instance = r.number(U64{0},std::numeric_limits<U64>::max());
                const int n = r.integer(std::numeric_limits<int>::min(),std::numeric_limits<int>::max());
                if (n != -1) target = n;
            }
            r.done(); result = act(1,m.type,id,rev,instance,target);
        }
        if (result.code != Error::Ok && room.peerConnected)
            send(Msg::ActionRejected,{to_string(static_cast<int>(result.code)),result.message,
                to_string(rejectedBattleId),to_string(rejectedRevision)});
    }
    void validateSnapshotContent(const CoopSnapshot& snapshot) const {
        // Defense in depth: decoded snapshots and locally constructed states
        // must obey the same battle-wide card identity invariant.
        std::unordered_set<U64> instances;
        for (const auto& player : snapshot.players) {
            const auto selected = character(player.characterId);
            require(selected.has_value());
            require(player.unit.name == selected->name &&
                    player.unit.maxHp == selected->maxHp);
            // Every card remains in exactly one pile throughout a battle.
            const auto cardsInPiles = player.hand.size() +
                static_cast<std::size_t>(player.drawCount) +
                static_cast<std::size_t>(player.discardCount) +
                static_cast<std::size_t>(player.exhaustCount);
            require(cardsInPiles == selected->deck.size());
            // CoopBattleHost publishes the complete equipped loadout in its
            // original order. A peer cannot silently remove, add, or reorder relics.
            require(player.relics == selected->relics);

            for (const auto& handCard : player.hand) {
                const auto definition = data.card(handCard.card);
                require(definition.has_value() && definition->id == handCard.card);
                // Common cards and cards owned by this character are legal in
                // the shared deck; another character's exclusive cards are not.
                require(definition->pool == "common" ||
                        definition->pool == player.characterId);
                require(instances.insert(handCard.instance).second);
            }
        }
    }
    void onGuest(Msg type,Reader& r) {
        if (type == Msg::Room) {
            require(!pending && room.phase != RoomPhase::Battle);
            std::array<std::string,2> ids{r.str(true),r.str(true)};
            std::array<bool,2> ready{r.integer(0,1)!=0,r.integer(0,1)!=0};
            r.done();
            // Validate authoritative lobby state before exposing it to UI code.
            // Empty slots are valid only while unready; IDs must exist locally.
            for (int slot = 0; slot < 2; ++slot) {
                require(ids[slot].empty() || character(ids[slot]).has_value());
                require(!ready[slot] || !ids[slot].empty());
            }
            if (awaitingRoomAfterBattleEnd) {
                // BattleEnd is not the complete lobby transition. Require the
                // authoritative post-battle roster reset before another start.
                require(!ready[0] && !ready[1] && published &&
                        ids[0] == published->players[0].characterId &&
                        ids[1] == published->players[1].characterId);
                awaitingRoomAfterBattleEnd = false;
            }
            room.characters = std::move(ids); room.ready = ready;
            room.phase = RoomPhase::Lobby; room.peerConnected = true;
            notice(Notice::RoomChanged); return;
        }
        require(room.peerConnected);
        if (type == Msg::StartBattle || type == Msg::Snapshot) {
            require(!pending);
            auto next = unpack(r);
            validateSnapshotContent(next);
            const bool start = type == Msg::StartBattle;
            if (start) {
                require(room.phase == RoomPhase::Lobby && !awaitingRoomAfterBattleEnd && next.revision == 1 &&
                        (!published || next.battleId > published->battleId));
                // The room roster is the authority for the player identities in
                // the first snapshot; do not let a peer switch characters only
                // inside the battle payload.
                require(next.players[0].characterId == room.characters[0] &&
                        next.players[1].characterId == room.characters[1]);
            } else {
                require(room.phase == RoomPhase::Battle && published && !published->won &&
                        next.battleId == published->battleId &&
                        next.revision > published->revision);
                // A later snapshot may update combat state, never the roster.
                require(next.players[0].characterId == published->players[0].characterId &&
                        next.players[1].characterId == published->players[1].characterId);
            }
            pending = std::move(next); pendingStart = start; return;
        }
        if (type == Msg::EventList) {
            require(pending && r.id() == pending->battleId && r.id() == pending->revision);
            std::vector<CoopEvent> batch;
            const int maxId = pending->enemies.back().id;
            int outcomeEvents = 0;
            bool sawVictory = false;
            bool sawOutcome = false;
            bool sawRevive = false;
            std::array<bool, 2> revivedPlayers{};
            for (int n=r.integer(0,256); n>0; --n) {
                CoopEvent e{r.str(),r.integer(-1,maxId),r.integer(-1,maxId),
                            r.integer(-cap,cap),r.integer(0,2*cap),r.str(true)};
                // The core emits victory/defeat as its final event. The bridge
                // may append only the post-victory revive presentation events.
                require(!sawOutcome || (sawVictory && e.kind == "revive"));
                require(!sawRevive || e.kind == "revive");
                const bool knownKind =
                    e.kind == "card" || e.kind == "damage" || e.kind == "poison" ||
                    e.kind == "block_loss" || e.kind == "block" || e.kind == "debuff" ||
                    e.kind == "status" || e.kind == "status_tick" || e.kind == "turn" ||
                    e.kind == "turn_end" || e.kind == "chain" || e.kind == "down" ||
                    e.kind == "relic" || e.kind == "power" || e.kind == "heal" ||
                    e.kind == "victory" || e.kind == "defeat" || e.kind == "system" ||
                    e.kind == "revive";
                require(knownKind);
                // Event IDs use the same stable namespace as snapshots:
                // players 0..1, enemies 2..maxId, and -1 only for "no unit".
                const auto validUnit = [&](int id) { return id >= 0 && id <= maxId; };
                if (e.kind == "card" || e.kind == "chain" ||
                    e.kind == "relic" || e.kind == "power")
                    require(e.source >= 0 && e.source <= 1);
                if (e.kind == "turn" || e.kind == "turn_end")
                    require(validUnit(e.source) && e.target == -1);
                if (e.kind == "damage" || e.kind == "poison" ||
                    e.kind == "block" || e.kind == "block_loss" ||
                    e.kind == "debuff" || e.kind == "status" ||
                    e.kind == "status_tick" || e.kind == "down" ||
                    e.kind == "heal")
                    require(validUnit(e.target));
                if (e.kind == "poison") require(e.source == -1);
                require(e.amount >= 0 || (e.kind == "debuff" && e.detail == "strength"));
                // Outcome/revival events must agree with the exact snapshot paired
                // with this batch; otherwise a stale log could contradict combat state.
                if (e.kind == "victory" || e.kind == "defeat") {
                    ++outcomeEvents;
                    require(!sawOutcome && outcomeEvents == 1 && e.source == -1 && e.target == -1 &&
                            e.amount == 0 && e.absorbed == 0);
                    if (e.kind == "victory") {
                        require(pending->won == std::optional<bool>(true));
                        sawVictory = true;
                    } else {
                        require(pending->won == std::optional<bool>(false));
                    }
                    sawOutcome = true;
                }
                if (e.kind == "revive") {
                    require(pending->won == std::optional<bool>(true) && sawVictory &&
                            e.source >= 0 && e.source <= 1 && e.target == e.source);
                    // The adapter serializes post-battle playerHp into the
                    // terminal snapshot. A revived player therefore has the same
                    // positive HP in both the snapshot and this presentation event.
                    const auto& revived = pending->players[e.source].unit;
                    require(!pending->players[e.source].isDead &&
                            revived.hp == e.amount &&
                            e.amount == (std::max)(1, revived.maxHp / 2) &&
                            e.absorbed == 0 && e.detail.empty() &&
                            !revivedPlayers[e.source]);
                    revivedPlayers[e.source] = true;
                    sawRevive = true;
                }
                // Only direct damage events carry shield absorption metadata.
                require(e.kind == "damage" || e.absorbed == 0);
                batch.push_back(std::move(e));
            }
            const bool gap = r.pos < r.fields.size() && r.integer(0,1) != 0;
            r.done();
            // A terminal snapshot must carry its matching outcome event unless
            // the host explicitly reports an event-log gap. Without this check,
            // an empty ordinary batch could silently skip victory/defeat UI.
            require(gap || !pending->won.has_value() || outcomeEvents == 1);
            // A gap invalidates the retained event suffix. Never accept a
            // non-empty batch here: consumers must replace state from snapshot.
            require(!gap || batch.empty());
            require(pendingStart || gap || pending->revision == published->revision + 1);
            room.phase = RoomPhase::Battle;
            commit(std::move(*pending), pendingStart, std::move(batch), gap);
            pending.reset();
            return;
        }
        if (type == Msg::BattleEnd) {
            require(room.phase == RoomPhase::Battle && !pending && published && published->won.has_value());
            require(r.id() == published->battleId && r.id() == published->revision &&
                    (r.integer(0,1)!=0) == *published->won);
            r.done(); room.phase = RoomPhase::Lobby; room.ready = {};
            awaitingRoomAfterBattleEnd = true;
            notice(Notice::Ended); return;
        }
        require(!pending && type == Msg::ActionRejected);
        const auto code = static_cast<Error>(r.integer(1,static_cast<int>(Error::BadResult)));
        auto why = r.str();
        const auto id = r.number(U64{0},std::numeric_limits<U64>::max());
        const auto rev = r.number(U64{0},std::numeric_limits<U64>::max());
        r.done();
        // TCP preserves order, but a delayed rejection can still refer to an
        // earlier battle (for example, a buffered request processed after restart).
        // Do not surface that old verdict as if it belonged to the active battle.
        if (published && id != published->battleId) return;
        if (!published && id != 0) return;
        notices.push_back({Notice::Rejected,id,rev,{code,std::move(why)},{}});
    }
    void tick() {
        if (room.phase == RoomPhase::Offline) return;
        try {
            std::vector<Message> incoming;
            const Link link = room.isHost ? server.poll(incoming) : client.poll(incoming);
            const U64 now = clock();
            // Clock is contractually monotonic. Guard before unsigned subtraction:
            // a regressing injected/platform clock must close the session, not
            // turn elapsed-time checks into a huge wrapped duration.
            if (now < lastRx || now < lastPing)
                throw std::runtime_error("Session clock moved backwards");
            if (link == Link::Connected && !connected) {
                lastRx = lastPing = now; connected = true;
                if (!room.isHost && !send(Msg::Hello,{"Player 2"})) return;
            }
            for (const auto& m : incoming) {
                Reader r{m.fields};
                if (m.type == Msg::Ping || m.type == Msg::Pong) {
                    r.done(); require(room.peerConnected);
                    if (m.type == Msg::Ping && !send(Msg::Pong)) return;
                } else if (room.isHost) onHost(m,r);
                else onGuest(m.type,r);
                if (room.phase == RoomPhase::Offline) return;
                lastRx = now;
            }
            if (link == Link::Closed || link == Link::Error) {
                lost(Notice::Disconnected,"Peer disconnected"); return;
            }
            if (!connected && room.isHost) return; // empty listening room has no peer deadline
            if (now-lastRx >= timeout) {
                lost(Notice::Timeout,u8"\u5bf9\u65b9\u8fde\u63a5\u8d85\u65f6"); return;
            }
            if (room.peerConnected && now-lastPing >= std::max<U64>(1,timeout/3)) {
                lastPing = now; send(Msg::Ping);
            }
        } catch (const BadMessage&) {
            lost(Notice::Disconnected,"Invalid peer message");
        } catch (const std::exception&) {
            // Polling, injected clocks and adapter callbacks are external
            // failure boundaries too; never leave a half-live session behind.
            lost(Notice::Disconnected,"Session update failed");
        } catch (...) {
            lost(Notice::Disconnected,"Session update failed");
        }
    }
};

CoopSession::CoopSession(const GameData& data,Clock clock,U64 timeoutMs)
    : impl_(std::make_unique<Impl>(data,std::move(clock),timeoutMs)) {}
CoopSession::~CoopSession() { impl_->close(); }
Result CoopSession::host(std::uint16_t port) {
    leave(); auto& s = *impl_;
    if (!s.server.listen(port)) return fail(Error::BadResult,"Cannot listen on port");
    s.room.isHost = true; s.room.localSlot = 0; s.room.phase = RoomPhase::Lobby;
    s.room.port = s.server.port(); return {};
}
Result CoopSession::join(const std::string& ipv4,std::uint16_t port) {
    leave(); auto& s = *impl_;
    if (!s.client.connect(ipv4,port)) return fail(Error::BadResult,"Cannot connect");
    s.room.localSlot = 1; s.room.port = port; s.room.phase = RoomPhase::Connecting;
    try {
        s.lastRx = s.lastPing = s.clock();
    } catch (...) {
        s.close();
        return fail(Error::BadResult,"Session initialization failed");
    }
    return {};
}
Result CoopSession::selectCharacter(const std::string& id) {
    auto& s = *impl_;
    if (id.empty() || id.size()>256 || !s.character(id)) return fail(Error::BadCharacter,"Unknown character");
    return s.room.isHost ? s.lobbyAction(0,Msg::SelectCharacter,id) : s.queueLobby(Msg::SelectCharacter,{id});
}
Result CoopSession::ready(bool value) {
    auto& s = *impl_;
    return s.room.isHost ? s.lobbyAction(0,Msg::Ready,to_string(value)) : s.queueLobby(Msg::Ready,{to_string(value)});
}
Result CoopSession::startBattle(std::uint32_t seed) {
    return impl_->start(seed, std::nullopt);
}
Result CoopSession::startBattle(std::uint32_t seed,const CoopEncounter& encounter) {
    return impl_->start(seed,encounter);
}
Result CoopSession::playCard(U64 id,U64 rev,U64 instance,std::optional<int> target) {
    return impl_->local(Msg::PlayCard,id,rev,instance,target);
}
Result CoopSession::endTurn(U64 id,U64 rev) { return impl_->local(Msg::EndTurn,id,rev,0,{}); }
const RoomView& CoopSession::room() const { return impl_->room; }
const std::optional<CoopSnapshot>& CoopSession::snapshot() const { return impl_->published; }
std::vector<CoopNotice> CoopSession::poll() {
    impl_->tick();
    std::vector<CoopNotice> out; out.swap(impl_->notices); return out;
}
void CoopSession::leave() {
    impl_->close(); impl_->published.reset(); impl_->cursor = 0; impl_->notices.clear();
}
} // namespace sts::net