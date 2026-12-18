// SPDX-License-Identifier: MIT
#include "KeyVeil.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

using keyveil::Processor;
using keyveil::Settings;
using keyveil::Calibrator;
using Samples = std::vector<float>;
using Audio = std::vector<Samples>;
namespace {
constexpr double tau = 6.283185307179586;
void require(bool value, const char* message) {
    if (!value) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

void run(Processor& p, Audio& a, const Settings& s, unsigned block,
         std::vector<unsigned>* hits = nullptr) {
    for (unsigned i = 0; i < a.front().size(); i += block) {
        float* ptrs[8]{};
        for (unsigned c = 0; c < a.size(); ++c)
            ptrs[c] = a[c].data() + i;
        const auto before = hits ? p.metrics().detections : 0;
        p.process(ptrs, unsigned(a.size()), std::min(block, unsigned(a[0].size()) - i), s);
        if (hits && p.metrics().detections > before) hits->push_back(i);
    }
}

double energy(const Samples& a) {
    double sum = 0;
    for (auto x : a) sum += double(x) * x;
    return sum;
}

void bounded(const Audio& a) {
    for (const auto& channel : a)
        for (auto x : channel) require(std::isfinite(x) && std::abs(x) <= .981f, "output range");
}

Samples ambient(unsigned rate, float level, bool speech) {
    std::minstd_rand rng(2026);
    Samples wave(rate * 2);
    for (unsigned i = 0; i < wave.size(); ++i) {
        const double t = i / double(rate);
        const double f = tau * 163 * t + std::sin(11 * t);
        const double envelope = .55 - .45 * std::cos(tau * 4.65 * t);
        double v = 0;
        if (speech) {
            v = envelope * (.098 * std::sin(f) + .046 * std::sin(3 * f) +
                .019 * std::sin(6 * f) + .004 * std::sin(11 * f) + .0025 * std::sin(19 * f));
        }
        wave[i] = float(v + level * (double(rng()) / rng.max() - .5));
    }
    return wave;
}

// A separate test signal model: a short broadband contact, followed by
// a pair of decaying sinusoids. No synthesis code shared with the processor.
unsigned onset(unsigned rate, int j) { return unsigned((.16 + .16217 * j) * rate); }

void taps(Samples& wave, unsigned rate, double level) {
    std::minstd_rand rng(12);
    for (int j = 0; j < 10; ++j) {
        const unsigned offset = onset(rate, j);
        for (unsigned i = 0; i < rate / 30; ++i) {
            const double t = i / double(rate);
            const double contact = (double(rng()) / rng.max() - .5) * 1.1 * std::exp(-640 * t);
            const double ring = std::sin(tau * (2120 + j * 265) * t) * std::exp(-205 * t);
            const double body = std::sin(tau * (710 + j * 40) * t) * std::exp(-155 * t);
            wave[offset + i] += float(level * (contact + .57 * ring + .50 * body));
        }
    }
}

void checkHits(const std::vector<unsigned>& hits, unsigned rate) {
    require(hits.size() == 10, "one detection per contact");
    for (int j = 0; j < 10; ++j) {
        const unsigned start = onset(rate, j);
        require(hits[j] >= start && hits[j] < start + rate / 150, "onset detection timing");
    }
}

Samples material(unsigned rate, bool bright) {
    Samples x(rate * 2);
    std::minstd_rand rng(701);
    for (int j = 0; j < 10; ++j) {
        for (unsigned i = 0; i < rate / 20; ++i) {
            const double t = i / double(rate);
            const double noise = double(rng()) / rng.max() - .5;
            const double damp = bright ? 450 : 150;
            const double mixed = .55 * std::sin(tau * (bright ? 4600 : 1450) * t) * std::exp(-damp*t) +
                .27 * std::sin(tau * (bright ? 2700 : 2350) * t) * std::exp(-360*t) +
                .34 * std::sin(tau * (bright ? 1300 : 640) * t) * std::exp(-damp*t) +
                (bright ? .7 : .21) * noise * std::exp(-960*t);
            x[onset(rate, j) + i] = float(.1 * mixed);
        }
    }
    return x;
}

double brightness(const Samples& x) {
    double change = 0;
    for (size_t i = 1; i < x.size(); ++i) {
        const double delta = x[i] - x[i-1];
        change += delta * delta;
    }
    return change / energy(x);
}

void calibration(unsigned rate) {
    const auto hard = material(rate, true), soft = material(rate, false);
    auto analyze = [rate](const Samples& x, unsigned block) {
        Calibrator a(rate);
        for (unsigned i = 0; i < x.size(); i += block) {
            const float* src = x.data() + i;
            a.process(&src, 1, std::min(unsigned(x.size()) - i, block));
        }
        return a.toneCode();
    };
    const auto bright = analyze(hard, 113), mellow = analyze(soft, 277);
    require(keyveil::validTone(bright) && keyveil::validTone(mellow), "calibrate two timbres");
    require(bright == analyze(hard, 2 * rate), "calibration block independence");
    require(bright / 10000 > mellow / 10000 + 15 &&
        (bright / 100) % 100 > (mellow / 100) % 100 + 20 &&
        bright % 100 + 10 < mellow % 100, "pitch, brightness, decay");
    require(!analyze(Samples(rate), 127) && !analyze(ambient(rate, .008f, false), 73) &&
        !analyze(ambient(rate, 0, true), 117), "insufficient calibration material");
    Calibrator a(rate);
    const float* channels[2] = {hard.data(), hard.data()};
    a.process(channels, 2, onset(rate, 5));
    require(a.count() == 5 && !a.toneCode(), "five hits do not calibrate");
    auto guard = [rate](unsigned code, int profile) {
        Audio out(1, Samples(rate * 2));
        Processor p(rate, 500);
        run(p, out, Settings{.58f, .65f, profile, true, code}, 137);
        bounded(out);
        return out.front();
    };
    const auto first = guard(bright, 0), second = guard(mellow, 0);
    require(first == guard(bright, 2) && second == guard(mellow, 1), "code overrides profile");
    require(guard(0, 2) == guard(990099, 2), "invalid tone uses preset");
    const double ratio = brightness(first) / brightness(second);
    std::printf("  learned bright=%u soft=%u, synthesized difference energy ratio %.2f\n",
        bright, mellow, ratio);
    require(ratio > 1.25, "distinct synthetic spectra");
    Processor p(rate, 901);
    Audio calibrated{soft};
    run(p, calibrated, Settings{.64f, .65f, 0, false, mellow}, 113);
    require(p.metrics().detections >= 6, "soft tone permits muted contacts");
    p.reset();
    Audio attenuated{hard};
    run(p, attenuated, Settings{.58f, .65f, 0, true, bright, true}, 71);
    require(p.metrics().detections == 10 && !p.metrics().decoys, "quiet mode counters");
    require(energy(attenuated[0]) < .7 * energy(hard), "quiet mode attenuation");
    p.reset();
    Audio isolated(1, Samples(rate / 100));
    isolated[0][0] = .33f;
    run(p, isolated, {}, 41);
    require(p.metrics().decoys > 0, "pending click before quiet");
    auto before = p.metrics().decoys;
    Audio muted(1, Samples(rate));
    run(p, muted, Settings{.58f, .65f, 0, true, 0, true}, 71);
    require(before == p.metrics().decoys && energy(muted[0]) < .000001, "clear pending voices");
}

void timing(unsigned rate) {
    std::vector<double> starts;
    constexpr unsigned trials = 128;
    const auto strike = material(rate, true);
    for (unsigned seed = 1; seed <= trials; ++seed) {
        const unsigned start = rate / 200 + (seed * 17) % (rate / 2000);
        Audio data(1, Samples(rate / 50));
        std::copy_n(strike.begin() + onset(rate, 0), rate / 100, data[0].begin() + start);
        Processor p(rate, seed);
        const unsigned contact = start + p.latencyFrames();
        run(p, data, Settings{.58f, .65f, int(seed % 3), false, seed % 4 ? 0u : 291768u}, 63);
        require(p.metrics().detections == 1 && p.metrics().decoys, "isolated transient");
        const auto detected = std::find_if(data[0].begin(), data[0].end(),
            [](float x) { return std::abs(x) >= .0001f; });
        const auto frame = unsigned(detected - data[0].begin());
        require(frame < contact, "synthetic onset precedes actual contact");
        starts.push_back(1000. * (double(frame) - contact) / rate);
    }
    std::sort(starts.begin(), starts.end());
    std::printf("  synthetic onset ms vs delayed contact, n=%u min=%.3f median=%.3f max=%.3f\n",
        trials, starts.front(), starts[trials / 2], starts.back());
}

void check(unsigned rate) {
    Settings active;
    Processor p(rate, 1);
    const unsigned latency = p.latencyFrames();
    require(latency == unsigned(std::round(.006 * rate)), "delay in frames");
    Audio silence(1, Samples(rate));
    run(p, silence, active, 127);
    require(energy(silence[0]) == 0 && p.metrics().decoys == 0 && !p.metrics().detections, "silence");

    const auto clean = ambient(rate, 0, true);
    Audio voice{clean};
    run(p, voice, active, 101);
    require(!p.metrics().detections, "synthetic voiced signal");
    require(std::equal(voice[0].begin() + latency, voice[0].end(), clean.begin()), "delay alignment");

    p.reset();
    Audio noisy{ambient(rate, .003f, false)};
    run(p, noisy, active, 512);
    const auto noiseCount = p.metrics().detections;
    p.reset();
    Audio plain{ambient(rate, .0008f, false)};
    taps(plain[0], rate, .055);
    std::vector<unsigned> hits;
    run(p, plain, active, rate / 1000, &hits);
    checkHits(hits, rate);
    auto plainCount = p.metrics().detections;

    p.reset();
    auto signal = ambient(rate, .002f, true);
    taps(signal, rate, .045);
    const Audio original{signal, signal};
    auto stereo = original;
    hits.clear();
    run(p, stereo, active, rate / 1000, &hits);
    checkHits(hits, rate);
    auto count = p.metrics();
    bounded(stereo);
    std::printf("%6u Hz delay=%u frames, noise=%llu, taps=%llu/10, taps+voice=%llu/10, decoys=%llu\n",
        rate, latency, noiseCount, plainCount, count.detections, count.decoys);
    require(noiseCount <= 1, "stationary noise");
    require(plainCount == 10 && count.detections == 10, "no extra detections");
    require(count.decoys > count.detections, "extra events");
    require(stereo[0] != stereo[1], "stereo texture");
    const auto first = onset(rate, 0) + latency;
    double diff = 0;
    for (unsigned i = first; i < first + rate / 500; ++i)
        diff += std::abs(stereo[0][i] - signal[i - latency]);
    require(diff > .03, "onset overlap");
    p.reset();
    require(p.metrics().decoys == 0 && p.metrics().detections == 0 && !p.metrics().inputPeak, "reset");
    auto other = original;
    run(p, other, active, rate == 48000 ? 1 : 2222);
    require(stereo == other && count.decoys == p.metrics().decoys, "seeded reset and block invariance");
    Processor q(rate, 2);
    other = original;
    run(q, other, active, 137);
    require(stereo != other, "seed variation");
    Settings bypass{1, 0, 1, true};
    other = original;
    run(p, other, bypass, rate * 2);
    require(other == original && p.metrics().inputPeak == p.metrics().outputPeak, "exact bypass");
    require(p.metrics().decoys == count.decoys, "bypass counter");
    run(p, silence, active, 223);
    require(!energy(silence[0]), "no stale samples after bypass");
    Settings guard = active;
    guard.guard = true;
    p.reset();
    run(p, silence, guard, 13);
    require(energy(silence[0]) > 0 && !p.metrics().detections && p.metrics().decoys, "guard");
    bounded(silence);
    guard.profile = 1;
    Audio hard(1, Samples(rate));
    p.reset();
    run(p, hard, guard, 29);
    guard.profile = 2;
    Audio soft(1, Samples(rate));
    p.reset();
    run(p, soft, guard, 29);
    require(soft != hard && energy(soft[0]) > 0 && energy(hard[0]) > 0, "profiles");

    Audio quiet{Samples(rate * 2)};
    taps(quiet[0], rate, .002);
    auto quietCopy = quiet;
    p.reset();
    run(p, quiet, Settings{0, 1}, 480);
    const auto low = p.metrics().detections;
    p.reset();
    run(p, quietCopy, Settings{1, 1}, 480);
    require(!low && p.metrics().detections >= 9, "sensitivity");

    Audio bad(8, Samples(rate / 5, 7.f));
    for (auto& channel : bad) {
        channel[0] = std::numeric_limits<float>::infinity();
        channel[8] = std::numeric_limits<float>::quiet_NaN();
        channel[76] = -std::numeric_limits<float>::max();
        channel[90] = std::numeric_limits<float>::denorm_min();
    }
    run(p, bad, Settings{1, 1, 0, true}, 7);
    bounded(bad);
    require(p.metrics().inputPeak == 7.f && p.metrics().outputPeak > .9f, "block peaks");

    // A close double contact belongs to one event. Opposite polarity
    // channels must not cancel in the detector.
    p.reset();
    Audio impulses(2, Samples(rate / 5));
    for (unsigned t : {10u, 15u, 75u}) {
        impulses[0][t * rate / 1000] = .43f;
        impulses[1][t * rate / 1000] = -.43f;
    }
    run(p, impulses, active, 41);
    require(p.metrics().detections == 2, "retrigger and polarity");
}

void periodicRegression() {
    constexpr unsigned rate = 48000;
    Audio voiced(1, Samples(2 * rate));
    for (unsigned i = 0; i < voiced[0].size(); ++i) {
        const double t = 24 + i / double(rate);
        const double phase = std::fmod(t, .25);
        const double f = tau * (162 * t + .25 * std::cos(t * 4));
        double v = 0;
        for (int j = 1; j < 42; ++j)
            v += std::sin(f * j + 1.4 * std::sin(j * 3.14) * t) / std::pow(j, 1.4);
        voiced[0][i] = float(.12 * v * std::clamp(std::min(phase, .18 - phase) * 80., 0., 1.));
    }
    Processor p(rate, 401);
    run(p, voiced, Settings{}, 122);
    require(!p.metrics().detections, "repeating bright harmonics");
}

void guardRegression() {
    constexpr unsigned rate = 48000;
    Settings guard;
    guard.guard = true;
    Processor p(rate, 81039);
    Audio render(1, Samples(rate * 30));
    unsigned shortGap = 0, pause = 0, longPause = 0, previous = 0;
    // Include the scheduled releases. Only use the engine's event counter.
    for (unsigned ms = 0; ms < 30000; ++ms) {
        const auto before = p.metrics().decoys;
        float* frame = render[0].data() + ms * 48;
        p.process(&frame, 1, 48, guard);
        if (p.metrics().decoys == before) continue;
        const unsigned gap = ms - previous;
        if (previous) {
            if (gap >= 45 && gap <= 180) ++shortGap;
            if (gap >= 230 && gap <= 560) ++pause;
            if (gap >= 1000) ++longPause;
        }
        previous = ms;
    }
    require(shortGap > 10 && pause >= 2 && longPause >= 2, "guard groups and breaks");
    require(!p.metrics().detections, "guard does not trigger itself");
    p.reset();
    Audio other(1, Samples(render[0].size()));
    run(p, other, guard, 997);
    require(other == render, "guard cadence independent of host block size");
    p.discontinuity();
    Audio after(1, Samples(rate));
    run(p, after, guard, 997);
    require(!std::equal(after[0].begin(), after[0].end(), render[0].begin()), "guard PRNG continuity");
}

void paddedChannels() {
    constexpr unsigned rate = 48000;
    for (double level : {.002, .003}) {
        Samples source(2 * rate);
        taps(source, rate, level);
        std::uint64_t baseline = 0;
        for (unsigned channels : {1u, 2u, 6u, 8u}) {
            Audio x(channels, Samples(source.size()));
            x[0] = source;
            Processor p(rate, 67);
            Settings s;
            s.lfeChannel = 3;
            run(p, x, s, 311);
            if (channels == 1) baseline = p.metrics().detections;
            require(baseline > 0 && baseline == p.metrics().detections, "silent planes do not dilute taps");
            if (channels >= 6) require(energy(x[3]) == 0, "no generated sound on silent LFE");
        }
        std::printf("Padded inputs: level %.3f, %llu detections with 1, 2, 6 and 8 channels\n",
            level, baseline);
    }
    Settings guard;
    guard.guard = true;
    guard.lfeChannel = 3;
    Audio bass(6, Samples(rate));
    for (unsigned i = 0; i < rate; ++i) bass[3][i] = float(.12 * std::sin(tau * 60 * i / rate));
    const Samples original = bass[3];
    Processor p(rate, 13);
    run(p, bass, guard, 131);
    require(energy(bass[0]) > 0 && !p.metrics().detections, "guard active with bass");
    require(std::equal(bass[3].begin() + 288, bass[3].end(), original.begin()), "delayed LFE");
}

void transitions() {
    Processor p(48000, 671);
    Audio lead(1, Samples(480, .015f));
    lead[0][0] = .28f;
    run(p, lead, {}, 60);
    const auto stats = p.metrics();
    require(stats.detections && stats.decoys && stats.inputPeak > 0, "events before interruption");
    p.discontinuity();
    const auto retained = p.metrics();
    require(retained.detections == stats.detections && retained.decoys == stats.decoys &&
        retained.inputPeak == stats.inputPeak && retained.outputPeak == stats.outputPeak, "retain counters");
    Audio silence(1, Samples(48000));
    run(p, silence, {}, 43);
    require(!energy(silence[0]) && p.metrics().decoys == stats.decoys, "no stale audio after gap");

    // Compare with an unchanged control during a nonzero strength adjustment.
    Audio click(1, Samples(360));
    click[0][0] = .45f;
    auto control = click;
    p.reset();
    Processor q(48000, 671);
    run(p, click, {}, 60);
    run(q, control, {}, 60);
    Audio a(1, Samples(576)), b = a;
    run(p, a, Settings{.58f, .01f}, 48);
    run(q, b, {}, 48);
    require(std::abs(b[0][0]) > .00001f && std::abs(a[0][0] - b[0][0]) <
            .02f * std::abs(b[0][0]), "nonzero adjustment starts smoothly");
    require(energy(a[0]) < energy(b[0]), "new strength takes effect");
}

void mechanicalContacts() {
    // Exercise low-rate decimation, high-rate interpolation and short/long
    // timbres at both boundaries of the user code. No input audio is present.
    for (unsigned rate : {16000u, 22050u, 24000u, 32000u, 48000u, 192000u}) {
        for (unsigned code : {101010u, 999999u}) {
            Processor p(rate, 8195);
            Settings s{.58f, 1.f, 0, true, code};
            Audio first(1, Samples(2 * rate)), second = first;
            run(p, first, s, 43);
            bounded(first);
            require(energy(first.front()) > 0 && p.metrics().decoys > 1, "active mechanical bank");
            p.reset();
            run(p, second, s, 1024);
            require(first == second, "pitch and interpolation independent of host blocks");
        }
    }

    // Every hit is closer than the earliest optional gap tap. No delayed
    // sequence of filler taps should build up behind a dense run.
    constexpr unsigned rate = 48000, gap = rate / 25;
    const auto tap = material(rate, true);
    Audio fast(1, Samples(32 * gap));
    for (unsigned i = 0; i < 32; ++i)
        std::copy_n(tap.begin() + onset(rate, 0), rate / 100, fast[0].begin() + i * gap + 500);
    Processor p(rate, 556);
    run(p, fast, Settings{}, 79);
    const auto m = p.metrics();
    require(m.detections == 32 && m.decoys >= 32 && m.decoys <= 96, "dense typing cadence");
    Audio silence(1, Samples(rate));
    run(p, silence, Settings{}, 101);
    require(p.metrics().decoys - m.decoys <= 6, "bounded key returns and final gap tap");
    require(std::all_of(silence[0].begin() + rate / 2, silence[0].end(),
        [](float x) { return x == 0; }), "mechanical contacts finish cleanly");
}

void benchmark(unsigned rate, unsigned channels) {
    auto signal = ambient(rate, .002f, true);
    taps(signal, rate, .050);
    const Audio input(channels, signal);
    Audio data = input;
    Processor p(rate, 7);
    double total = 0;
    for (int i = 0; i < 5; ++i) {
        data = input;
        const auto t = std::chrono::steady_clock::now();
        run(p, data, Settings{.58f, .65f, 0, true}, 256);
        total += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
        bounded(data);
    }
    std::printf("Benchmark %6u Hz %u ch, 10 s audio, guard on: %.2f ms elapsed (%.3f%% real time)\n",
        rate, channels, total * 1000, total * 10);
}
} // namespace

int main() {
    require(keyveil::validTone(101010) && keyveil::validTone(999999), "valid boundaries");
    for (unsigned invalid : {0u, 99999u, 1000000u, 989909u, 910987u, 0xffffffffu})
        require(!keyveil::validTone(invalid), "reject invalid tone");
    periodicRegression();
    guardRegression();
    mechanicalContacts();
    paddedChannels();
    transitions();
    for (unsigned rate : {16000u, 22050u, 44100u, 48000u, 96000u, 192000u}) {
        check(rate);
        calibration(rate);
        timing(rate);
    }
    benchmark(48000, 1);
    benchmark(48000, 2);
    benchmark(192000, 8);
    std::puts("All KeyVeil engine tests passed.");
}
