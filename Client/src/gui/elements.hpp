#pragma once

#include <cstdint>
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <map>

#include "../dependencies/imgui/imgui.h"
#define IMGUI_DEFINE_MATH_OPERATORS
#include "../dependencies/imgui/imgui_internal.h"

namespace elements {
    bool tab(const char* name, bool boolean);
}
