// SPDX-License-Identifier: MIT
#include "Preview.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace keyveil {
namespace {
// Independent test source, with no speech, key codes, or recorded material.
// Triggers short key-cap and plate resonances with a band of friction noise.
struct Example {
    std::uint32_t state = 0x56c4d9fu;
    float random() noexcept {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state >> 8) / 8388608.0f - 1.0f;
    }
    void hit(std::vector<float>& samples, unsigned rate, float secs, float level, float pitch) noexcept {
        // Mix the keycap, plate and casing responses to a brief strike and
        // a quieter, longer burst of sliding friction. No recorded samples.
        struct Band {
            float a, b, gain, x = 0, y = 0;
            float filter(float n) noexcept {
                const float v = gain * n;
                const float out = x + v;
                x = a * out + y;
                y = b * out - v;
                return out;
            }
        };
        const float dt = 1.f / static_cast<float>(rate);
        const auto band = [dt](float hz, float width, float gain) {
            const float r = std::exp(-3.14159265f * width * dt);
            const float w = 6.28318531f * std::min(.45f, hz * dt);
            return Band{2.f * r * std::cos(w), -r * r, gain * std::sqrt(.5f * (1.f - r * r))};
        };
        Band bands[] = {band(560, 135, .34f), band(1030 * pitch, 185, .54f),
                        band(2240 * pitch, 370, .39f), band(3620 * pitch, 590, .29f),
                        band(5980 * pitch, 825, .24f)};
        const auto offset = static_cast<unsigned>(secs * static_cast<float>(rate));
        for (unsigned i = 0; i < rate / 12 && i + offset < samples.size(); ++i) {
            const float t = static_cast<float>(i) * dt;
            const float n = random();
            const float strike = std::exp(-600.f * t);
            const float excitation = n * (1.25f * strike + .72f * std::exp(-92.f * t));
            float sum = n * .36f * strike;
            for (auto& b : bands) sum += b.filter(excitation);
            samples[i + offset] += level * sum * std::min(1.f, 9500.f * t);
        }
    }
};
}

std::vector<float> makePreview(unsigned rate, const Settings& settings, std::uint64_t seed) {
    if (rate < 16000 || rate > 192000)
        throw std::invalid_argument("Preview sample rate");
    const auto count = rate * 3;
    std::vector<float> samples(count * 2);
    Example source;
    for (float start : {0.28f, 0.47f, 0.59f, 0.78f, 1.17f, 1.35f, 1.50f, 1.96f,
                        2.09f, 2.28f, 2.45f, 2.62f}) {
        const float pitch = 1.0f + source.random() * 0.19f;
        const float level = 0.091f + source.random() * 0.026f;
        source.hit(samples, rate, start, level, pitch);
        source.hit(samples, rate, start + .0022f, level * .31f, pitch * .74f);
        source.hit(samples, rate, start + .08f + source.random() * .028f, level * .38f, pitch * 1.21f);
    }
    float* masked = samples.data() + count;
    std::copy_n(samples.data(), count, masked);
    Processor processor(rate, seed);
    processor.process(&masked, 1, count, settings);
    // A short gate avoids cutting a guard click off at the very end.
    const unsigned fade = rate / 100;
    for (unsigned i = 0; i < fade; ++i)
        samples[samples.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(fade);
    return samples;
}
}
