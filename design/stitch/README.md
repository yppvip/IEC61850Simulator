# Stitch 概念屏

- 项目：`projects/10048283270440008970` — IEC61850 Simulator Desktop UI
- 设计系统：`assets/76368c4c13d645288cd50158ee5d4c63` — Grid Cyan Industrial（DARK / FIDELITY）
- 设备类型：DESKTOP

模型读取在线版的两张校订状态稿已归档到 [模型读取](model-read/)，画面及落地约束见 [Task1 设计](../../docs/Tasks/Task1.md)。

在线读取完善的校订稿包括 [在线读取进度](model-read/task2-reading-progress.png) 和 [定值与部分结果](model-read/task2-settings-partial.png)。字段与交互约束见 [Task2](../../docs/Tasks/Task2.md#3-页面结构与交互)。

## 项目内的屏（5 张 + 1 文档屏）

| # | 屏名 | 用途 |
| --- | --- | --- |
| 1 | `DESIGN.md`（文档屏） | 设计系统原文 |
| 2 | IEC 61850 工程分析工作台 (SCL Analysis) · v1 | 三段式外壳 / 密集信号表 / 四页签检查器 |
| 3 | SCL File Analysis Workspace · v2 | 同屏英文提示词迭代 |
| 4 | IEC 61850 工程分析工作台 (SCL Analysis) · v3 | 同屏第三次迭代 |
| 5 | IEC 61850 模型读取 (Model Read) | 三步向导 / 读取步骤表 / 在线-本地差异 |
| 6 | IEC 61850 IED 设备仿真工作台 | 实例列表 / 可编辑信号表 / 运行检查器 |
| 7 | IEC 61850 数据监控 (Live Monitoring) | 会话列表 / 实时表 / 锁定写值 |
| 8 | IEC 61850 数据观测台 (Observation Desk) | 变量库 / 吸附网格卡片 / 卡片属性 |
| 9 | IEC 61850 Substation Model & Telemetry Workbench | 用户额外生成的概念屏（现有外壳的另一种表达，评审时对比参考） |

## 文件

- `prompts.md`：各屏完整提示词（可复现、可微调后重新生成）

概念屏只用于判断气氛与信息密度；控件字段、状态机、尺寸与 token 以 `../index.html` 与 `../DESIGN.md` 为准。
概念屏中的图标与字体为近似值，实现时使用 `../icons/` 下的正式图标。

## 已下载的概念屏原图

`stitch/screens/`

| 文件 | 屏 |
| --- | --- |
| `scl-analysis-v1.png`、`scl-analysis-v2.png` | SCL 分析工作台（两个版本） |
| `model-read.png` | 模型读取 |
| `ied-simulator.png` | IED 设备仿真 |
| `live-monitoring.png` | 数据监控 |
| `observe-desk.png` | 数据观测台 |

`index.html` 第 8 节已内嵌这些原图，可直接在本地预览（无需联网、无需登录 Stitch）。
