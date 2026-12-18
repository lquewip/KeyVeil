# KeyVeil

**Real-time keystroke sound masking for OBS Studio and Windows.**

[한국어](README.ko.md) · [Download the beta](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.1) · [Share a test result](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml) · [Fork the engine](https://github.com/lquewip/KeyVeil/fork)

A microphone can pick up more than your voice. KeyVeil listens for the short impact of a key, softens it, and mixes in synthetic taps with different timings and tones. **It works on audio alone.** It never reads which keys you press.

[![Listen to three seconds of synthetic typing followed by the same three seconds with KeyVeil. The extra taps are visible in green.](assets/waveform.svg)](https://raw.githubusercontent.com/lquewip/KeyVeil/main/assets/KeyVeil-AB.wav)

[Listen to the 6-second WAV](https://raw.githubusercontent.com/lquewip/KeyVeil/main/assets/KeyVeil-AB.wav) · **0:00** original synthetic typing · **0:03** same phrase through the default filter. Listen for the extra taps in the pauses. No user recording is included.

> [!IMPORTANT]
> This is a privacy experiment. We have measured audio timing and detector behavior. We have **not** shown that the filter prevents a model from recovering text. Other microphones and unfiltered tracks remain exposed. Mute before entering sensitive information.

## Choose one route

| Where you need it | Download for Windows x64 | How the audio gets there |
| --- | --- | --- |
| Streaming or recording in OBS Studio | [OBS filter + setup](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.1/KeyVeil-OBS-0.1.0-beta.1-win-x64.zip) | Add a filter directly to the microphone source. No virtual cable required. |
| Calls, voice chat or headphone monitoring | [Windows tray app](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.1/KeyVeil-Desktop-0.1.0-beta.1-win-x64.zip) | Route the processed signal to a playback device. Other apps need a virtual cable. |

The beta binaries are unsigned. The desktop app and OBS installer use .NET Framework 4.8. [Verify the SHA-256 checksums](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.1/SHA256SUMS.txt) or [build from source](CONTRIBUTING.md).

### OBS Studio

1. Exit OBS. Extract the OBS ZIP and run `KeyVeil-OBS-Setup.exe`. Check the OBS version and select **Install filter**.
2. In the Audio Mixer, open your microphone's **Filters → + → KeyVeil — Keyboard Privacy**.
3. Make a short local recording while speaking and tapping. Check that the same microphone isn't also going to an unfiltered track.

For monitoring, choose a device under **Settings → Audio → Advanced** and use **Advanced Audio Properties** in the mixer. Start with headphones at low volume. [Install, remove or use portable OBS](docs/obs-setup.md).

<details>
<summary>Show the OBS installer and version selector</summary>

![KeyVeil OBS setup with the two Windows plugin layouts. Example for a machine without a detected OBS installation.](assets/setup-en.png)

</details>

### Windows tray app

1. Extract the entire desktop ZIP. Run `KeyVeil.exe` and choose **Preview** to hear the effect before opening the mic.
2. Select your physical microphone. For calls, route it as shown below using a separate virtual audio cable such as [VB-CABLE](https://vb-audio.com/Cable/).
3. Select **Start masking**. In your call app, switch its microphone to the cable's recording end. Optionally enable **Headphone monitoring** on a different device before starting.

| Physical source | KeyVeil processed output | Microphone in the call app |
| --- | --- | --- |
| Your microphone | `CABLE Input` | `CABLE Output` |

![KeyVeil processing a USB microphone into CABLE Input with the Balanced sound, sensitivity 58% and strength 65%.](assets/desktop-en.png)

*The app UI is rendered with example devices and simulated readings. The delay display estimates the local audio path. Your hardware, virtual cable and call app add their own latency.*

Closing the window hides it in the tray by default. **Stop audio** ends the route. **Ctrl+Q** quits. The app does not replace the system microphone or install a driver. [Desktop guide and troubleshooting](docs/desktop.txt).

<details>
<summary>Match the decoys to your own keyboard in eight seconds</summary>

Stop the route and select **Match my keyboard**. Tap different keys naturally in a quiet room. Don't speak or type a password. Apply the result to save a six-digit summary of pitch, brightness and decay. You can enter the same code in OBS under **Timbre code**.

![Completed keyboard calibration showing an example six-digit code awaiting approval.](assets/tone-en.png)

The calibration runs locally. No audio samples or per-key profiles are saved. Select a preset to stop using the code or choose **Forget custom sound** to remove it.

</details>

## What happens to a tap?

1. **Detect.** An adaptive detector looks for a rapid rise and decay across frequency bands. It can also respond to consonants and mouse clicks.
2. **Cover the onset.** A 6 ms delay line holds the original audio for 288 samples at 48 kHz. That gives the detector time to place a synthetic impact just ahead of the delayed tap.
3. **Vary the sound.** The engine briefly attenuates the original, especially at higher frequencies. Five resonances and a short burst of friction noise create different impacts and releases. Optional independent groups of taps mimic a typing rhythm without generating text.

Speech triggering the filter? Lower **Sensitivity**. Decoys too prominent? Lower **Strength**. **Attenuation only** disables synthesis, leaving more of the original timing audible.

The idea is motivated by [research on acoustic keystroke classification](https://arxiv.org/abs/2308.01074) and [context-based correction of noisy predictions](https://www.usenix.org/conference/woot25/presentation/ayati). Whether extra rhythms help against those methods is an open question.

## What we've measured

| Offline test | Result |
| --- | --- |
| 768 isolated synthetic taps at six sample rates | The synthetic onset led the delayed original by 0.60–1.81 ms. |
| Synthetic taps mixed with two speech recordings | 101/110 matched at −10 dB relative to speech and 85/110 at −15 dB. Each mix level produced 11 additional triggers. |
| Speech alone, same recordings | 0.73 and 0.92 unintended triggers per second. |
| Native OBS integration | Tested with libobs 30.2.3 and 33.0.3, mono through 7.1, using synthetic audio. |

These clips also informed tuning. Counts measure audio events, not typed characters or security effectiveness. Physical microphones and end-to-end call routing still need field tests. [Method, sources and limits](docs/measurements.md).

## Help test it or build on it

**One minute of feedback is useful.** Speak for ten seconds, tap for ten, then try both together. [Tell us what you heard](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml). A short description of the keyboard, mic distance and troublesome sounds is enough. Please keep recordings, typed text and device IDs private.

The [MIT-licensed C++17 engine](engine/KeyVeil.h) has no OBS, Windows or ML dependencies. To try a change with a C++17 compiler, [fork KeyVeil](https://github.com/lquewip/KeyVeil/fork) and run these commands from the repository root.

```sh
c++ -std=c++17 -O2 -Iengine engine/KeyVeil.cpp tests/engine_tests.cpp -o keyveil-test
./keyveil-test
```

Good first experiments include reducing speech triggers without missing quiet switches, comparing mic positions and building another audio-host adapter. [Contributor guide and Windows builds](CONTRIBUTING.md).

## License

[MIT](LICENSE) for the standalone engine, Windows app and WASAPI backend. [GPL-2.0-or-later](obs/LICENSE) for the OBS integration and plugin distribution. [Component boundaries](LICENSING.md). KeyVeil is independent of the OBS Project and VB-Audio.
