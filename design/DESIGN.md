# Grid Cyan Industrial — 设计系统与交接说明

IEC61850Simulator 桌面端 UI 重构的设计系统、图标规格与页面规范。
完整图文预览见同目录 `index.html`；图形源见 `icons/GenerateIcons.js`。

---

## 1. 产品定位与设计目标

| 项 | 内容 |
| --- | --- |
| 产品 | IEC 61850 工程与仿真平台（SCL 分析 / 模型读取 / IED 仿真 / 数据监控 / 观测台 / 设置） |
| 形态 | Windows / Linux 桌面应用，Qt Widgets + Qt Advanced Docking System |
| 用户 | 继保与自动化工程调试、集成、验收人员（非值班调度） |
| 环境 | 控制室 / 调试间，低环境光，长时间盯屏 |
| 默认主题 | 深色（`data-theme="dark"`），浅色为可选项 |

设计目标：**把功能堆叠造成的导航分叉收敛成"一个外壳 + 六个模块 + 统一三段式"**。
原则见 `index.html` 第 1 节，八条，此处不复述。

---

## 2. 信息架构

```
应用外壳
├─ 标题 / 文档栏 32px   工程名 · 快照状态 · 保存态
├─ 模块图标栏 48px      SCL 分析 · 模型读取 · IED 仿真 · 数据监控 · 观测台 · 设置
│                       底部：日志与诊断 · 帮助
├─ 上下文栏 40px        返回/前进 · 面包屑 · 范围签 · 快照状态 · 搜索 · 详情开关
├─ 工作区三段式
│  ├─ 导航区 280px      树 / 列表 / 实例 / 变量库（可折叠）
│  ├─ 工作区 自适应     表格 / 画布 / 表单 / 向导 / Sheet
│  └─ 检查器 360px      属性 · 依据 · 原文 · 单位（+ 上下文条）
└─ 状态栏 24px          连接 · 后台任务 · 计数口径 · DPI
```

范围签（工程 / IED / AP / Server）是全局上下文，任何列表都必须同时显示"当前范围 + 结果数"。
辅助页（引用组成、离线校核、单位修订）以 **Sheet** 形式占满工作区并保留"返回来源"，不新建 Dock。

---

## 3. 颜色 Token

### 3.1 表面、边框、文字

| Token | 深色 | 浅色 | 用途 |
| --- | --- | --- | --- |
| `surface.base` | `#0B1219` | `#F2F5F7` | 窗口底、画布 |
| `surface.panel` | `#131C26` | `#FFFFFF` | 导航、检查器、状态栏、表头 |
| `surface.raised` | `#1A2530` | `#FFFFFF` | 卡片、悬浮行、控件底 |
| `surface.sunken` | `#0E1620` | `#E9EEF2` | 表格体、输入框、凹陷区 |
| `border.subtle` | `#26333F` | `#D9E1E7` | 发丝线、行分隔 |
| `border.strong` | `#35485A` | `#B9C6D0` | 控件边、浮层边 |
| `text.primary` | `#E6EDF2` | `#15202A` | 值、标题 |
| `text.secondary` | `#9FB0BF` | `#4C5C69` | 说明、列名 |
| `text.muted` | `#6E8091` | `#788894` | 占位、禁用、单位 |

### 3.2 强调与语义色（唯一允许用彩色的地方）

| Token | 深色 | 浅色 | 语义 |
| --- | --- | --- | --- |
| `accent.primary` | `#35C2E8` | `#0E85A8` | 选中、焦点、链接、主动作 |
| `data.live` | `#3FD9A4` | `#0F8A61` | 在线值、运行中、VALID |
| `data.sim` | `#FFB74A` | `#A96200` | 仿真值、手动强制、可写 |
| `data.file` | `#7AA2FF` | `#2E5FD0` | 文件原值、模型定义 |
| `data.derived` | `#9FB0BF` | `#4C5C69` | 推导值、候选、未验证 |
| `data.warn` | `#F2C744` | `#84650A` | 受限、部分、歧义、STALE |
| `data.alarm` | `#FF6B6B` | `#C23A31` | 越限、错误、否决 |
| `data.offline` | `#6E8091` | `#8996A1` | 离线、未获取 |

### 3.3 硬约束

1. 彩色只用于状态与数据来源；按钮、图标、标题不用彩色填充。
2. 选中态 = 12% accent 填充 + 1px accent 边框 + 2px accent 边条；不做整行反白。
3. 不使用阴影与渐变；层级只靠 1px 边框 + 四档表面明度。
4. 颜色必须与文字/形状/图标双编码（GOOD、STALE、▲▼、🔒、SIM/LIVE 徽标）。
5. 不做"每模块一个主色"——模块身份由图形与标题表达。

---

## 4. 字体与排版

| 角色 | 字体 | 字号 | 字重 |
| --- | --- | --- | --- |
| 界面正文 | Inter（回退 `Microsoft YaHei UI` / `PingFang SC`） | 12–13px | 400 |
| 标题 / 面板名 | Inter | 13–16px | 600 |
| 徽标 / 列名 | Inter | 10px，`letter-spacing .06em`，大写 | 600 |
| 数据 / 地址 / 值 / 时标 | JetBrains Mono（回退 `Consolas`） | 11–12px | 400 |
| 大号数值（观测台） | JetBrains Mono | 20–26px | 500 |

表格行高 26px、表头 24px、控件 28px、卡片头 28px、面板内边距 8px、组件间距 4px。

---

## 5. 组件规格

| 组件 | 规格 |
| --- | --- |
| Ghost 工具栏按钮 | 28px 高，透明底，4px 圆角，`text.secondary`；hover 变 `surface.raised` + `text.primary`；active = 12% accent + 1px accent |
| 分段控件 | 28px 高，`surface.sunken` 底 + 1px `border.subtle`；选中段 `surface.raised` + 1px `border.strong` |
| 状态胶囊 | 18px 高，6px 圆点 + 10px 大写文字 |
| 来源徽标 | 16px 高，mono 10px，2px 圆角，色底 15% 透明 + 同色文字（LIVE / SIM / FILE / DERIVED） |
| 数据表 | 粘性表头 24px；行 26px；hover `#1A2530`；选中 12% accent + 1px accent；数值右对齐等宽 |
| 输入框 | 28px 高，`surface.sunken` 底，1px `border.subtle`，mono 11px；focus 2px accent |
| 卡片 | 6px 圆角，1px `border.subtle`，头部 28px（拖拽点 + 标题 + 源色点 + 图钉 + 菜单） |
| 面板头 | 28px，6 点拖拽把手，标题大写 10px，pin / close |
| 提示条 | 左 2px 语义色边条 + 7% 同色底；错误/断链出现在工作区顶部，不遮内容 |

---

## 6. 图标规格

- **画布** 64×64，透明背景，安全区 56×56（四周 4px）。
- **笔画**：主 3.4px，细节 2.1px；圆头端点、圆角接头；主要几何对齐 2px 网格。
- **配色**：中性描边 + 单一 accent 填充，accent 面积 ≤ 12%。
- **双主题**：深色版描边 `#E6EDF2` + 强调 `#35C2E8`；浅色版描边 `#1C2630` + 强调 `#0E85A8`。
- **界面尺寸**：Rail 20px、工具栏 16px、卡片/空态 24px；应用图标导出 16/24/32/48/64/128/256 ICO。

| 文件 | 说明 |
| --- | --- |
| `icons/app.png`、`icons/light/app.png` | 应用图标（深/浅） |
| `icons/app.ico` | Windows EXE / 窗口图标（7 尺寸，PNG 压缩） |
| `icons/module-*.png`、`icons/light/module-*.png` | 8 枚模块图标（深/浅） |
| `icons/svg/*.svg` | 矢量版，供 Qt 任意 DPI 渲染 |
| `icons/GenerateIcons.js` | **唯一图形源**；修改图形后执行 `node GenerateIcons.js` 重新生成全部产物 |

| 图标 | 文件 | 语义 |
| --- | --- | --- |
| 应用 | `app` | 圆角方框 + 阶梯脉冲：装置/工程 + 遥测报文 |
| SCL 分析 | `module-scl-analysis` | 翻角文档 + 放大镜：文件 + 查阅 |
| 模型读取 | `module-model-read` | 装置 + 下箭头 + 分层：从装置拉取结构 |
| IED 仿真 | `module-ied-sim` | 机架 + 三道右向弧：装置对外发送 MMS/GOOSE/SV |
| 数据监控 | `module-monitor` | 屏幕 + 脉冲曲线：看实时值 |
| 观测台 | `module-observe` | 四宫格 + 高亮卡：自由组合 |
| 日志诊断 | `module-diagnostics` | 心电波形 + 刻度：健康与日志 |
| 设置 | `module-settings` | 三滑杆：比齿轮在 16px 下更清晰 |
| 帮助 | `module-help` | 圆环 + 感叹点 |

---

## 7. Qt 落地要点

- 主题集中为 `ThemeTokens.hpp` + `QPalette` + `app.qss`，禁止在控件里硬编码颜色。
- 外壳：`QMainWindow`（菜单/状态栏）+ 垂直 `QToolBar` 作图标栏 + ADS 三个 `CDockWidget`（导航 / 工作区 / 检查器）。
- 检查器使用固定四页签（属性 / 依据 / 原文 / 单位），缺内容显示引导文案，不隐藏页签。
- 观测台：`QGraphicsView` + 卡片 `QGraphicsProxyWidget`，12 栏吸附栅格；多画布用 Tab。若沿用 `QMdiArea`，必须主题化子窗标题栏。
- 图标：`QIcon` 注册 SVG + 16/24/32 PNG 多尺寸；`Application.ico` 替换现有 `res/pic/函数发生器.png`。
- ADS 布局版本 2 → 3；不兼容时回退默认布局并提示一次。
- 表格统一走 `SclTableInteraction`，新增交互先改这里再让各页复用。

---

## 8. 与 Stitch 概念稿的关系

Stitch 项目 `projects/10048283270440008970`（IEC61850 Simulator Desktop UI）内 5 张概念屏用于校验气氛与密度：
SCL 分析、模型读取、IED 仿真、数据监控、数据观测台。
**控件字段、状态机、尺寸与配色以本文与 `index.html` 为准**；概念稿中的图标、字体与窗口尺寸均为近似值。
