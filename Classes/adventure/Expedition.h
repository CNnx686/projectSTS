#pragma once

#include "MapGenerator.h"
#include "Reward.h"
#include "Potions.h"
#include <algorithm>

namespace sts {
enum class Stop { Off, Route, Battle, Reward, Chest, Camp, Won, Lost };
enum class Choice { Travel, Pick, Skip, Heal, Remove, Drink, Refill };

struct Traveller {
    int hp = 0, maxHp = 0;
    std::vector<CardId> deck;
    std::vector<std::string> relics, offers;
    potions::Stock stock = potions::initial; // 疗伤药、体力药，各最多两瓶
    bool done = false;
};

// Only the host mutates a candidate copy. The guest receives the public state,
// never the reward history or the authority to select a seat in a command.
struct Expedition {
    std::uint64_t id = 0, revision = 0;
    std::uint32_t seed = 0;
    int node = 0;
    Stop stage = Stop::Off;
    std::array<Traveller, 2> players{};
    // Local display history only. Never used to authorize travel or serialized on the wire.
    std::vector<int> trail{0};
    void inheritTrail(const Expedition& previous) {
        if (!active())
            return;
        if (id == previous.id && seed == previous.seed)
            trail = previous.trail;
        if (trail.back() != node)
            trail.push_back(node);
    }
    bool active() const { return stage != Stop::Off; }

    Result begin(std::uint64_t number, std::uint32_t value, const std::array<Character, 2>& roster) {
        if (active() || !number)
            return {Error::WrongPhase, "已有进行中的旅程"};
        for (const auto& c : roster)
            if (c.maxHp <= 0 || c.maxHp > 999940 || c.deck.empty() || c.deck.size() > 120 ||
                c.relics.size() > 13)
                return {Error::BadCharacter, "角色配置无效"};
        *this = {};
        id = number;
        revision = 1;
        seed = value;
        stage = Stop::Route;
        for (int i = 0; i < 2; ++i) {
            auto& p = players[i];
            p.maxHp = p.hp = roster[i].maxHp;
            p.deck = roster[i].deck;
            p.relics = roster[i].relics;
            characters[i] = roster[i].id;
        }
        return {};
    }

    Result choose(int slot, std::uint64_t number, std::uint64_t expected, Choice action, int arg) {
        if (slot < 0 || slot > 1)
            return {Error::WrongActor, "无效席位"};
        if (!active() || id != number || revision != expected)
            return {Error::Stale, "队伍状态已更新，请重新选择"};
        auto& p = players[slot];
        if (stage == Stop::Battle || p.done)
            return {Error::WrongPhase, "请等待队友"};
        if (stage == Stop::Route) {
            if (action == Choice::Drink) {
                if (!potions::drink(p.stock, arg, p.hp, p.maxHp))
                    return {Error::NotOffered, "药剂不足或生命已满"};
            } else {
                if (action != Choice::Travel)
                    return {Error::WrongPhase, "请先选择路线"};
                if (slot != 0)
                    return {Error::WrongActor, "由房主选路"};
                const auto map = MapGenerator::generate(seed);
                const auto& paths = map[node].next;
                if (std::find(paths.begin(), paths.end(), arg) == paths.end())
                    return {Error::Unreachable, "无法到达此处"};
                node = arg;
                trail.push_back(node);
                const auto kind = map[node].kind;
                stage = kind == NodeKind::Chest  ? Stop::Chest
                        : kind == NodeKind::Rest ? Stop::Camp
                                                 : Stop::Battle;
                if (stage == Stop::Chest) {
                    for (auto& seat : players) {
                        for (const char* relic : {"iron_wall", "poison_coating", "embers"}) {
                            if (std::find(seat.relics.begin(), seat.relics.end(), relic) ==
                                seat.relics.end()) {
                                seat.offers = {relic};
                                break;
                            }
                        }
                    }
                }
            }
        } else {
            if (action == Choice::Skip) {
                // Skip an offer or acknowledge the final result.
            } else if (action == Choice::Pick && (stage == Stop::Reward || stage == Stop::Chest)) {
                if (arg < 0 || static_cast<std::size_t>(arg) >= p.offers.size())
                    return {Error::NotOffered, "奖励已失效"};
                (stage == Stop::Reward ? p.deck : p.relics).push_back(p.offers[arg]);
            } else if (action == Choice::Refill && stage == Stop::Chest) {
                if (!potions::refill(p.stock, arg))
                    return {Error::NotOffered, u8"无法补充，每种限两瓶"};
            } else if (action == Choice::Heal && stage == Stop::Camp) {
                p.hp = std::min(p.maxHp, p.hp + p.maxHp * 3 / 10);
            } else if (action == Choice::Remove && stage == Stop::Camp && p.deck.size() > 5 && arg >= 0 &&
                       static_cast<std::size_t>(arg) < p.deck.size()) {
                p.deck.erase(p.deck.begin() + arg);
            } else
                return {Error::NotOffered, "当前无法这样操作"};
            p.offers.clear();
            p.done = true;
            if (players[0].done && players[1].done) {
                if (stage == Stop::Won || stage == Stop::Lost) {
                    *this = {};
                    return {};
                }
                for (auto& seat : players)
                    seat.done = false;
                stage = Stop::Route;
            }
        }
        ++revision;
        return {};
    }

    Result settle(const GameData& data, bool won, std::array<int, 2> hp) {
        if (stage != Stop::Battle)
            return {Error::WrongPhase, "无待结算战斗"};
        for (int i = 0; i < 2; ++i)
            if (hp[i] < (won ? 1 : 0) || hp[i] > players[i].maxHp)
                return {Error::BadResult, "战果生命无效"};
        stage = !won ? Stop::Lost : node == 26 ? Stop::Won : Stop::Reward;
        for (int i = 0; i < 2; ++i) {
            auto& p = players[i];
            p.hp = hp[i];
            if (stage == Stop::Reward) {
                std::mt19937 rng(seed ^ static_cast<unsigned>(node * 2 + i));
                p.offers = drawReward(data.rewardPools(characters[i]), shown[i], rng);
                for (const auto& card : p.offers)
                    ++shown[i][card];
            }
        }
        ++revision;
        return {};
    }

private:
    std::array<std::string, 2> characters{};
    std::array<Counts, 2> shown{};
};
} // namespace sts
