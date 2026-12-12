#include "MockGameData.h"

#include <algorithm>
#include <array>
#include <random>
#include <unordered_set>
#include <utility>

namespace sts {
namespace {

const std::array<Card, 20> cards{{
    {"strike", u8"打击", u8"造成 6 点伤害", 1, Type::Attack, Target::Enemy},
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
    {"execute", u8"处决", u8"造成 24 点伤害，目标生命低于 30% 时造成 36 点", 3, Type::Attack, Target::Enemy, "hayek"},
    {"light_strike", u8"轻击", u8"造成 2 点伤害，随机追加 0–2 点", 0, Type::Attack, Target::Enemy, "lainly"},
    {"spark", u8"星火", u8"造成 2 点伤害，随机追加 0–3 点，可连锁", 1, Type::Skill, Target::Enemy, "lainly"},
    {"chain_boost", u8"连锁强化", u8"本场连锁概率从 60% 提升到 80%", 1, Type::Power, Target::Self, "lainly"},
    {"all_in", u8"赌命", u8"随机造成 3–18 点伤害", 2, Type::Attack, Target::Enemy, "lainly"}
}};

const std::array<Character, 2> roster{{
    {"hayek", u8"战士·哈耶克", u8"先铺垫，再一击爆发", 80, 3,
     {"strike", "strike", "strike", "strike", "defend", "defend", "defend",
      "battle_spirit", "break_guard", "heavy_slash"}, {"veteran_gloves"}},
    {"lainly", u8"赌徒·莱恩利", u8"以随机额外伤害与连锁施法打出爆发", 65, 3,
     {"light_strike", "light_strike", "light_strike", "defend", "defend", "defend",
      "spark", "spark", "spark"}, {"star_poker"}}
}};

auto findCard(const CardId& id) {
    return std::find_if(cards.begin(), cards.end(), [&](const Card& c) { return c.id == id; });
}

bool knownCharacter(const std::string& id) {
    return std::any_of(roster.begin(), roster.end(), [&](const Character& c) { return c.id == id; });
}

bool sameInput(const BattleInput& a, const BattleInput& b) {
    const auto& x = a.character;
    const auto& y = b.character;
    return a.battleId == b.battleId && a.nodeId == b.nodeId && a.kind == b.kind &&
           a.seed == b.seed && a.hp == b.hp && a.deck == b.deck && a.relics == b.relics &&
           x.id == y.id && x.name == y.name && x.text == y.text && x.maxHp == y.maxHp &&
           x.energy == y.energy && x.deck == y.deck && x.relics == y.relics;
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

// This fixture drives hand/pile transitions. Damage, powers, relics and enemy
// turns belong to A's battle engine; simulateWin supplies the outcome for D.
struct Battle {
    explicit Battle(const BattleInput& request) : input(request), rng(request.seed) {
        view.battleId = input.battleId;
        view.revision = 1;
        view.turn = 1;
        view.playerTurn = true;
        view.energy = input.character.energy;
        view.player = {0, input.hp, input.character.maxHp, 0, 0, input.character.name, {}, {}};
        view.enemies.push_back({1, 18, 18, 0, 0, u8"史莱姆", {},
                                Intent{IntentKind::Attack, 3, 2, 0, 0, {}}});
    }

    void drawHand() {
        while (view.hand.size() < 5) {
            if (draw.empty()) {
                if (discard.empty()) break;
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

    void applyCase(const MockCase& fixture) {
        view.energy = fixture.energy;
        view.player.block = fixture.block;
        view.player.persistentBlock = fixture.persistentBlock;
        view.playerTurn = fixture.playerTurn;
        auto& enemy = view.enemies.front();
        enemy.hp = fixture.deadTarget ? 0 : enemy.maxHp;
        enemy.intent = fixture.intent;
    }

    BattleInput input;
    std::mt19937 rng;
    BattleView view;
    std::vector<CardId> draw, discard, exhaust;
    std::uint64_t nextInstance = 1;
};

Result checkTarget(Target target, std::optional<int> id, const BattleView& view) {
    if (target == Target::Enemy) {
        const auto enemy = std::find_if(view.enemies.begin(), view.enemies.end(),
                                        [&](const Unit& unit) { return id == unit.id; });
        if (enemy == view.enemies.end()) return {Error::BadTarget, u8"请选择有效的敌人"};
        if (enemy->hp <= 0) return {Error::BadTarget, u8"目标已死亡"};
    } else if (id && !(target == Target::Self && *id == view.player.id)) {
        return {Error::BadTarget, u8"该卡牌不能指定此目标"};
    }
    return {};
}

class FixtureData final : public MockGameData {
public:
    explicit FixtureData(bool excludeStrike) : excludeStrike_(excludeStrike) {}

    std::vector<Character> characters() const override { return {roster.begin(), roster.end()}; }

    std::optional<Card> card(const CardId& id) const override {
        const auto it = findCard(id);
        if (it == cards.end()) return std::nullopt;
        return *it;
    }

    Pools rewardPools(const std::string& id) const override {
        Pools result;
        if (!knownCharacter(id)) return result;
        for (const auto& c : cards) {
            if (c.pool == id) result.exclusive.push_back(c.id);
            if (c.pool == "common" && !(excludeStrike_ && id == "lainly" && c.id == "strike"))
                result.common.push_back(c.id);
        }
        return result;
    }

    Result beginBattle(const BattleInput& input) override {
        if (completed_.count(input.battleId)) return {Error::Stale, u8"战斗已经结束"};
        if (battle_ && !result_) {
            if (battle_->input.battleId != input.battleId)
                return {Error::WrongPhase, u8"请先结束当前战斗"};
            if (!sameInput(input, battle_->input))
                return {Error::BadResult, u8"同一战斗编号的开战输入不一致"};
            return {};
        }
        auto check = validateStart(input);
        if (check.code != Error::Ok) return check;
        if (std::exchange(failNext_, false)) return {Error::BadResult, u8"模拟开战暂时失败，请重试"};
        Battle next(input);
        next.prepareDeck(fixture_ && fixture_->presentationHand);
        if (fixture_) next.applyCase(*fixture_);
        battle_ = std::move(next);
        result_.reset();
        return {};
    }

    BattleView battleView() const override {
        if (!battle_) return {};
        auto snapshot = battle_->view;
        snapshot.drawCount = static_cast<int>(battle_->draw.size());
        snapshot.discardCount = static_cast<int>(battle_->discard.size());
        snapshot.exhaustCount = static_cast<int>(battle_->exhaust.size());
        return snapshot;
    }

    Result playCard(std::uint64_t id, std::uint64_t revision, std::uint64_t instance,
                    std::optional<int> target) override {
        auto check = checkAction(id, revision);
        if (check.code != Error::Ok) return check;
        auto& state = *battle_;
        auto& view = state.view;
        const auto slot = std::find_if(view.hand.begin(), view.hand.end(),
                                      [&](const HandCard& h) { return h.instance == instance; });
        if (slot == view.hand.end()) return {Error::BadCard, u8"当前手牌中没有这张牌"};
        const auto& c = *findCard(slot->card); // validated on begin, or supplied by the fixture
        if (view.energy < c.cost) return {Error::LowEnergy, u8"能量不足"};
        check = checkTarget(c.target, target, view);
        if (check.code != Error::Ok) return check;

        auto& pile = c.type == Type::Power ? state.exhaust : state.discard;
        pile.push_back(c.id);
        view.hand.erase(slot);
        view.energy -= c.cost;
        ++view.revision;
        return {};
    }

    Result endTurn(std::uint64_t id, std::uint64_t revision) override {
        auto check = checkAction(id, revision);
        if (check.code != Error::Ok) return check;
        auto& state = *battle_;
        auto& view = state.view;
        for (const auto& slot : view.hand) state.discard.push_back(slot.card);
        view.hand.clear();
        state.drawHand();
        ++view.turn;
        view.energy = state.input.character.energy;
        view.player.block = 0;
        ++view.revision;
        return {};
    }

    std::optional<BattleResult> outcome() const override { return result_; }

    void setCase(const MockCase& fixture) override {
        const bool wasPresentation = fixture_ && fixture_->presentationHand;
        fixture_ = fixture;
        if (!battle_ || result_) return;
        if (wasPresentation != fixture.presentationHand) battle_->prepareDeck(fixture.presentationHand);
        battle_->applyCase(fixture);
        ++battle_->view.revision;
    }

    void failNextBegin() override { failNext_ = true; }

    Result simulateWin() override {
        if (!battle_) return {Error::WrongPhase, u8"尚未开始战斗"};
        if (result_) return {};
        auto& view = battle_->view;
        completed_.insert(view.battleId);
        for (auto& enemy : view.enemies) enemy.hp = 0;
        view.playerTurn = false;
        ++view.revision;
        result_ = BattleResult{view.battleId, true, view.player.hp};
        return {};
    }

private:
    Result checkAction(std::uint64_t id, std::uint64_t revision) const {
        if (!battle_) return {Error::Stale, u8"当前没有可接收操作的战斗"};
        const auto& view = battle_->view;
        if (result_ || id != view.battleId || revision != view.revision)
            return {Error::Stale, u8"操作已过期，请刷新战斗状态"};
        if (!view.playerTurn) return {Error::WrongActor, u8"当前不是玩家回合"};
        return {};
    }

    bool excludeStrike_, failNext_ = false;
    std::optional<MockCase> fixture_;
    std::optional<Battle> battle_;
    std::optional<BattleResult> result_;
    std::unordered_set<std::uint64_t> completed_;
};

} // namespace

std::unique_ptr<MockGameData> makeMock(bool excludeStrikeForLainly) {
    return std::make_unique<FixtureData>(excludeStrikeForLainly);
}

} // namespace sts
