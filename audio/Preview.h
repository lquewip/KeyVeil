// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/KeyVeil.h"
#include <vector>

namespace keyveil {
// Same Cherry MX Brown recording before / after masking. Processing is offline.
// Each section is exactly 3 seconds, with a short silent lead-in and tail.
std::vector<float> makePreview(unsigned rate, const Settings& settings, std::uint64_t seed = 0);
}
