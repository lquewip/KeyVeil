# SPDX-License-Identifier: GPL-2.0-or-later
param([switch]$Test, [switch]$Test33)
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $cache = '.deps\obs'
    $out = 'build\obs'
    New-Item -ItemType Directory -Force -Path $cache,$out | Out-Null
    function Expand-ObsArchive($name, $url, $sha, $pattern, $target = $cache) {
        $file = Join-Path $cache $name
        if (!(Test-Path -LiteralPath $file)) {
            curl.exe --proto '=https' --proto-redir '=https' -fsSL --retry 3 $url -o "$file.partial"
            if ($LASTEXITCODE) { throw "Failed downloading $name" }
            Move-Item -LiteralPath "$file.partial" -Destination $file
        }
        if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $sha) {
            throw "Invalid SHA256 for $file. Check the archive before replacing it."
        }
        tar.exe -xf $file -C $target $pattern
        if ($LASTEXITCODE) { throw "Failed extracting $name" }
    }
    Expand-ObsArchive src.zip 'https://codeload.github.com/obsproject/obs-studio/zip/refs/tags/30.2.3' `
        'A75DE0A777013AE5EDCA526E21B584176BF21606D4D5DB23BA4B5A87CFDE12E3' 'obs-studio-30.2.3/libobs'
    if ($Test) {
        Expand-ObsArchive win.zip 'https://github.com/obsproject/obs-studio/releases/download/30.2.3/OBS-Studio-30.2.3-Windows.zip' `
            'C5BF721258F6D8B2342ED39F04E65CDD3A07A9D1300654471D4BE91D87FEE65B' 'bin/64bit/*.dll'
    }
    if ($Test33) {
        New-Item -ItemType Directory -Force "$cache\v33" | Out-Null
        Expand-ObsArchive 'v33\win.zip' 'https://github.com/obsproject/obs-studio/releases/download/33.0.3/OBS-Studio-33.0.3-Windows-x64.zip' `
            '18a68c325adbda6f6082d5281021a8d1e35a6432842800618e8690b71925c107' 'bin/64bit/*.dll' "$cache\v33"
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install VS 2022 Build Tools with Desktop development with C++.' }
    @"
@echo off
setlocal
call "$vs\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1
cd /d "%~dp0"
set "flags=/nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W4 /external:W0 /external:I..\..\.deps\obs\obs-studio-30.2.3\libobs"
lib /nologo /machine:x64 /def:..\..\obs\obs.def /out:obs.lib || exit /b 1
cl %flags% /guard:cf /LD ..\..\obs\filter.cpp ..\..\engine\KeyVeil.cpp obs.lib /link /OUT:keyveil.dll /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /guard:cf /Brepro || exit /b 1
if "%1" NEQ "test" exit /b 0
lib /nologo /machine:x64 /def:..\..\tests\obs-host.def /out:host.lib || exit /b 1
cl %flags% ..\..\tests\obs-host.cpp obs.lib host.lib /Fe:obs-host.exe || exit /b 1
if "%2"=="True" call :smoke obs || exit /b 1
if "%3"=="True" call :smoke obs\v33 || exit /b 1
exit /b 0
:smoke
setlocal
set "PATH=%CD%\..\..\.deps\%1\bin\64bit;%PATH%"
for %%r in (44100 48000 21 40 41 96000 192000) do obs-host.exe %%r || exit /b 1
exit /b 0
"@ | Set-Content -LiteralPath "$out\compile.cmd" -Encoding ASCII
    $mode = if ($Test -or $Test33) { 'test' } else { 'build' }
    & "$out\compile.cmd" $mode $Test.IsPresent $Test33.IsPresent
    if ($LASTEXITCODE) { throw 'OBS build or test failed.' }
} finally { Pop-Location }
