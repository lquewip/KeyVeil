// SPDX-License-Identifier: GPL-2.0-or-later
// Headless integration test. Only an in-memory test source and KeyVeil are loaded.
#include <obs.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <random>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)
constexpr auto id = "keyveil_audio_filter";
constexpr unsigned frames = 2048;
struct Packet {
    float input[8][frames]{};
    obs_source_audio audio{};
    bool received = false;
    int delay = 0;
    double energy = 0;
    double channelEnergy[8]{};
    unsigned lfe = 8;
    int verifyLfeDelay = 0;
};

void inspect(void* ptr, obs_source_t*, const audio_data* result, bool)
{
    auto& p = *static_cast<Packet*>(ptr);
    CHECK(result->frames == p.audio.frames);
    CHECK(result->timestamp == p.audio.timestamp);
    for (size_t c = 0; c < get_audio_channels(p.audio.speakers); ++c) {
        const auto plane = reinterpret_cast<const float*>(result->data[c]);
        CHECK(plane);
        for (unsigned j = 0; j < result->frames; ++j) {
            CHECK(std::isfinite(plane[j]));
            p.energy += plane[j] * plane[j];
            p.channelEnergy[c] += plane[j] * plane[j];
            if (c == p.lfe && p.verifyLfeDelay) {
                const int index = static_cast<int>(j) - p.verifyLfeDelay;
                CHECK(plane[j] == (index < 0 ? 0.f : p.input[c][index]));
            }
        }
        if (p.delay == 0) CHECK(!std::memcmp(plane, p.input[c], result->frames * sizeof(float)));
        if (p.delay > 0) {
            CHECK(std::abs(plane[p.delay]) > .001f);
            CHECK(std::abs(plane[0]) < .00001f);
        }
    }
    p.received = true;
}

void testTransitions()
{
    auto source = obs_source_create_private("test_signal", "Mono input", nullptr);
    auto settings = obs_data_create();
    obs_data_set_bool(settings, "quiet", true);
    obs_data_set_bool(settings, "guard", true);
    obs_data_set_string(settings, "tone_code", "658932");
    obs_data_set_int(settings, "strength", 62);
    obs_data_set_int(settings, "sensitivity", 41);
    auto filter = obs_source_create_private(id, "Persisted filter", settings);
    obs_data_release(settings);
    CHECK(source && filter);
    obs_source_filter_add(source, filter);
    obs_source_set_enabled(filter, false);
    auto saved = obs_save_source(source);
    CHECK(saved);
    auto json = obs_data_get_json(saved);
    CHECK(json);
    auto restored = obs_data_create_from_json(json);
    CHECK(restored);
    obs_data_release(saved);
    obs_source_release(filter);
    obs_source_release(source);
    obs_wait_for_destroy_queue();

    source = obs_load_private_source(restored);
    obs_data_release(restored);
    CHECK(source);
    filter = obs_source_get_filter_by_name(source, "Persisted filter");
    CHECK(filter && !obs_source_enabled(filter));
    settings = obs_source_get_settings(filter);
    CHECK(settings && obs_data_get_bool(settings, "quiet") && obs_data_get_bool(settings, "guard"));
    CHECK(!std::strcmp(obs_data_get_string(settings, "tone_code"), "658932"));
    CHECK(obs_data_get_int(settings, "strength") == 62 && obs_data_get_int(settings, "sensitivity") == 41);
    obs_data_release(settings);
    std::puts("Passed source JSON round trip with disabled filter");

    // OBS converts packed mono to planar stereo before calling the filter.
    static constexpr unsigned chunk = 480;
    float mono[chunk]{};
    obs_source_audio audio{};
    audio.format = AUDIO_FORMAT_FLOAT;
    audio.samples_per_sec = 48000;
    audio.frames = chunk;
    audio.speakers = SPEAKERS_MONO;
    audio.data[0] = reinterpret_cast<uint8_t*>(mono);
    audio.timestamp = 123456000000ULL;
    struct Capture {
        uint64_t timestamp;
        int delay;
        float value;
        bool received;
    } capture{};
    auto inspectStereo = [](void* ptr, obs_source_t*, const audio_data* out, bool muted) {
        auto& c = *static_cast<Capture*>(ptr);
        CHECK(!c.received && out->timestamp == c.timestamp && out->frames == chunk);
        CHECK(muted == (c.delay < 0));
        c.received = true;
        for (int ch = 0; ch < 2; ++ch) {
            auto plane = reinterpret_cast<const float*>(out->data[ch]);
            CHECK(plane);
            for (unsigned j = 0; j < chunk; ++j)
                CHECK(plane[j] == (muted || j < static_cast<unsigned>(c.delay) ? 0.f : c.value));
        }
    };
    obs_source_add_audio_capture_callback(source, inspectStereo, &capture);
    auto send = [&](float value, int delay) {
        for (auto& sample : mono) sample = value;
        capture = {audio.timestamp, delay, value, false};
        obs_source_output_audio(source, &audio);
        CHECK(capture.received);
        audio.timestamp += 10000000ULL;
    };
    constexpr int lookahead = 288; // 6 ms at 48 kHz
    send(.05f, 0);
    obs_source_set_enabled(filter, true);
    send(.11f, lookahead);
    obs_source_set_enabled(filter, true); // Reapplying the same state must keep audio continuous.
    send(.11f, 0);
    obs_source_set_enabled(filter, false);
    send(.22f, 0);
    obs_source_set_enabled(filter, true);
    send(0.f, 0);
    send(.11f, lookahead);
    std::puts("Passed 10 ms filter bypass and reactivation");

    obs_source_set_enabled(filter, false);
    obs_source_set_enabled(filter, true);
    send(0.f, 0);
    send(.11f, lookahead);
    obs_source_filter_remove(source, filter);
    obs_source_filter_add(source, filter);
    send(0.f, 0);
    send(.11f, lookahead);
    std::puts("Passed between-packet toggle and filter reattachment");

    obs_source_set_muted(source, true);
    for (int i = 0; i < 10; ++i) send(.33f, -1);
    obs_source_set_muted(source, false);
    send(0.f, 0);
    send(.11f, lookahead);
    obs_source_set_muted(source, true);
    send(.33f, -1);
    obs_source_set_muted(source, false);
    send(.11f, lookahead + 96); // Discard the first 2 ms after a manual mute.
    send(.11f, 0);
    std::puts("Passed 100 ms parent mute and unmute");

    audio.timestamp += 70000000ULL;
    send(0.f, 0);
    send(.11f, lookahead);
    obs_source_remove_audio_capture_callback(source, inspectStereo, &capture);

    // The OBS resampler can carry the last muted input samples into the
    // next packet. Check both the boundary and the following delay line.
    int packets = 0;
    auto expectSilence = [](void* ptr, obs_source_t*, const audio_data* out, bool) {
        ++*static_cast<int*>(ptr);
        CHECK(out->frames > 0);
        for (int ch = 0; ch < 2; ++ch) {
            auto plane = reinterpret_cast<const float*>(out->data[ch]);
            CHECK(plane);
            for (unsigned j = 0; j < out->frames; ++j) CHECK(plane[j] == 0.f);
        }
    };
    obs_source_add_audio_capture_callback(source, expectSilence, &packets);
    audio.samples_per_sec = 44100;
    audio.frames = 441;
    for (int i = 0; i < 12; ++i) {
        if (i == 0 || i == 10) obs_source_set_muted(source, i == 0);
        std::fill_n(mono, audio.frames, i < 10 ? .33f : 0.f);
        obs_source_output_audio(source, &audio);
        audio.timestamp += 10000000ULL;
    }
    CHECK(packets == 12);
    obs_source_remove_audio_capture_callback(source, expectSilence, &packets);
    std::puts("Passed mute and unmute across 44.1 to 48 kHz resampling");
    obs_source_filter_remove(source, filter);
    obs_source_release(filter);
    obs_source_release(source);
    obs_wait_for_destroy_queue();
}

void run(unsigned rate, speaker_layout layout, unsigned lfe = 8)
{
    // Create before OBS has a mix format to exercise initialization failure.
    auto unavailable = rate == 44100 ? obs_source_create_private(id, "No mix", nullptr) : nullptr;
    obs_audio_info info{rate, layout};
    CHECK(obs_reset_audio(&info));
    if (rate == 48000 && layout == SPEAKERS_STEREO) testTransitions();
    auto source = obs_source_create_private("test_signal", "Synthetic", nullptr);
    auto filter = obs_source_create_private(id, "Test filter", nullptr);
    CHECK(source && filter);
    auto props = obs_source_properties(filter);
    CHECK(props && obs_properties_get(props, "guard") && obs_properties_get(props, "sensitivity"));
    CHECK(obs_properties_get(props, "strength"));
    CHECK(obs_properties_get(props, "tone_code") && obs_properties_get(props, "quiet"));
    auto state = obs_data_create();
    for (auto code : {"", "0", "99999", "909009", "900999", "099999", "1234567", "12a456"}) {
        obs_data_set_string(state, "tone_code", code);
        obs_properties_apply_settings(props, state);
        CHECK(obs_property_enabled(obs_properties_get(props, "profile")));
    }
    for (auto code : {"101010", "658932", "999999"}) {
        obs_data_set_string(state, "tone_code", code);
        obs_properties_apply_settings(props, state);
        CHECK(!obs_property_enabled(obs_properties_get(props, "profile")));
    }
    obs_data_set_bool(state, "quiet", true);
    obs_properties_apply_settings(props, state);
    CHECK(!obs_property_enabled(obs_properties_get(props, "guard")));
    obs_data_release(state);
    CHECK(obs_property_list_item_count(obs_properties_get(props, "profile")) == 3);
    obs_properties_destroy(props);
    obs_source_filter_add(source, filter);
    Packet p{};
    obs_source_add_audio_capture_callback(source, inspect, &p);
    p.audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
    p.audio.frames = frames;
    p.audio.samples_per_sec = rate;
    p.audio.speakers = layout;
    for (size_t c = 0; c < get_audio_channels(layout); ++c) {
        p.audio.data[c] = reinterpret_cast<uint8_t*>(p.input[c]);
        for (float& v : p.input[c]) v = .02f * static_cast<float>(c + 1);
    }
    auto push = [&](int delay) {
        p.received = false;
        p.delay = delay;
        obs_source_output_audio(source, &p.audio);
        CHECK(p.received);
        p.audio.timestamp += p.audio.frames * 1000000000ULL / rate;
    };
    const int delay = static_cast<int>(std::round(rate * .006));
    if (rate == 44100) {
        CHECK(unavailable);
        obs_source_filter_add(source, unavailable);
        obs_source_output_audio(source, &p.audio);
        CHECK(!p.received);
        obs_source_filter_remove(source, unavailable);
        obs_source_release(unavailable);
        p.audio.timestamp = 1000000000ULL;
        std::puts("Passed initialization failure mute");
    }
    push(delay);
    auto settings = obs_data_create();
    obs_data_set_int(settings, "strength", 0);
    obs_data_set_bool(settings, "guard", true);
    obs_source_update(filter, settings);
    p.audio.frames = 64;
    push(0);
    obs_data_set_bool(settings, "guard", false);
    obs_data_set_int(settings, "strength", 65);
    obs_source_update(filter, settings);
    p.energy = 0;
    push(-1);
    CHECK(p.energy == 0); // no stale audio on reactivation, no timestamp regression
    p.audio.frames = frames;
    p.audio.timestamp += 70000000ULL;
    std::memset(p.input, 0, sizeof(p.input));
    push(-1);
    CHECK(p.energy == 0); // 64 samples queued before the gap were discarded
    if (get_audio_channels(layout) > 2) {
        obs_data_set_bool(settings, "guard", true);
        obs_source_update(filter, settings);
        std::memset(p.channelEnergy, 0, sizeof(p.channelEnergy));
        for (unsigned i = 0; i < rate / frames + 1; ++i) push(-1);
        for (unsigned c = 0; c < get_audio_channels(layout); ++c)
            CHECK((p.channelEnergy[c] == 0) == (c == lfe));
        if (lfe < 8) {
            p.lfe = lfe;
            p.verifyLfeDelay = delay;
            for (unsigned i = 0; i < frames; ++i)
                p.input[lfe][i] = static_cast<float>(.15 * std::sin(6.283185307 * 60 * i / rate));
            push(-1);
        }
    }
    if (layout == SPEAKERS_STEREO) {
        std::memset(p.input, 0, sizeof(p.input));
        obs_data_set_string(settings, "tone_code", "658932");
        obs_source_update(filter, settings);
        p.audio.timestamp += 200000000ULL; // force clean DSP after previous DC input
        auto silence = [&] {
            p.energy = 0;
            for (int i = 0; i < 16; ++i) push(-1);
            return p.energy;
        };
        CHECK(silence() == 0); // high bits of the code must never enable guard
        obs_data_set_bool(settings, "guard", true);
        obs_source_update(filter, settings);
        CHECK(silence() > 0);
        obs_data_set_bool(settings, "quiet", true);
        obs_source_update(filter, settings);
        CHECK(silence() == 0);
        std::minstd_rand rng(12);
        double inputEnergy = 0;
        for (unsigned i = 0; i < 1200; ++i) {
            double t = double(i) / rate;
            float x = static_cast<float>(.2 * ((double(rng()) / rng.max() - .5) * 1.1 * std::exp(-640 * t)
                + .57 * std::sin(6.283185 * 2120 * t) * std::exp(-205 * t)
                + .50 * std::sin(6.283185 * 710 * t) * std::exp(-155 * t)));
            p.input[0][256 + i] = p.input[1][256 + i] = x;
            inputEnergy += 2 * x * x;
        }
        push(-1);
        CHECK(p.energy > 0 && p.energy < .9 * inputEnergy);
        std::memset(p.input, 0, sizeof(p.input));
        const double tail = silence();
        std::printf("Residual energy %g\n", tail);
        CHECK(tail < 1e-18); // high-pass memory after the last input sample
        obs_data_set_bool(settings, "quiet", false);
        obs_source_update(filter, settings);
        CHECK(silence() > 0);
        std::puts("Passed tone override, independent guard and live attenuation-only mode");
        std::thread ui([&] {
            for (int i = 0; i < 2000; ++i) {
                obs_data_set_int(settings, "strength", i % 110 - 3);
                obs_data_set_int(settings, "profile", i % 4);
                obs_data_set_bool(settings, "guard", (i & 1) != 0);
                obs_data_set_bool(settings, "quiet", (i & 2) != 0);
                obs_data_set_string(settings, "tone_code", i % 3 ? "101010" : "990999");
                obs_source_update(filter, settings);
            }
        });
        for (int i = 0; i < 32; ++i) push(-1);
        ui.join();
    }
    if (layout == SPEAKERS_STEREO) {
        obs_data_set_int(settings, "strength", 65);
        obs_source_update(filter, settings);
        info.samples_per_sec = 44100;
        CHECK(obs_reset_audio(&info));
        p.audio.samples_per_sec = 44100;
        p.received = false;
        p.delay = -1;
        obs_source_output_audio(source, &p.audio);
        CHECK(!p.received);
        obs_source_output_audio(source, &p.audio);
        CHECK(!p.received);
        std::puts("Passed rate-change mute");
    }
    obs_data_release(settings);
    obs_source_remove_audio_capture_callback(source, inspect, &p);
    obs_source_filter_remove(source, filter);
    obs_source_release(filter);
    obs_source_release(source);
    obs_wait_for_destroy_queue();
    std::printf("Passed %u Hz, %u channels\n", rate, get_audio_channels(layout));
}

int main(int argc, char** argv)
{
    // Headless runs produce graphics-context debug messages on source disposal.
    base_set_log_handler([](int level, const char* msg, va_list args, void*) {
        if (level <= LOG_WARNING) {
            std::vfprintf(stderr, msg, args);
            std::fputc('\n', stderr);
        }
    }, nullptr);
    std::printf("libobs %s\n", obs_get_version_string());
    CHECK(obs_startup("ko-KR", nullptr, nullptr));
    obs_module_t* mod = nullptr;
    CHECK(obs_open_module(&mod, "./keyveil.dll", ".") == MODULE_SUCCESS);
    CHECK(obs_init_module(mod));
    CHECK(std::strstr(obs_source_get_display_name(id), "키보드"));
    obs_source_info i{};
    i.id = "test_signal";
    i.type = OBS_SOURCE_TYPE_INPUT;
    i.output_flags = OBS_SOURCE_AUDIO;
    i.get_name = [](void*) { return "Synthetic test"; };
    i.create = [](obs_data_t*, obs_source_t* s) -> void* { return s; };
    i.destroy = [](void*) {};
    obs_register_source(&i);
    CHECK(argc == 2);
    obs_set_locale("en-US");
    CHECK(std::strstr(obs_source_get_display_name(id), "Keyboard"));
    switch (std::atoi(argv[1])) {
    case 44100: obs_set_locale("ko-KR"); run(44100, SPEAKERS_MONO); break;
    case 48000: run(48000, SPEAKERS_STEREO); break;
    case 21: run(48000, SPEAKERS_2POINT1, 2); break;
    case 40: run(48000, SPEAKERS_4POINT0); break;
    case 41: run(48000, SPEAKERS_4POINT1, 3); break;
    case 96000: run(96000, SPEAKERS_5POINT1, 3); break;
    case 192000: run(192000, SPEAKERS_7POINT1, 3); break;
    default: return 2;
    }
    obs_shutdown();
    std::puts("KeyVeil libobs smoke passed");
}
