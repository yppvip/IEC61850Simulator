# 模型读取演示样例

`ModelReadSample.icd` 为本仓库自建冻结样例，版本 `2007/B/4`，namespace `http://www.iec.ch/61850/2003/SCL`，唯一开放组合为结构 / 数据集 / 报告均选中。通过 `res/ModelRead.qrc` 内嵌，不从 design 或用户设备生成。

SHA-256：`55824251e4e55f663364c0713c6e83e69ef629310ebc77d6de8a9c8310cdac64`。

样例带 `IEC61850Simulator.DEMO` Private 声明及 DEMO IED/报告标识。服务每次预览和导出均核验冻结散列；未完整结果或其他选项组合不输出 ICD。导出使用新建文件语义，拒绝覆盖已有路径。演示 JSON 报告另行标记来源、会话、脚本场景、完整性与未执行的真实匹配/网络能力。

`ModelReadServiceTest` 验证本仓库 SCL Reader 可解析、节点数一致、字节不变、支持组合和覆盖/路径失败门槛；这不是完整 XSD/CDC、厂商导入或设备读取验收。真实目录发现、信息补全、差异匹配和 ICD 生成器仍未接入。
