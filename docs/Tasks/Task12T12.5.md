# T12.5 · 模型读取演示闭环

日期：2026-12-02。按用户指令实施 Task12 第 8 节及 T12.5；起始提交 `e48d3b5`，工作区干净。**本阶段工程退出门槛通过。** 独立构建目录为 `build/task12-t125/`，单位导出 OFF，两个隔离原型 OFF。不实施 T12.6。

## 交付范围

- 模型读取模块接入三个步骤：连接档案、演示读取、差异与导出。顶部与状态、步骤、目录、检查器、差异、导出文件均有 DEMO 来源。输入的主机、端口和超时只作为档案配置，动作明确为“开始演示读取”。
- `ConnectionProfile` 只保存配置与独立 UUID，不持有连接。默认两个演示档案，可保存新档案，单次运行最多 16 个；表单草稿不会修改已开始会话的配置副本。档案不自动落盘或重连。
- `ModelReadService` 属于 Qt Core 静态目标 `ModelReadCore`，不链接 Qt Network、Redis 或 SCL 应用服务，不持有或发布 `SclSnapshot`。本地 QTimer 推进 7 个有界步骤：目录、LD、LN、类型、数据集、报告、通信目录；最多 8 个合成目录项与 4 个合成差异项。阶段耗时使用单调时钟，暂停时停止推进，继续后累计活动耗时，不将配置的网络超时伪装成实测 RTT。
- 每次开始 / 重试创建新的会话 UUID，配置按值复制。状态覆盖 Idle、Connecting、Reading、Paused、Cancelling、Canceled、Failed、Partial、Completed、Disconnected。Completed 后自动断开本地短会话；成功、失败、取消、部分结果均以不可变 DTO 保留，最近最多 8 次。取消先进入 Cancelling，再发布终态。历史选择仅查阅该次结果，不改变当前任务。
- 场景选择可复现成功、拒绝、超时、部分结果、差异；暂停、继续、取消与同一场景重试可操作。差异固定呈现 added / missing / field-different / incomparable 四类。原因来自脚本，不表示设备或网络诊断；没有合成差异不表示真实工程一致。
- 可选本地比较文件仅校验文件存在、可读与 SCL 扩展名，保留本地引用。没有读取全文、上传或执行实际工程差异匹配。演示 `complete` 仅指脚本步骤完成，报告中明确此含义；部分结果不作为 SCL 快照或完整 ICD 发布。

## UI、布局与隔离

`ModelReadView` 为已有模型读取模块提供中央内容、结果导航及检查器。`WorkbenchModule` 接受已有页面的内容注入，仍由自身 ADS 管理三个 Dock；UI 基础库不因此依赖读取业务服务。外层 ADS v2、模型读取内部 v1、SCL v3 不变，继续使用原窄窗抽屉、布局与焦点控制。

检查器复用语义 `InspectorPage`，固定属性 / 依据 / 原文 / 单位。按所选步骤、目录节点或差异显示会话身份、阶段耗时和合成来源；未取得设备原文时不给假行号，单位显示不适用。完整值复制与可见行换行测高复用 `SclTableInteraction`；本期表格有界，不对真实大工程使用同步全表构建。表单和导出页面各自滚动，导出按钮可通过本页滚动抵达。

隐藏模块时停止其表格绘制刷新，服务状态与结果独立保留；重新显示时投影当前状态。切模块、取消读取不会调用 SCL 的取消、关闭、Open 或写入操作。监控目前仍是此前占位模块：本轮验证其占位状态与列表不变，另以两个同档案独立服务验证会话隔离；不将此记成 T12.7 监控长会话已经交付。

新组件通过内置 JSON / scoped QTranslator 重译，保留服务、配置草稿、结果、语义页与选择；源引用、枚举和机器字段不翻译。显示时间为 UTC 转固定 +08:00，报告保留 UTC 与系统 locale 元数据。完整设置和旧 UI 重译仍按 T12.9。

## 冻结样例与导出边界

样例为 [`res/demo/ModelReadSample.icd`](../../res/demo/ModelReadSample.icd)，说明与来源在同目录 README；经 `res/ModelRead.qrc` 内嵌，SHA-256 为 `55824251e4e55f663364c0713c6e83e69ef629310ebc77d6de8a9c8310cdac64`。样例含 DEMO Private 声明、DEMO IED 与报告标识，不是根据输入地址、比较文件或读取目录生成的 ICD。

仅开放 `2007/B/4`、`http://www.iec.ch/61850/2003/SCL`、结构 / 数据集 / 报告全选组合，且所查阅结果必须完成本地脚本。预览与执行导出都核验组合和冻结散列；未验证组合说明原因并禁止 ICD 输出。允许查阅历史完成结果并导出同一冻结样例。样例预览显示选项、20 个 XML 节点、散列及实际字节内容。

演示 JSON 报告可保留失败、取消及部分结果，标记 DEMO、networkUsed=false、sclSnapshotPublished=false、脚本完整性、独立会话/档案身份、UTC、配置与合成证据。导出捕获所选不可变结果后再打开文件对话框，不被后续任务交付替换。文件使用新建语义拒绝覆盖，扩展名、无效路径及写入故障返回失败；不会覆盖比较文件或源工程。

验证包括本仓库 SCL Reader 解析、基础引用全部唯一解析、节点数、冻结字节、支持组合、覆盖竞争语义和错误路径。这些检查不等于完整 XSD/CDC、厂商导入或设备能力验收；真实目录发现、模型补全、差异算法与 ICD 生成器仍为后续后台任务。

## 验证记录

本机 `D:/msys64/ucrt64/`，Qt 6.12.0 / GCC 16.2.0。使用自建样本、临时 QSettings，部署后运行 PATH 只含 bin 与 Windows，UI 及剪贴板回归串行；每批原 30 秒门槛保持。

- 新增 `ModelReadServiceTest`，8 个业务用例（QtTest 含 init/cleanup 为 10）：五类场景、暂停/取消/重试、同档案独立会话与本地 TCP 监听器未收到连接、导出与样例门槛。监听器仅在测试目标，产品服务不链接网络库。
- 新增 `Task12ModelReadWorkflow`，普通 1280×800 / 短窗 1000×640 两个完整流程，覆盖所有场景、真实按钮可见性、SCL 快照和监控占位隔离、固定四页、语言切换、旧结果查阅与实际文件输出。默认 CTest 从 29 项增至 31 项，原测试和超时不变。
- 首轮服务测试 8/8（13.283 秒）、首次完整 CTest 31/31（99.21 秒），分别为 `service-v1.log`、`ctest-v1.log`。布局修正后 `ui-v3/dark-1/` 两流程通过（14.793 秒），保留合成截图与输出。
- 最终默认 OFF 清洁 PATH CTest **31/31**（124.12 秒）；其中服务专项 13.57 秒、UI 专项 12.31 秒，原测试断言与超时保持，`final-ctest.log`。
- 最终深浅 × 100/125/150/200% 离屏矩阵 **16/16**（8 个进程，各 2 个完整业务流程；QtTest 各 4 passed / 0 failed / 0 skipped），`final-matrix/` 留存 160 张合成截图、16 份 ICD 样例、16 份取消演示报告。每个流程内均复现五类场景与暂停/取消/重试；不将其拆算成额外业务通过数。
- 用户 Default 桌面原生深浅普通/短窗 **4/4**，`final-native/` 留存 40 张图与各 4 份样例/报告。原生旧 SCL 深浅各 **13/13**（QtTest 各 15/15，26.366 / 26.269 秒），`final-native-scl-{dark,light}.log`；原复制、单位、来源、返回可见与关闭断言保留，全部在 30 秒内完成。
- 本次部署清单 51 项；T12.0 冻结 49 项、前一 T12.4 OFF/ON 各 50 项运行清单均复核未变。最终源码、运行库、截图、实际导出与汇总在构建目录的 `source-manifest.json`、`runtime-manifest.json`、`screenshot-index.json`、`export-manifest.json`、`acceptance-summary.json`。最终样例输出逐一核验冻结 SHA，报告逐一核验 DEMO / 无网络 / 未发布快照及取消状态；不上传工程数据。

## 复跑与入口

当前程序：`build/task12-t125/bin/IEC61850Simulator.exe`。进入左侧“模型读取”，保留或填写档案，选择演示场景，点击“开始演示读取”；在步骤 2 暂停/继续/取消/重试，在步骤 3 查看合成目录、差异及导出预览。短窗可滚动至导出动作；已完成旧结果从左侧结果列表查阅。

仓库根目录 PowerShell（每次输出名必须未使用）：

```powershell
$env:PATH='D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/cmake.exe --build build/task12-t125 -j 6
$env:PATH=(Resolve-Path build/task12-t125/bin).Path+';C:/Windows/System32;C:/Windows'
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t125 --output-on-failure -j 1
& ./tests/integration/RunTask12ModelRead.ps1 -OutputName recheck-matrix
& ./tests/integration/RunTask12ModelRead.ps1 -OutputName recheck-native -Platform windows -Scales 1
```

首次配置使用独立 `-B build/task12-t125 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DIEC61850_ENABLE_SCL_UNIT_EXPORT=OFF -DIEC61850_BUILD_MMS_PROTOTYPE=OFF -DIEC61850_BUILD_SCL_EDIT_PROTOTYPE=OFF`。原生复制须在用户交互桌面运行，不以隔离桌面的剪贴板失败替代 Qt 实际结果。矩阵脚本只使用临时设置与自建数据，拒绝覆盖旧输出目录；本次辅助原生脚本 `build/task12-t125/RunNative.ps1` 保留。

代表性合成截图（完整 200 张见索引）：

- [深色连接档案](../../build/task12-t125/final-matrix/dark-1/1280-connect.png)
- [暂停与步骤](../../build/task12-t125/final-matrix/dark-1/1280-paused.png)
- [浅色短窗合成差异](../../build/task12-t125/final-matrix/light-1.5/1000-difference.png)
- [短窗导出预览与可见动作](../../build/task12-t125/final-matrix/light-1.5/1000-export.png)
- [原生四页检查器](../../build/task12-t125/final-native/dark-1/1280-inspector.png)

## 开发失败及修正

- `build-v1.log`：QUuid 空花括号赋值与 Windows GUID 重载歧义，改成明确 QUuid 类型。
- `build-v2.log`：通用模块外壳直接构造读取页面，使 UiFoundationTest 缺少业务链接。改为由 MainWindow 注入中央 / 导航 / 检查器内容，基础库保持业务边界。
- `ui-v1.log`：初次布局尚未完成时取开始按钮可见性，改为等待模块显示并使表单滚动到实际按钮位置，保留裁剪区域可见断言。
- `ui-v2/` 虽然功能断言通过，截图暴露表单标签使用 Ignored 水平策略而被压成零宽，造成标签消失与异常空白。现为表单标签设置独立宽度与 Preferred 策略，并为无差异提供明确空态；旧截图不删除。后续截图和导出按钮实际可见断言独立复核，不用模型数据成功代替布局验收。

## 文件管理与边界

实现位于 `src/core/`、`src/gui/`；自建样例在 `res/demo/`，验收规格在 `tests/fixtures/ui/ModelReadScenarios.json`，测试与矩阵脚本在 `tests/unit/`、`tests/integration/`，执行产物在 `build/task12-t125/`。没有新增库或独立程序，不改 Redis 配置、迁移、设计原资源或历史冻结程序。

本阶段只交付 DEMO 模型读取闭环。实体跨屏 / 高 DPI、独立人工、真实协议与此前 Task3/5/6/10/P7 边界保留，不记作全部 Task12 已完成。
