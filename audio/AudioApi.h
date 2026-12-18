// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

#ifdef KV_AUDIO_EXPORTS
#define KV_API extern "C" __declspec(dllexport)
#else
#define KV_API extern "C" __declspec(dllimport)
#endif

// Windows x64, UTF-16 strings. Enumerated endpoints are active WASAPI devices.
// All calls are serialized on the UI thread. The host owns one session at a time.
struct KvEndpoint {
    wchar_t id[1024];
    wchar_t name[512];
    int32_t isDefault;
};
struct KvStats {
    // Underruns count software queue starvation only. Overruns count capture
    // discontinuities and trims of the main and optional monitor queues.
    uint64_t detections, decoys, underruns, overruns;
    float inputPeak, outputPeak;  // max since last read, linear 0..1
    int32_t state;               // 0 stopped, 1 starting, 2 running, 3 failed
    int32_t error;               // HRESULT or zero
    int32_t sampleRate;
    int32_t latencyMs;           // estimate, end-to-end local, exclude virtual driver
    uint32_t calibrationHits, toneCode, elapsedMs;
};
// Check the ABI before calling other exports, especially kv_stats.
KV_API int __cdecl kv_version();
// Count returned or negative on failure. Writes at most capacity devices.
KV_API int __cdecl kv_devices(int capture, KvEndpoint* dest, int capacity);
// Asynchronously open explicit endpoints. monitorId null/empty disables separate
// monitoring. Reject duplicate output/monitor. No fallback to default speakers.
// Returns 0 on successful launch, HRESULT on immediate error. Poll kv_stats.
KV_API int __cdecl kv_start(const wchar_t* inputId, const wchar_t* outputId,
                            const wchar_t* monitorId, float sensitivity,
                            float strength, int profile, int guard, float monitorGain,
                            uint32_t toneCode = 0, int quiet = 0);
// One render-only, finite A/B example. Never opens a capture endpoint.
KV_API int __cdecl kv_preview(const wchar_t* outputId, float sensitivity,
                              float strength, int profile, int guard, float gain,
                              uint32_t toneCode = 0, int quiet = 0);
// Capture only, for up to 8 seconds. Poll kv_stats until state 0. Read the
// results before calling kv_stop or launching another session.
KV_API int __cdecl kv_calibrate(const wchar_t* inputId);
// Enable/disable monitor by re-starting. Levels/DSP can be changed live.
KV_API void __cdecl kv_update(float sensitivity, float strength, int profile,
                              int guard, float monitorGain, uint32_t toneCode = 0, int quiet = 0);
KV_API void __cdecl kv_stats(KvStats* dest);
KV_API void __cdecl kv_stop();
