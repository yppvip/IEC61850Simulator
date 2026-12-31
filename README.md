# IEC61850Simulator

IEC61850Simulator 是使用 C++、CMake、Qt Widgets 与 Qt Advanced Docking System（ADS）构建的 IEC 61850 桌面工具。当前支持 SCL 离线解析、分析与查阅，以及本地仿真、监控和观测流程。内部实验构建支持 MMS 装置发现、在线模型与定值读取、SCL 对照、JSON 报告及分类 CSV。

## 当前能力

- 后台打开、重载、取消和关闭 `.icd`、`.scd`、`.cid`、`.ccd`，提供不可变文档快照、原文位置、类型与引用索引。
- 按工程 / IED 查阅信号、报告、数据集成员、GOOSE/SV 收发配置及 MMS 地址；支持业务 / 结构镜头、统一历史、工程搜索和当前表筛选。
- 查看声明、实例、模板、单位和引用组成证据，执行已支持规则的离线校核，导出问题与单位修订提案。受控 SCL 副本导出默认关闭。
- 六模块外壳：SCL 分析、模型读取、IED 仿真、数据监控、观测台、设置。支持独立布局、深浅主题、中英文、命令、任务和诊断。
- 仿真和监控使用本地 DEMO 服务；观测台组合只读 FILE 与本地 SIM/MON 源，保存独立场景 JSON。
- Redis 通过 hiredis 在后台执行目标地址 PING；不可用时提示故障，离线功能仍可使用。

SCL 能力覆盖已实现的规则子集，完整 XSD、CDC/NSD 和在线验证仍待补齐。DEMO 不建立设备连接，不提供真实 MMS 服务、报告订阅或 GOOSE/SV 收发。能力详情见 [功能手册](docs/FunctionSummary.md)。

从「模型读取 → 设备与连接 → 已知地址」选择实验网卡及源 IPv4，输入目标 IPv4 和端口，即可测试连接或发起读取。活动任务显示阶段、耗时、目录页、模型记录数和请求数，可从本模块各页或任务中心取消。通过「装置发现」可预览并探测最多 32 个获准地址。「在线结果」按 MMS 模型、数据集、报告、GOOSE 和 SV 查阅，支持 JSON 报告及分类 CSV。打开本地 SCL 工程后，可在「工程对照 → SCL 对照」选择 IED/AP/Server。默认构建会显示在线读取未启用。 [Task2](docs/Tasks/Task2.md)

每次手动读取在同一短关联内对计划中的定值及元数据各请求一次。完成后在「在线结果 → 定值」按数据类型、逻辑设备、逻辑节点、FC 或读取状态筛选。表中显示采集值、类型、描述、单位和上下限，选中行可查 MMS 与 SCL 来源及缺失原因。重新采集从「已知地址」显式发起。 [定值页与证据](docs/Tasks/Task2.md#8-task22-定值页与证据)

定值页可导出整份当前快照的 JSON v2 或定值 CSV。JSON 保存对话框可选兼容 v1，已有在线分类 CSV 沿用原字段。导出保留原值、界面采用的字段及来源、采集时间、组上下文和缺失原因，并使用新文件路径排他发布。 [导出与运行包](docs/Tasks/Task2.md#10-task24-快照导出与交付)

「在线结果 → MMS 模型」的描述与来源列查阅本次快照已采集的描述及当前 SCL 的精确匹配。选择一行可查看原始 MMS 引用、采集时间、SCL 文件指纹和描述所在行；切页和核对来源只查阅当前快照。 [普通模型描述](docs/Tasks/Task2.md#9-task23-普通-mms-模型描述)

原在线协议能力已通过 Task1 P4 内部验收。历次验证与当前交付记录见 [VALIDATION](docs/VALIDATION.md)。

## 文档入口

| 文档 | 用途 |
| --- | --- |
| [AGENTS.md](AGENTS.md) | AI 开发约定、调用边界与不可破坏的契约 |
| [开发说明](docs/DEVELOPMENT.md) | 当前架构、模块职责和开发流程 |
| [功能手册](docs/FunctionSummary.md) | 页面、业务语义、交互和数据关系 |
| [使用与部署](docs/Task12Handoff.md) | 启动、快捷键、能力矩阵、预算、复跑与打包 |
| [验证与后续事项](docs/VALIDATION.md) | 最近交付结果、历史未关闭项和后续方向 |
| [模型读取设计与执行方案](docs/Tasks/Task1.md) | 实验网只读连接、限定发现、模型浏览、SCL 对照及实施验收 |
| [在线模型与定值读取完善方案](docs/Tasks/Task2.md) | 模型读取退出 DEMO、在线进度、一次性定值快照及 Task2.0 实体验证 |
| [Task3 模型读取覆盖与可读性](docs/Tasks/Task3.md) | 分批读取、定值和数据集可读性改进已交付。P4 本机回归记录在线覆盖、原生 Qt 和独立包启动，保留短窗视觉与实体复验缺口 |
| [Task4 单 IED 仿真设计](docs/Tasks/Task4.md) | T4.0–T4.4 内部实验：SCL 编译、场景、回环 MMS 工作台、双客户端 URCB、单客户端 BRCB、SPC Direct/SBO normal 控制及显式反馈。T4.5–T4.6 提供 GOOSE 与 SV 内存预演，实机二层联调暂缓。T4.7 集成生成器、收藏观测及 IID 样本，内部交付范围见 [使用交接](docs/Task4Handoff.md) |
| [Task5 虚端子与虚回路分析](docs/Tasks/Task5.md) | SCL 分析内查阅输入/输出虚端子、信号级与设备级回路、单跳关系图及规则覆盖，支持双向追踪、统一原文/历史和安全 CSV。T5.5 内部质量验证与运行包见 [验收记录](docs/Tasks/Task5.md#t55-综合质量验证与交付)，独立人工复核待验 |
| [SCL / MMS 规则](docs/SclRules.md)、[单位规则](docs/SclUnitRules.md) | 规则 ID、适用范围与证据约束 |
| [第三方依赖](third_party/DEPENDENCIES.md) | 固定版本、来源、许可证与补丁 |

## 构建与运行

Windows 日常开发使用 MSYS2 UCRT64。Qt、编译器、CMake 和 Ninja 应来自同一工具链，避免混用 ABI。术语库生成使用 Python 3.8+ 的 `sqlite3` 模块，运行使用 QtSql 和 QSQLITE。安装依赖的包名见 `scripts/BuildUcrt64.sh`，在 **MSYS2 UCRT64** 终端执行：

```bash
cd /d/Code/IEC61850Simulator
./scripts/BuildUcrt64.sh
```

脚本构建 Debug 到 `build/windows-ucrt64-debug/`，默认并发 2、Qt AUTOGEN 并发 1；内存不足时用 `CMAKE_BUILD_PARALLEL_LEVEL=1` 续编。MinGW64 可使用独立的 `scripts/BuildMinGW64.sh` / `windows-debug` preset，两套构建目录不混用。其他平台的正式交付仍待验证。

默认构建的 `DeployRuntime` 目标部署 Qt 插件及递归第三方 DLL；按需补部署：

```bash
cmake --build build/windows-ucrt64-debug --target DeployRuntime
ctest --test-dir build/windows-ucrt64-debug --output-on-failure -j 1
```

`BuildUcrt64.sh` 默认启用只读在线模型读取，协议库从已校验的本地源码归档构建。需要离线构建时，运行 `IEC61850_ENABLE_MODEL_READ_ONLINE=OFF ./scripts/BuildUcrt64.sh`。实验仿真服务使用独立开关 `IEC61850_ENABLE_IED_SIM_MMS`，默认 OFF，仅绑定本机 `127.0.0.1`。内部联调使用 `IEC61850_ENABLE_IED_SIM_MMS=ON ./scripts/BuildUcrt64.sh`，在 IED 仿真模块顶部切换到 MMS 实验工作台，打开 SCL 或 `.iedsim.json`，应用场景配置并显式预检、启动。现有 DEMO 入口继续提供其本地演示流程。 [工作台与支持边界](docs/Tasks/Task4.md#t43-qt-工作台)

在「IED 仿真 → MMS 实验工作台 → 报告与数据集 → GOOSE 预演」选择控制块，预检后逐块启动。可查看成员顺序、VLAN、APPID、状态序号、重传、TTL 和最新帧。预演仅在内存中运行，二层发送关闭，MMS 开关关闭时仍可使用。 [GOOSE 内存预演](docs/Tasks/Task4.md#t45-goose-内存预演)

在「报告与数据集 → SV 预演」逐通道设置单位、每码物理量、固定值或正弦幅相及质量码。预检并启动后可推进一帧或一个周期，查看采样计数、量化结果及最新帧。使用 50 Hz、4000 samples/s、1 ASDU/frame 的未同步虚拟时钟档。 [SV 离线预演](docs/Tasks/Task4.md#t46-sv-离线预演)

直接使用 CMake 时，新构建目录中的两个 MMS 开关默认关闭，可显式启用：

```bash
cmake -S . -B build/windows-ucrt64-debug -DIEC61850_ENABLE_MODEL_READ_ONLINE=ON
cmake --build build/windows-ucrt64-debug --target DeployRuntime --parallel 2
```

启动验证须使用只含程序目录和 Windows 系统目录的清洁 PATH，具体流程见 [交接说明](docs/Task12Handoff.md)。运行 `build/windows-ucrt64-debug/bin/IEC61850Simulator.exe`，分发时保留整个目录。最近一次独立包为 `build/task12-t1210/delivery-final/IEC61850Simulator/`；本地构建产物不入库。

运行配置读取 EXE 同级 `config/Redis.json`，首次构建创建后保留本地修改。`redisWorkingDirectory` 支持绝对路径或相对此配置文件的路径。标准独立包使用 `config/Redis.portable.json` 的默认意图（`autoStart=false`），开发配置单独管理；不迁移现有 `tools/Redis/`。

## 目录

| 路径 | 内容 |
| --- | --- |
| `app/ui/`、`src/gui/` | 入口、Widgets 窗口、模型与交互 |
| `src/core/`、`src/iec61850/scl/` | 应用服务、查询投影、SCL 领域解析 |
| `res/`、`design/` | 正式资源、DEMO 样例、设计源与候选稿 |
| `config/`、`cmake/`、`scripts/` | 配置、部署及构建脚本 |
| `tests/` | 单元、集成、隔离原型与自建样本 |
| `third_party/`、`tools/` | 固定库源码与独立依赖程序 |
| `docs/`、`build/` | 长期说明与本地构建/验证证据 |

2026-12-09 文档整理已将历史任务计划和重复阶段记录合并为长期说明；旧文件可从 Git 历史查阅。`docs/` 中的 JSON 提示模板及其他 JSON 文件全部保留。后续开发同步更新对应说明，任务编号仅用于已有代码、脚本和证据的定位。
