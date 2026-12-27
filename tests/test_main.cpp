// Entry point for projectSTS pure C++ unit test suite (Issue #7: T-CD-06).
// Zero external dependencies; compiled standalone without Cocos2d-x.

#include "test_runner.h"

#include <cstddef>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Suite registration hooks for C+D pure C++ unit tests (Issues #2/#3/#7/#15/#21)
// ---------------------------------------------------------------------------
// - tests/test_map_generator.cpp: M1-M7 (27-node topology, 4 constraints over
//   1000 seeds, 40% lateral fork ratio, determinism, RunState movement guards,
//   and M2-W3 Chest/Rest formal transitions).
// - tests/test_runstate_reward.cpp: R1-R8 + R6b + R8b + R8c (characters,
//   reward composition/cap/backfill/exhaustion, offer guards, MockGameData
//   contract, cross-battle Stale guard, beginBattle failure retry/idempotency).
// - tests/test_save_rest.cpp: S1-S10 (SaveManager persistence, corruption and
//   regular-file/symlink guards, atomic save & retry, Rest heal/remove, Chest
//   relics, Issue #13 cross-run abandonBattle regression, BattleEvent stream).
// - tests/test_net_coop.cpp: N1-N7 (LAN co-op loopback host/join/ready/start,
//   ceil(HP*1.8), turn authority & multi-enemy 2+i IDs, independent shields,
//   death/revive/wipe, injected clock 4999/5000ms timeout, save isolation,
//   NetProtocol framing/fragmentation/sticky/corrupt guards).
// - tests/test_stage_a_bridge.cpp: A1-A7 (Stage A A->C+D bridge & real battle
//   regression: corrosion/block_loss, absorbed damage, revive/Unknown intent,
//   EventList.gap compat & single-poll ordering, abandonBattle/save isolation,
//   protocol limits, DefaultContentSource & makeBattleGameData).
void registerMapGeneratorTests();
void registerRunStateRewardTests();
void registerSaveRestTests();
void registerNetCoopTests();
void registerStageABridgeTests();

namespace {

enum class SampleStatus : int { Ok = 0, Stale = 1, Rejected = 2 };

void selfTestBooleanMacros() {
    CHECK(1 + 1 == 2);
    CHECK_TRUE(true);
    CHECK_TRUE(42 > 0);
    CHECK_FALSE(false);
    CHECK_FALSE(3 == 4);
    CHECK_MSG(2 * 3 == 6, "basic arithmetic check");
}

void selfTestEqualityAndInequality() {
    const int a = 27;
    const std::size_t vecSize = 27;
    CHECK_EQ(a, 27);
    CHECK_EQ(vecSize, 27); // Signed/unsigned safe comparison under /W4
    CHECK_NE(a, 26);
    CHECK_NE(vecSize, 0);

    const std::string role = "hayek";
    CHECK_EQ(role, "hayek");
    CHECK_NE(role, "lyenli");
    CHECK_EQ("strike", "strike");
    CHECK_NE("strike", "defend");

    const SampleStatus status = SampleStatus::Stale;
    CHECK_EQ(status, SampleStatus::Stale);
    CHECK_NE(status, SampleStatus::Ok);
}

void selfTestRangeMacro() {
    CHECK_IN_RANGE(0.40, 0.37, 0.43);
    CHECK_IN_RANGE(0.37, 0.37, 0.43); // Lower boundary inclusive
    CHECK_IN_RANGE(0.43, 0.37, 0.43); // Upper boundary inclusive
    CHECK_IN_RANGE(5, 1, 5);
    CHECK_IN_RANGE(std::size_t{2}, 2, 4);
}

void deliberatelyFailingCase() {
    const int actualHp = 41;
    const int expectedHp = 42;
    CHECK_EQ(actualHp, expectedHp);
    CHECK_NE(actualHp, 41);
    CHECK_TRUE(actualHp == expectedHp);
    CHECK_FALSE(actualHp == 41);
    CHECK_IN_RANGE(0.35, 0.37, 0.43);
}

void selfTestFailureDiagnosticsAndExitCode() {
    sts_test::TestCase tc;
    tc.id = "DIAG-FAIL";
    tc.name = "synthetic failing test";
    tc.suite = "DIAG";
    tc.fn = &deliberatelyFailingCase;

    const sts_test::TestResult res = sts_test::executeIsolated(tc);
    CHECK_FALSE(res.passed);
    CHECK_EQ(res.failures.size(), 5);

    if (res.failures.size() == 5) {
        // Verify CHECK_EQ failure details (line number, expected, actual)
        CHECK_TRUE(res.failures[0].line > 0);
        CHECK_EQ(res.failures[0].expected, "42");
        CHECK_EQ(res.failures[0].actual, "41");

        // Verify CHECK_NE failure details
        CHECK_EQ(res.failures[1].expected, "!= 41");
        CHECK_EQ(res.failures[1].actual, "41");

        // Verify CHECK_TRUE / CHECK_FALSE failure details
        CHECK_EQ(res.failures[2].expected, "true");
        CHECK_EQ(res.failures[2].actual, "false");
        CHECK_EQ(res.failures[3].expected, "false");
        CHECK_EQ(res.failures[3].actual, "true");

        // Verify CHECK_IN_RANGE failure details
        CHECK_EQ(res.failures[4].expected, "[0.37, 0.43]");
        CHECK_EQ(res.failures[4].actual, "0.35");
    }

    // Verify runTests prints [FAIL] and returns exit code 1
    std::ostringstream captured;
    const int exitCode = sts_test::runTests({tc}, {}, captured);
    CHECK_EQ(exitCode, 1);
    const std::string output = captured.str();
    CHECK_TRUE(output.find("[FAIL] DIAG-FAIL") != std::string::npos);
    CHECK_TRUE(output.find("expected: 42") != std::string::npos);
    CHECK_TRUE(output.find("actual  : 41") != std::string::npos);
    CHECK_TRUE(output.find("Summary: 0 passed, 1 failed, 1 ran") != std::string::npos);
}

void throwingCase() {
    throw std::runtime_error("simulated boom");
}

void selfTestExceptionCapture() {
    sts_test::TestCase tc;
    tc.id = "DIAG-THROW";
    tc.name = "synthetic throwing test";
    tc.suite = "DIAG";
    tc.fn = &throwingCase;

    const sts_test::TestResult res = sts_test::executeIsolated(tc);
    CHECK_FALSE(res.passed);
    CHECK_EQ(res.failures.size(), 1);
    if (!res.failures.empty()) {
        CHECK_EQ(res.failures[0].actual, "simulated boom");
    }
}

void dummyPassCase() {
    CHECK_TRUE(true);
}

void selfTestIdAndSuiteFiltering() {
    const std::vector<sts_test::TestCase> cases = {
        {"M1", "map node count", "M", &dummyPassCase},
        {"R6", "pool exhaustion", "R", &dummyPassCase},
        {"R6b", "single generic and single exclusive", "R", &dummyPassCase},
        {"R8b", "stale battle id", "R", &dummyPassCase}};

    // Exact ID filter distinguishes R6 from R6b
    {
        std::ostringstream os;
        const int code = sts_test::runTests(cases, {"R6"}, os);
        CHECK_EQ(code, 0);
        const std::string text = os.str();
        CHECK_TRUE(text.find("[PASS] R6 -") != std::string::npos);
        CHECK_TRUE(text.find("R6b") == std::string::npos);
        CHECK_TRUE(text.find("1 passed, 0 failed, 1 ran") != std::string::npos);
    }

    // Prefix wildcard filter R6* matches both R6 and R6b
    {
        std::ostringstream os;
        const int code = sts_test::runTests(cases, {"R6*"}, os);
        CHECK_EQ(code, 0);
        const std::string text = os.str();
        CHECK_TRUE(text.find("[PASS] R6 -") != std::string::npos);
        CHECK_TRUE(text.find("[PASS] R6b -") != std::string::npos);
        CHECK_TRUE(text.find("2 passed, 0 failed, 2 ran") != std::string::npos);
    }

    // Suite filter matches all tests in suite R
    {
        std::ostringstream os;
        const int code = sts_test::runTests(cases, {"R"}, os);
        CHECK_EQ(code, 0);
        CHECK_TRUE(os.str().find("3 passed, 0 failed, 3 ran") != std::string::npos);
    }

    // Unmatched filter fails with exit code 1 (prevents silent false green)
    {
        std::ostringstream os;
        const int code = sts_test::runTests(cases, {"NON_EXISTENT_ID"}, os);
        CHECK_EQ(code, 1);
        CHECK_TRUE(os.str().find("No test cases matched") != std::string::npos);
    }
}

void registerSelfTests() {
    sts_test::registerTest("SELF-01", "CHECK / CHECK_TRUE / CHECK_FALSE basic assertions",
                           &selfTestBooleanMacros, "SELF");
    sts_test::registerTest("SELF-02", "CHECK_EQ / CHECK_NE integers, strings, enums",
                           &selfTestEqualityAndInequality, "SELF");
    sts_test::registerTest("SELF-03", "CHECK_IN_RANGE inclusive bounds", &selfTestRangeMacro, "SELF");
    sts_test::registerTest("SELF-04", "failure diagnostics (line, expected, actual) and exit code 1",
                           &selfTestFailureDiagnosticsAndExitCode, "SELF");
    sts_test::registerTest("SELF-05", "unhandled std::exception converted into test failure",
                           &selfTestExceptionCapture, "SELF");
    sts_test::registerTest("SELF-06", "ID exact match, wildcard prefix, suite filter, empty match guard",
                           &selfTestIdAndSuiteFiltering, "SELF");
}

void registerAllSuites() {
    registerSelfTests();
    registerMapGeneratorTests();
    registerRunStateRewardTests();
    registerSaveRestTests();
    registerNetCoopTests();
    registerStageABridgeTests();
}

} // namespace

int main(int argc, char** argv) {
    registerAllSuites();
    return sts_test::runFromCommandLine(argc, argv, std::cout);
}
