#pragma once

// Zero-dependency C++17 single-header unit test runner for projectSTS (Issue #7).
// Pure C++ standard library only; never depends on Cocos2d-x.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace sts_test {

struct Failure {
    std::string file;
    int line = 0;
    std::string expression;
    std::string expected;
    std::string actual;
    std::string detail;
};

using TestFunc = void (*)();

struct TestCase {
    std::string id;
    std::string name;
    std::string suite;
    TestFunc fn = nullptr;
};

struct TestResult {
    std::string id;
    std::string name;
    std::string suite;
    bool passed = true;
    std::vector<Failure> failures;
};

struct TestContext {
    std::vector<Failure> failures;
};

namespace detail {

inline TestContext*& currentContextPtr() {
    static TestContext* ctx = nullptr;
    return ctx;
}

class ScopedContext {
public:
    explicit ScopedContext(TestContext* next) : prev_(currentContextPtr()) { currentContextPtr() = next; }
    ~ScopedContext() { currentContextPtr() = prev_; }
    ScopedContext(const ScopedContext&) = delete;
    ScopedContext& operator=(const ScopedContext&) = delete;

private:
    TestContext* prev_ = nullptr;
};

template <typename T, typename = void> struct HasOstreamInsert : std::false_type {};

template <typename T>
struct HasOstreamInsert<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type {};

template <typename T> std::string formatValue(const T& value) {
    using Decayed = std::decay_t<T>;
    if constexpr (std::is_same_v<Decayed, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<Decayed, std::nullptr_t>) {
        return "nullptr";
    } else if constexpr (std::is_same_v<Decayed, std::string>) {
        return "\"" + value + "\"";
    } else if constexpr (std::is_same_v<Decayed, std::string_view>) {
        return "\"" + std::string(value) + "\"";
    } else if constexpr (std::is_same_v<Decayed, const char*> || std::is_same_v<Decayed, char*>) {
        if constexpr (!std::is_array_v<T>) {
            if (value == nullptr) {
                return "nullptr";
            }
        }
        return "\"" + std::string(value) + "\"";
    } else if constexpr (HasOstreamInsert<Decayed>::value) {
        std::ostringstream oss;
        if constexpr (std::is_floating_point_v<Decayed>) {
            oss << std::setprecision(12);
        }
        oss << value;
        return oss.str();
    } else if constexpr (std::is_enum_v<Decayed>) {
        using Underlying = std::underlying_type_t<Decayed>;
        std::ostringstream oss;
        oss << "enum(" << static_cast<Underlying>(value) << ")";
        return oss.str();
    } else {
        return "<unprintable>";
    }
}

template <typename A, typename B> bool valuesEqual(const A& a, const B& b) {
    using DA = std::decay_t<A>;
    using DB = std::decay_t<B>;

    if constexpr ((std::is_same_v<DA, const char*> || std::is_same_v<DA, char*>) &&
                  (std::is_same_v<DB, const char*> || std::is_same_v<DB, char*>)) {
        const char* pa = a;
        const char* pb = b;
        if constexpr (!std::is_array_v<A>) {
            if (pa == nullptr) {
                if constexpr (!std::is_array_v<B>) {
                    return pb == nullptr;
                } else {
                    return false;
                }
            }
        }
        if constexpr (!std::is_array_v<B>) {
            if (pb == nullptr) {
                return false;
            }
        }
        return std::strcmp(pa, pb) == 0;
    } else if constexpr (std::is_integral_v<DA> && std::is_integral_v<DB> && !std::is_same_v<DA, bool> &&
                         !std::is_same_v<DB, bool> && (std::is_signed_v<DA> != std::is_signed_v<DB>)) {
        if constexpr (std::is_signed_v<DA>) {
            if (a < 0) {
                return false;
            }
            return static_cast<std::make_unsigned_t<DA>>(a) == b;
        } else {
            if (b < 0) {
                return false;
            }
            return a == static_cast<std::make_unsigned_t<DB>>(b);
        }
    } else {
        return a == b;
    }
}

template <typename A, typename B> bool valueLessOrEqual(const A& a, const B& b) {
    using DA = std::decay_t<A>;
    using DB = std::decay_t<B>;

    if constexpr (std::is_integral_v<DA> && std::is_integral_v<DB> && !std::is_same_v<DA, bool> &&
                  !std::is_same_v<DB, bool> && (std::is_signed_v<DA> != std::is_signed_v<DB>)) {
        if constexpr (std::is_signed_v<DA>) {
            if (a < 0) {
                return true;
            }
            return static_cast<std::make_unsigned_t<DA>>(a) <= b;
        } else {
            if (b < 0) {
                return false;
            }
            return a <= static_cast<std::make_unsigned_t<DB>>(b);
        }
    } else {
        return a <= b;
    }
}

inline void recordFailure(Failure f) {
    TestContext* ctx = currentContextPtr();
    if (ctx != nullptr) {
        ctx->failures.push_back(std::move(f));
    } else {
        std::cerr << "  " << f.file << ":" << f.line << ": " << f.expression << " failed\n"
                  << "    expected: " << f.expected << "\n"
                  << "    actual  : " << f.actual << "\n";
    }
}

inline bool checkBool(const char* file, int line, const char* macroName, const char* exprStr, bool actual,
                      bool expected, const std::string& detailMsg = "") {
    if (actual == expected) {
        return true;
    }
    Failure f;
    f.file = file;
    f.line = line;
    f.expression = std::string(macroName) + "(" + exprStr + ")";
    f.expected = expected ? "true" : "false";
    f.actual = actual ? "true" : "false";
    f.detail = detailMsg;
    recordFailure(std::move(f));
    return false;
}

template <typename ActualT, typename ExpectedT>
bool checkEq(const char* file, int line, const char* actualExpr, const char* expectedExpr,
             const ActualT& actual, const ExpectedT& expected) {
    if (valuesEqual(actual, expected)) {
        return true;
    }
    Failure f;
    f.file = file;
    f.line = line;
    f.expression = std::string("CHECK_EQ(") + actualExpr + ", " + expectedExpr + ")";
    f.expected = formatValue(expected);
    f.actual = formatValue(actual);
    recordFailure(std::move(f));
    return false;
}

template <typename ActualT, typename UnexpectedT>
bool checkNe(const char* file, int line, const char* actualExpr, const char* unexpectedExpr,
             const ActualT& actual, const UnexpectedT& unexpected) {
    if (!valuesEqual(actual, unexpected)) {
        return true;
    }
    Failure f;
    f.file = file;
    f.line = line;
    f.expression = std::string("CHECK_NE(") + actualExpr + ", " + unexpectedExpr + ")";
    f.expected = "!= " + formatValue(unexpected);
    f.actual = formatValue(actual);
    recordFailure(std::move(f));
    return false;
}

template <typename ValT, typename LowT, typename HighT>
bool checkInRange(const char* file, int line, const char* valExpr, const char* lowExpr, const char* highExpr,
                  const ValT& val, const LowT& low, const HighT& high) {
    if (valueLessOrEqual(low, val) && valueLessOrEqual(val, high)) {
        return true;
    }
    Failure f;
    f.file = file;
    f.line = line;
    f.expression = std::string("CHECK_IN_RANGE(") + valExpr + ", " + lowExpr + ", " + highExpr + ")";
    f.expected = "[" + formatValue(low) + ", " + formatValue(high) + "]";
    f.actual = formatValue(val);
    recordFailure(std::move(f));
    return false;
}

inline std::string toLowerCopy(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char ch : input) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

inline bool matchesSinglePattern(const TestCase& tc, std::string_view rawPattern) {
    if (rawPattern.empty()) {
        return true;
    }
    const std::string pattern = toLowerCopy(rawPattern);
    const std::string idLower = toLowerCopy(tc.id);
    const std::string suiteLower = toLowerCopy(tc.suite);

    if (pattern.back() == '*') {
        const std::string prefix = pattern.substr(0, pattern.size() - 1);
        return idLower.rfind(prefix, 0) == 0 || suiteLower.rfind(prefix, 0) == 0;
    }
    return idLower == pattern || (!suiteLower.empty() && suiteLower == pattern);
}

inline void splitCommaPatterns(const std::string& arg, std::vector<std::string>& out) {
    std::size_t start = 0;
    while (start <= arg.size()) {
        const std::size_t comma = arg.find(',', start);
        const std::string token =
            (comma == std::string::npos) ? arg.substr(start) : arg.substr(start, comma - start);
        if (!token.empty()) {
            out.push_back(token);
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
}

} // namespace detail

class Registry {
public:
    static Registry& instance() {
        static Registry reg;
        return reg;
    }

    void add(std::string id, std::string name, TestFunc fn, std::string suite = "") {
        for (const auto& existing : tests_) {
            if (existing.id == id && existing.fn == fn) {
                return;
            }
        }
        TestCase tc;
        tc.id = std::move(id);
        tc.name = std::move(name);
        tc.suite = std::move(suite);
        tc.fn = fn;
        tests_.push_back(std::move(tc));
    }

    const std::vector<TestCase>& tests() const { return tests_; }

private:
    std::vector<TestCase> tests_;
};

inline void registerTest(std::string id, std::string name, TestFunc fn, std::string suite = "") {
    Registry::instance().add(std::move(id), std::move(name), fn, std::move(suite));
}

struct AutoRegistrar {
    AutoRegistrar(const char* id, const char* name, TestFunc fn, const char* suite = "") {
        Registry::instance().add(id, name, fn, suite);
    }
};

inline bool matchesFilters(const TestCase& tc, const std::vector<std::string>& filters) {
    if (filters.empty()) {
        return true;
    }
    for (const auto& pattern : filters) {
        if (detail::matchesSinglePattern(tc, pattern)) {
            return true;
        }
    }
    return false;
}

inline TestResult executeIsolated(const TestCase& tc) {
    TestResult result;
    result.id = tc.id;
    result.name = tc.name;
    result.suite = tc.suite;

    TestContext ctx;
    {
        detail::ScopedContext scope(&ctx);
        try {
            if (tc.fn != nullptr) {
                tc.fn();
            } else {
                Failure f;
                f.file = __FILE__;
                f.line = __LINE__;
                f.expression = "TestCase::fn";
                f.expected = "non-null function pointer";
                f.actual = "nullptr";
                ctx.failures.push_back(std::move(f));
            }
        } catch (const std::exception& ex) {
            Failure f;
            f.file = "<exception>";
            f.line = 0;
            f.expression = "unhandled std::exception";
            f.expected = "no exception";
            f.actual = ex.what();
            ctx.failures.push_back(std::move(f));
        } catch (...) {
            Failure f;
            f.file = "<exception>";
            f.line = 0;
            f.expression = "unhandled unknown exception";
            f.expected = "no exception";
            f.actual = "unknown C++ exception";
            ctx.failures.push_back(std::move(f));
        }
    }

    result.failures = std::move(ctx.failures);
    result.passed = result.failures.empty();
    return result;
}

inline void printUsage(std::ostream& os, const char* programName) {
    os << "Usage: " << (programName != nullptr ? programName : "cd_tests") << " [options] [id_or_suite ...]\n"
       << "Options:\n"
       << "  --filter <pattern>   Filter by exact ID, suite name, or prefix with '*' (repeatable, comma-separated)\n"
       << "  --list               List all registered test cases and exit 0\n"
       << "  --help, -h           Show this help message\n";
}

inline int runTests(const std::vector<TestCase>& cases, const std::vector<std::string>& filters,
                    std::ostream& os = std::cout) {
    int passedCount = 0;
    int failedCount = 0;
    int matchedCount = 0;

    for (const auto& tc : cases) {
        if (!matchesFilters(tc, filters)) {
            continue;
        }
        ++matchedCount;
        const TestResult res = executeIsolated(tc);
        if (res.passed) {
            ++passedCount;
            os << "[PASS] " << res.id << " - " << res.name << "\n";
        } else {
            ++failedCount;
            os << "[FAIL] " << res.id << " - " << res.name << "\n";
            for (const auto& f : res.failures) {
                os << "  " << f.file << ":" << f.line << ": " << f.expression << " failed\n";
                os << "    expected: " << f.expected << "\n";
                os << "    actual  : " << f.actual << "\n";
                if (!f.detail.empty()) {
                    os << "    detail  : " << f.detail << "\n";
                }
            }
        }
    }

    os << "Summary: " << passedCount << " passed, " << failedCount << " failed, " << matchedCount << " ran";
    if (!filters.empty()) {
        os << " (out of " << cases.size() << " registered)";
    }
    os << "\n";

    if (matchedCount == 0) {
        os << "[FAIL] No test cases matched.\n";
        return 1;
    }
    return failedCount == 0 ? 0 : 1;
}

inline int runFromCommandLine(int argc, char** argv, std::ostream& os = std::cout) {
    std::vector<std::string> filters;
    bool listOnly = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(os, argc > 0 ? argv[0] : "cd_tests");
            return 0;
        }
        if (arg == "--list") {
            listOnly = true;
            continue;
        }
        if (arg == "--filter") {
            if (i + 1 >= argc) {
                os << "[FAIL] Missing value after --filter\n";
                return 1;
            }
            detail::splitCommaPatterns(argv[++i], filters);
            continue;
        }
        const std::string prefix = "--filter=";
        if (arg.rfind(prefix, 0) == 0) {
            detail::splitCommaPatterns(arg.substr(prefix.size()), filters);
            continue;
        }
        detail::splitCommaPatterns(arg, filters);
    }

    const auto& allTests = Registry::instance().tests();
    if (listOnly) {
        for (const auto& tc : allTests) {
            if (!matchesFilters(tc, filters)) {
                continue;
            }
            os << tc.id;
            if (!tc.suite.empty()) {
                os << " [" << tc.suite << "]";
            }
            os << " - " << tc.name << "\n";
        }
        return 0;
    }

    return runTests(allTests, filters, os);
}

} // namespace sts_test

// Assertion macros
#define CHECK(expr)                                                                                          \
    ::sts_test::detail::checkBool(__FILE__, __LINE__, "CHECK", #expr, static_cast<bool>(expr), true)

#define CHECK_MSG(expr, msg)                                                                                 \
    ::sts_test::detail::checkBool(__FILE__, __LINE__, "CHECK", #expr, static_cast<bool>(expr), true, (msg))

#define CHECK_TRUE(expr)                                                                                     \
    ::sts_test::detail::checkBool(__FILE__, __LINE__, "CHECK_TRUE", #expr, static_cast<bool>(expr), true)

#define CHECK_FALSE(expr)                                                                                    \
    ::sts_test::detail::checkBool(__FILE__, __LINE__, "CHECK_FALSE", #expr, static_cast<bool>(expr), false)

#define CHECK_EQ(actual, expected)                                                                           \
    ::sts_test::detail::checkEq(__FILE__, __LINE__, #actual, #expected, (actual), (expected))

#define CHECK_NE(actual, unexpected)                                                                         \
    ::sts_test::detail::checkNe(__FILE__, __LINE__, #actual, #unexpected, (actual), (unexpected))

#define CHECK_IN_RANGE(val, low, high)                                                                       \
    ::sts_test::detail::checkInRange(__FILE__, __LINE__, #val, #low, #high, (val), (low), (high))

// Static auto-registration helper macro for standalone test translation units.
#define STS_CONCAT_IMPL(a, b) a##b
#define STS_CONCAT(a, b) STS_CONCAT_IMPL(a, b)

#define REGISTER_TEST_IN_SUITE(id_str, suite_str, name_str, fn_ident)                                        \
    static ::sts_test::AutoRegistrar STS_CONCAT(sts_auto_reg_, __LINE__)((id_str), (name_str), &(fn_ident),  \
                                                                         (suite_str))

#define REGISTER_TEST(id_str, name_str, fn_ident) REGISTER_TEST_IN_SUITE((id_str), "", (name_str), fn_ident)
