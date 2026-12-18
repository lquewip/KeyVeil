# KeyVeil

**Real-time keystroke sound masking for OBS Studio and Windows.**

[한국어 설치 안내](README.ko.md) · [Download for OBS](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-OBS-0.1.0-beta.3-win-x64.zip) · [Download for Windows calls](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-Desktop-0.1.0-beta.3-win-x64.zip) · [Give feedback](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml) · [Fork](https://github.com/lquewip/KeyVeil/fork)

A microphone can pick up more than your voice. KeyVeil listens for a key's impact, softens it and mixes in decoys made from real mechanical switch recordings. **It works on audio alone.** It never reads which keys you press.

**Hear the difference in 6 seconds.** Press ▶ and click the speaker icon to turn on sound. GitHub may start the video muted.

https://github.com/user-attachments/assets/a63cd26f-3966-420f-a707-2422abcaf321

**0:00** Mechanical keyboard · **0:03** The same recording with the default filter. Both halves have the same 3 dB boost. [Download the lossless comparison WAV](https://raw.githubusercontent.com/lquewip/KeyVeil/main/assets/KeyVeil-AB.wav)

![With the default OBS filter, single-key accuracy fell by 16–44 percentage points for an AI model trained on unfiltered audio. Mechanical keyboard recorded by phone, 97.0% to 65.6%. Laptop recorded by phone, 85.2% to 69.2%. Laptop in a recorded video call, 79.6% to 35.5%.](assets/keyveil-obs-results-en.png)

Results vary with the recording setup and the audio used to train the AI. Other recorders and unfiltered tracks still capture the original sound.

> [!IMPORTANT]
> **Mute your microphone before entering sensitive information.**
>
> Think of KeyVeil as an airbag. An airbag can reduce injuries in a crash, but it can’t prevent the crash. Even with KeyVeil on, someone may still be able to tell which keys you pressed.

## Download and open KeyVeil

**Click one ZIP below on a 64-bit Windows PC.** No GitHub account or developer tools are needed.

| I want to… | Download one ZIP | Open after extracting |
| --- | --- | --- |
| Stream or record in OBS Studio | **[Download OBS filter](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-OBS-0.1.0-beta.3-win-x64.zip)** | `KeyVeil-OBS-Setup.exe` in `KeyVeil-OBS` |
| Use voice chat, calls or headphones | **[Download Windows app](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-Desktop-0.1.0-beta.3-win-x64.zip)** | `KeyVeil.exe` in `KeyVeil` |

1. Open **Downloads** in File Explorer. Right-click the downloaded ZIP, choose **Extract All…** and select **Extract**.
2. Open the extracted folder and double-click the application in the last column. Windows may hide the `.exe` ending. Keep the other files alongside it.
3. Follow the matching section below. OBS works directly. Sending audio to a separate call app requires a virtual audio cable.

**Already on the [GitHub release page](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.3)?** Expand **Assets** and choose the file starting with `KeyVeil-OBS-` or `KeyVeil-Desktop-`. You can skip `SHA256SUMS.txt` and anything labeled **source**. The green **Code → Download ZIP** button gives you the source files. If you see folders like `engine` and `tests`, use a download link above.

The filter targets 64-bit OBS Studio 30.2.3 or newer. The desktop app and OBS installer use .NET Framework 4.8. Windows may warn you because the beta binaries are unsigned. [Verify the SHA-256 checksums](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/SHA256SUMS.txt) or [build from source](CONTRIBUTING.md).

### OBS Studio

**Add KeyVeil directly to your OBS microphone.** No virtual cable or companion app is required. See the [recording tests on OBS 30.2.3 and 33.0.3](docs/measurements.md#obs-studio-recordings).

**Upgrading from beta 1 or 2?** Close OBS and use the installer from your current version to **Remove filter** first. If you lost it, download the matching OBS ZIP from [beta 1](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.1) or [beta 2](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.2).

1. Exit OBS completely. In `KeyVeil-OBS-Setup.exe`, check your OBS version and select **Install filter**. Confirm the path and keep the installer for removal.
2. Reopen OBS. In the Audio Mixer, open your microphone's **Filters → + → KeyVeil — Keyboard Privacy**.
3. Make a short local recording while speaking and tapping. If both **Mic/Aux** and **Audio Input Capture** use the same mic, an unfiltered copy may reach the stream. Check that only the filtered source feeds your streaming track.

For monitoring, choose a device under **Settings → Audio → Advanced** and use **Advanced Audio Properties** in the mixer. Start with headphones at low volume. [Install, remove or use portable OBS](docs/obs-setup.md).

<details>
<summary>Show the OBS installer and version selector</summary>

![KeyVeil OBS setup with the two Windows plugin layouts. Example for a machine without a detected OBS installation.](assets/setup-en.png)

</details>

### Windows tray app

1. In `KeyVeil.exe`, choose **Preview**, select your headphones and press **Play** at low volume. This six-second example works with the microphone off.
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
3. **Vary the sound.** The engine mixes short [MX Brown and MX Blue recordings](docs/sounds.md) with randomized resonances. Pitch, brightness, decay and stereo position change with each tap. A new impact cancels a pending extra tap so fast typing stays intelligible. Optional groups of independent taps mimic a typing rhythm without generating text.

Speech triggering the filter? Lower **Sensitivity**. Decoys too prominent? Lower **Strength**. **Attenuation only** disables synthesis, leaving more of the original timing audible.

**Which switches are in the demo?** The input is MX Brown. **Mechanical** layers a Blue click over Brown impacts and returns. **Soft** omits the Blue click and rolls off the high end. **Balanced** alternates between the two textures. Calibration adjusts pitch, brightness and decay. It does not identify a switch model.

The idea is motivated by [research on acoustic keystroke classification](https://arxiv.org/abs/2308.01074) and [context-based correction of noisy predictions](https://www.usenix.org/conference/woot25/presentation/ayati). Whether extra rhythms help against those methods is an open question.

## Sound detection and filter delay

| Offline test | Result |
| --- | --- |
| 768 isolated synthetic taps at six sample rates | The synthetic onset led the delayed original by 0.60–1.81 ms. |
| Synthetic taps mixed with two speech recordings | 101/110 matched at −10 dB relative to speech and 85/110 at −15 dB. Each mix level produced 11 additional triggers. |
| Speech alone, same recordings | 0.73 and 0.92 unintended triggers per second. |
| [Six-track recordings in OBS Studio 30.2.3 and 33.0.3](docs/measurements.md#obs-studio-recordings) | The filter added 288 samples (6 ms) at 48 kHz and 265 samples at 44.1 kHz. |

We also used these recordings to tune the filter. Physical microphones and end-to-end call routing still need field tests. [Method, sources and limits](docs/measurements.md).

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
