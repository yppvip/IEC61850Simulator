param(
    [string]$BuildDirectory='build/task12-t122',
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [ValidateSet('offscreen','windows')][string]$Platform='offscreen',
    [double[]]$Scales=@(1,1.25,1.5,2),
    [string[]]$Variants=@('dark-zh','light-zh','dark-en','light-en'),
    [switch]$NavigationOnly
)
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$bin=Join-Path $build 'bin'; $output=Join-Path $build $OutputName
if(Test-Path -LiteralPath $output){throw 'Preserve prior evidence; choose another OutputName.'}
New-Item -ItemType Directory -Path $output|Out-Null
$saved=@{}
foreach($name in @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_UI_THEME','IEC61850_UI_LANGUAGE','IEC61850_T122_OUTPUT','IEC61850_T112_SCREENSHOT','IEC61850_LOCAL_SCL')){
    $saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
try {
    $env:PATH=$bin+';C:\Windows\System32;C:\Windows'; $env:QT_QPA_PLATFORM=$Platform
    $env:QT_QPA_PLATFORM_PLUGIN_PATH=Join-Path $bin 'platforms'; $env:IEC61850_LOCAL_SCL=$null; $env:IEC61850_T112_SCREENSHOT=$null
    foreach($variant in $Variants) {
        if($variant -notin @('dark-zh','light-zh','dark-en','light-en')){throw 'Unsupported theme/language'}
        $env:IEC61850_UI_THEME,$env:IEC61850_UI_LANGUAGE=$variant.Split('-')
        foreach($scale in $Scales) {
            if($scale -notin @(1,1.25,1.5,2)){throw 'Unsupported scale'}
            $env:QT_SCALE_FACTOR=$scale.ToString([Globalization.CultureInfo]::InvariantCulture)
            $env:IEC61850_T122_OUTPUT=Join-Path $output ($variant+'-'+$env:QT_SCALE_FACTOR)
            New-Item -ItemType Directory -Path $env:IEC61850_T122_OUTPUT|Out-Null
            $start=[Diagnostics.ProcessStartInfo]::new(); $start.FileName=Join-Path $bin 'MainWindowBaselineTest.exe'
            $start.UseShellExecute=$false; $start.CreateNoWindow=$true; $start.RedirectStandardOutput=$true; $start.RedirectStandardError=$true
            $functions=if($NavigationOnly){@('ShellNavigation')}else{@('ShellNavigation','ShellIsolation','ShellMigration','ShellUserLayout')}
            foreach($argument in @($functions)+@('-o',(Join-Path $env:IEC61850_T122_OUTPUT 'test.log,txt'))){$start.ArgumentList.Add($argument)}
            $process=[Diagnostics.Process]::Start($start)
            try {
                $stdout=$process.StandardOutput.ReadToEndAsync(); $stderr=$process.StandardError.ReadToEndAsync()
                if(-not $process.WaitForExit(30000)){$process.Kill();$process.WaitForExit();throw 'Shell test timeout'}
                $stdout.GetAwaiter().GetResult()|Set-Content (Join-Path $env:IEC61850_T122_OUTPUT 'stdout.log') -Encoding utf8NoBOM
                $stderr.GetAwaiter().GetResult()|Set-Content (Join-Path $env:IEC61850_T122_OUTPUT 'stderr.log') -Encoding utf8NoBOM
                @{ExitCode=$process.ExitCode;Scale=$scale;Variant=$variant;Platform=$Platform;Functions=$functions;ExecutableSha256=(Get-FileHash -LiteralPath $start.FileName).Hash}|
                    ConvertTo-Json|Set-Content (Join-Path $env:IEC61850_T122_OUTPUT 'process.json') -Encoding utf8NoBOM
                if($process.ExitCode){throw "Shell matrix failed: $env:IEC61850_T122_OUTPUT"}
                Write-Output "$variant / $scale passed"
            } finally {$process.Dispose()}
        }
    }
} finally {foreach($name in $saved.Keys){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}}
