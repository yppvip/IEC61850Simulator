# T11.1 · 后台单位证据与有界查询

2026-11-29。按 [Task11](Task11.md) 在 T11.0 基线通过后实施。**T11.1 后台功能、回归与已测旧路径增量门槛通过。没有接入单位 UI，没有写入接口，未进入 T11.2–T11.5。** 原有高级路径独立计时、人工及标准完整性边界继续保留，不标 Task11 整体通过。

## 实现

| 模块 | 职责 |
| --- | --- |
| `src/iec61850/scl/SclUnitRules.*` | Qt Core 的 `unit-0.1` 子集：实际字段/CDC/FC/基本类型的适用性、已支持前缀与指数、精确因子及安全组合 |
| `src/core/SclUnitEvidence.*` | 同快照对象证据、单位 DA/BDA/EnumType/EnumVal、实例/模板/规则默认、原值与解释、版本/权限声明及可信标签锚点 |
| `src/core/SclUnitQuerySession.*` | 规范对象键或高级节点入口，LN/复合对象按需展开；一个活动工作任务加一个最新待处理请求，独立取消与代次 |
| `SclMmsResult::workUsed` | 暴露目标解析已消耗预算，和新增单位投影共用一次请求的 100,000 上限；不另给每层一个完整预算 |

没有新建 XML 领域解析器；复用 Reader、ReferenceResolver、SclObjectEvidence、现有浏览/成员/MMS 索引。初始分析流水线未加入全量单位构建；未修改 `SclAnalysisService` 或 GUI 文件。库源码/备份和工具仍在当前 C 盘工作区的 third_party/tools，无新增依赖，不改 Redis。

单位证据保留 SIUnit 与 multiplier 的独立来源、原始文本、literal/ord 解释、候选及冲突、指数与精确十进制因子。无实例 Val 时才查模板 Val；无效/歧义/数组/定值组不退回模板遮错。空 literal 与无 Val 分开，数字 ord 兼容解释不等于标准词法通过。未知版本不使用默认倍率或相角推断，仍可查看文件实际声明。

对象级最多交付 200 项已支持分支的实际适用字段，幅值/定值标采用对象单位，相角标独立规则。循环、未解析结构或条目/路径/深度限制单列 `applicationsComplete=false`。单位表达不执行数值换算；scaleFactor/offset 相关配置只提供来源。支持子集及尚未支持的标准/自定义单位明确见 [规则矩阵](SclUnitRules.md)。

LN、复合对象和模板不选择第一个实例或第一个子单位。FCDA 保留源成员、原始出现序号及数组身份；来源报告需通过实际数据集引用确认，共享数据集保留请求的原报告，冲突时 parentReport 为空并保留候选。未入数据集的对象/属性可独立查单位。

## 身份、资源与生命周期

入口仅接受现有 ObjectEvidence/NodeEvidence 的原始键，必须携带 `identityDocument`。目标解析与单位投影共用工作预算，校验快照对象、完整键、IED/AP/Server 范围和独立代次；隐藏调用 Cancel，关闭清空 SetContext。结果为完整不可变页，不在 GUI 线程遍历或解析文件。

单页最多 200 行，候选最多 64 项，工作最多 100,000，路径 2,048 字符，类型展开深度 32。受限时 total 是已完成条目的观察下界；当前未构建完的条目不发布，字段解释歧义不冒充成功。证据根和值保留同一源快照；同值不同成员和来源不按字符串合并。

权限字段仅表示原始声明及冲突，不是最终可写许可。`writable` 始终 false。没有 Val 的节点不补建，任何副本/提案写入都属于后续阶段。

## 验证与材料

本机 Qt 6.11.1 / GCC 16.2.0 / Debug，独立构建 `build/task11-t111/`。最终生产模块及测试构建完成并部署 Qt 插件和递归运行库。清洁 PATH 仅含本构建 bin 与 Windows 系统目录。

- 最终数组边界补丁批次 `ctest-final-array.log`：**22/22 通过，62.54 s**，MainWindow 在原 30 秒门槛下为 29.10 s。
- 单位测试覆盖 13 组常规场景；本地真实文件槽默认跳过，仅显式调用。包括原始/模板/默认/空/无效、枚举冲突与实际类型引用、相角、复合对象、未绑定模板、成员/父报告、数组/定值组/FC/多范围、预算/分页/候选、编码锚点、独立会话与删除/关闭释放。
- 自建 `Task11Units.scd` 及 Manifest/README 已登记；常规 CTest 不依赖真实文件。模板 valImport=true 仅表达合成声明，不作为工程写入实现。
- 指定 SCD 的最终显式 LocalUnits 十轮全新进程：10/10 通过。精确入口 `PL2201A / S1 / PROT / RFLO1 / LinLenKm`，保留 `m` 与 `3` 原值，按实际枚举得到 `km`，版本未确认、只读。后台工作预算每轮 235，worker 中位 687.5 μs、P95 1115 μs，满足 T11.0 预先冻结的 500 ms 目标。
- 本地材料 `local-units-final/round-*.log` 只含汇总、状态、指纹和耗时；原文件读前后 SHA-256 与 T11.0 相同，不上传/提交真实原文或截图。数组补丁前的 `local-units-verified/` 另行保留，不与最终批次混算。

保留的中间失败：`unit-first.log` 暴露了预算为 1 时嵌套目标查询最小预算被多算，已修正并增加负例；`unit-second.log` 的枚举反例无意构造了重复 literal，产品正确返回歧义，修正样本后通过；`local-units/round-01.log` 的旧验收入口按对象名取到了另一个 LN，修订为完整 LD/LN 身份后通过，没有按文件名修改生产规则。

首批完整 CTest 的 `ctest-final.log` 保留 MainWindow 30.03 s 超时；独立复核 `ctest-main-recheck.log` 为 28.77 s，随后完整复核 22/22，最终父报告补丁再完整验证 22/22。没有放宽超时或删掉失败记录；该测试仍接近 30 秒上限，不据此宣称既有性能问题解决。

最终复核另补齐实例数组 `ix='+2'` 等不可信词法的阻断，不将其选到元素 2 或回退模板，反例使用新快照的原始身份。最后再次完整回归及十轮真实查询通过；生产补丁后的性能对照单独重跑，不沿用补丁前二进制的测量值。

数组补丁后的第一次对照 `t111-final-vs-t110/` 完成 19 个进程，最后一个 current 进程无窗口、未生成 JSON，停留批次不算通过。只读 GDB 栈 `native-stall-stack.log` 显示主线程位于 Qt 字体/系统堆调用，其他线程含第三方 PulseDialog 模块；原因未完成归因，未修改或停用系统模块。保留日志后仅终止该任务进程。随后进程超时包装误设隐藏窗口，`t111-final-recheck-vs-t110/` 在 qWaitForWindowExposed 明确失败；已恢复正常测试窗曝光并保留该批。最终对照另用 `t111-final-native-vs-t110/` 完整重跑，脚本新增仅针对自身测试进程的 180 秒上限，未修改产品或 CTest 门槛。

## 同机对照

`tests/integration/MeasureSclTask11Baseline.ps1` 使用最终程序和 T11.0 冻结程序，各十轮交替运行同一指定 SCD。最终原始材料位于 `build/task11-t111/t111-final-native-vs-t110/`；汇总由 `SummarizeSclTask11.py` 产生。主链可见返回单独统计，身份耗时不能替代可见性。

最终产物对照 20/20 个原生进程通过，两个程序合计 80/80 返回身份正确且单元格可见，文件与程序指纹在测量前后相同。结果 `build/task11-t111/Summary-final.json`；P95 使用 nearest rank，不插值。数组补丁前的完整批次及 Summary.json 单独保留，不与最终结果混算。

| 指标 | T11.0 冻结程序 | T11.1 最终程序 | 增量 |
| --- | --- | --- | --- |
| Ready 中位 / P95 | 3396.5 / 3522 ms | 3348 / 3520 ms | -1.43% / -0.057% |
| 峰值工作集中位 / P95 | 226,041,856 / 227,475,456 字节 | 226,160,640 / 227,348,480 字节 | +0.053% / -0.056% |
| 可见返回中位 / P95 | 77,644.5 / 345,118 μs | 77,432 / 328,067 μs | -0.27% / -4.94% |

已测指标满足 +15% 建议增量门槛；微小波动不解释成性能优化。当前对照中的冻结程序重新运行值与最初 T11.0 十轮分列，保留两批原始记录。T10 历史超限、严格原冻结对照及独立人工门槛继续保留。冻结探针的 advanced 仅执行功能断言，没有独立高级路径计时，本轮不将其写成高级导航 P95 通过。

T11.0 的 63 项冻结产物逐项校验无变化。最终产物清单为 `build/task11-t111/final-manifest.json`；真实工程只读，原文/截图均未提交。

## 复跑

```powershell
cmake -S . -B build/task11-t111 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/task11-t111 -j 6
# 构建使用同一 UCRT64 工具链；以下运行仅使用已部署 bin 和 Windows 系统 PATH。
ctest --test-dir build/task11-t111 --output-on-failure
$env:IEC61850_LOCAL_SCL='D:/3Document/实验室20190101.scd'
./build/task11-t111/SclUnitEvidenceTest.exe LocalUnits -o local-new.log,txt
./tests/integration/MeasureSclTask11Baseline.ps1 -BuildDirectory build/task11-t111 -BaselineDirectory build/task11-t110/frozen-baseline -ScdPath 'D:/3Document/实验室20190101.scd' -Rounds 10 -OutputName t111-vs-t110-new
python tests/integration/SummarizeSclTask11.py --native build/task11-t111/t111-vs-t110-new --output build/task11-t111/Summary-new.json
```

输出批次名必须使用新名字，不覆盖已有材料。Qt 运行库来自同一工具链，不混入另一设备 Qt 6.12.0。单位 UI、鼠标/键盘操作和初学者试用未在本阶段交付；没有文件编辑或协议连接能力。完整 XSD/CDC、厂商导入和在线值保持未验证。
