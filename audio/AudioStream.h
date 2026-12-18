// SPDX-License-Identifier: MIT
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace keyveil::audio {

inline float limited(float x) noexcept {
    return std::isfinite(x) ? std::clamp(x, -1.f, 1.f) : 0.f;
}

struct Stereo {
    float left, right;
};

// Limit full-scale monitor/preview changes to a 5 ms ramp. Keep the first
// setting exact and carry in-progress ramps across short render packets.
class GainRamp {
    float current_ = -1, step_;
public:
    explicit GainRamp(unsigned rate) : step_(200.f / rate) {}
    float next(float target) noexcept {
        if (current_ < 0) current_ = target;
        else if (current_ != target)
            current_ += std::clamp(target - current_, -step_, step_);
        return current_;
    }
};

// Native shared-mode mix format. Integer valid bits are left aligned in
// their container. Use memcpy because packed PCM may have unaligned samples.
class Format {
    bool floating_ = false;
    unsigned bytes_ = 0, valid_ = 0;
    int lfe_ = -1;

    float read(const BYTE* src) const noexcept {
        if (floating_) {
            float x;
            std::memcpy(&x, src, sizeof(x));
            return limited(x);
        }
        if (bytes_ == 1) return (src[0] - 128) / 128.f;
        uint32_t word = 0;
        std::memcpy(&word, src, bytes_);
        return static_cast<int32_t>(word << (32 - 8 * bytes_)) / 2147483648.f;
    }

    void write(BYTE* dst, float x) const noexcept {
        x = limited(x);
        if (floating_) {
            std::memcpy(dst, &x, sizeof(x));
            return;
        }
        const auto scale = int64_t{1} << (valid_ - 1);
        const int64_t sample = std::clamp<int64_t>(
            std::llround(x * static_cast<double>(scale)), -scale, scale - 1);
        if (bytes_ == 1) {
            dst[0] = static_cast<BYTE>(sample + 128);
        } else {
            const auto word = static_cast<uint32_t>(sample) << (8 * bytes_ - valid_);
            std::memcpy(dst, &word, bytes_);
        }
    }

public:
    unsigned rate = 0, channels = 0, stride = 0;

    bool parse(const WAVEFORMATEX& w) noexcept {
        rate = w.nSamplesPerSec;
        channels = w.nChannels;
        stride = w.nBlockAlign;
        valid_ = w.wBitsPerSample;
        bytes_ = valid_ / 8;
        lfe_ = -1;
        if (rate < 16000 || rate > 192000 || !channels || channels > 32 ||
            !bytes_ || bytes_ > 4 || valid_ % 8 || stride != channels * bytes_ ||
            w.nAvgBytesPerSec != rate * stride) return false;

        unsigned tag = w.wFormatTag;
        if (tag == WAVE_FORMAT_EXTENSIBLE) {
            if (w.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(w)) return false;
            const auto& ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(w);
            if (ext.SubFormat == KSDATAFORMAT_SUBTYPE_PCM) tag = WAVE_FORMAT_PCM;
            else if (ext.SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) tag = WAVE_FORMAT_IEEE_FLOAT;
            else return false;
            if (ext.Samples.wValidBitsPerSample) valid_ = ext.Samples.wValidBitsPerSample;
            const DWORD mask = ext.dwChannelMask;
            // For surround, route speech to the front pair only.
            if (channels > 1 && mask && (mask & 3) != 3) return false;
            if (mask & SPEAKER_LOW_FREQUENCY) lfe_ = (mask & SPEAKER_FRONT_CENTER) ? 3 : 2;
        }
        floating_ = tag == WAVE_FORMAT_IEEE_FLOAT;
        if (floating_) return bytes_ == 4 && valid_ == 32;
        return tag == WAVE_FORMAT_PCM && valid_ >= 8 && valid_ <= bytes_ * 8;
    }

    void unpack(const BYTE* src, float* left, float* right, unsigned frames) const noexcept {
        if (!src) {
            std::fill_n(left, frames, 0.f);
            std::fill_n(right, frames, 0.f);
            return;
        }
        for (unsigned i = 0; i < frames; ++i, src += stride) {
            if (channels == 2) {
                left[i] = read(src);
                right[i] = read(src + bytes_);
            } else {
                // Array microphones with more than two channels are mixed to mono.
                float sum = 0;
                unsigned count = 0;
                for (unsigned c = 0; c < channels; ++c) {
                    if (static_cast<int>(c) == lfe_) continue;
                    sum += read(src + c * bytes_);
                    ++count;
                }
                left[i] = right[i] = sum / count;
            }
        }
    }

    void pack(BYTE* dst, Stereo s) const noexcept {
        if (channels == 1) {
            write(dst, (s.left + s.right) * .5f);
        } else {
            write(dst, s.left);
            write(dst + bytes_, s.right);
            if (channels > 2)
                std::memset(dst + bytes_ * 2, bytes_ == 1 ? 128 : 0, stride - bytes_ * 2);
        }
    }
};

// One reader per output, on the same thread as the producer. A fractional
// read position and a low-pass filtered queue error track independent device
// clocks. Windowed sinc interpolation also filters aliases when downsampling.
class Stream {
    static constexpr unsigned phases = 256;
    static constexpr double maxDrift = .004;
    Format output_;
    GainRamp gain_;
    unsigned inputRate_, radius_, target_, reserve_, limit_, mask_;
    double ratio_, cursor_, error_ = 0;
    uint64_t end_ = 0;
    bool playing_ = false;
    float fade_ = 0;
    std::vector<float> kernel_;
    std::vector<Stereo> queue_;

    void prepareFilter() {
        constexpr double pi = 3.141592653589793;
        const double cutoff = .94 / std::max(ratio_, 1.0);
        kernel_.resize(2 * radius_ * phases);
        for (unsigned p = 0; p < phases; ++p) {
            float* row = kernel_.data() + p * 2 * radius_;
            double sum = 0;
            for (unsigned i = 0; i < 2 * radius_; ++i) {
                const double t = i + 1.0 - radius_ - static_cast<double>(p) / phases;
                const double sinc = t == 0 ? cutoff : std::sin(pi * cutoff * t) / (pi * t);
                const double window = .5 + .5 * std::cos(pi * t / radius_);
                row[i] = static_cast<float>(sinc * window);
                sum += row[i];
            }
            for (unsigned i = 0; i < 2 * radius_; ++i) row[i] /= static_cast<float>(sum);
        }
    }

    Stereo sample() const noexcept {
        const auto frame = static_cast<uint64_t>(cursor_);
        const auto phase = static_cast<unsigned>((cursor_ - static_cast<double>(frame)) * phases);
        const float* row = kernel_.data() + phase * 2 * radius_;
        Stereo out{};
        for (unsigned i = 0; i < 2 * radius_; ++i) {
            const auto& s = queue_[(frame + 1 - radius_ + i) & mask_];
            out.left += row[i] * s.left;
            out.right += row[i] * s.right;
        }
        return out;
    }

public:
    uint64_t underruns = 0, overruns = 0;

    Stream(unsigned inputRate, unsigned inputPeriod, const Format& output, unsigned maxPull = 0)
        : output_(output), gain_(output.rate), inputRate_(inputRate),
          ratio_(static_cast<double>(inputRate) / output.rate) {
        radius_ = static_cast<unsigned>(std::ceil(16 * std::max(1.0, ratio_)));
        target_ = std::max(inputRate / 100, inputPeriod * 3 / 2);
        limit_ = std::max(inputRate * 75 / 1000, target_ * 4);
        // After a trim keep enough for a full pull at the fastest corrected
        // rate plus filter lookahead and a primed queue for the next period.
        const unsigned pull = static_cast<unsigned>(std::ceil(maxPull * ratio_ * (1 + maxDrift)));
        reserve_ = std::max(target_ * 2, pull + radius_ + target_);
        limit_ = std::max(limit_, reserve_ + target_);
        unsigned size = 1;
        while (size < limit_ + 2 * radius_ + 1) size *= 2;
        mask_ = size - 1;
        queue_.resize(size);
        reprime();
        prepareFilter();
    }

    void reprime() noexcept {
        std::fill(queue_.begin(), queue_.end(), Stereo{});
        end_ = radius_;
        cursor_ = static_cast<double>(end_);
        error_ = fade_ = 0;
        playing_ = false;
        gain_ = GainRamp(output_.rate);
    }

    unsigned target() const noexcept { return target_; }
    bool playing() const noexcept { return playing_; }
    double queued() const noexcept { return static_cast<double>(end_) - cursor_; }

    void push(const float* left, const float* right, unsigned frames) noexcept {
        for (unsigned i = 0; i < frames; ++i)
            queue_[end_++ & mask_] = {left[i], right[i]};
        if (queued() > limit_) {
            ++overruns;
            cursor_ = static_cast<double>(end_ - reserve_);
            error_ = fade_ = 0;
        }
    }

    // Always fills the entire destination, including warm-up and starvation.
    void pull(BYTE* dst, unsigned frames, float gain) noexcept {
        if (!frames) return;
        const double needed = frames * ratio_;
        if (!playing_ && queued() >= needed + target_ * .8 + radius_) {
            playing_ = true;
            fade_ = 0;
            error_ = 0;
        }
        if (!playing_) {
            for (unsigned i = 0; i < frames; ++i) output_.pack(dst + i * output_.stride, {});
            return;
        }

        // Ignore packet-size jitter. A 10 ms sustained surplus speeds the
        // reader by 0.2%, with a bounded correction for pathological clocks.
        const double seconds = static_cast<double>(frames) / output_.rate;
        error_ += std::min(1.0, seconds / .75) * ((queued() - needed - target_) / inputRate_ - error_);
        const double step = ratio_ * (1 + std::clamp(error_ * .2, -maxDrift, maxDrift));
        const float ramp = 500.f / output_.rate;
        for (unsigned i = 0; i < frames; ++i, dst += output_.stride) {
            if (playing_ && queued() < radius_ + 1.0) {
                ++underruns;
                playing_ = false;
            }
            Stereo s{};
            if (playing_) {
                s = sample();
                fade_ = std::min(1.f, fade_ + ramp);
                const float level = gain_.next(gain) *
                    std::min(fade_, static_cast<float>((queued() - radius_) / step) * ramp);
                s.left *= level;
                s.right *= level;
                cursor_ += step;
            }
            output_.pack(dst, s);
        }
    }
};
} // namespace keyveil::audio
