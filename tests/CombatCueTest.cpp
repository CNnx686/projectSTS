// Standalone C++17, no renderer or SDK needed. Run with assertions enabled.
#include "Views/CombatCue.h"
#include <cassert>
#include <iostream>
#include <set>

int main() {
    using namespace combatfx;
    using K = sts::EventKind;
    std::set<Spell> seen;
    for (std::string key :
         {"strike",          "defend",       "light_strike", "heavy_slash", "corrode",       "armor_break",
          "double_hit",      "poison_blade", "weaken",       "insight",     "iron_wall",     "metallicize",
          "thousand_blades", "blood_rage",   "break_guard",  "execute",     "battle_spirit", "all_in",
          "chain_boost",     "spark",        "lainly_defend"}) {
        assert(spell(key) == spell(key + u8"；消耗能量 1"));
        assert(spell(key) != Spell::Generic);
        assert(seen.insert(spell(key)).second);
    }
    assert(seen.size() == 21 && spell("") == Spell::Generic && spell(u8"防御") == Spell::Generic);
    assert(spell("spark_extra") == Spell::Generic);

    sts::Unit u;
    u.hp = 5;
    assert(!poisoned(u));
    u.statuses["poison"] = 3;
    assert(poisoned(u));
    u.hp = 0;
    assert(!poisoned(u));
    u.hp = 5;
    u.statuses.clear();
    assert(!poisoned(u));

    sts::BattleEvent e;
    e.actor = e.target = 2;
    e.kind = K::Block;
    e.value = 8;
    e.detail = "persistentBlock";
    assert(burrows(e));
    e.value = -8;
    assert(!burrows(e));
    e.value = 8;
    e.actor = 1;
    assert(!burrows(e));
    e.actor = 2;
    e.detail = "block";
    assert(!burrows(e));

    sts::BattleView view;
    sts::EventBatch b;
    b.code = sts::Error::Ok;
    view.battleId = b.battleId = e.battleId = 55;
    view.revision = b.revision = e.revision = 4;
    e.actor = 0;
    e.kind = K::Damage;
    e.detail = "";
    e.value = 2;
    for (int i = 1; i <= 5; ++i) {
        e.sequence = i;
        b.events.push_back(e);
    }
    auto hit = cues(b, view, 0, true);
    assert(hit.size() == 1 && hit.front().value == 10);
    assert(b.events.front().value == 2 && cues(b, view, 0, false).size() == 5);
    assert(cues(b, view, 4, true).front().value == 2);
    assert(cues(b, view, 5, false).empty());
    b.gap = true;
    assert(cues(b, view, 0, true).empty());
    b.gap = false;
    b.revision++;
    assert(cues(b, view, 0, true).empty());
    b.revision--;
    b.code = sts::Error::Stale;
    assert(cues(b, view, 0, false).empty());
    b.code = sts::Error::Ok;
    e.detail = "poison; tick";
    assert(tick(e));
    e.sequence = 6;
    b.events.push_back(e);
    e.detail = "";
    e.target = 3;
    e.sequence = 7;
    b.events.push_back(e);
    b.events.push_back(e);
    e.actor = 1;
    e.sequence = 8;
    b.events.push_back(e);
    e.value = 0;
    e.sequence = 9;
    b.events.push_back(e);
    e.battleId++;
    e.sequence = 10;
    b.events.push_back(e);
    auto mixed = cues(b, view, 0, true);
    assert(mixed.size() == 5 && mixed[0].value == 10 && tick(mixed[1]) && mixed[2].target == 3);
    assert(mixed[3].actor == 1 && mixed[4].value == 0);
    std::map<std::uint64_t, float> times;
    auto loss = e;
    loss.kind = K::Block;
    loss.value = -3;
    std::vector<sts::BattleEvent> actions{loss, loss, loss, e, loss, e, loss};
    actions[0].actor = -1;
    for (unsigned i = 0; i < actions.size(); ++i)
        actions[i].sequence = i + 1;
    markImpact(actions, 3, .20f, times);
    markImpact(actions, 5, .30f, times);
    assert(times.size() == 5 && times.at(2) == times.at(3) && times.at(3) == times.at(4));
    assert(times.at(5) == times.at(6) && times.at(5) > times.at(4));
    assert(!times.count(1) && !times.count(7));
    auto play = e, dead = e;
    play.kind = K::CardPlayed;
    dead.kind = K::Death;
    e.value = 0;
    assert(secondStrike({play, loss, e, loss, e}, 0));
    assert(!secondStrike({play, e, dead, e}, 0));
    assert(!secondStrike({play, e, play, e}, 0));
    auto other = e;
    other.target++;
    assert(!secondStrike({play, e, other}, 0));
    e.detail = "poison; tick";
    assert(!secondStrike({play, e, e}, 0));
    std::cout << "Combat cues PASS: 21 cards, poison, burrow, cursor, gap, final hits, split targets\n";
}
