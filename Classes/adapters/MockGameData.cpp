#include "MockGameData.h"

#include <algorithm>
#include <array>
#include <deque>
#include <limits>
#include <random>
#include <unordered_set>
#include <utility>

namespace sts {
namespace {

const std::array<Card, 20> cards{
    {{"strike", u8"打击", u8"造成 6 点伤害", 1, Type::Attack, Target::Enemy},
     {"heavy_slash", u8"重斩", u8"造成 12 点伤害", 2, Type::Attack, Target::Enemy},
     {"double_hit", u8"连击", u8"造成 4 点伤害，共 2 段", 1, Type::Attack, Target::Enemy},
     {"armor_break", u8"破甲击", u8"造成 5 点伤害并施加 2 层脆弱", 1, Type::Attack, Target::Enemy},
     {"poison_blade", u8"毒刃", u8"造成 4 点伤害并施加 3 层中毒", 1, Type::Attack, Target::Enemy},
     {"defend", u8"防御", u8"获得 5 点临时护盾", 1, Type::Skill, Target::Self},
     {"iron_wall", u8"铁壁", u8"获得 12 点临时护盾", 2, Type::Skill, Target::Self},
     {"insight", u8"洞察", u8"抽 2 张牌", 1, Type::Skill, Target::Self},
     {"weaken", u8"削弱", u8"对敌人施加 2 层虚弱", 1, Type::Skill, Target::Enemy},
     {"corrode", u8"腐蚀", u8"对敌人施加 4 层中毒", 1, Type::Skill, Target::Enemy},
     {"metallicize", u8"金属化", u8"每回合结束获得 3 点护盾", 1, Type::Power, Target::Self},
     {"blood_rage", u8"血怒", u8"每回合开始获得 2 点力量", 1, Type::Power, Target::Self},
     {"thousand_blades", u8"千刃", u8"每打出一张牌，对随机敌人造成 1 点伤害", 2, Type::Power, Target::Self},
     {"battle_spirit", u8"战意", u8"获得 1 点力量", 0, Type::Skill, Target::Self, "hayek"},
     {"break_guard", u8"破防", u8"对目标施加 1 层脆弱", 0, Type::Skill, Target::Enemy, "hayek"},
     {"execute", u8"处决", u8"造成 24 点伤害，目标生命低于 30% 时造成 36 点", 3, Type::Attack, Target::Enemy,
      "hayek"},
     {"light_strike", u8"轻击", u8"造成 2 点伤害，随机追加 0–2 点", 0, Type::Attack, Target::Enemy, "lainly"},
     {"spark", u8"星火", u8"造成 2 点伤害，随机追加 0–3 点，可连锁", 1, Type::Skill, Target::Enemy, "lainly"},
     {"chain_boost", u8"连锁强化", u8"本场连锁概率从 60% 提升到 80%", 1, Type::Power, Target::Self, "lainly"},
     {"all_in", u8"赌命", u8"随机造成 3–18 点伤害", 2, Type::Attack, Target::Enemy, "lainly"}}};

const std::array<Character, 2> roster{{{"hayek",
                                        u8"战士·哈耶克",
                                        u8"先铺垫，再一击爆发",
                                        80,
                                        3,
                                        {"strike", "strike", "strike", "strike", "defend", "defend", "defend",
                                         "battle_spirit", "break_guard", "heavy_slash"},
                                        {"veteran_gloves"}},
                                       {"lainly",
                                        u8"赌徒·莱恩利",
                                        u8"以随机额外伤害与连锁施法打出爆发",
                                        65,
                                        3,
                                        {"light_strike", "light_strike", "light_strike", "defend", "defend",
                                         "defend", "spark", "spark", "spark"},
                                        {"star_poker"}}}};

auto findCard(const CardId& id) {
    return std::find_if(cards.begin(), cards.end(), [&](const Card& c) { return c.id == id; });
}

bool knownCharacter(const std::string& id) {
    return std::any_of(roster.begin(), roster.end(), [&](const Character& c) { return c.id == id; });
}

bool sameInput(const BattleInput& a, const BattleInput& b) {
    const auto& x = a.character;
    const auto& y = b.character;
    return a.battleId == b.battleId && a.nodeId == b.nodeId && a.kind == b.kind && a.seed == b.seed &&
           a.hp == b.hp && a.deck == b.deck && a.relics == b.relics && x.id == y.id && x.name == y.name &&
           x.text == y.text && x.maxHp == y.maxHp && x.energy == y.energy && x.deck == y.deck &&
           x.relics == y.relics;
}

Result validateStart(const BattleInput& input) {
    if (!knownCharacter(input.character.id))
        return {Error::BadCharacter, u8"角色不存在"};
    if (input.kind != NodeKind::Fight && input.kind != NodeKind::Elite && input.kind != NodeKind::Boss)
        return {Error::WrongPhase, u8"当前节点无法开战"};
    if (input.hp <= 0 || input.hp > input.character.maxHp || input.character.energy < 0)
        return {Error::BadResult, u8"开战生命或能量无效"};
    if (std::any_of(input.deck.begin(), input.deck.end(),
                    [](const CardId& id) { return findCard(id) == cards.end(); }))
        return {Error::BadCard, u8"局内牌组含未知卡牌"};
    return {};
}

// Deliberately small presentation fixture. Only the effects below are
// simulated; the production rule engine supplies its own event stream.
struct Battle {
    explicit Battle(const BattleInput& request) : input(request), rng(request.seed) {
        view.battleId = input.battleId;
        view.revision = 1;
        view.turn = 1;
        view.playerTurn = true;
        view.energy = input.character.energy;
        view.player = {0, input.hp, input.character.maxHp, 0, 0, input.character.name, {}, {}};
        view.enemies.push_back({1, 18, 18, 0, 0, u8"史莱姆", {}, Intent{IntentKind::Attack, 3, 2, 0, 0, {}}});
    }

    void drawHand() {
        while (view.hand.size() < 5) {
            if (draw.empty()) {
                if (discard.empty())
                    break;
                draw.swap(discard);
                std::shuffle(draw.begin(), draw.end(), rng);
            }
            view.hand.push_back({nextInstance++, std::move(draw.back())});
            draw.pop_back();
        }
    }

    void prepareDeck(bool presentation) {
        draw = input.deck;
        discard.clear();
        exhaust.clear();
        view.hand.clear();
        rng.seed(input.seed);
        std::shuffle(draw.begin(), draw.end(), rng);
        if (presentation) {
            // Fixed visible hand, drawn last-in first-out above the normal pile.
            draw.insert(draw.end(), {"strike", "metallicize", "heavy_slash", "strike", "battle_spirit"});
        }
        drawHand();
    }

    void applyCase(const MockCase& fixture, bool reviveFixtureEnemy = false) {
        view.energy = fixture.energy;
        view.player.block = std::max(0, fixture.block);
        view.player.persistentBlock = std::max(0, fixture.persistentBlock);
        view.playerTurn = fixture.playerTurn;
        auto& enemy = view.enemies.front();
        if (fixture.deadTarget)
            enemy.hp = 0;
        else if (reviveFixtureEnemy)
            enemy.hp = enemy.maxHp;
        enemy.intent = fixture.intent;
    }

    void record(EventKind kind, std::string text, int actor = -1, int target = -1, int value = 0,
                int before = -1, int after = -1, std::string detail = {}) {
        if (log.size() == 200)
            log.pop_front();
        log.push_back({kind, view.turn, actor, target, value, before, after, std::move(text),
                       std::move(detail), view.battleId, view.revision, ++view.lastEventSeq});
    }

    void turnStart() {
        record(EventKind::TurnStart, u8"第 " + std::to_string(view.turn) + u8" 回合开始", view.player.id);
    }

    void recordDraw() {
        const auto drawn = static_cast<int>(view.hand.size());
        record(EventKind::System, u8"抽 " + std::to_string(drawn) + u8" 张牌", view.player.id, -1, drawn);
    }

    void changeBlock(int actor, Unit& unit, bool persistent, int delta) {
        int& shield = persistent ? unit.persistentBlock : unit.block;
        const int before = shield;
        shield += std::clamp(delta, -shield, std::numeric_limits<int>::max() - shield);
        if (shield == before)
            return;
        record(EventKind::Block,
               unit.name + (persistent ? u8" 持久盾 " : u8" 临时盾 ") + std::to_string(before) + u8" → " +
                   std::to_string(shield),
               actor, unit.id, shield - before, before, shield);
    }

    void hit(int actor, Unit& unit, std::int64_t incoming, std::string formula) {
        const auto temp = static_cast<int>(std::min<std::int64_t>(incoming, unit.block));
        const auto durable = static_cast<int>(std::min<std::int64_t>(incoming - temp, unit.persistentBlock));
        changeBlock(actor, unit, false, -temp);
        changeBlock(actor, unit, true, -durable);
        const int before = unit.hp;
        const int lost = static_cast<int>(std::min<std::int64_t>(before, incoming - temp - durable));
        unit.hp -= lost;
        record(EventKind::Damage, unit.name + u8" 实际掉血 " + std::to_string(lost), actor, unit.id, lost,
               before, unit.hp,
               std::move(formula) + u8"；临时盾吸收 " + std::to_string(temp) + u8"，持久盾吸收 " +
                   std::to_string(durable) + u8"，生命 " + std::to_string(before) + u8" → " +
                   std::to_string(unit.hp));
        if (before > 0 && !unit.hp)
            record(EventKind::Death, unit.name + u8" 倒下", actor, unit.id);
    }

    void sampleCard(const Card& card) {
        auto& p = view.player;
        if (card.id == "defend" || card.id == "iron_wall") {
            changeBlock(p.id, p, false, card.id == "defend" ? 5 : 12);
        } else if (card.id == "strike" || card.id == "heavy_slash" || card.id == "light_strike") {
            const int base = card.id == "strike" ? 6 : card.id == "heavy_slash" ? 12 : 2;
            const int strength = p.statuses.count("Strength") ? p.statuses.at("Strength") : 0;
            hit(p.id, view.enemies.front(), std::int64_t{base} + strength,
                u8"样例：基础 " + std::to_string(base) + u8" + 力量 " + std::to_string(strength));
        } else if (card.id == "metallicize") {
            ++metallicize;
        } else if (card.id == "battle_spirit") {
            int& strength = p.statuses["Strength"];
            const int before = strength++;
            record(EventKind::StatusApplied, p.name + u8" 获得 1 点力量", p.id, p.id, 1, before, strength);
        }
    }

    BattleInput input;
    std::mt19937 rng;
    BattleView view;
    std::vector<CardId> draw, discard, exhaust;
    std::uint64_t nextInstance = 1;
    int metallicize = 0;
    std::deque<BattleEvent> log;
};

Result checkTarget(Target target, std::optional<int> id, const BattleView& view) {
    if (target == Target::Enemy) {
        const auto enemy = std::find_if(view.enemies.begin(), view.enemies.end(),
                                        [&](const Unit& unit) { return id == unit.id; });
        if (enemy == view.enemies.end())
            return {Error::BadTarget, u8"请选择有效的敌人"};
        if (enemy->hp <= 0)
            return {Error::BadTarget, u8"目标已死亡"};
    } else if (id && !(target == Target::Self && *id == view.player.id)) {
        return {Error::BadTarget, u8"该卡牌不能指定此目标"};
    }
    return {};
}

class FixtureData final : public MockGameData {
public:
    explicit FixtureData(bool excludeStrike) : excludeStrike_(excludeStrike) {}

    std::vector<Character> characters() const override { return {roster.begin(), roster.end()}; }

    std::optional<std::string> canonicalRelicId(const std::string& id) const override {
        if (id == "iron_wall" || id == "relic_iron_wall")
            return "relic_iron_wall";
        if (id == "poison_coating" || id == "relic_poison")
            return "relic_poison";
        if (id == "embers" || id == "relic_ember")
            return "relic_ember";
        if (id == "veteran_gloves" || id == "star_poker")
            return id;
        return std::nullopt;
    }

    std::optional<std::string> relicName(const std::string& id) const override {
        static const std::unordered_map<std::string, std::string> names{{"veteran_gloves", u8"老练手套"},
                                                                        {"star_poker", u8"星空扑克牌"},
                                                                        {"relic_iron_wall", u8"铁壁"},
                                                                        {"relic_poison", u8"淬毒"},
                                                                        {"relic_ember", u8"余烬"}};
        const auto canonical = canonicalRelicId(id);
        if (!canonical)
            return std::nullopt;
        const auto it = names.find(*canonical);
        if (it == names.end())
            return std::nullopt;
        return it->second;
    }

    std::optional<Card> card(const CardId& id) const override {
        const auto it = findCard(id);
        if (it == cards.end())
            return std::nullopt;
        return *it;
    }

    Pools rewardPools(const std::string& id) const override {
        Pools result;
        if (!knownCharacter(id))
            return result;
        for (const auto& c : cards) {
            if (c.pool == id)
                result.exclusive.push_back(c.id);
            if (c.pool == "common" && !(excludeStrike_ && id == "lainly" && c.id == "strike"))
                result.common.push_back(c.id);
        }
        return result;
    }

    Result beginBattle(const BattleInput& input) override {
        if (completed_.count(input.battleId))
            return {Error::Stale, u8"战斗已经结束"};
        if (battle_ && !result_) {
            if (battle_->input.battleId != input.battleId)
                return {Error::WrongPhase, u8"请先结束当前战斗"};
            if (!sameInput(input, battle_->input))
                return {Error::BadResult, u8"同一战斗编号的开战输入不一致"};
            return {};
        }
        auto check = validateStart(input);
        if (check.code != Error::Ok)
            return check;
        if (std::exchange(failNext_, false)) {
            // Direct adapter clients can also retry or cancel a valid start.
            pendingIds_.insert(input.battleId);
            return {Error::BadResult, u8"模拟开战暂时失败，请重试"};
        }
        Battle next(input);
        next.prepareDeck(fixture_ && fixture_->presentationHand);
        if (fixture_) {
            next.applyCase(*fixture_); // test cases specify the exact initial shields
        } else if (std::any_of(input.relics.begin(), input.relics.end(), [&](const std::string& id) {
                       return canonicalRelicId(id) == "relic_iron_wall";
                   })) {
            next.record(EventKind::RelicTriggered, u8"铁壁触发：获得 6 点临时盾", next.view.player.id);
            next.changeBlock(next.view.player.id, next.view.player, false, 6);
        }
        next.turnStart();
        next.recordDraw();
        battle_ = std::move(next);
        pendingIds_.erase(input.battleId);
        result_.reset();
        return {};
    }

    BattleView battleView() const override {
        if (!battle_)
            return {};
        auto snapshot = battle_->view;
        snapshot.drawCount = static_cast<int>(battle_->draw.size());
        snapshot.discardCount = static_cast<int>(battle_->discard.size());
        snapshot.exhaustCount = static_cast<int>(battle_->exhaust.size());
        return snapshot;
    }

    Result abandonBattle(std::uint64_t id) override {
        if (pendingIds_.erase(id)) {
            completed_.insert(id);
            return {};
        }
        if (!battle_ || battle_->view.battleId != id)
            return {Error::Stale, u8"战斗已切换"};
        completed_.insert(id);
        result_.reset();
        battle_.reset();
        return {};
    }

    EventBatch eventsAfter(std::uint64_t id, std::uint64_t lastSeen) const override {
        EventBatch batch;
        if (!battle_)
            return batch;
        const auto& view = battle_->view;
        batch.battleId = view.battleId;
        batch.revision = view.revision;
        if (id != view.battleId)
            return batch;
        batch.code = Error::Ok;
        batch.firstAvailable = battle_->log.front().sequence;
        batch.nextCursor = view.lastEventSeq;
        batch.gap = lastSeen < batch.firstAvailable - 1 || lastSeen > batch.nextCursor;
        for (const auto& event : battle_->log) {
            if (batch.gap || event.sequence > lastSeen)
                batch.events.push_back(event);
        }
        return batch;
    }

    Result playCard(std::uint64_t id, std::uint64_t revision, std::uint64_t instance,
                    std::optional<int> target) override {
        auto check = checkAction(id, revision);
        if (check.code != Error::Ok)
            return check;
        auto& state = *battle_;
        auto& view = state.view;
        const auto slot = std::find_if(view.hand.begin(), view.hand.end(),
                                       [&](const HandCard& h) { return h.instance == instance; });
        if (slot == view.hand.end())
            return {Error::BadCard, u8"当前手牌中没有这张牌"};
        const auto& c = *findCard(slot->card); // validated on begin, or supplied by the fixture
        if (view.energy < c.cost)
            return {Error::LowEnergy, u8"能量不足"};
        check = checkTarget(c.target, target, view);
        if (check.code != Error::Ok)
            return check;

        auto& pile = c.type == Type::Power ? state.exhaust : state.discard;
        pile.push_back(c.id);
        view.hand.erase(slot);
        view.energy -= c.cost;
        ++view.revision;
        const int actor = view.player.id;
        state.record(EventKind::CardPlayed,
                     u8"打出「" + c.name + u8"」，消耗 " + std::to_string(c.cost) + u8" 能量", actor,
                     target.value_or(c.target == Target::Self ? actor : -1), c.cost, view.energy + c.cost,
                     view.energy);
        state.sampleCard(c);
        if (view.enemies.front().hp == 0 && c.target == Target::Enemy)
            finish(true);
        return {};
    }

    Result endTurn(std::uint64_t id, std::uint64_t revision) override {
        auto check = checkAction(id, revision);
        if (check.code != Error::Ok)
            return check;
        auto& state = *battle_;
        auto& view = state.view;
        ++view.revision;
        state.record(EventKind::TurnEnd, u8"玩家回合结束", view.player.id);
        if (state.metallicize) {
            state.record(EventKind::PowerTriggered, u8"金属化触发", view.player.id);
            state.changeBlock(view.player.id, view.player, false, 3 * state.metallicize);
        }
        for (const auto& slot : view.hand)
            state.discard.push_back(slot.card);
        view.hand.clear();
        const auto& enemy = view.enemies.front();
        if (enemy.hp > 0 && enemy.intent && enemy.intent->kind == IntentKind::Attack) {
            const int damage = std::max(0, enemy.intent->damage);
            const int hits = std::max(0, enemy.intent->hits);
            for (int hit = 0; hit < hits && view.player.hp > 0; ++hit) {
                state.hit(enemy.id, view.player, damage,
                          u8"样例攻击 " + std::to_string(damage) + u8"（第 " + std::to_string(hit + 1) + "/" +
                              std::to_string(hits) + u8" 段）");
            }
        }
        if (!view.player.hp) {
            finish(false);
            return {};
        }
        ++view.turn;
        state.turnStart();
        state.changeBlock(view.player.id, view.player, false, -view.player.block);
        view.energy = state.input.character.energy;
        state.drawHand();
        state.recordDraw();
        return {};
    }

    std::optional<BattleResult> outcome() const override { return result_; }

    void setCase(const MockCase& fixture) override {
        const bool wasPresentation = fixture_ && fixture_->presentationHand;
        const bool reviveEnemy = fixture_ && fixture_->deadTarget && !fixture.deadTarget;
        fixture_ = fixture;
        if (!battle_ || result_)
            return;
        if (wasPresentation != fixture.presentationHand)
            battle_->prepareDeck(fixture.presentationHand);
        battle_->applyCase(fixture, reviveEnemy);
        ++battle_->view.revision;
        battle_->record(EventKind::System, u8"已切换战斗演示状态");
    }

    void failNextBegin() override { failNext_ = true; }

    Result simulateWin() override {
        if (!battle_)
            return {Error::WrongPhase, u8"尚未开始战斗"};
        if (result_)
            return {};
        auto& view = battle_->view;
        ++view.revision;
        for (auto& enemy : view.enemies) {
            if (!enemy.hp)
                continue;
            const int before = enemy.hp;
            enemy.hp = 0;
            battle_->record(EventKind::System, u8"演示：结束战斗", -1, enemy.id);
            battle_->record(EventKind::Death, enemy.name + u8" 倒下", -1, enemy.id, 0, before, 0);
        }
        finish(true);
        return {};
    }

private:
    void registerBattleId(std::uint64_t id) override { pendingIds_.insert(id); }

    void finish(bool won) {
        auto& view = battle_->view;
        battle_->record(won ? EventKind::Victory : EventKind::Defeat, won ? u8"战斗胜利" : u8"战斗失败");
        completed_.insert(view.battleId);
        view.playerTurn = false;
        result_ = BattleResult{view.battleId, won, view.player.hp};
    }

    Result checkAction(std::uint64_t id, std::uint64_t revision) const {
        if (!battle_)
            return {Error::Stale, u8"当前没有可接收操作的战斗"};
        const auto& view = battle_->view;
        if (result_ || id != view.battleId || revision != view.revision)
            return {Error::Stale, u8"操作已过期，请刷新战斗状态"};
        if (!view.playerTurn)
            return {Error::WrongActor, u8"当前不是玩家回合"};
        return {};
    }

    bool excludeStrike_, failNext_ = false;
    std::optional<MockCase> fixture_;
    std::optional<Battle> battle_;
    std::optional<BattleResult> result_;
    std::unordered_set<std::uint64_t> completed_;
    std::unordered_set<std::uint64_t> pendingIds_;
};

} // namespace

std::unique_ptr<MockGameData> makeMock(bool excludeStrikeForLainly) {
    return std::make_unique<FixtureData>(excludeStrikeForLainly);
}

} // namespace sts
