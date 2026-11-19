// Runs the tests: tests.cjs <part>/<parts> [words]
//
// Several of these run at the same time, each with its own part. With words, only tests with one of them in the name run.

#include "check.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <string_view>

static int failures = 0;

void fail(const char* file, int line, const std::string& what) {
    failures++;
    std::printf("  %s:%d: %s\n", file, line, what.c_str());
}

static void run_test(const Test& test) {
    int before = failures;
    try { test.run(); } catch (const std::exception& e) { fail(test.name, 0, std::string("stopped with ") + e.what()); }
    std::printf("%s %s\n", failures == before ? "ok    " : "FAILED", test.name);
}

int main(int count, char** given) {
    int part = 0, parts = 1;
    if (count > 1) std::sscanf(given[1], "%d/%d", &part, &parts);
    const std::vector<std::string_view> words(given + std::min(count, 2), given + count);
    int number = 0;
    for (const Test& test : all_tests()) {
        bool is_wanted = words.empty();
        for (std::string_view word : words) is_wanted |= std::string_view(test.name).contains(word);
        if (is_wanted && number++ % parts == part) run_test(test);
    }
    return failures == 0 ? 0 : 1;
}
