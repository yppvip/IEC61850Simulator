# T12.0 · 基线、规格与关键技术探针

2026-12-01，`D:/Code/IEC61850Simulator/`。**初轮退出门槛未通过；本轮补充修复及回归已解除原阻塞，随后进入 T12.1。** 下文保留初轮原始结果，最新结论见末尾“补充修复复核”。

## 方案与材料判断

[Task12](Task12.md) 的技术路线、D01–D20、能力边界、阶段顺序及预算已足够明确。只补充执行口径：更新补充包到货状态、明确默认 OFF 基线配置、独立探针构建和资源目录、分列原生与 offscreen 门槛，以及 QtSvg/LinguistTools 当前不可用的处理方式。

本机重新检查 `design/` 的 246 个文件并记录 SHA-256。补充包 21 张 PNG 的 IHDR 尺寸与 `screens.json` 一致，21 张可编辑 HTML 均存在，108 项图标 SHA-256 与原 manifest 全部一致。没有重生成或覆盖设计资源，没有重新访问 Stitch。离线网络/链接检查沿用补充包的 `VALIDATION.md` 历史记录，本次不重复声称执行了浏览器审查。

D01–D20 和参数原文冻结在 `build/task12-t120/evidence/frozen-decisions.md`。可版本管理的输入在 [Task12Scenarios.json](../../tests/fixtures/ui/Task12Scenarios.json)：六模块真实/演示/未接入能力矩阵、三档逻辑客户区、四档缩放、8+8 源/6 画布/32 卡片/1,000 不同变量等初始预算。容量档位和十分钟测试仍为后续待测场景，没有用静态参数代替实测。

## 构建、初始状态与冻结

初始 `git status --short` 为空，HEAD 为 `33df08f876a06d580da7d5942da806ba137478f2`。工作区状态、HEAD、设计资源清单、正式资源/入口/构建输入散列、工具链、测试枚举及日志位于 `build/task12-t120/evidence/`。初始空输出没有生成文本文件，后补 `worktree-before.json` 明确记录原始 clean 状态。

| 项目 | 本轮实际配置 / 结果 |
| --- | --- |
| 工具链 | Qt 6.12.0 / GCC 16.2.0 / CMake 4.4.5 / Ninja 1.13.2 / Windows 11 |
| 构建目录 | `build/task12-t120/`，Debug、BUILD_TESTING ON |
| 功能选项 | 单位导出 OFF、MMS 原型 OFF、修订原型 OFF |
| 依赖 | 仓库 QtADS 5.0.0、hiredis 1.3.0；复用本机 Qt，无新增库或独立工具 |
| 构建及部署 | 成功，DeployRuntime 部署 Qt 插件及递归 DLL |
| 清洁 PATH CTest | 24/24，56.48 秒；包含既有 Redis 可用/不可用启动测试 |
| 冻结目录 | `build/task12-t120/frozen-baseline/`，49 项运行文件，含程序驱动测试 EXE |
| 程序 SHA-256 | `6B9B7DA97C0CB1D7F77F17D007E22A539E4F20ACEDB232D499E27479282BDE42` |
| 程序驱动测试 SHA-256 | `91517476C4077000BF0A70797AACB4B82CE3A2E95BB2ED5135AE955311DE0966` |

冻结内容包含 `bin/`、运行文件 SHA-256 清单、CMake 配置、测试定义和编译命令。它是保持原有失败的可运行对照物，不能当作全部门槛已验证的优良基线。冻结脚本拒绝覆盖，后续不得对其配置或回编。历史 Task7/10/11 冻结目录未改。

CTest 的 PATH 只有当前部署 `bin` 和 Windows 系统目录；`IEC61850_LOCAL_SCL` 清空，GUI 使用 offscreen。原生回归使用冻结 `bin`，平台为 windows，显示可用区 1920×1032、DPR 1，QSettings 由既有测试在临时目录隔离。没有读取外部真实工程、没有真实样本性能对照。

## 原生基线结果与停止门槛

首轮选取七条既有测试入口，展开数据行后共 11 个业务场景：10 通过、1 失败。QtTest 的 `12 passed, 1 failed` 包含 init/cleanup 两项，不写成 12 个业务场景。

| 流程 | 业务场景结果 |
| --- | --- |
| MMS 报告→成员→地址、复制、原文和图 | 1/1 |
| MMS 共享数据集来源、返回与分页历史 | 2/2 |
| 高级数据集树→成员专页→返回 | **0/1，顶部锚点错误** |
| 单位完整值复制、原文、组成与返回，普通/短窗 | 2/2 |
| 单位替换与已有 DAI 补 Val 提案，普通/短窗，默认 OFF 禁止 SCL 输出 | 4/4 |
| 响应与关闭 | 1/1 |

失败位置为 `tests/integration/MainWindowBaselineTest.cpp:2126`，返回后首行原始 NodeId 预期 214、实际 216。测试此前已核验非零行内偏移、选择身份及成员入口；失败发生在返回后的顶部身份断言。冻结 EXE 单独运行 `SclAdvancedDataSets` 同样失败，排除了仅由前序测试入口造成的情况。原生批次保留在 `evidence/native-baseline.log`，独立复现为 `evidence/native-dataset-isolated-1.log`；最终复跑脚本再次复现，见 `native-dataset-runner-verified/`。同一源码的 offscreen CTest 通过，两类证据分别保留。新增脚本的早期单用例参数拼接错误也保留在 `native-dataset-script-confirmation/process.json`，该批没有进入业务，不计作锚点复现；修正为数组参数并补充 stdout/stderr 留存后才得到上述脚本复现。

已将调查范围缩小至 `SclDataSetView::CurrentLocation/RestoreAnchor/ContinueRestore` 与 `SclTableInteraction::RestorePosition/MeasureTree` 的返回测高和顶部保持协作；尚未获得足以确认单一根因的探针，不能把此范围描述成已修复。下一步应在另一个独立构建中记录顶部节点/行内偏移、模型布局与测高代次，修复后保持原断言复测，仍须保留本次冻结程序和失败记录。

本轮没有放宽超时、删断言或修改 Redis，也没有用通过的 CTest 冲销原生失败。根据 Task12 的停止条件，T12.1 暂不启动。

## 关键技术探针

源在 [隔离探针目录](../../tests/prototypes/task12/README.md)，独立 CMake 工程导入本轮已构建的 Debug ADS，不进入根构建或正式 qrc。每档四个业务测试，四档共 **16/16** 通过；每进程另有 init/cleanup。最终批次为 `build/task12-t120/probes/native-wrap-verified/scale-{1,1.25,1.5,2}/`，每档有日志、指标 JSON、进程指纹及十张截图。四档为程序驱动的 Windows 缩放验证，不等于实体跨屏或用户鼠标验收。

| 探针 | 实测及后续方案 |
| --- | --- |
| ADS 右侧抽屉 | 宽 360、几何在管理器内；开关、浮动和恢复保持同一检查器对象及草稿。ADS 原生 Esc 不收起，也不恢复原焦点；加入模块级 Esc/焦点控制后通过。采用 ADS auto-hide + 模块控制器，持久化前归位；不复制查询器。Rail 屏蔽与窄窗实际布局仍在 T12.2 验证 |
| 画布内 MDI | 标题拖动、最大化、最小化/恢复、平铺及视口裁剪通过，子窗不是顶层窗口。Fusion 的标题绘制经局部 QProxyStyle 调色可保持系统按钮行为。继续 QMdiArea/QMdiSubWindow，吸附、多卡与键盘属于 T12.8 |
| 双主题小图标 | 两主题各 9 图，16/20/24/32 逻辑尺寸在四档 DPR 输出。自动多尺寸 QIcon 在 125% 返回过小 raster，改为按 ceil(逻辑尺寸×DPR) 选足够大的已有 PNG 并缩放、设置 DPR。采用物理像素解析与按屏幕代次缓存路线；QtSvg 未安装，本阶段不新增依赖 |
| 冻结列与动态行高 | 复用真实 SclTableInteraction，主表独占测高，冻结视图共享模型/选择/delegate，跟随 sectionResized 和像素滚动。列宽、字体变化及滚到另一批记录后，已测可见行的高度和 y 坐标一致；保留完整换行。双视图输入/复制菜单/历史的正式接入仍需后续验收 |

失败与复测均保留：初次 ADS 导入库路径漏了 Debug 的 `d` 后缀；MDI 早期鼠标事件缺少先行 hover，未进入标题拖动命中状态；125% QIcon 物理尺寸断言失败；首轮冻结列截图发现两个视图都尚未测高也可能暂时对齐。最终探针补了 hover→按下→拖动→释放事件，明确选 raster，共享 delegate，并要求每个可见行完成真实换行测高才截图。没有削弱这些断言。此前 `native-first`、`native-drag-fix`、`native-title-fix`、`native-matrix-final` 和中间验证目录都保留，不以最终成功覆盖失败。

已逐图查看 100% 深浅图标、抽屉、MDI 和冻结列关键截图，并核对基线单位提案及原文截图。16px 的模型读取、诊断、设置细线仍较小，T12.1 必须继续做 Rail 中的光学判断；不把本次 raster 尺寸正确当成图标设计验收。

本地截图例：

- [原生报告页](../../build/task12-t120/evidence/native-mms-Reports.png)、[原生原文](../../build/task12-t120/evidence/native-mms-Source.png)、[单位提案与原文](../../build/task12-t120/evidence/native-proposal-normal.png)。
- [ADS 抽屉](../../build/task12-t120/probes/native-wrap-verified/scale-1/ads-drawer-open.png)、[MDI 标题与边界](../../build/task12-t120/probes/native-wrap-verified/scale-1/mdi-moved-dark.png)、[冻结列与完整换行](../../build/task12-t120/probes/native-wrap-verified/scale-1/frozen-narrow-scrolled.png)。
- [深色小图标](../../build/task12-t120/probes/native-wrap-verified/scale-1/icons-dark.png)、[浅色小图标](../../build/task12-t120/probes/native-wrap-verified/scale-1/icons-light.png)。

以上是被忽略的本机证据路径，不随源码分发。原生基线共 12 张截图，最终探针共 40 张截图。DPI、光学、实体跨屏、高对比、初学者和历史 Task3/5/6/10/P7 边界继续保留。

## 文件管理与复跑

新增源码/脚本只在 `tests/prototypes/task12/`、`tests/fixtures/ui/`、`scripts/FreezeTask12Baseline.ps1` 和本阶段记录；二进制、截图、清单、测试日志均在已忽略的 `build/task12-t120/`。没有新依赖需要备份，没有新增独立程序需要放入 tools。相关 README、AGENTS、DEVELOPMENT 和依赖记录同步更新；产品页面/交互未改，FunctionSummary 不增加正式能力。

完整命令见 [探针复跑说明](../../tests/prototypes/task12/README.md)。修复返回问题前，下面命令应保留失败结果，不得将其解释为脚本错误：

```powershell
./tests/prototypes/task12/RunBaseline.ps1 -OutputName repeat-dataset -DataSetOnly
./tests/prototypes/task12/RunProbes.ps1 -OutputName repeat-probes
```

最终结论：材料充分，方案已补充执行细节；基线构建、冻结、CTest 和技术探针已交付。**原生返回锚点门槛失败，T12.0 不能标为通过。**

## 补充修复复核（2026-12-01，执行 T12.1 前）

用户要求条件允许时直接执行 T12.1，因此先在 `build/task12-t120-fix/` 复核并修复原阻塞。诊断确认：历史已恢复到顶部 NodeId 214 / 行内 5px；成员页后台交付随后无条件把所选行标为“应保持可见”，覆盖了历史中用户主动滚离选择的状态。下一轮测高按该标记确保选择可见，顶部遂移到 216。最终修复只在 `SclDataSetView::ReceiveBranch` 中、`ContinueRestore` 消费恢复状态前保存选择可见性约定；需要保留离屏选择时，不再覆盖顶部恢复。试验性测高改动和诊断日志代码均撤回，不新增历史栈，不改原测试断言或超时。

- 修复构建清洁 PATH CTest **24/24**，64.21 秒，见 `evidence/ctest-gate.log`。
- 同组原生基线 **11/11 业务场景**，13.963 秒，见 `evidence/native-gate.log`；QtTest 的 13 passed 包含 init/cleanup。
- 原生返回锚点在 100/125/150% 通过，200% 的 1280×800 离屏检查通过。
- 额外 200% 原生测试在更早的树可见性断言（原测试第 2059 行）失败，冻结旧程序同样失败，未进入返回锚点检查。本机 1920×1032 物理工作区不能容纳该逻辑尺寸，实际原生窗口会被约束；这项既有短窗/DPI 可见性限制保留，未标为通过。证据为 `frozen-native-scale-2.log`、`native-anchor-2.log`、`offscreen-scale-2.log`。

初轮失败、各次试验及冻结产物均保留；原冻结 49 项运行文件散列再次核对不变。原 T12.0 阻塞已解除，工程门槛通过；后续实体屏幕及已知短窗限制继续独立记录，不以新构建冲销。T12.1 实施与验证见 [阶段记录](Task12T12.1.md)。
