[CmdletBinding()]
param(
    # Build a copy that installs into this folder without admin rights, for testing.
    [string]$TestRoot
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$installer = Join-Path $projectRoot 'installer'
$python = Join-Path $projectRoot '.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) { throw 'Run scripts/bootstrap-worker.ps1 first.' }

$iscc = @(
    (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
    'C:\Program Files (x86)\Inno Setup 6\ISCC.exe'
) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 was not found. Run: winget install JRSoftware.InnoSetup' }

& (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release
& (Join-Path $PSScriptRoot 'package-worker.ps1')
& $python (Join-Path $installer 'collect-licenses.py')
if ($LASTEXITCODE -ne 0) { throw 'A license text is missing.' }

$cmake = Get-Content -LiteralPath (Join-Path $projectRoot 'CMakeLists.txt') -Raw
if ($cmake -notmatch 'project\(TrackLens VERSION (\d+\.\d+\.\d+)') { throw 'No version in CMakeLists.txt.' }
$arguments = @('/Qp', "/DAppVersion=$($Matches[1])")
if ($TestRoot) { $arguments += "/DTestRoot=$TestRoot" }
& $iscc @arguments (Join-Path $installer 'tracklens.iss')
if ($LASTEXITCODE -ne 0) { throw 'The installer failed to build.' }

Get-ChildItem -LiteralPath (Join-Path $installer 'build\out') -Filter *.exe | ForEach-Object {
    Write-Host ("{0}  {1:N0} MB  SHA256 {2}" -f $_.FullName, ($_.Length / 1MB), (Get-FileHash -LiteralPath $_.FullName).Hash)
}
