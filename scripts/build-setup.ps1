# SPDX-License-Identifier: GPL-2.0-or-later
param([switch]$Test)
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $out = 'build\setup'
    New-Item -ItemType Directory -Force $out | Out-Null
    $dll = 'build\obs\keyveil.dll'
    if (!(Test-Path -LiteralPath $dll -PathType Leaf)) { throw 'Run scripts\build-obs.ps1 first.' }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.Component.MSBuild -property installationPath
    $compiler = "$vs\MSBuild\Current\Bin\Roslyn\csc.exe"
    if (!(Test-Path $compiler)) { throw 'Install VS 2022 Build Tools with MSBuild and Roslyn.' }
    $fx = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
    function Build-SetupProgram {
        & $compiler /nologo /platform:x64 /optimize+ /deterministic /warnaserror+ /codepage:65001 /noconfig "/lib:$fx,$fx\WPF" /r:System.dll,System.Core.dll @args
        if ($LASTEXITCODE) { throw 'Setup compilation failed.' }
    }
    Build-SetupProgram "/out:$out\Icon.exe" /r:System.Drawing.dll scripts\Icon.cs
    & "$out\Icon.exe" "$out\KeyVeil.ico"
    if ($LASTEXITCODE) { throw 'Icon generation failed.' }
    $exe = "$out\KeyVeil-OBS-Setup.exe"
    Build-SetupProgram /target:winexe "/out:$exe" "/win32icon:$out\KeyVeil.ico" /win32manifest:setup\app.manifest `
        '/r:WindowsBase.dll,PresentationCore.dll,PresentationFramework.dll,System.Xaml.dll' `
        "/resource:$dll,keyveil.dll" setup\Plugin.cs setup\Window.cs
    if ($Test) {
        Build-SetupProgram /define:SETUP_TEST /main:SetupTests setup\Window.cs '/r:WindowsBase.dll,PresentationCore.dll,PresentationFramework.dll,System.Xaml.dll' "/out:$out\SetupTests.exe" "/resource:$dll,keyveil.dll" setup\Plugin.cs tests\setup.cs
        $link = Join-Path (Resolve-Path $out).Path ("junction-" + [guid]::NewGuid())
        $target = New-Item -ItemType Directory -Path "$link-target"
        try {
            New-Item -ItemType Junction -Path $link -Target $target.FullName | Out-Null
            try {
                & "$out\SetupTests.exe" $dll $exe $link
                if ($LASTEXITCODE) { throw 'Setup tests failed.' }
            } finally { [IO.Directory]::Delete($link) }
        } finally { [IO.Directory]::Delete($target.FullName) }
    }
    Write-Output (Resolve-Path $exe).Path
} finally { Pop-Location }
