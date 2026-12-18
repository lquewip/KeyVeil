# Licenses

KeyVeil uses separate licenses for the audio engine and the OBS integration. The license file at the repository root covers the independent code. A file with an explicit SPDX identifier keeps that license.

| Component | Terms |
| --- | --- |
| Original code in `engine/`, `audio/` and `desktop/`, independent examples and tests, original documentation and graphics | [MIT](LICENSE) |
| Keyboard audio in `engine/Mechanical.inc`, `audio/Preview.wav`, the comparison WAV and the embedded player | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) source recordings. [Credits and processing](docs/sounds.md) |
| `obs/`, `setup/`, `tests/obs-host.*`, `tests/setup.cs`, `scripts/build-obs.ps1` and `scripts/build-setup.ps1` | [GPL-2.0-or-later](obs/LICENSE) |
| The Windows tray application and its audio DLL | MIT |
| The linked OBS plugin and the installer containing that plugin | GPL-2.0-or-later, with the MIT notice retained for the shared engine |

Unless an exception above or a file-level notice applies, original files in this repository use MIT. The Microsoft runtime and system libraries retain their own terms.

You may reuse the engine in another project under MIT, including commercial applications, provided you keep the required notices. When distributing the OBS plugin, include the GPL terms, MIT notice and corresponding source including the build scripts. The OBS release ZIP includes all three. See the [OBS plugin policy](https://obsproject.com/forum/threads/forum-resource-and-ip-policy.178569/).

OBS Studio and VB-CABLE are separate third-party products. Neither is bundled. The development scripts fetch OBS files for compilation and optional integration tests. The [optional public recording tests](docs/recordings.md) download media separately under the licenses linked there.

The two bundled sounds come from Freesound under CC0. They are [Mechanical Keyboard Cherry MX Brown by majod](https://freesound.org/people/majod/sounds/400167/) and [Single Mechanical Keyboard Tap by Professor-Syntax](https://freesound.org/people/Professor-Syntax/sounds/523768/).

## 한국어 요약

독립적인 엔진과 Windows 앱은 MIT로 배포합니다. 저작권과 허가 문구를 포함하면 상업용 프로그램에도 엔진을 사용할 수 있습니다. OBS 연동부와 플러그인을 담은 설치 프로그램은 GPL-2.0-or-later입니다. OBS 배포 ZIP에 두 라이선스 전문과 해당 버전의 빌드 가능한 소스를 함께 제공합니다. 공개 시험 녹음은 별도 라이선스가 적용되며 배포 파일에 포함하지 않습니다.

제품에 포함한 갈축·청축 녹음은 두 제작자가 CC0로 공개한 자료입니다. [소리 출처와 가공 방식](docs/sounds.md)을 확인할 수 있습니다.
