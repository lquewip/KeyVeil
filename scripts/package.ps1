# Local packaging only. Run build.ps1 -Package to compile and verify first.
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $version = '0.1.0-beta.2'
    $root = (Get-Location).Path
    $out = Join-Path $root 'dist'
    New-Item -ItemType Directory -Path $out -Force | Out-Null
    $source = "KeyVeil-$version-source.zip"
    $desktop = "KeyVeil-Desktop-$version-win-x64.zip"
    $obs = "KeyVeil-OBS-$version-win-x64.zip"
    # The GPL plugin ships with the matching source tree. Ignore generated
    # outputs and refuse to pair an uncommitted binary with an older commit.
    $status = git status --porcelain --untracked-files=all
    if ($LASTEXITCODE -or $status) { throw 'Packaging needs a clean Git checkout with the corresponding source committed.' }
    $commit = git rev-parse HEAD
    if ($LASTEXITCODE) { throw 'Missing Git revision.' }
    git archive --format=zip "--prefix=KeyVeil-$version/" "-o" "$out\$source" $commit
    if ($LASTEXITCODE) { throw 'Cannot create the source archive.' }
    $epoch = [long](git show -s --format=%ct $commit)
    $date = [DateTimeOffset]::FromUnixTimeSeconds($epoch)
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    $setup = Join-Path $root 'build\setup\KeyVeil-OBS-Setup.exe'
    $dll = Join-Path $root 'build\obs\keyveil.dll'
    $assembly = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes($setup))
    $payload = $assembly.GetManifestResourceStream('keyveil.dll')
    try {
        if (!$payload -or (Get-FileHash -Algorithm SHA256 -InputStream $payload).Hash -ne (Get-FileHash $dll).Hash) {
            throw 'The installer and standalone plugin differ.'
        }
    } finally { if ($payload) { $payload.Dispose() } }
    function Write-DistributionArchive([string]$name, [string]$folder, $files) {
        $path = Join-Path $out $name
        $stream = [IO.File]::Open($path, [IO.FileMode]::Create, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
        try {
            $zip = New-Object System.IO.Compression.ZipArchive($stream, [IO.Compression.ZipArchiveMode]::Create, $true)
            try {
                foreach ($item in $files.GetEnumerator()) {
                    $file = Join-Path $root $item.Value
                    $entry = $zip.CreateEntry("$folder/$($item.Key)", [IO.Compression.CompressionLevel]::Optimal)
                    $entry.LastWriteTime = $date
                    $reader = [IO.File]::OpenRead($file)
                    try {
                        $writer = $entry.Open()
                        try { $reader.CopyTo($writer) } finally { $writer.Dispose() }
                    } finally { $reader.Dispose() }
                }
            } finally { $zip.Dispose() }
        } finally { $stream.Dispose() }
        $zip = [IO.Compression.ZipFile]::OpenRead($path)
        try {
            if ($zip.Entries.Count -ne $files.Count) { throw "Unexpected file count in $name." }
            foreach ($item in $files.GetEnumerator()) {
                $entry = $zip.GetEntry("$folder/$($item.Key)")
                $reader = $entry.Open()
                try {
                    if ((Get-FileHash -InputStream $reader -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $item.Value).Hash) {
                        throw "Archive verification failed for $($item.Key)"
                    }
                } finally { $reader.Dispose() }
            }
        } finally { $zip.Dispose() }
    }

    Write-DistributionArchive $desktop 'KeyVeil' ([ordered]@{
        'KeyVeil.exe' = 'build\desktop\KeyVeil.exe'
        'KeyVeil.exe.config' = 'build\desktop\KeyVeil.exe.config'
        'KeyVeil.Audio.dll' = 'build\desktop\KeyVeil.Audio.dll'
        'START-HERE.txt' = 'docs\desktop.txt'
        'LICENSE.txt' = 'LICENSE'
        'SOUNDS.txt' = 'docs\sounds.md'
    })
    Write-DistributionArchive $obs 'KeyVeil-OBS' ([ordered]@{
        'KeyVeil-OBS-Setup.exe' = 'build\setup\KeyVeil-OBS-Setup.exe'
        'manual/keyveil.dll' = 'build\obs\keyveil.dll'
        'START-HERE.txt' = 'docs\obs-setup.md'
        'LICENSE-GPL-2.0-or-later.txt' = 'obs\LICENSE'
        'LICENSE-MIT.txt' = 'LICENSE'
        'LICENSING.txt' = 'LICENSING.md'
        'SOUNDS.txt' = 'docs\sounds.md'
        $source = "dist\$source"
    })

    $checksums = foreach ($name in @($desktop,$obs,$source)) {
        (Get-FileHash "$out\$name" -Algorithm SHA256).Hash.ToLowerInvariant() + "  $name"
    }
    $checksums | Set-Content -LiteralPath "$out\SHA256SUMS.txt" -Encoding Ascii
    Write-Output "Verified packages for $commit"
    $checksums
} finally { Pop-Location }
