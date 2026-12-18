<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# KeyVeil 0.1.0-beta.3 · OBS Studio

**OBS 마이크에 직접 추가하세요.** Windows 통화용 앱과 가상 오디오 케이블은 필요 없습니다. 기존 베타에서 업데이트하는 경우 설치에 사용한 이전 버전의 프로그램으로 먼저 **필터 제거**를 누르세요.

**Add the filter directly to your OBS microphone.** No companion app or virtual cable is required. For upgrades, first run **Remove filter** in the installer that originally installed the filter.

## Windows x64 설치 및 제거

Windows x64, .NET Framework 4.8, OBS Studio x64 30.2.3 이상을 대상으로 합니다. 설치 프로그램은 오프라인으로 실행되며 모든 사용자의 OBS 플러그인 경로에 적용됩니다. 포터블 OBS는 아래의 수동 설치 방법을 사용하세요.

1. OBS의 **도움말 → 정보**에서 버전을 확인한 후 OBS를 완전히 종료하세요. 시스템 트레이도 확인하세요.
2. 신뢰할 수 있는 배포본의 `KeyVeil-OBS-Setup.exe`를 실행하세요. 자동으로 관리자 권한을 요청하지 않습니다. 접근이 거부되면 파일 잠금과 읽기 전용 설정을 확인하고 필요한 경우 관리자에게 설치를 요청하세요.
3. 감지된 버전과 경로를 확인하세요. OBS가 감지되지 않으면 사용할 OBS 버전을 직접 선택하세요. **필터 설치**를 누른 후 경로를 확인하고 승인하세요.
4. OBS에서 오디오 믹서의 마이크 메뉴를 열고 **필터 → + → KeyVeil**을 선택하세요. 녹음 전에 짧은 테스트로 음성을 확인하세요.

**처음 확인할 것**  헤드폰 볼륨을 낮추고 말소리만, 타건음만, 두 소리를 함께 녹음해 비교하세요. 발음에 위장음이 섞이면 감도를 낮추세요. 보호 강도 0%에서는 원음이 그대로 통과합니다. 오디오 형식 오류나 샘플레이트 변경으로 소스가 음소거되면 설정을 확인하고 OBS를 다시 시작하세요. 민감한 내용을 입력할 때는 마이크를 끄세요.

**필터가 안 보이면** OBS가 안전 모드인지, 플러그인 관리자에서 KeyVeil이 꺼져 있는지, 설치 경로가 아래 표와 맞는지 확인하세요. 포터블 OBS는 수동 설치가 필요합니다.

**원음이 함께 들리면** 마이크/보조와 오디오 입력 캡처가 같은 마이크를 두 번 보내고 있는지 확인하세요. 다른 필터가 위장음을 없애는지 알아보려면 KeyVeil만 켜서 짧게 녹화한 다음 다른 필터를 하나씩 켜 보세요.

제거하려면 OBS를 종료하고 **설치 당시의 실행 파일**에서 설치한 경로를 선택해 **필터 제거**를 누르세요. 실행 파일에 포함된 DLL과 내용이 같은 파일만 삭제합니다. 폴더, 다른 파일 및 OBS 설정은 남습니다. 다른 빌드로 업데이트하거나 OBS 32에서 33으로 전환할 때는 이전 설치 프로그램으로 기존 경로의 DLL을 먼저 제거하세요. 두 경로에 DLL이 있으면 각각 확인하세요. 직접 복사한 파일은 출처를 확인한 뒤 수동으로 제거하세요.

## Installation and removal on Windows x64

Requires .NET Framework 4.8 and x64 OBS Studio 30.2.3 or newer. Setup works offline and uses the all-users plugin folder. Portable OBS requires the manual steps below.

1. Check **Help → About** in OBS and exit it completely, including the system tray.
2. Run a trusted copy of `KeyVeil-OBS-Setup.exe`. Setup runs with your current permissions. If access is denied, check for locked or read-only files and ask an administrator to run setup if needed.
3. Check the detected version and destination. If detection fails, select your version. Choose **Install filter** and confirm the path.
4. In the OBS Audio Mixer, open the microphone menu and select **Filters → + → KeyVeil**. Make a short test recording before use.

**First check**  Listen on headphones at low volume. Compare speech, typing and both together. Lower sensitivity if speech triggers extra taps. Strength at 0% passes the original audio through. If a format error or sample rate change mutes the source, check the audio settings and restart OBS. Mute your microphone before typing sensitive information.

**Missing filter?** Check whether OBS started in safe mode, whether KeyVeil is disabled in Plugin Manager if present, and whether the installation path matches the table below. Portable installations require manual setup.

**Hearing the original too?** Check whether Mic/Aux and Audio Input Capture are sending the same microphone twice. To check whether another filter removes the decoys, record with only KeyVeil enabled, then re-enable the others one at a time.

To uninstall, exit OBS, open the **same setup executable** and select the original layout, then **Remove filter**. Only a byte-for-byte match is removed. Folders, unrelated files and OBS settings remain. Before changing builds or moving from OBS 32 to 33, use the old installer to remove the original DLL first. Check both paths if both contain DLLs. Verify the origin of manually copied files before removing them manually.

## 일반 설치 경로 / Standard destinations

| OBS Studio | DLL |
| --- | --- |
| 30.2.3 – 32.x | `%ProgramData%\obs-studio\plugins\keyveil\bin\64bit\keyveil.dll` |
| 33+ | `%ProgramData%\obs-studio\plugins\keyveil\keyveil.dll` |

설치 프로그램은 `keyveil\data` 폴더를 만들며 별도 언어 파일은 필요하지 않습니다. 버전 범위는 폴더 형식을 나타냅니다. 향후 OBS 릴리스와의 호환성을 보장하지 않습니다.

Setup creates the `keyveil\data` folder. No separate language files are required. Version ranges describe the layout. Compatibility with future OBS releases is unverified.

## 포터블 수동 설치 / Manual portable setup

OBS를 종료한 후 별도로 제공되거나 직접 빌드한 `keyveil.dll`을 포터블 OBS의 최상위 폴더(`bin`이 있는 위치) 기준으로 아래 경로에 복사하세요. 데이터 폴더가 없으면 빈 폴더를 만드세요. 기존 DLL은 덮어쓰지 마세요. 제거 시 직접 복사한 DLL만 삭제하세요.

Exit OBS. Use a separately supplied or locally built `keyveil.dll`. Copy it relative to the portable OBS root containing `bin`. Create the empty data folder if missing. Avoid overwriting existing DLLs. For removal, delete only the DLL you copied.

| OBS Studio | DLL | Data |
| --- | --- | --- |
| 30.2.3 – 32.x | `obs-plugins\64bit\keyveil.dll` | `data\obs-plugins\keyveil` |
| 33+ | `plugins\keyveil\keyveil.dll` | `plugins\keyveil\data` |

For details, see the [OBS Studio plugin layout reference](https://obsproject.com/kb/legacy-plugin-developer-info).
