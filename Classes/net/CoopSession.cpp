#include "CoopSession.h"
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
constexpr int firstEnemyId = 2;
constexpr int maxEnemies = 4;
bool signedStrength(const Intent& i) {
    return i.kind == IntentKind::Debuff && i.status == "strength";
}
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
    for (int n = r.integer(0, 512); n > 0; --n) {
        auto key = r.str();
        require(u.statuses.emplace(key, r.integer(key == "strength" ? -3 : 0, cap)).second);
    }
    return u;
}
void putEnemy(Fields& f, const Unit& enemy) {
    putUnit(f,enemy);
    const auto& i = enemy.intent.value();
    f.insert(f.end(), {to_string(static_cast<int>(i.kind)), to_string(i.damage),
             to_string(i.hits), to_string(i.block), to_string(i.stacks), i.status});
}
Unit readEnemy(Reader& r, int id) {
    auto enemy = readUnit(r,id);
    Intent i;
    i.kind = static_cast<IntentKind>(r.integer(0, static_cast<int>(IntentKind::Unknown)));
    i.damage = r.integer(); i.hits = r.integer(0,16);
    i.block = r.integer(); i.stacks = r.integer(-cap,cap); i.status = r.str(true);
    require(i.stacks >= 0 || signedStrength(i));
    enemy.intent = std::move(i);
    return enemy;
}
Fields pack(const CoopSnapshot& s) {
    Fields f{to_string(s.battleId), to_string(s.revision), to_string(s.seed),
        to_string(s.round), to_string(s.activeSlot), s.won ? (*s.won ? "1" : "0") : "-1"};
    for (const auto& p : s.players) {
        f.push_back(p.characterId);
        putUnit(f, p.unit);
        f.insert(f.end(), {to_string(p.energy), to_string(p.drawCount), to_string(p.discardCount),
                 to_string(p.exhaustCount), to_string(p.hand.size())});
        for (const auto& c : p.hand) f.insert(f.end(), {to_string(c.instance), c.card});
        f.push_back(to_string(p.relics.size()));
        f.insert(f.end(), p.relics.begin(), p.relics.end());
    }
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
    for (int slot = 0; slot < 2; ++slot) {
        auto& p = s.players[slot];
        p.characterId = r.str();
        p.unit = readUnit(r, slot);
        p.isDead = p.unit.hp == 0;
        p.energy = r.integer();
        p.drawCount = r.integer(0, 128);
        p.discardCount = r.integer(0, 128);
        p.exhaustCount = r.integer(0, 128);
        for (int n = r.integer(0,10); n > 0; --n) p.hand.push_back({r.id(), r.str()});
        for (int n = r.integer(0,16); n > 0; --n) p.relics.push_back(r.str());
    }
    s.enemy = readEnemy(r,firstEnemyId);
    s.enemies.push_back(s.enemy);
    if (r.pos < r.fields.size()) {
        const int extra = r.integer(1,maxEnemies-1);
        for (int i=1; i<=extra; ++i) s.enemies.push_back(readEnemy(r,firstEnemyId+i));
    }
    r.done();
    return s;
}
bool hasRelic(const CoopPlayer& p, const char* id) {
    return std::find(p.relics.begin(), p.relics.end(), id) != p.relics.end();
}
int stacks(const Unit& u, const std::string& id) {
    auto it = u.statuses.find(id);
    return it == u.statuses.end() ? 0 : it->second;
}
void decay(Unit& u, const char* id) {
    auto it = u.statuses.find(id);
    if (it != u.statuses.end() && --it->second <= 0) u.statuses.erase(it);
}
void addStacks(Unit& u, const std::string& key, int n) {
    u.statuses[key] = std::clamp(stacks(u,key) + n, key == "strength" ? -3 : 0, cap);
}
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
        : data(g), clock(c ? std::move(c) : Clock{steadyMillis}), timeout(std::max<U64>(1,ms)) {}
    const GameData& data;
    Clock clock;
    const U64 timeout;
    RoomView room;
    std::optional<CoopSnapshot> state, pending, published;
    bool pendingStart = false, connected = false;
    TcpServer server;
    TcpClient client;
    U64 lastRx = 0, lastPing = 0;
    std::vector<CoopNotice> notices;
    std::vector<CoopEvent> events;
    struct Piles { std::vector<HandCard> draw, discarded, exhausted; int energy = 0; bool glove = false; };
    std::array<Piles,2> piles;
    std::vector<CoopEnemy> encounter;
    std::mt19937 rng;

    void notice(Notice kind, Result result = {}, std::vector<CoopEvent> ev = {}) {
        notices.push_back({kind, state ? state->battleId : 0, state ? state->revision : 0,
                           std::move(result), std::move(ev)});
    }
    void close() {
        server.close(); client.close();
        room = {}; pending.reset(); connected = false;
    }
    void lost(Notice kind, const char* why) {
        // A disconnected host may be halfway through staging a revision. Keep only
        // the last complete outbound batch. Piles and RNG are rebuilt on the next start.
        if (room.isHost) state = published;
        events.clear();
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
    void event(const char* kind, int source, int target, int amount = 0,
               int absorbed = 0, std::string detail = {}) {
        events.push_back({kind,source,target,amount,absorbed,std::move(detail)});
    }
    void draw(int slot, int count) {
        auto& hand = state->players[slot].hand;
        auto& p = piles[slot];
        while (count-- > 0 && hand.size() < 10) {
            if (p.draw.empty()) {
                if (p.discarded.empty()) break;
                p.discarded.swap(p.draw);
                std::shuffle(p.draw.begin(),p.draw.end(),rng);
            }
            hand.push_back(std::move(p.draw.back()));
            p.draw.pop_back();
        }
    }
    int random(int max) { return std::uniform_int_distribution<int>(0,max)(rng); }
    void damage(const Unit& source, Unit& target, int base, int multiplier = 1) {
        // Apply weak, vulnerable and relic factors together; floor only once.
        const int weak = stacks(source,"weak") ? 3 : 4;
        const int vulnerable = stacks(target,"vulnerable") ? 3 : 2;
        const auto numerator = static_cast<std::int64_t>(base + stacks(source,"strength")) *
                               multiplier * weak * vulnerable;
        applyHit(source.id,target,std::max(0,static_cast<int>(numerator / 8)),"damage");
    }
    void applyHit(int source, Unit& target, int n, const char* kind) {
        const int tmp = std::min(target.block,n);
        const int perm = std::min(target.persistentBlock,n-tmp);
        target.block -= tmp; target.persistentBlock -= perm;
        const int loss = std::min(target.hp,n-tmp-perm);
        target.hp -= loss;
        event(kind,source,target.id,loss,tmp+perm);
    }
    void poison(Unit& u) {
        const int n = std::min(u.hp,stacks(u,"poison"));
        if (n) {
            u.hp -= n; decay(u,"poison"); event("poison",u.id,u.id,n);
        }
    }
    // Failure takes priority; victory restores spectators only after the final hit.
    bool settle() {
        auto& s = *state;
        for (auto& p : s.players) {
            if (!p.unit.hp && !p.isDead) event("down",p.unit.id,p.unit.id);
            p.isDead = !p.unit.hp;
        }
        if (s.players[0].isDead && s.players[1].isDead) s.won = false;
        else if (std::none_of(s.enemies.begin(),s.enemies.end(),[](const Unit& e){return e.hp > 0;}))
            s.won = true;
        if (!s.won.has_value()) return false;
        s.activeSlot = -1;
        if (*s.won) for (auto& p : s.players) if (p.isDead) {
            p.isDead = false; p.unit.hp = std::max(1,p.unit.maxHp/2);
            event("revive",p.unit.id,p.unit.id,p.unit.hp);
        }
        return true;
    }
    bool beginTurn(int slot) {
        auto& p = state->players[slot];
        if (p.isDead) return false;
        state->activeSlot = slot;
        // Initial iron_wall shield was granted once, at battle start.
        if (state->round > 1) p.unit.block = 0;
        poison(p.unit);
        if (settle() || p.isDead) return false;
        p.energy = piles[slot].energy + (hasRelic(p,"star_poker") ? random(2) : 0);
        if (stacks(p.unit,"blood_rage")) addStacks(p.unit,"strength",2*stacks(p.unit,"blood_rage"));
        draw(slot,5); event("turn",slot,slot);
        return true;
    }
    void enemyAction(Unit& e) {
        const auto& intent = *e.intent;
        if (intent.kind == IntentKind::Attack) {
            for (int hit=0; hit<intent.hits; ++hit) for (auto& p : state->players)
                if (p.unit.hp) damage(e,p.unit,intent.damage);
        } else if (intent.kind == IntentKind::Debuff) {
            for (auto& p : state->players) if (p.unit.hp) {
                int delta = intent.stacks;
                if (intent.status == "corrosion") {
                    delta = std::min(p.unit.block,delta);
                    p.unit.block -= delta;
                } else {
                    const int before = stacks(p.unit,intent.status);
                    addStacks(p.unit,intent.status,delta);
                    delta = stacks(p.unit,intent.status)-before;
                }
                event("debuff",e.id,p.unit.id,delta,0,intent.status);
            }
        } else if (intent.kind == IntentKind::Buff) {
            addStacks(e,intent.status,intent.stacks); event("buff",e.id,e.id,intent.stacks,0,intent.status);
        } else if (intent.kind == IntentKind::Defend || intent.kind == IntentKind::Burrow) {
            int& shield = intent.kind == IntentKind::Defend ? e.block : e.persistentBlock;
            shield = std::min(cap,shield+intent.block); event("block",e.id,e.id,intent.block);
        }
    }
    void enemyTurn() {
        auto& s = *state;
        for (std::size_t i=0; i<s.enemies.size(); ++i) {
            Unit& e = s.enemies[i];
            if (!e.hp) continue;
            e.block = 0; poison(e);
            if (e.hp) enemyAction(e);
            if (settle()) return;
            if (e.hp) {
                decay(e,"weak"); decay(e,"vulnerable");
                const auto& pattern = encounter[i].pattern;
                e.intent = pattern[static_cast<std::size_t>(s.round) % pattern.size()];
            }
        }
        for (auto& p : s.players) if (p.unit.hp) {
            decay(p.unit,"weak"); decay(p.unit,"vulnerable");
        }
        ++s.round;
    }
    void end(int slot) {
        auto& p = state->players[slot];
        auto& pile = piles[slot].discarded;
        pile.insert(pile.end(),p.hand.begin(),p.hand.end()); p.hand.clear();
        p.unit.block = std::min(cap,p.unit.block+3*stacks(p.unit,"metallicize"));
        if (hasRelic(p,"embers")) {
            for (auto& e : state->enemies) if (e.hp) applyHit(slot,e,2,"embers");
        }
        if (settle()) return;
        if (slot == 0 && beginTurn(1)) return;
        if (state->won.has_value()) return;
        enemyTurn();
        if (!state->won.has_value() && !beginTurn(0) && !state->won.has_value()) beginTurn(1);
    }

    void resolveCard(int slot,const Card& c,int multiplier,Unit& e) {
        auto& p = state->players[slot];
        const auto& id = c.id;
        if (id == "insight") { draw(slot,2); return; }
        if (id == "battle_spirit") { addStacks(p.unit,"strength",1); return; }
        if (id == "break_guard") { addStacks(e,"vulnerable",1); return; }
        if (id == "weaken") { addStacks(e,"weak",2); return; }
        if (id == "corrode") { addStacks(e,"poison",4); return; }
        if (c.type == Type::Power) { addStacks(p.unit,id,1); return; }
        if (c.target == Target::Self) {
            const int n = id == "iron_wall" ? 12 : 5;
            p.unit.block = std::min(cap,p.unit.block+n);
            event("block",slot,slot,n); return;
        }
        int base = 6;
        if (id == "heavy_slash") base = 12;
        else if (id == "double_hit" || id == "poison_blade") base = 4;
        else if (id == "armor_break") base = 5;
        else if (id == "execute") base = e.hp*10 < e.maxHp*3 ? 36 : 24;
        else if (id == "all_in") base = 3 + random(15);
        else if (id == "light_strike" || id == "spark") base = 2 + random(id == "spark" ? 3 : 2);
        damage(p.unit,e,base,multiplier);
        if (e.hp && id == "double_hit") damage(p.unit,e,base,multiplier);
        if (id == "armor_break") addStacks(e,"vulnerable",2);
        if (id == "poison_blade") addStacks(e,"poison",3);
    }
    Result play(int slot,U64 instance,std::optional<int> target) {
        auto& p = state->players[slot];
        const auto it = std::find_if(p.hand.begin(),p.hand.end(),
            [instance](const HandCard& card){return card.instance == instance;});
        if (it == p.hand.end()) return fail(Error::BadCard,"Card not in your hand");
        const auto def = data.card(it->card);
        if (!def || def->cost < 0) return fail(Error::BadCard,"Unknown card");
        if (p.energy < def->cost) return fail(Error::LowEnergy,"Insufficient energy");
        Unit* selected = nullptr;
        auto& enemies = state->enemies;
        if (def->target == Target::Enemy) {
            const auto found = std::find_if(enemies.begin(),enemies.end(),[&](const Unit& e){
                return target == e.id && e.hp > 0;
            });
            if (found == enemies.end()) return fail(Error::BadTarget,"Select a living enemy");
            selected = &*found;
        }
        if ((def->target == Target::Self && target && *target != slot) ||
            ((def->target == Target::None || def->target == Target::AllEnemies) && target))
            return fail(Error::BadTarget,"Invalid target");
        const auto played = *it;
        p.hand.erase(it); p.energy -= def->cost;
        event("card",slot,target.value_or(slot),def->cost,0,played.card);
        auto& pile = piles[slot];
        const bool doubleDamage = def->type == Type::Attack && pile.glove;
        if (doubleDamage) pile.glove = false;
        for (int cast=0; cast<4; ++cast) {
            if (cast) event("chain",slot,target.value_or(slot),0,0,played.card);
            const int multiplier = doubleDamage ? 2 : 1;
            auto resolveOn = [&](Unit& e) {
                resolveCard(slot,*def,multiplier,e);
                if (hasRelic(p,"poison_coating") && (def->id=="corrode" || def->id=="poison_blade")) {
                    addStacks(e,"poison",1); event("poison_coating",slot,e.id,1);
                }
            };
            if (selected) resolveOn(*selected);
            else if (def->target == Target::AllEnemies) {
                for (auto& e : enemies) if (e.hp) resolveOn(e);
            } else resolveCard(slot,*def,multiplier,enemies.front());
            std::vector<Unit*> living;
            for (auto& e : enemies) if (e.hp) living.push_back(&e);
            const int blades = stacks(p.unit,"thousand_blades");
            if (!living.empty() && blades) {
                Unit& victim = *living[random(static_cast<int>(living.size())-1)];
                applyHit(slot,victim,blades,"blades");
                if (!victim.hp && living.size() == 1) break;
            }
            if (cast == 3 || living.empty() || (selected && !selected->hp) || p.characterId != "lainly" ||
                def->type != Type::Skill || random(99) >= (stacks(p.unit,"chain_boost") ? 80 : 60)) break;
        }
        (def->type == Type::Power ? pile.exhausted : pile.discarded).push_back(played);
        settle();
        return {};
    }
    void publish(bool start) {
        auto& s = *state;
        for (int slot=0; slot<2; ++slot) {
            auto& p = s.players[slot];
            const auto& deck = piles[slot];
            p.drawCount = static_cast<int>(deck.draw.size());
            p.discardCount = static_cast<int>(deck.discarded.size());
            p.exhaustCount = static_cast<int>(deck.exhausted.size());
        }
        s.enemy = s.enemies.front();
        if (!send(start ? Msg::StartBattle : Msg::Snapshot,pack(s))) return;
        Fields batch{to_string(s.battleId),to_string(s.revision),to_string(events.size())};
        for (const auto& e : events)
            batch.insert(batch.end(),{e.kind,to_string(e.source),to_string(e.target),
                         to_string(e.amount),to_string(e.absorbed),e.detail});
        if (!send(Msg::EventList,std::move(batch))) return;
        if (s.won.has_value()) {
            if (!send(Msg::BattleEnd,{to_string(s.battleId),to_string(s.revision),to_string(*s.won)})) return;
            room.phase = RoomPhase::Lobby;
            room.ready = {};
            if (!sendRoom()) return;
        }
        published = s;
        notice(start ? Notice::Started : Notice::Updated,{},std::move(events));
        events.clear();
        if (s.won.has_value()) {
            notice(Notice::Ended); notice(Notice::RoomChanged);
        }
    }
    Result start(std::uint32_t seed,const CoopEncounter& config) {
        if (!room.isHost) return fail(Error::WrongActor,"Host only");
        if (room.phase != RoomPhase::Lobby || !room.peerConnected || !room.ready[0] || !room.ready[1])
            return fail(Error::WrongPhase,"Both players must be ready");
        auto specs = config.enemies;
        if (specs.empty()) specs.push_back({config.baseHp,config.name,config.pattern});
        if (specs.size() > maxEnemies) return fail(Error::BadResult,"Too many encounter enemies");
        for (const auto& spec : specs) {
            if (spec.baseHp < 1 || spec.baseHp > cap/2 || spec.name.empty() || spec.name.size()>256 ||
                spec.pattern.empty() || spec.pattern.size()>64) return fail(Error::BadResult,"Invalid encounter");
            for (const auto& i : spec.pattern) {
                if (static_cast<unsigned>(i.kind)>static_cast<unsigned>(IntentKind::Unknown) ||
                    i.damage<0 || i.damage>cap || i.hits<0 || i.hits>16 || i.block<0 || i.block>cap ||
                    i.stacks < (signedStrength(i) ? -cap : 0) || i.stacks>cap || i.status.size()>256 ||
                    (i.kind==IntentKind::Attack && !i.hits) ||
                    ((i.kind==IntentKind::Buff || i.kind==IntentKind::Debuff) && i.status.empty()))
                    return fail(Error::BadResult,"Invalid enemy intent");
            }
        }
        std::array<Character,2> roster;
        for (int slot=0;slot<2;++slot) {
            const auto ch = character(room.characters[slot]);
            if (!ch || ch->deck.empty() || ch->deck.size()>128 || ch->maxHp<=0 || ch->maxHp>cap ||
                ch->energy<0 || ch->energy>cap-2 || ch->relics.size()>16 || ch->name.empty() ||
                ch->name.size()>256 || ch->id.empty() || ch->id.size()>256)
                return fail(Error::BadCharacter,"Invalid character data");
            for (const auto& id : ch->relics) if (id.empty() || id.size()>256)
                return fail(Error::BadCharacter,"Invalid relic data");
            for (const auto& id : ch->deck) if (id.empty() || id.size()>256 || !data.card(id))
                return fail(Error::BadCard,"Invalid starting deck");
            roster[slot] = *ch;
        }
        encounter = std::move(specs); rng.seed(seed);
        state.emplace(); auto& s = *state;
        s.battleId = newBattleId(); s.revision = 1; s.seed = seed;
        for (const auto& spec : encounter) {
            Unit enemy;
            enemy.id = firstEnemyId + static_cast<int>(s.enemies.size());
            enemy.name = spec.name;
            // Positive ceil(baseHp * 1.8) for each enemy independently.
            enemy.hp = enemy.maxHp = (spec.baseHp*9+4)/5;
            enemy.intent = spec.pattern.front();
            s.enemies.push_back(std::move(enemy));
        }
        piles = {}; events.clear();
        U64 instance = 1;
        for (int slot=0; slot<2; ++slot) {
            const auto& ch = roster[slot];
            auto& p = s.players[slot]; auto& pile = piles[slot];
            p.characterId = ch.id; p.unit.name = ch.name; p.unit.id = slot;
            p.unit.hp = p.unit.maxHp = ch.maxHp; p.relics = ch.relics;
            if (hasRelic(p,"iron_wall")) p.unit.block = 6;
            pile.energy = ch.energy; pile.glove = hasRelic(p,"veteran_gloves");
            for (const auto& card : ch.deck) pile.draw.push_back({instance++,card});
            std::shuffle(pile.draw.begin(),pile.draw.end(),rng);
        }
        room.phase = RoomPhase::Battle; beginTurn(0);
        publish(true);
        return room.phase == RoomPhase::Offline ? fail(Error::BadResult,"Connection closed") : Result{};
    }
    Result act(int slot,Msg kind,U64 id,U64 rev,U64 instance,std::optional<int> target) {
        if (!state || id != state->battleId || rev != state->revision || state->won.has_value())
            return fail(Error::Stale,"Stale battle or revision");
        if (room.phase != RoomPhase::Battle) return fail(Error::WrongPhase,"Not in battle");
        if (slot != state->activeSlot || state->players[slot].isDead)
            return fail(Error::WrongActor,"Not your turn");
        if (kind == Msg::PlayCard) {
            auto result = play(slot,instance,target);
            if (result.code != Error::Ok) return result;
        } else end(slot);
        ++state->revision; publish(false);
        return room.phase == RoomPhase::Offline ? fail(Error::BadResult,"Connection closed") : Result{};
    }
    Result local(Msg kind,U64 id,U64 rev,U64 instance,std::optional<int> target) {
        if (target && *target < 0) return fail(Error::BadTarget,"Invalid target");
        if (room.isHost) {
            auto result = act(0,kind,id,rev,instance,target);
            if (result.code != Error::Ok && room.phase != RoomPhase::Offline) notice(Notice::Rejected,result);
            return result;
        }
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
        if (m.type == Msg::SelectCharacter || m.type == Msg::Ready) {
            const auto value = m.type == Msg::Ready ? to_string(r.integer(0,1)) : r.str();
            r.done(); result = lobbyAction(1,m.type,value);
        } else {
            require(m.type == Msg::PlayCard || m.type == Msg::EndTurn);
            const U64 id = r.number(U64{0},std::numeric_limits<U64>::max());
            const U64 rev = r.number(U64{0},std::numeric_limits<U64>::max());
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
                to_string(state ? state->battleId : 0),to_string(state ? state->revision : 0)});
    }
    void onGuest(Msg type,Reader& r) {
        if (type == Msg::Room) {
            require(!pending && room.phase != RoomPhase::Battle);
            std::array<std::string,2> ids{r.str(true),r.str(true)};
            std::array<bool,2> ready{r.integer(0,1)!=0,r.integer(0,1)!=0};
            r.done(); room.characters = std::move(ids); room.ready = ready;
            room.phase = RoomPhase::Lobby; room.peerConnected = true;
            notice(Notice::RoomChanged); return;
        }
        require(room.peerConnected);
        if (type == Msg::StartBattle || type == Msg::Snapshot) {
            require(!pending);
            auto next = unpack(r);
            const bool start = type == Msg::StartBattle;
            if (start) require(room.phase == RoomPhase::Lobby && next.revision == 1 &&
                               (!state || next.battleId > state->battleId));
            else require(room.phase == RoomPhase::Battle && state && next.battleId == state->battleId &&
                         next.revision == state->revision+1);
            pending = std::move(next); pendingStart = start; return;
        }
        if (type == Msg::EventList) {
            require(pending && r.id() == pending->battleId && r.id() == pending->revision);
            std::vector<CoopEvent> batch;
            const int maxId = pending->enemies.back().id;
            for (int n=r.integer(0,256); n>0; --n) {
                CoopEvent e{r.str(),r.integer(-1,maxId),r.integer(-1,maxId),
                            r.integer(-cap,cap),r.integer(0,2*cap),r.str(true)};
                require(e.amount >= 0 || (e.kind == "debuff" && e.detail == "strength"));
                batch.push_back(std::move(e));
            }
            r.done(); state = std::move(pending); pending.reset();
            room.phase = RoomPhase::Battle;
            notice(pendingStart ? Notice::Started : Notice::Updated,{},std::move(batch)); return;
        }
        if (type == Msg::BattleEnd) {
            require(room.phase == RoomPhase::Battle && !pending && state && state->won.has_value());
            require(r.id() == state->battleId && r.id() == state->revision &&
                    (r.integer(0,1)!=0) == *state->won);
            r.done(); room.phase = RoomPhase::Lobby; room.ready = {};
            notice(Notice::Ended); return;
        }
        require(type == Msg::ActionRejected);
        const auto code = static_cast<Error>(r.integer(1,static_cast<int>(Error::BadResult)));
        auto why = r.str();
        const auto id = r.number(U64{0},std::numeric_limits<U64>::max());
        const auto rev = r.number(U64{0},std::numeric_limits<U64>::max());
        r.done(); notices.push_back({Notice::Rejected,id,rev,{code,std::move(why)},{}});
    }
    void tick() {
        if (room.phase == RoomPhase::Offline) return;
        std::vector<Message> incoming;
        const Link link = room.isHost ? server.poll(incoming) : client.poll(incoming);
        const U64 now = clock();
        if (link == Link::Connected && !connected) {
            lastRx = lastPing = now; connected = true;
            if (!room.isHost && !send(Msg::Hello,{"Player 2"})) return;
        }
        try {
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
        } catch (const BadMessage&) {
            lost(Notice::Disconnected,"Invalid peer message"); return;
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
    }
};

CoopSession::CoopSession(const GameData& data,Clock clock,U64 timeoutMs)
    : impl_(std::make_unique<Impl>(data,std::move(clock),timeoutMs)) {}
CoopSession::~CoopSession() = default;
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
    s.lastRx = s.lastPing = s.clock(); return {};
}
Result CoopSession::selectCharacter(const std::string& id) {
    auto& s = *impl_;
    if (id.empty() || id.size()>256 || !s.character(id)) return fail(Error::BadCharacter,"Unknown character");
    return s.room.isHost ? s.lobbyAction(0,Msg::SelectCharacter,id) : s.queue(Msg::SelectCharacter,{id});
}
Result CoopSession::ready(bool value) {
    auto& s = *impl_;
    return s.room.isHost ? s.lobbyAction(0,Msg::Ready,to_string(value)) : s.queue(Msg::Ready,{to_string(value)});
}
Result CoopSession::startBattle(std::uint32_t seed,const CoopEncounter& encounter) {
    return impl_->start(seed,encounter);
}
Result CoopSession::playCard(U64 id,U64 rev,U64 instance,std::optional<int> target) {
    return impl_->local(Msg::PlayCard,id,rev,instance,target);
}
Result CoopSession::endTurn(U64 id,U64 rev) { return impl_->local(Msg::EndTurn,id,rev,0,{}); }
const RoomView& CoopSession::room() const { return impl_->room; }
const std::optional<CoopSnapshot>& CoopSession::snapshot() const { return impl_->state; }
std::vector<CoopNotice> CoopSession::poll() {
    impl_->tick();
    std::vector<CoopNotice> out; out.swap(impl_->notices); return out;
}
void CoopSession::leave() {
    impl_->close(); impl_->state.reset(); impl_->published.reset(); impl_->events.clear(); impl_->notices.clear();
}
} // namespace sts::net
