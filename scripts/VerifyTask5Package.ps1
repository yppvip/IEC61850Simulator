param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
$archivePath=(Resolve-Path -LiteralPath $Archive).Path
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $output){throw 'Choose a new deployment evidence directory.'}
New-Item -ItemType Directory -Path $output | Out-Null
Expand-Archive -LiteralPath $archivePath -DestinationPath $output
$package=Join-Path $output 'IEC61850Simulator'
$manifest=Get-Content -Raw -LiteralPath (Join-Path $package 'manifest.json') | ConvertFrom-Json
$paths=@($manifest | ForEach-Object Path)
foreach($record in $manifest){
    $path=[IO.Path]::GetFullPath((Join-Path $package $record.Path))
    if(!$path.StartsWith($package+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Invalid manifest path.'}
    if((Get-Item -LiteralPath $path).Length -ne $record.Bytes -or (Get-FileHash -LiteralPath $path).Hash -ne $record.Sha256){throw "Manifest mismatch: $($record.Path)"}
}
$actual=@(Get-ChildItem -LiteralPath $package -Recurse -File | ForEach-Object {[IO.Path]::GetRelativePath($package,$_.FullName).Replace('\','/')} | Where-Object {$_ -ne 'manifest.json'})
if(Compare-Object ($paths|Sort-Object) ($actual|Sort-Object)){throw 'Package contains unlisted or missing files.'}
if(@($actual|Where-Object {$_ -match 'Test\.exe$|(?:^|/)Qt6Test\.dll$|\.(scd|icd|cid|ccd|iid)$'}).Count){throw 'Unexpected test binaries or engineering files in the runtime package.'}
foreach($required in @('IEC61850Simulator.exe','platforms/qwindows.dll','sqldrivers/qsqlite.dll','modelread/Terminology.sqlite','licenses/libIEC61850-COPYING','config/Redis.json')){
    if($required -notin $actual){throw "Missing runtime file: $required"}
}
$redis=Get-Content -Raw -LiteralPath (Join-Path $package 'config/Redis.json') | ConvertFrom-Json
if($redis.autoStart -or $redis.host -ne '127.0.0.1'){throw 'Unexpected Redis runtime configuration.'}

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class Task5Windows {
    private delegate bool EnumProc(IntPtr handle, IntPtr parameter);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc callback, IntPtr parameter);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr handle, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] private static extern int GetWindowText(IntPtr handle, StringBuilder text, int maximum);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr handle);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr handle, uint message, IntPtr wParam, IntPtr lParam);
    public static IntPtr[] Windows(uint pid) {
        var results=new List<IntPtr>();
        EnumWindows((handle, parameter) => { uint owner; GetWindowThreadProcessId(handle, out owner); if(owner==pid) results.Add(handle); return true; }, IntPtr.Zero);
        return results.ToArray();
    }
    public static string Caption(IntPtr handle) { var text=new StringBuilder(512); GetWindowText(handle,text,text.Capacity); return text.ToString(); }
}
'@

$old=@{}
foreach($name in @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','QT_PLUGIN_PATH','IEC61850_TEST_SETTINGS_DIR')){
    $old[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
$process=$null
$result=[ordered]@{archiveSha256=(Get-FileHash -LiteralPath $archivePath).Hash;manifestFiles=$manifest.Count;manifestVerified=$true;cleanPath=$null;started=$false;window=$null;loadedModules=@();packageModules=@();redisStatus=$null;exitCode=$null;isolatedSettings=$false;completed=$false}
try{
    $profile=Join-Path $output 'isolated-settings'
    New-Item -ItemType Directory -Path $profile | Out-Null
    $env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM='windows'
    [Environment]::SetEnvironmentVariable('QT_QPA_PLATFORM_PLUGIN_PATH',$null,'Process')
    [Environment]::SetEnvironmentVariable('QT_PLUGIN_PATH',$null,'Process')
    $env:IEC61850_TEST_SETTINGS_DIR=$profile
    $result.cleanPath=$env:PATH
    $process=Start-Process -FilePath (Join-Path $package 'IEC61850Simulator.exe') -WorkingDirectory $package -WindowStyle Hidden -PassThru
    $result.started=$true
    $timer=[Diagnostics.Stopwatch]::StartNew()
    $mainHandle=[IntPtr]::Zero
    $logPath=Join-Path $package 'logs/IEC61850Simulator.log'
    while($timer.Elapsed.TotalSeconds -lt 20 -and !$process.HasExited){
        $handles=[Task5Windows]::Windows([uint32]$process.Id)
        foreach($handle in $handles){
            if([Task5Windows]::Caption($handle) -eq 'IEC61850Simulator'){$mainHandle=$handle}
        }
        if(Test-Path -LiteralPath $logPath){
            $log=Get-Content -Raw -LiteralPath $logPath
            if($log -match 'Redis 已连接：'){$result.redisStatus='available'}
            elseif($log -match 'Redis 数据库不可用：'){$result.redisStatus='unavailable'}
        }
        if($mainHandle -ne [IntPtr]::Zero -and $result.redisStatus){break}
        Start-Sleep -Milliseconds 100
    }
    if($process.HasExited -or $mainHandle -eq [IntPtr]::Zero -or !$result.redisStatus){throw 'Package did not reach its native main window and Redis startup result.'}
    $result.window=[ordered]@{handle=$mainHandle.ToInt64();caption=[Task5Windows]::Caption($mainHandle);visible=[Task5Windows]::IsWindowVisible($mainHandle)}
    $modules=@((Get-Process -Id $process.Id).Modules)
    $result.loadedModules=@($modules | Where-Object {$_.ModuleName -match '^Qt6|^qwindows\.dll$|^libqtadvanceddocking'} | ForEach-Object {[ordered]@{name=$_.ModuleName;path=$_.FileName}})
    $result.packageModules=@($modules | Where-Object {$_.FileName.StartsWith($package+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)} | ForEach-Object ModuleName)
    if($modules | Where-Object {$_.FileName -match '[\\/]msys64[\\/]'} ){throw 'A running module was loaded from the development toolchain.'}
    foreach($module in @('Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','qwindows.dll','libqtadvanceddocking-qt6d.dll')){
        $matching=@($result.loadedModules|Where-Object {$_.name -eq $module})
        if($matching.Count -ne 1 -or !$matching[0].path.StartsWith($package+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw "Runtime module not loaded from package: $module"}
    }
    if($result.redisStatus -eq 'unavailable'){
        $modalTimer=[Diagnostics.Stopwatch]::StartNew()
        do{
            $modals=@([Task5Windows]::Windows([uint32]$process.Id)|Where-Object {[Task5Windows]::Caption($_) -eq 'Redis'})
            if(!$modals.Count){Start-Sleep -Milliseconds 50}
        }while(!$modals.Count -and $modalTimer.Elapsed.TotalSeconds -lt 2 -and !$process.HasExited)
        foreach($handle in $modals){[void][Task5Windows]::PostMessage($handle,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)}
    }
    Start-Sleep -Milliseconds 150
    [void][Task5Windows]::PostMessage($mainHandle,0x0010,[IntPtr]::Zero,[IntPtr]::Zero)
    if(!$process.WaitForExit(10000)){throw 'Native package did not exit after close.'}
    $result.exitCode=$process.ExitCode
    $result.isolatedSettings=@(Get-ChildItem -LiteralPath $profile -Recurse -File -Filter '*.ini').Count -gt 0
    if($result.exitCode -ne 0 -or !$result.isolatedSettings){throw 'Package exit or isolated profile verification failed.'}
    $result.completed=$true
}finally{
    if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}
    foreach($name in $old.Keys){[Environment]::SetEnvironmentVariable($name,$old[$name],'Process')}
    [IO.File]::WriteAllText((Join-Path $output 'result.json'),(($result|ConvertTo-Json -Depth 8)+"`n"),[Text.UTF8Encoding]::new($false))
}
Write-Output "Package manifest, native startup and normal exit verified ($($result.manifestFiles) files)."
