// SPDX-License-Identifier: GPL-2.0-or-later
#include <obs-module.h>
#include "../engine/KeyVeil.h"
#include <algorithm>
#include <atomic>
#include <cstring>

OBS_DECLARE_MODULE()

namespace {
constexpr auto id = "keyveil_audio_filter";
const char* tr(const char* ko, const char* en)
{
    const char* locale = obs_get_locale();
    return locale && std::strncmp(locale, "ko", 2) == 0 ? ko : en;
}

void defaults(obs_data_t* s)
{
    const keyveil::Settings d;
    obs_data_set_default_int(s, "sensitivity", static_cast<int>(d.sensitivity * 100 + .5f));
    obs_data_set_default_int(s, "strength", static_cast<int>(d.strength * 100 + .5f));
    obs_data_set_default_int(s, "profile", d.profile);
    obs_data_set_default_bool(s, "guard", d.guard);
    obs_data_set_default_bool(s, "quiet", d.quiet);
    obs_data_set_default_string(s, "tone_code", "");
}

unsigned toneCode(obs_data_t* s)
{
    const char* text = obs_data_get_string(s, "tone_code");
    if (!text) return 0;
    unsigned code = 0;
    for (unsigned i = 0; i < 6; ++i) {
        if (text[i] < '0' || text[i] > '9') return 0;
        code = code * 10 + static_cast<unsigned>(text[i] - '0');
    }
    return !text[6] && keyveil::validTone(code) ? code : 0;
}

bool refresh(obs_properties_t* p, obs_property_t*, obs_data_t* s)
{
    auto profile = obs_properties_get(p, "profile");
    auto guard = obs_properties_get(p, "guard");
    const bool preset = !toneCode(s);
    const bool allowGuard = !obs_data_get_bool(s, "quiet");
    bool changed = obs_property_enabled(profile) != preset || obs_property_enabled(guard) != allowGuard;
    obs_property_set_enabled(profile, preset);
    obs_property_set_enabled(guard, allowGuard);
    return changed;
}

obs_properties_t* properties(void*)
{
    auto p = obs_properties_create();
    auto list = obs_properties_add_list(p, "profile", tr("키보드 유형", "Keyboard profile"),
                                        OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(list, tr("균형", "Balanced"), 0);
    obs_property_list_add_int(list, tr("기계식", "Mechanical"), 1);
    obs_property_list_add_int(list, tr("저소음", "Soft"), 2);
    auto tone = obs_properties_add_text(p, "tone_code", tr("음색 코드 (6자리)", "Timbre code (6 digits)"), OBS_TEXT_DEFAULT);
    obs_property_set_modified_callback(tone, refresh);
    auto help = obs_properties_add_text(p, "tone_help", tr(
        "KeyVeil 앱에서 복사한 6자리 코드(두 자리씩 각각 10~99)를 입력하면 키보드 유형보다 우선합니다. "
        "빈칸, 0 또는 잘못된 코드는 선택한 유형을 사용합니다.",
        "Paste the six-digit code from the KeyVeil app (three pairs from 10 to 99). "
        "It overrides the profile. Blank, zero or invalid codes use the selected profile."), OBS_TEXT_INFO);
    obs_property_text_set_info_word_wrap(help, true);
    auto sensitivity = obs_properties_add_int_slider(p, "sensitivity", tr("감도", "Sensitivity"), 0, 100, 1);
    obs_property_int_set_suffix(sensitivity, "%");
    obs_property_set_long_description(sensitivity, tr(
        "작은 타건음을 놓치면 높이고, 말소리에도 반응하면 낮추세요.",
        "Raise to detect quieter clicks. Lower if speech triggers the filter."));
    auto strength = obs_properties_add_int_slider(p, "strength", tr("보호 강도", "Strength"), 0, 100, 1);
    obs_property_int_set_suffix(strength, "%");
    obs_property_set_long_description(strength, tr(
        "음성이 부자연스러우면 낮추세요. 0%에서는 모든 처리가 꺼집니다.",
        "Lower for more natural speech. At 0% all processing is off."));
    auto guard = obs_properties_add_bool(p, "guard", tr("조용할 때도 위장음 추가", "Add decoys in quiet gaps"));
    obs_property_set_long_description(guard, tr(
        "타건 감지와 무관하게 짧은 위장음을 추가합니다. 청취자에게 들릴 수 있습니다.",
        "Adds brief sounds independently of click detection. Listeners may hear them."));
    auto quiet = obs_properties_add_bool(p, "quiet", tr("감쇠 전용 (게임 모드)", "Attenuation only (game mode)"));
    obs_property_set_modified_callback(quiet, refresh);
    obs_property_set_long_description(quiet, tr(
        "감지된 타건음을 줄이되 조용할 때의 위장음까지 모든 합성음을 끕니다. 보호 효과가 약해집니다.",
        "Reduces detected clicks and disables all synthesis, including quiet-gap decoys. Privacy protection is weaker."));
    auto note = obs_properties_add_text(p, "limits", tr(
        "이 소스의 소리가 OBS에서 약 6 ms 늦게 나옵니다. 입력 추론을 완전히 차단할 수 없습니다. "
        "처리 오류나 샘플레이트 변경 시 소리를 차단합니다. 설정을 확인하고 OBS를 다시 시작하세요.",
        "This source's audio is delayed by about 6 ms in OBS. Keystrokes may still be identifiable. "
        "Processing errors or rate changes mute this source. Check settings and restart OBS."),
        OBS_TEXT_INFO);
    obs_property_text_set_info_word_wrap(note, true);
    return p;
}

struct Filter {
    Filter(unsigned hz, obs_source_t* self) : source(self), rate(hz), dsp(hz) {}
    obs_source_t* const source; // Owned by OBS. The parent is queried only inside filter_audio.
    const unsigned rate;
    keyveil::Processor dsp;
    std::atomic<uint64_t> params{0};
    std::atomic<bool> resetPending{false};
    unsigned channels = 0;
    uint32_t unmuteFrames = 0;
    uint64_t expected = 0;
    bool failed = false;
};

// OBS skips filters with null context data. Keep a valid, inert context even
// when allocation or initialization fails so unfiltered audio cannot escape.
char unavailable;

static_assert(std::atomic<uint64_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
constexpr uint64_t guardBit = 1ULL << 24;
constexpr uint64_t quietBit = 1ULL << 25;

void update(void* ptr, obs_data_t* s)
{
    if (ptr == &unavailable) return;
    auto value = [s](const char* name, long long maxVal) {
        return static_cast<unsigned>(std::clamp(obs_data_get_int(s, name), 0LL, maxVal));
    };
    // One atomic snapshot per block, even when several controls change together.
    uint64_t word = value("sensitivity", 100) | (value("strength", 100) << 8)
                  | (value("profile", 2) << 16) | (obs_data_get_bool(s, "guard") ? guardBit : 0)
                  | (obs_data_get_bool(s, "quiet") ? quietBit : 0) | (uint64_t{toneCode(s)} << 32);
    static_cast<Filter*>(ptr)->params.store(word, std::memory_order_relaxed);
}

// OBS skips filter_audio entirely while the filter is disabled. A short
// bypass can look like a normal packet interval. Only the audio thread
// may discard the lookahead samples and pending decoys.
void requestReset(void* ptr)
{
    if (ptr != &unavailable)
        static_cast<Filter*>(ptr)->resetPending.store(true, std::memory_order_release);
}

void onEnable(void* ptr, calldata_t* data)
{
    // OBS also signals redundant "enabled = true" writes.
    if (!calldata_bool(data, "enabled")) requestReset(ptr);
}

void onFilterRemove(void* ptr, obs_source_t*)
{
    requestReset(ptr);
}

const char* filterName(void*)
{
    return tr("KeyVeil — 키보드 소리 보호", "KeyVeil — Keyboard Privacy");
}

void* create(obs_data_t* settings, obs_source_t* source)
{
    obs_audio_info info{};
    if (obs_get_audio_info(&info) && info.samples_per_sec >= 16000 && info.samples_per_sec <= 192000) {
        try {
            auto f = new Filter(info.samples_per_sec, source);
            update(f, settings);
            signal_handler_connect(obs_source_get_signal_handler(source), "enable", onEnable, f);
            return f;
        } catch (...) {
            // Never propagate C++ exceptions into libobs.
        }
    }
    blog(LOG_ERROR, "[KeyVeil] Source muted. Check audio settings (16-192 kHz) and restart OBS.");
    return &unavailable;
}

void destroy(void* ptr)
{
    if (ptr == &unavailable) return;
    auto f = static_cast<Filter*>(ptr);
    signal_handler_disconnect(obs_source_get_signal_handler(f->source), "enable", onEnable, f);
    delete f;
}

obs_audio_data* mute(Filter& f)
{
    f.failed = true;
    blog(LOG_ERROR, "[KeyVeil] Source muted after audio format error. Check settings and restart OBS.");
    return nullptr;
}

obs_audio_data* process(void* ptr, obs_audio_data* audio)
{
    if (ptr == &unavailable) return nullptr;
    auto& f = *static_cast<Filter*>(ptr);
    if (f.failed || !audio || !audio->frames) return nullptr;
    uint64_t word = f.params.load(std::memory_order_relaxed);
    keyveil::Settings s{static_cast<float>(word & 255u) / 100.f, static_cast<float>((word >> 8) & 255u) / 100.f,
                        static_cast<int>((word >> 16) & 255u), (word & guardBit) != 0,
                        static_cast<unsigned>(word >> 32), (word & quietBit) != 0};
    // OBS converts input to the global planar mix before invoking filters.
    // Rate changes require a new instance. Never rebuild a DSP in this callback.
    obs_audio_info info{};
    if (!obs_get_audio_info(&info) || info.samples_per_sec != f.rate) return mute(f);
    if (!s.strength) {
        f.channels = 0;
        f.unmuteFrames = 0;
        return audio;
    }
    auto count = get_audio_channels(info.speakers);
    switch (info.speakers) {
    case SPEAKERS_2POINT1: s.lfeChannel = 2; break;
    case SPEAKERS_4POINT1:
    case SPEAKERS_5POINT1:
    case SPEAKERS_7POINT1: s.lfeChannel = 3; break;
    default: break;
    }
    float* planes[8]{};
    static_assert(MAX_AV_PLANES >= 8);
    if (!count || count > 8) return mute(f);
    for (size_t i = 0; i < count; ++i) {
        if (!audio->data[i]) return mute(f);
        planes[i] = reinterpret_cast<float*>(audio->data[i]);
    }
    // A manually muted source still feeds its filters before OBS applies
    // the mixer mute. Never queue that input for the next unmuted packet.
    auto parent = obs_filter_get_parent(f.source);
    if (parent && obs_source_muted(parent)) {
        if (f.channels) f.dsp.discontinuity();
        f.channels = 0;
        // OBS resamples before filtering. Its first unmuted packet can
        // still start with muted input. Drop 2 ms once, without shifting
        // the stream or adding any steady-state latency.
        f.unmuteFrames = (f.rate + 499u) / 500u;
        for (size_t i = 0; i < count; ++i)
            std::fill_n(planes[i], audio->frames, 0.f);
        return audio;
    }
    if (f.unmuteFrames) {
        const auto n = (std::min)(f.unmuteFrames, audio->frames);
        for (size_t i = 0; i < count; ++i)
            std::fill_n(planes[i], n, 0.f);
        f.unmuteFrames -= n;
    }
    const auto ts = audio->timestamp;
    const auto gap = ts > f.expected ? ts - f.expected : f.expected - ts;
    if (f.resetPending.exchange(false, std::memory_order_acq_rel) ||
        f.channels != count || gap >= 70000000ULL)
        f.dsp.discontinuity();
    f.channels = static_cast<unsigned>(count);
    f.expected = ts + 1000000000ULL * audio->frames / f.rate;
    f.dsp.process(planes, f.channels, audio->frames, s);
    // Keep timestamps and packet sizes intact across bypass changes. The
    // lookahead delays only the samples, including the original LFE signal.
    return audio;
}
}

const char* obs_module_name()
{
    return "KeyVeil";
}

const char* obs_module_description()
{
    return tr("마이크 타건음 보호 필터", "Keyboard sound privacy filter for microphone audio");
}

bool obs_module_load()
{
    obs_source_info i{};
    i.id = id;
    i.type = OBS_SOURCE_TYPE_FILTER;
    i.output_flags = OBS_SOURCE_AUDIO;
    i.get_name = filterName;
    i.create = create;
    i.destroy = destroy;
    i.filter_remove = onFilterRemove;
    i.get_defaults = defaults;
    i.get_properties = properties;
    i.update = update;
    i.filter_audio = process;
    obs_register_source(&i);
    return true;
}
