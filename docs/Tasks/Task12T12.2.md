# T12.2 六模块外壳与布局迁移

日期：2026-12-01。工作区：`D:/Code/IEC61850Simulator/`。**工程交付与自动化门槛通过。**T12.3 尚未实施。

## 输入和边界

- 前置 T12.1 已通过；本轮起点 `0f06fb1`，开始时仅 `docs/Tasks/Task12.md` 有用户未提交修改，保留其修改。
- 执行依据为 Task12 D01–D20、第 5 节、T12.2 交付及门槛，设计资源继续使用 `design/README.md` 与补充包。未修改设计源、图标几何或原始返回。
- 独立构建 `build/task12-t122/`，不回编 T12.0 frozen-baseline 或 T12.1。没有读取真实工程，本轮全部使用仓库自建样本。
- Qt 6.12.0 / GCC 16.2.0 / CMake 4.4.5 / Ninja 1.13.2，QtADS 5.0.0、hiredis 1.3.0；无新依赖、工具或下载。Redis 运行配置、PID 与迁移不变。

## 实现

`MainWindowShell.cpp` 承担 Rail、模块宿主和临时面板。registry 顺序为 SCL、模型读取、IED 仿真、数据监控、观测台、设置；Rail 48px、图标 20px，具备焦点、选中状态、tooltip、accessibleName，底部保留诊断和帮助。文件/视图/帮助沿用原生菜单，增加 Ctrl+Alt+1…6、Ctrl+K 基础入口。

标题带显示模块、当前文件/FILE/源变化；上下文直接承载原 SCL 导航按钮和路径控件，保留统一历史，增加导航/详情/任务/命令。其他模块显示无活动对象及不适用范围。状态栏保留原 SCL 状态，正式入口增加独立 Redis 状态，避免临时反馈遮掉 Redis 故障。

SCL 整体嵌入，原三 Dock 对象名及页面身份不变，默认改为左中右。`WorkbenchModule` 提供其余模块的完整标题、明确空态和能力说明。未访问的模块首次进入创建，随后缓存实例；切页不重建 SCL 或已创建模块。旧新建按钮在文件菜单“兼容占位入口”保留，隐藏旧主工具栏；服务器归仿真、客户端归监控，条目明确“占位 · 未运行”。动态详情仍只活于本次运行，不跨启动保存。

设置是普通三段 QWidget，可打开外观/语言基础页；未接入设置禁用并说明原因。模型读取、仿真、监控、观测均没有新增协议功能或假在线值。任务中心显示真实 SCL 阶段并代理取消；命令搜索只遍历有限 UI 命令，不查询工程。诊断入口明确现有日志与尚待 T12.9 的浏览器，不伪造抓包、RTT、任务进度或统计。

## 布局契约

| 范围 | 版本 / 保存位置 | 所有权 |
| --- | --- | --- |
| 应用外层 | v2，`MainWindow/DockLayout*` | 只管理 ApplicationWorkspaceDock |
| SCL | v3，`SclWorkspace/Layout*` | 原导航/中央/检查器 Dock |
| 模型读取 / 仿真 / 监控 / 观测 | 各 v1，`Modules/<key>/Layout*` | 各模块独立 ADS |
| 设置 | 普通 QWidget | 不新增 ADS 或业务持久化 |

`UiLayoutStore` 核验版本、SHA-256、ADS 数据及必要面板。旧版/损坏设置先按内容身份备份到 `UiLayoutBackups/<namespace>/<digest>/Original`，保留原因和 UTC 时间，再回退默认；同一窗口只有一处非模态提示。最后模块独立存为 `MainWindow/LastModule`，没有序列化 NodeId、快照、动态实体或协议运行态。

`ResponsiveDockController` 根据模块实际宽度响应：小于 1440px 的普通右栏临时 auto-hide，小于 1120px 可进一步折叠导航；默认列权重 280/800/360，检查器抽屉 360px、导航抽屉 280px。转移的是同一 Dock/检查器，Esc 收起并恢复原焦点；外部点击收起尊重弹出菜单，编辑器中的 Esc 优先处理搜索取消。用户浮动、分组、关闭与显式固定优先，只有中央空间不足时才临时响应。保存前归还常规布局，不能用窄窗状态覆盖用户布局。

原 SCL 内部浮动窗随模块隐藏。现有 MMS/数据集/关系页继续按各自会话取消，TaskBrowser 补充隐藏过滤/详情/单位请求取消与同快照待完成位置恢复；文档更换清除旧位置。MMS 主动选择的字段及测高前可见字段在有限测高中保持可见，显式离屏历史、原顶部锚点和用户主动滚动契约保留。没有固定行高、全表测高或第二套历史。

## 验证和失败留档

GUI/剪贴板测试串行；MainWindowBaselineTest 与 UiFoundationTest 使用临时隔离 QSettings。现有 RedisStartupTest 在临时工作目录配置 Redis.json 并启动真实程序，程序按正常 QSettings 规则读取偏好，启动后被结束，不执行退出布局保存；不把它记为隔离偏好的页面走查。构建产物、截图、日志和散列均在 `build/task12-t122/`，不加入源码。新业务验证位于 `Task12ShellWorkflow.hpp`，复跑脚本为 `RunTask12Shell.ps1`；CTest 新增独立 Task12ShellWorkflow，原 MainWindowBaselineTest 30 秒及全部旧断言保持，增加显式文本日志以便超时诊断。

初轮发现并修复：

1. 临时布局归还覆盖用户分组，以及 unpin 后关闭状态被重新打开；现在检测 Dock 拓扑变化并分别归还，保留关闭状态。
2. 窄 MMS 字段测高把主动选择推离视口；现沿用 RestorePosition 事务，并在同一字段表保留测高前可见选择。无主题/深色及短窗的单位与原文返回均保留原可见性断言。
3. 抽屉 Esc 抢走全局搜索取消；现在编辑器及其 ShortcutOverride 传播优先，菜单/临时对话框也各自处理 Esc。
4. 外部点击收起误将无父窗口的引用弹出菜单视为离开检查器，导致旧菜单被正确拒绝但用户动作无法完成；现将弹出菜单排除，保留原快照/身份拒绝机制。
5. 原生整组测试仍按旧外层布局取 Dock 或垂直 splitter；测试改为显式进入对应模块、打开抽屉、固定同一面板后验证新所有权/水平布局，复制、历史、焦点、滚动及可见性断言保留。
6. 全组在新增模块预构建下触及原 30 秒限制，逐项日志确认业务通过但总耗时增加；改为未访问模块首次创建后缓存，减少启动开销，未放宽超时或删除用例。
7. 新增真实鼠标拖动、固定导航、保存/重开、当前模块重置用例后，复现 QtADS 延迟 tab 回调失效指针崩溃（0xc0000005）。仅将该回调改为 QPointer 与原 tab bar 归属核验；原源码、版权头、原/新散列和精确补丁保存在 `third_party/patches/QtADS-5.0.0/Task12TabLifetime/`。固定上游版本仍为 5.0.0，增加本地修补记录，不覆盖旧冻结 DLL。原崩溃记录在 `user-layout-crash.txt`。
8. 固定导航在重开时仍被自动收起；布局诊断证明首次 show 收到 100px 默认宽度，真实尺寸随后为 950px。现在等待有效分配再初始化默认列与响应，保留栏宽及两个固定状态。过程中所有原断言和宽度误差 ≤8px 的检查保持，`user-layout-v2` 至 `v6` 的失败留档，`v7` 首次通过。
9. 截图在模块重译后等待已投递布局请求，采集桌面下一事件轮实际绘制的状态，避免标题几何未更新的中间帧。占位文案去掉内部任务编号，新模块/临时面板控件采用 28px 最小高度；单位页原有提醒补充“切模块前保存提案”。

原始失败（含 `user-layout*.log`）保留于 `evidence/initial-shell.log`、`initial-ctest.log`、`diagnostic-workflows.log`、`unit-diagnostic.log`、`baseline-*.log/xml`、`ctest-v2.log`、`final-ctest.log` 等。一次手工命令误用了 CTest 名 SclUnitWorkflow 而非函数名，原错误保留于 `second-targeted.log`，随后使用真实函数名复跑。构建日志依次保留，不用成功批次覆盖失败。

最终验收使用包含 QtADS 寿命修补及栏宽/固定状态修复的同一构建，汇总为 `evidence/acceptance-summary.json`：

| 项目 | 结果 / 证据 |
| --- | --- |
| Debug 与清洁 PATH CTest | **26/26**，78.83 秒；MainWindowBaselineTest 28.73 秒，原 30 秒门槛保持。`acceptance-ctest.log` |
| 深浅 × 中英 × 100/125/150/200% 外壳 | **16 轮 / 96 个业务场景**，464 PNG；每轮含三个窗口尺寸的导航、状态隔离/隐藏查询、迁移和真实拖动/固定/重开。`acceptance-shell-matrix/` |
| Windows 原生外壳 | **4 轮 / 24 个业务场景**，116 PNG；另外单独原生拖动/重开用例通过。`acceptance-shell-native/`、`acceptance-user-layout-native.log` |
| Windows 原生 SCL 深色 / 浅色 | **各 11/11**，19.824 / 18.889 秒；MMS、父链/分页、数据集锚点、单位/编辑及短窗关闭。`acceptance-native-scl-{dark,light}.log` |
| 正式程序 Redis 启动 | 现有 RedisStartupTest 两种状态各两次真实启动通过，独立临时部署；不等同于外部人工点按页面 |
| 冻结与资源 | 原 T12.0 49 项、design 246 项散列全部不变；T12.1 EXE 保持原 SHA-256；本轮未改 config/ 或 tools/ |
| 文本与目录 | 新文件归 src/gui、tests/integration、docs/Tasks、third_party/patches；UTF-8 无 BOM / LF、git diff --check；源码与截图清单在 evidence |

三种逻辑客户区 1600×1000、1280×800、1000×640 均按实际窗口/DPR 留档；最终组件截图合计 580 张，另有 12 张已加载合成 SCL 的原生截图。QtTest init/cleanup 不计入上述业务场景。早先同阶段成功矩阵、截图中间帧和失败批次均保留，不混作最终构建结果。

截图示例：[深色 SCL](../../build/task12-t122/evidence/acceptance-scl-dark-Reports.png)、[浅色英文模块](../../build/task12-t122/acceptance-shell-matrix/light-en-1/1280x800-ModelRead.png)、[短窗抽屉](../../build/task12-t122/acceptance-shell-matrix/dark-zh-1/1000x640-drawer.png)。

正式程序：`build/task12-t122/bin/IEC61850Simulator.exe`。

- EXE SHA-256：`3FDAD410559CC551BCAC927DA47699CE3D90B687F4AC3D4076E7E83489D3E100`。
- 测试 EXE SHA-256：`9FA153850672D597181C8BACAFDEF6FEF4693D58119A1F4CA5780F7475BD1BA4`。
- QtADS DLL SHA-256：`D7A90D6C2D54414D6CDE5CE984E560E09A99C905006E2038B7B54567DEB6EC84`。

**T12.2 工程退出门槛通过；T12.3 等待后续指令。** 独立人工、实体跨屏/高 DPI 与历史性能边界保持下节结论。

## 复跑

使用 PowerShell 7；原生/剪贴板场景串行执行。

```powershell
$env:PATH='D:/msys64/ucrt64/bin;'+$env:PATH
cmake -S . -B build/task12-t122 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=D:/msys64/ucrt64 -DBUILD_TESTING=ON
cmake --build build/task12-t122 -j 6
$env:PATH=(Resolve-Path build/task12-t122/bin).Path+';C:\Windows\System32;C:\Windows'
$env:IEC61850_UI_THEME=$null
$env:IEC61850_UI_LANGUAGE=$null
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t122 --output-on-failure -j 1
tests/integration/RunTask12Shell.ps1 -OutputName review-shell-matrix
tests/integration/RunTask12Shell.ps1 -OutputName review-shell-native -Platform windows -Scales 1
```

CTest 可使用 `D:/msys64/ucrt64/bin/ctest.exe` 绝对路径，子程序 PATH 仍保持部署 bin 与 Windows 目录。复跑选择新的 OutputName，脚本拒绝覆盖旧证据。真实文件只在用户显式指定路径时另行只读验收。

## 验收边界

离屏四档缩放属于逻辑布局证据，原生程序驱动与独立人工、实体高 DPI/跨屏、高对比及初学者试用分列；既有 200% 原生短窗限制没有被此次布局证据冲销。未新增真实 SCD 十轮或同机性能 +15% 结论，Task3、Task5/6/10、Task1 P7 及 T12.1 的历史边界保留。任务中心/命令/设置/诊断为 T12.2 基础入口，完整双语与工作流仍按 T12.9，其他模块的演示功能按 T12.5–T12.8。
