#include "Battle.h"
#include <cassert>
#include <iostream>

static Card strike(int amount) {
    Card c; c.id = "strike"; c.cost = 0; c.type = CardType::Attack;
    c.target = TargetType::Enemy; c.effects.push_back({EffectKind::Damage, amount}); return c;
}
static Card guard(int amount) {
    Card c; c.id = "guard"; c.cost = 0; c.type = CardType::Skill;
    c.target = TargetType::Self; c.effects.push_back({EffectKind::Block, amount}); return c;
}
static void nextRound(Battle& b) {
    while (b.getPhase() == BattlePhase::PlayerTurn)
        assert(b.endTurn(b.getCurrentPlayerIndex()) == PlayCardResult::Success);
    if (b.getPhase() == BattlePhase::EnemyTurn) assert(b.resolveEnemyTurn());
}
static void testBurrow() {
    Battle b(1); assert(b.addPlayer(500, {strike(27), strike(1)}));
    assert(b.addRuleEnemy(CoreEnemyKind::RockBeast)); assert(b.startBattle());
    int h = b.getPlayer(0).deck.getHand()[0].card.effects[0].value == 27 ? 0 : 1;
    assert(b.playCard(0,h,0)==PlayCardResult::Success); assert(b.getEnemy(0).getHp()==13);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Attack);
    assert(b.playCard(0,0,0)==PlayCardResult::Success); assert(b.getEnemy(0).getHp()==12);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Burrow); assert(b.getEnemyIntent(0)->block==8);
    assert(b.getEnemy(0).getPersistentBlock()==0); nextRound(b);
    assert(b.getPlayer(0).unit.getHp()==500); assert(b.getEnemy(0).getPersistentBlock()==8);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Attack);
    h = b.getPlayer(0).deck.getHand()[0].card.effects[0].value==1?0:1;
    assert(b.playCard(0,h,0)==PlayCardResult::Success); assert(b.getEnemy(0).getPersistentBlock()==7);
    nextRound(b); assert(b.getEnemyIntent(0)->kind!=CoreIntentKind::Burrow);
    std::cout<<"T16-T17 Burrow threshold and one-time persistent shield PASS\n";
}
static void testRoar() {
    Battle b(2); assert(b.addPlayer(500,{})); assert(b.addRuleEnemy(CoreEnemyKind::RockBeast)); assert(b.startBattle());
    int buffs=0;
    for(int i=0;i<10;++i) { auto intent=*b.getEnemyIntent(0);
        if(intent.kind==CoreIntentKind::Buff) ++buffs;
        else assert(intent.kind==CoreIntentKind::Attack && intent.damage>=9 && intent.damage<=13);
        nextRound(b); assert(b.getEnemy(0).getStatus(StatusType::Strength)<=4);
    }
    assert(buffs==2 && b.getEnemy(0).getStatus(StatusType::Strength)==4);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Attack);
    std::cout<<"T18 Roar count and strength cap PASS\n";
}
static void testBoss() {
    Battle b(3); assert(b.addPlayer(500,{strike(59),strike(1)}));
    assert(b.addRuleEnemy(CoreEnemyKind::Gatekeeper)); assert(b.startBattle());
    int h=b.getPlayer(0).deck.getHand()[0].card.effects[0].value==59?0:1;
    assert(b.playCard(0,h,0)==PlayCardResult::Success); assert(b.getEnemy(0).getHp()==61);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Attack);
    assert(b.playCard(0,0,0)==PlayCardResult::Success); assert(b.getEnemy(0).getHp()==60);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Stunned); nextRound(b);
    assert(b.getPlayer(0).unit.getHp()==500); assert(b.getEnemyIntent(0)->damage==10);
    h=b.getPlayer(0).deck.getHand()[0].card.effects[0].value==1?0:1;
    assert(b.playCard(0,h,0)==PlayCardResult::Success); assert(b.getEnemy(0).getHp()==59);
    assert(b.getEnemyIntent(0)->kind!=CoreIntentKind::Stunned); nextRound(b);
    auto intent=*b.getEnemyIntent(0); assert(intent.kind==CoreIntentKind::Attack && intent.damage==18 && intent.stacks==2);
    int hp=b.getPlayer(0).unit.getHp(); nextRound(b);
    assert(b.getPlayer(0).unit.getHp()==hp-18);
    assert(b.getPlayer(0).unit.getStatus(StatusType::Vulnerable)==1); // full-round decay
    std::cout<<"T19-T21 Boss stun once, phase two and heavy strike PASS\n";
}
static void testSkeleton() {
    Battle b(4); assert(b.addPlayer(500,{})); assert(b.addRuleEnemy(CoreEnemyKind::SkeletonMage)); assert(b.startBattle());
    for(int r=0;r<12;++r){ auto i=*b.getEnemyIntent(0);
        if(r%4==0){ assert(i.kind==CoreIntentKind::Debuff && i.stacks>=-2 && i.stacks<=-1);
            int prev=b.getPlayer(0).unit.getStatus(StatusType::Strength); nextRound(b);
            assert(b.getPlayer(0).unit.getStatus(StatusType::Strength)==(std::max)(-3,prev+i.stacks)); }
        else if(r%4==2){assert(i.kind==CoreIntentKind::Defend && i.block>=8 && i.block<=11); nextRound(b); assert(b.getEnemy(0).getBlock()==i.block);}
        else {assert(i.kind==CoreIntentKind::Attack && i.damage==8);nextRound(b);}
    }
    assert(b.getPlayer(0).unit.getStatus(StatusType::Strength)==-3);
    std::cout<<"Skeleton curse, defense and negative strength cap PASS\n";
}
static void testSlime() {
    // Put a second enemy after the slime. Its 7 damage lets us observe shield loss
    // even though startPlayerTurn clears leftover shield before the next snapshot.
    Battle b(5); assert(b.addPlayer(500,{guard(8)})); assert(b.addPlayer(500,{guard(3)}));
    assert(b.addRuleEnemy(CoreEnemyKind::Slime)); CoreEnemyIntent hit; hit.kind=CoreIntentKind::Attack; hit.damage=7;
    assert(b.addEnemy(std::make_unique<Combatant>(100),{hit})); assert(b.startBattle());
    assert(b.getEnemy(0).getMaxHp()>=17 && b.getEnemy(0).getMaxHp()<=18);
    for(int i=0;i<4;++i) nextRound(b);
    assert(b.getEnemyIntent(0)->kind==CoreIntentKind::Debuff && b.getEnemyIntent(0)->shieldLoss==6);
    int hp0=b.getPlayer(0).unit.getHp(), hp1=b.getPlayer(1).unit.getHp();
    assert(b.playCard(0,0)==PlayCardResult::Success); assert(b.endTurn(0)==PlayCardResult::Success);
    assert(b.playCard(1,0)==PlayCardResult::Success); assert(b.endTurn(1)==PlayCardResult::Success); assert(b.resolveEnemyTurn());
    assert(b.getPlayer(0).unit.getHp()==hp0-5); // 8-6 shield leaves 2
    assert(b.getPlayer(1).unit.getHp()==hp1-7); // 3 shield lost, no HP cost from corrosion itself
    std::cout<<"Slime corrosion never damages HP and affects both players PASS\n";
}
static void testKilledAndHooks() {
    Battle b(6); assert(b.addPlayer(80,{strike(40)})); assert(b.addRuleEnemy(CoreEnemyKind::RockBeast));
    assert(b.startBattle()); assert(b.playCard(0,0,0)==PlayCardResult::Success);
    assert(b.getPhase()==BattlePhase::Victory && !b.getEnemyIntent(0) && b.getEnemy(0).getPersistentBlock()==0);
    Battle c(7); assert(c.addPlayer(500,{strike(59)})); assert(c.addRuleEnemy(CoreEnemyKind::Gatekeeper));
    assert(c.addRelic(0,"relic_ember")); assert(c.startBattle()); assert(c.playCard(0,0,0)==PlayCardResult::Success);
    assert(c.getEnemy(0).getHp()==61); nextRound(c); // ember triggers stun before enemy action
    assert(c.getEnemy(0).getHp()==59 && c.getPlayer(0).unit.getHp()==500 && c.getEnemyIntent(0)->damage==10);
    std::cout<<"Dead enemy cannot burrow; relic damage triggers boss threshold PASS\n";
}
static void testSeed() {
    Battle a(8),b(8); for(auto* p:{&a,&b}) {assert(p->addPlayer(500,{}));assert(p->addRuleEnemy(CoreEnemyKind::RockBeast));assert(p->addRuleEnemy(CoreEnemyKind::Slime));assert(p->startBattle());}
    for(int i=0;i<8;++i){auto x=*a.getEnemyIntent(0),y=*b.getEnemyIntent(0);assert(x.kind==y.kind && x.damage==y.damage);assert(a.getEnemyIntent(0)->damage==x.damage); nextRound(a);nextRound(b);assert(a.getPlayer(0).unit.getHp()==b.getPlayer(0).unit.getHp());}
    std::cout<<"Seeded intent and read-only queries PASS\n";
}
static bool loadDualThresholdEnemy(const void*, CoreEnemyKind kind, EnemySlot& slot) {
    if (kind != CoreEnemyKind::Generic) return false;
    slot.kind = kind;
    slot.unit = std::make_unique<Combatant>(100);
    CoreEnemyIntent wait; wait.kind = CoreIntentKind::Defend; wait.block = 0;
    slot.pattern = {wait};
    slot.burrowAtPercent = 80;
    slot.burrowIntent.kind = CoreIntentKind::Burrow;
    slot.burrowIntent.block = 5;
    slot.burrowText = "测试遁地";
    slot.stunAtPercent = 60;
    slot.stunIntent.kind = CoreIntentKind::Stunned;
    slot.stunText = "测试眩晕";
    CoreEnemyIntent phaseTwo; phaseTwo.kind = CoreIntentKind::Attack;
    phaseTwo.damage = 1; phaseTwo.hits = 1;
    slot.phaseTwoPattern = {phaseTwo};
    return true;
}
static void testOrdinaryBurrowAdvancesPattern() {
    Battle b(11);
    assert(b.addPlayer(500, {}));
    CoreEnemyIntent burrow; burrow.kind = CoreIntentKind::Burrow; burrow.block = 3;
    CoreEnemyIntent attack; attack.kind = CoreIntentKind::Attack; attack.damage = 2;
    assert(b.addEnemy(std::make_unique<Combatant>(30), {burrow, attack}));
    assert(b.startBattle());
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Burrow);
    nextRound(b);
    assert(b.getEnemy(0).getPersistentBlock() == 3);
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
    std::cout << "Ordinary Burrow intent advances its configured pattern PASS\\n";
}
static void testSimultaneousSpecialThresholds() {
    auto& provider = ruleEnemyProvider();
    const RuleEnemyProvider previous = provider;
    provider = {nullptr, &loadDualThresholdEnemy};
    Battle b(10);
    assert(b.addPlayer(500, {strike(50)}));
    assert(b.addRuleEnemy(CoreEnemyKind::Generic));
    assert(b.startBattle());
    assert(b.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(b.getEnemy(0).getHp() == 50);
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Stunned);
    nextRound(b);
    // The stun resolves first and transitions to phase two; the crossed burrow
    // remains pending rather than being marked as consumed and discarded.
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Burrow);
    nextRound(b);
    assert(b.getEnemy(0).getPersistentBlock() == 5);
    assert(b.getEnemyIntent(0)->kind == CoreIntentKind::Attack);
    int burrowEvents = 0, stunEvents = 0;
    for (const auto& event : b.getEventLog().entries()) {
        if (event.text == "测试遁地") ++burrowEvents;
        if (event.text == "测试眩晕") ++stunEvents;
    }
    assert(burrowEvents == 1 && stunEvents == 1);
    provider = previous;
    std::cout << "Simultaneous stun/burrow thresholds queue and resolve exactly once PASS\n";
}
int main(){testOrdinaryBurrowAdvancesPattern();testSimultaneousSpecialThresholds();testBurrow();testRoar();testBoss();testSkeleton();testSlime();testKilledAndHooks();testSeed();std::cout<<"All special enemy tests passed!\n";}
