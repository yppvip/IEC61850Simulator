# T12.10 · 综合验收、部署与交接

2026-12-07，起始提交 `71cea7c`。用户要求“执行 T12.10，不要过度检验”。本轮以必要综合回归与交付整理收尾，不扩展四档双主题重复矩阵、十轮外部工程对照或长时间容量测试；未执行的人工/实体/性能项保留待测。

## 范围与交付

- [能力与使用交接](../Task12Handoff.md)：真实本地功能、DEMO 与未接入后台分列，含预算、快捷键、Redis/场景语义、复跑及后续任务。
- `tests/integration/RunTask12Acceptance.ps1`：默认一轮原有 CTest，必要 ON 对照只运行单位修订两项；串行、原超时、清洁 PATH、自建样本，并从同一轮流程收集截图。
- `scripts/PackageTask12.ps1`：标准 OFF 目录包与 ZIP，不装入测试 EXE、QtTest 或用户运行配置；递归保留部署插件和运行库，生成 SHA-256 清单及依赖许可证副本。
- `config/Redis.portable.json`：独立包默认只检查已有本机 Redis，autoStart=false。开发配置和 tools/Redis 不变，不迁移 Redis。
- 程序、截图、导出、日志和临时探针集中 `build/task12-t1210/`；源码与说明按现有目录管理，无新增依赖。

## A01–A20 核心路径与验证落点

下表引用现有自动化场景；结果以本轮 CTest 日志为准，不把场景名称当成独立人工验收。T12.0–T12.9 的历史结果保持原记录，缺少的旧 build 目录不重新构造。

| 路径 | 本轮现有测试覆盖 | 仍须单列的边界 |
| --- | --- | --- |
| A01 六模块/诊断/帮助 | Task12ShellWorkflow、SclLayoutWorkflow、Task12UtilityWorkflow | 独立新手走查 |
| A02 SCL 打开/失败/取消/重载/关闭 | MainWindowBaselineTest、SclReaderTest、SclHierarchyQueryTest | 外部工程十轮对照未重跑 |
| A03 信号/报告/成员/原文/返回 | Task12NavigationWorkflow、SclMmsAttributeWorkflow | 实体 DPI 的可见返回 |
| A04 共享数据集/直接成员 | SclHierarchyQueryTest、Task12NavigationWorkflow | 无唯一来源保持引导 |
| A05 结构/业务/模板/范围 | Task12NavigationWorkflow | 映射不等于真实设备对象 |
| A06 完整值/右键/过期动作 | SclReferenceMenus、Task12InspectorWorkflow、MainWindowBaselineTest | 原生系统剪贴板争用不作新结论 |
| A07 单位/来源/覆盖/组成 | SclUnitEvidenceTest、SclUnitWorkflow、SclReferenceTraceWorkflow、SclOfflineCheckWorkflow | 完整 XSD/未知子集仍未实现 |
| A08 单位提案/撤销/受控导出 | SclUnitEditWorkflow，OFF 与必要 ON 对照 | ON 不放宽真实工程和许可门槛 |
| A09 GOOSE/SV 静态双向关系 | SclTaskIndexTest、MainWindowBaselineTest | 候选不升级为在线收发 |
| A10 读取 DEMO | ModelReadServiceTest、Task12ModelReadWorkflow | 真实读取/ICD 完整生成待接入 |
| A11 仿真编辑/锁/回放/生命周期 | SimulationServiceTest、Task12SimulationWorkflow | 无真实 socket/发布 |
| A12 监控冻结/断链/重连/预算 | MonitoringServiceTest、Task12MonitoringWorkflow | 合成帧，未接设备订阅/抓包 |
| A13 监控加入画布/返回 | Task12ObservationWorkflow | 失败保留草案，不猜绑定 |
| A14 MDI/Dock/画布 | Task12ObservationWorkflow、Task12ShellWorkflow | 物理跨屏/触控未实测 |
| A15 混合源/移除/场景重开 | ObservationServiceTest、Task12ObservationWorkflow | 仅当前合格自有 SIM 可写 |
| A16 语言/主题/字号/时区 | UiSettingsTest、Task12SettingsWorkflow、Task12UtilityWorkflow | 目录逐句英文人工审校待做 |
| A17 布局损坏/导出失败/预算 | Task12ShellWorkflow、SclLayoutWorkflow、UiSettingsTest、服务单测 | 不计作真实文件系统所有故障覆盖 |
| A18 过期请求/取消/关闭 | 查询单测、MainWindowBaselineTest、Task12ShellWorkflow、各 DEMO 流程 | 不能以自动化代替长期稳定性 |
| A19 Redis 可用/不可用 | RedisClientTest、RedisConfigurationTest、RedisStartupTest | 默认不停止 Redis；分发包不带服务 |
| A20 命令/搜索/焦点/键盘 | Task12UtilityWorkflow、Task12SettingsWorkflow、Task12InspectorWorkflow | 系统读屏/高对比与独立人工待测 |

## 本轮发现与结果

初轮 `off/` 在隔离环境出现根目录测试及 moc 的 0xc0000135 运行库加载错误；同一已安装 moc 在用户环境运行正常。此项为执行环境差异，后续使用用户 Windows 环境，不用编译器 PATH 补充应用运行依赖。

初轮同时暴露数个页面关闭时 QTableWidget 模型销毁触发测高回调的崩溃。`SclTableInteraction` 现于所属视图 QObject::destroyed、删除子模型之前停止计时器并断开模型信号，避免访问已结束析构的视图/表头。复用既有关闭场景验证，未改变复制、测高、历史或业务语义。初轮失败与构建失败保留，不覆盖。

最终默认清洁 PATH 串行 CTest 为 **39/40，261.17 秒**（`off-final/ctest.log`）；模型读取、仿真、监控、观测、设置/命令/诊断、布局及其余查询/业务测试均通过。唯一失败为原 `MainWindowBaselineTest` 聚合 30.02 秒超时，未延长时限、未拆分或反复追跑，也不以历史 40/40 冲销。本阶段工程部署与交接完成，但不能标全部综合验收门槛通过。

独立 `on-build/` 只构建测试目标并复用同机 OFF 的 Qt DLL/插件，未构建或交付 ON 主程序。必要对照 `SclUnitWorkflow / SclUnitEditWorkflow` **2/2，11.16 秒**（`on/ctest.log`）；原有许可、真实工程只提案、原文件不变、受控另存等门槛保持。标准构建及交付始终 OFF，无需改写或恢复原构建开关。

原生部署探针 v1 用 .NET MainWindowHandle 查找隐藏窗口，未识别到窗口并按探针超时终止；程序实际已记录 Redis 不可用日志。v2 改为枚举同进程的 Win32 窗口，确认 `IEC61850Simulator` 原生 HWND、Qt6Core/Gui/Widgets、ADS 及 qwindows.dll 均从运行副本加载，PATH 仅副本和 Windows 系统目录，响应正常、退出码 0、正常关闭。见 `deployment-smoke-v2/result.json`。隐藏启动不是人工双击或视觉走查；探针在副本中运行，应用日志不污染最终包。v1 与环境/初轮失败独立保留。

## 部署与证据目录

最终目录为 `build/task12-t1210/delivery-final/IEC61850Simulator/`，ZIP 为同层 `IEC61850Simulator-Task12-Windows-x64.zip`。使用 Qt 6.12.0、GCC 16.2.0、ADS 5.0.0、hiredis 1.3.0；共享运行库沿已有部署链，不新增依赖。包内 manifest 覆盖 124 项运行/配置/交接/许可证文件，另附 manifest 自身；其中 46 项 EXE/DLL，不包含测试程序或 QtTest。manifest 不自引用自身散列。包外 package.json 与最终汇总记录实际版本、文件数及散列。

主程序 SHA-256：`67C7B468A689ABEC3F696A3971B10A1B0D817CEE42C240C635AE615B1776EFCB`。原生探针及默认 CTest 使用相同程序；ON 仅测试构建，另记测试 EXE 指纹。最终包相对初稿只更新交接与日志位置说明，程序及 DLL 不变。

本轮原生导入清单检查未发现缺少的非系统 DLL。运行库/插件直接来自当前正常构建的 DeployRuntime；许可证取已有 vendored 文件和当前工具链安装目录，本轮没有下载、升级或迁移 third_party/tools。独立包配置默认不自动启动 Redis，与开发配置分开。原 T12.0–T12.9 记录不修改，本机缺少的历史 build/截图不补造或重建。

归档入口：`acceptance-summary.json`、`source-manifest.json`、`delivery-final/package.json`、包内 `manifest.json`、`off-final/ctest.xml`、`on/ctest.xml`、`off-final/screenshots.json/html`。所有 build 证据不提交；复跑/打包脚本及本说明随源码维护。

## 截图、视觉与剩余项

截图索引由综合回归生成，按 T12.2–T12.9 流程归类，含六模块、双镜头、检查器、Sheet、设置十分类、命令、任务与日志的已执行状态。默认深色中文、100% 下覆盖原场景的 1600×1000 / 1280×800 / 1000×640；各场景是否生成某尺寸以索引为准。本轮不重跑全主题全缩放；前阶段四档结果仅作历史引用。

本轮共 **228 PNG**：外壳 29、导航 14、检查器/Sheet 23、读取 20、仿真 20、监控 22、观测 51、设置/辅助 49。设置/观测场景内部也包含浅色/英文切换截图，不能当作完整第二套主题矩阵。索引覆盖这些已执行输出，不声称所有状态组合均有新截图。实际抽查短窗 SCL 属性长值、1280 四卡画布、浅色英文设置及英文帮助；相应滚动/画布/控件可达性由场景断言配合，不用像素相等代替可用性。入口为 [截图索引](../../build/task12-t1210/off-final/screenshots.html)。

视觉结论只依据本轮代表截图抽查；交互结论依据 CTest 和必要对照；真实能力按能力矩阵独立列示。实体高 DPI/跨屏、独立人工试用、辅助技术、实际满载性能、跨平台、完整 XSD 与历史未关闭项继续列于交接清单，不标全部综合验收通过。
