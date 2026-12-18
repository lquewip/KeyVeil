// SPDX-License-Identifier: MIT
#include "KeyVeil.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <random>

namespace keyveil {
bool validTone(unsigned code) noexcept {
    return code >= 100000 && code <= 999999 && (code / 100) % 100 >= 10 && code % 100 >= 10;
}

namespace {
#include "Mechanical.inc"

constexpr unsigned maxChannels = 8;
constexpr unsigned maxDelay = 1152; // 6 ms at 192 kHz
constexpr float pi = 3.14159265359f;
constexpr unsigned context = 8;
constexpr std::array<float, 7> centers{560, 840, 1260, 1890, 2835, 4250, 6375};

float unit(float x) noexcept {
    return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f;
}

float limit(float x) noexcept {
    const float excess = std::abs(x) - .85f;
    if (excess <= 0.f) return x;
    return std::copysign(.85f + .13f * excess / (excess + .13f), x);
}

// Entropy collection only on construction. The audio path uses a local
// non-cryptographic PRNG for synthesis, with a reproducible option for tests.
std::uint64_t initialSeed() noexcept {
    try {
        std::random_device source;
        return (std::uint64_t(source()) << 32) | source();
    } catch (...) {
        return std::uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
    }
}

struct Random {
    std::uint64_t state;
    std::uint32_t next() noexcept {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return std::uint32_t((z ^ (z >> 31)) >> 32);
    }
    float range(float low, float high) noexcept {
        return low + (high - low) * (float(next() >> 8) / 16777216.f);
    }
};

// Bilinear one-pole high pass. Cascades produce successively narrower bands.
struct HighPass {
    float memory = 0;
    float step(float x, float coefficient) noexcept {
        const float y = coefficient * (x - memory);
        memory = x - y + (1.f - coefficient) * (x - memory);
        if (std::abs(memory) < 1.e-20f) memory = 0;
        return y;
    }
};

struct Window {
    float mid = 0, high = 0, peak = 0;
};

struct Detector {
    struct Bands { HighPass a, b, c; };
    Bands bands[maxChannels]{};
    Window bins[maxChannels]{}, history[context]{};
    unsigned samples = 0, oldest = 0;
    float recent = 0, background = 0, recentMid = 0, midBase = 0;
    float crest = 0, previous = 0;

    void feed(unsigned channel, float x, float lower, float upper) noexcept {
        auto& f = bands[channel];
        const float mid = f.a.step(x, lower);
        const float high = f.c.step(f.b.step(mid, upper), upper);
        auto& bin = bins[channel];
        bin.mid += mid * mid;
        bin.high += high * high;
        bin.peak = std::max(bin.peak, std::abs(mid));
    }

    // Score the oldest half-millisecond window using only *earlier* energy
    // for the baseline, plus 3.5 ms of future context to check for decay.
    float score(unsigned channels, float threshold, float sensitivity,
                bool allowSoft = false) noexcept {
        // Use a single channel's complete feature vector. Empty surround
        // planes must not dilute the attack of a microphone on one plane.
        Window bin{};
        for (unsigned c = 0; c < channels; ++c) {
            if (bins[c].high > bin.high) bin = bins[c];
            bins[c] = {};
        }
        const float norm = 1.f / float(samples);
        // Fewer samples per window make sustained noise appear more impulsive.
        const float variance = std::clamp((20.f - float(samples)) * .03f, 0.f, .36f);
        samples = 0;
        bin.mid *= norm;
        bin.high *= norm;
        history[oldest] = bin;
        oldest = (oldest + 1) % context;
        const Window& onset = history[oldest];
        const float sustained = recentMid;
        midBase += .014f * (onset.mid - midBase);
        if (midBase < 1.e-20f) midBase = 0;
        recentMid += .21f * (onset.mid - recentMid);
        if (recentMid < 1.e-20f) recentMid = 0;
        // A decaying peak rejects periodic impulses from voiced harmonics.
        const float gate = threshold + std::max((4.f - 1.65f * sensitivity) * crest, std::max(
            (11.f - 7.f * sensitivity) * background,
            (6.f - 3.5f * sensitivity) * recent));
        crest = std::max(previous, .962f * crest);
        previous = onset.high;
        if (crest < 1.e-20f) crest = 0;
        recent += .21f * (onset.high - recent);
        background += (onset.high > background ? .014f : .032f) * (onset.high - background);
        if (recent < 1.e-20f) recent = 0;
        if (background < 1.e-20f) background = 0;
        if (onset.high < .40f * gate) return 0;

        float mids = 0, early = 0, tail = 0, peak = 0;
        Window loudest{};
        for (unsigned i = 0; i < 3; ++i) {
            const auto& w = history[(oldest + i) % context];
            if (w.high > loudest.high) loudest = w;
            mids += w.mid;
            early += w.high;
            peak = std::max(peak, w.peak);
            tail += history[(oldest + i + 5) % context].high;
        }
        // Consonants can be sharp, but often cluster near one end of the
        // spectrum. Require a more pronounced attack for these candidates.
        const bool broadband = early >= .33f * mids && early <= .68f * mids;
        const bool tonal = background < .09f * midBase;
        const float contrast = broadband && !tonal ? 1.3f : 3.35f;
        // Allow more mid-band energy when a steady low tone is already present.
        const float newMid = std::max(.24f * mids, mids - 2.85f * sustained);
        if (loudest.high < gate * contrast ||
            (!allowSoft && background > .04f * midBase &&
                early < (.33f - .155f * sensitivity) * newMid) ||
            early < (allowSoft ? .04f : (.115f - .065f * sensitivity)) *
                std::max(.38f * mids, mids - 2.64f * sustained) ||
            early < (1.9f + variance - .75f * sensitivity) * tail ||
            loudest.high * 3.f < (2.9f + 1.6f * variance - .95f * sensitivity) * tail)
            return 0;
        return std::min(peak, 4.6f * std::sqrt(loudest.high));
    }
};

// A bank of overlapping constant-Q passbands measures the broad resonance
// of a contact, even when its first millisecond is dominated by scrape noise.
struct Resonator {
    float gain = 0, feedback = 0, damping = 0;
    struct State { float first = 0, second = 0; };
    State states[maxChannels]{};
    void prepare(float rate, float hz) noexcept {
        const float w = 2.f * pi * hz / rate;
        const float alpha = std::sin(w) / 5.f; // Q = 2.5
        gain = alpha / (1.f + alpha);
        feedback = 2.f * std::cos(w) / (1.f + alpha);
        damping = (1.f - alpha) / (1.f + alpha);
    }
    float step(unsigned c, float x) noexcept {
        auto& s = states[c];
        const float v = x * gain;
        const float y = v + s.first;
        s.first = feedback * y + s.second;
        s.second = -v - damping * y;
        if (std::abs(s.first) + std::abs(s.second) < 1.e-20f) s = {};
        return y;
    }
};

struct Energy {
    std::array<float, centers.size()> bands{};
    float mid = 0, high = 0;
    void add(const Energy& e) noexcept {
        mid += e.mid;
        high += e.high;
        for (unsigned j = 0; j < bands.size(); ++j) bands[j] += e.bands[j];
    }
};

struct Tone {
    float pitch = 0, brightness = 0, duration = 0;
    explicit Tone(unsigned code) noexcept {
        pitch = (float(code / 10000) - 10.f) / 89.f;
        brightness = (float((code / 100) % 100) - 10.f) / 89.f;
        duration = (float(code % 100) - 10.f) / 89.f;
    }
};

// Each damped mode rings at a different frequency, decay and stereo position.
// Coefficients are computed only at event boundaries.
struct Mode {
    float a, b, x, y, pan, drive;
    void start(float rate, float hz, float decayMs, float gain, Random& rng) noexcept {
        const float r = std::exp(-1000.f / (rate * decayMs));
        const float w = (2.f * pi / rate) * std::min(hz, .45f * rate);
        const float phase = rng.range(-.45f, .45f);
        a = 2.f * r * std::cos(w);
        b = -r * r;
        // Scale a two-sample noise difference to give the same excitation
        // power at every rate and bandwidth, including short release modes.
        drive = gain * std::sqrt(.5f * (1.f + b));
        x = gain * std::sin(phase);
        y = gain * std::sin(phase - w) / r;
        pan = rng.range(-.22f, .22f);
    }
    float step(float roughness) noexcept {
        const float z = a * x + b * y + drive * roughness;
        y = x;
        return x = z;
    }
};

struct Accent {
    float pitch = 0; // zero lets an isolated tap choose its own pitch
    bool wide = false;
};

struct Event {
    unsigned wait = 0;
    float level = 0;
    bool hard = false, release = false;
    unsigned code = 0;
    Accent accent{};
};

// Blend a short, publicly recorded switch impact with a lighter click.
// The fixed bank is read directly. No microphone samples enter this layer.
struct Contact {
    unsigned index = 0, click = 0;
    float position = 0, step = 0, gain = 0, blue = 0, fall = 0;
    float memory = 0, cutoff = 0;
    static constexpr int radius = mechanical::padding - 1;
    float kernel[radius + 1]{};

    void prepareLowPass() noexcept {
        // For decimation only. A symmetric 23-tap windowed sinc reads the
        // already available bank data, adding no delay to the live signal.
        const float edge = 1.f / step - .105f;
        float sum = kernel[0] = edge;
        for (int k = 1; k <= radius; ++k) {
            const float x = pi * static_cast<float>(k);
            kernel[k] = std::sin(edge * x) / x * (.54f + .46f * std::cos(x / radius));
            sum += 2.f * kernel[k];
        }
        for (auto& weight : kernel) weight /= sum;
    }

    unsigned start(float rate, const Event& event, float pitch, float brightness,
                   const Tone& custom, Random& rng) noexcept {
        index = event.release ? mechanical::attacks + rng.next() % mechanical::returns
                              : rng.next() % mechanical::attacks;
        click = mechanical::attacks + mechanical::returns + unsigned(event.release);
        position = memory = 0;
        // Correlated pitch changes keep the plate sound recognizable from tap to tap.
        const float tuning = event.code ? .72f + .56f * custom.pitch : (event.hard ? 1.02f : .95f);
        const float speed = std::clamp(tuning * (.5f + .5f * pitch) *
            (event.accent.wide ? .88f : 1.f), .63f, 1.38f);
        step = mechanical::rate * speed / rate;
        if (step > 1.f) prepareLowPass();
        gain = event.level * (event.release ? .76f : .88f);
        blue = brightness * rng.range(.12f, .34f);
        const float hz = event.code ? 1450.f + 9500.f * brightness
                                    : (event.hard ? 10300.f : 4900.f);
        cutoff = 1.f - std::exp(-2.f * pi * hz / rate);
        fall = std::exp(-(event.code ? 86.f * (1.f - custom.duration) : 5.f) / rate);
        return static_cast<unsigned>(std::ceil(mechanical::frames / step));
    }

    float read(unsigned row, unsigned at, float t) const noexcept {
        const auto* x = mechanical::samples[row] + mechanical::padding + at;
        if (step > 1.f) {
            float p = kernel[0] * x[0], q = kernel[0] * x[1];
            for (int k = 1; k <= radius; ++k) {
                p += kernel[k] * (x[-k] + x[k]);
                q += kernel[k] * (x[1-k] + x[1+k]);
            }
            return p + t * (q - p);
        }
        const float a = x[-1], b = x[0], c = x[1], d = x[2];
        return b + .5f * t * (c - a + t * (2.f * a - 5.f * b + 4.f * c - d +
               t * (3.f * (b - c) + d - a)));
    }

    float next() noexcept {
        if (position >= mechanical::frames) return 0;
        const auto at = static_cast<unsigned>(position);
        const float t = position - static_cast<float>(at);
        float impact = read(index, at, t);
        if (blue > 0) impact += blue * read(click, at, t);
        memory += cutoff * (impact - memory);
        position += step;
        gain *= fall;
        return memory * gain / 32768.f;
    }
};

struct Voice {
    Mode modes[5]{};
    Contact contact{};
    unsigned remaining = 0, textureFrames = 0;
    float pan[maxChannels]{}, texture[maxChannels]{};
    float grain1 = 0, grain2 = 0, friction = 0, fade = 0;
    float noise = 0, decay = 0, color = 0, strike = 0, rise = 0;

    void start(float rate, unsigned channels, const Event& event, Random& rng) noexcept {
        const auto& [wait, level, hard, release, code, accent] = event;
        const Tone custom(code);
        const float colorMix = code ? custom.brightness : (hard ? 1.f : 0.f);
        const float base = accent.pitch ? accent.pitch * rng.range(.965f, 1.035f) : rng.range(.79f, 1.18f);
        const float pitch = base * (release ? 1.12f : 1.f);
        const float length = rng.range(.77f, 1.22f) * (release ? .72f : 1.f) *
            (code ? .52f + 1.46f * custom.duration : 1.f) * (accent.wide ? 1.22f : 1.f);
        const float tone = code ? .53f + .88f * custom.pitch : (hard ? 1.f : .71f);
        auto excite = [&](int index, float low, float high, float time, float gain) {
            // Preserve a recognizable cluster of resonances on repeated taps.
            const float spread = accent.pitch ? .16f : .5f;
            const float hz = .5f * (low + high) + (high - low) * rng.range(-spread, spread);
            modes[index].start(rate, hz * pitch * tone,
                time * length * rng.range(.75f, 1.2f),
                gain * level * rng.range(.65f, 1.23f), rng);
        };
        excite(0, 440, 810, 1.85f, accent.wide ? .41f : .24f - .11f * colorMix);
        excite(1, 940, 1480, 1.38f, release ? .20f : .31f);
        excite(2, 1950, 3050, .79f, .25f);
        excite(3, 3300, 4740, .62f, .12f + .11f * colorMix);
        excite(4, 5260, 7130, .46f, .07f + .12f * colorMix);
        grain1 = grain2 = 0;
        friction = .88f;
        fade = std::exp(-1000.f / (rate * length * (release ? 5.8f : 9.2f)));
        textureFrames = unsigned(rate * length * .042f);
        remaining = std::max(textureFrames, contact.start(rate, event, pitch, colorMix, custom, rng));
        noise = level * (code ? .19f + .40f * colorMix : (hard ? .46f : .30f));
        decay = std::exp(-1000.f / (rate * length * rng.range(1.25f, 3.2f)));
        const float cutoff = code ? 2300.f + 9100.f * colorMix : (hard ? 8100.f : 4300.f);
        color = 1.f - std::exp(-2.f * pi * cutoff / rate);
        strike = 1.f;
        rise = std::exp(-1000.f / (rate * (.16f - .105f * colorMix)));
        for (unsigned c = 0; c < channels; ++c) {
            texture[c] = 0;
            pan[c] = rng.range(-1.f, 1.f) * (accent.wide ? 1.5f : 1.f);
        }
    }

    void add(float* out, unsigned channels, Random& rng) noexcept {
        --remaining;
        const float impact = contact.next();
        if (!textureFrames) {
            for (unsigned c = 0; c < channels; ++c)
                out[c] += impact * (1.f + .07f * pan[c]);
            return;
        }
        --textureFrames;
        const float common = rng.range(-.84f, .84f);
        const float scrape = common * friction;
        const float roughness = scrape - grain2;
        grain2 = grain1;
        grain1 = scrape;
        friction *= fade;
        float body = 0, side = 0;
        for (auto& m : modes) {
            const float z = m.step(roughness);
            body += z;
            side += z * m.pan;
        }
        strike *= rise;
        if (strike < 1.e-10f) strike = 0;
        for (unsigned c = 0; c < channels; ++c) {
            const float grain = common + rng.range(-.41f, .41f);
            texture[c] += color * (grain - texture[c]);
            const float detail = body + side * pan[c] + texture[c] * noise;
            out[c] += (impact * (1.f + .07f * pan[c]) + .16f * detail) * (1.f - strike);
        }
        noise *= decay;
    }
};

struct Cadence {
    unsigned wait = 0, left = 0;
    float tempo = 0, level = 0, center = 0, pitch = 0;
    bool repeat = false;
    int preset = 0;
};
} // namespace

struct Calibrator::Impl {
    const float rate;
    const unsigned hop;
    const float lower, upper;
    Detector detector{};
    std::array<Resonator, centers.size()> filters{};
    std::array<Energy, context> history{};
    Energy attack{}, body{}, tail{};
    unsigned elapsed = 0, cooldown = 0, accepted = 0;
    double pitch = 0, brightness = 0, duration = 0;

    explicit Impl(unsigned sampleRate)
        : rate(float(std::clamp(sampleRate, 16000u, 192000u))),
          hop(unsigned(.0005f * rate + .5f)),
          lower(1.f / (1.f + std::tan(pi * 700.f / rate))),
          upper(1.f / (1.f + std::tan(pi * 2200.f / rate))) {
        for (unsigned j = 0; j < filters.size(); ++j) filters[j].prepare(rate, centers[j]);
    }

    void summarize() noexcept {
        // Reject sustained vowels, frication and strong overlapping sounds.
        // Attack, body, tail span 2, 6 and 8 ms respectively.
        if (attack.high < 1.e-7f || attack.mid < 1.e-7f ||
            body.high > 1.9f * attack.high || tail.high > .55f * attack.high ||
            tail.mid > 1.45f * attack.mid || accepted >= 65535) return;
        float weighted = 0, total = 0;
        for (unsigned j = 0; j < centers.size(); ++j) {
            // Reduce the bias towards wider, higher bands.
            const float power = (.35f * attack.bands[j] + body.bands[j]) /
                std::sqrt(centers[j]);
            weighted += power * float(j);
            total += power;
        }
        if (total < 1.e-12f) return;
        ++accepted;
        pitch += unit((weighted / total - .6f) / 4.6f);
        brightness += unit((attack.high / attack.mid - .055f) / .75f);
        duration += unit(std::sqrt(std::sqrt(tail.mid / (4.f * attack.mid))) * 1.4f);
    }

    void score(unsigned channels) noexcept {
        const auto slot = detector.oldest;
        const float hit = detector.score(channels, 2.e-7f, .64f, true);
        auto& current = history[slot];
        current.mid = detector.history[slot].mid;
        current.high = detector.history[slot].high;
        if (cooldown) --cooldown;
        if (hit && !cooldown) {
            cooldown = 100;
            attack = body = tail = {};
            for (unsigned i = 0; i < context; ++i)
                (i < 4 ? attack : body).add(history[(detector.oldest + i) % context]);
            elapsed = context;
        } else if (elapsed) {
            (elapsed < 16 ? body : tail).add(current);
            if (++elapsed == 32) {
                summarize();
                elapsed = 0;
            }
        }
        history[detector.oldest] = {};
    }

    void process(const float* const* data, unsigned channels, unsigned frames) noexcept {
        if (!data || !channels || channels > maxChannels) return;
        for (unsigned c = 0; c < channels; ++c) if (!data[c]) return;
        for (unsigned i = 0; i < frames; ++i) {
            auto& sums = history[detector.oldest].bands;
            for (unsigned c = 0; c < channels; ++c) {
                const float raw = data[c][i];
                const float x = std::isfinite(raw) ? std::clamp(raw, -8.f, 8.f) : 0.f;
                detector.feed(c, x, lower, upper);
                for (unsigned j = 0; j < filters.size(); ++j) {
                    const float y = filters[j].step(c, x);
                    sums[j] += y * y;
                }
            }
            if (++detector.samples == hop) score(channels);
        }
    }
};

Calibrator::Calibrator(unsigned rate) : impl_(std::make_unique<Impl>(rate)) {}
Calibrator::~Calibrator() = default;
void Calibrator::process(const float* const* data, unsigned channels, unsigned frames) noexcept {
    impl_->process(data, channels, frames);
}
unsigned Calibrator::count() const noexcept { return impl_->accepted; }
unsigned Calibrator::toneCode() const noexcept {
    if (count() < 6) return 0;
    const auto field = [this](double total) { return 10u + unsigned(total * 89 / count() + .5); };
    return 10000u * field(impl_->pitch) + 100u * field(impl_->brightness) + field(impl_->duration);
}

struct Processor::Impl {
    const float rate;
    const unsigned delay, hop;
    const float lower, upper, attack, recovery, smoothing;
    const std::uint64_t seed;
    Random rng, guardRng;
    Metrics stats{};
    std::array<std::array<float, maxDelay>, maxChannels> buffer{};
    Detector detector{};
    HighPass delayedHigh[maxChannels]{};
    std::array<Voice, 16> voices{};
    std::array<Event, 24> events{};
    unsigned pos = 0, filled = 0, previousChannels = 0;
    unsigned cooldown = 0, hold = 0;
    Cadence group{};
    unsigned extraWait = 0;
    float extraLevel = 0;
    unsigned code = 0;
    float duck = 0, depth = 0, strength = 0;

    explicit Impl(unsigned sampleRate, std::uint64_t givenSeed)
        : rate(float(std::clamp(sampleRate, 16000u, 192000u))),
          delay(unsigned(.006f * rate + .5f)), hop(unsigned(.0005f * rate + .5f)),
          lower(1.f / (1.f + std::tan(pi * 700.f / rate))),
          upper(1.f / (1.f + std::tan(pi * 2200.f / rate))),
          attack(1.f - std::exp(-1.f / (.00054f * rate))),
          recovery(1.f - std::exp(-1.f / (.009f * rate))),
          smoothing(1.f - std::exp(-1.f / (.0025f * rate))),
          seed(givenSeed), rng{givenSeed ? givenSeed : initialSeed()},
          guardRng{rng.state ^ 0xff51afd7ed558ccdULL} {}

    void discontinuity() noexcept {
        clear();
        for (auto& plane : buffer) plane.fill(0.f);
    }

    void reset() noexcept {
        discontinuity();
        stats = {};
        // An explicit seed replays the test sequence. Production instances
        // continue their stream across device discontinuities.
        if (seed) {
            rng.state = seed;
            guardRng.state = seed ^ 0xff51afd7ed558ccdULL;
        }
    }

    void muteVoices() noexcept {
        for (auto& v : voices) v.remaining = 0;
        for (auto& e : events) e.level = 0;
        extraWait = 0;
        group = {};
    }

    void clear() noexcept {
        detector = {};
        for (auto& filter : delayedHigh) filter = {};
        muteVoices();
        pos = filled = previousChannels = cooldown = hold = 0;
        strength = depth = duck = 0;
    }

    unsigned ms(float value) const noexcept { return unsigned(rate * value * .001f); }

    void schedule(Event next) noexcept {
        Event* last = &events[0];
        for (auto& e : events) {
            if (e.level == 0) {
                e = next;
                return;
            }
            if (e.wait > last->wait) last = &e;
        }
        // If saturated, favor immediate masking over a distant extra click.
        if (next.wait < last->wait) *last = next;
    }

    void tap(unsigned wait, float level, int profile, Accent accent = {}) noexcept {
        auto& r = accent.pitch ? guardRng : rng;
        const bool hard = code || profile == 1 || (profile != 2 && r.next() % 2 == 0);
        schedule({wait, level, hard, false, code, accent});
        // The recordings already contain the key's mechanical rebound.
        if (r.range(0, 1) < .26f)
            schedule({wait + ms(r.range(2.3f, 7.f)), level * r.range(.12f, .32f), hard, true, code, accent});
        if (r.range(0, 1) < .64f)
            schedule({wait + ms(r.range(39, 123)), level * r.range(.26f, .67f), hard, true, code, accent});
    }

    void mask(float peak, const Settings& settings) noexcept {
        ++stats.detections;
        cooldown = ms(22);
        hold = ms(rng.range(10, 18));
        depth = rng.range(.66f, .84f);
        if (settings.quiet) return;
        const int profile = settings.profile;
        const float level = std::clamp(peak * 1.52f, .009f, .39f);
        const unsigned lead = delay - context * hop;
        const unsigned advance = ms(rng.range(.58f, 1.32f));
        tap(lead - std::min(lead, advance), level * rng.range(.91f, 1.36f), profile);
        // Add a new tap in the gap only if the typist leaves one. The onset
        // above always fires, even in dense runs of key presses and releases.
        extraWait = 0;
        if (rng.range(0, 1) < .72f) {
            const float gap = rng.range(0, 1) < .24f ? rng.range(55, 78) : rng.range(82, 158);
            extraWait = ms(gap);
            extraLevel = level * rng.range(.58f, 1.05f);
        }
    }

    void guard(int profile) noexcept {
        // Independent rhythm. No detector counts or input timing enter it.
        auto& g = group;
        auto& r = guardRng;
        if (!g.wait) g.wait = ms(r.range(75, 440));
        if (--g.wait) return;
        if (!g.left) {
            g.left = 2 + r.next() % 5;
            g.tempo = r.range(98, 176);
            g.level = r.range(.025f, .047f);
            g.center = r.range(.91f, 1.07f);
            g.preset = r.next() % 2 ? 1 : 2;
            g.repeat = false;
        }
        const bool wide = g.left == 1 && !g.repeat && r.range(0, 1) < .48f;
        if (!g.repeat)
            g.pitch = g.center * (wide ? .72f : .88f + .12f * float(r.next() % 3));
        const float level = g.level * r.range(.84f, 1.16f) * (g.repeat ? .8f : 1.f);
        tap(0, level, profile ? profile : g.preset, {g.pitch, wide});
        if (--g.left) {
            g.repeat = !g.repeat && r.range(0, 1) < .16f;
            g.tempo = std::clamp(g.tempo + r.range(-10, 12), 90.f, 184.f);
            g.wait = ms(g.tempo * (g.repeat ? r.range(.55f, .7f) : r.range(.9f, 1.1f)));
        } else {
            g.wait = ms(r.range(0, 1) < .4f ? r.range(320, 560) : r.range(1250, 2050));
        }
    }

    void play(float* mix, unsigned channels) noexcept {
        for (auto& e : events) {
            if (e.level == 0) continue;
            if (e.wait) { --e.wait; continue; }
            Voice* voice = &voices[0];
            for (auto& v : voices) {
                if (v.remaining < voice->remaining) voice = &v;
                if (!voice->remaining) break;
            }
            voice->start(rate, channels, e, rng);
            ++stats.decoys;
            e.level = 0;
        }
        for (auto& v : voices)
            if (v.remaining) v.add(mix, channels, rng);
    }

    void process(float* const* data, unsigned channels, unsigned frames,
                 const Settings& settings) noexcept {
        stats.inputPeak = stats.outputPeak = 0;
        if (!data || !channels || channels > maxChannels || !frames) return;
        const float target = unit(settings.strength);
        code = validTone(settings.toneCode) ? settings.toneCode : 0;
        const bool allowSoft = code && (code / 100) % 100 <= 28;
        const float sensitivity = unit(settings.sensitivity);
        const float threshold = 4.e-5f * std::exp(-8.5f * sensitivity);
        if (previousChannels != channels || target == 0) clear();
        if (settings.quiet) muteVoices();
        if (!settings.guard) group = {};
        if (!previousChannels) strength = target;
        if (strength != 0) previousChannels = channels;
        for (unsigned i = 0; i < frames; ++i) {
            float delayed[maxChannels]{};
            for (unsigned c = 0; c < channels; ++c) {
                const float raw = data[c][i];
                const float input = std::isfinite(raw) ? raw : 0.f;
                stats.inputPeak = std::max(stats.inputPeak, std::abs(input));
                if (strength == 0) { data[c][i] = input; continue; }
                const float safe = std::clamp(input, -8.f, 8.f);
                detector.feed(c, safe, lower, upper);
                if (filled == delay) delayed[c] = buffer[c][pos];
                buffer[c][pos] = safe;
            }
            if (strength == 0) { stats.outputPeak = stats.inputPeak; continue; }
            if (strength != target) {
                strength += (target - strength) * smoothing;
                if (std::abs(strength - target) < .00002f) strength = target;
            }
            if (filled < delay) ++filled;
            if (++pos == delay) pos = 0;
            if (cooldown) --cooldown;
            if (++detector.samples == hop) {
                const float peak = detector.score(channels, threshold, sensitivity, allowSoft);
                if (peak > 0 && !cooldown) mask(peak, settings);
            }
            float mix[maxChannels]{};
            if (!settings.quiet) {
                if (extraWait && --extraWait == 0) tap(0, extraLevel, settings.profile);
                if (settings.guard) guard(settings.profile);
                play(mix, channels);
                if (settings.lfeChannel < channels) mix[settings.lfeChannel] = 0;
            }
            if (hold) {
                duck += (1.f - duck) * attack;
                --hold;
            } else {
                duck -= duck * recovery;
                if (duck < .000001f) duck = 0;
            }
            const float amount = depth * strength * duck;
            for (unsigned c = 0; c < channels; ++c) {
                // Keep more of the lower vocal register during a transient.
                const float high = delayedHigh[c].step(delayed[c], lower);
                const float reduction = amount * (.36f * delayed[c] + .64f * high);
                const float out = limit(delayed[c] - reduction + mix[c] * strength);
                data[c][i] = out;
                stats.outputPeak = std::max(stats.outputPeak, std::abs(out));
            }
        }
    }
};

Processor::Processor(unsigned rate, std::uint64_t seed)
    : impl_(std::make_unique<Impl>(rate, seed)) {}
Processor::~Processor() = default;
void Processor::reset() noexcept { impl_->reset(); }
void Processor::discontinuity() noexcept { impl_->discontinuity(); }
void Processor::process(float* const* data, unsigned channels, unsigned frames,
                        const Settings& settings) noexcept {
    impl_->process(data, channels, frames, settings);
}
Metrics Processor::metrics() const noexcept { return impl_->stats; }
unsigned Processor::latencyFrames() const noexcept { return impl_->delay; }
} // namespace keyveil
