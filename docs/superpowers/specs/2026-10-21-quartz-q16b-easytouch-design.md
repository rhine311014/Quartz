# Q16b 取样补齐：斑点、匹配、读码、OCR 的 easyTouch（2026-10-21）

> 总体规划 `2026-10-20-quartz-q16-tools-overview.md` 的第二段；台账 §5 第 2–4 项、§6（MERLIC 30 个 easyTouch 工具里的 17 个；台账算在斑点名下的 Evaluate Regions 不做，见「不做」）。
> 底座是 Q5 的取样模块 `src/01视觉内核/取样/TouchSample.*`（设计 `2026-10-12-quartz-q5-easytouch-design.md`）。取舍 `2026-10-21-quartz-q16b-rulings.md`，
> 计划 `docs/superpowers/plans/2026-10-21-q16b-easytouch.md`。

## 0. 范围

**做**：

- 斑点（`Blob`）：覆盖 MERLIC 的背光定位 / 背光计数、灰度相近定位 / 计数、明亮区域定位、非均匀背景计数、斑渍，一共 7 件。
- 三个匹配（`ShapeMatch` / `NccMatch` / `DeformableMatch`）：覆盖匹配定位 / 计数 / 对齐 / 有无，一共 4 件。
- 一维码（`BarCode`）。
- 二维码（`DataCode`）：DM / QR / PDF417 / Aztec，一共 4 件。
- OCR（`Ocr`）。

**不做**：

- 读码的图集训练模式（`find_data_code_2d(..., 'train', ...)`）：训好的码参要另存模型，工具参数是离散键，见取舍 B-h。
- `BvRoughLocate` 的取样：它有自己的品种模板流程，几何档的框还是 rect2。
- 划痕、趋势边缘、轮廓缺陷、卡尺阵列（总体规划的「不做」）。
- 新几类的一键调优：MERLIC 也没有单独的「调优」，调优仍只给 Q5 那三类，见 B-c。
- Evaluate Regions（点一个斑，按它的特征定筛选范围）：要另做「选哪个特征」的界面，斑点取样只定灰度 / 面积（及对比度类的键），见取舍 B-m。

## 1. 取样模块的扩展（R1）

### 1.1 类别与工具特性

`TouchTool` 加 7 个类别：`Blob = 4`、`ShapeMatch = 5`、`NccMatch = 6`、`DeformMatch = 7`、`BarCode = 8`、`DataCode = 9`、`Ocr = 10`。三个匹配分成三类，是因为 NCC 看纹理、形状 / 形变看边，「适不适合建模」的判法不同；这样 `touchToolType` 仍是一一对应。

新增 `TouchTraits touchTraits(TouchTool)`，把界面要分支的地方收成一处：

| 字段 | 含义 | 为真的类别 |
|---|---|---|
| `bTunable` | 有一键调优 | 卡尺、找圆、拟合直线 |
| `bCtrlWidens` | Ctrl 单击 = 放宽本工具的范围（Q16-R2） | 斑点 |
| `bModelBox` | 建议是模型框，归「模板制作」页（R3） | 三个匹配 |
| `bWritesRoi` | 建议含 ROI | 除斑点外都是：斑点只定灰度 / 面积，区域不动（MERLIC 同） |

`TouchOptions` 加 `QVariantMap mapCur`，即工具当前的全部参数（规格缺省 + 写了的）。斑点要看 `segMode`，读码要看码制 / 档位，OCR 要看分割方式；逐个加字段会越加越多。`touchOptionsFrom` 顺手填上它。

`TouchProposal` 加 `bool bPoor`：建议能写，但不理想（模型框里边太少、纹理太弱），预览画红、顶栏点明，照样能写（MERLIC 用颜色表示适用度，不拦）。

### 1.2 斑点（R2）

**取件**。以光标为中心开窗，半宽 = 2 × `dSearchHalfPx`（宿主给 80–400，即 160–800），夹到图内。在窗内按大津法（`binary_threshold` max_separability）得阈值 t。光标处 3 × 3 均值 > t 为亮件，否则为暗件。然后按件的那一类分割、`connection`，取光标所在的连通域；光标正落在边界像素上时，取拾取半径内最近的连通域。以下情况拒绝，并给出原因：

- 窗内灰度平（大津分不开，两类差 < 8）。
- 光标下没有件。
- 件挨着窗边：件比窗大，或光标停在背景上。
- 件面积 < 3 px。
- 图不是 8 位。

**写参**按当前分割方式：

| 分割方式 | 写的键 |
|---|---|
| fixed | 亮件 `grayMin = t + 1, grayMax = 255`；暗件 `grayMin = 0, grayMax = t` |
| auto / var / block / regionGrow / watershed | `polarity`（light / dark） |
| dyn | `polarity`，加 `maskSize`（2 × 件外接框长边 + 1，取奇数，夹 3–201）和 `dynOffset`（0.4 × 件均值与周围一圈均值之差，夹 2–255） |
| var | 另加 `maskSize`（同上） |
| 全部 | `areaMin = ⌊0.5 A⌋`（≥ 1）、`areaMax = ⌈1.5 A⌉` |

- 预览：件的轮廓。
- 一句话：「亮斑 · 灰度 ≥ 119 · 面积 840 px² → 写 420–1260」。
- 明暗口径：亮 = 1、暗 = −1。

**放宽**（Ctrl 单击，`touchWiden`）。新建议叠在当前参数上，取并集：

- 灰度区间取 min / max。
- 面积取 min / max。当前 `areaMax` 若是缺省 1e9，就保持不限。
- `maskSize` 取大的，`dynOffset` 取小的。
- 明暗相反时不放宽：fixed 档当前区间是「暗件口径」（下限 0、上限 < 255）而新件是亮件，或反过来；自适应档 `polarity` 不同。这时说「明暗与本工具相反，包不进来——另加一个斑点工具」。

悬停时按着 Ctrl 且明暗相反，预览画红。

### 1.3 三个匹配（R3）

**取件**同斑点（共用 `objectAt`）。件的外接框（`smallest_rectangle1`）四周各扩 max(4, 0.1 × 长边) 像素，夹到图内，写 `modelRoi`（rect1）。框的任一边 < 16 px 就拒绝。

**适用度**：

- 形状 / 形变：框内 `sobel_amp` 幅值 ≥ 对比度阈的像素数。阈值取工具 `contrast`，0 或缺省时取 20。少于 60 点就 `bPoor`，顶栏说「边太少（n 点），模型可能不稳」。
- NCC：框内灰度标准差 < 6 就 `bPoor`，说「纹理太弱」。

一句话：「模型框 120 × 86 · 边 1460 点」。

### 1.4 一维码

窗半宽 = max(2 × `dSearchHalfPx`, 300)。用 `reduce_domain` 取窗，坐标不用换算。

- 按工具当前的码制解码：`codeTypes` 非空用清单，否则用 `codeType`，`auto` 原样传给 HALCON。`elementSizeMin/Max` 照抄当前值，`timeout` 取 min(当前, 200) ms。
- 取包含光标的符号，没有就取拾取半径内最近的。
- 写读码框 `roi`：符号外接框四周各扩 max(10, 0.15 × 长边)。
- 当前 `codeType = auto` 且 `codeTypes` 为空时，`codeType` 写成解出的码制（MERLIC 写 Code Type）：定了码制更快，也少误读。`codeTypes` 非空时不写 `codeType`，它被清单盖着，写了也没用。

预览是符号区域加读码框。一句话：「Code 128 ·『ABC123』」。

### 1.5 二维码

窗同一维码。只按**当前**类型找（取舍 B-e），用当前 `preset`、极性 any、镜像 any，`timeout` 200 ms。

- 取包含光标的符号（轮廓外接框含光标）。
- 写 `roi`（扩边同一维码）、`polarity`（结果 `polarity` → dark_on_light / light_on_dark）、`mirrored`（结果 `mirrored` → yes / no）。
- 没读到时说「光标附近没读到「QR Code」：类型不对先在参数里换」。

### 1.6 OCR

窗半宽 = max(2 × `dSearchHalfPx`, 200)。窗内大津得 t，面积小的那一类当字（字是少数像素）：比 t 暗为暗字，亮为亮字。

- 取字类连通域，去掉面积 < 3 或高 < 4 的。
- 取光标所在或拾取半径（至少 20 px）内最近的一个当起点。
- 按行串：中心行差 ≤ 0.6 × 起点高；按列排序后左右相邻间隙 ≤ 1.5 × 中位高就并进来。
- 至少 1 个字符。

写参：

| 键 | 值 |
|---|---|
| `roi` | 行外接框四周扩 max(4, 0.5 × 中位高) |
| `polarity` | dark / bright |
| `threshold`（手动档） | t |
| `charWidthMin` / `charWidthMax`（手动档） | ⌊0.5 × 最窄⌋（≥ 1） / ⌈1.5 × 最宽⌉（≤ 500） |
| `charHeightMin` / `charHeightMax`（手动档） | ⌊0.6 × 中位高⌋（≥ 1） / ⌈1.4 × 最高⌉（≤ 500） |
| `autoMinCharHeight`（自动档） | ⌊0.7 × 中位高⌋，夹到参数范围 |

预览是各字符框加行框。一句话：「一行 8 个字符 · 暗字 · 字高 24 px」。

### 1.7 预检、换参考系、照抄

- **`touchValidate`** 按类别补：
  - 斑点：`grayMin ≤ grayMax`、`areaMin ≤ areaMax`、`maskSize` 为 3–201 的奇数。
  - 匹配 / 读码 / OCR：rect1 有效（r1 < r2、c1 < c2、有限）。
  - OCR：宽 / 高的下限 ≤ 上限。
- **`touchRoiToBase` 的 rect1 档**（读码、OCR 跟随基准）。工具运行时按 `placeRect1Roi` 把参考系里的轴对齐框摆成旋转框：中心过基准、方向 = 基准旋转、半长乘缩放。反过来，这一帧的轴对齐框 B（半宽 w、半高 h）要被摆正后的框盖住，参考系里的半长取 B 在旋转系里的外接（w|cosθ| + h|sinθ|，w|sinθ| + h|cosθ|），再除以缩放，中心按逆变换。框会略大，读码 / OCR 的框宽一点无害（取舍 B-g）。
- **`touchCarryParams`**（Ctrl 追加新工具时照抄）：
  - 一维码：`codeType`、`codeTypes`、`elementSizeMin/Max`。
  - 二维码：`codeType`、`preset`。
  - OCR：`segMode`、`font`。
  - 斑点不追加，匹配在模板页，都不涉及。

## 2. 编辑器（R4，`FlowEditController`）

- **`touchRefusal`**：
  - 能取样的变为九类。
  - 三个匹配说「匹配的模型框在「模板制作」页取样：右侧点「训练」过去，框模型时点「取样」」（B-b）。
  - 别的工具说「能取样的：卡尺、找圆、拟合直线、斑点、一维码、二维码、OCR（匹配在模板制作页）」。
- **`touchHint`** 按特性写，斑点为「Ctrl 单击把它也包进来（放宽范围）」，其余照旧。
- **悬停**：`bPoor` 或「斑点 + Ctrl + 明暗相反」画红，顶栏点明。
- **单击**：
  - 斑点按着 Ctrl 走 `touchWiden`，结果写回本工具（不插新工具）。
  - 建议不含 ROI（`strRoiKey` 空）就不写 ROI 键。
  - 其余与 Q5 同（Ctrl 追加 + 照抄）。
- **调优按钮**只在 `bTunable` 时可点：预览条加 `setTuneState(bool, why)`。装配向导的一键调优（`AsmAutoTune`）只挑 `bTunable` 的。

## 3. 模板制作页（R5）

匹配的模型框在模板页拖出「草稿框」，点「训练」才出候选、回测、写入（子代理核过的链：`onRoiDrawn` → `train()` → `buildCandidate` → 回测 → `writeEntryModel`）。

取样接在这一步，**单击 = 手拖了一个草稿框**，训练仍由用户点：

- 预览条的「取样」在模板页露出：框选工具 = 模型框、条目是 ShapeMatch / NccMatch / DeformableMatch、框键是 `modelRoi`（rect1）时可点。
- 开取样时先收掉模型框手柄（`endRoiUi`，视图的取样与 ROI 编辑互斥），`beginTouch`。悬停在 `image()` 上算建议。
- 单击走 `m_pCtl->onRoiDrawn(roi)`，退出取样，`applyTool()` 把新框带手柄摆出来，状态行显示「已改未训练」，顶栏说「已框模型：点「训练」」。
- Ctrl 单击与单击相同：模板页一次只框一个模型，取舍 B-b。
- 换条目、换工具、离页都退取样。

## 4. 用例

| 类别 | 内容 |
|---|---|
| 纯取样（`TestTouchSample`） | 合成图：斑点亮 / 暗、fixed / dyn 两档、放宽与明暗相反、贴窗边拒绝；匹配：十字件出框、平板 bPoor；rect1 换参考系往返。HALCON 例图：一维码 `code128/code12801.png`、二维码 `ecc200`、OCR `dot_print_01.png` 或 `chars_01.png` |
| 合同（`TestTouchContract`） | 装真插件，把建议喂进去跑：斑点数对、一维码 / 二维码读出、OCR 读出字符数对。这一档钉住键名 |
| 界面 | 编辑器：斑点取样写参、Ctrl 放宽、匹配被拒并指向模板页、调优按钮对斑点灰着；模板页：取样单击写草稿框、Ctrl 同单击 |

## 5. 实现时改定

- 动态阈值偏移的系数从 0.5 改成 0.4：dyn_threshold 比的是像素与局部均值，件边缘处局部均值已混进约一半背景，0.5 会把边缘一圈切掉。
- OCR 的窗口改成整幅宽的横条，行向仍按取样窗。原因：一行字常比取样窗长，实测 `dot_print_01` 九个字只串到四个。
- OCR 的分割阈值改成从字那一类的均值往背景均值走四分之一（取舍 B-l）。大津和两类均值中点都读错点阵字。
- OCR 的字宽 / 字高下限改成只往下放、不往上提（取舍 B-k）。点阵字闭运算后仍有碎块，按整字定下限会把碎块滤掉，整字读错。
- 编辑器对三个匹配一律拒绝取样并指去模板页，接没接模板页都一样（无头 / 测试宿主也不另开一条取样即训练的路）。
- 模板页的界面用例在离屏环境里挂不了模型框手柄：没有 HALCON 原生窗口，`beginRoiEdit` 当场取消。用例只核草稿框与取样退出；挂手柄走的是 `applyTool` 那条老路。

**两份整分支评审之后**（A 重要 4 / 次要 7；B 重要 8 / 次要 6；没有严重）：
- 取件的明暗看光标处单个像素（不是 3 × 3 均值）：取到的连通域就是含光标像素的那一类；光标正落在边界上时，靠「挨窗边 → 取拾取半径内另一类最近的件」那一步兜回来。
- 件挨着窗边或窗内太平时，窗口放大四倍再取一次：件的图像像素尺寸不随缩放变，窗口受缩放上限所限（评审 A-1）。件贴图边单独说明；整窗饱和按「太平」拒绝（A-5）。
- 二维码按多类型清单逐个试（与工具读码同口径）；停一次手总预算约 200 ms，按类型数平分、每种至少 30 ms（A-7）。
- OCR 的极性与阈值只在取样窗里算；串字用的横条列向放到窗口半宽的 3 倍（不拉整幅宽，A-4 / A-7）。行内间隙按同一行候选的中位字高（A-11）。字宽 / 字高下限比最窄 / 最矮字还大时，才降到它的一半（A-6）。
- 照抄键补齐：二维码加清单，OCR 加闭运算核与字宽字高下限（A-2 / A-3 / B-1 / B-2）。
- 斑点不写区域，跟随基准时也不要求先试跑（A-8）。
- 斑点 var 档写最小灰度差 `varAbsThreshold`、block 档写格子灰度差 `blockOffset`，取值 = 0.4 × 件与周围之差，放宽时取小（B-5，MERLIC Detect Stain 的 Stain Contrast）。
- 提示按类别说「停在件 / 码 / 一行字 / 边上」；「没有一键调优」三处统一成一句（B-3）。
- 模板页在离页、开训练、图换了 / 没了时当场收取样；开不成时把手柄挂回去；灰着的「取样」说原因（A-9 / B-6 / B-11）。
- 编辑器悬停去掉 bPoor 画红：编辑器里能取样的类别不产生 bPoor，只有模板页的匹配会（B-7h）。拾取半径换算挪进取样模块 `touchOptionsAtZoom`，两处共用（B-11）。

