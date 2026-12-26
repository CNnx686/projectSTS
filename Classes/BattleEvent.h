#pragma once
#include <cstdint>
#include <deque>
#include <limits>
#include <string>
#include <utility>

enum class CoreEventKind { TurnStart, TurnEnd, CardPlayed, Damage, Block, Heal,
    StatusApplied, StatusTick, RelicTriggered, PowerTriggered, ChainCast, Death,
    Victory, Defeat, System };
struct CoreBattleEvent {
    CoreEventKind kind = CoreEventKind::System;
    int turn = 0, actor = -1, target = -1, value = 0, before = -1, after = -1;
    std::string text, detail;
    std::uint64_t revision = 0, sequence = 0;
};
class BattleEventLog {
public:
    static constexpr std::size_t Capacity = 200;

    // Allows a restored event stream to continue from its persisted cursor.
    explicit BattleEventLog(std::uint64_t lastSequence = 0) noexcept
        : lastSequence_(lastSequence) {}

    // Sequence zero is reserved for "no event". Once the uint64_t space is
    // exhausted, reject further appends rather than wrapping to zero and
    // making old client cursors appear valid again.
    bool push(CoreBattleEvent e) {
        if (lastSequence_ == (std::numeric_limits<std::uint64_t>::max)()) {
            exhausted_ = true;
            return false;
        }
        e.sequence = lastSequence_ + 1;
        events_.push_back(std::move(e));
        ++lastSequence_;
        if (events_.size() > Capacity) events_.pop_front();
        return true;
    }
    const std::deque<CoreBattleEvent>& entries() const { return events_; }
    std::uint64_t lastSequence() const { return lastSequence_; }
    bool exhausted() const {
        return exhausted_ || lastSequence_ == (std::numeric_limits<std::uint64_t>::max)();
    }
    bool hasGapSince(std::uint64_t cursor) const {
        if (cursor > lastSequence_) return true;
        if (events_.empty()) return cursor < lastSequence_;
        return cursor < events_.front().sequence - 1;
    }
private:
    std::deque<CoreBattleEvent> events_;
    std::uint64_t lastSequence_ = 0;
    bool exhausted_ = false;
};
