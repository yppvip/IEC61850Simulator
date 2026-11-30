# Stitch 概念屏：当前状态与可复现提示词

- 项目：`projects/10048283270440008970` — IEC61850 Simulator Desktop UI
- 设计系统：`assets/76368c4c13d645288cd50158ee5d4c63` — Grid Cyan Industrial（深色，FIDELITY）
- 设备类型：DESKTOP

## 当前项目中的屏（2026-11-30 核对）

| 屏 | 名称 | 说明 |
| --- | --- | --- |
| 1 | `DESIGN.md`（DOCUMENT） | 设计系统文档屏 |
| 2 | IEC 61850 工程分析工作台 (SCL Analysis) | 第 1 版 |
| 3 | SCL File Analysis Workspace | 第 2 版（英文提示词迭代） |
| 4 | IEC 61850 工程分析工作台 (SCL Analysis) | 第 3 版 |

模型读取 / IED 仿真 / 数据监控 / 观测台 四张屏曾生成成功，但当前不在项目屏列表中（可能被 Stitch 界面操作删除或替换）。
需要时用下面的提示词在 Stitch 中一键重生成（生成时选择设计系统 `Grid Cyan Industrial`）。

## 提示词（可直接粘贴到 Stitch）

### A. 模型读取 Model Read

```
IEC 61850 desktop app dark UI 1600x1000, module '模型读取 Model Read' with a 3-step wizard strip at top: (1) 连接 (2) 读取与发现 (3) 差异审阅与导出, step 2 active.
Shell: 48px icon rail, top bar breadcrumb '模型读取 / 10.128.4.12:102 / 正在读取模型'.
Left 300px panel '装置列表' with connection rows: IED1 10.128.4.12:102 ONLINE MMS v2.1 client count, IED2 10.128.4.14:102 ONLINE, IED3 offline; each row expandable showing 访问点 AP1, Server, LD list with counts.
Center: progress panel with a horizontal stepper of read tasks (getServerDirectory done, 逻辑设备 done, 逻辑节点展开 running with progress bar 62%, 数据类型, 数据集, 报告控制块, GOOSE 控制块, 模型校验 pending), each with mono timing ms and status icons; below, a resulting model tree table with columns 层级 | 名称 (mono) | 类型引用 | FC | 数量 | 来源 chip READ.
Right 360px: '差异对比' panel comparing ONLINE model vs 离线 SCD, listing +3 新增节点 green, −1 缺失 red, ~2 版本不同 amber rows, with buttons 导出 ICD / 生成差异报告.
Bottom status bar: '读取 8 431 节点 / 128 ms' and cancel button.
Use the design system tokens exactly: base #0B1219, panel #131C26, border #26333F, accent #35C2E8, live #3FD9A4, sim #FFB74A, Inter UI + JetBrains Mono data, hairline borders, no shadows.
```

### B. IED 设备仿真 Simulator

```
IEC 61850 desktop app dark UI 1600x1000, module 'IED 设备仿真 IED Simulator'. Same shell: 48px icon rail, top bar breadcrumb '仿真 / IED_SIM_1 (GL10-1) / AP1', pills 'RUNNING' green, '3 CLIENTS', 'MMS 2101 / GOOSE 3 / SV 1' amber.
Left 300px instance list: IED_SIM_1 RUNNING green dot ports 102, IED_SIM_2 STOPPED gray, IED_SIM_3 RUNNING, plus button '新建仿真实例' at bottom, each row with start/stop icon buttons.
Center: tab strip 数据模型 | GOOSE 发布 | SV 发布 | 行为模式 | 运行日志. Active 数据模型 tab shows a dense editable signal table: 序号 | 引用 IED_SIM_1/MMXU1.Vol.instMag | 类型 | 当前值 (editable mono input) | 质量 | 时标 | 值来源 chip 手动/定时/脚本 | 强制 lock icon, with a few rows where value is amber and forced.
Toolbar above: filter, segmented 手动值 / 定时扫描 / 数据集回放, buttons '批量置值', '锁定全部'.
Right 360px runtime inspector: 报文速率 mini bar chart, 客户端连接列表 3 rows, counters 读写/报告/GOOSE/SV, and a red-bordered warning box '仿真实例正在发送数据，修改将立即影响订阅方'.
Bottom status bar with sim clock and '只发送，无逻辑'. Hairline borders, mono values, dense SCADA, no shadows.
```

### C. 数据监控 Live Monitoring

```
IEC 61850 desktop app dark UI 1600x1000, module '数据监控 Live Monitoring'. Shell: 48px icon rail (monitoring active), top bar breadcrumb '监控 / 会话 A · 10.128.4.12:102 / IED1', pills 'LIVE' green, 'RTT 3ms', 'REPORT 8'.
Left 300px session list: 会话 A (IED1) LIVE with sub-items 数据集组 / 报告订阅 / GOOSE 订阅 / 事件; 会话 B (IED2) CONNECTING amber; 会话 C offline gray; button '新建连接'.
Center toolbar: segmented 实时表 | 报告订阅 | 事件日志 | 连接诊断; filter; buttons 订阅/取消订阅, 冻结表格, 导出.
Center dense live table columns: 序号 | 信号引用 (mono) | 描述 | 值 (mono) | 质量 GOOD/BAD badge | 时标 mono | 来源 chip REPORT/GOOSE/SV/POLL | 变化 ↑↓ colored | sparkline.
Selected row cyan tint 12%. Right 360px inspector: 值 / 质量 / 时标 / 来源链路, mini trend chart, 读值 button and a disabled 写值 button with note '安全锁定：禁止在线遥控写值'.
Bottom status bar: 2 145 values/s, Redis PUB 120 msg/s, 丢帧 0. Hairline borders, no shadows, flat.
```

### D. 数据观测台 Observation Desk

```
IEC 61850 desktop app dark UI 1600x1000, module '数据观测台 Observation Desk'.
Top: breadcrumb '观测台 / 画布 1 · 变电站联动测试', pills 'SIM 3 · LIVE 1 · PAUSED', buttons 运行/暂停/清除, segmented 平铺/层叠/自由 (sub-windows confined to the canvas area, MDI style).
Left 300px '变量库': search box, tree grouped by source IED_SIM_1 (amber dot: PCS901/MMXU1.Vol.instMag, Pos.stVal, Beh.stVal) and IED_LIVE_A (green dot: IED1/LLN0$ST$StVal, MMXU1$MX$TotW), each row with '+' add button and binding count badge.
Center canvas (MDI area, sub-windows confined inside) with subtle grid dots, 4 floating child windows: (a) 数值卡 'A相电压' big mono 57.735 kV with SIM badge and slider, (b) 趋势曲线 card with cyan and amber lines + legend, (c) 开关状态 card with 4 breaker tiles OPEN/CLOSED colored, (d) 表格组 card with 5 rows 变量/值/质量/时标.
Each child window has a 24-28px title bar: source color edge, title, source dot, write indicator, minimize/maximize/close. Windows may overlap and can be tiled.
Right 340px '卡片属性': bindings, 显示格式, 小数位, 阈值颜色规则, 采样, 写权限 toggle off with note '安全锁定：禁止在线遥控写值'.
Bottom status bar. Hairline borders, monospace values, no shadows.
```

### E. SCL 分析（已有 3 版，参考提示词）

```
IEC 61850 desktop engineering app, dark UI, 1600x1000. Left 48px icon rail with 6 cyan line icons. Top 40px bar: breadcrumb 'SCD 实验室20190101.scd › IED1 › LLN0', scope chips 工程 IED1 AP1 Server, status pill SNAPSHOT OK, search field. Three panes: 280px navigator tree (工程概览, 信号查阅, 报告与数据集, GOOSE/SV, MMS 查阅, 文件检查); center dense table with columns 序号 / 对象引用 (monospace) / 描述 / 分类 / CDC / FC / 单位 and one selected cyan-tinted row; right 360px inspector tabs 属性 / 依据 / 原文 / 单位 with label-value rows. Bottom 24px status bar with Redis and snapshot info. Hairline borders, no shadows, Inter font, professional SCADA density.
```

## 说明

概念屏只用于判断整体气氛与信息密度；控件字段、状态机、尺寸与 token 以 `../index.html` 与 `../DESIGN.md` 为准。
概念屏中的图标与字体为近似值，实现时使用 `../icons/` 下的正式图标。

## 备注：已确认的定义（2026-11-30）

- 模型读取 = 一次性读装置配置，读完可断开，产物为 ICD / 差异报告。
- 数据监控 = 客户端持续读取报文信号并全量展示，不做重点挑选。
- 观测台 = 跨设备/节点/服务端/客户端挑选信号，在自己的 MDI 画布内自由排列做关联观察。
- 仿真“不做逻辑”指不做继保逻辑；输出值可任意改，需通过类型/范围/精度校验。
- 只允许写自己仿真的 IED；真实装置只读。
- 双语（默认中文）、时区默认 +08:00、最小可用 1280×800。
