param(
    [string]$BuildDirectory='build/windows-ucrt64-debug',
    [string]$OutputDirectory='build/task12-t1210/delivery-final',
    [string]$ToolchainDirectory='D:/msys64/ucrt64',
    [switch]$Task5,
    [switch]$Task4
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $output){throw 'Delivery directories are immutable; choose a new OutputDirectory.'}
$cache=[IO.File]::ReadAllText((Join-Path $build 'CMakeCache.txt'))
if($cache -notmatch 'IEC61850_ENABLE_SCL_UNIT_EXPORT:BOOL=OFF(?:\r?\n|$)'){throw 'The standard delivery must use unit export OFF.'}
if($Task4 -and $Task5){throw 'Select one delivery profile.'}
if($Task4 -and ($cache -notmatch 'CMAKE_BUILD_TYPE:STRING=Debug(?:\r?\n|$)' -or
        $cache -notmatch 'IEC61850_ENABLE_MODEL_READ_ONLINE:BOOL=ON(?:\r?\n|$)' -or
        $cache -notmatch 'IEC61850_ENABLE_IED_SIM_MMS:BOOL=ON(?:\r?\n|$)')){
    throw 'Task4 internal delivery requires Debug, online read ON, simulation MMS ON.'
}
if($Task5 -and ($cache -notmatch 'CMAKE_BUILD_TYPE:STRING=Debug(?:\r?\n|$)' -or
        $cache -notmatch 'IEC61850_ENABLE_MODEL_READ_ONLINE:BOOL=ON(?:\r?\n|$)' -or
        $cache -notmatch 'IEC61850_ENABLE_IED_SIM_MMS:BOOL=OFF(?:\r?\n|$)')){
    throw 'Task5 internal delivery expects the verified Debug, online read ON, simulation MMS OFF configuration.'
}
function WriteUtf8($path,$text){[IO.File]::WriteAllText($path,$text.Replace("`r`n","`n"),[Text.UTF8Encoding]::new($false))}
$bin=Join-Path $build 'bin';$package=Join-Path $output 'IEC61850Simulator'
New-Item -ItemType Directory -Path $package | Out-Null
Copy-Item -LiteralPath (Join-Path $bin 'IEC61850Simulator.exe') -Destination $package
Get-ChildItem $bin -File -Filter '*.dll' | Where-Object Name -NE 'Qt6Test.dll' | Copy-Item -Destination $package
foreach($directory in (Get-ChildItem $bin -Directory | Where-Object Name -NE 'config')){
    foreach($file in (Get-ChildItem $directory.FullName -File -Recurse -Filter '*.dll')){
        $target=Join-Path $package ([IO.Path]::GetRelativePath($bin,$file.FullName))
        New-Item -ItemType Directory -Path (Split-Path $target) -Force | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $target
    }
}
if(Test-Path (Join-Path $bin 'qt.conf')){Copy-Item -LiteralPath (Join-Path $bin 'qt.conf') -Destination $package}
New-Item -ItemType Directory -Path (Join-Path $package 'config') | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'config/Redis.portable.json') -Destination (Join-Path $package 'config/Redis.json')
$licenses=Join-Path $package 'licenses';New-Item -ItemType Directory -Path $licenses | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'third_party/hiredis-1.3.0/COPYING') -Destination (Join-Path $licenses 'hiredis-COPYING')
Copy-Item -LiteralPath (Join-Path $root 'third_party/Qt-Advanced-Docking-System-5.0.0/LICENSE') -Destination (Join-Path $licenses 'QtADS-LICENSE')
$packages=@('qt6-base','brotli','bzip2','double-conversion','freetype','gcc','libgcc','glib2','graphite2','harfbuzz','libb2','libffi','libiconv','libjpeg-turbo','libpng','md4c','pcre2','zlib','zstd','gettext-runtime','icu','winpthreads')
if($Task5 -or $Task4){$packages+=@('sqlite','libstdc++','libwinpthread','crt')}
$copied=@();$missing=@()
foreach($name in $packages){
    $source=Join-Path $ToolchainDirectory ('share/licenses/'+$name)
    if(Test-Path -LiteralPath $source){Copy-Item -LiteralPath $source -Destination (Join-Path $licenses $name) -Recurse;$copied+=$name}else{$missing+=$name}
}
$icu=@(Get-ChildItem (Join-Path $ToolchainDirectory 'share/icu') -Filter LICENSE -File -Recurse -ErrorAction SilentlyContinue)
if($icu.Count){Copy-Item -LiteralPath $icu[0].FullName -Destination (Join-Path $licenses 'ICU-LICENSE');$missing=@($missing|Where-Object{$_ -ne 'icu'})}
$handbook=Join-Path $root 'docs/Task12Handoff.md'
if($Task5 -or $Task4){
    Copy-Item -LiteralPath (Join-Path $root 'third_party/Qt-Advanced-Docking-System-5.0.0/gnu-lgpl-v2.1.md') -Destination (Join-Path $licenses 'QtADS-LGPL-2.1.md')
    Copy-Item -LiteralPath (Join-Path $root 'third_party/libiec61850-6e265c5/COPYING') -Destination (Join-Path $licenses 'libIEC61850-COPYING')
    Copy-Item -LiteralPath (Join-Path $root 'third_party/DEPENDENCIES.md') -Destination (Join-Path $licenses 'DEPENDENCIES.md')
    $terminology=Join-Path $bin 'modelread/Terminology.sqlite'
    if(!(Test-Path -LiteralPath $terminology -PathType Leaf)){throw 'The deployed model-read terminology database is missing.'}
    New-Item -ItemType Directory -Path (Join-Path $package 'modelread') | Out-Null
    Copy-Item -LiteralPath $terminology -Destination (Join-Path $package 'modelread/Terminology.sqlite')
    if($Task4){
        Copy-Item -LiteralPath (Join-Path $root 'docs/Task4Handoff.md') -Destination (Join-Path $package 'README.txt')
    }else{
    WriteUtf8 (Join-Path $package 'README.txt') @'
IEC61850Simulator · Task5 虚端子与虚回路分析内部交付

Windows x64 Debug。请解压整个目录到可写位置，直接运行 IEC61850Simulator.exe。
保留 DLL、插件、modelread 和 config，无需设置 MSYS2 PATH。

在 SCL 分析中打开 ICD、SCD、CID 或 CCD，通过 GOOSE·SV 进入输入/输出虚端子、
信号级虚回路、设备级虚回路和关系图，通过校核与问题进入虚回路异常。
可按 IED/AP/Server/LD/LN、服务、关联状态、方向及原值筛选，双向追踪、查看 XML
原文及依据、返回历史、查看规则覆盖，并将当前页或覆盖完整的匹配结果导出至新 CSV。
所有关系是静态文件证据。候选、未定位及资源受限均保持独立状态。
VC008 接收端类型判断、VC011 网络值域风险及完整 XSD/现场验证仍未实施。

本内部构建启用只读 MMS 模型读取，使用独立显式地址和短会话。
MMS 服务器仿真关闭，仿真与监控仍使用本地 DEMO，单位副本导出关闭。
Redis 配置默认 127.0.0.1:6379、autoStart=false，只作健康检查；本包不携带 Redis。
Redis 不可用时关闭提示即可使用离线及 DEMO 页面。不会自动停止现有 Redis。

F1 打开帮助，Ctrl+K 打开命令面板，Ctrl+Alt+1…6 切换模块。
日志写入程序目录 logs/。界面主题、语言及布局保存在本机用户设置中。
工程文件、真实工程核验数据、测试程序和开发日志未装入本包。

文件散列见 manifest.json；依赖来源、版本与许可证见 licenses/。
本版本针对本机内部使用与验收，完整独立人工工程走查及正式外部分发门槛另行管理。
'@
    }
}else{
if(Test-Path -LiteralPath $handbook){Copy-Item -LiteralPath $handbook -Destination (Join-Path $package '功能与交接.md')}
WriteUtf8 (Join-Path $package 'README.txt') @'
IEC61850Simulator · Task12 本地 UI / DEMO 交付

Windows x64 Debug，直接运行 IEC61850Simulator.exe；无需把 MSYS2 加入 PATH。
请将整个目录解压到可写目录，保留 DLL、插件及 config，勿只复制 EXE。

SCL 文件分析、查阅、原文及本地设置为已接入能力。
模型读取、IED 仿真、数据监控使用显式本地 DEMO；没有真实设备通信。
观测场景独立保存，重开不启动源或恢复运行值。
单位修订默认仅提案；本标准包关闭受控 SCL 副本导出开关。

本包只向 config/Redis.json 指定的本机 Redis 发起健康检查。
默认 autoStart=false，不携带或自动启动 Redis，也不修改仓库 tools/Redis。
Redis 不可用时关闭提示即可使用离线与 DEMO 页面。
若需使用已有 Redis，可修改本包配置；程序不会自动停止 Redis。

F1 打开帮助；Ctrl+K 打开命令面板；Ctrl+Alt+1…6 切换模块。
设置持久化在当前 Windows 用户的应用设置中；日志在程序目录 logs/ 中。
时间内部为 UTC，显示默认 +08:00。原文、引用和机器字段不翻译。

文件清单和 SHA-256 见 manifest.json，依赖许可证见 licenses/。
运行证据、剩余工作和人工待测项见功能与交接.md及仓库阶段记录。
'@
}
$manifest=@(Get-ChildItem $package -Recurse -File | Sort-Object FullName | ForEach-Object{
    [ordered]@{Path=[IO.Path]::GetRelativePath($package,$_.FullName).Replace('\','/');Bytes=$_.Length;Sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}
})
WriteUtf8 (Join-Path $package 'manifest.json') (($manifest|ConvertTo-Json -Depth 6)+"`n")
$details=[ordered]@{SourceCommit=(& git -C $root rev-parse HEAD);UnitExport='OFF';BuildType='Debug';RuntimeFiles=@($manifest|Where-Object{$_.Path -match '\.(exe|dll)$'}).Count;Files=$manifest.Count;LicensesCopied=$copied;LicenseDirectoriesAbsent=$missing;RedisAutoStart=$false;TestExecutablesIncluded=$false}
if($Task4){
    $details['Profile']='Task4-internal'
    $details['ModelReadOnline']='ON'
    $details['IedSimMms']='ON'
    $details['TerminologyIncluded']=$true
    $details['SourceWorkingTree']=@(& git -C $root status --short)
}
if($Task5){$details['Profile']='Task5-internal';$details['ModelReadOnline']='ON';$details['IedSimMms']='OFF';$details['TerminologyIncluded']=$true;$details['SourceWorkingTree']=@(& git -C $root status --short)}
WriteUtf8 (Join-Path $output 'package.json') (($details|ConvertTo-Json -Depth 6)+"`n")
$archive=if($Task4){'IEC61850Simulator-Task4-Windows-x64.zip'}elseif($Task5){'IEC61850Simulator-Task5-Windows-x64.zip'}else{'IEC61850Simulator-Task12-Windows-x64.zip'}
Compress-Archive -LiteralPath $package -DestinationPath (Join-Path $output $archive) -CompressionLevel Fastest
Write-Output ('Packaged '+$manifest.Count+' files; '+$details.RuntimeFiles+' executable/DLL files: '+$package)
