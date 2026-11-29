# T11.3 · 隔离的单位修订与写入原型

2026-11-29，C 盘工作区、Qt 6.11.1 / GCC 16.2.0。**T11.3 隔离原型及下述支持子集验证已完成**，独立构建 `build/task11-t113/`。正式程序仍只读；不标 T11.4/T11.5 或 Task11 整体通过。T11.0–T11.2 的冻结/最终构建不回编。

## 交付边界

根选项 `IEC61850_BUILD_SCL_EDIT_PROTOTYPE` 默认 OFF。开启后才生成 `SclEditPrototypeCore`、`SclUnitEditPrototype`、`SclUnitEditPrototypeTest`；写入代码没有加入 `SclAnalysis`、`SclApplication` 或正式 GUI 的源列表。正式程序没有修订入口、编辑会话或写入能力；T11.4 独立实施。

原型 CLI 的外部工程入口只输出 JSON 提案。`--demo` 只使用 SHA-256 冻结的自建 `Task11Units.scd`，为该合成模型提供明确的演示设备约束，写出新副本和记录；不将自建模型的约束用于真实工程。设备约束包含文档对象/指纹、IED/AP/Server、受支持 literal 列表及证据，与 XML valImport 分开核验，不提供覆盖真实工程许可的强制开关。

支持的写入子集为：显式 2007/B/4、唯一 MV/CMV/SAV/ASG 实例对象及实际适用数值分支、无数组/定值组、已有普通文本 Val、UTF-8（可带 BOM），字段仅 `units.SIUnit` 与 `units.multiplier`，一事务最多两个变更。选择必须来自实际唯一 EnumType literal 与 unit-0.1/设备允许集合；输出不采用数字 ord 兼容写法。显式禁止、缺省或冲突 valImport、未知/多层 valKind 语境、模板值、缺节点、未知扩展、签名保护、CDATA、实体、混合内容、自闭合 Val、未知单位实例属性和受限影响均只保留提案。RO/Set/Conf 本身不赋予写入许可。

本机原子发布仅开放 Windows 本地固定 NTFS 卷、240 字符以内的普通驱动器路径，拒绝 UNC、设备路径、流、重解析路径、已有目标及源样本目录。文件符号链接创建因系统权限不可用，未标该原生用例通过；目录 junction 的真实重解析路径和硬链接另行验证。所有重解析路径均在本原型写入支持子集之外，不在缺少权限时修改系统策略。

## 模块和事务

- `SclSourcePatch.*` 是仅 Qt Core 的受限词法工具，复用 Reader 的真实字节锚点和命名空间身份，扫描带引号的开始标签、普通文本及配对结束标签。核验解析文本与原字节（含 XML 换行规范化）、预期旧字节和 SHA-256；不从字符偏移推算，不按全局正则替换。最多两个不重叠补丁，从后向前应用，修改外字节保持原样。
- `SclUnitEdit.cpp` 在后台校验对象身份、单位结构、真实枚举、版本/导入声明和独立设备约束，计算适用数值、原始 FCDA、报告/GOOSE/SV 静态使用方、关联数值/缩放人工核对项。模板复用按真实类型身份记录信息，不按相同字符串扩大修改范围。只有 Val 发生 XML 变化；单位展示/检查重新投影，物理数值不自动换算。
- 查询共享 100,000 工作单元；成员/人工核对/模板上下文预览最多 200，静态使用方最多 512。达到上限或遇到可能受影响的未确定成员/使用方时 incomplete，禁止输出 SCL，不将截断清单当作完整影响。草稿全量重建另按现有 Reader/各索引预算及取消检查。
- 候选重新构建基础引用、浏览索引、信号目录、MMS 及单位投影。逐节点、属性、文本白名单、引用状态/候选、FCDA 序号和 MMS 映射核验不变量；基础/MMS 诊断按原始稳定身份、规则、字段及内容比较，忽略随补丁变化的源码行号。新 literal 和组合结果必须与提案一致。
- `SclEditSession` 用 editRevision 管理至多 64 个命令历史，单对象一/双字段事务、重复修改、撤销和重做均从原始字节重建。只保留原始和一个已交付草稿，一个活动任务加一个最新待处理请求；过期结果、关闭和取消不得回填，撤销至原始无变更时不导出。
- `SclEditExport.cpp` 再次校验整个草稿、权限和影响，先独占预留临时名并释放预留句柄，再以关闭直接写入降级的 `QSaveFile` 在目标同目录准备字节；源文件以 Windows 共享只读句柄持有并重新计算 SHA，阻止检查至提交期间的写入/替换。editRevision 租约与提交由互斥保护，Windows 无替换重命名原子发布新目标，目标在最后检查后被创建也不会被覆盖。回读与候选指纹相同才报告副本成功；记录失败时保留 `sclWritten=true, recordWritten=false`，不误报整体成功。

提案为 `scl-unit-proposal-0.1` JSON，状态始终是建议/未应用，包含源指纹、稳定的完整目标身份、旧/新值、理由/依据、选项、影响、阻断原因、规则与检查覆盖。原值、来源、枚举 literal/ord、精确指数/因子及组合式分别记录，来源只给真实标签起始行。提案没有可信字节偏移；导入共享 100,000 工作预算并支持取消，按指纹及结构身份重新唯一解析目标，核对旧值，重新走全部门槛，不能复用持久化 NodeId 授权写入。超大/截断提案不允许导入，日志不保存整段工程原文。

XML、内部一致性、unit-0.1、影响完整性、完整 XSD、完整 CDC/NSD、厂商导入、在线验证分别列出；后四项未执行。候选输出不是标准合规或厂商接受的证明。真实 SCD 不获得写入许可，也不能以修改副本绕过。

## 验证材料

| 验证 | 结果与材料（均在 `build/task11-t113/`） |
| --- | --- |
| 原型 ON 全量清洁 PATH CTest | 24/24，67.65 s，`ctest-on-accepted.log` |
| 原型 OFF 全量清洁 PATH CTest | 23/23，66.09 s，`ctest-off-final.log` |
| 收尾仅原型变更后的定向回归 | 34 passed、0 failed；1 个常规跳过为显式真实文件用例，`prototype-delivery-final.log`。包含记录原值/解释/覆盖及导入预算/取消负例 |
| 最终真实 SCD | `delivery-accepted/local-*.log`，十个全新进程 10/10 提案保存及拒绝 SCL 写出；源 SHA 前后相同 |
| 最终合成修订 | `delivery-accepted/demo-*/`，10/10 双字段修改、重新解析、另存、记录与回读 SHA 核对；每轮完整 stdout/stderr/退出码均保留 |
| 默认关闭、链接/二进制隔离 | fresh `build/task11-t113-default/` 未传开关时为 OFF，无编辑目标；`isolation.json` 记录正式链接命令/符号不含编辑代码，ON→OFF 的 64 项正式产物指纹不变，收尾原型变更后再核对仍一致 |

指定 SCD 为 `D:/3Document/实验室20190101.scd`，完整入口 `PL2201A / S1 / PROT / RFLO1 / LinLenKm`。原 SHA-256 `1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe` 未变；未传任何设备写入约束，版本/导入能力及受限影响等阻断保留。CLI 实际提案另在 `local-delivery/proposal.json`，仅本地构建材料，不提交工程原文或提案中的工程字段。

正反例覆盖 UTF-8/BOM、CRLF、中文、前缀命名空间、多行标签、根级原有不透明 Private 保留、单/双字段、空 literal、数字兼容原值到 literal 的明确变化、无变更、重叠/旧字节/指纹冲突、数组及单位 DA/BDA 数组、定值组、来源/权限/版本/CDC/扩展/签名负例、影响受限与未确定成员、提案重定位和旧值核验、撤销/重做/重复修改、导出排队时修改取消、关闭释放快照、同大小/mtime 外部改源、既有/大小写/硬链接/junction 目标、最后检查后的目标竞争、源文件写锁、部分写入/临时提交/记录失败。磁盘空间、写入故障使用确定性注入验证失败分支，没有实际耗尽磁盘或修改系统 ACL；直接文件符号链接因创建权限未执行，原型不支持该路径类别。

完整 ON/OFF 验收后，仅原型的记录内容、入队边界和导入预算补强，最终专属 34 用例及两组十轮针对最终二进制重跑。正式 64 项二进制/运行库始终未变；没有用前一原型的产物指纹替代最终验收。

## 性能、产物与保留记录

`Summary-delivery.json` 对最终自建样本十轮统计，P95 为 nearest rank；这是原型首次观测，不能替代真实工程写入或 GUI 可见性能。

| 原型路径（μs），中位 / P95 | 结果 |
| --- | --- |
| 支持模型范围影响分析 | 798 / 1,152 |
| 草稿重建、结构/诊断/单位复核 | 3,042.5 / 3,381 |
| 导出（含重新验证、源文件核验、发布、回读和记录） | 17,967.5 / 20,842 |

`delivery-manifest.json` 为最终 67 项清单（64 项正式程序/测试/运行库、两个原型 EXE、一个隔离静态库）。原型 SHA-256 `F895D23D5D8FEF2AEB5CF467269DE05E941E0F3EAEF515CAFC0295F084AB8441`，测试 SHA-256 `536B99A2DB05E5951C153E53F48F6A44D2F1B26188C6D24585BE76DD95BC6AAF`，与最终十轮批次一致。T11.0 的 63 项、T11.1 的 64 项、T11.2 的 64 项历史清单均核对未变。早期 `final-manifest.json`、`Summary-final.json` 为中间批次，保留但不作最终交付清单。

中间失败没有覆盖：`prototype-first.log` 的更换目标未核对旧值已修复；`ctest-on-final-v3.log` 的旧 RedisStartup 单次失败在 `redis-recheck.log` 及最终 ON/OFF 全量复核通过，原因未稳定复现，未修改 Redis 或放宽超时。`prototype-verified-recheck.log` 暴露 Windows 临时预留对象存活期阻碍 QSaveFile 提交，收窄生命周期后完整复测通过。`demo-delivery/round-05` 留下副本而未完成记录，原脚本未先保存 stdout，原因不可追溯，该批不计通过；新增 `RunSclTask11EditAcceptance.ps1` 先保存完整返回和退出码再判失败，最终新批 10/10 通过。记录内容和预算补强前的完整批次也保留，不能混算最终性能或指纹。

T11.4 正式 UI/修订会话接入、T11.5 综合产品闭环、独立人工及初学者、实体跨屏、高对比、完整 XSD/CDC、厂商导入和在线验证继续待测或未实现；不冲销 Task3/5/6/10 及 P7 的历史边界。本阶段没有新增第三方库或独立依赖，不迁移 tools/Redis、不改运行配置。

## 复跑

```powershell
# UCRT64 工具链配置；运行使用部署 bin 和 Windows 系统 PATH。
cmake -S . -B build/task11-t113 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DIEC61850_BUILD_SCL_EDIT_PROTOTYPE=ON
cmake --build build/task11-t113 -j 6
ctest --test-dir build/task11-t113 --output-on-failure
./build/task11-t113/bin/SclUnitEditPrototype.exe --demo build/task11-t113/demo-new
./tests/integration/RunSclTask11EditAcceptance.ps1 -BuildDirectory build/task11-t113 -OutputName acceptance-new -ScdPath 'D:/3Document/实验室20190101.scd' -Rounds 10
$env:IEC61850_LOCAL_SCL='D:/3Document/实验室20190101.scd'
./build/task11-t113/bin/SclUnitEditPrototypeTest.exe LocalProposalOnly -o build/task11-t113/local-new.log,txt
./build/task11-t113/bin/SclUnitEditPrototype.exe --source 'D:/3Document/实验室20190101.scd' --ied PL2201A --ap S1 --ld PROT --ln RFLO1 --object LinLenKm --si m --multiplier k --reason '只读提案验收' --basis '仅验证流程，不构成工程纠错依据' --proposal build/task11-t113/local-new.json
```

输出目录和提案名需使用新名字，保留失败批次与旧材料。`--demo` 不覆盖既有文件。未开启选项时没有这些原型目标；正式产品接入、独立人工、十轮正式修订产品闭环和综合性能仍由 T11.4/T11.5 及历史任务各自验收。
