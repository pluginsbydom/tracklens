[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [switch]$DevWorker
)

$ErrorActionPreference = 'Stop'
$trackLensRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent $trackLensRoot
$buildPath = Join-Path $trackLensRoot 'build-ninja'
$portableCmake = Join-Path $workspaceRoot '.tools\cmake-3.31.8-windows-x86_64\bin\cmake.exe'
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
$cmake = if ($cmakeCommand) { $cmakeCommand.Source } elseif (Test-Path -LiteralPath $portableCmake) { $portableCmake } else { $null }
if (-not $cmake) { throw 'CMake 3.24 or newer was not found.' }

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio 2022 Build Tools were not found.' }
$visualStudio = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'The Visual Studio C++ workload was not found.' }
$vcvars = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
$ninja = Join-Path $visualStudio 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
if (-not (Test-Path -LiteralPath $ninja)) { throw 'Ninja was not found in the Visual Studio installation.' }

$configure = 'call "{0}" && "{1}" -S "{2}" -B "{3}" -G Ninja -DCMAKE_BUILD_TYPE={4} -DCMAKE_MAKE_PROGRAM="{5}" -DTRACKLENS_DEV_WORKER={6}' -f $vcvars, $cmake, $trackLensRoot, $buildPath, $Configuration, $ninja, $(if ($DevWorker) { 'ON' } else { 'OFF' })
$compile = 'call "{0}" && "{1}" --build "{2}" --target TrackLens_VST3 TrackLens_Standalone TrackLensTests TrackLensVstSmoke TrackLensUiSnapshot --parallel' -f $vcvars, $cmake, $buildPath
& cmd.exe /d /s /c $configure
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }
& cmd.exe /d /s /c $compile
if ($LASTEXITCODE -ne 0) { throw 'TrackLens compilation failed.' }
& (Join-Path (Split-Path -Parent $cmake) 'ctest.exe') --test-dir $buildPath -R TrackLens --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'TrackLens native tests failed.' }

Write-Host "Artifacts: $buildPath\TrackLens_artefacts\$Configuration"
