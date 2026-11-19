// A very small test framework: TEST(name) { CHECK(something); }
#pragma once

#include <cmath>
#include <functional>
#include <string>
#include <vector>

struct Test { const char* name; std::function<void()> run; };

inline std::vector<Test>& all_tests() { static std::vector<Test> tests; return tests; }

struct AddTest { AddTest(const char* name, std::function<void()> run) { all_tests().push_back({ name, std::move(run) }); } };

// Writes down a check that failed. The rest of the test still runs.
void fail(const char* file, int line, const std::string& what);

#define TEST(name) static void name(); static const AddTest add_##name(#name, name); static void name()
#define CHECK(is_right) do { if (!(is_right)) fail(__FILE__, __LINE__, #is_right); } while (false)
#define CHECK_NEAR(actual, expected) check_near(__FILE__, __LINE__, #actual, actual, expected, 0.001)

// `share` is how far off it may be, as a part of what was expected
inline void check_near(const char* file, int line, const std::string& what, double actual, double expected, double share) {
    if (!(std::abs(actual - expected) <= std::abs(expected) * share))
        fail(file, line, what + " is " + std::to_string(actual) + " instead of " + std::to_string(expected));
}
