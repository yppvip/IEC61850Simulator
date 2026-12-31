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
$unit = Join-Path $build 'bin/IedSimSvTest.exe'
$gui = Join-Path $build 'bin/MainWindowBaselineTest.exe'
$fixture = Join-Path $root 'tests/fixtures/iedsim/SvModel.scd'
$decoder = Join-Path $PSScriptRoot 'CheckSamples.py'
$oldPath = $env:PATH
$oldPlatform = $env:QT_QPA_PLATFORM
$oldCapture = $env:IED_SIM_SV_CAPTURE
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:IED_SIM_SV_CAPTURE = "$run/frames.bin"
    & $unit -o "$run/unit.log,txt"
    if ($LASTEXITCODE) { throw "Unit checks failed. See $run/unit.log" }
    & $gui IedSimSvWorkflow -o "$run/qt.log,txt"
    if ($LASTEXITCODE) { throw "Workbench checks failed. See $run/qt.log" }
} finally {
    $env:PATH = $oldPath
    $env:QT_QPA_PLATFORM = $oldPlatform
    $env:IED_SIM_SV_CAPTURE = $oldCapture
}
& $python $decoder "$run/frames.bin" "$run/unit.log" *> "$run/decoder.log"
if ($LASTEXITCODE) { throw "Decode failed. See $run/decoder.log" }
@{
    os = [Environment]::OSVersion.VersionString
    python = (& $python --version)
    transport = 'memory'
    profile = @{ frequencyHz = 50; samplesPerSecond = 4000; asduPerFrame = 1; smpSynch = 0 }
    buildOptions = @(Select-String (Join-Path $build 'CMakeCache.txt') -Pattern '^IEC61850_ENABLE_(MODEL_READ_ONLINE|IED_SIM_MMS):BOOL=' |
        ForEach-Object { $_.Line })
    hashes = @(Get-FileHash -LiteralPath @($unit, $gui, $fixture, $decoder, $PSCommandPath, "$run/frames.bin") |
        Select-Object Path, Hash)
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'manifest.json') -Encoding utf8NoBOM
Get-Content "$run/decoder.log"
