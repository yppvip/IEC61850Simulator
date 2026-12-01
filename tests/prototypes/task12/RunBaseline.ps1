param(
    [string]$BuildDirectory='build/task12-t120',
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [switch]$DataSetOnly
)
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$bin=Join-Path $build 'frozen-baseline/bin'
$output=Join-Path $build $OutputName
if(Test-Path -LiteralPath $output) {throw 'Evidence already exists; choose a new OutputName.'}
New-Item -ItemType Directory -Path $output | Out-Null
$original=@{}
foreach($name in @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_LOCAL_SCL',
    'IEC61850_MMS_ARTIFACT','IEC61850_T112_SCREENSHOT','IEC61850_T114_SCREENSHOT','IEC61850_HIERARCHY_NARROW')) {
    $original[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
try {
    $env:PATH=$bin+';C:\Windows\System32;C:\Windows'
    $env:QT_QPA_PLATFORM='windows'; $env:QT_QPA_PLATFORM_PLUGIN_PATH=Join-Path $bin 'platforms'
    $env:QT_SCALE_FACTOR='1'; $env:IEC61850_LOCAL_SCL=$null; $env:IEC61850_HIERARCHY_NARROW=$null
    $env:IEC61850_MMS_ARTIFACT=Join-Path $output 'mms'
    $env:IEC61850_T112_SCREENSHOT=Join-Path $output 'units'
    $env:IEC61850_T114_SCREENSHOT=Join-Path $output 'proposal'
    $cases=@(if($DataSetOnly) {'SclAdvancedDataSets'} else {'SclMmsWorkbench','SclMmsNavigation',
        'SclMmsNavigationPaging','SclAdvancedDataSets','SclTask11UnitWorkflow','SclTask11EditWorkflow','SclResponsiveAndClose'})
    $exe=Join-Path $bin 'MainWindowBaselineTest.exe'
    $start=[Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$exe; $start.UseShellExecute=$false; $start.CreateNoWindow=$true
    $start.RedirectStandardOutput=$true; $start.RedirectStandardError=$true
    foreach($argument in ($cases+@('-o',(Join-Path $output 'test.log,txt')))) {$start.ArgumentList.Add($argument)}
    $process=[Diagnostics.Process]::Start($start)
    try {
        $stdout=$process.StandardOutput.ReadToEndAsync(); $stderr=$process.StandardError.ReadToEndAsync()
        if(-not $process.WaitForExit(60000)) {$process.Kill(); $process.WaitForExit(); throw 'Native baseline timeout; evidence preserved.'}
        $stdout.GetAwaiter().GetResult() | Set-Content (Join-Path $output 'stdout.log') -Encoding utf8NoBOM
        $stderr.GetAwaiter().GetResult() | Set-Content (Join-Path $output 'stderr.log') -Encoding utf8NoBOM
        @{ExitCode=$process.ExitCode;ExecutableSha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash;
            Cases=$cases;Source='synthetic';Platform='windows';Settings='temporary INI per existing fixture'} |
            ConvertTo-Json | Set-Content (Join-Path $output 'process.json') -Encoding utf8NoBOM
        if($process.ExitCode -ne 0) {throw "Native baseline failed; inspect $output/test.log. Do not advance T12 stage."}
    } finally {$process.Dispose()}
} finally {
    foreach($name in $original.Keys) {[Environment]::SetEnvironmentVariable($name,$original[$name],'Process')}
}
