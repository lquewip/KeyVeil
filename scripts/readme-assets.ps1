# SPDX-License-Identifier: MIT
# After build.ps1 -Test, update the public examples from isolated fixtures.
# No desktop, input device, user profile, or third-party recording is used.
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force assets | Out-Null
    foreach ($lang in @('en','ko')) {
        Copy-Item -LiteralPath "build\desktop\active-$lang.png" -Destination "assets\desktop-$lang.png" -Force
        Copy-Item -LiteralPath "build\desktop\Matched-$lang.png" -Destination "assets\tone-$lang.png" -Force
        Copy-Item -LiteralPath "build\setup\$lang.png" -Destination "assets\setup-$lang.png" -Force
    }
    Copy-Item -LiteralPath 'build\desktop\KeyVeil-AB.wav' -Destination 'assets\KeyVeil-AB.wav' -Force
    $audio = [IO.File]::ReadAllBytes((Resolve-Path 'assets\KeyVeil-AB.wav'))
    if ($audio.Length -ne 576044) { throw 'Expected a 6 s mono 48 kHz, 16-bit example.' }
    $svg = [Text.StringBuilder]::new()
    [void]$svg.AppendLine(@'
<svg xmlns="http://www.w3.org/2000/svg" width="900" height="134" viewBox="0 0 900 134">
  <title>KeyVeil audio comparison, six seconds</title>
  <desc>Peaks from the same recorded Cherry MX Brown typing before and after the filter, on a common square-root scale.</desc>
  <rect width="900" height="134" rx="16" fill="#151a22"/>
  <circle cx="52" cy="55" r="24" fill="#5ae6c0"/>
  <path d="M47 45L62 55L47 65Z" fill="#102522"/>
  <g font-family="Segoe UI, Arial, sans-serif" font-size="16">
    <text x="52" y="105" text-anchor="middle" fill="#dce5ed">6 s</text>
    <text x="112" y="34" font-weight="600" fill="#aac9ff">Original</text>
    <text x="460" y="34" text-anchor="end" fill="#a3afc0">0:00</text>
    <text x="516" y="34" font-weight="600" fill="#5ae6c0">KeyVeil</text>
    <text x="864" y="34" text-anchor="end" fill="#a3afc0">0:03</text>
  </g>
  <path d="M488 20V114" stroke="#354052"/>
  <path d="M112 82H460 M516 82H864" stroke="#4a5666"/>
'@)
    $path = [Text.StringBuilder]::new()
    for ($part = 0; $part -lt 2; ++$part) {
        [void]$path.Clear()
        $color = if ($part) { '#5ae6c0' } else { '#95bbff' }
        for ($bin = 0; $bin -lt 174; ++$bin) {
            $start = [int][Math]::Floor(144000 * $bin / 174)
            $end = [int][Math]::Floor(144000 * ($bin + 1) / 174)
            $peak = 0
            for ($i = $start; $i -lt $end; ++$i) {
                $value = [Math]::Abs([int][BitConverter]::ToInt16($audio, 44 + 2 * (144000 * $part + $i)))
                if ($peak -lt $value) { $peak = $value }
            }
            if ($peak -lt 3) { continue }
            $x = 113 + 404 * $part + 2 * $bin
            $height = [int][Math]::Round(31 * [Math]::Sqrt($peak / 16384.0))
            [void]$path.Append("M$x $($height+82)V$(82-$height)")
        }
        [void]$svg.AppendLine("  <path stroke='$color' stroke-width='1.5' stroke-linecap='round' d='$path'/>")
    }
    [void]$svg.AppendLine('</svg>')
    [IO.File]::WriteAllText((Join-Path (Get-Location) 'assets\waveform.svg'), $svg.ToString().Replace("`r`n", "`n"), [Text.UTF8Encoding]::new($false))
} finally { Pop-Location }
