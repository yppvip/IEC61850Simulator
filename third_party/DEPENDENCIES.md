# 第三方依赖记录

库源码随仓库保存在 `third_party/`；固定版本及许可证必须保留。构建产物位于 `build/`，独立运行的工具位于 `tools/`。

| 依赖 | 固定版本 | 仓库目录 | 许可证 | 集成方式 |
|---|---|---|---|---|
| Qt Advanced Docking System | 5.0.0 | `Qt-Advanced-Docking-System-5.0.0/` | 见该目录 `LICENSE` 与 `gnu-lgpl-v2.1.md` | CMake 子目录，动态库 |
| hiredis | 1.3.0 | `hiredis-1.3.0/` | BSD-3-Clause，见 `COPYING`；适配器另保留各文件声明 | CMake 子目录，静态库 |

## 模型读取内部实验依赖

| 依赖 | 固定来源 | 许可证 | 当前用途 |
| --- | --- | --- | --- |
| libIEC61850 | `6e265c54af66ea686453b6d31c4dcce1cf7ad2bd`，`v1.6_develop` 开发提交。版本宏仍报 1.6.2 | GPLv3，见 [COPYING](libiec61850-6e265c5/COPYING)；归档内保留各子组件原始声明 | 内部实验用途。只读客户端 `IEC61850_ENABLE_MODEL_READ_ONLINE` 和回环仿真服务 `IEC61850_ENABLE_IED_SIM_MMS` 独立门控，任一启用即构建同一静态库；直接 CMake 默认两者关闭。 |

源包存于 `third_party/libiec61850-6e265c5/`，拉取自官方仓库该提交的源码归档。SHA-256 为 `726FA46A8899705F18263658EB6BA534A653844838CB8F50C1F42DA2FC19AB2C`，备份与验证用归档一致。上游源码未作补丁。 [固定提交](https://github.com/mz-automation/libiec61850/tree/6e265c54af66ea686453b6d31c4dcce1cf7ad2bd) · [探针说明](../tests/prototypes/modelread_p0/README.md)

启用后 CMake 核验归档并在构建目录解包。应用使用 MMS 客户端关联、名称分页、变量类型、数据集成员目录和只读控制块查询。P3 的发现复用名称目录与短关联，SCL 对照和 CSV 使用 Qt 及现有应用服务。二层及可路由 GOOSE/SV 的收发在构建中关闭。Qt 和 Windows 运行时由原有部署目标处理。 [P3 SCL 对照与限定发现](../docs/Tasks/Task1.md#11-p3-scl-对照与限定发现)

P4 内部验收使用此固定提交的静态链接构建，运行包依赖和逐文件散列记录于本地验收清单。 [P4 交付](../docs/Tasks/Task1.md#12-p4-内部验收与交付)

Task3 的本地术语查询使用选定 Qt 工具链的 QtSql 和 QSQLITE。UCRT64 验证使用 Qt 6.12.1，`sqldrivers/qsqlite.dll` 由 DeployRuntime 部署，`libsqlite3-0.dll` 由递归依赖检查纳入。构建数据库使用 Python 3.8+ 标准库 `sqlite3`，术语源数据随仓库维护。 [Task3 P2](../docs/Tasks/Task3.md#9-p2-采集与证据)

Task5 T5.5 内部运行包沿用既有依赖及在线只读 MMS 构建配置；包内保留 QSQLITE 插件、术语数据库、实际运行 DLL、Qt/ADS/hiredis/libIEC61850 及工具链依赖许可证。独立 XML 验收脚本仅使用 Python 标准库，未进入应用运行包。综合交付与证据见 [Task5 T5.5](../docs/Tasks/Task5.md#t55-综合质量验证与交付)。

## Task4 T4.0 回环技术探针（2026-12-17）

服务端复用已有 libIEC61850 归档、校验值及关闭二层和可路由 GOOSE/SV 的构建选项。独立客户端使用 IEC61850bean 1.9.0 和 ASN1bean 1.12.0（Apache-2.0），搭配 SLF4J API/NOP 1.7.25（MIT）。ECJ 4.6.1（EPL-1.0）只负责编译探针 Java 文件，验证使用现有 Java 8 和 Python 3。脚本从 Maven Central 获取这些固定版本，核验 SHA-256，或从本地目录读取并核验相同文件。JAR、库构建和产物存于各次本机 build 目录。探针无需安装驱动，也未将客户端、编译器或协议服务加入主程序构建。 [复跑脚本](../tests/prototypes/iedsim_p0/RunIedSimProbe.ps1) · [IEC61850bean](https://central.sonatype.com/artifact/com.beanit/iec61850bean/1.9.0) · [ASN1bean](https://central.sonatype.com/artifact/com.beanit/asn1bean/1.12.0) · [SLF4J 许可证](https://www.slf4j.org/license.html) · [ECJ](https://central.sonatype.com/artifact/org.eclipse.jdt.core.compiler/ecj/4.6.1)

T4.2 的 `IedSimMmsCore` 服务端使用同一固定协议库和 Windows TCP 归属查询，独立客户端测试复用经 SHA-256 核验的 T4.0 JAR。无新增协议库或驱动依赖；Java、ECJ、Python 仅用于互操作测试。 [T4.2 复跑脚本](../tests/prototypes/iedsim_t42/RunInterop.ps1)

T4.3 在 Qt 工作台接入同一 `IedSimMmsCore`，并使用同一批固定 JAR 与 ECJ 编译独立测试客户端。内部工作台复跑脚本核验依赖哈希、记录构建开关及被测程序哈希，Qt 测试以清洁 PATH 运行。 [T4.3 复跑脚本](../tests/prototypes/iedsim_t43/RunInterop.ps1)

T4.4 使用同一固定库的报告、选择/执行及关联状态机，独立测试覆盖 URCB 双关联、单客户端 BRCB 和 SPC normal 控制；受固定库 Owner 的 IP 语义约束，回环 BRCB 独立限制为单客户端。复用 T4.0 校验 JAR 和编译器，记录 fixture、测试程序及依赖 SHA-256，无新增驱动或依赖。 [T4.4 复跑脚本](../tests/prototypes/iedsim_t44/RunInterop.ps1)

T4.5 内存预演使用自有 BER 编码和 Qt 时间/字节处理，复用现有独立 Beanit 客户端校验 MMS 控制反馈。Windows 本地驱动只读检查发现 WinPcap 4.1.0.2980，未检测到 Npcap 和 Tshark。该版本仅作为环境记录，未选作二层发布依赖。隔离网卡、Npcap 驱动/SDK 版本与许可和独立捕获工具仍需实机评审。 [T4.5 记录](../docs/Tasks/Task4.md#t45-goose-内存预演)

T4.7 复用 T4.0 固定 JAR、ECJ 和回环服务，独立负载与生命周期脚本仅用于验证。内部包含已部署的 Qt、ADS、SQLite、依赖及许可证，MMS 服务与在线读取均启用，单位导出关闭。 [性能复跑入口](../tests/prototypes/iedsim_t47/RunPerformance.ps1) · [内部交接](../docs/Task4Handoff.md)

T4.6 SV 离线档使用 Qt 字节序工具、自有 BER 帧布局和 C++ 数值计算，独立参考解码器使用 Python 标准库。复跑脚本保存测试二进制、夹具、解码器和内存帧的 SHA-256。二层驱动及实机联调暂缓。 [T4.6 复跑入口](../tests/prototypes/iedsim_t46/RunPreview.ps1)

## Task12 T12.0 依赖核查（2026-12-01）

独立基线及探针复用 Qt 6.12.0 / GCC 16.2.0、仓库 QtADS 5.0.0 与 hiredis 1.3.0，没有新增库、字体或独立运行工具。探针在 `tests/prototypes/task12/` 独立构建，导入本轮 Debug ADS 库，不向正式构建添加依赖。双主题图标先使用现有本地图标 PNG，物理像素/DPR 解析路线通过四档程序驱动缩放；不分发新的图标库。本机未安装 QtSvg 和 LinguistTools，后续如引入须另记固定版本、来源和部署验证。本轮冻结依赖清单在 `build/task12-t120/frozen-baseline/manifest.json`，不作为包含完整许可证的发行包。详情见 [T12.0](../docs/Tasks/Task12T12.0.md)。

## Task12 T12.1 正式资源（2026-12-01）

T12.1（2026-12-01）继续复用现有 Qt/ADS/hiredis，没有新增第三方库、独立依赖程序或字体。正式资源机械复制 90 个项目自有双主题 PNG 与已有七档 ICO，来源/散列/生成命令见 [res/ui/README.md](../res/ui/README.md) 和 `manifest.json`；图形源及原设计包不变。Ui_en.json 为项目内置译文，经 scoped QTranslator 使用，不依赖 LinguistTools；图标经 QIconEngine 选择物理像素，不依赖 QtSvg。当前构建部署及仓库外运行核对见 [T12.1](../docs/Tasks/Task12T12.1.md)，这些记录不代替正式发行时完整许可证核对。

## hiredis 来源与完整性

- 上游：[redis/hiredis](https://github.com/redis/hiredis)，标签 `v1.3.0`。
- 下载：[v1.3.0 源码归档](https://codeload.github.com/redis/hiredis/tar.gz/refs/tags/v1.3.0)。
- 下载归档的 SHA-256：`25cee4500f359cf5cad3b51ed62059aadfc0939b05150c1f19c7e2829123631c`。
- 导入完整归档源码，无功能补丁；仅将 `hiredis.targets` 的 UTF-8 BOM/CRLF 规范化为无 BOM/LF。原始文件名和版权声明保持不变。
- 关闭 SSL、上游测试、示例及 NuGet 打包；当前仅调用连接、PING 命令及响应解析 API。应用不依赖 hiredis DLL。
- Qt Concurrent 来自项目现有 Qt 安装，与 Qt Core/Widgets 使用同一工具链。
- 上游目前将 Windows 列为社区尽力兼容平台；本项目已在当前 MinGW64 工具链验证，升级时应重新验证，不能据此推定其他 Windows 工具链已支持。

`tools/Redis/` 为用户正在迁移的工具分发内容；本次不调整其版本、二进制、配置或 PID 跟踪状态。后续迁移完成时应补齐该工具包的来源、校验值与许可证记录。

## Windows Qt 运行时部署

Qt 和 MinGW/UCRT64 运行时来自本机所选工具链，未作为库源码新增到仓库。`DeployRuntime` 从同一 Qt/编译器安装复制 Qt 插件及递归 DLL（例如 ICU、FreeType、HarfBuzz、GLib、图片与压缩库），避免依赖开发终端的 PATH；实际版本随该 Qt 安装确定，不得混用 MinGW64 与 UCRT64 的二进制。生成文件仅保存在忽略的 `build/<构建目录>/bin/`。该开发部署步骤不生成包含全部许可证的正式发布包，正式分发仍需按实际工具链包补齐相应来源、版本和许可证。

## Task12 T12.2 布局与外壳（2026-12-01）

继续复用 Qt 6.12.0 / GCC 16.2.0、QtADS 5.0.0、hiredis 1.3.0。外壳、布局备份、auto-hide 控制和临时面板均使用现有 Qt Widgets / ADS，没有增加库、字体、独立工具、网络下载或运行时服务。库源码和许可证仍在 third_party；tools/Redis、运行配置与迁移均未修改。验证和部署记录见 [T12.2](../docs/Tasks/Task12T12.2.md)。

T12.2 用户拖动/固定/保存/重开回归复现 QtADS 5.0.0 延迟 tab 滚动访问失效指针（0xc0000005）。本轮仅在 `DockAreaTabBar.cpp` 将该延迟引用改为 QPointer，并确认 tab 仍属于原 tab bar；上游版本仍固定 5.0.0。原始源码（带版权头）、原/新 SHA-256、精确 patch 与原因保存在 [本地修补记录](patches/QtADS-5.0.0/Task12TabLifetime/README.md)。原许可证保留；没有新增依赖。只重编 task12-t122，不覆盖历史冻结 DLL。
