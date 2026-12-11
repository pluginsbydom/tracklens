[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$trackLensRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $trackLensRoot
$venvPython = Join-Path $trackLensRoot '.venv\Scripts\python.exe'
$portablePython = Join-Path $workspaceRoot '.tools\python311\python.exe'
$python = if (Test-Path -LiteralPath $venvPython) { $venvPython } else { $portablePython }
if (-not (Test-Path -LiteralPath $python)) { throw 'Run scripts/bootstrap-worker.ps1 first.' }
$worker = Join-Path $trackLensRoot 'worker\analysis_worker.py'
$dist = Join-Path $trackLensRoot 'worker\dist'
$work = Join-Path $trackLensRoot 'worker\build'
$vendor = Join-Path $trackLensRoot 'worker\vendor'
# The vendor folder belongs to the portable Python. Mixing it into .venv would ship its older libraries.
$useVendor = $python -eq $portablePython -and (Test-Path -LiteralPath $vendor)
$extraPath = if ($useVendor) { @('--paths', $vendor) } else { @() }
$previousPythonPath = $env:PYTHONPATH

# One folder, not one file: a one-file worker unpacks 266 MB to %TEMP% on every run and leaves it there when cancelled.
try {
    if ($useVendor) {
        $env:PYTHONPATH = if ($previousPythonPath) { $vendor + [IO.Path]::PathSeparator + $previousPythonPath } else { $vendor }
    }
    & $python -m PyInstaller --noconfirm --clean --onedir --name tracklens_worker `
        --distpath $dist --workpath $work --specpath (Join-Path $trackLensRoot 'worker') `
        @extraPath --exclude-module torch --exclude-module torchaudio --exclude-module demucs `
        --exclude-module matplotlib --exclude-module pandas $worker
    $packageExitCode = $LASTEXITCODE
} finally {
    $env:PYTHONPATH = $previousPythonPath
}
if ($packageExitCode -ne 0) { throw 'Worker packaging failed.' }
& (Join-Path $dist 'tracklens_worker\tracklens_worker.exe') --analysis-self-test
if ($LASTEXITCODE -ne 0) { throw 'The packaged worker analysis self-test failed.' }
Write-Host "Packaged worker: $dist\tracklens_worker"
