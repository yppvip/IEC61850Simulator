# T12.7 · 数据监控演示与跨页交接

日期：2026-12-03。按用户指令实施 Task12 第 10 节及 T12.7，起始提交 `c04843e`，工作区干净。独立 Debug 构建为 `build/task12-t127/`，单位导出 OFF、两个原型 OFF。最终工程退出门槛通过，初轮失败和下述边界保留。本次止于 T12.7，不提前交付观测画布或真实通信。

## 交付与入口

数据监控模块接入实时目录、报告订阅演示、GOOSE/SV 演示、事件日志、连接诊断五个子页，以及原有导航和固定四页检查器。所有运行状态均有 DEMO 来源。原“新建客户端”菜单/工具栏创建独立 UUID、Idle 状态的监控演示会话，使用同一中央页，不再创建客户端占位详情 Dock。新会话不会自动连接或开始采集。

`ConnectionProfileStore` 只保存本次运行的配置，最多 16 项，由主窗口共享给模型读取与监控。两个默认档案与原 T12.5 相同；模型读取保存的新档案立即出现在监控选择器中。新增档案时不重建读取页面或清空原表单。会话按值捕获档案，短会话和长会话使用独立 UUID、状态、取消及结果；停止/取消任一方不影响另一方。修改新会话的档案选择不更新已创建会话。

`MonitoringService` 由主窗口持有。Idle → Connecting → Connected，显式断开后保留数据；模拟重连可成功，也可连续三次失败到 Faulted，累计次数与终止原因可查。可注入下次开始拒绝。地址仅作为档案元数据，不调用 socket、Redis、设备或协议适配器。

## 目录、采集与冻结

目录为版本 `self-authored-monitor-v1` 的有界自建合成目录，共 2,048 个信号、两个 IED 各 1,024 项，AP1 / Server 作用域明确。两个 IED 可以具有相同对象引用，完整键含 IED/AP/Server；会话 UUID 再区分不同监控源。未开始时值为空并标未初始化，不把配置目录当成实际读回。

每个 250ms 本地节拍更新一个不可变帧。帧保留 tick 与接收 UTC，目录值和最多 8 点微趋势由固定公式从帧在后台生成；不是接收了 2,048 个网络报文。源时刻是明确标注的合成时刻（接收时间减 5ms）。名义 8,192 更新/秒及合成 RTT 只为演示配置指标，不表示实际吞吐、定时精度或设备 RTT。

`MonitoringQuery` 在 Qt Concurrent 后台筛选整个有限目录，每页最多 50 行、筛选最多 256 字符，一个工作任务加一个最新待处理请求，代次和取消标记屏蔽旧交付。常规查询只访问 2,048 项，并非把整个目录同步构造成 GUI 行。模型只呈现已交付页；普通列表不默认选首行。筛选隐藏当前信号时保留完整业务选择与检查器，清除旧可见行高亮。周期刷新保留用户滚动，切会话才清理旧行、选择及滚动。表格复用完整值复制、完整换行和可见行测高，微趋势提供可复制数值及可访问文字。

Frozen 为视图状态，与连接生命周期正交。冻结基准快照和最多四个后续帧有界保留；源继续推进，帧满后逐帧淘汰并按每帧 2,048 个更新计数。恢复只交付最新帧，其他保留帧计入合并，淘汰更新独立计数，不将积压帧同步灌入 GUI。断开/重连失败不覆盖原品质、值或接收时刻；UI 另列 STALE/未初始化、显示帧接收时刻及年龄。年龄每秒仅更新标签，冻结或断开时不重绘表格。冻结期间发生断开也更新新鲜度状态，冻结值保持。隐藏模块取消页面查询和绘制，后台长会话继续。

## 报告、流、事件与只读边界

- 报告页将合成 RCB 定义 / DataSet / trigger 与演示订阅状态分列。可模拟订阅、取消、拒绝和缓冲溢出，缓冲最多 16 个通知帧，仅提供演示通知/淘汰计数，不交付真实报告内容或 RCB 操作。断开时订阅意图保留，显示 inactive，不标实际在线订阅。
- GOOSE/SV 页分列原始 appID/smvID 与数值 APPID、品质、序号、丢失、最近更新及新鲜度。模拟断流停止该流序号并增加丢失数，原品质保留；恢复继续本地序号，没有抓包或以太帧订阅。
- 事件最多 5,000 条，保留单调序号、会话 UUID、UTC、稳定动作键和淘汰数，支持筛选、100 行分页和完整复制。导出捕获当前会话（无选择时全部）的事件与草案 JSON，新建写入拒绝覆盖，明确 DEMO_MONITOR、networkUsed=false、cardsCreated=false、locale 和 +08:00。
- 监控来源只读按钮始终禁用，服务写入 API 无条件拒绝，真实设备没有解锁开关。合成值无设备 XML，原文菜单禁用，检查器原文页说明来源限制。通过“前往自有仿真改值”显式切到仿真模块，由用户另选自有实例和字段；不将监控键自动匹配到仿真写权限。显式“返回数据监控”恢复该模块状态，离开该往返路径后入口失效，没有另建 SCL 历史栈。

## 观测台交接草案

实时表右键命中的完整记录身份用于交接，不改变原选择、筛选或生命周期。菜单按六个画布 → numeric/trend/status/table 类型保存草案。草案最多 64 条，含独立 UUID、监控会话/档案 UUID、DEMO_MONITOR 来源、目录指纹、IED、完整键、画布、类型及创建 UTC。当前状态为 `PendingCanvas`，界面明确“已保存绑定草案，尚未建卡”，并提供“查看交接草案”进入检查器依据页；不声称已创建窗口或已绑定采集。

本次运行全部草案均可查阅，源会话删除后保留并标 `SourceUnavailable`，不按同名对象重绑。菜单期间保持命中行稳定，异步交付暂缓绘制；执行时再次校验会话和视图代次，跨范围旧动作失效。T12.8 后续必须重新验证源、容量和卡片资格后再实际建卡；本阶段不创建 MDI、场景文件或观测订阅。

## 架构、布局与验证

`ConnectionProfilesCore` 只链接 Qt Core；`MonitoringCore` 仅增加 Qt Concurrent，无 Qt Network / Widgets、Redis 或 SCL 依赖。UI 与原模块一样由 MainWindow 注入 WorkbenchModule 的三个 Dock。外层 ADS v2、SCL v3、监控内部 v1 保持；实例、档案、草案仅本次运行，不自动恢复或重连。新 UI 通过现有 JSON/scoped QTranslator 重译，保留会话、冻结状态、筛选、选择及草案；源引用和机器键稳定，完整旧 UI 与全局时间设置仍待 T12.9。

本机 Qt 6.12.0 / GCC 16.2.0，使用自建样本、隔离 QSettings、部署 bin + Windows 的清洁 PATH，UI/剪贴板串行，每批 30 秒不变。规格为 `tests/fixtures/ui/MonitoringScenarios.json`。

- `MonitoringServiceTest` 七个业务用例（含 init/cleanup 为 9）：共享配置/独立会话、冻结缓存/恢复/品质、重连/报告/流、全部 2,048 项分页与同名作用域、异步最新请求/取消、草案身份/源删除/容量、事件淘汰与导出。首轮 9/9，5.460 秒。
- `Task12MonitoringWorkflow` 普通 1280×800 / 短窗 1000×640 两个完整流程，覆盖真实按钮可见性、同档案读取暂停/取消隔离、右键原命中与选择保留、跨 IED 草案、冻结/语言/恢复、报告和流、故障/重连、显式仿真往返、隐藏停止绘制、实际剪贴板、SCL 快照不变及 JSON 写入。默认 CTest 从 33 增至 35 项，原测试/超时保留。
- `ui-v1/` 首轮自动化点击了宽复选框的空白中心，未切换冻结，失败与 30 秒超时保留。修正为点击实际指示器，不改变产品行为。`ui-v2/` 两流程通过（QtTest 4/4，14.200 秒）；草案表调整为优先展示完整引用与画布/类型，短窗页面均可滚动到动作。
- 初轮完整 CTest 34/35：旧主窗聚合 30 秒超时。独立记录追到 SclWorkspaceFlow 的检查器可见性等待：新监控检查器沿用类默认对象名 `SclInspector`，旧调用错误命中隐藏的监控检查器。修正为独立 `MonInspector`，保留旧查找与可见性断言。原程序 T12.6 同机对照 23.919 秒通过；本次失败、逐用例定位与对照均保存在当前构建目录，不改历史程序。
- 首轮用户 Default 桌面 `final-native/dark-1`：普通窗口实际复制出现一次 Windows `OleSetClipboard` / `OpenClipboard` 错误，QtTest 3/4；短窗同断言通过。未修改复制实现或放宽断言，原结果保留；新目录 `final-native-v2` 原样整批复跑。没有据此认定 UU 或其他软件为占用者，也未要求用户反复切换同步。
- 首轮深色旧 SCL 原生聚合在 30 秒上限终止，已完成 12 个业务用例，结果保存在 `final-native-scl-dark.log` / `final-native-scl-processes.json`。不改程序、断言、批次或上限，另以 `final-native-scl-v2-*` 复跑两主题；最终深色 28.994 秒、浅色 29.644 秒通过。余量较小，保留首轮失败，不记为性能改善或持续性能保证。

最终证据统一归 `build/task12-t127/`，不同轮次不覆盖原失败。

| 门槛 | 最终结果 | 证据 |
| --- | --- | --- |
| Debug 构建及清洁 PATH 串行默认 CTest | 35/35，148.01 秒；旧主窗聚合 22.30 秒 | `build-inspector.log`、`final-ctest.log` |
| 四档 100/125/150/200% × 深浅主题 × 普通/短窗 | 16/16 业务流程（每批 QtTest 4/4，无跳过），176 张 PNG | `final-matrix/`、`final-matrix.log` |
| 用户 Default 桌面原生监控 | 4/4 业务流程，44 张 PNG，实际完整键复制通过 | `final-native-v2/`、`native-desktop-v2.json` |
| 同一新程序原生模型读取 | 4/4 业务流程，40 张 PNG；冻结样例 ICD 和取消报告均复核 | `final-native-modelread/` |
| 同一新程序深浅原生旧 SCL | 各 13/13 业务（QtTest 各 15/15，无跳过），28.994 / 29.644 秒，批次/上限不变 | `final-native-scl-v2-*.log`、`final-native-scl-v2-processes.json` |

最终 260 张 PNG 和 28 项导出逐项记录散列：监控矩阵 176 + 原生 44、模型读取原生 40；监控 JSON 20、冻结样例 ICD 4、取消报告 JSON 4。监控导出核验源/未联网/未建卡、两 IED 完整键、独立草案 UUID 与 PendingCanvas，读取样例逐项等于冻结自建样例散列，取消报告不发布 SCL 快照。所有批次均对应同一最终测试 EXE，含原生实际复制，无跳过。

`FinalizeEvidence.ps1` 复核本次 53 项部署，并核对 T12.0 冻结 49、T12.4 OFF/ON 各 50、T12.5 的 51、T12.6 的 52 项历史运行时散列全部不变。`runtime-manifest.json`、`source-manifest.json`、`screenshot-index.json`、`export-manifest.json`、`acceptance-summary.json` 保存最终身份、尺寸和验收口径；源码/说明为 UTF-8 无 BOM、LF，`git diff --check` 通过。`monitoring-imports.log` 验证服务测试无 Qt Network/Widgets 运行时依赖。该脚本与原生编排、所有运行证据只留本阶段 build，不混入源码或设计资源。

此前 T12.6 额外全局深色旧聚合 30 秒超时及历史实体/人工/性能/标准边界继续保留，不以本轮默认 CTest 或专项通过冲销。四档为程序驱动缩放，不冒充实体跨屏、高对比或独立用户走查；真实网络、实际吞吐、协议兼容性与观测卡片均未验收。Task3/Task5/Task6/Task10 及 P7 的未通过/待测边界不变。

## 运行与复跑

程序：`build/task12-t127/bin/IEC61850Simulator.exe`。模型读取可保存共享档案；进入“数据监控”，选择新会话档案并新建，再“开始演示”。实时页可冻结、筛选，右键信号建立绑定草案；报告、流及诊断页可注入场景。检查器依据页查看草案，事件页导出 JSON。所有地址均不连接。

```powershell
$env:PATH='D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/cmake.exe --build build/task12-t127 -j 6
$env:PATH=(Resolve-Path build/task12-t127/bin).Path+';C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t127 --output-on-failure -j 1
& ./tests/integration/RunTask12Monitoring.ps1 -OutputName recheck-matrix
& ./tests/integration/RunTask12Monitoring.ps1 -OutputName recheck-native -Platform windows -Scales 1
```

每次 OutputName 必须未使用。原生复制须在用户 Default 桌面运行，不以隔离桌面的结果替代。所有实现、测试、规格与阶段记录分别归 src、tests、docs；构建及截图在本阶段 build。无新增外部依赖，不改 tools/Redis、第三方库、设计原资源或旧冻结程序。
