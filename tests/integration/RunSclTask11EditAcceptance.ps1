param(
    [Parameter(Mandatory=$true)][string]$BuildDirectory,
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [string]$ScdPath,
    [ValidateRange(1,30)][int]$Rounds=10
)
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$bin=Join-Path $build 'bin'
$program=Join-Path $bin 'SclUnitEditPrototype.exe'
$test=Join-Path $bin 'SclUnitEditPrototypeTest.exe'
$output=Join-Path $build $OutputName
if(Test-Path -LiteralPath $output) {throw 'Preserve previous evidence; choose a new OutputName.'}
if($ScdPath) {$ScdPath=(Resolve-Path -LiteralPath $ScdPath).Path}
$sourceHash=if($ScdPath) {(Get-FileHash -LiteralPath $ScdPath -Algorithm SHA256).Hash} else {''}
$programHash=(Get-FileHash -LiteralPath $program -Algorithm SHA256).Hash
$testHash=(Get-FileHash -LiteralPath $test -Algorithm SHA256).Hash
$original=@{}
foreach($name in @('PATH','IEC61850_LOCAL_SCL')) {$original[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
New-Item -ItemType Directory -Path $output | Out-Null
function Invoke-PrototypeProcess([string]$Executable,[string[]]$Arguments,[string]$Prefix) {
    $start=[Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$Executable; $start.UseShellExecute=$false; $start.CreateNoWindow=$true
    $start.RedirectStandardOutput=$true; $start.RedirectStandardError=$true
    foreach($argument in $Arguments) {$start.ArgumentList.Add($argument)}
    $process=[Diagnostics.Process]::Start($start)
    try {
        $stdout=$process.StandardOutput.ReadToEndAsync(); $stderr=$process.StandardError.ReadToEndAsync()
        $timer=[Diagnostics.Stopwatch]::StartNew()
        while(-not $process.WaitForExit(1000)) {
            if($timer.Elapsed.TotalSeconds -gt 120) {$process.Kill(); $process.WaitForExit(5000)|Out-Null; throw "Prototype timeout: $Prefix"}
        }
        $text=$stdout.GetAwaiter().GetResult(); $errorText=$stderr.GetAwaiter().GetResult()
        # Preserve the full result BEFORE interpreting failure or throwing.
        $text | Set-Content -LiteralPath ($Prefix+'.stdout.log') -Encoding utf8NoBOM
        $errorText | Set-Content -LiteralPath ($Prefix+'.stderr.log') -Encoding utf8NoBOM
        @{ExitCode=$process.ExitCode;ElapsedMs=$timer.ElapsedMilliseconds} | ConvertTo-Json |
            Set-Content -LiteralPath ($Prefix+'.process.json') -Encoding utf8NoBOM
        if($process.ExitCode -ne 0) {throw "Prototype failed; inspect $Prefix.stdout.log and .stderr.log"}
        return $text
    } finally {$process.Dispose()}
}
try {
    $env:PATH=$bin+';C:\Windows\System32;C:\Windows'
    $env:IEC61850_LOCAL_SCL=$ScdPath
    for($round=1;$round -le $Rounds;++$round) {
        if($ScdPath) {
            $prefix=Join-Path $output ('local-{0:d2}' -f $round)
            Invoke-PrototypeProcess $test @('LocalProposalOnly','-o',($prefix+'.log,txt')) $prefix | Out-Null
        }
        $folder=Join-Path $output ('demo-{0:d2}' -f $round)
        New-Item -ItemType Directory -Path $folder | Out-Null
        $result=Invoke-PrototypeProcess $program @('--demo',$folder) (Join-Path $folder 'run')
        $summary=$result | ConvertFrom-Json
        if(-not($summary.validated -and $summary.sclWritten -and $summary.recordWritten)) {throw 'Demo did not complete both outputs.'}
        $record=Get-Content -LiteralPath (Join-Path $folder 'change.json') -Raw | ConvertFrom-Json
        $hash=(Get-FileHash -LiteralPath (Join-Path $folder 'Task11Units.unit-revised.scd') -Algorithm SHA256).Hash
        if($hash -ne $record.outputSha256 -or $record.candidateCombined -ne 'mA') {throw 'Demo output did not match its validated record.'}
    }
    if($ScdPath -and (Get-FileHash -LiteralPath $ScdPath -Algorithm SHA256).Hash -ne $sourceHash) {throw 'Local source changed.'}
    if((Get-FileHash -LiteralPath $program -Algorithm SHA256).Hash -ne $programHash -or
       (Get-FileHash -LiteralPath $test -Algorithm SHA256).Hash -ne $testHash) {throw 'Prototype binaries changed during acceptance.'}
    @{Rounds=$Rounds;SourceSha256=$sourceHash;ProgramSha256=$programHash;TestSha256=$testHash;DemoBothOutputs=$true;RealSourceReadOnly=$true} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'batch.json') -Encoding utf8NoBOM
} finally {
    foreach($name in $original.Keys) {[Environment]::SetEnvironmentVariable($name,$original[$name],'Process')}
}
