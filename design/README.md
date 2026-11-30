# design/ — IEC61850Simulator UI 重构方案

本目录是 UI / 交互 / 图标 / 配色的设计交付物，不参与编译。

## 打开方式

直接双击 `index.html`（纯静态、无外部依赖、可离线查看）。
右上角「浅色预览 / 深色预览」按钮可对比两套主题。

## 目录

| 路径 | 内容 |
| --- | --- |
| `index.html` | 完整方案：问题澄清、设计原则、外壳、六个模块线框与层级、配色、图标墙、交互规范、落地映射、Stitch 概念稿索引 |
| `DESIGN.md` | 设计系统交接说明（token、字体、组件、图标、Qt 落地要点），可直接给实现方或 Stitch |
| `icons/` | 9 枚 64×64 透明 PNG（深色主题） |
| `icons/light/` | 同 9 枚图标的浅色主题版本 |
| `icons/svg/` | 矢量版（Qt 任意 DPI） |
| `icons/app.ico` | Windows 应用图标（16/24/32/48/64/128/256） |
| `icons/GenerateIcons.js` | 图标唯一图形源；改图形后 `node GenerateIcons.js` 重新生成全部 PNG + SVG + ICO |
| `stitch/` | Stitch 概念屏说明与提示词（`prompts.md`，可复现） |

## 图标清单

`app`（应用）、`module-scl-analysis`、`module-model-read`、`module-ied-sim`、
`module-monitor`、`module-observe`、`module-diagnostics`、`module-settings`、`module-help`。

规格：64×64、透明背景、4px 安全区、主笔画 3.4px、细节笔画 2.1px、圆头、中性色 + 单一强调色（面积 ≤12%）。

## Stitch 概念稿

项目 `projects/10048283270440008970`（IEC61850 Simulator Desktop UI），设计系统 `Grid Cyan Industrial`，
5 张屏：SCL 分析 / 模型读取 / IED 仿真 / 数据监控 / 数据观测台。
概念稿用于看整体气氛；**具体控件、状态与配色以 `index.html` 与 `DESIGN.md` 为准**。

## 未决事项（需产品确认）

1. 「模型读取」与「数据监控」的职责切分（本文建议：结构/目录 vs 值/事件）。
2. 「数据监控」与「观测台」的命名与分工。
3. 观测台是否允许写真实装置（本文建议首版仅写仿真）。
4. MDI 采用卡片吸附网格（建议）还是自由浮动子窗口。
5. 最小支持分辨率、是否中英双语、时标时区与精度、并发实例与卡片上限。

详见 `index.html` 第 0 节。
