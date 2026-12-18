# Build and run from the repository root with Windows PowerShell 5.1 or PowerShell 7.
[CmdletBinding()]
param([switch]$Test, [switch]$Recordings, [switch]$Package)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $checks = $Test.IsPresent -or $Package.IsPresent
    & .\scripts\build-desktop.ps1 -Test:$checks
    & .\scripts\build-obs.ps1 -Test:$checks -Test33:$checks
    # Always embed the freshly compiled plugin. The setup tests verify the bytes.
    & .\scripts\build-setup.ps1 -Test:$checks
    if ($Recordings) { & .\scripts\test-recordings.ps1 }
    if ($Package) { & .\scripts\package.ps1 }
    Write-Output 'KeyVeil build complete.'
} finally { Pop-Location }
