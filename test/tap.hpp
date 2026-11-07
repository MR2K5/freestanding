#pragma once

#include <print>
#include <vector>

#include "tests.hpp"

void test_chain_foreach(auto&& f) {
    auto head = test::test_chain;
    while (head) {
        f(*head);
        head = head->next_test;
    }
}

inline void test_main() {
    std::println("TAP version 14");

    size_t len = 0;
    test_chain_foreach([&len](auto&) { len += 1; });
    std::println("1..{}", len);

    test::test_base* head = test::test_chain;
    while (head) {
        _TRY {
            head->run();
        }
        _CATCHALL {}

        std::print("{} {} - {}", head->failed ? "not ok" : "ok", head->id, head->get_name());
        if (head->skipped) std::print(" # SKIP {}", head->skip_reason.value_or(""));
        std::println();

        if (head->failed) {
            // YAML block
            std::println("  ---");
            if (head->reason) std::println("  message: \"{:}\"", *head->reason);
            std::println("  at:");
            if (head->fail_file) std::println("    file: {}", *head->fail_file);
            if (head->fail_line) std::println("    line: {}", *head->fail_line);

            if (head->wanted) std::println("  wanted: {}", *head->wanted);
            if (head->found) std::println("  found: {}", *head->found);
            if (head->source) std::println("  source: \"{}\"", *head->source);
            std::println("  ...");
        }

        head = head->next_test;
    }
}

#define TEST_MAIN() extern "C" int main() { test_main(); return 0; }
