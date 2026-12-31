# 开发架构与当前实现

更新：2026-12-11。Qt Widgets + ADS 应用支持 SCL 离线解析与查阅。实验构建支持单机 TCP/MMS 连接及只读模型和定值读取。仿真与监控提供本地 DEMO，观测台可组合 FILE/SIM/MON。

## 模块职责

| 层 | 路径 / 入口 | 当前职责 |
| --- | --- | --- |
| 应用入口 | `app/ui/Main.cpp` | 应用初始化、日志、配置及主窗 |
| UI | `src/gui/` | MainWindow、模块外壳、SCL 工作台、Model/View、检查器和交互 |
| 应用服务 | `src/core/` | SCL 分析/查询/证据、编辑会话、DEMO 服务、观测、设置、Redis 生命周期 |
| SCL 领域 | `src/iec61850/scl/` | XML、SourceIndex、类型与引用解析；与 UI 分离 |
| 资源 | `res/`、`design/` | 正式 qrc、主题图标、翻译、冻结 DEMO；设计源与候选稿独立 |
| 基础设施 | `cmake/`、`scripts/`、`config/` | 构建、递归运行库部署、打包及配置 |
| 验证 | `tests/unit/`、`tests/integration/`、`tests/fixtures/`、`tests/prototypes/` | 单元/工作流、自建样本及默认隔离的原型 |

UI 通过 ViewModel/服务发起请求，工作线程构建不可变结果，GUI 线程检查请求身份后展示。SCL 打开不依赖 Redis；领域分析保持 Qt Core 边界。SimulationCore 仅 Qt Core，MonitoringCore 仅 Core + Concurrent；ObservationCore 复用 Core/Concurrent 和自有源，UI 基础库不依赖具体读取业务。

## SCL 数据与调用链

```text
文件 → SclAnalysisService → XML / 原文索引 / 类型与引用解析
                         → 不可变 SclSnapshot + 浏览/信号/通信/MMS 索引
                         → 后台查询、过滤、关系、单位与来源证据
                         → SclWorkspace / SclTaskBrowser / SclMmsView
                         → 表格、检查器、原文、离线校核、统一历史
```

同一时刻保留一个当前文档会话。失败或取消不发布部分 SCL 模型，保留有效文档；替换请求仅保留最新路径。文档快照包含源指纹、原文索引、模型及引用，NodeId 只对所属文档有效。查询交付检查文档、范围、完整对象键与独立请求代次，切文档/范围、隐藏、取消和关闭撤销旧结果。

浏览和搜索采用后台索引、按需模型、分页和资源预算，GUI 不扫描全文件。IED 归属依据实际类型引用闭包与唯一 ConnectedAP 声明；未知/歧义留在工程范围。全局搜索使用整个工程，表筛选受 IED、成员和模板开关约束。成员身份包含原始序号、FC 和数组，不把类型展开叶变成虚构 FCDA。

SclObjectEvidence、MMS/单位查询共用原解析证据；声明、实例配置、类型定义和规则派生分列。原文位置依赖可信 SourceIndex，字节偏移不能从 XML 字符偏移推算。拓扑 HTML 仅消费应用服务从对应快照生成的有界数据，工程字段编码后作为文本渲染；旧生成结果不回填新文档，工程数据不上传。

虚端子与虚回路 [Task5 T5.3](Tasks/Task5.md#t53-核心开发与内部验收) 复用 `ReferenceResolver`、`SclTaskIndex` 和 `SclConnections`。解析器独立保留 DO/DA、FC 和数组维度证据；索引按源 LN 与根 DO 取候选，再核对 Server、服务、源控制、成员出现位置和访问形态。`SclVirtualCircuitQuery` 在同一 `SclSnapshot` 上提供输入、输出、信号级关系、设备聚合及诊断页，原收发关系查询共享判定，并提供 `QuerySclConnectionsPage`。结果带 SHA、文档、来源和请求代次；关系/比较预算各 250,000，共享声明索引受限可见；分页默认 100、最多 200 行，工作预算默认 100,000、最多 1,000,000。候选控制和端点随行预览最多 128 项，保留总数，完整证据可由快照和关系键追踪。规则和覆盖见 [SclRules](SclRules.md#虚回路规则集-virtual-circuit-01)。正式断言由 `SclVirtualCircuitTest` 和既有单测承担，T5.0 旧行为探针保留历史基线。

[T5.4 工作台](Tasks/Task5.md#t54-qt-工作台与可视化) 由 `SclVirtualCircuitView` 接入 `SclTaskPages` 和 `SclTaskBrowser::Location`；`SclWorkspace` 统一管理六组路由、四页检查器、历史和原文。虚回路中央控件首次进入时创建。后台采用 QtConcurrent 单活动及最新待处理请求，独立取消、逐代匹配文档及 SHA；表格用 QAbstractTableModel 和 `SclTableInteraction` 保留原值、测高和稳定行键。AP/Server/LD/LN 及收发装置、方向、服务、状态、规则级别均为快照键过滤；同源信号只以已解析完整访问形态查多个 FCDA 出现项。`SclVirtualCircuitPresentation` 被列表和 CSV 共用，设备/信号图后台生成有界坐标，Qt 创建可选择的实线/虚线及标签。CSV 当前页/所有匹配由同一冻结结果或查询重放，最多 20,000,000 查询工作量，超限不发布全匹配文件；文件采用同目录临时文件及排他发布，`CsvRecord` 处理每个文本单元格，记录结构路径和行号、原始序号、SHA、筛选及规则覆盖。SCL ADS v3、协议库与依赖保持原版本。

[T5.5 验证与交付](Tasks/Task5.md#t55-综合质量验证与交付) 中，较大图初始缩放过小时，以 0.75 倍局部视角围绕焦点显示，显式适应全图后仍可继续放大；原有图坐标、分页预算和关系键不变。`SclVirtualCircuitTest` 增加执行规则及覆盖、文件兼容、安全并发导出和真实正反向对账；`SclVirtualQualityWorkflow` 增加真实绘制、容量、长值、菜单、取消和重载断言。真实 XML 对账由 `tests/prototypes/scl_virtual_p0/VerifyLocalScd.py` 独立执行，仅生成本地明细。内部 Windows Debug 运行包使用 `scripts/PackageTask12.ps1 -Task5` 及 `scripts/VerifyTask5Package.ps1` 验证，应用启动测试通过 `IEC61850_TEST_SETTINGS_DIR` 隔离 INI 设置。

规则目录为 [SCL / MMS](SclRules.md) 和 [单位](SclUnitRules.md)。完整 XSD、CDC/NSD 和在线符合性是独立后续门槛。

## UI 所有权与状态

主窗口拥有六模块入口；模块首次创建后保留，切页不重建服务、文档、草稿或历史。

后续 UI 变更遵循 [D01–D20 决策](UiDecisions.md)，资源缺项可复用 [设计 Prompt](DesignResourcePrompts.md)。

| 布局 | 当前版本 / 所有权 |
| --- | --- |
| 外层 ADS | v2，仅 ApplicationWorkspaceDock |
| SCL 内层 ADS | v3，导航 / 中央工作区 / 检查器 |
| 读取 / 仿真 / 监控 / 观测 ADS | 各 v1，独立管理模块 Dock |
| 设置 | 普通 QWidget |
| 观测子窗 | 六个 QMdiArea 各管画布内 QMdiSubWindow |

UiLayoutStore 独立命名空间存版本与摘要，损坏/不兼容先备份再回退；响应式抽屉复用同一面板，临时折叠保存前归位。检查器固定属性/依据/原文/单位四页，中央业务页保留各自显隐规则。窄窗以滚动/收起适配，不扩大最小尺寸来隐藏问题。

SCL 六组导航和业务/结构镜头共用一份历史。Location 保存快照、范围、完整业务身份、父报告、字段、筛选、滚动及返回依据；用户另选或导航后废弃旧镜头锚点。普通列表不自动选首行，明确唯一目标可以定位。模块后退/前进代理当前模块，跨模块用显式返回来源；画布撤销、单位修订撤销各自独立。

长值完整换行、可见行按需测高，缓存按列宽/字体/DPI 代次失效；复制从原字段取完整值。模型重置、用户滚动和隐藏撤销旧可见性校正，析构前终止回调。主题集中于 ThemeTokens/ThemeManager，语言切换重译现有对象，保留原文、机器字段、会话和编辑状态。偏好只写 Ui/ 范围，ADS 与 Redis 独立管理。

## 本地服务与观测

ConnectionProfileStore 保留监控和观测使用的本次运行连接配置。模型读取采用独立的已知地址草稿与短会话，取消和结果由读取服务管理。原演示读取服务及 `res/demo/` 的冻结 ICD 由 `ModelReadDemoFixtures` 链接到回归目标。

[模型读取 Task3](Tasks/Task3.md#9-p2-采集与证据) 的已知地址入口启动有界分批任务。单关联 API 供旧调用及回归使用。目录恢复以域为边界，字段以完整身份去重，后台关闭关联后发布不可变批次快照。JSON v3 增加批次和覆盖证据，兼容导出保留 v1/v2。

术语源数据由 Python 3.8+ 及其 `sqlite3` 模块生成 `bin/modelread/Terminology.sqlite`。QtSql 仅对本地术语执行后台只读查询，Windows DeployRuntime 保留 QSQLITE 并递归部署 `libsqlite3-0.dll` 等依赖。标准释义、在线响应与 SCL 声明在检查器显示各自依据。

[模型读取 Task1](Tasks/Task1.md) 记录实验网只读适配器、分级连接证据、在线与 SCL 对照和首次验收。

`scripts/BuildUcrt64.sh` 默认启用 `IEC61850_ENABLE_MODEL_READ_ONLINE`，可用同名环境变量设为 `OFF`。直接使用 CMake 的新构建目录默认关闭该选项。

实验构建启用 `IEC61850_ENABLE_MODEL_READ_ONLINE` 后，ModelReadConnectionService 启动独立的后台短会话，MmsAssociation 分别发起源地址绑定的 TCP 检查和异步 MMS 关联。每次操作复核 Windows 所选接口的专用路由；两阶段都使用有界截止时间。Qt 收到结果前后台即回收句柄，取消后旧进度通过会话标记丢弃。页面切换保留任务中心的取消入口。在线结果与 DEMO、监控和 SclSnapshot 各自独立。 [Task1 P1](Tasks/Task1.md#9-p1-单机连接)

Windows 上的 MMS 关联以应用单调时钟为截止依据。握手期间的协议库计时器晚于此截止时间，避免时钟精度差异将静默超时报成关联失败；关联完成后，单次 MMS 请求使用表单配置的原超时值。

P2 在同一短关联内由 MmsModelReader 逐页读取域、变量和数据集目录，查询模型类型与控制块字段。作用域包含会话、MMS 域、原始 item、FC、成员原始序号、数组索引和组件。分类目录、服务访问结果和协议值分别建模。ModelReadResultView 在后台筛选不可变结果，按页显示，隐藏页取消筛选；JSON 报告在后台序列化并排他发布。 [Task1 P2](Tasks/Task1.md#10-p2-在线模型与报告)

P3 的 ModelReadDiscovery 先按所选接口前缀预览，后台复用单端点路由核验和短关联，目录确认最多取 1 页域名及 2 页变量名。ModelReadSclComparison 消费不可变 SclSnapshot 的 MMS、引用和流索引，使用独立在线 DTO 按完整身份对照。候选提取、对照与分类索引均由后台完成，文件、目标或范围变化时清除旧对照。对照表每页 100 行，检查器保留文件指纹、来源行与在线状态。分类 CSV 复用 SCL CSV 转义和在线报告排他发布。 [Task1 P3](Tasks/Task1.md#11-p3-scl-对照与限定发现)

模型读取按设备与连接、在线结果和工程对照组织导航。MMS 后台按阶段发布目录页、模型记录和请求计数，定值计划固定后展示阶段内处理量及结果计数。阶段切换立即发布，同阶段更新节流，GUI 通过会话和取消令牌丢弃迟到快照。阶段进度与结果覆盖分别呈现，任务中心和页面共用取消入口。 [Task2 设计与验证](Tasks/Task2.md)

`src/core/modelread/ModelReadSettings` 从已取得的目录和类型生成有界计划，`src/iec61850/mms/MmsModelReader` 分批获取定值及同对象元数据，同 LD 的 SG 组上下文按采样批次核对。`OnlineSettingsResult` 保存独立行与共享字段样本，普通模型分类先完成覆盖判定。`ModelReadSettingsScl` 在后台投影当前唯一匹配的 SCL 范围，保留实例、模板及来源行。`src/gui/modelread/ModelReadSettingsView` 分页筛选冻结结果并接入四页检查器。重新筛选、切换文件及切换语言仅更新视图。 [定值计划、证据与上限](Tasks/Task2.md#8-task22-定值页与证据)

`ModelReadSclEvidence` 为普通 MMS 模型和定值共用范围核验、完整引用与 SCL 描述解析。普通模型视图在现有筛选后台任务中核对当前 100 行，将在线原始描述样本和文件来源投影到表格及检查器。OfflineCheck 路径和类型判断保持一致，描述请求省略无关的数据集反查。文件、目标、会话和显式范围随代次校验。 [普通模型描述](Tasks/Task2.md#9-task23-普通-mms-模型描述)

`ModelReadSettingFields` 提供表格和导出的字段判定。`ModelReadExport` 读取冻结的在线结果和匹配的文件投影，复用 v1 报告构建器创建 v2 的目录部分。定值 CSV 从同一字段对象展开，并经 `CsvRecord` 防公式执行。Windows 发布从目标同目录的临时文件执行排他移动，并发时最多一个写入成功。旧 API 和兼容 v1 保存仍供原对照回放使用。 [导出字段与验证](Tasks/Task2.md#10-task24-快照导出与交付)

Task3 P3 的业务名称按同层工程证据、在线描述和精确标准上下文投影。有效限值由 `SettingRow::Bounds` 判定，表格与检查器同时采用该结果，原候选留在证据层。JSON v2/v3 与定值 CSV 共用有效字段，v3 追加批次及 MMS 名称证据。MMS 业务名称检索走有界后台文件投影，菜单按持久索引和视图代次检查命中，查看或导出无需联系设备。 [P3 Qt 与导出](Tasks/Task3.md#10-p3-qt-与导出)

定值 LD/LN 筛选项的显示标签取自匹配实例的中文 `desc` 或已核实的 LN 类名，`currentData()` 保留 MMS 域和 LN 标识。跨域同名节点的说明冲突时隐藏标签。数据集名称投影与 SCL 对照共用编码及服务器范围规则，项目描述要求域和完整 item 唯一匹配。成员行关联其所属数据集，成员原始引用保留序号及组件。检查器使用转义后的字段表展示 MMS、FILE 与标准证据。

Task3 的原生本机验收可在已获准的 IEDScout 回环窗口运行 `MainWindowBaselineTest Task3IedScoutReadOnly`，设置 `QT_QPA_PLATFORM=windows`、`IEC61850_TASK3_P4_NATIVE=1`、本机 `IEC61850_TASK3_P3_SCL` 和新建的 `IEC61850_TASK3_P3_OUTPUT`。三档窗口复用一次读取后的快照。在线关闭验证可单独构建 `ModelReadCore`，核对连接和采集入口的能力门控。 [P4 验收](Tasks/Task3.md#11-p4-回归与联调)

P4 内部验收对应 Windows x64 Debug 的在线构建。运行包保留 DeployRuntime 的 Qt 插件和递归依赖，Redis 使用便携配置。验收按运行包散列关联清洁 PATH 启动、回归和用户手动结论。 [Task1 P4](Tasks/Task1.md#12-p4-内部验收与交付)

SimulationService 使用 UUID 实例、不可变快照及字段 revision。TypedValueEditor 复用类型校验，150ms 仅验证，明确提交才改内存；强制锁阻止扫描/回放，软阈值/精度/强制替换确认后记录日志。停止保留值/品质并单列过期。SCL 壳复用对象目录，缺少叶类型或运行值时保持未知/未初始化。

MonitoringService 后台筛选合成目录、50 行分页，源采集与显示冻结分开；四帧显示缓存有明确合并/淘汰计数。断链保留值/品质/接收时刻，STALE 和年龄独立。监控写入服务始终拒绝，前往自有仿真需重新明确选目标。

ObservationService 校验 UUID/kind/指纹/IED/完整键，共享变量采样和缓存；FILE 投影只读，不存跨运行 NodeId 或生成运行值。仅合格自有 SIM 绑定可编辑，继续核验类型/revision/锁及确认。监控交接先存草案，再核验源/目标/容量建卡，失败保留 Pending，不隐式按同名重绑。

场景 v1 保存独立 `.observation.json`，原子写入布局/绑定/格式；重开全 inactive、缓存空。时间切片按游标前最近点加容差，gap 不插值；原始与观测时间分列，切时轴清缓存。预算见 [使用交接](Task12Handoff.md)，单项上限与整体满载吞吐分开验证。

## 单 IED 实验仿真

[Task4 T4.0](Tasks/Task4.md#t40-探针结果) 通过独立 Beanit 客户端核验精确回环监听、白名单写入、URCB 和 GI。库在端口占用时可能报告运行，适配器须检查实际监听。单一工作线程需要定期驱动 ISO 数据处理与后台任务。主动停止由应用清除关联记录，终态以资源释放为依据。

`IedSimCore` 提供 [T4.1](Tasks/Task4.md#t41-离线核心与场景) 离线能力。模型编译从共享 `SclSnapshot` 及其 Server 路径、类型与成员解析开始，在后台执行并可取消。运行核心由单所有者线程调用，查询核验页面请求携带的版本，提交核验实例代次和字段 revision，数据事件带同批提交序号。场景读取、校验和保存走后台调用，完整身份校验成功后由所有者装载新实例。 `.iedsim.json` 的替换使用文件版本及写入锁，新路径排他发布。

`IedSimMmsCore` 提供 [T4.2](Tasks/Task4.md#t42-回环-mms-服务) 的 `MmsService`，由所有者线程通过 `Load`、`CheckStart`、`Start`、`Stop`、`QueryValues`、`Submit`、`ApplyFixed` 和 `Status` 管理单实例。`MmsServerAdapter` 将已编译模型映射为 libIEC61850 动态模型，按 5 ms 周期驱动收包和协议后台任务。协议写回调同步走 Runtime 提交和有类型镜像，局部批量提交持有模型锁，报告由同一镜像更新触发。服务端模型预检、监听归属、写拒绝原因、回调计数、RCB 状态和释放确认由状态 DTO 暴露，审计上限 512 条。

[T4.3](Tasks/Task4.md#t43-qt-工作台) 的 `WorkbenchSession` 在 GUI 线程编排独立 `SclAnalysisService`，将编译、场景 I/O、预检和运行操作排队至独立 QThread 所有者；审计导出捕获 DTO 后由后台任务排他发布。可见工作表每 200 ms 请求至多一页（100 字段、4096 扫描），按代次检查结果，隐藏仅保留必要的状态检查。`IedSimWorkbench` 复用现有内层三 Dock，模型树按需展开，表格使用 `QAbstractItemModel` 和 `SclTableInteraction`。右侧四页保持完整键和编辑 revision，150 ms 预览只验证草稿，明确提交走运行所有者。DEMO、MMS 实验的选择和状态各自保留；全停由工作台或任务中心显式触发，关窗同步结束所有者并确认释放。

[T4.4](Tasks/Task4.md#t44-报告扩展与控制联动) 扩展同一动态模型和所有者线程。场景 v2 记录客户端上限和 `ctlModel`→Boolean ST 完整键映射；普通单客户端场景兼容 v1。URCB 采用协议关联占用；BRCB 因固定库的 IP 所有者语义限单客户端，16 KiB/RCB，断链 10 s 后禁止续传直至成功 PurgeBuf。读回调预算 1000/s/关联，SP 写 100/s/关联。控制在协议库选择/执行状态机中核验 SPC normal 型式、关联、时间、origin/ctlNum、强制锁及明确反馈权限，`Runtime::SubmitControl` 与手动/MMS 写共享提交、revision 和报告镜像。控制字段和 SPC CF 为协议配置所有，反馈动作只提交一次，不重试。正常安全型使用同步服务结果，增强安全型及其 CommandTermination 留待独立档案验证。

[T4.5](Tasks/Task4.md#t45-goose-内存预演) 的 `GooseScheduler` 在运行所有者线程生成和调度有界计划。装载时复用 `SclTaskIndex::FindStream`、MMS 端点及编译后的 FCDA 叶槽位，协议编码在 `src/iec61850/goose/GooseFrame.cpp`。Runtime 完成整批写入后同步通知调度器，按变更槽位生成完整有序快照；同值、强制标志和无关提交不增加 stNum。5 ms 所有者定时器轮询最多 4 个块的单调截止时间，错过时记录晚发并从实际时刻重新调度，避免补发突发。启动票据绑定完整键、代次和运行 revision。预演使用同步内存 transport，独立于 MMS 开关，保留最新帧与状态；实机链路需单独适配和验收。

[T4.7](Tasks/Task4.md#t47-集成性能与内部交付) 的仿真专用 `SclAnalysisService::InputProfile::Simulation` 增加 IID 后缀。生成器在 `Runtime::Generate` 中用当前运行代次、完整键和 revision 提交，计数只在成功后推进。v4 配置可与 v3 波形及 v2 控制意图共存。收藏快照随状态 DTO 传入观测服务，`LAB` 只读来源使用实例 UUID 和指纹，停止保留样本，换实例使旧绑定失效。

[T4.6](Tasks/Task4.md#t46-sv-离线预演) 的 `SvScheduler` 复用 SCL 快照的 SVCB、端点和有序成员索引。唯一明确的 SAV 叶对形成通道，比例和波形意图经场景 v3 绑定完整控制块与成员键。每流独立预检代次，`Tick` 接收纳秒单调虚拟时间，`Advance` 每次最多推进 4000 个样本并检查取消。整组波形通过 `Queue` 在下一帧边界生效，比例或单位变化须重启。内存编码器 `SvFrame` 预先确定 BER 结构和字段偏移，只更新计数及通道字。离线调度由所有者显式推进，独立于 MMS/GOOSE 定时器，保留最新成功帧和有界统计。

## 单位修订

只读规则投影与 SclEditCore 的写许可独立。正式页支持提案、影响预览、撤销/重做；`IEC61850_ENABLE_SCL_UNIT_EXPORT` 默认 OFF。ON 只对冻结自建样本的 SHA/作用域及独立工程约束开放，真实工程保持提案模式。

支持唯一实例单位 Val 的窄范围替换，或已有唯一单位 DAI 在可信普通 UTF-8 词法下补纯文本 Val；不创建 units/DAI、不改模板、枚举或数据集，不换算数值。SHA、预期旧字节、可信锚点、完整影响和 editRevision 贯穿准备、验证、提案与输出。候选重新解析并证明旧→新节点映射；不沿用原 NodeId 定位插入后的节点。

输出仅原子另存新副本，拒绝覆盖、源目录及不支持的路径/词法；支持路径为经验证的 Windows 本地固定 NTFS 普通物理路径。重解析路径、UNC/设备/流等拒绝；副本与记录的成功状态分别报告。原快照保留，隐藏/范围切换/重载/关闭清空修订上下文。

## Redis 与部署

RedisClient 通过静态 hiredis 1.3.0 处理命令/响应；后台 PING 每次独占 context。RedisConfig/RedisService 根据 EXE 同级 `config/Redis.json` 读取目标与工作目录，成功 PING 复用现有实例；不可用仍启动 UI、显示故障并记录日志。RedisService 启动显式传 redis.conf，以 Redis 目录为工作目录；不自动停止实例。订阅后台尚未接入，现有 tools/Redis 迁移不受开发整理影响。

QtADS 5.0.0 由根 CMake add_subdirectory 构建，已有 tab 寿命补丁及来源留在 third_party。Windows DeployRuntime 部署 Qt 插件与递归依赖；正式交付保留整目录，以清洁 PATH 验证。构建脚本及内存并发约定见 [README](../README.md)，依赖来源见 [DEPENDENCIES](../third_party/DEPENDENCIES.md)。

## 开发与验证流程

1. 通过 CodeGraph 查代码入口及调用关系，读取相关功能/规则说明，确定支持范围和验收条件。
2. 先服务/领域、再 UI，保持不可变快照、请求校验、预算和对象寿命；协议后台接入单独分阶段交付。
3. 按变更运行必要单元/集成测试；UI 回归串行、隔离 QSettings，原生剪贴板使用用户交互桌面。
4. 更新长期说明和依赖记录。失败、超时、中止、程序驱动截图、实体及独立人工分别记录，新的证据目录不覆盖冻结产物。

最近交付结果及后续工作集中在 [VALIDATION](VALIDATION.md)。本轮文档整理保留代码、测试、所有 JSON 模板/配置、设计资源及 build 原始证据，移除已由长期说明承接的 Task1–Task12 计划和逐轮文档；历史版本可由 Git 查阅。
