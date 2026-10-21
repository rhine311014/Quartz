# Q16c 颜色与图像：颜色识别、按标定出校正图、小图像工具（2026-10-21）

> 总体规划 `2026-10-20-quartz-q16-tools-overview.md` 的第三段（台账 §5 第 7、8、13 项）。取舍 `2026-10-21-quartz-q16c-rulings.md`，
> 计划 `docs/superpowers/plans/2026-10-21-q16c-color-image.md`。Q16c 做完一次交用户测：HANDOFF 写人工验证要点，覆盖 Q2–Q16 各段。

## 0. 范围

| 项 | MERLIC 对应 | 做法 |
|---|---|---|
| 新工具「颜色识别」（`51颜色识别`，ColorRecognize） | Recognize Color | 多类训练；按格子出颜色名 / 分数 / 占比；用取样教颜色（R1、R2） |
| `22几何校正` 加「标定校正」档 | Rectify Image | 按工位标定（标定板模式的内参与位姿）出去畸变 / 去倾斜的图与像素尺寸；`ICalibView` 末尾追加一个方法（R3） |
| 小图像工具当模式 | Invert Gray Values、Adapt Brightness、Convert Pixel Type、Scale Gray Range to 8 Bit、Get Color Channels、Transform to Grayscale、Tile Images | 并进现有插件，不另起工具（R4） |

**不做**：
- 颜色识别的「检测区域 / 检测 ROI」连上游区域：Quartz 没有区域通道（台账 §7）。
- 按训练图集定 8 位灰度区间：只做「本图 ROI」与「指定区间」两档。
- 校正后把「改过的标定数据」交下游：Quartz 的标定按工位、不按图，下游用 `pixelSize` 换算（R3）。

## 1. 颜色识别（R1）

MERLIC 把图转 YUV，只在 U / V 上训练与识别（抗光照），按像素概率与「被归类像素占比」判一块区域的颜色。Quartz 用**亮度归一化**的 U / V（取舍 C-h：原始 U / V 与亮度成正比，光照一变就跑）。

**模型**：每个颜色类存 U / V 的均值与 2 × 2 协方差。`classes` 参数里一份 JSON 数组，每项是 `{name, mu:[u, v], cov:[uu, uv, vv], n}`，不存模型文件。工具不能回写自己的参数，教颜色由界面算好再写这个键，见 R2。

**识别**：
- 像素 x 对类 k 的分数 p = exp(−½ d²)，d 是马氏距离。识别时协方差加两项对角：`noiseAug`²（MERLIC 的 Noise Augmentation，改了当场生效、不用重教）和下限 1.0（防奇异）。
- 在 p ≥ `minScore` 的类里取 p 最大的那个，作为这个像素的类。
- 一格的颜色 = 归到最多像素的那一类；占比 = 该类像素数 / 格内取样像素数。占比低于 `minRatio` 时记 `unknown`。分数 = 该类像素的平均 p。

**搜索区域**：一个 rect1 的 `roi`（跟随基准），按 `cells` 等分成若干格，`cellAxis` 选列向或行向。用来查线序、色环这类「一排几个颜色」。每格取样点多时按网格抽样，每格上限 4 万点。

**输出**：

| 输出 | 说明 |
|---|---|
| `color`、`score`、`ratio` | 单值，取第 1 格 |
| `colors`、`scores`、`ratios`、`rows`、`cols` | 列表，都是轴 `cell`；`rows` / `cols` 是格中心 |
| `sequence` | 各格颜色用逗号连起来 |
| `ok`、`items`、`overlay` | 格框按识别结果着色；`showName` 开着时在格旁写颜色名 |

**判定**：`expect` 是 Judge 档，逗号分隔、一格一个，`*` 表示这一格不管；为空时只要求没有 `unknown`。检查项单格叫「颜色」，多格叫「颜色序列」。

**只认三通道图**：灰度图时工具报 BadInput 并说明原因（同 `39颜色提取`）。

## 2. 教颜色（R2：取样第十一类 `TouchTool::ColorClass`）

MERLIC 的教法是：加一张训练图、起名字、画 ROI、点「应用训练数据」。Quartz 走 Q16b 的取样底座：

1. 在属性里填 `teachName`（如「红」），开「取样」。
2. 鼠标停在一块颜色上，预览出取样圆和一句话（「U 112 V 168 · σ 3.1」）。圆的半径 = 3 × 拾取半径，夹到 4–30 px。
3. 单击：把这一块的 U / V 统计写成类「红」，同名的替换。
4. Ctrl 单击：把这块的样本并进同名类，合并均值与协方差（放宽，与斑点的 Q16-R2 同一口径）。

其他约定：
- 圆里颜色不均（协方差的较大特征值的平方根 > 12，说明混了几种颜色）时拒绝，提示「停在一块颜色均匀的地方」。
- 只写 `classes` 一个键，走 LiveParamsCommand，一步撤销。
- 特性：不写 ROI（`bWritesRoi = false`，跟随基准也不要求先试跑）、`bCtrlWidens = true`、没有一键调优。
- 图不是三通道时拒绝。

## 3. 标定校正（R3：`22几何校正` 的 `mode = calib`）

工具插件只链 `quartz_abi`，拿不到 `CalibTable::plate()`（内参与位姿）。在 `ICalibView` **末尾**追加一个虚函数，由标定侧算映射图：

```cpp
// 20261021 ZJH Q16c：按这个工位的标定出「原图 → 校正图」映射（gen_image_to_world_plane_map）。只有标定板模式（有内参与位姿）
// 返回真；别的模式返回假并说原因。nImgW / nImgH = 待校正的图幅（评审后改：与标定时不同就拒，取舍 C-i）
virtual bool rectifyMap(int nImgW, int nImgH, RectifyMap* pOut, QString* pWhy) const;
```

- `RectifyMap` 包含映射图 `hoMap`、校正图宽高、像素尺寸 `dPixelMm`，以及世界原点（标定板坐标系原点）在校正图里的行 / 列。
- 校正图的像素尺寸取「原图中心处一个像素的世界长度」，分辨率与原图相当。画幅取原图四角投到世界平面后的外接框，宽高各封顶 8192。
- 标定侧按（图宽高、标定内容）缓存，标定一改就重算。只缓存最近一份，带锁（`ICalibView` 是 const 接口，缓存用 mutable）。
- 工具 `mode = calib`：`map_image(图, 映射)`，输出 `image`、`outWidth`、`outHeight`，另加 `pixelSize`（mm / px）。
- 工位标定不是标定板模式时，工具报 ConfigError（评审后由 Failed 改，取舍 C-j）并说「这个工位的标定没有内参与位姿（要标定板标定）」：这是配错了，不是业务 NG。
- 校正图上的下游量测用 `pixelSize` 换算：在 `18计算` 里乘 `pixelSize`，世界坐标用 `originRow` / `originCol`（评审后改：05 没有比例档，取舍 C-k），不能再套工位标定（会二次校正）。这一点写进工具提示与 README。

## 4. 小图像工具当模式（R4）

| 能力 | 并进哪里 | 新键 |
|---|---|---|
| 反相、增益 / 偏移、转 8 位（拉伸 / 截断）、按区间缩放到 8 位（本图 ROI / 指定区间 + 扩展 %） | `21预处理` 新加第⑥段「灰度映射」（在形态学之后） | `grayMap` = off / invert / gainOffset / byteScaled / byteClipped / range8；`gain`（0.2–5）、`offset`（−255–255）、`rangeSource`（roi / fixed）、`rangeRoi`（rect1）、`rangeMin` / `rangeMax`、`rangeExpand`（0–100 %） |
| 拆三通道、转灰度 | `39颜色提取` 加两档 `mode` | `split`（出 `imageR` / `imageG` / `imageB`，`image` = R）、`gray`（Rgb1ToGray） |
| 两图拼接 | `37图像变换` 加一档 `mode` | `tile`；`imageFromB`（第二张图，通用登记已有）、`tileDir`（horizontal / vertical）；高 / 宽不一致时补黑边到一样 |
