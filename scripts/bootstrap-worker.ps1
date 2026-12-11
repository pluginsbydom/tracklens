[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$trackLensRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $trackLensRoot
$venvPath = Join-Path $trackLensRoot '.venv'
$venvPython = Join-Path $venvPath 'Scripts\python.exe'
$portablePython = Join-Path $workspaceRoot '.tools\python311\python.exe'
$vendorPath = Join-Path $trackLensRoot 'worker\vendor'

if (-not (Test-Path -LiteralPath $venvPython)) {
    $pyLauncher = Get-Command py -ErrorAction SilentlyContinue
    if ($pyLauncher) {
        & $pyLauncher.Source -3.11 -m venv $venvPath
    }
}

$python = if (Test-Path -LiteralPath $venvPython) { $venvPython } else { $portablePython }
if (-not (Test-Path -LiteralPath $python)) { throw 'Python 3.11 was not found.' }

if (Test-Path -LiteralPath $venvPython) {
    & $python -m pip install --upgrade pip
    & $python -m pip install -r (Join-Path $trackLensRoot 'worker\requirements.lock.txt')
} else {
    Write-Host 'The portable Python runtime has no venv module; installing TrackLens dependencies into its isolated vendor folder.'
    New-Item -ItemType Directory -Path $vendorPath -Force | Out-Null
    & $python -m pip install --upgrade --target $vendorPath -r (Join-Path $trackLensRoot 'worker\requirements.lock.txt')
}
if ($LASTEXITCODE -ne 0) { throw 'TrackLens dependency installation failed.' }
& $python (Join-Path $trackLensRoot 'worker\analysis_worker.py') --self-test
if ($LASTEXITCODE -ne 0) { throw 'TrackLens worker self-test failed.' }

$env:TRACKLENS_PYTHON = $python
[Environment]::SetEnvironmentVariable('TRACKLENS_PYTHON', $python, 'User')
Write-Host "TrackLens worker ready. TRACKLENS_PYTHON=$python"
