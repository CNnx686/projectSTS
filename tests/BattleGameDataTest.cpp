#include "adapters/BattleGameData.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <set>

// 仅供本独立测试使用：模拟 RunState 分配 ID，不链接真实 RunState。
namespace sts {
class RunState {
public:
    static void issue(GameData& g, std::uint64_t id) { g.registerBattleId(id); }
};
}

class TestContent final : public sts::BattleContentSource {
public:
    bool validEncounter = true;
    bool throwUnknown = false;
    bool gambler = false;
    bool passive = false;
    int chainConfig = 0;
    CoreEnemyKind enemyKind = CoreEnemyKind::Generic;
    std::vector<sts::Character> characters() const override {
        if (throwUnknown) throw 7;
        sts::Character c;
        c.id = gambler ? "lyanli" : "demo"; c.name = "Demo"; c.maxHp = 80; c.energy = 3;
        c.chainChance = gambler ? 0.6 : 0.0; c.maxChain = gambler ? 3 : 0;
        if (chainConfig != 0) {
            c.chainConfigured = true;
            if (chainConfig == 1) c.chainChance = std::numeric_limits<double>::quiet_NaN();
            if (chainConfig == 2) c.chainChance = -0.1;
            if (chainConfig == 3) { c.chainChance = 0.0; c.maxChain = -1; }
        }
        c.deck = {"strike", "guard"};
        return {c};
    }
    std::optional<::Card> coreCard(const sts::CardId& id) const override {
        ::Card c;
        c.id = id; c.name = id; c.cost = 1;
        CardEffect e;
        if (id == "strike" || id == "heavy" || id == "poison" || id == "foreign") {
            c.type = CardType::Attack; c.target = TargetType::Enemy;
            e.kind = id == "poison" ? EffectKind::Poison : EffectKind::Damage;
            e.value = id == "heavy" ? 30 : id == "poison" ? 3 : 6;
            if (id == "heavy") c.cost = 2;
        } else if (id == "spark") {
            c.type = CardType::Skill; c.target = TargetType::Enemy;
            e.kind = EffectKind::DamageRandom; e.value = 3;
            CardEffect base; base.kind = EffectKind::Damage; base.value = 2;
            c.effects.push_back(base);
        } else if (id == "guard") {
            c.type = CardType::Skill; c.target = TargetType::Self;
            e.kind = EffectKind::Block; e.value = 5;
        } else if (id == "metallicize") {
            c.type = CardType::Power; c.target = TargetType::Self;
            e.kind = EffectKind::AddPower; e.powerId = "metallicize"; e.value = 3;
        } else if (id == "execute") {
            c.cost=3; c.type=CardType::Attack; c.target=TargetType::Enemy;
            e.kind=EffectKind::ExecuteDamage; e.value=24; e.lowHpDamage=36;
        } else if (id == "chain_enhance") {
            c.type=CardType::Power; c.target=TargetType::Self;
            e.kind=EffectKind::AddPower; e.powerId="chain_enhance"; e.value=80;
        } else if (id == "power") {
            c.type = CardType::Power; c.target = TargetType::Self;
            e.kind = EffectKind::AddPower; e.powerId = "demo_power";
        } else return std::nullopt;
        c.effects.push_back(e);
        return c;
    }
    std::optional<sts::Card> card(const sts::CardId& id) const override {
        auto c = coreCard(id);
        if (!c) return std::nullopt;
        sts::Card view;
        view.id = c->id; view.name = c->name; view.cost = c->cost;
        view.type = c->type == CardType::Attack ? sts::Type::Attack :
            c->type == CardType::Power ? sts::Type::Power : sts::Type::Skill;
        view.target = c->target == TargetType::Enemy ? sts::Target::Enemy : sts::Target::Self;
        view.pool = id == "foreign" ? "other_character" : "common";
        return view;
    }
    sts::Pools rewardPools(const std::string&) const override { return {{"strike"}, {"guard"}}; }
    std::optional<std::vector<sts::CoreEncounterEnemy>> encounter(const sts::BattleInput&) const override {
        if (!validEncounter) return std::nullopt;
        if (enemyKind != CoreEnemyKind::Generic)
            return std::vector<sts::CoreEncounterEnemy>{{"Rule Enemy", 0, {}, enemyKind}};
        if (passive) return std::vector<sts::CoreEncounterEnemy>{{"Idle", 999, {CoreEnemyIntent{}}}};
        CoreEnemyIntent attack; attack.kind = CoreIntentKind::Attack; attack.damage = 8;
        CoreEnemyIntent defend; defend.kind = CoreIntentKind::Defend; defend.block = 4;
        return std::vector<sts::CoreEncounterEnemy>{{"Test Enemy", 24, {attack, defend}}};
    }
    std::optional<std::string> relicName(const std::string& id) const override {
        if (id == "test_relic") return "Test Relic";
        return std::nullopt;
    }
};

using sts::Error;
sts::BattleInput input(const TestContent& source, std::uint64_t id = 101) {
    sts::BattleInput in;
    in.battleId = id; in.nodeId = 1; in.character = source.characters().at(0);
    in.hp = 37; in.deck = {"strike", "strike", "guard", "poison", "guard"}; in.seed = 42;
    return in;
}
CardInstanceId find(const sts::BattleView& view, const std::string& id) {
    for (const auto& c : view.hand) if (c.card == id) return c.instance;
    assert(false && "card not found"); return 0;
}
// 只比较本测试所涉及的全部公开战斗状态（包括手牌顺序）。
void sameUnit(const sts::Unit& a,const sts::Unit& b) {
    assert(a.id==b.id && a.name==b.name && a.hp==b.hp && a.maxHp==b.maxHp);
    assert(a.block==b.block && a.persistentBlock==b.persistentBlock && a.statuses==b.statuses);
    assert(a.intent.has_value()==b.intent.has_value());
    if(a.intent) assert(a.intent->kind==b.intent->kind && a.intent->damage==b.intent->damage &&
        a.intent->hits==b.intent->hits && a.intent->block==b.intent->block &&
        a.intent->stacks==b.intent->stacks && a.intent->status==b.intent->status);
}
void sameView(const sts::BattleView& a, const sts::BattleView& b) {
    assert(a.battleId == b.battleId && a.revision == b.revision && a.turn == b.turn);
    assert(a.energy == b.energy && a.playerTurn == b.playerTurn);
    assert(a.drawCount == b.drawCount && a.discardCount == b.discardCount && a.exhaustCount == b.exhaustCount);
    assert(a.lastEventSeq==b.lastEventSeq); sameUnit(a.player,b.player);
    assert(a.enemies.size()==b.enemies.size());
    for(std::size_t i=0;i<a.enemies.size();++i) sameUnit(a.enemies[i],b.enemies[i]);
    assert(a.hand.size() == b.hand.size());
    for (std::size_t i=0;i<a.hand.size();++i) assert(a.hand[i].instance==b.hand[i].instance && a.hand[i].card==b.hand[i].card);
}
void testView() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData a(s);
    sts::GameData& g=a; // 经共享接口调用，验证虚函数多态
    assert(g.characters().size()==1 && g.card("strike")->cost==1);
    assert(!g.card("unknown") && g.rewardPools("demo").common.size()==1);
    assert(g.relicName("test_relic").has_value());
    assert(g.battleView().revision==0 && !g.outcome());
    assert(g.beginBattle(input(*s)).code==Error::Ok);
    auto v=g.battleView();
    assert(v.battleId==101 && v.revision==1 && v.turn==1 && v.playerTurn);
    assert(v.player.hp==37 && v.player.maxHp==80 && v.energy==3);
    assert(v.enemies[0].id==1 && v.enemies[0].intent->damage==8);
    assert(v.hand.size()==5 && v.drawCount==0 && v.discardCount==0 && v.exhaustCount==0);
    std::set<CardInstanceId> ids; for(const auto& c:v.hand) assert(ids.insert(c.instance).second);
    std::cout << "Catalog and view PASS\n";
}
void testRevision() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in=input(*s); assert(g.beginBattle(in).code==Error::Ok);
    auto v=g.battleView(); auto id=find(v,"strike");
    assert(g.playCard(999,v.revision,id,1).code==Error::Stale);
    assert(g.playCard(v.battleId,v.revision,999,1).code==Error::BadCard);
    assert(g.playCard(v.battleId,v.revision,id,0).code==Error::BadTarget);
    assert(g.playCard(v.battleId,v.revision,id,std::nullopt).code==Error::BadTarget);
    sameView(v,g.battleView());
    assert(g.playCard(v.battleId,v.revision,id,1).code==Error::Ok);
    auto after=g.battleView(); assert(after.revision==2 && after.energy==2 && after.enemies[0].hp==18);
    assert(after.hand.size()==4 && after.discardCount==1);
    assert(g.playCard(101,1,id,1).code==Error::Stale);
    assert(g.endTurn(101,1).code==Error::Stale);
    sameView(after,g.battleView());
    assert(g.beginBattle(in).code==Error::Ok); sameView(after,g.battleView());
    ++in.seed; assert(g.beginBattle(in).code==Error::Stale); sameView(after,g.battleView());
    assert(g.beginBattle(input(*s,102)).code==Error::WrongPhase); sameView(after,g.battleView());
    std::cout << "Revision and replay PASS\n";
}
void testSelfTarget() {
    auto source = std::make_shared<TestContent>();
    sts::BattleGameData game(source);
    assert(game.beginBattle(input(*source)).code == Error::Ok);
    auto view = game.battleView();
    const auto guard = find(view, "guard");
    assert(view.player.id == 0);
    for (int invalid : {-1, view.enemies.front().id, 999}) {
        assert(game.playCard(view.battleId, view.revision, guard, invalid).code == Error::BadTarget);
        sameView(view, game.battleView());
    }
    assert(game.playCard(view.battleId, view.revision, find(view, "strike"), view.player.id).code == Error::BadTarget);
    sameView(view, game.battleView());
    assert(game.playCard(view.battleId, view.revision, guard, view.player.id).code == Error::Ok);
    view = game.battleView();
    assert(view.player.block == 5 && view.energy == 2 && view.revision == 2);
    assert(game.playCard(view.battleId, view.revision, find(view, "guard"), std::nullopt).code == Error::Ok);
    view = game.battleView();
    assert(view.player.block == 10 && view.energy == 1 && view.revision == 3);
    std::cout << "Self accepts player ID or nullopt only PASS\n";
}
void testTurn() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    assert(g.beginBattle(input(*s)).code==Error::Ok);
    auto v=g.battleView();
    assert(g.playCard(101,1,find(v,"guard"),std::nullopt).code==Error::Ok);
    v=g.battleView(); assert(v.player.block==5 && v.revision==2);
    assert(g.endTurn(101,2).code==Error::Ok);
    v=g.battleView(); assert(v.revision==3 && v.turn==2 && v.playerTurn && v.energy==3);
    assert(v.player.hp==34 && v.player.block==0 && v.hand.size()==5);
    assert(v.enemies[0].intent->kind==sts::IntentKind::Defend && !g.outcome());
    assert(g.playCard(101,3,find(v,"poison"),1).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].statuses.at("poison")==3);
    assert(g.endTurn(101,4).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].hp==21 && v.enemies[0].block==4 && v.enemies[0].statuses.at("poison")==2);
    std::cout << "End turn and status conversion PASS\n";
}
void testBadInput() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in=input(*s); sts::RunState::issue(g,101);
    in.hp=81; assert(g.beginBattle(in).code==Error::BadCharacter);
    in.hp=37; in.deck.push_back("missing"); assert(g.beginBattle(in).code==Error::BadCard);
    in.deck.back()="power"; assert(g.beginBattle(in).code==Error::BadCard);
    in.deck.back()="foreign"; assert(g.beginBattle(in).code==Error::BadCard);
    in.deck.pop_back(); in.relics={"test_relic"}; assert(g.beginBattle(in).code==Error::BadResult);
    in.relics.clear(); s->validEncounter=false; assert(g.beginBattle(in).code==Error::BadResult);
    assert(g.battleView().revision==0 && !g.outcome());
    s->validEncounter=true; assert(g.beginBattle(in).code==Error::Ok);
    assert(g.battleView().revision==1);
    std::cout << "Failed initialization and retry PASS\n";
}
void testOutcome() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in=input(*s); in.deck={"heavy","heavy"};
    assert(g.beginBattle(in).code==Error::Ok);
    auto id=find(g.battleView(),"heavy"); assert(g.playCard(101,1,id,1).code==Error::Ok);
    auto v=g.battleView(); auto result=g.outcome();
    assert(result && result->won && result->hp==37 && result->battleId==101);
    assert(!v.playerTurn && v.revision==2 && !v.enemies[0].intent);
    assert(g.endTurn(101,2).code==Error::WrongPhase);
    assert(g.beginBattle(in).code==Error::Stale); sameView(v,g.battleView());
    auto next=input(*s,102); next.hp=1; next.deck={"strike"};
    s->validEncounter=false; assert(g.beginBattle(next).code==Error::BadResult); sameView(v,g.battleView());
    s->validEncounter=true; assert(g.beginBattle(next).code==Error::Ok);
    assert(g.endTurn(102,1).code==Error::Ok); result=g.outcome();
    assert(result && !result->won && result->hp==0 && result->battleId==102);
    assert(g.beginBattle(in).code==Error::Stale);
    std::cout << "Victory, defeat and completed ID PASS\n";
}
void testAbandon() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    sts::RunState::issue(g,101); sts::RunState::issue(g,102);
    assert(g.abandonBattle(999).code==Error::Stale);
    assert(g.beginBattle(input(*s)).code==Error::Ok); auto v=g.battleView();
    assert(g.abandonBattle(102).code==Error::Ok); sameView(v,g.battleView());
    assert(g.abandonBattle(102).code==Error::Stale);
    assert(g.beginBattle(input(*s,102)).code==Error::Stale);
    assert(g.abandonBattle(101).code==Error::Ok);
    assert(g.battleView().revision==0 && !g.outcome());
    sts::RunState::issue(g,101); assert(g.beginBattle(input(*s)).code==Error::Stale);
    assert(g.beginBattle(input(*s,103)).code==Error::Ok);
    assert(g.eventsAfter(101,0).code==Error::Stale);
    auto e=g.eventsAfter(103,0); assert(e.code==Error::Ok && !e.events.empty() && e.firstAvailable==1 && e.nextCursor==g.battleView().lastEventSeq);
    assert(g.eventsAfter(103,e.nextCursor+1).gap);
    std::cout << "Abandon and log reset PASS\n";
}
void testLowEnergy() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in=input(*s); in.deck={"guard","guard","guard","heavy"};
    assert(g.beginBattle(in).code==Error::Ok);
    for(int i=0;i<2;++i){auto v=g.battleView(); assert(g.playCard(101,v.revision,find(v,"guard"),std::nullopt).code==Error::Ok);}
    auto v=g.battleView(); assert(v.energy==1);
    assert(g.playCard(101,v.revision,find(v,"heavy"),1).code==Error::LowEnergy);
    sameView(v,g.battleView());
    std::cout << "Low energy leaves view unchanged PASS\n";
}
void testPowerAdapter() {
    auto s = std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in = input(*s); in.deck = {"metallicize"};
    assert(g.beginBattle(in).code == Error::Ok);
    auto v = g.battleView();
    assert(g.playCard(v.battleId, v.revision, find(v,"metallicize"), std::nullopt).code == Error::Ok);
    v = g.battleView(); assert(v.exhaustCount == 1 && v.energy == 2);
    assert(g.endTurn(v.battleId,v.revision).code == Error::Ok);
    v = g.battleView(); assert(v.player.hp == 32 && v.exhaustCount == 1);
    std::cout << "Power adapter PASS\n";
}

void testRelicAdapter() {
    auto s = std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in = input(*s); in.deck = {"strike", "strike", "guard"};
    in.relics = {"veteran_gloves", "veteran_gloves"};
    assert(g.beginBattle(in).code == Error::BadResult);
    assert(g.battleView().revision == 0);
    in.relics = {"veteran_gloves"};
    assert(g.beginBattle(in).code == Error::Ok);
    auto v = g.battleView();
    assert(g.playCard(101,v.revision,find(v,"strike"),1).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].hp==12);
    assert(g.playCard(101,v.revision,find(v,"strike"),1).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].hp==6);
    assert(g.abandonBattle(101).code==Error::Ok);
    in.battleId=102; assert(g.beginBattle(in).code==Error::Ok);
    v=g.battleView(); assert(g.playCard(102,v.revision,find(v,"strike"),1).code==Error::Ok);
    assert(g.battleView().enemies[0].hp==12);
    std::cout<<"Relic adapter and new battle reset PASS\n";
}

void testChainAdapter() {
    auto s = std::make_shared<TestContent>(); s->gambler = true;
    bool sawChain = false;
    for (unsigned seed = 0; seed < 32; ++seed) {
        sts::BattleGameData g(s); auto in = input(*s);
        in.deck = {"guard", "spark"}; in.seed = seed;
        assert(g.beginBattle(in).code == Error::Ok);
        auto v = g.battleView();
        assert(g.playCard(101, v.revision, find(v,"guard"), std::nullopt).code == Error::Ok);
        v = g.battleView();
        assert(v.revision == 2 && v.energy == 2 && v.discardCount == 1);
        assert(v.player.block >= 5 && v.player.block <= 20 && v.player.block % 5 == 0);
        sawChain |= v.player.block > 5;
        assert(g.playCard(101, v.revision, find(v,"spark"), 1).code == Error::Ok);
        v = g.battleView();
        assert(v.revision == 3 && v.energy == 1 && v.discardCount == 2);
        assert(v.enemies[0].hp >= 4 && v.enemies[0].hp <= 22);
    }
    assert(sawChain);
    std::cout << "Character chain and single revision PASS\n";
}
void testSpecialAdapter() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    auto in=input(*s); in.deck={"execute"};
    assert(g.beginBattle(in).code==Error::Ok);
    auto v=g.battleView();
    assert(g.playCard(101,v.revision,find(v,"execute"),1).code==Error::Ok);
    assert(g.outcome()->won && g.battleView().revision==2);
    s->gambler=true;
    in=input(*s,102); in.deck={"chain_enhance","guard"};
    assert(g.beginBattle(in).code==Error::Ok);
    v=g.battleView();
    assert(g.playCard(102,v.revision,find(v,"chain_enhance"),std::nullopt).code==Error::Ok);
    v=g.battleView(); assert(v.exhaustCount==1 && v.energy==2 && v.revision==2);
    std::mt19937 rng(in.seed ^ 0x85ebca6bu); std::bernoulli_distribution roll(0.8);
    int count=1; for(int i=0;i<3 && roll(rng);++i) ++count;
    assert(g.playCard(102,v.revision,find(v,"guard"),std::nullopt).code==Error::Ok);
    v=g.battleView(); assert(v.player.block==5*count && v.energy==1 && v.revision==3);
    std::cout<<"Special cards through adapter PASS\n";
}
void testRuleEnemyAdapter() {
    auto s=std::make_shared<TestContent>(); sts::BattleGameData g(s);
    s->enemyKind=CoreEnemyKind::RockBeast;
    auto in=input(*s); in.hp=80; in.deck={"heavy"};
    assert(g.beginBattle(in).code==Error::Ok);
    auto v=g.battleView(); assert(v.enemies[0].maxHp==40);
    assert(g.playCard(101,v.revision,find(v,"heavy"),1).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].hp==10 && v.enemies[0].intent->kind==sts::IntentKind::Burrow);
    assert(v.enemies[0].intent->block==8 && v.enemies[0].persistentBlock==0);
    assert(g.endTurn(101,v.revision).code==Error::Ok);
    v=g.battleView(); assert(v.player.hp==80 && v.enemies[0].persistentBlock==8);
    assert(g.abandonBattle(101).code==Error::Ok);
    s->enemyKind=CoreEnemyKind::Slime; in=input(*s,102); in.hp=80; in.deck={"guard"};
    assert(g.beginBattle(in).code==Error::Ok);
    for(int n=0;n<4;++n) assert(g.endTurn(102,g.battleView().revision).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].intent->kind==sts::IntentKind::Debuff);
    assert(v.enemies[0].intent->status=="block" && v.enemies[0].intent->stacks==-6);
    assert(g.abandonBattle(102).code==Error::Ok);
    s->enemyKind=CoreEnemyKind::Gatekeeper; in=input(*s,103); in.hp=80; in.deck={"heavy"};
    assert(g.beginBattle(in).code==Error::Ok); v=g.battleView();
    assert(g.playCard(103,v.revision,find(v,"heavy"),1).code==Error::Ok);
    assert(g.endTurn(103,g.battleView().revision).code==Error::Ok); v=g.battleView();
    assert(g.playCard(103,v.revision,find(v,"heavy"),1).code==Error::Ok);
    v=g.battleView(); assert(v.enemies[0].hp==60 && v.enemies[0].intent->kind==sts::IntentKind::Stunned);
    assert(g.endTurn(103,v.revision).code==Error::Ok); v=g.battleView(); assert(v.player.hp==70);
    assert(g.endTurn(103,v.revision).code==Error::Ok); v=g.battleView();
    assert(v.enemies[0].intent->damage==18 && v.enemies[0].intent->status=="vulnerable" && v.enemies[0].intent->stacks==2);
    std::cout<<"Rule enemy adapter intent mapping PASS\n";
}
void testChainConfigurationValidation() {
    auto source = std::make_shared<TestContent>();
    source->gambler = true;
    sts::BattleGameData game(source);
    auto in = input(*source, 501);
    in.deck = {"guard"};
    for (int invalid = 1; invalid <= 3; ++invalid) {
        source->chainConfig = invalid;
        assert(game.beginBattle(in).code == Error::BadCharacter);
        assert(game.battleView().revision == 0);
        assert(!game.outcome());
    }
    source->chainConfig = 0;
    assert(game.beginBattle(in).code == Error::Ok);
    assert(game.battleView().revision == 1);
    std::cout << "Invalid chain configuration rejected; retry PASS\\n";
}
void testUnknownInitializationException() {
    auto source = std::make_shared<TestContent>();
    sts::BattleGameData game(source);
    auto in = input(*source, 502);
    source->throwUnknown = true;
    assert(game.beginBattle(in).code == Error::BadResult);
    assert(game.battleView().revision == 0 && !game.outcome());
    source->throwUnknown = false;
    assert(game.beginBattle(in).code == Error::Ok);
    assert(game.battleView().battleId == 502 && game.battleView().revision == 1);
    std::cout << "Unknown content-source exception is contained; same-ID retry PASS\\n";
}
void testEventCursor() {
    auto s=std::make_shared<TestContent>(); s->passive=true; sts::BattleGameData g(s);
    auto in=input(*s); in.deck={"guard"}; assert(g.beginBattle(in).code==Error::Ok);
    auto initial=g.eventsAfter(101,0); assert(initial.firstAvailable==1 && initial.nextCursor>0);
    for(auto& e:initial.events)assert(e.battleId==101&&e.revision==1);
    assert(g.beginBattle(in).code==Error::Ok); assert(g.eventsAfter(101,0).nextCursor==initial.nextCursor);
    auto v=g.battleView(); assert(g.playCard(101,v.revision,999,std::nullopt).code==Error::BadCard);
    assert(g.eventsAfter(101,initial.nextCursor).events.empty());
    assert(g.playCard(101,v.revision,find(v,"guard"),std::nullopt).code==Error::Ok);
    auto delta=g.eventsAfter(101,initial.nextCursor); assert(delta.events.size()==2);
    for(auto& e:delta.events)assert(e.revision==2&&e.battleId==101);
    assert(delta.events[0].kind==sts::EventKind::CardPlayed&&delta.events[1].kind==sts::EventKind::Block);
    assert(g.eventsAfter(101,delta.nextCursor).events.empty());
    for(int i=0;i<50;++i)assert(g.endTurn(101,g.battleView().revision).code==Error::Ok);
    auto full=g.eventsAfter(101,0); assert(full.gap&&full.events.empty()&&full.firstAvailable>1);
    assert(full.nextCursor==g.battleView().lastEventSeq);
    assert(full.nextCursor-full.firstAvailable==199);
    // Gap metadata identifies the exact retained window, but never leaks a
    // partial event suffix that a caller could mistake for a complete delta.
    assert(g.battleView().battleId==101 && g.battleView().revision>1);
    assert(g.eventsAfter(101,full.firstAvailable-1).events.size()==
           static_cast<std::size_t>(full.nextCursor-full.firstAvailable+1));
    assert(!g.eventsAfter(101,full.firstAvailable-1).gap);
    assert(g.eventsAfter(101,full.firstAvailable-2).gap);
    assert(g.eventsAfter(101,full.nextCursor+1).gap);
    assert(g.eventsAfter(102,0).code==Error::Stale&&g.eventsAfter(102,0).events.empty());
    assert(g.abandonBattle(101).code==Error::Ok); assert(g.beginBattle(input(*s,102)).code==Error::Ok);
    assert(g.eventsAfter(102,0).firstAvailable==1);
    std::cout<<"Event cursor, revisions, gap and reset PASS\n";
}
int main(){testSelfTarget();testChainConfigurationValidation();testUnknownInitializationException();testEventCursor();testRuleEnemyAdapter();testSpecialAdapter();testChainAdapter();testRelicAdapter();
    testPowerAdapter();testView();testRevision();testTurn();testBadInput();testOutcome();testAbandon();testLowEnergy();std::cout<<"\nAll adapter tests passed!\n";}
