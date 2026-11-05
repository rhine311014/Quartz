# A5-inspection-tools 审核报告（src/06检测工具）

> 工作树 `E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`，分支 p3-visual-system @ d533c496。只读审核，没有构建、没有跑用例。
> 结论按「先 00公共、再按风险挑工具」得出；证据的作用域见文末「覆盖范围」。

严重度汇总：严重 1 ｜ 重要 6 ｜ 次要 3（另有「违反模块规定」5 条，见正文后）

---

### 1. PLC 写的映射表里 `format` 写错（大小写、别名）时静默按 u16 写，后面每一行的寄存器地址整体错位
- 严重度：严重（设备误动作：PLC 收到错位的数）
- 把握：确定
- 位置：`src/06检测工具/08PLC写/PlcWriteParams.cpp:50-51`；`src/06检测工具/00公共/PlcWordCodec.h:25-36`
- 触发：输出分配表是现场手敲的 JSON 文本（参数 `rows`，界面没有下拉，全仓 `09界面` 里没有它的编辑器）。某一行写成 `"format":"S32"`、`"int32"`、`"float"` 之类 → `plcFormatFromText` 认不出，回落成 U16，这一行只占 **1 个字**而不是 2 个 → 这一行之后的所有行全部前移一个寄存器写进 PLC；`wordOrder` 写错同样静默回落成 highFirst。值若恰好在 0–65535 内，`plcEncodeValue` 不会拒绝，整条写成功、状态 Ok，没有任何报错。
- 依据：
  ```cpp
  row.format = plcFormatFromText(o.value(QStringLiteral("format")).toString(QStringLiteral("u16")));
  row.order  = plcOrderFromText(o.value(QStringLiteral("wordOrder")).toString(QStringLiteral("highFirst")));
  // PlcWordCodec.h：认不出按最保守的档：单字无符号，不会越界读
  return PlcWordFormat::U16;
  ```
  「保守档」的理由只对**读**成立（07PLC读的 format 是 Enum 参数，宿主已校验）；写侧的 format 来自自由文本，回落等于改变了寄存器布局。`TestCommTools.cpp` 里所有 PLC 写用例都只用合法的 u16/s16/s32/f32，没有「认不出的格式要被拒绝」的用例。
- 建议修法：`parseRows` 里对 `format` / `wordOrder` 做白名单校验（缺键才取缺省，有键但不认识 → 返回 false 并点名第几行、写的是什么），与 scale 为 0 的拒绝同一口径。

### 2. 位置修正「单点」来源仍按 `refAngle` / `offsetAngle` 旋转基准，而参数提示写着「这一项不起作用」
- 严重度：重要（下游全部 ROI 被转错位置，量测值错，可能误判）
- 把握：确定
- 位置：`src/06检测工具/17位置修正/FixtureTool.cpp:141-145, 157-159, 191-192, 200`；参数提示 `FixtureParams.cpp:50-54`
- 触发：sourceKind = point（README：「只跟平移」），而 `refAngle` 非 0（先用「点+角度」示教过再切回单点；refAngle 在单点下被隐藏，值仍留着）或填了专家档 `offsetAngle` → 基准带一个 `offsetAngle − refAngle` 的旋转发布出去，下游八个跟随基准的 ROI 绕当前点转过去；单点模式不出「旋转量」检查项（`!bWithAngle ||` 直接放行），界面上也不画方向线，现场看不出来。
- 依据：
  ```cpp
  ref.dAngleDeg = bTwoPoints ? angleOfTwoPointsDeg(...) : m_params.refAngleDeg();   // 单点也取 refAngle
  cur.dAngleDeg += m_params.offsetAngleDeg();                                        // cur 初值 0
  hoBase.VectorAngleToRigid(ref..., ref.dAngleDeg * kDegToRad, cur..., cur.dAngleDeg * kDegToRad);
  const bool bRotOk = !bWithAngle || ...;                                            // 单点不判旋转
  ```
  `refAngle` 的提示原文「单点来源不校正旋转，这一项不起作用」。`TestFixture.cpp:118-136` 的单点用例 refAngle 用的是缺省 0，照不出；全仓用例里 `offsetAngle` 零命中。
- 建议修法：单点来源时参考角与当前角都强制为 0（或 offsetAngle 也隐藏/忽略），只发纯平移基准。

### 3. 位置修正「两点 + 校正尺度」时 `offsetAngle` 只进判定与输出、不进基准矩阵
- 严重度：重要（输出的 curAngle / rotation 与真正发布的 base 不一致）
- 把握：确定
- 位置：`src/06检测工具/17位置修正/FixtureTool.cpp:159, 174-185, 197`
- 触发：sourceKind = twoPoints、useScale = 真、offsetAngle ≠ 0 → `cur.dAngleDeg` 加了偏移角（rotation 判定、curAngle 输出、叠加方向线都带上了），但基准走 `VectorToSimilarity` 只吃两对点，偏移角完全不进矩阵；同样参数关掉 useScale 时偏移角又生效 → 同一组参数开关一个「校正尺度」，下游 ROI 的旋转差一个偏移角。
- 依据：useScale 分支 `htQx/htQy` 只加了 `offsetRow/offsetCol`，没有绕当前点再转 `offsetAngle`；非尺度分支 `VectorAngleToRigid(..., cur.dAngleDeg)` 是带偏移角的。`offsetAngle` 没有 `strDependKey`，两点 + 尺度下界面照样显示可改。用例零覆盖。
- 建议修法：尺度分支在 `VectorToSimilarity` 之后再绕当前点 `HomMat2dRotate(offsetAngle)`；或该组合下隐藏并拒绝非 0 的 offsetAngle。

### 4. 差分比对换了 `modelFile`（同一实例热改参数）后不会重新装载，继续拿旧模型比
- 严重度：重要（用错模型判定，可能漏检判 OK）
- 把握：确定
- 位置：`src/06检测工具/29差分比对/VariationCompareTool.cpp:82-100, 350-354`
- 触发：工位运行中把差分比对的 `modelFile` 改成另一份 `.vam`（属性表改参 → `StationRunner::setParam` → `applyParams` 在原实例上生效，不重建实例），且旧模型已在内存（`m_bReady == true`）→ 装载条件 `!m_bReady && ... && m_strLoadedFrom != assetStem()` 恒假，新文件永远不装；节点照旧按上一份模型比对，图幅相同时一条错都不报，界面上显示的却是新路径。
- 依据：
  ```cpp
  // applyParams：只记四个计数器、m_params = next，没有任何「换了 modelFile 就作废」的逻辑
  if (!m_bReady && !m_bTraining && !m_params.modelFile().isEmpty() && m_strLoadedFrom != assetStem()) { ...loadAssets... }
  ```
  该处注释写着「基名变了才重试（配方换型时正好会变）」，但前置的 `!m_bReady` 让「基名变了」在已有模型时根本到不了。对照：灰度匹配 / 形变匹配的 applyParams 都有 `bSourceChanged`（modelFile 变了就 loadAssets）。`TestVariationCompare.cpp` 的装载用例全是新实例首装，没有同实例换文件。
- 建议修法：applyParams 里比较新旧 `assetStem()`，不同就 `resetModel()` 并清 `m_strLoadedFrom`，下一帧走装载。

### 5. 差分比对的「按基准摆正」开关在模型已就绪后改动不再核对，训练与比对坐标系可以静默不一致
- 严重度：重要（满屏假差异或校正两次；README 点名的「最容易配错」场景）
- 把握：确定
- 位置：`src/06检测工具/29差分比对/VariationCompareTool.cpp:185-195, 205, 249, 341, 284`（`VariationCompareTool.h:61`）
- 触发：模型训练好（或从文件装好）之后，在属性表里切换 `alignByBase` → `run()` 直接按新开关处理输入图再与旧模型比，不报错。README 原文：「装载时若 alignByBase 与落盘时不一致直接拒绝——训练与比对必须在同一坐标系」，这道闸只在 `loadAssets` 首装时生效。
- 依据：成员 `m_bModelAlignByBase` 在 3 处被赋值，全仓**没有一处读取**（grep 只有赋值）；`run()` 里没有「当前开关 ≠ 模型训练时开关」的判断。用例 `TestVariationCompare.cpp:301-314` 只测了新实例首装被拒。
- 建议修法：`run()` 比对前加 `if (m_bReady && m_bModelAlignByBase != m_params.alignByBase()) → ConfigError`，文案与 loadAssets 的同一句。

### 6. 灰度匹配发布的 base 没做 +0.5 像素口径换算，参考点也取矩形端点中点而非训练域重心
- 严重度：重要（下游跟随基准的 ROI 系统性偏移，带旋转时最大约 1.4 px）
- 把握：确定（+0.5 部分）；可能（参考点部分，取决于 ROI 是否带小数）
- 位置：`src/06检测工具/33灰度匹配/NccMatchTool.cpp:64, 275, 289, 362, 376`
- 触发：①来料带旋转 θ → base 由 `VectorAngleToRigid(ref, 0, found, θ)` 按 point_2d 口径建，下游经 `transformBasePoint`（affine_trans_pixel，像素口径）消费，误差 = (R(θ)−I)·(0.5,0.5)：10° 约 0.12 px、90° 约 0.71 px、180° 约 1.41 px。②模型框坐标带小数时（界面拖框），`m_dRefRow = (r1+r2)/2` 与 HALCON NCC 模型真实原点（训练域 = 离散化后矩形的重心）可差到 0.5 px，base 整体平移。
- 依据：README §`17位置修正`：「vector_angle_to_rigid / vector_to_similarity 按 point_2d 口径解矩阵…下游消费 base 走的是像素口径…两者在带旋转时差整 1 px。算子给喂进原语的坐标统一 +0.5 来对齐」。同目录其它构造 base 的地方都照做了：`FixtureTool.cpp:191`、`FindCornerTool.cpp:284`、`BvRoughLocateTool.cpp:1028`（且 Bv 用的是训练域重心 `slot.dCogRow`）；只有 NCC 四处没有。`TestNccMatch.cpp:132-137` 用 `AffineTransPoint2d`（point_2d 口径）且相对容差 1%（约 1.5 px）比对，照不出来。
- 建议修法：四处 `VectorAngleToRigid` 的行列都 +0.5；`m_dRefRow/Col` 改成训练时 `hoRoi.AreaCenter` 的重心（写进 .model.json），与形状匹配同口径。

### 7. 成像质量闸门对 16 位图的削顶 / 压黑判断失效，过曝图被判合格
- 严重度：重要（闸门静默放行；README 称这个节点存在的理由就是拦过曝）
- 把握：确定
- 位置：`src/06检测工具/30成像质量/ImageQualityTool.cpp:99-100`；`ImageQualityParams.cpp:24-31`
- 触发：上游送 uint2 图（相机 Mono10/12，README 别处已提到这种现场情形）→ `Threshold(highLevel, 255.0)` 只数灰度落在 [250,255] 的像素，12 位图满幅 4095 的削顶像素一个都数不进来 → clipHigh ≈ 0 判合格；压黑 [0,5] 在 16 位量程里也几乎无意义。参数 `highLevel` 上限钉在 255，现场改不过来；节点不拒绝非 byte 图。
- 依据：同目录的二维码（`DataCodeTool.cpp:237-238`）与颜色识别（`ColorRecognizeTool.cpp:97-100`）都显式处理了非 byte 图；本节点没有。清晰度 / 对比度是对亮度归一的，不受影响，所以闸门四条里恰好只有削顶 / 压黑这两条静默失效。
- 建议修法：非 byte 图要么按 ConfigError 拒绝（说清要先在预处理第⑥段转 8 位），要么按像素类型的满量程换算电平。

### 8. 形变匹配（透视 / 描述符档）第 0 个实例的仿射逼近在逐实例 try 之外又算一遍，坏实例让整个节点 Failed
- 严重度：次要
- 把握：确定
- 位置：`src/06检测工具/34形变匹配/DeformableMatchTool.cpp:361-392`
- 触发：第 0 个匹配的原点投影 w≈0（四角之一为 NaN）→ 逐实例的 try 接住了（写六个 NaN），紧接着 `if (i == 0)` 分支对同一组点再调 `aff.VectorToHomMat2d(...)`，这一次不在 try 里 → 冒到外层 catch，整节点 Failed，其余好实例的结果全丢。若 HALCON 不抛而给出 NaN 矩阵，则会 `setFrameMat` 一个含 NaN 的 base（README：不发含 NaN 的矩阵，下游每个 ROI 都会变 NaN）。
- 依据：注释自己写着「逐实例接住，坏的写六个 NaN…不让一个坏实例把整个节点打成 Failed」，但第 0 个的 base 计算没有复用那次结果；穴位分支（`runCavities:477-479`）则有 `bPoseOk` 有限性检查，变长分支没有。
- 建议修法：`i == 0` 直接复用逐实例算出的 `varBaseInst` / `dAngleInst`；不有限时不发 base、按未找到处理第 0 个。

### 9. 条件节点对数值型条件源的 NaN 放行（「为真」「不等于」两档）
- 严重度：次要
- 把握：可能（取决于现场是否把量测值当条件源）
- 位置：`src/06检测工具/43条件/ConditionTool.cpp:35-38, 85-88, 101-110`
- 触发：条件源是数值字段且这一件没量到（NaN，例如「斑点.areaMax」「找圆.diameter」）→ `v.toString()` 是 "nan" 非空，不走「空文本静默不放行」；`truthOf` 里 `NaN != 0.0` 为真 → 「为真时执行」放行；「不等于 X」时 `|NaN − X| <= …` 为假 → 判不相等 → 放行。
- 依据：同文件第 87 行专门为「形状匹配没找到时模板名是空串」写了不放行的保护，理由正是「若因此放行，就会在单位基准上量出一片红」；数值 NaN 是同一类「没量到」，却走了放行方向。
- 建议修法：数值型源值为 NaN / Inf 时与空文本同等处理（静默不放行）。

### 10. 预处理「帧平均」遇到多通道 byte 图静默只平均第 1 通道，攒满一组后输出从彩图变成单通道
- 严重度：次要
- 把握：确定
- 位置：`src/06检测工具/21预处理/PreprocessTool.cpp:67-100`
- 触发：彩色相机（图像源关了「转灰度」）+ frameAvg ≥ 2 → `GetImagePointer1` 只取第 1 通道（R），类型仍是 byte 不被拒绝；前 N−1 帧输出原彩图，第 N 帧起输出单通道 R 平均图 → 下游颜色提取 / 颜色识别从第 N 帧起报「要彩色图」，或灰度算子突然改看 R 通道。
- 依据：类型检查只看 `hsType != byte`，没看通道数；注释「悄悄跳过会让用户以为开了帧平均其实没开——宁可明确拒绝」的原则同样适用于多通道。
- 建议修法：`CountChannels() > 1` 时同样 ConfigError 拒绝（或逐通道累加）。

---

## 违反模块规定

1. **README「新增一个算子的检查清单」第 12 条**：「每轮开头先把自己声明的输出清成缺省…尤其是提前返回的失败路径——单跑会沿用上一轮的结果表，不清就会读到上一轮的值（`FindCircleTool` / `FitLineTool` 有没清全的先例）」
   - `src/06检测工具/04找圆/FindCircleTool.cpp:24-29`：声明的 `row` / `col` / `radius` 开头仍没清，BadInput 与 HALCON 异常两条早退路径会留下上一轮的圆心 / 半径（下游位置修正、几何运算单跑时读到旧值）。README 点名的先例至今只修了一半。
   - `src/06检测工具/12拟合直线/FitLineTool.cpp:63-73`：`profile` / `profileLen` / `edgePos` / `edgeAmp` 开头不清，关掉「输出幅值曲线」后单跑仍挂着上一轮的剖面。
   - `src/06检测工具/22几何校正/RectifyTool.cpp:146-150`：裁剪框被推出图外时返回 Ok 但不写 `image`，开头也没清 → 单跑时下游拿到上一帧的裁剪图（产线每帧新表，不受影响）。
   - `src/06检测工具/08PLC写/PlcWriteTool.cpp:18-96`：`wordCount` 开头不清，失败路径留上一轮的字数。
2. **README 同清单第 8 条**：「参数三处要同时改：specs() / fromSet() / toJson()」
   - `src/06检测工具/00公共/DlNode.h:56-58, 61-78`：`prevModelDir` 进了 specs，但 `read()` 不读、`toJson()` 不写（三个 DL 节点共用）。生产保存走 `node.params` 快照、`ITool::save` 只有用例调用，所以目前没有「存盘后退回缺省」的实际后果，但与规则不符，往返用例也钉不住它。
3. **README「`17位置修正`」节**：「算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`」
   - `src/06检测工具/48粗定位/BvRoughLocateTool.cpp:1028, 1030`：`VectorAngleToRigid` 与 `setFrameMat` 在 `run()` 里没有任何 try 包着（`run()` 整体无 try）；有限输入下不会抛，影响很小，记录在案。
4. **README「`17位置修正`」节 / §T2 P1**：「基准系点变换统一走 abi/BaseTransform.h…像素口径」与「算子给喂进原语的坐标统一 +0.5」
   - `src/06检测工具/33灰度匹配/NccMatchTool.cpp:275, 289, 362, 376`（同正文第 6 条）。
5. **README「`29差分比对`」节**：「装载时若 alignByBase 与落盘时不一致直接拒绝——训练与比对必须在同一坐标系」
   - `src/06检测工具/29差分比对/VariationCompareTool.cpp`（同正文第 5 条：只拦了装载，没拦运行中切换）。

> 已知、未计入：README §「HALCON 优化」写明「另开任务卡：约 20 个节点的算子只收单通道图却不转灰度」。本次读到的找圆、斑点（16 位极性阈值 256 上限）、差分比对（彩图进 train/compare）、OCR 手动档（阈值 255 上限）都属这张卡，没有逐条重复报。

---

## 覆盖范围

**完整读过**
- `00公共/`：ToolHelpers.h、PlcWordCodec.h、AssetLock.h、DlNode.h、DlPackage.h、DlPackage.cpp、CavityAssign.h、TrendAnalysis.h、CaliperPath.h
- `06判定/` JudgeTool.cpp、JudgeParams.cpp/.h；`43条件/` ConditionTool.cpp、ConditionParams.cpp
- `44/45/46` 三个 DL 节点的 Tool.cpp，`46` 的 Params.cpp
- `05像素转物理/` PixelToPhysicalTool.cpp；`17位置修正/` FixtureTool.cpp、FixtureParams.cpp（1–125 行）
- `07PLC读/` PlcReadTool.cpp、PlcReadParams.cpp；`08PLC写/` PlcWriteTool.cpp、PlcWriteParams.cpp
- `33灰度匹配/` NccMatchTool.cpp；`29差分比对/` VariationCompareTool.cpp；`22几何校正/` RectifyTool.cpp；`25找顶点/` FindCornerTool.cpp
- `13几何运算/` GeoCalcTool.cpp；`18计算/` CalcTool.cpp；`50数据历史/` DataHistoryTool.cpp；`04找圆/` FindCircleTool.cpp
- `21预处理/` PreprocessTool.cpp；`01图像源/` FastBmpRead.cpp、ImageSourceTool.cpp（60–197 行）；`20发送结果/` SendResultTool.cpp

**部分读过**
- `02形状匹配/` ShapeMatchTool.h 全文、ShapeMatchTool.cpp 1–420 与 985–1631 行（run / runCavities / trainAll / loadModel / applyParams）；**train()、selectContours、tryLoadSlot（约 420–985 行）与 ShapeMatchParams.cpp 没读**
- `48粗定位/` BvRoughLocateTool.cpp 576–1118 行（searchSlot / run），BvFineStage.cpp 234–507 行；BvRoughLocateParams.cpp 与 trainSlot / 品种缓存没读
- `34形变匹配/` DeformableMatchTool.cpp 170–521 行；`16OCR/` OcrTool.cpp 60–520 行；`15二维码/` DataCodeTool.cpp 180–445 行；`10斑点/` BlobTool.cpp 80–460 行；`27轮廓缺陷/` ContourDefectTool.cpp 100–300 行；`30成像质量/` ImageQualityTool.cpp 40–168 行与 Params 片段
- 只 grep 过：`12拟合直线/` FitLineTool.cpp（输出清理）、`26卡尺阵列` / `47趋势边缘` 的个数参数、`51颜色识别`（位深检查）、`00公共/BvImageTransfer.h`、`BvRoughImage.h`（try 覆盖）

**没读**
- `00公共/` BvCaliper.h、BvFineModel.h、BvRoughModel.h、BvImageTransferModel.h 的正文
- `03卡尺`、`11浓淡检测`、`14一维码`、`23找椭圆`、`24找矩形`、`26卡尺阵列`、`31表面纹理`、`32划痕`、`35`–`42` 图像类节点、`47趋势边缘`、`49点集拟合`、`51颜色识别` 的 Tool.cpp 正文；`25找顶点/FindCornerAiEdge.cpp`；`16OCR/` OcvTemplates.cpp 与深度 OCR 引擎；除上列外的全部 *Params.cpp

**为核实调用方读过的范围外文件**：`01视觉内核/abi/` ITool.h、CheckItem.h、ResultTable.h、BaseTransform.h（片段）；`01视觉内核/FlowEngine.cpp`、`StationRunner.cpp`（grep 级：每帧新表、单跑沿用旧表、setParam 在原实例上 applyParams）；`src/tests/` TestFixture.cpp、TestNccMatch.cpp、TestVariationCompare.cpp、TestCommTools.cpp 相关段落。
