param(
    [string]$BuildDirectory='build/windows-ucrt64-debug',
    [string]$OutputDirectory='build/task12-t1210/off',
    [switch]$UnitExportOn
)
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $output){throw 'Choose a new evidence directory; previous results are retained.'}
$cache=[IO.File]::ReadAllText((Join-Path $build 'CMakeCache.txt'))
$expected=if($UnitExportOn){'ON'}else{'OFF'}
if($cache -notmatch ('IEC61850_ENABLE_SCL_UNIT_EXPORT:BOOL='+$expected+'(?:\r?\n|$)')){throw 'Unit export build option does not match the requested suite.'}
$cmake=[regex]::Match($cache,'(?m)^CMAKE_COMMAND:INTERNAL=(.+)\r?$').Groups[1].Value.Trim()
$ctest=Join-Path (Split-Path $cmake) 'ctest.exe'
if(-not(Test-Path -LiteralPath $ctest)){throw 'CTest is unavailable in the configured toolchain.'}
New-Item -ItemType Directory -Path $output | Out-Null
$bin=Join-Path $build 'bin'
$names=@('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_SCALE_FACTOR','IEC61850_UI_THEME','IEC61850_UI_LANGUAGE','IEC61850_LOCAL_SCL','IEC61850_T112_SCREENSHOT')
$names+=@(122..129|ForEach-Object{'IEC61850_T'+$_+'_OUTPUT'})
$saved=@{};foreach($name in $names){$saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try{
    $env:PATH=$bin+';C:\Windows\System32;C:\Windows'
    $env:QT_QPA_PLATFORM='offscreen';$env:QT_QPA_PLATFORM_PLUGIN_PATH=Join-Path $bin 'platforms'
    $env:QT_SCALE_FACTOR='1';$env:IEC61850_UI_THEME='dark';$env:IEC61850_UI_LANGUAGE='zh'
    $env:IEC61850_LOCAL_SCL=$null;$env:IEC61850_T112_SCREENSHOT=$null
    foreach($stage in 122..129){$directory=Join-Path $output ('screenshots/T'+$stage);New-Item -ItemType Directory -Path $directory -Force | Out-Null;[Environment]::SetEnvironmentVariable(('IEC61850_T'+$stage+'_OUTPUT'),$directory,'Process')}
    $arguments=@('--test-dir',$build,'--output-on-failure','-j','1','--output-junit',(Join-Path $output 'ctest.xml'))
    if($UnitExportOn){$arguments+=@('-R','^(SclUnitWorkflow|SclUnitEditWorkflow)$')}
    $start=Get-Date
    & $ctest @arguments *> (Join-Path $output 'ctest.log')
    $code=$LASTEXITCODE
    $images=@(Get-ChildItem (Join-Path $output 'screenshots') -Recurse -File -Filter '*.png' | Sort-Object FullName | ForEach-Object{
        [ordered]@{Path=[IO.Path]::GetRelativePath($output,$_.FullName).Replace('\','/');Bytes=$_.Length;Sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}
    })
    $appHash=if(Test-Path (Join-Path $bin 'IEC61850Simulator.exe')){(Get-FileHash (Join-Path $bin 'IEC61850Simulator.exe')).Hash}else{$null}
    $summary=[ordered]@{UnitExport=$expected;ExitCode=$code;Started=$start.ToString('o');Seconds=[math]::Round(((Get-Date)-$start).TotalSeconds,2);CleanPath=$true;Serial=$true;Scale=1;Theme='dark';Language='zh';ExternalProjectUsed=$false;ScreenshotCount=$images.Count;AppSha256=$appHash;TestSha256=(Get-FileHash (Join-Path $bin 'MainWindowBaselineTest.exe')).Hash}
    foreach($entry in @(@{Name='summary.json';Value=$summary},@{Name='screenshots.json';Value=$images})){
        [IO.File]::WriteAllText((Join-Path $output $entry.Name),(ConvertTo-Json -InputObject $entry.Value -Depth 8).Replace("`r`n","`n")+"`n",[Text.UTF8Encoding]::new($false))
    }
    $cards=foreach($item in $images){$path=[Net.WebUtility]::HtmlEncode($item.Path);'<figure><a href="'+$path+'"><img loading="lazy" src="'+$path+'" alt="'+$path+'"></a><figcaption>'+$path+'</figcaption></figure>'}
    $html='<!doctype html><html lang="zh"><meta charset="utf-8"><title>Task12 截图索引</title><style>body{font:14px system-ui;background:#121921;color:#eee;padding:24px}main{display:grid;grid-template-columns:repeat(auto-fit,minmax(420px,1fr));gap:20px}figure{margin:0}img{width:100%;border:1px solid #506070}figcaption{overflow-wrap:anywhere}a{color:#6cdde0}</style><h1>Task12 综合流程截图</h1><p>本轮为深色中文、100% 离屏布局证据。人工、实体跨屏和其他缩放的历史记录分列于阶段文档。</p><main>'+($cards -join "`n")+'</main></html>'
    [IO.File]::WriteAllText((Join-Path $output 'screenshots.html'),$html,[Text.UTF8Encoding]::new($false))
    Get-Content (Join-Path $output 'ctest.log') -Tail 7
    if($code){throw ('CTest failed; evidence retained at '+$output)}
}finally{foreach($name in $saved.Keys){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}}
