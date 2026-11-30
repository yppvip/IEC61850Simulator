# SCL 自建测试样本

这些样本由项目自行编写，没有复制真实工程 SCD 内容。所有名称、地址与报告标识均为合成数据。`Manifest.json` 是 P0 的固定清单，记录命名空间敏感的元素计数、XML 是否良构，以及后续规则的预期方向。

“Minimal”表示面向解析原型的精简输入，不表示已经通过 IEC XSD 或完整标准必需对象检查。所有样本均未执行 XSD 校验；`plannedRules` 不是当前测试已经产生的诊断，也不是完整诊断集合。

| 文件 | 用途 |
|---|---|
| Minimal.scd / Minimal.cid / Minimal.icd | 相同内容、不同后缀，准备文件入口和解析测试；不据后缀推定内容版本或合规性 |
| NamespaceAlias.scd | 全部标准元素改为 `s:` 前缀，语义计数保持不变 |
| NamespaceCollision.scd | Private 中包含扩展命名空间的 IED/DataSet/ReportControl，同名扩展不能计为标准对象 |
| MissingType.scd | LN 引用未定义的 lnType；P2 预期 TYP001 |
| DanglingDataSet.scd | 两条报告及 GOOSE/SV 控制块引用不存在的数据集；P2 预期 REF001 |
| DuplicateDataSet.scd | 相同 LN 下重复定义数据集，其中一个为空；P2 预期 KEY001、ENG001 |
| UnknownVersion.scd | 根缺 version/revision/release；Header 的版本不能替代标准版本 |
| UnknownDialect.ccd | 人为构造的非 SCL 根与命名空间，只测试“不识别”分支，不代表任何厂商的 CCD 格式 |
| Truncated.scd / Empty.scd | XML 不完整 / 零字节输入，预期 XML002 / XML001 |
| IedBrowsing.scd | 两个业务 IED 与空 IED、共享/未使用模板、通信归属、跨 IED ExtRef；用于浏览范围、Tab/成员选择和历史回归 |
| Task7Navigation.scd | T7.0 导航样本：两个报告共用数据集、不同 LD/LN 下同名数据集、重复 FCDA、DO 级与未解析成员、GOOSE 使用方及客户端声明；不作为 XSD 或在线行为证明 |
| Task8Voltage.scd | T8.0 MMS A 相电压样本，覆盖幅值、相位、跨 IED 同名路径、未入数据集、缺相位与独立定值。缺相位对象带一条故意保留的未解析 FCDA。 |
| Task10Evidence.scd | T10.1 来源与独立数据集关系样本：精确/结构/对象覆盖、重复 FCDA、显式空与未声明 daName、无使用方和 GOOSE/SV 使用方、MV/CMV 结构、实例缺省和数组选择；不是完整 XSD 或在线服务样本。 |
| Task11Units.scd | T11.1 单位基样：原值 literal/ord、实例/模板/默认、空值与无效值、幅值/相角/定值、复合对象、重复成员、数组选择和多 AP/IED 范围；测试派生歧义及取消负例，不代表工程可写或完整 XSD/在线验证。 |
| Task11UnitsMissingValues.scd | 从自建 Task11Units 派生：PhV.phsA 的单位 DAI 已存在但没有 Val，同时去除共享 SIUnit 模板初值。用于有显式合成工程约束的补值/另存闭环、节点身份映射和权限负例；源 SHA 固定，不包含真实工程内容，不代表真实设备许可。 |

正向基样包含显式 ldName、一个缺 daName 的 DO 级 FCDA、重复 FCDA（保留顺序）、前向类型引用、配置初值、BRCB/URCB、indexed 与缺省 rptID、GSE/SMV 配置。它不覆盖完整类型/数组/ExtRef/多 AP/编码矩阵。

P0 的 `SclFixtureBaselineTest` 使用 Qt 自带流式读取器检查清单、XML 状态、根和计数，尚未调用产品解析器或验证语义诊断。P1/P2 应复用这些输入建立独立的模型和规则断言，再补充结构数组、循环、作用域、编码、DTD、资源限制等样本。

真实工程文件只用于本地可选验收，不提交、上传或作为 CI 必需文件。可运行 `scripts/MeasureSclBaseline.ps1` 将本地统计写入被忽略的 `build/`，详见 [P0 验收记录](../../../docs/Tasks/Task1P0.md)。
