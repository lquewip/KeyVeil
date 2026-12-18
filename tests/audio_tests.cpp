// SPDX-License-Identifier: MIT
#include "../audio/AudioApi.h"
#include "../audio/AudioStream.h"
#include "../audio/AudioCapture.h"
#include "../audio/Preview.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <thread>

using namespace keyveil::audio;

namespace {
void require(bool ok, const char* test) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", test);
        std::exit(1);
    }
}

WAVEFORMATEX wave(unsigned rate, WORD channels, WORD bits, bool floating) {
    const WORD stride = static_cast<WORD>(channels * bits / 8);
    return {static_cast<WORD>(floating ? WAVE_FORMAT_IEEE_FLOAT : WAVE_FORMAT_PCM),
            channels, rate, rate * stride, stride, bits, 0};
}

Format format(unsigned rate, WORD channels, WORD bits = 32, bool floating = true) {
    Format f;
    require(f.parse(wave(rate, channels, bits, floating)), "valid PCM format");
    return f;
}

void samples() {
    BYTE bytes[128]{};
    float l[3]{}, r[3]{};
    for (auto bits : {8, 16, 24, 32}) {
        auto f = format(44100, 2, static_cast<WORD>(bits), false);
        f.pack(bytes, {1.2f, -1.5f});
        f.pack(bytes + f.stride, {-.625f, .375f});
        f.pack(bytes + 2 * f.stride, {NAN, INFINITY});
        f.unpack(bytes, l, r, 3);
        require(l[0] >= .992f && l[0] <= 1.f && r[0] == -1.f, "PCM saturation");
        require(l[1] == -.625f && r[1] == .375f, "PCM sign and channel ordering");
        require(l[2] == 0 && r[2] == 0, "non-finite PCM");
        f.unpack(nullptr, l, r, 3);
        require(l[0] == 0 && r[0] == 0 && l[1] == 0 && r[1] == 0, "silent packet");
    }
    Format f = format(192000, 1);
    f.pack(bytes, {.125f, .625f});
    f.unpack(bytes, l, r, 1);
    require(l[0] == .375f && r[0] == l[0], "mono mix");
    const float invalid[3]{NAN, INFINITY, -INFINITY};
    f.unpack(reinterpret_cast<const BYTE*>(invalid), l, r, 3);
    require(l[0] == 0 && l[1] == 0 && l[2] == 0, "sanitize floats");

    WAVEFORMATEXTENSIBLE ext{};
    ext.Format = wave(48000, 2, 32, false);
    ext.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    ext.Format.cbSize = sizeof(ext) - sizeof(ext.Format);
    ext.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    ext.Samples.wValidBitsPerSample = 24;
    require(f.parse(ext.Format), "24 valid bits in 32");
    f.pack(bytes, {1, -.5f});
    require(bytes[0] == 0 && bytes[1] == 255 && bytes[2] == 255 && bytes[3] == 127,
            "24-in-32 left aligned");
    ext.Samples.wValidBitsPerSample = 33;
    require(!f.parse(ext.Format), "invalid valid bits");
    ext.Format.cbSize = 0;
    require(!f.parse(ext.Format), "short extensible header");
    ext.Format = wave(48000, 6, 32, true);
    ext.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    ext.Format.cbSize = sizeof(ext) - sizeof(ext.Format);
    ext.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    ext.Samples.wValidBitsPerSample = 32;
    ext.dwChannelMask = KSAUDIO_SPEAKER_5POINT1;
    require(f.parse(ext.Format), "5.1 float");
    const float array[6]{.5f, .5f, .5f, -1.f, .5f, .5f};
    f.unpack(reinterpret_cast<const BYTE*>(array), l, r, 1);
    require(l[0] == .5f && r[0] == .5f, "LFE excluded");
    std::memset(bytes, 0xaa, sizeof(bytes));
    f.pack(bytes, {.25f, .25f});
    for (unsigned i = 8; i < 24; ++i) require(!bytes[i], "rear channels silent");
    auto bad = wave(48000, 2, 32, true);
    --bad.nBlockAlign;
    require(!f.parse(bad) && !f.parse(wave(1000, 1, 16, false)) &&
            !f.parse(wave(48000, 0, 32, false)), "reject unsupported formats");
}

void queueEdges() {
    const auto out = format(48000, 2);
    Stream stream(48000, 480, out);
    std::vector<float> input(4800, .75f), output(960, 1.f);
    auto data = reinterpret_cast<BYTE*>(output.data());
    stream.pull(data, 480, 1);
    require(!stream.underruns && output.front() == 0 && output.back() == 0, "warmup silence");
    stream.push(input.data(), input.data(), 4800);
    require(stream.overruns == 1 && stream.queued() <= 2 * stream.target(), "trim stale samples");
    stream.pull(data, 480, .5f);
    require(std::abs(output.back() - .375f) < .001f, "monitor gain");
    for (int i = 0; i < 10; ++i) stream.pull(data, 480, 1);
    require(stream.underruns == 1 && output.front() == 0 && output.back() == 0, "silence on starvation");
    stream.push(input.data(), input.data(), 1440);
    stream.pull(data, 480, 1);
    require(std::abs(output.back() - .75f) < .001f, "rebuffer after starvation");

    Stream slow(48000, 480, out, 4800);
    std::vector<float> wide(9600);
    slow.push(input.data(), input.data(), 4800);
    slow.push(input.data(), input.data(), 960);
    slow.pull(reinterpret_cast<BYTE*>(wide.data()), 4800, 1);
    require(!slow.overruns && std::abs(wide.back() - .75f) < .001f, "long output period");
    slow.push(input.data(), input.data(), 4800);
    slow.push(input.data(), input.data(), 960);
    slow.pull(reinterpret_cast<BYTE*>(wide.data()), 4800, 1);
    require(slow.overruns == 1 && !slow.underruns && slow.queued() >= slow.target() &&
            std::abs(wide.back() - .75f) < .001f, "full long pull after queue trim");
}

void monitorRamp() {
    Stream monitor(48000, 480, format(48000, 1));
    float input[1440], output[480];
    std::fill_n(input, 1440, .75f);
    monitor.push(input, input, 1440);
    monitor.pull(reinterpret_cast<BYTE*>(output), 480, 1);
    float previous = output[479];
    for (float gain : {0.f, 1.f, .25f}) {
        monitor.push(input, input, 480);
        for (unsigned i = 0; i < 480; i += 80)
            monitor.pull(reinterpret_cast<BYTE*>(output + i), 80, gain);
        for (const float sample : output) {
            require(std::abs(sample - previous) < .005f, "no monitor gain jump");
            previous = sample;
        }
        require(std::abs(previous - gain * .75f) < .0001f, "monitor reaches target");
    }
}

// At 48 kHz the first contact begins 20 ms before the simulated gap.
std::vector<float> contacts() {
    std::vector<float> signal(3 * 48000);
    std::minstd_rand rng(12);
    for (unsigned start = 13440; start < 134400; start += 9600) {
        for (unsigned i = 0; i < 1600; ++i) {
            const double t = i / 48000.;
            const double noise = (double(rng()) / rng.max() - .5) * std::exp(-640 * t);
            const double ring = std::sin(6.28318530718 * 2300 * t) * std::exp(-205 * t);
            signal[start + i] = static_cast<float>(.15 * noise + .08 * ring);
        }
    }
    return signal;
}

void gapRecovery() {
    keyveil::Processor processor(48000, 123);
    keyveil::Settings settings;
    Stream main(48000, 480, format(48000, 1), 960);
    Stream monitor(48000, 480, format(32000, 1), 640);
    PathLatency path(48000, 480, 48000);
    float block[480], output[480], preview[320];
    float* mono = block;
    const auto render = [&]() {
        processor.process(&mono, 1, 480, settings);
        main.push(block, block, 480);
        monitor.push(block, block, 480);
        main.pull(reinterpret_cast<BYTE*>(output), 480, 1);
        monitor.pull(reinterpret_cast<BYTE*>(preview), 320, .5f);
    };
    // The last impulse is still in the DSP delay. A recent synthetic tap
    // leaves active voices and audio in both independent resampler queues.
    const auto phrase = contacts();
    for (unsigned i = 0; i < 30; ++i) {
        std::copy_n(phrase.data() + i * 480, 480, block);
        if (i == 29) block[479] = 1.f;
        render();
    }
    const auto before = processor.metrics();
    require(before.detections && before.decoys && main.playing() && monitor.playing(),
            "active streams before capture gap");
    path.received(10000000, 480);
    path.submitted(1100, 720, 288, 960, 480);
    discontinuity(processor, main, &monitor, path);
    require(!main.playing() && !monitor.playing() && main.queued() == 0 && monitor.queued() == 0,
            "both render queues reset");
    require(path.submitted(1100, 720, 288, 960, 480) == 46, "reset stale packet and latency");
    for (unsigned i = 0; i < 40; ++i) {
        std::fill_n(block, 480, 0.f);
        render();
        for (float value : block) require(value == 0, "silent DSP after gap");
        for (float value : output) require(value == 0, "silent primary after gap");
        for (float value : preview) require(value == 0, "silent monitor after gap");
    }
    const auto after = processor.metrics();
    require(before.detections == after.detections && before.decoys == after.decoys,
            "cumulative metrics preserved");
    require(main.playing() && monitor.playing() && !main.underruns && !monitor.underruns,
            "both render queues reprime");
    discontinuity(processor, main, nullptr, path);
    require(!main.playing(), "reprime without monitor");
}

// Independent clocks, 10 ms capture packets, 5 ms render packets. No actual
// device is opened. Jitter alternates around packet boundaries.
void drift(unsigned from, unsigned to, int ppm) {
    const auto out = format(to, 1);
    Stream stream(from, from / 100, out);
    std::vector<float> input(from / 100, .25f), rendered(to / 200);
    double next = 0;
    for (unsigned tick = 0; tick < 120 * 200; ++tick) {
        const double now = tick * .005 + ((tick % 3) - 1.0) * .0007;
        while (next <= now) {
            stream.push(input.data(), input.data(), static_cast<unsigned>(input.size()));
            next += .01 / (1 + ppm * 1.e-6);
        }
        stream.pull(reinterpret_cast<BYTE*>(rendered.data()), static_cast<unsigned>(rendered.size()), 1);
        if (tick > 12) require(std::abs(rendered.back() - .25f) < .0001f, "continuous DC");
    }
    std::printf("clock %u -> %u @ %+d ppm, %.1f ms queued, %llu / %llu glitches\n",
                from, to, ppm, stream.queued() * 1000 / from, stream.underruns, stream.overruns);
    require(!stream.underruns && !stream.overruns && stream.queued() < .035 * from, "bounded drift");
}

double tone(double frequency) {
    Stream stream(96000, 960, format(16000, 1));
    float input[960], rendered[160];
    double energy = 0;
    for (unsigned b = 0; b < 100; ++b) {
        for (unsigned i = 0; i < 960; ++i)
            input[i] = static_cast<float>(.5 * std::sin(6.28318530718 * frequency * (b * 960 + i) / 96000));
        stream.push(input, input, 960);
        stream.pull(reinterpret_cast<BYTE*>(rendered), 160, 1);
        if (b > 9) for (float sample : rendered) energy += sample * sample;
    }
    return std::sqrt(energy / (90 * 160));
}

void previewRecording() {
    static constexpr std::int16_t pcm[] = {
#include "PreviewPcm.inc"
    };
    keyveil::Settings settings;
    settings.guard = true;
    constexpr auto seed = 20261218;
    const auto clip = keyveil::makePreview(48000, settings, seed);
    require(clip.size() == 288000, "native preview length");
    for (unsigned i = 0; i < 144000; ++i)
        require(clip[i] == pcm[i] / 32768.f, "native PCM reference unchanged");
    require(clip == keyveil::makePreview(48000, settings, seed), "repeatable seeded preview");
    const auto other = keyveil::makePreview(48000, settings, seed + 1);
    require(std::equal(clip.begin(), clip.begin() + 144000, other.begin()) && clip != other,
            "seed affects only masked section");
    std::vector<float> expected(clip.begin(), clip.begin() + 144000);
    float* mono = expected.data();
    keyveil::Processor dsp(48000, seed);
    dsp.process(&mono, 1, 144000, settings);
    for (unsigned i = 0; i < 480; ++i)
        expected[143999 - i] *= static_cast<float>(i) / 480.f;
    require(std::equal(expected.begin(), expected.end(), clip.begin() + 144000), "masked copy with fade");

    settings.strength = 0;
    for (unsigned rate : {16000u, 44100u, 48000u, 192000u}) {
        const auto dry = keyveil::makePreview(rate, settings, seed);
        require(dry.size() == rate * 6 && std::equal(dry.begin(), dry.begin() + rate * 3,
                dry.begin() + rate * 3), "exact bypass at playback rate");
        require(*std::max_element(dry.begin(), dry.end()) > .001f, "nonempty resampled recording");
    }
    for (unsigned rate : {15999u, 192001u}) {
        try {
            keyveil::makePreview(rate, settings);
            require(false, "unsupported preview rate");
        } catch (const std::invalid_argument&) {}
    }
}

void dualRender() {
    keyveil::Settings settings;
    const auto phrase = keyveil::makePreview(48000, settings);
    require(phrase.size() == 6 * 48000, "six-second preview");
    require(!std::equal(phrase.begin(), phrase.begin() + 144000, phrase.begin() + 144000),
            "example processing active");
    Stream main(48000, 480, format(44100, 2));
    const auto pcm = format(32000, 1, 16, false);
    Stream monitor(48000, 480, pcm);
    keyveil::Processor dsp(48000, 123);
    double mainEnergy = 0, monitorEnergy = 0;
    for (unsigned offset = 0; offset < 144000; offset += 480) {
        float block[480], rendered[882], left[320], right[320];
        BYTE bytes[640];
        std::copy_n(phrase.data() + offset, 480, block);
        float* mono = block;
        dsp.process(&mono, 1, 480, settings);
        main.push(block, block, 480);
        monitor.push(block, block, 480);
        main.pull(reinterpret_cast<BYTE*>(rendered), 441, 1);
        monitor.pull(bytes, 320, .25f);
        pcm.unpack(bytes, left, right, 320);
        for (unsigned i = 0; i < 882; i += 2) {
            require(rendered[i] == rendered[i + 1] && std::abs(rendered[i]) <= 1, "stereo mirror");
            mainEnergy += rendered[i] * rendered[i] / 441;
        }
        for (float sample : left) monitorEnergy += sample * sample / 320;
    }
    const double ratio = std::sqrt(monitorEnergy / mainEnergy);
    std::printf("A/B demo, dual simulation, gain %.4f\n", ratio);
    require(mainEnergy > 0 && ratio > .22 && ratio < .28, "dual outputs");
}

void calibration() {
    constexpr unsigned rate = 48000;
    const auto signal = contacts();
    CalibrationWindow window(rate);
    const float* data[2] = {signal.data(), signal.data()};
    require(!window.done(7999) && window.done(8000), "deadline without input");
    require(!window.consume(data, 2, 480) && !window.hits() && !window.code(), "silent calibration");
    require(window.consume(data, 2, rate * 3) > 0, "synthetic capture peak");
    std::printf("synthetic calibration: %u hits, code %06u\n", window.hits(), window.code());
    require(window.hits() >= 6 && keyveil::validTone(window.code()), "valid calibration result");
    window.consume(data, 1, rate * 3);
    window.consume(data, 1, rate * 3);
    require(window.done(0), "bounded calibration frames");
    const auto hits = window.hits(), code = window.code();
    require(!window.consume(data, 1, rate * 3) && window.hits() == hits && window.code() == code,
            "post-calibration samples ignored");

    keyveil::Settings settings;
    settings.toneCode = code;
    settings.guard = settings.quiet = true;
    const auto example = keyveil::makePreview(rate, {}, 123);
    const auto quiet = keyveil::makePreview(rate, settings, 123);
    require(std::equal(quiet.begin(), quiet.begin() + rate * 3, example.begin()), "reference unchanged");
    require(!std::equal(quiet.begin() + rate * 3, quiet.end(), example.begin() + rate * 3),
            "quiet rendering changes processed section");
}

void latency() {
    PathLatency path(48000, 480, 44100);
    path.received(10000000, 480); // 1000-1010 ms, 2 ms before render submission
    require(path.submitted(1012, 720, 288, 882, 441) == 43, "timestamp + queue + DSP + render");
    PathLatency fallback(48000, 480, 44100);
    fallback.received(0, 480);
    require(fallback.submitted(1012, 720, 288, 882, 441) == 46, "missing timestamp fallback");
    PathLatency stale(48000, 480, 44100);
    stale.received(1, 480);
    require(stale.submitted(1012, 720, 0, 882, 441) == 40, "stale timestamp and no DSP");
}

void liveSettings() {
    const keyveil::Settings a{.58f, .65f, 1, true, 101010, false};
    const keyveil::Settings b{.11f, .22f, 2, false, 999999, true};
    const auto same = [](const keyveil::Settings& x, const keyveil::Settings& y) {
        return x.sensitivity == y.sensitivity && x.strength == y.strength &&
               x.profile == y.profile && x.guard == y.guard &&
               x.toneCode == y.toneCode && x.quiet == y.quiet;
    };
    LiveSettings controls(a);
    std::thread writer([&]() {
        for (unsigned i = 0; i < 100000; ++i) controls.store(i % 2 ? b : a);
    });
    for (unsigned i = 0; i < 100000; ++i) {
        const auto value = controls.snapshot();
        require(same(value, a) || same(value, b), "coherent live DSP settings");
    }
    writer.join();
    require(same(controls.snapshot(), b), "last DSP update visible");
}

void lifecycle() {
    require(kv_version() == 1, "audio API version");
    kv_stop();
    kv_stats(nullptr);
    KvStats status{};
    kv_stats(&status);
    require(!status.state && !status.error, "initial stats");
    require(kv_devices(2, nullptr, 0) < 0 && kv_devices(1, nullptr, 1) < 0, "invalid enumeration");
    require(kv_start(nullptr, L"out", nullptr, 1, 1, 0, 0, 1) == E_INVALIDARG, "null input");
    require(kv_start(L"in", L"OUT", L"out", 1, 1, 0, 0, 1) == E_INVALIDARG, "duplicate routes");
    require(kv_start(L"in", L"out", nullptr, NAN, 1, 0, 0, 1) == E_INVALIDARG, "invalid settings");
    require(kv_preview(L"", .5f, .5f, 0, 0, 1) == E_INVALIDARG, "empty output");
    require(kv_calibrate(nullptr) == E_INVALIDARG && kv_calibrate(L"") == E_INVALIDARG,
            "missing calibration input");
    require(kv_preview(L"out", .5f, .5f, 0, 0, 1, 990099) == E_INVALIDARG &&
            kv_start(L"in", L"out", L"", 1, 1, 0, 0, 1, 1010100) == E_INVALIDARG, "reject bad tone");
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (int capture : {0, 1}) {
        int count = kv_devices(capture, nullptr, 0);
        std::printf("enumeration %s: %d\n", capture ? "capture" : "render", count);
        if (count > 0) {
            KvEndpoint endpoint{};
            require(kv_devices(capture, &endpoint, 1) == 1 && endpoint.id[0] && endpoint.name[0],
                    "enumerated nonempty ID");
        }
    }
    if (SUCCEEDED(apartment)) CoUninitialize();
    // Nonexistent endpoint IDs only. Never pass an enumerated ID to start.
    const wchar_t* missing = L"KeyVeil.Test.Nonexistent.Endpoint";
    for (int i = 0; i < 12; ++i) {
        int rc;
        if (i % 3 == 0) rc = kv_calibrate(missing);
        else if (i % 3 == 1) rc = kv_preview(missing, .5f, .6f, 0, 1, .2f, 101010, 1);
        else rc = kv_start(missing, L"missing-render", nullptr, .5f, .6f, 0, 1, .2f, 999999, 1);
        require(!rc, "worker launched");
        kv_update(.2f, .8f, 1, 1, .4f, 551020, 1);
        if (i < 4) {
            const auto begin = GetTickCount64();
            do {
                Sleep(2);
                kv_stats(&status);
            } while (status.state == 1 && GetTickCount64() - begin < 5000);
            require(status.state == 3 && status.error < 0 && !status.sampleRate, "fail closed");
            require(!status.calibrationHits && !status.toneCode && !status.elapsedMs,
                    "no stale calibration on failure");
        }
        kv_stop();
        kv_stop();
        kv_stats(&status);
        require(!status.state && !status.error && !status.outputPeak, "clean cancellation");
    }
}
} // namespace

int main() {
    samples();
    queueEdges();
    monitorRamp();
    gapRecovery();
    drift(44100, 48000, 550);
    drift(48000, 32000, -500);
    const double pass = tone(1000), stop = tone(12000);
    std::printf("96 -> 16 kHz, pass %.6f, stop %.6f RMS\n", pass, stop);
    require(pass > .35 && pass < .36 && stop < .001, "anti-aliasing");
    previewRecording();
    dualRender();
    calibration();
    latency();
    liveSettings();
    lifecycle();
    std::puts("WASAPI backend tests passed (no physical streams).");
}
