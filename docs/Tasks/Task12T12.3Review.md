# T12.3 · 跨设备复核与修正

日期：2026-12-02。按用户要求检查另一设备交付的 T12.3，发现并修正两处导航状态缺陷。原交付记录及环境差异保留在 [阶段记录](Task12T12.3.md)，本轮不进入 T12.4。

## 范围与环境

- 起始提交 `628cafe`（T12.3），Git 工作区干净。核对 Task12 D01–D20、第 7 节、T12.3 门槛、设计说明、前序记录及实现与测试差异。
- 当前仓库 `D:/Code/IEC61850Simulator/`，MSYS2 `D:/msys64/ucrt64/`；Qt **6.12.0**、GCC **16.2.0**、CMake **4.4.5**。另一设备的 Qt 6.11.1 结果仍单列，不能直接比较性能。
- 另一设备的 `build/task12-t123/` 产物未同步到本机。本轮从源码独立配置 Debug 到 `build/task12-t123-review/`，单位导出和两个原型均保持默认 OFF；不覆盖旧构建或冻结运行库。
- 仅使用自建样本及临时 QSettings，测试串行，运行 PATH 为部署 bin + Windows。没有读取真实工程或引入依赖，未改 design、res、third_party、config、tools。

## 要求核对

| 要求 | 复核结论 |
| --- | --- |
| 六组导航、旧九分类的等价入口、两种镜头共用导航 | 路由表及分类选择器已实现，保留同一页面实例、内容显隐及原查询 |
| 深层入口使用显式选择，缺父对象时引导 | `OpenRelated` 校验已交付记录、列表可用和当前选择；无选择不补首项 |
| 范围及全文搜索 | IED/AP/Server 按实际请求显示；不适用明确标注；工程及 MMS 全文搜索保持整个工程 |
| 完整身份、同名跨 FC/AP、数组、重复成员、共享数据集及无父报告直入 | 复用原请求、完整业务键及统一历史；原导航专项及旧回归继续验证 |
| 非零滚动、字段、筛选遮挡、过期结果及重载 | 原 Location、后台定位及取消契约保留；没有增加独立历史栈或 GUI 工程扫描 |
| 离开成员页清理、用户另选记录后废弃镜头锚点 | 原实现存在下述两处缺陷，已修正并新增可复现的回归场景 |
| ADS 所有权与布局版本、只读及协议能力边界 | 不变；外层 v2 / SCL v3，没有新增协议能力 |

## 两处缺陷与修正

1. **通过结构分类离开成员页仍保留旧成员范围。** 从报告进入成员、切结构镜头，再通过分类选择器进入“报告”，成员模型仍有 4 行。`OpenAdvancedPage` 用恢复保护抑制切页副作用，却没有补做成员清理。现在显式分类/概览快捷入口离开成员相关页面时调用原 `SetMemberScope`，清空旧模型、成员记忆及关联过滤请求；原数据集与概览上下文合同保留。再次进入缺少数据集的成员入口显示引导。
2. **结构记录变化后仍可能恢复旧父报告。** 在同一 IED 内，由报告成员切结构，另选 FCDA 再选回原 FCDA，切回业务镜头会恢复旧成员页及报告来源。原锚点只检查最终 NodeId/IED，没有处理结构选择的中间变化；即使锚点废弃，旧 MMS 选择的同 NodeId 也可能阻止重新路由。现在用户选择和结构分类导航废弃成对锚点；需要从结构重新映射时按当前节点创建原业务请求，不继承旧报告。未改变选择的镜头往返仍恢复完整 Location，后退/前进仍能回到原报告位置。

新增 `NavigationStructure` 两个数据场景，接入既有 `Task12NavigationWorkflow` 和 `RunTask12Navigation.ps1`，不增加 CTest 批次或放宽超时。修改前 `structure-before-v2.log` 两项均失败，修改后通过；首次未限制 IED 的探索运行只复现第一项，也保留于 `structure-before.log`。

截图复核还修正两处呈现：选择引导页不再沿用隐藏 MMS 页的 AP/Server 查询标签，明确显示“不适用”，并在三档 `NavigationRoutes` 中断言；搜索按钮使用 QToolButton 自带菜单箭头，删除在本机显示为缺字的额外 Unicode 箭头。

## 验证

证据统一位于 `build/task12-t123-review/`，汇总为 `review-summary.json`，变更文件散列为 `source-manifest.json`，不提交本机构建产物。

| 项目 | 本轮结果 |
| --- | --- |
| Debug 构建、清洁 PATH CTest | **28/28**，71.80 秒；主窗口 18.30 秒、布局 5.41 秒、导航 6.88 秒，原每批 30 秒不变；`final-ctest.log` |
| 修复后导航专项 | 最终 `Task12NavigationWorkflow` **7/7** 业务场景；每轮含 init/cleanup 为 9/9 |
| 深浅 × 100/125/150/200% 导航 | **8 轮 / 56 个业务场景**，112 PNG；`final-matrix/` |
| Windows 原生导航 | **2 轮 / 14 个业务场景**，28 PNG；`final-native/` |
| Windows 原生旧 SCL | 用户关闭剪贴板同步后，同一 EXE 深浅各 **13/13**，25.069 / 24.954 秒；`clipboard-off-scl-{dark,light}.log`，均无剪贴板错误 |
| 冻结基线 | `build/task12-t120/frozen-baseline/manifest.json` 的 **49/49** 项散列一致 |
| 文件管理 | 源码及测试在原目录维护，复核说明归 docs/Tasks；无新增依赖或独立工具 |

最终部署清单为 `runtime-manifest.json`，包含正式程序、依赖及测试程序，共 50 项。本机主程序 SHA-256 为 `B1E45857BB75508FF3058E762180F71E770FF11DE754E42340857132CEA6473E`，测试程序为 `C5E86C5705DD82AF98C85527E08056451954BCA9842DB8E51DBB38146917A8A3`。初次修正批次的 `ctest.log`（28/28）、`navigation-after.log`、`matrix/` 和 `native/` 均保留；CTest/导航以 `final-*` 为准，原生旧 SCL 以 `clipboard-off-scl-*` 为准。

浅色原生批次保留 `final-scl-light.log`（MMS 复制、普通窗口单位复制失败）及 `final-scl-light-recheck.log`（两档单位复制失败），均伴随 `OleSetClipboard / 0x800401d0`。使用未改的 T12.2 测试程序在同一环境、同一浅色设置复跑 MMS/两档单位三个场景，也有两项相同复制断言失败，见 `previous-t122-native-copy.log`；旧 EXE 散列仍为 `9FA153850672D597181C8BACAFDEF6FEF4693D58119A1F4CA5780F7475BD1BA4`。只读采样见 `clipboard-open-samples.json`：有占用窗口但多数 PID 未解析，不能仅据此认定具体进程。

用户随后明确回复“已关闭剪贴板同步，请复测”。未改程序、复制逻辑、断言或超时，同一 EXE 串行重跑深浅全组，各 13/13 通过，且未出现 OpenClipboard 错误。工具没有关闭或改写远程软件；关闭前失败、前序程序对照和关闭后通过分别保留，不将失败从报告中删除。

**本轮 T12.3 工程复核通过。** 导航缺陷已修复，CTest、缩放、原生导航及深浅旧 SCL 回归均通过；未进入 T12.4。

原阶段的完整旧 UI 双语、实体跨屏、高 DPI、旧短窗及历史 Task3/5/6/10/P7 边界继续保留。程序驱动原生验证不记作独立人工走查或实体缩放验收。

复跑入口（PowerShell 7，仓库根目录）：

```powershell
$env:PATH='D:/msys64/ucrt64/bin;'+$env:PATH
cmake -S . -B build/task12-t123-review -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=D:/msys64/ucrt64 -DBUILD_TESTING=ON
cmake --build build/task12-t123-review -j 6
$env:PATH=(Resolve-Path build/task12-t123-review/bin).Path+';C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t123-review --output-on-failure -j 1
tests/integration/RunTask12Navigation.ps1 -BuildDirectory build/task12-t123-review -OutputName rerun-matrix
tests/integration/RunTask12Navigation.ps1 -BuildDirectory build/task12-t123-review -OutputName rerun-native -Platform windows -Scales 1
```

脚本拒绝覆盖同名证据目录。原 C 盘复跑示例属于另一设备，本机使用上述 D 盘路径。
