param([switch]$Test, [switch]$UiOnly)
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $out = 'build\desktop'
    New-Item -ItemType Directory -Path $out -Force | Out-Null
    $finder = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install VS 2022 Build Tools with the desktop C++ workload.' }
    if (!$UiOnly) {
        # Embed only the signed PCM samples, with no runtime file dependency.
        $wav = [IO.File]::ReadAllBytes((Resolve-Path 'audio\Preview.wav').Path)
        $bytes = 48000 * 3 * 2
        if ($wav.Length -ne 44 + $bytes -or
            [Text.Encoding]::ASCII.GetString($wav,0,4) -cne 'RIFF' -or
            [BitConverter]::ToInt32($wav,4) -ne 36 + $bytes -or
            [Text.Encoding]::ASCII.GetString($wav,8,8) -cne 'WAVEfmt ' -or
            [BitConverter]::ToInt32($wav,16) -ne 16 -or
            [BitConverter]::ToInt16($wav,20) -ne 1 -or
            [BitConverter]::ToInt16($wav,22) -ne 1 -or
            [BitConverter]::ToInt32($wav,24) -ne 48000 -or
            [BitConverter]::ToInt32($wav,28) -ne 96000 -or
            [BitConverter]::ToInt16($wav,32) -ne 2 -or
            [BitConverter]::ToInt16($wav,34) -ne 16 -or
            [Text.Encoding]::ASCII.GetString($wav,36,4) -cne 'data' -or
            [BitConverter]::ToInt32($wav,40) -ne $bytes) {
            throw 'Expected Preview.wav with a 44-byte header and 3 seconds of 48 kHz mono PCM16.'
        }
        $pcm = [int16[]]::new($bytes / 2)
        [Buffer]::BlockCopy($wav,44,$pcm,0,$bytes)
        $lines = for ($i = 0; $i -lt $pcm.Length; $i += 48) {
            ($pcm[$i..($i + 47)] -join ',') + ','
        }
        Set-Content -LiteralPath "$out\PreviewPcm.inc" -Value $lines -Encoding Ascii
        @"
@echo off
setlocal
call "$vs\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1
cd /d "%~dp0"
set "flags=/nologo /std:c++17 /EHsc /MT /O2 /utf-8 /W4 /WX /guard:cf /I..\..\engine /I."
set "linkflags=/OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /guard:cf /Brepro"
cl %flags% /DKV_AUDIO_EXPORTS /LD ..\..\audio\Wasapi.cpp ..\..\audio\Preview.cpp ..\..\engine\KeyVeil.cpp /link ole32.lib avrt.lib /OUT:KeyVeil.Audio.dll /IMPLIB:KeyVeil.Audio.lib %linkflags% || exit /b 1
if "%1" NEQ "test" exit /b 0
cl %flags% ..\..\engine\KeyVeil.cpp ..\..\tests\engine_tests.cpp /Fe:engine_tests.exe || exit /b 1
engine_tests.exe || exit /b 1
cl %flags% ..\..\engine\KeyVeil.cpp ..\..\audio\Preview.cpp ..\..\tests\audio_tests.cpp KeyVeil.Audio.lib /Fe:audio_tests.exe /link ole32.lib avrt.lib || exit /b 1
audio_tests.exe || exit /b 1
cl %flags% ..\..\engine\KeyVeil.cpp ..\..\audio\Preview.cpp ..\..\tests\example.cpp /Fe:example.exe || exit /b 1
example.exe KeyVeil-AB.wav || exit /b 1
"@ | Set-Content -LiteralPath "$out\compile.cmd" -Encoding Ascii
        $mode = if ($Test) { 'test' } else { 'build' }
        & "$out\compile.cmd" $mode
        if ($LASTEXITCODE) { throw 'Native build or tests failed.' }
    }
    $compiler = Join-Path $vs 'MSBuild\Current\Bin\Roslyn\csc.exe'
    $framework = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
    if (!(Test-Path -LiteralPath $compiler)) { throw 'Install the Roslyn compiler in Visual Studio Build Tools.' }
    $flags = @('/noconfig','/nostdlib+','/nologo','/platform:x64','/deterministic+','/optimize+','/warnaserror+','/langversion:7.3','/codepage:65001')
    $flags += @('mscorlib','System','System.Core','System.Xml','System.Xml.Linq','System.Drawing','System.Windows.Forms','System.Xaml',
        'WPF\WindowsBase','WPF\PresentationCore','WPF\PresentationFramework') | ForEach-Object { "/r:$framework\$_.dll" }
    & $compiler @flags "/out:$out\Icon.exe" scripts\Icon.cs
    if ($LASTEXITCODE) { throw 'Could not build icon utility.' }
    & "$out\Icon.exe" "$out\KeyVeil.ico"
    if ($LASTEXITCODE) { throw 'Icon generation failed.' }
    $flags += @("/win32icon:$out\KeyVeil.ico",'/win32manifest:desktop\App.manifest',
        '/resource:desktop\Theme.xaml,Theme.xaml','/resource:desktop\Main.xaml,Main.xaml','/resource:desktop\Dialog.xaml,Dialog.xaml')
    $sources = @(Get-ChildItem -LiteralPath desktop -Filter '*.cs' | Sort-Object Name | ForEach-Object { "desktop\$($_.Name)" })
    & $compiler @flags /target:winexe /main:KeyVeil.Host "/out:$out\KeyVeil.exe" @sources
    if ($LASTEXITCODE) { throw 'Desktop application build failed.' }
    Copy-Item -LiteralPath desktop\App.config -Destination "$out\KeyVeil.exe.config" -Force
    if ($Test) {
        & $compiler @flags /target:exe /main:KeyVeil.UiTests "/out:$out\ui_tests.exe" @sources tests\desktop_tests.cs
        if ($LASTEXITCODE) { throw 'UI test build failed.' }
        Copy-Item -LiteralPath desktop\App.config -Destination "$out\ui_tests.exe.config" -Force
        & "$out\ui_tests.exe"
        if ($LASTEXITCODE) { throw 'UI tests failed.' }
    }
} finally { Pop-Location }
