# T11.5 · 综合回归与阶段收尾

2026-11-30，`D:/Code/IEC61850Simulator/`，Qt 6.12.0 / GCC 16.2.0，Windows 11，Debug。**按用户本轮调整后的验收范围，T11.5 已完成，Task11 已交付支持子集的综合回归通过。** 本轮没有修改生产代码或测试断言，只执行回归并更新说明。

## 验收范围

用户明确：“大部分功能我都完成手动验证了，性能也没问题，完成综合回归即可”。因此本轮负责完整自动化、真实文件只读复核、十轮修订闭环及交付指纹核对；不重复安排严格性能对照或独立试用作为完成条件。

手动验证记为用户反馈“大部分功能已验证”，没有逐项扩大为全部人工场景通过；性能记为用户反馈可接受，没有新增严格同机基线测量或仪器采集的 +15% 结论。原计划中的独立初学者、实体跨屏及其他未给出逐项证据的人工项目保留未逐项确认状态，不影响本轮约定范围的完成。Task3、Task5T5.6、Task6T6.5、Task10 与 P7 的历史记录不因本次用户反馈改变。

## 构建与证据

复用并增量构建已交付的两个独立构建目录，构建成功，仅重新执行部署步骤，无需重新编译当前源码。未回编或覆盖 T11.0、T11.4 等历史冻结产物。运行 PATH 只含对应部署 `bin` 与 Windows 系统目录，不继承 MSYS2 PATH；CTest 使用 offscreen，原生窗口另行串行运行，隔离 QSettings。

| 构建 | 配置 | 主程序 SHA-256 | 清单核对 |
| --- | --- | --- | --- |
| `build/task11-unit-followup/` | 导出 ON，原型 ON | `3AA7A6B3255EA7521390B750993BC4A9667A838CE4E8721B9B05E988C58DC3D4` | 66/66 |
| `build/task11-unit-followup-default/` | 默认导出 OFF，原型 OFF | `A1A4DAC08263E3163B3C36CC154286D200396AC6BC33BCC3BB6A96727BDF3631` | 64/64 |

统一汇总、前后源文件指纹、二进制清单副本、完整 CTest 日志及显式对象检查日志位于 `build/task11-t115/`。`regression-summary.json` 为机器可读汇总，`binary-verification.json` 及两份 `*-manifest.json` 绑定本次测试产物。全部清单项目在测试后再次核对一致。

## 回归结果

| 项目 | 结果 | 证据目录或日志 |
| --- | --- | --- |
| 清洁 PATH 全部 CTest，ON | 25/25，59.30 s | `task11-t115/task11-unit-followup-ctest.log` |
| 清洁 PATH 全部 CTest，默认 OFF | 24/24，63.86 s | `task11-t115/task11-unit-followup-default-ctest.log` |
| 正式页十轮，100% | 40/40 场景 | `task11-unit-followup/t115-native-ten/` |
| 正式页 125%/150% | 8/8 场景 | `task11-unit-followup/t115-native-scaled/` |
| 默认 OFF，三档缩放提案流程 | 12/12 场景 | `task11-unit-followup-default/t115-native-default/` |
| 真实 SCD 单位查阅 | 普通/短窄 2/2 | `task11-unit-followup/t115-real-units/` |
| 真实 SCD 正式页提案及禁止导出 | 普通/短窄 2/2 | `task11-unit-followup/t115-real-proposal/` |
| 原型十轮留存输出及真实只读提案 | 合成导出 10/10，真实提案 10/10 | `task11-unit-followup/t115-retained-ten/` |
| 报告的 ICD 相角、SCD 缺值定向查询 | 两项显式检查通过 | `task11-t115/local-icd.log`、`local-scd.log` |
| 实际 VRtg 缺 Val 提案及禁止导出 | 显式检查通过 | `task11-t115/local-missing-proposal.log` |

表中路径均相对仓库 `build/`。原生窗口共 17 个独立进程、64/64 个实际业务场景通过，不计 QtTest 初始化/清理。真实提案进程按设计跳过两个合成补值数据行，这两行已在合成矩阵验证；这两项 skip 不计通过。显式对象检查各自为 1 个业务测试，QtTest 显示的 3 passed 包含初始化/清理。

本轮所有最终批次首轮通过，没有修改超时或放宽断言，也没有重试后覆盖失败批次。前序阶段的失败及修正记录仍留在原阶段文档与目录中。

### 十轮正式产品闭环

每轮均包含已有值替换、已有 DAI 补 Val，分别在 1280×800 与 620×560 窗口执行。流程从实际单位菜单进入中央修订页，覆盖：

- 准备完成前返回及重新进入、目标锁定、控件可见与窄窗宽度、字段及依据填写。
- 后台验证、原文证据光标实际可见、原快照保持、表单变化使旧验证失效。
- 提案保存、已有目标保存失败、撤销/重做与重新验证。
- 源路径导出拒绝、恢复后另存副本及记录、独立计算预期全文字节并比较输出。
- 显式打开副本成为新快照、重载/关闭清理旧修订状态、源文件指纹不变。

默认 OFF 的同类流程验证提案可保存、SCL 输出始终禁止及重载清理。全部 CTest 还覆盖旧 MMS/高级导航、单位证据与枚举/适用性、候选身份重映射、提案重定位、预算、取消/代次、权限、I/O 故障、别名冲突和原子输出等既有测试。

原型留存的十轮 `demo-*/` 各有修订 SCD、变更记录及进程输出；再次独立核对输出 SHA-256 与记录一致、候选组合单位为 mA。这些留存材料补充字节输出证据；正式页闭环由上面的原生窗口矩阵独立验证。

### 两份真实文件只读复核

| 文件 | 测试前后相同的 SHA-256 |
| --- | --- |
| `D:/1Document/SCD/PAC-813GA-GCN-V2.02-C09BAE31.icd` | `bbf5d5a4ea0501e57681f5278ed1e8078384f8bf7ca54938362354ff7f48eecb` |
| `D:/1Document/SCD/实验室20190101.scd` | `1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe` |

定向复核确认：ICD 的 `TEMPLATEPROT/MMXU1.PhV.phsA.cVal.ang.f` 不再显示幅值 V，未知版本时显示相角单位待确认；幅值原值保留。SCD 的 `PL2201BPROT/TVTR1.VRtg.setMag.f` 可提出在两个已有单位 DAI 中补 Val 的提案，提案记录 insertVal 操作；设备约束等阻断仍有效，测试不产生真实工程 SCL 副本。测试填写的 V/k 只验证提案机制，不是该点正确单位的判定。

真实工程不上传或提交；指纹之外的工程内容不进入阶段说明。默认导出 OFF，ON 仍只接受两个冻结自建样本的工程约束。完整 XSD/CDC/NSD、厂商导入和在线验证仍按各自任务边界处理，本次综合回归没有扩大写入范围。Redis、工具目录、运行配置及第三方依赖均未修改。

## 复跑

在构建时使用 `D:/msys64/ucrt64/bin/`；CTest 运行时为每个构建设置其部署 `bin` 加 Windows 系统目录的 PATH，并清空 `IEC61850_LOCAL_SCL`。原生及定向检查的本轮编排保存在 `build/task11-t115/RunNativeAndLocal.ps1`；已有 OutputName 不可覆盖。

```powershell
cmake --build build/task11-unit-followup -j 4
cmake --build build/task11-unit-followup-default -j 4
# 以下两条须在各自清洁运行 PATH 下执行。
ctest --test-dir build/task11-unit-followup --output-on-failure -j 1
ctest --test-dir build/task11-unit-followup-default --output-on-failure -j 1

./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-unit-followup -OutputName t115-repeat-ten -Workflow SclTask11EditWorkflow -Rounds 10 -Scales @(1)
./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-unit-followup -OutputName t115-repeat-scaled -Workflow SclTask11EditWorkflow -Scales @(1.25,1.5)
./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-unit-followup-default -OutputName t115-repeat-default -Workflow SclTask11EditWorkflow
./tests/integration/RunSclTask11EditAcceptance.ps1 -BuildDirectory build/task11-unit-followup -OutputName t115-repeat-retained -ScdPath 'D:/1Document/SCD/实验室20190101.scd' -Rounds 10
```

真实定向检查使用显式 `IEC61850_LOCAL_SCL`，测试名分别为 `SclUnitEvidenceTest LocalReportedUnits` 和 `SclUnitEditPrototypeTest LocalMissingValProposalOnly`；禁止把未注入真实路径时的默认 skip 当成本地验收通过。默认用户程序仍为 `build/task11-unit-followup-default/bin/IEC61850Simulator.exe`。
