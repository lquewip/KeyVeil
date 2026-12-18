# Contributing to KeyVeil

English and Korean are both welcome. [Share a field test](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml) or [fork the project](https://github.com/lquewip/KeyVeil/fork).

## Try one small experiment

| Question | Start here | What to report |
| --- | --- | --- |
| Can we reduce speech triggers without losing quiet taps? | [Detector](engine/KeyVeil.cpp) and [recordings](tests/fixtures.cpp) | Matched contacts, extra events, input levels and any tradeoff |
| Could the synthetic sound fit another keyboard? | `Voice` and `Calibrator` in the [engine](engine/KeyVeil.cpp) | A generated A/B example, peak level and CPU time |
| Could another host use this? | [C++ interface](engine/KeyVeil.h) | Host, format, latency, mute and disconnect behavior |

A useful issue can be three sentences. Tell us what you tried, what you expected and what happened instead. Do not attach real conversations, passwords, private recordings, typed text, device IDs or unredacted logs.

## Start with the engine

The `engine/` directory needs only the C++17 standard library. Keep `Mechanical.inc` alongside the two C++ files. It contains a small precomputed bank of [CC0 switch sounds](docs/sounds.md). No media downloads are needed to build the engine.

```sh
c++ -std=c++17 -O2 -Iengine engine/KeyVeil.cpp tests/engine_tests.cpp -o keyveil-test
./keyveil-test
```

Or use an **x64 Native Tools Command Prompt for VS 2022**.

```bat
cl /nologo /std:c++17 /EHsc /O2 /utf-8 /Iengine engine\KeyVeil.cpp tests\engine_tests.cpp /Fe:keyveil-test.exe
keyveil-test.exe
```

A minimal mono integration looks like this.

```cpp
#include "KeyVeil.h"

struct MicrophoneFilter {
    keyveil::Processor processor{48000};  // Construct once outside the callback.
    keyveil::Settings settings{};

    void process(float* mono, unsigned frames) noexcept {
        float* planes[] = {mono};
        processor.process(planes, 1, frames, settings);
    }
};
```

Pass writable, planar float32 buffers on one audio thread per instance. The active path adds about 6 ms of delay. A strength of zero bypasses the engine. When the stream breaks, call `discontinuity()` before the next block. Construct a new processor outside the callback if the sample rate changes. The engine does not open audio devices.

## Build on Windows x64

Install Visual Studio 2022 Build Tools with Desktop development with C++, MSVC x64, a Windows SDK, MSBuild and Roslyn. The WPF app uses the Windows .NET Framework 4.8 runtime assemblies. You do not need the modern .NET SDK, NuGet, Qt or CMake. Run these PowerShell commands from the repository root.

```powershell
# Build both editions and the OBS installer
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1

# Run engine, router, UI, libobs 30 and 33, and installer tests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Test

# Build and test just the Windows application, without OBS downloads
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-desktop.ps1 -Test

# Optional recording benchmark, requires ffmpeg.exe on PATH
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\test-recordings.ps1
```

Outputs land in `build/desktop`, `build/obs` and `build/setup`. The OBS build uses version-pinned official headers. Integration tests also download official OBS binaries. Downloads use `curl.exe`, `tar.exe` and SHA-256 checks. The cache stays in `.deps/`. Tests can enumerate audio endpoints but use simulated or offline audio. Setup tests use a scratch folder only.

To rebuild the documentation media after a full test, run `.\scripts\readme-assets.ps1`. For release ZIPs and checksums, run `.\build.ps1 -Package` from a clean Git checkout. Packaging recompiles and tests, checks the embedded DLL against the loose plugin, and includes the matching Git source archive in the OBS ZIP. It never publishes files.

## Before a pull request

Keep changes focused. Explain the user-visible difference, list the checks you ran and call out any untested hardware. A fixed seed is useful in a test. Production synthesis should remain randomized. Keep processing local and avoid logging audio, individual keystrokes or per-key profiles. Preserve the [license of each component](LICENSING.md).

## 한국어 안내

코드가 없어도 좋습니다. [사용 후기](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml)에 마이크와 키보드의 종류, 대략적인 거리, 감도, 불편했던 상황을 적어 주세요. 입력한 내용이나 사적인 녹음은 올리지 마세요.

엔진만 실험하려면 `engine/` 폴더 전체와 `tests/engine_tests.cpp`부터 보세요. 위의 C++17 명령으로 시작할 수 있습니다. Windows 전체 빌드는 저장소 루트에서 `.\build.ps1 -Test`로 확인합니다. [공개 녹음 시험](docs/recordings.md)은 선택 사항입니다. 변경 전후 결과와 시험하지 못한 조건을 함께 적어 주시면 리뷰에 도움이 됩니다.
