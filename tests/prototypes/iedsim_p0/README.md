# Task4 T4.0 · 单 IED MMS 回环探针

探针在独立进程运行自建的 `LAB_IED` 模型。服务端使用仓库固定的 libIEC61850，客户端使用独立实现 IEC61850bean。Windows 套接字表提供监听地址与进程归属的旁证，MMS 应答、报告和断开由 Java 客户端验证。

## 复跑

在仓库根目录用 PowerShell 7 运行。准备现有 MSYS2 UCRT64（GCC、CMake、Ninja、curl）、Python 3 与 Java 8。脚本从 Maven Central 取得固定版本的测试 JAR，验证逐件 SHA-256。已有五个 JAR 时可传入 `-DependencyDirectory` 做离线复跑。所有产物写到一份新目录。

~~~powershell
$run = "build/task4-t40/$(Get-Date -Format yyyyMMdd-HHmmss)"
./tests/prototypes/iedsim_p0/RunIedSimProbe.ps1 -OutputDirectory $run
~~~

脚本校验并解包仓库固定源码，关闭二层及可路由 GOOSE/SV 后构建静态库。服务端探针还构造和释放一个本库客户端句柄，验证客户端与服务端符号可由同一库链接和初始化。实际线上测试全部由独立 Java 客户端执行。除客户端验证用的另一个回环地址 `127.0.0.2` 外，所有协议交互均绑定或连接 `127.0.0.1`，端口由 OS 分配。

## 证据

- `manifest.json` 记录编译选项、工具链、归档与输入文件散列。构建、PE 导入和单库链接映射分别保存在 `configure.log`、`build.log`、`server-pe.log`、`server.map`。
- `probe/summary.log` 和 `probe/server.log` 保留占用端口、精确监听、重复启停、活动关联关闭、停止耗时和停止后句柄。超时或断言失败时保留日志，测试进程由 runner 回收。
- `probe/client-*.log` 保存模型、只读及白名单反例、dchg、qchg、GI、禁用后的静默、第二关联拒绝和客户端观测到的断开。

项目结论及尚未验证的范围见 [Task4 T4.0 结果](../../../docs/Tasks/Task4.md#t40-探针结果)。测试依赖与许可见 [依赖记录](../../../third_party/DEPENDENCIES.md)。
