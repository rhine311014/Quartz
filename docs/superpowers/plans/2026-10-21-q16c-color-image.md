# Q16c 计划：颜色与图像（2026-10-21）

> 设计 `docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md`，取舍 `…-q16c-rulings.md`。
> 同一工作树，叠在 Q16b 提交之上。P 之间不停；用例名前缀 `Q16c-`。

## P1 颜色识别工具（`51颜色识别`，ColorRecognize）

- `scripts/new_tool.ps1 -Name ColorRecognize -Display 颜色识别 -Category Inspect -Purpose Color ...`。参数：
  - `imageFrom`、`roi`（rect1，跟随基准）、`cells`、`cellAxis`
  - `classes`（Hidden，JSON）、`teachName`（Field）
  - `minScore`、`minRatio`、`noiseAug`、`showName`、`expect`（Judge）
- 识别算法：Decompose3 → TransFromRgb yuv → 逐格网格取样，按类求马氏距离与 p，统计占比，判 unknown。
- 纯函数 `colorStatsOf`（取样点 → 均值 / 协方差）、`classifyCell` 拆进 `ColorModel.h`，供工具与取样共用。取样在 01视觉内核，不能包含插件头：模型的纯数学放进 `01视觉内核/取样/ColorStats.h`，插件也用这一份（插件链 abi……要核插件能否包含视觉内核头；不能就各写一份，靠合同用例钉住）。
- 输出、判定、叠加；NodeRefs 不用加（只有 imageFrom）；README、i18n。
- 用例 `TestColorRecognize`：
  - 合成彩图（红 / 绿 / 蓝 / 黄条），教三类后识别，`unknown` 判定，格序列与期望。
  - 灰度图报 BadInput；`noiseAug` 让偏色也识别；参数往返。

## P2 教颜色（取样第十一类）

- `TouchTool::ColorClass`：
  - `touchToolOf("ColorRecognize")`；特性为不写 ROI、Ctrl 放宽、不调优。
  - `touchPropose` 在光标圆里取 U / V 统计，颜色不均就拒绝。
  - 建议写 `classes`：替换或新增 `teachName` 那一类。
  - `touchWiden` 合并同名类的统计。
- 编辑器：提示文案加颜色类，其余沿用 Q16b 的路。
- 用例：纯取样（教、替换、合并、不均拒绝、灰度拒绝）；合同（教两类后真工具识别对）；界面场景（编辑器里教两类、Ctrl 合并）。

## P3 标定校正

- `ICalibView` 末尾追加 `rectifyMap` 与 `RectifyMap` 结构。
- `CalibTable` 实现：标定板模式下 `gen_image_to_world_plane_map`，带缓存与锁；别的模式返回假。
- 用例里的假实现补上这个方法。
- `22几何校正` 加 `mode = calib`，输出 `pixelSize`。
- 用例：
  - 合成标定（已知内参、位姿）→ 校正图上的棋盘角点等距（间距 / 像素尺寸 ≈ 方格边长）；
  - 非标定板模式时工具失败并说原因；
  - 缓存命中（同图幅不重算）。

## P4 小图像工具

- `21预处理` 第⑥段 `grayMap`：invert / gainOffset / byteScaled / byteClipped / range8，range8 分 roi / fixed 两种来源，另有扩展百分比。
- `39颜色提取`：`split`（输出 imageR / imageG / imageB）、`gray`。
- `37图像变换`：`tile`（imageFromB、tileDir，尺寸不一时补黑边）。
- 目录关键词补上 MERLIC 名（反相、增益、拼接、校正）。用例按档逐个：像素值抽检、输出图尺寸、参数往返。

## 收尾

两份整分支评审 → 修正 → 变异 → 闸门 → README / DEVLOG / HANDOFF（含 **Q2–Q16 人工验证总清单**）→ 本地提交（不推送）→ 删 `.tmp_test/` → 交用户测。

## 实际差异

- 颜色模型的纯数学放在 `src/01视觉内核/abi/ColorClasses.h`（header-only），不是计划写的 `取样/ColorStats.h`：插件只链 abi，放 abi 下两边都能包含，一份代码、不用合同用例去钉两份实现。`classifyCell` 留在插件里（只有识别用）。
- 颜色特征改成亮度归一化的 U / V（取舍 C-h）：计划写的是原始 U / V，P1 用例「亮度变了颜色不变」红了才改；取样摘要显示的也是归一化后的色度（设计例子写的是原始 U / V）。
- `classes` 是专家级参数，不是计划写的隐藏（C-n：删一类要能在属性里改）。
- 用例里没有假的 `ICalibView` 实现要补：`rectifyMap` 给了缺省实现（C-e 改句）。
- 校正用例比的不是「棋盘角点等距」，是「校正图上随机点换回世界坐标后棋盘颜色对得上 ≥ 98%」：角点检测在合成图上要另调，这个判据同时核去畸变、去倾斜、像素尺寸与原点。
- 评审之后（§3 见取舍记录）：
  - 按标定校正要求图幅等于标定时（C-i），失败报 ConfigError（C-j），多出 `originRow` / `originCol` 与世界坐标轴叠加，mm 换算改指 18计算（C-k）；画幅四边采样、总像素封顶（C-p）。
  - 颜色识别 / 教颜色只认 8 位（C-l），取样夹 domain、大格网格抽样、YUV 只在格的并集里转；教颜色的暗色门槛按亮度放宽、颜色名校验、摘要新增 / 替换。
  - 预处理 range8 的区间来源加「整幅里量」并设缺省，外扩两头各一半，彩图三通道合起来量，多出 `scaleMult` / `scaleAdd`（C-o）。
  - 拼接先铺全零底图、像素类型不同报输入错。
  - 新增用例 10 余处（取舍记录 §3 表里「补用例」各行）。
