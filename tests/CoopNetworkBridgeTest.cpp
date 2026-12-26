#include "adapters/CoopNetworkBridge.h"
#include <cassert>
#include <iostream>
#include <limits>

using sts::Error;
class CoopContent final : public sts::BattleContentSource {
public:
    bool valid=true;
    bool throwUnknown=false;
    int enemyCount=1;
    std::string guestName = "Guest";
    std::string lastEnemyName = "enemy";
    CoreEnemyKind enemyKind=CoreEnemyKind::Generic;
    int chainConfig=0;
    std::vector<sts::Character> characters() const override {
        if(throwUnknown) throw 7;
        sts::Character a; a.id="hayek"; a.name="Warrior"; a.maxHp=80; a.energy=3;
        a.deck={"strike","strike","guard","finish"}; a.relics={"veteran_gloves"};
        auto b=a; b.id="small"; b.name=guestName; b.maxHp=5; b.relics.clear();
        auto c=a; c.id="lyanli"; c.maxHp=65; c.relics={"star_poker"};
        c.chainChance=0.6; c.maxChain=3;
        if(chainConfig!=0) {
            c.chainConfigured=true;
            if(chainConfig==1) c.chainChance=std::numeric_limits<double>::quiet_NaN();
            if(chainConfig==2) c.chainChance=-0.1;
            if(chainConfig==3) { c.chainChance=0.0; c.maxChain=-1; }
        }
        auto d=c; d.id="lainly"; return {a,b,c,d};
    }
    std::optional<::Card> coreCard(const sts::CardId& id) const override {
        ::Card c; c.id=id; c.name=id; c.cost=1;
        CardEffect e;
        if(id=="strike" || id=="finish") { c.type=CardType::Attack; c.target=TargetType::Enemy;
            e.kind=EffectKind::Damage; e.value=id=="strike"?6:100; }
        else if(id=="guard") { c.type=CardType::Skill; c.target=TargetType::Self; e.kind=EffectKind::Block; e.value=5; }
        else return std::nullopt;
        c.effects={e}; return c;
    }
    std::optional<sts::Card> card(const sts::CardId& id) const override {
        auto c=coreCard(id); if(!c) return std::nullopt;
        sts::Card out; out.id=id;out.name=id;out.cost=c->cost;
        out.type=c->type==CardType::Attack?sts::Type::Attack:sts::Type::Skill;
        out.target=c->target==TargetType::Enemy?sts::Target::Enemy:sts::Target::Self;
        return out;
    }
    sts::Pools rewardPools(const std::string&) const override {return {};}
    std::optional<std::vector<sts::CoreEncounterEnemy>> encounter(const sts::BattleInput&) const override {
        if(!valid) return std::nullopt;
        if(enemyKind!=CoreEnemyKind::Generic) return std::vector<sts::CoreEncounterEnemy>{{lastEnemyName,0,{},enemyKind}};
        CoreEnemyIntent attack; attack.kind=CoreIntentKind::Attack;attack.damage=8;
        std::vector<sts::CoreEncounterEnemy> enemies(enemyCount, {"enemy",24,{attack}});
        if (!enemies.empty()) enemies.back().name = lastEnemyName;
        return enemies;
    }
};
static sts::CoopBattleInput input(std::uint64_t id=1, std::string a="hayek", std::string b="hayek") {
    sts::CoopBattleInput in;in.battleId=id;in.seed=42;in.characterIds={a,b};return in;
}
static void testChainConfigurationValidation() {
    auto source=std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    const auto in=input(77,"lyanli","hayek");
    for(int invalid=1;invalid<=3;++invalid) {
        source->chainConfig=invalid;
        assert(bridge.start(in).code==Error::BadCharacter);
        assert(!bridge.snapshot());
    }
    source->chainConfig=0;
    assert(bridge.start(in).code==Error::Ok);
    assert(bridge.snapshot() && bridge.snapshot()->battleId==77);
    std::cout<<"Co-op invalid chain configuration rejected; same-ID retry PASS\n";
}
static void testUnknownInitializationException() {
    auto source=std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    const auto in=input(78);
    source->throwUnknown=true;
    assert(bridge.start(in).code==Error::BadResult);
    assert(!bridge.snapshot() && !bridge.outcome());
    source->throwUnknown=false;
    assert(bridge.start(in).code==Error::Ok);
    assert(bridge.snapshot() && bridge.snapshot()->battleId==78);
    std::cout<<"Co-op unknown content-source exception contained; same-ID retry PASS\n";
}
static void testStartNames(bool explicitEncounter) {
    auto source = std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    sts::net::CoopEncounter config;
    const auto start = [&](const sts::CoopBattleInput& in) {
        return explicitEncounter ? bridge.start(in, config) : bridge.start(in);
    };
    // Exercise the legacy single-enemy fields and a content-provided rule enemy.
    source->enemyKind = CoreEnemyKind::SkeletonMage;
    auto& singleName = explicitEncounter ? config.name : source->lastEnemyName;
    singleName.clear();
    assert(start(input(40)).code == Error::BadResult && !bridge.snapshot());
    const auto limit = std::string(253, 'x') + u8"敌";
    assert(limit.size() == 256);
    singleName = limit + "!";
    assert(start(input(40)).code == Error::BadResult && !bridge.snapshot());
    singleName = limit;
    assert(start(input(40)).code == Error::Ok);
    const auto initial = *bridge.snapshot();
    assert(initial.enemy.name == limit);
    CardInstanceId finish = 0;
    for (const auto& c : initial.players[0].hand) if (c.card == "finish") finish = c.instance;
    assert(finish && bridge.playCard(0, 40, 1, finish, 2).code == Error::Ok);
    const auto previous = *bridge.snapshot();
    const auto cursor = bridge.eventsAfter(40, 0).core.nextCursor;
    assert(previous.won == true && cursor > 0);

    source->enemyKind = CoreEnemyKind::Generic;
    source->enemyCount = 2;
    config.enemies.resize(2);
    auto& lastName = explicitEncounter ? config.enemies.back().name : source->lastEnemyName;
    const auto next = input(41, "hayek", "small");
    const auto reject = [&](const sts::CoopBattleInput& in, Error expected) {
        assert(start(in).code == expected);
        const auto saved = *bridge.snapshot();
        assert(saved.battleId == 40 && saved.revision == previous.revision && saved.won == true);
        assert(saved.enemies.size() == 1 && saved.enemy.name == limit && saved.enemy.hp == 0);
        assert(saved.players[1].unit.name == previous.players[1].unit.name);
        assert(bridge.outcome()->battleId == 40 && bridge.outcome()->won);
        const auto batch = bridge.eventsAfter(40, cursor);
        assert(batch.core.code == Error::Ok && batch.core.nextCursor == cursor && batch.events.empty());
        assert(bridge.eventsAfter(41, 0).core.code == Error::Stale);
    };
    for (const auto& invalid : {std::string{}, limit + "!"}) {
        lastName = invalid;
        reject(next, Error::BadResult);
        lastName = limit;
        source->guestName = invalid;
        reject(next, Error::BadCharacter);
        reject(input(41, "small", "hayek"), Error::BadCharacter);
        source->guestName = limit;
    }
    assert(start(next).code == Error::Ok);
    const auto fresh = *bridge.snapshot();
    assert(fresh.battleId == 41 && fresh.revision == 1 && !fresh.won);
    assert(fresh.players[1].unit.name == limit && fresh.enemies.size() == 2 && fresh.enemies.back().name == limit);
    std::cout << (explicitEncounter ? "Explicit encounter" : "Content source")
              << " name bounds, preserved settlement and same-ID retry PASS\n";
}
static void testEventGapRequiresSnapshotRecovery() {
    auto source=std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    sts::net::CoopEncounter encounter;
    encounter.enemies={{10000,"passive",{{sts::IntentKind::Defend,0,0,0,0,{}}}}};
    constexpr std::uint64_t battleId=80;
    assert(bridge.start(input(battleId),encounter).code==Error::Ok);
    std::uint64_t revision=1;
    // Generate more than BattleEventLog::Capacity events without damaging
    // either player, so cursor zero is guaranteed to fall behind the log.
    for(int round=0;round<80;++round) {
        auto snap=bridge.snapshot();
        assert(snap && snap->activeSlot==0);
        assert(bridge.endTurn(0,battleId,revision++).code==Error::Ok);
        snap=bridge.snapshot();
        assert(snap && snap->activeSlot==1);
        assert(bridge.endTurn(1,battleId,revision++).code==Error::Ok);
    }
    const auto batch=bridge.eventsAfter(battleId,0);
    assert(batch.core.code==Error::Ok && batch.core.gap);
    assert(batch.core.firstAvailable>1 && batch.core.nextCursor>=batch.core.firstAvailable);
    // Never expose a retained suffix as if it were a complete incremental update.
    assert(batch.core.events.empty() && batch.events.empty());
    const auto current=bridge.snapshot();
    assert(current && current->battleId==battleId && current->revision==revision);
    std::cout<<"Co-op event gap requires full snapshot recovery PASS\n";
}
static void testEveryWireIntentVariant() {
    auto source=std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    sts::net::CoopEncounter encounter;
    encounter.enemies={{
        1000,"all-intents",{
            {sts::IntentKind::Attack,8,1,0,0,{}},
            {sts::IntentKind::Defend,0,0,5,0,{}},
            {sts::IntentKind::Buff,0,0,0,2,"strength"},
            {sts::IntentKind::Debuff,0,0,0,-2,"strength"},
            {sts::IntentKind::Debuff,0,0,0,2,"poison"},
            {sts::IntentKind::Burrow,0,0,4,0,{}},
            {sts::IntentKind::Stunned,0,0,0,0,{}},
            {sts::IntentKind::Unknown,0,0,0,0,{}}
        }
    }};
    constexpr std::uint64_t id=81;
    assert(bridge.start(input(id),encounter).code==Error::Ok);
    const sts::IntentKind expected[]={
        sts::IntentKind::Attack, sts::IntentKind::Defend, sts::IntentKind::Buff,
        sts::IntentKind::Debuff, sts::IntentKind::Debuff, sts::IntentKind::Burrow,
        sts::IntentKind::Stunned, sts::IntentKind::Unknown
    };
    for (int index=0; index<8; ++index) {
        const auto current=bridge.snapshot();
        assert(current && current->enemies.front().intent);
        assert(current->enemies.front().intent->kind==expected[index]);
        assert(bridge.endTurn(0,id,static_cast<std::uint64_t>(1+2*index)).code==Error::Ok);
        assert(bridge.endTurn(1,id,static_cast<std::uint64_t>(2+2*index)).code==Error::Ok);
    }
    const auto wrapped=bridge.snapshot();
    assert(wrapped && wrapped->enemies.front().intent->kind==sts::IntentKind::Attack);
    assert(bridge.abandonBattle(id).code==Error::Ok);
    std::cout << "All valid wire intent variants survive conversion and core validation PASS\\n";
}
static void testMultiEnemyNetworkIdMapping() {
    auto source=std::make_shared<CoopContent>();
    sts::CoopNetworkBridge bridge(source);
    sts::net::CoopEncounter encounter;
    encounter.enemies={
        {24,"first",{{sts::IntentKind::Attack,2,1,0,0,{}}}},
        {24,"second",{{sts::IntentKind::Attack,3,1,0,0,{}}}}
    };
    const auto in=input(79);
    assert(bridge.start(in,encounter).code==Error::Ok);
    // P1 结束子回合后轮到 P2；P2 攻击第二名敌人（协议 ID=3）。
    assert(bridge.endTurn(0,79,1).code==Error::Ok);
    auto snap=bridge.snapshot(); assert(snap && snap->activeSlot==1 && snap->enemies.size()==2);
    CardInstanceId strike=0;
    for(const auto& card:snap->players[1].hand)
        if(card.card=="strike") { strike=card.instance; break; }
    assert(strike);
    assert(bridge.playCard(1,79,2,strike,3).code==Error::Ok);
    assert(bridge.endTurn(1,79,3).code==Error::Ok);
    const auto batch=bridge.eventsAfter(79,0);
    assert(batch.core.code==Error::Ok && !batch.core.gap);
    bool p2Card=false,p2Damage=false,secondEnemyStart=false,secondEnemyDamage=false;
    for(const auto& event:batch.events) {
        if(event.kind=="card" && event.source==1 && event.target==3) p2Card=true;
        if(event.kind=="damage" && event.source==1 && event.target==3) p2Damage=true;
        if(event.kind=="turn" && event.source==3) secondEnemyStart=true;
        if(event.kind=="damage" && event.source==3 && (event.target==0 || event.target==1))
            secondEnemyDamage=true;
    }
    assert(p2Card && p2Damage && secondEnemyStart && secondEnemyDamage);
    std::cout<<"Two-player/two-enemy wire ID mapping PASS\n";
}
int main() {
    testEveryWireIntentVariant();
    testEventGapRequiresSnapshotRecovery();
    testMultiEnemyNetworkIdMapping();
    testChainConfigurationValidation();
    testUnknownInitializationException();
    testStartNames(false);
    testStartNames(true);
    auto source=std::make_shared<CoopContent>();
    using sts::net::CoopEncounter;
    using sts::IntentKind;
    {
        sts::CoopNetworkBridge bridge(source);
        CoopEncounter config; config.enemies={{24,"one",{{IntentKind::Defend,0,0,5,0,{}}}},{17,"two",{{IntentKind::Debuff,0,0,0,6,"corrosion"}}}};
        assert(bridge.start(input(1),config).code==Error::Ok);
        auto s=*bridge.snapshot(); assert(s.enemies.size()==2 && s.enemies[0].hp==44 && s.enemies[1].hp==31);
        assert(s.enemies[1].intent->status=="corrosion" && s.enemies[1].intent->stacks==6 && s.enemy.id==2);
        auto card=[&](int slot,const std::string& id){auto snap=bridge.snapshot();for(auto c:snap->players[slot].hand)if(c.card==id)return c.instance;assert(false);return CardInstanceId{0};};
        assert(bridge.playCard(0,1,1,card(0,"guard"),0).code==Error::Ok);
        assert(bridge.snapshot()->players[0].unit.block==5);
        assert(bridge.playCard(1,1,2,card(0,"strike"),2).code==Error::WrongActor);
        assert(bridge.endTurn(0,1,2).code==Error::Ok);
        assert(bridge.endTurn(1,1,3).code==Error::Ok);
        auto prior=bridge.eventsAfter(1,0).core.nextCursor;
        assert(bridge.playCard(0,1,4,card(0,"strike"),2).code==Error::Ok);
        auto batch=bridge.eventsAfter(1,prior);bool absorbed=false;
        for(auto e:batch.events){assert(e.amount>=0 || (e.kind=="debuff" && e.detail=="strength"));if(e.kind=="damage" && e.target==2 && e.amount==7 && e.absorbed==5)absorbed=true;}
        assert(absorbed && !batch.core.gap);
        assert(bridge.eventsAfter(1,batch.core.nextCursor).events.empty());
        std::cout<<"Encounter override, explicit self, cursor and absorbed damage PASS\n";
    }
    {
        sts::CoopNetworkBridge bridge(source);CoopEncounter config;config.baseHp=24;config.pattern={{IntentKind::Attack,8,1,0,0,{}}};
        assert(bridge.start(input(2,"small","hayek"),config).code==Error::Ok);
        assert(bridge.endTurn(0,2,1).code==Error::Ok);assert(bridge.endTurn(1,2,2).code==Error::Ok);
        auto s=*bridge.snapshot();assert(s.players[0].isDead && s.activeSlot==1);auto prior=bridge.eventsAfter(2,0).core.nextCursor;
        CardInstanceId finish=0;for(auto c:s.players[1].hand)if(c.card=="finish")finish=c.instance;
        assert(finish && bridge.playCard(1,2,3,finish,2).code==Error::Ok);
        s=*bridge.snapshot();assert(s.won==true && s.activeSlot==-1 && s.players[0].unit.hp==2 && !s.players[0].isDead);
        assert(s.enemy.intent && s.enemy.intent->kind==IntentKind::Unknown);
        int revival=0;auto batch=bridge.eventsAfter(2,prior);for(auto e:batch.events)if(e.kind=="revive" && e.target==0 && e.amount==2)++revival;
        assert(revival==1 && bridge.eventsAfter(2,batch.core.nextCursor).events.empty());
        std::cout<<"Settlement snapshot, dead intent and revival event PASS\n";
    }
    {
        sts::CoopNetworkBridge bridge(source);CoopEncounter bad;bad.pattern={{IntentKind::Debuff,0,0,0,-6,"corrosion"}};
        assert(bridge.start(input(3),bad).code==Error::BadResult && !bridge.snapshot());
        // A positive strength stack is a buff, not a strength debuff. Reject
        // contradictory status signs before the battle can start.
        bad.pattern={{IntentKind::Debuff,0,0,0,2,"strength"}};
        assert(bridge.start(input(3),bad).code==Error::BadResult && !bridge.snapshot());
        bad.pattern={{IntentKind::Debuff,0,0,0,-2,"weak"}};
        assert(bridge.start(input(3),bad).code==Error::BadResult && !bridge.snapshot());
        // Reject fields that a given intent kind would otherwise silently ignore.
        const std::vector<sts::Intent> malformedIntents={
            {IntentKind::Attack,3,1,4,0,{}},
            {IntentKind::Attack,3,1,0,0,"strength"},
            {IntentKind::Defend,1,0,0,0,{}},
            {IntentKind::Burrow,0,0,4,0,"weak"},
            {IntentKind::Stunned,0,0,1,0,{}},
            {IntentKind::Unknown,1,0,0,0,{}},
            {IntentKind::Buff,0,0,1,2,"strength"},
            {IntentKind::Debuff,1,0,0,2,"weak"}
        };
        for(const auto& intent:malformedIntents) {
            bad.pattern={intent};
            assert(bridge.start(input(3),bad).code==Error::BadResult && !bridge.snapshot());
        }
        bad.pattern={{IntentKind::Debuff,0,0,0,-2,"strength"}};
        assert(bridge.start(input(3),bad).code==Error::Ok);
        assert(bridge.start(input(4),bad).code==Error::WrongPhase);
        assert(bridge.endTurn(0,3,1).code==Error::Ok);assert(bridge.endTurn(1,3,2).code==Error::Ok);
        auto batch=bridge.eventsAfter(3,0);bool strength=false;
        for(auto e:batch.events)if(e.kind=="debuff" && e.detail=="strength" && e.amount==-2)strength=true;
        assert(strength);
        assert(bridge.abandonBattle(3).code==Error::Ok && !bridge.snapshot());
        assert(bridge.start(input(3),bad).code==Error::Stale);
        std::cout<<"Malformed encounter, signed strength and retired ID PASS\n";
    }
    {
        ::Battle battle(42);assert(battle.addPlayer(80,{}));assert(battle.addRelic(0,"iron_wall"));assert(!battle.addRelic(0,"relic_iron_wall"));
        assert(battle.addRelic(0,"poison_coating") && battle.addRelic(0,"embers"));assert(!battle.addRelic(0,"relic_ember"));
        assert(makePower("chain_boost",80));
        bool chained=false;
        for(unsigned seed=0;seed<40;++seed) {
            sts::CoopNetworkBridge bridge(source);auto in=input(seed+10,"lainly","hayek");in.seed=seed;
            assert(bridge.start(in).code==Error::Ok);auto s=*bridge.snapshot();CardInstanceId guard=0;
            for(auto c:s.players[0].hand)if(c.card=="guard")guard=c.instance;
            assert(guard && bridge.playCard(0,in.battleId,1,guard,0).code==Error::Ok);
            for(auto e:bridge.eventsAfter(in.battleId,0).events)if(e.kind=="chain")chained=true;
        }
        assert(chained);std::cout<<"Mock ID aliases, duplicate relic protection and lainly chain PASS\n";
    }
    std::cout<<"All network bridge tests passed!\n";
}
