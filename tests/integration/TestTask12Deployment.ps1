param(
    [string]$PackageDirectory='build/task12-t1210/delivery-final/IEC61850Simulator',
    [string]$OutputDirectory='build/task12-t1210/deployment-smoke'
)
$ErrorActionPreference='Stop'
$package=(Resolve-Path -LiteralPath $PackageDirectory).Path
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $output){throw 'Choose a new evidence directory.'}
New-Item -ItemType Directory -Path $output | Out-Null
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class Task12NativeWindow {
    public class Info { public long Handle; public string Title; public bool Visible; }
    delegate bool Callback(IntPtr h, IntPtr p);
    [DllImport("user32.dll")] static extern bool EnumWindows(Callback f, IntPtr p);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    public static Info[] Find(uint pid) {
        var items=new List<Info>();
        EnumWindows((h,p)=>{uint owner; GetWindowThreadProcessId(h,out owner);
            if(owner==pid){var title=new StringBuilder(512);GetWindowText(h,title,title.Capacity);
                if(title.Length>0)items.Add(new Info{Handle=h.ToInt64(),Title=title.ToString(),Visible=IsWindowVisible(h)});}
            return true;},IntPtr.Zero);
        return items.ToArray();
    }
    public static void Close(long h){PostMessage(new IntPtr(h),0x10,IntPtr.Zero,IntPtr.Zero);}
}
'@
# Test a copy, so application logs cannot mutate the distributable directory.
$runtime=Join-Path $output 'runtime'
Copy-Item -LiteralPath $package -Destination $runtime -Recurse
$package=$runtime
$config=Get-Content (Join-Path $package 'config/Redis.json') -Raw | ConvertFrom-Json
if($config.autoStart){throw 'The portable deployment smoke must not start Redis.'}
$start=[Diagnostics.ProcessStartInfo]::new()
$start.FileName=Join-Path $package 'IEC61850Simulator.exe';$start.WorkingDirectory=$output
$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.WindowStyle='Hidden'
$start.RedirectStandardError=$true;$start.RedirectStandardOutput=$true
$start.Environment['PATH']=$package+';C:\Windows\System32;C:\Windows'
$start.Environment['QT_QPA_PLATFORM']='windows'
$start.Environment['QT_QPA_PLATFORM_PLUGIN_PATH']=Join-Path $package 'platforms'
$start.Environment.Remove('IEC61850_LOCAL_SCL') | Out-Null
$process=[Diagnostics.Process]::Start($start)
$stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
try{
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do{Start-Sleep -Milliseconds 100;$process.Refresh();$windows=@([Task12NativeWindow]::Find($process.Id))}while(-not $process.HasExited -and -not($windows|Where-Object Title -Match 'IEC61850') -and $timer.ElapsedMilliseconds -lt 10000)
    if($process.HasExited -or -not($windows|Where-Object Title -Match 'IEC61850')){throw 'Packaged native window did not start.'}
    Start-Sleep -Seconds 2
    $process.Refresh()
    $modules=@($process.Modules | Where-Object{$_.ModuleName -match '^(Qt6|qwindows|libqtadvanceddocking)'} | ForEach-Object{[ordered]@{Name=$_.ModuleName;Path=$_.FileName}})
    foreach($name in @('Qt6Core.dll','Qt6Widgets.dll','qwindows.dll')){if($name -notin $modules.Name){throw ('Missing loaded native runtime: '+$name)}}
    foreach($module in $modules){if(-not $module.Path.StartsWith($package+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw ('Runtime loaded outside package: '+$module.Path)}}
    $window=[ordered]@{Windows=$windows;Responding=$process.Responding;HiddenLaunch=$true}
    if(-not $window.Responding){throw 'Packaged native window is not responding.'}
    $closed=$false
    for($attempt=0;$attempt -lt 3 -and -not $process.HasExited;$attempt++){foreach($item in [Task12NativeWindow]::Find($process.Id)){[Task12NativeWindow]::Close($item.Handle)};$closed=$process.WaitForExit(2000)}
    if(-not $process.HasExited){throw 'Native window did not close gracefully.'}
    $result=[ordered]@{NativePlatform='windows';CleanPath=$start.Environment['PATH'];Window=$window;Modules=$modules;ExitCode=$process.ExitCode;GracefulClose=$closed;AppSha256=(Get-FileHash $start.FileName).Hash;RedisAutoStart=$false;IndependentHumanReview=$false}
    [IO.File]::WriteAllText((Join-Path $output 'result.json'),($result|ConvertTo-Json -Depth 8).Replace("`r`n","`n")+"`n",[Text.UTF8Encoding]::new($false))
    if($process.ExitCode){throw ('Packaged process exit: '+$process.ExitCode)}
    Write-Output 'Packaged Windows window started, loaded local Qt/plugins and closed normally.'
}finally{
    if(-not $process.HasExited){$process.Kill();$process.WaitForExit()}
    [IO.File]::WriteAllText((Join-Path $output 'stdout.log'),$stdout.GetAwaiter().GetResult(),[Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText((Join-Path $output 'stderr.log'),$stderr.GetAwaiter().GetResult(),[Text.UTF8Encoding]::new($false))
    $process.Dispose()
}
