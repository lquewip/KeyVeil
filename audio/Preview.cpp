// SPDX-License-Identifier: MIT
#include "Preview.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace keyveil {
namespace {
// The build validates the WAV and embeds its PCM payload in every preview target.
constexpr unsigned sourceRate = 48000;
constexpr std::int16_t recording[] = {
#include "PreviewPcm.inc"
};
constexpr unsigned frames = sizeof(recording) / sizeof(recording[0]);
static_assert(frames == sourceRate * 3);

// Before downsampling, attenuate frequencies above the output Nyquist limit.
// A symmetric Hann-windowed sinc keeps timing intact and has unity DC gain.
void lowPass(std::vector<float>& source, unsigned rate) {
    constexpr unsigned radius = 48;
    constexpr double pi = 3.141592653589793;
    const double cutoff = .92 * rate / sourceRate;
    double taps[radius + 1]{cutoff};
    double sum = cutoff;
    for (unsigned k = 1; k <= radius; ++k) {
        taps[k] = std::sin(pi * cutoff * k) / (pi * k) * (.5 + .5 * std::cos(pi * k / radius));
        sum += 2 * taps[k];
    }
    // Both ends of the recording are padded with silence.
    const auto input = source;
    for (unsigned i = radius; i < frames - radius; ++i) {
        double value = input[i] * taps[0];
        for (unsigned k = 1; k <= radius; ++k)
            value += (input[i - k] + input[i + k]) * taps[k];
        source[i] = static_cast<float>(value / sum);
    }
}
}
std::vector<float> makePreview(unsigned rate, const Settings& settings, std::uint64_t seed) {
    if (rate < 16000 || rate > 192000)
        throw std::invalid_argument("Preview sample rate");
    const auto count = rate * 3;
    std::vector<float> samples(count * 2);
    std::vector<float> source(frames + 1); // final zero for interpolation
    for (unsigned i = 0; i < frames; ++i)
        source[i] = recording[i] / 32768.f;
    if (rate < sourceRate) lowPass(source, rate);
    for (unsigned i = 0; i < count; ++i) {
        const auto position = static_cast<std::uint64_t>(i) * sourceRate;
        const auto index = position / rate;
        const float fraction = static_cast<float>(position % rate) / static_cast<float>(rate);
        samples[i] = source[index] + fraction * (source[index + 1] - source[index]);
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
