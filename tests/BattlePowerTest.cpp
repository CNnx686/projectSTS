#include "Battle.h"
#include <cassert>
#include <iostream>

Card powerCard(const std::string& id, int amount, int cost=1) {
    Card c; c.id=id; c.name=id; c.cost=cost; c.type=CardType::Power; c.target=TargetType::Self;
    CardEffect e; e.kind=EffectKind::AddPower; e.powerId=id; e.value=amount; c.effects={e}; return c;
}
Card guardCard() {
    Card c; c.id="guard"; c.type=CardType::Skill; c.target=TargetType::Self; c.cost=1;
    CardEffect e; e.kind=EffectKind::Block; e.value=5; c.effects={e}; return c;
}
void play(Battle& b, int player, const std::string& id) {
    for (const auto& h : b.getPlayer(player).deck.getHand()) if (h.card.id==id) {
        assert(b.playCardByInstance(player,h.instance)==PlayCardResult::Success); return;
    }
    assert(false && "missing card");
}
void next(Battle& b, int player=0) {
    assert(b.endTurn(player)==PlayCardResult::Success);
    assert(b.resolveEnemyTurn());
}

class VectorGrowingPower final : public Power {
public:
    void onBattleStart(Battle& battle, Combatant& owner) override {
        appendToOwner(battle, owner);
    }
    void onCardPlayed(Battle& battle, Combatant& owner, const Card&) override {
        appendToOwner(battle, owner);
    }
    void onTurnStart(Battle& battle, Combatant& owner) override {
        appendToOwner(battle, owner);
    }
    void onTurnEnd(Battle& battle, Combatant& owner) override {
        appendToOwner(battle, owner);
    }
    std::string describe() const override { return "vector-growth-test"; }
private:
    static void appendToOwner(Battle& battle, Combatant& owner) {
        for (int i = 0; i < battle.getPlayerCount(); ++i) {
            BattlePlayer& player = battle.getPlayer(i);
            if (&player.unit == &owner) {
                player.powers.push_back(std::make_unique<ChainEnhance>());
                return;
            }
        }
        assert(false && "hook owner must belong to battle");
    }
};

class VectorGrowingRelic final : public Relic {
public:
    std::string id() const override { return "vector-growth-relic-test"; }
    void onBattleStart(Battle& battle, BattlePlayer& owner) override {
        owner_ = &owner;
        append(owner);
        // Startup callbacks must not invalidate the player/enemy traversals.
        assert(!battle.addPlayer(30,{}));
        assert(!battle.addEnemy(std::make_unique<Combatant>(1)));
        assert(!battle.addRuleEnemy(CoreEnemyKind::Slime));
        assert(!battle.addRelic(0,"star_poker"));
        assert(!battle.configureChainCast(0,0.5,1));
        assert(battle.getPlayerCount()==1 && battle.getEnemyCount()==1);
    }
    bool preserveOpeningBlockOnTurnStart() override {
        if (owner_) append(*owner_);
        return false;
    }
    void onTurnStart(Battle&, BattlePlayer& owner) override { append(owner); }
    void onTurnEnd(Battle&, BattlePlayer& owner) override { append(owner); }
    void onCardPlayed(Battle&, BattlePlayer& owner, const Card&, int) override {
        append(owner);
    }
private:
    class PassiveRelic final : public Relic {
    public:
        std::string id() const override { return "vector-growth-passive-test"; }
    };
    static void append(BattlePlayer& owner) {
        owner.relics.push_back(std::make_unique<PassiveRelic>());
    }
    BattlePlayer* owner_ = nullptr;
};
int main() {
    {
        Battle b(42); assert(b.addPlayer(80,{powerCard("metallicize",3),guardCard()}));
        CoreEnemyIntent a; a.kind=CoreIntentKind::Attack; a.damage=8;
        assert(b.addEnemy(std::make_unique<Combatant>(40),{a})); assert(b.startBattle());
        play(b,0,"metallicize"); assert(b.getPlayer(0).deck.getExhaustPileCount()==1);
        assert(b.getPlayer(0).unit.getBlock()==0); assert(b.endTurn(0)==PlayCardResult::Success);
        assert(b.getPlayer(0).unit.getBlock()==3); assert(b.resolveEnemyTurn());
        assert(b.getPlayer(0).unit.getHp()==75); next(b); assert(b.getPlayer(0).unit.getHp()==70);
        assert(b.getPlayer(0).deck.getExhaustPileCount()==1); assert(b.getPlayer(0).deck.getHandCount()==1);
        std::cout<<"Metallicize and exhaust PASS\n";
    }
    {
        Battle b; assert(b.addPlayer(80,{powerCard("blood_rage",2)})); assert(b.addEnemy(std::make_unique<Combatant>(40))); assert(b.startBattle());
        play(b,0,"blood_rage"); assert(b.getPlayer(0).unit.getStatus(StatusType::Strength)==0);
        next(b); assert(b.getPlayer(0).unit.getStatus(StatusType::Strength)==2);
        next(b); assert(b.getPlayer(0).unit.getStatus(StatusType::Strength)==4);
        std::cout<<"Blood rage PASS\n";
    }
    {
        Battle b(42); assert(b.addPlayer(80,{powerCard("thousand_blades",1,2),guardCard()}));
        assert(b.addEnemy(std::make_unique<Combatant>(2))); assert(b.startBattle());
        play(b,0,"thousand_blades"); assert(b.getEnemy(0).getHp()==1);
        play(b,0,"guard"); assert(b.getPhase()==BattlePhase::Victory);
        std::cout<<"Thousand blades and victory PASS\n";
    }
    {
        Battle b(42); assert(b.addPlayer(80,{powerCard("metallicize",3),powerCard("metallicize",3)}));
        assert(b.addPlayer(65,{guardCard()})); assert(b.addEnemy(std::make_unique<Combatant>(40))); assert(b.startBattle());
        play(b,0,"metallicize"); play(b,0,"metallicize"); assert(b.endTurn(0)==PlayCardResult::Success);
        assert(b.getPlayer(0).unit.getBlock()==6 && b.getPlayer(1).unit.getBlock()==0);
        assert(b.getPlayer(1).powers.empty()); std::cout<<"Stacking and coop isolation PASS\n";
    }
    {
        Battle b; assert(b.addPlayer(80,{powerCard("invalid",3)})); assert(b.addEnemy(std::make_unique<Combatant>(40))); assert(b.startBattle());
        assert(b.playCard(0,0)==PlayCardResult::UnsupportedCard);
        assert(b.getPlayer(0).getEnergy()==3 && b.getPlayer(0).deck.getHandCount()==1 && b.getPlayer(0).powers.empty());
        std::cout<<"Unsupported power atomic rejection PASS\n";
    }
    {
        auto run=[](){Battle b(123); assert(b.addPlayer(80,{powerCard("thousand_blades",1,2),guardCard()}));
            for(int i=0;i<3;++i) assert(b.addEnemy(std::make_unique<Combatant>(40))); assert(b.startBattle());
            play(b,0,"thousand_blades"); play(b,0,"guard"); return std::vector<int>{b.getEnemy(0).getHp(),b.getEnemy(1).getHp(),b.getEnemy(2).getHp()};};
        auto hp=run(); assert(hp==run()); assert(hp[0]+hp[1]+hp[2]==118);
        std::cout<<"Seeded random target PASS\n";
    }
    {
        // A hook may grant another power while the owning vector is being
        // traversed. The new power is deferred until the next trigger pass.
        Battle b(42);
        assert(b.addPlayer(80,{guardCard()}));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        b.getPlayer(0).powers.push_back(std::make_unique<VectorGrowingPower>());
        assert(b.startBattle());
        assert(b.getPlayer(0).powers.size()==3); // battle-start + turn-start hooks
        play(b,0,"guard");
        assert(b.getPlayer(0).powers.size()==4);
        assert(b.endTurn(0)==PlayCardResult::Success);
        assert(b.getPlayer(0).powers.size()==5); // turn-end hook
        std::cout<<"Power hook vector-growth safety PASS\n";
    }
    {
        // Relic virtual hooks can also grow the owner's relic vector.
        Battle b(43);
        assert(b.addPlayer(80,{guardCard()}));
        assert(b.addEnemy(std::make_unique<Combatant>(40)));
        b.getPlayer(0).relics.push_back(std::make_unique<VectorGrowingRelic>());
        assert(b.startBattle());
        assert(b.getPlayer(0).relics.size()==4); // battle-start, opening-block, turn-start
        play(b,0,"guard");
        assert(b.getPlayer(0).relics.size()==5);
        assert(b.endTurn(0)==PlayCardResult::Success);
        assert(b.getPlayer(0).relics.size()==6); // turn-end hook
        std::cout<<"Relic hook vector-growth safety PASS\n";
    }
    std::cout<<"All Battle power tests passed!\n";
}
