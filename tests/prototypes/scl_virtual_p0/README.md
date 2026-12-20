# Task 5 · T5.0 SCL 虚回路技术探针

探针直接链接当前已有的 `SclAnalysis`、`SclApplication`、`UiPreferencesCore` 静态库，并使用项目原有 Reader、ReferenceResolver、SclTaskIndex、查询和图投影。它独立构建，无正式业务模块、协议通信或第三方依赖改动。

## 复跑

在仓库根目录以 PowerShell 7 执行，先准备现有 UCRT64 Debug 构建。探针要求相关目标已是最新状态，配置、编译、运行及测试结果保存在新建的本地证据目录。原构建的已有目标不重新编译。

```powershell
./tests/prototypes/scl_virtual_p0/RunSclVirtualP0.ps1 `
    -SclPath 'C:/SCD文件/实验室20190101.scd' `
    -OutputDirectory "build/task5-t50/replay-$(Get-Date -Format yyyyMMdd-HHmmss)"
```

添加 `-NativeUi` 可串行执行已有的 Windows 原生 `MainWindowBaselineTest SclTaskLocal`，使用隔离 QSettings。原生测试需要可用交互桌面；默认运行核心及 offscreen 回归。

## 证据与范围

- `manifest.json` 记录源 SHA、构建选项、静态库散列、工具链及本机配置；`source-integrity.json` 核验原始文件内容不变。所有真实工程证据留在本机。
- `synthetic.json` 记录 15 个独立自建内存样本，包含明确扇出、缺服务字段、重复成员、多服务候选、FCD 与 FC/DA 覆盖、显式冲突、GSSE、外部/部分/预留输入、多 Server、数组、512 行查询及 250,000 关联比较预算。
- `ctest.xml`、`local-connections.txt` 记录既有测试结果，`file-1...5.json` 记录正常 `SclAnalysisService::Open` 到 Ready 的独立进程测量，`staged-1...5.json` 记录相同生产组件分阶段构建测量。两组均未主动清理 OS 文件缓存，其第一轮与后续热读分列。
- `timings.json` 记录加载、峰值工作集及固定关联行的反复查询/详情/图 DTO 性能；图时间不含 GUI 绘制与实际显示。`native.txt` 在显式启用时记录旧 UI 流程。

`--synthetic` 中的 `expectedOldLinks`/`expectedOldBound` 是旧算法的技术基线，部分观察结果正是 Task 5 要修复的缺陷。它的通过仅表明旧行为可复现；T5.3 的正式回归应按 [Task 5](../../../docs/Tasks/Task5.md) 的证据分级另行断言。探针本身不提供新的产品关联算法。

## T5.5 独立文件对账

将本探针重新链接当前静态库后，使用 `--file` 和 `--staged` 各独立运行五次，可与 T5.0 同口径比较。不要用 `--synthetic` 的旧行为断言验收新算法。正式 `SclVirtualCircuitTest` 通过显式环境变量 `IEC61850_RELATION_SCL` 和 `IEC61850_VIRTUAL_TRACE_EVIDENCE=1` 输出指定文件的本地候选及缺网络端点行号。

```powershell
python tests/prototypes/scl_virtual_p0/VerifyLocalScd.py <指定SCD> <正式测试txt> <新建本地结果json>
```

该脚本使用 Python 标准库 Expat 独立比对 XML 来源、控制、FCDA 序号、FC 和网络声明，同时生成包含至少 12 个输入、两个扇出组及五个缺端点控制的复核清单。真实工程明细及文件仅保存在本地 `build/`，清单中的人工项保持待验，须由独立工程师核对后另行记录。
