# IEC61850Simulator 开发约定

## 阅读与文档维护

- 当前实现见 [README](README.md)、[开发说明](docs/DEVELOPMENT.md)、[功能手册](docs/FunctionSummary.md)；已知缺口及验证结论见 [VALIDATION](docs/VALIDATION.md)。以当前能力为起点，历史 Task 编号仅作代码、脚本和证据定位。
- 模型读取的内部验收、已支持范围和后续验证边界见 [Task1](docs/Tasks/Task1.md#12-p4-内部验收与交付)。在线连接、目录与文件声明分别保留证据，在线结果使用独立 DTO，真实设备操作限只读。
- [定值读取](docs/Tasks/Task3.md#9-p2-采集与证据)以完整 MMS 域与 item 去重，优先读取具有确认语义的 `SG`／`SP` 定值及同批 SG 组上下文，再读取同对象元数据。计划字段保留一次尝试结果，组旁证和目录核对另计协议请求。筛选与 SCL 投影仅查当前快照；文件证据须唯一匹配 IED/AP/Server 和完整引用。保护定值／保护控制字等业务分类须有明确映射。UI 以 Stitch 状态稿及既有决策为输入。
- 模型读取使用异步 MMS 短关联与独立取消。已知地址操作显式选择一个 IPv4 端点。发现先预览所选源网段，用户启动后顺序探测最多 32 个候选，无自动重试。每个目标均校验所选源与专用路由，TCP 与 MMS 绑定同一源地址。发现只验证最小目录，选用候选只填写地址。在线目录、分类与 JSON 见 [P2](docs/Tasks/Task1.md#10-p2-在线模型与报告)。
- SCL 对照使用当前快照、明确的 IED/AP/Server 与对应在线会话。按完整 MMS 引用匹配，保留成员序号、FC、数组与组件，只有另一侧覆盖充足时才给出单边差异。分类 CSV 复用防公式执行和排他发布。见 [P3](docs/Tasks/Task1.md#11-p3-scl-对照与限定发现)。
- 普通 MMS 模型描述复用同一在线快照内可确证的描述字段及当前 SCL 的完整域、item、FC 匹配。对象描述标明层级，属性实例与模板保留来源行；不将目录层级、数组模板或不确定映射当成精确叶。描述核对按当前页有界执行，文件、范围和会话变化使旧结果失效。 [Task2.3](docs/Tasks/Task2.md#9-task23-普通-mms-模型描述)
- 定值导出共享界面的类型、描述、单位、上下限及组判定。捕获当前终态在线快照与 SCL 证据，后台序列化及排他发布；JSON v1 兼容路径保持原形，v2 保留原值文本和逐字段原因。分类 CSV 的每个数据单元格经 `CsvRecord` 防公式执行，不覆盖已存在的目标。 [Task2.4](docs/Tasks/Task2.md#10-task24-快照导出与交付)
- [Task3 分批读取](docs/Tasks/Task3.md#9-p2-采集与证据) 在同一次显式任务内自动推进短关联。跨批核对域及变量目录身份，按完整 MMS 键去重，继续读取仅推进未尝试的定值字段；组上下文按同域同关联前后观测核对。JSON v3 保留采集批次，v1/v2 继续兼容。实体复验按当时授权的端点和联调窗口执行。
- [Task3 定值和 MMS 界面](docs/Tasks/Task3.md#10-p3-qt-与导出) 分列显示原始引用、业务名称及采集证据。LD/LN 中文标签采用精确工程描述或已核实的 LN 类名，筛选键保留原始身份。数据集名称优先采用唯一匹配的工程描述，其次使用 MMS 目录名称。有效限值判定由表格、检查器、JSON v2/v3 和定值 CSV 共用。菜单动作核验当前行和视图代次，浏览及导出仅读快照。
- 项目有 `.codegraph/` 时，理解、定位或修改代码前优先使用 `codegraph_explore` 或 `codegraph explore`；无索引时不自行建索引。文档和配置可直接读取。
- UI 修改前阅读 [D01–D20 决策](docs/UiDecisions.md)，保持已有布局、编辑与历史契约。
- [Task4](docs/Tasks/Task4.md#t43-qt-工作台) T4.0–T4.4 提供内部回环实验工作台。按 SCL 指纹和唯一路径编译，场景只记录配置意图，重开生成停止的新实例。WorkbenchSession 管理独立 SCL 解析、后台单所有者 MmsService、任务取消及有界 DTO；预检和启动复核源指纹，端口绑定仍核验 OS 地址和 PID。外部写仅允许明确白名单的受支持 SP 叶，统一提交、强制锁及速率限制。隐藏页停查，任务中心、全停和退出清理关联、报告及栈资源；编辑以捕获的完整键、运行代次及 revision 提交。超出 wire profile 的模型启动失败并保留诊断。实验仿真、现有 DEMO 和真实装置只读分别核验。
- [T4.4](docs/Tasks/Task4.md#t44-报告扩展与控制联动) 默认单客户端，可显式启用两个客户端与独立 URCB；BRCB 授权要求单客户端，16 KiB/实例、断链续传窗口 10 s，过期需显式 PurgeBuf。报告权限独立，支持已验证的 dupd、完整性、GI；同值显式提交可触发 dupd。控制限 SCL 明确的 SPC Direct/SBO normal，按完整 CF ctlModel 键授权唯一 Boolean ST 反馈，拒绝增强型、Test、联锁/同期及延时操作；同关联同对象重复 ctlNum 拒绝，断链释放槽；反馈走统一提交，控制参数及 SPC CF 不接受手动/固定/普通 MMS 写。场景 v1 兼容，扩展意图用 v2 持久化。
- [T4.5](docs/Tasks/Task4.md#t45-goose-内存预演) 在 MMS 实验工作台提供独立 GOOSE 内存预演和诊断，关闭 MMS 仍可用。仅用当前 Server 的明确 GSEControl、端点和有序叶成员生成计划。每块显式预检及启动，最多 4 块并行，按同一 Runtime 提交更新状态世代，重传复用冻结内容；单停、全停和退出撤销运行许可，重开场景不恢复预演。此构建仅使用内存 transport，二层发布须先明确获准的隔离网卡、驱动/许可、接收设备、责任人和测试窗口，另行核对实际捕获。
- [T4.6](docs/Tasks/Task4.md#t46-sv-离线预演) 使用 50 Hz、4000 samples/s、1 ASDU/frame、smpSynch=0 的 SV 内存档。严格按 SVCB 对应的有序 FCDA 配对 SAV 的 MX INT32 与 Quality，每通道显式配置单位、比例、固定值或正弦幅相及质量。场景 v3 保存配置，兼容 v1/v2，重开停止。虚拟时钟逐帧或逐周期推进，跳过过期样本并记录缺口，连续三次跳样停止该流。二层联调暂缓，T4.7 及后续阶段须获用户确认。
- [Task4 T4.7](docs/Tasks/Task4.md#t47-集成性能与内部交付) 仿真专用 SCL 入口接受 IID 单装置自建样本。INT32 生成器经统一提交显式推进，场景 v4 仅保存配置。收藏只读投影按 LAB 实例 UUID、模型指纹、IED 与完整键绑定，最多 200 项，重开需显式重绑。内部交付用 `PackageTask12.ps1 -Task4` 和 `VerifyTask5Package.ps1`。实机二层及 T4.8 须另行确认。
- [Task5 T5.3](docs/Tasks/Task5.md#t53-核心开发与内部验收) 虚端子/回路与原收发关系共用 `SclTaskIndex`。明确关联须满足 2007/B/4、显式服务及源控制、同 Server、唯一且精确的 FCDA 出现项、已确定的源 FC 和访问形态及完整候选搜索。缺字段、重复项、包含、GSSE、未知类型和资源限制分别保留证据。`SclVirtualCircuitQuery` 按快照身份查询端子、关系、设备边及问题，页最多 200 行，输出键保留控制与 FCDA 原始序号。查询受限时总数为已观察数，未见关系只表示当前范围的声明观察；接收内部类型仍为未知。UI 接入遵守统一历史和后台代次契约。
- [Task5 T5.4](docs/Tasks/Task5.md#t54-qt-工作台与可视化) 虚端子/回路、设备图和异常复用中央任务页及四页检查器，Location 保存完整查询、行键、原文、分页及图视角；隐藏或换快照取消后台任务，返回仍校验同一文档。图消费后台有界坐标和关系键，最多 64 节点/128 边；同一源信号的发布出现项按 LN/DO/DA/FC 与数组访问逐项保留。CSV 从冻结 DTO 或重放查询生成，全部匹配要求完整覆盖，当前页保留已观察数、覆盖、指纹及 namespace/结构序号，按 `CsvRecord` 防公式并同目录排他发布。
- [Task5 T5.5](docs/Tasks/Task5.md#t55-综合质量验证与交付) 大量图节点的默认视角优先保证焦点附近可读，显式适应可显示全图，缩放与拖动仍为同一图。专项验证用 `SclVirtualQualityWorkflow` 测量实际绘制、过滤、分页、追踪、鼠标点选、心跳和取消；同机服务/分段性能沿用 T5.0 口径，独立 XML 与人工复核分别记录。应用级启动测试通过显式 `IEC61850_TEST_SETTINGS_DIR` 使用独立 INI 设置目录，正常运行沿用用户设置。Task5 内部运行包复用 `scripts/PackageTask12.ps1 -Task5`，解压验证通过 `VerifyTask5Package.ps1`。
- 开发时同步维护 README、AGENTS、DEVELOPMENT 及受影响的功能/规则/依赖说明；完成任务后将长期结论并入相应文档，避免追加重复阶段流水账。
- 保留全部 JSON 模板、配置和 fixture。外部真实工程仅本地只读，不上传或提交；自动化测试使用自建脱敏样本。
- 自有 C++ 文件使用 UpperCamelCase；CMake、JSON、文档使用 UTF-8 无 BOM、LF。

## 架构与线程

- 主体为 CMake + Qt Widgets + ADS，顶层为 QMainWindow。MDI 仅用于观测画布内的 QMdiArea/QMdiSubWindow；QML、独立协议进程及 Python 扩展是后续方向。
- 入口在 `app/ui/`，UI/模型在 `src/gui/`，应用服务在 `src/core/`，SCL 领域逻辑在 `src/iec61850/scl/`。UI 只调用 ViewModel/应用服务，不直接调用协议实现或 hiredis。
- 大文件解析、全量查询、索引、导出及阻塞 Redis I/O 放后台。跨线程结果通过 queued signal/slot 交付，后台回调不得修改 GUI。
- 查询使用有界预算、分页和独立取消标记；结果核验快照、完整业务键、范围与请求代次。隐藏页取消查询/绘制，关闭时释放快照与捕获它的菜单/回调。
- 一个活动任务加最新待处理请求的服务保持其合并契约。原文、模型、诊断、引用和派生证据来自同一不可变快照；失败、取消或过期分析保留当前有效文档。
- 销毁视图前结束测高、复制、模型重置及子窗回调；QObject::destroyed 后不得再访问已析构视图/表头。主窗先断开模块回调、清引用再销毁 Dock。

## SCL 语义与交互

- 复用现有解析、引用、对象目录和应用服务；不另写旁路解析器，不按厂商、文件名或业务名称补造类型、地址、属性或运行值。
- NodeId 仅在所属快照内有效。持久化使用指纹、namespace 结构/声明路径及完整键；歧义不取首项，候选不升级为明确绑定。
- XML 良构、内部一致性、完整 XSD、CDC/NSD、厂商导入及在线验证分别记录；已支持规则见 [SclRules](docs/SclRules.md) / [SclUnitRules](docs/SclUnitRules.md)。未执行、未知、不适用、歧义与资源受限分别呈现。
- IED/AP/Server/FC/数组和原始 FCDA 序号属于业务身份；对象数、叶属性数、成员出现次数、报告定义与预期实例分别计数。全局搜索始终整个工程，表筛选遵守当前范围。
- 离开成员入口清空模型/筛选并取消旧请求。普通列表不自动选首行；唯一明确目标可定位。结构选择、分类导航、另选记录或换 IED 废弃镜头返回锚点。
- 统一历史保存完整 Location、来源报告、字段、筛选和滚动锚点；不按旧显示行号或同一 LN 恢复另一属性，不另建 SCL 后退栈。跨模块通过显式返回来源。
- 表格长值完整换行、仅可见行按需测高，保留列宽/字体/DPI 代次和锚点；26px 是单行最小值。异常长值提供全值入口，复制按原始字段身份取完整值；CSV 文本防公式执行。
- 文件声明、实例、模板、派生引用及在线状态分列；GOOSE 文本列为“GOOSE 标识（appID / goID）”，网络数值列为“网络 APPID（十六进制）”。表头经 UiText 重译，原值保留。

## 布局、资源与设置

- 外层 ADS v2 只管理 ApplicationWorkspaceDock；SCL 内部 v3；读取/仿真/监控/观测内部各 v1；设置为普通 QWidget。同批 Dock 不交给多个 ADS 或 QMainWindow::addDockWidget 管理。
- UiLayoutStore 分命名空间保存版本和摘要，不兼容/损坏数据先备份再回退。静态 Dock 结构变更须版本化；响应式临时折叠保存前归位，保留用户拖动/固定状态。
- 抽屉在 ADS 改焦点前保存返回对象，Esc 恢复焦点；菜单优先于外部点击收起，编辑器 Esc 优先取消搜索。隐藏模块同时隐藏内部浮动窗。
- ThemeTokens/ThemeManager 统一主题、字体与语义色；新增控件遵循 28px 规范，旧 SCL 紧凑几何不以全局增高破坏短窗。
- 正式资源在 `res/ui/`、`res/Ui.qrc`，唯一图形源为 `design/icons/GenerateIcons.js`，用 `scripts/SyncUiIcons.ps1` 校验散列并同步。设计稿/离线预览与 Qt 实测分别记录。
- 语言切换重译现有对象，保留会话、草稿、选择和编辑缓冲。UiText 仅处理作者文案；富文本原值用 UiRawHtml，原值选项用 UiRawChoices 或明确业务身份保留。机器键、引用、枚举 literal、档案名称和 SCL 原文不翻译。
- 翻译生成入口为 `scripts/GenerateUiTranslations.ps1`，词典/覆写在 `res/ui/UiLexicon.txt`、`UiOverrides.json`；离线拓扑由 `GenerateTopologyTranslation.ps1` 生成，语言变更后重新打开。
- AppSettings 仅写 Ui/ 设置、快捷键/最近命令及冲突备份，不碰 Redis/SCL/ADS 数据。F1 固定帮助、Ctrl+W 显式关闭 SCL；拒绝编辑器首键与前缀冲突。

## DEMO、观测与修订

- 真实设备保持只读。监控及原仿真流程明确标 DEMO，网络、组播和重连设置只保存意图；MMS 实验工作台单独标示回环实际状态和构建能力。模型读取由显式 IPv4 短会话取得证据，界面只显示该构建实际支持的能力。
- 模型读取端点草稿独立于监控档案。读取、监控与仿真各有 UUID、状态、取消和生命周期；读取进度随任务代次校验，任务中心取消对应同一会话。原 DEMO 读取及冻结 ICD 资源仅用于回归，部分结果不发布为 SclSnapshot。
- 仿真使用共用类型校验、字段 revision、强制锁和明确提交；150ms 仅验证。整数不经 double，未知类型只读；软阈值、精度及强制替换需确认，批量逐项返回。停止保留值/品质并独立标过期。
- 监控冻结显示不停止源，恢复合并/淘汰分列；断链保留原值、品质、接收时刻并另标 STALE/年龄。菜单保持命中行并校验视图代次，源继续。
- 观测校验源 UUID/kind/指纹/IED/完整键；FILE/MON/未绑定只读，仅当前自有且明确可编辑的 SIM 逐变量提交。实际卡片绑定计入仿真影响确认。
- 场景独立 `.observation.json` 原子保存布局/绑定/格式，坏文件保留当前布局；重开 inactive、缓存空，不启动源或同名重绑。时间切片保留原始/观测时标，gap 不插值，切时轴清缓存；预算见使用交接。
- 单位证据与写许可分开。`IEC61850_ENABLE_SCL_UNIT_EXPORT` 默认 OFF，ON 也仅授权冻结自建样本的独立约束；真实文件只保存提案。valKind、文件名、路径或用户理由不能授予写许可。
- 修订仅处理支持子集的唯一实例 Val 替换，或已有唯一单位 DAI 的窄范围补 Val；不建 units/DAI、不改模板、不换算值。核验 SHA、可信字节锚点、旧字节、完整影响与 editRevision；候选重新解析校验，按证明后的节点映射定位，原子另存且不覆盖源文件。隐藏/切范围/重载/关闭清理修订上下文。

## 依赖、Redis 与验证

- `scripts/BuildUcrt64.sh` 默认启用只读在线模型读取，可通过同名环境变量 `IEC61850_ENABLE_MODEL_READ_ONLINE=OFF` 关闭。`IEC61850_ENABLE_IED_SIM_MMS` 独立且默认 OFF。直接使用 CMake 的新构建目录默认关闭两个选项。启用任一开关时由同一固定协议库构建。
- 库源码/许可证/来源在 `third_party/`，固定版本由 CMake 构建；独立程序在 `tools/`。QtADS 固定 5.0.0，已有寿命补丁保留在 `third_party/patches/`。不修改第三方源码来绕过构建问题。
- hiredis 1.3.0 静态链接，封装于 RedisClient；命令/响应不手写 RESP。后台 PING 每次独占 context，不跨线程共享；订阅另行接入。
- Redis 读取 `config/Redis.json` 的 host/port/startupTimeoutMs/autoStart/redisWorkingDirectory，按目标 PING 判健康；可用则复用，不按服务名判断。不可用仍启动 UI、提示“Redis 数据库不可用”并记状态/日志。
- 启动 RedisService 时显式传 redis.conf，以对应 Redis 目录为工作目录；首期不自动停止 Redis。未经用户明确要求，不修改、迁移或删除 `tools/Redis/`、已有配置及历史已跟踪 PID。
- UCRT64 默认并发 2、AUTOGEN 并发 1，可用正整数 CMAKE_BUILD_PARALLEL_LEVEL 覆盖；内存不足先单任务续编。Windows DeployRuntime 必须部署插件及递归 DLL，启动验证清理 MSYS2 PATH。
- UI/原生/剪贴板回归串行并使用隔离 QSettings；剪贴板在用户交互桌面验证，隔离桌面失败不能直接归因远程软件。保持原断言和超时，已有失败、冻结基线、JSON 与 build 证据不覆盖。
- 按变更运行必要检查；截图、程序驱动、实体、独立人工及真实协议证据分列。历史未关闭项见 VALIDATION，避免为文档整理或已接受门槛扩大回归。
- `.gitignore` 区分库产物与需分发的 tools EXE/DLL，不全局忽略 EXE/DLL。
