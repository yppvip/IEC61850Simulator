# T11.0 · 单位语义盘点与同机基线

2026-11-29。**T11.0 门槛通过，可以进入 T11.1。** 本阶段未修改生产逻辑或样本；读前后指纹一致。完整标准语义、工程写入许可、在线验证及历史性能/人工缺口保留。

## 本机与冻结材料

工作区 `C:/Code/IEC61850Simulator/`，Qt 6.11.1 / GCC 16.2.0 / Ninja / Debug，MSYS2 `C:/msys64/ucrt64.exe`。根构建为 `build/task11-t110/`。初次沙箱内 GCC 最小编译失败/挂起；同一探针在沙箱外 exit 0，因此使用批准的沙箱外构建和测试。未修改工具链。

清洁 PATH 仅含本构建 bin 和 Windows 系统目录；**CTest 21/21 通过，62.18 s**。包含 Reader、解析引用、MMS、对象证据、离线校核、任务/高级导航、菜单、关系及 Redis 测试。日志 `build/task11-t110/ctest-baseline.log`，不放宽原 MainWindow 超时。

原程序、测试与递归运行库冻结至 `build/task11-t110/frozen-baseline/bin/`，63 项初始产物指纹在 `frozen-baseline/manifest.json`；源码清单 `source-manifest.json`。以后不回编覆盖该目录，也不覆盖 Task7/Task10 冻结。冻结后额外输出的基线数据不属于原二进制清单。

## 指定 SCD 与规则门槛

只读文件 `D:/3Document/实验室20190101.scd`：9,061,162 字节，SHA-256 `1e46b6fc5255407e0663d63d7f9ccb8bc07ccfa457906157bf125c7c6b0fd7fe`。结构盘点脚本为 `tests/integration/InspectSclTask11.py`，本地材料 `build/task11-t110/unit-inventory.json`。脚本不是产品解析器，只辅助结构核对。

- SIUnit 实例 1,603 个，1,071 个无 Val；multiplier 实例 1,475 个，1,388 个无 Val，不能将缺失当零。
- SIUnit 同时含符号及数字文本；multiplier 同时含 `k` 和数字 `0/3/6`。actual BDA 引用 3 组单位定义，不能全局按一个固定类型 ID 解码。
- 相关单位 DA/BDA 与 DAI 未写 valImport；类型中也未见对应模板 Val。root 未显式 version/revision/release。RO/Set 与工程导入能力分列，不能推导允许写入。
- 文件只能证明原声明，不能证明某个电压对象应该改为何种单位。当前真实工程无已核实写入许可；T11.1 继续只读。

[SclUnitRules.md](SclUnitRules.md) 冻结 `unit-0.1`：声明/模板/默认分层、枚举 literal/ord、幅值/相角、倍率/缩放、组合边界、工程权限和资源限制。规则默认与相角推断仅开放显式支持的 2007/B/4 子集；其他版本保留实际文件证据及限制。表格、菜单、来源图与统一历史的接入点见 [Task11 第 2–4 节](Task11.md)，本阶段不改 UI。

合成矩阵使用 Task11Units.scd 基样及派生负例，覆盖真实类型链、配置优先级、空 literal、歧义、数组/定值组、范围、未知版本和过期交付。新增路径的后台时延目标已预先写入规则文件；不把后台响应替代未来单位 UI 可见性。

## 原生十轮基线

复用冻结测试中的 `SclTask10Baseline`，单个指定 SCD、PL2201A、1280×800、windows 平台，每轮全新进程，隔离 QSettings；无截图，与其他窗口测试串行。10/10 进程通过。材料位于 `frozen-baseline/t110-native/current/`，源文件与程序指纹在测量前后相同。

| 指标 | 本轮基线 |
| --- | --- |
| Ready 中位 / P95 | 3289.5 / 3357 ms |
| 峰值工作集中位 / P95 | 226,326,528 / 227,201,024 字节 |
| 返回身份正确且单元格可见 | 40/40；可见返回 P95 313,240 μs |

返回导航的原始 `returnUs` 与逐字段 visible 状态随 JSON 保留，主链返回与高级路径证据分别判断，不以身份恢复代替单元格可见性；该探针不代表独立鼠标/键盘或初学者验收。后续增量对照使用同一探针、文件、工具链与冻结目录；Task10 历史超限不被此基线冲销。

## 复跑入口

```powershell
# 使用 C:/msys64/ucrt64/bin 的同一套 CMake/Ninja/GCC 配置独立目录。
cmake -S . -B build/task11-t110 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build/task11-t110 -j 6
# CTest 时 PATH 仅包含部署 bin 与 Windows 系统目录。
ctest --test-dir build/task11-t110 --output-on-failure
python tests/integration/InspectSclTask11.py --source 'D:/3Document/实验室20190101.scd' --output build/task11-t110/unit-inventory-new.json
./tests/integration/MeasureSclTask11Baseline.ps1 -BuildDirectory build/task11-t110/frozen-baseline -ScdPath 'D:/3Document/实验室20190101.scd' -Rounds 10 -OutputName t110-native-new
```

冻结目录只作为运行输入，首三行仅说明原基线构建方式，后续实现不得重新构建到其中或用修改后的代码覆盖原 `task11-t110`。复跑必须换输出名，保留已有失败/成功材料。真实工程不上传/提交，日志只作本地汇总。无新依赖，不调整 Redis 或工具目录。
