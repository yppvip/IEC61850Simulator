# T11.4 · 正式受控单位修订

2026-11-30，`D:/Code/IEC61850Simulator/`，Qt 6.12.0 / GCC 16.2.0，Windows 11，Debug。前序 T11.0–T11.3 由另一设备完成，本轮在独立 `build/task11-t114/` 与 `build/task11-t114-default/` 接入并验证正式修订页；没有回编历史冻结目录。**T11.4 的受支持子集功能门槛通过；T11.5 综合性能、十轮产品闭环与独立用户走查未执行，不标 Task11 整体通过。**

本记录冻结 T11.4 当时的“替换已有 Val”边界与产物。用户随后授权的相角修正和“已有 DAI 补 Val”扩展，见 [后续修复](Task11UnitFollowup.md)；新构建独立保存，不覆盖本记录的历史材料。

## 实现及入口

在统一详情或所选信号的「单位」菜单选择「提出单位修订」，再选择实际单位所属对象。页面复用现有中央工作区，原文继续使用原 Dock，不新增常驻 Dock、账户或依赖，ADS 布局版本仍为 2。

`SclUnitEditView` 只消费应用层结果。后台 `PrepareSclUnitEditTarget` 按同快照的 LN/对象路径重新唯一定位规范对象；最多 100,000 工作单元。锁定原始完整作用域、单位 FC 和 SHA-256，展示可复制的完整原始身份。SIUnit/multiplier 选项来自当前唯一枚举及既有支持规则，空 literal 独立命名；理由和纠错依据分别填写。依据文本只说明建议，不授予工程权限。

已验证引擎提升为独立 `SclEditCore`，复用 T11.3 的 `SclSourcePatch`、`SclEditSession`、候选完整重建及原子提交；原型 CLI 仍由默认 OFF 的 `IEC61850_BUILD_SCL_EDIT_PROTOTYPE` 单独控制。写入没有进入只读 SclAnalysis/SclApplication 查询职责。

正式 `IEC61850_ENABLE_SCL_UNIT_EXPORT` 默认 OFF。开启后也只接入冻结自建 `Task11Units.scd` 的 SHA 与 IED/AP/Server 工程约束契约，不按文件名、路径或用户勾选授权。当前没有真实设备的已核实工程约束目录，真实工程仍只可保存提案。新增实际设备支持必须另外核对约束及回归，不能扩大合成契约或加“强制写入”开关。

## 状态与输出安全

- 构建草稿展示旧原值、枚举解释、新 literal、组合单位、精确倍率/指数、影响完整性及工作量。实例 Val、类型链、枚举、权限和版本依据均只导航原快照；影响清单使用后台生成的路径，并分别保留 FCDA、静态使用方、人工核对和模板复用。
- 完整表单作为一次独立命令，最多两个 Val；未选字段表示保持原文件值，不隐式继承上次表单。撤销/重做保留 64 个有界命令，回放后同步表单。表单改动立即使旧验证及输出失效；候选、检查、提案与副本核验同一 editRevision。
- 提案保存并入编辑会话的后台任务和租约核验。排队时产生新修订或关闭，旧任务不能再发布提案或回填状态。无权限、未知版本、不完整影响等保留阻断原因；模板/数组语境只生成明确未绑定可导入实例的建议，导入服务拒绝该类建议，不伪造规范实例身份。
- 草稿只供修订预览，不替换活动 SclSnapshot；原文、表格、菜单、组成图和历史继续使用原文件。隐藏、切范围、重载、磁盘源变化和关闭清空编辑上下文，取消旧准备/验证/输出。离开页面丢弃未保存修订，页面已明确提示。
- 返回使用离开前的统一历史记录，不新增编辑后退栈；避免把修订期间隐藏的详情区写回原位置。原文锚点复用既有分区平衡和光标可见性逻辑。
- 副本另存仍受 UTF-8 普通实例 Val、显式版本、valImport、独立设备约束、完整影响、SHA/旧字节/候选不变量及本地固定 NTFS 原子发布共同限制。目标必须是新的文件，保留原扩展名；源目录、已有目标及别名/重解析等沿用 T11.3 的拒绝规则。默认文件名为原名加 `.unit-revised`，选择器从文档目录开始，变更记录为 `<副本完整名>.unit-change.json`。
- 回读核验后分别显示副本与记录状态；记录失败不谎报全部成功。只有实际写出且 SHA 匹配的副本才提供「打开副本检查」，通过现有 SclAnalysisService 作为新文档打开，清除旧修订身份。取消文件选择器不提交；导出失败保留原快照，可重新选择目标。

检查覆盖分别显示 XML、内部一致性、unit-0.1、影响、完整 XSD、完整 CDC/NSD、厂商导入及在线验证。后四项仍未执行/未验证，副本不称为标准合规或设备已接受。

## 验证与材料

最终材料位于上述两个独立构建目录；清洁 PATH 仅为对应部署 bin、Windows/System32 和 Windows，不继承 MSYS2 PATH。QSettings 每个场景隔离。

| 检查 | 结果 / 材料 |
| --- | --- |
| 导出 ON、原型 ON 的最终完整 CTest | 25/25，64.63 s；`build/task11-t114/ctest-on-delivery.log` |
| 全新默认配置（两选项均 OFF）的最终完整 CTest | 24/24，59.59 s；`build/task11-t114-default/ctest-default-delivery.log` |
| 最终 Windows 原生 100%/125%/150% 合成缩放 | 普通 1280×800 与短窄 620×560 共 6/6；`native-edit-delivery/` |
| 指定内容的真实文件原生只读提案 | 普通/短窄 2/2；`native-local-edit-delivery/` |
| 最终产物指纹 | 两个构建各自的 `delivery-manifest.json`，ON 66 项、默认 OFF 64 项，包括主程序、测试、部署运行库与编辑静态库；不混用中间批次 |

新增 `SclUnitEditWorkflow` 从真实单位菜单进入，覆盖准备完成前返回/重新进入、枚举约束、验证、表单改动失效、提案保存/已有文件失败、撤销重做、源路径导出拒绝、合成双字段副本和记录、白名单外字节逐字节不变、显式打开新快照及关闭清理。默认关闭构建和真实文件验证禁止 SCL 输出、可保存提案及重载撤销上下文。检查表单/验证/导出控件在滚动后可见，页面无横向溢出，原文光标与全部祖先裁剪后的实际视口相交，不只检查文本模型。

最终 ON 主程序 SHA-256 为 `3D81A478BEBCCAC43841A5546E341A1CA4CE4A86857A1AC5A1E9B716E0A3D549`；默认 OFF 为 `AF067A7BCBCA863FB0D48E333E36F5B88883B7C8F717B57692BA11BAF061398A`。运行库均随对应 bin 部署，不依赖 tools/QtADS 或 MSYS2 PATH。

后端新增规范目标准备、错误快照、取消、非冻结内容无设备契约、数组只读建议拒绝导入、完整表单不合并未选字段，以及排队提案被下一代命令取消、当前提案 revision 一致的测试。既有原型故障/权限/字节/竞态测试随最终 ON CTest 复跑。

前序 `D:/3Document/实验室20190101.scd` 本机不存在；使用现有 `D:/1Document/SCD/实验室20190101.scd`，SHA-256 与前序指定内容相同：`1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe`。入口 `PL2201A / S1 / PROT / RFLO1 / LinLenKm` 只读查阅/提案及写出阻断，读前后指纹相同。不修改或复制真实工程为可写目标，不上传/提交工程内容；日志只保存测试结论和指纹，截图仅使用合成文件。

## 中间问题与保留边界

首次构建遗漏了公共 GUI 源列表在 SclTaskPagesTest 中的链接边界，改为仅在正式主程序和工作台集成测试中加入修订页。`build-first.log` 保留。首次完整 CTest 为 24/25，失败在关闭准备页后单位入口未重现，`ctest-on-first.log` 及默认构建的 `workflow-first-detail-full.log` 保留；原因是返回前先切换中央页，随后的 RememberView 把隐藏详情写回原位置。修复后恢复原记录，定向回归及最终完整批次通过，没有放宽测试时限。

原生截图检查发现长指纹撑宽页面，以及原文文本包含目标但缩小后的视口没有显示目标行。锁定身份改为只读、软换行、可完整复制的文本区，其他长说明可收缩；原文分区复用 BalanceTraceSource。补上无横向溢出与光标实际可见断言，最终三档矩阵重新运行。`native-edit-accepted/`、`native-edit-final/`、`native-local-edit-accepted/` 为较早产物批次，保留，不用其指纹替代 delivery 批次。

本阶段不执行 T11.5 的每程序/每文件十轮交替性能对照、十轮正式产品修订与独立鼠标/键盘/初学者走查。跨设备前序基线不混算本机性能。实体跨屏、高对比、直接符号链接权限限制及 Task3、Task5T5.6、Task6T6.5、Task10 与 P7 历史未通过/待测边界全部保留。不改 Redis 配置、tools/Redis 迁移或依赖目录。

## 复跑

```powershell
# 将 D:/msys64/ucrt64/bin 放入构建 PATH；运行时使用清洁 PATH。
cmake -S . -B build/task11-t114 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DIEC61850_BUILD_SCL_EDIT_PROTOTYPE=ON -DIEC61850_ENABLE_SCL_UNIT_EXPORT=ON
cmake --build build/task11-t114 -j 4
ctest --test-dir build/task11-t114 --output-on-failure

# 默认配置不传两个开关：均为 OFF。
cmake -S . -B build/task11-t114-default -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/task11-t114-default -j 4
ctest --test-dir build/task11-t114-default --output-on-failure

./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-t114 -OutputName native-edit-new -Workflow SclTask11EditWorkflow
./tests/integration/RunSclTask11Units.ps1 -BuildDirectory build/task11-t114 -OutputName native-local-edit-new -Workflow SclTask11EditWorkflow -ScdPath 'D:/1Document/SCD/实验室20190101.scd' -Scales 1
```

使用新的批次名保留失败证据。默认主程序可用提案页；开启导出选项也不代表所有工程可写。未新增第三方组件，因此本阶段没有新增第三方来源/许可证记录。
