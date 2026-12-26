#include "Battle.h"
#include <cassert>
#include <iostream>
#include <algorithm>
#include <limits>

using K = CoreEventKind;
Card card(EffectKind kind,int value,TargetType target=TargetType::Enemy,CardType type=CardType::Skill) {
    Card c; c.id="test"; c.name="Test"; c.type=type; c.target=target; c.cost=0;
    CardEffect e; e.kind=kind; e.value=value; c.effects={e}; return c;
}
int count(const Battle& b,K kind) {
    const auto& log=b.getEventLog().entries();
    return static_cast<int>(std::count_if(log.begin(),log.end(),[&](const auto& e){return e.kind==kind;}));
}
void damageAndDeath() {
    Battle b(1); assert(b.addPlayer(80,{card(EffectKind::Damage,30,TargetType::Enemy,CardType::Attack)}));
    auto enemy=std::make_unique<Combatant>(10); enemy->addBlock(5); enemy->addPersistentBlock(4);
    assert(b.addEnemy(std::move(enemy))); assert(b.startBattle()); assert(b.addRelic(0,"veteran_gloves")==false);
    auto seq=b.getEventLog().lastSequence(); b.setEventRevision(2);
    assert(b.playCard(0,0,99)==PlayCardResult::InvalidTarget); assert(b.getEventLog().lastSequence()==seq);
    assert(b.playCard(0,0,0)==PlayCardResult::Success);
    const auto& es=b.getEventLog().entries(); assert(es.back().kind==K::Victory);
    std::vector<CoreBattleEvent> recent; for(auto& e:es) if(e.sequence>seq)recent.push_back(e);
    assert(recent.size()==6); assert(recent[0].kind==K::CardPlayed);
    assert(recent[1].kind==K::Block&&recent[1].value==-5&&recent[1].before==5&&recent[1].after==0);
    assert(recent[2].kind==K::Block&&recent[2].value==-4&&recent[2].detail=="persistentBlock");
    assert(recent[3].kind==K::Damage&&recent[3].value==10&&recent[3].before==10&&recent[3].after==0&&recent[3].detail.find("30")!=std::string::npos);
    assert(recent[4].kind==K::Death); for(auto& e:recent)assert(e.revision==2&&e.turn==1);
    assert(count(b,K::Death)==1&&count(b,K::Victory)==1);
    std::cout<<"Damage, both shields, overkill, death and ordering PASS\n";
}
void poisonAndChain() {
    Battle b(2); auto c=card(EffectKind::Poison,3);
    assert(b.addPlayer(80,{c})); assert(b.configureChainCast(0,1,3)); assert(b.addRelic(0,"relic_poison"));
    assert(b.addEnemy(std::make_unique<Combatant>(100))); assert(b.startBattle());
    assert(b.playCard(0,0,0)==PlayCardResult::Success);
    assert(count(b,K::CardPlayed)==1&&count(b,K::ChainCast)==3&&count(b,K::RelicTriggered)==4&&count(b,K::StatusApplied)==8);
    assert(b.getEnemy(0).getStatus(StatusType::Poison)==16);
    assert(b.endTurn(0)==PlayCardResult::Success); assert(b.resolveEnemyTurn());
    bool damage=false,tick=false; for(auto& e:b.getEventLog().entries()) {
        if(e.kind==K::Damage&&e.target==1&&e.value==16&&e.before==100&&e.after==84) damage=true;
        if(e.kind==K::StatusTick&&e.detail=="poison"&&e.before==16&&e.after==15&&e.value==-1)tick=true;
    } assert(damage&&tick);
    std::cout<<"Chain, venom, poison damage and tick PASS\n";
}
void powerAndRelic() {
    Battle b(3); auto p=card(EffectKind::AddPower,3,TargetType::Self,CardType::Power); p.effects[0].powerId="metallicize";
    assert(b.addPlayer(80,{p,card(EffectKind::Damage,6,TargetType::Enemy,CardType::Attack)}));
    assert(b.addRelic(0,"veteran_gloves")); assert(b.addRelic(0,"relic_iron_wall"));
    assert(b.addEnemy(std::make_unique<Combatant>(100))); assert(b.startBattle());
    assert(count(b,K::RelicTriggered)==1); int index=0; for(auto& c:b.getPlayer(0).deck.getHand()){if(c.card.type==CardType::Power)break;++index;}
    assert(b.playCard(0,index)==PlayCardResult::Success); assert(b.playCard(0,0,0)==PlayCardResult::Success);
    assert(b.endTurn(0)==PlayCardResult::Success); assert(b.getPlayer(0).unit.getBlock()==3);
    assert(count(b,K::PowerTriggered)==2&&count(b,K::RelicTriggered)==2);
    bool doubled=false;for(auto& e:b.getEventLog().entries())if(e.kind==K::Damage&&e.value==12)doubled=true;assert(doubled);
    std::cout<<"Power and relic trigger events PASS\n";
}
void multiEnemyPoisonSettlement() {
    Battle b(44);
    const auto poison = card(EffectKind::Poison, 1);
    assert(b.addPlayer(80, {poison, poison}));
    CoreEnemyIntent wait;
    wait.kind = CoreIntentKind::Attack;
    wait.damage = 1;
    assert(b.addEnemy(std::make_unique<Combatant>(1), {wait}));
    assert(b.addEnemy(std::make_unique<Combatant>(1), {wait}));
    assert(b.startBattle());
    assert(b.playCard(0, 0, 0) == PlayCardResult::Success);
    assert(b.playCard(0, 0, 1) == PlayCardResult::Success);
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
    assert(b.getPhase() == BattlePhase::Victory);
    assert(count(b, K::Death) == 2);
    assert(count(b, K::Victory) == 1);
    assert(count(b, K::Defeat) == 0);
    const auto& events = b.getEventLog().entries();
    std::uint64_t lastDeath = 0, victory = 0;
    for (const auto& event : events) {
        if (event.kind == K::Death) lastDeath = event.sequence;
        if (event.kind == K::Victory) victory = event.sequence;
    }
    assert(lastDeath != 0 && victory > lastDeath);
    std::cout << "Multi-enemy poison deaths settle once after the final death PASS\n";
}
void multiEnemyTurnEndRelicSettlement() {
    Battle b(45);
    assert(b.addPlayer(80, {}));
    assert(b.addRelic(0, "relic_ember"));
    CoreEnemyIntent wait;
    wait.kind = CoreIntentKind::Attack;
    wait.damage = 0;
    assert(b.addEnemy(std::make_unique<Combatant>(2), {wait}));
    assert(b.addEnemy(std::make_unique<Combatant>(2), {wait}));
    assert(b.startBattle());
    assert(b.endTurn(0) == PlayCardResult::Success);
    assert(b.getPhase() == BattlePhase::Victory);
    assert(count(b, K::Death) == 2);
    assert(count(b, K::Victory) == 1);
    assert(count(b, K::Defeat) == 0);

    std::uint64_t lastDeath = 0, victory = 0;
    int enemyTurnStarts = 0;
    const auto& events = b.getEventLog().entries();
    for (const auto& event : events) {
        if (event.kind == K::Death) lastDeath = event.sequence;
        if (event.kind == K::Victory) victory = event.sequence;
        if (event.kind == K::TurnStart && event.actor > 0) ++enemyTurnStarts;
        assert(event.revision == 1);
    }
    assert(lastDeath != 0 && victory > lastDeath);
    assert(enemyTurnStarts == 0); // End-turn relic victory skips the enemy phase.
    std::cout << "Multi-enemy end-turn relic kills settle before enemy phase PASS\n";
}
void capacity() {
    BattleEventLog log; for(int i=0;i<205;++i){CoreBattleEvent e;e.value=i;assert(log.push(e));}
    assert(log.entries().size()==200&&log.entries().front().sequence==6&&log.lastSequence()==205);
    for(std::size_t i=0;i<200;++i)assert(log.entries()[i].sequence==i+6);
    std::cout<<"200-entry bounded log PASS\n";
}
void restoredCursorGap() {
    BattleEventLog restored(500);
    assert(restored.entries().empty());
    assert(restored.hasGapSince(0));
    assert(restored.hasGapSince(499));
    assert(!restored.hasGapSince(500));
    assert(restored.hasGapSince(501));

    BattleEventLog rolled;
    for (int i = 0; i < 205; ++i) assert(rolled.push(CoreBattleEvent{}));
    assert(rolled.hasGapSince(4));
    assert(!rolled.hasGapSince(5));
    assert(!rolled.hasGapSince(205));
    assert(rolled.hasGapSince(206));
    std::cout << "Restored empty cursor and retained suffix gap detection PASS\n";
}
void sequenceExhaustion() {
    const auto max = (std::numeric_limits<std::uint64_t>::max)();
    BattleEventLog log(max - 1);
    CoreBattleEvent event;
    assert(log.push(event));
    assert(log.lastSequence() == max);
    assert(log.exhausted()); // No sequence remains for the next mutation.
    assert(log.entries().size() == 1);
    assert(log.entries().front().sequence == max);
    assert(!log.push(event));
    assert(log.exhausted());
    assert(log.entries().size() == 1);
    assert(log.lastSequence() == max);
    std::cout<<"Event sequence exhaustion does not wrap PASS\n";
}
int main(){damageAndDeath();poisonAndChain();powerAndRelic();multiEnemyPoisonSettlement();multiEnemyTurnEndRelicSettlement();capacity();restoredCursorGap();sequenceExhaustion();std::cout<<"All Battle event tests passed!\n";}
