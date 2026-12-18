// SPDX-License-Identifier: MIT
#include "AudioApi.h"
#include "AudioStream.h"
#include "AudioCapture.h"
#include "Preview.h"
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <process.h>
#include <atomic>
#include <memory>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>

using Microsoft::WRL::ComPtr;
using namespace keyveil::audio;

namespace {
static_assert(sizeof(KvStats) == 72 && sizeof(KvEndpoint) == 3076, "Unexpected interop layout");

void check(HRESULT hr) {
    if (FAILED(hr)) throw hr;
}

struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

struct Scheduler {
    DWORD task = 0;
    HANDLE registration = AvSetMmThreadCharacteristicsW(L"Audio", &task);
    ~Scheduler() { if (registration) AvRevertMmThreadCharacteristics(registration); }
};

template<class T> struct CoMemory {
    T* p = nullptr;
    ~CoMemory() { CoTaskMemFree(p); }
};

struct Signal {
    HANDLE handle;
    explicit Signal(BOOL manual = FALSE) : handle(CreateEventW(nullptr, manual, FALSE, nullptr)) {
        if (!handle) check(HRESULT_FROM_WIN32(GetLastError()));
    }
    ~Signal() { CloseHandle(handle); }
};

ComPtr<IMMDeviceEnumerator> devices() {
    ComPtr<IMMDeviceEnumerator> enumerator;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&enumerator)));
    return enumerator;
}

int enumerate(EDataFlow flow, KvEndpoint* dest, int capacity) {
    Apartment apartment;
    // Enumeration may be called on a Windows Forms STA thread.
    if (apartment.hr != RPC_E_CHANGED_MODE) check(apartment.hr);
    auto enumerator = devices();
    ComPtr<IMMDeviceCollection> collection;
    check(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection));
    UINT n = 0;
    check(collection->GetCount(&n));
    if (!capacity) return static_cast<int>(n);

    ComPtr<IMMDevice> standard;
    CoMemory<wchar_t> defaultId;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &standard)))
        standard->GetId(&defaultId.p);
    int written = 0;
    for (UINT i = 0; i < n && written < capacity; ++i) {
        ComPtr<IMMDevice> endpoint;
        CoMemory<wchar_t> id;
        if (FAILED(collection->Item(i, &endpoint)) || FAILED(endpoint->GetId(&id.p))) continue;
        auto& item = dest[written];
        if (!id.p || !*id.p || wcslen(id.p) >= _countof(item.id)) continue;
        item = {};
        wcscpy_s(item.id, id.p);
        item.isDefault = defaultId.p && !_wcsicmp(defaultId.p, id.p);
        ComPtr<IPropertyStore> properties;
        PROPVARIANT value{};
        if (SUCCEEDED(endpoint->OpenPropertyStore(STGM_READ, &properties)) &&
            SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) &&
            value.vt == VT_LPWSTR && value.pwszVal)
            wcsncpy_s(item.name, value.pwszVal, _TRUNCATE);
        PropVariantClear(&value);
        if (!item.name[0]) wcsncpy_s(item.name, id.p, _TRUNCATE);
        ++written;
    }
    return written;
}

struct Endpoint {
    Signal event;
    ComPtr<IAudioClient> client;
    Format format;
    UINT32 frames = 0, period = 0;
    ULONGLONG progress = 0;
    bool started = false;

    void open(IMMDeviceEnumerator* enumerator, const wchar_t* id, EDataFlow expected) {
        ComPtr<IMMDevice> device;
        check(enumerator->GetDevice(id, &device));
        CoMemory<wchar_t> resolved;
        check(device->GetId(&resolved.p));
        ComPtr<IMMEndpoint> endpoint;
        check(device.As(&endpoint));
        EDataFlow direction;
        check(endpoint->GetDataFlow(&direction));
        if (direction != expected || !resolved.p || _wcsicmp(id, resolved.p)) check(E_INVALIDARG);
        DWORD state;
        check(device->GetState(&state));
        if (!(state & DEVICE_STATE_ACTIVE)) check(AUDCLNT_E_DEVICE_INVALIDATED);

        check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                               reinterpret_cast<void**>(client.GetAddressOf())));
        CoMemory<WAVEFORMATEX> mix;
        check(client->GetMixFormat(&mix.p));
        if (!mix.p || !format.parse(*mix.p)) check(AUDCLNT_E_UNSUPPORTED_FORMAT);
        REFERENCE_TIME interval;
        check(client->GetDevicePeriod(&interval, nullptr));
        if (interval <= 0 || interval > 500000) check(AUDCLNT_E_INVALID_DEVICE_PERIOD);
        period = static_cast<UINT32>((interval * format.rate + 9999999) / 10000000);
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST,
            0, 0, mix.p, nullptr));
        check(client->SetEventHandle(event.handle));
        check(client->GetBufferSize(&frames));
        if (!frames || frames > format.rate) check(AUDCLNT_E_BUFFER_SIZE_ERROR);
    }

    void start() {
        check(client->Start());
        progress = GetTickCount64();
        started = true;
    }
    ~Endpoint() { if (started) client->Stop(); }
};

struct Sink {
    Endpoint device;
    ComPtr<IAudioRenderClient> renderer;
    std::unique_ptr<Stream> stream;
    UINT32 depth = 0;

    void open(IMMDeviceEnumerator* enumerator, const wchar_t* id, const Endpoint& capture) {
        device.open(enumerator, id, eRender);
        check(device.client->GetService(IID_PPV_ARGS(&renderer)));
        depth = std::min(device.frames, device.period * 2);
        stream = std::make_unique<Stream>(capture.format.rate, capture.period, device.format, depth);
        BYTE* buffer;
        check(renderer->GetBuffer(depth, &buffer));
        check(renderer->ReleaseBuffer(depth, AUDCLNT_BUFFERFLAGS_SILENT));
    }

    unsigned fill(float gain) {
        UINT32 padding;
        check(device.client->GetCurrentPadding(&padding));
        if (padding >= depth) return 0;
        const UINT32 count = depth - padding;
        BYTE* buffer;
        check(renderer->GetBuffer(count, &buffer));
        stream->pull(buffer, count, gain);
        check(renderer->ReleaseBuffer(count, 0));
        device.progress = GetTickCount64();
        return count;
    }
};

struct CaptureBuffer {
    std::vector<float> left, right;
    float* planes[2];
    unsigned channels;
    uint64_t gaps = 0, timestamp = 0;
    bool first = true;

    explicit CaptureBuffer(const Endpoint& source)
        : left(source.frames), right(source.frames), planes{left.data(), right.data()},
          channels(source.format.channels == 2 ? 2 : 1) {}

    UINT32 read(Endpoint& source, IAudioCaptureClient* capture) {
        UINT32 frames;
        DWORD flags;
        BYTE* data;
        UINT64 position = 0;
        const HRESULT hr = capture->GetBuffer(&data, &frames, &flags, nullptr, &position);
        if (hr == AUDCLNT_S_BUFFER_EMPTY) return 0;
        check(hr);
        if (!frames || frames > source.frames || (!data && !(flags & AUDCLNT_BUFFERFLAGS_SILENT))) {
            capture->ReleaseBuffer(0);
            check(AUDCLNT_E_BUFFER_ERROR);
        }
        timestamp = (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) ? 0 : position;
        if (!first && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)) ++gaps;
        first = false;
        source.format.unpack((flags & AUDCLNT_BUFFERFLAGS_SILENT) ? nullptr : data,
                             planes[0], planes[1], frames);
        check(capture->ReleaseBuffer(frames));
        source.progress = GetTickCount64();
        return frames;
    }

    void clear(unsigned frames) noexcept {
        for (float* plane : planes) SecureZeroMemory(plane, frames * sizeof(float));
    }
    ~CaptureBuffer() { clear(static_cast<unsigned>(left.size())); }
};

void recordPeak(std::atomic<float>& peak, float value) noexcept {
    value = limited(value);
    float previous = peak.load();
    while (previous < value && !peak.compare_exchange_weak(previous, value)) {}
}

// Only the owner thread can start/stop or replace a session. The worker owns
// every COM object and never waits for the UI, even during device invalidation.
struct Session {
    Signal cancel{TRUE};
    wchar_t input[1024]{}, output[1024]{}, monitor[1024]{};
    LiveSettings controls;
    std::atomic<float> monitorGain;
    std::atomic<float> inputPeak{0}, outputPeak{0};
    std::atomic<uint64_t> detections{0}, decoys{0}, underruns{0}, overruns{0};
    std::atomic<int> state{1}, error{0}, sampleRate{0}, latency{0};
    std::atomic<unsigned> calibrationHits{0}, resultTone{0}, elapsedMs{0};

    Session(const keyveil::Settings& initial, float gain) : controls(initial), monitorGain(gain) {}

    bool cancelled() const noexcept {
        return WaitForSingleObject(cancel.handle, 0) == WAIT_OBJECT_0;
    }

    void calibrate(Endpoint& source, IAudioCaptureClient* capture) {
        CaptureBuffer buffer(source);
        CalibrationWindow window(source.format.rate);
        HANDLE events[] = {cancel.handle, source.event.handle};
        Scheduler priority;
        if (cancelled()) return;
        source.start();
        const ULONGLONG start = source.progress;
        sampleRate = static_cast<int>(source.format.rate);
        state = 2;
        while (!cancelled()) {
            const ULONGLONG now = GetTickCount64();
            if (now - source.progress > 2000) check(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
            if (window.done(now - start)) {
                elapsedMs = CalibrationWindow::durationMs;
                resultTone = window.code();
                return;
            }
            elapsedMs = static_cast<unsigned>(now - start);
            const DWORD timeout = std::min<DWORD>(100, CalibrationWindow::durationMs - elapsedMs.load());
            const DWORD wake = WaitForMultipleObjects(2, events, FALSE, timeout);
            if (wake == WAIT_FAILED) check(HRESULT_FROM_WIN32(GetLastError()));
            if (wake == WAIT_OBJECT_0) return;
            for (unsigned n = 0; n < 16 && !cancelled() && !window.done(GetTickCount64() - start); ++n) {
                const unsigned frames = buffer.read(source, capture);
                if (!frames) break;
                recordPeak(inputPeak, window.consume(buffer.planes, buffer.channels, frames));
                buffer.clear(frames);
                calibrationHits = window.hits();
                overruns = buffer.gaps;
            }
        }
    }

    void playExample(IMMDeviceEnumerator* enumerator) {
        Endpoint device;
        device.open(enumerator, output, eRender);
        ComPtr<IAudioRenderClient> renderer;
        check(device.client->GetService(IID_PPV_ARGS(&renderer)));
        if (cancelled()) return;
        const auto& format = device.format;
        const auto example = keyveil::makePreview(format.rate, controls.snapshot());
        if (example.empty()) check(E_FAIL);
        const unsigned depth = std::min(device.frames, device.period * 2);
        GainRamp volume(format.rate);
        size_t position = 0;
        HANDLE events[] = {cancel.handle, device.event.handle};
        Scheduler priority;
        while (!cancelled()) {
            UINT32 padding;
            check(device.client->GetCurrentPadding(&padding));
            if (position >= padding)
                elapsedMs = static_cast<unsigned>((position - padding) * 1000 / format.rate);
            if (position == example.size() && !padding) return;
            if (position < example.size() && padding < depth) {
                const auto frames = static_cast<UINT32>(
                    std::min<size_t>(depth - padding, example.size() - position));
                BYTE* buffer;
                check(renderer->GetBuffer(frames, &buffer));
                const float gain = monitorGain.load();
                float peak = 0;
                for (UINT32 i = 0; i < frames; ++i) {
                    const float value = example[position++] * volume.next(gain);
                    peak = std::max(peak, std::abs(value));
                    format.pack(buffer + i * format.stride, {value, value});
                }
                check(renderer->ReleaseBuffer(frames, 0));
                recordPeak(outputPeak, peak);
                device.progress = GetTickCount64();
            }
            if (!device.started && !cancelled()) {
                device.start();
                sampleRate = static_cast<int>(format.rate);
                state = 2;
            }
            if (GetTickCount64() - device.progress > 2000) check(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
            const DWORD wake = WaitForMultipleObjects(2, events, FALSE, 100);
            if (wake == WAIT_FAILED) check(HRESULT_FROM_WIN32(GetLastError()));
        }
    }

    void run() {
        Apartment apartment;
        check(apartment.hr);
        auto enumerator = devices();
        if (cancelled()) return;
        if (!input[0]) return playExample(enumerator.Get());
        Sink main, preview;
        // Reverse destruction order closes capture before either sink.
        Endpoint source;
        ComPtr<IAudioCaptureClient> capture;
        const bool dual = monitor[0] != 0;
        source.open(enumerator.Get(), input, eCapture);
        check(source.client->GetService(IID_PPV_ARGS(&capture)));
        if (cancelled()) return;
        if (!output[0]) return calibrate(source, capture.Get());
        main.open(enumerator.Get(), output, source);
        if (dual && !cancelled()) preview.open(enumerator.Get(), monitor, source);
        if (cancelled()) return;

        const unsigned rate = source.format.rate;
        keyveil::Processor processor(rate);
        CaptureBuffer buffer(source);
        PathLatency path(rate, source.period, main.device.format.rate);
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        const double tickMs = 1000.0 / static_cast<double>(frequency.QuadPart);
        unsigned dspFrames = 0;
        HANDLE events[] = {cancel.handle, source.event.handle,
                           main.device.event.handle, preview.device.event.handle};
        Scheduler priority;
        if (cancelled()) return;
        main.device.start();
        if (dual && !cancelled()) preview.device.start();
        if (cancelled()) return;
        source.start();
        const ULONGLONG start = source.progress;
        sampleRate = static_cast<int>(rate);
        state = 2;

        for (;;) {
            const DWORD wake = WaitForMultipleObjects(dual ? 4 : 3, events, FALSE, 100);
            if (wake == WAIT_OBJECT_0) return;
            if (wake == WAIT_FAILED) check(HRESULT_FROM_WIN32(GetLastError()));

            // Service every endpoint on each wake so simultaneous events
            // cannot starve the last device. Limit catch-up work per pass.
            for (unsigned packet = 0; packet < 16 && !cancelled(); ++packet) {
                const uint64_t gaps = buffer.gaps;
                const unsigned frames = buffer.read(source, capture.Get());
                if (!frames) break;
                if (buffer.gaps != gaps) {
                    discontinuity(processor, *main.stream, preview.stream.get(), path);
                    latency = 0;
                }
                path.received(buffer.timestamp, frames);
                const auto active = controls.snapshot();
                processor.process(buffer.planes, buffer.channels, frames, active);
                const auto stats = processor.metrics();
                detections = stats.detections;
                decoys = stats.decoys;
                recordPeak(inputPeak, stats.inputPeak);
                recordPeak(outputPeak, stats.outputPeak);
                dspFrames = active.strength > 0 ? processor.latencyFrames() : 0;
                const float* r = buffer.planes[buffer.channels - 1];
                main.stream->push(buffer.planes[0], r, frames);
                if (dual) preview.stream->push(buffer.planes[0], r, frames);
            }
            if (cancelled()) return;
            const unsigned written = main.fill(1.f);
            if (written && main.stream->playing()) {
                LARGE_INTEGER tick{};
                QueryPerformanceCounter(&tick);
                latency = path.submitted(static_cast<double>(tick.QuadPart) * tickMs,
                                         main.stream->queued(), dspFrames, main.depth, written);
            }
            if (dual && !cancelled()) preview.fill(monitorGain.load());
            underruns = main.stream->underruns + (dual ? preview.stream->underruns : 0);
            overruns = buffer.gaps + main.stream->overruns + (dual ? preview.stream->overruns : 0);
            const ULONGLONG now = GetTickCount64();
            elapsedMs = static_cast<unsigned>(std::min<ULONGLONG>(now - start, UINT32_MAX));
            if (now - source.progress > 2000 || now - main.device.progress > 2000 ||
                (dual && now - preview.device.progress > 2000))
                check(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        }
    }

    static unsigned __stdcall worker(void* arg) noexcept {
        auto& session = *static_cast<Session*>(arg);
        HRESULT result = S_OK;
        try { session.run(); }
        catch (HRESULT hr) { result = hr; }
        catch (const std::bad_alloc&) { result = E_OUTOFMEMORY; }
        catch (...) { result = E_FAIL; }
        session.error = result;
        session.state = FAILED(result) ? 3 : 0;
        return 0;
    }
};

Session* current = nullptr;
HANDLE thread = nullptr;

bool reap(DWORD waitMs) noexcept {
    if (!thread) return true;
    if (WaitForSingleObject(thread, waitMs) != WAIT_OBJECT_0) return false;
    CloseHandle(thread);
    thread = nullptr;
    delete current;
    current = nullptr;
    return true;
}

bool validLevel(float x) { return x >= 0 && x <= 1; }
bool validId(const wchar_t* s) { return s && *s && wcsnlen_s(s, 1024) < 1024; }
bool validSettings(float sensitivity, float strength, int profile, float monitor, unsigned code) {
    return validLevel(sensitivity) && validLevel(strength) && profile >= 0 &&
           profile <= 2 && validLevel(monitor) && (!code || keyveil::validTone(code));
}
} // namespace

KV_API int __cdecl kv_version() { return 1; }

KV_API int __cdecl kv_devices(int capture, KvEndpoint* dest, int capacity) {
    if (capacity < 0 || (capacity && !dest) || (capture != 0 && capture != 1))
        return E_INVALIDARG;
    try { return enumerate(capture ? eCapture : eRender, dest, capacity); }
    catch (HRESULT hr) { return hr; }
    catch (...) { return E_FAIL; }
}

static int launch(const wchar_t* inputId, const wchar_t* outputId, const wchar_t* monitorId,
                  float sensitivity, float strength, int profile, int guard, float monitorGain,
                  unsigned toneCode, int quiet) {
    if (!validSettings(sensitivity, strength, profile, monitorGain, toneCode))
        return E_INVALIDARG;
    if (current && !reap(current->state == 0 || current->state == 3 ? 20 : 0))
        return HRESULT_FROM_WIN32(ERROR_BUSY);
    try {
        const keyveil::Settings initial{sensitivity, strength, profile, guard != 0, toneCode, quiet != 0};
        auto session = std::make_unique<Session>(initial, monitorGain);
        if (inputId) wcscpy_s(session->input, inputId);
        if (outputId) wcscpy_s(session->output, outputId);
        if (monitorId) wcscpy_s(session->monitor, monitorId);
        thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, Session::worker, session.get(), 0, nullptr));
        if (!thread) return E_OUTOFMEMORY;
        current = session.release();
        return S_OK;
    }
    catch (HRESULT hr) { return hr; }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    catch (...) { return E_FAIL; }
}

KV_API int __cdecl kv_start(const wchar_t* inputId, const wchar_t* outputId,
                           const wchar_t* monitorId, float sensitivity, float strength,
                           int profile, int guard, float monitorGain, uint32_t toneCode, int quiet) {
    if (!validId(inputId) || !validId(outputId) || !_wcsicmp(inputId, outputId)) return E_INVALIDARG;
    if (monitorId && *monitorId && (!validId(monitorId) || !_wcsicmp(outputId, monitorId) ||
                                   !_wcsicmp(inputId, monitorId))) return E_INVALIDARG;
    return launch(inputId, outputId, monitorId, sensitivity, strength, profile, guard, monitorGain,
                  toneCode, quiet);
}

KV_API int __cdecl kv_preview(const wchar_t* outputId, float sensitivity, float strength,
                             int profile, int guard, float gain, uint32_t toneCode, int quiet) {
    if (!validId(outputId)) return E_INVALIDARG;
    return launch(nullptr, outputId, nullptr, sensitivity, strength, profile, guard, gain, toneCode, quiet);
}

KV_API int __cdecl kv_calibrate(const wchar_t* inputId) {
    if (!validId(inputId)) return E_INVALIDARG;
    return launch(inputId, nullptr, nullptr, 0, 0, 0, 0, 0, 0, 0);
}

KV_API void __cdecl kv_update(float sensitivity, float strength, int profile, int guard,
                              float monitorGain, uint32_t toneCode, int quiet) {
    if (current && validSettings(sensitivity, strength, profile, monitorGain, toneCode)) {
        current->controls.store({sensitivity, strength, profile, guard != 0, toneCode, quiet != 0});
        current->monitorGain = monitorGain;
    }
}

KV_API void __cdecl kv_stats(KvStats* dest) {
    if (!dest) return;
    *dest = {};
    if (!current) return;
    auto& s = *current;
    if (s.cancelled()) { reap(0); return; }
    dest->state = s.state;
    dest->error = s.error;
    dest->sampleRate = s.sampleRate;
    dest->latencyMs = s.latency;
    dest->inputPeak = s.inputPeak.exchange(0);
    dest->outputPeak = s.outputPeak.exchange(0);
    dest->detections = s.detections;
    dest->decoys = s.decoys;
    dest->underruns = s.underruns;
    dest->overruns = s.overruns;
    dest->calibrationHits = s.calibrationHits;
    dest->toneCode = s.resultTone;
    dest->elapsedMs = s.elapsedMs;
}

KV_API void __cdecl kv_stop() {
    if (!current) return;
    SetEvent(current->cancel.handle);
    // Never tear down another thread's COM interfaces. During unusually slow
    // driver cleanup keep ownership until the next stats, stop or start call.
    reap(250);
}
