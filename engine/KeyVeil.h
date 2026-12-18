// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <memory>

namespace keyveil {
// Shared between the OBS filter and WASAPI router. Settings are safe to copy at
// a block boundary. All processing happens on one audio thread per instance.
struct Settings {
    float sensitivity = 0.58f; // 0..1, larger accepts quieter transients
    float strength = 0.65f;    // 0..1, zero is sample-exact pass-through
    int profile = 0;           // 0 balanced, 1 mechanical, 2 soft
    bool guard = false;        // additional independent decoys during quiet gaps
    unsigned toneCode = 0;     // valid aggregate timbre overrides profile
    bool quiet = false;        // attenuate transients without any synthesis
    unsigned lfeChannel = 8;   // optional zero-based LFE index, 8 = none
};
// Three two-digit fields (10..99) for pitch, brightness and decay.
bool validTone(unsigned code) noexcept;
// Feed an optional isolated keyboard sample on a single thread. This analyzer
// only keeps filter states and aggregate statistics, no recording or replay.
class Calibrator {
public:
    explicit Calibrator(unsigned rate);
    ~Calibrator();
    Calibrator(const Calibrator&) = delete;
    Calibrator& operator=(const Calibrator&) = delete;
    void process(const float* const* data, unsigned channels, unsigned frames) noexcept;
    unsigned count() const noexcept;
    unsigned toneCode() const noexcept; // 0 until enough credible contacts
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct Metrics {
    std::uint64_t detections = 0;
    std::uint64_t decoys = 0;
    float inputPeak = 0;  // max absolute sample in the latest block
    float outputPeak = 0;
};
class Processor {
public:
    // Valid for 16..192 kHz. Seed 0 selects per-instance randomness.
    explicit Processor(unsigned sampleRate, std::uint64_t seed = 0);
    ~Processor();
    Processor(const Processor&) = delete;
    Processor& operator=(const Processor&) = delete;
    void reset() noexcept;
    // Drop pending sound after an input gap. Keep metrics and random streams.
    void discontinuity() noexcept;
    // In-place planar float32, mono through 8 channels. All data pointers must
    // be valid for frames samples. No allocation or locks in process().
    void process(float* const* data, unsigned channels, unsigned frames,
                 const Settings& settings) noexcept;
    Metrics metrics() const noexcept;
    unsigned latencyFrames() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
