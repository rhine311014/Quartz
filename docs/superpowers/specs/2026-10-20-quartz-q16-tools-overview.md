# Q16 工具库对照补齐：总体规划（2026-10-20）

> 依据：摸底台账 `.superpowers/sdd/2026-10-20-q15-comm/survey-q16-tools.md`（MERLIC 26.03 105 个工具 ↔ Quartz：有 45、部分 29、没有 31；缺口按价值排序 §5、easyTouch 缺口 §6）、
> 代码地图 `survey-q16-code-map.md`。Q16 是「机器视觉探索」路线 Q1–Q16 的最后一段，做完一次交用户测。
> 新工作树：Q15 本地提交之后从 `worktree-q15-comm` 开 `worktree-q16-tools`（不合 main、不推送）。

## 0. 范围

**做**（台账 §5 的现成 / 组合项，按价值排序分三段，每段独立提交）：

| 段 | 内容 | 台账 §5 序 | MERLIC 对应 |
|---|---|---|---|
| Q16a 多目标与测量 | 斑点逐斑列表 + 排序（当实例源推后，Q16-R3）；卡尺行间距（间隙宽、中心距、物宽）；新工具「点集拟合」（多点拟合圆 / 线）；新工具「数据历史」（滑窗统计） | 1、5、6、9 | Locate in Back Light / Similar Gray Values / Bright Tips、Sort Coordinates、Measure Row Spacing、Fit Circle、Fit Segment、Determine Data History |
| Q16b 取样补齐 | easyTouch 扩到斑点、形状匹配、一维码 / 二维码、OCR（按 Q5 的取样底座 `取样/TouchSample` 加四类） | 2、3、4 | 30 个 easyTouch 工具里的 17 个（Evaluate Regions 不做，见 Q16b 取舍 B-m） |
| Q16c 颜色与图像 | 新工具「颜色识别」（多类训练）；按标定出校正图（`ICalibView` 扩接口）；小图像工具当模式补进现有插件（反相、增益偏移、转 8 位 / 指定区间、三通道、转灰度、拼图） | 7、8、13 | Recognize Color、Rectify Image、Invert Gray Values、Adapt Brightness、Convert Pixel Type、Scale Gray Range to 8 Bit、Get Color Channels、Transform to Grayscale、Tile Images |

**不做**（另立，理由见台账 §7）：区域 / 轮廓通道与区域工具族、ROI 作为结果、DL 目标检测 / 计数 / Deep OCR / 全局异常、3D 高度图四件、串口插件、叠加烧进图、训练式灰度特征有无、划痕 / 趋势边缘 / 轮廓缺陷 / 卡尺阵列的取样、缺陷聚团、执行信息与延时。

## 1. 三条裁定（规划时定）

- **Q16-R1 条件不加表达式**：`43条件/ConditionParams.h` 头注「不引入表达式（架构原则）」照旧；MERLIC 的 Branch on Condition（表达式）= Quartz 的 `18计算`（已有表达式）+ `43条件`（以计算结果为源）两步，对接说明写清这个对应 — 代价：比 MERLIC 多一个节点。
- **Q16-R2 easyTouch+（Ctrl 单击）按工具分两种口径**：斑点（一个工具管一批件）照 MERLIC——Ctrl 单击 = **放宽**本工具的灰度 / 面积范围把新点的件也包进来；形状匹配、读码、OCR（一个工具一个模型 / 一个框）沿用 Q5-R2——Ctrl 单击 = 追加一个同类工具写入提议 — 斑点追加工具没有意义（第二个斑点工具会把第一个的件也数进去）；匹配 / 读码的 MERLIC 多选结果是「一个工具多个模型 / 多个码框」，Quartz 一个工具一个框 — 代价：同一个手势两种效果，取样提示条按工具写明。（Q16b 实施时补：匹配改到模板制作页取样，Ctrl 单击同单击，见 Q16b 取舍 B-b。）

- **Q16-R3 斑点出逐斑列表、先不当「逐个检测」的实例源**：列表轴叫 `blob`（不叫 `instance`），给下游的点集拟合 / 排序 / 计算用（MERLIC 的 Locate in Back Light 等同样只交点列表，不拿斑点做逐个检测）— 实例源要每个实例相对一个**示教参考**的位姿（三个匹配有模型原点；斑点没有参考件），要另做「设为参考」的示教与存放，留到区域通道那批一起做 — 代价：引脚 / 螺钉这类「找到一批再逐个细查」暂时仍要用匹配当源。

## 2. 共同约定

- 新工具一律 `scripts/new_tool.ps1` 起步（六处登记），README 表、NodeRefs、i18n 手补；用例名前缀 `Q16a-` / `Q16b-` / `Q16c-`。
- 列表字段同轴等长同序；斑点逐斑的轴叫 `blob`（`instance` 轴只给实例源，`TestFieldDecl` 守着）。
- 每段：设计 + 取舍 + 计划 → P1/P2/P3 竖切实现（P 之间不停）→ 两份整分支评审 → 修正 → 变异 → 闸门 → DEVLOG / HANDOFF → 本地提交。
- Q16c 之后：一次交测（HANDOFF 写人工验证要点清单：Q2–Q16 各段的界面入口与看什么）。
