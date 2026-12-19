#pragma once

#include "CoopSession.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace sts::net {

// Visits only notices that carry a valid, revision-matched snapshot for the
// latest battle. Each event is paired with the snapshot owned by its notice,
// not with the session's potentially newer current snapshot.
template <typename OnGap, typename OnEvent>
std::shared_ptr<const CoopSnapshot> forEachAcceptedNotice(
                           const std::vector<CoopNotice>& notices,
                           std::uint64_t latestBattleId,
                           bool hasState,
                           std::uint64_t stateBattleId,
                           std::uint64_t stateRevision,
                           OnGap&& onGap,
                           OnEvent&& onEvent) {
    std::shared_ptr<const CoopSnapshot> latestAccepted;
    std::uint64_t previousRevision = stateRevision;
    bool hasPreviousRevision = hasState && stateBattleId == latestBattleId;
    for (const auto& notice : notices) {
        if (notice.battleId != latestBattleId ||
            (notice.kind != Notice::Started && notice.kind != Notice::Updated)) {
            continue;
        }
        // Reject duplicates and out-of-order notices within this batch too.
        if (hasPreviousRevision && notice.revision <= previousRevision) {
            continue;
        }
        if (!notice.snapshot ||
            notice.snapshot->battleId != notice.battleId ||
            notice.snapshot->revision != notice.revision) {
            continue;
        }
        if (notice.gap) {
            onGap();
        }
        for (const auto& event : notice.events) {
            onEvent(event, *notice.snapshot, notice.revision);
        }
        hasPreviousRevision = true;
        previousRevision = notice.revision;
        latestAccepted = notice.snapshot;
    }
    return latestAccepted;
}

// Build the batch consumed by BattleScene. A network gap remains pending until
// one successful read returns the complete retained window for UI replacement.
inline EventBatch makeCoopEventBatch(const std::vector<BattleEvent>& events,
                                     std::uint64_t nextCursor,
                                     bool& resetPending,
                                     std::uint64_t battleId,
                                     std::uint64_t revision,
                                     std::uint64_t cursor) {
    EventBatch batch;
    batch.code = Error::Ok;
    batch.battleId = battleId;
    batch.revision = revision;
    batch.firstAvailable = events.empty() ? 0 : events.front().sequence;
    batch.nextCursor = nextCursor;
    if (std::exchange(resetPending, false)) {
        batch.gap = true; // Also true for an empty replacement window.
        batch.events = events;
        return batch;
    }
    batch.gap = batch.firstAvailable && cursor < batch.firstAvailable - 1;
    for (const auto& event : events) {
        if (batch.gap || event.sequence > cursor) {
            batch.events.push_back(event);
        }
    }
    return batch;
}

} // namespace sts::net
