#pragma once
#include <cstdio>
#include "color.hpp"

#ifdef NDEBUG
#define DISABLE_LOGGING_CONSOLE
#endif

#ifndef DISABLE_LOGGING_CONSOLE
#define LOG(...) printf(__VA_ARGS__)
#else
#define LOG(...)
#endif

namespace Console {
    void Alloc();
    void Free();
}
