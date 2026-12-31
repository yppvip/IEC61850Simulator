param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('1','1.5')][string]$Scale = '1',
    [ValidateRange(1,5)][int]$Rounds = 5
)
$ErrorActionPreference = 'Stop'
if(Test-Path -LiteralPath $OutputDirectory){throw 'Choose a new evidence directory.'}
$exe = (Resolve-Path (Join-Path $BuildDirectory 'bin/MainWindowBaselineTest.exe')).Path
$run = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$old = @{}
foreach($name in 'PATH','QT_QPA_PLATFORM','QT_SCALE_FACTOR','IEC61850_T47_OUTPUT','QT_SCREEN_SCALE_FACTORS'){
    $old[$name] = [Environment]::GetEnvironmentVariable($name)
}
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'windows'
    $env:QT_SCREEN_SCALE_FACTORS = '1'
    $env:QT_SCALE_FACTOR = $Scale
    $env:IEC61850_T47_OUTPUT = $run
    Get-FileHash -LiteralPath $exe | ConvertTo-Json | Set-Content "$run/host.json" -Encoding utf8NoBOM
    for($i=1; $i -le $Rounds; ++$i){
        & $exe IedSimScale -o "$run/scale-$i.log,txt"
        if($LASTEXITCODE){throw "Scale round $i failed."}
    }
    & $exe IedSimLoadedScale -o "$run/loaded.log,txt"
    if($LASTEXITCODE){throw 'Loaded scale failed.'}
    Get-Content "$run/loaded.log" -Tail 6
}finally{
    foreach($name in $old.Keys){[Environment]::SetEnvironmentVariable($name,$old[$name],'Process')}
}
