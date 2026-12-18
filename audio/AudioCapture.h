// SPDX-License-Identifier: MIT
#pragma once
#include "AudioStream.h"
#include "../engine/KeyVeil.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace keyveil::audio {

// One UI writer and one audio reader. An update in progress never blocks the
// reader: the next packet can pick it up. All fields use sequentially
// consistent atomics so neither mixed snapshots nor data races are possible.
class LiveSettings {
    std::atomic<uint64_t> generation_{0};
    std::atomic<float> sensitivity_{0}, strength_{0};
    std::atomic<int> profile_{0};
    std::atomic<bool> guard_{false}, quiet_{false};
    std::atomic<unsigned> tone_{0};
    Settings previous_; // only accessed on the audio thread after launch
public:
    explicit LiveSettings(const Settings& initial) : previous_(initial) { store(initial); }

    void store(const Settings& value) noexcept {
        ++generation_;
        sensitivity_ = value.sensitivity;
        strength_ = value.strength;
        profile_ = value.profile;
        guard_ = value.guard;
        tone_ = value.toneCode;
        quiet_ = value.quiet;
        ++generation_;
    }

    Settings snapshot() noexcept {
        const uint64_t before = generation_.load();
        if (before & 1) return previous_;
        const Settings next{sensitivity_.load(), strength_.load(), profile_.load(),
                            guard_.load(), tone_.load(), quiet_.load()};
        if (before == generation_.load()) previous_ = next;
        return previous_;
    }
};

// A bounded, capture-only analysis window. No frame storage or render path.
class CalibrationWindow {
    Calibrator analyzer_;
    unsigned remaining_;
public:
    static constexpr unsigned durationMs = 8000;
    explicit CalibrationWindow(unsigned rate) : analyzer_(rate), remaining_(rate * 8) {}

    float consume(const float* const* data, unsigned channels, unsigned frames) noexcept {
        const unsigned used = std::min(frames, remaining_);
        if (!used) return 0;
        float peak = 0;
        for (unsigned c = 0; c < channels; ++c)
            for (unsigned i = 0; i < used; ++i)
                peak = std::max(peak, std::abs(data[c][i]));
        analyzer_.process(data, channels, used);
        remaining_ -= used;
        return peak;
    }

    bool done(uint64_t elapsed) const noexcept { return !remaining_ || elapsed >= durationMs; }
    unsigned hits() const noexcept { return analyzer_.count(); }
    unsigned code() const noexcept { return analyzer_.toneCode(); }
};

// Estimate the age of the last sample submitted to the main render endpoint
// when it reaches the front of the WASAPI queue. Capture time stamps refer to
// the start of the last packet. Invalid times use half the capture period.
class PathLatency {
    double inputMs_, fallback_, outputMs_, packetEnd_ = 0, average_ = 0;
public:
    PathLatency(unsigned inputRate, unsigned inputPeriod, unsigned outputRate)
        : inputMs_(1000.0 / inputRate), fallback_(.5 * inputPeriod * inputMs_),
          outputMs_(1000.0 / outputRate) {}

    void received(uint64_t timestamp100ns, unsigned frames) noexcept {
        packetEnd_ = timestamp100ns ?
            static_cast<double>(timestamp100ns) * .0001 + frames * inputMs_ : 0;
    }

    void reset() noexcept { average_ = packetEnd_ = 0; }

    int submitted(double nowMs, double queued, unsigned dspFrames,
                  unsigned paddingAfter, unsigned written) noexcept {
        double age = nowMs - packetEnd_;
        if (!packetEnd_ || age < 0 || age > 250) age = fallback_;
        const double estimate = age + (queued + dspFrames) * inputMs_ + paddingAfter * outputMs_;
        // Smooth over roughly half a second, independently of the mixer period.
        const double alpha = average_ ? std::min(1.0, written * outputMs_ / 500) : 1;
        average_ += alpha * (estimate - average_);
        return static_cast<int>(std::lround(average_));
    }
};

// Called before processing the first packet after a capture gap. Nothing from
// the old timeline may feed the DSP or either resampler on the new timeline.
inline void discontinuity(Processor& processor, Stream& main, Stream* monitor,
                          PathLatency& path) noexcept {
    processor.discontinuity();
    main.reprime();
    if (monitor) monitor->reprime();
    path.reset();
}

} // namespace keyveil::audio
