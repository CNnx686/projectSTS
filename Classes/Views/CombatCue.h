#pragma once
#include "adapters/GameData.h"
#include <algorithm>
#include <map>
#include <limits>
#include <string_view>

namespace combatfx {

enum class Spell {
    Generic,
    Strike,
    Cleave,
    Twin,
    Shatter,
    Venom,
    Guard,
    Wall,
    Insight,
    Weaken,
    Corrode,
    Metal,
    Rage,
    Blades,
    Spirit,
    Break,
    Execute,
    Flick,
    Spark,
    Link,
    Gamble,
    Fan
};

// Single player appends the cost after a full-width semicolon. The wire
// already carries the key alone. Neither path depends on translated titles.
inline Spell spell(std::string_view detail) {
    static constexpr std::string_view keys[] = {
        "strike",          "heavy_slash",   "double_hit",   "armor_break", "poison_blade", "defend",
        "iron_wall",       "insight",       "weaken",       "corrode",     "metallicize",  "blood_rage",
        "thousand_blades", "battle_spirit", "break_guard",  "execute",     "light_strike", "spark",
        "chain_boost",     "all_in",        "lainly_defend"};
    const auto key = detail.substr(0, detail.find(u8"；"));
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i)
        if (keys[i] == key)
            return static_cast<Spell>(i + 1);
    return Spell::Generic;
}

inline bool poisoned(const sts::Unit& u) {
    auto it = u.statuses.find("poison");
    return u.hp > 0 && it != u.statuses.end() && it->second > 0;
}

inline bool tick(const sts::BattleEvent& e) {
    return e.kind == sts::EventKind::Damage && e.detail.rfind("poison;", 0) == 0;
}

inline bool burrows(const sts::BattleEvent& e) {
    return e.kind == sts::EventKind::Block && e.actor == e.target && e.value > 0 &&
           e.detail == "persistentBlock";
}

// The core stops a multi-hit action at lethal damage. A fully absorbed
// hit still emits Damage(0); a poison tick never counts as a sword strike.
inline bool secondStrike(const std::vector<sts::BattleEvent>& v, std::size_t index) {
    using K = sts::EventKind;
    const auto& play = v.at(index);
    int hits = 0;
    for (++index; index < v.size(); ++index) {
        const auto& e = v[index];
        if (e.kind == K::CardPlayed || e.kind == K::ChainCast || e.kind == K::TurnEnd ||
            e.revision != play.revision || e.battleId != play.battleId)
            break;
        if (e.target != play.target)
            continue;
        if (e.kind == K::Death)
            break;
        if (e.actor == play.actor && e.kind == K::Damage && !tick(e) && ++hits == 2)
            return true;
    }
    return false;
}

// Both adapters emit loss of temporary / persistent block immediately
// before Damage, including Damage(0). A standalone corrosion loss or a
// turn reset has no paired hit. Use the original order before popups merge.
inline void markImpact(const std::vector<sts::BattleEvent>& events, std::size_t index, float delay,
                       std::map<std::uint64_t, float>& times) {
    const auto& hit = events.at(index);
    if (hit.kind != sts::EventKind::Damage || tick(hit))
        return;
    times[hit.sequence] = delay;
    while (index > 0) {
        const auto& cost = events[--index];
        if (cost.kind != sts::EventKind::Block || cost.value >= 0 || cost.actor != hit.actor ||
            cost.target != hit.target || cost.revision != hit.revision || cost.battleId != hit.battleId)
            break;
        times[cost.sequence] = delay;
    }
}

// Preserve the full event log. Collapse only the terminal visual counters,
// where the fifth queued popup would otherwise outlive the battle scene.
inline std::vector<sts::BattleEvent> cues(const sts::EventBatch& batch, const sts::BattleView& view,
                                          std::uint64_t seen, bool terminal) {
    using Kind = sts::EventKind;
    std::vector<sts::BattleEvent> out;
    if (batch.gap || batch.code != sts::Error::Ok || batch.battleId != view.battleId ||
        batch.revision != view.revision)
        return out;
    for (auto& e : batch.events) {
        if (e.battleId != view.battleId || e.revision != view.revision || e.sequence <= seen)
            continue;
        seen = e.sequence;
        if (terminal && e.kind == Kind::Damage && e.value > 0) {
            auto prior = std::find_if(out.begin(), out.end(), [&](const sts::BattleEvent& v) {
                return v.kind == e.kind && v.actor == e.actor && v.target == e.target && v.value > 0 &&
                       tick(e) == tick(v);
            });
            if (prior != out.end() && prior->value <= (std::numeric_limits<int>::max)() - e.value) {
                prior->value += e.value;
                continue;
            }
        }
        out.push_back(e);
    }
    return out;
}
} // namespace combatfx
