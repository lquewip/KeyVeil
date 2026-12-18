# SPDX-License-Identifier: MIT
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $cache = '.deps\recordings'
    $out = 'build\recordings'
    New-Item -ItemType Directory -Force -Path $cache,$out | Out-Null
    function Convert-Recording($id, $path, $sha) {
        $file = "$cache\$id.ogg"
        if (!(Test-Path -LiteralPath $file)) {
            curl.exe -fsS --retry 2 "https://upload.wikimedia.org/wikipedia/commons/$path.ogg" -o "$file.partial"
            if ($LASTEXITCODE) { throw "Download failed for $id" }
            if ((Get-FileHash -LiteralPath "$file.partial").Hash -ne $sha) { throw "Unexpected SHA256 for $id" }
            Move-Item -LiteralPath "$file.partial" -Destination $file
        }
        if ((Get-FileHash -LiteralPath $file).Hash -ne $sha) { throw "Unexpected SHA256 for $file" }
        ffmpeg.exe -nostdin -loglevel error -y -i $file -ac 1 -ar 48000 -f f32le "$out\$id.pcm"
        if ($LASTEXITCODE) { throw "Conversion failed for $id" }
    }
    Convert-Recording 'Modelm' '4/4d/Modelm' '9113A8B48885388F6E3D5E28BEFF8E9F0349E83F5058E19D5F2FC73A8DA43DE5'
    Convert-Recording 'Laptop_keyboard' '6/67/Laptop_keyboard' '687C8961B838F75344D99A9762934E1741A390D942A2B4B375D01D0D99CFDD20'
    Convert-Recording 'Keyboard_noise' '9/9a/Keyboard_noise' '6EA35619328ADDA2E0B93BDBDB2A0D04A81354C886FCFF4AA9FE6DFDC039D86A'
    Convert-Recording 'Computer_keyboard' 'a/a4/Computer_keyboard' 'E7F0BBAD87E89A557C87ED4E40B667C4D5B124A0379746B576AB85226B959219'
    Convert-Recording 'Alice_Arnold_voice' '1/15/Alice_Arnold_voice' '12B3A7F7683EBE5989F83F1415B9EE1351F4B13ECD30E0CE4F16888017462E27'
    Convert-Recording 'Tony_Robinson_voice' '4/4c/Tony_Robinson_voice' '29EFC499091779428033DA788AA08D1B0E74F9C62A4E66739D600934D2D5F8EC'
    Convert-Recording 'fan' '4/42/AT&T_copper_fan_small_box' '58110CF52A407132D732CDB48D6CC99352C2D9128C5D39496B17DC088331020D'
    $vswhere = Join-Path ([Environment]::GetFolderPath("ProgramFilesX86")) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw "Visual Studio C++ tools required" }
    Push-Location $out
    try {
        $envCmd = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
        cmd.exe /d /c ('call "' + $envCmd + '" >nul && cl /nologo /std:c++17 /EHsc /MT /O2 /W4 /utf-8 ..\..\tests\fixtures.cpp ..\..\engine\KeyVeil.cpp /Fe:fixtures.exe')
        if ($LASTEXITCODE) { throw 'Compilation failed' }
        $rows = .\fixtures.exe
        if ($LASTEXITCODE) { throw 'Measurement failed' }
        $rows | Set-Content results.csv -Encoding ascii
        $rows
        Get-Content contacts.csv
    } finally { Pop-Location }
} finally { Pop-Location }
