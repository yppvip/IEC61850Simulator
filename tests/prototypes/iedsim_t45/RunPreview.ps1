param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new evidence directory.' }
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$build = (Resolve-Path $BuildDirectory).Path
$run = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$python = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
$unit = Join-Path $build 'bin/IedSimMmsServiceTest.exe'
$gui = Join-Path $build 'bin/MainWindowBaselineTest.exe'
$fixture = Join-Path $root 'tests/fixtures/iedsim/GooseModel.scd'
$decoder = Join-Path $PSScriptRoot 'CheckFrames.py'
$cache = Join-Path $build 'CMakeCache.txt'
@{
    os = [Environment]::OSVersion.VersionString
    python = (& $python --version)
    transport = 'memory'
    buildOptions = @(Select-String $cache -Pattern '^IEC61850_ENABLE_(MODEL_READ_ONLINE|IED_SIM_MMS):BOOL=' |
        ForEach-Object { $_.Line })
    hashes = @(Get-FileHash -LiteralPath @($unit, $gui, $fixture, $decoder, $PSCommandPath) | Select-Object Path, Hash)
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'manifest.json') -Encoding utf8NoBOM

$oldPath = $env:PATH
$oldPlatform = $env:QT_QPA_PLATFORM
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'offscreen'
    & $unit GoosePreview GooseLifecycle GooseLimits -o "$run/unit.log,txt"
    if ($LASTEXITCODE) { throw "Unit checks failed. See $run/unit.log" }
    & $gui IedSimGooseWorkflow -o "$run/qt.log,txt"
    if ($LASTEXITCODE) { throw "Workbench checks failed. See $run/qt.log" }
} finally {
    $env:PATH = $oldPath
    $env:QT_QPA_PLATFORM = $oldPlatform
}
& $python $decoder "$run/unit.log" *> "$run/decoder.log"
if ($LASTEXITCODE) { throw "Decode failed. See $run/decoder.log" }
Get-Content "$run/decoder.log"
