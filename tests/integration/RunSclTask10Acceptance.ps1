param(
    [Parameter(Mandatory = $true)][string]$BuildDirectory,
    [Parameter(Mandatory = $true)][string]$ScdPath,
    [Parameter(Mandatory = $true)][string]$IcdPath,
    [ValidateRange(1, 30)][int]$OfflineRounds = 10,
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName = 't105-acceptance'
)

# Explicit local acceptance. Engineering files stay read-only; only synthetic
# screenshots and aggregate logs/results are saved in the build directory.
$ErrorActionPreference = 'Stop'
$taskBuild = (Resolve-Path -LiteralPath $BuildDirectory).Path
$taskExecutable = Join-Path $taskBuild 'bin/MainWindowBaselineTest.exe'
if (-not (Test-Path -LiteralPath $taskExecutable)) { throw 'Build MainWindowBaselineTest first.' }
$taskOutput = Join-Path $taskBuild $OutputName
if (Test-Path -LiteralPath (Join-Path $taskOutput 'Acceptance.json')) { throw 'Acceptance output already exists; choose a new OutputName to preserve the previous batch.' }
New-Item -ItemType Directory -Force -Path $taskOutput | Out-Null
$taskSamples = @(
    @{ Label = 'Scd'; Path = (Resolve-Path -LiteralPath $ScdPath).Path; Ied = 'PL2201A' },
    @{ Label = 'Icd'; Path = (Resolve-Path -LiteralPath $IcdPath).Path; Ied = 'TEMPLATE' }
)
$taskVariables = @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR',
    'IEC61850_LOCAL_SCL','IEC61850_T100_IED','IEC61850_T104_EXPECT_MV',
    'IEC61850_T102_SCREENSHOT','IEC61850_T103_SCREENSHOT','IEC61850_T104_SCREENSHOT')
$taskOriginal = @{}
foreach ($name in $taskVariables) { $taskOriginal[$name] = [Environment]::GetEnvironmentVariable($name,'Process') }
$taskRuns = [Collections.Generic.List[object]]::new()
$taskArtifactBefore = (Get-FileHash -LiteralPath $taskExecutable -Algorithm SHA256).Hash
foreach ($sample in $taskSamples) { $sample.Before = (Get-FileHash -LiteralPath $sample.Path -Algorithm SHA256).Hash }
function Invoke-Task10Workflow([string]$Label, [string[]]$Cases) {
    $taskLog = Join-Path $taskOutput ($Label + '.log')
    $taskTimer = [Diagnostics.Stopwatch]::StartNew()
    & $taskExecutable @Cases -o ($taskLog + ',txt')
    $taskExit = $LASTEXITCODE
    $taskTimer.Stop()
    $taskChecks = @()
    foreach ($line in (Get-Content -LiteralPath $taskLog)) {
        if ($line -match 'successful check us/work:\s+(\d+)\s+(\d+)') {
            $taskChecks += @{ elapsedUs = [long]$Matches[1]; workUsed = [long]$Matches[2] }
        }
    }
    $taskRuns.Add(@{ label = $Label; cases = $Cases; exitCode = $taskExit; durationMs = $taskTimer.ElapsedMilliseconds; checks = $taskChecks })
    if ($taskExit -ne 0) { Get-Content -LiteralPath $taskLog -Tail 32; throw "Workflow failed: $Label" }
    if ($Cases -contains 'SclTask10OfflineWorkflow') {
        if ($taskChecks.Count -ne 2) { throw "Expected normal/narrow check measurements: $Label" }
        foreach ($check in $taskChecks) {
            if ($check.elapsedUs -lt 0 -or $check.workUsed -lt 1 -or $check.workUsed -gt 100000) { throw "Invalid check budget: $Label" }
        }
    }
    Write-Output "$Label passed"
}
try {
    $env:PATH = (Join-Path $taskBuild 'bin') + ';C:\Windows\System32;C:\Windows'
    $env:QT_QPA_PLATFORM = 'windows'
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $taskBuild 'bin/platforms'
    $env:IEC61850_LOCAL_SCL = ''; $env:IEC61850_T100_IED = ''; $env:IEC61850_T104_EXPECT_MV = ''
    foreach ($scale in @('1','1.25','1.5')) {
        $env:QT_SCALE_FACTOR = $scale
        $env:IEC61850_T102_SCREENSHOT = Join-Path $taskOutput ('Synthetic-Evidence-' + $scale)
        $env:IEC61850_T103_SCREENSHOT = Join-Path $taskOutput ('Synthetic-Advanced-' + $scale)
        $env:IEC61850_T104_SCREENSHOT = Join-Path $taskOutput ('Synthetic-Offline-' + $scale)
        Invoke-Task10Workflow ('Dpi-' + $scale) @('SclTask10EvidenceWorkflow','SclTask10AdvancedWorkflow','SclTask10OfflineWorkflow')
    }
    $env:IEC61850_T102_SCREENSHOT = ''; $env:IEC61850_T103_SCREENSHOT = ''; $env:IEC61850_T104_SCREENSHOT = ''
    $env:QT_SCALE_FACTOR = '1'
    foreach ($sample in $taskSamples) {
        $env:IEC61850_LOCAL_SCL = $sample.Path; $env:IEC61850_T100_IED = $sample.Ied
        if ($sample.Label -eq 'Icd') { $env:IEC61850_T104_EXPECT_MV = '1' }
        else { [Environment]::SetEnvironmentVariable('IEC61850_T104_EXPECT_MV',$null,'Process') }
        Invoke-Task10Workflow ($sample.Label + '-Views') @('SclTask10EvidenceWorkflow','SclTask10AdvancedWorkflow')
        for ($round = 1; $round -le $OfflineRounds; ++$round) {
            Invoke-Task10Workflow ('{0}-Offline-{1:d2}' -f $sample.Label,$round) @('SclTask10OfflineWorkflow')
        }
    }
    foreach ($sample in $taskSamples) {
        if ($sample.Before -ne (Get-FileHash -LiteralPath $sample.Path -Algorithm SHA256).Hash) { throw "Source fingerprint changed: $($sample.Label)" }
    }
    if ($taskArtifactBefore -ne (Get-FileHash -LiteralPath $taskExecutable -Algorithm SHA256).Hash) { throw 'Executable changed during acceptance.' }
    Write-Output 'All local sources and executable fingerprints unchanged.'
}
finally {
    @{ executableSha256 = $taskArtifactBefore; samples = $taskSamples; runs = @($taskRuns.ToArray()) } |
        ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $taskOutput 'Acceptance.json') -Encoding utf8NoBOM
    foreach ($name in $taskVariables) { [Environment]::SetEnvironmentVariable($name,$taskOriginal[$name],'Process') }
}
