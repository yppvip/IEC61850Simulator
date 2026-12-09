# IEC61850Simulator 开发与架构设计

2026-12-09 SclTaskBrowser 的 GOOSE 文本标识表头使用“GOOSE 标识（appID / goID）”，SclConnectionView 的网络端点表头使用“网络 APPID（十六进制）”。英文通过 UiOverrides 与 GenerateUiTranslations.ps1 同步；仅更改表头，不转换原值或修改解析与布局版本。

2026-12-07 [T12.10](Tasks/Task12T12.10.md) 完成独立 OFF 包、能力/后台待办交接及有限综合回归。SclTableInteraction 在 view 的 QObject::destroyed、子模型销毁前停止计时器并断开模型回调，修复页面关闭时访问已析构视图/表头。原生探针在包副本中隐藏启动，记录 Windows HWND、包内 Qt/ADS/qwindows 模块及退出 0；不计人工双击。默认 CTest 39/40（261.17 秒），唯一旧主窗聚合 30 秒超时未关闭；ON 仅两项单位流程 2/2，标准程序与配置始终 OFF。228 PNG 复用同轮流程生成索引，未扩大四档/容量/外部样本矩阵。打包排除测试及用户配置，独立 Redis.portable.json 默认 autoStart=false；开发 Redis 配置和 tools 不变。详见阶段记录与 [交接说明](Task12Handoff.md)。

2026-12-04 [T12.9](Tasks/Task12T12.9.md) 引入 UiPreferencesCore（仅 Qt Core）：AppSettings 本地 Ui/Options 原子组校验、显示时区、200 条 UiTaskJournal 摘要、64MiB 有界日志后台读取/导出及 UiText 人读文案投影。UiFoundation 承担 SettingsView、UiCommandRegistry 与活控件重译；主窗按原服务注册任务及独立日志/帮助窗口。语言变更经顶层 QWidget 传播，重译现有对象，模型按需绘制人读列；富文本原值显式保护，编辑缓冲区和机器字段不译。Legacy_en 由 UiLexicon/UiOverrides 与 GenerateUiTranslations.ps1 生成，保留占位符审计；JSON 资源无需新翻译工具。布局沿用原 ADS 版本，新偏好不写 Redis/SCL 命名空间。新建 DEMO 实例和新 ConnectionProfile 消费默认值，既有实体不重设。最终清洁 PATH 串行 CTest 40/40（189.21 秒）、四档深浅矩阵 48/48、T12.9 用户 Default 桌面原生 12/12；55 项部署、490 PNG / 30 导出与前阶段指纹归档。额外原生观测回归按用户要求中止，其余额外旧模块批次未运行；最终门槛、失败留档和限制见阶段记录，未进入 T12.10。

2026-11-30 按用户要求调用 Stitch 继续原项目，新增设计资源候选包见 [交接清单](../design/supplements/task12-20261130/README.md) 和 [离线索引](../design/supplements/task12-20261130/index.html)：21 张 B–D 界面/状态板、双主题 SVG/小尺寸 PNG、原始提示词/返回与可重现整理脚本。该资源交付本身未修改正式程序；2026-12-01 T12.1 已接入 PNG/ICO 基础资源，具体 Qt 验证及仍待测项见阶段记录。

当前功能与 UI / 交互设计交接以 [FunctionSummary](FunctionSummary.md) 为集中阅读入口，包含正式页面、数据范围、操作流程和文本结构图；本文件仍保留长期架构设想及历史实施记录，不能将规划能力当作已实现功能。

2026-12-03 [T12.8](Tasks/Task12T12.8.md) 接入 ObservationCore、六画布 MDI 与四种卡片。源注册以 UUID/kind/指纹/IED/完整键判断身份与逐变量写资格，复用 SimulationService 的类型提交，不给 FILE/监控写权限。目录查询一工作加最新待处理；SCL FILE 结构路径在后台按需投影并核验快照/取消，隐藏取消、源变更立即清理，完成任务释放快照，关闭后的弱引用释放已验证。场景 DTO 与共享时间缓存独立，最近点/容差/gap切片，原始时刻与观测 DEMO 时轴依据分列；暂停/隐藏不停止采集。32/200/1000/1200点与64MiB缓存计费同时约束，场景2MiB先完整验证再替换，QSaveFile原子提交；重开不恢复瞬时态、连接或授权。监控交接成功记录 Bound/targetCard，失败保留Pending，显式打开/返回保留监控位置。观测模块 ADS v1、外层v2/SCLv3不变，新增两项专项，最终清洁 PATH CTest 37/37（148.72 秒）、四档深浅 24/24、用户桌面原生观测 6/6、监控/仿真各 4/4、深浅旧 SCL 各 13/13。54 项部署、594 PNG / 98 导出与前阶段 49/50/50/51/52/53 项指纹复核，初轮失败和实体/人工、历史超时边界见阶段记录。新 UI 重译不重建服务，模型回调/MDI样式/主窗模块销毁回调均在访问对象有效期内结束。无新依赖、运行工具或协议能力，未进入T12.9。

2026-12-03 [T12.7](Tasks/Task12T12.7.md) 接入 ConnectionProfilesCore / MonitoringCore、不可变长会话帧与 MonitoringQuery（Qt Concurrent、一个工作加最新待处理）。主窗口共享配置而不共享读取/监控的生命周期，注入监控三 Dock，原客户端创建 Idle UUID 会话。五页只消费有限本地合成目录、报告通知/流计数与有界事件。冻结快照和四帧缓存独立，恢复最新帧并统计合并/淘汰；停止保留原值/品质/时刻，年龄标签独立刷新，隐藏不绘表。写入 API 永久拒绝；显式仿真往返不自动映射字段。右键交接存 64 条有源身份/指纹的 PendingCanvas 草案，源删除不丢草案、不按同名重绑。新 UI 重译不重建服务，MonInspector 独立命名避免覆盖旧 SCL 查找，外层/内部 ADS 版本不变。新增两项专项测试，默认清洁 PATH CTest 35/35（148.01 秒）、四档深浅 16/16、用户桌面原生监控与模型读取各 4/4、深浅旧 SCL 各 13/13；260 张 PNG、28 项导出和 53 项部署，前阶段 49/50/50/51/52 项指纹不变。首次剪贴板失败、旧原生深色批次超时及最终接近 30 秒上限分列，历史 T12.6 全局深色聚合超时未关闭，详见阶段记录。无新依赖或运行工具，真实协议与 T12.8 观测台未接入。

2026-12-02 [T12.6](Tasks/Task12T12.6.md) 接入 `SimulationCore`（仅 Qt Core）及不可变实例快照，字段修订号保护明确提交；`TypedValueEditor` 与服务共用严格类型校验，预览与确认软阈值/精度/手动替换强制值。主窗口持有服务，SimulationView 注入既有三 Dock，旧新建服务器迁移至自有 UUID 演示实体。五页覆盖模型、GOOSE/SV 配置、本地值源与回放、有界日志；定时器不调用网络或协议。SCL 对象描述壳在后台复用现有目录，取消/代次保护，未知叶类型只读且运行值未初始化，不写原文或快照。隐藏页停止表格绘制，实例继续推进；观测台绑定待 T12.8。新增服务与界面两项专项测试，默认 CTest 33 项。默认清洁 PATH CTest 33/33（137.98 秒）、四档深浅 16/16、原生 4/4、深浅旧 SCL 各 13/13；切实例清空旧选择/滚动，菜单期间保持命中投影。部署 52 项；额外全局深色旧主窗聚合超时与实体/人工边界分列见阶段记录。

2026-12-02 [T12.5](Tasks/Task12T12.5.md) 接入本地 DEMO 模型读取。`ConnectionProfile` 与不可变 `ModelReadSession` DTO 分离配置和短会话；`ModelReadCore` 只依赖 Qt Core，通过有界本地步骤交付成功/拒绝/超时/部分/差异与暂停、取消、重试，不调用网络、Redis 或 SCL 快照。MainWindow 将 ModelReadView 的中央/导航/四页检查器注入既有 WorkbenchModule，三 Dock 仍由模块 ADS v1 管理；UI 基础目标不链接读取业务。隐藏停止表格绘制，结果与服务保留；16 个本次档案、8 个不可变最近结果均有上限。导出限定冻结自建样例与唯一已验证选项组合，部分结果只能输出带 DEMO 的报告；实际设备读取、文件差异和 ICD 生成器未交付。新增两项专项测试，最终默认 OFF 清洁 PATH CTest 31/31（124.12 秒）；矩阵、原生与失败修正见阶段记录，不进入 T12.6。

2026-12-02 [T12.4](Tasks/Task12T12.4.md) 接入 SclInspector 固定四页、顶部身份/实际范围及完整身份入口，原 Location 改存 InspectorPage 语义枚举。属性、依据的上下文栈复用原信号、MMS 字段和关系控件；单位页只读取既有有界投影，菜单校验快照、完整记录上下文及视图代次。SclSheetHeader 统一引用组成、离线校核和单位修订头部与返回，原查询、历史及导出 OFF/ON 规则不变，ADS 版本不变。新的页签和公共标题通过内置 JSON/scoped QTranslator 重译，不重建会话；完整旧业务文案仍待 T12.9。抽屉展开/收起先保存返回焦点，避免 ADS 内部焦点变化覆盖调用位置。最终清洁 PATH CTest OFF/ON 各 29/29；四档检查器 40/40、旧导航 56/56；用户桌面原生检查器 10/10、导航 14/14、深浅旧 SCL 各 13/13、ON 修订各 4/4，阶段工程门槛通过。隔离桌面的剪贴板失败、初轮失败与最终批次分列留档，不降低复制断言；实体与人工边界仍保留，未进入 T12.5。

2026-12-02 [T12.3 跨设备复核](Tasks/Task12T12.3Review.md) 在 D 盘 Qt 6.12.0 独立构建中修正分类导航遗漏成员清理，以及结构选择变化后复活旧报告父链的问题。显式用户选择/分类导航废弃镜头锚点，失效后从结构重新建立业务请求；未改变选择时仍用原统一历史的完整 Location 返回。选择引导页范围显示不适用，搜索菜单沿用原生箭头避免缺字。两项新增回归纳入原导航批次及矩阵；原 C 盘设备记录、超时和冻结文件保留，该次复核止于 T12.3。

2026-12-01 新 UI 按 [Task12](Tasks/Task12.md) 执行。[T12.0](Tasks/Task12T12.0.md) 初轮数据集返回顶部 214→216 的失败已在独立 `task12-t120-fix` 构建修复：成员交付保留历史选择可见性，不覆盖用户主动滚离选择的顶部锚点。原断言下 CTest 24/24、原生基线 11/11 通过后进入 [T12.1](Tasks/Task12T12.1.md)，原冻结 49 项和失败日志保持不变；200% 原生旧短窗限制独立保留。

T12.1 已完成工程交付：`UiFoundation` 静态目标集中 AppSettings、ThemeTokens、ThemeManager、UiIcons、UiComponents 与 qrc；正式 Main 初始化深浅主题和设置，菜单“基础组件与外观”承载 UiComponentGallery。模块资源为现有 90 PNG 与七档 ICO 的机械副本，`SyncUiIcons.ps1` 验源散列后同步；无新增外部库或字体。按物理像素选择 raster，内置 JSON + scoped QTranslator 重译新增组件，避免新增 QtSvg/LinguistTools 依赖。旧 SCL 继承全局主题，完整值与按需测高保留，只有选中边线做样式适配；新增组件采用 28px 控件规范，旧上下布局维持紧凑几何，避免挤掉数据行。完整旧 UI 重译仍待 T12.9；六模块外壳和三栏迁移随后由 T12.2 实施。

T12.1 独立 Debug / 清洁 PATH CTest 25/25（54.27 秒）；四档深浅/中英组件 16/16、原生组件 4/4、深浅正式 SCL 各 11/11、仓库外内嵌资源组件 4/4 通过。原生/剪贴板测试串行，设置与工程样本隔离；实体跨屏和已知旧短窗/DPI 项不冒充通过。运行程序为 `build/task12-t121/bin/IEC61850Simulator.exe`，T12.2 当前实施与验证见下段。Redis 配置及 tools 迁移不变。

[T12.2](Tasks/Task12T12.2.md) 工程门槛已通过：清洁 PATH CTest 26/26（78.83 秒），四档深浅/中英外壳 96/96，原生外壳 24/24、深浅原生 SCL 各 11/11；实体/人工及历史性能边界保留。已接入 MainWindowShell、六模块 registry/Rail、文档与上下文栏，外层 ADS v2 只管理应用承载 Dock。SCL 复用原对象与统一历史，内部升为 v3 左中右；其他四个业务模块独立 ADS v1，设置为普通三段 QWidget。未填充的模块明确空态，旧服务器/客户端占位分别归仿真/监控，不产生协议连接。任务中心读取真实 SCL 阶段并可取消；命令只搜索有界界面动作，Ctrl+K / Ctrl+Alt+1…6 / F1 提供基础入口，完整服务接入仍按后续阶段。

UiLayoutStore 保存独立版本/SHA-256，迁移失败先备份原 QSettings，再回退并集中提示。ResponsiveDockController 使用同一 Dock auto-hide，约束 360px 检查器与 280px 导航，Esc/外部点击收起、焦点返回、弹出菜单和搜索优先级由模块控制；保存前撤销临时折叠，保留自定义分组、浮动、显式固定与关闭状态。占位页按需创建后缓存。SclTaskBrowser 隐藏取消过滤/详情/单位请求，必要时恢复同快照位置；既有 MMS/数据集/关系页沿用各自取消契约。MMS 字段的主动选择和可见选择在动态测高中保留可见性，历史显式离屏锚点不改写。新文件归 src/gui、tests/integration、docs/Tasks；无新依赖、工具或 Redis 配置修改。固定/重开用例复现 QtADS 原 tab 延迟回调失效指针，已用 QPointer 与归属校验局部修补，原源码与补丁归 third_party/patches；仍固定 QtADS 5.0.0，不重编历史冻结。导航/检查器分别保存固定状态，真实拖动栏宽保留，默认布局等实际尺寸分配后初始化，不把首次 100px 占位视为窄窗。

[T12.3](Tasks/Task12T12.3.md) 由 SclWorkspaceNavigation 集中六组路由、双镜头与深层引导。结构镜头保留同一导航并追加 XML 树；原技术 Tab 页面实例保留，横向栏替换为结构分类选择器。查询/历史/原文及菜单复用旧服务，不按显示行号或 LN 名称跨范围定位。成对镜头返回保存完整 Location，显式选择另一记录或导航后失效；未改选择的往返保留原父报告、字段、筛选和顶部锚点。普通列表不再默认首行，旧测试操作改为明确选择合成记录，原业务断言保持。新增导航专项含跨 AP/FC、数组、同 LN 不同属性、重复 FCDA、共享数据集、无父报告直入、非零滚动、筛选遮挡、重载和旧查询取消。本机 Qt 6.11.1 / CMake 4.4.2 与前序不同；原整组基线 34,797ms 超出旧 30 秒限制，保留失败，不以拆分当性能改善。三项跨进程布局检查单列 CTest，原断言及 30 秒限制保持；默认 CTest 28 项。最终清洁 PATH CTest 28/28、四档导航 40/40、原生导航 10/10、深浅原生 SCL 各 13/13；UU 远程剪贴板占用由用户关闭同步后，同一构建复测通过。运行与截图脚本为 tests/integration/RunTask12Navigation.ps1，构建归 build/task12-t123；无新增依赖，SCL ADS 仍 v3。四页检查器/Sheet 外观与完整旧 UI 双语仍按 T12.4/T12.9。

T12.0 的 `tests/prototypes/task12/` 为不加入根构建的独立工程，复用 QtADS 5.0.0 和真实 SclTableInteraction；四类探针在 100/125/150/200% 程序驱动缩放下共 16/16 业务场景通过。ADS 抽屉需要模块控制 Esc 与原焦点；MDI 沿用画布内 QMdiSubWindow 并适配标题；冻结视图共享模型/选择/换行 delegate，主表独占测高后同步行高与滚动；图标按物理像素选现有 PNG，QtSvg/LinguistTools 本机缺失，后续接入须另验来源与部署。场景/能力初始输入在 `tests/fixtures/ui/Task12Scenarios.json`，不是已验证容量。产物及失败批次归 `build/task12-t120/`，`frozen-baseline/` 禁止配置或回编；复跑见探针 README。

整体主线继续 Widgets + ADS + Model/View，外层和模块 ADS 分别拥有 Dock；SCL 复用现有真实服务与统一历史，其他模块通过显式 DEMO 服务交付交互。D01–D20、完整换行、只读真实设备、演示边界及阶段门槛继续适用。原设计核查见 [补齐 Prompt](Tasks/Task12DesignResourcePrompts.md)，候选资源见 [交接包](../design/supplements/task12-20261130/README.md)。实体跨屏、光学、真实产品交互与历史缺口仍按各自阶段保留。

> 当前处于工程框架设计阶段。本文记录现阶段的软件结构、技术边界与待验证决策；具体依赖版本和协议能力将在原型验证后固定。

> 阅读范围：第 2～4 节的双进程、QML/MDI 与订阅为长期架构设想；当前实现以第 11～13 节的 Widgets + ADS 骨架为准。下一阶段 SCL 离线分析提案见第 14 节及 `docs/Tasks/Task1.md`，不以 Redis 或独立后台进程为打开文件的前提。

## 1. 设计目标

IEC61850Simulator 使用 C++、Qt/QML 和 CMake 开发，面向 Windows 与 Linux，目标是在统一的数据模型和协议适配层之上提供 IEC 61850 客户端与服务端仿真能力，并为后续 Python 自动化扩展预留接口。

设计原则：

- UI、应用服务、IEC 61850 协议实现相互隔离。
- 客户端、服务端复用 SCL、领域模型、配置、日志和诊断能力。
- 业务代码不直接散落调用 `libiec61850`，统一通过协议适配层访问。
- UI 不直接访问 IEC 61850 设备；设备通信和数据解析在后台服务中完成。
- Redis 是进程间数据分发设施，不作为 IEC 61850 领域模型的唯一事实来源。

## 2. 总体架构

```text
┌──────────────────────────────────────────────────────────┐
│ UI 进程（Qt Widgets + QML）                              │
│  QMainWindow / ADS                                       │
│  ├─ 工具停靠窗口（设备树、属性、日志、诊断等）           │
│  ├─ 自由画布 Dock（可创建多个）                          │
│  │  └─ QMdiArea                                          │
│  │     └─ 多种 QMdiSubWindow / QQuickWidget（QML 页面）  │
│  └─ RedisSubscriber → UI ViewModel → QML/Widgets         │
└──────────────────────────┬───────────────────────────────┘
                           │ Redis Pub/Sub + 状态读写
┌──────────────────────────▼───────────────────────────────┐
│ 后台服务                                                 │
│  连接管理 / SCL 与模型解析 / IEC 61850 数据读写与订阅    │
│  领域模型映射 / 数据质量与时间戳 / Redis 发布            │
└──────────────────────────┬───────────────────────────────┘
                           │
                    libiec61850 / IED
```

建议先采用两个进程：`simulator-ui` 和 `iec61850-service`。后台服务崩溃、重连或处理大模型时不会阻塞界面，也方便将来部署多个设备采集实例。

## 3. UI 设计

### 3.1 主窗口与 Qt Advanced Docking System

[Qt Advanced Docking System（ADS）](https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System) 可以负责完整的停靠布局，本身不强制要求 `QMainWindow`，并且其布局理念没有传统 Qt Docking 的固定 central widget。因此，从控件能力上可以独立构成主工作区。

本项目仍建议使用 `QMainWindow` 作为顶层窗口，将 ADS 的 `CDockManager` 放入其中，原因是：

- 复用菜单栏、工具栏、状态栏和窗口级快捷键等标准桌面应用能力；
- 明确顶层窗口的生命周期、会话恢复和平台行为；
- ADS 只承担停靠布局，降低主窗口与第三方库的耦合。

这不是技术硬性要求，而是工程上的推荐组合。若主界面所有区域都由 ADS 管理，也可使用普通 `QWidget` 顶层窗口。不要同时用 `QMainWindow::addDockWidget()` 与 ADS 管理同一批停靠窗口。

本项目不设置固定的中央 MDI 工作区。应将“自由画布”封装为一种普通的 ADS `CDockWidget`，允许用户按需创建多个画布，并像其他 Dock 一样停靠、分屏、标签化、浮动或关闭。设备树、属性、日志和诊断等也是普通 Dock；ADS 统一管理这些顶层工作区组件。

### 3.2 可添加的自由画布与 QML MDI

自由画布采用 `QMdiArea`，并作为 ADS Dock 的内容，而不是主窗口中固定的 CenterWidget。每个画布内部可以添加多种类型的 `QMdiSubWindow`，用于自由移动、缩放、堆叠、层叠或平铺显示。

```text
ADS 主工作区
├─ 设备树 Dock
├─ 属性 Dock
├─ 日志 Dock
├─ 自由画布 Dock A
│  └─ QMdiArea
│     ├─ 数据表子窗口
│     ├─ 曲线子窗口
│     └─ QML 自定义子窗口
└─ 自由画布 Dock B
   └─ QMdiArea
      ├─ 模型子窗口
      └─ 诊断子窗口
```

QML 不能直接成为 QWidget/MDI 子窗口，推荐每个 QML 类型的子窗口以 `QQuickWidget` 承载：

```text
QMdiArea
└─ QMdiSubWindow
   └─ QQuickWidget
      └─ QML 页面根 Item
```

实施约束：

- 窗口框架、层叠/平铺、激活和关闭由 Widgets/MDI 管理；窗口内容和业务交互由 QML 实现。
- C++ ViewModel 通过注册类型、上下文属性或 QML singleton 暴露给 QML；QML 不直接持有 Redis 客户端。
- 每个子窗口使用清晰的文档/设备标识，统一管理创建、复用、关闭和状态恢复。
- ADS 负责画布、工具面板之间的停靠关系；`QMdiArea` 只负责当前画布内部子窗口的几何位置和堆叠顺序，两层职责不得混用。
- 用户可创建、命名和关闭多个自由画布；关闭画布时必须提示如何处理其中尚未关闭的子窗口。
- MDI 子窗口跨画布迁移不是 Qt 自动提供的能力。初期提供“移动到画布”菜单；验证稳定后再考虑自定义拖放协议实现直接跨画布拖动。
- 布局持久化需要同时保存两层状态：ADS 的 Dock 布局，以及各画布内子窗口的类型、业务标识、位置、尺寸、层叠顺序和配置。恢复时应先重建画布及子窗口，再恢复 ADS 布局。
- 先做原型验证多窗口缩放、拖动、显卡兼容性及内存占用。大量 `QQuickWidget` 会创建较重的渲染资源；如果常驻窗口很多，应考虑单个 QML 工作区自行实现标签页/窗口管理，而不是每个 MDI 子窗口一个 QML 场景。
- ADS 浮动窗口与 `QQuickWidget` 混用时，重点验证窗口脱离、跨屏幕和高 DPI 场景。

推荐的 C++ 抽象：

- `WorkspaceDock`：ADS 中可停靠、浮动的自由画布容器。
- `WorkspaceCanvas`：封装 `QMdiArea` 以及画布内窗口操作。
- `WorkspaceManager`：管理多个画布的创建、销毁、查找、窗口迁移和状态恢复。
- `DocumentWindowFactory`：根据窗口类型创建数据表、曲线、模型、诊断或 QML 子窗口。
- `DocumentDescriptor`：描述窗口类型、实例 ID、数据源、所属画布和可持久化业务配置。

这里的两级窗口模型是有意设计的：ADS 提供工作台级别的拖拽、分屏和浮动；MDI 提供单个自由画布内部的任意摆放与堆叠。它既满足 IDE 风格的布局能力，也满足仿真画面自由编排的需求。

### 3.3 UI 数据更新服务

UI 进程内设置独立的 `RedisSubscriber`，在非 GUI 线程订阅 Redis 通道。收到消息后先进行协议校验和反序列化，再通过 queued signal/slot 将不可变更新投递给 GUI 线程中的 ViewModel。

```text
Redis Pub/Sub → Subscriber 工作线程 → 校验/合并 → Qt ViewModel → QML/Widget
```

要求：

- Redis 回调不得直接修改任何 GUI/QML 对象。
- 对高频测点按 UI 刷新周期合并或限流，避免逐点触发界面重绘。
- 消息至少包含 schema 版本、数据源/设备 ID、对象引用、值、质量、源时间戳和序列号。
- UI 必须显示连接状态、数据新鲜度和质量，不能把“最后一次值”误当成当前有效值。
- Pub/Sub 不保存历史消息，也不保证断线补发。最新状态应另存 Redis Hash/JSON 等快照；UI 重连时先读取快照，再恢复订阅。
- 若业务要求可靠消费、回放或消费确认，事件通道改用 Redis Streams；Pub/Sub 仅用于可丢弃的实时通知。

## 4. Redis 中间件边界

Redis 用于 UI 与后台服务之间的进程解耦、实时通知、当前状态快照和可选的命令传递。建议按用途分离：

| 用途 | 推荐机制 | 说明 |
|---|---|---|
| 实时测点通知 | Pub/Sub | 低延迟，允许丢弃中间刷新 |
| 当前状态 | Hash 或 RedisJSON（可选） | 支持 UI 启动、重连后恢复 |
| 可靠事件/告警 | Streams | 支持回放、确认和消费组 |
| UI 控制命令 | Streams 或请求/响应通道 | 必须带命令 ID、超时、结果与幂等约束 |

通道和 Key 必须命名空间化，例如 `iec61850:<environment>:<service>:...`。序列化格式初期可使用带版本号的 JSON 方便诊断；性能数据证明有必要后，再评估 MessagePack 或 Protobuf。不得依赖 Redis 保存唯一的 SCL 模型文件或关键配置。

控制路径需要身份认证、权限校验、审计和显式结果返回。Redis 应启用认证并限制网络暴露；密码、证书和私钥不得写入仓库或消息正文。

## 5. 后台服务设计

后台服务负责：

- 加载、校验并解析 ICD/CID/SCD 等 SCL 文件，构建规范化领域模型；
- 管理 IED 连接、重连、超时、报告订阅、读写与控制；
- 将第三方库数据映射为统一的值、质量、时间戳和错误模型；
- 维护内存中的运行时状态，并把快照与增量更新写入/发布到 Redis；
- 接收经过授权的 UI 命令，执行后发布明确的成功或失败结果；
- 输出结构化日志、健康状态和诊断指标。

IEC 61850 网络回调、模型解析和 Redis I/O 不应运行在 UI 线程。后台服务内部也应将协议回调快速转交给队列，避免在第三方库回调中执行阻塞操作。

## 6. 源码与目录规划

优先按功能域组织源码，而不是只按技术类型堆放：

```text
IEC61850Simulator/
|-- app/                    # 各可执行程序入口与装配
|   |-- ui/
|   `-- service/
|-- cmake/                  # CMake 模块和公共编译选项
|-- config/                 # 默认/示例配置与 schema
|-- docs/                   # 架构、开发和发布文档
|-- include/                # 确需对外暴露的公共头文件
|-- qml/                    # 页面、组件、主题与 QML 模块
|-- resources/              # 图标、图片、翻译和资源清单
|-- src/
|   |-- core/               # 公共类型、配置、任务、错误与日志
|   |-- domain/             # 与传输和 UI 无关的 IEC 61850 领域模型
|   |-- iec61850/           # libiec61850 适配、SCL 与模型映射
|   |-- client/             # 客户端业务能力
|   |-- server/             # 服务端仿真能力
|   |-- middleware/redis/   # Redis 消息、快照和 schema
|   |-- gui/                # Widgets、ViewModel、QML 类型注册
|   `-- python/             # 可选 Python 接口
|-- tests/
|   |-- unit/
|   |-- integration/
|   |-- qml/
|   |-- python/
|   `-- fixtures/           # SCL、抓包和公开测试证书
|-- third_party/            # 必须随仓库管理的第三方源码/补丁
|-- tools/                  # 开发、生成、打包与诊断工具
|-- CMakeLists.txt
|-- CMakePresets.json
`-- README.md
```

构建产物放入 `build/<preset>/` 并由 Git 忽略；发布内容通过 CMake `install()` 进入独立的 `dist/<platform>/`。第三方源码与编译产物分离，不提交本机生成的 DLL、LIB 或 SO。

## 7. 合理性评估与优化建议

当前结构总体合理：后台协议服务与 UI 分进程能隔离耗时和故障；Redis 能降低模块耦合；Widgets/ADS 适合桌面工作台，QML 适合高质量内容页。

在正式实现前建议优先收紧以下设计：

1. **不要只依赖 Pub/Sub。** 增加当前状态快照；可靠告警或控制使用 Streams，否则 UI 断线期间的数据无法恢复。
2. **定义消息契约后再并行开发。** 先确定设备 ID、对象引用、值类型、质量、时间戳、序列号、schema 版本和错误格式，并建立兼容策略。
3. **控制 QML 场景数量。** 用原型测量 10、50、100 个子窗口的内存、拖动和刷新性能，再决定每窗一个 `QQuickWidget` 是否成立。
4. **区分数据频率与显示频率。** 后台保留原始变化，UI ViewModel 按帧或固定周期批量刷新；波形/历史曲线另走批量数据接口。
5. **把命令与遥测分开。** 控制操作必须可确认、可超时、可审计、可幂等，不能复用“发出即忘”的测点广播。
6. **先保持部署简单。** 初期一个后台服务可以管理多个 IED；只有在隔离、权限或吞吐数据证明需要时再拆分微服务。

## 8. 待定工程决策

- 首期 IEC 61850 范围：MMS、报告、控制、GOOSE、采样值分别支持到什么程度。
- SCL 类型、校验规则、模型版本与迁移策略。
- Qt、CMake、编译器、libiec61850、ADS、Redis 客户端及 Python 的固定版本与许可记录。
- RedisJSON 是否作为部署依赖、消息序列化格式；当前 C++ Redis 客户端已选定 hiredis 1.3.0。
- UI/服务的启动顺序、健康检查、服务发现、断线重连和优雅关闭。
- 配置、证书、密钥及用户设置的保存与权限策略。
- 日志、指标、报文记录、诊断包和敏感信息脱敏。
- Windows/Linux 构建、测试、安装包和升级策略。

重要架构选择应在验证后形成 ADR，至少记录背景、选项、决定和后果。

## 9. 推荐实施顺序

1. 固定工具链候选版本，搭建最小 CMake 构建和测试目标。
2. 定义领域模型、Redis 消息契约和错误模型，并完成无 UI 的 IEC 61850 → Redis 最小链路。
3. 实现 UI 订阅、快照恢复和 ViewModel，用简单 Widget 验证线程与刷新策略。
4. 制作 ADS + `QMainWindow` + `QMdiArea` + `QQuickWidget` 原型，完成性能与跨平台验证。
5. 加入控制命令、可靠事件、日志诊断和集成测试。
6. 最后引入可选 Python 扩展及正式打包发布流程。

## 10. 编码与质量约定

- UCRT64 Debug 构建入口 `scripts/BuildUcrt64.sh` 显式使用 `--parallel`，默认 2，允许用正整数 `CMAKE_BUILD_PARALLEL_LEVEL` 覆盖；同时配置 `CMAKE_AUTOGEN_PARALLEL=1`，限制单个 AUTOGEN 任务内的 MOC 并发。多处 `cc1plus.exe: out of memory` 时先以 `CMAKE_BUILD_PARALLEL_LEVEL=1 ./scripts/BuildUcrt64.sh` 续编，不清空缓存或改动依赖源码；降低并发后仍有 MOC 崩溃才单独定位。此限制只由该入口传入，不改变其他构建目录或冻结基线。
- 文本文件统一使用 UTF-8（无 BOM）和 LF 行尾。
- 自有源码文件使用 UpperCamelCase；工具链约定文件保留标准名称。
- 使用 `.editorconfig`、`.gitattributes`、`.clang-format`、`.clang-tidy` 和 QML lint 固化规则。
- 测试至少覆盖领域模型、协议适配、消息序列化兼容、Redis 重连、客户端/服务端回环及 QML 基础交互。
- 所有外部 SCL、配置和脚本输入均需校验；Python 扩展应显式启用并记录安全假设。

## 11. 已确认的首期 UI 与 Redis 决策

### 11.1 UI 范围

首期主程序采用 `QMainWindow + ADS`。ADS 管理服务器列表、客户端列表和详情工作区等 Dock；不得与 `QMainWindow::addDockWidget()` 混用来管理同一批 Dock。首期不引入复杂 QML/MDI 页面，服务器与客户端详情以 Widgets 占位，待领域模型稳定后再按需用 `QQuickWidget` 承载 QML。

首期提供文件菜单（仅选择并校验 `.icd`、`.scd`、`.cid`、`.ccd`）、新建服务器/客户端工具栏按钮、两类状态列表、详情占位区、状态栏及 ADS 布局保存/恢复。文件选择不等同于 SCL 解析或 IEC 61850 服务创建。

### 11.2 QtADS 构建产物

QtADS 源码保存在 `third_party/Qt-Advanced-Docking-System-5.0.0`，由项目 CMake 构建并链接。其 DLL 作为运行时依赖部署到 `build/<preset>/bin/` 或安装目录的 `bin/`；不提交构建产物。若需要 `tools/QtADS/`，该目录仅为本机兼容缓存并由 Git 忽略。

Windows 默认构建通过 `DeployRuntime` 调用 `cmake/DeployWindowsRuntime.cmake`，从当前 Qt 安装运行 `windeployqt`，再使用 `file(GET_RUNTIME_DEPENDENCIES)` 扫描主程序及已部署插件/DLL，递归补齐当前 Qt/编译器目录的第三方依赖，排除 Windows 系统库及 API set。未解析依赖使构建失败。同名本地副本优先以所选工具链原件更新。该目标每次默认构建执行，即使主程序未重新链接也能修复缺失文件；单独构建主程序目标后应显式构建 `DeployRuntime`。此流程面向构建目录，`cmake --install` 尚不等同于完整分发包。

命令行正常而资源管理器双击缺库时，先检查是否依赖了 MSYS2 的 PATH；`windeployqt` 本身不保证补齐 MSYS2 的 ICU、字体与压缩库。`RedisStartupTest` 的子程序 PATH 仅包含部署目录和 Windows 系统目录，用于回归无开发环境 PATH 的启动场景。

### 11.3 Redis 启动与连接边界

`config/Redis.json` 首期包含 `host`、`port`、`startupTimeoutMs`、`autoStart` 和 `redisWorkingDirectory`。健康检查以连接目标并成功执行 Redis `PING` 为准，不依赖 Windows 服务名；若已有实例在该端口正常响应，直接连接。运行时仅读取可执行文件同级的 `bin/config/Redis.json`；该文件仅在缺失时由默认配置创建，后续构建不会覆盖用户修改。

Redis 不可用时，UI 仍须启动，并弹窗提示“Redis 数据库不可用”，同时显示连接故障状态。应用不停止任何 Redis 实例。`redisWorkingDirectory` 可使用绝对路径或相对 `bin/config/Redis.json` 的路径；程序从该目录查找 `RedisService.exe` 与 `redis.conf`，并将其作为 RedisService 的工作目录。仅在 `autoStart` 启用且目标为本机地址时，才允许启动 RedisService；启动失败同样不得阻塞 UI。

## 12. 本轮已落地的基础实现

### 12.1 构建与运行时部署

- 根 CMake 已构建并链接 QtADS 5.0.0 动态库，Windows Debug 预设为 `windows-debug`。
- QtADS 与 Qt 运行时 DLL 部署到 `build/windows-debug/bin/`；默认 Redis 配置部署为 `bin/config/Redis.json`。
- 当前 Windows 验证环境为 MSYS2 MinGW64 + Qt 6；通过 `cmake --build --preset windows-debug` 构建，并使用 `ctest --preset windows-debug` 运行测试。

### 12.2 Redis 与日志

- `RedisAvailabilityChecker` 调用 `RedisClient`，通过 hiredis 发送 `PING` 并解析响应；Qt Concurrent 在后台执行连接与命令，完成后由 GUI 线程的 `QFutureWatcher` 回传状态。
- 本机 Redis 不可达且 `autoStart` 启用时，调用 `RedisService.exe run --config <redis.conf> --port <port>`，不停止任何 Redis 实例。
- 全局 Qt 消息处理器将运行日志写入 `bin/logs/IEC61850Simulator.log`。

### 12.3 UI 与测试

- `MainWindow` 使用 ADS 管理欢迎工作区、服务器侧栏、客户端侧栏与详情 Dock；新建实体目前仅为 UI 占位，不创建 IEC 61850 通信实体。
- 文件选择仅校验 SCL 扩展名，不解析文件内容。
- ADS 静态 Dock 布局通过 `QSettings` 保存与恢复；需要先持久化服务器/客户端实体，才能安全恢复动态详情 Dock。
- 已新增 `RedisConfigurationTest`，覆盖 Redis 配置的有效读取、相对工作目录解析和非法端口拒绝。

## 13. hiredis 集成与 Git 忽略规则（2026-11-06）

### 13.1 已实现边界

- hiredis 1.3.0 完整上游源码保存在 `third_party/hiredis-1.3.0`，来源、归档 SHA-256 与许可证记录于 `third_party/DEPENDENCIES.md`。源码无需在线下载即可构建。
- 根项目启用 C 与 C++，通过 `add_subdirectory()` 构建 hiredis 静态库；禁用其上游测试、示例、SSL 和 NuGet 打包，选项限定在依赖作用域，QtADS 保持动态链接。安装规则附带 hiredis 许可证。
- `RedisClient` 使用 hiredis 的连接和命令 API、RAII 释放 context/reply，每次 PING 独占连接，不维护持久业务连接。仅 `REDIS_REPLY_STATUS` 的 `PONG` 视为成功；错误、错误类型、格式异常、断线和超时均返回失败。
- 连接和命令分别设置 1000 ms 超时；该值不是整个操作的总截止时间，系统域名解析也可能超出此时间。后台任务不捕获 GUI 对象，销毁客户端不会等待正在进行的网络操作；应用退出时全局线程池可能等待任务结束。
- `RedisAvailabilityChecker` 保留配置、autoStart、本机地址限制、显式 RedisService 参数与工作目录、启动重试及状态信号。检查周期内重复 `Start()` 会忽略，结束后可再次检查。状态同时写入应用日志。
- UI 的“Redis 数据库不可用”弹窗和状态栏行为保持；不新增 SCL 解析、业务读写、订阅、认证或停止 Redis 的功能。

### 13.2 版本控制策略

- 忽略 `build/`、静态库/共享库构建产物、`tools/QtADS/` 本机缓存，以及 `tools/Redis/` 下的 PID、日志、RDB、AOF 与 `appendonlydir/`。
- 不全局忽略 EXE/DLL，保留 `tools/Redis/` 中可分发程序、配套 DLL 和配置；QtADS 与 hiredis 源码、构建脚本和许可证必须可被 Git 跟踪。
- `tools/Redis/redis_6379.pid` 已被历史提交跟踪且存在用户修改。本轮仅增加未来运行产物的忽略规则，未修改该文件、未取消跟踪，也未改动用户的 Redis 迁移。

### 13.3 分阶段验证

1. hiredis 独立 MinGW64 Debug 静态编译通过，再接入根 CMake。
2. `RedisClientTest` 覆盖分段 PONG、Redis 错误、非预期状态/类型、非法协议、连接拒绝、超时期间事件循环响应及操作中销毁。
3. `RedisStartupTest` 在 Windows/offscreen 环境运行真实应用：隔离配置和随机端口，在真实 Redis 与无响应端口两种场景各启动两次，检查日志及应用保持运行。真实 Redis 仅为测试子进程，关闭持久化并由测试清理；应用退出后验证 Redis 仍运行。
4. 原有 `RedisConfigurationTest` 保留。统一执行 `ctest --preset windows-debug`。启动测试不自动操作弹窗，也不验证视觉布局；autoStart 分支沿用原实现，本轮不重新启动 RedisService。

本节原始验收使用 Windows / MSYS2 MinGW64 / Qt 6；P1 已在 Windows / MSYS2 UCRT64 / Qt 6 复测。上游对 Windows 的支持为尽力维护，升级 hiredis 前需重复连接、超时和构建验证。

验证结果：`windows-debug` 与全新目录 `build/hiredis-clean-debug/` 均完成 Debug 配置、构建及三组测试（3/3 通过）。确认全部 74 个 hiredis 上游文件可被 Git 跟踪，除 `hiredis.targets` 的 BOM/行尾规范化外与下载归档一致；新增及修改文本通过 UTF-8/无 BOM/LF 检查，`git diff --check` 通过。构建仍有上游 hiredis 的旧 CMake 兼容警告和 QtADS 的既有编译警告，不影响本次通过。

## 14. SCL 离线分析（2026-11-06，P6 已通过）

主程序通过应用服务运行独立解析库。文件菜单提供打开、重载、取消和关闭，ADS 工作区支持浏览、搜索、筛选和校验摘要导出。完整方案及验收记录见 [Task1](Tasks/Task1.md) 和 [P6](Tasks/Task1P6.md)。

- 产品范围：只读打开、分层校验、IED/数据集/报告/对象/通信配置浏览、搜索、双向引用与原文预览；不包含编辑修复、设备通信、抓包或自动生成仿真实例。
- 架构：`src/iec61850/scl/` 共享领域模型与解析规则，经 `src/core/` 应用服务在后台分析，再向 GUI ViewModel 交付不可变快照；沿用 Widgets + ADS。
- 大文件策略：流式 XML、类型共享、按需展开、后台搜索和分窗口原文；行列/字符偏移需与原始字节编码正确映射，不能直接作文件 seek 偏移。
- 校验边界：先实现文件/XML、基础结构和引用一致性的明确子集，公开适用版本与未执行项；完整 XSD 引擎和 schema 获取/分发单列后续阶段。
- 本地真实 SCD 只读扫描约 48.08 MiB，P0 已按 namespace URI + localName 复核：104 个 IED、1,036 个数据集和 687 个 ReportControl；文件指纹未变。标准 P 元素为 1,405 个，扩展 P 为 2 个。统计不是合规结论，原始工程文件不纳入仓库。
- P0 已完成 windows-debug 配置/构建，五组测试通过；原有三组测试保留，新增 MainWindowBaselineTest 与 SclFixtureBaselineTest。前者验证列表/详情、正常退出、跨进程 ADS 布局；后者检查 12 份自建样本的 XML 和计数，不执行语义规则。
- P0 修复了详情 Dock 销毁回调访问已析构成员的问题；主窗先析构 ADS 管理器，并显式采用 QSettings 默认格式以支持测试隔离，保存失败输出警告。产品默认仍使用原 NativeFormat。
- `SclAnalysis` 位于 `src/iec61850/scl/`，只依赖 Qt Core。Reader 以 QXmlStreamReader 扫描原始快照，按文档顺序存储节点、属性、父子及兄弟关系；SourceIndex 独立映射起始标签的原始字节和行号，支持 UTF-8/UTF-16，预览单行最多读取 8 KiB。
- `ReferenceResolver` 消费 P1 的只读快照。先建立带作用域的定义索引，再解析类型、控制块到数据集、FCDA、通信和 ExtRef。结果包含引用的正反向索引、报告定义映射、诊断、快照 SHA-256 和规则覆盖状态。规则范围见 [SclRules](Tasks/SclRules.md)。
- `SclAnalysisService` 用 Qt Concurrent 执行读取和分析，QFutureWatcher 在拥有服务的线程交付结果。单个运行任务配合一个待处理路径，切换时取消旧任务并只保留最新请求。服务监视当前文档的磁盘变化，重载前可继续读取已发布的内存快照。
- `SclBrowseIndex` 在发布快照前构建父子行与分类索引。`SclWorkspace` 通过 Qt Item Model 按需读取视图数据，按 NodeId 联动导航、属性、关系及原文。原文预览从快照读取选中行前后各 15 行，长行显示截断标识。
- `SclSearchSession` 管理独立于加载会话的搜索取消标记和分批交付。全局匹配从 P2 映射、诊断和结构化字段取值，当前表格筛选使用行映射。`SclIssueExport` 后台写出完整校验摘要，通过 QSaveFile 原子提交。
- P6 按版本和 SHA-256 校验 ADS 静态布局，兼容版本 0 的旧布局。默认布局由 ADS 在创建静态 Dock 后捕获。退出保存前恢复仿真列表并移除动态详情 Dock。文档关闭会取消加载和搜索、清除快照及视图状态。

## 15. SCL 工作台视觉与交互优化（T2.4 已实施）

[Task2](Tasks/Task2.md) 规划在现有工作区内实现树表联动、可点击路径和有限窗口 XML 高亮。导航以快照内节点及目标视图为依据，区分筛选遮挡和无对应表行。保留现有后台分析与校验覆盖边界，分阶段验收后更新本节的实现状态。

交互式引用拓扑纳入本轮验收。Qt 应用服务从分析快照构造局部图与原文证据，独立本地 HTML 使用 SVG 呈现对象引用字段来源、报告与数据集、FCDA 成员及反向关系。

[T2.0](Tasks/Task2T2.0.md) 记录了操作基线、离屏导航计时及四态视觉小样。[T2.1](Tasks/Task2T2.1.md) 已实现树表双向定位、节点概览、诊断原文定位、筛选遮挡提示及历史恢复。视图在文档顺序索引中查找行，历史按快照内身份恢复。

[T2.2](Tasks/Task2T2.2.md) 已实现可点击祖先路径、引用分段、分组映射详情和原文高亮。`SclSourcePreview` 从有限窗口取文，按解析位置恢复高亮状态，并通过边栏独立绘制行号。

[T2.3](Tasks/Task2T2.3.md) 记录了离线引用拓扑及验收。解析器随快照保留 FCDA 字段证据，`SclTopology` 构造有界局部图并生成单文件页面，工作台异步生成后通过系统浏览器打开。

[T2.4](Tasks/Task2T2.4.md) 统一了树表和焦点样式，新增可收起详情栏及空表提示，并更新 F1。真实文件十轮加载关闭通过，实体跨屏和浏览器内部交互仍待复核。

卡顿反馈后的调整将树表恢复为原生绘制，原文高亮仅在原文页展开时生成。显示问题原文时直接使用诊断位置。

SCL 表格的描述列读取该行所关联节点的原始 `desc`。FCDA 的声明描述和唯一解析目标的描述分别展示。歧义引用的总行保留空描述，各候选行展示自己的描述。

FCDA 成员表同时展示 MMS Item 和所属 DO 的实例描述 `dU`。后台解析按已解析的 LN、DO/DA 路径和数组下标匹配 DOI、SDI、DAI。所属 DO 唯一匹配且模板声明 `dU` 为 DC 时，读取其唯一的非定值组 `Val`。详情中的实例及描述链接定位到同一快照的原文。

## 16. SCL 浏览卡顿排查规划（尚未实施）

[Task3](Tasks/Task3.md) 基于当前代码审查制定 T3.0–T3.3 门槛。现有树表已使用按需模型，搜索在后台执行，导航经快照 NodeId 和分类二分定位；未发现全量 UI 元素遍历检索。待测热点包括同步详情 HTML 与引用模型重置、高入度关系排序、表格筛选切页重置和无单次上限的搜索批次交付。

后续先记录真实桌面事件循环延迟与分段耗时，再按证据实施可见详情刷新、有界关系/批次和展示预算。解耦详情时必须保留数据集成员作用域设置，异步结果继续绑定快照与请求代次。本次仅交付方案，未确认卡死根因；用户给出的 E 盘样本和仓库路径在当前 C 盘工作区环境不可访问，真实文件验收仍待执行。

## 17. 工作台布局与 IED 范围（2026-11-12）

本轮方案及逐阶段记录见 [Tasks/Task1](../Tasks/Task1.md)。当前工作区为 `D:/Code/IEC61850Simulator`，原 SCL 分析 Task1 与 Task3 性能方案保留。

- `res/Application.qrc` 将原 PNG 嵌入应用与 UI 测试，`res/Application.ico` 为同图的 PNG 编码 ICO，`res/Application.rc` 嵌入 Windows EXE。无新增第三方依赖。原 PNG 为 200×200，ICO 保留原像素，Windows 按需缩放。
- 工作台的独立 `CDockManager` 管理工程导航、概览与数据、属性与依据三个静态 Dock，默认左树、右上表、右下详情。主窗 ADS 仍仅管理原工作区与仿真 Dock；不混用 QMainWindow Dock。工作台布局使用 QSettings 的 `SclWorkspace/Layout` 与 `LayoutSha256`，ADS 内部布局版本为 1；校验失败恢复默认，不持久化文档与 NodeId。
- 工作台退出前保存内部布局；析构中先销毁内部 ADS，确保浮动窗口及时释放。工作台隐藏时调用 ADS 的 `hideManagerAndFloatingWidgets()`，再次显示时恢复浮动窗。主窗原布局的版本、摘要和旧版兼容规则不变。
- `SclBrowseIndex::BuildScopes` 在应用服务后台分析之后、快照发布之前构造按 IED 的分类原始行映射。通信归属扩展至标准 Communication/SubNetwork 下的 ConnectedAP 后代；只绑定非空且唯一的 IED 名称。SubNetwork 本身、未知及歧义名称保留在工程范围。
- 类型归属从 IED 的唯一解析 LogicalNodeType/MemberType 引用开始，按模板根遍历类型引用闭包，保留共享定义并防止循环遍历；歧义、未解析及受限引用不作为已证实使用。当前 IED 的对象和问题可以包含其使用的共享模板内容；全部模板入口仍可查看其他定义。
- GUI 分类模型通过不可变快照中的行映射读取数据，NodeId、报告及问题原始序号不重编号。树选、表选和显式引用跳转进入目标 IED；共享定义保留当前 IED。Tab 在同一范围内记忆选择；数据集变化清除旧成员页记忆。筛选遮挡与目标位于 IED 范围之外使用不同提示和恢复操作。
- 搜索的全局模式明确搜索整个工程；当前表格模式向后台传递 `browseIed`、数据集和模板范围。范围变化取消旧任务，既有会话独立取消标记继续阻止旧批次和旧完成事件交付。
- 自建 `IedBrowsing.scd` 包含两个业务 IED、空 IED、共享及未使用模板、通信与跨 IED ExtRef。UI 回归另构造重名 IED 和歧义类型样本，验证保守归属及取消。

本轮使用独立 `build/windows-ui-debug/`（UCRT64 / Debug），避免覆盖用户正在运行的 `build/windows-ucrt64-debug/bin/IEC61850Simulator.exe`。常规 CTest、清洁 PATH 的离屏 UI 测试与截图检查记录于任务文档；实体桌面拖动、跨屏 DPI 和真实大型 SCD 的同机性能对比尚待验收，不以自建样本通过替代。

后续成员页修复：成员作用域从详情渲染移至节点选择入口；仅当前数据集或 FCDA 保留成员，其他节点明确清空。成员范围变化取消旧表格筛选，历史按原节点和数据集恢复。业务 Tab 依据未应用文本筛选的当前范围内容数隐藏，当前页被隐藏时在导航抑制保护下返回概览；不会自动选择其他业务节点。文本筛选零命中时保留 Tab，搜索结果入口保持可见。

`SclMemberScopeClearing` 覆盖成员清空、Tab 隐藏恢复、历史与旧筛选取消，支持 `IEC61850_MEMBER_TEST_SCL` 指定本地只读验收文件。2026-11-12 已用用户提供的 9,061,162 字节 SCD 验证（146,480 节点、24 个 IED），原文件 SHA-256 前后一致，未复制到仓库或上传；这次针对性回归不替代 Task3 性能验收。

## 18. IED 信号与通信查阅（Task4，2026-11-12）

[Task4](Tasks/Task4.md) 接入以 IED 为中心的概览、信号查阅、GOOSE、SV 和文件检查入口。现有技术表格保留为高级视图。选中信号后按“是什么、如何使用、谁声明接收、文件依据”组织详情，并复用现有原文 Dock。

Qt Core 的 `SclSignalCatalog` 从 LN 实例和共享类型路径构建目录。`SclTaskIndex` 在加载线程生成 IED 行映射、用法、通信端点和接收证据。`SclTaskBrowser` 用独立取消标记提交筛选和详情任务，并在快照和请求均匹配时更新模型。全工程搜索交付每批最多 4,096 行，队列最多 16,384 行。

本次指定 D 盘真实文件可读，50,418,958 字节；本地只读 XML 统计为 104 个 IED、1,036 个数据集、687 个报告控制块、205 个 GSE 控制块和 32 个 SV 控制块，3,194 条 ExtRef 均无 serviceType。读取前后 SHA-256 相同，完整指纹及统计边界见 Task4。它与第 17 节的 9,061,162 字节验收文件不同；本次统计不代表执行了产品解析、语义校验或性能回归。

T4.0 先核对构建、规则和真实交互基线，T4.1 验证 Widgets 原型，再分阶段接入业务索引、工作台、检查说明及视觉验收。完整 XSD 仍由 Task1 P7 交付，Task3 卡顿问题仍需实测归因。用户本轮指定独立依赖程序在 `E:/Code/IEC61850Simulator/tools/` 管理，该目录本次不可访问；本期不新增独立程序、不改变现有 Redis 与部署配置。库源码仍在 D 盘仓库 `third_party/`。本轮未引入依赖，第三方记录无需新增条目。

[T4.0 阶段记录](Tasks/Task4T4.0.md) 使用 `D:/3Document/` 中同指纹的真实 SCD，记录产品解析、Windows 原生绘制和分段计时。常规 CTest 使用自建样本。真实文件只用于显式本地运行 `SclNativeTiming`、`SclTaskLocal` 和 `SclLocalCycles`。

## 19. 双向虚端子关系查阅（2026-11-13，T4.6）

[Task4 第 12 节](Tasks/Task4.md) 将收发关系从纯文本详情提升为独立任务页。`SclTaskIndex` 保留明确控制块绑定，另建 FCDA–ExtRef 成员候选及反向索引；没有源控制块字段的输入可以显示候选，不能升级为明确订阅。按唯一 LN 实例、对象/属性和 FC 匹配；多候选、重复 FCDA、同一成员多个内部地址分别保留，数组选择未知时不建立映射。

应用服务 `SclConnections` 生成同快照的方向/对端/发布流关系与分页成员投影。`SclConnectionView` 在工作台中央任务页使用树、可点击路径、成员表、详情和 `QGraphicsView`，不增加新的 ADS Dock 或 QML/Web 依赖。图只显示当前成员的局部三段链，收端候选边用虚线。GOOSE/SV 原表同步增加通信端点列，接收页可发现有成员证据的候选。

GUI 只消费后台完整结果，查询与成员选择分别用独立取消标记核验请求和快照；树条目最多 512 个、成员页最多 200 行，原始序号与覆盖提示保留。原文跳转复用已有工作台历史，返回时恢复范围、关系身份、服务/筛选及成员页。静态 ADS 布局仍为版本 2；修正新页面的最小尺寸提示，避免影响旧布局收起详情。

本地只读验收使用 `D:/1Document/自动配置/20260920/自动测试/公司测试工程/实验室20190101.scd`：ML2201B→PL2201B 的 SV APPID 400B 对应 14 条候选映射，IL2201B→PL2201B 的 GOOSE APPID 0132 对应 5 条候选映射；PL2201B 自身 APPID 0131 的 19 个发送成员保留，文件未见其接收声明。它们没有源控制块绑定字段，不作为确认现场接收的证据。构建、测试、散列、截图与未验收范围见 [T4.6](Tasks/Task4T4.6.md)。本轮未增加第三方库/图标资产，不改 Redis 或独立工具迁移。

## 20. 表格可读性与统一详情规划（Task5，2026-11-13）

[Task5](Tasks/Task5.md) 基于用户截图和现有实现，规划拆分双击复制与原文导航、完整单元格换行、共享描述来源、统一工作对象详情和字段级原文入口。[T5.0 基线记录](Tasks/Task5T5.0.md) 汇总独立构建、原生信号复测和交互契约。[T5.1](Tasks/Task5T5.1.md) 记录共享描述投影、原文跳转和回归结果。[T5.2](Tasks/Task5T5.2.md) 记录两张试点表的交互、测高与性能。[T5.3](Tasks/Task5T5.3.md) 记录信号详情迁移、筛选和原文历史验证。[T5.4](Tasks/Task5T5.4.md) 记录发布流成员、端点和采样参数。[T5.5](Tasks/Task5T5.5.md) 记录有类型关系图及只读验证。[T5.6](Tasks/Task5T5.6.md) 汇总大表、原生窗口、加载和待验收项。

已观察到中央纯文本说明与底部结构详情的对象归属不明确；截图不足以证明异步过期，T5.0 需先复现并核对选择身份。现有任务描述读取依赖首次 FCDA 使用，GOOSE/SV 成员详情缺少统一的目标描述。方案将实例 dU、实例/模板 desc、属性说明与术语释义分开，由后台同快照投影供多页复用，GUI 不遍历 XML。

换行需同时处理上游字符串截取、delegate 测高、实际行高、缓存和滚动锚点，避免为大表全量测量。结构化详情替代 text + 扁平 evidence 作为主要契约；工作对象与原文查看对象分别标识，复用现有 ADS inspector，不增加重复说明 Dock。

图分析先复用 Task4 邻接与成员索引形成有类型的多重图，采用有界遍历与分层展示。QtNodes 可作为只读绘图适配器在 T5.5 比较验证，不能代替 SCL 解析、描述或绑定证据。此次仅查阅其官方文档、构建配置与许可证，没有新增第三方组件，因此依赖记录不变。指定 SCD 本地字段检查前后指纹一致；细节与分阶段门槛见 Task5。

## 21. MMS 离线查阅方案（Task6，2026-11-19）

[Task6](Tasks/Task6.md) 规划 MMS 离线查阅；[T6.0](Tasks/Task6T6.0.md) 已完成基线与保守语义契约，后续业务页面尚未实施。源码核对确认 `SclReferenceResolver` 已解析 ReportControl 到数据集的引用、原始 rptID 和部分 MMS 映射，高级视图也已有报告表；本任务补齐报告参数、版本化预期实例、客户端声明、连接配置和未入数据集信号地址查询。不能将当前定义层映射称为设备实际 RCB 实例。

信息结构从并行技术 Tab 转为按任务逐级查阅：装置 → MMS 报告 → 数据集成员 → 信号与原文；信号地址、连接配置、检查及高级视图保留独立入口。复用现有中央工作区、独立 ADS 管理器、统一详情、描述投影及快照来源。任务路线、筛选、历史和局部图均按原始对象身份恢复，新 MMS 表执行完整单元格复制与显式原文导航。

建议纯 Qt Core 的 MMS 投影与应用服务后台查询分层；原始 rptID、定义/预期实例、MMS 变量 Domain/Item、数据集命名变量列表与在线字段分别建模。indexed/RptEnabled/ClientLN 的推导需先确认版本，非索引 URCB 的关联语境不能省略；ClientLN、Report ExtRef、Association 和成员候选不混为在线订阅证据。能力声明与工程配置分开，GUI 不遍历 XML，不阻塞解析/搜索；结果交付核验快照、请求代次与范围。

实施顺序为 T6.0 基线与语义、T6.1 原型、T6.2 领域投影/检查、T6.3 后台查询、T6.4 工作台集成、T6.5 综合验收，逐阶段通过后推进。Task5T5.6 加载增量超预算及人工走查未完成等结论保留，不把前序任务记为全部通过。完整 XSD 仍由 Task1 P7 交付，在线 MMS 与抓包另立任务。

方案编写时 E 盘路径不可访问；用户随后明确修订样本为 `D:/1Document/自动配置/电校scd/湖北武汉220kV电校培训变20261021.scd`，独立程序目录为 `D:/Code/IEC61850Simulator/tools/`。本阶段已使用该文件只读解析与测量，未改动现有 Redis 迁移或运行配置。新增本地汇总脚本、合成 MMS 样本及显式本地基线入口；清洁 PATH 初跑暴露根目录 UI 测试未找到 bin/platforms 插件，CMake 已指定测试插件路径和超时，复测 9/9 通过。没有新增第三方依赖/图标，依赖记录无新增条目。

真实样本为 50,418,958 字节，读取前后指纹一致；104 个 IED、687 个报告定义、1,036 个数据集、42,688 个 FCDA。根标准版本字段缺失，全部报告缺 indexed，ClientLN/Association 均为零；RptEnabled/max 的声明合计 10,724 不是已确认的运行实例数。三轮新 MMS 基线通过现有高级报告/成员/原文路径测量，保持未实现实例推导与客户端业务的边界，完整数据和复测命令见阶段记录。Task5 历史性能失败与人工验收项不由此次基线覆盖。

## 22. MMS 合成交互原型（T6.1，2026-11-19）

[T6.1](Tasks/Task6T6.1.md) 已完成 tests/prototypes 中的独立 QMainWindow + ADS 原型，显式启用 IEC61850_BUILD_MMS_PROTOTYPE 后构建 MmsInteractionPrototype/MmsPrototypeTest。默认 OFF 已用独立配置验证，不向正式程序注入模拟页面或数据，不使用真实 SCL、协议客户端、Redis 或用户 QSettings。

合成不可变快照经 MmsPrototypeSession ViewModel 提供原值、来源和路线；MmsPrototypeWindow 统一任务、中央列表及详情 Dock，复用 SclTableInteraction。报告与数据集成员分别标识，工作对象和字段原文上下文分开。选择与历史使用快照/范围/原始记录/父对象/字段身份，滚动锚点使用顶部记录及行内偏移；过滤遮挡保留详情并清除旧行高亮。

四条路径、空/未知/错误、未入数据集信号、客户端反查、完整值复制、原文与返回已验证。原生 100%/150%/200% 测试均通过；200% 桌面约束下曾出现列表只剩表头，现按 ADS 实际剩余高度安排上下 Dock，并断言列表/字段/原文锚点可见。清洁 PATH 完整 CTest 10/10；最后原文锚点调整后补跑受影响原型测试及原生矩阵。截图和日志位于 build/task6-t61/artifacts，预览 EXE 位于该构建目录 bin。

T6.1 原型中的地址、预期实例和问题均为合成预置，不作为解析实现；领域层进展见下一节 T6.2。当时 T6.3 后台查询和 T6.4 正式集成尚未实施；本机最新状态见第 24 节。原型未替代后续用户走查与真实工程性能回归。未新增库/图标资产，不改 Redis 迁移及运行配置，第三方记录不变。

## 23. MMS 领域投影与增量检查（T6.2，2026-11-19）

[T6.2](Tasks/Task6T6.2.md) 新增 SclMmsProjection，作为 SclAnalysis 的纯 Qt Core 模块消费已有 ReferenceAnalysis，不改生产会话流水线与正式 UI。MmsProjection 持有同快照文档、原文、指纹及 mms-0.1 规则身份；报告定义、预期实例、ClientLN/Association/ReportExtRef、AP 访问路径、ConnectedAP/Address/P 与 Services 各自分型。原始属性、有效词法值、派生映射、限制及原文证据分开；基础引用诊断不重复。

实例命名仅启用 T6.0 已确认的显式 2007/B/4 索引子集；未知版本及缺省、非索引/关联专用情况不生成确定地址。原始 rptID 的缺失/空/自定义分开，自定义不追加序号；ClientLN 顺序不重排，实例位置与目标解析状态独立。ServerAt 多访问路径共享模型并保留独立端点，域名及作用域歧义不能选择首项；数据集成员只保留共享节点与原始出现次数。

增量规则和覆盖列于 [SclRules](Tasks/SclRules.md)。显式词法/范围、客户端、ServerAt、IPv4 及有限疑似重复检查已实现；能力的版本适用性/优先级/配置兼容性、默认 RptID、复杂关联、其他服务、IPv6/OSI 值域与 XSD 均保留未实现。诊断不是在线状态或完整性证明。全局工作记录预算失败不交付部分投影；ServerAt 分支超限可见，长循环支持取消；LD 域索引避免逐报告扫描全 Server。

独立 Debug、清洁 PATH 完整 CTest 11/11（含原型）。指定真实文件只读指纹一致，687 个报告定义、687 个报告数据集及 29,189 次成员出现、216 条 AP 访问路径、182 个端点、102 组 Services；未知版本下 0 个确定实例、0 个明确客户端。123 条增量 ENG004 是同服务器重复非空原始 rptID 的工程提示，不能据此称设备出错。独立 Core 一轮新投影约 300 ms，尚不是 GUI/峰值内存验收。上述为另一设备的 T6.2 记录；本机后台进展见下一节。Task3、Task5T5.6 和 P7 的边界不变。本阶段未新增依赖/图标，不改 Redis 工具与配置。

## 24. MMS 后台查询与按需地址（T6.3，2026-11-19）

[T6.3](Tasks/Task6T6.3.md) 已在 SclAnalysisService 后台把 MmsProjection / SclMmsIndex 接入同一不可变快照。增量诊断仍以 mms-0.1 独立保存，统一检查页和导出在 T6.4 接入。SclMmsQuery 提供报告/实例/共享成员分页、客户端/信号反查、IED/AP/Server 范围、连接/Services、搜索与局部图；未入数据集对象从既有 SignalCatalog 和类型引用按需展开 DA/BDA，描述及可信原文位置复用现有投影。原始 rptID、定义/实例、Domain/Item 和数据集列表名继续分开。

SclMmsQuerySession 每个消费者独立创建，在事件循环线程管理最多一个工作任务与最新待处理请求；SetContext 切快照/范围，隐藏或关闭 Cancel。交付核验原快照对象、范围、独立请求代次；完整值不经过显示截断。单页最多 200 行、图最多 128 节点/256 边、查询最多 100,000 工作单元，受限结果 total 是下界，不能当成完整搜索；应缩小范围。IED 查询复用后台 signalsByIed / iedOwners，GUI 不做全量筛选或地址展开。

本机独立 build/task6-t63，Debug / GCC 16.2.0 / Qt 6.11.1 / CMake 4.4.2 / Ninja 1.13.2，清洁 PATH 完整 CTest 12/12。新测试覆盖快照/取消/过期结果、独立会话、范围/ServerAt、253 成员分页、长值/中文原文、未入数据集地址、重复名/类型/FC、结构/数组/alternate access、反查/搜索/图及预算。正式 MMS 页面尚未接入，UI 行为及综合性能分别留给 T6.4/T6.5。

本轮用户指定样本改为 D:/3Document/实验室20190101.scd，9,061,162 字节，SHA-256 为 1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe；三轮只读查询通过。24 个 IED、6,772 个 FCDA、114 个报告、0 个确定预期实例/客户端声明；全工程搜索预算限制明确，按 IED 查询完成。该文件和机器与 T6.0–T6.2 不同，不直接计算增量性能。具体数据/命令/失败修正见阶段记录；没有上传或复制样本，没有新增依赖/图标，不改 Redis 迁移与运行配置。

## 25. MMS 工作台与综合验收（T6.4/T6.5，2026-11-19）

[T6.4](Tasks/Task6T6.4.md) 已把 SclMmsView 接入既有中央区、任务/XML 导航和 inspector Dock。SclMmsPresentation 在应用服务后台构建有界表格及字段投影；完整值复制、原文所在元素、报告/成员/属性、客户端方向、全工程 MMS 搜索、历史和高级技术表使用同一快照/原始身份。候选、数组、预期实例与离线状态继续分型。基础及 MMS 检查/导出保留 0.2 / mms-0.1 和覆盖状态，CSV 仍防公式执行；未新增持久化 Dock，ADS 内部版本仍为 2。

[T6.5](Tasks/Task6T6.5.md) 使用独立 build/task6-t65 Debug 构建，清洁 PATH CTest 13/13，正式查询路径覆盖 1千/5万/50万对象目录的有界分页、完整值、顶部记录恢复和预算提示。原生 100%/150%/200%、620×560 窄窗、受桌面限制的宽窗、模拟暗色/高对比通过。实际系统主题、实体跨屏及三名初学者未验收；[走查记录表](Tasks/Task6UserWalkthrough.md) 不预填结果。

指定实验室 SCD 十轮打开/查阅/原文往返/关闭通过，文件指纹不变，每轮快照释放；报告与成员等聚合数、Ready/峰值/导航/详情/复制/GUI 交付和测高在阶段记录及忽略的日志中分别列明。冻结 T6.3 EXE 提供同机同文件增量参照，不能代替另一设备的 T6.0 +15% 门槛。本期整体验收尚未全部通过，Task3、Task5T5.6 及 P7 的边界不变；没有新增第三方依赖、在线协议或 Redis 配置改动。

## 26. MMS 返回导航与高级视图关系展示（Task7，2026-11-20）

[Task7](Tasks/Task7.md) 的 [T7.0](Tasks/Task7T7.0.md) 基线门槛通过，[T7.1](Tasks/Task7T7.1.md) 功能回归通过，最终三对性能有 4 条路径超过 +15%。T7.1 的 MMS 页内入口、业务上一级和上下文恢复共用工作台统一历史。

MMS 页内后退/前进调用统一命令，上一级及路径由当前业务父链提供；扩展现有 Location，保留共享数据集的来源报告、成员原始身份、字段、筛选和滚动锚点。高级视图以数据集→成员树表呈现包含关系，用独立关系摘要表达报告/GOOSE/SV 使用、成员目标及模板复用。新增层级查询复用快照和解析索引，在后台分页、定位及反查；GUI 只读取有界结果，异步交付核验快照、范围和独立请求身份。复用现有 Dock，预期不改变 ADS 内部布局版本 2。

本任务使用武汉培训变 SCD：`D:/1Document/自动配置/电校scd/湖北武汉220kV电校培训变20261021.scd`，T7.0 指纹前后一致；104 个 IED、687 报告、1,036 数据集，未知标准版本下仍为 0 个确定实例/客户端声明。Qt 6.12.0 / GCC 16.2.0 / CMake 4.4.5 的独立 Debug、清洁 PATH 13/13 CTest 通过；新增测试专用导航探针及自建样本/清单，产品源码与 EXE 未变。主链三轮 Ready 中位数 8,397 ms、峰值工作集 524,091,392 B，返回 P95 均小于 40 ms；高级路径及原始数据单列，冻结程序/运行库/源码哈希在 `build/task7-t70/frozen-baseline/`。独立鼠标检查被工具审批拒绝，未执行、未计人工通过，真实跨屏/主题/初学者仍待后续验收。

Task6 实验室样本、工具链及历史结果不改写，不跨样本/设备混算；Task3、Task5T5.6、Task6T6.5 与 P7 的边界保留。当前没有下载图标或新增第三方依赖；独立程序仍归 tools/，不改 Redis 迁移与运行配置。

T7.1 的 Location 扩展同快照业务父链、搜索来源、字段与列表原始身份、IED/页码/筛选、滚动锚点及详情显隐；新增 SclMmsNavigation 负责路径与规范父级。成员/报告精确定位在现有后台查询内完成；直接数据集查询不猜报告，索引受限时只显示声明。页内历史与任务/高级切换使用统一事务，选择/筛选/分页更新当前位置，关闭可释放旧快照。新原生可见性断言覆盖全部祖先裁剪范围，短窗调整默认上下区尺寸而不增加 Dock 或改变布局版本。最终 Debug 清洁 PATH CTest 13/13（29.44 s）及五档原生窗口/DPI 导航通过；旧新配对、失败修正与性能结论详见 T7.1。

[T7.2](Tasks/Task7T7.2.md) 在 `SclApplication` 提供 `SclHierarchyQuerySession`，复用分类行、数据集成员范围及引用正反向索引。查询范围使用 XML 所属 IED/AP/Server，列表和成员按原声明顺序，成员定位按快照内 NodeId，引用目标保留 DO/DA、FC 及数组语境。独立会话校验快照、代次和范围。范围总量与筛选命中分列，受限结果给出已观察下界。

[T7.3](Tasks/Task7T7.3.md) 将后台结果接入高级 `SclDataSetView`，支持声明顺序和路径排序、200 行父项分页、FCDA 子页、平面切换及使用方查阅。工作台历史按数据集和成员 NodeId 恢复页、筛选、展开与滚动锚点，树表和成员专页共用完整值及可见行按需测高交互。高级 Tab 显隐继续以未应用文本筛选的范围内容为准，工作台 ADS 布局版本仍为 2。

[T7.4](Tasks/Task7T7.4.md) 统一报告、GOOSE/SV、数据集、成员、对象和模板的关系语义。使用方对话框和关系检查器分别按原控制块、引用记录及候选 NodeId 恢复。新增关系帮助与 Qt 标准图标，沿用本地拓扑资源。

[T7.5](Tasks/Task7T7.5.md) 在本机 Debug 构建验收三档原生缩放、短窄窗及模拟调色板，沿用 `D:/3Document/湖北武汉220kV电校培训变20261021.scd` 本地只读核对。原生树表首批及后续批端到端 P95 分别为 27.173 ms 和 27.328 ms。T7.0 冻结构建同机对照、系统主题、实体跨屏与三名初学者仍待证据。

## 27. MMS 信号查阅与表格引用复制（Task8，2026-11-21）

[T8.0](Tasks/Task8T8.0.md) 在 `build/task8-t80` 复现按 IED 进入现有 MMS 信号地址和属性原文的路径。合成样本 `Task8Voltage.scd` 覆盖幅值、相位、同名跨 IED、未入数据集、缺相位和独立定值。记录当前 SCL 各表格提供方与菜单，原生 Qt 验证 MMS 属性表和高级 FCDA 树表。后续扩展按 [Task8](Tasks/Task8.md) 各阶段执行。

[T8.1](Tasks/Task8T8.1.md) 在 `build/task8-t81` 增加后端 `Attributes` 和 `AttributeReports` 查询。直接状态与报告证据分开携带，类型化引用保留来源节点和完整值，读取原 FCDA 标签时使用同快照原文。列表和详情使用独立 `SclMmsQuerySession`。

[T8.2](Tasks/Task8T8.2.md) 将范围筛选、报告使用、原文和高级视图跳转接到现有 MMS 工作台。专项为 `SclMmsAttributeWorkflow`，短窄窗沿用 `IEC61850_MMS_WIDTH`、`IEC61850_MMS_HEIGHT`。表格选择、滚动位置和 IED 范围走现有统一历史。

[T8.3](Tasks/Task8T8.3.md) 的 `SclReferenceValues` 按原始记录投影类型化引用，`SclReferenceMenu` 将后台结果接入 `SclTableInteraction`。复制动作按命中行和视图代次校验。专项 CTest 为 `SclReferenceMenus`。

[T8.4](Tasks/Task8T8.4.md) 在独立 Debug 目录 `build/task8-t84` 完成离线集成走查。真实样本使用原生 Qt 的 `MainWindowBaselineTest.exe SclTask8LocalAcceptance` 并显式传入 `IEC61850_LOCAL_SCL`。可重复检查相位属性与报告对象级成员的跨视图复制、作用域恢复、原文和读前后文件指纹。常规 CTest 继续使用合成样本。

## 28. 引用组成与原文溯源（Task9，2026-11-22）

[T9.0](Tasks/Task9T9.0.md) 冻结 Task8 菜单矩阵和证据基线。[T9.1](Tasks/Task9T9.1.md) 复用 `SclSnapshot`、FCDA 与 ExtRef 解析轨迹、MMS 投影和 `SourceIndex`，逐层交付组成片段及原文依据。复制仍按值去重，溯源保留不同的声明身份。

[T9.2](Tasks/Task9T9.2.md) 在 MMS 属性表和高级 FCDA 树表试点。Qt Graphics View 和证据树共用有界结果，查阅页与工作台历史绑定，显式原文动作复用原 Dock。业务表格由统一的 `SclReferenceMenu` 入口提供剩余可溯源分组。

[T9.3](Tasks/Task9T9.3.md) 记录清洁 PATH CTest 17/17、原生正常窗/短窄窗回归和指定 SCD 的原生走查。中央 Dock 使用表格和节点页自身的滚动区域，保留版本 2 布局。真实文件读前后指纹一致，关闭时释放快照。初学者独立试用待执行。

## 29. 对象来源与 MMS 地址解释规划（Task10，2026-11-25）

[Task10](Tasks/Task10.md) 已完成设计方案，[T10.0](Tasks/Task10T10.0.md) 已完成独立 Debug 基线冻结，[T10.1](Tasks/Task10T10.1.md) 后端门槛通过，[T10.2](Tasks/Task10T10.2.md) 接入任务页，[T10.3](Tasks/Task10T10.3.md) 接入高级视图与跨入口恢复；[T10.4](Tasks/Task10T10.4.md) 接入离线校核与定位，T10.5 尚未实施。另一设备的冻结工具链为 Qt 6.12.0 / GCC 16.2.0，T10.0 原有清洁 PATH CTest 16/16 通过；两个指定文件各 10 轮原生程序驱动核对，文件指纹不变，T10.0 未修改产品逻辑。

规划复用 `SclSignalCatalog` 的 CDC/实例绑定、`SclMmsQuery` 的唯一类型路径与报告覆盖匹配、`SclReferenceTrace` 的组成证据及 `SourceIndex`。补充独立的数据集反查，覆盖无报告、GOOSE/SV 数据集；将精确声明、结构/对象覆盖及未引用/未确定状态与地址生成来源分开。负结论受检索范围、未解析声明和资源预算约束。

任务视图优先补来源摘要、DO/DA 路径边界、CDC/基本类型和多输入原文行号；数据集声明、实例配置、类型定义各自定位，缺失实例叶节点时明确回退位置。高级表格复用证据。后续离线校核复用实际解析与正向映射核对，交付分层状态及同快照规范导航目标，不根据名称拼接属性或把有界搜索未命中判为不存在。继续使用 Qt Widgets、现有 ADS Dock 和统一历史，按原布局版本 2 设计，无新增依赖。

实施先在 T10.0 冻结实际行为、支持语法及同机性能；再完成后端证据、任务试点、高级一致性、校核和综合验收。当前依赖目录采用 D 盘工作区的 `third_party/` 与 `tools/`，不修改历史路径记录或迁移 Redis。既有 XSD、性能及人工未通过/待测边界继续保留。

T10.0 的显式本地探针为 `SclTask10Baseline`，常规 CTest 不依赖真实文件；运行与汇总脚本位于 `tests/integration/`。程序、探针与输入清单冻结于 `build/task10-t100/frozen-baseline/`，后续不回编覆盖。正式基线将截图试跑与性能采集分开，每文件 10 个全新进程，Ready 中位数分别为 SCD 1371 ms、ICD 118.5 ms，峰值工作集中位数 192.10 / 126.47 MiB。原文返回后 A 相相角单元格不可见各 10/10 次，独立记为失败；不能用身份恢复的 P95 证明可见导航通过。未复现当前查询生成 `Vol.ang.f`，不预设解析器造出该路径。来源矩阵、完整原始口径和后续输入见阶段记录。

## 30. 共享来源证据与独立数据集关系（T10.1，2026-11-25）

[T10.1](Tasks/Task10T10.1.md) 的 `SclObjectEvidence` 按同快照交付路径分界、CDC/基本类型/有效 FC、原始成员字段、可信行号、实例精确或祖先位置，以及声明/引用解析/类型展开/规则组合的来源。根值复用原完整引用投影，数组组件与 Item 分开，不给目录对象强造标量地址。

`SclMmsQuery` 增加 `ObjectEvidence` 与 `DataSetRelations`，新请求须提供 `identityDocument`；仍用现有独立会话的一任务加最新待处理请求。后台增加已知 LN 的全部 FCDA、Server 内未定位 LN 的失败声明及数据集控制引用索引，复用同一精确/结构/对象匹配函数。无使用方、仅 GOOSE/SV 的数据集不再依赖报告反查。负结论要求范围检索完整且没有相关不确定声明，资源上限与未确定预览单列。

独立 `build/task10-t101` 的清洁 PATH CTest 17/17 通过；新增自建夹具和 10 个领域用例。两个真实文件的新投影已只读核对；与 T10.0 冻结程序每文件/每程序各 10 轮交替，加载、峰值工作集和详情旧路径满足 +15% 增量门槛。源与冻结产物未改写。G5 的几何事件确认返回时前方行从 30 px 测高至 84 px，所选相角行移出视口而顶部锚点保持；修复留在 T10.2。本阶段未改 GUI、ADS 布局或 Redis，也未交付 T10.4 校核器。

## 31. 任务页来源与原文试点（T10.2，2026-11-25）

[T10.2](Tasks/Task10T10.2.md) 在 C 盘本机独立构建 `build/task10-t102/`，使用 Qt 6.11.1 / GCC 16.2.0。T10.0–T10.1 的 D 盘工作区、旧样本路径及 Qt 6.12.0 记录保持历史含义；当前样本为 D:/3Document 下的指定 SCD 和 ICD。本机重建未改动的 T10.1 程序作为增量参照，不代替原冻结基线。

`SclMmsPresentation` 在后台给信号、属性和成员补路径边界、CDC/基本类型、原始字段与多来源标签行号。所选对象详情复用 `SclObjectEvidence`；`SclMmsEvidence` 通过独立查询会话交付数据集精确/结构/DO 覆盖、原始成员和静态使用方，保留无使用方数据集、重复出现、不确定及预算限制。来源成员/报告的数据集语境与显式全部数据集查阅分开，分页及返回继续走统一历史。

详情提供数据集声明、实例配置、类型定义和 Task9 组成图入口。实例缺省时仅定位到同一已证实链的真实祖先，标明停止段和回退原因；规则组合保留多个来源，不伪造完整 Item 所在 XML 行。短窗入口折叠并和字段原文按钮共用一行，未新增持久化 Dock，ADS 布局仍为版本 2。

Location 记录选择/字段离开前是否可见，表格交互在当前模型的可见行测高期间完成必要的可见性校正，保留行内偏移及主动滚离选择的顶部锚点。新增会话随文档上下文切换，关闭后不保留旧快照；旧动作在视图隐藏、选择/范围/快照变化时失效。没有引入固定行高、全表测高或独立历史栈。最终功能、真实文件与性能验证分别见阶段记录；未实施高级一致性与粘贴校核，既有 XSD、人工及性能边界保留。

## 32. 高级视图与全入口一致性（T10.3，2026-11-27）

[T10.3](Tasks/Task10T10.3.md) 使用独立 `build/task10-t103/`，当前工作区/工具链为 D 盘、Qt 6.12.0 / GCC 16.2.0。修改前重建 T10.2 的清洁 PATH CTest 18/18 通过，保留本机参照；T10.0 与 Task7 冻结构建未覆盖。当前两份验收文件为 D:/1Document/SCD 下的原指定样本，T10.2 的 C 盘环境保持历史含义。

高级对象增加 CDC、DOType、DO/DA 边界及状态，FCDA 树表和成员页增加原始字段与成员层级。后台 `SclObjectStructure` 仅索引已证实结构，最多 500,000 条、路径 2,048 字符，单独记录构建时间。实例通过唯一引用链对应模板，无 FC 的实例面对同名不同 FC 声明保留歧义。模板页保留定义身份，不选首个复用实例或生成地址。

`NodeEvidence` 通过独立 `SclMmsQuerySession` 复用对象来源、类型链和实例定位；请求携带文档对象身份，交付核验请求号及节点。高级属性区显示来源与可信标签行号，提供实例/成员/类型原文和到任务页的显式入口；64 个原文入口上限不扩大原查询预算。离线数据集匹配继续复用 T10.1 的 `DataSetRelations`；共用数据集不替换父报告，成员层级不代替属性级覆盖证据。

高级历史保存筛选、全部模板开关、字段列、水平位置及顶部原始节点/行内偏移。后退/前进由后台重放筛选，等待期间清除临时行选择；清除筛选重新定位原身份。任务切高级按 FCDA 或已证实实例祖先定位，返回恢复原属性键。对象/模板与成员树表使用现有完整值复制和可见行测高，显式定位及恢复在同模型代次内保持目标可见，用户输入/隐藏/模型变化取消校正。不新增持久化 Dock，ADS 布局仍为版本 2。

新增领域一致性/歧义用例和独立 `SclAdvancedEvidenceWorkflow`，覆盖普通/短窗、原文与统一历史、筛选后跨视图返回、第 205 个成员、非选中命中行复制、旧动作与文档替换。清洁 PATH、原生 DPI、真实文件及性能的最终实测值见 T10.3 记录。独立人工/初学者及既有未通过项保留，不进入 T10.4。

最终清洁 PATH CTest 19/19 通过，两真实文件普通/短窗及三档合成 DPI 程序驱动通过；冻结 T10.0 与本机修改前 T10.2 各进行十轮交替对照，新程序合计 180/180 次返回可见。冻结对照的 SCD/ICD Ready 中位增加 16.16%/39.05%，增量对照的 SCD Ready P95 增加 22.33%，加载性能仍未通过建议门槛。索引耗时与原始批次分列记录，未冲销 T10.2 首批加载超限或历史人工缺口。

## 33. 对象引用 / MMS Item 离线校核（T10.4，2026-11-27）

[T10.4](Tasks/Task10T10.4.md) 在独立 `build/task10-t104/` 实施，继续使用 D 盘工作区、Qt 6.12.0 / GCC 16.2.0。用户本轮明确执行 T10.4；T10.3 的加载超限与人工缺口继续单列保留，不以新阶段覆盖旧结果。没有新增第三方依赖、网络功能或持久化 Dock，不改 Redis。

工作区「离线校核」页显式选择对象引用或 MMS Domain + Item，保留粘贴原文和解析结果。FC 与 Domain 分栏，可拆分 Domain/Item；无 Domain 时列当前 IED 范围内的 LD 候选，需显式选择，不预选首项。同名 Server/LD、类型及 FC 歧义均保留证据。普通对象路径沿现有解析器的唯一类型引用逐段检查，不用有界属性搜索列表的未命中判断不存在。对象/结构与标量、Item 与 alternate access 组件分别呈现。

`OfflineCheck` 在独立 `SclMmsQuerySession` 后台执行，复用 `Addresses`、普通地址组合、`ProjectSclObjectEvidence`、`DataSetRelations` 及 FCDA 匹配。格式、模型、映射、数据集与在线/标准覆盖分层交付；逐段声明、最后确认的实际类型、CDC/基本类型与来源都绑定同快照。对象级 FC 通过实际 SDO 类型链检查，定义不完整时不作否定。缺上下文、未知语法/版本、歧义或资源受限不宣告通过；控制块、数据集 NamedVariableList 及 rptID 提示既有任务入口。在线、完整 XSD/CDC 不属于结论。

输入、源位置、结果及滚动位置纳入工作台统一历史。唯一目标携带规范对象/属性键、FC、数组与完整范围，复用 MMS 后台定位及可见性恢复；无数据集属性仍可定位，共用数据集不构造父报告。失败入口仅查看最后确认对象/原文。编辑输入、换范围/文档、隐藏/关闭取消独立请求，旧原文链接还校验页面代次；关闭清空上下文以释放快照。

校核全程共用 100,000 工作单元，输入 4,096 字符、Domain 256 字符、范围、FC 与类型候选各 64 项；数据集仍为 200 行/页、512 使用方等既有预算。普通单维数组沿用现有显式选择和 alternate access 规则；多维/未知表示不补造 Item。每次结果记录后台耗时与工作单元，新路径没有旧基线，不伪造同比。合成、原生窗口/真实文件和性能实测见阶段记录；独立人工、初学者及 T10.5 综合验收保持待测。

## 34. 综合回归与初学者验收（T10.5，2026-11-29）

[T10.5](Tasks/Task10T10.5.md) 按用户指令在本机 C 盘工作区、Qt 6.11.1 / GCC 16.2.0 执行，独立目录为 `build/task10-t105/`。两份只读样本恢复为 D:/3Document 下的指定 SCD/ICD。另一设备 T10.3/T10.4 的 D 盘及 Qt 6.12.0 记录保留，原 T10.0 冻结可执行文件不在本机，T10.2 本机程序只作增量参照，不代替严格冻结门槛。未新增依赖、持久化 Dock、协议连接或生产规则，不改 Redis。

新增原生综合验收脚本和日志汇总器，串行覆盖来源/高级/校核三套工作流、普通与短窗、三档缩放，以及两文件各十轮后台校核观测。后台耗时和工作预算按窗口分组，不等同端到端导航 P95；已有路径继续使用原十轮交替脚本，保留文件与程序指纹、全部原始轮次。新增显式合成样本桌面宿主，隔离 QSettings，正常 CTest 不进入交互等待。

验收过程中将 MV 样本断言开关改为仅显式 `1` 启用，避免空环境值误触发 SCD 的 ICD-only 场景；来源工作流在触发菜单前明确等待详情实际可见且启用，保留原快照/身份检查与超时。首轮/复核失败日志分别保留，不删除记录，不放宽原 MainWindow CTest 超时。

用户已确认本轮无人参与初学者独立试用，新增 [走查表](Tasks/Task10UserWalkthrough.md) 保留四项任务、无需提示/需要提示/未完成与误解记录。自动化、桌面工具驱动、真实文件和独立人工分列，最后结果见阶段记录；加载性能历史、严格原冻结对照、实体跨屏/实际高对比主题及既有 XSD/在线边界继续保留，不标 Task10 整体通过。

最终清洁 PATH Debug CTest 21/21、三档合成缩放、两真实文件来源/高级普通短窗及各十轮离线校核通过，共 25 个原生验收进程；后台成功请求按窗口分别汇总，工作预算 SCD 2607、ICD 953。与本机 T10.2 各十轮旧路径对照，90/90 返回可见；加载中位增量 +16.86%/+27.14%，仍超建议门槛。结构索引耗时与工作集另列，未替代 Task3 或原冻结对照。测量和最终探针指纹一致，原失败日志保留。桌面工具成功观察初始报告页后，用户按物理 Esc 中断，未完成后续鼠标/键盘检查；没有自动重试或记为人工通过。

## 30. 信号单位与受控文件修订（Task11，2026-11-29）

[Task11](Tasks/Task11.md) 的 [T11.0](Tasks/Task11T11.0.md) 已完成本机基线和 unit-0.1 冻结，[T11.1](Tasks/Task11T11.1.md) 完成后台单位证据与有界查询。当前环境为 C 盘工作区与 `C:/msys64/ucrt64.exe`；依赖及工具保持当前 `third_party/`、`tools/` 原位，不改 Redis。指定 `D:/3Document/实验室20190101.scd` 只读核对前后 SHA-256 相同：1,603 个 SIUnit 实例中 1,071 个无 Val，1,475 个 multiplier 实例中 1,388 个无 Val，同时存在符号和数字写法；结构统计不代表全工程语义通过。

T11.1 新增 `SclUnitRules`、`SclUnitEvidence`、`SclUnitQuerySession`，复用 `SclObjectEvidence`、实际类型引用、实例定位和 `SourceIndex`；将原始 literal/数字 ord、实例/模板/默认规则、指数/精确因子、适用数值与最终表达分别保存。幅值与相角分开，不将 multiplier 与 scaleFactor/offset 或 CT/PT 变比混同。[T11.2](Tasks/Task11T11.2.md) 已用 `SclUnitPresentation` 接入列表、统一详情、复制和组成图，并替换原有部分测量对象的 SIUnit 原值显示；原文及返回继续复用现有 Dock 和历史。

编辑由独立 `SclEditSession` 管理原始快照、命令、撤销/重做、editRevision、候选分析和受控输出。[T11.3](Tasks/Task11T11.3.md) 已在默认关闭的 `SclUnitEditPrototype` 实现并验证支持子集，[T11.4](Tasks/Task11T11.4.md) 将同一引擎接入独立中央修订页。首版只替换已存在且许可明确的唯一实例普通文本 Val，限定 UTF-8 字节补丁；其余字节保持原样。现有 SourceIndex 的开始标签位置不等于可写区间，受限词法扫描进一步核验，不能直接用解析后 text 回写。版本/工程权限、影响完整性、源指纹、补丁、候选语义和原子另存共同构成写入门槛，原文件保持只读。

本地修订提案与修订 SCL 副本分开。valKind 的 RO/Set 不能替代 valImport 及匹配版本的工程能力；指定文件目前不具备已核实的写入许可，真实验收覆盖查阅/提案/阻断，写入使用明确可改的合成文件。未知或禁止时不通过修改权限字段绕过。模板修改、缺失节点补建、数值自动换算、数据集增删和装置读取均另行交付；完整 XSD、厂商导入、在线一致性及历史性能/人工缺口继续分列。没有新增依赖，T11.4 正式修订页见下节，T11.5 综合门槛仍待执行。

T11.1 不修改初始分析流水线或 GUI。单位查询与目标解析共享 100,000 工作预算，按原始对象/属性或节点身份交付，最多 200 行、64 候选、32 层/2,048 字符路径；适用字段映射单列完整性。Session 在事件循环线程管理一个后台任务及一个最新请求，结果核验快照、范围和代次，隐藏取消、关闭清空上下文。成员原始序号、数组及来源报告分别保留，报告必须经实际数据集引用确认。

T11.1 最终 Debug 清洁 PATH CTest 22/22、指定 SCD 十轮单位查询通过，后台 P95 1115 μs/235 工作单元。最终程序与 T11.0 冻结程序各十轮交替，80/80 返回身份正确且单元格可见；Ready 中位 -1.43%、峰值工作集中位 +0.053%、可见返回 P95 -4.94%，已测增量通过建议门槛。63 项冻结产物指纹一致，真实文件未改。首批 MainWindow 30 秒超时、原生停留/Qt 字体与堆调用栈，以及测试超时包装隐藏窗口失败均保留；未修改系统模块，最终产物整批复核通过，没有放宽 CTest。高级路径无独立计时、人工/初学者未验收，不冲销历史缺口。上述是 T11.1 阶段记录；后续只读 UI 与隔离原型见 T11.2/T11.3。

T11.2 增加应用层单位显示 DTO 与 `SclUnitButton`。MMS 页/高级成员在后台生成有界单位摘要；信号目录按可见行延迟 80 ms 查询，单批最多 200 行、共享 100,000 工作预算，缓存最多 2,000 个摘要，切范围/快照/模型后拒绝旧批次。DTO 最多 200 字段/64 复制与关系根，MMS 详情总字段最多 256，图含根最多 80 节点；不为 Ready 构建全工程单位证据。原始字段、规则默认、组合值及适用属性分开；没有 Val 不等于空字符串或零倍率。详情、列表引用菜单与 Task9 图根使用同一完整值及字段来源。过期菜单执行校验身份，子菜单关闭/替换时显式释放快照捕获。保留 ADS 版本 2，按实际视口修正高缩放普通窗不足一行的问题。最终 CTest 23/23 与三档原生合成缩放的普通/短窗场景通过，真实样本、可见时间和同机对照详见 T11.2 记录；程序驱动不作为独立人工通过。

T11.2 最终指定文件十轮原生只读走查的普通/短窗共 20/20 闭环通过；单位详情/组成根值/目录摘要的普通窗 P95 为 81.59/89.55/399.14 ms，首次 UI 观测值与后台指标分列。与 T11.0 冻结程序各十轮交替，两程序合计 80/80 返回实际可见；Ready 中位 -1.295%、峰值工作集中位 +0.399%、返回可见 P95 -0.590%，已测增量满足建议 +15%。最终 64 项产物清单和汇总在 `build/task11-t112/`；T11.0 的 63 项及 T11.1 的 64 项指纹无变更。菜单快照释放、按钮零宽和原生 150% 的 2 像素视口失败材料保留；修复后整批重跑通过，不放宽门槛。

## 31. 隔离单位修订原型（T11.3 历史，2026-11-29）

默认 OFF 的 `IEC61850_BUILD_SCL_EDIT_PROTOTYPE` 单独生成 `SclEditPrototypeCore` 和两个原型 EXE；`SclSourcePatch`、`SclEditSession`、`SclUnitEdit`、`SclEditExport` 没有加入正式 SclAnalysis/SclApplication/GUI。CLI 对外部工程只输出 JSON 提案，写出演示限定到 SHA 冻结的自建模型及独立声明的设备约束。正式程序仍只读，不新增 Dock，ADS 版本仍为 2。

原型仅处理显式 2007/B/4、真实 MV/CMV/SAV/ASG 适用分支、唯一实例中的已有普通 UTF-8 Val，单对象一/双字段事务。实际枚举、valImport、设备约束、类型/实例身份、可信字节区间及完整影响必须全部成立；模板、数组、定值组、未知结构/扩展、签名、CDATA/实体/混合内容和受限影响禁止 SCL 输出。词法扫描从 SourceIndex 的原始字节标签核验开始/结束标签及原文本，按 SHA/旧字节保护两个从后往前应用的补丁，修改外字节不重序列化。

editRevision 贯穿历史、后台候选和导出；64 个有界命令历史只保存命令，一个活动任务加一个最新请求，取消/切换/关闭拒绝旧结果。影响和提案重定位共享 100,000 工作预算并检查取消，成员/人工核对/模板上下文最多 200，静态使用方最多 512。候选完整重建现有分析、引用、目录、MMS 和单位，按稳定节点/属性/文本白名单、引用/成员序号/地址及诊断复核。提案/记录分开列原值、来源、枚举 literal/ord、精确指数与因子、组合值和已执行/未执行检查；导入重新核对指纹、完整结构身份和旧值，不信任持久化 NodeId 或字节偏移。

Windows 本地固定 NTFS 物理路径才开放原型原子发布；其他文件系统、重解析/UNC/设备/流/长路径不在验证子集。临时名先独占预留并释放预留对象，QSaveFile 禁止直接写入降级；源文件持有共享只读句柄并重算 SHA，editRevision 租约和提交互斥，最终发布为 Windows no-replace 重命名。即使目标在最后检查后创建也不覆盖。副本回读核验与记录状态独立，记录失败保留已提交副本状态，不误报全部成功。

完整 ON/OFF CTest 为 24/24、23/23；最终原型收尾专属 34 用例通过，真实只读提案/拒绝写出和合成导出各 10/10，64 项正式产物指纹不随开关变化且没有编辑符号。`delivery-manifest.json` 共 67 项，最终批次 `delivery-accepted/`；自建模型影响/草稿/导出 P95 为 1.152/3.381/20.842 ms，只作首次参照。旧 RedisStartup 单次失败、临时预留句柄及副本/记录未完整批次保留并记录复核；文件符号链接创建权限不足未测，真实硬链接/junction 已测，原型拒绝全部重解析路径。未更改系统权限、Redis 或历史产物，没有用原型测试替代正式 GUI、独立人工、厂商导入、在线和完整标准门槛；详见 [T11.3](Tasks/Task11T11.3.md)。

## 32. 正式单位修订页（T11.4，2026-11-30）

[T11.4](Tasks/Task11T11.4.md) 在 `D:/Code/IEC61850Simulator/`、`D:/msys64/ucrt64/bin/`、Qt 6.12.0 / GCC 16.2.0 独立构建，不覆盖另一设备的 T11.0 冻结。复用原型引擎为 `SclEditCore`，正式页从详情「单位 → 提出单位修订」进入现有中央 Dock。准备目标与枚举、影响路径、草稿验证、提案及另存均在后台；页面只消费不可变结果。ADS 仍为版本 2，没有新增依赖。

`IEC61850_ENABLE_SCL_UNIT_EXPORT` 默认 OFF；ON 时仅匹配冻结自建文件 SHA 与作用域的独立工程约束，不从文件名、路径、valKind 或用户填写依据授予权限。真实工程无已核实契约时只可保存 JSON 提案。模板/数组建议不生成可导入的虚构实例；补节点、共享模板、数值换算及数据集编辑仍不支持。写出继续执行同 revision、旧字节、SHA、完整影响、候选和原子提交的全部检查。

完整表单命令不隐式合并上次未选字段；改表单使旧验证失效，撤销重做同步表单。提案保存复用编辑会话的单任务和租约，下一代命令/取消使排队提案失效。返回复用离开前统一历史，不能用隐藏中的详情状态覆盖原位置。隐藏、切范围、重载、源变化与关闭清空修订上下文；草稿不替换查阅快照。证据源只来自原文件；原文锚点维持实际可见。副本与记录状态分列，明确打开副本才加载新文档。

最终清洁 PATH CTest ON 25/25、全新默认 OFF 24/24；原生 100%/125%/150% 的普通/短窄窗 6/6，指定内容的真实文件只读提案普通/短窄 2/2，源指纹不变。最终指纹与日志见各构建的 delivery 材料。首次返回失败和截图发现的长文本撑宽/原文锚点不可见均保留记录，修正后最终矩阵重跑。T11.5 十轮综合、严格性能对照、独立鼠标/键盘/初学者及历史标准/人工缺口未验收；没有改 Redis 或工具目录。

## 33. 相角摘要与已有 DAI 补值（2026-11-30）

[后续修复记录](Tasks/Task11UnitFollowup.md) 对应用户报告的 ICD 相角单位和 SCD 缺值入口。底层相角语义本已独立，问题在 Summary 未确认时再次采用幅值 SIUnit。现在未知相角显示“相角单位待确认”，原始幅值配置仍作为明确标注的关联证据保留；幅值 V 与倍率未声明状态不变，不擅自切换 deg/rad。

用户授权评估后实现窄范围补值：模型已定义单位，且实例已有唯一 SIUnit/multiplier DAI，只缺 Val 时允许提出新增值；不建立 units/DAI，不改模板，不自动换算。修订目标与可复制值分离，全部缺 Val 时仍有修订入口。预览/提案/记录区分 replaceVal 和 insertVal，新增 Val 的来源锚点为原 DAI；模板初值与新增实例值分别保留。

`MakeUnitValInsertion` 从可信 DAI 字节锚点检查普通 UTF-8 自闭合或仅空白的标签，保留属性、前缀及原字节，在白名单范围插入纯文本 Val。拒绝现有子节点、注释、CDATA、实体、混合内容、数组/定值组和未知实例属性。候选允许最多两个明确 Val 新增，建立旧→新节点映射，再验证原结构/文本/属性、引用与诊断；候选查询只使用证明后的新身份，不沿用原 NodeId。DAI 原有纯空白仍逐字节保留，兼容解析器在添加子节点前后的空白文本表示差异。

正式导出仍默认 OFF，ON 也只为两个冻结自建 fixture 提供独立合成工程约束。真实 PL2201B / TVTR1 / VRtg 仍因版本、设备约束与影响完整性等阻断，只保存提案，不把实现补值等同于取得真实工程许可。独立构建在 `build/task11-unit-followup/` 与 `build/task11-unit-followup-default/`，原 T11.4 的程序和指纹材料保留。未引入第三方库，不改 Redis、工具目录或 T11.5/历史标准及人工边界。

## 34. Task11 综合回归收尾（T11.5，2026-11-30）

[T11.5](Tasks/Task11T11.5.md) 按用户“大部分功能已完成手动验证，性能没问题，完成综合回归即可”的最新范围完成。本轮没有修改生产代码或测试断言，复用当前 ON/OFF 独立构建，重新部署并在清洁 PATH 下运行全部 CTest：25/25（59.30 s）、24/24（63.86 s）。没有覆盖任何历史冻结目录。

原生窗口共 17 个进程、64/64 业务场景通过：ON 十轮替换/补值普通/短窄共 40/40，125%/150% 共 8/8，默认 OFF 三档缩放 12/12，真实 SCD 查阅与正式提案各普通/短窄 2/2。流程验证原文实际可见、提案/导出失败恢复、撤销重做、输出预期字节、原快照保持和显式重新打开副本。真实进程中的两项合成补值数据行按设计 skip，不计通过；补值已在合成矩阵覆盖。

原型另外留存十轮合成 SCD 与变更记录并独立核对输出 SHA，真实只读提案十轮通过。两份报告对象的显式检查及实际 VRtg 缺值提案/禁止导出再次通过；真实文件前后 SHA 不变，ON 66/66、默认 OFF 64/64 项交付清单在回归后完全一致。新证据集中于 `build/task11-t115/` 与各构建的 `t115-*` 子目录，当前默认程序仍在 `build/task11-unit-followup-default/bin/`。

Task11 已交付支持子集综合回归通过。性能可接受和大部分手验完成为用户反馈，不写成新增严格基线结果或全部独立人工通过；本轮不要求重跑上述用户已接受的门槛。未逐项给出的初学者/独立人工证据、完整 XSD/CDC/NSD、厂商导入、在线验证及 Task3/5/6/10/P7 历史缺口仍按原记录保留。此前各节的 T11.5 待执行为历史阶段状态，当前结论以本节为准；未改 Redis、依赖、工具或运行配置。
