#include "Battle.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <set>

Card makeCard(const std::string& id, CardType type, TargetType target, EffectKind kind, int value,
              int cost = 1) {
    Card c;
    c.id = id;
    c.name = id;
    c.type = type;
    c.target = target;
    c.cost = cost;
    CardEffect e;
    e.kind = kind;
    e.value = value;
    c.effects = {e};
    return c;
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
void setup(Battle& b, const std::vector<Card>& cards, double chance = 1.0, int hp = 100) {
    assert(b.addPlayer(80, cards));
    assert(b.configureChainCast(0, chance, 3));
    assert(b.addEnemy(std::make_unique<Combatant>(hp)));
    assert(b.startBattle());
}
int main() {
    auto guard = makeCard("guard", CardType::Skill, TargetType::Self, EffectKind::Block, 4);
    auto strike = makeCard("strike", CardType::Attack, TargetType::Enemy, EffectKind::Damage, 6);
    auto poison = makeCard("poison", CardType::Skill, TargetType::Enemy, EffectKind::Poison, 3);
    auto power = makeCard("blades", CardType::Power, TargetType::Self, EffectKind::AddPower, 1);
    power.effects[0].powerId = "thousand_blades";
    {
        Battle b(42);
        setup(b, {guard});
        play(b, 0, "guard");
        const auto& p = b.getPlayer(0);
        assert(p.unit.getBlock() == 16 && p.getEnergy() == 2);
        assert(p.deck.getDiscardPileCount() == 1 && p.deck.getHandCount() == 0 && !p.deck.isResolving());
        std::cout << "Chain cap and single payment PASS\n";
    }
    {
        Battle b(42);
        setup(b, {guard, strike, power});
        play(b, 0, "strike", 0);
        assert(b.getEnemy(0).getHp() == 94);
        play(b, 0, "blades");
        assert(b.getPlayer(0).powers.size() == 1 && b.getPlayer(0).deck.getExhaustPileCount() == 1);
        assert(b.getEnemy(0).getHp() == 93);
        std::cout << "Attack and power never chain PASS\n";
    }
    {
        Battle b;
        assert(b.addPlayer(80, {power, poison}));
        assert(b.configureChainCast(0, 1.0, 3));
        assert(b.addRelic(0, "relic_poison"));
        assert(b.addEnemy(std::make_unique<Combatant>(100)));
        assert(b.startBattle());
        play(b, 0, "blades");
        play(b, 0, "poison", 0);
        assert(b.getEnemy(0).getStatus(StatusType::Poison) == 16 && b.getEnemy(0).getHp() == 95);
        assert(b.getPlayer(0).getEnergy() == 1);
        std::cout << "Venom and thousand blades per resolution PASS\n";
    }
    {
        auto hit = makeCard("hit", CardType::Skill, TargetType::Enemy, EffectKind::Damage, 6);
        CardEffect gain;
        gain.kind = EffectKind::GainEnergy;
        gain.value = 1;
        hit.effects.push_back(gain);
        Battle b;
        setup(b, {hit}, 1.0, 6);
        play(b, 0, "hit", 0);
        assert(b.isFinished() && b.getPhase() == BattlePhase::Victory && b.getPlayer(0).getEnergy() == 3);
        // Another enemy survives: do not retarget after the original target dies.
        Battle c;
        assert(c.addPlayer(80, {hit}));
        assert(c.configureChainCast(0, 1.0, 3));
        assert(c.addEnemy(std::make_unique<Combatant>(6)));
        assert(c.addEnemy(std::make_unique<Combatant>(100)));
        assert(c.startBattle());
        play(c, 0, "hit", 0);
        assert(!c.isFinished() && c.getEnemy(1).getHp() == 100 && c.getPlayer(0).getEnergy() == 3);
        std::cout << "Dead target stops chain PASS\n";
    }
    {
        auto draw = makeCard("draw", CardType::Skill, TargetType::None, EffectKind::Draw, 2);
        Battle b;
        setup(b, {draw});
        play(b, 0, "draw");
        assert(b.getPlayer(0).deck.getHandCount() == 0 && b.getPlayer(0).deck.getDiscardPileCount() == 1);
        std::cout << "Resolving card cannot redraw itself PASS\n";
    }
    {
        auto spark = makeCard("spark", CardType::Skill, TargetType::Enemy, EffectKind::DamageRandom, 3);
        // Compare to four successive independent draws from the same damage RNG.
        bool varied = false;
        std::set<int> totals;
        for (unsigned seed = 0; seed < 64; ++seed) {
            Battle b(seed);
            setup(b, {spark});
            play(b, 0, "spark", 0);
            std::mt19937 rng(seed ^ 0xc2b2ae35u);
            std::uniform_int_distribution<int> roll(0, 3);
            int first = roll(rng), total = first;
            for (int i = 1; i < 4; ++i) {
                int n = roll(rng);
                total += n;
                varied |= n != first;
            }
            assert(100 - b.getEnemy(0).getHp() == total && total >= 0 && total <= 12);
            totals.insert(total);
        }
        assert(varied && totals.size() > 1);
        std::cout << "Independent seeded random damage PASS\n";
    }
    {
        // Same seed and actions yield same result; rejected actions consume no RNG.
        auto run = [&](unsigned seed, bool reject) {
            Battle b(seed);
            setup(b, {guard}, 0.6);
            if (reject)
                assert(b.playCard(0, 0, 0) == PlayCardResult::InvalidTarget);
            play(b, 0, "guard");
            return b.getPlayer(0).unit.getBlock();
        };
        std::set<int> counts;
        for (unsigned seed = 0; seed < 128; ++seed) {
            int n = run(seed, false);
            assert(n == run(seed, true));
            assert(n >= 4 && n <= 16 && n % 4 == 0);
            counts.insert(n);
        }
        assert(counts.size() == 4);
        std::cout << "60 percent seeded chain and rejected request PASS\n";
    }
    {
        Battle b;
        assert(b.addPlayer(80, {guard}));
        assert(b.addPlayer(65, {guard}));
        assert(!b.configureChainCast(0, 1.0, 4));
        assert(!b.configureChainCast(0, std::numeric_limits<double>::quiet_NaN(), 3));
        assert(b.configureChainCast(1, 1.0, 3));
        assert(b.addEnemy(std::make_unique<Combatant>(100)));
        assert(b.startBattle());
        assert(!b.configureChainCast(0, 1.0, 3));
        play(b, 0, "guard");
        assert(b.getPlayer(0).unit.getBlock() == 4);
        assert(b.endTurn(0) == PlayCardResult::Success);
        play(b, 1, "guard");
        assert(b.getPlayer(1).unit.getBlock() == 16);
        std::cout << "Per-player configuration PASS\n";
    }
    std::cout << "All Battle chain tests passed!\n";
}
