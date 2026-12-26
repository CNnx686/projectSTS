#include "adapters/CoopBattleHost.h"
#include <cassert>
#include <iostream>

using sts::Error;
using sts::CoopBattleHost;
class CoopContent final : public sts::BattleContentSource {
public:
    bool valid=true;
    int enemyCount=1;
    std::string playerId="hayek", strikeId="strike", relicId="veteran_gloves";
    int enemyHp=24, hits=1;
    std::vector<CoreEnemyIntent> customPattern;
    CoreEnemyKind enemyKind=CoreEnemyKind::Generic;
    std::vector<sts::Character> characters() const override {
        sts::Character a; a.id=playerId; a.name="Warrior"; a.maxHp=80; a.energy=3;
        a.deck={strikeId,strikeId,"guard","finish"}; a.relics={relicId};
        auto b=a; b.id="small"; b.maxHp=5; b.relics.clear();
        auto c=a; c.id="lyanli"; c.maxHp=65; c.relics={"star_poker"};
        return {a,b,c};
    }
    std::optional<::Card> coreCard(const sts::CardId& id) const override {
        ::Card c; c.id=id; c.name=id; c.cost=1;
        CardEffect e;
        if(id==strikeId || id=="finish") { c.type=CardType::Attack; c.target=TargetType::Enemy;
            e.kind=EffectKind::Damage; e.value=id==strikeId?6:100; }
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
        if(enemyKind!=CoreEnemyKind::Generic) return std::vector<sts::CoreEncounterEnemy>{{"rule",0,{},enemyKind}};
        CoreEnemyIntent attack; attack.kind=CoreIntentKind::Attack;attack.damage=8;attack.hits=hits;
        const auto pattern = customPattern.empty()
            ? std::vector<CoreEnemyIntent>{attack} : customPattern;
        return std::vector<sts::CoreEncounterEnemy>(enemyCount, {"enemy",enemyHp,pattern});
    }
};
static sts::CoopBattleInput input(std::uint64_t id=1, std::string a="hayek", std::string b="hayek") {
    sts::CoopBattleInput in;in.battleId=id;in.seed=42;in.characterIds={a,b};return in;
}
static CardInstanceId find(const sts::CoopPlayerView& p,const std::string& id) {
    for(auto c:p.hand) if(c.card==id) return c.instance;
    assert(false);return 0;
}
int main() {
    {
        auto content = std::make_shared<CoopContent>();
        CoopBattleHost host(content);
        const std::string limit(256, 'x');
        for (const auto& invalid : {std::string{}, limit + "x"}) {
            content->playerId = invalid;
            assert(host.beginBattle(input(10, invalid, "small")).code == Error::BadCharacter);
            content->playerId = "hayek";
            content->strikeId = invalid;
            assert(host.beginBattle(input(10)).code == Error::BadCard);
            content->strikeId = "strike";
            content->relicId = invalid;
            assert(host.beginBattle(input(10)).code == Error::BadCharacter);
            content->relicId = "veteran_gloves";
        }
        content->enemyHp = 500001;
        assert(host.beginBattle(input(10)).code == Error::BadResult);
        content->enemyHp = 500000;
        content->hits = 17;
        assert(host.beginBattle(input(10)).code == Error::BadResult);
        content->hits = 16;

        // Custom content sources must not bypass the JSON loader's range checks:
        // malformed intervals can reach uniform_int_distribution during battle.
        CoreEnemyIntent ranged; ranged.kind=CoreIntentKind::Attack;
        ranged.damage=8; ranged.damageMin=9; ranged.damageMax=7;
        content->customPattern={ranged};
        assert(host.beginBattle(input(10)).code == Error::BadResult);
        ranged.damageMin=7; ranged.damageMax=9;
        content->customPattern={ranged};
        assert(host.beginBattle(input(11)).code == Error::Ok);
        assert(host.snapshot().enemies[0].intent->damage==8);
        assert(host.abandonBattle(11).code==Error::Ok);

        // The wire boundary uses the same semantic validator as Battle:
        // a Defend carrying an ignored damage field is not a valid encounter.
        CoreEnemyIntent malformedDefend;
        malformedDefend.kind=CoreIntentKind::Defend;
        malformedDefend.block=5;
        malformedDefend.damage=1;
        content->customPattern={malformedDefend};
        assert(host.beginBattle(input(111)).code == Error::BadResult);
        ranged.damageMin=-1; ranged.damageMax=9;
        content->customPattern={ranged};
        assert(host.beginBattle(input(12)).code == Error::BadResult);
        ranged.damageMin=0; ranged.damageMax=1000001;
        content->customPattern={ranged};
        assert(host.beginBattle(input(13)).code == Error::BadResult);
        ranged.damageMin=-1; ranged.damageMax=-1;
        ranged.stacksMin=-2; ranged.stacksMax=-1;
        ranged.stacks=-1;
        content->customPattern={ranged};
        assert(host.beginBattle(input(14)).code == Error::BadResult);
        // The signed interval is legal only for Strength debuffs, not attacks.
        ranged.stacksMin=-1; ranged.stacksMax=-1; ranged.stacks=0;
        ranged.kind=CoreIntentKind::Debuff; ranged.status=StatusType::Strength;
        ranged.damage=0; ranged.hits=1;
        ranged.stacksMin=-2; ranged.stacksMax=-1; ranged.stacks=-1;
        content->customPattern={ranged};
        assert(host.beginBattle(input(15)).code == Error::Ok);
        const auto signedIntent = host.snapshot().enemies[0].intent;
        assert(signedIntent && signedIntent->status=="strength" &&
               signedIntent->stacks>=-2 && signedIntent->stacks<=-1);
        assert(host.abandonBattle(15).code==Error::Ok);

        ranged=CoreEnemyIntent{}; ranged.kind=CoreIntentKind::Attack; ranged.damage=8;
        ranged.damageMin=10; ranged.damageMax=12;
        content->customPattern={ranged};
        assert(host.beginBattle(input(16)).code==Error::BadResult);
        ranged=CoreEnemyIntent{}; ranged.kind=CoreIntentKind::Attack; ranged.damage=8;
        ranged.blockMin=9; ranged.blockMax=7;
        content->customPattern={ranged};
        assert(host.beginBattle(input(17)).code==Error::BadResult);
        ranged=CoreEnemyIntent{}; ranged.kind=CoreIntentKind::Debuff;
        ranged.status=StatusType::Strength; ranged.stacks=-2;
        ranged.stacksMin=-1; ranged.stacksMax=-3;
        content->customPattern={ranged};
        assert(host.beginBattle(input(18)).code==Error::BadResult);
        ranged.stacksMin=-2; ranged.stacksMax=-1;
        ranged.strengthCap=1000001;
        content->customPattern={ranged};
        assert(host.beginBattle(input(19)).code==Error::BadResult);
        ranged=CoreEnemyIntent{}; ranged.kind=CoreIntentKind::Attack; ranged.damage=8;
        ranged.stacksMin=-2; ranged.stacksMax=-1; ranged.stacks=-1;
        content->customPattern={ranged};
        assert(host.beginBattle(input(20)).code==Error::BadResult);
        ranged=CoreEnemyIntent{}; ranged.kind=CoreIntentKind::Debuff;
        ranged.status=StatusType::Strength; ranged.stacks=-4;
        ranged.stacksMin=-3; ranged.stacksMax=-1;
        content->customPattern={ranged};
        assert(host.beginBattle(input(21)).code==Error::BadResult);
        ranged.stacks=-2; ranged.strengthCap=-1;
        content->customPattern={ranged};
        assert(host.beginBattle(input(22)).code==Error::BadResult);
        content->customPattern.clear();
        assert(host.snapshot().battleId == 0);
        content->hits = 16;
        content->playerId = content->strikeId = limit;
        assert(host.beginBattle(input(10, limit, "small")).code == Error::Ok);
        const auto result = host.snapshot();
        assert(result.players[0].characterId == limit && find(result.players[0], limit));
        assert(result.enemies[0].hp == 900000 && result.enemies[0].intent->hits == 16);
        std::cout << "Required wire IDs, HP and intent limits PASS\n";
    }
    auto source=std::make_shared<CoopContent>();
    {
        CoopBattleHost host(source);assert(host.beginBattle(input()).code==Error::Ok);
        auto s=host.snapshot();assert(s.revision==1 && s.activeSlot==0 && s.players[0].energy==3 && s.players[1].hand.empty());
        assert(s.enemies[0].hp==44 && s.enemies[0].intent->damage==8);
        const auto openingEvents=host.eventsAfter(1,0);
        assert(openingEvents.code==Error::Ok && !openingEvents.gap && !openingEvents.events.empty());
        for (const auto& event : openingEvents.events) assert(event.revision==1);
        assert(s.seed==42 && !s.won && s.players[0].unit.id==0 && s.players[1].unit.id==1 && s.enemies[0].id==2);
        assert(s.players[0].characterId=="hayek" && s.players[0].relics==std::vector<std::string>{"veteran_gloves"});
        assert(host.playCard(0,1,1,find(s.players[0],"strike"),1).code==Error::BadTarget);
        assert(host.beginBattle(input()).code==Error::Ok);assert(host.snapshot().lastEventSeq==s.lastEventSeq);
        auto changed=input();changed.seed++;assert(host.beginBattle(changed).code==Error::Stale);
        assert(host.playCard(1,1,1,find(s.players[0],"strike"),2).code==Error::WrongActor);
        assert(host.playCard(0,1,0,find(s.players[0],"strike"),2).code==Error::Stale);
        assert(host.playCard(0,1,1,find(s.players[0],"strike"),99).code==Error::BadTarget);
        assert(host.snapshot().revision==1 && host.snapshot().lastEventSeq==s.lastEventSeq && host.snapshot().players[0].energy==3);
        assert(host.playCard(0,1,1,find(s.players[0],"guard"),std::nullopt).code==Error::Ok);
        auto after=host.snapshot();assert(after.revision==2 && after.players[0].unit.block==5 && after.players[1].unit.block==0);
        assert(host.endTurn(0,1,1).code==Error::Stale);
        assert(host.endTurn(0,1,2).code==Error::Ok);
        auto p2=host.snapshot();assert(p2.activeSlot==1 && p2.turn==1 && p2.players[1].energy==3);
        assert(host.playCard(1,1,3,find(s.players[0],"strike"),2).code==Error::BadCard);
        assert(host.playCard(1,1,3,find(p2.players[1],"strike"),2).code==Error::Ok);
        assert(host.snapshot().enemies[0].hp==32);
        assert(host.endTurn(1,1,4).code==Error::Ok);
        auto next=host.snapshot();assert(next.revision==5 && next.turn==2 && next.activeSlot==0);
        assert(next.players[0].unit.hp==77 && next.players[1].unit.hp==72);
        assert(host.playCard(0,1,5,find(next.players[0],"strike"),2).code==Error::Ok);
        assert(host.snapshot().enemies[0].hp==20); // each player's glove independent
        auto batch=host.eventsAfter(1,s.lastEventSeq);assert(batch.code==Error::Ok && !batch.gap && batch.nextCursor==host.snapshot().lastEventSeq);
        bool p2actor=false;for(auto e:batch.events){assert(e.battleId==1 && e.revision>=2 && e.revision<=6);if(e.kind==sts::EventKind::CardPlayed && e.actor==1)p2actor=true;}assert(p2actor);
        assert(host.eventsAfter(1,batch.nextCursor).events.empty());assert(host.eventsAfter(999,0).code==Error::Stale);
        std::cout<<"Ownership, replay, shared enemies, independent relics and event cursor PASS\n";
    }
    {
        CoopBattleHost host(source);assert(host.beginBattle(input(2,"small","hayek")).code==Error::Ok);
        assert(host.endTurn(0,2,1).code==Error::Ok);assert(host.endTurn(1,2,2).code==Error::Ok);
        auto s=host.snapshot();assert(s.players[0].unit.hp==0 && s.activeSlot==1 && s.turn==2);
        assert(host.endTurn(0,2,3).code==Error::WrongActor);
        assert(host.playCard(1,2,3,find(s.players[1],"finish"),2).code==Error::Ok);
        auto result=host.outcome();assert(result && result->won && result->hp[0]==2 && result->hp[1]==72);
        assert(host.snapshot().players[0].unit.hp==0 && host.snapshot().players[0].isDead && host.snapshot().won==true);assert(host.beginBattle(input(2,"small","hayek")).code==Error::Stale);
        std::cout<<"Dead player skipped and victory revival PASS\n";
    }
    {
        CoopBattleHost host(source);assert(host.beginBattle(input(3,"small","small")).code==Error::Ok);
        assert(host.endTurn(0,3,1).code==Error::Ok);assert(host.endTurn(1,3,2).code==Error::Ok);
        auto r=host.outcome();assert(r && !r->won && r->hp[0]==0 && r->hp[1]==0);
        std::cout<<"Both players defeated PASS\n";
    }
    {
        CoopBattleHost host(source);source->valid=false;assert(host.beginBattle(input(4)).code==Error::BadResult);assert(host.snapshot().revision==0);
        source->valid=true;assert(host.beginBattle(input(4)).code==Error::Ok);assert(host.abandonBattle(4).code==Error::Ok);
        assert(!host.outcome() && host.snapshot().revision==0);assert(host.beginBattle(input(4)).code==Error::Stale);
        assert(host.beginBattle(input(5)).code==Error::Ok);assert(host.beginBattle(input(4)).code==Error::Stale);
        std::cout<<"Failed start, retry, abandon and fresh ID PASS\n";
    }
    {
        CoopBattleHost host(source);source->enemyKind=CoreEnemyKind::RockBeast;assert(host.beginBattle(input(6)).code==Error::Ok);assert(host.snapshot().enemies[0].hp==72);
        assert(host.abandonBattle(6).code==Error::Ok);source->enemyKind=CoreEnemyKind::Slime;assert(host.beginBattle(input(7,"lyanli","lyanli")).code==Error::Ok);
        auto s=host.snapshot();assert(s.enemies[0].hp==31 || s.enemies[0].hp==33);assert(s.enemies[0].intent->damage==3 && s.enemies[0].intent->hits==2);assert(s.players[0].energy>=3 && s.players[0].energy<=5);
        assert(!Battle::coopEnemyHp(0) && !Battle::coopEnemyHp((std::numeric_limits<int>::max)()));
        std::cout<<"Rule enemy scaling and random default HP PASS\n";
    }
    {
        source->enemyKind=CoreEnemyKind::Generic; source->enemyCount=2;
        CoopBattleHost host(source); assert(host.beginBattle(input(8)).code==Error::Ok);
        auto s=host.snapshot(); assert(s.enemies[0].id==2 && s.enemies[1].id==3);
        assert(host.playCard(0,8,1,find(s.players[0],"strike"),3).code==Error::Ok);
        auto next=host.snapshot(); assert(next.enemies[0].hp==44 && next.enemies[1].hp==32);
        bool found=false;
        for(const auto& e:host.eventsAfter(8,s.lastEventSeq).events)
            if(e.kind==sts::EventKind::Damage && e.actor==0 && e.target==3 && e.value==12) found=true;
        assert(found);
        assert(host.endTurn(0,8,2).code==Error::Ok);
        assert(host.endTurn(1,8,3).code==Error::Ok);
        bool secondEnemy=false, secondPlayer=false;
        for(const auto& e:host.eventsAfter(8,next.lastEventSeq).events) {
            if(e.kind==sts::EventKind::Damage && e.actor==3 && e.target==1) secondEnemy=true;
            if(e.kind==sts::EventKind::TurnStart && e.actor==1) secondPlayer=true;
        }
        assert(secondEnemy && secondPlayer);
        std::cout<<"Network IDs, multi-enemy targets and event mapping PASS\n";
    }
    {
        source->enemyCount=5; CoopBattleHost host(source);
        assert(host.beginBattle(input(9)).code==Error::BadResult);
        assert(host.snapshot().revision==0);
        source->enemyCount=4; assert(host.beginBattle(input(9)).code==Error::Ok);
        assert(host.snapshot().enemies.back().id==5);
        std::cout<<"Network encounter limit and retry PASS\n";
    }
    {
        // Exercise the real host cursor after the bounded 200-event log rolls over.
        // A zero-block Defend intent is a valid no-op, keeping the encounter alive
        // while turn-start, draw, and turn-end events advance the log deterministically.
        source->enemyCount = 1;
        CoreEnemyIntent wait;
        wait.kind = CoreIntentKind::Defend;
        wait.block = 0;
        source->customPattern = {wait};
        CoopBattleHost host(source);
        constexpr std::uint64_t battleId = 23;
        assert(host.beginBattle(input(battleId)).code == Error::Ok);
        for (int turn = 0; turn < 30; ++turn) {
            for (int slot = 0; slot < 2; ++slot) {
                const auto before = host.snapshot();
                assert(before.activeSlot == slot);
                assert(host.endTurn(slot, battleId, before.revision).code == Error::Ok);
            }
        }
        const auto snapshot = host.snapshot();
        const auto& log = host.eventsAfter(battleId, 0);
        assert(snapshot.lastEventSeq > 200);
        assert(log.code == Error::Ok && log.gap && log.events.empty());
        assert(log.firstAvailable > 1 && log.nextCursor == snapshot.lastEventSeq);

        // The exact predecessor of the retained suffix is still a valid cursor.
        const auto boundary = host.eventsAfter(battleId, log.firstAvailable - 1);
        assert(boundary.code == Error::Ok && !boundary.gap);
        assert(!boundary.events.empty());
        assert(boundary.events.front().sequence == log.firstAvailable);
        assert(boundary.nextCursor == snapshot.lastEventSeq);

        // One event further behind requires snapshot recovery; a future cursor
        // is also invalid and must not silently look like an empty delta.
        const auto tooOld = host.eventsAfter(battleId, log.firstAvailable - 2);
        assert(tooOld.code == Error::Ok && tooOld.gap && tooOld.events.empty());
        const auto future = host.eventsAfter(battleId, log.nextCursor + 1);
        assert(future.code == Error::Ok && future.gap && future.events.empty());
        const auto caughtUp = host.eventsAfter(battleId, log.nextCursor);
        assert(caughtUp.code == Error::Ok && !caughtUp.gap && caughtUp.events.empty());
        source->customPattern.clear();
        source->enemyCount = 1;
        std::cout << "Co-op event cursor rollover, gap recovery and boundaries PASS\n";
    }
    std::cout<<"All coop host tests passed!\n";
}
