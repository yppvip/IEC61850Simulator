# 单位后续修复：相角摘要与已有 DAI 补值

2026-11-30，用户先要求分析两个真实对象，再授权“先修正相角；评估必要性后扩展已有单位 DAI 缺 Val 的事务能力”。本轮在 `D:/Code/IEC61850Simulator/`、Qt 6.12.0 / GCC 16.2.0 独立 Debug 构建，不覆盖 T11.4 产物，也不进入 T11.5 综合验收。

## 判断与范围

ICD 的 `TEMPLATEPROT/MMXU1.PhV.phsA.cVal.ang.f` 已被后台正确识别为相角。文件没有显式 version/revision/release，当前规则将其置为“相角单位待确认”；但摘要在组合值为空且 multiplier 缺失时，又采用了保留作关联证据的幅值 SIUnit=`V`，形成错误显示。这是共享展示回退缺陷，不是旧路径缓存将 ang 解析为 mag。

修正后的共享 Summary 对未确认相角显示“相角单位待确认”，只让明确采用对象单位的幅值/定值/对象语境使用倍率缺失的摘要。已确认支持规则的 deg 保持，未擅自选择 deg/rad。幅值仍显示 `V · 倍率未确认`。关联的幅值原值仍保留，字段说明明确“不适用于该相角”，不把原文事实删除或改成角度。

SCD 的 `PL2201BPROT/TVTR1.VRtg.setMag.f` 属于 ASG/SP。units 类型、SIUnit/multiplier 定义和实例 DAI 都已存在，两个 DAI 均无 Val，也没有模板初值。它是“文件未声明值”，不是已证明没有物理单位或设备配置错误。

已有字段补值有实际用途，不能用替换已有值覆盖此需求；因此本轮实现窄范围的 insertVal。只给唯一、已有的 SIUnit/multiplier DAI 补 Val，不创建 units、DAI 或模板节点，不猜值，不换算定值，不因为显示为空就自动填零或无量纲。设备工程权限、版本与完整影响仍是独立条件。

## 实现

- `SclUnitPresentation` 单独保留最多 64 个同快照修订目标。修订入口不依赖是否已有可复制值，两个 Val 都缺失时也可进入。原有复制、组成图和原文入口继续按实际存在的证据提供。
- `SclSourcePatch::MakeUnitValInsertion` 从已有 DAI 的可信字节锚点核对 UTF-8、命名空间、字段/父结构、属性白名单、完整开始和结束标签。只接受自闭合或仅空白内容、没有子节点的 DAI；自闭合仅替换 `/>` 为 Val 与结束标签，成对标签只在结束标签前插入 Val。使用原前缀，纯文本转义，保留其他原始字节，包括 BOM、CRLF、空白、属性顺序及不相关注释。
- 注释/CDATA/实体/混合内容、既有子节点、未知实例属性、数组/定值组、缺失 DAI 等拒绝；现有自闭合 Val 的扩展不在本轮范围。模板初值可以作为旧值证据，但只新增实例 Val，模板字节不变；没有新增共享模板修改。
- 每次仍最多两个 Val 变更，可混合 replaceVal 与 insertVal。提案/记录的 operations 分列操作，影响中的 `changedValNodes` 与 `insertValDaiNodes` 分开：原文件没有 Val 时只记录真实原 DAI 身份，不伪造 Val 或原文行号。UI 明确显示“实例未声明 Val → 在已有 DAI 中补充 Val”。
- 新增 Val 会移动后续 NodeId。候选完整重建后先证明只增加规定的纯文本 Val，再建立旧→新节点映射；按映射检查全部原节点结构、属性、非目标文本、引用/原始 FCDA 序号/地址与诊断。候选查询使用映射后的身份，原文/表格/菜单/图仍只用原快照。没有通过名称选择首项或直接复用旧 NodeId。
- 对仅空白 DAI，解析器在“无子节点”和“已有 Val 子节点”时可能分别保留/丢弃父节点的纯空白文本表示。该父节点只允许两边都为纯空白，独立的原始字节对比继续保证原空白未改；其他原节点的文本检查没有放宽。
- 复用 editRevision、撤销重做、后台取消、提案导入重定位及原子另存。默认导出仍 OFF。ON 仅增加冻结的自建 `Task11UnitsMissingValues.scd` 工程契约，SHA-256 为 `764c01da96833faa0007ebadf3829769c7c80595e42719fbdd05c0337736c00c`；没有新建真实设备约束或强制开关。

缺值自建样本从原 Task11Units 派生，已登记 Manifest 与样本说明；原 fixture 的字节和 SHA 不变。不含真实工程内容，也不宣称 XSD 或设备验证通过。

## 验证

| 检查 | 结果与材料 |
| --- | --- |
| 相角先行门槛 | `build/task11-unit-followup/angle-gate.log`，16 passed；未知版本+缺倍率的相角不回退 V，幅值和 q 保持独立语义 |
| 最终清洁 PATH CTest，导出/原型 ON | 25/25，66.50 s；`build/task11-unit-followup/ctest-on-accepted.log` |
| 最终清洁 PATH CTest，全新默认 OFF | 24/24，66.75 s；`build/task11-unit-followup-default/ctest-default-final.log` |
| 补丁/事务 | 自闭合、成对空白、前缀/BOM/CRLF、显式空 literal、混合替换/补值、模板初值覆盖、提案重定位、撤销重做、权限/不支持结构及原有 I/O/竞态测试均通过 |
| 原生窗口 | 100%/125%/150% 合成缩放，普通/短窄 × 替换/补值，共 12/12 场景；`native-completion-final/` |
| 两个报告对象的实际 C++ 查询 | `local-icd.log`、`local-scd.log`；仅显式本地读取 |
| SCD 缺值提案与禁止导出 | `local-missing-proposal.log`，原 DAI 补值提案可保存，缺少设备工程约束等阻断保留，未产生 SCL 副本 |
| 最终指纹 | 两构建的 `final-manifest.json`，ON 66 项、默认 OFF 64 项 |

UI 流程覆盖从单位菜单进入、准备未完成时返回、缺值下入口仍存在、表单验证、失效、提案保存/失败、撤销重做、源路径拒绝、另存与记录、未改字节独立核对、原快照保持及显式打开新文档。默认关闭构建验证两个样本都只能提案。原生测试检查滚动后控件和原文光标实际可见，不仅检查模型数据。

两份真实文件始终只读，测试前后 SHA-256 相同：

- `D:/1Document/SCD/PAC-813GA-GCN-V2.02-C09BAE31.icd`：`bbf5d5a4ea0501e57681f5278ed1e8078384f8bf7ca54938362354ff7f48eecb`。
- `D:/1Document/SCD/实验室20190101.scd`：`1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe`。

实际 VRtg 仍有版本未确认、没有匹配设备工程约束及影响预算受限等阻断。实现补值不等于开放该工程导出；测试只证明可提出并记录明确的补值建议，不证明正确单位、倍率或厂商接受修改。真实文件不上传/提交，截图仅取合成文件。

## 中间结果与边界

`completion-first.log` 的成对空白和前缀/BOM/CRLF 两项最初未通过，原因是新增子节点前后的父 DAI 纯空白解析表示不同，已按上文窄范围修正；`completion-second.log` 与最终完整回归通过。`ctest-on-final.log` 初次为 24/25，唯一失败是新 fixture 未登记 inventory，补齐 Manifest 后 `fixture-inventory.log` 和完整 accepted 批次通过；未改测试断言或超时来绕过。

ON 主程序 SHA-256：`3AA7A6B3255EA7521390B750993BC4A9667A838CE4E8721B9B05E988C58DC3D4`；默认 OFF：`A1A4DAC08263E3163B3C36CC154286D200396AC6BC33BCC3BB6A96727BDF3631`。旧 T11.4 的 delivery 清单及产物仍保留，不把本次清单替代历史证据。

本轮不标 T11.5、Task11 整体、独立人工/初学者、实体跨屏、高对比或严格性能通过；完整 XSD/CDC/NSD、厂商导入和在线验证仍未执行。Task3/5/6/10/P7 历史边界保留。未引入第三方依赖，不迁移工具或 Redis，不改运行配置。

上述为后续修复交付时的阶段状态。用户随后确认大部分手验与性能可接受，要求仅完成综合回归；[T11.5](Task11T11.5.md) 已按该最新范围收尾，自动化与用户反馈分列记录，未扩大真实工程写入或历史标准/人工结论。

## 复跑

```powershell
# 使用 D:/msys64/ucrt64/bin 构建；运行 PATH 只含部署 bin 和 Windows 系统目录。
cmake -S . -B build/task11-unit-followup -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DIEC61850_BUILD_SCL_EDIT_PROTOTYPE=ON -DIEC61850_ENABLE_SCL_UNIT_EXPORT=ON
cmake --build build/task11-unit-followup -j 4
ctest --test-dir build/task11-unit-followup --output-on-failure

cmake -S . -B build/task11-unit-followup-default -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/task11-unit-followup-default -j 4
ctest --test-dir build/task11-unit-followup-default --output-on-failure

./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-unit-followup -OutputName native-completion-new -Workflow SclTask11EditWorkflow
$env:IEC61850_LOCAL_SCL='D:/1Document/SCD/PAC-813GA-GCN-V2.02-C09BAE31.icd'
./build/task11-unit-followup/SclUnitEvidenceTest.exe LocalReportedUnits
$env:IEC61850_LOCAL_SCL='D:/1Document/SCD/实验室20190101.scd'
./build/task11-unit-followup/SclUnitEvidenceTest.exe LocalReportedUnits
./build/task11-unit-followup/bin/SclUnitEditPrototypeTest.exe LocalMissingValProposalOnly
```

原生脚本使用新的 OutputName，不覆盖已有批次。默认用户程序在 `build/task11-unit-followup-default/bin/IEC61850Simulator.exe`；缺值实例通过“单位 → 提出单位修订”进入，仍按实际约束决定提案或受控副本。
