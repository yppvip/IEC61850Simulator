# 单位规则 unit-0.1（T11.0 冻结）

2026-11-29。只读离线规则子集，不是完整 IEC 61850 CDC/NSD 或 XSD 校验器。没有设备在线证据，不输出工程修改许可。版本标识与基础规则 0.2、MMS 规则 mms-0.1 独立。

## 适用矩阵

| 规则 | 适用范围 | 行为及限制 |
| --- | --- | --- |
| UNIT001 真实类型链 | 同快照 LN、DO/SDO、DA/BDA 和唯一 MemberType 引用 | 实例/类型/枚举候选不唯一时停止；不依据类型 ID、IED 名或文件名特判 |
| UNIT002 值来源 | units.SIUnit / units.multiplier | 实例唯一 Val 优先；无实例 Val 才查模板 Val；无效、重复、数组或定值组不回退遮错。两字段分别取来源 |
| UNIT003 枚举解释 | 实际 BDA 引用的唯一 EnumType | 完整 literal 与严格十进制 ord 兼容解释分别核对。两种解释冲突、重复 ord/literal 则歧义；空 literal 和缺少 Val 分开；数字兼容不证明词法合规 |
| UNIT004 幅值 | MV 的 mag/instMag/subMag、CMV 的 cVal/instCVal/subCVal.mag、SAV 的 instMag、ASG 的 setMag | 必须核对实际结构和数值叶 f/i、有效 FC（测量 MX，ASG 的 SP/SG/SE）；units 必须为 CF Struct，其子为实际 Enum。其他分支不套单位 |
| UNIT005 相角 | CMV 的 cVal/instCVal/subCVal.ang，实际结构数值叶 f/i | 不继承幅值 units；仅显式支持的 2007/B/4 子集提供 deg 的规则解释。缺省/未知版本保留“相角单位待确认”，原单位配置可查 |
| UNIT006 无倍率默认 | 显式 2007/B/4、结构和枚举无冲突、multiplier 没有文件 Val | 单列规则默认 n=0，origin=RuleDefault；rawPresent=false；不是实例值/在线值。存在无效/歧义值时禁用默认 |
| UNIT007 组合 | 已解释单位及已核对的 multiplier literal/ord 对 | 指数为精确整数，显示 10^n × (unit)。仅简单允许集合使用前缀缩写；复合/幂单位、kg、dB/dBm 保留乘式。无量纲不自动变百分比 |
| UNIT008 来源 | 当前 SourceIndex、声明节点、引用及规则 | 只提供真实标签起始行；规则不制造源码行号；同值不同来源保留 |
| UNIT009 受限 | 单请求最多 100,000 工作单元，200 行/页，64 候选，路径 2,048，类型深度 32 | 受限总数为已观察下界。未完整构建的单位项不发布；不能按截断页面作全部结论 |

显式 2007/B/4 为本项目确认的窄规则配置，不代表 SCL 根版本已确认所有模型命名空间版本。其他版本仍可查实际单位声明和枚举，标兼容/版本未确认；不采用规则默认或相角推断，不声明标准合规。模板未绑定实例时只交付模板证据，不绑定第一个使用者。复合对象可按实际 SDO 有界展开单位配置，不给父对象挑第一个单位。

SIUnit 的最终名称取实际 EnumVal literal，不使用全局 ord 表替代文件类型；不识别的自定义 literal 保留“文件枚举值”，不能自动得到物理含义。multiplier 的 ord 必须是已支持指数，literal 也必须与该指数的已支持前缀一致（0 对应空 literal），否则只保留原声明。scaleFactor/offset、magSVC/angSVC、CT/PT 与 SV 比例只列相关配置，不能混入 multiplier。

本子集可组合的 SIUnit literal 为：空 literal、m、s、A、V、W、VA、VAr、Hz、ohm、F、H、S、J、Pa、kg、deg、rad、°C、dB、dBm、m²、m³、m/s、V/Hz、Wh、VAh、VArh。其他 literal 的实际枚举、原值与位置仍可查，组合语义标 Unsupported；这包括尚未纳入子集的标准单位，不能将 Unsupported 判为文件错误。单位缩写只使用代码中的简单允许集合和已支持前缀，其余组合保留精确乘式。

UNIT006 的当前实现还要求唯一 multiplier BDA 及其实际枚举具有唯一的空 literal / ord=0；BDA 本身未声明时保留 Missing，不借默认规则补造属性。实例数组 ix 沿用现有解析的严格数字语法；不可信选择器阻断实例值与模板回退，不能按数值宽松解析后选中另一个元素。

对象级结果提供最多 200 项实际适用字段映射，分别标记采用对象单位的幅值/定值与使用独立规则的相角；缺失类型、循环、路径/深度或条目上限使 applicationsComplete=false，不把未覆盖字段算作不适用。独立查询总预算仍限制全部目标解析、枚举解释及适用字段展开。

在线定值页复用已核对的 `ASG.setMag` 单位适用路径。在线单位和倍率原码须各自匹配文件所引用的唯一枚举；复用本页的物理单位和倍率允许集合。检查器分别保留在线码、使用的文件枚举行和文件单位计算的来源。文件规则默认只归入文件证据。 [定值页证据](Tasks/Task2.md#8-task22-定值页与证据)

## 编辑允许矩阵（只读证据与隔离原型门槛分开）

| 条件 | unit-0.1 结论 |
| --- | --- |
| 明确的实例/类型 valImport=false | ProposedChangeOnly；不得用 Set 推翻 |
| 已支持版本且有效声明 valImport=true | 记录 DeclaredImportable；仍不是完整可写许可，T11.3 原型另核对设备约束、实际数值分支、可信区间、影响和事务校验 |
| valImport 缺省、版本未知、声明冲突或词法异常 | Unknown/ProposedChangeOnly；不把缺省当 true |
| RO / Set / Conf | 原样记录，与 valImport 分列；不从 valKind 单独授权或禁止离线修改 |
| 真实样本 | root 未显式版本；相关单位 DA/BDA 与实例 DAI 未写 valImport，也无模板 Val；没有已核实写入许可 |

## 合成样本与验收输入

T11.1 使用 `tests/fixtures/scl/Task11Units.scd` 为基样，在测试中派生负例，覆盖实例与模板、缺失与空值、符号与 ord、相角与幅值、未入数据集、复合对象、同名不同 FC、重复类型/枚举、数组/定值组、不同 IED/AP/Server、未知版本和查询预算。该自建样本的显式 valImport=true 与独立演示设备约束用于隔离导出实验，不表示所有工程允许修改。本规则投影的 writable 仍为 false；正式修订页的写入决定由独立编辑服务重新核验。正式导出默认关闭，开启构建选项也仅匹配冻结自建样本约束；真实文件不因用户填写依据而获得许可，不能以只读规则状态作为写权限。

T11.0 新增路径目标预先冻结：本机指定文件单目标单位查询端到端后台 P95 ≤500 ms，合成单目标 ≤250 ms；均使用 100,000 工作预算且不得 GUI 解析。T11.0 当时没有单位 UI；单位 UI 验证单列摘要、详情、组成图及返回的实际可见时间，作为后续增量参照，不把后台时延或首次观测值写成预先约定的 UI 性能通过。导出使用独立编辑服务及约束。旧路径保留 Task11 的 +15% 增量建议门槛。

## 核对来源

后续修复：未知版本的相角即使保留了对象幅值 SIUnit 证据，也不得将其作为摘要或角度单位回退。当前显示“相角单位待确认”，仅已确认支持规则给出 deg。单位修订服务可为已有唯一单位 DAI 补 Val，但不能把无 Val 自动当零、无量纲或设备缺陷；补值与替换单列，版本/valImport/设备约束/完整影响照常核验。

- [Schneider 官方 MultiplierKind 说明](https://productinfo.se.com/masterpactmtz-iec61850/masterpact-mtz-iec-61850-communication-guide/English/MTZ%20IEC%2061850%20Communication%20Guide_Bookmap_0000350650.xml/$/LogicalNodeREF_0000359142)：multiplier 为十进制指数；仅作规则核对，不复制为全局 SIUnit 枚举全集。
- [GE Vernova P142 官方 MICS，1.6.6 Vector](https://www.gevernova.com/electrification/sites/default/files/2025-10/P142-MC1-EN-91-1-GEV.pdf)：mag 与 ang 独立，Vector 相角使用 degrees。实现仍核对真实类型结构及支持配置，不按厂商匹配。
- [Tissue 804](https://iec61850.tissue-db.com/tissues/804)：valImport 的工程语义，区别于在线 valKind。
- [Tissue 690](https://iec61850.tissue-db.com/tissues/690)：既有带前缀单位的兼容边界，不对单位无条件拆解。
- [Tissue 1983](https://iec61850.tissue-db.com/tissues/1983)：仍有 CF 初值讨论；不据此把文件缺 Val 判为零或自动补值。

本轮没有引入 schema、NSD、第三方库或独立程序，不修改依赖记录。相应版本的完整标准模型规则仍需后续独立扩展；所有未实现项如实保留。
