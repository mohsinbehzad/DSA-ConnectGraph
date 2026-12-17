#pragma once
// Minimal test helper: unlike assert(), it is never compiled out and it reports the failing line.
#include <cstdlib>
#include <iostream>
#define CHECK(cond)                                                                     \
    do {                                                                                \
        if (!(cond)) {                                                                  \
            std::cerr << "FAILED " << __FILE__ << ":" << __LINE__ << ": " #cond "\n";   \
            std::exit(1);                                                               \
        }                                                                               \
    } while (0)
