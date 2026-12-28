#include "CoopSession.h"
#include "../adapters/CoopNetworkBridge.h"
#include "../adapters/DefaultContentSource.h"
#include "TcpClient.h"
#include "TcpServer.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <limits>
#include <random>
#include <utility>

namespace sts::net {
namespace {
using Fields = std::vector<std::string>;
using U64 = std::uint64_t;
using std::to_string;
constexpr int cap = 1000000;
static_assert(maxBaseDamage == cap);
constexpr int firstEnemyId = 2;
constexpr int maxEnemies = 4;
// Legacy hosts read and discard exactly one nonempty Hello string. Legacy
// guests reject any trailing snapshot fields. Require an exact capability.
constexpr char contentHello[] = "Player 2|enemyContentId/1";
constexpr char chapterHello[] = "Player 2|expedition/1";
constexpr char contentMarker[] = "enemyContentId/1";
constexpr std::size_t maxStringBytes = 256;
bool signedStrength(const Intent& i) {
    return i.kind == IntentKind::Debuff && i.status == "strength";
}
struct BadMessage {};

struct Reader {
    const Fields& fields;
    std::size_t pos = 0;
    const std::string& next() {
        if (pos >= fields.size())
            throw BadMessage{};
        return fields[pos++];
    }
    template <class T> T number(T lo, T hi) {
        const auto& field = next();
        T n{};
        const char* end = field.data() + field.size();
        auto r = std::from_chars(field.data(), end, n);
        if (r.ec != std::errc{} || r.ptr != end || n < lo || n > hi)
            throw BadMessage{};
        return n;
    }
    int integer(int low = 0, int high = cap) { return number(low, high); }
    U64 id() { return number(U64{1}, std::numeric_limits<U64>::max()); }
    std::string str(bool allowEmpty = false) {
        const auto& s = next();
        if ((!allowEmpty && s.empty()) || s.size() > maxStringBytes)
            throw BadMessage{};
        return s;
    }
    void done() const {
        if (pos != fields.size())
            throw BadMessage{};
    }
};
Result fail(Error code, const char* why) {
    return {code, why};
}
void require(bool valid) {
    if (!valid)
        throw BadMessage{};
}

void putUnit(Fields& f, const Unit& u) {
    f.insert(f.end(), {to_string(u.id), u.name, to_string(u.maxHp), to_string(u.hp), to_string(u.block),
                       to_string(u.persistentBlock), to_string(u.statuses.size())});
    for (const auto& kv : u.statuses)
        f.insert(f.end(), {kv.first, to_string(kv.second)});
}
Unit readUnit(Reader& r, int id) {
    Unit u;
    u.id = r.integer(id, id);
    u.name = r.str();
    u.maxHp = r.integer(1, cap);
    u.hp = r.integer(0, u.maxHp);
    u.block = r.integer();
    u.persistentBlock = r.integer();
    for (int n = r.integer(0, 512); n > 0; --n) {
        auto key = r.str();
        require(u.statuses.emplace(key, r.integer(key == "strength" ? -3 : 0, cap)).second);
    }
    return u;
}
void putEnemy(Fields& f, const Unit& enemy) {
    putUnit(f, enemy);
    const auto& i = enemy.intent.value();
    f.insert(f.end(), {to_string(static_cast<int>(i.kind)), to_string(i.damage), to_string(i.hits),
                       to_string(i.block), to_string(i.stacks), i.status});
}
Unit readEnemy(Reader& r, int id) {
    auto enemy = readUnit(r, id);
    Intent i;
    i.kind = static_cast<IntentKind>(r.integer(0, static_cast<int>(IntentKind::Unknown)));
    i.damage = r.integer();
    i.hits = r.integer(i.kind == IntentKind::Attack ? 1 : 0, maxAttackHits);
    i.block = r.integer();
    i.stacks = r.integer(-cap, cap);
    i.status = r.str(true);
    require(i.stacks >= 0 || signedStrength(i));
    enemy.intent = std::move(i);
    return enemy;
}
Fields pack(const CoopSnapshot& s, bool sendContentIds) {
    Fields f{to_string(s.battleId), to_string(s.revision),   to_string(s.seed),
             to_string(s.round),    to_string(s.activeSlot), s.won ? (*s.won ? "1" : "0") : "-1"};
    for (const auto& p : s.players) {
        f.push_back(p.characterId);
        putUnit(f, p.unit);
        f.insert(f.end(), {to_string(p.energy), to_string(p.drawCount), to_string(p.discardCount),
                           to_string(p.exhaustCount), to_string(p.hand.size())});
        for (const auto& c : p.hand)
            f.insert(f.end(), {to_string(c.instance), c.card});
        f.push_back(to_string(p.relics.size()));
        f.insert(f.end(), p.relics.begin(), p.relics.end());
    }
    putEnemy(f, s.enemies.front());
    if (s.enemies.size() > 1) {
        f.push_back(to_string(s.enemies.size() - 1));
        for (std::size_t i = 1; i < s.enemies.size(); ++i)
            putEnemy(f, s.enemies[i]);
    }
    if (sendContentIds && std::any_of(s.enemies.begin(), s.enemies.end(),
                                      [](const Unit& u) { return !u.enemyContentId.empty(); })) {
        f.emplace_back(contentMarker);
        for (const auto& u : s.enemies) {
            // Unrepresentable optional metadata must not prevent a battle.
            f.push_back(u.enemyContentId.size() <= maxStringBytes ? u.enemyContentId : std::string{});
        }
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
    if (won >= 0)
        s.won = won != 0;
    require((s.activeSlot < 0) == s.won.has_value());
    for (int slot = 0; slot < 2; ++slot) {
        auto& p = s.players[slot];
        p.characterId = r.str();
        p.unit = readUnit(r, slot);
        p.isDead = p.unit.hp == 0;
        p.energy = r.integer();
        p.drawCount = r.integer(0, 128);
        p.discardCount = r.integer(0, 128);
        p.exhaustCount = r.integer(0, 128);
        for (int n = r.integer(0, 10); n > 0; --n)
            p.hand.push_back({r.id(), r.str()});
        for (int n = r.integer(0, 16); n > 0; --n)
            p.relics.push_back(r.str());
    }
    s.enemies.push_back(readEnemy(r, firstEnemyId));
    if (r.pos < r.fields.size() && r.fields[r.pos] != contentMarker) {
        const int extra = r.integer(1, maxEnemies - 1);
        for (int i = 1; i <= extra; ++i)
            s.enemies.push_back(readEnemy(r, firstEnemyId + i));
    }
    if (r.pos < r.fields.size()) {
        require(r.next() == contentMarker);
        for (auto& u : s.enemies)
            u.enemyContentId = r.str(true);
    }
    r.done();
    s.enemy = s.enemies.front();
    return s;
}

struct EventList {
    std::vector<CoopEvent> events;
    bool gap = false;
};

// The host preflights exactly the bytes the guest will parse. Keep field
// limits and revision pairing in one implementation for both directions.
EventList unpackEvents(Reader& r, const CoopSnapshot& state, bool start,
                       const std::optional<CoopSnapshot>& previous) {
    require(r.id() == state.battleId && r.id() == state.revision);
    EventList batch;
    const int maxId = state.enemies.back().id;
    for (int n = r.integer(0, 256); n > 0; --n) {
        CoopEvent e{r.str(),
                    r.integer(-1, maxId),
                    r.integer(-1, maxId),
                    r.integer(-cap, cap),
                    r.integer(0, 2 * cap),
                    r.str(true)};
        require(e.amount >= 0 || (e.kind == "debuff" && e.detail == "strength"));
        batch.events.push_back(std::move(e));
    }
    batch.gap = r.pos < r.fields.size() && r.integer(0, 1) != 0;
    r.done();
    require(start || batch.gap || (previous && state.revision == previous->revision + 1));
    return batch;
}
// The session borrows the lobby catalog for its entire lifetime. Keep custom
// rosters (including fixed-encounter test decks), but never infer effects from text.
class RoomContent final : public BattleContentSource {
public:
    explicit RoomContent(const GameData& catalog) : catalog_(catalog), rules_(catalog.battleContent()) {
        if (!rules_)
            rules_ = makeDefaultContentSource();
    }
    const ::BattleCatalog* battleCatalog() const override { return rules_->battleCatalog(); }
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
    std::shared_ptr<const BattleContentSource> rules_;
};

// Shared by every host instance. A randomized process epoch also separates restarts.
U64 newBattleId() {
    static std::atomic<U64> next{[] {
        std::random_device rd;
        return ((static_cast<U64>(rd()) << 32 | rd()) >> 1) + 1;
    }()};
    return next.fetch_add(1, std::memory_order_relaxed);
}
std::string newTicket() {
    std::string token;
    std::random_device rd;
    for (int i = 0; i < 32; ++i)
        token += "0123456789abcdef"[rd() & 15u];
    return token;
}

Fields chapterFields(const Expedition& e) {
    Fields out{to_string(static_cast<int>(e.stage))};
    if (!e.active())
        return out;
    out.insert(out.end(), {to_string(e.id), to_string(e.revision), to_string(e.seed), to_string(e.node)});
    for (const auto& p : e.players) {
        out.insert(out.end(), {to_string(p.hp), to_string(p.maxHp), to_string(p.done), to_string(p.stock[0]),
                               to_string(p.stock[1])});
        for (const auto* list : {&p.deck, &p.relics, &p.offers}) {
            out.push_back(to_string(list->size()));
            out.insert(out.end(), list->begin(), list->end());
        }
    }
    return out;
}
Expedition readChapter(Reader& r) {
    Expedition e;
    e.stage = static_cast<Stop>(r.integer(0, static_cast<int>(Stop::Lost)));
    if (!e.active())
        return e;
    e.id = r.id();
    e.revision = r.id();
    e.seed = r.number(std::uint32_t{0}, std::numeric_limits<std::uint32_t>::max());
    e.node = r.integer(0, 26);
    const auto kind = MapGenerator::generate(e.seed)[e.node].kind;
    require((e.stage == Stop::Route && e.node < 26) || (e.stage == Stop::Chest && kind == NodeKind::Chest) ||
            (e.stage == Stop::Camp && kind == NodeKind::Rest) ||
            (e.stage == Stop::Won && kind == NodeKind::Boss) ||
            ((e.stage == Stop::Battle || e.stage == Stop::Lost || e.stage == Stop::Reward) &&
             (kind == NodeKind::Fight || kind == NodeKind::Elite ||
              (kind == NodeKind::Boss && e.stage != Stop::Reward))));
    for (auto& p : e.players) {
        p.hp = r.integer(e.stage == Stop::Lost ? 0 : 1);
        p.maxHp = r.integer(std::max(1, p.hp));
        p.done = r.integer(0, 1) != 0;
        require(!p.done || (e.stage != Stop::Route && e.stage != Stop::Battle));
        p.stock = {r.integer(0, 2), r.integer(0, 2)};
        auto list = [&](std::vector<std::string>& v, int low, int high) {
            for (int n = r.integer(low, high); n > 0; --n)
                v.push_back(r.str());
        };
        list(p.deck, 1, 128);
        list(p.relics, 0, 16);
        list(p.offers, 0, p.done ? 0 : e.stage == Stop::Chest ? 1 : e.stage == Stop::Reward ? 3 : 0);
    }
    require(!e.players[0].done || !e.players[1].done);
    return e;
}
U64 steadyMillis() {
    return static_cast<U64>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count());
}
} // namespace

struct CoopSession::Impl {
    Impl(const GameData& g, Clock c, U64 ms)
        : data(g), bridge(std::make_shared<RoomContent>(g)), clock(c ? std::move(c) : Clock{steadyMillis}),
          timeout(std::max<U64>(1, ms)) {}
    const GameData& data;
    CoopNetworkBridge bridge;
    Clock clock;
    const U64 timeout;
    RoomView room;
    Expedition chapter;
    std::string ticket, address;
    bool requested = false;
    U64 deadline = 0, retryAt = 0, attemptAt = 0;
    // Neither a staged host revision nor an unpaired guest snapshot is observable.
    std::optional<CoopSnapshot> published, pending;
    U64 activeBattle = 0, cursor = 0;
    bool pendingStart = false, connected = false;
    bool peerReadsContentIds = false;
    TcpServer server;
    TcpClient client;
    U64 lastRx = 0, lastPing = 0;
    std::vector<CoopNotice> notices;

    void notice(Notice kind, Result result = {}) {
        notices.push_back({kind,
                           published ? published->battleId : 0,
                           published ? published->revision : 0,
                           std::move(result),
                           {}});
    }
    void commit(CoopSnapshot next, bool start, std::vector<CoopEvent> events, bool gap) {
        published = std::move(next);
        notices.push_back({start ? Notice::Started : Notice::Updated,
                           published->battleId,
                           published->revision,
                           {},
                           std::move(events),
                           gap,
                           std::make_shared<const CoopSnapshot>(*published)});
    }
    void close() {
        if (activeBattle)
            bridge.abandonBattle(activeBattle);
        activeBattle = 0;
        server.close();
        client.close();
        room = {};
        chapter = {};
        ticket.clear();
        address.clear();
        requested = false;
        deadline = retryAt = attemptAt = 0;
        pending.reset();
        connected = false;
        peerReadsContentIds = false;
    }
    void lost(Notice kind, const char* why) {
        // The previous complete publication remains available for display.
        close();
        notice(kind, fail(Error::BadResult, why));
    }
    bool send(Msg type, Fields fields = {}) {
        const Message m{type, std::move(fields)};
        if (room.isHost ? server.send(m) : client.send(m))
            return true;
        lost(Notice::Disconnected, "Connection closed");
        return false;
    }
    std::optional<Character> character(const std::string& id) const {
        for (const auto& ch : data.characters())
            if (ch.id == id)
                return ch;
        return {};
    }
    bool sendRoom() {
        return !room.peerConnected || send(Msg::Room, {room.characters[0], room.characters[1],
                                                       to_string(room.ready[0]), to_string(room.ready[1])});
    }
    Result syncRoom() {
        if (!sendRoom())
            return fail(Error::BadResult, "Connection closed");
        notice(Notice::RoomChanged);
        return {};
    }
    Result lobbyAction(int slot, Msg type, const std::string& value) {
        if (room.phase != RoomPhase::Lobby || room.reconnecting || chapter.active())
            return fail(Error::WrongPhase, "Not in lobby");
        if (type == Msg::SelectCharacter) {
            if (!character(value))
                return fail(Error::BadCharacter, "Unknown character");
            if (room.characters[slot] != value)
                room.ready[slot] = false;
            room.characters[slot] = value;
        } else {
            if (room.characters[slot].empty())
                return fail(Error::BadCharacter, "Select a character first");
            room.ready[slot] = value == "1";
        }
        return syncRoom();
    }
    Result queue(Msg m, Fields f) {
        if (!room.peerConnected)
            return fail(Error::WrongPhase, "Peer unavailable");
        return send(m, std::move(f)) ? Result{} : fail(Error::BadResult, "Connection closed");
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
        if (core.gap)
            events.push_back("1");

        auto state = pack(s, peerReadsContentIds);
        try {
            // Check the resolved HP, post-action totals and every paired event
            // before queuing either frame, even for an unextended legacy peer.
            Reader snapshotReader{state}, eventReader{events};
            const auto decoded = unpack(snapshotReader);
            unpackEvents(eventReader, decoded, start, published);
        } catch (const BadMessage&) {
            // The core may already have consumed an action. Abandon it and
            // retain the last complete publication/cursor; never resume it.
            lost(Notice::Disconnected, "Battle batch exceeds protocol limits");
            return fail(Error::BadResult, "Battle batch exceeds protocol limits");
        }

        // send() only queues. The single-threaded transport cannot pump between
        // these calls. On any failure send() closes it and discards the queue.
        if (!send(start ? Msg::StartBattle : Msg::Snapshot, std::move(state)) ||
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
            if (chapter.active()) {
                const auto outcome = bridge.outcome();
                auto result = outcome ? chapter.settle(data, *published->won, outcome->hp)
                                      : fail(Error::BadResult, "Missing outcome");
                if (result.code != Error::Ok || !syncChapter()) {
                    lost(Notice::Disconnected, "Chapter settlement failed");
                    return fail(Error::BadResult, "Chapter settlement failed");
                }
            }
            notice(Notice::Ended);
            notice(Notice::RoomChanged);
        }
        return {};
    }
    bool syncChapter() {
        if (!send(Msg::Chapter, chapterFields(chapter)))
            return false;
        notice(Notice::ChapterChanged);
        return true;
    }
    Result launch(std::uint32_t seed) {
        if (!room.isHost)
            return fail(Error::WrongActor, "由房主发起");
        if (!room.extended || !room.peerConnected || room.phase != RoomPhase::Lobby || !room.ready[0] ||
            !room.ready[1] || chapter.active())
            return fail(Error::WrongPhase, "需双方使用新版并准备");
        const auto a = character(room.characters[0]), b = character(room.characters[1]);
        if (!a || !b)
            return fail(Error::BadCharacter, "角色无效");
        auto result = chapter.begin(newBattleId(), seed, {*a, *b});
        if (result.code == Error::Ok && !syncChapter())
            return fail(Error::BadResult, "连接已关闭");
        return result;
    }
    Result decide(int slot, U64 number, U64 revision, Choice action, int arg) {
        if (!room.extended || !room.peerConnected || room.phase != RoomPhase::Lobby)
            return fail(Error::WrongPhase, "当前无法操作");
        auto next = chapter;
        auto result = next.choose(slot, number, revision, action, arg);
        if (result.code != Error::Ok)
            return result;
        const bool fight = next.stage == Stop::Battle;
        if (fight) {
            CoopBattleInput in;
            in.battleId = newBattleId();
            in.nodeId = next.node;
            in.kind = MapGenerator::generate(next.seed)[next.node].kind;
            in.seed = next.seed ^ static_cast<std::uint32_t>(next.node);
            in.characterIds = room.characters;
            for (int i = 0; i < 2; ++i) {
                const auto& p = next.players[i];
                in.currentHp[i] = p.hp;
                in.maxHp[i] = p.maxHp;
                in.decks[i] = p.deck;
                in.relics[i] = p.relics;
            }
            result = bridge.start(in);
            if (result.code != Error::Ok)
                return result;
            activeBattle = in.battleId;
        }
        chapter = std::move(next);
        if (!syncChapter())
            return fail(Error::BadResult, "连接已关闭");
        return fight ? publish(true) : Result{};
    }
    Result start(std::uint32_t seed, const std::optional<CoopEncounter>& config) {
        if (!room.isHost)
            return fail(Error::WrongActor, "Host only");
        if (chapter.active() || room.phase != RoomPhase::Lobby || !room.peerConnected || !room.ready[0] ||
            !room.ready[1])
            return fail(Error::WrongPhase, "Both players must be ready");
        for (const auto& id : room.characters)
            if (!character(id))
                return fail(Error::BadCharacter, "Unknown character");

        CoopBattleInput in;
        in.battleId = newBattleId();
        in.characterIds = room.characters;
        in.seed = seed;
        // CoopBattleHost validates deck, roster, enemy and wire limits before starting.
        auto result = config ? bridge.start(in, config) : bridge.start(in);
        if (result.code != Error::Ok)
            return result;
        activeBattle = in.battleId;
        return publish(true);
    }
    Result act(int slot, Msg kind, U64 id, U64 rev, U64 instance, std::optional<int> target) {
        if (!published || id != published->battleId || rev != published->revision || published->won)
            return fail(Error::Stale, "Stale battle or revision");
        if (!room.isHost || !room.peerConnected || room.phase != RoomPhase::Battle)
            return fail(Error::WrongPhase, "Not in battle");
        if (slot != published->activeSlot || published->players[slot].isDead)
            return fail(Error::WrongActor, "Not your turn");
        const auto result = kind == Msg::PlayCard ? bridge.playCard(slot, id, rev, instance, target)
                                                  : bridge.endTurn(slot, id, rev);
        if (result.code != Error::Ok)
            return result;
        return publish(false);
    }
    Result local(Msg kind, U64 id, U64 rev, U64 instance, std::optional<int> target) {
        if (target && *target < 0)
            return fail(Error::BadTarget, "Invalid target");
        if (room.isHost) {
            auto result = act(0, kind, id, rev, instance, target);
            if (result.code != Error::Ok && room.phase != RoomPhase::Offline)
                notice(Notice::Rejected, result);
            return result;
        }
        Fields f{to_string(id), to_string(rev)};
        if (kind == Msg::PlayCard)
            f.insert(f.end(), {to_string(instance), to_string(target.value_or(-1))});
        return queue(kind, std::move(f));
    }

    // Discard the interrupted TCP stream, including any partial event pair.
    // Repeated failed attempts never renew the reservation.
    void interrupt(U64 now) {
        if (!room.reconnecting) {
            deadline = now + 30000;
            room.reconnecting = true;
            room.peerConnected = false;
            pending.reset();
            notice(Notice::Paused);
        }
        connected = false;
        attemptAt = 0;
        retryAt = now + 400;
        if (room.isHost)
            server.resetPeer();
        else
            client.close();
    }
    void resumed(std::optional<CoopSnapshot> state) {
        room.reconnecting = false;
        room.peerConnected = true;
        room.phase = state ? RoomPhase::Battle : RoomPhase::Lobby;
        notice(Notice::Resumed);
        if (state)
            commit(std::move(*state), true, {}, true);
        else
            published.reset();
    }
    void recover(Msg type, Reader& r) {
        require(!ticket.empty() && r.str() == ticket);
        if (room.isHost) {
            require(type == Msg::Resume);
            r.done();
            Fields fields{ticket,
                          room.characters[0],
                          room.characters[1],
                          to_string(room.ready[0]),
                          to_string(room.ready[1]),
                          to_string(activeBattle != 0)};
            auto flow = chapterFields(chapter);
            fields.insert(fields.end(), flow.begin(), flow.end());
            if (activeBattle) {
                require(published && !published->won && published->battleId == activeBattle);
                auto battle = pack(*published, true);
                fields.insert(fields.end(), battle.begin(), battle.end());
            }
            if (send(Msg::Restore, std::move(fields)))
                resumed(activeBattle ? published : std::nullopt);
            return;
        }
        require(type == Msg::Restore);
        std::array<std::string, 2> ids{r.str(true), r.str(true)};
        std::array<bool, 2> ready{r.integer(0, 1) != 0, r.integer(0, 1) != 0};
        const bool fighting = r.integer(0, 1) != 0;
        auto next = readChapter(r);
        if (next.active())
            require((next.stage == Stop::Battle) == fighting);
        if (chapter.active() && next.active())
            require(next.id == chapter.id && next.revision >= chapter.revision && next.seed == chapter.seed);
        std::optional<CoopSnapshot> state;
        if (fighting) {
            state = unpack(r);
            require(!state->won && state->players[0].characterId == ids[0] &&
                    state->players[1].characterId == ids[1]);
            if (published)
                require(state->battleId > published->battleId ||
                        (state->battleId == published->battleId && state->revision >= published->revision));
        }
        r.done();
        room.characters = std::move(ids);
        room.ready = ready;
        next.inheritTrail(chapter);
        chapter = std::move(next);
        resumed(std::move(state));
    }
    void onHost(const Message& m, Reader& r) {
        if (m.type == Msg::Hello) {
            require(!room.peerConnected);
            const auto hello = r.str();
            r.done();
            room.extended = hello == chapterHello;
            peerReadsContentIds = room.extended || hello == contentHello;
            if (room.extended) {
                ticket = newTicket();
                if (!send(Msg::Ticket, {ticket}))
                    return;
            } else
                server.stopListening();
            room.peerConnected = true;
            syncRoom();
            return;
        }
        require(room.peerConnected);
        Result result;
        if (m.type == Msg::Choose && room.extended) {
            const U64 id = r.id(), rev = r.id();
            const auto action = static_cast<Choice>(r.integer(0, static_cast<int>(Choice::Refill)));
            const int arg = r.integer(-1, 127);
            r.done();
            result = decide(1, id, rev, action, arg);
        } else if (m.type == Msg::SelectCharacter || m.type == Msg::Ready) {
            const auto value = m.type == Msg::Ready ? to_string(r.integer(0, 1)) : r.str();
            r.done();
            result = lobbyAction(1, m.type, value);
        } else {
            require(m.type == Msg::PlayCard || m.type == Msg::EndTurn);
            const U64 id = r.number(U64{0}, std::numeric_limits<U64>::max());
            const U64 rev = r.number(U64{0}, std::numeric_limits<U64>::max());
            U64 instance = 0;
            std::optional<int> target;
            if (m.type == Msg::PlayCard) {
                instance = r.number(U64{0}, std::numeric_limits<U64>::max());
                const int n = r.integer(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
                if (n != -1)
                    target = n;
            }
            r.done();
            result = act(1, m.type, id, rev, instance, target);
        }
        if (result.code != Error::Ok && room.peerConnected)
            send(Msg::ActionRejected, {to_string(static_cast<int>(result.code)), result.message,
                                       to_string(published ? published->battleId : 0),
                                       to_string(published ? published->revision : 0)});
    }
    void onGuest(Msg type, Reader& r) {
        if (type == Msg::Ticket) {
            require(requested && !room.peerConnected && ticket.empty());
            auto value = r.str();
            r.done();
            require(value.size() == 32);
            ticket = std::move(value);
            room.extended = true;
            return;
        }
        if (type == Msg::Chapter) {
            require(room.extended && room.peerConnected && room.phase == RoomPhase::Lobby && !pending);
            auto next = readChapter(r);
            r.done();
            if (chapter.active()) {
                if (next.active())
                    require(next.id == chapter.id && next.revision == chapter.revision + 1 &&
                            next.seed == chapter.seed);
                else
                    require(chapter.stage == Stop::Won || chapter.stage == Stop::Lost);
            } else
                require(next.stage == Stop::Route && next.revision == 1 && next.node == 0);
            next.inheritTrail(chapter);
            chapter = std::move(next);
            notice(Notice::ChapterChanged);
            return;
        }
        if (type == Msg::Room) {
            require(!pending && room.phase != RoomPhase::Battle);
            std::array<std::string, 2> ids{r.str(true), r.str(true)};
            std::array<bool, 2> ready{r.integer(0, 1) != 0, r.integer(0, 1) != 0};
            r.done();
            room.characters = std::move(ids);
            room.ready = ready;
            room.phase = RoomPhase::Lobby;
            room.peerConnected = true;
            notice(Notice::RoomChanged);
            return;
        }
        require(room.peerConnected);
        if (type == Msg::StartBattle || type == Msg::Snapshot) {
            require(!pending);
            auto next = unpack(r);
            const bool start = type == Msg::StartBattle;
            if (start)
                require(room.phase == RoomPhase::Lobby && next.revision == 1 &&
                        (!published || next.battleId > published->battleId));
            else
                require(room.phase == RoomPhase::Battle && published && !published->won &&
                        next.battleId == published->battleId && next.revision > published->revision);
            pending = std::move(next);
            pendingStart = start;
            return;
        }
        if (type == Msg::EventList) {
            require(pending.has_value());
            auto batch = unpackEvents(r, *pending, pendingStart, published);
            room.phase = RoomPhase::Battle;
            commit(std::move(*pending), pendingStart, std::move(batch.events), batch.gap);
            pending.reset();
            return;
        }
        if (type == Msg::BattleEnd) {
            require(room.phase == RoomPhase::Battle && !pending && published && published->won.has_value());
            require(r.id() == published->battleId && r.id() == published->revision &&
                    (r.integer(0, 1) != 0) == *published->won);
            r.done();
            room.phase = RoomPhase::Lobby;
            room.ready = {};
            notice(Notice::Ended);
            return;
        }
        require(!pending && type == Msg::ActionRejected);
        const auto code = static_cast<Error>(r.integer(1, static_cast<int>(Error::BadResult)));
        auto why = r.str();
        const auto id = r.number(U64{0}, std::numeric_limits<U64>::max());
        const auto rev = r.number(U64{0}, std::numeric_limits<U64>::max());
        r.done();
        notices.push_back({Notice::Rejected, id, rev, {code, std::move(why)}, {}});
    }
    void tick() {
        if (room.phase == RoomPhase::Offline)
            return;
        const U64 now = clock();
        if (room.reconnecting) {
            if (now >= deadline) {
                lost(Notice::Timeout, "重连超时");
                return;
            }
            if (attemptAt && now - attemptAt >= 2000)
                interrupt(now);
            if (!room.isHost && !attemptAt) {
                if (now < retryAt)
                    return;
                if (!client.connect(address, room.port)) {
                    retryAt = now + 500;
                    return;
                }
                attemptAt = now;
            }
        }
        std::vector<Message> incoming;
        const Link link = room.isHost ? server.poll(incoming) : client.poll(incoming);
        if (link == Link::Connected && !connected) {
            lastRx = lastPing = now;
            connected = true;
            if (room.reconnecting) {
                attemptAt = now;
                if (!room.isHost && !send(Msg::Resume, {ticket}))
                    return;
            } else if (!room.isHost && !send(Msg::Hello, {requested ? chapterHello : contentHello}))
                return;
        }
        try {
            for (const auto& m : incoming) {
                Reader r{m.fields};
                if (room.reconnecting)
                    recover(m.type, r);
                else if (m.type == Msg::Leave && room.extended) {
                    r.done();
                    lost(Notice::Disconnected, "队友已离开");
                    return;
                } else if (m.type == Msg::Ping || m.type == Msg::Pong) {
                    r.done();
                    require(room.peerConnected);
                    if (m.type == Msg::Ping && !send(Msg::Pong))
                        return;
                } else if (room.isHost)
                    onHost(m, r);
                else
                    onGuest(m.type, r);
                if (room.phase == RoomPhase::Offline)
                    return;
                lastRx = now;
            }
        } catch (const BadMessage&) {
            if (room.reconnecting)
                interrupt(now);
            else
                lost(Notice::Disconnected, "Invalid peer message");
            return;
        }
        if (link == Link::Closed || link == Link::Error) {
            if (room.extended)
                interrupt(now);
            else
                lost(Notice::Disconnected, "Peer disconnected");
            return;
        }
        // The old heartbeat must not cancel a nonblocking reconnect.
        if (room.reconnecting || (!connected && room.isHost))
            return;
        if (now - lastRx >= timeout) {
            if (room.extended)
                interrupt(now);
            else
                lost(Notice::Timeout, u8"\u5bf9\u65b9\u8fde\u63a5\u8d85\u65f6");
            return;
        }
        if (room.peerConnected && now - lastPing >= std::max<U64>(1, timeout / 3)) {
            lastPing = now;
            send(Msg::Ping);
        }
    }
};

CoopSession::CoopSession(const GameData& data, Clock clock, U64 timeoutMs)
    : impl_(std::make_unique<Impl>(data, std::move(clock), timeoutMs)) {}
CoopSession::~CoopSession() {
    impl_->close();
}
Result CoopSession::host(std::uint16_t port) {
    leave();
    auto& s = *impl_;
    if (!s.server.listen(port))
        return fail(Error::BadResult, "Cannot listen on port");
    s.room.isHost = true;
    s.room.localSlot = 0;
    s.room.phase = RoomPhase::Lobby;
    s.room.port = s.server.port();
    return {};
}
Result CoopSession::join(const std::string& ipv4, std::uint16_t port, bool enhanced) {
    leave();
    auto& s = *impl_;
    if (!s.client.connect(ipv4, port))
        return fail(Error::BadResult, "Cannot connect");
    s.address = ipv4;
    s.requested = enhanced;
    s.room.localSlot = 1;
    s.room.port = port;
    s.room.phase = RoomPhase::Connecting;
    s.lastRx = s.lastPing = s.clock();
    return {};
}
Result CoopSession::reconnect() {
    auto& s = *impl_;
    if (s.room.isHost || !s.room.extended || !s.room.peerConnected)
        return fail(Error::WrongPhase, "未加入支持重连的房间");
    s.interrupt(s.clock());
    return {};
}
const Expedition& CoopSession::expedition() const {
    return impl_->chapter;
}
Result CoopSession::startExpedition(std::uint32_t seed) {
    return impl_->launch(seed);
}
Result CoopSession::choose(U64 id, U64 revision, Choice action, int arg) {
    auto& s = *impl_;
    if (!s.room.extended || !s.room.peerConnected || !s.chapter.active() || s.room.phase != RoomPhase::Lobby)
        return fail(Error::WrongPhase, "当前无法操作");
    if (s.room.isHost)
        return s.decide(0, id, revision, action, arg);
    if (!id || !revision || arg < -1 || arg > 127 || action < Choice::Travel || action > Choice::Refill)
        return fail(Error::BadResult, "无效选择");
    return s.queue(Msg::Choose,
                   {to_string(id), to_string(revision), to_string(static_cast<int>(action)), to_string(arg)});
}
Result CoopSession::selectCharacter(const std::string& id) {
    auto& s = *impl_;
    if (id.empty() || id.size() > 256 || !s.character(id))
        return fail(Error::BadCharacter, "Unknown character");
    return s.room.isHost ? s.lobbyAction(0, Msg::SelectCharacter, id) : s.queue(Msg::SelectCharacter, {id});
}
Result CoopSession::ready(bool value) {
    auto& s = *impl_;
    return s.room.isHost ? s.lobbyAction(0, Msg::Ready, to_string(value))
                         : s.queue(Msg::Ready, {to_string(value)});
}
Result CoopSession::startBattle(std::uint32_t seed) {
    return impl_->start(seed, std::nullopt);
}
Result CoopSession::startBattle(std::uint32_t seed, const CoopEncounter& encounter) {
    return impl_->start(seed, encounter);
}
Result CoopSession::playCard(U64 id, U64 rev, U64 instance, std::optional<int> target) {
    return impl_->local(Msg::PlayCard, id, rev, instance, target);
}
Result CoopSession::endTurn(U64 id, U64 rev) {
    return impl_->local(Msg::EndTurn, id, rev, 0, {});
}
const RoomView& CoopSession::room() const {
    return impl_->room;
}
const std::optional<CoopSnapshot>& CoopSession::snapshot() const {
    return impl_->published;
}
std::string CoopSession::enemyContentId(U64 id, int unitId) const {
    const auto& s = snapshot();
    return s ? s->enemyContentId(id, unitId) : std::string{};
}
std::vector<CoopNotice> CoopSession::poll() {
    impl_->tick();
    std::vector<CoopNotice> out;
    out.swap(impl_->notices);
    return out;
}
void CoopSession::leave() {
    auto& s = *impl_;
    if (s.room.extended && s.room.peerConnected) {
        std::vector<Message> ignored;
        if (s.send(Msg::Leave)) {
            if (s.room.isHost)
                s.server.poll(ignored);
            else
                s.client.poll(ignored);
        }
    }
    impl_->close();
    impl_->published.reset();
    impl_->cursor = 0;
    impl_->notices.clear();
}
} // namespace sts::net
