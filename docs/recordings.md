<!-- SPDX-License-Identifier: MIT -->
# 공개 녹음으로 기본 설정 점검하기

일반 빌드와 별개인 개발용 테스트다. 실제 타이핑에서 효과가 작동하는지, 음성이나 선풍기 소리만으로도 마스킹이 시작되는지 비교한다. 마이크를 열거나 사용자 녹음을 수집하지 않는다.

Windows PowerShell 5.1에서 저장소 루트로 이동한다. Visual Studio 2022 Build Tools의 MSVC x64와 Windows SDK, PATH에 등록된 `curl.exe`와 `ffmpeg.exe`가 필요하다.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\test-recordings.ps1
```

첫 실행 시 아래 원본을 Wikimedia Commons에서 `.deps\recordings`로 내려받는다. 매번 스크립트에 고정한 SHA-256과 대조한다. 불일치 시 원본 이력과 사용 조건을 확인한 뒤 진행한다. 변환한 PCM, 테스트 실행 파일과 `results.csv`는 `build\recordings`에 있으며 재실행하면 덮어쓴다. 두 폴더 모두 Git에서 제외된다. 녹음과 변환본은 배포물에 포함하지 않는다.

## 녹음과 사용 조건

각 링크에서 저작자, 설명과 라이선스 원문을 확인할 수 있다.

| CSV id | 녹음과 출처 | 저작자 | 사용 조건 |
|---|---|---|---|
| Modelm | [IBM Model M 타이핑](https://commons.wikimedia.org/wiki/File:Modelm.ogg) | Cpuwhiz13 | 퍼블릭 도메인 |
| Laptop_keyboard | [노트북 타이핑과 배경 새소리](https://commons.wikimedia.org/wiki/File:Laptop_keyboard.ogg) | russiandoll / PDSounds | 퍼블릭 도메인 |
| Keyboard_noise | [데스크톱 키보드](https://commons.wikimedia.org/wiki/File:Keyboard_noise.ogg) | Yuyudevil로 추정 | 퍼블릭 도메인 |
| Computer_keyboard | [무선 키보드](https://commons.wikimedia.org/wiki/File:Computer_keyboard.ogg) | russiandoll / PDSounds | 퍼블릭 도메인 |
| Alice_Arnold_voice | [Alice Arnold voice](https://commons.wikimedia.org/wiki/File:Alice_Arnold_voice.ogg) | Alice Arnold | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| Tony_Robinson_voice | [Tony Robinson voice](https://commons.wikimedia.org/wiki/File:Tony_Robinson_voice.ogg) | VocalEyes | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) |
| fan | [선풍기](https://commons.wikimedia.org/wiki/File:AT%26T_copper_fan_small_box.ogg) | Ranch9613 | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

## 공개 녹음 결과

이 녹음들은 엔진 조정에도 사용했다. 아래 수치는 같은 입력에서 코드 변경 전후의 동작을 비교하기 위한 기준이다. 외부 환경에서의 성능은 별도 검증이 필요하다.

| 입력 | 감지 횟수 | 초당 감지 | 합성음 수 | 변화량(dB) | 첫 8초 보정 후보 수 | 음색 코드 |
|---|---:|---:|---:|---:|---:|---:|
| Modelm | 202 | 5.716 | 835 | −5.424 | 3 | 없음 |
| Laptop_keyboard | 559 | 8.671 | 2307 | −11.364 | 41 | 347674 |
| Keyboard_noise | 89 | 3.888 | 380 | −26.551 | 14 | 465068 |
| Computer_keyboard | 674 | 8.050 | 2710 | −8.373 | 35 | 385279 |
| Alice_Arnold_voice | 11 | 0.728 | 43 | −28.675 | 2 | 없음 |
| Tony_Robinson_voice | 9 | 0.916 | 35 | −32.303 | 1 | 없음 |
| fan | 0 | 0.000 | 0 | −∞ | 0 | 없음 |
| voice_plus_Modelm | 36 | 2.384 | 141 | −16.368 | 4 | 없음 |

각 입력의 첫 8초를 별도 보정기에 넣었다. `cal_count`는 보정 후보 수이고 `cal_code`가 0이면 음색 코드가 생성되지 않았다. Modelm은 전체 녹음에서 마스킹이 작동했지만 첫 8초로는 보정하지 못했다. 아래 기본 설정 측정에는 보정 코드를 적용하지 않았다.

## 측정과 해석

`tests/fixtures.cpp`는 48 kHz 모노 float32로 변환한 각 녹음을 10 ms씩 처리한다. 매번 새 엔진에 기본 설정과 고정 시드 20261218을 쓴다. 원본별 레벨 차이를 유지한다. 추가 행 `voice_plus_Modelm`은 Alice Arnold 음성 전체에 같은 길이의 Modelm 첫 구간을 음성보다 RMS 기준 10 dB 낮게 섞은 것이다. 합산 피크가 1을 넘으면 전체를 같은 비율로 줄인다.

- `seconds`와 `input_rms_dbfs`는 입력 길이와 RMS 레벨이다.
- `detections`는 마스킹을 시작한 횟수, `per_second`는 이를 입력 초수로 나눈 값이다. `decoys`는 실제로 재생을 시작한 합성음 수다. 마지막에 엔진 지연만큼 무음을 추가한 시점까지 집계하므로 이후 예약된 소리는 제외된다.
- `difference_db`는 출력에서 `delay_frames`만큼 앞부분을 제거하고 입력 길이에 맞춰 구한 `20 log10(RMS(출력 − 입력) / RMS(입력))`이다. 값이 낮을수록 변화량이 작고 완전히 같으면 음의 무한대다. 감쇠와 추가한 소리가 모두 반영된다.

음성 단독에서 초당 반응이 많으면 말소리에도 합성음이 끼어들 수 있다. 키보드 단독에서 반응과 변화량이 모두 작으면 해당 녹음에 대한 효과가 약할 수 있다. 자동 합격 기준은 없으며 실행 성공은 측정 완료를 뜻한다. 파일마다 녹음 레벨과 압축 방식이 다르고 타건 시각 정답도 없다. 혼합 행에서는 어떤 소리에 반응했는지 구분할 수 없다. 이 수치로 감지 정확도, 음성 품질, 개인정보 보호 효과를 판단할 수 없다.

## 말소리에 합성 타건음을 섞은 시간 비교

같은 스크립트가 `build\recordings\contacts.csv`도 생성한다. Alice 음성 첫 14초와 Tony 음성 첫 8초에 각각 2초마다 같은 합성 타건음 10개를 반복했다. 짧은 잡음과 감쇠하는 사인파 두 개로 만든 소리다. 전체 구간 RMS 기준으로 타건음을 음성보다 10 dB 또는 15 dB 낮게 설정했다. 피크 제한을 위해 혼합 신호를 줄일 때는 타건음 단독과 음성 단독에도 같은 배율을 적용했다.

| 화자 | 타건음 상대 레벨 | 혼합 시각 일치 / 전체 | 혼합 추가 반응 | 타건음 단독 일치 / 추가 | 음성 단독 일치 / 추가 |
|---|---:|---:|---:|---:|---:|
| Alice | −10 dB | 63 / 70 | 8 | 70 / 0 | 0 / 10 |
| Alice | −15 dB | 52 / 70 | 7 | 70 / 0 | 0 / 11 |
| Tony | −10 dB | 38 / 40 | 3 | 40 / 0 | 0 / 8 |
| Tony | −15 dB | 33 / 40 | 4 | 40 / 0 | 0 / 8 |

감지 횟수가 증가한 1 ms 입력 블록의 시작점을 감지 시각으로 삼는다. 각 합성음 시작부터 320프레임 미만(약 6.67 ms)에 해당하는 감지를 최대 한 번 일치로 집계한다. 나머지는 추가 반응으로 센다. 음성 단독에도 같은 시간 구간을 적용해 우연히 겹친 반응을 확인했다. 고정된 합성음과 반복 간격을 사용했으므로 실제 타건 감지 정확도나 보호 효과를 나타내지 않는다.
