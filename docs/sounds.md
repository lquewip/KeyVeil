# Mechanical keyboard recordings

KeyVeil uses two [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) recordings from Freesound. The application ships with short processed excerpts. It never downloads sounds at runtime.

| Recording | Author | Use |
| --- | --- | --- |
| [Mechanical Keyboard Cherry MX Brown](https://freesound.org/people/majod/sounds/400167/) | majod | The preview and 18 short impacts |
| [Single Mechanical Keyboard Tap](https://freesound.org/people/Professor-Syntax/sounds/523768/) | Professor-Syntax | Two short MX Blue click and return sounds |

## What you hear

The first three seconds of the example use the Brown recording from 0.180 to 2.795 seconds, mixed to mono at 48 kHz. We faded the edges, set the peak to −6 dBFS and added silence to fill three seconds. The second half feeds that **same PCM** through the default filter with seed `20261218`. The embedded video has a uniform 3 dB boost on both halves. [Download the comparison WAV](../assets/KeyVeil-AB.wav) to hear the original gain. The Windows preview uses the selected settings and a fresh random sequence. Neither example opens a microphone.

The decoys use 60 ms excerpts from **other parts** of the Brown recording and the two Blue sounds. We selected the samples by ear and by their envelopes. The 12 stronger hits and six lighter returns are acoustic categories. They have no key labels. The engine changes playback speed, brightness, envelope, stereo position and the mixture of recorded and synthesized sounds. Repeated patterns may still be identifiable.

The source clips stay separate from the seven recordings used in the [optional regression test](recordings.md). Those test recordings are never bundled. Matching a keyboard stores only a coarse timbre code if the user applies it. The app does not keep a recording or build a library from the user's keys.

## Reproduce the audio

Normal builds use `audio/Preview.wav` and `engine/Mechanical.inc` directly. To regenerate those files, use [prepare-sounds.py](../scripts/prepare-sounds.py) with Python 3 and FFmpeg. It downloads the public HQ MP3 previews, verifies their SHA-256 digests and writes the two derived files. Decoder versions may round individual samples differently. Review any changes before committing.

```powershell
python scripts/prepare-sounds.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-desktop.ps1 -Test
```

The second command renders `build/desktop/KeyVeil-AB.wav` through [the same code](../audio/Preview.cpp) as the Windows app. When updating the README, use the [full build and media steps](../CONTRIBUTING.md) and replace the GitHub video attachment separately.

## 한국어 안내

비교음 앞 3초는 majod가 CC0로 공개한 Cherry MX 갈축 타건 녹음입니다. 시작과 끝을 다듬고 최대 음량을 맞춘 뒤 앞뒤에 무음을 넣었습니다. 뒤 3초에는 같은 녹음에 기본 설정을 적용했습니다. 영상은 두 구간 모두 3dB 높였고 WAV는 원래 음량입니다.

위장음은 비교음에 사용하지 않은 갈축 구간에서 고른 강한 타격 12개와 가벼운 복귀음 6개, Professor-Syntax가 CC0로 공개한 청축 소리 2개를 바탕으로 만듭니다. 각 조각은 60ms이며 어떤 키를 눌렀는지 표시한 데이터는 없습니다. 위장음이 반복되는 특징을 분석할 가능성은 남아 있습니다. 실제 입력 추론을 얼마나 방해하는지는 별도로 검증해야 합니다.

실행 중에는 소리를 내려받지 않습니다. 내 키보드에 맞추기를 사용해도 사용자의 녹음이나 키별 소리는 저장하지 않습니다. 적용한 경우에만 음색을 요약한 여섯 자리 코드를 저장합니다.
