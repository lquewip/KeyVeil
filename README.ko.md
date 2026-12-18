# KeyVeil

**OBS와 Windows에서 마이크에 섞인 키보드 소리를 실시간으로 가립니다.**

[English](README.md) · [OBS용 받기](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-OBS-0.1.0-beta.3-win-x64.zip) · [Windows 통화용 받기](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-Desktop-0.1.0-beta.3-win-x64.zip) · [사용 후기 남기기](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml) · [포크하기](https://github.com/lquewip/KeyVeil/fork)

통화 중 마이크에 들어간 타건음만으로 누른 키를 추정할 수 있다면, **같은 순간에 다른 타건음을 섞으면 어떨까요?** KeyVeil은 짧은 타격음을 감지해 원음을 잠깐 줄이고, 실제 기계식 키보드 녹음으로 만든 위장음을 겹칩니다. 어떤 키를 눌렀는지 읽지 않습니다.

**설치 없이 6초만 들어 보세요.** 아래 영상의 **▶ 재생**을 누르고 **스피커 아이콘**으로 음소거를 풀어 주세요. GitHub에서는 처음에 소리가 꺼져 있을 수 있습니다.

https://github.com/user-attachments/assets/a63cd26f-3966-420f-a707-2422abcaf321

**0:00** 기계식 키보드 원음 · **0:03** 같은 녹음에 기본 필터 적용. 두 구간 모두 음량을 3dB 높였습니다. [무손실 비교음 WAV 받기](https://raw.githubusercontent.com/lquewip/KeyVeil/main/assets/KeyVeil-AB.wav)

![OBS 기본 필터를 적용하자 원음으로 학습한 AI의 단일 키 정답률이 16~44%p 낮아졌습니다. 기계식 키보드·스마트폰 녹음 97.0% → 65.6%, 노트북·스마트폰 녹음 85.2% → 69.2%, 노트북·화상 회의 녹음 79.6% → 35.5%.](assets/keyveil-obs-results-ko.png)

결과는 녹음 환경과 AI가 학습한 소리에 따라 달라집니다. 다른 녹음기나 필터를 거치지 않은 트랙에는 원음이 그대로 남습니다.

> [!IMPORTANT]
> **민감한 정보를 입력할 때는 마이크를 음소거하세요.**
>
> 에어백은 사고 피해를 줄여 주지만 사고 자체를 막지는 못합니다. KeyVeil도 마찬가지입니다. 타건음을 가려도 누른 키가 드러날 수 있습니다.

## 다운로드부터 첫 실행까지

**64비트 Windows PC에서 아래 두 링크 중 하나만 누르세요.** GitHub 가입이나 개발 도구 설치 없이 받을 수 있습니다.

| 어디에서 쓰시나요? | 여기를 눌러 ZIP 받기 | 압축을 풀고 실행할 파일 |
| --- | --- | --- |
| OBS 방송·녹화 | **[OBS 필터 받기](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-OBS-0.1.0-beta.3-win-x64.zip)** | `KeyVeil-OBS` 폴더의 `KeyVeil-OBS-Setup.exe` |
| 음성 채팅·화상 회의·헤드폰 확인 | **[Windows 앱 받기](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/KeyVeil-Desktop-0.1.0-beta.3-win-x64.zip)** | `KeyVeil` 폴더의 `KeyVeil.exe` |

1. 파일 탐색기의 **다운로드** 폴더를 엽니다. 받은 ZIP 파일을 마우스 오른쪽 버튼으로 눌러 **압축 풀기**를 선택한 뒤, 열리는 창에서 저장할 위치를 확인하고 압축을 푸세요.
2. 압축이 풀린 폴더에서 위 표의 실행 파일을 두 번 누르세요. Windows 설정에 따라 이름 끝의 `.exe`가 안 보이면 종류가 **응용 프로그램**인 파일을 고르세요. 다른 파일도 같은 폴더에 두세요.
3. 아래에서 선택한 프로그램의 사용법을 따라 하세요. OBS는 바로 쓸 수 있습니다. 통화 앱으로 소리를 보내려면 별도 가상 오디오 케이블이 필요합니다.

**[GitHub 릴리스 페이지](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.3)를 열어 놓으셨나요?** 아래쪽 **Assets**를 펼쳐서 `KeyVeil-OBS-` 또는 `KeyVeil-Desktop-`으로 시작하는 파일을 고르세요. `SHA256SUMS.txt`와 이름에 **source**가 들어가는 파일은 실행에 필요 없습니다. 초록색 **Code → Download ZIP**은 개발자용 소스입니다. 압축을 풀었는데 `engine`, `tests` 같은 폴더가 보이고 실행 파일이 없다면 위 표에서 다시 받으세요.

OBS 필터는 OBS Studio 64비트 30.2.3 이상을 대상으로 합니다. 트레이 앱과 OBS 설치 프로그램은 .NET Framework 4.8을 사용합니다. 베타 파일은 코드 서명이 없어 Windows가 경고를 표시할 수 있습니다. [SHA-256 체크섬](https://github.com/lquewip/KeyVeil/releases/download/v0.1.0-beta.3/SHA256SUMS.txt)과 [직접 빌드하는 방법](CONTRIBUTING.md)을 확인할 수 있습니다.

### OBS에서 사용하기

**OBS 마이크에 바로 추가하는 필터입니다.** 가상 오디오 케이블이나 KeyVeil Windows 앱은 필요 없습니다. [OBS 30.2.3과 33.0.3에서 녹화로 확인한 결과](docs/measurements.md#obs-studio-recordings)를 볼 수 있습니다.

**베타 1·2에서 업데이트할 때** OBS를 종료하고 설치할 때 쓴 버전의 설치 파일에서 **필터 제거**를 먼저 누르세요. 설치 파일을 잃어버렸다면 [베타 1](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.1) 또는 [베타 2](https://github.com/lquewip/KeyVeil/releases/tag/v0.1.0-beta.2)에서 해당 OBS ZIP을 다시 받으세요.

1. OBS를 완전히 종료합니다. `KeyVeil-OBS-Setup.exe`에서 OBS 버전을 확인한 뒤 **필터 설치**를 누르고 경로를 확인합니다. 나중에 필터를 제거할 때 같은 설치 파일이 필요하니 보관하세요.
2. OBS를 다시 엽니다. 오디오 믹서의 마이크 메뉴에서 **필터 → + → KeyVeil — 키보드 소리 보호**를 선택합니다.
3. 말하면서 키보드를 몇 번 두드려 짧게 녹화해 보세요. 마이크가 **마이크/보조**와 **오디오 입력 캡처**에 중복으로 잡히면 원음이 섞일 수 있습니다. 방송 트랙에 필터를 건 소스만 들어가는지 확인하세요.

직접 들으려면 **설정 → 오디오 → 고급**에서 모니터링 장치를 정하고 믹서의 **오디오 고급 속성**에서 모니터링을 켭니다. 헤드폰으로 볼륨을 낮춰 시작하세요. [설치·제거와 포터블 OBS 안내](docs/obs-setup.md)

<details>
<summary>OBS 버전 선택과 설치 화면 보기</summary>

![OBS를 자동으로 찾지 못했을 때 버전을 직접 고를 수 있는 필터 설치 화면](assets/setup-ko.png)

</details>

### Windows에서 통화 앱에 연결하기

1. `KeyVeil.exe`에서 **효과 미리듣기**를 누르고 헤드폰을 선택합니다. 볼륨을 낮추고 **재생**을 누르면 마이크를 켜지 않고 6초 동안 전후 차이를 들을 수 있습니다.
2. 실제 마이크를 고르고, [VB-CABLE](https://vb-audio.com/Cable/) 같은 가상 오디오 케이블을 아래와 같이 연결합니다. 내 목소리도 들으려면 **헤드폰 모니터링**을 켜고 별도 장치를 고릅니다.
3. **마스킹 시작**을 누릅니다. 통화 앱의 마이크를 케이블 반대편으로 바꾸는 단계까지 마쳐야 상대방이 처리음을 듣습니다.

| 마이크 입력 | KeyVeil에서 고를 처리음 출력 | 통화 앱에서 고를 마이크 |
| --- | --- | --- |
| 실제 마이크 | `CABLE Input` | `CABLE Output` |

![USB 마이크를 CABLE Input으로 연결해 감도 58%, 강도 65%로 실행 중인 KeyVeil 화면](assets/desktop-ko.png)

*실제 앱 화면에 예시 장치와 모의 측정값을 표시했습니다. 화면의 지연은 PC 내부 경로의 추정치입니다. 장치 하드웨어·가상 케이블·통화 앱에서 더 늦어질 수 있습니다.*

창을 닫으면 기본적으로 트레이에 남습니다. **처리 중지**를 누르면 전송이 멈추고 **Ctrl+Q**로 완전히 종료합니다. Windows 기본 마이크 설정은 그대로 유지됩니다. [사용법과 문제 해결](docs/desktop.txt)

<details>
<summary>8초 동안 내 키보드에 맞춰 위장음 만들기</summary>

실행 중인 처리를 멈추고 **내 키보드에 맞추기**를 선택하세요. 말하지 않고 여러 키를 가볍게 두드리면 됩니다. 비밀번호는 입력하지 마세요. **적용**을 누르면 음높이·밝기·울림의 평균을 요약한 6자리 코드를 저장합니다. OBS 필터에도 같은 코드를 넣을 수 있습니다.

![음색 측정을 마치고 6자리 예시 코드를 적용하기 전의 화면](assets/tone-ko.png)

측정은 내 PC에서 처리하며 원음이나 키별 소리를 저장하지 않습니다. 기본 음색으로 바꾸면 코드 적용을 중단하고 **맞춤 음색 삭제**를 누르면 코드를 지웁니다.

</details>

## 첫 타건부터 겹칠 수 있는 이유

1. **감지** — 여러 주파수 대역에서 에너지가 갑자기 커졌다가 줄어드는 구간을 찾습니다. 자음이나 마우스 클릭에도 반응할 수 있습니다.
2. **6ms 지연** — 48kHz에서는 원음 288샘플을 잠시 보관합니다. 감지를 마친 뒤에도 출력할 원래 타건음의 시작보다 조금 앞에 합성음을 놓을 수 있습니다.
3. **위장음 만들기** — [갈축과 청축의 짧은 녹음](docs/sounds.md)에 공진과 마찰음을 섞고 음높이, 밝기, 울림과 좌우 위치를 바꿉니다. 빠르게 다음 타격이 들어오면 빈틈에 넣으려던 위장음은 취소합니다. 별도 위장음을 켜면 단어를 입력하듯 몇 번씩 연달아 두드리고 중간에 쉽니다. 실제 문장을 만들거나 읽지 않습니다.

말소리에도 반응하면 **감도**를, 위장음이 크면 **강도**를 낮춰 보세요. 설정의 **감쇠 전용**은 위장음 없이 타격음만 낮춥니다. 원래 타건 시점이 더 드러날 수 있습니다.

**기계식 모드에 쓰이는 축** · 영상의 입력은 갈축입니다. **기계식**은 갈축 타격·복귀음에 청축 클릭을 겹칩니다. **저소음**은 청축 클릭을 빼고 고음을 줄입니다. **균형**은 두 질감을 섞어 사용합니다. 특정 축을 선택하거나 자동으로 판별하는 기능은 없습니다. 8초 보정은 음높이·밝기·울림을 조절합니다.

[소리로 키를 분류한 연구](https://arxiv.org/abs/2308.01074)와 [문맥으로 잘못된 추정을 보정한 연구](https://www.usenix.org/conference/woot25/presentation/ayati)가 이 실험의 배경입니다. 자연스러운 위장음 리듬이 문맥 보정까지 방해할 수 있을지는 아직 모릅니다.

## 소리 감지와 처리 지연

| 오프라인 시험 | 관찰한 결과 |
| --- | --- |
| 6개 샘플레이트에서 합성 충격음 768회 | 위장음이 지연된 원래 타격보다 0.60~1.81ms 먼저 시작했습니다. |
| 두 사람의 공개 음성에 합성 타건음을 섞음 | 음성 대비 −10dB에서 101/110회, −15dB에서 85/110회가 지정 시간 안에 감지됐습니다. 조건별로 11회씩 추가 반응이 있었습니다. |
| 같은 음성만 재생 | 초당 0.73회와 0.92회 원치 않는 반응이 있었습니다. |
| [OBS Studio 30.2.3·33.0.3 녹화](docs/measurements.md#obs-studio-recordings) | 6개 트랙을 동시에 녹화해 비교했습니다. 필터가 더한 지연은 48kHz에서 288샘플(6ms), 44.1kHz에서 265샘플이었습니다. |

이 시험에 쓴 녹음은 엔진 조정에도 사용했습니다. [시험 조건과 재현 방법](docs/recordings.md) · [엔진 동작](docs/dsp.md) · [장치 지연 계산](docs/wasapi.md)

## 한 번의 테스트도 도움이 됩니다

**말하기 10초 → 타이핑 10초 → 두 가지 동시에 10초.** 언제 잘 작동했고 언제 거슬렸는지 [짧게 남겨 주세요](https://github.com/lquewip/KeyVeil/issues/new?template=field-test.yml). 키보드 종류와 마이크까지의 대략적인 거리만 알려 주셔도 좋습니다. 녹음 파일, 실제 입력 내용, 장치 ID는 공개하지 마세요.

[MIT 라이선스의 C++17 엔진](engine/KeyVeil.h)은 OBS, Windows, 머신러닝 라이브러리 없이도 빌드할 수 있습니다. [포크한 뒤](https://github.com/lquewip/KeyVeil/fork) C++17 컴파일러로 아래 두 줄부터 실행해 보세요.

```sh
c++ -std=c++17 -O2 -Iengine engine/KeyVeil.cpp tests/engine_tests.cpp -o keyveil-test
./keyveil-test
```

목소리 오탐을 줄이면서 조용한 키보드를 놓치지 않는 방법, 마이크 위치별 실험, 다른 오디오 앱 연동을 함께 시도할 수 있습니다. [기여 방법과 Windows 빌드](CONTRIBUTING.md)

## 라이선스

독립 엔진과 Windows 앱, WASAPI 코드는 [MIT](LICENSE)입니다. OBS 연동부와 플러그인 배포물에는 [GPL-2.0-or-later](obs/LICENSE)가 적용됩니다. [구성별 라이선스](LICENSING.md)를 확인하세요. KeyVeil은 OBS Project, VB-Audio와 별개의 프로젝트입니다.
