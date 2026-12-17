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
bool forEachAcceptedNotice(const std::vector<CoopNotice>& notices,
                           std::uint64_t latestBattleId,
                           bool hasState,
                           std::uint64_t stateBattleId,
                           std::uint64_t stateRevision,
                           OnGap&& onGap,
                           OnEvent&& onEvent) {
    bool updated = false;
    for (const auto& notice : notices) {
        if (notice.battleId != latestBattleId ||
            (notice.kind != Notice::Started && notice.kind != Notice::Updated)) {
            continue;
        }
        if (hasState && stateBattleId == latestBattleId &&
            notice.revision <= stateRevision) {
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
        updated = true;
    }
    return updated;
}

} // namespace sts::net
