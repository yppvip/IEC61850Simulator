param(
    [string]$BuildDirectory='build/task12-t129',
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName,
    [ValidateSet('offscreen','windows')][string]$Platform='offscreen',
    [double[]]$Scales=@(1,1.25,1.5,2),
    [ValidateSet('dark','light')][string[]]$Themes=@('dark','light')
)
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$bin=Join-Path $build 'bin';$output=Join-Path $build $OutputName
if(Test-Path -LiteralPath $output){throw 'Preserve prior evidence; choose another OutputName.'}
New-Item -ItemType Directory -Path $output|Out-Null
$saved=@{}
foreach($name in @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_UI_THEME','IEC61850_UI_LANGUAGE','IEC61850_T129_OUTPUT','IEC61850_LOCAL_SCL')){$saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try{
    $env:PATH=$bin+';C:\Windows\System32;C:\Windows';$env:QT_QPA_PLATFORM=$Platform;$env:QT_QPA_PLATFORM_PLUGIN_PATH=Join-Path $bin 'platforms';$env:IEC61850_LOCAL_SCL=$null;$env:IEC61850_UI_LANGUAGE='zh'
    foreach($theme in $Themes){$env:IEC61850_UI_THEME=$theme
        foreach($scale in $Scales){if($scale -notin @(1,1.25,1.5,2)){throw 'Unsupported scale'};$env:QT_SCALE_FACTOR=$scale.ToString([Globalization.CultureInfo]::InvariantCulture)
            foreach($batch in @(@{Name='settings';Cases=@('SettingsWorkflow')},@{Name='utility';Cases=@('CommandWorkflow','UtilityWorkflow')})){
                $env:IEC61850_T129_OUTPUT=Join-Path $output ($theme+'-'+$env:QT_SCALE_FACTOR+'/'+$batch.Name);New-Item -ItemType Directory -Path $env:IEC61850_T129_OUTPUT|Out-Null
                $start=[Diagnostics.ProcessStartInfo]::new();$start.FileName=Join-Path $bin 'MainWindowBaselineTest.exe';$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
                foreach($argument in ($batch.Cases+@('-o',(Join-Path $env:IEC61850_T129_OUTPUT 'test.log,txt')))){$start.ArgumentList.Add($argument)}
                $process=[Diagnostics.Process]::Start($start)
                try{$stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync();$timeout=-not $process.WaitForExit(30000);if($timeout){$process.Kill();$process.WaitForExit()}
                    $stdout.GetAwaiter().GetResult()|Set-Content (Join-Path $env:IEC61850_T129_OUTPUT 'stdout.log') -Encoding utf8NoBOM
                    $stderr.GetAwaiter().GetResult()|Set-Content (Join-Path $env:IEC61850_T129_OUTPUT 'stderr.log') -Encoding utf8NoBOM
                    @{ExitCode=$process.ExitCode;Timeout=$timeout;Scale=$scale;Theme=$theme;Platform=$Platform;Batch=$batch.Name;ExecutableSha256=(Get-FileHash -LiteralPath $start.FileName).Hash}|ConvertTo-Json|Set-Content (Join-Path $env:IEC61850_T129_OUTPUT 'process.json') -Encoding utf8NoBOM
                    if($timeout -or $process.ExitCode){throw "Settings matrix failed: $env:IEC61850_T129_OUTPUT"};Write-Output "$theme / $scale / $($batch.Name) passed"
                }finally{$process.Dispose()}
            }
        }
    }
}finally{foreach($name in $saved.Keys){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}}
