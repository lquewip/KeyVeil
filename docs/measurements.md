# How to interpret the beta tests

[한국어 측정 기록과 원본 출처](recordings.md) · [Build commands](../CONTRIBUTING.md)

These tests ask when the engine reacts, how it changes audio, and whether it runs correctly in the supported hosts. They do not measure the probability that typed text can be recovered. No recognition model is included.

## Timing

The detector looks at half-millisecond intervals with about 3.5 ms of subsequent context. The active signal path retains roughly 6 ms of input, or 288 frames at 48 kHz. A detected event can therefore start a synthetic impact before the original leaves the buffer. An active OBS filter preserves packet sizes and timestamps and delays the audio samples. Zero strength in OBS passes valid input through immediately. Re-enabling fills the delay line again.

[The timing test](../tests/engine_tests.cpp) places one bright synthetic impact after silence and finds the first output sample above −80 dBFS. It varies the seed and contact position 128 times at each of 16, 22.05, 44.1, 48, 96 and 192 kHz. In these 768 cases the synthetic event began 0.60–1.81 ms **before the delayed contact**. The median lead at 48 kHz was 1.21 ms. This does not establish a reliable lead on every real keyboard.

The Windows app estimates its local path delay from the capture packet timestamp, queue depth, DSP delay and playback padding. The estimate uses a fallback when the timestamp is unreliable. It excludes physical hardware, the internal delay of virtual devices, conferencing software and network transport. The README screenshot uses simulated readings.

## Listening example

The [six-second comparison](../assets/KeyVeil-AB.wav) uses a [real MX Brown recording](sounds.md) and the default Balanced profile. At 48 kHz the unprocessed half matches all 144,000 samples from the embedded reference. RMS levels are −31.60 and −31.17 dBFS, with peaks of −6.02 and −7.97 dBFS. The input produced 25 detected events. The 60 sounds added include impacts, rebounds and lighter returns. Neither number measures the actual key count.

## What happens when you speak?

[The optional recording test](../scripts/test-recordings.ps1) uses seven public clips, two controlled levels of synthetic taps mixed with speech, and a mix of a voice and an actual keyboard. See [sources, licenses, complete measurements and settings](recordings.md). The engine was tuned using these same clips. They are useful for regression checks and unsuitable as an independent evaluation.

For the controlled test, ten synthesized impacts repeat every two seconds. The speech tracks last 14 and 8 seconds. Levels are RMS ratios over the whole test interval. Each known onset can match one trigger within the following 320 frames at 48 kHz, about 6.67 ms. The recorded trigger time is the beginning of the 1 ms processing block in which the counter advanced.

| Tap level relative to speech | Timed matches | Additional triggers |
| --- | ---: | ---: |
| −10 dB | 101 / 110 | 11 |
| −15 dB | 85 / 110 | 11 |

The isolated synthetic taps matched in all 110 windows for each setting. Neither isolated speech track produced a trigger inside the matching windows. Over the full voice-only files, the two speakers triggered the filter 0.73 and 0.92 times per second. A fan-only clip produced zero triggers. Loud consonants and mouse clicks can resemble taps.

Four real keyboard recordings produced 3.89–8.67 triggers per second. There is no ground-truth count of physical key presses in those clips. A switch press and release can trigger separately. The first eight seconds of three clips produced a timbre code. The Model M clip yielded only three qualifying events in that interval, below the six required.

## Integration checks

- The Windows router tests simulate unlike sample rates, opposing device clock errors, long render requests, gaps, gain ramps and separate monitor output. No actual capture or playback stream opens during the tests.
- The WPF tests use sample devices and simulated readings. They exercise route checks, device loss, calibration, preview cancellation, preferences and the English and Korean screens.
- The OBS test host loads the actual plugin with libobs 30.2.3 and 33.0.3. Tests cover seven channel layouts, low-frequency effects, rate changes, bypass and reactivation. These checks do not exercise a live broadcast.
- Installer tests create temporary versions of both OBS folder layouts and verify byte equality, partial writes, competing installations, unknown files and removal.

A useful next result is a real headset and keyboard test with the call app's own noise suppression enabled and disabled. [Describe the difference](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml) without uploading private audio.
