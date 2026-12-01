# T12.1 · 主题、图标与共用组件

2026-12-01，`D:/Code/IEC61850Simulator/`。**本阶段工程交付、自动化及程序驱动布局门槛通过；T12.2 未开始。** 执行前先修复并复核 [T12.0 返回锚点阻塞](Task12T12.0.md)，保留原冻结程序与失败证据。

## 本轮实现

| 内容 | 实现与范围 |
| --- | --- |
| 集中主题 | `ThemeTokens` 提供设计深浅表面、文字、强调、状态色与 QPalette；`ThemeManager` 应用嵌入式 `App.qss`、Fusion 和系统字体回退。小字链接/徽标的文字墨色按对比度调整，强调边框保留设计色 |
| 双主题图标 | 90 个已有 PNG 与七档 ICO 机械复制到 `res/`，由 qrc/RC 编译；`UiIcons` 按逻辑尺寸×DPR 选择足够物理像素的源并缓存，支持禁用透明度。原图形源与设计包不变，不依赖 QtSvg |
| 共用组件 | `UiSourceBadge`、`UiStatusBadge`、`UiEmptyState`；来源与状态分别表达，DEMO 单列。按钮、字段、表头、菜单、焦点、禁用、选中、错误使用统一主题；SclTableInteraction 仅补选中边线，完整值/测高/历史契约保留 |
| 展示入口 | 菜单栏“基础组件与外观”打开独立预览对话框；图标、状态、输入草稿、错误、长表格及空态可见。预览明确不创建协议连接；短窗对话框由滚动容器承载，不新增持久化 Dock |
| 设置基础 | `AppSettings` 仅管理 `Ui/Theme`、`Ui/Language`，默认深色/中文，显式写入 QSettings；不改 Redis、SCL、场景或布局键 |
| 翻译基础 | scoped QTranslator 加载嵌入式 `Ui_en.json`，对新增组件及新入口执行 LanguageChange 重译；保留模型、选择、草稿。机器字段、引用和样例原值不翻译；完整旧 UI 重译仍在 T12.9 |
| 正式程序 | `Main.cpp` 在窗口创建前初始化设置及主题；窗口/EXE 使用新 app 图标。SCL 保留原布局、服务、路由和统一历史，本阶段未实现 Rail、六模块宿主或四页检查器 |

新增基础组件采用设计的 28px 控件规范；既有 SCL 上下布局先保留紧凑控件尺寸，只统一外观，避免尚未迁移的布局挤没数据行。Dock 标题动作采用 16px 图标尺度。行高仍由完整换行和按需测高决定，不使用固定 26px 裁切。旧页面的几何统一留给后续布局迁移阶段。

## 构建与验证

独立目录 `build/task12-t121/`，Qt 6.12.0 / GCC 16.2.0 / CMake 4.4.5 / Ninja 1.13.2，Windows 11，Debug。单位受控导出 OFF、原型 OFF。无新增外部库、工具或分发字体；QtSvg/LinguistTools 本机缺失，当前 PNG 与内置 JSON 译文路线无需这些模块。

| 项目 | 最终结果 / 证据 |
| --- | --- |
| Debug 构建、DeployRuntime | 通过；`evidence/build-scoped-metrics.log` |
| 清洁 PATH CTest | **25/25**，54.27 秒；`evidence/final-ctest.log`。原 24 项加 UiFoundationTest，不混用历史 ON 数量 |
| 组件深浅/中英 × 四档缩放 | **16/16 业务场景**；`final-ui-matrix/scale-{1,1.25,1.5,2}/`。每场景保存 1280×800、1600×1000 与浮动 Dock 三张截图，共 48 张 |
| 原生组件，100% | **4/4**；`final-ui-native/scale-1/`，12 张截图 |
| 深色正式 SCL 路径 | **11/11**，13.745 秒；`evidence/final-native-scl-dark.log` |
| 浅色正式 SCL 路径 | **11/11**，13.792 秒；`evidence/final-native-scl-light.log` |
| 脱离 design 的组件运行 | **4/4**；部署文件复制到仓库外 `task12-t121-runtime/bin/`，以该目录为工作目录和清洁 PATH，内嵌图标/主题/译文检查通过；`evidence/detached-runtime.json`、`detached-test.log` |
| 正式 EXE 外部临时目录启动 | CTest RedisStartupTest 两种 Redis 状态各启动两轮通过；其运行时复制到独立临时目录，不从 design 读取资源 |
| 资源完整性 | 90 项部署 PNG 与原 manifest SHA-256 一致，ICO 含 7 档；原 T12.0 冻结 49 项散列不变；`evidence/final-integrity.json` |

运行 PATH 仅部署 bin 与 Windows 系统目录；QSettings 在临时 INI 路径隔离，`IEC61850_LOCAL_SCL` 清空。本轮只用自建合成文件，没有打开真实工程、没有在线通信或真实性能承诺。完整测试名与属性见 `evidence/ctest-enumeration.json`。

组件测试核验同一模型/选择和输入草稿在主题、语言切换后保留，完整字段复制不变，分数 DPR 图标有足够物理像素，浮动 Dock 使用相同主题，偏好重读一致。正式 SCL 路径覆盖报告/成员/地址、复制、原文、共享数据集返回和分页、高级数据集锚点、普通/短窗单位查阅与提案、关闭；不改断言或扩大单位写入范围。

程序指纹：

- `IEC61850Simulator.exe`：`75E2CDA423C46F022AF9EBF5FAEC9AF01B3FFBB223A5088098F6648E71926E15`。
- `UiFoundationTest.exe`：`88FCAADD216D6FFF5AAD70B4741F238C10DE94EC9B89E11D7D094051E5404F12`。
- `MainWindowBaselineTest.exe`：`92D956C4949D4EEE88C101B5922FE251B7BD298DF21C2CCADFEE3EBEB5434DFD`。

已逐图检查深色中文、浅色英文、浮动 Dock、正式 SCL 报告和原文；四档 PNG 的实际像素尺寸另存 `evidence/screenshots.json`。本机实体屏幕不能在 200% 容纳 1600×1000 / 1280×800 逻辑客户区，因此高档大客户区截图是离屏布局证据，不冒充实体跨屏验收。系统高对比、实体跨屏、独立初学者与 T12.0 已记录的 200% 原生旧短窗问题保留待测/限制状态。

本地截图：

- [深色中文组件](../../build/task12-t121/final-ui-matrix/scale-1/dark-zh-1280x800.png)、[浅色英文组件](../../build/task12-t121/final-ui-matrix/scale-1/light-en-1280x800.png)、[原生浮动 Dock](../../build/task12-t121/final-ui-native/scale-1/dark-zh-floating.png)。
- [正式 SCL 深色](../../build/task12-t121/evidence/final-scl-dark-Reports.png)、[正式原文浅色](../../build/task12-t121/evidence/final-scl-light-Source.png)。

## 失败、修正与验证边界

1. 首轮组件断言通过，但逐图发现固定字体回退过小、语言切换后的状态徽标更新尚未同步。改用等宽字体回退、同步重译既有控件，补充状态语言检查后通过。第一批截图保留在 `evidence/ui-first/`。
2. `ui-native-v2/` 与 CTest 重叠运行时出现 Windows 剪贴板 OLE 占用，4 个原生场景失败。未调整复制断言；原生日志保留，串行 `ui-native-serial/` 和最终 `final-ui-native/` 均 4/4。最终整批验证串行执行。
3. 正式主题首轮短窗单位返回失败：620×560 的中央数据表视口被全局 28px 控件规则挤到 0 高。仅缩小 Dock 动作并未解决；最终将新控件最小高限定到基础组件，旧 SCL 使用紧凑几何，普通/短窗及两主题全组通过。失败保留在 `native-scl-dark.log`、`units-themed-diagnostic.log`、`units-dock-metrics.log`；临时诊断代码已删除。
4. 一次 `SclTask11UnitWorkflow:narrow` 调用被旧测试的显式入口保护跳过，未计通过；最终均使用完整测试入口并核对数据行及零 skip。

本阶段的样例错误、状态与输入是组件展示，不是新校核器、真实连接、发布或订阅。没有重建 SCL 页面或修订会话；旧业务文案未整体转为 tr，完整英文体验不在本阶段宣称完成。历史 Task3/5/6/10/P7、真实文件性能与现场门槛继续保留。

## 文件归属与复跑

实现位于 `src/core/AppSettings.*`、`src/gui/{ThemeTokens,ThemeManager,UiIcons,UiComponents,UiComponentGallery}.*`；资源归 `res/ui/`、`res/Ui.qrc` 和 `res/Application.ico`；来源与再生成命令在 [资源说明](../../res/ui/README.md)。`scripts/SyncUiIcons.ps1` 验源散列后机械同步，不修改设计原稿。验证新增 `tests/integration/UiFoundationTest.cpp`、`RunUiFoundation.ps1`；原 MainWindowBaselineTest 增加可选主题入口，不修改业务断言。二进制、完整截图和日志只在忽略的 build 与本机临时部署目录。

```powershell
$env:PATH = 'D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
cmake -S . -B build/task12-t121 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DIEC61850_ENABLE_SCL_UNIT_EXPORT=OFF
cmake --build build/task12-t121 -j 4
./tests/integration/RunUiFoundation.ps1 -OutputName repeat-matrix
./tests/integration/RunUiFoundation.ps1 -OutputName repeat-native -Platform windows -Scales @(1)
# CTest 与原生/组件剪贴板场景串行执行，使用部署 bin + Windows 的清洁 PATH。
$env:PATH = "$PWD/build/task12-t121/bin;C:/Windows/System32;C:/Windows"
$env:IEC61850_LOCAL_SCL = $null
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t121 --output-on-failure -j 1
# 正式页面同主题验证：设置 IEC61850_UI_THEME=dark 或 light，再显式调用既有入口。
```

本轮可运行入口为 `build/task12-t121/bin/IEC61850Simulator.exe`。T12.2 的六模块外壳、布局版本和 SCL 三栏迁移尚未实施。
