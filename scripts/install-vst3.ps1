[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [switch]$InstallWorker,
    [switch]$WorkerOnly,
    [switch]$SystemWide
)

$ErrorActionPreference = 'Stop'
$trackLensRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $trackLensRoot
$sourceVst = Join-Path $trackLensRoot "build-ninja\TrackLens_artefacts\$Configuration\VST3\TrackLens.vst3"
$vstRoot = if ($SystemWide) { 'C:\Program Files\Common Files\VST3' } else { Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3' }
$targetVst = Join-Path $vstRoot 'TrackLens.vst3'

if (-not $WorkerOnly) {
    if (-not (Test-Path -LiteralPath $sourceVst)) { throw "Built VST3 not found at $sourceVst." }
    New-Item -ItemType Directory -Path $vstRoot -Force | Out-Null
    if (Test-Path -LiteralPath $targetVst) {
        $resolvedTarget = (Resolve-Path -LiteralPath $targetVst).Path
        $expectedTarget = [IO.Path]::GetFullPath((Join-Path $vstRoot 'TrackLens.vst3'))
        if (-not $resolvedTarget.Equals($expectedTarget, [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Refusing to replace a VST3 outside the selected TrackLens installation path.'
        }
        Remove-Item -LiteralPath $resolvedTarget -Recurse -Force
    }
    Copy-Item -LiteralPath $sourceVst -Destination $targetVst -Recurse
    Write-Host "Installed VST3: $targetVst"
}

if ($InstallWorker -or $WorkerOnly) {
    $sourceWorker = Join-Path $trackLensRoot 'worker\dist\tracklens_worker'
    if (-not (Test-Path -LiteralPath (Join-Path $sourceWorker 'tracklens_worker.exe'))) { throw 'Run scripts/package-worker.ps1 first.' }
    $workerDirectory = Join-Path $env:APPDATA 'TrackLens\worker'
    New-Item -ItemType Directory -Path $workerDirectory -Force | Out-Null
    foreach ($item in 'tracklens_worker.exe', '_internal') {
        $target = Join-Path $workerDirectory $item
        if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
        Copy-Item -LiteralPath (Join-Path $sourceWorker $item) -Destination $target -Recurse
    }
    Write-Host "Installed worker: $workerDirectory\tracklens_worker.exe"
}
