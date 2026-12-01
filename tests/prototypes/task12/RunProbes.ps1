param(
    [string]$BaselineDirectory = 'build/task12-t120',
    [string]$ProbeDirectory = 'build/task12-t120/probes',
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [double[]]$Scales = @(1,1.25,1.5,2)
)
$ErrorActionPreference='Stop'
$baseline=(Resolve-Path -LiteralPath $BaselineDirectory).Path
$probe=(Resolve-Path -LiteralPath $ProbeDirectory).Path
$output=Join-Path $probe $OutputName
if(Test-Path -LiteralPath $output) {throw 'Evidence already exists; choose a new OutputName.'}
$exe=Join-Path $probe 'bin/UiTechnologyProbe.exe'
$original=@{}
foreach($name in @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_T120_OUTPUT','IEC61850_LOCAL_SCL')) {
    $original[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
New-Item -ItemType Directory -Path $output | Out-Null
try {
    $env:PATH=(Join-Path $baseline 'bin')+';C:\Windows\System32;C:\Windows'
    $env:QT_QPA_PLATFORM='windows'
    $env:QT_QPA_PLATFORM_PLUGIN_PATH=Join-Path $baseline 'bin/platforms'
    $env:IEC61850_LOCAL_SCL=$null
    foreach($scale in $Scales) {
        if($scale -notin @(1,1.25,1.5,2)) {throw 'Only the T12 display matrix is supported.'}
        $env:QT_SCALE_FACTOR=$scale.ToString([Globalization.CultureInfo]::InvariantCulture)
        $env:IEC61850_T120_OUTPUT=Join-Path $output ('scale-'+$env:QT_SCALE_FACTOR)
        New-Item -ItemType Directory -Path $env:IEC61850_T120_OUTPUT | Out-Null
        $start=[Diagnostics.ProcessStartInfo]::new()
        $start.FileName=$exe; $start.UseShellExecute=$false; $start.CreateNoWindow=$true
        $start.RedirectStandardOutput=$true; $start.RedirectStandardError=$true
        foreach($argument in @('-o',(Join-Path $env:IEC61850_T120_OUTPUT 'test.log,txt'))) {$start.ArgumentList.Add($argument)}
        $process=[Diagnostics.Process]::Start($start)
        try {
            $stdout=$process.StandardOutput.ReadToEndAsync(); $stderr=$process.StandardError.ReadToEndAsync()
            if(-not $process.WaitForExit(60000)) {$process.Kill(); $process.WaitForExit(); throw 'Probe timeout; evidence preserved.'}
            $stdout.GetAwaiter().GetResult() | Set-Content (Join-Path $env:IEC61850_T120_OUTPUT 'stdout.log') -Encoding utf8NoBOM
            $stderr.GetAwaiter().GetResult() | Set-Content (Join-Path $env:IEC61850_T120_OUTPUT 'stderr.log') -Encoding utf8NoBOM
            @{ExitCode=$process.ExitCode;Scale=$scale;ExecutableSha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash} |
                ConvertTo-Json | Set-Content (Join-Path $env:IEC61850_T120_OUTPUT 'process.json') -Encoding utf8NoBOM
            if($process.ExitCode -ne 0) {throw "Probe failed; inspect $env:IEC61850_T120_OUTPUT/test.log"}
        } finally {$process.Dispose()}
    }
} finally {
    foreach($name in $original.Keys) {[Environment]::SetEnvironmentVariable($name,$original[$name],'Process')}
}
