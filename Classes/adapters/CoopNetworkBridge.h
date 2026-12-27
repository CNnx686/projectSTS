#pragma once
#include "CoopBattleHost.h"
#include "../net/CoopSession.h"

namespace sts {
// A -> D 的桥接层。不拥有 socket，不负责发包或房间状态。
// D 在同一线程调用 start/act，然后取 snapshot/events。
class CoopNetworkBridge final {
public:
    struct NetworkEvents {
        EventBatch core; // 保留完整 A 事件，gap 为 true 时 D 必须重载日志
        std::vector<net::CoopEvent> events;
    };
    explicit CoopNetworkBridge(std::shared_ptr<const BattleContentSource> source)
        : host_(std::move(source)) {}

    // 无 config 时使用 B/A 内容源提供的规则敌人；传 config 时采用 D 的固定意图。
    // 开战 ID 由 D 分配；新的 start 请求必须使用新 ID。
    Result start(const CoopBattleInput& in, const std::optional<net::CoopEncounter>& config = std::nullopt) {
        auto s = host_.snapshot();
        if (s.battleId && !s.won.has_value())
            return {Error::WrongPhase, "上一场战斗尚未结束"};
        if (!config)
            return host_.beginBattle(in);
        auto converted = convertEncounter(*config);
        if (!converted)
            return {Error::BadResult, "Invalid encounter configuration"};
        return host_.beginBattleWithEncounter(in, std::move(converted));
    }
    Result playCard(int slot, std::uint64_t id, std::uint64_t rev, CardInstanceId instance,
                    std::optional<int> target) {
        return host_.playCard(slot, id, rev, instance, target);
    }
    Result endTurn(int slot, std::uint64_t id, std::uint64_t rev) { return host_.endTurn(slot, id, rev); }
    Result abandonBattle(std::uint64_t id) { return host_.abandonBattle(id); }
    std::optional<CoopBattleOutcome> outcome() const { return host_.outcome(); }
    std::optional<net::CoopSnapshot> snapshot() const {
        const auto s = host_.snapshot();
        if (!s.battleId)
            return std::nullopt;
        net::CoopSnapshot out;
        out.battleId = s.battleId;
        out.revision = s.revision;
        out.seed = s.seed;
        out.round = s.turn;
        out.activeSlot = s.won.has_value() ? -1 : s.activeSlot;
        out.won = s.won;
        for (int i = 0; i < 2; ++i) {
            const auto& p = s.players[i];
            auto& v = out.players[i];
            v.characterId = p.characterId;
            v.unit = p.unit;
            v.isDead = p.isDead;
            v.energy = p.energy;
            v.drawCount = p.drawCount;
            v.discardCount = p.discardCount;
            v.exhaustCount = p.exhaustCount;
            v.hand = p.hand;
            v.relics = p.relics;
        }
        // D 现有协议在结算快照中复活玩家；A 的内部现场仍保留死亡状态。
        if (s.won == true) {
            const auto result = host_.outcome();
            if (result)
                for (int i = 0; i < 2; ++i) {
                    out.players[i].unit.hp = result->hp[i];
                    out.players[i].isDead = result->hp[i] == 0;
                }
        }
        out.enemies = s.enemies;
        for (auto& enemy : out.enemies) {
            // D::putEnemy 无条件 .value()；死亡/结算时必须提供 Unknown。
            if (!enemy.intent)
                enemy.intent = Intent{};
            auto& intent = *enemy.intent;
            if (intent.kind == IntentKind::Debuff && intent.status == "block" && intent.stacks < 0) {
                intent.status = "corrosion";
                intent.stacks = -intent.stacks;
            }
        }
        out.enemy = out.enemies.front();
        return out;
    }
    // 每次成功操作后从上一次 nextCursor 读取。禁止把 gap 当作完整增量。
    NetworkEvents eventsAfter(std::uint64_t id, std::uint64_t cursor) const {
        NetworkEvents out;
        out.core = host_.eventsAfter(id, cursor);
        if (out.core.code != Error::Ok)
            return out;
        const auto& src = out.core.events;
        for (std::size_t i = 0; i < src.size(); ++i) {
            const auto& e = src[i];
            net::CoopEvent v;
            v.source = e.actor;
            v.target = e.target;
            v.amount = e.value;
            v.detail = e.detail.empty() ? e.text : e.detail;
            switch (e.kind) {
            case EventKind::CardPlayed:
                v.kind = "card";
                v.detail = e.detail.substr(0, e.detail.find("；"));
                break;
            case EventKind::Damage:
                v.kind = e.detail.rfind("poison;", 0) == 0 ? "poison" : "damage";
                // 伤害前紧邻的扣盾事件合计为 absorbed；日志缺口时仅能看到保留部分。
                if (v.kind == "damage")
                    for (std::size_t j = i; j > 0;) {
                        const auto& b = src[--j];
                        if (b.kind != EventKind::Block || b.value >= 0 || b.actor != e.actor ||
                            b.target != e.target || b.revision != e.revision)
                            break;
                        v.absorbed += -b.value;
                    }
                break;
            case EventKind::Block:
                v.kind = e.value < 0 ? "block_loss" : "block";
                if (e.value < 0)
                    v.amount = -e.value;
                break;
            case EventKind::StatusApplied:
                v.kind = e.value < 0 && e.detail == "strength" ? "debuff" : "status";
                if (v.kind != "debuff" && v.amount < 0)
                    v.amount = -v.amount;
                break;
            case EventKind::StatusTick:
                v.kind = "status_tick";
                if (v.amount < 0)
                    v.amount = -v.amount;
                break;
            case EventKind::TurnStart:
                v.kind = "turn";
                break;
            case EventKind::TurnEnd:
                v.kind = "turn_end";
                break;
            case EventKind::ChainCast:
                v.kind = "chain";
                break;
            case EventKind::Death:
                v.kind = "down";
                break;
            case EventKind::RelicTriggered:
                v.kind = "relic";
                break;
            case EventKind::PowerTriggered:
                v.kind = "power";
                break;
            case EventKind::Heal:
                v.kind = "heal";
                break;
            case EventKind::Victory:
                v.kind = "victory";
                break;
            case EventKind::Defeat:
                v.kind = "defeat";
                break;
            default:
                v.kind = "system";
                break;
            }
            // 旧 wire 只允许 strength debuff 为负；保留其它带符号值在 core 中。
            if (v.amount < 0 && !(v.kind == "debuff" && v.detail == "strength"))
                v.amount = 0;
            // D Reader::str 最长 256 字节。超长内容保留在 core 中，wire 用简短说明。
            if (v.detail.size() > CoopBattleHost::maxWireBytes)
                v.detail = "See core event log";
            out.events.push_back(std::move(v));
        }
        // 仅首次读取胜利事件时追加 D 的复活动画；重复轮询同一 cursor 可重复返回同一批。
        const auto result = host_.outcome();
        const auto raw = host_.snapshot();
        if (result && result->won && std::any_of(src.begin(), src.end(), [](const BattleEvent& e) {
                return e.kind == EventKind::Victory;
            }))
            for (int i = 0; i < 2; ++i)
                if (raw.players[i].isDead)
                    out.events.push_back({"revive", i, i, result->hp[i], 0, {}});
        return out;
    }

private:
    static std::optional<StatusType> status(const std::string& s) {
        if (s == "strength")
            return StatusType::Strength;
        if (s == "weak")
            return StatusType::Weak;
        if (s == "vulnerable")
            return StatusType::Vulnerable;
        if (s == "poison")
            return StatusType::Poison;
        return std::nullopt;
    }
    static std::optional<std::vector<CoreEncounterEnemy>> convertEncounter(const net::CoopEncounter& config) {
        auto specs = config.enemies;
        if (specs.empty())
            specs.push_back({config.baseHp, config.name, config.pattern});
        if (specs.size() > 4)
            return std::nullopt;
        std::vector<CoreEncounterEnemy> out;
        for (const auto& spec : specs) {
            if (spec.pattern.empty() || spec.pattern.size() > 64)
                return std::nullopt;
            CoreEncounterEnemy e;
            e.name = spec.name;
            e.maxHp = spec.baseHp;
            for (const auto& i : spec.pattern) {
                if (i.status.size() > CoopBattleHost::maxWireBytes)
                    return std::nullopt;
                CoreEnemyIntent c;
                c.damage = i.damage;
                c.hits = i.hits;
                c.block = i.block;
                c.stacks = i.stacks;
                switch (i.kind) {
                case IntentKind::Attack:
                    if (!i.hits || i.stacks < 0 || (i.stacks && i.status != "vulnerable"))
                        return std::nullopt;
                    c.kind = CoreIntentKind::Attack;
                    if (i.stacks)
                        c.status = StatusType::Vulnerable;
                    break;
                case IntentKind::Defend:
                    c.kind = CoreIntentKind::Defend;
                    break;
                case IntentKind::Burrow:
                    c.kind = CoreIntentKind::Burrow;
                    break;
                case IntentKind::Stunned:
                    c.kind = CoreIntentKind::Stunned;
                    break;
                case IntentKind::Unknown:
                    c.kind = CoreIntentKind::Unknown;
                    break;
                case IntentKind::Buff:
                    if (i.status != "strength" || i.stacks < 0)
                        return std::nullopt;
                    c.kind = CoreIntentKind::Buff;
                    break;
                case IntentKind::Debuff:
                    c.kind = CoreIntentKind::Debuff;
                    if (i.status == "corrosion") {
                        if (i.stacks <= 0)
                            return std::nullopt;
                        c.shieldLoss = i.stacks;
                        c.stacks = 0;
                    } else {
                        auto s = status(i.status);
                        if (!s)
                            return std::nullopt;
                        c.status = *s;
                    }
                    break;
                default:
                    return std::nullopt;
                }
                e.pattern.push_back(c);
            }
            out.push_back(std::move(e));
        }
        return out;
    }
    CoopBattleHost host_;
};
} // namespace sts
