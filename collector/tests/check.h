#pragma once

#include <iostream>

// A tiny test helper, so the project needs no test library.
inline int failed_checks = 0;

template <typename Actual, typename Expected>
void check_equal(const Actual& actual, const Expected& expected, const char* expression,
                 const char* file, int line) {
    if (actual == expected) {
        return;
    }
    ++failed_checks;
    std::cerr << file << ":" << line << ": " << expression << " is " << actual << ", expected "
              << expected << "\n";
}

#define CHECK_EQUAL(actual, expected) \
    check_equal((actual), (expected), #actual, __FILE__, __LINE__)

// Runs one test function and prints whether all of its checks passed.
inline void run_test(const char* name, void (*test)()) {
    const int before = failed_checks;
    test();
    std::cout << (failed_checks == before ? "PASS " : "FAIL ") << name << "\n";
}

#define RUN_TEST(test) run_test(#test, test)
