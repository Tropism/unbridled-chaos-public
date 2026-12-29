// For the few tests that take a graphics card to finish in reasonable time.
#pragma once
#include "doctest.h"

#include <cstdlib>
#include <cstring>

// True when the tests were asked to be quick on Windows' software graphics (UC_TESTS=quick and
// UC_ADAPTER=software in the environment, both), which is how they are run where there is no
// graphics card and Windows works the pictures out on the processor: the machines that build the
// program on GitHub. A test that takes more than about ten seconds that way (minutes, some of them)
// asks this first, says so and passes itself over. With a graphics card in use every test runs,
// whatever UC_TESTS says. (build.ps1 says which it is before the tests start.)
inline bool leftToAGraphicsCard() {
    auto is = [](const char* name, const char* wanted) {
        char value[16] = {};
        size_t length = 0;
        return getenv_s(&length, value, sizeof(value), name) == 0 && _stricmp(value, wanted) == 0;
    };
    if (!is("UC_TESTS", "quick") || !is("UC_ADAPTER", "software")) return false;
    MESSAGE("passed over: too slow without a graphics card (UC_TESTS=quick, UC_ADAPTER=software)");
    return true;
}
