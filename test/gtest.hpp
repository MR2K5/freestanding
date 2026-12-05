#pragma once

#include "tests.hpp"
#include <exception>
#include <print>
#include <string_view>

namespace test {

// Standard zero-allocation recursive glob matcher
constexpr bool glob_match(std::string_view pat, std::string_view str) noexcept {
    while (!pat.empty()) {
        if (pat.front() == '*') {
            pat.remove_prefix(1);
            if (pat.empty()) return true;

            while (!str.empty()) {
                if (glob_match(pat, str)) return true;
                str.remove_prefix(1);
            }
            return false;
        }

        if (str.empty()) return false;

        if (pat.front() != '?' && pat.front() != str.front()) { return false; }

        pat.remove_prefix(1);
        str.remove_prefix(1);
    }

    return str.empty();
}

// Matches a single pattern against "Suite.Test" (and allows bare "Suite" to match "Suite.*")
inline bool
match_single_pattern(std::string_view pat, std::string_view suite, std::string_view name) {
    if (pat.empty()) return false;
    if (pat == "*") return true;

    // Stack buffer for full test name (zero allocation)
    char full_name_buf[256];
    size_t total_len = suite.size() + 1 + name.size();
    if (total_len < sizeof(full_name_buf)) {
        for (size_t i = 0; i < suite.size(); ++i) full_name_buf[i] = suite[i];
        full_name_buf[suite.size()] = '.';
        for (size_t i = 0; i < name.size(); ++i) full_name_buf[suite.size() + 1 + i] = name[i];

        std::string_view full_name(full_name_buf, total_len);
        if (glob_match(pat, full_name)) return true;
    }

    // Also allow matching suite directly (e.g. "Optional" matching suite "Optional")
    return glob_match(pat, suite);
}

// Full GTest filter matcher: "positive_patterns[-negative_patterns]"
inline bool filter_match(std::string_view filter, std::string_view suite, std::string_view name) {
    // Strip surrounding quotes if passed through shell/IDE
    if (filter.size() >= 2
        && ((filter.front() == '"' && filter.back() == '"')
            || (filter.front() == '\'' && filter.back() == '\''))) {
        filter.remove_prefix(1);
        filter.remove_suffix(1);
    }

    if (filter.empty() || filter == "*") return true;

    // In GTest, '-' starts negative patterns only at index 0 or when preceded by ':'
    size_t dash_pos = std::string_view::npos;
    if (filter.front() == '-') {
        dash_pos = 0;
    } else {
        auto found = filter.find(":-");
        if (found != std::string_view::npos) {
            dash_pos = found + 1;  // point to the '-'
        } else {
            // Check for standalone '-' separator (e.g. "PosA:PosB-NegA")
            for (size_t i = 0; i < filter.size(); ++i) {
                if (filter[i] == '-' && i > 0 && filter[i - 1] != ':') {
                    // Only treat as split if preceded by a valid pattern char
                    dash_pos = i;
                    break;
                }
            }
        }
    }

    std::string_view positive =
        (dash_pos != std::string_view::npos) ? filter.__substr(0, dash_pos) : filter;
    std::string_view negative =
        (dash_pos != std::string_view::npos) ? filter.__substr(dash_pos + 1) : "";

    // Remove any trailing colon from positive part (e.g. "PosA:-NegB" leaves "PosA:")
    while (positive.ends_with(':')) { positive.remove_suffix(1); }

    // 1. Check negative filter (if matched, exclude immediately)
    while (!negative.empty()) {
        auto colon           = negative.find(':');
        std::string_view pat = negative.__substr(0, colon);
        if (!pat.empty() && match_single_pattern(pat, suite, name)) { return false; }
        if (colon == std::string_view::npos) break;
        negative.remove_prefix(colon + 1);
    }

    // If no positive patterns specified (e.g. "-Excluded.*"), everything else matches
    if (positive.empty()) return true;

    // 2. Check positive filter
    while (!positive.empty()) {
        auto colon           = positive.find(':');
        std::string_view pat = positive.__substr(0, colon);
        if (!pat.empty() && match_single_pattern(pat, suite, name)) { return true; }
        if (colon == std::string_view::npos) break;
        positive.remove_prefix(colon + 1);
    }

    return false;
}

inline bool is_first_occurrence_of_suite(test_base* current) {
    std::string_view current_suite = current->suite;
    for (test_base* prev = test_chain; prev != current; prev = prev->next_test) {
        if (current_suite == prev->suite) return false;
    }
    return true;
}

inline int run_all_tests(int argc, char const* const* argv) {
    std::string_view filter = "*";

    // 1. Process CLI flags
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];

        if (arg == "--help" || arg == "-h") {
            std::println(
                "Usage: {} [--gtest_list_tests] [--gtest_filter=PATTERN] [-k PATTERN]\n"
                "  --gtest_list_tests     List all tests\n"
                "  --gtest_filter=PAT     Run only tests matching PAT (GTest format)\n"
                "  -k, --filter PAT       Run only tests matching PAT",
                argv[0]
            );
            std::println(
                "This program contains tests written using Google Test.\n"
                "  --gtest_list_tests\n"
                "      List the names of all tests instead of running them.\n"
            );
            return 0;
        }

        if (arg == "--gtest_list_tests" || arg == "-l") {
            for (test_base* suite_node = test_chain; suite_node != nullptr;
                 suite_node            = suite_node->next_test) {
                if (!is_first_occurrence_of_suite(suite_node)) continue;

                std::println("{}.", suite_node->suite);
                for (test_base* t = test_chain; t != nullptr; t = t->next_test) {
                    if (t->suite == suite_node->suite) { std::println("  {}", t->test_name); }
                }
            }
            return 0;
        }

        // Support both --gtest_filter=PATTERN and --gtest_filter PATTERN
        if (arg.starts_with("--gtest_filter=")) {
            filter = arg.__substr(15);
            continue;
        }
        if (arg == "--gtest_filter" && i + 1 < argc) {
            filter = argv[++i];
            continue;
        }

        // Support standard -k and --filter
        if (arg.starts_with("--filter=")) {
            filter = arg.__substr(9);
            continue;
        }
        if ((arg == "-k" || arg == "--filter") && i + 1 < argc) {
            filter = argv[++i];
            continue;
        }

        if (arg.starts_with("--gtest_")) continue;
    }

    // 2. Execute tests
    size_t total_ran    = 0;
    size_t failed_count = 0;

    for (test_base* suite_node = test_chain; suite_node != nullptr;
         suite_node            = suite_node->next_test) {
        if (!is_first_occurrence_of_suite(suite_node)) continue;

        std::string_view suite_name = suite_node->suite;

        for (test_base* t = test_chain; t != nullptr; t = t->next_test) {
            if (t->suite != suite_name) continue;
            if (!filter_match(filter, t->suite, t->test_name)) continue;

            ++total_ran;
            std::println("[ RUN      ] {}.{}", t->suite, t->test_name);

            current_test = t;

            _TRY {
                t->run();
            }
#if _STD_HAS_EH
            catch (std::exception const& ex) {
                t->failed = true;
                t->reason = ex.what();
            }
            catch (std::__foreign_exception const&) {
                t->failed = true;
                t->reason = "Foreign exception";
            }
#endif
            _CATCHALL {
                t->failed = true;
                t->reason = "Unknown exception";
            }

            if (t->skipped) {
                std::println("[  SKIPPED ] {}.{} (0 ms)", t->suite, t->test_name);
            } else if (t->failed) {
                ++failed_count;
                std::println(
                    "{}:{}: Failure", t->fail_file.value_or("unknown"), t->fail_line.value_or(0)
                );

                if (t->source) std::println("Value of: {}", *t->source);
                if (t->wanted && t->found) {
                    std::println("Expected: {}\n  Actual: {}", *t->wanted, *t->found);
                }
                if (t->reason) std::println("  Reason: {}", *t->reason);

                std::println("[  FAILED  ] {}.{} (0 ms)", t->suite, t->test_name);
            } else {
                std::println("[       OK ] {}.{} (0 ms)", t->suite, t->test_name);
            }
        }
    }

    // 3. Summary block
    std::println("[==========] {} tests ran. (0 ms total)", total_ran);
    std::println("[  PASSED  ] {} tests.", total_ran - failed_count);

    if (failed_count > 0) {
        std::println(
            "[  FAILED  ] {} test{}, listed below:", failed_count, failed_count > 1 ? "s" : ""
        );
        for (test_base* t = test_chain; t != nullptr; t = t->next_test) {
            if (t->failed && filter_match(filter, t->suite, t->test_name)) {
                std::println("[  FAILED  ] {}.{}", t->suite, t->test_name);
            }
        }
        std::println("\n {} FAILED TEST{}", failed_count, failed_count > 1 ? "S" : "");
        return 1;
    }

    return 0;
}

#define TEST_MAIN()                                                                                \
    extern "C" int main(int argc, char const* const* argv) {                                       \
        return ::test::run_all_tests(argc, argv);                                                  \
    }

}  // namespace test
