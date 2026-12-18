// SPDX-License-Identifier: MIT
// Write the six-second README demonstration from the same source as Preview.
#include "../audio/Preview.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    constexpr unsigned rate = 48000;
    auto clip = keyveil::makePreview(rate, {}, 20261218);
    if (clip.size() != rate * 6) return 2;
    std::ofstream output(argv[1], std::ios::binary);
    auto put = [&](unsigned n, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i) output.put(static_cast<char>((n >> (8 * i)) & 255));
    };
    const unsigned bytes = rate * 6 * 2;
    output.write("RIFF", 4); put(36 + bytes, 4); output.write("WAVEfmt ", 8);
    put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4);
    put(2, 2); put(16, 2); output.write("data", 4); put(bytes, 4);
    double delta = 0, original = 0;
    for (unsigned i = 0; i < clip.size(); ++i) {
        if (!std::isfinite(clip[i]) || std::abs(clip[i]) > 0.99f) return 3;
        put(static_cast<unsigned>(std::lround(clip[i] * 32767)), 2);
        if (i < rate * 3 - 288) {
            const double diff = clip[i] - clip[rate * 3 + i + 288];
            delta += diff * diff;
            original += clip[i] * clip[i];
        }
    }
    output.close();
    if (!output || original < 1 || delta < original * .01) return 4;
    std::cout << "A/B 3 + 3 seconds, delay-aligned difference vs original (dB): "
              << 10 * std::log10(delta / original) << '\n';
}
