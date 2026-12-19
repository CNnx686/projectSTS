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
    const auto accepted = forEachAcceptedNotice(
        notices, 42, true, 42, 1,
        [] {},
        [&](const CoopEvent& event, const CoopSnapshot& snapshot, std::uint64_t revision) {
            observed.emplace_back(snapshot.round, revision, event.amount);
        });

    assert(accepted);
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
    const auto accepted = forEachAcceptedNotice(
        notices, 41, false, 0, 0,
        [] {},
        [&](const CoopEvent& event, const CoopSnapshot& snapshot, std::uint64_t revision) {
            observed.emplace_back(snapshot.round, revision, event.amount);
        });

    assert(accepted);
    assert(observed.size() == 2);
    assert(observed[0] == std::make_tuple(1, 1u, 11));
    assert(observed[1] == std::make_tuple(2, 2u, 6));
}

static void gapWithEventsReplacesOldLog() {
    std::vector<int> log{100, 101};
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 7, 4, 4, true, 12)
    };

    const auto accepted = forEachAcceptedNotice(
        notices, 7, true, 7, 3,
        [&] { log.clear(); },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            log.push_back(event.amount);
        });

    assert(accepted);
    assert(log.size() == 1);
    assert(log.front() == 12);
}

static void emptyGapStillClearsOldLog() {
    std::vector<int> log{1, 2, 3};
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 8, 5, 5, true)
    };

    const auto accepted = forEachAcceptedNotice(
        notices, 8, true, 8, 4,
        [&] { log.clear(); },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            log.push_back(event.amount);
        });

    assert(accepted);
    assert(log.empty());
}

// Drive the same production helpers as CoopBattleData, including the replace
// flag consumed by BattleLogView, without requiring Cocos objects in A tests.
struct CoopSceneHarness {
    std::vector<sts::BattleEvent> retained;
    std::vector<sts::BattleEvent> displayed;
    std::uint64_t sequence = 0;
    std::uint64_t cursor = 0;
    std::uint64_t revision = 1;
    bool resetPending = false;
    int hitCount = 0;

    CoopSceneHarness() {
        appendDamage(10, 1);
        appendDamage(11, 1);
        consume();
    }

    void appendDamage(int amount, std::uint64_t eventRevision) {
        sts::BattleEvent event;
        event.kind = sts::EventKind::Damage;
        event.actor = 0;
        event.target = 2;
        event.value = amount;
        event.battleId = 42;
        event.revision = eventRevision;
        event.sequence = ++sequence;
        retained.push_back(std::move(event));
    }

    std::shared_ptr<const CoopSnapshot> accept(const std::vector<CoopNotice>& notices) {
        const auto accepted = forEachAcceptedNotice(
            notices, 42, true, 42, revision,
            [this] {
                retained.clear();
                resetPending = true;
            },
            [this](const CoopEvent& event, const CoopSnapshot&, std::uint64_t eventRevision) {
                appendDamage(event.amount, eventRevision);
            });
        if (accepted) revision = accepted->revision;
        return accepted;
    }

    sts::EventBatch consume() {
        const auto previousCursor = cursor;
        const auto batch = makeCoopEventBatch(retained, sequence, resetPending,
                                              42, revision, cursor);
        assert(batch.code == sts::Error::Ok && batch.nextCursor >= previousCursor);

        const bool newBattle = false;
        const bool replace = newBattle || batch.gap; // The BattleScene call expression.
        if (replace) {
            displayed.clear();
        } else if (batch.events.empty()) {
            cursor = batch.nextCursor;
            return batch;
        }
        displayed.insert(displayed.end(), batch.events.begin(), batch.events.end());

        // BattleScene suppresses recovery-window hit effects on a replacement.
        if (!newBattle && !batch.gap) {
            for (const auto& event : batch.events) {
                if (event.kind == sts::EventKind::Damage && event.value > 0) ++hitCount;
            }
        }
        cursor = batch.nextCursor;
        return batch;
    }
};

static void nonEmptyGapReplacesUiOnceWithoutReplayingHits() {
    CoopSceneHarness scene;
    assert(scene.displayed.size() == 2 && scene.hitCount == 2 && scene.cursor == 2);

    const auto accepted = scene.accept({
        makeNotice(Notice::Updated, 42, 2, 2, true, 6)
    });
    assert(accepted && accepted->revision == 2 && scene.sequence == 3);

    const auto replacement = scene.consume();
    assert(replacement.gap && replacement.events.size() == 1);
    assert(scene.displayed.size() == 1 && scene.displayed.front().sequence == 3);
    assert(scene.displayed.front().value == 6 && scene.hitCount == 2);

    const auto repeated = scene.consume();
    assert(!repeated.gap && repeated.events.empty());
    assert(scene.displayed.size() == 1 && scene.cursor == 3 && scene.hitCount == 2);
}

static void emptyGapClearsUiOnceWithoutRewindingSequence() {
    CoopSceneHarness scene;
    const auto accepted = scene.accept({
        makeNotice(Notice::Updated, 42, 2, 2, true)
    });
    assert(accepted && accepted->revision == 2 && scene.sequence == 2);

    const auto replacement = scene.consume();
    assert(replacement.gap && replacement.events.empty());
    assert(replacement.nextCursor == 2 && scene.cursor == 2);
    assert(scene.displayed.empty() && scene.hitCount == 2);

    const auto repeated = scene.consume();
    assert(!repeated.gap && repeated.events.empty() && scene.cursor == 2);
    assert(scene.displayed.empty());
}

static void emptyGapThenIncrementReplacesBeforeAppending() {
    CoopSceneHarness scene;
    const auto accepted = scene.accept({
        makeNotice(Notice::Updated, 42, 2, 2, true),
        makeNotice(Notice::Updated, 42, 3, 3, false, 5)
    });
    assert(accepted && accepted->revision == 3 && scene.sequence == 3);

    const auto recovery = scene.consume();
    assert(recovery.gap && recovery.events.size() == 1);
    assert(recovery.events.front().sequence == 3 && scene.cursor == 3);
    assert(scene.displayed.size() == 1 && scene.displayed.front().value == 5);
    assert(scene.hitCount == 2); // The recovery event is not replayed as a new hit.

    const auto incrementAccepted = scene.accept({
        makeNotice(Notice::Updated, 42, 4, 4, false, 8)
    });
    assert(incrementAccepted);
    const auto increment = scene.consume();
    assert(!increment.gap && increment.events.size() == 1);
    assert(scene.displayed.size() == 2 && scene.displayed.back().value == 8);
    assert(scene.displayed.front().sequence == 3 && scene.displayed.back().sequence == 4);
    assert(scene.cursor == 4 && scene.hitCount == 3); // Only the new ordinary hit plays.
}

static void duplicateAndOutOfOrderRevisionsAreRejected() {
    const std::vector<CoopNotice> notices{
        makeNotice(Notice::Updated, 42, 2, 2, false, 20),
        makeNotice(Notice::Updated, 42, 2, 2, false, 21), // duplicate
        makeNotice(Notice::Updated, 42, 4, 4, false, 40),
        makeNotice(Notice::Updated, 42, 3, 3, false, 30)  // out of order
    };
    std::vector<int> observed;
    const auto accepted = forEachAcceptedNotice(
        notices, 42, true, 42, 1, [] {},
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            observed.push_back(event.amount);
        });
    assert(accepted && accepted->revision == 4);
    assert(observed.size() == 2 && observed[0] == 20 && observed[1] == 40);
}

static void invalidSnapshotsCannotAdvanceAcceptedRevision() {
    auto valid = makeNotice(Notice::Updated, 42, 2, 2, false, 20);
    auto missing = makeNotice(Notice::Updated, 42, 3, 3, true, 30);
    missing.snapshot.reset();
    auto wrongBattle = makeNotice(Notice::Updated, 42, 4, 4, true, 40);
    auto battleMismatch = std::make_shared<CoopSnapshot>(*wrongBattle.snapshot);
    battleMismatch->battleId = 99;
    wrongBattle.snapshot = std::move(battleMismatch);
    auto wrongRevision = makeNotice(Notice::Updated, 42, 5, 5, true, 50);
    auto revisionMismatch = std::make_shared<CoopSnapshot>(*wrongRevision.snapshot);
    revisionMismatch->revision = 500;
    wrongRevision.snapshot = std::move(revisionMismatch);
    const std::vector<CoopNotice> notices{valid, missing, wrongBattle, wrongRevision};

    std::vector<int> observed;
    int gaps = 0;
    const auto accepted = forEachAcceptedNotice(
        notices, 42, true, 42, 1, [&] { ++gaps; },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            observed.push_back(event.amount);
        });
    // Do not advance to unaccepted revision 3/4/5 just because one notice was valid.
    assert(accepted && accepted->revision == 2);
    assert(observed.size() == 1 && observed.front() == 20 && gaps == 0);

    const auto none = forEachAcceptedNotice(
        std::vector<CoopNotice>{missing, wrongBattle, wrongRevision},
        42, true, 42, 2, [&] { ++gaps; },
        [&](const CoopEvent& event, const CoopSnapshot&, std::uint64_t) {
            observed.push_back(event.amount);
        });
    assert(!none && observed.size() == 1 && gaps == 0);
}

int main() {
    preservesEachNoticeSnapshotAcrossRounds();
    acceptsStartedNoticeWithoutPriorState();
    gapWithEventsReplacesOldLog();
    emptyGapStillClearsOldLog();
    nonEmptyGapReplacesUiOnceWithoutReplayingHits();
    emptyGapClearsUiOnceWithoutRewindingSequence();
    emptyGapThenIncrementReplacesBeforeAppending();
    duplicateAndOutOfOrderRevisionsAreRejected();
    invalidSnapshotsCannotAdvanceAcceptedRevision();
    std::cout << "Co-op notice batch regression tests passed (9 cases).\n";
    return 0;
}
