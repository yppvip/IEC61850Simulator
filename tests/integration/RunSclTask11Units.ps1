param(
    [Parameter(Mandatory = $true)][string]$BuildDirectory,
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [string]$ScdPath,
    [ValidateRange(1,30)][int]$Rounds = 1,
    [double[]]$Scales = @(1,1.25,1.5),
    [ValidateSet('SclTask11UnitWorkflow','SclTask11EditWorkflow')][string]$Workflow = 'SclTask11UnitWorkflow'
)
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$bin = Join-Path $build 'bin'
$executable = Join-Path $bin 'MainWindowBaselineTest.exe'
$output = Join-Path $build $OutputName
if (Test-Path -LiteralPath $output) { throw 'Preserve previous evidence; choose another OutputName.' }
if ($ScdPath) { $ScdPath = (Resolve-Path -LiteralPath $ScdPath).Path }
$hash = if ($ScdPath) { (Get-FileHash -LiteralPath $ScdPath -Algorithm SHA256).Hash } else { '' }
$binaryHash = (Get-FileHash -LiteralPath $executable -Algorithm SHA256).Hash
$variables = @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_LOCAL_SCL')
$original = @{}
foreach ($name in $variables) { $original[$name] = [Environment]::GetEnvironmentVariable($name,'Process') }
New-Item -ItemType Directory -Path $output | Out-Null
try {
    $env:PATH = $bin + ';C:\Windows\System32;C:\Windows'
    $env:QT_QPA_PLATFORM = 'windows'
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $bin 'platforms'
    $env:IEC61850_LOCAL_SCL = $ScdPath
    foreach ($scale in $Scales) {
        if ($scale -notin @(1,1.25,1.5)) { throw 'Only the frozen synthetic scale matrix is supported.' }
        $env:QT_SCALE_FACTOR = $scale.ToString([Globalization.CultureInfo]::InvariantCulture)
        for ($round=1; $round -le $Rounds; ++$round) {
            $log = Join-Path $output ('scale-{0}-round-{1:d2}.log' -f $env:QT_SCALE_FACTOR,$round)
            $start = [Diagnostics.ProcessStartInfo]::new()
            $start.FileName = $executable; $start.UseShellExecute = $false; $start.CreateNoWindow = $true
            foreach ($argument in @($Workflow,'-o',($log+',txt'))) { $start.ArgumentList.Add($argument) }
            $process = [Diagnostics.Process]::Start($start)
            try {
                $timer = [Diagnostics.Stopwatch]::StartNew()
                while (-not $process.WaitForExit(1000)) {
                    if ($timer.Elapsed.TotalSeconds -gt 180) {
                        $process.Kill(); $process.WaitForExit(5000) | Out-Null
                        throw "Unit workflow timed out; preserve $log"
                    }
                }
                if ($process.ExitCode -ne 0) { throw "Unit workflow failed; inspect $log" }
            } finally { $process.Dispose() }
        }
    }
    if ($ScdPath -and (Get-FileHash -LiteralPath $ScdPath -Algorithm SHA256).Hash -ne $hash) { throw 'Source fingerprint changed.' }
    if ((Get-FileHash -LiteralPath $executable -Algorithm SHA256).Hash -ne $binaryHash) { throw 'Test binary changed during acceptance.' }
    @{ScdSha256=$hash;ExecutableSha256=$binaryHash;Rounds=$Rounds;Scales=$Scales;Workflow=$Workflow;NativeProgramDriven=$true} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'batch.json') -Encoding utf8NoBOM
} finally {
    foreach ($name in $variables) { [Environment]::SetEnvironmentVariable($name,$original[$name],'Process') }
}
