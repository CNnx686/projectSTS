#include "Battle.h"
#include <cassert>
#include <iostream>
#include <set>

CardEffect effect(EffectKind k, int value, int times = 1) {
    CardEffect e;
    e.kind = k;
    e.value = value;
    e.times = times;
    return e;
}
CardEffect status(StatusType k, int value) {
    auto e = effect(EffectKind::ApplyStatus, value);
    e.status = k;
    return e;
}
CardEffect power(const std::string& id, int value) {
    auto e = effect(EffectKind::AddPower, value);
    e.powerId = id;
    return e;
}
Card make(const std::string& id, CardType type, TargetType target, int cost,
          std::vector<CardEffect> effects) {
    Card c;
    c.id = id;
    c.name = id;
    c.type = type;
    c.target = target;
    c.cost = cost;
    c.effects = std::move(effects);
    return c;
}
Card execute() {
    auto e = effect(EffectKind::ExecuteDamage, 24);
    e.lowHpDamage = 36;
    return make("execute", CardType::Attack, TargetType::Enemy, 3, {e});
}
Card enhance() {
    return make("chain_enhance", CardType::Power, TargetType::Self, 1, {power("chain_enhance", 80)});
}
Card guard() {
    return make("guard", CardType::Skill, TargetType::Self, 1, {effect(EffectKind::Block, 5)});
}
Card allIn() {
    return make("all_in", CardType::Attack, TargetType::Enemy, 2,
                {effect(EffectKind::Damage, 3), effect(EffectKind::DamageRandom, 15)});
}
void play(Battle& b, int p, const std::string& id, int target = -1) {
    for (const auto& h : b.getPlayer(p).deck.getHand())
        if (h.card.id == id) {
            auto instance = h.instance;
            assert(b.playCardByInstance(p, instance, target) == PlayCardResult::Success);
            return;
        }
    assert(false && "missing card");
}
void setup(Battle& b, const std::vector<Card>& cards, int hp = 200, double chance = 0.0) {
    assert(b.addPlayer(80, cards));
    assert(b.configureChainCast(0, chance, chance > 0 ? 3 : 0));
    assert(b.addEnemy(std::make_unique<Combatant>(200, hp)));
    assert(b.startBattle());
}
void testExecute() {
    for (int hp : {59, 60, 61}) {
        Battle b;
        setup(b, {execute()}, hp);
        play(b, 0, "execute", 0);
        assert(b.getEnemy(0).getHp() == hp - (hp < 60 ? 36 : 24));
        assert(b.getPlayer(0).getEnergy() == 0);
    }
    std::cout << "Execute strict threshold PASS\n";
}
void testExecuteModifiers() {
    Battle b;
    auto strength = make("strength", CardType::Skill, TargetType::Self, 0, {status(StatusType::Strength, 2)});
    auto expose = make("expose", CardType::Skill, TargetType::Enemy, 0, {status(StatusType::Vulnerable, 1)});
    assert(b.addPlayer(80, {execute(), strength, expose}));
    assert(b.addRelic(0, "veteran_gloves"));
    auto enemy = std::make_unique<Combatant>(1000, 290);
    enemy->addBlock(5);
    enemy->addPersistentBlock(3);
    assert(b.addEnemy(std::move(enemy)));
    assert(b.startBattle());
    play(b, 0, "strength");
    play(b, 0, "expose", 0);
    play(b, 0, "execute", 0);
    // (36+2)*1.5*2=114, shields absorb 8.
    assert(b.getEnemy(0).getHp() == 184 && b.getEnemy(0).getBlock() == 0 &&
           b.getEnemy(0).getPersistentBlock() == 0);
    std::cout << "Execute modifiers and shields PASS\n";
}
void testEnhance() {
    for (unsigned seed = 0; seed < 64; ++seed) {
        Battle b(seed);
        setup(b, {enhance(), guard()}, 200, 0.6);
        assert(b.getPlayer(0).effectiveChainChance() == 0.6);
        play(b, 0, "chain_enhance");
        assert(b.getPlayer(0).effectiveChainChance() == 0.8);
        assert(b.getPlayer(0).deck.getExhaustPileCount() == 1);
        std::mt19937 rng(seed ^ 0x85ebca6bu);
        std::bernoulli_distribution roll(0.8);
        int n = 1;
        for (int i = 0; i < 3 && roll(rng); ++i)
            ++n;
        play(b, 0, "guard");
        assert(b.getPlayer(0).unit.getBlock() == 5 * n);
        assert(b.getPlayer(0).getEnergy() == 1);
        assert(b.endTurn(0) == PlayCardResult::Success && b.resolveEnemyTurn());
        assert(b.getPlayer(0).effectiveChainChance() == 0.8);
    }
    std::cout << "Enhanced seeded chain, cap and persistence PASS\n";
}
void testIsolation() {
    Battle b;
    assert(b.addPlayer(80, {enhance(), enhance()}));
    assert(b.addPlayer(65, {guard()}));
    assert(b.configureChainCast(0, 0.6, 3));
    assert(b.configureChainCast(1, 0.6, 3));
    assert(b.addEnemy(std::make_unique<Combatant>(200)));
    assert(b.startBattle());
    play(b, 0, "chain_enhance");
    play(b, 0, "chain_enhance");
    assert(b.getPlayer(0).effectiveChainChance() == 0.8 && b.getPlayer(1).effectiveChainChance() == 0.6);
    assert(b.getPlayer(0).deck.getExhaustPileCount() == 2);
    Battle fresh;
    setup(fresh, {guard()}, 200, 0.6);
    assert(fresh.getPlayer(0).effectiveChainChance() == 0.6);
    Battle noChain;
    setup(noChain, {enhance()});
    play(noChain, 0, "chain_enhance");
    assert(noChain.getPlayer(0).effectiveChainChance() == 0.0);
    Battle forced;
    setup(forced, {enhance()}, 200, 1.0);
    play(forced, 0, "chain_enhance");
    assert(forced.getPlayer(0).effectiveChainChance() == 1.0);
    std::cout << "Enhancement does not stack or leak PASS\n";
}
void testAllIn() {
    std::set<int> seen;
    for (unsigned seed = 0; seed < 256; ++seed) {
        Battle b(seed);
        setup(b, {allIn()}, 200, 0.6);
        play(b, 0, "all_in", 0);
        int actual = 200 - b.getEnemy(0).getHp();
        std::mt19937 rng(seed ^ 0xc2b2ae35u);
        std::uniform_int_distribution<int> roll(0, 15);
        assert(actual == 3 + roll(rng) && actual >= 3 && actual <= 18);
        assert(b.getPlayer(0).getEnergy() == 1 && b.getPlayer(0).deck.getDiscardPileCount() == 1);
        seen.insert(actual);
    }
    assert(seen.size() == 16);
    std::cout << "All-in two-effect range and no chain PASS\n";
}
void testInvalid() {
    auto bad = execute();
    bad.effects[0].lowHpDamage = 23;
    auto invalid = enhance();
    invalid.effects[0].value = 90;
    auto wrongTarget = execute();
    wrongTarget.target = TargetType::AllEnemies;
    auto multi = execute();
    multi.effects[0].times = 2;
    for (const auto& c : {bad, invalid, wrongTarget, multi})
        assert(!Battle::canResolveCard(c));
    Battle b;
    setup(b, {bad});
    auto id = b.getPlayer(0).deck.getHand()[0].instance;
    assert(b.playCardByInstance(0, id, 0) == PlayCardResult::UnsupportedCard);
    assert(b.getEnemy(0).getHp() == 200 && b.getPlayer(0).getEnergy() == 3 &&
           b.getPlayer(0).deck.getHandCount() == 1);
    std::cout << "Invalid special parameters are atomic PASS\n";
}
void testCatalog() {
    using K = EffectKind;
    using T = CardType;
    using G = TargetType;
    using S = StatusType;
    // 仅供测试：依据规则§17构造，不是正式 B 数据库。
    std::vector<Card> cards = {
        make("strike", T::Attack, G::Enemy, 1, {effect(K::Damage, 6)}),
        make("heavy_slash", T::Attack, G::Enemy, 2, {effect(K::Damage, 12)}),
        make("double_hit", T::Attack, G::Enemy, 1, {effect(K::Damage, 4, 2)}),
        make("bash", T::Attack, G::Enemy, 1, {effect(K::Damage, 5), status(S::Vulnerable, 2)}),
        make("poison_blade", T::Attack, G::Enemy, 1, {effect(K::Damage, 4), effect(K::Poison, 3)}),
        guard(),
        make("iron_wall", T::Skill, G::Self, 2, {effect(K::Block, 12)}),
        make("insight", T::Skill, G::Self, 1, {effect(K::Draw, 2)}),
        make("weaken", T::Skill, G::Enemy, 1, {status(S::Weak, 2)}),
        make("corrode", T::Skill, G::Enemy, 1, {effect(K::Poison, 4)}),
        make("metallicize", T::Power, G::Self, 1, {power("metallicize", 3)}),
        make("blood_rage", T::Power, G::Self, 1, {power("blood_rage", 2)}),
        make("thousand_blades", T::Power, G::Self, 2, {power("thousand_blades", 1)}),
        make("battle_spirit", T::Skill, G::Self, 0, {status(S::Strength, 1)}),
        make("expose", T::Skill, G::Enemy, 0, {status(S::Vulnerable, 1)}),
        execute(),
        make("light_strike", T::Attack, G::Enemy, 0, {effect(K::Damage, 2), effect(K::DamageRandom, 2)}),
        make("spark", T::Skill, G::Enemy, 1, {effect(K::Damage, 2), effect(K::DamageRandom, 3)}),
        enhance(),
        allIn()};
    assert(cards.size() == 20);
    std::set<std::string> ids;
    for (const auto& c : cards) {
        assert(ids.insert(c.id).second && Battle::canResolveCard(c));
        Battle b(42);
        setup(b, {c}, 200, 0.6);
        play(b, 0, c.id, c.target == G::Enemy ? 0 : -1);
        assert(b.getPlayer(0).getEnergy() == 3 - c.cost && b.getPlayer(0).deck.getHandCount() == 0);
        assert(b.getPlayer(0).deck.getExhaustPileCount() == (c.type == T::Power ? 1 : 0));
        assert(b.getPlayer(0).deck.getDiscardPileCount() == (c.type == T::Power ? 0 : 1));
    }
    std::cout << "20-card rule catalog smoke test PASS\n";
}
int main() {
    testExecute();
    testExecuteModifiers();
    testEnhance();
    testIsolation();
    testAllIn();
    testInvalid();
    testCatalog();
    std::cout << "All Battle special card tests passed!\n";
}
