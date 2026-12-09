# 模型读取 P0 回环探针

探针和合成 IED 运行在同一个进程，均使用 `127.0.0.1`。操作覆盖异步关联、LD/LN/DO/DA、FC 与类型、数据集成员、URCB、GoCB、MSVCB、数据拒绝和缺失、超时及取消。探针链接隔离 CMake 构建生成的候选静态库，独立于主程序和 Redis。

## 复跑

从仓库根目录在 PowerShell 7 执行。验证环境是 Windows UCRT64，GCC 16.2.0。替换 UCRT64 工具链位置时给探针脚本传入同一个 `-UcrtBin`。

```powershell
$commit = '6e265c54af66ea686453b6d31c4dcce1cf7ad2bd'
$archive = (Resolve-Path "third_party/libiec61850-6e265c5/libiec61850-$commit.tar.gz").Path
$expected = '726FA46A8899705F18263658EB6BA534A653844838CB8F50C1F42DA2FC19AB2C'
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expected) {
    throw 'Unexpected source archive SHA-256.'
}
$run = (New-Item -ItemType Directory -Path "build/task1-model-read-p0/$(Get-Date -Format yyyyMMdd-HHmmss)").FullName
tar.exe -xf $archive -C $run
if ($LASTEXITCODE) { throw 'Source extraction failed.' }
$source = Join-Path $run "libiec61850-$commit"
$libraryBuild = Join-Path $run 'library'
$ucrt = 'D:/msys64/ucrt64/bin'
$env:PATH = "$ucrt;$env:PATH"
$configure = @(
    '-S', $source, '-B', $libraryBuild, '-G', 'Ninja',
    "-DCMAKE_C_COMPILER=$ucrt/gcc.exe", "-DCMAKE_CXX_COMPILER=$ucrt/g++.exe",
    '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
    '-DBUILD_EXAMPLES=OFF', '-DCONFIG_IEC61850_L2_GOOSE=OFF', '-DCONFIG_IEC61850_L2_SMV=OFF',
    '-DCONFIG_IEC61850_R_GOOSE=OFF', '-DCONFIG_IEC61850_R_SMV=OFF', '-DCONFIG_IEC61850_SNTP_CLIENT=OFF'
)
& "$ucrt/cmake.exe" @configure
if ($LASTEXITCODE) { throw 'Library configure failed.' }
& "$ucrt/cmake.exe" --build $libraryBuild --target iec61850 --parallel 2
if ($LASTEXITCODE) { throw 'Library build failed.' }
& ./tests/prototypes/modelread_p0/RunModelReadProbe.ps1 -LibrarySource $source `
    -LibraryBuild $libraryBuild -OutputDirectory (Join-Path $run 'probe') -UcrtBin $ucrt
```

探针脚本为每轮创建新目录并保存编译输出、PE 导入、进程退出状态和标准输出。在清洁 PATH 下启动，运行上限为 15 秒。内部回环库保留默认 MMS 服务编译选项，客户端只调用关联、读取和释放，实验模型不发送二层或可路由 GOOSE/SV 报文。尝试关闭 `CONFIG_IEC61850_CONTROL_SERVICE` 后静态库能生成，但合成服务端链接出现未解析符号。保留该失败证据，后续客户端的保留接口以应用适配器的只读契约为准。

## 验收证据

- `build/task1-model-read-p0/20261209-152121/demo-ctest.log` 记录 `ModelReadServiceTest` 通过。工作流使用既有脚本执行深色、100%、offscreen，产物在 `build/windows-ucrt64-debug/bin` 同级的 `model-read-p0-20261209-152121/`。
- 同轮的 `upstream-ancestry.json` 记录上游修复提交在固定源码的祖先链。配置、编译日志以及失败试跑保留在该轮目录。
- `probe-09/` 记录成功的回环进程、状态和 PE 导入，`repeat-09/` 保存同一二进制的三次复跑，全部通过。当前验证覆盖同一库的两个通信角色，设备、TLS、认证、完整分页以及不同厂商栈的互操作另有验收阶段。

P1 约束见 [Task1 P0 结论](../../../docs/Tasks/Task1.md#8-p0-选型结论与-p1-接口约束)。
