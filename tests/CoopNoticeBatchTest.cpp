#include "net/CoopNoticeBatch.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>
#include <tuple>
#include <vector>

using namespace sts::net;

static CoopNotice makeNotice(Notice kind, std::uint64_t battleId,
                             std::uint64_t revision, int round,
                             bool gap = false, int eventAmount = 0) {
    CoopNotice notice{};
    notice.kind = kind;
    notice.battleId = battleId;
    notice.revision = revision;
    notice.gap = gap;
    auto snapshot = std::make_shared<CoopSnapshot>();
    snapshot->battleId = battleId;
    snapshot->revision = revision;
    snapshot->round = round;
    notice.snapshot = std::move(snapshot);
    if (eventAmount != 0) {
        CoopEvent event;
        event.kind = "damage";
        event.source = 0;
        event.target = 2;
        event.amount = eventAmount;
        notice.events.push_back(std::move(event));
    }
    return notice;
}

static void preservesEachNoticeSnapshotAcrossRounds() {
    std::vector<CoopNotice> notices;
    notices.push_back(makeNotice(Notice::Updated, 42, 1, 1, false, 99)); // stale
    notices.push_back(makeNotice(Notice::Updated, 42, 2, 2, false, 7));
    notices.push_back(makeNotice(Notice::Rejected, 42, 8, 8, false, 88)); // not a state update
    notices.push_back(makeNotice(Notice::Updated, 99, 9, 9, false, 77)); // other battle
    notices.push_back(makeNotice(Notice::Updated, 42, 3, 3, false, 5));

    // A malformed snapshot must not be accepted even if its notice metadata matches.
    auto malformed = makeNotice(Notice::Updated, 42, 4, 4, false, 4);
    auto wrongSnapshot = std::make_shared<CoopSnapshot>(*malformed.snapshot);
    wrongSnapshot->revision = 400;
    malformed.snapshot = wrongSnapshot;
    notices.push_back(std::move(malformed));

    std::vector<std::tuple<int, std::uint64_t, int>> observed;
    const bool updated = forEachAcceptedNotice(
        notices, 42, true, 42, 1,
        [] {},
        [&](const CoopEvent& event, const CoopSnapshot& snapshot, std::uint64_t revision) {
            observed.emplace_back(snapshot.round, revision, event.amount);
        });

    assert(updated);
    assert(observed.size() == 2);
    assert(observed[0] == std::make_tuple(2, 2u, 7));
    assert(observed[1] == std::make_tuple(3, 3u, 5));
}

static void acceptsStartedNoticeWithoutPriorState() {
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 40, 7, 7, false, 70), // previous battle
        makeNotice(Notice::Started, 41, 1, 1, false, 11),
        makeNotice(Notice::Updated, 41, 2, 2, false, 6)
    };
    std::vector<std::tuple<int, std::uint64_t, int>> observed;
    const bool updated = forEachAcceptedNotice(
        notices, 41, false, 0, 0,
        [] {},
        [&](const CoopEvent& event, const CoopSnapshot& snapshot, std::uint64_t revision) {
            observed.emplace_back(snapshot.round, revision, event.amount);
        });

    assert(updated);
    assert(observed.size() == 2);
    assert(observed[0] == std::make_tuple(1, 1u, 11));
    assert(observed[1] == std::make_tuple(2, 2u, 6));
}

static void gapWithEventsReplacesOldLog() {
    std::vector<int> log{100, 101};
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 7, 4, 4, true, 12)
    };

    const bool updated = forEachAcceptedNotice(
        notices, 7, true, 7, 3,
        [&] { log.clear(); },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            log.push_back(event.amount);
        });

    assert(updated);
    assert(log.size() == 1);
    assert(log.front() == 12);
}

static void emptyGapStillClearsOldLog() {
    std::vector<int> log{1, 2, 3};
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 8, 5, 5, true)
    };

    const bool updated = forEachAcceptedNotice(
        notices, 8, true, 8, 4,
        [&] { log.clear(); },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            log.push_back(event.amount);
        });

    assert(updated);
    assert(log.empty());
}

int main() {
    preservesEachNoticeSnapshotAcrossRounds();
    acceptsStartedNoticeWithoutPriorState();
    gapWithEventsReplacesOldLog();
    emptyGapStillClearsOldLog();
    std::cout << "Co-op notice batch regression tests passed (4 cases).\n";
    return 0;
}
