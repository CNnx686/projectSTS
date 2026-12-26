#include "Battle.h"
#include <cassert>
#include <iostream>

// 仅用于单元测试的固定数值意图，不是正式敌人配置。
CoreEnemyIntent attack(int damage, int hits = 1)
{
    CoreEnemyIntent i;
    i.kind = CoreIntentKind::Attack;
    i.damage = damage;
    i.hits = hits;
    return i;
}
CoreEnemyIntent defend(int block)
{
    CoreEnemyIntent i;
    i.kind = CoreIntentKind::Defend;
    i.block = block;
    return i;
}
CoreEnemyIntent statusIntent(CoreIntentKind kind, StatusType status, int stacks)
{
    CoreEnemyIntent i;
    i.kind = kind;
    i.status = status;
    i.stacks = stacks;
    return i;
}
Card guard()
{
    Card c;
    c.cost = 1;
    c.type = CardType::Skill;
    c.target = TargetType::Self;
    c.effects.push_back({EffectKind::Block, 5});
    return c;
}
Card strike(int damage)
{
    Card c;
    c.cost = 1;
    c.type = CardType::Attack;
    c.target = TargetType::Enemy;
    c.effects.push_back({EffectKind::Damage, damage});
    return c;
}

void testRoundLoop()
{
    Battle b(42);
    assert(b.addPlayer(80, std::vector<Card>(10, guard())));
    assert(b.addEnemy(std::make_unique<Combatant>(40), {attack(8), defend(6)}));
    assert(!b.getEnemyIntent(0));
    assert(!b.resolveEnemyTurn());
    assert(b.startBattle());
    assert(b.getEnemyIntent(0)->damage == 8);
    assert(!b.resolveEnemyTurn());
    assert(b.playCard(0, 0) == PlayCardResult::Success);
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.getPhase() == BattlePhase::EnemyTurn);
    assert(b.resolveEnemyTurn());
    assert(b.getTurn() == 2 && b.getCurrentPlayerIndex() == 0);
    assert(b.getPhase() == BattlePhase::PlayerTurn);
    assert(b.getPlayer(0).unit.getHp() == 77);
    assert(b.getPlayer(0).unit.getBlock() == 0);
    assert(b.getPlayer(0).deck.getHandCount() == 5);
    assert(b.getPlayer(0).getEnergy() == 3);
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Defend);
    assert(!b.resolveEnemyTurn());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getTurn() == 3);
    assert(b.getEnemy(0).getBlock() == 6);
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
    // 防御获得的盾能吸收下一轮玩家的攻击；到敌人自身回合才清除。
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getEnemy(0).getBlock() == 0);
    assert(b.getPlayer(0).unit.getHp() == 69);
    std::cout << "Round loop and intent cycle PASS\n";
}

void testCoopMultiHit()
{
    Battle b(42);
    assert(b.addPlayer(80, {guard()}));
    assert(b.addPlayer(65, {}));
    auto e = std::make_unique<Combatant>(40);
    e->addStatus(StatusType::Strength, 2);
    assert(b.addEnemy(std::move(e), {attack(3, 2)}));
    assert(b.startBattle());
    assert(b.playCard(0, 0) == PlayCardResult::Success);
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(!b.resolveEnemyTurn());
    assert(b.getTurn() == 1 && b.getCurrentPlayerIndex() == 1);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPlayer(0).unit.getHp() == 75);
    assert(b.getPlayer(1).unit.getHp() == 55);
    assert(b.getTurn() == 2 && b.getCurrentPlayerIndex() == 0);
    assert(b.getEnemy(0).getStatus(StatusType::Strength) == 2);
    std::cout << "Coop multi-hit and independent shields PASS\n";
}

void testLeftToRightAndDecay()
{
    Battle b(42);
    assert(b.addPlayer(80, {}));
    assert(b.addEnemy(std::make_unique<Combatant>(40),
        {statusIntent(CoreIntentKind::Debuff, StatusType::Vulnerable, 2)}));
    auto e = std::make_unique<Combatant>(40);
    e->addStatus(StatusType::Weak, 2);
    assert(b.addEnemy(std::move(e), {attack(8)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    // 先施加脆弱，再攻击：floor(8 * .75 * 1.5) = 9
    assert(b.getPlayer(0).unit.getHp() == 71);
    assert(b.getPlayer(0).unit.getStatus(StatusType::Vulnerable) == 1);
    assert(b.getEnemy(1).getStatus(StatusType::Weak) == 1);
    std::cout << "Enemy order and once-per-round decay PASS\n";
}

void testPoisonVictory()
{
    Battle b(42);
    assert(b.addPlayer(80, {}));
    auto e = std::make_unique<Combatant>(3);
    e->addPersistentBlock(10);
    e->addStatus(StatusType::Poison, 5);
    assert(b.addEnemy(std::move(e), {attack(100)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPhase() == BattlePhase::Victory);
    assert(b.getEnemy(0).getHp() == 0);
    assert(b.getEnemy(0).getPersistentBlock() == 10);
    assert(b.getPlayer(0).unit.getHp() == 80);
    assert(!b.getEnemyIntent(0));
    assert(!b.resolveEnemyTurn());
    std::cout << "Poison kills before action PASS\n";
}

void testSkipDeadEnemy()
{
    Battle b(42);
    assert(b.addPlayer(80, {strike(10)}));
    assert(b.addEnemy(std::make_unique<Combatant>(5), {attack(100)}));
    assert(b.addEnemy(std::make_unique<Combatant>(40), {attack(6)}));
    assert(b.startBattle());
    assert(b.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(!b.getEnemyIntent(0));
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPlayer(0).unit.getHp() == 74);
    std::cout << "Dead enemy skipped PASS\n";
}

void testSurvivorAndDefeat()
{
    Battle b(42);
    assert(b.addPlayer(80, 3, {}));
    assert(b.addPlayer(65, 10, {}));
    assert(b.addEnemy(std::make_unique<Combatant>(40), {attack(5)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(!b.getPlayer(0).unit.isAlive());
    assert(b.getPlayer(1).unit.getHp() == 5);
    assert(b.getCurrentPlayerIndex() == 1 && b.getTurn() == 2);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPhase() == BattlePhase::Defeat);
    assert(b.getCurrentPlayerIndex() == -1);
    assert(b.getTurn() == 2);
    assert(!b.resolveEnemyTurn());
    std::cout << "Coop survivor and team defeat PASS\n";
}

void testPlayerPoisonDeath()
{
    Battle b(42);
    assert(b.addPlayer(80, 3, {}));
    assert(b.addEnemy(std::make_unique<Combatant>(40),
        {statusIntent(CoreIntentKind::Debuff, StatusType::Poison, 4)}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPhase() == BattlePhase::Defeat);
    assert(b.getPlayer(0).unit.getHp() == 0);
    assert(b.getPlayer(0).getEnergy() == 0);
    assert(b.getPlayer(0).deck.getHandCount() == 0);
    std::cout << "Player poison death before draw PASS\n";
}

void testCoopPlayersBothDieFromPoisonBeforeDraw()
{
    Battle b(43);
    const Card guardCard = guard();
    assert(b.addPlayer(80, 3, std::vector<Card>(10, guardCard)));
    assert(b.addPlayer(65, 3, std::vector<Card>(10, guardCard)));
    assert(b.addEnemy(std::make_unique<Combatant>(40),
        {statusIntent(CoreIntentKind::Debuff, StatusType::Poison, 4)}));
    assert(b.startBattle());
    assert(b.getPlayer(0).deck.getHandCount() == 5);
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.getPlayer(1).deck.getHandCount() == 5);
    assert(b.endTurn(1) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPhase() == BattlePhase::Defeat);
    assert(!b.getPlayer(0).unit.isAlive());
    assert(!b.getPlayer(1).unit.isAlive());
    assert(b.getPlayer(0).deck.getHandCount() == 0);
    assert(b.getPlayer(1).deck.getHandCount() == 0);

    std::uint64_t firstDeath = 0, secondDeath = 0, defeat = 0;
    int deaths = 0, playerDrawsAfterPoison = 0;
    for (const auto& event : b.getEventLog().entries()) {
        if (event.kind == CoreEventKind::Death) {
            if (deaths++ == 0) firstDeath = event.sequence;
            else secondDeath = event.sequence;
        }
        if (event.kind == CoreEventKind::Defeat) defeat = event.sequence;
        if (event.kind == CoreEventKind::System && event.text == "抽牌" &&
            event.turn > 1) ++playerDrawsAfterPoison;
    }
    assert(deaths == 2);
    assert(firstDeath != 0 && secondDeath > firstDeath);
    assert(defeat > secondDeath);
    assert(playerDrawsAfterPoison == 0);
    std::cout << "Co-op players both die to poison before either next-turn draw PASS\n";
}

void testBuffCapAndValidation()
{
    Battle b(42);
    assert(b.addPlayer(80, {}));
    assert(!b.addEnemy(std::make_unique<Combatant>(40), {}));
    assert(!b.addEnemy(std::make_unique<Combatant>(40), {attack(3, 0)}));
    assert(b.getEnemyCount() == 0);
    auto buff = statusIntent(CoreIntentKind::Buff, StatusType::Strength, 2);
    buff.strengthCap = 4;
    assert(b.addEnemy(std::make_unique<Combatant>(40), {buff}));
    assert(b.startBattle());
    for (int n = 0; n < 3; ++n)
    {
        assert(b.endTurn(0) == PlayCardResult::Success);
        assert(b.resolveEnemyTurn());
        assert(b.getEnemy(0).getStatus(StatusType::Strength) == (n == 0 ? 2 : 4));
    }
    std::cout << "Buff cap and invalid intent rejection PASS\n";
}

void testStrictIntentFieldValidation()
{
    const auto rejected = [](CoreEnemyIntent intent) {
        Battle battle(9);
        assert(battle.addPlayer(30, {}));
        assert(!battle.addEnemy(std::make_unique<Combatant>(20), {intent}));
        assert(battle.getEnemyCount() == 0);
    };

    CoreEnemyIntent intent = attack(3);
    intent.block = 1;
    rejected(intent);

    intent = defend(4);
    intent.damage = 1;
    rejected(intent);

    intent = statusIntent(CoreIntentKind::Debuff, StatusType::Poison, 2);
    intent.damage = 1;
    rejected(intent);

    intent = CoreEnemyIntent{};
    intent.kind = CoreIntentKind::Burrow;
    intent.stacks = 1;
    rejected(intent);

    intent = CoreEnemyIntent{};
    intent.kind = CoreIntentKind::Stunned;
    intent.block = 1;
    rejected(intent);

    intent = CoreEnemyIntent{};
    intent.kind = CoreIntentKind::Unknown;
    intent.damageMin = 1;
    intent.damageMax = 2;
    rejected(intent);

    intent = statusIntent(CoreIntentKind::Debuff, StatusType::Strength, -1);
    intent.stacksMin = 1;
    intent.stacksMax = 2;
    rejected();

    // Legitimate defaults and supported intent-specific fields remain valid.
    Battle valid(10);
    assert(valid.addPlayer(30, {}));
    auto attackWithVulnerable = attack(5);
    attackWithVulnerable.status = StatusType::Vulnerable;
    attackWithVulnerable.stacks = 2;
    assert(valid.addEnemy(std::make_unique<Combatant>(20), {attackWithVulnerable}));
    auto attackWithRandomVulnerable = attack(5);
    attackWithRandomVulnerable.status = StatusType::Vulnerable;
    attackWithRandomVulnerable.stacks = 1;
    attackWithRandomVulnerable.stacksMin = 1;
    attackWithRandomVulnerable.stacksMax = 2;
    Battle randomized(11);
    assert(randomized.addPlayer(30, {}));
    assert(randomized.addEnemy(std::make_unique<Combatant>(20), {attackWithRandomVulnerable}));
    CoreEnemyIntent randomStrengthCurse =
        statusIntent(CoreIntentKind::Debuff, StatusType::Strength, -2);
    randomStrengthCurse.stacksMin = -2;
    randomStrengthCurse.stacksMax = -1;
    Battle strengthRange(12);
    assert(strengthRange.addPlayer(30, {}));
    assert(strengthRange.addEnemy(std::make_unique<Combatant>(20), {randomStrengthCurse}));
    std::cout << "Strict intent-specific field validation PASS\n";
}

struct InvalidRuleProviderConfig { int mode = 0; };
static bool invalidRuleProviderLoad(const void* raw, CoreEnemyKind kind, EnemySlot& slot) {
    const auto& config = *static_cast<const InvalidRuleProviderConfig*>(raw);
    slot.kind = kind;
    slot.unit = std::make_unique<Combatant>(40);
    slot.pattern = {attack(5)};
    if (config.mode == 1) {
        slot.stunAtPercent = 50;
        slot.stunIntent.kind = CoreIntentKind::Stunned;
        slot.stunText = "unexpected stun";
    } else if (config.mode == 2) {
        slot.maxRoars = 1;
        slot.burrowAtPercent = 30;
        slot.burrowIntent.kind = CoreIntentKind::Burrow;
        slot.burrowIntent.block = 5;
        slot.burrowText = "burrow";
        // Missing roarFallback must make this RockBeast invalid.
    } else if (config.mode == 3) {
        slot.stunAtPercent = 50;
        slot.stunIntent.kind = CoreIntentKind::Stunned;
        slot.stunText = "stun";
        // Gatekeeper requires a phase-two pattern as well.
    } else if (config.mode == 4) {
        slot.pattern.assign(65, attack(5));
    } else if (config.mode == 5) {
        slot.roarFallback.damage = 1; // ignored fields on an inactive fallback are invalid too
    }
    return true;
}
static void testRuleProviderBoundaryValidation() {
    const RuleEnemyProvider previous = ruleEnemyProvider();
    struct RestoreProvider {
        RuleEnemyProvider value;
        ~RestoreProvider() { ruleEnemyProvider() = value; }
    } restore{previous};

    InvalidRuleProviderConfig config;
    const auto rejected = [&](CoreEnemyKind kind, int mode) {
        config.mode = mode;
        ruleEnemyProvider() = {&config, &invalidRuleProviderLoad};
        Battle battle(100 + mode);
        assert(battle.addPlayer(40, {}));
        assert(!battle.addRuleEnemy(kind));
    };
    rejected(CoreEnemyKind::Slime, 1);       // boss-only mechanic on an ordinary enemy
    rejected(CoreEnemyKind::RockBeast, 2);   // missing roar fallback
    rejected(CoreEnemyKind::Gatekeeper, 3);  // missing phase-two pattern
    rejected(CoreEnemyKind::Slime, 4);       // unbounded intent cycle
    rejected(CoreEnemyKind::Slime, 5);       // ignored inactive-special fields

    ruleEnemyProvider() = {&config, &invalidRuleProviderLoad};
    Battle generic(200);
    assert(generic.addPlayer(40, {}));
    assert(!generic.addRuleEnemy(CoreEnemyKind::Generic));
    assert(!generic.addRuleEnemy(static_cast<CoreEnemyKind>(99)));
    std::cout << "Custom rule-enemy provider cannot bypass core contracts PASS\\n";
}

int main()
{
    testRoundLoop();
    testCoopMultiHit();
    testLeftToRightAndDecay();
    testPoisonVictory();
    testSkipDeadEnemy();
    testSurvivorAndDefeat();
    testPlayerPoisonDeath();
    testCoopPlayersBothDieFromPoisonBeforeDraw();
    testBuffCapAndValidation();
    testStrictIntentFieldValidation();
    testRuleProviderBoundaryValidation();
    std::cout << "\nAll Battle enemy tests passed!\n";
}
