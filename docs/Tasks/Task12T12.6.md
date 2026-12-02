# T12.6 · IED 仿真演示与共用改值

日期：2026-12-02。按用户指令实施 Task12 第 9 节及 T12.6，起始提交 `cf00d9d`，工作区干净。**T12.6 工程退出门槛通过。**独立 Debug 构建为 `build/task12-t126/`，单位导出与两个隔离原型 OFF。本轮止于 T12.6。

## 已交付

IED 仿真模块使用现有三 Dock：左侧 UUID 实例列表、中央五个子页、右侧属性 / 依据 / 原文 / 单位检查器。外层 ADS v2、SCL v3、仿真内部 v1 不变。旧“新建服务器”菜单及工具栏现在创建停止状态的自有 DEMO·SIM 实例，使用同一中央页面，不再创建服务器占位详情 Dock。客户端仍为旧占位，待 T12.7。

- 实例支持创建、复制、启动、停止、重启及删除停止实例。生命周期为 Stopped / Starting / Running / Stopping / Faulted。复制产生独立 UUID、停止状态和独立值；重启保持本实例 UUID。停止保留值与原品质，新鲜度单列停止/过期。界面显示绑定数量；存在绑定时，停止/重启/删除需确认当时数量及影响。观测台尚未接入，实际 UI 绑定数为零，后台数量校验已测试。
- 数据模型按引用 / 描述 / 类型筛选，每页 50 行，完整值复制及可见行换行测高复用 SclTableInteraction。数据页可滚动，展开批量时保留表格、输入区及结果表最小高度。批量最多 200 行，先预览捕获字段版本，再显式提交；逐行返回成功或失败，重复字段拒绝。
- TypedValueEditor 与服务共用类型校验：布尔限定 true/false；枚举限定声明项；INT/UINT 8/16/32/64 按整型硬范围解析，64 位不经过 double；浮点拒绝 NaN、无穷、溢出和非零下溢。实际提交精度变化及超出工程软阈值分别预览并确认。未知类型只读。150ms 仅验证草稿，提交按钮或 Enter 才写入内存；语言切换保留草稿。字段版本变化则拒绝旧草稿，用户可重载当前值。
- 自建种子含七个字段：布尔、枚举、INT32、FLOAT32、独立质量 DTO、独立 UTC 毫秒时标 DTO、未知类型。质量 DTO 只支持 validity/test/operatorBlocked/oscillatory 子集；它与数值、元数据品质分别建模，不声称完整 IEC 质量实现。时间要求显式时区，显示 UTC+08:00。单位仅展示，不换算。
- 强制锁阻止扫描和回放覆盖；手动替换必须确认，提交后保留锁并记录日志。值源有手动、250ms 本地定时扫描和有界合成 JSON 回放。回放最多 64KiB / 1,000 点 / 600 秒，每节拍最多处理 200 点；完整验证通过才替换旧回放。无脚本执行。
- GOOSE、SV 页可编辑独立原始 appID/smvID、数值 APPID、MAC/VLAN、控制块、DataSet，以及演示周期或采样率、通道、质量和启用。验证通过后本地计数推进；计数明确是演示节拍，不是帧、真实采样或协议发布。
- 值源页可注入下次启动的模拟端口冲突，不实际 bind；本地模拟客户端请求默认拒绝，允许后仍执行类型、版本、精度、阈值及强制锁校验。日志记录生命周期、改值、拒绝、配置、值源和锁冲突，最多 5,000 条，显示淘汰数，可过滤、分页、完整复制和新建 JSON 导出。导出标记 DEMO / networkUsed=false。

## 源、线程与边界

SimulationCore 仅依赖 Qt Core，使用不可变实例快照和按字段修订号提交，不调用协议、Redis 或 SCL 写入服务。SimulationService 由主窗口持有；隐藏模块停止其表格绘制，实例和节拍保留。服务 ValuesChanged 按 UUID 发布，供 T12.8 后续接入，目前没有观测窗口。

自建种子为 C++ 冻结声明 `SimulationService::DemoSeed()`；规格和可载入回放在 `tests/fixtures/ui/SimulationScenarios.json`、`SimulationReplay.json`。数据均为自建 DEMO，不使用真实工程运行值。

SCL 导入只在用户选择当前快照中的 IED 后，由 SclSimulationSeed 在后台读取已交付信号目录的对象描述，最多 200 项 / 100,000 次访问，保留源 SHA 与完整对象键。当前目录投影未取得叶 bType 与运行值，全部对象壳保持 UNKNOWN、只读、未初始化；不按 CDC、名称或缺失值猜测类型/补零。这是已交付配置描述的演示壳，不是完整叶类型导入。受限子集明确提示。切源、隐藏、关闭取消导入；发布核验上下文代次和当前可见性。只读快照不变，GUI 不解析或遍历真实工程全文。

日志/数据表在弹出菜单期间暂缓投影刷新，保持命中行稳定；后台值源继续，菜单关闭后合并刷新。新增运行日志菜单期间提交及关闭后更新断言，防止按旧显示行复制另一条事件。

新 UI 使用内置 JSON / scoped QTranslator 重译，保留实例、值、配置草稿与当前编辑。源引用、原值、枚举、稳定日志动作键不翻译；完整旧 UI 仍按 T12.9。

## 验证

本机 Qt 6.12.0 / GCC 16.2.0。使用自建样本、临时 QSettings、清洁运行 PATH；UI 与剪贴板串行，每批 30 秒不变。最终结果与指纹清单在本构建目录汇总。

- SimulationServiceTest：27 个类型数据用例及 4 个业务用例；QtTest 含 init/cleanup 为 33 项。覆盖硬边界、软阈值/精度、版本拒绝、强制锁、批量部分失败、扫描/回放冲突、默认拒绝客户端、独立身份、绑定数量、模拟故障、计数停止、容量/淘汰和日志导出。
- Task12SimulationWorkflow：普通 1280×800 / 短窗 1000×640 两个完整流程，覆盖五页、真实输入中间态、无隐式写入、确认提交、语言保留草稿、批量及 GOOSE/SV 应用按钮可见性、本地客户端默认拒绝/允许与实际写入、完整值复制、隐藏后继续运行、停止保值、复制及只读 SCL 壳；另检查预取消/非法 IED 导入。默认 CTest 从 31 增至 33 项，原测试与门槛保留。
- 初轮服务 33/33、界面 4/4（含 init/cleanup）通过；`ui-v1/` 截图发现短窗批量内容被压缩，改为本页滚动并增加按钮/结果表可见断言。旧图保留。`matrix-v1/` 发现英文缺少基础按钮词条，已补齐；操作反馈改为独立且可重译的标签，避免运行节拍覆盖结果。配置应用、客户端请求和 SCL 导入均要求滚动至按钮并以鼠标事件操作。`matrix-v2/` 的 200% SCL 壳截图暴露上一实例的表格选择/滚动残留：现于切实例/范围时清理当前索引、选择和滚动，后台刷新只恢复当前字段完整键，跨实例清空旧行以使旧持久索引失效；新增复制/导入无默认选择及延迟测高后顶部归零断言。此前原生通过批次保存为 `native-v1/` / `preselection-*`，修正后最终批次独立复跑。`build-v6.log` 的测试容器 first/front 编译错误已修正，不改变产品契约。

- 最终默认 OFF 清洁 PATH CTest **33/33**（137.98 秒）；服务专项 4.73 秒，UI 专项 7.12 秒。主窗整组 30 秒限制及原断言保持，`final-ctest.log`。
- 最终深浅 × 100/125/150/200% 离屏矩阵 **16/16**（8 个进程，各 2 个完整流程；每个 QtTest 4 passed / 0 failed / 0 skipped），`final-matrix/` 保留 160 张合成截图、16 份实际写入的 DEMO 事件 JSON。每个流程同时覆盖中间态、明确提交、完整复制、批量部分失败、强制/扫描、五页、默认拒绝/允许客户端、日志菜单保护、隐藏后继续与只读壳；不拆算额外通过数。
- 最终用户 Default 桌面原生深浅普通/短窗 **4/4**（10.263 / 10.016 秒），`final-native/` 保留 40 张图、4 份事件 JSON。实际 Qt 剪贴板完整复制断言通过，`native-desktop.json` 记录桌面。旧 SCL 深浅各 **13/13**（QtTest 各 15/15，27.640 / 27.458 秒），保留原 MMS 复制、单位查阅/修订边界、返回与关闭断言，`final-native-scl-{dark,light}.log`。
- 本次运行部署 52 项；T12.0 冻结 49 项、T12.4 OFF/ON 各 50 项、T12.5 51 项指纹复核未变。`source-manifest.json`、`runtime-manifest.json`、`screenshot-index.json`、`export-manifest.json`、`acceptance-summary.json` 记录最终源码、程序、全部 200 张图及 20 份事件输出，逐一核验 DEMO、无网络、实例 UUID 与文件散列。服务测试导入表只有 Qt Core / Test，没有 Qt Network / Widgets，`simulation-service-imports.log`；产品服务源码与链接目标同样无协议/网络依赖。

额外试验将全局 `IEC61850_UI_THEME=dark` 应用于整个旧主窗聚合测试时，`MainWindowBaselineTest` 超过 30 秒，整组为 32/33（170.49 秒）；保留 `ctest-themed-v1.log` 与 detail。没有放宽超时、拆分或删除断言，也未将该额外聚合标为通过。默认环境完整 CTest、显式深浅新模块矩阵和原生旧 SCL 各自报告；超时原因未作性能归因，该额外门槛保持未关闭，不用默认批次替代它。它与本阶段已完成的规定功能/工程门槛分列。

代表性合成截图：

- [短窗批量结果](../../build/task12-t126/final-matrix/dark-1/1000-batch.png)
- [英文中间态与保留草稿](../../build/task12-t126/final-matrix/dark-1/1000-english-draft.png)
- [浅色 SV 配置与可达动作](../../build/task12-t126/final-matrix/light-1.5/1000-sv.png)
- [本地客户端请求](../../build/task12-t126/final-native/dark-1/1000-client.png)
- [200% 只读 SCL 对象壳、无默认选择](../../build/task12-t126/final-matrix/light-2/1000-scl-shell.png)

## 运行与复跑

程序为 `build/task12-t126/bin/IEC61850Simulator.exe`。进入“仿真”，新建演示后在数据模型选择字段，点击“详情”打开编辑器。`DEMO_VALUE` 超过 120 触发软阈值；`142.5000000001` 同时触发 FLOAT32 精度确认。`DEMO_BOOL` 默认强制。批量编辑展开后可用 `DEMO_COUNTER=12`、`DEMO_VALUE=nan`、`DEMO_UNKNOWN=0` 复现部分成功。

仓库根目录 PowerShell：

```powershell
$env:PATH='D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/cmake.exe --build build/task12-t126 -j 6
$env:PATH=(Resolve-Path build/task12-t126/bin).Path+';C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t126 --output-on-failure -j 1
& ./tests/integration/RunTask12Simulation.ps1 -OutputName recheck-matrix
& ./tests/integration/RunTask12Simulation.ps1 -OutputName recheck-native -Platform windows -Scales 1
```

原生复制需用户 Default 桌面，不能以隔离桌面的失败代替实际 Qt 剪贴板结果。矩阵拒绝覆盖旧输出目录。构建目录为本地产物；实现、样本、测试、文档分别归 src、tests 与 docs。没有新增库或独立依赖程序，不改 tools/Redis、依赖备份或旧冻结程序。实体跨屏、独立人工、真实协议和既有历史边界保留。
