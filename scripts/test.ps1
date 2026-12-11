[CmdletBinding()]
param(
    [switch]$RunAudioSmokeTest,
    [string]$AudioFile
)

$ErrorActionPreference = 'Stop'
$trackLensRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $trackLensRoot
$venvPython = Join-Path $trackLensRoot '.venv\Scripts\python.exe'
$portablePython = Join-Path $workspaceRoot '.tools\python311\python.exe'
$python = if (Test-Path -LiteralPath $venvPython) { $venvPython } else { $portablePython }
if (-not (Test-Path -LiteralPath $python)) { throw 'Run scripts/bootstrap-worker.ps1 first.' }

& $python -m unittest discover -s (Join-Path $trackLensRoot 'worker\tests') -v
if ($LASTEXITCODE -ne 0) { throw 'TrackLens worker tests failed.' }
& $python (Join-Path $trackLensRoot 'worker\analysis_worker.py') --self-test
if ($LASTEXITCODE -ne 0) { throw 'TrackLens worker self-test failed.' }

$buildPath = Join-Path $trackLensRoot 'build-ninja'
if (Test-Path -LiteralPath (Join-Path $buildPath 'CTestTestfile.cmake')) {
    $portableCtest = Join-Path $workspaceRoot '.tools\cmake-3.31.8-windows-x86_64\bin\ctest.exe'
    $ctestCommand = Get-Command ctest -ErrorAction SilentlyContinue
    $ctest = if ($ctestCommand) { $ctestCommand.Source } elseif (Test-Path -LiteralPath $portableCtest) { $portableCtest } else { $null }
    if (-not $ctest) { throw 'ctest was not found.' }
    & $ctest --test-dir $buildPath -R TrackLens --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'TrackLens native tests failed.' }
}

if ($RunAudioSmokeTest) {
    if ([string]::IsNullOrWhiteSpace($AudioFile) -or -not (Test-Path -LiteralPath $AudioFile -PathType Leaf)) {
        throw 'Provide -AudioFile pointing to a licensed WAV, FLAC, or MP3 file.'
    }
    $smokeRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('tracklens-smoke-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $smokeRoot | Out-Null
    try {
        $request = @{
            jobId = [guid]::NewGuid().ToString()
            inputPath = (Resolve-Path -LiteralPath $AudioFile).Path
            outputDir = $smokeRoot
        } | ConvertTo-Json -Compress
        $request | & $python -u (Join-Path $trackLensRoot 'worker\analysis_worker.py')
        if ($LASTEXITCODE -ne 0) { throw "Audio smoke test failed with exit code $LASTEXITCODE." }
    } finally {
        $resolved = Resolve-Path -LiteralPath $smokeRoot -ErrorAction SilentlyContinue
        if ($resolved -and $resolved.Path.StartsWith([System.IO.Path]::GetTempPath(), [System.StringComparison]::OrdinalIgnoreCase)) {
            Remove-Item -LiteralPath $resolved.Path -Recurse -Force
        }
    }
}
