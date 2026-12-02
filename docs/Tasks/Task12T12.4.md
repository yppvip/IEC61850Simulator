# T12.4 · 四页检查器、Sheet 与 SCL 完整迁移

日期：2026-12-02。按用户指令实施 Task12 第 7.3 节及 T12.4；起始提交 `56aa04c`，工作区干净。**本阶段工程退出门槛通过**，不进入 T12.5。实体与独立人工边界继续单列。

## 范围与实现

- 固定属性 / 依据 / 原文 / 单位四页，由 `SclInspector` 统一映射语义 `InspectorPage` 与物理 Tab。原统一历史保存语义页，工作台不再按页签数字决定原文或详情。
- 检查器顶部保留文件来源、所选记录身份与实际范围。MMS 标题采用已交付对象路径、属性、FC/数组/成员身份，不能用 LN 名代替对象；完整身份入口保留快照 SHA、完整记录键、父报告及查阅来源，超长身份在只读滚动窗查看。属性按结构 / 信号 / MMS 切换已有控件；依据保留引用、使用方、解析轨迹、候选及 MMS 来源/覆盖；原文复用原有限窗口预览；单位页复用原后台单位投影及原菜单。
- 没有复制应用服务、查询器、业务历史或 Dock。外层 ADS v2、SCL v3 保持，窄窗仍是同一检查器的 auto-hide。
- 引用组成、离线校核、单位修订使用 `SclSheetHeader`，统一标题、FILE 来源、状态及“返回来源”，继续位于中央内容栈。单位提案、受控副本、构建 OFF/ON、未知工程与源变化门槛保持；原丢弃草稿提示保留。
- 实现与公共控件归 `src/gui/`，专项回归及矩阵脚本归 `tests/integration/`，默认 OFF 与显式 ON 构建分别归 `build/task12-t124/`、`build/task12-t124-on/`。无新增库或独立依赖程序；只扩展内置英文目录 9 项，不改设计/图标原资源、Redis 配置或 tools 迁移。

## 环境与验证记录

本机 MSYS2 `D:/msys64/ucrt64/`，Qt 6.12.0 / GCC 16.2.0 / CMake 4.4.5。采用独立 Debug 构建，不覆盖前序 frozen-baseline。测试仅用自建样本、临时 QSettings；运行 PATH 只含部署 bin 和 Windows，原生 / 剪贴板验证串行。

- 初步编译发现遗漏的历史页签数字比较及新文件缺少 QStackedWidget 完整声明，已修正；`build.log`、`build-v2.log` 保留。
- 首轮导航、MMS 主链/长值、对象来源、单位旧回归 13/13 个业务场景通过（QtTest 含 init/cleanup 为 15/15），`initial-workflows.log`。
- 新增 `Task12InspectorWorkflow` 的 5 个业务场景，覆盖固定四页、完整长值与字段/原文返回、窄窗抽屉焦点、独立单位证据、未知相角、旧菜单失效/重载及三类 Sheet 返回；原核心断言保留，旧详情根容器断言改为语义页及实际可见内容。
- 默认 OFF 初次清洁 PATH CTest **29/29**，79.06 秒；`ctest-v2.log`。新增导航之外的检查器批次当次 3.64 秒，原每批 30 秒门槛不变；不作为性能改善结论。
- 最终代码完成对象标题与完整身份后重新构建：默认导出 OFF 与显式 ON 的 CTest 分别 **29/29（92.59 秒）**、**29/29（93.27 秒）**，均关闭两个隔离原型选项。`final-ctest.log` 分列在两个构建目录，不以中间构建代替最终交付。
- 最终深浅 × 100/125/150/200% 离屏检查器 **40/40**（8 个进程，每次 5 个业务场景，184 张合成截图），旧导航 **56/56**（每次 7 个，112 张图）。QtTest 的 init/cleanup 不计入业务数；矩阵目录为 `final-inspector-matrix/`、`final-navigation-matrix/`。
- 用户 Default 桌面的最终原生深浅检查器 **10/10**（46 张合成图）、导航 **14/14**（28 张图），分别在 `final-inspector-native-default-desktop/`、`final-navigation-native-default-desktop/`。原生复制与旧菜单失效断言保留且通过；物理 DPI 与独立人工边界见下文。
- 同一 Default 桌面串行旧 SCL 回归深浅各 **13/13**（QtTest 各 15/15），显式导出 ON 的替换 / 补值 × 普通 / 短窄各 **4/4**（QtTest 各 6/6）。记录为两个构建目录下 `final-default-native-scl-{dark,light}.log` 与 OFF 目录的 `final-default-native-scl-processes.json`；每进程 30 秒限制保持，OFF 约 24 秒，ON 约 6.2 秒，无跳过。
- 最终 OFF/ON 部署清单各 50 项，测试后复核运行库与 EXE 未变；T12.0 冻结清单 49/49 未变。汇总、源码清单与截图索引分别归 OFF 构建目录的 `acceptance-summary.json`、`source-manifest.json`、`screenshot-index.json`，运行清单在各自构建目录的 `runtime-manifest.json`。初轮、修正及最终批次分列，截图只含合成工程。

## 复跑与交付

当前默认程序：`build/task12-t124/bin/IEC61850Simulator.exe`。显式 ON 仅供原受控支持子集回归，不扩大真实工程写入权限。两个构建的原型选项均 OFF。

在仓库根目录的 PowerShell 执行（输出名必须使用未占用的新名字）：

```powershell
& D:/msys64/ucrt64/bin/cmake.exe --build build/task12-t124 -j 6
$env:PATH=(Resolve-Path build/task12-t124/bin).Path+';C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t124 --output-on-failure -j 1
& ./tests/integration/RunTask12Inspector.ps1 -OutputName recheck-inspector
& ./tests/integration/RunTask12Navigation.ps1 -BuildDirectory build/task12-t124 -OutputName recheck-navigation
& ./tests/integration/RunTask12Inspector.ps1 -OutputName recheck-native -Platform windows -Scales 1
```

ON 构建目录为 `build/task12-t124-on`，缓存中的 `IEC61850_ENABLE_SCL_UNIT_EXPORT=ON`；重复其 build/CTest 命令即可复核。原生剪贴板必须在用户交互桌面执行，隔离桌面失败不能换成离屏成功来冲销，也不能降低复制断言。最终辅助执行脚本保存在构建目录，不纳入产品。

合成截图示例（全部分辨率与主题见截图索引）：

- [单位证据与完整对象身份](../../build/task12-t124/final-inspector-matrix/dark-1/1280-unit-evidence.png)
- [长字段及固定四页](../../build/task12-t124/final-inspector-matrix/dark-1/1000-properties.png)
- [浅色短窄修订 Sheet](../../build/task12-t124/final-inspector-matrix/light-1.5/620-edit-sheet.png)
- [原生离线校核 Sheet](../../build/task12-t124/final-inspector-native-default-desktop/light-1/620-check-sheet.png)

## 开发失败与修正

- 初轮专项未主动打开详情，且单位样本请求未启用展示投影，分别导致字段不可见及缺少单位 DTO；补齐真实操作和请求前置条件，完整值/可见性断言保留。`initial-inspector.log`、`inspector-v2.log`、`inspector-probe.log` 保留，不把这些测试设置失败算成产品缺陷。
- 截图发现尚未使用的信号依据浏览器直接挂在检查器上，遮住页签；现创建即注册内容栈，并新增真实命中页签检查。`inspector-v4/` 原图保留，修正图在 `inspector-v5/`。
- 短窗在字段内按 Esc 后，ADS 内部焦点变化覆盖返回对象；现在展开、收起前保存 QPointer，再恢复原调用控件。`inspector-v4.log` 原失败、`inspector-v5.log` 原列表焦点复测通过均保留。
- 首轮完整 CTest 27/29，`ctest-v1.log` 与 `ctest-failure-recheck.log`：页签命中取点早于真实布局完成，旧属性回归仍把依据根容器当 QScrollArea。现等待实际布局并从语义页取得原滚动窗，原命中、可见性及原文断言不变；随后 29/29。
- 中间构建原生检查器及最终构建的隔离桌面复跑均遇到 `OpenClipboard / 0x800401d0`，旧 T12.3 未改程序的单位复制也失败（`clipboard-prior-program.log`），不能归因于本轮 UI。用户确认 UU 同步已关闭后，隔离桌面仍失败。只读探针留存在 `clipboard-*-context.json`：普通命令位于 `CodexSandboxDesktop-*`，提权命令位于 Default；无 HWND 的 OpenClipboard 探针两者均返回 5，因此该探针不能单独证明应用复制不可用或证明 UU 占用。随后在 Default 桌面运行同一最终 Qt EXE，深浅检查器复制全部通过；未修改复制实现、测试断言或远程软件。隔离桌面的 `final-inspector-native*` 和 `final-native-scl-*` 失败均保留，不覆盖为成功日志。
- 临时原生批处理对 ON 单个函数生成了错误参数 `SclTask11EditWorkflow-o D`，没有开始 QtTest；stderr 与进程记录保留。复跑脚本将函数列表显式包装为数组，不改产品或回归函数。

## 验收边界

本轮交付真实离线 SCL UI，不增加协议连接或运行能力。完整旧 UI 双语仍按 T12.9；实体跨屏 / 高 DPI、独立人工与历史 Task3/5/6/10/P7 边界继续保留。程序驱动缩放不记作实体高 DPI 验收。
