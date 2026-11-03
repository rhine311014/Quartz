<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en" sourcelanguage="zh_CN">
    <context>
        <name>Tools</name>
        <message>
            <source>**反照率**就是「把高低差造成的明暗抹平之后」的那张图——检测印刷/污渍/缺料时把下游的输入图键指到它。高度场看形貌（压痕、凸点）。只要一样时选对应档，能省掉另外两样的计算</source>
            <translation>**Albedo** is the image "with the shading caused by height differences flattened out" — for print, stain or missing-material inspection, set the Input image keys of the downstream node to it. The height field shows topography (dents, bumps). If you need only one of them, choose the matching option to skip computing the other two</translation>
        </message>
        <message>
            <source>**必须把 ROI 罩在被测面上，不要用整幅**。画面里常有大片黑底或治具，整幅统计会被它们主导——一半画面是黑的时候，均值、对比度、削顶占比全都没有意义</source>
            <translation>**The ROI must cover the surface under test, not the whole image**. The frame often contains large black backgrounds or fixtures that would dominate whole-image statistics — when half the frame is black, the mean, contrast and clipping ratio are all meaningless</translation>
        </message>
        <message>
            <source>**必须用稳健算法**（tukey / huber 族），这是本节点成败的关键：普通最小二乘会被大缺口整体拽偏，于是缺口把自己藏掉一半，而且**缺口越大藏得越多**——恰好在最该报警的时候最不准。非稳健档只留给诊断用。注意算法名三种形状各不相同：直线 tukey/huber、圆 atukey、椭圆 ftukey（geotukey 圆与椭圆共用）</source>
            <translation>**A robust algorithm is a must** (tukey / huber family); this node stands or falls on it: ordinary least squares is pulled off course by a large notch, so the notch hides half of itself, and **the bigger the notch, the more it hides** — least accurate exactly when the alarm matters most. The non-robust options are for diagnostics only. Note that the algorithm names differ by shape: line tukey/huber, circle atukey, ellipse ftukey (geotukey is shared by circle and ellipse)</translation>
        </message>
        <message>
            <source>**每条边**的扇区数（两条边各用这个数，不是两条合计）</source>
            <translation>Number of measure regions **per edge** (each of the two edges uses this number; it is not the total for both)</translation>
        </message>
        <message>
            <source>**端点相邻**（union_adjacent_contours_xld）：两截的端点离得近就接，不管方向——转角处会把相交的另一条边也接进来。**共线**（union_collinear_contours_xld）：只接落在同一条直线上的两截，方向差、横向错位都有上限——边被一个缺口/遮挡断成两截时用它，缺口对面的边不会被误接。书 10.3.2：共线用 collinear、同向邻近用 straight、端点邻近用 adjacent</source>
            <translation>**Adjacent endpoints** (union_adjacent_contours_xld): joins two pieces whenever their endpoints are close, regardless of direction — at a corner it also joins in the other, intersecting edge. **Collinear** (union_collinear_contours_xld): joins only pieces lying on the same straight line, with limits on direction difference and lateral offset — use it when an edge is broken in two by a notch or occlusion; the edge across the notch will not be joined by mistake. Book §10.3.2: collinear for collinear pieces, straight for nearby pieces in the same direction, adjacent for nearby endpoints</translation>
        </message>
        <message>
            <source>**能定死就别用「自动」**：自动判别要把每种码制都试一遍，慢且更容易误判（相近码制之间本来就可能互相解得通）。真要多种混读，用下面的「多码制清单」只列会出现的那几种</source>
            <translation>**If the code type can be fixed, do not use "Auto"**: auto-detection tries every code type, which is slow and more prone to misreads (similar code types can sometimes decode as each other). If you really need to read mixed types, list only the types that actually occur in the "Code type list" below</translation>
        </message>
        <message>
            <source>**行**方向的缩放范围。范围给宽了会慢，也更容易在纹理里找到假的</source>
            <translation>Scale range in the **row** direction. A wide range is slow and more likely to find false matches in texture</translation>
        </message>
        <message>
            <source>*_strongest 只有量宽模式可用（measure_pos 不认这三档），参数层会拦</source>
            <translation>*_strongest is only available in edge-pair (width) mode (measure_pos does not accept these three options); the parameter check rejects it otherwise</translation>
        </message>
        <message>
            <source>0 = auto。书 11.2：层数越多顶层越小、越快，但太小的模板到顶层就认不出来了</source>
            <translation>0 = auto. Book §11.2: more levels make the top level smaller and faster, but a template that is too small can no longer be recognized at the top level</translation>
        </message>
        <message>
            <source>0 = auto。查找时图上边缘至少要有的梯度幅值，压噪声用</source>
            <translation>0 = auto. The minimum gradient amplitude an image edge must have during search; suppresses noise</translation>
        </message>
        <message>
            <source>0 = auto。模板里边缘的最低梯度幅值；调高会丢弱边</source>
            <translation>0 = auto. The minimum gradient amplitude of edges in the template; raising it drops weak edges</translation>
        </message>
        <message>
            <source>0 = auto（按模板尺寸自动定）</source>
            <translation>0 = auto (set automatically from the template size)</translation>
        </message>
        <message>
            <source>0 = auto；必须 ≤ 高阈</source>
            <translation>0 = auto; must be ≤ the high threshold</translation>
        </message>
        <message>
            <source>0 = auto；必须 ≥ 最小对比度</source>
            <translation>0 = auto; must be ≥ min contrast</translation>
        </message>
        <message>
            <source>0 = auto；查找时边缘至少要有的对比度，抗噪用；必须 ≤ 低阈（低阈为 0 时 ≤ 高阈）</source>
            <translation>0 = auto; the minimum contrast an edge must have during search, against noise; must be ≤ the low threshold (≤ the high threshold when the low threshold is 0)</translation>
        </message>
        <message>
            <source>0 = 一条划痕都不许有</source>
            <translation>0 = not a single scratch allowed</translation>
        </message>
        <message>
            <source>0 = 不判。一大段量不到边往往比偏离更严重——那里可能整块缺了</source>
            <translation>0 = not judged. A long stretch where no edge is found is often worse than a deviation — a whole piece may be missing there</translation>
        </message>
        <message>
            <source>0 = 不判。有几处根本量不到往往比「量到但超差」更严重——那说明那里压根没有特征</source>
            <translation>0 = not judged. A few spots where nothing can be measured is often more serious than "measured but out of tolerance" — it means there is no feature there at all</translation>
        </message>
        <message>
            <source>0 = 不判个数</source>
            <translation>0 = count not judged</translation>
        </message>
        <message>
            <source>0 = 不求精；每次按当前旋转中心估计让 Mark 绕中心转 ± 求精角，再走 3 步</source>
            <translation>0 = no refinement; each refinement rotates the Mark by ± the refine angle about the current rotation-center estimate, taking 3 more moves</translation>
        </message>
        <message>
            <source>0 = 不缩放，保持裁出来的原尺寸。填了就缩放到这个尺寸（宽高要一起填）</source>
            <translation>0 = no scaling; the cropped size is kept. If set, the output is scaled to this size (fill in width and height together)</translation>
        </message>
        <message>
            <source>0 = 不补</source>
            <translation>0 = no compensation</translation>
        </message>
        <message>
            <source>0 = 找不到也不判 NG</source>
            <translation>0 = not NG even if nothing is found</translation>
        </message>
        <message>
            <source>0 = 找全部。找多个时：行 / 列 / 分数这些单值字段只是分数最高的那个，全部的在「全部…」字段里；下游跟着本节点位置量的节点也只量这一个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N</source>
            <translation>0 = find all. When several are found, single-value fields such as row / column / score hold only the highest-scoring one; all of them are in the "All …" fields. Downstream nodes that measure relative to the position of this node also measure only that one — to measure each one, turn on "Per-instance inspection" in the expert parameters. When a tray should hold N parts, also set "Min count" to N</translation>
        </message>
        <message>
            <source>0 = 按模型区短边自动推出（推荐）。层数越少粗搜越贵：20 MP 图上实测 2 层 = 11652 ms/帧，6 层 = 13.7 ms，分数相同</source>
            <translation>0 = derived automatically from the short side of the model region (recommended). Fewer levels make the coarse search more expensive: measured on a 20 MP image, 2 levels = 11652 ms/frame vs. 6 levels = 13.7 ms, with the same score</translation>
        </message>
        <message>
            <source>0 = 由软件按参考图估；滞后阈值的高阈。缺省 20 是用户 09-21 在现场定下的值</source>
            <translation>0 = estimated by the software from the reference image; this is the upper hysteresis threshold. The default 20 was set by the user on site on 09-21</translation>
        </message>
        <message>
            <source>0–1 的比值（0.95 = 95%）；缓冲里「好」的样本占比低于它报警；0 = 不判</source>
            <translation>A ratio from 0 to 1 (0.95 = 95%); alarms when the share of "good" samples in the buffer falls below it; 0 = not judged</translation>
        </message>
        <message>
            <source>1 = 关。≥2 时攒够这么多帧出一张平均图，噪声按约 √N 下降（A2 实测重复性随噪声线性变差，这一段直接买精度）。两个前提：场景必须**静止**（动的东西会被抹成拖影），且输出比输入**滞后最多 N 帧**（攒满一组才换一张）。单次触发一帧一件的产线用不上它——那种场合一次运行只有一帧</source>
            <translation>1 = off. At ≥2, frames are accumulated until this many are collected and one averaged image is output; noise drops by about √N (A2 tests: repeatability worsens linearly with noise, so this step buys precision directly). Two preconditions: the scene must be **static** (anything moving is smeared into a trail), and the output **lags the input by up to N frames** (a new image comes only once a full batch is collected). It is of no use on lines with one trigger, one frame, one part — there each run has only one frame</translation>
        </message>
        <message>
            <source>101 基础粗定位</source>
            <translation>101 Base rough search</translation>
        </message>
        <message>
            <source>102 线定位</source>
            <translation>102 Line search</translation>
        </message>
        <message>
            <source>103 角定位</source>
            <translation>103 Corner search</translation>
        </message>
        <message>
            <source>104 圆定位</source>
            <translation>104 Circle search</translation>
        </message>
        <message>
            <source>105 几何版写辅助角</source>
            <translation>105 aux angle in geometry mode</translation>
        </message>
        <message>
            <source>105 检查窗口按意图</source>
            <translation>105 check window as intended</translation>
        </message>
        <message>
            <source>105 矩形定位</source>
            <translation>105 Rect search</translation>
        </message>
        <message>
            <source>135° 对角线</source>
            <translation>135° diagonal</translation>
        </message>
        <message>
            <source>1×3 横线</source>
            <translation>1×3 horizontal line</translation>
        </message>
        <message>
            <source>1×3 竖线</source>
            <translation>1×3 vertical line</translation>
        </message>
        <message>
            <source>2/5 交叉</source>
            <translation>2/5 Interleaved</translation>
        </message>
        <message>
            <source>2/5 工业</source>
            <translation>2/5 Industrial</translation>
        </message>
        <message>
            <source>270°（逆时针）</source>
            <translation>270° (counterclockwise)</translation>
        </message>
        <message>
            <source>302 圆心总进 aux2</source>
            <translation>302 circle center always to aux2</translation>
        </message>
        <message>
            <source>302 角圆组合定位</source>
            <translation>302 Corner-circle search</translation>
        </message>
        <message>
            <source>32 位浮点</source>
            <translation>32-bit float</translation>
        </message>
        <message>
            <source>3×3 正方形</source>
            <translation>3×3 square</translation>
        </message>
        <message>
            <source>3×3 菱形</source>
            <translation>3×3 diamond</translation>
        </message>
        <message>
            <source>45° 对角线</source>
            <translation>45° diagonal</translation>
        </message>
        <message>
            <source>90°（逆时针）</source>
            <translation>90° (counterclockwise)</translation>
        </message>
        <message>
            <source>A 权重</source>
            <translation>Weight A</translation>
        </message>
        <message>
            <source>AI 分类</source>
            <translation>AI classification</translation>
        </message>
        <message>
            <source>AI 推理设备</source>
            <translation>AI inference device</translation>
        </message>
        <message>
            <source>AI 缺陷分割</source>
            <translation>AI defect segmentation</translation>
        </message>
        <message>
            <source>AI 缺陷检测</source>
            <translation>AI defect detection</translation>
        </message>
        <message>
            <source>AI 边缘</source>
            <translation>AI edges</translation>
        </message>
        <message>
            <source>AI 边缘置信度</source>
            <translation>AI edge confidence</translation>
        </message>
        <message>
            <source>AI 边缘：边像素的置信度下限（0.5–1；0.5 = 不滤）。假边多就调高，边断了就调低</source>
            <translation>AI edges: lower confidence limit for edge pixels (0.5–1; 0.5 = no filtering). Raise it when there are false edges, lower it when edges break up</translation>
        </message>
        <message>
            <source>B 一次最多变多少</source>
            <translation>How much B may change per part</translation>
        </message>
        <message>
            <source>B 权重</source>
            <translation>Weight B</translation>
        </message>
        <message>
            <source>B 的角度一次最多变多少</source>
            <translation>How much the angle of B may change per part</translation>
        </message>
        <message>
            <source>B 节点上取角度的字段名，单位**度**：拟合直线是 phi，形状匹配是 angle</source>
            <translation>Name of the angle field on node B, in **degrees**: phi for Fit Line, angle for Shape Match</translation>
        </message>
        <message>
            <source>B 蓝</source>
            <translation>B (blue)</translation>
        </message>
        <message>
            <source>B 通道</source>
            <translation>B channel</translation>
        </message>
        <message>
            <source>BV 101 的三选一。区域 = 归一化灰度相关（现场模板全是它）；几何 = 边缘形状匹配（HALCON 形状模型近似，须现场图回归）；固定点 = 不匹配，主点取图像中心或参考点、角度 0、分数 1</source>
            <translation>The three choices of BV tool 101. Region = normalized gray correlation (all field templates use it); Geometry = edge shape matching (approximated with a HALCON shape model, regress on field images); Fixed point = no matching: main point is the image center or the reference point, angle 0, score 1</translation>
        </message>
        <message>
            <source>BV AcceptScore。区域方式实际门槛 = 0.9 × 相似度（BV 库内规则）；几何方式 = 相似度</source>
            <translation>BV AcceptScore. Region mode actually accepts at 0.9 × similarity (BV library rule); geometry mode at the similarity itself</translation>
        </message>
        <message>
            <source>BV Granularity。HALCON 形状模型不直接对应：金字塔层数取自动（近似，只原样保存）</source>
            <translation>BV Granularity. No direct HALCON shape-model counterpart: pyramid levels are automatic (approximation; value kept as is)</translation>
        </message>
        <message>
            <source>BV LengthThre（像素）→ HALCON Contrast 的第三项 min_size（近似映射）</source>
            <translation>BV LengthThre (pixels) → min_size, the third element of HALCON Contrast (approximate mapping)</translation>
        </message>
        <message>
            <source>BV MorphStructType。自定义宽高只对腐蚀 / 膨胀生效，其余方式按 1×3 横线（与 BV 相同）</source>
            <translation>BV MorphStructType. The custom size applies only to erosion / dilation; other operations use a 1×3 horizontal line (same as BV)</translation>
        </message>
        <message>
            <source>BV MorphType（按代码 0 = 腐蚀 … 7 = 中值）。中值滤波固定 3×3、不看结构元</source>
            <translation>BV MorphType (by code: 0 = erosion … 7 = median). The median filter is always 3×3 and ignores the structuring element</translation>
        </message>
        <message>
            <source>BV NoiseThre（灰度级）→ HALCON Contrast；MinContrast 取它的一半（近似映射）</source>
            <translation>BV NoiseThre (gray levels) → HALCON Contrast; MinContrast takes half of it (approximate mapping)</translation>
        </message>
        <message>
            <source>BV 仿射框的斜切（弧度）。P1 按 0 近似，只原样保存</source>
            <translation>Skew of the BV affine box (radians). Approximated as 0 in P1; only kept as is</translation>
        </message>
        <message>
            <source>BV 位置的图像旋转（CamDisp 的 R：0/1/2/3）。90° = 图像逆时针转 90°，转后宽高互换。定位结果、标定都在转后的图上——导入的标定只在同一变换下可用</source>
            <translation>Image rotation of the BV position (CamDisp R: 0/1/2/3). 90° = the image is rotated 90° counterclockwise and width / height swap. Locating results and calibration are in the rotated image, so an imported calibration is valid only under the same transform</translation>
        </message>
        <message>
            <source>BV 位置的图像镜像（CamDisp 的 MH / MV），在旋转之后、按转后的图幅翻</source>
            <translation>Image mirroring of the BV position (CamDisp MH / MV), applied after rotation on the rotated image size</translation>
        </message>
        <message>
            <source>BV 位置的图像预处理（CamDisp 的 UsePreProcessParam）：在旋转镜像之后、定位之前对整幅图做一次灰度形态学。只对 8 位黑白图，彩色图与 16 位图跳过</source>
            <translation>Image preprocessing of the BV position (CamDisp UsePreProcessParam): one gray-value morphology on the whole image after rotation / mirroring and before locating. Only for 8-bit monochrome images; color and 16-bit images are skipped</translation>
        </message>
        <message>
            <source>BV 八字模式</source>
            <translation>BV eight-shape mode</translation>
        </message>
        <message>
            <source>BV 的 105 在输出模式 0 下，区域粗定位把粗定位角写进辅助角 0、几何粗定位不写（恒 0，X-73）。打开后几何版也写</source>
            <translation>In output mode 0, BV 105 writes the rough angle into aux angle 0 for pattern rough search but not for geometry rough search (always 0, X-73). When on, the geometry version writes it too</translation>
        </message>
        <message>
            <source>BV 的 105 检查工具推算窗口时把粗定位位置与模板原点传反了（窗口中心 = R(θ)(c−P)+O，X-70），产品偏离训练位置越远窗口偏得越远。打开后按意图 R(θ)(c−O)+P</source>
            <translation>BV 105 swaps the rough position and the template origin when deriving the check window (window center = R(θ)(c−P)+O, X-70), so the window drifts further the more the product moves away from the training position. When on, the intended R(θ)(c−O)+P is used</translation>
        </message>
        <message>
            <source>BV 的 302 只有几何粗定位时把圆心写进辅助点 2，区域粗定位与无粗定位不写（X-72）。打开后三种都写</source>
            <translation>BV 302 writes the circle center into aux point 2 only with geometry rough search, not with pattern or no rough search (X-72). When on, all three write it</translation>
        </message>
        <message>
            <source>BV 的 SearchRect。指定区域时只在框内找（判据是训练框的重心落在框内；BV 的判据闭源，框要留余量）</source>
            <translation>BV SearchRect. With a specified region, only matches whose training-box center of gravity lies inside the box are found (BV's criterion is closed source; leave a margin)</translation>
        </message>
        <message>
            <source>BV 的定位工具类型。101 = 只有粗定位（主点 = 参考点）；102 找 1 条线（主点 = 线上首末参与点的中点）；103 找 2 条线求交（角点）；104 找圆（圆心或直径端点）；105 找 4 条线（11 种角点 / 中点输出，可加检查模板）；302 两线交点 + 找圆。精定位的找线 / 找圆参数在「精定位参数」里（一般由 BV 配置导入生成）</source>
            <translation>BV locate tool type. 101 = rough search only (main point = reference point); 102 finds 1 line (main point = midpoint of the first and last fitted points); 103 intersects 2 lines (corner); 104 finds a circle (center or diameter end points); 105 finds 4 lines (11 corner / midpoint outputs, optional check template); 302 line intersection + circle. Line / circle parameters live in "Fine-stage parameters" (usually generated by the BV import)</translation>
        </message>
        <message>
            <source>BV 的软件 Gamma（取图后、定位前对整幅图做灰度查表）：out = 255·(in/255)^γ，γ&lt;1 提亮、γ&gt;1 压暗；1 与 ≤0 不变换。BV 的公式闭源，这是近似（只对 8 位图）。对位引擎按（位置, 候补）开了 Gamma 时每拍临时下发</source>
            <translation>BV software gamma (a gray-level lookup over the whole image after grabbing, before locating): out = 255·(in/255)^γ; γ&lt;1 brightens, γ&gt;1 darkens; 1 and ≤0 leave the image unchanged. BV's formula is closed source, so this is an approximation (8-bit images only). The alignment engine sends it per shot when gamma is enabled for the (position, candidate)</translation>
        </message>
        <message>
            <source>BV 粗定位</source>
            <translation>BV Rough Locate</translation>
        </message>
        <message>
            <source>BV 速度档：1 = 原图 … 6 = 1/32。映射为 HALCON NCC 的金字塔层数（模板太小时 HALCON 自动减层）</source>
            <translation>BV speed level: 1 = full resolution … 6 = 1/32. Mapped to the HALCON NCC pyramid levels (HALCON reduces levels automatically for small templates)</translation>
        </message>
        <message>
            <source>Bayer 排列</source>
            <translation>Bayer pattern</translation>
        </message>
        <message>
            <source>Canny 低阈</source>
            <translation>Canny low threshold</translation>
        </message>
        <message>
            <source>Canny 平滑度</source>
            <translation>Canny smoothing</translation>
        </message>
        <message>
            <source>Canny 的高斯 sigma：比这个尺度细的东西会被当噪声抹掉。缺省 4 对齐华睿 VisionPLUS 的同名参数——实测把 20 MP 点阵图的模型点数从 322626 压到 11062。件表面有纹理/点阵就往大调，要保细小轮廓才往小调</source>
            <translation>Gaussian sigma of Canny: anything finer than this scale is smoothed away as noise. The default 4 matches the same-named parameter in Huaray VisionPLUS — measured to cut the model points of a 20 MP dot-matrix image from 322626 to 11062. Increase it when the part surface has texture or a dot pattern; decrease it only when fine contours must be kept</translation>
        </message>
        <message>
            <source>Canny 高阈</source>
            <translation>Canny high threshold</translation>
        </message>
        <message>
            <source>Canny（细化边缘，准）</source>
            <translation>Canny (thin edges, accurate)</translation>
        </message>
        <message>
            <source>Code 32（意大利药品）</source>
            <translation>Code 32 (Italian pharma)</translation>
        </message>
        <message>
            <source>D 取反</source>
            <translation>Invert D</translation>
        </message>
        <message>
            <source>D 步长</source>
            <translation>D step</translation>
        </message>
        <message>
            <source>D 轴单位</source>
            <translation>D axis unit</translation>
        </message>
        <message>
            <source>EAN-13 + 附加 2 位</source>
            <translation>EAN-13 Add-On 2</translation>
        </message>
        <message>
            <source>EAN-13 + 附加 5 位</source>
            <translation>EAN-13 Add-On 5</translation>
        </message>
        <message>
            <source>EAN-8 + 附加 2 位</source>
            <translation>EAN-8 Add-On 2</translation>
        </message>
        <message>
            <source>EAN-8 + 附加 5 位</source>
            <translation>EAN-8 Add-On 5</translation>
        </message>
        <message>
            <source>EWMA 偏置</source>
            <translation>EWMA bias</translation>
        </message>
        <message>
            <source>FFT 循环（快）</source>
            <translation>FFT cyclic (fast)</translation>
        </message>
        <message>
            <source>G 绿</source>
            <translation>G (green)</translation>
        </message>
        <message>
            <source>G 通道</source>
            <translation>G channel</translation>
        </message>
        <message>
            <source>GS1 DataBar 全向</source>
            <translation>GS1 DataBar Omnidir</translation>
        </message>
        <message>
            <source>GS1 DataBar 堆叠</source>
            <translation>GS1 DataBar Stacked</translation>
        </message>
        <message>
            <source>GS1 DataBar 堆叠全向</source>
            <translation>GS1 DataBar Stacked Omnidir</translation>
        </message>
        <message>
            <source>GS1 DataBar 截短</source>
            <translation>GS1 DataBar Truncated</translation>
        </message>
        <message>
            <source>GS1 DataBar 扩展</source>
            <translation>GS1 DataBar Expanded</translation>
        </message>
        <message>
            <source>GS1 DataBar 扩展堆叠</source>
            <translation>GS1 DataBar Expanded Stacked</translation>
        </message>
        <message>
            <source>GS1 DataBar 限定</source>
            <translation>GS1 DataBar Limited</translation>
        </message>
        <message>
            <source>H 自由度</source>
            <translation>H degrees of freedom</translation>
        </message>
        <message>
            <source>H 色调</source>
            <translation>H (hue)</translation>
        </message>
        <message>
            <source>HALCON distance_threshold：RANSAC 判内点的最大距离</source>
            <translation>HALCON distance_threshold: the maximum distance at which RANSAC counts a point as an inlier</translation>
        </message>
        <message>
            <source>HALCON find_bar_code 的 element_size_max：模块最大宽度（像素），非严格上限——超出仍可能被找到，用于圈定候选搜索范围</source>
            <translation>element_size_max of HALCON find_bar_code: maximum module width (pixels). Not a hard limit — wider codes may still be found; it bounds the candidate search range</translation>
        </message>
        <message>
            <source>HALCON find_bar_code 的 meas_thresh：扫描线边缘检测阈值，相对灰度动态范围的比例值；噪声大/干扰多时适当调高</source>
            <translation>meas_thresh of HALCON find_bar_code: edge detection threshold on the scan lines, as a fraction of the gray-level dynamic range; raise it somewhat with heavy noise or interference</translation>
        </message>
        <message>
            <source>HALCON find_bar_code 的 orientation_tol：方向容差（度），有效范围 [orientation-tol, orientation+tol]；90=任意方向（不限）</source>
            <translation>orientation_tol of HALCON find_bar_code: orientation tolerance (degrees); the valid range is [orientation-tol, orientation+tol]; 90 = any orientation (no limit)</translation>
        </message>
        <message>
            <source>HALCON find_bar_code 的 orientation：条码预期方向角（度），配合 orientationTol 限定候选方向范围</source>
            <translation>orientation of HALCON find_bar_code: expected barcode orientation (degrees); together with orientationTol it limits the range of candidate orientations</translation>
        </message>
        <message>
            <source>HALCON find_bar_code 的 stop_after_result_num：成功解码 N 个即停；0=不限（不下发该参数，保持全部解码）</source>
            <translation>stop_after_result_num of HALCON find_bar_code: stop once N codes are decoded; 0 = no limit (the parameter is not sent, so all codes are decoded)</translation>
        </message>
        <message>
            <source>HALCON illuminate：把低频的照明不均压平。掩码要**比目标特征大得多**（它估的是背景），放在去噪之前——两者作用的频段不同，互不干扰</source>
            <translation>HALCON illuminate: flattens low-frequency uneven illumination. The mask must be **much larger than the target features** (it estimates the background). This step comes before denoising — the two act on different frequency bands and do not interfere with each other</translation>
        </message>
        <message>
            <source>HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到</source>
            <translation>The Sigma of the HALCON measure: must be ≤ 0.5 × search half-length, otherwise not a single edge is found</translation>
        </message>
        <message>
            <source>HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到。噪声大就往上提（A2 实测能改善重复性），代价是分辨不开靠得很近的两条边</source>
            <translation>Sigma of HALCON measure: must be ≤ 0.5 × the search half-length, or no edge is measured at all. Raise it when noise is high (A2 tests show better repeatability); the cost is that two edges very close together can no longer be told apart</translation>
        </message>
        <message>
            <source>HALCON measure 的 Sigma：须 ≤ 0.5×量测半长（len1），否则量不到边</source>
            <translation>Sigma of HALCON measure: must be ≤ 0.5 × the measure half-length (len1), or no edge is found</translation>
        </message>
        <message>
            <source>HALCON measure_interpolation：量测扇区的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性</source>
            <translation>HALCON measure_interpolation: almost all sample points of the measure regions fall between pixels, and nearest neighbor wipes out subpixel information; the default is bilinear</translation>
        </message>
        <message>
            <source>HALCON measure_sigma：须 ≤ 0.5×**ROI 短轴**（垂直搜索半长），否则一条边都量不到</source>
            <translation>HALCON measure_sigma: must be ≤ 0.5 × the **ROI short axis** (the perpendicular search half-length), or no edge is measured at all</translation>
        </message>
        <message>
            <source>HALCON measure_sigma：须 ≤ 0.5×量测半长，否则一条边都量不到</source>
            <translation>HALCON measure_sigma: must be ≤ 0.5 × the measure half-length, or no edge is measured at all</translation>
        </message>
        <message>
            <source>HALCON measure_sigma：高斯平滑 σ，须 ≤ 0.5×量测半长（lineRoi.len2，垂直搜索半宽），否则量不到边</source>
            <translation>HALCON measure_sigma: Gaussian smoothing σ; must be ≤ 0.5 × the measure half-length (lineRoi.len2, the perpendicular search half-width), or no edge is found</translation>
        </message>
        <message>
            <source>HALCON measure_sigma：高斯平滑 σ，须 ≤ 0.5×量测半长（measureLength1），否则量不到边</source>
            <translation>HALCON measure_sigma: Gaussian smoothing σ; must be ≤ 0.5 × the measure half-length (measureLength1), or no edge is found</translation>
        </message>
        <message>
            <source>HALCON rand_seed：RANSAC 随机种子，固定后同参数复算结果逐位一致；填 0 表示用当前时间做种，结果不可复现</source>
            <translation>HALCON rand_seed: RANSAC random seed. With a fixed seed, recomputing with the same parameters gives bit-identical results; 0 seeds from the current time, so results are not reproducible</translation>
        </message>
        <message>
            <source>HALCON 区域 (*.hobj);;所有文件 (*)</source>
            <translation>HALCON region (*.hobj);;All files (*)</translation>
        </message>
        <message>
            <source>Harris 二项式</source>
            <translation>Harris binomial</translation>
        </message>
        <message>
            <source>ISO 15415 分级</source>
            <translation>ISO 15415 grading</translation>
        </message>
        <message>
            <source>ISO 15415 总评的下限（0–4）。多个码时取**最差**的那个。分级没打开时这一条不出现</source>
            <translation>Lower limit of the overall ISO 15415 grade (0–4). With several codes, the **worst** one counts. This item does not appear when grading is off</translation>
        </message>
        <message>
            <source>ISO 15416 分级</source>
            <translation>ISO 15416 grading</translation>
        </message>
        <message>
            <source>ISO 15416 总评的下限（0–4）。多个码时取**最差**的那个来判——「这个件上每一个码都得能读」才是现场要的保证。分级没打开时这一条不出现</source>
            <translation>Lower limit of the overall ISO 15416 grade (0–4). With several codes, the **worst** one is judged — "every code on this part must be readable" is the guarantee the line actually needs. This item does not appear when grading is off</translation>
        </message>
        <message>
            <source>JSON 对象：找线 lines[]（起止点、卡尺数、搜索 / 投影长、搜索方向、对比度、半宽、局外点、极性、按分数排序、双边缘、拟合点序号、逐卡尺掩模）、找圆 circle、各工具的输出与检测参数（102 lineAngleType；103 corner / gray / filter；104 circleResult / centerOffset / radiusInspect；105 cornerResult / check）。坐标是训练图坐标，随粗定位结果刚体搬到当前图；空 = BV 新建缺省。一般由 BV 配置导入生成，不用手填</source>
            <translation>JSON object: line tools lines[] (start / end, caliper count, search / projection length, search direction, contrast, half width, outliers, polarity, sort by score, dual edge, fit point index, per-caliper mask), circle tool circle, and per-tool output / inspection parameters (102 lineAngleType; 103 corner / gray / filter; 104 circleResult / centerOffset / radiusInspect; 105 cornerResult / check). Coordinates are in the training image and follow the rough search result rigidly; empty = BV defaults. Usually generated by the BV import, not typed by hand</translation>
        </message>
        <message>
            <source>JSON 对象：键 = 品种下标（0 起），值 = 该品种的模板 0（键与模板参数相同，缺的取缺省）+ candidates（候补 1–4 的数组，同「候补 1–4」）。由 BV 配置导入生成；某个品种第一次被用到时才训练它的模板，之后留在缓存里</source>
            <translation>JSON object: key = product index (from 0), value = that product's template 0 (same keys as the template parameters, missing keys take defaults) + candidates (array of candidates 1–4, same as "Candidates 1–4"). Generated by the BV config import; a product's templates are trained the first time that product is used and then kept in the cache</translation>
        </message>
        <message>
            <source>JSON 数组，每条一个规则：{"name": "间距", "expr": "abs({卡尺1.x} - {卡尺2.x})", "min": 9.9, "max": 10.1}。expr 里引用上游写成 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总；结果是数就按 min / max 判（缺省不限），是真假就真 = 合格；"level": "Warn" 的规则越限只提示、不判 NG</source>
            <translation>JSON array, one rule per entry: {"name": "Spacing", "expr": "abs({Caliper1.x} - {Caliper2.x})", "min": 9.9, "max": 10.1}. In expr, reference upstream results as {node.field}; for multi-value fields use [k] to take the k-th value, or min / max / sum / avg / count to aggregate. A numeric result is judged against min / max (unlimited by default); a true/false result is OK when true. Rules with "level": "Warn" only warn when out of limits and never judge NG</translation>
        </message>
        <message>
            <source>JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv], n}（YUV 的 U / V 统计）；一般由「取样」写，删一类就删掉那一项</source>
            <translation>JSON array, each item {name, mu:[u, v], cov:[uu, uv, vv], n} (U / V statistics in YUV); usually written by Sample — delete an item to drop that class</translation>
        </message>
        <message>
            <source>JSON 数组，第 k 项是候补 k+1：一个对象（键与上面的模板参数相同，缺的取缺省）或 null（没配置）。一般由 BV 配置导入生成，不用手填</source>
            <translation>JSON array; item k is candidate k+1: an object (same keys as the template parameters above, missing keys take defaults) or null (not configured). Usually generated by the BV config import; no need to edit by hand</translation>
        </message>
        <message>
            <source>Laws 位移</source>
            <translation>Laws shift</translation>
        </message>
        <message>
            <source>Laws 核尺寸</source>
            <translation>Laws kernel size</translation>
        </message>
        <message>
            <source>Laws 滤波器</source>
            <translation>Laws filter</translation>
        </message>
        <message>
            <source>Laws 纹理滤波</source>
            <translation>Laws texture filter</translation>
        </message>
        <message>
            <source>Mark 个数</source>
            <translation>Mark count</translation>
        </message>
        <message>
            <source>Mark 坐标系</source>
            <translation>Mark coordinates</translation>
        </message>
        <message>
            <source>Mark 间距</source>
            <translation>Mark spacing</translation>
        </message>
        <message>
            <source>Mark：绕产品中心转、沿产品角平移；平台：绕旋转中心转、直接平移；混合：转同 Mark、平移同平台；对角只收 2 个点</source>
            <translation>Mark: rotates about the product center and translates along the product angle; Platform: rotates about the rotation center and translates directly; Mixed: rotates as Mark, translates as Platform; Diagonal accepts only 2 points</translation>
        </message>
        <message>
            <source>N 个卡尺沿这条路径均匀排开，每个的量测方向**垂直于路径**——圆弧上就是径向。焊缝/划片道用直线，O 形圈/轴承/瓶口用圆弧</source>
            <translation>N calipers are spaced evenly along this path, each measuring **perpendicular to the path** — radially on an arc. Use a line for weld seams / dicing streets, an arc for O-rings / bearings / bottle mouths</translation>
        </message>
        <message>
            <source>NCC 不抗大旋转（书表 11.1）：角度范围给得越窄越快也越准。件几乎不转就给 ±5°</source>
            <translation>NCC does not handle large rotations (book Table 11.1): the narrower the angle range, the faster and more accurate. If parts barely rotate, use ±5°</translation>
        </message>
        <message>
            <source>PLC写</source>
            <translation>PLC Write</translation>
        </message>
        <message>
            <source>PLC读</source>
            <translation>PLC Read</translation>
        </message>
        <message>
            <source>PharmaCode（医药）</source>
            <translation>PharmaCode (pharma)</translation>
        </message>
        <message>
            <source>R 红</source>
            <translation>R (red)</translation>
        </message>
        <message>
            <source>R 通道</source>
            <translation>R channel</translation>
        </message>
        <message>
            <source>RANSAC 距离阈值</source>
            <translation>RANSAC tolerance</translation>
        </message>
        <message>
            <source>RFT 循环（更快）</source>
            <translation>RFT cyclic (faster)</translation>
        </message>
        <message>
            <source>S 饱和度</source>
            <translation>S (saturation)</translation>
        </message>
        <message>
            <source>SEMI（半导体字体）</source>
            <translation>SEMI (semiconductor font)</translation>
        </message>
        <message>
            <source>Sobel 合成方式</source>
            <translation>Sobel combination</translation>
        </message>
        <message>
            <source>Sobel 窗口</source>
            <translation>Sobel window</translation>
        </message>
        <message>
            <source>Sobel（幅值图，快）</source>
            <translation>Sobel (amplitude image, fast)</translation>
        </message>
        <message>
            <source>Sobel：一次卷积就出幅值图，边越陡越亮，光照稳定时首选；Canny：平滑 + 非极大值抑制 + 滞后阈值，边被压成一像素宽的干净线，慢几倍但接斑点/划痕时省掉一堆后处理</source>
            <translation>Sobel: one convolution gives the amplitude image, the steeper the edge the brighter — first choice under stable lighting. Canny: smoothing + non-maximum suppression + hysteresis threshold; edges are thinned to clean one-pixel-wide lines. Several times slower, but saves a lot of post-processing when feeding Blob / Scratch</translation>
        </message>
        <message>
            <source>S（饱和度）最常用：彩色件与灰白底在这一档上反差最大，二值化一刀就切开。H（色调）用来分辨「是哪个颜色」，但它是**环形量**（0 和 255 都是红），件的颜色跨过红色时要改用颜色距离</source>
            <translation>S (saturation) is the most common: colored parts and a gray/white background differ most in this channel, so a single binarization cut separates them. H (hue) tells "which color" it is, but it is a **circular quantity** (0 and 255 are both red); when the part color straddles red, use color distance instead</translation>
        </message>
        <message>
            <source>UPC-A + 附加 2 位</source>
            <translation>UPC-A Add-On 2</translation>
        </message>
        <message>
            <source>UPC-A + 附加 5 位</source>
            <translation>UPC-A Add-On 5</translation>
        </message>
        <message>
            <source>UPC-E + 附加 2 位</source>
            <translation>UPC-E Add-On 2</translation>
        </message>
        <message>
            <source>UPC-E + 附加 5 位</source>
            <translation>UPC-E Add-On 5</translation>
        </message>
        <message>
            <source>V 明度</source>
            <translation>V (value)</translation>
        </message>
        <message>
            <source>X 取反</source>
            <translation>Invert X</translation>
        </message>
        <message>
            <source>X 方向</source>
            <translation>X direction</translation>
        </message>
        <message>
            <source>X 步长</source>
            <translation>X step</translation>
        </message>
        <message>
            <source>X 边距</source>
            <translation>X margin</translation>
        </message>
        <message>
            <source>XY 对调</source>
            <translation>Swap XY</translation>
        </message>
        <message>
            <source>X（列）</source>
            <translation>X (column)</translation>
        </message>
        <message>
            <source>Y 取反</source>
            <translation>Invert Y</translation>
        </message>
        <message>
            <source>Y 方向</source>
            <translation>Y direction</translation>
        </message>
        <message>
            <source>Y 步长</source>
            <translation>Y step</translation>
        </message>
        <message>
            <source>Y 边距</source>
            <translation>Y margin</translation>
        </message>
        <message>
            <source>Y（行）</source>
            <translation>Y (row)</translation>
        </message>
        <message>
            <source>canny 的滞后阈值，须**高于**低阈值：高阈值决定哪些点算起点，低阈值决定沿着边跟多远</source>
            <translation>Hysteresis threshold of canny; must be **higher** than the low threshold: the high threshold decides which points can start an edge, the low threshold decides how far an edge is followed</translation>
        </message>
        <message>
            <source>closing_circle 半径，0=关：先膨胀后腐蚀，填掉窄缝与小孔、把被断开的斑接回一块（在连通域标记之前做）</source>
            <translation>closing_circle radius, 0 = off: dilation then erosion; fills narrow gaps and small holes and rejoins broken blobs into one piece (done before connected-component labeling)</translation>
        </message>
        <message>
            <source>dyn_threshold 的 Offset：高出（亮斑）/低于（暗斑）当地均值多少灰度才算斑，常用 5–40，越小越灵敏也越容易吃噪声；HALCON 文档：取 −1～1 会生成满屏噪声区域、吃掉大量内存，所以下限是 2</source>
            <translation>The Offset of dyn_threshold: how many gray levels above (bright blobs) / below (dark blobs) the local mean count as a blob, typically 5–40; smaller is more sensitive but picks up more noise. HALCON documentation: −1 to 1 produces full-screen noise regions and eats a lot of memory, hence the lower limit of 2</translation>
        </message>
        <message>
            <source>edges_sub_pix 的 Alpha：越大越平滑、越抗噪，但小缺陷会被抹掉</source>
            <translation>Alpha of edges_sub_pix: larger is smoother and more robust to noise, but small defects get smoothed away</translation>
        </message>
        <message>
            <source>emphasize 的 Factor：越大越锐，也越放大噪声——先把 ③ 去噪调好再加这个</source>
            <translation>Factor of emphasize: larger is sharper but also amplifies noise — tune ③ Denoise first, then add this</translation>
        </message>
        <message>
            <source>find_data_code_2d 的 stop_after_result_num：成功解码 N 个即停；0=不限（内部按 1000 下发）</source>
            <translation>stop_after_result_num of find_data_code_2d: stop once N codes are decoded; 0 = no limit (sent internally as 1000)</translation>
        </message>
        <message>
            <source>fixed=threshold 固定灰度区间；auto=binary_threshold(max_separability) 大津法自适应；dyn=mean_image+dyn_threshold 与当地均值比；var=var_threshold 与当地均值+标准差比；block=把 ROI 切成格子、每格与邻域格子的中位数比。照明不均时用后三档，尺度一档比一档粗：dyn 看像素与邻域、var 看像素与邻域的噪声水平、block 看整块与邻块；regionGrow=regiongrowing 把灰度相近的邻居长成一片（目标内部有渐变时用）；watershed=watersheds_threshold 从颈部切开粘连的斑（先按极性自动阈值取前景，再用分水岭线切）</source>
            <translation>fixed = threshold, a fixed gray range; auto = binary_threshold(max_separability), adaptive (Otsu); dyn = mean_image + dyn_threshold, compared with the local mean; var = var_threshold, compared with the local mean + standard deviation; block = the ROI is cut into cells and each cell is compared with the median of its neighboring cells. Under uneven lighting use the last three, each coarser in scale than the one before: dyn compares a pixel with its neighborhood, var compares a pixel against the noise level of its neighborhood, block compares a whole cell with neighboring cells; regionGrow = regiongrowing, grows neighbors of similar gray level into one region (use it when the target has an internal gradient); watershed = watersheds_threshold, splits touching blobs at the neck (the foreground is first taken with an automatic threshold by polarity, then cut along watershed lines)</translation>
        </message>
        <message>
            <source>gen_measure_rectangle2 的 Interpolation：框带角度时最近邻会把亚像素信息抹平（实测偏差约为双线性的 23 倍），缺省双线性；最近邻只在明确不需要亚像素精度且要极致节拍时选</source>
            <translation>Interpolation of gen_measure_rectangle2: with a rotated box, nearest neighbor wipes out subpixel information (measured error about 23 times that of bilinear); the default is bilinear. Choose nearest neighbor only when subpixel accuracy is clearly not needed and the tightest cycle time is required</translation>
        </message>
        <message>
            <source>harris_binomial 最稳，lepetit 最快但角点质量差些</source>
            <translation>harris_binomial is the most stable; lepetit is the fastest but its corners are somewhat poorer</translation>
        </message>
        <message>
            <source>illuminate 的 Factor：1.0 = 完全压平，小于 1 保留一部分原有明暗</source>
            <translation>Factor of illuminate: 1.0 = fully flattened; below 1 keeps part of the original shading</translation>
        </message>
        <message>
            <source>mean_image / var_threshold 的掩码边长（须为奇数）：**它决定多大的东西才算缺陷**。参考图是被检图自身的模糊版，掩码比斑小的话，斑的中心会被自己抬高的均值盖住——检出来的只剩沿边一圈（宽约 掩码/4）、中间是空的，斑再大或对比度再低就整个消失。现场表现是「大的反而检不出」，与直觉相反。取目标斑尺寸的约 2 倍</source>
            <translation>Mask side length of mean_image / var_threshold (must be odd): **it decides how large something must be to count as a defect**. The reference is a blurred version of the inspected image itself; if the mask is smaller than a blob, the blob center is hidden by the mean it raises itself — only a ring along the edge (about mask/4 wide) is detected with an empty middle, and a larger or lower-contrast blob disappears entirely. On the line this shows up as "the big ones are missed", contrary to intuition. Use about 2 times the target blob size</translation>
        </message>
        <message>
            <source>measure_pairs 的 Transition；*_strongest：连续同极性的边只取幅值最强的一条参与配对（不是只出一对），仅边对模式可用</source>
            <translation>Transition of measure_pairs; *_strongest: among consecutive edges of the same polarity, only the strongest one takes part in pairing (it does not mean only one pair is returned); edge-pair mode only</translation>
        </message>
        <message>
            <source>measure_pos 的 Select；最强=幅值绝对值最大的那条边（并列取先出现的）</source>
            <translation>Select of measure_pos; Strongest = the edge with the largest absolute amplitude (on a tie, the first one)</translation>
        </message>
        <message>
            <source>n 重旋转对称件填 n：结果角折叠到训练角中点 ±180/n 内（HALCON 无对应项，近似）</source>
            <translation>For an n-fold rotationally symmetric part enter n: the result angle is folded to within ±180/n of the training-angle midpoint (no HALCON counterpart; approximation)</translation>
        </message>
        <message>
            <source>opening_circle 半径，0=关：先腐蚀后膨胀，去掉比它小的孤立噪点与毛刺（在连通域标记之前做）</source>
            <translation>opening_circle radius, 0 = off: erosion then dilation; removes isolated noise points and burrs smaller than it (done before connected-component labeling)</translation>
        </message>
        <message>
            <source>printf 风格。字符串类字段（读码、OCR）不受它影响</source>
            <translation>printf-style format. String fields (code reading, OCR) are not affected by it</translation>
        </message>
        <message>
            <source>regiongrowing 的比较窗口边长（奇数）。1 = 逐像素比；噪声大时取 3 或 5，书 6.2.1 提醒：大于 1 要先对图平滑，平滑核至少这么大</source>
            <translation>Side length of the regiongrowing comparison window (odd). 1 = pixel by pixel; use 3 or 5 when noise is high. Book §6.2.1 notes: above 1, smooth the image first with a kernel at least this large</translation>
        </message>
        <message>
            <source>select_shape 的 anisometry 上限，0=关：等效椭圆长轴/短轴，圆与正方形为 1、越细长越大；开启时须填 ≥1（填 0~1 会被拒绝）</source>
            <translation>Upper limit of anisometry for select_shape, 0 = off: major axis / minor axis of the equivalent ellipse, 1 for circles and squares, larger for more elongated shapes. When enabled it must be ≥ 1 (values between 0 and 1 are rejected)</translation>
        </message>
        <message>
            <source>select_shape 的 circularity 下限，0=关：面积与外接圆面积之比——圆为 1、正方形≈0.64、2:1 椭圆≈0.50、1:4 长条≈0.30、1:10 长条≈0.13，越接近 1 越圆</source>
            <translation>Minimum circularity for select_shape, 0 = off: area divided by the area of the circumscribed circle — circle 1, square ≈ 0.64, 2:1 ellipse ≈ 0.50, 1:4 strip ≈ 0.30, 1:10 strip ≈ 0.13; closer to 1 is rounder</translation>
        </message>
        <message>
            <source>select_shape 的 rectangularity 下限，0=关：与「一阶二阶矩相同的矩形」比差异面积（不是与最小外接矩形的面积比）——任意长宽比的矩形为 1、圆与椭圆≈0.81、三角形≈0.60</source>
            <translation>Minimum rectangularity for select_shape, 0 = off: compares the area difference with the rectangle having the same first and second moments (not the area ratio to the smallest enclosing rectangle) — rectangles of any aspect ratio 1, circles and ellipses ≈ 0.81, triangles ≈ 0.60</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 contrast_min（前景/背景最小灰度差，文档取值 1..255）：0=按预设不下发；仅 PDF417/Aztec Code 支持，DM/QR/Micro QR 下发会被拒</source>
            <translation>contrast_min of set_data_code_2d_param (minimum gray difference between foreground and background; documented range 1..255): 0 = not sent (preset applies); supported only by PDF417/Aztec Code — DM/QR/Micro QR reject it</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 contrast_tolerance：局部对比度变化（反光/眩光）容差；preset=不下发；仅 Data Matrix ECC 200 / QR Code / Micro QR Code 支持</source>
            <translation>contrast_tolerance of set_data_code_2d_param: tolerance to local contrast variation (reflections / glare); preset = not sent; supported only by Data Matrix ECC 200 / QR Code / Micro QR Code</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 deformation_tolerance：curved 启用曲面弯曲补偿（贴在圆柱/曲面上的码）；preset=不下发；仅 Data Matrix ECC 200 与 QR Code 支持</source>
            <translation>deformation_tolerance of set_data_code_2d_param: curved enables compensation for surface curvature (codes on cylinders / curved surfaces); preset = not sent; supported only by Data Matrix ECC 200 and QR Code</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 module_size_max（文档取值 2..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数</source>
            <translation>module_size_max of set_data_code_2d_param (documented range 2..100 px): 0 = not sent (the recognition-level preset applies); PDF417 does not support this parameter</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 module_size_min（文档取值 1..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数</source>
            <translation>module_size_min of set_data_code_2d_param (documented range 1..100 px): 0 = not sent (the recognition-level preset applies); PDF417 does not support this parameter</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 symbol_size_max（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持</source>
            <translation>symbol_size_max of set_data_code_2d_param (in modules; the meaning depends on the code type: DM = rows/columns of a square symbol, 10..144, even; QR = 21..177; Micro QR = 11..17; Aztec = 11..151): 0 = not sent (preset applies); not supported by PDF417</translation>
        </message>
        <message>
            <source>set_data_code_2d_param 的 symbol_size_min（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持</source>
            <translation>symbol_size_min of set_data_code_2d_param (in modules; the meaning depends on the code type: DM = rows/columns of a square symbol, 10..144, even; QR = 21..177; Micro QR = 11..17; Aztec = 11..151): 0 = not sent (preset applies); not supported by PDF417</translation>
        </message>
        <message>
            <source>var_threshold 的 AbsThreshold：与当地均值的最小灰度差，平坦区域靠它挡住噪声被当成斑</source>
            <translation>AbsThreshold of var_threshold: minimum gray difference from the local mean; in flat areas it keeps noise from being taken as blobs</translation>
        </message>
        <message>
            <source>var_threshold 的 StdDevScale：阈值 = 当地均值 + 本系数×当地标准差，纹理越强要给得越大</source>
            <translation>StdDevScale of var_threshold: threshold = local mean + this factor × local standard deviation; the stronger the texture, the larger it must be</translation>
        </message>
        <message>
            <source>|B| 的 X / Y 最多多少</source>
            <translation>Maximum |B| in X / Y</translation>
        </message>
        <message>
            <source>|B| 的角度最多多少</source>
            <translation>Maximum |B| angle</translation>
        </message>
        <message>
            <source>① 左上 列</source>
            <translation>① Top-left column</translation>
        </message>
        <message>
            <source>① 左上 行</source>
            <translation>① Top-left row</translation>
        </message>
        <message>
            <source>① 帧平均</source>
            <translation>① Frame Averaging</translation>
        </message>
        <message>
            <source>② 右上 列</source>
            <translation>② Top-right column</translation>
        </message>
        <message>
            <source>② 右上 行</source>
            <translation>② Top-right row</translation>
        </message>
        <message>
            <source>② 阴影校正</source>
            <translation>② Shading Correction</translation>
        </message>
        <message>
            <source>③ 去噪</source>
            <translation>③ Denoise</translation>
        </message>
        <message>
            <source>③ 右下 列</source>
            <translation>③ Bottom-right column</translation>
        </message>
        <message>
            <source>③ 右下 行</source>
            <translation>③ Bottom-right row</translation>
        </message>
        <message>
            <source>④ 增强</source>
            <translation>④ Enhance</translation>
        </message>
        <message>
            <source>④ 左下 列</source>
            <translation>④ Bottom-left column</translation>
        </message>
        <message>
            <source>④ 左下 行</source>
            <translation>④ Bottom-left row</translation>
        </message>
        <message>
            <source>⑤ 形态学</source>
            <translation>⑤ Morphology</translation>
        </message>
        <message>
            <source>⑥ 灰度映射</source>
            <translation>⑥ Gray mapping</translation>
        </message>
        <message>
            <source>「局部最清晰」是常规做法。「下一个极大值」用于透明件/反光件——最清晰的那一层可能是玻璃表面的反光，真正要看的结构在下一个峰上</source>
            <translation>"Locally sharpest" is the usual choice. "Next maximum" is for transparent / reflective parts — the sharpest layer may be the reflection off the glass surface, while the structure you actually want is on the next peak</translation>
        </message>
        <message>
            <source>「有没有哪一处特别大」。与总面积是两回事——一百个小点和一个大坑的总面积可以相同</source>
            <translation>"Is any single spot especially large". Not the same as the total area — a hundred small dots and one big pit can have the same total area</translation>
        </message>
        <message>
            <source>「有没有哪一条特别长」。一百条短划痕与一条长划痕严重程度不同</source>
            <translation>"Is any single scratch especially long". A hundred short scratches and one long scratch differ in severity</translation>
        </message>
        <message>
            <source>「边长1」是**沿 ROI 角度方向**的那条边（= 2×len1），不是「较长的那条」——谁长谁短由零件决定，绑在方向上才能在零件转过来时仍然对应同一条边</source>
            <translation>"Side 1" is the side **along the ROI angle** (= 2×len1), not "the longer one" — which side is longer depends on the part; tying it to the direction keeps it on the same side when the part rotates</translation>
        </message>
        <message>
            <source>一个点扫到几条边时取哪一条：首边 = 沿量测方向第一条（量测方向从路径一侧指向另一侧）</source>
            <translation>Which edge to take when a point finds several: first = the first one along the measuring direction (which points from one side of the path to the other)</translation>
        </message>
        <message>
            <source>一个点的边位置偏离基准超过它才算「偏了」；连续偏了够「缺陷最短点数」个点才算一段缺陷</source>
            <translation>A point counts as deviating only when its edge position is off the reference by more than this; enough consecutive deviating points ("Min defect points") make a defect</translation>
        </message>
        <message>
            <source>一格里归到最多的那一类的像素占比不到它，这一格记 unknown（同 MERLIC Minimum Ratio of Classified Pixels）</source>
            <translation>If the share of pixels assigned to the winning class in a cell is below this, the cell is unknown (as MERLIC Minimum Ratio of Classified Pixels)</translation>
        </message>
        <message>
            <source>一维码</source>
            <translation>Barcode</translation>
        </message>
        <message>
            <source>三种自适应阈值共用的 HALCON LightDark：light 取比阈值亮的、dark 取比阈值暗的（固定阈值模式由灰度区间表达，不用它）</source>
            <translation>HALCON LightDark shared by the three adaptive thresholds: light takes what is brighter than the threshold, dark takes what is darker (fixed threshold mode is expressed by the gray range and does not use it)</translation>
        </message>
        <message>
            <source>上一版模型</source>
            <translation>Previous model</translation>
        </message>
        <message>
            <source>上下翻转</source>
            <translation>Flip vertical</translation>
        </message>
        <message>
            <source>上下（第二张在下）</source>
            <translation>Vertical (second image below)</translation>
        </message>
        <message>
            <source>上游一个单值字段「节点.字段」，例如 卡尺.value；读不到（上游跳过 / 出错 / NaN）不算一个样本</source>
            <translation>One single-value upstream field "node.field", e.g. Caliper.value; when it cannot be read (upstream skipped / failed / NaN) it is not a sample</translation>
        </message>
        <message>
            <source>上游某个节点的输出，写成「节点.字段」，例如「形状匹配.templateName」「PLC读.values」「形状匹配.found」。条件源节点这一件没跑成或被跳过时不判断、这一支不跑</source>
            <translation>An output of an upstream node, written as "node.field", e.g. "Shape Match.templateName", "PLC Read.values", "Shape Match.found". If the condition source node did not run successfully for this part or was skipped, nothing is evaluated and this branch does not run</translation>
        </message>
        <message>
            <source>上游节点</source>
            <translation>Upstream node</translation>
        </message>
        <message>
            <source>上游节点名：读它的 rows / cols 两个列表（斑点的各斑行列、形状 / 灰度 / 形变匹配的各实例行列、卡尺阵列 / 趋势边缘的各点边位置、颜色识别的格中心）</source>
            <translation>Upstream node name: reads its two lists rows / cols (per-blob rows and columns of Blob, per-instance rows and columns of Shape / NCC / Deformable Match, per-point edge positions of Caliper Array / Trend Edge, cell centers of Color Recognition)</translation>
        </message>
        <message>
            <source>上游节点失败时结果表里没有该字段。缺省整条失败——补零会让 PLC 收到一个看着正常的 0</source>
            <translation>When an upstream node fails, the result table has no such field. By default the whole write fails — filling in zero would send the PLC a normal-looking 0</translation>
        </message>
        <message>
            <source>上限</source>
            <translation>Upper limit</translation>
        </message>
        <message>
            <source>下一个极大值</source>
            <translation>Next maximum</translation>
        </message>
        <message>
            <source>下发次数</source>
            <translation>Move count</translation>
        </message>
        <message>
            <source>下限</source>
            <translation>Lower limit</translation>
        </message>
        <message>
            <source>不排（原序）</source>
            <translation>None (original order)</translation>
        </message>
        <message>
            <source>不用光向（免标定）</source>
            <translation>Ignore light directions (uncalibrated)</translation>
        </message>
        <message>
            <source>不缩放</source>
            <translation>No scaling</translation>
        </message>
        <message>
            <source>不良率</source>
            <translation>Bad ratio</translation>
        </message>
        <message>
            <source>不解</source>
            <translation>Do not demosaic</translation>
        </message>
        <message>
            <source>不转</source>
            <translation>No rotation</translation>
        </message>
        <message>
            <source>不镜像</source>
            <translation>Not mirrored</translation>
        </message>
        <message>
            <source>不限</source>
            <translation>Any</translation>
        </message>
        <message>
            <source>与「筛选」组的面积上限不同：那个筛掉不要的斑，这个判「有没有哪一个特别大」。一百个小点和一个大坑的总面积可以相同，严重程度却天差地别</source>
            <translation>Not the same as the area max in the "Filter" group: that one filters out unwanted blobs, this one judges "is any single blob especially large". A hundred small dots and one big pit can have the same total area, yet differ enormously in severity</translation>
        </message>
        <message>
            <source>与全区均值最小差</source>
            <translation>Min diff from ROI mean</translation>
        </message>
        <message>
            <source>与剔除拒识段后的识别文本全等比对；关闭『忽略拒识段』后比对原始文本（含占位符）</source>
            <translation>Compared for exact equality with the recognized text after rejected segments are removed; with "Ignore rejected segments" off, the raw text (including placeholders) is compared</translation>
        </message>
        <message>
            <source>与邻域最小差</source>
            <translation>Min diff from neighborhood</translation>
        </message>
        <message>
            <source>专家</source>
            <translation>Expert</translation>
        </message>
        <message>
            <source>世界 X</source>
            <translation>World X</translation>
        </message>
        <message>
            <source>世界 Y</source>
            <translation>World Y</translation>
        </message>
        <message>
            <source>世界原点列</source>
            <translation>World origin column</translation>
        </message>
        <message>
            <source>世界原点行</source>
            <translation>World origin row</translation>
        </message>
        <message>
            <source>世界坐标</source>
            <translation>World coordinates</translation>
        </message>
        <message>
            <source>丢掉碰到 ROI 边界的区域。ROI 切在字上时它会把**半个真字符**一起丢掉，所以缺省关——要开就先把 ROI 放宽一点</source>
            <translation>Discards regions touching the ROI border. If the ROI cuts through characters, it also discards **half of a real character**, so it is off by default — widen the ROI a little before turning it on</translation>
        </message>
        <message>
            <source>两个字母 = 行方向 × 列方向的核：l 平滑(level)、e 边缘(edge)、s 斑点(spot)、r 波纹(ripple)。书 7.4.2 用 **ls**（行平滑、列找斑）抓竖直方向的折痕，16.4 用 **el**。找横向缺陷就把两个字母换过来</source>
            <translation>Two letters = row-direction × column-direction kernel: l = level (smoothing), e = edge, s = spot, r = ripple. Book §7.4.2 uses **ls** (smoothing along rows, spot detection along columns) to catch vertical creases; §16.4 uses **el**. For horizontal defects, swap the two letters</translation>
        </message>
        <message>
            <source>两个料 Mark 的间距与示教时差得超过它判 NG：认错 Mark、拍错料时间距会变（0 = 不查；一个 Mark 时不查）</source>
            <translation>NG when the spacing of the two part Marks differs from the taught spacing by more than this: the spacing changes when a wrong Mark or a wrong part is found (0 = no check; not checked with one Mark)</translation>
        </message>
        <message>
            <source>两图拼接</source>
            <translation>Tile two images</translation>
        </message>
        <message>
            <source>两截端点相距不超过它才接。共线模式下可以放大到缺口的尺寸——只接共线的，放大不会误接转角</source>
            <translation>Two pieces are joined only if their endpoints are at most this far apart. In collinear mode it can be raised to the notch size — only collinear pieces are joined, so a larger value will not join corners by mistake</translation>
        </message>
        <message>
            <source>两条边共用一个极性。一明一暗的场合（比如顶点在明暗交界处）请用两个拟合直线节点 + 几何运算求交</source>
            <translation>Both edges share one polarity. Where the two edges have opposite polarities (e.g. a corner on a light/dark boundary), use two Fit Line nodes + Geometry Calc to intersect them</translation>
        </message>
        <message>
            <source>两点</source>
            <translation>Two points</translation>
        </message>
        <message>
            <source>两点构线</source>
            <translation>Line through two points</translation>
        </message>
        <message>
            <source>两点距离</source>
            <translation>Two-point distance</translation>
        </message>
        <message>
            <source>两点距离的第二个点从这个节点的 row/col 取；留空则改从上游节点的 row2/col2 取（拟合直线、几何运算给的就是这一对）</source>
            <translation>The second point of a two-point distance is taken from the row/col of this node; if left empty, it is taken from row2/col2 of the upstream node instead (Fit Line and Geometry Calc output exactly this pair)</translation>
        </message>
        <message>
            <source>两点距离（精确）</source>
            <translation>Two-point distance (exact)</translation>
        </message>
        <message>
            <source>两种都试</source>
            <translation>Try both</translation>
        </message>
        <message>
            <source>两边都是数就按数比（1 与 1.0 相等）；否则按文字比，区分大小写——模板名要与匹配节点里的写法一字不差</source>
            <translation>If both sides are numbers they are compared numerically (1 equals 1.0); otherwise they are compared as text, case-sensitive — a template name must match its spelling in the match node exactly</translation>
        </message>
        <message>
            <source>个</source>
            <translation>pcs</translation>
        </message>
        <message>
            <source>个数</source>
            <translation>Count</translation>
        </message>
        <message>
            <source>个数上限</source>
            <translation>Max count</translation>
        </message>
        <message>
            <source>个数下限</source>
            <translation>Min count</translation>
        </message>
        <message>
            <source>中位数</source>
            <translation>Median</translation>
        </message>
        <message>
            <source>中值</source>
            <translation>Median</translation>
        </message>
        <message>
            <source>中值滤波</source>
            <translation>Median filter</translation>
        </message>
        <message>
            <source>中心列</source>
            <translation>Center column</translation>
        </message>
        <message>
            <source>中心行</source>
            <translation>Center row</translation>
        </message>
        <message>
            <source>中心距</source>
            <translation>Center distances</translation>
        </message>
        <message>
            <source>中心距里最大的那个不得高于它</source>
            <translation>The largest center distance must not exceed this</translation>
        </message>
        <message>
            <source>中点</source>
            <translation>Midpoint</translation>
        </message>
        <message>
            <source>主对角翻转</source>
            <translation>Flip along main diagonal</translation>
        </message>
        <message>
            <source>九宫格每步沿 X 走多远（太小时 H 的角度误差会经旋转中心放大）</source>
            <translation>How far each step of the 3×3 grid moves along X (if too small, the angle error of H is amplified through the rotation center)</translation>
        </message>
        <message>
            <source>九宫格每步沿 Y 走多远</source>
            <translation>How far each step of the 3×3 grid moves along Y</translation>
        </message>
        <message>
            <source>九点拟合 H 用的模型；自动 = 点数够就用射影（与 BV 同）</source>
            <translation>Model used for the nine-point fit of H; Auto = projective when there are enough points (same as BV)</translation>
        </message>
        <message>
            <source>书 10.2.3：要提的线宽 w（半径）时 σ ≥ w/√3——宽 4 px 的线 σ 至少 2.3。σ 小了粗线会被拆成两条边，σ 大了细线会糊没。线太宽时书建议先把图缩小</source>
            <translation>Book §10.2.3: for a line of width w (radius), σ ≥ w/√3 — a 4 px wide line needs σ of at least 2.3. Too small a σ splits a thick line into two edges; too large a σ blurs thin lines away. For very wide lines the book suggests downscaling the image first</translation>
        </message>
        <message>
            <source>二值化</source>
            <translation>Binarize</translation>
        </message>
        <message>
            <source>二值图</source>
            <translation>Binary image</translation>
        </message>
        <message>
            <source>二维码</source>
            <translation>2D Code</translation>
        </message>
        <message>
            <source>亚像素</source>
            <translation>Subpixel</translation>
        </message>
        <message>
            <source>交点</source>
            <translation>Intersection</translation>
        </message>
        <message>
            <source>交点个数</source>
            <translation>Intersection count</translation>
        </message>
        <message>
            <source>产出哪些结果</source>
            <translation>Results to produce</translation>
        </message>
        <message>
            <source>产品偏差 D</source>
            <translation>Product deviation D</translation>
        </message>
        <message>
            <source>产品偏差 D（原始）</source>
            <translation>Product deviation D (raw)</translation>
        </message>
        <message>
            <source>产品偏差 X</source>
            <translation>Product deviation X</translation>
        </message>
        <message>
            <source>产品偏差 X 的绝对值不超过它算到位（闭环据此收尾）；超限值在工位定义里</source>
            <translation>Counts as in position when |product deviation X| does not exceed this (the closed loop finishes on this); the travel limits are in the station definition</translation>
        </message>
        <message>
            <source>产品偏差 X（原始）</source>
            <translation>Product deviation X (raw)</translation>
        </message>
        <message>
            <source>产品偏差 Y</source>
            <translation>Product deviation Y</translation>
        </message>
        <message>
            <source>产品偏差 Y 的绝对值不超过它算到位</source>
            <translation>Counts as in position when |product deviation Y| does not exceed this</translation>
        </message>
        <message>
            <source>产品偏差 Y（原始）</source>
            <translation>Product deviation Y (raw)</translation>
        </message>
        <message>
            <source>产品偏差角的绝对值不超过它算到位</source>
            <translation>Counts as in position when |product deviation angle| does not exceed this</translation>
        </message>
        <message>
            <source>亮→暗</source>
            <translation>Light to dark</translation>
        </message>
        <message>
            <source>亮件暗底选「亮的是前景」，反之选暗。与斑点节点的同名参数一个口径</source>
            <translation>For a light part on a dark background choose "Light is foreground"; otherwise choose "Dark is foreground". Same convention as the same-named parameter of the Blob node</translation>
        </message>
        <message>
            <source>亮字</source>
            <translation>Light text</translation>
        </message>
        <message>
            <source>亮度均值</source>
            <translation>Mean brightness</translation>
        </message>
        <message>
            <source>亮斑</source>
            <translation>Light blob</translation>
        </message>
        <message>
            <source>亮暗分开</source>
            <translation>Separate light/dark</translation>
        </message>
        <message>
            <source>亮的是前景</source>
            <translation>Light is foreground</translation>
        </message>
        <message>
            <source>亮线（比周围亮）</source>
            <translation>Light line (brighter than surroundings)</translation>
        </message>
        <message>
            <source>什么时候执行</source>
            <translation>When to run</translation>
        </message>
        <message>
            <source>仅 32 位格式有意义。弄反会读出天文数字，与 PLC 侧的设定对齐</source>
            <translation>Only matters for 32-bit formats. Getting it backwards reads absurdly large numbers; match the setting on the PLC side</translation>
        </message>
        <message>
            <source>仅 X</source>
            <translation>X only</translation>
        </message>
        <message>
            <source>仅 Y</source>
            <translation>Y only</translation>
        </message>
        <message>
            <source>从哪个 PLC 读：在工具面板的下拉里选方案里的 PLC 通道，没有就选「新建 PLC 通道…」</source>
            <translation>Which PLC to read from: pick a PLC channel of the solution in the dropdown on the tool panel, or choose “New PLC channel…” if there is none</translation>
        </message>
        <message>
            <source>从哪个节点取图，形如「节点名.image」</source>
            <translation>Which node to take the image from, in the form "NodeName.image"</translation>
        </message>
        <message>
            <source>从图像</source>
            <translation>From image</translation>
        </message>
        <message>
            <source>从轮廓（先提边缘再筛）</source>
            <translation>From contours (extract edges, then filter)</translation>
        </message>
        <message>
            <source>代数</source>
            <translation>Algebraic</translation>
        </message>
        <message>
            <source>代数·Huber</source>
            <translation>Algebraic · Huber</translation>
        </message>
        <message>
            <source>代数·Tukey</source>
            <translation>Algebraic · Tukey</translation>
        </message>
        <message>
            <source>件中心离穴位多远以内算归这一穴（参考系像素）。0 = 自动：相邻穴最小间距的一半；大于半间距时按半间距算</source>
            <translation>How close a part center must be to a cavity to count as that cavity (reference-frame pixels). 0 = auto: half the minimum spacing between adjacent cavities; values above half the spacing are treated as half the spacing</translation>
        </message>
        <message>
            <source>任意点</source>
            <translation>Any point</translation>
        </message>
        <message>
            <source>仿射（6）</source>
            <translation>Affine (6)</translation>
        </message>
        <message>
            <source>传统字体</source>
            <translation>Classic fonts</translation>
        </message>
        <message>
            <source>传统字体：选字体、调分割（快，要调）。深度 OCR：HALCON 自带的找字 + 认字模型，免训练、自己找字、自己转正——多行、倾斜、背景乱时省事；CPU 上一帧几百毫秒。判定（字符数、置信度、比对文本、正则）两种共用</source>
            <translation>Classic fonts: choose a font and tune the segmentation (fast, needs tuning). Deep OCR: HALCON's built-in text detection + recognition models, no training, finds and straightens the text itself — easier with several lines, tilted text or a busy background; a few hundred milliseconds per frame on the CPU. The judgement (character count, confidence, expected text, pattern) is shared</translation>
        </message>
        <message>
            <source>位 j = 模板 j 启用（品种的候补有效位）；区间里没启用的候补跳过，模板 0 不看这一位、恒参与</source>
            <translation>Bit j = template j enabled (the product's candidate-valid flags); disabled candidates in the range are skipped; template 0 ignores this bit and always takes part</translation>
        </message>
        <message>
            <source>位姿（全部）</source>
            <translation>Poses (all)</translation>
        </message>
        <message>
            <source>位置</source>
            <translation>Position</translation>
        </message>
        <message>
            <source>位置修正</source>
            <translation>Position Correction</translation>
        </message>
        <message>
            <source>位置来源</source>
            <translation>Position source</translation>
        </message>
        <message>
            <source>位置极差</source>
            <translation>Position range</translation>
        </message>
        <message>
            <source>位置端口每次拍照都临时改它（跑完自动恢复）；单独试跑这个工位时用这里存着的值</source>
            <translation>The position port changes it temporarily for every capture (restored automatically afterwards); a standalone trial run of this station uses the value stored here</translation>
        </message>
        <message>
            <source>低于它的候选直接不报。NCC 的分数就是归一化相关系数：1 = 逐像素一样，0 = 不相关</source>
            <translation>Candidates below this are not reported. The NCC score is the normalized correlation coefficient: 1 = identical pixel for pixel, 0 = uncorrelated</translation>
        </message>
        <message>
            <source>低于它的候选直接不报。局部/透视：模型边缘被找到的比例；描述符：内点比例。都是 0..1</source>
            <translation>Candidates below this are not reported. Local / perspective: the fraction of model edges found; descriptor: the inlier ratio. Both range 0..1</translation>
        </message>
        <message>
            <source>低位字在前</source>
            <translation>Low word first</translation>
        </message>
        <message>
            <source>低通 σ</source>
            <translation>Low-pass σ</translation>
        </message>
        <message>
            <source>低阈值</source>
            <translation>Low threshold</translation>
        </message>
        <message>
            <source>低（不做补偿）</source>
            <translation>Low (no compensation)</translation>
        </message>
        <message>
            <source>低（快，常用）</source>
            <translation>Low (fast, common)</translation>
        </message>
        <message>
            <source>作废的目标 Mark</source>
            <translation>Invalidated target Marks</translation>
        </message>
        <message>
            <source>作用在**灰度**上（不是二值区域）：开运算压掉比掩码小的亮细节、闭运算填掉暗细节，常用来把纹理背景估出来再做差。放在最后，作用在已经干净的图上</source>
            <translation>Works on **gray values** (not binary regions): opening removes bright details smaller than the mask, closing fills dark details; often used to estimate a textured background and then subtract it. It comes last, acting on the already cleaned image</translation>
        </message>
        <message>
            <source>使用极性</source>
            <translation>Use polarity</translation>
        </message>
        <message>
            <source>候补</source>
            <translation>Candidates</translation>
        </message>
        <message>
            <source>候补 1–4</source>
            <translation>Candidates 1-4</translation>
        </message>
        <message>
            <source>候补区间终点</source>
            <translation>Candidate range end</translation>
        </message>
        <message>
            <source>候补区间起点</source>
            <translation>Candidate range start</translation>
        </message>
        <message>
            <source>候补号</source>
            <translation>Candidate no.</translation>
        </message>
        <message>
            <source>候补启用表</source>
            <translation>Candidate enable mask</translation>
        </message>
        <message>
            <source>候补模板</source>
            <translation>Candidate template</translation>
        </message>
        <message>
            <source>偏离上限</source>
            <translation>Max deviation</translation>
        </message>
        <message>
            <source>偏离容差</source>
            <translation>Deviation tolerance</translation>
        </message>
        <message>
            <source>偏离是跟谁比。拟合：直线路径按直线、圆弧按正圆拟合边的走势——边整体斜一点、圆心偏一点都不算缺陷，只抓局部的缺口 / 毛刺。中位数：边应在路径上的固定位置（夹具定死），整体斜了也算偏离</source>
            <translation>What the deviation is measured against. Fit: the edge trend is fitted with a line (line path) or a circle (arc path) — a slightly tilted edge or an off-center circle is not a defect, only local chips / burrs are. Median: the edge should sit at a fixed position on the path (fixture-located), so a tilted edge counts as deviation too</translation>
        </message>
        <message>
            <source>偏移</source>
            <translation>Offset</translation>
        </message>
        <message>
            <source>偏移列</source>
            <translation>Offset column</translation>
        </message>
        <message>
            <source>偏移行</source>
            <translation>Offset row</translation>
        </message>
        <message>
            <source>偏移角</source>
            <translation>Offset angle</translation>
        </message>
        <message>
            <source>偏移量</source>
            <translation>Shift</translation>
        </message>
        <message>
            <source>偏移量上限</source>
            <translation>Max shift</translation>
        </message>
        <message>
            <source>像素→世界</source>
            <translation>Pixel→World</translation>
        </message>
        <message>
            <source>像素。结构元选「自定义宽高」且方式是腐蚀 / 膨胀时用（BV CustomCoreWidth）</source>
            <translation>Pixels. Used when the structuring element is "Custom size" and the operation is erosion / dilation (BV CustomCoreWidth)</translation>
        </message>
        <message>
            <source>像素分数下限</source>
            <translation>Min pixel score</translation>
        </message>
        <message>
            <source>像素对某类的分数 exp(−½ 马氏距离²) 不到它就不归这一类（0.01 ≈ 离中心 3 个标准差）</source>
            <translation>A pixel whose score exp(−½ Mahalanobis distance²) for a class is below this does not belong to that class (0.01 ≈ 3 standard deviations from the center)</translation>
        </message>
        <message>
            <source>像素尺寸</source>
            <translation>Pixel size</translation>
        </message>
        <message>
            <source>像素转物理</source>
            <translation>Pixel to Physical</translation>
        </message>
        <message>
            <source>像素（BV CustomCoreHeight）</source>
            <translation>Pixels (BV CustomCoreHeight)</translation>
        </message>
        <message>
            <source>像素：坐标差小于它算同一行 / 同一列</source>
            <translation>Pixels: coordinates closer than this count as the same row / column</translation>
        </message>
        <message>
            <source>像素；0 = 不允许形变</source>
            <translation>Pixels; 0 = no deformation allowed</translation>
        </message>
        <message>
            <source>允许偏离参考角多少度，1e9 = 不判</source>
            <translation>How many degrees the angle may deviate from the reference angle; 1e9 = not judged</translation>
        </message>
        <message>
            <source>允许断开点数</source>
            <translation>Allowed gap points</translation>
        </message>
        <message>
            <source>元素 A 类型</source>
            <translation>Element A type</translation>
        </message>
        <message>
            <source>元素 A 节点</source>
            <translation>Element A node</translation>
        </message>
        <message>
            <source>元素 B 类型</source>
            <translation>Element B type</translation>
        </message>
        <message>
            <source>元素 B 节点</source>
            <translation>Element B node</translation>
        </message>
        <message>
            <source>先 X 后 Y</source>
            <translation>X then Y</translation>
        </message>
        <message>
            <source>先 Y 后 X</source>
            <translation>Y then X</translation>
        </message>
        <message>
            <source>先 Y 后 X = 先按 y 聚成行（与行首 |Δy| &lt; 间隔 算同一行），行内按 x 排；聚类规则 BV 闭源，按推断实现</source>
            <translation>Y then X = first group into rows by y (|Δy| &lt; gap from the row head means the same row), then sort by x within a row; BV's clustering rule is closed source, implemented by inference</translation>
        </message>
        <message>
            <source>先列后行</source>
            <translation>Column, then row</translation>
        </message>
        <message>
            <source>先腐蚀后膨胀：去掉比它小的孤立点。0 = 不做</source>
            <translation>Erosion then dilation: removes isolated points smaller than this. 0 = off</translation>
        </message>
        <message>
            <source>先膨胀后腐蚀：填掉比它小的孔洞、连上细断口。0 = 不做</source>
            <translation>Dilation then erosion: fills holes smaller than this and bridges thin breaks. 0 = off</translation>
        </message>
        <message>
            <source>先行后列（阅读顺序）</source>
            <translation>Row, then column (reading order)</translation>
        </message>
        <message>
            <source>光在物平面内的方位：0 度 = 光从右边来，90 度 = 从上，180 度 = 从左，270 度 = 从下。四向环形光就是 0/90/180/270。**不能让所有光向落在同一个平面内**，否则方程组无解、算子会报错</source>
            <translation>Direction of the light within the object plane: 0° = light from the right, 90° = from the top, 180° = from the left, 270° = from the bottom. A four-direction ring light is 0/90/180/270. **The light directions must not all lie in one plane**, otherwise the equation system has no solution and the operator reports an error</translation>
        </message>
        <message>
            <source>光度立体</source>
            <translation>Photometric Stereo</translation>
        </message>
        <message>
            <source>光源</source>
            <translation>Lighting</translation>
        </message>
        <message>
            <source>光路脏、镜头起雾、或者这一件本身反差就不够。它和清晰度不是一回事——一幅低反差但边缘锐利的图，清晰度会被亮度归一救回来，对比度却仍然低</source>
            <translation>Catches dirty optics, a fogged lens, or a part that simply lacks contrast. It is not the same as sharpness — for a low-contrast image with sharp edges, brightness normalization rescues the sharpness, but the contrast stays low</translation>
        </message>
        <message>
            <source>全图</source>
            <translation>Whole image</translation>
        </message>
        <message>
            <source>全图：整张图拉伸到模型输入尺寸（姊妹项目训练时就是整图）。矩形：只把框里送进模型——框画在标准件坐标里，跟着基准连旋转一起摆正后裁；训练图是整图时这里就该用全图</source>
            <translation>Whole image: the entire image is resized to the model input size (QuartzDeepLearningTool trains on whole images). Rectangle: only the box is fed to the model — the box is drawn in reference-part coordinates and is straightened along with the base, rotation included, before cropping; if the training images were whole images, use Whole image here</translation>
        </message>
        <message>
            <source>全流程</source>
            <translation>Full cycle</translation>
        </message>
        <message>
            <source>全流程的复检也学</source>
            <translation>Learn from the full-flow recheck too</translation>
        </message>
        <message>
            <source>全部</source>
            <translation>All</translation>
        </message>
        <message>
            <source>全部 X</source>
            <translation>All X</translation>
        </message>
        <message>
            <source>全部 Y</source>
            <translation>All Y</translation>
        </message>
        <message>
            <source>全部·最强</source>
            <translation>All · strongest</translation>
        </message>
        <message>
            <source>全部位姿</source>
            <translation>All poses</translation>
        </message>
        <message>
            <source>全部位置一起拍，等最慢的那个；超过就判拍照失败</source>
            <translation>All positions are captured together and the slowest one is awaited; exceeding this counts as a capture failure</translation>
        </message>
        <message>
            <source>全部分数</source>
            <translation>All scores</translation>
        </message>
        <message>
            <source>全部列</source>
            <translation>All columns</translation>
        </message>
        <message>
            <source>全部实测边点到拟合圆心的半径的 max−min（最小包容环带宽度），1e9 = 不判。与弧弦修正无关——那是给半径加常数，在 max−min 里抵消</source>
            <translation>max−min of the radii from all measured edge points to the fitted circle center (minimum-zone annulus width); 1e9 = not judged. Independent of the arc-chord correction — that adds a constant to the radius, which cancels out in max−min</translation>
        </message>
        <message>
            <source>全部实测边点到拟合线的最小包容带宽度（max−min），1e9 = 不判。含 RANSAC 外点——毛刺与崩边本身就是外点，剔掉就等于把要找的缺陷扔了</source>
            <translation>Minimum-zone band width (max−min) of all measured edge points around the fitted line; 1e9 = not judged. RANSAC outliers are included — burrs and chipped edges are outliers themselves, so removing them would throw away the very defects you are looking for</translation>
        </message>
        <message>
            <source>全部码制</source>
            <translation>All code types</translation>
        </message>
        <message>
            <source>全部码文</source>
            <translation>All code texts</translation>
        </message>
        <message>
            <source>全部等级</source>
            <translation>All grades</translation>
        </message>
        <message>
            <source>全部行</source>
            <translation>All rows</translation>
        </message>
        <message>
            <source>全部角度</source>
            <translation>All angles</translation>
        </message>
        <message>
            <source>全部辅助点 0 X</source>
            <translation>All aux point 0 X</translation>
        </message>
        <message>
            <source>全部辅助点 0 Y</source>
            <translation>All aux point 0 Y</translation>
        </message>
        <message>
            <source>全部辅助点 1 X</source>
            <translation>All aux point 1 X</translation>
        </message>
        <message>
            <source>全部辅助点 1 Y</source>
            <translation>All aux point 1 Y</translation>
        </message>
        <message>
            <source>全部辅助点 2 X</source>
            <translation>All aux point 2 X</translation>
        </message>
        <message>
            <source>全部辅助点 2 Y</source>
            <translation>All aux point 2 Y</translation>
        </message>
        <message>
            <source>全部辅助点 3 X</source>
            <translation>All aux point 3 X</translation>
        </message>
        <message>
            <source>全部辅助点 3 Y</source>
            <translation>All aux point 3 Y</translation>
        </message>
        <message>
            <source>全部边对宽度</source>
            <translation>All edge-pair widths</translation>
        </message>
        <message>
            <source>全部（测行间距）</source>
            <translation>All (row spacing)</translation>
        </message>
        <message>
            <source>八字方向</source>
            <translation>Eight-shape direction</translation>
        </message>
        <message>
            <source>八字补偿</source>
            <translation>Eight-shape compensation</translation>
        </message>
        <message>
            <source>八字角</source>
            <translation>Eight-shape angle</translation>
        </message>
        <message>
            <source>共生矩阵四特征在这个区域里算（算的是**增强后**的图，mode 关时就是原图）</source>
            <translation>The four co-occurrence matrix features are computed in this region (on the **enhanced** image; the original image when mode is off)</translation>
        </message>
        <message>
            <source>共生矩阵把 256 级灰度量化成 2^n 级再统计（书 9.3.2：缺省 6）。级数越多越细也越慢</source>
            <translation>The co-occurrence matrix quantizes 256 gray levels into 2^n levels before counting (book §9.3.2: default 6). More levels are finer but slower</translation>
        </message>
        <message>
            <source>共线</source>
            <translation>Collinear</translation>
        </message>
        <message>
            <source>关</source>
            <translation>Off</translation>
        </message>
        <message>
            <source>关（只量特征）</source>
            <translation>Off (features only)</translation>
        </message>
        <message>
            <source>关：输出灰度幅值图（边越陡越亮），适合人眼看与形状匹配；开：输出 0/255 的二值边缘图，适合直接接斑点数团、接划痕找线</source>
            <translation>Off: outputs a grayscale amplitude image (steeper edges are brighter), suited to viewing and Shape Match; on: outputs a 0/255 binary edge image, suited to feeding Blob directly to count clusters or Scratch to find lines</translation>
        </message>
        <message>
            <source>关：输出距离图（越像参考色越暗），适合人眼调容差；开：输出 0/255 的选中区域图，适合直接接斑点数团、接图像运算当掩模</source>
            <translation>Off: outputs a distance image (the closer to the reference color, the darker), suited to tuning the tolerance by eye; on: outputs a 0/255 selected-region image, suited to feeding Blob directly to count clusters or Image Math as a mask</translation>
        </message>
        <message>
            <source>兼容</source>
            <translation>Compatibility</translation>
        </message>
        <message>
            <source>内半径</source>
            <translation>Inner radius</translation>
        </message>
        <message>
            <source>内容</source>
            <translation>Content</translation>
        </message>
        <message>
            <source>内点到拟合圆 / 线的有符号距离去均值后的均方根（同找圆、拟合直线：鲁棒法剔掉的点不算；圆内点不到 4 个、线不到 3 个时不算）；点位偏离（孔位置度）时变大</source>
            <translation>Root mean square of the inliers' signed distances to the fitted circle / line after removing the mean (as in Find Circle and Fit Line: points dropped by robust methods do not count; not computed with fewer than 4 inliers for a circle or 3 for a line); grows when points are off position (hole position tolerance)</translation>
        </message>
        <message>
            <source>内点数</source>
            <translation>Inliers</translation>
        </message>
        <message>
            <source>再从筛剩的里只留最长的 N 条。0 = 不限。注意：只留一条外轮廓时，旋转对称的件（圆、正方形）角度会变得不可分，外形相同内部不同的两种件也会分不开——内部特征正是打破对称、区分型号的东西</source>
            <translation>From the contours left after filtering, keep only the longest N. 0 = no limit. Note: if only one outer contour is kept, the angle of rotationally symmetric parts (circles, squares) becomes ambiguous, and two parts with the same outline but different interiors can no longer be told apart — interior features are exactly what break the symmetry and distinguish part types.</translation>
        </message>
        <message>
            <source>写入字数</source>
            <translation>Words written</translation>
        </message>
        <message>
            <source>几何</source>
            <translation>Geometry</translation>
        </message>
        <message>
            <source>几何 = 最小化点到圆的距离（准）；代数更快；Huber / Tukey 是鲁棒法：有离群点（漏检、多检的孔）时用，Tukey 直接剔除</source>
            <translation>Geometric = minimizes the point-to-circle distance (accurate); algebraic is faster; Huber / Tukey are robust: use them with outliers (missed or extra holes), Tukey removes them</translation>
        </message>
        <message>
            <source>几何·Huber</source>
            <translation>Geometric · Huber</translation>
        </message>
        <message>
            <source>几何·Tukey</source>
            <translation>Geometric · Tukey</translation>
        </message>
        <message>
            <source>几何方式的模板区域（BV QuickTrainAffineRect；角度按 HALCON 逆时针为正存，BV 的 XRotation 取反）</source>
            <translation>Template region for geometry mode (BV QuickTrainAffineRect; stored with HALCON's counterclockwise-positive angle, i.e. BV XRotation negated)</translation>
        </message>
        <message>
            <source>几何校正</source>
            <translation>Rectify</translation>
        </message>
        <message>
            <source>几何框斜切</source>
            <translation>Geometry box skew</translation>
        </message>
        <message>
            <source>几何训练框</source>
            <translation>Geometry training box</translation>
        </message>
        <message>
            <source>几何运算</source>
            <translation>Geometry Calc</translation>
        </message>
        <message>
            <source>几何（边缘，近似）</source>
            <translation>Geometry (edges, approximate)</translation>
        </message>
        <message>
            <source>凸出理想几何的最大偏差。与缺口分开判——两者是不同的缺陷，公差往往也不同</source>
            <translation>Maximum deviation protruding beyond the ideal geometry. Judged separately from notches — they are different defects and often have different tolerances.</translation>
        </message>
        <message>
            <source>凹进理想几何的最大偏差（取绝对值）</source>
            <translation>Maximum deviation recessed into the ideal geometry (absolute value).</translation>
        </message>
        <message>
            <source>出帧时延</source>
            <translation>Frame latency</translation>
        </message>
        <message>
            <source>分割</source>
            <translation>Segmentation</translation>
        </message>
        <message>
            <source>分割字数</source>
            <translation>Segmented chars</translation>
        </message>
        <message>
            <source>分割方式</source>
            <translation>Segmentation mode</translation>
        </message>
        <message>
            <source>分割阈值</source>
            <translation>Segmentation threshold</translation>
        </message>
        <message>
            <source>分散的小差异多半是对位没调好或训练张数不够</source>
            <translation>Scattered small differences usually mean the alignment is not tuned well or too few images were trained.</translation>
        </message>
        <message>
            <source>分数</source>
            <translation>Score</translation>
        </message>
        <message>
            <source>分数下限</source>
            <translation>Score lower limit</translation>
        </message>
        <message>
            <source>分数（全部）</source>
            <translation>Score (all)</translation>
        </message>
        <message>
            <source>分格方向</source>
            <translation>Cell direction</translation>
        </message>
        <message>
            <source>分段均值差</source>
            <translation>Block mean difference</translation>
        </message>
        <message>
            <source>分水岭</source>
            <translation>Watershed</translation>
        </message>
        <message>
            <source>分水岭作用在前景的**距离变换**上（切粘连必须这样，灰度上两个相切的斑是一片平的），所以单位是像素：两个斑之间颈部的「深度」不足这么多像素就合并成一个。调大 = 合并更多、切得更少。书 6.3 的木材例子直接在灰度上做，那是找暗洼不是切粘连</source>
            <translation>The watershed runs on the **distance transform** of the foreground (required for splitting touching blobs — in gray levels two touching blobs form one flat plateau), so the unit is pixels: if the "depth" of the neck between two blobs is less than this many pixels, they are merged into one. Larger = more merging, fewer splits. The wood example in book section 6.3 works directly on gray levels; that finds dark hollows rather than splitting touching blobs.</translation>
        </message>
        <message>
            <source>分水岭合并阈值</source>
            <translation>Watershed merge threshold</translation>
        </message>
        <message>
            <source>分辨率</source>
            <translation>Resolution</translation>
        </message>
        <message>
            <source>分项名</source>
            <translation>Grade item names</translation>
        </message>
        <message>
            <source>分项得分</source>
            <translation>Grade item scores</translation>
        </message>
        <message>
            <source>划痕</source>
            <translation>Scratch</translation>
        </message>
        <message>
            <source>划痕在同轴光下多半是暗的，在低角度光下多半是亮的。选错一个字就一条都找不到</source>
            <translation>Under coaxial light scratches are usually dark; under low-angle light they are usually bright. Get this setting wrong and not a single scratch will be found.</translation>
        </message>
        <message>
            <source>列</source>
            <translation>Column</translation>
        </message>
        <message>
            <source>列向最大缩放</source>
            <translation>Max column scale</translation>
        </message>
        <message>
            <source>列向最小缩放</source>
            <translation>Min column scale</translation>
        </message>
        <message>
            <source>列尺度</source>
            <translation>Column scale</translation>
        </message>
        <message>
            <source>列尺度（全部）</source>
            <translation>Column scale (all)</translation>
        </message>
        <message>
            <source>列方向的缩放下限。与上面两个一起放开才是各向异性搜索——**很贵**，实测 20 MP 图上比各向同性慢 27 倍。件只是整体大小有波动就别动它</source>
            <translation>Lower scale limit in the column direction. Only relaxing it together with the two above gives an anisotropic search — **very expensive**: measured 27 times slower than isotropic on a 20 MP image. Leave it alone if parts only vary in overall size.</translation>
        </message>
        <message>
            <source>列缩放上限</source>
            <translation>Max column scale</translation>
        </message>
        <message>
            <source>列缩放下限</source>
            <translation>Min column scale</translation>
        </message>
        <message>
            <source>列（全部）</source>
            <translation>Column (all)</translation>
        </message>
        <message>
            <source>刚体最小二乘</source>
            <translation>Rigid least squares</translation>
        </message>
        <message>
            <source>判定</source>
            <translation>Judge</translation>
        </message>
        <message>
            <source>判定线</source>
            <translation>Threshold in use</translation>
        </message>
        <message>
            <source>判定超了</source>
            <translation>Over the limit</translation>
        </message>
        <message>
            <source>判成这些类别才算合格，几个类别用逗号或顿号隔开。**留空 = 包里的第一个类别**（姊妹项目的惯例：良品排在最前）。名字照交付包里的写</source>
            <translation>The part passes only if it is classified as one of these classes; separate several classes with commas. **Empty = the package's first class** (the QuartzDeepLearningTool convention: the good class comes first). Write the names exactly as in the delivery package</translation>
        </message>
        <message>
            <source>判据</source>
            <translation>Criteria</translation>
        </message>
        <message>
            <source>判据是**实例中心**落在框内，轮廓可以探出框外（HALCON 既有语义）——给框留点余量</source>
            <translation>The criterion is that the **instance center** lies inside the box; the contour may extend beyond it (standard HALCON behavior) — leave some margin around the box.</translation>
        </message>
        <message>
            <source>判据窗口</source>
            <translation>Criterion window</translation>
        </message>
        <message>
            <source>判清晰度时看多大一片邻域。纹理细密的表面用小窗口（5~7）；大面积平坦、只有稀疏特征时放大到 11~15</source>
            <translation>How large a neighborhood to examine when judging sharpness. Use a small window (5-7) for finely textured surfaces; enlarge it to 11-15 for large flat areas with only sparse features.</translation>
        </message>
        <message>
            <source>到位后等待</source>
            <translation>Settle time</translation>
        </message>
        <message>
            <source>到位超时</source>
            <translation>In-position timeout</translation>
        </message>
        <message>
            <source>削顶占比</source>
            <translation>Highlight clip ratio</translation>
        </message>
        <message>
            <source>削顶占比上限</source>
            <translation>Max highlight clip ratio</translation>
        </message>
        <message>
            <source>削顶电平</source>
            <translation>Highlight clip level</translation>
        </message>
        <message>
            <source>前景占比</source>
            <translation>Foreground ratio</translation>
        </message>
        <message>
            <source>前景占比上限</source>
            <translation>Max foreground ratio</translation>
        </message>
        <message>
            <source>前景占比下限</source>
            <translation>Min foreground ratio</translation>
        </message>
        <message>
            <source>前景极性</source>
            <translation>Foreground polarity</translation>
        </message>
        <message>
            <source>前景面积</source>
            <translation>Foreground area</translation>
        </message>
        <message>
            <source>前景面积 ÷ 图幅面积，0–1。涂胶覆盖率、印刷有无这类「一个数判完」的场合就用它</source>
            <translation>Foreground area ÷ image area, 0–1. Use it where a single number settles the verdict, such as glue coverage or print presence.</translation>
        </message>
        <message>
            <source>剔除系数</source>
            <translation>Clipping factor</translation>
        </message>
        <message>
            <source>剔除贴边区域</source>
            <translation>Remove border regions</translation>
        </message>
        <message>
            <source>剔除（drop）</source>
            <translation>Drop</translation>
        </message>
        <message>
            <source>加权融合</source>
            <translation>Weighted blend</translation>
        </message>
        <message>
            <source>加权融合后再加的常数：两张都偏暗时把整体抬起来</source>
            <translation>Constant added after the weighted blend: lifts the overall level when both images are dark.</translation>
        </message>
        <message>
            <source>加权融合：结果 = A×权重A + B×权重B + 偏移</source>
            <translation>Weighted blend: result = A × weight A + B × weight B + offset</translation>
        </message>
        <message>
            <source>加权（缩小时抗锯齿）</source>
            <translation>Weighted (anti-aliased downscaling)</translation>
        </message>
        <message>
            <source>动作</source>
            <translation>Action</translation>
        </message>
        <message>
            <source>动作号</source>
            <translation>Action number</translation>
        </message>
        <message>
            <source>动态阈值</source>
            <translation>Dynamic threshold</translation>
        </message>
        <message>
            <source>动态阈值偏移</source>
            <translation>Dynamic threshold offset</translation>
        </message>
        <message>
            <source>动态阈值（与邻域比）</source>
            <translation>Dynamic threshold (vs. neighborhood)</translation>
        </message>
        <message>
            <source>动态阈值：与多大一片邻域的均值比。**要比缺陷大、比照明变化小**——取得太小，缺陷自己会把局部均值抬上去，反而检不出</source>
            <translation>Dynamic threshold: the size of the neighborhood whose mean each pixel is compared against. **It must be larger than the defect and smaller than the lighting variation** — if it is too small, the defect itself raises the local mean and goes undetected.</translation>
        </message>
        <message>
            <source>动态阈值：比邻域均值高（或低）这么多才算前景。**它就是噪声闸门**，取小了满屏麻点，取大了浅缺陷漏检。HALCON 文档建议 5–40；0 与 1 会生成满屏噪声区域、吃掉大量内存，所以下限是 2</source>
            <translation>Dynamic threshold: how far above (or below) the neighborhood mean counts as foreground. **It is the noise gate**: too small gives speckles everywhere, too large misses faint defects. The HALCON documentation suggests 5–40; 0 and 1 produce full-screen noise regions and eat a lot of memory, hence the lower limit of 2</translation>
        </message>
        <message>
            <source>区域</source>
            <translation>Region</translation>
        </message>
        <message>
            <source>区域形状</source>
            <translation>Region shape</translation>
        </message>
        <message>
            <source>区域方式的模板 = 训练图上这块灰度（BV PatternTrainRect，按 scRect 规则取整到像素）；参考点选「训练框中心」时固定点方式也取它的中心</source>
            <translation>Region-mode template = the gray values of this patch of the training image (BV PatternTrainRect, rounded to pixels by the scRect rule); with "Training box center" as reference point, fixed-point mode also takes its center</translation>
        </message>
        <message>
            <source>区域生长</source>
            <translation>Region growing</translation>
        </message>
        <message>
            <source>区域训练框</source>
            <translation>Region training box</translation>
        </message>
        <message>
            <source>区域里量</source>
            <translation>Measure in region</translation>
        </message>
        <message>
            <source>区域（灰度相关）</source>
            <translation>Region (gray correlation)</translation>
        </message>
        <message>
            <source>区间上限</source>
            <translation>Range max</translation>
        </message>
        <message>
            <source>区间下限</source>
            <translation>Range min</translation>
        </message>
        <message>
            <source>区间外扩</source>
            <translation>Range expansion</translation>
        </message>
        <message>
            <source>区间来源</source>
            <translation>Range source</translation>
        </message>
        <message>
            <source>区间来源=区域里量时，取这块（夹到图内）的最小 / 最大灰度当区间；不跟随基准</source>
            <translation>When the range source is Measure in region, the min / max gray of this region (clipped to the image) is the range; it does not follow the base</translation>
        </message>
        <message>
            <source>区间来源=指定时用</source>
            <translation>Used when the range source is Fixed</translation>
        </message>
        <message>
            <source>区间来源=指定时用（缺省 4095 = 12 位相机满量程）</source>
            <translation>Used when the range source is Fixed (default 4095 = full scale of a 12-bit camera)</translation>
        </message>
        <message>
            <source>医药 纯数字</source>
            <translation>Pharma digits only</translation>
        </message>
        <message>
            <source>升序</source>
            <translation>Ascending</translation>
        </message>
        <message>
            <source>半径</source>
            <translation>Radius</translation>
        </message>
        <message>
            <source>单个缺陷段的弧长上限。一条浅而长的划伤与一个深而窄的崩边，靠它区分</source>
            <translation>Upper limit on the arc length of a single defect segment. This is what tells a long, shallow scratch from a deep, narrow chipped edge.</translation>
        </message>
        <message>
            <source>单帧找文本上限</source>
            <translation>Text finding limit per frame</translation>
        </message>
        <message>
            <source>单帧提线上限</source>
            <translation>Line extraction limit per frame</translation>
        </message>
        <message>
            <source>单帧提边上限</source>
            <translation>Edge extraction limit per frame</translation>
        </message>
        <message>
            <source>单帧查找上限</source>
            <translation>Per-frame search timeout</translation>
        </message>
        <message>
            <source>单应矩阵</source>
            <translation>Homography matrix</translation>
        </message>
        <message>
            <source>单张图片</source>
            <translation>Single image</translation>
        </message>
        <message>
            <source>单张图片：图片文件（png/bmp/jpg/tif）；图片文件夹：目录路径。支持 ${HALCONEXAMPLES} 这类环境变量；用「浏览…」直接选</source>
            <translation>Single image: an image file (png/bmp/jpg/tif); Image folder: a directory path. Environment variables such as ${HALCONEXAMPLES} are supported; use "Browse…" to pick one directly.</translation>
        </message>
        <message>
            <source>单斑面积上限</source>
            <translation>Max blob area</translation>
        </message>
        <message>
            <source>单斑面积下限</source>
            <translation>Min blob area</translation>
        </message>
        <message>
            <source>单次限幅 D</source>
            <translation>Step limit D</translation>
        </message>
        <message>
            <source>单次限幅 XY</source>
            <translation>Step limit XY</translation>
        </message>
        <message>
            <source>单点=只跟平移；点+角度=位置取 A、角度取 B 的角度字段；两点=位置取 A、角度由 A→B 连线定（可再校正尺度）。找圆的圆心、几何运算的交点都直接当「点」用——它们输出的就是 row/col</source>
            <translation>Single point = follows translation only; Point + angle = position from A, angle from the angle field of B; Two points = position from A, angle from the A→B line (scale can also be corrected). The circle center from Find Circle and the intersection from Geometry Calc can be used directly as a "point" — they output row/col.</translation>
        </message>
        <message>
            <source>单点坐标（精确）</source>
            <translation>Single-point coordinates (exact)</translation>
        </message>
        <message>
            <source>单点（不校正旋转）</source>
            <translation>Single point (no rotation correction)</translation>
        </message>
        <message>
            <source>单边找位</source>
            <translation>Single edge position</translation>
        </message>
        <message>
            <source>占位符 {节点.字段}；内建 {station} {seq} {partNo} {result}。例：R,{station},{result},{找圆1.diameter}</source>
            <translation>Placeholders {node.field}; built-in {station} {seq} {partNo} {result}. Example: R,{station},{result},{Circle1.diameter}</translation>
        </message>
        <message>
            <source>卡尺</source>
            <translation>Caliper</translation>
        </message>
        <message>
            <source>卡尺个数</source>
            <translation>Caliper count</translation>
        </message>
        <message>
            <source>卡尺中心落在这个半径上，量测方向沿径向——所以搜索半长要按「壁厚可能在哪个区间」给</source>
            <translation>Caliper centers lie on this radius and measure along the radial direction — so set the search half-length by the range the wall thickness may fall in.</translation>
        </message>
        <message>
            <source>卡尺半宽</source>
            <translation>Caliper half-width</translation>
        </message>
        <message>
            <source>卡尺数上百时全画会把显示包撑大、拖慢界面线程；超过这个数就只画路径不画每个框</source>
            <translation>With hundreds of calipers, drawing them all bloats the display package and slows the UI thread; above this count only the path is drawn, not each box.</translation>
        </message>
        <message>
            <source>卡尺阵列</source>
            <translation>Caliper Array</translation>
        </message>
        <message>
            <source>卡尺：沿框垂直方向找灰度跳变（快、明暗清楚时最准）。AI 边缘：HALCON 自带的边缘模型在两个框罩住的区域出边，框里取置信的边点拟直线——低对比、反光、毛刺边时用它（CPU 上每帧慢几十到几百毫秒）</source>
            <translation>Caliper: finds gray value steps across each box (fast, most accurate with clear contrast). AI edges: HALCON's built-in edge model finds edges in the area of the two boxes and fits a line to the confident edge points in each box — use it for low contrast, reflections or burred edges (tens to hundreds of milliseconds slower per frame on the CPU)</translation>
        </message>
        <message>
            <source>压黑占比</source>
            <translation>Shadow clip ratio</translation>
        </message>
        <message>
            <source>压黑占比上限</source>
            <translation>Max shadow clip ratio</translation>
        </message>
        <message>
            <source>压黑电平</source>
            <translation>Shadow clip level</translation>
        </message>
        <message>
            <source>原点</source>
            <translation>Origin</translation>
        </message>
        <message>
            <source>原点列偏移</source>
            <translation>Origin column offset</translation>
        </message>
        <message>
            <source>原点行偏移</source>
            <translation>Origin row offset</translation>
        </message>
        <message>
            <source>去噪</source>
            <translation>Denoise</translation>
        </message>
        <message>
            <source>去噪掩码</source>
            <translation>Denoise mask</translation>
        </message>
        <message>
            <source>去散焦（反卷积）</source>
            <translation>Defocus deblur (deconvolution)</translation>
        </message>
        <message>
            <source>去模糊</source>
            <translation>Deblur</translation>
        </message>
        <message>
            <source>去模糊后的图</source>
            <translation>Deblurred image</translation>
        </message>
        <message>
            <source>去运动模糊（反卷积）</source>
            <translation>Motion deblur (deconvolution)</translation>
        </message>
        <message>
            <source>参与 AND 的上游节点名，分号分隔；空 = 全部上游</source>
            <translation>Names of the upstream nodes included in the AND, separated by semicolons; empty = all upstream nodes.</translation>
        </message>
        <message>
            <source>参与节点</source>
            <translation>Participating nodes</translation>
        </message>
        <message>
            <source>参考位姿</source>
            <translation>Reference Pose</translation>
        </message>
        <message>
            <source>参考位姿已设</source>
            <translation>Reference pose set</translation>
        </message>
        <message>
            <source>参考列</source>
            <translation>Reference column</translation>
        </message>
        <message>
            <source>参考列（第二点）</source>
            <translation>Reference column (2nd point)</translation>
        </message>
        <message>
            <source>参考图</source>
            <translation>Reference image</translation>
        </message>
        <message>
            <source>参考图上不该出现东西的区域（.hobj）。用「编辑负区域」按钮在图上画</source>
            <translation>Region on the reference image where nothing should appear (.hobj). Draw it on the image with the "Edit clutter region" button.</translation>
        </message>
        <message>
            <source>参考图上框出模板。**NCC 用的是框内每一个像素**（不是边缘），框里的背景也算模板的一部分——框要贴着零件画，背景会变的地方别框进来</source>
            <translation>Box the template on the reference image. **NCC uses every pixel inside the box** (not edges), so the background inside the box is part of the template too — draw the box tight around the part and keep out background that may change.</translation>
        </message>
        <message>
            <source>参考图上框出模板。局部/透视形变吃的是框内的**边缘**，描述符吃的是框内的**角点**——描述符模式下框里至少要有几十个角点（光滑的件、纯色块不行）</source>
            <translation>Box the template on the reference image. Local/perspective deformation uses the **edges** inside the box, the descriptor mode uses the **corner points** inside the box — in descriptor mode the box needs at least a few dozen corners (smooth parts and plain color patches will not work).</translation>
        </message>
        <message>
            <source>参考图上的模型区域；在图上画或填四个数</source>
            <translation>Model region on the reference image; draw it on the image or enter the four numbers.</translation>
        </message>
        <message>
            <source>参考图上要忽略的区域（.hobj）。用「编辑掩模」按钮在图上画，一般不用手填</source>
            <translation>Region to ignore on the reference image (.hobj). Draw it on the image with the "Edit mask" button; usually there is no need to type it in.</translation>
        </message>
        <message>
            <source>参考点</source>
            <translation>Reference point</translation>
        </message>
        <message>
            <source>参考点 X</source>
            <translation>Reference point X</translation>
        </message>
        <message>
            <source>参考点 Y</source>
            <translation>Reference point Y</translation>
        </message>
        <message>
            <source>参考色</source>
            <translation>Reference Color</translation>
        </message>
        <message>
            <source>参考色 B</source>
            <translation>Reference color B</translation>
        </message>
        <message>
            <source>参考色 G</source>
            <translation>Reference color G</translation>
        </message>
        <message>
            <source>参考色 R</source>
            <translation>Reference color R</translation>
        </message>
        <message>
            <source>参考行</source>
            <translation>Reference row</translation>
        </message>
        <message>
            <source>参考行（第二点）</source>
            <translation>Reference row (2nd point)</translation>
        </message>
        <message>
            <source>参考角</source>
            <translation>Reference angle</translation>
        </message>
        <message>
            <source>参考颜色的红分量。现场做法：先在图上把目标区域圈出来看一眼 RGB 读数，照着填</source>
            <translation>Red component of the reference color. In practice: outline the target area on the image first, read its RGB values, and enter them here.</translation>
        </message>
        <message>
            <source>双三次</source>
            <translation>Bicubic</translation>
        </message>
        <message>
            <source>双线性</source>
            <translation>Bilinear</translation>
        </message>
        <message>
            <source>反照率图</source>
            <translation>Albedo image</translation>
        </message>
        <message>
            <source>反相</source>
            <translation>Invert</translation>
        </message>
        <message>
            <source>反相=8 位图 255−g（暗件变亮件），有符号 / 浮点图取负；增益 / 偏移=g×增益+偏移（8 位图截到 0–255）；转 8 位拉伸=整幅灰度拉满 0–255、截断=超出的截掉；按区间缩放=把 [下限, 上限]（整幅或区域里量出来，或指定）线性拉到 0–255——16 位相机、高度图转给只认 8 位的工具用</source>
            <translation>Invert = 255 − g for 8-bit images (dark parts become bright), negated for signed / float images; Gain / offset = g × gain + offset (8-bit images clipped to 0–255); To 8 bit scaled = stretch the whole image to 0–255, clipped = cut off what is outside; Range to 8 bit = map [min, max] (measured in the whole image or a region, or fixed) linearly to 0–255 — for 16-bit cameras and height images feeding 8-bit-only tools</translation>
        </message>
        <message>
            <source>发送结果</source>
            <translation>Send Result</translation>
        </message>
        <message>
            <source>取值字段</source>
            <translation>Value field</translation>
        </message>
        <message>
            <source>取哪一层</source>
            <translation>Layer selection</translation>
        </message>
        <message>
            <source>取图变换</source>
            <translation>Image transform</translation>
        </message>
        <message>
            <source>取它的 row/col 当基准点。找圆、几何运算（交点）、形状匹配都输出这两个字段</source>
            <translation>Its row/col is used as the base point. Find Circle, Geometry Calc (intersection) and Shape Match all output these two fields.</translation>
        </message>
        <message>
            <source>取对</source>
            <translation>Pair selection</translation>
        </message>
        <message>
            <source>取数的上游节点名。单点/圆读它的 row/col（圆另读 radius）；两点距离读 row1/col1、row2/col2；长度/面积读下面填的字段名</source>
            <translation>Name of the upstream node to read values from. Single point/circle reads its row/col (a circle also reads radius); two-point distance reads row1/col1, row2/col2; length/area reads the field name entered below.</translation>
        </message>
        <message>
            <source>取最大</source>
            <translation>Take max</translation>
        </message>
        <message>
            <source>取最小</source>
            <translation>Take min</translation>
        </message>
        <message>
            <source>取样教的颜色名</source>
            <translation>Color name to teach</translation>
        </message>
        <message>
            <source>取边</source>
            <translation>Edge selection</translation>
        </message>
        <message>
            <source>变换</source>
            <translation>Transform</translation>
        </message>
        <message>
            <source>叠加</source>
            <translation>Overlay</translation>
        </message>
        <message>
            <source>叠加上限</source>
            <translation>Max overlays</translation>
        </message>
        <message>
            <source>叠加轮廓上限</source>
            <translation>Max overlay contours</translation>
        </message>
        <message>
            <source>叠加里画出每把卡尺随粗定位结果搬过来之后的位置（青色，被掩模的卡尺红色）。编辑器本地试跑时自动打开；产线缺省不画（BV 运行画面只画拟合点与拟合线）</source>
            <translation>Draws every caliper in the overlay after it follows the coarse-locate result (cyan; masked calipers red). Turned on automatically for local trial runs in the editor; off by default in production (the BV run view only draws fit points and fitted lines)</translation>
        </message>
        <message>
            <source>叠尺寸差</source>
            <translation>Add size difference</translation>
        </message>
        <message>
            <source>只保留最长的几条</source>
            <translation>Keep longest N</translation>
        </message>
        <message>
            <source>只在「量线宽」开着时起作用（书 10.2.3 的注意）。多数场景用条形；线很清晰锐利选抛物线，糊的选高斯</source>
            <translation>Only takes effect when "Measure line width" is on (see the note in book section 10.2.3). Bar-shaped suits most cases; choose parabolic for very crisp, sharp lines and Gaussian for blurry ones.</translation>
        </message>
        <message>
            <source>只在这个框内找（按 scRect 规则取整到像素）；不跟随上游基准（BV 的搜索框是绝对坐标）</source>
            <translation>Search only inside this box (rounded to pixels by the scRect rule); does not follow an upstream base (BV's search box is in absolute coordinates)</translation>
        </message>
        <message>
            <source>只在这个框内搜索。判据是**实例中心**落在框内，轮廓可以探出框外；框要比零件可能出现的范围留余量</source>
            <translation>Search only inside this box. The criterion is that the **instance center** lies inside the box; the contour may extend beyond it. Make the box larger than the range where the part can appear.</translation>
        </message>
        <message>
            <source>只在这个框内搜索。判据是**模板中心**落在框内，模板可以探出框外；框要比零件可能出现的范围留余量</source>
            <translation>Search only inside this box. The criterion is that the **template center** lies inside the box; the template may extend beyond it. Make the box larger than the range where the part can appear.</translation>
        </message>
        <message>
            <source>只在需要高度场时才起作用。泊松最稳；两个循环法更快，但对边界处的高度会有环绕假设造成的偏差。只看反照率时这一项无所谓</source>
            <translation>Only matters when a height field is needed. Poisson is the most stable; the two cyclic methods are faster but bias the heights near the border because of their wrap-around assumption. Irrelevant if you only need the albedo.</translation>
        </message>
        <message>
            <source>只对几何方式有效；第二点随动不乘尺度</source>
            <translation>Geometry mode only; the second point follows without scaling</translation>
        </message>
        <message>
            <source>只对彩色图起作用（黑白图原样用）：灰度 = ⌊(R+2G+B)/4⌋，或单取一个通道。训练与搜索用同一种</source>
            <translation>Only affects color images (monochrome images are used as is): gray = ⌊(R+2G+B)/4⌋, or a single channel. Training and search use the same choice</translation>
        </message>
        <message>
            <source>只收 2 个点：按两侧 Mark 距离差沿产品角平移（BV 八字）</source>
            <translation>Accepts only 2 points: translates along the product angle based on the difference in Mark spacing (BV eight-shape)</translation>
        </message>
        <message>
            <source>只收单值</source>
            <translation>Single value only</translation>
        </message>
        <message>
            <source>只要反照率（最常用）</source>
            <translation>Albedo only (most common)</translation>
        </message>
        <message>
            <source>只要梯度/法线</source>
            <translation>Gradient/normals only</translation>
        </message>
        <message>
            <source>只要高度场</source>
            <translation>Height field only</translation>
        </message>
        <message>
            <source>右字段</source>
            <translation>Right field</translation>
        </message>
        <message>
            <source>各向同性</source>
            <translation>Isotropic</translation>
        </message>
        <message>
            <source>各向异性</source>
            <translation>Anisotropic</translation>
        </message>
        <message>
            <source>各向异性上限</source>
            <translation>Max anisometry</translation>
        </message>
        <message>
            <source>各斑列</source>
            <translation>Blob columns</translation>
        </message>
        <message>
            <source>各斑行</source>
            <translation>Blob rows</translation>
        </message>
        <message>
            <source>各斑行 / 列 / 面积三个列表的次序。先行后列：按行排好后，与上一个斑的行差不超过中位斑高一半的算同一行（一行斜着也连得起来）、行内从左到右；先列后行同理按中位斑宽。列表最多 5000 项（排序后取前 5000），个数照报全数</source>
            <translation>Order of the three per-blob lists (rows / columns / areas). Row then column: after sorting by row, a blob whose row differs from the previous one by at most half the median blob height stays in the same row (a slanted row still holds together), left to right within a row; column then row likewise by median blob width. At most 5000 entries (first 5000 after sorting); the count still reports all</translation>
        </message>
        <message>
            <source>各斑面积</source>
            <translation>Blob areas</translation>
        </message>
        <message>
            <source>各条中心列</source>
            <translation>Center column per scratch</translation>
        </message>
        <message>
            <source>各条中心行</source>
            <translation>Center row per scratch</translation>
        </message>
        <message>
            <source>各条平均宽</source>
            <translation>Mean width per scratch</translation>
        </message>
        <message>
            <source>各条平均线宽的最大值；「量线宽」关着时恒 NaN，挂了上限会判 NG——要判宽度就把它打开</source>
            <translation>The largest of the per-scratch mean line widths; always NaN while "Measure line width" is off, so an upper limit on it will judge NG — turn it on if you need to judge width.</translation>
        </message>
        <message>
            <source>各条长度</source>
            <translation>Length per scratch</translation>
        </message>
        <message>
            <source>各格分数</source>
            <translation>Cell scores</translation>
        </message>
        <message>
            <source>各格占比</source>
            <translation>Cell ratios</translation>
        </message>
        <message>
            <source>各格颜色</source>
            <translation>Cell colors</translation>
        </message>
        <message>
            <source>各点偏离</source>
            <translation>Point deviations</translation>
        </message>
        <message>
            <source>各点边位置</source>
            <translation>Point edge positions</translation>
        </message>
        <message>
            <source>各点边列</source>
            <translation>Edge column per caliper</translation>
        </message>
        <message>
            <source>各点边行</source>
            <translation>Edge row per caliper</translation>
        </message>
        <message>
            <source>各点量测值</source>
            <translation>Measured value per caliper</translation>
        </message>
        <message>
            <source>各穴有料</source>
            <translation>Filled per cavity</translation>
        </message>
        <message>
            <source>各类面积</source>
            <translation>Class areas</translation>
        </message>
        <message>
            <source>合成清晰图</source>
            <translation>All-in-focus image</translation>
        </message>
        <message>
            <source>合格类别</source>
            <translation>Pass classes</translation>
        </message>
        <message>
            <source>合理范围 D</source>
            <translation>Plausible range D</translation>
        </message>
        <message>
            <source>合理范围 XY</source>
            <translation>Plausible range XY</translation>
        </message>
        <message>
            <source>同一台相机的目标标定照抄对象标定（目标与对象的 Mark 在同一高度时开着；不在同一高度要另标目标）</source>
            <translation>The target calibration of a camera is copied from its object calibration (keep on when the target and object Marks are at the same height; otherwise calibrate the target separately)</translation>
        </message>
        <message>
            <source>同心度</source>
            <translation>Concentricity</translation>
        </message>
        <message>
            <source>同行间隔</source>
            <translation>Same-row gap</translation>
        </message>
        <message>
            <source>后处理</source>
            <translation>Post-Processing</translation>
        </message>
        <message>
            <source>含义同「方差倍数」，只管比标准件暗的方向。调大 = 对暗缺陷更宽容</source>
            <translation>Same meaning as "Variance factor", but only for the direction darker than the golden sample. Larger = more tolerant of dark defects.</translation>
        </message>
        <message>
            <source>含义同「绝对阈值」（噪声地板），只管比标准件暗的方向</source>
            <translation>Same meaning as "Absolute threshold" (the noise floor), but only for the direction darker than the golden sample.</translation>
        </message>
        <message>
            <source>命令步长</source>
            <translation>Command steps</translation>
        </message>
        <message>
            <source>品种</source>
            <translation>Product</translation>
        </message>
        <message>
            <source>品种模板</source>
            <translation>Product templates</translation>
        </message>
        <message>
            <source>噪声估计窗口</source>
            <translation>Noise estimation window</translation>
        </message>
        <message>
            <source>噪声扩展</source>
            <translation>Noise augmentation</translation>
        </message>
        <message>
            <source>四向平均</source>
            <translation>Average of 4 directions</translation>
        </message>
        <message>
            <source>四条边**合计**的扇区数，HALCON 按边长比例分配；缺省 30 相当于每条边 7–8 个</source>
            <translation>Total number of measure regions over **all four sides combined**; HALCON distributes them in proportion to side length. The default 30 is about 7–8 per side.</translation>
        </message>
        <message>
            <source>四点透视</source>
            <translation>Four-Point Perspective</translation>
        </message>
        <message>
            <source>四点透视（拉正）</source>
            <translation>Four-point perspective (straighten)</translation>
        </message>
        <message>
            <source>固定后同参数复算结果逐位一致；填 0 用当前时间做种，结果不可复现</source>
            <translation>Once fixed, rerunning with the same parameters gives bit-identical results; 0 seeds from the current time, so results are not reproducible.</translation>
        </message>
        <message>
            <source>固定点</source>
            <translation>Fixed point</translation>
        </message>
        <message>
            <source>固定点模式</source>
            <translation>Fixed-point mode</translation>
        </message>
        <message>
            <source>固定阈值</source>
            <translation>Fixed threshold</translation>
        </message>
        <message>
            <source>固定：最快，光照稳定时首选；大津法：直方图双峰时自动取谷底，整体明暗变化能扛；动态：与局部均值比，照明不均/渐变背景用它；灰度区间：只要 [下限, 上限] 之间那一档</source>
            <translation>Fixed: fastest, first choice under stable lighting; Otsu: automatically picks the valley of a bimodal histogram and copes with overall brightness changes; Dynamic: compares with the local mean, for uneven lighting or gradient backgrounds; Gray range: keeps only the band between [lower, upper].</translation>
        </message>
        <message>
            <source>图上写颜色名</source>
            <translation>Show color names on the image</translation>
        </message>
        <message>
            <source>图像</source>
            <translation>Image</translation>
        </message>
        <message>
            <source>图像 A</source>
            <translation>Image A</translation>
        </message>
        <message>
            <source>图像 B</source>
            <translation>Image B</translation>
        </message>
        <message>
            <source>图像中心</source>
            <translation>Image center</translation>
        </message>
        <message>
            <source>图像中心 = 当前图的 (⌊宽/2⌋, ⌊高/2⌋)；任意点 = 参考点</source>
            <translation>Image center = (⌊width/2⌋, ⌊height/2⌋) of the current image; Any point = the reference point</translation>
        </message>
        <message>
            <source>图像变换</source>
            <translation>Image Transform</translation>
        </message>
        <message>
            <source>图像文件 (*.bmp *.png *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)</source>
            <translation>Image files (*.bmp *.png *.jpg *.jpeg *.tif *.tiff);;All files (*)</translation>
        </message>
        <message>
            <source>图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)</source>
            <translation>Image files (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;All files (*)</translation>
        </message>
        <message>
            <source>图像旋转</source>
            <translation>Image rotation</translation>
        </message>
        <message>
            <source>图像来源</source>
            <translation>Source</translation>
        </message>
        <message>
            <source>图像源</source>
            <translation>Image Source</translation>
        </message>
        <message>
            <source>图像运算</source>
            <translation>Image Math</translation>
        </message>
        <message>
            <source>图像镜像</source>
            <translation>Image mirroring</translation>
        </message>
        <message>
            <source>图宽</source>
            <translation>Image width</translation>
        </message>
        <message>
            <source>图片文件夹</source>
            <translation>Image folder</translation>
        </message>
        <message>
            <source>图片路径</source>
            <translation>Image path</translation>
        </message>
        <message>
            <source>图高</source>
            <translation>Image height</translation>
        </message>
        <message>
            <source>圆</source>
            <translation>Circle</translation>
        </message>
        <message>
            <source>圆/椭圆·geometric 非稳健</source>
            <translation>Circle/ellipse · geometric (non-robust)</translation>
        </message>
        <message>
            <source>圆/椭圆·geotukey 稳健</source>
            <translation>Circle/ellipse · geotukey (robust)</translation>
        </message>
        <message>
            <source>圆·algebraic 非稳健</source>
            <translation>Circle · algebraic (non-robust)</translation>
        </message>
        <message>
            <source>圆·atukey 稳健</source>
            <translation>Circle · atukey (robust)</translation>
        </message>
        <message>
            <source>圆区域</source>
            <translation>Circle region</translation>
        </message>
        <message>
            <source>圆度</source>
            <translation>Roundness</translation>
        </message>
        <message>
            <source>圆度上限</source>
            <translation>Max roundness</translation>
        </message>
        <message>
            <source>圆度下限</source>
            <translation>Min circularity</translation>
        </message>
        <message>
            <source>圆度比</source>
            <translation>Axis ratio</translation>
        </message>
        <message>
            <source>圆度比上限</source>
            <translation>Max axis ratio</translation>
        </message>
        <message>
            <source>圆度比下限</source>
            <translation>Min axis ratio</translation>
        </message>
        <message>
            <source>圆弧</source>
            <translation>Arc</translation>
        </message>
        <message>
            <source>圆心列</source>
            <translation>Center column</translation>
        </message>
        <message>
            <source>圆心行</source>
            <translation>Center row</translation>
        </message>
        <message>
            <source>圆环展开</source>
            <translation>Polar Unwrap</translation>
        </message>
        <message>
            <source>圆盘结构元。**比它小的**亮（顶帽）/暗（底帽）细节被留下，比它大的被当背景去掉——取「要找的缺陷最大尺寸」再放大一点</source>
            <translation>Disk structuring element. Bright (top-hat) / dark (bottom-hat) details **smaller than it** are kept, larger ones are removed as background — use the largest defect size you are looking for, plus a little.</translation>
        </message>
        <message>
            <source>圆直径（精确）</source>
            <translation>Circle diameter (exact)</translation>
        </message>
        <message>
            <source>圆：至少 3 个点（孔位分布圆 PCD）；直线：至少 2 个点（多点定基准边）</source>
            <translation>Circle: at least 3 points (pitch circle diameter); line: at least 2 points (datum edge from several points)</translation>
        </message>
        <message>
            <source>在参考图上画不该出现东西的区域；找到的实例若此处有杂波则按 maxClutter 剔除</source>
            <translation>Draw the region on the reference image where nothing should appear; found instances with clutter there are rejected according to maxClutter.</translation>
        </message>
        <message>
            <source>在参考图上画要忽略的区域（可累加多个图形）</source>
            <translation>Draw the regions to ignore on the reference image (multiple shapes can be added).</translation>
        </message>
        <message>
            <source>在当前图坐标里把基准原点再挪一点；示教之后微调用</source>
            <translation>Shifts the base origin a little in current-image coordinates; for fine-tuning after teaching.</translation>
        </message>
        <message>
            <source>在当前角上再加这么多度，基准绕当前点多转这个角（两点 + 校正尺度时同样生效）。单点来源不校正旋转，这一项不起作用</source>
            <translation>Adds this many degrees to the current angle, so the base rotates that much more about the current point (also applies to two points with scale correction). Single-point source does not correct rotation, so this has no effect there.</translation>
        </message>
        <message>
            <source>在训练图上画要忽略的区域（BV 的「设置掩模」），画完点编辑条上的「完成」保存并重训</source>
            <translation>Draw the area to ignore on the training image (BV "Set mask"); click "Done" on the edit bar to save and retrain</translation>
        </message>
        <message>
            <source>均值</source>
            <translation>Mean</translation>
        </message>
        <message>
            <source>均值上限</source>
            <translation>Mean max</translation>
        </message>
        <message>
            <source>均值下限</source>
            <translation>Mean min</translation>
        </message>
        <message>
            <source>均值最快但最糊边；中值专治椒盐/孤立坏点、保边好；高斯折中，是测量前最常用的一档。注意去噪会让边缘变缓，卡尺的平滑 σ 要相应下调，别两处重复平滑</source>
            <translation>Mean is fastest but blurs edges the most; median is the cure for salt-and-pepper noise and isolated bad pixels and preserves edges; Gaussian is the compromise and the most common choice before measurement. Note that denoising softens edges, so lower the caliper smoothing σ accordingly — do not smooth twice.</translation>
        </message>
        <message>
            <source>均匀性</source>
            <translation>Homogeneity</translation>
        </message>
        <message>
            <source>均匀性下限</source>
            <translation>Min homogeneity</translation>
        </message>
        <message>
            <source>均匀排开的卡尺数。个数直接决定耗时，也决定「均匀性」这个结论的分辨力——只布 3 个量不出中间的局部缩颈</source>
            <translation>Number of evenly spaced calipers. The count directly determines the time cost, and also the resolution of the "uniformity" conclusion — with only 3 you cannot catch a local neck in the middle.</translation>
        </message>
        <message>
            <source>坐标排序</source>
            <translation>Coordinate sort</translation>
        </message>
        <message>
            <source>坐标系</source>
            <translation>Coordinate system</translation>
        </message>
        <message>
            <source>垂直度</source>
            <translation>Perpendicularity</translation>
        </message>
        <message>
            <source>垂直（上下）</source>
            <translation>Vertical (top-bottom)</translation>
        </message>
        <message>
            <source>垂线</source>
            <translation>Perpendicular line</translation>
        </message>
        <message>
            <source>垂距</source>
            <translation>Perpendicular distance</translation>
        </message>
        <message>
            <source>基准</source>
            <translation>Base</translation>
        </message>
        <message>
            <source>基准坐标系</source>
            <translation>Base frame</translation>
        </message>
        <message>
            <source>基准来源</source>
            <translation>Base source</translation>
        </message>
        <message>
            <source>基准轴位 D</source>
            <translation>Base axis D</translation>
        </message>
        <message>
            <source>基准轴位 X</source>
            <translation>Base axis X</translation>
        </message>
        <message>
            <source>基准轴位 Y</source>
            <translation>Base axis Y</translation>
        </message>
        <message>
            <source>增强</source>
            <translation>Enhance</translation>
        </message>
        <message>
            <source>增强图</source>
            <translation>Enhanced image</translation>
        </message>
        <message>
            <source>增强方式</source>
            <translation>Enhancement method</translation>
        </message>
        <message>
            <source>增益</source>
            <translation>Gain</translation>
        </message>
        <message>
            <source>增益 / 偏移</source>
            <translation>Gain / offset</translation>
        </message>
        <message>
            <source>增量 D</source>
            <translation>Increment D</translation>
        </message>
        <message>
            <source>增量 X</source>
            <translation>Increment X</translation>
        </message>
        <message>
            <source>增量 Y</source>
            <translation>Increment Y</translation>
        </message>
        <message>
            <source>处理方式</source>
            <translation>Operation</translation>
        </message>
        <message>
            <source>复检</source>
            <translation>Recheck</translation>
        </message>
        <message>
            <source>复检拍对象的等图超时</source>
            <translation>Timeout waiting for the object image during recheck</translation>
        </message>
        <message>
            <source>复检残差 X / Y 超过它这一件不进滤波（没放好 / 认错了，不是系统偏差）</source>
            <translation>A part whose recheck residual X / Y exceeds this is not fed to the filter (misplaced or misdetected, not a systematic offset)</translation>
        </message>
        <message>
            <source>复检残差角度超过它这一件不进滤波</source>
            <translation>A part whose recheck residual angle exceeds this is not fed to the filter</translation>
        </message>
        <message>
            <source>外</source>
            <translation>Out</translation>
        </message>
        <message>
            <source>外半径</source>
            <translation>Outer radius</translation>
        </message>
        <message>
            <source>多个结果按坐标排序（不开 = 按分数从高到低）；排序决定谁是第 1 个</source>
            <translation>Sort multiple results by coordinates (off = by score, high to low); the sort decides which one is first</translation>
        </message>
        <message>
            <source>多亮的边才算数（HALCON MeasureThreshold）。调低更灵敏，但也更慢——它决定每条射线上有多少候选边缘点，纹理/过曝件上定低会既慢又被纹理带偏（20 MP 实测：20 → 19 ms，40 → 0.65 ms）。干净件用缺省 20，纹理件先往上调</source>
            <translation>How strong an edge must be to count (HALCON MeasureThreshold). Lower is more sensitive but also slower — it decides how many candidate edge points each ray yields; set low on textured/overexposed parts it is both slow and misled by the texture (measured on 20 MP: 20 → 19 ms, 40 → 0.65 ms). Use the default 20 for clean parts; for textured parts, raise it first.</translation>
        </message>
        <message>
            <source>多值取法</source>
            <translation>Multi-value mode</translation>
        </message>
        <message>
            <source>多帧采集工位：取这一组里的第几帧（0 起，-1 = 整组多通道）；普通工位保持 0</source>
            <translation>Multi-frame acquisition stations: which frame of the group to take (0-based, -1 = the whole group as multichannel); keep 0 for normal stations.</translation>
        </message>
        <message>
            <source>多模板</source>
            <translation>Multi-Template</translation>
        </message>
        <message>
            <source>多模板：JSON 数组，每项 {name, on, refImage, modelRoi, maskFile, clutterFile}。留空 = 只用上面那一套（单模板）。名字必须非空且互不相同——HALCON 靠它把找到的实例归回是哪个模板匹到的</source>
            <translation>Multi-template: a JSON array, each item {name, on, refImage, modelRoi, maskFile, clutterFile}. Empty = use only the single set above (single template). Names must be non-empty and unique — HALCON uses them to tell which template matched each found instance.</translation>
        </message>
        <message>
            <source>多相机工位：读哪台相机的图（工位相机之一）；空 = 工位第一台。单相机工位留空</source>
            <translation>Multi-camera station: which camera's image to read (one of the station cameras); empty = the station's first camera. Leave empty on a single-camera station</translation>
        </message>
        <message>
            <source>多码制清单</source>
            <translation>Symbology list</translation>
        </message>
        <message>
            <source>多类型清单</source>
            <translation>Code type list</translation>
        </message>
        <message>
            <source>多通道相机图转单通道灰度；S1 的四个算子都只吃灰度</source>
            <translation>Converts multichannel camera images to single-channel grayscale; all four S1 tools accept grayscale only.</translation>
        </message>
        <message>
            <source>大津法（自动）</source>
            <translation>Otsu (auto)</translation>
        </message>
        <message>
            <source>天顶角（逗号分隔，度）</source>
            <translation>Zenith angles (comma-separated, °)</translation>
        </message>
        <message>
            <source>夹角</source>
            <translation>Angle</translation>
        </message>
        <message>
            <source>夹角参考</source>
            <translation>Reference angle</translation>
        </message>
        <message>
            <source>夹角容差</source>
            <translation>Angle tolerance</translation>
        </message>
        <message>
            <source>姊妹项目 QuartzDeepLearningTool 导出的**交付包目录**（里面有 manifest.json 与 model.hdl）。预处理、类别名、异常阈值全在包里，节点上不重复填；换模型 = 换目录。相对路径按配方目录解</source>
            <translation>The **delivery package folder** exported by QuartzDeepLearningTool (it contains manifest.json and model.hdl). Preprocessing, class names and the anomaly threshold all come from the package and are not repeated on the node; changing the model = changing the folder. Relative paths are resolved against the recipe folder</translation>
        </message>
        <message>
            <source>字与底的最小灰度差，**0 = 不下发**，交给 find_text 自己定。背景有渐变或反光时调大，能把「亮一点的底」挡在字符之外</source>
            <translation>Minimum gray-level difference between characters and background; **0 = not passed**, leaving it to find_text. Raise it when the background has gradients or glare, to keep a "slightly brighter background" out of the characters.</translation>
        </message>
        <message>
            <source>字体</source>
            <translation>Font</translation>
        </message>
        <message>
            <source>字序</source>
            <translation>Word order</translation>
        </message>
        <message>
            <source>字模 (*.hobj);;所有文件 (*)</source>
            <translation>Glyph templates (*.hobj);;All files (*)</translation>
        </message>
        <message>
            <source>字模字数</source>
            <translation>Template char count</translation>
        </message>
        <message>
            <source>字模差异</source>
            <translation>Template difference</translation>
        </message>
        <message>
            <source>字模差异上限</source>
            <translation>Max template difference</translation>
        </message>
        <message>
            <source>字模数</source>
            <translation>Templates</translation>
        </message>
        <message>
            <source>字模文件</source>
            <translation>Template file</translation>
        </message>
        <message>
            <source>字模比对</source>
            <translation>Template verification (OCV)</translation>
        </message>
        <message>
            <source>字模灰度容差</source>
            <translation>Template gray tolerance</translation>
        </message>
        <message>
            <source>字段缺失时</source>
            <translation>When field is missing</translation>
        </message>
        <message>
            <source>字符数</source>
            <translation>Character count</translation>
        </message>
        <message>
            <source>字符数上限</source>
            <translation>Max character count</translation>
        </message>
        <message>
            <source>字符数下限</source>
            <translation>Min character count</translation>
        </message>
        <message>
            <source>字符最大宽</source>
            <translation>Max char width</translation>
        </message>
        <message>
            <source>字符最大高</source>
            <translation>Max char height</translation>
        </message>
        <message>
            <source>字符最小宽</source>
            <translation>Min char width</translation>
        </message>
        <message>
            <source>字符最小高</source>
            <translation>Min char height</translation>
        </message>
        <message>
            <source>字符极性</source>
            <translation>Character polarity</translation>
        </message>
        <message>
            <source>字符正则</source>
            <translation>Text regex</translation>
        </message>
        <message>
            <source>字符比对</source>
            <translation>Text match</translation>
        </message>
        <message>
            <source>字节数</source>
            <translation>Byte count</translation>
        </message>
        <message>
            <source>存标定</source>
            <translation>Save Calibration</translation>
        </message>
        <message>
            <source>完成训练计数</source>
            <translation>Finish training counter</translation>
        </message>
        <message>
            <source>定位</source>
            <translation>Locate</translation>
        </message>
        <message>
            <source>定位图宽</source>
            <translation>Locating image width</translation>
        </message>
        <message>
            <source>定位图高</source>
            <translation>Locating image height</translation>
        </message>
        <message>
            <source>实轴 1 增量</source>
            <translation>Real axis 1 increment</translation>
        </message>
        <message>
            <source>实轴 1 目标</source>
            <translation>Real axis 1 target</translation>
        </message>
        <message>
            <source>实轴 2 增量</source>
            <translation>Real axis 2 increment</translation>
        </message>
        <message>
            <source>实轴 2 目标</source>
            <translation>Real axis 2 target</translation>
        </message>
        <message>
            <source>实轴 3 增量</source>
            <translation>Real axis 3 increment</translation>
        </message>
        <message>
            <source>实轴 3 目标</source>
            <translation>Real axis 3 target</translation>
        </message>
        <message>
            <source>实轴 4 增量</source>
            <translation>Real axis 4 increment</translation>
        </message>
        <message>
            <source>实轴 4 目标</source>
            <translation>Real axis 4 target</translation>
        </message>
        <message>
            <source>实轴名</source>
            <translation>Real axis names</translation>
        </message>
        <message>
            <source>实轴根数</source>
            <translation>Real axis count</translation>
        </message>
        <message>
            <source>实际用了几层</source>
            <translation>Layers used</translation>
        </message>
        <message>
            <source>实际用了几张图</source>
            <translation>Images used</translation>
        </message>
        <message>
            <source>实际阈值</source>
            <translation>Threshold used</translation>
        </message>
        <message>
            <source>容差 = max(灰度容差, 倍数 × 字模在该处的边缘强度)：笔画边上自动放宽（半个像素的挪动在边上改的灰度都在容差里），平处不放。边上误报多就调大；要查细笔画（≤ 3 px）的缺笔就别调太大</source>
            <translation>Tolerance = max(gray tolerance, factor × the template's edge strength there): it widens automatically on stroke edges (the gray change from a half-pixel shift stays within it) and not on flat areas. Raise it if edges give false alarms; keep it low if missing parts of thin strokes (≤ 3 px) must be caught</translation>
        </message>
        <message>
            <source>容差 D</source>
            <translation>Tolerance D</translation>
        </message>
        <message>
            <source>容差 X</source>
            <translation>Tolerance X</translation>
        </message>
        <message>
            <source>容差 Y</source>
            <translation>Tolerance Y</translation>
        </message>
        <message>
            <source>宽度</source>
            <translation>Width</translation>
        </message>
        <message>
            <source>对**每一个**卡尺的读数生效：最小的那个低于它就判 NG</source>
            <translation>Applies to **every** caliper reading: if the smallest one is below it, the result is NG.</translation>
        </message>
        <message>
            <source>对交点与五项构造（中点/两点构线/垂线/平行线/角平分线）无效——它们没有标量，判定只看构造是否成功</source>
            <translation>Has no effect on intersection and the five constructions (midpoint / line through two points / perpendicular line / parallel line / angle bisector) — they have no scalar, so the verdict only checks whether the construction succeeded.</translation>
        </message>
        <message>
            <source>对位引擎每拍下发：0..4 = 在同一帧上从这个模板起逐个试、首个成功即停（模板 0 恒参与）；−1 = 不走区间，按「候补模板」只用一个；−2 = 待命（这一拍请求的是同一工位的另一个定位节点，本节点不搜）</source>
            <translation>Sent by the alignment engine per shot: 0..4 = try the templates one by one on the same frame starting from this one, stop at the first success (template 0 always takes part); −1 = no range, use only the template chosen by "Candidate template"; −2 = idle (this shot asks for another locating node of the same station; this node does not search)</translation>
        </message>
        <message>
            <source>对位求解</source>
            <translation>Alignment Solve</translation>
        </message>
        <message>
            <source>对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号按分数排，同一位置每件可能换号</source>
            <translation>For each instance found, runs the downstream tools that follow the position of this node (Caliper, Find Circle…) once each, each at its own position; results are listed per instance (#1, #2…). When on: Judge rules that read per-instance results must set "Multi-value mode"; PLC Write / Send Result cannot read per-instance fields directly (read the Judge instead); cycle time roughly multiplies by the count; numbering is by score, so the same position may get a different number on each part.</translation>
        </message>
        <message>
            <source>对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号跟「结果顺序」走，要对得上位置请按行或按列排</source>
            <translation>For each instance found, runs the downstream tools that follow the position of this node (Caliper, Find Circle…) once each, each at its own position; results are listed per instance (#1, #2…). When on: Judge rules that read per-instance results must set "Multi-value mode"; PLC Write / Send Result cannot read per-instance fields directly (read the Judge instead); cycle time roughly multiplies by the count; numbering follows "Result order" — sort by row or column if numbers must match positions.</translation>
        </message>
        <message>
            <source>对比度</source>
            <translation>Contrast</translation>
        </message>
        <message>
            <source>对比度 = (高百分位 − 低百分位) ÷ 均值。取 5 而不是 0，是为了不让几个坏点或一粒反光决定整幅的对比度读数</source>
            <translation>Contrast = (high percentile - low percentile) ÷ mean. Using 5 rather than 0 keeps a few bad pixels or a single glint from deciding the contrast reading of the whole image.</translation>
        </message>
        <message>
            <source>对比度上限</source>
            <translation>Max contrast</translation>
        </message>
        <message>
            <source>对比度下限</source>
            <translation>Min contrast</translation>
        </message>
        <message>
            <source>对比度容差</source>
            <translation>Contrast tolerance</translation>
        </message>
        <message>
            <source>对比度百分位</source>
            <translation>Contrast percentile</translation>
        </message>
        <message>
            <source>对比度阈值</source>
            <translation>Contrast threshold</translation>
        </message>
        <message>
            <source>对比度（低阈）</source>
            <translation>Contrast (low threshold)</translation>
        </message>
        <message>
            <source>对角</source>
            <translation>Diagonal</translation>
        </message>
        <message>
            <source>对角 2</source>
            <translation>Diagonal 2</translation>
        </message>
        <message>
            <source>对角模式</source>
            <translation>Diagonal mode</translation>
        </message>
        <message>
            <source>对角补偿叠加尺寸差平移</source>
            <translation>Diagonal compensation also adds a translation from the size difference</translation>
        </message>
        <message>
            <source>对角补偿叠尺寸差时用</source>
            <translation>Used when diagonal compensation adds the size difference</translation>
        </message>
        <message>
            <source>对角补偿用</source>
            <translation>Used by diagonal compensation</translation>
        </message>
        <message>
            <source>对角补偿的对角线取法</source>
            <translation>Which diagonal the diagonal compensation uses</translation>
        </message>
        <message>
            <source>对象</source>
            <translation>Object</translation>
        </message>
        <message>
            <source>对象 X</source>
            <translation>Object X</translation>
        </message>
        <message>
            <source>对象 Y</source>
            <translation>Object Y</translation>
        </message>
        <message>
            <source>对象宽</source>
            <translation>Object width</translation>
        </message>
        <message>
            <source>对象角</source>
            <translation>Object angle</translation>
        </message>
        <message>
            <source>对象长</source>
            <translation>Object length</translation>
        </message>
        <message>
            <source>射影（8）</source>
            <translation>Projective (8)</translation>
        </message>
        <message>
            <source>局部变化越小越高</source>
            <translation>Higher when local variation is smaller.</translation>
        </message>
        <message>
            <source>局部形变</source>
            <translation>Local deformation</translation>
        </message>
        <message>
            <source>局部最清晰</source>
            <translation>Locally sharpest</translation>
        </message>
        <message>
            <source>展开带的内边界。输出图的**第一行**对应它</source>
            <translation>Inner boundary of the unwrap band. The **first row** of the output image corresponds to it.</translation>
        </message>
        <message>
            <source>展开带的外边界。输出图的**最后一行**对应它；要留出余量把目标整个罩住</source>
            <translation>Outer boundary of the unwrap band. The **last row** of the output image corresponds to it; leave a margin so the target is fully covered.</translation>
        </message>
        <message>
            <source>工业 数字+大写</source>
            <translation>Industrial digits + uppercase</translation>
        </message>
        <message>
            <source>工具类型</source>
            <translation>Tool type</translation>
        </message>
        <message>
            <source>左右翻转</source>
            <translation>Flip left-right</translation>
        </message>
        <message>
            <source>左右（第二张在右）</source>
            <translation>Horizontal (second image to the right)</translation>
        </message>
        <message>
            <source>左字段</source>
            <translation>Left field</translation>
        </message>
        <message>
            <source>左字段有多个值（一图多件的「分数（全部）」、卡尺阵列的各点值……）时怎么比：每个都在限内——任一个超限就不合格，值写最差的那一个；取最小 / 取最大——拿那一个比上下限。有没量到的（NaN）或一个值都没有，直接判不合格。看趋势、做 SPC 用取最小、取最大各一条（每个都在限内的「最差那个」会在上下两侧跳）</source>
            <translation>How to compare when the left field has several values ("Score (all)" with multiple parts per image, the per-point values of a Caliper Array…): All within limits — NG if any one is out of limits, and the worst one is written as the value; Take min / Take max — that one is compared against the limits. A value that was not measured (NaN), or no value at all, is judged NG right away. For trends and SPC, use one rule with Take min and one with Take max (the "worst one" of All within limits jumps between the upper and lower sides)</translation>
        </message>
        <message>
            <source>差值（左−右）</source>
            <translation>Difference (left − right)</translation>
        </message>
        <message>
            <source>差分带通里**宽**的那个高斯（书 16.5 用 30）：比它大的东西（渐变照明、整体明暗）被压掉。**必须大于低通 σ**，否则带通是空的</source>
            <translation>The **wide** Gaussian of the DoG band-pass (book §16.5 uses 30): anything larger than it (gradient lighting, overall brightness) is suppressed. **Must be greater than the low-pass σ**, otherwise the band-pass is empty</translation>
        </message>
        <message>
            <source>差分模型 (*.vam);;所有文件 (*)</source>
            <translation>Variation model (*.vam);;All files (*)</translation>
        </message>
        <message>
            <source>差分比对</source>
            <translation>Variation Compare</translation>
        </message>
        <message>
            <source>差分比对是**逐像素**比，来料偏一点就满屏差异，所以缺省按基准把图摆正再比。**上游已经串了几何校正（摆正）时必须关掉它**，否则会校正两次——那是本节点最容易配错的地方，而且配错的表现（整幅偏移导致的假差异）看上去很像「零件真的不一样」。训练与比对必须用同一个设置</source>
            <translation>Variation Compare compares **pixel by pixel**, so an incoming part that is slightly offset produces differences all over the image; by default the image is therefore aligned by the base before comparing. **It must be turned off when Rectify (align) is already chained upstream**, otherwise the correction is applied twice — this is the easiest thing to misconfigure in this node, and the symptom (false differences caused by a whole-image shift) looks very much like "the part really is different". Training and comparison must use the same setting</translation>
        </message>
        <message>
            <source>差异个数</source>
            <translation>Difference count</translation>
        </message>
        <message>
            <source>差异个数上限</source>
            <translation>Max difference count</translation>
        </message>
        <message>
            <source>差异占比</source>
            <translation>Difference ratio</translation>
        </message>
        <message>
            <source>差异占比上限</source>
            <translation>Max difference ratio</translation>
        </message>
        <message>
            <source>差异总面积</source>
            <translation>Total difference area</translation>
        </message>
        <message>
            <source>差异总面积 ÷ 图幅面积</source>
            <translation>Total difference area ÷ image area</translation>
        </message>
        <message>
            <source>差异总面积上限</source>
            <translation>Max total difference area</translation>
        </message>
        <message>
            <source>差异面积上限</source>
            <translation>Max difference area</translation>
        </message>
        <message>
            <source>差异面积下限</source>
            <translation>Min difference area</translation>
        </message>
        <message>
            <source>已存</source>
            <translation>Saved</translation>
        </message>
        <message>
            <source>已攒帧数</source>
            <translation>Frames accumulated</translation>
        </message>
        <message>
            <source>已教的颜色</source>
            <translation>Taught colors</translation>
        </message>
        <message>
            <source>已训练品种上限</source>
            <translation>Trained product limit</translation>
        </message>
        <message>
            <source>带通 σ 大</source>
            <translation>Band-pass large σ</translation>
        </message>
        <message>
            <source>带通峰值的位置，0–1 之间（1 = 奈奎斯特）。**留下的是这一档尺度的东西**：把它对准**缺陷**的尺度，比缺陷细得多的周期纹理（网纹、点阵）就被压掉了，比缺陷大得多的照明渐变也一并压掉。书 16.4 用 0.2。调时看输出图：纹理消失而缺陷还在就对了</source>
            <translation>Position of the band-pass peak, between 0 and 1 (1 = Nyquist). **What remains is structure at this scale**: aim it at the scale of the **defect**, and periodic textures much finer than the defect (mesh, dot patterns) are suppressed, as are lighting gradients much larger than the defect. Book §16.4 uses 0.2. Tune while watching the output image: it is right when the texture disappears and the defect remains</translation>
        </message>
        <message>
            <source>带通（抗噪，推荐）</source>
            <translation>Band-pass (noise-robust, recommended)</translation>
        </message>
        <message>
            <source>帧平均张数</source>
            <translation>Frames to average</translation>
        </message>
        <message>
            <source>帧序号</source>
            <translation>Frame index</translation>
        </message>
        <message>
            <source>帧率</source>
            <translation>Frame rate</translation>
        </message>
        <message>
            <source>幅值和下限</source>
            <translation>Min amplitude sum</translation>
        </message>
        <message>
            <source>幅值达到它才算一个边缘像素。只影响下面的边缘点数/占比读数与二值输出，不影响 Canny 内部怎么连边</source>
            <translation>A pixel counts as an edge pixel only when its amplitude reaches this value. It only affects the edge point count / ratio readings below and the binary output, not how Canny links edges internally</translation>
        </message>
        <message>
            <source>平台偏差 D</source>
            <translation>Platform deviation D</translation>
        </message>
        <message>
            <source>平台偏差 D（原始）</source>
            <translation>Platform deviation D (raw)</translation>
        </message>
        <message>
            <source>平台偏差 X</source>
            <translation>Platform deviation X</translation>
        </message>
        <message>
            <source>平台偏差 X（原始）</source>
            <translation>Platform deviation X (raw)</translation>
        </message>
        <message>
            <source>平台偏差 Y</source>
            <translation>Platform deviation Y</translation>
        </message>
        <message>
            <source>平台偏差 Y（原始）</source>
            <translation>Platform deviation Y (raw)</translation>
        </message>
        <message>
            <source>平台坐标系</source>
            <translation>Platform coordinates</translation>
        </message>
        <message>
            <source>平均节距</source>
            <translation>Mean pitch</translation>
        </message>
        <message>
            <source>平方和开方（准）</source>
            <translation>Root of sum of squares (accurate)</translation>
        </message>
        <message>
            <source>平滑 σ</source>
            <translation>Smoothing σ</translation>
        </message>
        <message>
            <source>平行度</source>
            <translation>Parallelism</translation>
        </message>
        <message>
            <source>平行度/垂直度出的是**长度**（px）不是角度：把 A 的两端投到 B 上，量的是「这段长度上偏了多少」，与图纸的形位公差同一口径。后五项是**构造**——不出量测值，出一个新的几何元素供下游引用</source>
            <translation>Parallelism / perpendicularity give a **length** (px), not an angle: the two ends of A are projected onto B, measuring "how far it deviates over this length" — the same convention as geometric tolerances on drawings. The last five are **constructions** — they output no measured value, but a new geometric element for downstream nodes to reference</translation>
        </message>
        <message>
            <source>平行线</source>
            <translation>Parallel line</translation>
        </message>
        <message>
            <source>并段时允许中间有几个点回到容差内。设成 0 的话，边缘噪声会把一个缺口切成好几个</source>
            <translation>How many points in between may fall back within tolerance when merging into one segment. With 0, edge noise will cut one notch into several</translation>
        </message>
        <message>
            <source>度</source>
            <translation>Degrees</translation>
        </message>
        <message>
            <source>度量</source>
            <translation>Measurement</translation>
        </message>
        <message>
            <source>度量值</source>
            <translation>Measured value</translation>
        </message>
        <message>
            <source>度，屏幕顺时针为正。区域方式的角度范围在训练时固化——搜索角对区域无效（BV 同）</source>
            <translation>Degrees, clockwise on screen is positive. The region-mode angle range is fixed at training time; the search angle has no effect on region mode (same as BV)</translation>
        </message>
        <message>
            <source>度，屏幕顺时针为正；只对几何方式有效</source>
            <translation>Degrees, clockwise on screen is positive; geometry mode only</translation>
        </message>
        <message>
            <source>度；下限 = 上限即单角度</source>
            <translation>Degrees; low = high means a single angle</translation>
        </message>
        <message>
            <source>建模</source>
            <translation>Model Building</translation>
        </message>
        <message>
            <source>开</source>
            <translation>On</translation>
        </message>
        <message>
            <source>开「取样」后单击一块颜色，就按这个名字教成一类（同名替换；Ctrl 单击把这块也并进同名类）</source>
            <translation>With Sample on, click a patch of color to teach it as a class with this name (same name replaces; Ctrl+click merges the patch into the same class)</translation>
        </message>
        <message>
            <source>开着才有每条线的宽度（maxWidth / widths）。关掉快一点，宽度字段留 NaN</source>
            <translation>Line widths (maxWidth / widths) are only produced when this is on. Turning it off is a little faster, and the width fields are left as NaN</translation>
        </message>
        <message>
            <source>开着时求解前把目标整体平移引擎变量里的目标补偿量（对象最后落在目标 + 补偿量）</source>
            <translation>When on, the target is shifted as a whole by the target offset from the engine variables before solving (the object ends up at target + offset)</translation>
        </message>
        <message>
            <source>开着时：每件复检的残差（实际 − 理想）按 B ← B + λ·E 学系统偏差，求解前目标整体扣掉 B；B 随品种存，在检查器里看与清零</source>
            <translation>When on: each part's recheck residual (actual − ideal) teaches the systematic offset as B ← B + λ·E, and B is subtracted from the targets before solving; B is stored per product and can be viewed and cleared in the inspector</translation>
        </message>
        <message>
            <source>开运算</source>
            <translation>Opening</translation>
        </message>
        <message>
            <source>开运算半径</source>
            <translation>Opening radius</translation>
        </message>
        <message>
            <source>开：发以顶点为原点、边 1 朝向为转角的基准（参考 = 两个框摆的位置），挂在后面的工具跟着走。关（缺省）：不发，后面的工具照旧跟前面的基准。装配拍照位置的找顶点节点自动打开</source>
            <translation>On: outputs a base with the corner as origin and the direction of edge 1 as rotation (reference = where the two boxes are placed); the tools after it follow it. Off (default): no base, the tools after it keep following the earlier base. Turned on automatically for the find-corner node of an assembly shot position</translation>
        </message>
        <message>
            <source>开：料的朝向按约 0 / 90 / 180 / 270° 分 4 槽，各槽各自示教（夹爪转不了那么多、或料正反摆放要换抓法时用）；关：一槽，料转多少夹爪跟着转多少</source>
            <translation>On: the part orientation is split into 4 slots at about 0 / 90 / 180 / 270°, each taught on its own (when the gripper cannot turn that far, or a part lying the other way round needs another grip); Off: one slot, the gripper turns as much as the part</translation>
        </message>
        <message>
            <source>开：输出与输入同尺寸，转出画面的四角被切掉——下游 ROI 的坐标系不变，通常要的就是这个。关：画布跟着外扩以免切角，但图幅与原点都会变，下游按原图幅画的 ROI 会整体偏掉</source>
            <translation>On: the output has the same size as the input, and the corners rotated out of the frame are cut off — the coordinate system of downstream ROIs stays the same, which is usually what you want. Off: the canvas grows so that no corners are cut, but both the image size and the origin change, and downstream ROIs drawn on the original image will be shifted as a whole</translation>
        </message>
        <message>
            <source>异常分数</source>
            <translation>Anomaly score</translation>
        </message>
        <message>
            <source>异常分数大于它判 NG（相等算合格）。**0 = 用交付包里的阈值**（姊妹项目按样本分数标定的那条线）；包里没有又没填就报错不跑——分数的量纲是模型自己的，不能瞎定一条线</source>
            <translation>A part fails when its anomaly score is above this (equal passes). **0 = use the delivery package's threshold** (the line QuartzDeepLearningTool calibrated from sample scores); if the package has none and none is entered, the node reports an error instead of running — the score scale belongs to the model, so no line is made up</translation>
        </message>
        <message>
            <source>异常阈值</source>
            <translation>Anomaly threshold</translation>
        </message>
        <message>
            <source>异常面积</source>
            <translation>Anomaly area</translation>
        </message>
        <message>
            <source>弧弦修正</source>
            <translation>Arc-chord correction</translation>
        </message>
        <message>
            <source>弧长短于它的段丢掉——单点毛刺多半是噪声</source>
            <translation>Segments with an arc length shorter than this are discarded — single-point burrs are mostly noise</translation>
        </message>
        <message>
            <source>归一化用的白基准灰度（ISO/IEC 15416:2016 §5.2 的硫酸钡 / 氧化镁白板读数）。**它只影响符号对比度、最小反射率、最小边缘对比度三项**。缺省 255 等于假定画面里最白的就是标准白板；真要出可比对的评级数，得在同一光照下拍一次白板、把读数填进来</source>
            <translation>White reference gray level used for normalization (the barium sulfate / magnesium oxide white-plate reading of ISO/IEC 15416:2016 §5.2). **It only affects three items: symbol contrast, minimum reflectance and minimum edge contrast**. The default 255 assumes that the whitest thing in the image is the standard white plate; to get grades that can really be compared, capture a white plate once under the same lighting and enter its reading here</translation>
        </message>
        <message>
            <source>归类占比</source>
            <translation>Classified ratio</translation>
        </message>
        <message>
            <source>归类占比下限</source>
            <translation>Min classified ratio</translation>
        </message>
        <message>
            <source>当前位姿</source>
            <translation>Current pose</translation>
        </message>
        <message>
            <source>当前位姿相对参考位姿的平移距离上限；超了判 NG（来料偏位）</source>
            <translation>Upper limit of the translation distance of the current pose relative to the reference pose; exceeding it is NG (part offset)</translation>
        </message>
        <message>
            <source>当前位姿相对参考位姿的旋转量绝对值上限；超了判 NG（来料放反/偏转）</source>
            <translation>Upper limit of the absolute rotation of the current pose relative to the reference pose; exceeding it is NG (part reversed / rotated)</translation>
        </message>
        <message>
            <source>当前列</source>
            <translation>Current column</translation>
        </message>
        <message>
            <source>当前列（第二点）</source>
            <translation>Current column (2nd point)</translation>
        </message>
        <message>
            <source>当前尺度</source>
            <translation>Current scale</translation>
        </message>
        <message>
            <source>当前行</source>
            <translation>Current row</translation>
        </message>
        <message>
            <source>当前行（第二点）</source>
            <translation>Current row (2nd point)</translation>
        </message>
        <message>
            <source>当前角</source>
            <translation>Current angle</translation>
        </message>
        <message>
            <source>形变匹配</source>
            <translation>Deformable Match</translation>
        </message>
        <message>
            <source>形变容差</source>
            <translation>Deformation tolerance</translation>
        </message>
        <message>
            <source>形变模型的角度范围越窄越快；描述符模式不用角度（透视本身就含旋转）</source>
            <translation>The narrower the angle range of the deformable model, the faster; descriptor mode uses no angle (perspective already includes rotation)</translation>
        </message>
        <message>
            <source>形变类型</source>
            <translation>Deformation type</translation>
        </message>
        <message>
            <source>形态学</source>
            <translation>Morphology</translation>
        </message>
        <message>
            <source>形态学预处理</source>
            <translation>Morphological preprocessing</translation>
        </message>
        <message>
            <source>形态梯度</source>
            <translation>Morphological gradient</translation>
        </message>
        <message>
            <source>彩色转灰通道</source>
            <translation>Color-to-gray channel</translation>
        </message>
        <message>
            <source>往哪个 PLC 写：在工具面板的下拉里选方案里的 PLC 通道，没有就选「新建 PLC 通道…」</source>
            <translation>Which PLC to write to: pick a PLC channel of the solution in the dropdown on the tool panel, or choose “New PLC channel…” if there is none</translation>
        </message>
        <message>
            <source>往哪个通道发：在工具面板的下拉里选能发报文的通道（文本 / ASCII），没有就要在方案文件的通信配置里加。起止符与校验由该通道的协议设定决定</source>
            <translation>Which channel to send to: pick a channel that sends messages (text / ASCII) in the dropdown on the tool panel; if there is none, add one in the comm configuration of the solution file. Start / end characters and checksum are set by the channel protocol</translation>
        </message>
        <message>
            <source>微米 µm</source>
            <translation>Micrometer µm</translation>
        </message>
        <message>
            <source>必须是奇数（3/5/7…），会自动取到最近的合法值。窗口越大对噪声越不敏感，但细节边会被抹平</source>
            <translation>Must be odd (3/5/7…); it is set to the nearest valid value automatically. A larger window is less sensitive to noise, but fine edges get smoothed out</translation>
        </message>
        <message>
            <source>忽略全局极性</source>
            <translation>Ignore global polarity</translation>
        </message>
        <message>
            <source>忽略局部极性</source>
            <translation>Ignore local polarity</translation>
        </message>
        <message>
            <source>忽略拒识段</source>
            <translation>Ignore rejected segments</translation>
        </message>
        <message>
            <source>忽略整体极性</source>
            <translation>Ignore global polarity</translation>
        </message>
        <message>
            <source>忽略整体极性 = 整个模板亮暗反过来也能匹配（背光/正光切换的场景），代价是分数分辨力略降</source>
            <translation>Ignore overall polarity = the template also matches when its brightness is inverted as a whole (scenes that switch between backlight and front light), at the cost of slightly lower score resolution</translation>
        </message>
        <message>
            <source>总是执行（还没设条件）</source>
            <translation>Always run (no condition set yet)</translation>
        </message>
        <message>
            <source>总量限幅 D</source>
            <translation>Total limit D</translation>
        </message>
        <message>
            <source>总量限幅 XY</source>
            <translation>Total limit XY</translation>
        </message>
        <message>
            <source>总长</source>
            <translation>Total length</translation>
        </message>
        <message>
            <source>总长度</source>
            <translation>Total length</translation>
        </message>
        <message>
            <source>总长度上限</source>
            <translation>Max total length</translation>
        </message>
        <message>
            <source>总面积</source>
            <translation>Total area</translation>
        </message>
        <message>
            <source>总面积上限</source>
            <translation>Max total area</translation>
        </message>
        <message>
            <source>总面积下限</source>
            <translation>Min total area</translation>
        </message>
        <message>
            <source>成像质量</source>
            <translation>Image Quality</translation>
        </message>
        <message>
            <source>所有划痕长度之和</source>
            <translation>Sum of the lengths of all scratches</translation>
        </message>
        <message>
            <source>扇区沿**切向**的半宽。与找圆一样，它平均的是弦而不是弧，会把轮廓往内拉；椭圆的曲率沿周长在变，没有单一的解析修正量，所以本节点**不做**弧弦修正——把这个数取小（缺省 5，噪声小的图可以更小）比事后补偿更干净</source>
            <translation>Half-width of each sector along the **tangent**. As with Find Circle, it averages over a chord rather than an arc, which pulls the contour inward; the curvature of an ellipse changes along its perimeter, so there is no single analytic correction and this node does **not** apply arc-chord correction — keeping this value small (default 5; even smaller for low-noise images) is cleaner than compensating afterwards</translation>
        </message>
        <message>
            <source>扇区沿椭圆周排布，取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性</source>
            <translation>Sectors are laid out along the ellipse, so sample points almost always fall between pixels and nearest neighbor would smear out subpixel information; the default is bilinear</translation>
        </message>
        <message>
            <source>扇区沿边方向的半宽。矩形的边是直的，没有找圆那种弧弦效应，这个数可以放心给大一点抗噪</source>
            <translation>Half-width of each sector along the edge direction. The edges of a rectangle are straight, with no arc-chord effect as in Find Circle, so this value can safely be larger to resist noise</translation>
        </message>
        <message>
            <source>手写数字</source>
            <translation>Handwritten digits</translation>
        </message>
        <message>
            <source>手动</source>
            <translation>Manual</translation>
        </message>
        <message>
            <source>手动（阈值 + 宽高）</source>
            <translation>Manual (threshold + width/height)</translation>
        </message>
        <message>
            <source>手动：自己定阈值、字符宽高、闭运算核，**可控但要调**。自动：`find_text` 按局部对比度找文本行，**多行、倾斜、背景不匀时省事得多**，代价是能拧的旋钮少。字符粘连或点阵喷码这类要靠闭运算救的场景仍该用手动</source>
            <translation>Manual: you set the threshold, character width / height and closing kernel yourself — **controllable, but needs tuning**. Auto: `find_text` finds text lines by local contrast — **much easier with multiple lines, skew or uneven backgrounds**, at the cost of fewer knobs to turn. Cases that rely on closing to rescue them, such as touching characters or dot-matrix inkjet codes, should still use Manual</translation>
        </message>
        <message>
            <source>打光不足或被测面太暗。与削顶是同一枚硬币的两面</source>
            <translation>Insufficient lighting, or the inspected surface is too dark. The other side of the same coin as clipping</translation>
        </message>
        <message>
            <source>打开后在节点设置里画出每个量测点的灰度剖面与边候选，可拖阈值线调参；产线上关着</source>
            <translation>When on, Node Setup plots the gray profile and edge candidates of each measure point, with a draggable threshold line for tuning; keep it off on the production line</translation>
        </message>
        <message>
            <source>打开后在识别之外逐字与示教的字模比：**缺笔、多墨、糊字**识别查不出，这里查得出。先把分割调好，再把「示教字模计数」加一示教；字按分割顺序一一对应，字数与字模数不同直接不合格</source>
            <translation>When on, every character is also compared with its taught template: **missing strokes, extra ink, smeared print** pass recognition but are caught here. Tune the segmentation first, then increment "Teach templates counter" to teach; characters match templates in segmentation order, and a character count that differs from the template count fails outright</translation>
        </message>
        <message>
            <source>打开后多输出一个点（aux0x / aux0y）= 训练图上的第二点随定位结果刚体搬过来（不乘尺度），角度恒 0；关着时 aux0 输出 0（与 BV 一致）。一个视野两个 Mark 的对位用它</source>
            <translation>When on, an extra point is output (aux0x / aux0y) = the second point of the training image carried rigidly by the locate result (no scaling), angle always 0; when off aux0 outputs 0 (same as BV). Used for two marks in one field of view</translation>
        </message>
        <message>
            <source>打开后忽略上面两组角度，直接从图像本身估光向。现场摆不出准确角度时用它；代价是高度与法线只有**相对**意义、不能当量测用，而且对高光与阴影更敏感</source>
            <translation>When on, the two sets of angles above are ignored and the light directions are estimated from the images themselves. Use it when accurate angles cannot be set up on site; the cost is that height and normals only have **relative** meaning, cannot be used for measurement, and are more sensitive to highlights and shadows</translation>
        </message>
        <message>
            <source>打开后，比标准件**暗**的差异用下面两个「过暗」值单独判，上面两个只管比标准件**亮**的。典型用法：误报多是反光 / 高光，就把过亮放宽、过暗保持严</source>
            <translation>When on, differences **darker** than the golden sample are judged separately by the two "too dark" values below, and the two above only handle those **brighter** than the golden sample. Typical use: when false alarms are mostly reflections / highlights, loosen "too bright" and keep "too dark" strict</translation>
        </message>
        <message>
            <source>打开后：候选框内清晰度 / 训练框清晰度 &lt; 阈值的候选被丢掉。清晰度是 Quartz 自写的量（Sobel 均值），与 BV 的数值不同，阈值要按现场图重标</source>
            <translation>When on: candidates whose sharpness ratio (candidate box / training box) is below the threshold are dropped. Sharpness is Quartz's own measure (mean Sobel), different in value from BV; recalibrate the threshold on field images</translation>
        </message>
        <message>
            <source>扣掉的 EWMA 偏置 D</source>
            <translation>Subtracted EWMA bias D</translation>
        </message>
        <message>
            <source>扣掉的 EWMA 偏置 X</source>
            <translation>Subtracted EWMA bias X</translation>
        </message>
        <message>
            <source>扣掉的 EWMA 偏置 Y</source>
            <translation>Subtracted EWMA bias Y</translation>
        </message>
        <message>
            <source>批量训练用：目录里的图会被一次读完训练。**点「从文件夹训练」会先清空当前累加的训练态**——不允许两种来源混进同一个模型，否则模型里到底有什么就说不清了</source>
            <translation>For batch training: all images in the folder are read and trained in one go. **Clicking "Train from Folder" first clears the currently accumulated training state** — two sources are not allowed to mix in one model, otherwise nobody could tell what the model actually contains</translation>
        </message>
        <message>
            <source>找到</source>
            <translation>Found</translation>
        </message>
        <message>
            <source>找圆</source>
            <translation>Find Circle</translation>
        </message>
        <message>
            <source>找椭圆</source>
            <translation>Find Ellipse</translation>
        </message>
        <message>
            <source>找矩形</source>
            <translation>Find Rectangle</translation>
        </message>
        <message>
            <source>找顶点</source>
            <translation>Find Corner</translation>
        </message>
        <message>
            <source>把大图此刻这一帧（开了旋转 / 镜像等取图变换时是变换后的那张）存成训练图，再把这个节点的全部模板重训一遍。按品种编辑时存的是当前选中的那一份模板的训练图</source>
            <translation>Saves the frame now shown in the main image (the transferred one when rotation / mirror etc. are on) as the training image, then retrains all templates of this node. When editing per product, the training image of the selected template is saved</translation>
        </message>
        <message>
            <source>把当前工作图存成参考图并重新建模。画模型区域时若参考图未设 / 文件不在 / 图幅与工作图不同，会自动先做这一步</source>
            <translation>Save the current working image as the reference image and rebuild the model. When you draw the model region, this step is done first automatically if the reference image is not set / the file is missing / its size differs from the working image</translation>
        </message>
        <message>
            <source>把整个码**连同四周静区**（空白边，至少一个模块宽）框进去并留余量：码不完整在框内时可能读不出；静区缺了即使读得出，质量等级也评不了（显示为不可分级）；**码中心不在框内的码会被剔除**——HALCON 有时会读出框外的码，挨着放的两个框不会互相读到</source>
            <translation>Frame the whole code **together with its quiet zone** (the blank margin, at least one module wide) with some room to spare: a code not fully inside may not be read; without the quiet zone it may still read but cannot be graded (shown as ungradable); **codes whose center is outside the region are dropped** — HALCON sometimes reads codes outside the region, so two adjacent regions never read each other's code</translation>
        </message>
        <message>
            <source>把识别区域等分成几格、每格判一种颜色（线序、色环）；1 = 整块一种颜色</source>
            <translation>Split the region into this many equal cells and judge one color per cell (wire order, color rings); 1 = one color for the whole region</translation>
        </message>
        <message>
            <source>抓取位姿 D</source>
            <translation>Grip pose D</translation>
        </message>
        <message>
            <source>抓取位姿 X</source>
            <translation>Grip pose X</translation>
        </message>
        <message>
            <source>抓取位姿 Y</source>
            <translation>Grip pose Y</translation>
        </message>
        <message>
            <source>抓取位姿离示教的抓取位超过它判 NG（0 = 不查）</source>
            <translation>NG when the grip pose is farther than this from the taught grip (0 = no check)</translation>
        </message>
        <message>
            <source>抓取位来源</source>
            <translation>Grip source</translation>
        </message>
        <message>
            <source>抛物线形</source>
            <translation>Parabolic</translation>
        </message>
        <message>
            <source>报文</source>
            <translation>Message</translation>
        </message>
        <message>
            <source>报文模板</source>
            <translation>Message template</translation>
        </message>
        <message>
            <source>拆成 R / G / B 三张</source>
            <translation>Split into R / G / B</translation>
        </message>
        <message>
            <source>拉多狠。超过 3 一般就开始把噪点也一起拉出来了</source>
            <translation>How hard to sharpen. Above 3 it usually starts pulling out the noise as well</translation>
        </message>
        <message>
            <source>拉满量程</source>
            <translation>Stretch to full range</translation>
        </message>
        <message>
            <source>拍对象</source>
            <translation>Snap object</translation>
        </message>
        <message>
            <source>拍照</source>
            <translation>Capture</translation>
        </message>
        <message>
            <source>拍照偏差</source>
            <translation>Shot skew</translation>
        </message>
        <message>
            <source>拍照定位</source>
            <translation>Capture and Locate</translation>
        </message>
        <message>
            <source>拍照超时</source>
            <translation>Capture timeout</translation>
        </message>
        <message>
            <source>拍照轴位 D</source>
            <translation>Capture axis D</translation>
        </message>
        <message>
            <source>拍照轴位 X</source>
            <translation>Capture axis X</translation>
        </message>
        <message>
            <source>拍照轴位 Y</source>
            <translation>Capture axis Y</translation>
        </message>
        <message>
            <source>拍照阶段</source>
            <translation>Shot Phase</translation>
        </message>
        <message>
            <source>拍目标</source>
            <translation>Snap target</translation>
        </message>
        <message>
            <source>拒识段数</source>
            <translation>Rejected segments</translation>
        </message>
        <message>
            <source>拖影的方向。0 = 水平；与件的实际运动方向一致。给错方向反而会更糊</source>
            <translation>Direction of the smear. 0 = horizontal; match the actual direction of motion of the part. A wrong direction makes it even blurrier</translation>
        </message>
        <message>
            <source>拟合</source>
            <translation>Fit</translation>
        </message>
        <message>
            <source>拟合分数下限</source>
            <translation>Min fit score</translation>
        </message>
        <message>
            <source>拟合口径</source>
            <translation>Fit</translation>
        </message>
        <message>
            <source>拟合成</source>
            <translation>Fit as</translation>
        </message>
        <message>
            <source>拟合方法</source>
            <translation>Fitting method</translation>
        </message>
        <message>
            <source>拟合残差</source>
            <translation>Fit residual</translation>
        </message>
        <message>
            <source>拟合残差 RMS</source>
            <translation>Fit residual RMS</translation>
        </message>
        <message>
            <source>拟合用的轴位</source>
            <translation>Axes used for the fit</translation>
        </message>
        <message>
            <source>拟合直线</source>
            <translation>Fit Line</translation>
        </message>
        <message>
            <source>拟合算法</source>
            <translation>Fit algorithm</translation>
        </message>
        <message>
            <source>拼在后面的那张图的结果键（如 图像源2.image）；两张的通道数要一样</source>
            <translation>Result key of the image to append (e.g. 图像源2.image); both images need the same number of channels</translation>
        </message>
        <message>
            <source>拼接</source>
            <translation>Tile</translation>
        </message>
        <message>
            <source>拼接方向</source>
            <translation>Tile direction</translation>
        </message>
        <message>
            <source>拾取</source>
            <translation>Pick</translation>
        </message>
        <message>
            <source>拾取求解</source>
            <translation>Pick Solve</translation>
        </message>
        <message>
            <source>拾取示教</source>
            <translation>Pick teach</translation>
        </message>
        <message>
            <source>拿什么当「本该是什么样」的参照。轮廓与它的偏差就是缺陷。椭圆那一档比线/圆慢一些——椭圆没有闭式最近点，算残差要先生成一条稠密的理想轮廓再逐点求距离</source>
            <translation>What to use as the reference for "what it should look like". The deviation of the contour from it is the defect. The ellipse option is somewhat slower than line / circle — an ellipse has no closed-form nearest point, so computing the residuals first generates a dense ideal contour and then measures the distance point by point</translation>
        </message>
        <message>
            <source>指定</source>
            <translation>Fixed</translation>
        </message>
        <message>
            <source>指定区域</source>
            <translation>Specified region</translation>
        </message>
        <message>
            <source>指定区域时只在框内搜索，大幅面相机上能省掉大量无谓扫描；区域跟随上游基准坐标系</source>
            <translation>With a specified region only the box is searched, which saves a lot of wasted scanning on large-format cameras; the region follows the upstream base coordinate system</translation>
        </message>
        <message>
            <source>指定区域时只在框里搜索，大幅面相机上能省掉大量无谓扫描；区域跟随上游基准坐标系</source>
            <translation>With a specified region only the box is searched, which saves a lot of wasted scanning on large-format cameras; the region follows the upstream base coordinate system</translation>
        </message>
        <message>
            <source>指定区域时只比框内：标签、喷码日期、夹具这类每件都会变的地方框出去，误报随之消失。改框不必重训</source>
            <translation>With a specified region only the box is compared: keep things that change on every part — labels, inkjet dates, fixtures — outside the box, and the false alarms go away. Changing the box does not require retraining</translation>
        </message>
        <message>
            <source>指定点</source>
            <translation>Specified point</translation>
        </message>
        <message>
            <source>按 ISO/IEC 15415 评印刷质量，出 0–4 分（4 最好）。**缺省关**：与一维码一样要先开 HALCON 的 persistence 模式存解码中间结果，有实打实的开销。Data Matrix 还会额外出 SEMI T10 分项（半导体行业的直接标刻规范），评不了级时等级读数是 NaN，挂了下限就判 NG</source>
            <translation>Grades print quality per ISO/IEC 15415, giving a score of 0–4 (4 is best). **Off by default**: as with barcodes, HALCON persistence mode must first be turned on to keep intermediate decoding results, which has a real cost. Data Matrix additionally outputs SEMI T10 sub-grades (the semiconductor industry standard for direct part marking); when a grade cannot be determined the grade reading is NaN, and with a lower limit set it is judged NG</translation>
        </message>
        <message>
            <source>按 ISO/IEC 15416:2016 评印刷质量，出 0–4 分（4 最好，对应等级 A）。**缺省关**：评级要求 HALCON 开 persistence 模式存解码中间结果，有实打实的开销。**不是所有码制都支持**（如 PharmaCode）——评不了级时等级读数是 NaN，挂了下限就会判 NG。那是有意的：你要的保证给不出来，就不该说 OK</source>
            <translation>Grades print quality per ISO/IEC 15416:2016, giving a score of 0–4 (4 is best, corresponding to grade A). **Off by default**: grading requires HALCON persistence mode to keep intermediate decoding results, which has a real cost. **Not every symbology is supported** (e.g. PharmaCode) — when a grade cannot be determined the grade reading is NaN, and with a lower limit set it is judged NG. That is intentional: if the assurance you asked for cannot be given, it should not say OK</translation>
        </message>
        <message>
            <source>按「件怎么变」选（书 11.4.5–11.4.7）：件本身会弯/胀（薄膜、软包）选局部形变，结果带变形后的轮廓；件是平面、相机斜看（标签、板卡）选透视形变，结果是单应矩阵；纹理丰富还要快选描述符，靠角点而不是边缘，分数是内点比例。改这一项要重训</source>
            <translation>Choose by "how the part deforms" (book §11.4.5–11.4.7): if the part itself bends / swells (film, soft packs), choose Local deformation, and the result includes the deformed contour; if the part is planar and the camera views it at an angle (labels, boards), choose Perspective deformation, and the result is a homography; for rich texture where speed matters, choose Descriptor, which relies on corners rather than edges, and the score is the inlier ratio. Changing this requires retraining</translation>
        </message>
        <message>
            <source>按「当前两点距离 / 参考两点距离」一并校正整体缩放（工作距离变化、镜头畸变）。关掉则只校正平移与旋转，尺度恒为 1</source>
            <translation>Also corrects the overall scale by "current two-point distance / reference two-point distance" (changes in working distance, lens distortion). When off, only translation and rotation are corrected and the scale is always 1</translation>
        </message>
        <message>
            <source>按上面选的**物理单位**填，不是像素</source>
            <translation>Enter it in the **physical unit** selected above, not in pixels</translation>
        </message>
        <message>
            <source>按光源顺序列出每张图的键，用逗号隔开，顺序必须与下面的天顶角/方位角一一对应。至少 3 张；推荐 4~6 张。每个键形如「节点名.image」</source>
            <translation>List the key of each image in light-source order, separated by commas; the order must match the zenith / azimuth angles below one to one. At least 3 images; 4–6 recommended. Each key has the form "NodeName.image"</translation>
        </message>
        <message>
            <source>按全部字符的最小置信度判定（一个字识错即拉低整体），点阵字体常见 0.3~0.5</source>
            <translation>Judged by the minimum confidence over all characters (a single misread character pulls the whole down); 0.3–0.5 is common for dot-matrix fonts</translation>
        </message>
        <message>
            <source>按区间宽度的这么多算出外扩量，两头各扩一半（同 MERLIC Range Expansion：1000–1500 扩 1% → 997.5–1502.5）：留余量免得边上的灰度被截平</source>
            <translation>This share of the range width is the expansion, half of it added at each end (as MERLIC Range Expansion: 1000–1500 with 1% → 997.5–1502.5): leaves margin so gray values at the edges are not clipped</translation>
        </message>
        <message>
            <source>按基准摆正</source>
            <translation>Align by base</translation>
        </message>
        <message>
            <source>按对焦距离顺序列出每张图的键，用逗号隔开。**必须单调排列**（从近到远或从远到近）——深度图的值就是层号，乱序会让深度图失去意义。至少 2 张；层数不要超过 255</source>
            <translation>List the key of each image in order of focus distance, separated by commas. **They must be in monotonic order** (near to far or far to near) — the values of the depth map are the layer numbers, so an out-of-order list makes the depth map meaningless. At least 2 images; no more than 255 layers</translation>
        </message>
        <message>
            <source>按朝向分槽</source>
            <translation>Slots by orientation</translation>
        </message>
        <message>
            <source>按标定校正</source>
            <translation>Rectify by calibration</translation>
        </message>
        <message>
            <source>按灰度区间缩放到 8 位</source>
            <translation>Scale gray range to 8 bit</translation>
        </message>
        <message>
            <source>按预设</source>
            <translation>Per preset</translation>
        </message>
        <message>
            <source>换算</source>
            <translation>Conversion</translation>
        </message>
        <message>
            <source>换算对象</source>
            <translation>Quantity to convert</translation>
        </message>
        <message>
            <source>排序</source>
            <translation>Sorting</translation>
        </message>
        <message>
            <source>排序方法</source>
            <translation>Sort method</translation>
        </message>
        <message>
            <source>推理设备</source>
            <translation>Inference device</translation>
        </message>
        <message>
            <source>掩模文件</source>
            <translation>Mask file</translation>
        </message>
        <message>
            <source>掩码尺寸</source>
            <translation>Mask size</translation>
        </message>
        <message>
            <source>描述符</source>
            <translation>Descriptor</translation>
        </message>
        <message>
            <source>提前停止个数</source>
            <translation>Stop after count</translation>
        </message>
        <message>
            <source>提取</source>
            <translation>Extract</translation>
        </message>
        <message>
            <source>提取图</source>
            <translation>Extracted image</translation>
        </message>
        <message>
            <source>提取方式</source>
            <translation>Extraction method</translation>
        </message>
        <message>
            <source>提线</source>
            <translation>Line extraction</translation>
        </message>
        <message>
            <source>提边</source>
            <translation>Extract Edges</translation>
        </message>
        <message>
            <source>提边低阈值</source>
            <translation>Edge low threshold</translation>
        </message>
        <message>
            <source>提边平滑</source>
            <translation>Edge smoothing</translation>
        </message>
        <message>
            <source>提边高阈值</source>
            <translation>Edge high threshold</translation>
        </message>
        <message>
            <source>插值</source>
            <translation>Interpolation</translation>
        </message>
        <message>
            <source>搜索</source>
            <translation>Search</translation>
        </message>
        <message>
            <source>搜索中止</source>
            <translation>Search aborted</translation>
        </message>
        <message>
            <source>搜索区域</source>
            <translation>Search region</translation>
        </message>
        <message>
            <source>搜索半长</source>
            <translation>Search half-length</translation>
        </message>
        <message>
            <source>搜索范围</source>
            <translation>Search range</translation>
        </message>
        <message>
            <source>搜索角上限</source>
            <translation>Search angle high</translation>
        </message>
        <message>
            <source>搜索角下限</source>
            <translation>Search angle low</translation>
        </message>
        <message>
            <source>摆正=用上游基准的逆把零件搬回参考位姿，之后下游 ROI **不必再接基准**（读码/OCR 尤其受益）；圆环展开=把一段圆环拉成矩形，沿圆周量退化成沿直线量；裁剪缩放=从大画幅切出一块，下游耗时按面积比例下降；按标定校正=用工位的标定板标定（内参 + 位姿）去畸变、去倾斜，出正视的校正图与像素尺寸 pixelSize（mm/px）——校正图上量出的像素长度在「18计算」里乘 pixelSize 换成 mm（例：{卡尺1.distance} * {几何校正.pixelSize}），世界坐标 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize；别接「像素转物理」（它按工位标定再换一遍，会二次校正）（MERLIC Rectify Image）</source>
            <translation>Align = move the part back to the reference pose with the inverse of the upstream base, so downstream ROIs **need no base** (helps code reading / OCR); Polar unwrap = unroll a ring into a rectangle, measuring along the circle becomes measuring along a line; Crop and scale = cut a piece out of a large image, downstream time drops with the area; Rectify by calibration = undistort and untilt with the station's plate calibration (intrinsics + pose), output a front-view rectified image and its pixel size pixelSize (mm/px) — convert pixel lengths measured on it to mm in "Calculate" by multiplying with pixelSize (e.g. {卡尺1.distance} * {几何校正.pixelSize}); world X = (column − originCol) × pixelSize, Y = (row − originRow) × pixelSize; do not feed it to "Pixel to Physical" (that converts with the station calibration again: corrects twice) (MERLIC Rectify Image)</translation>
        </message>
        <message>
            <source>摆正（按基准）</source>
            <translation>Align (by base)</translation>
        </message>
        <message>
            <source>攒够几个才判</source>
            <translation>Samples before judging</translation>
        </message>
        <message>
            <source>收敛</source>
            <translation>Converged</translation>
        </message>
        <message>
            <source>改成比以往都大的数就清空一次缓冲（每次加 1）；改小不清。可开放给 PLC：换批 / 调机后加 1</source>
            <translation>Setting a number larger than any before clears the buffer once (add 1 each time); lowering it does not clear. Can be exposed to the PLC: add 1 after a batch change / setup</translation>
        </message>
        <message>
            <source>放大、旋转用双线性即可；**只要有缩小（比例 &lt; 1）**，双线性不做平滑、可能严重混叠（HALCON 文档原话），选加权——否则细线会被采样漏掉。二值图 / 标签图要保持灰度不被插出中间值时选最近邻。四点透视只支持双线性 / 最近邻</source>
            <translation>Bilinear is fine for enlarging and rotating; **whenever there is any shrinking (scale &lt; 1)**, bilinear does no smoothing and may alias badly (HALCON documentation), so choose weighted — otherwise thin lines get sampled away. Choose nearest neighbor for binary / label images whose gray values must not be interpolated. Four-point perspective supports only bilinear / nearest neighbor</translation>
        </message>
        <message>
            <source>放行</source>
            <translation>Pass</translation>
        </message>
        <message>
            <source>散焦圆斑的半径（像素），或运动拖影的长度。**这是本节点最关键的一个数**：给小了去不干净，给大了边缘旁边会出一圈明显的鬼影（振铃）。从小往大调，看到鬼影就退回去一点</source>
            <translation>Radius of the defocus blur disk (pixels), or the length of the motion smear. **This is the single most critical value of this node**: too small and the blur is not fully removed, too large and a clear ghost ring (ringing) appears next to edges. Tune from small to large, and back off a little as soon as you see ghosting</translation>
        </message>
        <message>
            <source>数值格式</source>
            <translation>Number format</translation>
        </message>
        <message>
            <source>数据历史</source>
            <translation>Data history</translation>
        </message>
        <message>
            <source>数据格式</source>
            <translation>Data format</translation>
        </message>
        <message>
            <source>整圈填 0 与 360。整圈时首尾两个卡尺会重合在同一处，算子会自动少布一个（见 .cpp 说明）</source>
            <translation>For a full circle enter 0 and 360. On a full circle the first and last calipers would coincide at the same spot, so the tool automatically places one fewer (see the notes in the .cpp)</translation>
        </message>
        <message>
            <source>整圈填 0 与 360：整圈时首尾相接，跨过起点的缺口算一段</source>
            <translation>For a full circle enter 0 and 360: the ends then join, and a chip across the start counts as one defect</translation>
        </message>
        <message>
            <source>整圈填 360。起止角相等会得到一张零宽的图，参数层会拒绝</source>
            <translation>For a full circle enter 360. Equal start and end angles would give a zero-width image, which the parameter layer rejects</translation>
        </message>
        <message>
            <source>整幅 / 区域里量 = 每张图重新量最小 / 最大灰度（彩图取三个通道合起来的）；指定 = 用下面两个数</source>
            <translation>Measure in image / region = measure min / max gray anew on every image (color images: over all three channels); Fixed = use the two values below</translation>
        </message>
        <message>
            <source>整幅图</source>
            <translation>Full image</translation>
        </message>
        <message>
            <source>整幅训练图（BV 的 Model.bmp）。三种方式都要它：区域 / 几何从它建模，固定点按它确认已训练。模型不落盘，加载与改了训练输入时都由这张图重训</source>
            <translation>Full training image (BV Model.bmp). All three modes need it: region / geometry build the model from it, fixed point uses it to confirm training. The model is not saved; it is retrained from this image on load and whenever a training input changes</translation>
        </message>
        <message>
            <source>整幅里量</source>
            <translation>Measure in whole image</translation>
        </message>
        <message>
            <source>整拍耗时</source>
            <translation>Whole-shot time</translation>
        </message>
        <message>
            <source>整条失败</source>
            <translation>Fail entirely</translation>
        </message>
        <message>
            <source>文件/文件夹来源时工位内部节拍器的出帧频率（连续模式）；软触发模式忽略</source>
            <translation>Output frame rate of the internal frame clock of the station for a file / folder source (continuous mode); ignored in software-trigger mode</translation>
        </message>
        <message>
            <source>文件夹训练计数</source>
            <translation>Folder training count</translation>
        </message>
        <message>
            <source>文档 数字+大写</source>
            <translation>Document digits + uppercase</translation>
        </message>
        <message>
            <source>斑点</source>
            <translation>Blob</translation>
        </message>
        <message>
            <source>斑点总面积 ÷ ROI 面积。做「有无」判定时填它最直接：占比低于下限即没装上</source>
            <translation>Total blob area ÷ ROI area. The most direct choice for a "present / absent" check: a ratio below the lower limit means the part is not installed</translation>
        </message>
        <message>
            <source>斑点极性</source>
            <translation>Blob polarity</translation>
        </message>
        <message>
            <source>料</source>
            <translation>Part</translation>
        </message>
        <message>
            <source>料偏差 D</source>
            <translation>Part deviation D</translation>
        </message>
        <message>
            <source>料偏差 X</source>
            <translation>Part deviation X</translation>
        </message>
        <message>
            <source>料偏差 Y</source>
            <translation>Part deviation Y</translation>
        </message>
        <message>
            <source>料原点 X</source>
            <translation>Part origin X</translation>
        </message>
        <message>
            <source>料原点 Y</source>
            <translation>Part origin Y</translation>
        </message>
        <message>
            <source>料朝向</source>
            <translation>Part orientation</translation>
        </message>
        <message>
            <source>料相对示教转得超过它判 NG（0 = 不查）。求出的 D / Rz = 示教的 D + 转角、不折叠：夹爪转不了那么多、或机械手控制器的 Rz 有范围时用它拦</source>
            <translation>NG when the part has turned more than this relative to the teach (0 = no check). The solved D / Rz = the taught D + the turn, not folded: use it to stop picks the gripper cannot turn that far, or that leave the range of the robot controller's Rz</translation>
        </message>
        <message>
            <source>方位角（逗号分隔，度）</source>
            <translation>Azimuth angles (comma-separated, degrees)</translation>
        </message>
        <message>
            <source>方向容差</source>
            <translation>Orientation tolerance</translation>
        </message>
        <message>
            <source>方差倍数</source>
            <translation>Variance factor</translation>
        </message>
        <message>
            <source>方差阈值</source>
            <translation>Variance threshold</translation>
        </message>
        <message>
            <source>方式</source>
            <translation>Method</translation>
        </message>
        <message>
            <source>旋转</source>
            <translation>Rotate</translation>
        </message>
        <message>
            <source>旋转后保持原图幅</source>
            <translation>Keep original size after rotation</translation>
        </message>
        <message>
            <source>旋转对称周期</source>
            <translation>Rotational symmetry</translation>
        </message>
        <message>
            <source>旋转矩形</source>
            <translation>Rotated rectangle</translation>
        </message>
        <message>
            <source>旋转矩形区域</source>
            <translation>Rotated rectangle region</translation>
        </message>
        <message>
            <source>旋转角度</source>
            <translation>Rotation angle</translation>
        </message>
        <message>
            <source>旋转量</source>
            <translation>Rotation</translation>
        </message>
        <message>
            <source>旋转量上限</source>
            <translation>Max rotation</translation>
        </message>
        <message>
            <source>无</source>
            <translation>None</translation>
        </message>
        <message>
            <source>无符号 16 位</source>
            <translation>Unsigned 16-bit</translation>
        </message>
        <message>
            <source>无符号 32 位</source>
            <translation>Unsigned 32-bit</translation>
        </message>
        <message>
            <source>明暗</source>
            <translation>Polarity</translation>
        </message>
        <message>
            <source>映射</source>
            <translation>Mapping</translation>
        </message>
        <message>
            <source>映射区间上限</source>
            <translation>Mapped range max</translation>
        </message>
        <message>
            <source>映射区间下限</source>
            <translation>Mapped range min</translation>
        </message>
        <message>
            <source>显示</source>
            <translation>Display</translation>
        </message>
        <message>
            <source>显示名</source>
            <translation>Display name</translation>
        </message>
        <message>
            <source>景深融合</source>
            <translation>Focus Stacking</translation>
        </message>
        <message>
            <source>暗→亮</source>
            <translation>Dark to light</translation>
        </message>
        <message>
            <source>暗字</source>
            <translation>Dark text</translation>
        </message>
        <message>
            <source>暗斑</source>
            <translation>Dark blob</translation>
        </message>
        <message>
            <source>暗的是前景</source>
            <translation>Dark is foreground</translation>
        </message>
        <message>
            <source>暗线（比周围暗）</source>
            <translation>Dark line (darker than surroundings)</translation>
        </message>
        <message>
            <source>曝光</source>
            <translation>Exposure</translation>
        </message>
        <message>
            <source>曝光或增益过头。削掉的像素**回不来**——任何锐化、反卷积在那片压平的台地上只会造出假边缘，下游还会当真去测。这一条超了要去调光，不要去调算法</source>
            <translation>Exposure or gain is too high. Clipped pixels **cannot be recovered** — any sharpening or deconvolution on that flattened plateau only creates false edges, which downstream nodes will then measure as if they were real. When this is exceeded, fix the lighting, not the algorithm</translation>
        </message>
        <message>
            <source>曲面补偿</source>
            <translation>Curved-surface compensation</translation>
        </message>
        <message>
            <source>更新后的 EWMA 偏置 D</source>
            <translation>Updated EWMA bias D</translation>
        </message>
        <message>
            <source>更新后的 EWMA 偏置 X</source>
            <translation>Updated EWMA bias X</translation>
        </message>
        <message>
            <source>更新后的 EWMA 偏置 Y</source>
            <translation>Updated EWMA bias Y</translation>
        </message>
        <message>
            <source>替成空串</source>
            <translation>Replace with empty string</translation>
        </message>
        <message>
            <source>最低分数</source>
            <translation>Min score</translation>
        </message>
        <message>
            <source>最低对比度</source>
            <translation>Min contrast</translation>
        </message>
        <message>
            <source>最后偏差 D</source>
            <translation>Final deviation D</translation>
        </message>
        <message>
            <source>最后偏差 X</source>
            <translation>Final deviation X</translation>
        </message>
        <message>
            <source>最后偏差 Y</source>
            <translation>Final deviation Y</translation>
        </message>
        <message>
            <source>最多下发次数</source>
            <translation>Max moves</translation>
        </message>
        <message>
            <source>最多同时留几个品种的已训练模型（最近最少用的先淘汰，淘汰的品种再用到时在那一帧里重训一次）。缺省 8：常来回切的几个品种都留着、切换不重训。一个模型约几 MB（随训练框与训练角范围变，BV 样例尺寸实测 3–5 MB），每个定位节点各留一份，位置、品种、候补越多总量成倍涨——按现场常切的品种数调</source>
            <translation>How many products' trained models are kept at once (least recently used first out; an evicted product is retrained once in the frame where it is used again). Default 8: the few products switched back and forth all stay cached, so switching does not retrain. One model takes a few MB (varies with training box and training angle range; 3–5 MB measured at BV sample size), and every locate node keeps its own cache, so the total multiplies with positions, products and candidates — set it to the number of products the line actually switches between</translation>
        </message>
        <message>
            <source>最多找几个（缺省 1）。找多个时：行 / 列 / 分数这些单值字段只是排第 1 的那个（按「结果顺序」排），全部的在「（全部）」字段里；下游跟着本节点位置量的节点也只量第 1 个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N</source>
            <translation>Maximum number to find (default 1). When finding several: single-value fields such as row / column / score hold only the first one (ordered by "Result order"), and all of them are in the "(all)" fields; downstream nodes that measure at the position of this node also measure only the first one — to measure each of them, turn on "Per-instance inspection" in the expert parameters. When a tray should hold N parts, set "Min count" to N as well</translation>
        </message>
        <message>
            <source>最多找几个；结果最多 50 个（BV MAXRESNUM）。多个时 x / y / angle / score 是排第 1 的，全部的在列表字段里</source>
            <translation>How many to find at most; at most 50 results (BV MAXRESNUM). With several, x / y / angle / score are the first one; all are in the list fields</translation>
        </message>
        <message>
            <source>最多留最近几个样本（满了丢最旧）；改小时保留最新的</source>
            <translation>Keeps at most this many recent samples (oldest dropped when full); shrinking keeps the newest</translation>
        </message>
        <message>
            <source>最大</source>
            <translation>Max</translation>
        </message>
        <message>
            <source>最大位置</source>
            <translation>Max position</translation>
        </message>
        <message>
            <source>最大值</source>
            <translation>Maximum</translation>
        </message>
        <message>
            <source>最大偏差列</source>
            <translation>Max deviation column</translation>
        </message>
        <message>
            <source>最大偏差行</source>
            <translation>Max deviation row</translation>
        </message>
        <message>
            <source>最大偏离</source>
            <translation>Max deviation</translation>
        </message>
        <message>
            <source>最大偏离（绝对值）不许超过它。缺省不判——缺陷由「缺陷段数」管；要限缺口有多深就填它</source>
            <translation>The largest deviation (absolute) must not exceed this. Not judged by default — defects are judged by "Defect count"; fill this in to limit how deep a chip may be</translation>
        </message>
        <message>
            <source>最大偏移</source>
            <translation>Max offset</translation>
        </message>
        <message>
            <source>最大差异列</source>
            <translation>Largest difference column</translation>
        </message>
        <message>
            <source>最大差异行</source>
            <translation>Largest difference row</translation>
        </message>
        <message>
            <source>最大差异面积</source>
            <translation>Largest difference area</translation>
        </message>
        <message>
            <source>最大差异面积上限</source>
            <translation>Max single difference area</translation>
        </message>
        <message>
            <source>最大幅值</source>
            <translation>Max amplitude</translation>
        </message>
        <message>
            <source>最大形变</source>
            <translation>Max deformation</translation>
        </message>
        <message>
            <source>最大斑列</source>
            <translation>Largest blob column</translation>
        </message>
        <message>
            <source>最大斑行</source>
            <translation>Largest blob row</translation>
        </message>
        <message>
            <source>最大斑面积</source>
            <translation>Largest blob area</translation>
        </message>
        <message>
            <source>最大斑面积上限</source>
            <translation>Max single blob area</translation>
        </message>
        <message>
            <source>最大模块宽</source>
            <translation>Max module width</translation>
        </message>
        <message>
            <source>最大残差</source>
            <translation>Max residual</translation>
        </message>
        <message>
            <source>最大突变</source>
            <translation>Max jump</translation>
        </message>
        <message>
            <source>最大缩放</source>
            <translation>Max scale</translation>
        </message>
        <message>
            <source>最大节距</source>
            <translation>Max pitch</translation>
        </message>
        <message>
            <source>最大节距上限</source>
            <translation>Max pitch upper limit</translation>
        </message>
        <message>
            <source>最大读数减最小读数的上限——**均匀性本身**。上下限都合格但极差超了，说明这一条/这一圈不齐</source>
            <translation>Upper limit of the largest reading minus the smallest reading — **the uniformity itself**. If the upper and lower limits pass but the range is exceeded, this line / ring is uneven</translation>
        </message>
        <message>
            <source>最大转角</source>
            <translation>Max rotation</translation>
        </message>
        <message>
            <source>最大重叠</source>
            <translation>Max overlap</translation>
        </message>
        <message>
            <source>最大面积</source>
            <translation>Largest area</translation>
        </message>
        <message>
            <source>最宽</source>
            <translation>Widest</translation>
        </message>
        <message>
            <source>最宽划痕</source>
            <translation>Widest scratch</translation>
        </message>
        <message>
            <source>最宽划痕上限</source>
            <translation>Max scratch width</translation>
        </message>
        <message>
            <source>最小</source>
            <translation>Min</translation>
        </message>
        <message>
            <source>最小二乘</source>
            <translation>Least squares</translation>
        </message>
        <message>
            <source>最小二乘最快；其余是鲁棒法，有离群点时用</source>
            <translation>Least squares is fastest; the others are robust methods for data with outliers</translation>
        </message>
        <message>
            <source>最小二乘（极高）</source>
            <translation>Least squares (very high)</translation>
        </message>
        <message>
            <source>最小二乘（高）</source>
            <translation>Least squares (high)</translation>
        </message>
        <message>
            <source>最小位置</source>
            <translation>Min position</translation>
        </message>
        <message>
            <source>最小值</source>
            <translation>Minimum</translation>
        </message>
        <message>
            <source>最小区域</source>
            <translation>Min region</translation>
        </message>
        <message>
            <source>最小字符高</source>
            <translation>Min character height</translation>
        </message>
        <message>
            <source>最小对比度</source>
            <translation>Min contrast</translation>
        </message>
        <message>
            <source>最小模块宽</source>
            <translation>Min module width</translation>
        </message>
        <message>
            <source>最小段长</source>
            <translation>Min segment length</translation>
        </message>
        <message>
            <source>最小灰度差</source>
            <translation>Min gray-level difference</translation>
        </message>
        <message>
            <source>最小缩放</source>
            <translation>Min scale</translation>
        </message>
        <message>
            <source>最小节距</source>
            <translation>Min pitch</translation>
        </message>
        <message>
            <source>最小节距下限</source>
            <translation>Min pitch lower limit</translation>
        </message>
        <message>
            <source>最少点数</source>
            <translation>Min points</translation>
        </message>
        <message>
            <source>最强</source>
            <translation>Strongest</translation>
        </message>
        <message>
            <source>最短缺陷</source>
            <translation>Min defect length</translation>
        </message>
        <message>
            <source>最短轮廓</source>
            <translation>Min contour length</translation>
        </message>
        <message>
            <source>最短轮廓长度</source>
            <translation>Min contour length</translation>
        </message>
        <message>
            <source>最短长度</source>
            <translation>Min length</translation>
        </message>
        <message>
            <source>最粗金字塔层</source>
            <translation>Coarsest pyramid level</translation>
        </message>
        <message>
            <source>最近邻</source>
            <translation>Nearest neighbor</translation>
        </message>
        <message>
            <source>最长</source>
            <translation>Longest</translation>
        </message>
        <message>
            <source>最长划痕</source>
            <translation>Longest scratch</translation>
        </message>
        <message>
            <source>最长划痕上限</source>
            <translation>Max scratch length</translation>
        </message>
        <message>
            <source>最长缺陷</source>
            <translation>Longest defect</translation>
        </message>
        <message>
            <source>最长缺陷上限</source>
            <translation>Max defect length</translation>
        </message>
        <message>
            <source>最长长度</source>
            <translation>Max length</translation>
        </message>
        <message>
            <source>最高</source>
            <translation>Maximum</translation>
        </message>
        <message>
            <source>有料穴数</source>
            <translation>Occupied cavities</translation>
        </message>
        <message>
            <source>有符号 16 位</source>
            <translation>Signed 16-bit</translation>
        </message>
        <message>
            <source>有符号 32 位</source>
            <translation>Signed 32-bit</translation>
        </message>
        <message>
            <source>期望颜色</source>
            <translation>Expected colors</translation>
        </message>
        <message>
            <source>末对</source>
            <translation>Last pair</translation>
        </message>
        <message>
            <source>末边</source>
            <translation>Last edge</translation>
        </message>
        <message>
            <source>本拍示教</source>
            <translation>Taught this shot</translation>
        </message>
        <message>
            <source>本格均值与邻域中位数相差超过它就算缺陷。下限由照明渐变定——相邻格子之间本来就有的灰度差，要比它小</source>
            <translation>A cell counts as a defect when its mean differs from the neighborhood median by more than this. The lower bound is set by the lighting gradient: the gray-level difference that naturally exists between adjacent cells must be smaller than this value</translation>
        </message>
        <message>
            <source>本次值</source>
            <translation>Current value</translation>
        </message>
        <message>
            <source>本节点做的是**装机时定一次、之后不再动**的几何：相机装歪了转回来、装反了镜像回来、整幅缩小提速、斜着拍的梯形拉成矩形。要跟着零件走的几何（摆正、圆环展开、跟随基准的裁剪）请用「几何校正」</source>
            <translation>This node handles geometry that is **set once at installation and never changed afterwards**: rotating back a camera mounted crooked, mirroring back one mounted reversed, downscaling the whole image for speed, stretching an obliquely viewed trapezoid into a rectangle. For geometry that has to follow the part (alignment, annulus unwrapping, crops that follow the base), use "Rectify"</translation>
        </message>
        <message>
            <source>本轮动作</source>
            <translation>Current action</translation>
        </message>
        <message>
            <source>机器人</source>
            <translation>Robot</translation>
        </message>
        <message>
            <source>杂波上限</source>
            <translation>Max clutter</translation>
        </message>
        <message>
            <source>杂波分数</source>
            <translation>Clutter score</translation>
        </message>
        <message>
            <source>杂波分数（全部）</source>
            <translation>Clutter score (all)</translation>
        </message>
        <message>
            <source>杂波对比度</source>
            <translation>Clutter contrast</translation>
        </message>
        <message>
            <source>条</source>
            <translation>lines</translation>
        </message>
        <message>
            <source>条件</source>
            <translation>Condition</translation>
        </message>
        <message>
            <source>条件源</source>
            <translation>Condition source</translation>
        </message>
        <message>
            <source>条件源不等于比较值时执行</source>
            <translation>Run when the condition source does not equal the comparison value</translation>
        </message>
        <message>
            <source>条件源为假时执行</source>
            <translation>Run when the condition source is false</translation>
        </message>
        <message>
            <source>条件源为真时执行</source>
            <translation>Run when the condition source is true</translation>
        </message>
        <message>
            <source>条件源是多值字段时取第几个（从 1 数）。PLC 整块读寄存器时，型号往往不在第一个</source>
            <translation>Which value to take when the condition source is a multi-value field (counting from 1). When a PLC reads a whole block of registers, the model code is often not the first one</translation>
        </message>
        <message>
            <source>条件源等于比较值时执行</source>
            <translation>Run when the condition source equals the comparison value</translation>
        </message>
        <message>
            <source>条形（缺省）</source>
            <translation>Bar-shaped (default)</translation>
        </message>
        <message>
            <source>条数</source>
            <translation>Line count</translation>
        </message>
        <message>
            <source>条数上限</source>
            <translation>Max line count</translation>
        </message>
        <message>
            <source>来料（拍目标、拍对象或拍料）</source>
            <translation>Incoming (snap target, snap object or snap part)</translation>
        </message>
        <message>
            <source>来源</source>
            <translation>Source</translation>
        </message>
        <message>
            <source>来源文件</source>
            <translation>Source file</translation>
        </message>
        <message>
            <source>极值百分位</source>
            <translation>Extreme-value percentile</translation>
        </message>
        <message>
            <source>极差</source>
            <translation>Range</translation>
        </message>
        <message>
            <source>极差上限</source>
            <translation>Max range</translation>
        </message>
        <message>
            <source>极性</source>
            <translation>Polarity</translation>
        </message>
        <message>
            <source>构造成功</source>
            <translation>Constructed</translation>
        </message>
        <message>
            <source>构造线终点列</source>
            <translation>Constructed line end column</translation>
        </message>
        <message>
            <source>构造线终点行</source>
            <translation>Constructed line end row</translation>
        </message>
        <message>
            <source>构造线起点列</source>
            <translation>Constructed line start column</translation>
        </message>
        <message>
            <source>构造线起点行</source>
            <translation>Constructed line start row</translation>
        </message>
        <message>
            <source>查找</source>
            <translation>Search</translation>
        </message>
        <message>
            <source>查找个数</source>
            <translation>Find count</translation>
        </message>
        <message>
            <source>标准</source>
            <translation>Standard</translation>
        </message>
        <message>
            <source>标准差</source>
            <translation>Std dev</translation>
        </message>
        <message>
            <source>标准差上限</source>
            <translation>Std. dev. max</translation>
        </message>
        <message>
            <source>标准差系数</source>
            <translation>Std dev factor</translation>
        </message>
        <message>
            <source>标准（准）</source>
            <translation>Default (accurate)</translation>
        </message>
        <message>
            <source>标定</source>
            <translation>Calibration</translation>
        </message>
        <message>
            <source>标定文件内部一律毫米，这里只决定本节点输出与判定用什么单位</source>
            <translation>The calibration file always uses millimeters internally; this only sets the unit this node outputs and judges in</translation>
        </message>
        <message>
            <source>标定求解</source>
            <translation>Calibration Solve</translation>
        </message>
        <message>
            <source>标定走位</source>
            <translation>Calibration Moves</translation>
        </message>
        <message>
            <source>标称比例</source>
            <translation>Nominal scale</translation>
        </message>
        <message>
            <source>校正尺度</source>
            <translation>Scale correction</translation>
        </message>
        <message>
            <source>校正强度</source>
            <translation>Correction strength</translation>
        </message>
        <message>
            <source>校正掩码</source>
            <translation>Correction mask size</translation>
        </message>
        <message>
            <source>校正方式</source>
            <translation>Rectify mode</translation>
        </message>
        <message>
            <source>样本数</source>
            <translation>Sample count</translation>
        </message>
        <message>
            <source>样本数不到这个数时不判（ok 为真），免得刚开机一两个样本就报警</source>
            <translation>Below this sample count nothing is judged (ok is true), so one or two samples after start-up do not alarm</translation>
        </message>
        <message>
            <source>样本标准差（n−1）超过它报警：工艺不稳；至少 2 个样本才判</source>
            <translation>Alarms when the sample standard deviation (n−1) exceeds this: unstable process; judged from 2 samples on</translation>
        </message>
        <message>
            <source>样本落在 [良品下限, 良品上限] 里算「好」，用来算良率</source>
            <translation>A sample within [good min, good max] counts as "good"; used for the good ratio</translation>
        </message>
        <message>
            <source>格中心列</source>
            <translation>Cell center column</translation>
        </message>
        <message>
            <source>格中心行</source>
            <translation>Cell center row</translation>
        </message>
        <message>
            <source>格子列数</source>
            <translation>Grid columns</translation>
        </message>
        <message>
            <source>格子灰度差</source>
            <translation>Cell gray difference</translation>
        </message>
        <message>
            <source>格子行数</source>
            <translation>Grid rows</translation>
        </message>
        <message>
            <source>格子越细定位越准、也越容易被噪声带偏；格子必须比待检缺陷大，否则缺陷会占满整个邻域、与邻域的差就没了</source>
            <translation>Finer cells locate more precisely but are also more easily thrown off by noise; cells must be larger than the defects to detect, otherwise a defect fills its whole neighborhood and the difference from the neighborhood disappears</translation>
        </message>
        <message>
            <source>格数</source>
            <translation>Cells</translation>
        </message>
        <message>
            <source>框住要检的那一段边。**框里只能有想检的那条边**——算子不猜「该拟合哪一条」，猜错了现场根本看不出来。直线模式下长轴（phi 方向）要顺着边摆，**符号也由它定**：正 = 沿长轴方向的左侧，把 ROI 转 180° 就能翻过来</source>
            <translation>Frame the section of edge to inspect. **The frame must contain only the edge you want to inspect** — the tool does not guess "which one to fit", and a wrong guess would go completely unnoticed on the line. In line mode the long axis (phi direction) must run along the edge, and **it also sets the sign**: positive = the left side along the long axis; rotate the ROI by 180° to flip it</translation>
        </message>
        <message>
            <source>梯度能量</source>
            <translation>Gradient energy</translation>
        </message>
        <message>
            <source>梯度能量（Tenengrad）对边缘敏感，适合有明确边或纹理的面；灰度方差更稳但也会把「件本身花」算成清晰。两者都已对亮度归一</source>
            <translation>Gradient energy (Tenengrad) is sensitive to edges and suits surfaces with clear edges or texture; gray variance is steadier but also rates "a part that is mottled by nature" as sharp. Both are normalized for brightness</translation>
        </message>
        <message>
            <source>检查项</source>
            <translation>Check items</translation>
        </message>
        <message>
            <source>检测</source>
            <translation>Inspect</translation>
        </message>
        <message>
            <source>检测区域</source>
            <translation>Inspection region</translation>
        </message>
        <message>
            <source>检测框</source>
            <translation>Inspection box</translation>
        </message>
        <message>
            <source>检测范围</source>
            <translation>Inspection scope</translation>
        </message>
        <message>
            <source>椭圆</source>
            <translation>Ellipse</translation>
        </message>
        <message>
            <source>椭圆·fitzgibbon 非稳健</source>
            <translation>Ellipse · fitzgibbon (non-robust)</translation>
        </message>
        <message>
            <source>椭圆·ftukey 稳健</source>
            <translation>Ellipse · ftukey (robust)</translation>
        </message>
        <message>
            <source>椭圆区域</source>
            <translation>Ellipse region</translation>
        </message>
        <message>
            <source>椭圆有五个自由度（比圆多两个），点数要比找圆给得足；缺省 30 起步，长短轴差得多时往上加</source>
            <translation>An ellipse has five degrees of freedom (two more than a circle), so it needs more points than Find Circle; start from the default 30 and increase it when the major and minor axes differ a lot</translation>
        </message>
        <message>
            <source>槽</source>
            <translation>Slot</translation>
        </message>
        <message>
            <source>模块尺寸上限</source>
            <translation>Max module size</translation>
        </message>
        <message>
            <source>模块尺寸下限</source>
            <translation>Min module size</translation>
        </message>
        <message>
            <source>模型</source>
            <translation>Model</translation>
        </message>
        <message>
            <source>模型交付包</source>
            <translation>Model package</translation>
        </message>
        <message>
            <source>模型区域</source>
            <translation>Model region</translation>
        </message>
        <message>
            <source>模型对判出来的那一类有多大把握（0 ~ 1）。0 = 只看类别；要把「拿不准的合格」也挡下来就调高，比如 0.9</source>
            <translation>How sure the model is about the class it chose (0 ~ 1). 0 = judge by class only; raise it (e.g. 0.9) to also reject uncertain passes</translation>
        </message>
        <message>
            <source>模型文件</source>
            <translation>Model file</translation>
        </message>
        <message>
            <source>模型文件 (*.dfm);;所有文件 (*)</source>
            <translation>Model files (*.dfm);;All files (*)</translation>
        </message>
        <message>
            <source>模型文件 (*.gshm *.ncm *.dfm *.vam);;所有文件 (*)</source>
            <translation>Model files (*.gshm *.ncm *.dfm *.vam);;All files (*)</translation>
        </message>
        <message>
            <source>模型文件 (*.ncm);;所有文件 (*)</source>
            <translation>Model files (*.ncm);;All files (*)</translation>
        </message>
        <message>
            <source>模拟失败</source>
            <translation>Simulate failure</translation>
        </message>
        <message>
            <source>模拟耗时</source>
            <translation>Simulated delay</translation>
        </message>
        <message>
            <source>模板列表</source>
            <translation>Template list</translation>
        </message>
        <message>
            <source>模板名</source>
            <translation>Template name</translation>
        </message>
        <message>
            <source>模板名（全部）</source>
            <translation>Template names (all)</translation>
        </message>
        <message>
            <source>模板平滑</source>
            <translation>Template smoothing</translation>
        </message>
        <message>
            <source>模板提取</source>
            <translation>Template extraction</translation>
        </message>
        <message>
            <source>模板算子</source>
            <translation>Template</translation>
        </message>
        <message>
            <source>模糊半径</source>
            <translation>Blur radius</translation>
        </message>
        <message>
            <source>横排（沿列向分格）</source>
            <translation>Horizontal row (cells along columns)</translation>
        </message>
        <message>
            <source>横竖两个方向的梯度怎么合成一个幅值。绝对值之和快约一倍，但对 45° 方向的边会高估约 40%；要各方向一视同仁就选平方和开方</source>
            <translation>How the horizontal and vertical gradients are combined into one amplitude. Sum of absolute values is about twice as fast but overestimates edges at 45° by about 40%; to treat all directions equally, choose root of sum of squares</translation>
        </message>
        <message>
            <source>横轴是角度。整圈 360° 配 720 就是每 0.5° 一列——要量圆周方向的尺寸时，这个比例决定了角分辨率</source>
            <translation>The horizontal axis is the angle. A full 360° mapped to 720 gives one column per 0.5° — when measuring sizes along the circumference, this ratio sets the angular resolution</translation>
        </message>
        <message>
            <source>正反转各转多少度（求旋转中心：转得越大越准，但 Mark 不能转出视野）</source>
            <translation>Degrees to rotate each way (for the rotation center: the larger, the more accurate, but the Mark must not rotate out of view)</translation>
        </message>
        <message>
            <source>正向·最强</source>
            <translation>Positive · strongest</translation>
        </message>
        <message>
            <source>正弦带通频率</source>
            <translation>Sine band-pass frequency</translation>
        </message>
        <message>
            <source>残差 D</source>
            <translation>Residual D</translation>
        </message>
        <message>
            <source>残差 RMS</source>
            <translation>Residual RMS</translation>
        </message>
        <message>
            <source>残差 RMS 上限</source>
            <translation>Residual RMS max</translation>
        </message>
        <message>
            <source>残差 X</source>
            <translation>Residual X</translation>
        </message>
        <message>
            <source>残差 X 的绝对值不超过它算合格</source>
            <translation>Passes when |residual X| does not exceed this</translation>
        </message>
        <message>
            <source>残差 Y</source>
            <translation>Residual Y</translation>
        </message>
        <message>
            <source>残差 Y 的绝对值不超过它算合格</source>
            <translation>Passes when |residual Y| does not exceed this</translation>
        </message>
        <message>
            <source>残差绝对值超过它才算缺陷。取值要盖过正常的边缘抖动（完好件上的 fitResidual 是参考）</source>
            <translation>Only residuals whose absolute value exceeds this count as defects. Set it above the normal edge jitter (fitResidual on a good part is the reference)</translation>
        </message>
        <message>
            <source>残差角的绝对值不超过它算合格</source>
            <translation>Passes when |residual angle| does not exceed this</translation>
        </message>
        <message>
            <source>每个光源与相机光轴的夹角。官方经验值 30~60 度：太小则明暗差异不足、太大则阴影过重。个数必须与输入图一致</source>
            <translation>The angle between each light and the camera's optical axis. The official rule of thumb is 30~60 degrees: too small gives too little light/dark difference, too large gives heavy shadows. The count must match the input images</translation>
        </message>
        <message>
            <source>每个字与字模不一样的像素数，取差得最多的那个字来判。缺省 20：一个 5×5 的墨点或断一小截笔画就超</source>
            <translation>The number of pixels in which a character differs from its template; the worst character is judged. Default 20: a 5×5 ink dot or a short break in a stroke exceeds it</translation>
        </message>
        <message>
            <source>每个扇区垂直于边的搜索半长：期望矩形与真实边可能差多少，这个数就要罩得住；但别大到把相邻那条边也扫进来（上限是短边长的一半）</source>
            <translation>Search half-length of each sector perpendicular to the edge: it must cover how far the real edge may be from the expected rectangle, but not be so large that it also sweeps in the adjacent edge (the upper bound is half the short side)</translation>
        </message>
        <message>
            <source>每个扇区沿边方向的半宽，与拟合直线同义。垂直方向的搜索半长取的是 ROI 的短轴 len2</source>
            <translation>Half-width of each sector along the edge, same meaning as in Fit Line. The perpendicular search half-length is taken from the ROI's short axis len2</translation>
        </message>
        <message>
            <source>每个缺陷类的面积都不许超过它（一个上限管全部缺陷类，第 0 类是背景不计）。缺省 0 = 一个缺陷像素都不许有；允许小瑕疵就调大，同时配合「最小区域」滤碎点</source>
            <translation>No defect class may cover a larger area than this (one limit for all defect classes; class 0 is the background and does not count). Default 0 = not a single defect pixel is allowed; raise it to tolerate small flaws, together with "Min region" to filter out specks</translation>
        </message>
        <message>
            <source>每个都在限内</source>
            <translation>All within limits</translation>
        </message>
        <message>
            <source>每个量测扇区沿**法向**的搜索半长：期望椭圆与真实轮廓可能差多少，这个数就要罩得住</source>
            <translation>Search half-length of each measure sector along the **normal**: it must cover how far the real contour may be from the expected ellipse</translation>
        </message>
        <message>
            <source>每件学多少（推荐 0.15–0.25；越大越快、越抖）</source>
            <translation>How much to learn per part (0.15–0.25 recommended; larger is faster but noisier)</translation>
        </message>
        <message>
            <source>每条剖面长度</source>
            <translation>Length per profile</translation>
        </message>
        <message>
            <source>每步下发后等到位的超时</source>
            <translation>Timeout waiting for in-position after each move</translation>
        </message>
        <message>
            <source>每步到位后等多久再拍（让平台振动停下来）</source>
            <translation>How long to wait after each move is in position before capturing (lets the stage vibration settle)</translation>
        </message>
        <message>
            <source>每步拍照的等图超时</source>
            <translation>Timeout waiting for the image at each step</translation>
        </message>
        <message>
            <source>每轮下发后等到位的超时</source>
            <translation>Timeout waiting for in-position after each round's move</translation>
        </message>
        <message>
            <source>每轮拍对象的等图超时</source>
            <translation>Timeout waiting for the object image in each round</translation>
        </message>
        <message>
            <source>比值</source>
            <translation>Ratio</translation>
        </message>
        <message>
            <source>比值（左÷右）</source>
            <translation>Ratio (left ÷ right)</translation>
        </message>
        <message>
            <source>比它小的连通块不计（碎点、噪声），按原图像素算。模型输入比原图小时，模型上的一个像素在原图上就是一小块，碎点起步就有好几个像素</source>
            <translation>Connected blobs smaller than this are ignored (specks, noise), measured in original-image pixels. When the model input is smaller than the image, one model pixel covers a small patch of the image, so even a speck is several pixels</translation>
        </message>
        <message>
            <source>比对</source>
            <translation>Compare</translation>
        </message>
        <message>
            <source>比对文本</source>
            <translation>Expected text</translation>
        </message>
        <message>
            <source>比较值</source>
            <translation>Compare value</translation>
        </message>
        <message>
            <source>比这短的不算划痕——纹理本身的短脊线全靠它滤掉，这是本节点最要紧的一个数</source>
            <translation>Anything shorter than this is not a scratch — the texture's own short ridges are filtered out by it alone; this is the most important number in this node</translation>
        </message>
        <message>
            <source>毛刺高度</source>
            <translation>Burr height</translation>
        </message>
        <message>
            <source>毛刺高度上限</source>
            <translation>Max burr height</translation>
        </message>
        <message>
            <source>毫秒。一次匹配最多跑这么久，超时按「定位失败」；上限 3000 保证急停后 3 秒内停下</source>
            <translation>Milliseconds. One match runs at most this long; a timeout counts as "locate failed". The 3000 ceiling guarantees stopping within 3 s after an emergency stop</translation>
        </message>
        <message>
            <source>毫秒；0 = 自动（10 秒兜底）。超时按「未找到」处理，绝不无限期等待</source>
            <translation>Milliseconds; 0 = auto (10 s fallback). A timeout is treated as "Not found"; it never waits indefinitely</translation>
        </message>
        <message>
            <source>毫秒；0 = 自动（10 秒兜底）。超时按「没扫完」判 NG，绝不无限期等待</source>
            <translation>Milliseconds; 0 = automatic (10 s fallback). A timeout counts as "not finished scanning" and judges NG — never waits indefinitely</translation>
        </message>
        <message>
            <source>毫秒；0 = 自动（10 秒兜底）。超时按「没找完」判 NG，绝不无限期等待</source>
            <translation>Milliseconds; 0 = automatic (10 s fallback). A timeout counts as "not finished finding" and judges NG — never waits indefinitely</translation>
        </message>
        <message>
            <source>毫秒；0 = 自动（10 秒兜底）。超时按业务 NG 处理（没提完边），绝不无限期等待</source>
            <translation>Milliseconds; 0 = automatic (10 s fallback). A timeout is a business NG (edges not fully extracted) — never waits indefinitely</translation>
        </message>
        <message>
            <source>毫米 mm</source>
            <translation>Millimeter mm</translation>
        </message>
        <message>
            <source>水平 + 垂直</source>
            <translation>Horizontal + vertical</translation>
        </message>
        <message>
            <source>水平（左右）</source>
            <translation>Horizontal (left-right)</translation>
        </message>
        <message>
            <source>求精时正反转的角度</source>
            <translation>Angle to rotate each way during refinement</translation>
        </message>
        <message>
            <source>求精次数</source>
            <translation>Refine count</translation>
        </message>
        <message>
            <source>求精角</source>
            <translation>Refine angle</translation>
        </message>
        <message>
            <source>求解</source>
            <translation>Solve</translation>
        </message>
        <message>
            <source>求解分支</source>
            <translation>Solve branch</translation>
        </message>
        <message>
            <source>求解方法</source>
            <translation>Solve method</translation>
        </message>
        <message>
            <source>汇总</source>
            <translation>Aggregate</translation>
        </message>
        <message>
            <source>沿路径均匀找几个点。点距 = 路径长 ÷ (点数 − 1)，要比想抓的最小缺口窄一半以上——缺口只落在一个点上会被「缺陷最短点数」当噪声滤掉</source>
            <translation>How many points to probe evenly along the path. Spacing = path length ÷ (points − 1); keep it under half of the smallest chip you want to catch — a chip that hits only one point is filtered out as noise by "Min defect points"</translation>
        </message>
        <message>
            <source>沿路径方向每个点「多厚」：大一点抗噪，但会把窄缺口平均掉——不宜超过点距的一半</source>
            <translation>How "thick" each point is along the path: larger resists noise but averages narrow chips away — keep it under half of the point spacing</translation>
        </message>
        <message>
            <source>沿路径方向的半宽，相当于每个卡尺「多厚」。大一点更抗噪，但会把这一段内的变化平均掉——量均匀性时它不宜超过相邻卡尺间距的一半，否则相邻两个会互相重叠、读数不独立</source>
            <translation>Half-width along the path direction, i.e. how "thick" each caliper is. Larger resists noise better but averages out the variation within the segment — when measuring uniformity it should not exceed half the spacing between adjacent calipers, otherwise neighbors overlap and their readings are not independent</translation>
        </message>
        <message>
            <source>沿轮廓累加每点的梯度幅值，低于它的整条扔掉——专治「又短又弱」的纹理碎边（长度筛只看长短、低阈只看单点亮度，都放行它）。0 = 自动：按「平均幅值 ≥ 1.5 × 轮廓低阈」卡——低阈管单点底线，真边的平均亮度应当明显高过底线，纹理碎边正是全程贴着底线过来的。自动档**与长度无关**（否则会把「最短轮廓长度」变成哑钮）。填非 0 = 按绝对幅值和理解，不再做长度归一</source>
            <translation>The gradient amplitudes of all points along a contour are summed, and contours below this are discarded whole — aimed at "short and weak" texture fragments (the length filter only looks at length and the low threshold only at single-point strength, so both let them through). 0 = auto: the cut is "mean amplitude ≥ 1.5 × contour low threshold" — the low threshold sets the per-point floor, a real edge's mean strength should be clearly above that floor, while texture fragments hug the floor all the way. The auto setting is **independent of length** (otherwise it would turn "Min contour length" into a dead knob). A non-zero value is taken as an absolute amplitude sum, with no length normalization</translation>
        </message>
        <message>
            <source>沿这条路径逐点找边，量测方向**垂直于路径**——圆弧上就是径向。直边（板边、封口、焊缝边）用直线，圆边（瓶口、垫圈、孔口）用圆弧</source>
            <translation>Edges are probed point by point along this path, measuring **perpendicular to the path** — radially on an arc. Use a line for straight edges (board edges, seals, weld edges) and an arc for round ones (bottle mouths, washers, hole rims)</translation>
        </message>
        <message>
            <source>沿量测方向（垂直路径）的半长。要罩得住特征可能出现的整个范围，但别大到把邻近的别的边也扫进来</source>
            <translation>Half-length along the measure direction (perpendicular to the path). It must cover the whole range where the feature may appear, but not be so large that it sweeps in other nearby edges</translation>
        </message>
        <message>
            <source>沿量测方向（垂直路径）的半长：要罩得住缺口 / 毛刺的深度，别大到扫进邻近的别的边</source>
            <translation>Half-length along the measuring direction (perpendicular to the path): must cover the depth of chips / burrs, but not so large that it reaches neighboring edges</translation>
        </message>
        <message>
            <source>泊松（缺省，最稳）</source>
            <translation>Poisson (default, most stable)</translation>
        </message>
        <message>
            <source>法线·列分量</source>
            <translation>Normal · column component</translation>
        </message>
        <message>
            <source>法线·行分量</source>
            <translation>Normal · row component</translation>
        </message>
        <message>
            <source>浅底深码</source>
            <translation>Dark on light</translation>
        </message>
        <message>
            <source>测量</source>
            <translation>Measure</translation>
        </message>
        <message>
            <source>浓淡检测</source>
            <translation>Intensity Check</translation>
        </message>
        <message>
            <source>深底浅码</source>
            <translation>Light on dark</translation>
        </message>
        <message>
            <source>深度 OCR（免训练）</source>
            <translation>Deep OCR (no training)</translation>
        </message>
        <message>
            <source>深度图</source>
            <translation>Depth map</translation>
        </message>
        <message>
            <source>深度模型</source>
            <translation>Deep model</translation>
        </message>
        <message>
            <source>混合</source>
            <translation>Mixed</translation>
        </message>
        <message>
            <source>清掉零星像素，0 = 不做。**在连通域之前**做——先删碎点再数个数，才不会把噪点数进来</source>
            <translation>Removes stray pixels; 0 = off. It runs **before connected-region analysis** — remove specks first and then count, so noise is not counted</translation>
        </message>
        <message>
            <source>清晰度</source>
            <translation>Sharpness</translation>
        </message>
        <message>
            <source>清晰度下限</source>
            <translation>Min sharpness</translation>
        </message>
        <message>
            <source>清晰度判据</source>
            <translation>Sharpness criterion</translation>
        </message>
        <message>
            <source>清晰度复核</source>
            <translation>Sharpness check</translation>
        </message>
        <message>
            <source>清晰度算法</source>
            <translation>Sharpness metric</translation>
        </message>
        <message>
            <source>清晰度阈值</source>
            <translation>Sharpness threshold</translation>
        </message>
        <message>
            <source>清空历史（数字加 1 即清空）</source>
            <translation>Clear history (add 1 to clear)</translation>
        </message>
        <message>
            <source>清空训练计数</source>
            <translation>Clear training counter</translation>
        </message>
        <message>
            <source>滞后阈值上限。常取低阈的 2~3 倍；必须 ≥ 低阈</source>
            <translation>Upper hysteresis threshold. Usually 2~3 times the low threshold; must be ≥ the low threshold</translation>
        </message>
        <message>
            <source>滞后阈值下限。低阈与高阈之间的边缘只有连着高阈边才保留——断头的轮廓靠它接起来</source>
            <translation>Lower hysteresis threshold. Edges between the low and high thresholds are kept only if connected to a high-threshold edge — this is how broken contours get joined</translation>
        </message>
        <message>
            <source>滞后阈值的上限：幅值高于它的一定是边。常取低阈的 2~3 倍</source>
            <translation>Upper hysteresis threshold: anything with an amplitude above it is definitely an edge. Usually 2~3 times the low threshold</translation>
        </message>
        <message>
            <source>滞后阈值的下限：幅值低于它的一律不是边。低阈与高阈之间的像素**只有连着高阈边**才被接上去，断头的边就是靠这个接起来的</source>
            <translation>Lower hysteresis threshold: anything with an amplitude below it is never an edge. Pixels between the low and high thresholds are joined in **only if connected to a high-threshold edge**; this is how broken edges get connected</translation>
        </message>
        <message>
            <source>滞后阈值的低档：线段能延伸到多弱的地方。σ 越大二阶导越小，两个阈值都要跟着调低</source>
            <translation>Low hysteresis threshold: how weak a line may become and still be extended. The larger σ, the smaller the second derivative, so both thresholds must be lowered accordingly</translation>
        </message>
        <message>
            <source>滞后阈值的高档：一条线至少要有一点比它强才算数。**必须 ≥ 低阈值**。书 16.2 用 calculate_lines_gauss_parameters 从线宽与对比度反推这两个数</source>
            <translation>High hysteresis threshold: a line counts only if at least one of its points is stronger than this. **Must be ≥ the low threshold**. Book 16.2 uses calculate_lines_gauss_parameters to derive both numbers from line width and contrast</translation>
        </message>
        <message>
            <source>灰度 (R+2G+B)/4</source>
            <translation>Gray (R+2G+B)/4</translation>
        </message>
        <message>
            <source>灰度 ≤ 它就算被压黑。暗部一旦压到底，后面再怎么拉伸也只是放大量化台阶</source>
            <translation>Gray levels ≤ this count as shadow-clipped (crushed to black). Once the shadows bottom out, any later stretching only magnifies the quantization steps</translation>
        </message>
        <message>
            <source>灰度 ≥ 它就算被削顶。**缺省 250 不是 255**：很多相机的实际天花板低于 255，照 255 判会得到「零削顶」的假结论。设置前先看一眼直方图最右端堆在哪一格，就填那一格减 2</source>
            <translation>Gray levels ≥ this count as highlight-clipped.**The default is 250, not 255**: many cameras' real ceiling is below 255, and judging at 255 gives a false "zero clipping" result. Before setting it, check which bin the right end of the histogram piles up in and enter that bin minus 2</translation>
        </message>
        <message>
            <source>灰度上限</source>
            <translation>Max gray level</translation>
        </message>
        <message>
            <source>灰度下限</source>
            <translation>Min gray level</translation>
        </message>
        <message>
            <source>灰度剖面</source>
            <translation>Gray profile</translation>
        </message>
        <message>
            <source>灰度匹配</source>
            <translation>Gray Match</translation>
        </message>
        <message>
            <source>灰度区间</source>
            <translation>Gray range</translation>
        </message>
        <message>
            <source>灰度区间方式：只有落在 [下限, 上限] 之间的像素算前景（极性对这一档不起作用）</source>
            <translation>Gray range mode: only pixels within [min, max] count as foreground (polarity has no effect in this mode)</translation>
        </message>
        <message>
            <source>灰度反差；花、有刮伤、有颗粒时会升（书表 9.1：花区 11.06，平区 0.59）</source>
            <translation>Gray-level contrast; it rises when the surface is mottled, scratched or grainy (book table 9.1: mottled area 11.06, flat area 0.59)</translation>
        </message>
        <message>
            <source>灰度均值</source>
            <translation>Mean gray level</translation>
        </message>
        <message>
            <source>灰度差的下限。它是**噪声地板**：再稳的地方也要差这么多才算缺陷，防止方差极小的区域（比如一片纯色）把一点点噪声报成缺陷</source>
            <translation>Lower limit of the gray difference. It is the **noise floor**: even in the most stable areas the difference must reach this to count as a defect, which keeps regions with tiny variance (such as a solid color) from reporting a little noise as a defect</translation>
        </message>
        <message>
            <source>灰度差的下限（噪声地板）：笔画中间、底上这些平的地方，差过它才算不一样。印刷浓淡波动大就调大</source>
            <translation>Lower bound of the gray difference (noise floor): on flat areas such as stroke interiors and the background, only a larger difference counts. Raise it if print darkness varies a lot</translation>
        </message>
        <message>
            <source>灰度底帽</source>
            <translation>Gray bottom-hat</translation>
        </message>
        <message>
            <source>灰度形态学</source>
            <translation>Gray morphology</translation>
        </message>
        <message>
            <source>灰度方差</source>
            <translation>Gray variance</translation>
        </message>
        <message>
            <source>灰度映射</source>
            <translation>Gray mapping</translation>
        </message>
        <message>
            <source>灰度标准差</source>
            <translation>Gray std dev</translation>
        </message>
        <message>
            <source>灰度级数</source>
            <translation>Gray levels</translation>
        </message>
        <message>
            <source>灰度顶帽</source>
            <translation>Gray top-hat</translation>
        </message>
        <message>
            <source>灰度高于（亮前景）或低于（暗前景）它的算前景</source>
            <translation>Pixels with a gray level above it (light foreground) or below it (dark foreground) count as foreground</translation>
        </message>
        <message>
            <source>点</source>
            <translation>Point</translation>
        </message>
        <message>
            <source>点 + 角度</source>
            <translation>Point + angle</translation>
        </message>
        <message>
            <source>点+角度：取它的角度字段；两点：取它的 row/col 当第二个点</source>
            <translation>Point + angle: its angle field is used; Two points: its row/col is used as the second point</translation>
        </message>
        <message>
            <source>点不够就不拟合（业务 NG）；圆至少按 3 算、直线至少按 2 算</source>
            <translation>With too few points there is no fit (business NG); a circle needs at least 3, a line at least 2</translation>
        </message>
        <message>
            <source>点半宽</source>
            <translation>Point half-width</translation>
        </message>
        <message>
            <source>点号</source>
            <translation>Point</translation>
        </message>
        <message>
            <source>点数</source>
            <translation>Points</translation>
        </message>
        <message>
            <source>点数上限</source>
            <translation>Point count max</translation>
        </message>
        <message>
            <source>点数下限</source>
            <translation>Point count min</translation>
        </message>
        <message>
            <source>点数超过它就不画每个量测框（只画路径、边的走势与缺陷段）</source>
            <translation>Above this many points the individual measure boxes are not drawn (only the path, the edge trend and the defects)</translation>
        </message>
        <message>
            <source>点来自</source>
            <translation>Points from</translation>
        </message>
        <message>
            <source>点落在这个半径上、沿径向找边——半径取边的大致位置，搜索半长罩住边可能偏到的范围</source>
            <translation>Points lie on this radius and probe radially — set the radius to the approximate edge position and let the search half-length cover how far the edge may wander</translation>
        </message>
        <message>
            <source>点阵 数字+大写（配合闭运算 5~9）</source>
            <translation>Dot matrix digits + uppercase (use closing 5~9)</translation>
        </message>
        <message>
            <source>点阵/喷码字体设 5~9 把点连成字符；连续印刷字体保持 1</source>
            <translation>For dot-matrix / inkjet fonts set 5~9 to join the dots into characters; keep 1 for continuously printed fonts</translation>
        </message>
        <message>
            <source>点集拟合</source>
            <translation>Fit points</translation>
        </message>
        <message>
            <source>照度均匀化</source>
            <translation>Illumination equalization</translation>
        </message>
        <message>
            <source>熵</source>
            <translation>Entropy</translation>
        </message>
        <message>
            <source>物理量</source>
            <translation>Physical value</translation>
        </message>
        <message>
            <source>特征区域形状</source>
            <translation>Feature region shape</translation>
        </message>
        <message>
            <source>理想几何</source>
            <translation>Ideal geometry</translation>
        </message>
        <message>
            <source>生长与分水岭给出的是一片片均匀区，**哪些算斑**靠它挑：区域均值比整个 ROI 的均值暗/亮至少这么多才算。背景区因此被排除。0 = 只按极性方向挑、不设门槛</source>
            <translation>Region growing and watershed produce uniform patches; **which of them count as blobs** is decided by this: a region's mean must be darker/brighter than the whole ROI's mean by at least this much. Background regions are excluded this way. 0 = select by polarity direction only, with no threshold</translation>
        </message>
        <message>
            <source>生长光栅</source>
            <translation>Grow raster</translation>
        </message>
        <message>
            <source>生长容差</source>
            <translation>Grow tolerance</translation>
        </message>
        <message>
            <source>生长最小像素</source>
            <translation>Grow min pixels</translation>
        </message>
        <message>
            <source>用引擎变量补偿表里的第几组（0–24）；补偿量本身随品种存，在检查器里改</source>
            <translation>Which group of the engine-variable offset table to use (0–24); the offsets themselves are stored per product and edited in the inspector</translation>
        </message>
        <message>
            <source>用极性</source>
            <translation>Use polarity</translation>
        </message>
        <message>
            <source>用的位置</source>
            <translation>Position used</translation>
        </message>
        <message>
            <source>用途</source>
            <translation>Role</translation>
        </message>
        <message>
            <source>由「把这一帧设为基准」按钮写，不手填。老方案没有这个键时，参考位姿有一项不为缺省就算已设</source>
            <translation>Written by the "Set this frame as base" button, not by hand. In older recipes without this key, the reference pose counts as set when any of its values differs from the default</translation>
        </message>
        <message>
            <source>画卡尺框</source>
            <translation>Draw calipers</translation>
        </message>
        <message>
            <source>画在**标准件**图上。开着「按基准摆正」时比对在摆正后的图上做，框自动跟着零件走。框整个在图外判配置错误——不会悄悄全判合格</source>
            <translation>Draw it on the **golden sample** image. With "Align by base" on, the comparison runs on the aligned image and the region follows the part automatically. A region entirely outside the image is a configuration error — it never silently passes everything</translation>
        </message>
        <message>
            <source>画布上这套模板参数（顶层）此刻属于「品种模板」里的哪一份："品种下标/槽号"（槽 0 = 模板 0，1..4 = 候补）。界面「按品种编辑模板」记的，运行不看</source>
            <translation>Which template in "Product templates" the top-level template parameters on the canvas currently belong to: "product index/slot" (slot 0 = template 0, 1..4 = candidates). Kept by the per-product template editor; not used at run time</translation>
        </message>
        <message>
            <source>留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，正则判「是不是这一类」——换型时料号会变而格式不变。**整串匹配**，不是找子串</source>
            <translation>Empty = no check. It is not the same as "Expected text": expected text checks "is it this exact one", the regex checks "is it this kind" — on a changeover the part number changes but the format does not. **Whole-string match**, not a substring search</translation>
        </message>
        <message>
            <source>留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，正则判「是不是这一类」——换型时料号会变而格式不变，正则才是能长期挂着的那条。**整串匹配**（不是找子串）</source>
            <translation>Empty = no check. It is not the same as "Expected text": expected text checks "is it this exact one", the regex checks "is it this kind" — on a changeover the part number changes but the format does not, so the regex is the check that can stay in place long-term. **Whole-string match** (not a substring search)</translation>
        </message>
        <message>
            <source>留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，正则判「是不是这一类」。OCR 上它比读码更有用——**认错一个字往往仍然像个合法料号**，格式约束能把「O 认成 0」这类错挡下来。**整串匹配**，不是找子串</source>
            <translation>Empty = no check. It is not the same as "Expected text": expected text checks "is it this exact one", the regex checks "is it this kind". It is even more useful for OCR than for code reading — **a single misread character often still looks like a valid part number**, and a format constraint catches errors such as "O read as 0". **Whole-string match**, not a substring search</translation>
        </message>
        <message>
            <source>白参考反射率</source>
            <translation>White reference reflectance</translation>
        </message>
        <message>
            <source>白顶帽</source>
            <translation>White top-hat</translation>
        </message>
        <message>
            <source>目标</source>
            <translation>Target</translation>
        </message>
        <message>
            <source>目标 X</source>
            <translation>Target X</translation>
        </message>
        <message>
            <source>目标 Y</source>
            <translation>Target Y</translation>
        </message>
        <message>
            <source>目标宽</source>
            <translation>Target width</translation>
        </message>
        <message>
            <source>目标沿用对象标定</source>
            <translation>Target reuses object calibration</translation>
        </message>
        <message>
            <source>目标补偿</source>
            <translation>Target offset</translation>
        </message>
        <message>
            <source>目标角</source>
            <translation>Target angle</translation>
        </message>
        <message>
            <source>目标轴位 D</source>
            <translation>Target axis D</translation>
        </message>
        <message>
            <source>目标轴位 X</source>
            <translation>Target axis X</translation>
        </message>
        <message>
            <source>目标轴位 Y</source>
            <translation>Target axis Y</translation>
        </message>
        <message>
            <source>目标长</source>
            <translation>Target length</translation>
        </message>
        <message>
            <source>直径</source>
            <translation>Diameter</translation>
        </message>
        <message>
            <source>直径上限</source>
            <translation>Max diameter</translation>
        </message>
        <message>
            <source>直径下限</source>
            <translation>Min diameter</translation>
        </message>
        <message>
            <source>直方图</source>
            <translation>Histogram</translation>
        </message>
        <message>
            <source>直方图均衡</source>
            <translation>Histogram equalization</translation>
        </message>
        <message>
            <source>直线</source>
            <translation>Line</translation>
        </message>
        <message>
            <source>直线·huber 稳健</source>
            <translation>Line · huber (robust)</translation>
        </message>
        <message>
            <source>直线·regression 非稳健</source>
            <translation>Line · regression (non-robust)</translation>
        </message>
        <message>
            <source>直线·tukey 稳健</source>
            <translation>Line · tukey (robust)</translation>
        </message>
        <message>
            <source>直线区域</source>
            <translation>Line region</translation>
        </message>
        <message>
            <source>直线度</source>
            <translation>Straightness</translation>
        </message>
        <message>
            <source>直线度上限</source>
            <translation>Max straightness</translation>
        </message>
        <message>
            <source>相乘 A×B</source>
            <translation>Multiply A×B</translation>
        </message>
        <message>
            <source>相似度</source>
            <translation>Min similarity</translation>
        </message>
        <message>
            <source>相似（4）</source>
            <translation>Similarity (4)</translation>
        </message>
        <message>
            <source>相关性</source>
            <translation>Correlation</translation>
        </message>
        <message>
            <source>相关性下限</source>
            <translation>Min correlation</translation>
        </message>
        <message>
            <source>相减 A−B</source>
            <translation>Subtract A−B</translation>
        </message>
        <message>
            <source>相加 A+B</source>
            <translation>Add A+B</translation>
        </message>
        <message>
            <source>相对基准坐标系。第一个卡尺落在起点、最后一个落在终点，其余等距排在中间</source>
            <translation>Relative to the base coordinate system. The first caliper sits at the start point, the last at the end point, and the rest are evenly spaced in between</translation>
        </message>
        <message>
            <source>相对基准坐标系。路径沿着要查的那条边画、落在边的附近：第一个点落在起点、最后一个落在终点</source>
            <translation>Relative to the base coordinate system. Draw the path along the edge to inspect, close to it: the first point is at the start, the last at the end</translation>
        </message>
        <message>
            <source>相对基准坐标系的期望圆：圆心与半径</source>
            <translation>Expected circle relative to the base coordinate system: center and radius</translation>
        </message>
        <message>
            <source>相对基准坐标系的期望椭圆，画出来是外接矩形：phi 为弧度，len1 = 沿 phi 的长半轴、len2 = 短半轴</source>
            <translation>Expected ellipse relative to the base coordinate system, drawn as its bounding rectangle: phi in radians, len1 = semi-major axis along phi, len2 = semi-minor axis</translation>
        </message>
        <message>
            <source>相对基准坐标系的期望直线：长轴沿边、短轴是垂直搜索半宽</source>
            <translation>Expected line relative to the base coordinate system: the long axis runs along the edge, the short axis is the perpendicular search half-width</translation>
        </message>
        <message>
            <source>相对基准坐标系的期望矩形：phi 为弧度，len1 = 沿 phi 的半边长、len2 = 垂直方向半边长。**这个框的角度同时也是角度判定的参考角**——示教时摆正它就够了</source>
            <translation>Expected rectangle relative to the base coordinate system: phi in radians, len1 = half side length along phi, len2 = half side length perpendicular to it. **This box's angle is also the reference angle for the angle check** — just align it when teaching</translation>
        </message>
        <message>
            <source>相对基准坐标系的轴对齐矩形。注意裁剪出来的图**自带新原点**：下游坐标是裁剪图里的坐标，不是原图的</source>
            <translation>Axis-aligned rectangle relative to the base coordinate system. Note that the cropped image **has its own new origin**: downstream coordinates are in the cropped image, not the original one</translation>
        </message>
        <message>
            <source>相对基准坐标系：接了位置修正或形状匹配之后，圆心会跟着零件走</source>
            <translation>Relative to the base coordinate system: with Position Correction or Shape Match upstream, the center follows the part</translation>
        </message>
        <message>
            <source>相对基准坐标系：长轴（len1）沿这条边、短轴（len2）是垂直搜索半宽。**框要摆在顶点的一侧、不要跨过顶点**——跨过去的话拟合会把另一条边的点也吃进来</source>
            <translation>Relative to the base coordinate system: the long axis (len1) runs along this edge, the short axis (len2) is the perpendicular search half-width. **Place the box on one side of the corner, not across it** — otherwise the fit also takes in points from the other edge</translation>
        </message>
        <message>
            <source>相对基准坐标系；phi 为弧度，len1 沿量测方向的半长</source>
            <translation>Relative to the base coordinate system; phi in radians, len1 is the half-length along the measure direction</translation>
        </message>
        <message>
            <source>相对训练域重心，参考图方向，像素</source>
            <translation>Relative to the centroid of the training region, in reference-image orientation, in pixels</translation>
        </message>
        <message>
            <source>相机</source>
            <translation>Camera</translation>
        </message>
        <message>
            <source>相机基准 D</source>
            <translation>Camera base D</translation>
        </message>
        <message>
            <source>相机基准 X</source>
            <translation>Camera base X</translation>
        </message>
        <message>
            <source>相机基准 Y</source>
            <translation>Camera base Y</translation>
        </message>
        <message>
            <source>相机装在反射镜后面、或从工件背面拍时，图是左右颠倒的，选「左右翻转」</source>
            <translation>When the camera sits behind a mirror or shoots the part from the back, the image is reversed left to right; choose "Flip left-right"</translation>
        </message>
        <message>
            <source>相机送来的是未解的 Bayer 原始图（8 位单通道）时，按相机的像素格式（首行前两个像素）选排列，在旋转之前解成彩色（双线性，近似 BV）。相机层已出彩色时不起作用；黑白相机选「不解」</source>
            <translation>When the camera delivers raw Bayer images (8-bit single channel), choose the pattern from the camera pixel format (the first two pixels of the first row); the image is demosaiced to color before rotation (bilinear, approximates BV). No effect when the camera layer already delivers color; choose "Do not demosaic" for monochrome cameras</translation>
        </message>
        <message>
            <source>相机采集</source>
            <translation>Camera acquisition</translation>
        </message>
        <message>
            <source>相机采集：用相机（或模拟相机）送来的帧；单张图片：每轮都用下面那张盘上的图；图片文件夹：扫目录里的图逐张回放、每轮进一张、放完循环。后两种忽略相机帧像素，改完立即生效不重装</source>
            <translation>Camera acquisition: use frames sent by the camera (or simulated camera); Single image: use the image file below every round; Image folder: scan the images in the folder and play them back one per round, looping at the end. The last two ignore the camera frame pixels and take effect immediately after a change, with no reload</translation>
        </message>
        <message>
            <source>相邻两个点的边位置差（绝对值）不许超过它：抓台阶、崩口这类「突然一跳」</source>
            <translation>The edge position difference between neighboring points (absolute) must not exceed this: catches steps and chips — "sudden jumps"</translation>
        </message>
        <message>
            <source>相邻两块灰度差小于它就长成一片（书缺省 6）。**它管的是邻居之间的差，不是与背景的差**——目标内部从 60 缓变到 110 也能整块长出来，只要相邻像素差不过它</source>
            <translation>Adjacent patches whose gray difference is below this grow into one region (book default 6). **It governs the difference between neighbors, not the difference from the background** — a target whose interior ramps gradually from 60 to 110 still grows as one piece, as long as adjacent pixels differ by no more than this</translation>
        </message>
        <message>
            <source>相邻两对中点的距离（中心距）里最小的那个不得低于它；取对选「最宽」或「全部」、拿到两对以上才有节距</source>
            <translation>The smallest distance between the midpoints of neighboring pairs (center distance) must not fall below this; pitches need pair selection "widest" or "all" and at least two pairs</translation>
        </message>
        <message>
            <source>相邻像素对取哪个方向。缺省四向平均，方向性纹理（拉丝、织物）可指定一个方向看差异</source>
            <translation>The direction in which neighboring pixel pairs are taken. The default averages four directions; for directional textures (brushed finish, fabric) you can pick one direction to look at the differences</translation>
        </message>
        <message>
            <source>看多大一片邻域算局部对比。细小特征用 5~7；大面积缓变用 15 以上</source>
            <translation>How large a neighborhood is used for local contrast. Use 5~7 for fine features; 15 or more for large, gradual variations</translation>
        </message>
        <message>
            <source>真·离焦。**读数已对亮度归一**，所以阈值不会跟着曝光漂；示教时拿一件对好焦的正常件读一次，取它的六七成作下限</source>
            <translation>Catches real defocus. **The reading is normalized for brightness**, so the threshold does not drift with exposure; when teaching, read a well-focused good part once and use 60-70% of its value as the lower limit</translation>
        </message>
        <message>
            <source>矩形</source>
            <translation>Rectangle</translation>
        </message>
        <message>
            <source>矩形区域</source>
            <translation>Rectangle region</translation>
        </message>
        <message>
            <source>矩形度下限</source>
            <translation>Min rectangularity</translation>
        </message>
        <message>
            <source>短于它的轮廓当噪声丢掉。提边常把一条边打断成几截，算子会先把相邻的接回去，再取**最长**的那条来拟合</source>
            <translation>Contours shorter than this are discarded as noise. Edge extraction often breaks one edge into several pieces; the tool first joins adjacent pieces back together, then fits the **longest** one</translation>
        </message>
        <message>
            <source>短于它的轮廓碎段不进模型（HALCON min_size）；0 = 自动</source>
            <translation>Contour fragments shorter than this are left out of the model (HALCON min_size); 0 = auto</translation>
        </message>
        <message>
            <source>短于这个长度的轮廓段一律扔掉（纹理、噪点就是这些碎段）。缺省 64 对齐华睿同名参数（用户 09-21 早先定的 20 是在颗粒度还等于 1.5 时定的，颗粒度调到 4 之后碎段本来就少，门槛可以抬高）。0 = 自动按模型区域周长的 1/20 定——**别写死像素数**，换个镜头倍率或分辨率就失效</source>
            <translation>Contour segments shorter than this are all discarded (texture and noise are exactly these fragments). The default 64 matches the parameter of the same name in Huaray (the 20 the user set earlier on 09-21 was chosen when granularity was still 1.5; with granularity at 4 there are fewer fragments to begin with, so the threshold can be raised). 0 = auto, 1/20 of the model region's perimeter — **don't hard-code a pixel count**; it breaks as soon as the lens magnification or resolution changes</translation>
        </message>
        <message>
            <source>短半轴</source>
            <translation>Semi-minor axis</translation>
        </message>
        <message>
            <source>短半轴 ÷ 长半轴，正圆为 1。尺寸合格但「不圆了」只有这一条判得出来——填 0.98 就是允许 2% 椭圆度</source>
            <translation>Semi-minor ÷ semi-major axis; 1 for a perfect circle. Only this check catches a part whose size is OK but that is "no longer round" — 0.98 allows 2% ellipticity</translation>
        </message>
        <message>
            <source>短半轴上限</source>
            <translation>Max semi-minor axis</translation>
        </message>
        <message>
            <source>短半轴下限</source>
            <translation>Min semi-minor axis</translation>
        </message>
        <message>
            <source>码制</source>
            <translation>Code type</translation>
        </message>
        <message>
            <source>码文</source>
            <translation>Decoded text</translation>
        </message>
        <message>
            <source>码文正则</source>
            <translation>Text regex</translation>
        </message>
        <message>
            <source>码文比对</source>
            <translation>Text match</translation>
        </message>
        <message>
            <source>碎片连接方式</source>
            <translation>Fragment join mode</translation>
        </message>
        <message>
            <source>示教字模计数</source>
            <translation>Teach templates counter</translation>
        </message>
        <message>
            <source>示教用的抓取位：当前位姿 = 示教那一刻机械手 / 平台停在抓取位（相机要拍得到料）；记下的抓取位 = 先开到抓取位点「记抓取位」、移开，再示教（夹爪挡住料时用；示教用掉就清）</source>
            <translation>The grip used for teaching: Current pose = the robot / stage stands at the grip when teaching (the camera must see the part); Recorded grip = first move to the grip and press "Record grip", move away, then teach (when the gripper hides the part; cleared once the teach uses it)</translation>
        </message>
        <message>
            <source>示教的字模存在这里（HALCON 图像元组，每字一张），相对路径按配方目录解。**留空只在内存里**——换配方或重启就没了；正式配方一定要填</source>
            <translation>The taught templates are stored here (a HALCON image tuple, one image per character); relative paths resolve against the recipe folder. **Empty keeps them in memory only** — gone after switching recipes or restarting; always fill it in for production recipes</translation>
        </message>
        <message>
            <source>示教的穴位（参考系坐标）。有穴位 = 固定穴位模式：找到的个按穴归位，结果按穴排、空穴留位，另判有料穴数与穴位外；穴位跟着输入基准走（有上游基准就跟）</source>
            <translation>Taught cavities (reference-frame coordinates). With cavities = fixed-cavity mode: found parts are assigned to cavities, results are listed by cavity with empty cavities keeping their slots, and the occupied-cavity count and outside-cavity count are judged as well; cavities follow the input base (whenever there is an upstream base)</translation>
        </message>
        <message>
            <source>示教：把本节点某一帧输出的 curAngle 填到这里。单点来源不校正旋转，这一项不起作用</source>
            <translation>Teaching: enter here the curAngle this node output on some frame. A single-point source does not correct rotation, so this has no effect</translation>
        </message>
        <message>
            <source>示教：把本节点某一帧输出的 curCol 填到这里</source>
            <translation>Teaching: enter here the curCol this node output on some frame</translation>
        </message>
        <message>
            <source>示教：把本节点某一帧输出的 curRow 填到这里</source>
            <translation>Teaching: enter here the curRow this node output on some frame</translation>
        </message>
        <message>
            <source>离原点距离</source>
            <translation>Distance from origin</translation>
        </message>
        <message>
            <source>离示教抓取位</source>
            <translation>From taught grip</translation>
        </message>
        <message>
            <source>穴位</source>
            <translation>Cavities</translation>
        </message>
        <message>
            <source>穴位外</source>
            <translation>Outside cavities</translation>
        </message>
        <message>
            <source>穴位容差</source>
            <translation>Cavity tolerance</translation>
        </message>
        <message>
            <source>穴位示教指纹</source>
            <translation>Cavity teach fingerprint</translation>
        </message>
        <message>
            <source>空域尺度：比它小的细节被压掉。差分带通里它是**窄**的那个高斯（书 16.5 用 3）</source>
            <translation>Spatial scale: details smaller than this are suppressed. In the difference band-pass it is the **narrow** Gaussian (book 16.5 uses 3)</translation>
        </message>
        <message>
            <source>突变上限</source>
            <translation>Max jump</translation>
        </message>
        <message>
            <source>竖排（沿行向分格）</source>
            <translation>Vertical column (cells along rows)</translation>
        </message>
        <message>
            <source>端点相邻</source>
            <translation>Adjacent endpoints</translation>
        </message>
        <message>
            <source>符号尺寸上限</source>
            <translation>Max symbol size</translation>
        </message>
        <message>
            <source>符号尺寸下限</source>
            <translation>Min symbol size</translation>
        </message>
        <message>
            <source>符号是否可能左右翻转（透明件背面拍、反射镜成像时会遇到）。HALCON 缺省就是「不限」，**定死成「不镜像」能少试一半姿态、快一点**，也少一分把噪声误读成镜像符号的机会</source>
            <translation>Whether the symbol may be mirrored left to right (happens when shooting a transparent part from the back or imaging via a mirror). HALCON's default is "Any"; **fixing it to "Not mirrored" tries half as many poses and is a bit faster**, and also lowers the chance of misreading noise as a mirrored symbol</translation>
        </message>
        <message>
            <source>第 1 个读数</source>
            <translation>First reading</translation>
        </message>
        <message>
            <source>第 1 条规则的值</source>
            <translation>Rule 1 value</translation>
        </message>
        <message>
            <source>第 2 条规则的值</source>
            <translation>Rule 2 value</translation>
        </message>
        <message>
            <source>第 3 条规则的值</source>
            <translation>Rule 3 value</translation>
        </message>
        <message>
            <source>第 4 条规则的值</source>
            <translation>Rule 4 value</translation>
        </message>
        <message>
            <source>第 5 条规则的值</source>
            <translation>Rule 5 value</translation>
        </message>
        <message>
            <source>第 6 条规则的值</source>
            <translation>Rule 6 value</translation>
        </message>
        <message>
            <source>第 7 条规则的值</source>
            <translation>Rule 7 value</translation>
        </message>
        <message>
            <source>第 8 条规则的值</source>
            <translation>Rule 8 value</translation>
        </message>
        <message>
            <source>第一张图的结果键。连线时会自动绑到上游（09-18 起）</source>
            <translation>Result key of the first image. Connecting a wire binds it to the upstream automatically (since 09-18)</translation>
        </message>
        <message>
            <source>第一轮必动；之后每轮拍对象、算偏差，达标（精度在「超限与精度判定」）即收尾；下发到这个次数还没达标判没收敛</source>
            <translation>The first round always moves; after that each round snaps the object and computes the deviation, finishing once within precision (set in "Limit and Precision Check"); if still not within precision after this many moves, it is judged not converged</translation>
        </message>
        <message>
            <source>第二参考点</source>
            <translation>Second reference point</translation>
        </message>
        <message>
            <source>第二参考点打开时：图像中心或第二点</source>
            <translation>When the second reference point is on: image center or the second point</translation>
        </message>
        <message>
            <source>第二张图</source>
            <translation>Second image</translation>
        </message>
        <message>
            <source>第二张图的结果键，如「存图.image」或另一个采集节点的输出。**必须填**——两张图是本节点的全部前提；两张图还必须同尺寸</source>
            <translation>Result key of the second image, such as "StoredImage.image" or the output of another acquisition node. **Required** — the two images are this node's entire premise; they must also be the same size</translation>
        </message>
        <message>
            <source>第二点 X</source>
            <translation>Second point X</translation>
        </message>
        <message>
            <source>第二点 Y</source>
            <translation>Second point Y</translation>
        </message>
        <message>
            <source>第二点固定点模式</source>
            <translation>Second-point fixed mode</translation>
        </message>
        <message>
            <source>第二节点</source>
            <translation>Second node</translation>
        </message>
        <message>
            <source>第几个值</source>
            <translation>Value index</translation>
        </message>
        <message>
            <source>等图超时</source>
            <translation>Image wait timeout</translation>
        </message>
        <message>
            <source>筛选</source>
            <translation>Filter</translation>
        </message>
        <message>
            <source>类别</source>
            <translation>Class</translation>
        </message>
        <message>
            <source>类别号</source>
            <translation>Class ID</translation>
        </message>
        <message>
            <source>类型</source>
            <translation>Type</translation>
        </message>
        <message>
            <source>粗定位方式</source>
            <translation>Rough locate mode</translation>
        </message>
        <message>
            <source>粗略</source>
            <translation>Coarse</translation>
        </message>
        <message>
            <source>精定位</source>
            <translation>Fine stage</translation>
        </message>
        <message>
            <source>精定位参数</source>
            <translation>Fine-stage parameters</translation>
        </message>
        <message>
            <source>精度</source>
            <translation>Accuracy</translation>
        </message>
        <message>
            <source>精度 D</source>
            <translation>Precision D</translation>
        </message>
        <message>
            <source>精度 X</source>
            <translation>Precision X</translation>
        </message>
        <message>
            <source>精度 Y</source>
            <translation>Precision Y</translation>
        </message>
        <message>
            <source>精度内</source>
            <translation>Within precision</translation>
        </message>
        <message>
            <source>精确档把端点各自映到世界再算，畸变多大都不影响；近似档只能在锚点处按局部比例折算，跨越大畸变区会有偏差——上游给的本来就是一个标量（卡尺宽度、斑点面积）时只能用近似档</source>
            <translation>The exact options map each endpoint to world coordinates before computing, so distortion has no effect however large; the approximate options can only convert by the local scale at an anchor point and drift across strongly distorted areas — when the upstream only provides a scalar (caliper width, blob area), only the approximate options can be used</translation>
        </message>
        <message>
            <source>精简（快）</source>
            <translation>Compact (fast)</translation>
        </message>
        <message>
            <source>精简：模型小、CPU 上快一倍左右；标准：大一些、难认的字更稳</source>
            <translation>Compact: smaller model, about twice as fast on the CPU; Default: larger, steadier on hard-to-read characters</translation>
        </message>
        <message>
            <source>精细</source>
            <translation>Very fine</translation>
        </message>
        <message>
            <source>精细 / 标准 = 亚像素（位置与角度插值）；粗略 = 整像素、角度取步长格点（近似映射）</source>
            <translation>Very fine / fine = subpixel (position and angle interpolated); coarse = whole pixels, angle on the step grid (approximate mapping)</translation>
        </message>
        <message>
            <source>纵轴是半径。高 / (外半径−内半径) 就是径向放大倍数——量壁厚时读数要按它换算回像素</source>
            <translation>The vertical axis is the radius. Height / (outer radius − inner radius) is the radial magnification — when measuring wall thickness, convert readings back to pixels with it</translation>
        </message>
        <message>
            <source>纹理模板</source>
            <translation>Texture template</translation>
        </message>
        <message>
            <source>纹理特征</source>
            <translation>Texture Features</translation>
        </message>
        <message>
            <source>线</source>
            <translation>Line</translation>
        </message>
        <message>
            <source>线在交叉处断开时尝试接上。划痕常常是断断续续的，缺省开</source>
            <translation>Try to reconnect lines that break at junctions. Scratches are often intermittent, so it is on by default</translation>
        </message>
        <message>
            <source>线形模型</source>
            <translation>Line model</translation>
        </message>
        <message>
            <source>线的极性</source>
            <translation>Line polarity</translation>
        </message>
        <message>
            <source>终止角</source>
            <translation>End angle</translation>
        </message>
        <message>
            <source>终点列</source>
            <translation>End column</translation>
        </message>
        <message>
            <source>终点行</source>
            <translation>End row</translation>
        </message>
        <message>
            <source>结束符</source>
            <translation>Terminator</translation>
        </message>
        <message>
            <source>结构元</source>
            <translation>Structuring element</translation>
        </message>
        <message>
            <source>结构元尺寸</source>
            <translation>Structuring element size</translation>
        </message>
        <message>
            <source>结构元直径</source>
            <translation>Structuring element diameter</translation>
        </message>
        <message>
            <source>结果图</source>
            <translation>Result image</translation>
        </message>
        <message>
            <source>结果图的灰度均值。绝对值差之后它就是「两张图差多少」的标量总结——有无检测里放件与不放件常差一个数量级，一条限值就判完</source>
            <translation>Mean gray level of the result image. After an absolute difference it is a scalar summary of "how much the two images differ" — in presence checks, with and without a part often differ by an order of magnitude, so a single limit settles it</translation>
        </message>
        <message>
            <source>结果均值</source>
            <translation>Result mean</translation>
        </message>
        <message>
            <source>结果均值上限</source>
            <translation>Max result mean</translation>
        </message>
        <message>
            <source>结果均值下限</source>
            <translation>Min result mean</translation>
        </message>
        <message>
            <source>结果最大灰度</source>
            <translation>Result max gray level</translation>
        </message>
        <message>
            <source>结果标准差</source>
            <translation>Result std dev</translation>
        </message>
        <message>
            <source>结果点列</source>
            <translation>Result point column</translation>
        </message>
        <message>
            <source>结果点行</source>
            <translation>Result point row</translation>
        </message>
        <message>
            <source>结果顺序</source>
            <translation>Result order</translation>
        </message>
        <message>
            <source>绕图像中心旋转，单位度。90 / 180 / 270 是无损的整格旋转；其他角度会重采样一次，边缘略有模糊</source>
            <translation>Rotation about the image center, in degrees. 90 / 180 / 270 are lossless whole-pixel rotations; other angles resample once and blur edges slightly</translation>
        </message>
        <message>
            <source>绝对值之和（快）</source>
            <translation>Sum of absolute values (fast)</translation>
        </message>
        <message>
            <source>绝对值差 |A−B|</source>
            <translation>Absolute difference |A−B|</translation>
        </message>
        <message>
            <source>绝对值差：有无/异物比对最常用（不在乎谁亮谁暗）；相减：只要 A 比 B 亮的那部分；相加：多次曝光累加提亮；相乘：拿二值图当掩模只留一块区域；加权融合：按权重调和两张</source>
            <translation>Absolute difference: most common for presence / foreign-object comparison (it does not matter which is brighter); Subtract: only the part where A is brighter than B; Add: sum multiple exposures to brighten; Multiply: use a binary image as a mask to keep only one area; Weighted blend: mix the two by weights</translation>
        </message>
        <message>
            <source>绝对阈值</source>
            <translation>Absolute threshold</translation>
        </message>
        <message>
            <source>统计</source>
            <translation>Statistics</translation>
        </message>
        <message>
            <source>统计值</source>
            <translation>Statistic value</translation>
        </message>
        <message>
            <source>统计哪个值</source>
            <translation>Value to track</translation>
        </message>
        <message>
            <source>统计量</source>
            <translation>Statistic</translation>
        </message>
        <message>
            <source>维纳滤波靠它估噪声强度。噪声大的图放大这个值，否则反卷积会把噪点放大成麻点</source>
            <translation>Wiener filtering uses it to estimate the noise strength. Increase it for noisy images, otherwise deconvolution amplifies the noise into speckles</translation>
        </message>
        <message>
            <source>缓冲长度</source>
            <translation>Buffer size</translation>
        </message>
        <message>
            <source>缓冲（最新的在前）</source>
            <translation>Buffer (newest first)</translation>
        </message>
        <message>
            <source>编辑中的模板</source>
            <translation>Template being edited</translation>
        </message>
        <message>
            <source>编辑掩模</source>
            <translation>Edit mask</translation>
        </message>
        <message>
            <source>编辑负区域</source>
            <translation>Edit clutter region</translation>
        </message>
        <message>
            <source>缩放</source>
            <translation>Scale</translation>
        </message>
        <message>
            <source>缩放上限</source>
            <translation>Max scale</translation>
        </message>
        <message>
            <source>缩放下限</source>
            <translation>Min scale</translation>
        </message>
        <message>
            <source>缩放偏移</source>
            <translation>Scaling offset</translation>
        </message>
        <message>
            <source>缩放到指定尺寸</source>
            <translation>Resize to given size</translation>
        </message>
        <message>
            <source>缩放模式</source>
            <translation>Scale mode</translation>
        </message>
        <message>
            <source>缩放系数</source>
            <translation>Scaling factor</translation>
        </message>
        <message>
            <source>缩放（除）</source>
            <translation>Scale (divide by)</translation>
        </message>
        <message>
            <source>缩放：目标图宽；四点透视：拉正之后那张矩形图的宽</source>
            <translation>Resize: the target image width; Four-point perspective: the width of the rectangular image after straightening</translation>
        </message>
        <message>
            <source>缺口深度</source>
            <translation>Notch depth</translation>
        </message>
        <message>
            <source>缺口深度上限</source>
            <translation>Max notch depth</translation>
        </message>
        <message>
            <source>缺省 0：有一段缺陷就 NG</source>
            <translation>Default 0: a single defect means NG</translation>
        </message>
        <message>
            <source>缺省不勾：同一个条件源的几个条件这一件**都没放行**（例如 PLC 读到型号 3，却只有 1、2 两支），说明这一件一项都没检，判不合格。只有「可选加测」这种不放行也无妨的支才勾上</source>
            <translation>Unchecked by default: if **none** of the conditions on the same condition source pass this part (e.g. the PLC reads model 3 but there are only branches 1 and 2), nothing was inspected on this part, so it is judged NG. Check it only for branches where blocking does no harm, such as "optional extra tests"</translation>
        </message>
        <message>
            <source>缺省关：全流程里的复检紧跟着闭环、在贴合之前，量的是闭环停点，不进滤波；贴合之后单独发「复检」才学。只有全流程里已经贴合的机型才开</source>
            <translation>Off by default: the recheck inside a full cycle follows the closed loop right away, before placement, so it measures where the loop stopped and is not fed to the filter; the bias is learned from a separate Recheck after placement. Turn this on only for machines that already place within the full cycle</translation>
        </message>
        <message>
            <source>缺陷个数</source>
            <translation>Defect count</translation>
        </message>
        <message>
            <source>缺陷个数上限</source>
            <translation>Max defect count</translation>
        </message>
        <message>
            <source>缺陷块数</source>
            <translation>Defect blobs</translation>
        </message>
        <message>
            <source>缺陷容差</source>
            <translation>Defect tolerance</translation>
        </message>
        <message>
            <source>缺陷峰值</source>
            <translation>Defect peaks</translation>
        </message>
        <message>
            <source>缺陷总长</source>
            <translation>Total defect length</translation>
        </message>
        <message>
            <source>缺陷总面积</source>
            <translation>Total defect area</translation>
        </message>
        <message>
            <source>缺陷最短点数</source>
            <translation>Min defect points</translation>
        </message>
        <message>
            <source>缺陷段数</source>
            <translation>Defect count</translation>
        </message>
        <message>
            <source>缺陷段数上限</source>
            <translation>Max defect count</translation>
        </message>
        <message>
            <source>缺陷类</source>
            <translation>Defect classes</translation>
        </message>
        <message>
            <source>缺陷终点</source>
            <translation>Defect ends</translation>
        </message>
        <message>
            <source>缺陷起点</source>
            <translation>Defect starts</translation>
        </message>
        <message>
            <source>缺陷面积上限</source>
            <translation>Max defect area</translation>
        </message>
        <message>
            <source>置信度</source>
            <translation>Confidence</translation>
        </message>
        <message>
            <source>置信度下限</source>
            <translation>Min confidence</translation>
        </message>
        <message>
            <source>置信度图</source>
            <translation>Confidence map</translation>
        </message>
        <message>
            <source>耗时</source>
            <translation>Elapsed time</translation>
        </message>
        <message>
            <source>能量</source>
            <translation>Energy</translation>
        </message>
        <message>
            <source>能量下限</source>
            <translation>Min energy</translation>
        </message>
        <message>
            <source>腐蚀</source>
            <translation>Erosion</translation>
        </message>
        <message>
            <source>膨胀</source>
            <translation>Dilation</translation>
        </message>
        <message>
            <source>自动</source>
            <translation>Auto</translation>
        </message>
        <message>
            <source>自动 = 机械手平台用每步拍照前读回的轴位（重复性 ±10–20 µm 不混进 H），别的用命令步长；D 轴直线驱动不能用读回</source>
            <translation>Auto = robot stages use the axes read back before each shot (so the ±10–20 µm repeatability does not enter H), others use the command steps; a linear-drive D axis cannot use read-back</translation>
        </message>
        <message>
            <source>自动分割里**最要紧的一个数**：比它矮的东西一律不当字符。调大能一次滤掉大部分噪点与纹理；调小则会把污点也当字读</source>
            <translation>**The single most important number** in auto segmentation: anything shorter than this is never treated as a character. Raising it filters out most noise and texture in one go; lowering it makes stains get read as characters too</translation>
        </message>
        <message>
            <source>自动阈值</source>
            <translation>Auto threshold</translation>
        </message>
        <message>
            <source>自动（找文本行）</source>
            <translation>Auto (find text lines)</translation>
        </message>
        <message>
            <source>自动（按点数）</source>
            <translation>Auto (by point count)</translation>
        </message>
        <message>
            <source>自动（碎点多就改从轮廓）</source>
            <translation>Auto (switch to contours if noisy)</translation>
        </message>
        <message>
            <source>自动：1 点用单点 + 角度，2–5 点照 BV，6–8 点刚体；刚体：2 点起都用刚体最小二乘</source>
            <translation>Auto: 1 point uses the single point + angle, 2–5 points as in BV, 6–8 points rigid; Rigid: rigid least squares from 2 points up</translation>
        </message>
        <message>
            <source>自动：先按图像训，训出来碎点多（纹理、颗粒）就自动改从轮廓，干净的图照从图像——新建节点的缺省；从图像：HALCON 自己在训练域里提边缘；从轮廓：先用 Canny 提亚像素轮廓、按长度扔掉碎段，只拿剩下的主轮廓建模——要细调「颗粒度」「最短轮廓长度」时选它（自动档用的是这组参数的当前值）</source>
            <translation>Auto: trains from the image first; if the result is full of fragments (texture, grain) it switches to contours by itself, and a clean image stays on From image. This is the default for new nodes. From image: HALCON extracts the edges inside the training domain itself. From contours: extracts sub-pixel contours with Canny, drops short fragments by length and builds the model from the main contours that remain. Pick it when you want to fine-tune "Granularity" or "Min contour length" (Auto uses the current values of these parameters)</translation>
        </message>
        <message>
            <source>自动：有 GPU 用 GPU，没有退 CPU（节拍可能慢一个量级，看节点耗时）。TensorRT 优化过的包（精度 fp16 / int8）只能用 GPU</source>
            <translation>Auto: use the GPU if there is one, otherwise fall back to the CPU (the cycle time may be an order of magnitude slower — watch the node time). Packages optimized with TensorRT (precision fp16 / int8) run only on a GPU</translation>
        </message>
        <message>
            <source>自动：有可用的 GPU 用 GPU，没有或用不了用 CPU</source>
            <translation>Auto: use the GPU when one is usable, otherwise the CPU</translation>
        </message>
        <message>
            <source>自动：模型点数远超区域周长（件表面有纹理/点阵）时，自动平滑参考图、按梯度分位数定阈值并滤掉碎段重训，只留轮廓；关 = 纯 HALCON 行为</source>
            <translation>Auto: when the model has far more points than the region perimeter (textured/dot-matrix part surface), the reference image is smoothed automatically, thresholds are set from gradient quantiles, fragments are filtered out and the model is retrained so only the outline remains; Off = plain HALCON behavior</translation>
        </message>
        <message>
            <source>自定义宽高</source>
            <translation>Custom size</translation>
        </message>
        <message>
            <source>自定义核宽</source>
            <translation>Custom kernel width</translation>
        </message>
        <message>
            <source>自定义核高</source>
            <translation>Custom kernel height</translation>
        </message>
        <message>
            <source>良品上限</source>
            <translation>Good max</translation>
        </message>
        <message>
            <source>良品下限</source>
            <translation>Good min</translation>
        </message>
        <message>
            <source>良率</source>
            <translation>Good ratio</translation>
        </message>
        <message>
            <source>良率下限</source>
            <translation>Good ratio min</translation>
        </message>
        <message>
            <source>落空也算合格</source>
            <translation>OK even if none passed</translation>
        </message>
        <message>
            <source>行</source>
            <translation>Row</translation>
        </message>
        <message>
            <source>行/列方向纹理的相似程度。周期纹理断了、有折痕时会掉</source>
            <translation>How similar the texture is along rows/columns. Drops when a periodic texture is broken or creased</translation>
        </message>
        <message>
            <source>行尺度</source>
            <translation>Row scale</translation>
        </message>
        <message>
            <source>行尺度（全部）</source>
            <translation>Row scale (all)</translation>
        </message>
        <message>
            <source>行数</source>
            <translation>Line count</translation>
        </message>
        <message>
            <source>行缩放上限</source>
            <translation>Max row scale</translation>
        </message>
        <message>
            <source>行缩放下限</source>
            <translation>Min row scale</translation>
        </message>
        <message>
            <source>行（全部）</source>
            <translation>Row (all)</translation>
        </message>
        <message>
            <source>补偿</source>
            <translation>Compensation</translation>
        </message>
        <message>
            <source>补偿后对象 X</source>
            <translation>Compensated object X</translation>
        </message>
        <message>
            <source>补偿后对象 Y</source>
            <translation>Compensated object Y</translation>
        </message>
        <message>
            <source>补偿后对象角</source>
            <translation>Compensated object angle</translation>
        </message>
        <message>
            <source>补偿组</source>
            <translation>Offset group</translation>
        </message>
        <message>
            <source>补偿量 D</source>
            <translation>Offset D</translation>
        </message>
        <message>
            <source>补偿量 X</source>
            <translation>Offset X</translation>
        </message>
        <message>
            <source>补偿量 X 取反（先取反、后对调，同 BV）</source>
            <translation>Invert offset X (invert first, then swap, as in BV)</translation>
        </message>
        <message>
            <source>补偿量 X、Y 对调</source>
            <translation>Swap offset X and Y</translation>
        </message>
        <message>
            <source>补偿量 Y</source>
            <translation>Offset Y</translation>
        </message>
        <message>
            <source>补偿量 Y 取反</source>
            <translation>Invert offset Y</translation>
        </message>
        <message>
            <source>补偿量角度取反</source>
            <translation>Invert offset angle</translation>
        </message>
        <message>
            <source>补接断点</source>
            <translation>Complete junctions</translation>
        </message>
        <message>
            <source>补零继续</source>
            <translation>Fill with 0 and continue</translation>
        </message>
        <message>
            <source>表面纹理</source>
            <translation>Surface Texture</translation>
        </message>
        <message>
            <source>裁剪区域</source>
            <translation>Crop region</translation>
        </message>
        <message>
            <source>裁剪缩放</source>
            <translation>Crop &amp; Scale</translation>
        </message>
        <message>
            <source>装配</source>
            <translation>Assembly</translation>
        </message>
        <message>
            <source>要写进 PLC 的结果，从起始地址起按顺序占寄存器（16 位格式占 1 个字、32 位占 2 个）。点工具面板里这一格打开表格：选结果、格式、倍率</source>
            <translation>Results to write to the PLC, taking registers in order from the start address (16-bit formats take 1 word, 32-bit take 2). Click this tab on the tool panel to open the table: results, formats, scales</translation>
        </message>
        <message>
            <source>要变换的图的结果键。连线时会自动绑到上游（09-18 起）</source>
            <translation>Result key of the image to transform. Bound to the upstream node automatically when you draw a link (since 09-18)</translation>
        </message>
        <message>
            <source>要换算的标量字段名，例如卡尺的 value（量测值）、斑点的 area</source>
            <translation>Name of the scalar field to convert, e.g. value (measured value) of Caliper or area of Blob</translation>
        </message>
        <message>
            <source>要提边缘的图的结果键。连线时会自动绑到上游（09-18 起）</source>
            <translation>Result key of the image to extract edges from. Bound to the upstream node automatically when you draw a link (since 09-18)</translation>
        </message>
        <message>
            <source>要提颜色的图的结果键，**必须是三通道彩色图**。连线时会自动绑到上游（09-18 起）</source>
            <translation>Result key of the image to extract colors from; **it must be a 3-channel color image**. Bound to the upstream node automatically when you draw a link (since 09-18)</translation>
        </message>
        <message>
            <source>规则</source>
            <translation>Rules</translation>
        </message>
        <message>
            <source>规则1</source>
            <translation>Rule 1</translation>
        </message>
        <message>
            <source>规则2</source>
            <translation>Rule 2</translation>
        </message>
        <message>
            <source>规则3</source>
            <translation>Rule 3</translation>
        </message>
        <message>
            <source>规则4</source>
            <translation>Rule 4</translation>
        </message>
        <message>
            <source>规则值</source>
            <translation>Rule value</translation>
        </message>
        <message>
            <source>角平分线</source>
            <translation>Angle bisector</translation>
        </message>
        <message>
            <source>角度</source>
            <translation>Angle</translation>
        </message>
        <message>
            <source>角度字段</source>
            <translation>Angle field</translation>
        </message>
        <message>
            <source>角度容差</source>
            <translation>Angle tolerance</translation>
        </message>
        <message>
            <source>角度来源 / 第二点来源</source>
            <translation>Angle source / Second-point source</translation>
        </message>
        <message>
            <source>角度步长</source>
            <translation>Angle step</translation>
        </message>
        <message>
            <source>角度范围</source>
            <translation>Angle extent</translation>
        </message>
        <message>
            <source>角度（全部）</source>
            <translation>Angle (all)</translation>
        </message>
        <message>
            <source>角点检测</source>
            <translation>Corner detector</translation>
        </message>
        <message>
            <source>解码</source>
            <translation>Decode</translation>
        </message>
        <message>
            <source>解码超时</source>
            <translation>Decode timeout</translation>
        </message>
        <message>
            <source>解释</source>
            <translation>Interpretation</translation>
        </message>
        <message>
            <source>触发中枢每次触发都临时改它（跑完自动恢复）；IO 沿直接触发时用这里存着的值</source>
            <translation>The trigger hub changes it temporarily on every trigger (restored automatically afterwards); a direct IO-edge trigger uses the value stored here</translation>
        </message>
        <message>
            <source>计算</source>
            <translation>Calculate</translation>
        </message>
        <message>
            <source>训练</source>
            <translation>Train</translation>
        </message>
        <message>
            <source>训练图</source>
            <translation>Training image</translation>
        </message>
        <message>
            <source>训练图上的列坐标（像素）</source>
            <translation>Column on the training image (pixels)</translation>
        </message>
        <message>
            <source>训练图上的行坐标（像素）</source>
            <translation>Row on the training image (pixels)</translation>
        </message>
        <message>
            <source>训练图上要忽略的区域（.hobj）。用「编辑掩模」按钮在图上画，一般不用手填</source>
            <translation>Region of the training image to ignore (.hobj). Draw it with the "Edit mask" button; usually not typed by hand</translation>
        </message>
        <message>
            <source>训练完落盘的模型（.gshm）。留空则只存在内存里，换方案或重启就没了</source>
            <translation>Model saved to disk after training (.gshm). If left empty it exists only in memory and is lost when the recipe changes or on restart</translation>
        </message>
        <message>
            <source>训练完落盘的路径（如 变化模型.vam），相对路径按配方目录解。**留空就只在内存里训练**——换配方或重启就没了，适合试参数；正式配方一定要填，否则每次开机都得重新示教</source>
            <translation>Where the trained model is saved (e.g. variation_model.vam); relative paths resolve against the recipe folder. **If left empty, training happens in memory only** — lost when the recipe changes or on restart, which is fine for trying out parameters; a production recipe must fill it in, otherwise the part has to be taught again at every startup</translation>
        </message>
        <message>
            <source>训练完落盘的路径（如 模板.ncm）。**留空就只在内存里**——换配方或重启就没了，正式配方一定要填</source>
            <translation>Where the trained model is saved (e.g. template.ncm). **If left empty it exists only in memory** — lost when the recipe changes or on restart; a production recipe must fill it in</translation>
        </message>
        <message>
            <source>训练完落盘的路径（局部/透视是 .dfm，描述符是 .dsm，后缀按模式自动定）。**留空就只在内存里**——换配方或重启就没了</source>
            <translation>Where the trained model is saved (.dfm for local/perspective, .dsm for descriptor; the extension follows the mode automatically). **If left empty it exists only in memory** — lost when the recipe changes or on restart</translation>
        </message>
        <message>
            <source>训练序号</source>
            <translation>Training seq.</translation>
        </message>
        <message>
            <source>训练张数</source>
            <translation>Trained image count</translation>
        </message>
        <message>
            <source>训练文件夹</source>
            <translation>Training folder</translation>
        </message>
        <message>
            <source>训练框中心</source>
            <translation>Training box center</translation>
        </message>
        <message>
            <source>训练用的参考图。界面的「训练」按钮会自动把当前工作图存到这里，一般不用手填</source>
            <translation>Reference image used for training. The "Train" button saves the current working image here automatically, so there is normally no need to fill it in</translation>
        </message>
        <message>
            <source>训练用的参考图路径（相对路径按配方目录解）。给了它就能训；留空则只从「模型文件」装载</source>
            <translation>Path of the reference image used for training (relative paths resolve against the recipe folder). With it set the model can be trained; if empty the model is only loaded from "Model file"</translation>
        </message>
        <message>
            <source>训练角上限</source>
            <translation>Training angle high</translation>
        </message>
        <message>
            <source>训练角下限</source>
            <translation>Training angle low</translation>
        </message>
        <message>
            <source>训练计数</source>
            <translation>Training count</translation>
        </message>
        <message>
            <source>记下的抓取位</source>
            <translation>Recorded grip</translation>
        </message>
        <message>
            <source>评价</source>
            <translation>Evaluation</translation>
        </message>
        <message>
            <source>识别</source>
            <translation>Recognition</translation>
        </message>
        <message>
            <source>识别区域</source>
            <translation>Recognition region</translation>
        </message>
        <message>
            <source>识别引擎</source>
            <translation>Recognition engine</translation>
        </message>
        <message>
            <source>识别文本</source>
            <translation>Recognized text</translation>
        </message>
        <message>
            <source>识别时给每类加这么大的颜色抖动（U / V 灰度级）：颜色批次间有偏差时调大；改了当场生效，不用重教</source>
            <translation>Add this much color jitter (U / V gray levels) to every class when recognizing: raise it when colors vary between batches; takes effect immediately, no re-teaching</translation>
        </message>
        <message>
            <source>识别档位</source>
            <translation>Recognition level</translation>
        </message>
        <message>
            <source>读到的值</source>
            <translation>Value read</translation>
        </message>
        <message>
            <source>读到的整数除以它得到工程值。PLC 侧存 1234 表示 12.34 时填 100</source>
            <translation>The integer read is divided by this to get the engineering value. If the PLC stores 1234 to mean 12.34, enter 100</translation>
        </message>
        <message>
            <source>读取个数</source>
            <translation>Values to read</translation>
        </message>
        <message>
            <source>读回轴位</source>
            <translation>Read-back axes</translation>
        </message>
        <message>
            <source>读多少个**值**；32 位格式一个值占两个寄存器</source>
            <translation>How many **values** to read; in 32-bit formats one value takes two registers</translation>
        </message>
        <message>
            <source>读数</source>
            <translation>Readings</translation>
        </message>
        <message>
            <source>读码区域</source>
            <translation>Code region</translation>
        </message>
        <message>
            <source>调机图</source>
            <translation>Setup image</translation>
        </message>
        <message>
            <source>调机时钉住的那张图：编辑器的换图按钮写，产线运行不读。盘上的图存绝对路径，相机帧存成配方资产 assets/…</source>
            <translation>The image pinned for setup: written by the editor's image buttons, never read by production. A picture on disk is stored as an absolute path, a camera frame as a recipe asset assets/...</translation>
        </message>
        <message>
            <source>调试</source>
            <translation>Debug</translation>
        </message>
        <message>
            <source>负区域</source>
            <translation>Clutter Region</translation>
        </message>
        <message>
            <source>负区域内杂波分数超过它的实例被剔除；仅在负区域文件非空时生效</source>
            <translation>Instances whose clutter score inside the clutter region exceeds this are rejected; takes effect only when a clutter region file is set</translation>
        </message>
        <message>
            <source>负区域文件</source>
            <translation>Clutter region file</translation>
        </message>
        <message>
            <source>负向·最强</source>
            <translation>Negative · strongest</translation>
        </message>
        <message>
            <source>质量分级</source>
            <translation>Quality Grading</translation>
        </message>
        <message>
            <source>质量等级</source>
            <translation>Quality grade</translation>
        </message>
        <message>
            <source>质量等级下限</source>
            <translation>Min quality grade</translation>
        </message>
        <message>
            <source>贪婪度</source>
            <translation>Greediness</translation>
        </message>
        <message>
            <source>走位点数</source>
            <translation>Move points</translation>
        </message>
        <message>
            <source>走势</source>
            <translation>Trend</translation>
        </message>
        <message>
            <source>起始地址</source>
            <translation>Start address</translation>
        </message>
        <message>
            <source>起始角</source>
            <translation>Start angle</translation>
        </message>
        <message>
            <source>起点列</source>
            <translation>Start column</translation>
        </message>
        <message>
            <source>起点行</source>
            <translation>Start row</translation>
        </message>
        <message>
            <source>超限</source>
            <translation>Out of limits</translation>
        </message>
        <message>
            <source>超限与精度判定</source>
            <translation>Limit and Precision Check</translation>
        </message>
        <message>
            <source>越平的表面能量越高（书表 9.1：平区 0.184，花区 0.013）。判「表面必须均匀」用它</source>
            <translation>The flatter the surface, the higher the energy (book Table 9.1: flat area 0.184, patterned area 0.013). Use it to judge "the surface must be uniform"</translation>
        </message>
        <message>
            <source>越高越快、越容易漏；0 = 保证不漏但最慢</source>
            <translation>Higher is faster but more likely to miss; 0 = guaranteed not to miss but slowest</translation>
        </message>
        <message>
            <source>趋势边缘</source>
            <translation>Trend Edge</translation>
        </message>
        <message>
            <source>距离</source>
            <translation>Distance</translation>
        </message>
        <message>
            <source>距离在容差之内的像素算「选中」。RGB 立方体的对角线长约 442，填满等于全选。先填 60 试，选多了往小调、选漏了往大调</source>
            <translation>Pixels whose distance is within the tolerance count as "selected". The diagonal of the RGB cube is about 442, so the maximum selects everything. Start with 60: lower it if too much is selected, raise it if some is missed</translation>
        </message>
        <message>
            <source>路径</source>
            <translation>Path</translation>
        </message>
        <message>
            <source>路径形状</source>
            <translation>Path shape</translation>
        </message>
        <message>
            <source>转 8 位（截断）</source>
            <translation>To 8 bit (clipped)</translation>
        </message>
        <message>
            <source>转 8 位（拉伸）</source>
            <translation>To 8 bit (scaled)</translation>
        </message>
        <message>
            <source>转灰度</source>
            <translation>Convert to grayscale</translation>
        </message>
        <message>
            <source>轮廓低阈</source>
            <translation>Contour low threshold</translation>
        </message>
        <message>
            <source>轮廓匹配</source>
            <translation>Shape Match</translation>
        </message>
        <message>
            <source>轮廓提取</source>
            <translation>Contour Extraction</translation>
        </message>
        <message>
            <source>轮廓缺陷</source>
            <translation>Contour Defect</translation>
        </message>
        <message>
            <source>轮廓高阈</source>
            <translation>Contour high threshold</translation>
        </message>
        <message>
            <source>软件 Gamma</source>
            <translation>Software gamma</translation>
        </message>
        <message>
            <source>软触发</source>
            <translation>Software trigger</translation>
        </message>
        <message>
            <source>辅助点 0 X</source>
            <translation>Aux point 0 X</translation>
        </message>
        <message>
            <source>辅助点 0 Y</source>
            <translation>Aux point 0 Y</translation>
        </message>
        <message>
            <source>辅助点 0 角度</source>
            <translation>Aux point 0 angle</translation>
        </message>
        <message>
            <source>辅助点 1 X</source>
            <translation>Aux point 1 X</translation>
        </message>
        <message>
            <source>辅助点 1 Y</source>
            <translation>Aux point 1 Y</translation>
        </message>
        <message>
            <source>辅助点 1 角度</source>
            <translation>Aux point 1 angle</translation>
        </message>
        <message>
            <source>辅助点 2 X</source>
            <translation>Aux point 2 X</translation>
        </message>
        <message>
            <source>辅助点 2 Y</source>
            <translation>Aux point 2 Y</translation>
        </message>
        <message>
            <source>辅助点 2 角度</source>
            <translation>Aux point 2 angle</translation>
        </message>
        <message>
            <source>辅助点 3 X</source>
            <translation>Aux point 3 X</translation>
        </message>
        <message>
            <source>辅助点 3 Y</source>
            <translation>Aux point 3 Y</translation>
        </message>
        <message>
            <source>辅助点 3 角度</source>
            <translation>Aux point 3 angle</translation>
        </message>
        <message>
            <source>辅助点掩码</source>
            <translation>Aux point mask</translation>
        </message>
        <message>
            <source>输入</source>
            <translation>Input</translation>
        </message>
        <message>
            <source>输入图</source>
            <translation>Input image</translation>
        </message>
        <message>
            <source>输入图键</source>
            <translation>Input image keys</translation>
        </message>
        <message>
            <source>输入图键（逗号分隔）</source>
            <translation>Input image keys (comma-separated)</translation>
        </message>
        <message>
            <source>输出</source>
            <translation>Output</translation>
        </message>
        <message>
            <source>输出 ROI 内灰度的 256 桶绝对直方图（histogram），配合界面的直方图控件拖阈值线用。**缺省关**：逐帧 256 个数，产线运行时没人看，开着只是白占结果表与显示包的带宽。熵（entropy）不受此开关影响，恒输出</source>
            <translation>Outputs a 256-bin absolute histogram of the gray levels inside the ROI, used with the histogram widget to drag threshold lines. **Off by default**: 256 numbers per frame that nobody looks at in production; leaving it on only wastes bandwidth in the result table and display packets. Entropy is not affected by this switch and is always output</translation>
        </message>
        <message>
            <source>输出二值边缘图</source>
            <translation>Output binary edge image</translation>
        </message>
        <message>
            <source>输出二值选中图</source>
            <translation>Output binary selection image</translation>
        </message>
        <message>
            <source>输出位置 = 这个点在当前图上的位置（BV ModelPoint = 模板原点）。改它不用重训</source>
            <translation>Output position = where this point lies in the current image (BV ModelPoint = template origin). Changing it needs no retraining</translation>
        </message>
        <message>
            <source>输出分配表</source>
            <translation>Output assignment table</translation>
        </message>
        <message>
            <source>输出单位</source>
            <translation>Output unit</translation>
        </message>
        <message>
            <source>输出右移的位数（除以 2^n），防止响应溢出 byte。核越大位移要越大</source>
            <translation>Number of bits to right-shift the output (divide by 2^n) so the response does not overflow a byte. The larger the kernel, the larger the shift</translation>
        </message>
        <message>
            <source>输出合成清晰图</source>
            <translation>Output all-in-focus image</translation>
        </message>
        <message>
            <source>输出图宽</source>
            <translation>Output image width</translation>
        </message>
        <message>
            <source>输出图高</source>
            <translation>Output image height</translation>
        </message>
        <message>
            <source>输出基准</source>
            <translation>Output base</translation>
        </message>
        <message>
            <source>输出幅值曲线</source>
            <translation>Output amplitude profile</translation>
        </message>
        <message>
            <source>输出拉满量程</source>
            <translation>Stretch output to full range</translation>
        </message>
        <message>
            <source>输出沿量测方向的灰度剖面（profile）与全部边候选（edgePos/edgeAmp），供设置窗口画曲线、拖阈值线。产线运行时请关掉——每帧几百个数，没人看</source>
            <translation>Outputs the gray-level profile along the measure direction and all edge candidates (edgePos/edgeAmp) so the setup window can draw the curve and drag the threshold line. Turn it off in production — hundreds of numbers per frame that nobody looks at</translation>
        </message>
        <message>
            <source>输出直方图</source>
            <translation>Output histogram</translation>
        </message>
        <message>
            <source>边1列</source>
            <translation>Edge 1 column</translation>
        </message>
        <message>
            <source>边1区域</source>
            <translation>Edge 1 region</translation>
        </message>
        <message>
            <source>边1行</source>
            <translation>Edge 1 row</translation>
        </message>
        <message>
            <source>边1角度</source>
            <translation>Edge 1 angle</translation>
        </message>
        <message>
            <source>边2列</source>
            <translation>Edge 2 column</translation>
        </message>
        <message>
            <source>边2区域</source>
            <translation>Edge 2 region</translation>
        </message>
        <message>
            <source>边2行</source>
            <translation>Edge 2 row</translation>
        </message>
        <message>
            <source>边2角度</source>
            <translation>Edge 2 angle</translation>
        </message>
        <message>
            <source>边位置</source>
            <translation>Edge position</translation>
        </message>
        <message>
            <source>边候选位置</source>
            <translation>Edge candidate positions</translation>
        </message>
        <message>
            <source>边候选幅值</source>
            <translation>Edge candidate amplitudes</translation>
        </message>
        <message>
            <source>边对数</source>
            <translation>Edge pair count</translation>
        </message>
        <message>
            <source>边对量宽</source>
            <translation>Edge-pair width</translation>
        </message>
        <message>
            <source>边对量宽 = measure_pairs 量一对边的宽度；单边找位 = measure_pos 找单条边的位置。要沿一条边**拟合直线**（角度/直线度）请用「拟合直线」节点；要一圈边拟合圆用「找圆」</source>
            <translation>Edge-pair width = measure_pairs measures the width between a pair of edges; Single-edge position = measure_pos finds the position of a single edge. To **fit a line** along an edge (angle/straightness) use the "Fit Line" node; to fit a circle to a ring of edges use "Find Circle"</translation>
        </message>
        <message>
            <source>边幅值</source>
            <translation>Edge amplitude</translation>
        </message>
        <message>
            <source>边幅值阈值</source>
            <translation>Min edge amplitude</translation>
        </message>
        <message>
            <source>边提取</source>
            <translation>Edge Extraction</translation>
        </message>
        <message>
            <source>边极性</source>
            <translation>Edge polarity</translation>
        </message>
        <message>
            <source>边缘占比</source>
            <translation>Edge ratio</translation>
        </message>
        <message>
            <source>边缘占比上限</source>
            <translation>Max edge ratio</translation>
        </message>
        <message>
            <source>边缘占比下限</source>
            <translation>Min edge ratio</translation>
        </message>
        <message>
            <source>边缘图</source>
            <translation>Edge Image</translation>
        </message>
        <message>
            <source>边缘容差倍数</source>
            <translation>Edge tolerance factor</translation>
        </message>
        <message>
            <source>边缘来源</source>
            <translation>Edge source</translation>
        </message>
        <message>
            <source>边缘点数</source>
            <translation>Edge pixel count</translation>
        </message>
        <message>
            <source>边缘点数 ÷ 图幅。干净表面是个很小的常数，划伤/锈蚀/印歪都会把它顶上去——不用画 ROI 也不用训模型，一条限值就判完</source>
            <translation>Edge pixel count ÷ image area. On a clean surface it is a small constant; scratches, rust or skewed printing all push it up — no ROI to draw and no model to train, a single limit does the judging</translation>
        </message>
        <message>
            <source>边缘阈值</source>
            <translation>Edge threshold</translation>
        </message>
        <message>
            <source>边长1</source>
            <translation>Side length 1</translation>
        </message>
        <message>
            <source>边长1上限</source>
            <translation>Max side length 1</translation>
        </message>
        <message>
            <source>边长1下限</source>
            <translation>Min side length 1</translation>
        </message>
        <message>
            <source>边长2</source>
            <translation>Side length 2</translation>
        </message>
        <message>
            <source>边长2上限</source>
            <translation>Max side length 2</translation>
        </message>
        <message>
            <source>边长2下限</source>
            <translation>Min side length 2</translation>
        </message>
        <message>
            <source>过暗方差倍数</source>
            <translation>Dark variance factor</translation>
        </message>
        <message>
            <source>过暗绝对阈值</source>
            <translation>Dark absolute threshold</translation>
        </message>
        <message>
            <source>运动方向</source>
            <translation>Motion direction</translation>
        </message>
        <message>
            <source>运动输出</source>
            <translation>Motion Output</translation>
        </message>
        <message>
            <source>运动量 D</source>
            <translation>Motion D</translation>
        </message>
        <message>
            <source>运动量 X</source>
            <translation>Motion X</translation>
        </message>
        <message>
            <source>运动量 Y</source>
            <translation>Motion Y</translation>
        </message>
        <message>
            <source>运算</source>
            <translation>Operation</translation>
        </message>
        <message>
            <source>运行时睡这么久，用来验证工位耗时统计</source>
            <translation>Sleeps this long when run, to verify the station timing statistics</translation>
        </message>
        <message>
            <source>这一次用哪个品种的模板：−1 = 用下面的模板参数（画布上编辑的那一套）；0 起 = 用「品种模板」里这个品种的模板集（没有这个品种的模板就报未训练）。「品种模板」为空时不分品种、一律用下面的模板参数。对位时不看它：对位引擎每拍按当前品种下发（FSPC 切品种后自然生效）；画布试跑可以手填</source>
            <translation>Which product's templates to use this time: −1 = the template parameters below (the set edited on the canvas); 0 and up = that product's template set in "Product templates" (reports untrained if that product has none). When "Product templates" is empty, products are not distinguished and the template parameters below are always used. Ignored during alignment: the alignment engine sends the current product every shot (takes effect after FSPC switches products); can be filled in by hand for a trial run on the canvas</translation>
        </message>
        <message>
            <source>这一次用第几个模板找：0 = 基准，1..4 = 候补。全部模板在加载 / 改参数时就训好，切换只选下标、不重训。对位时不看它：对位引擎每拍下发候补区间，在同一帧上逐个试（模板 0 永远参与，首个成功即停）</source>
            <translation>Which template to search with this time: 0 = base, 1..4 = candidates. All templates are trained on load / parameter change, so switching only picks an index and never retrains. Ignored during alignment: the alignment engine sends a candidate range per shot and the templates are tried one by one on the same frame (template 0 always takes part, first success wins)</translation>
        </message>
        <message>
            <source>这一段长度沿哪个方向量的（0° = 水平沿列，逆时针为正，与拟合直线的角度同源）。非线性标定下横竖两个方向的比例并不相等，方向填错读数就偏</source>
            <translation>Direction along which this length was measured (0° = horizontal, along the columns; counterclockwise is positive; same convention as the Fit Line angle). Under nonlinear calibration the horizontal and vertical scales are not equal, so a wrong direction biases the reading</translation>
        </message>
        <message>
            <source>进了 EWMA</source>
            <translation>Fed to EWMA</translation>
        </message>
        <message>
            <source>连在本节点后面的节点都归它管：不放行时那一支整支不跑，记「不适用」，不算 NG。按同一个条件源分几支（正面 / 反面、型号 1 / 2）时，每支放一个条件节点</source>
            <translation>Every node wired after this one is governed by it: when it blocks, that whole branch does not run and is recorded as "N/A", not NG. When splitting into several branches on the same condition source (front / back, model 1 / 2), put one Condition node on each branch</translation>
        </message>
        <message>
            <source>连接最大间距</source>
            <translation>Max join gap</translation>
        </message>
        <message>
            <source>连续偏离的点数够这么多才算一段缺陷——滤掉单点的噪声（灰尘、反光）；没量到的点不打断一段</source>
            <translation>This many consecutive deviating points make a defect — filters single-point noise (dust, glare); points where no edge was found do not break a defect</translation>
        </message>
        <message>
            <source>连续超差的点并成一段算一个缺陷，不是逐点计数</source>
            <translation>Consecutive out-of-tolerance points merge into one segment that counts as one defect; points are not counted one by one</translation>
        </message>
        <message>
            <source>追溯</source>
            <translation>Traceability</translation>
        </message>
        <message>
            <source>逆八字</source>
            <translation>Reverse eight-shape</translation>
        </message>
        <message>
            <source>选中像素数 ÷ 图幅。印刷偏色、喷涂漏喷、指示灯没亮，都会让这个数掉下来</source>
            <translation>Selected pixel count ÷ image area. Off-color printing, missed spray coating or an unlit indicator lamp all make this number drop</translation>
        </message>
        <message>
            <source>选中占比</source>
            <translation>Selected ratio</translation>
        </message>
        <message>
            <source>选中占比上限</source>
            <translation>Max selected ratio</translation>
        </message>
        <message>
            <source>选中占比下限</source>
            <translation>Min selected ratio</translation>
        </message>
        <message>
            <source>选中点数</source>
            <translation>Selected pixel count</translation>
        </message>
        <message>
            <source>透视形变</source>
            <translation>Perspective deformation</translation>
        </message>
        <message>
            <source>逐个检测</source>
            <translation>Per-instance inspection</translation>
        </message>
        <message>
            <source>逐像素挑出最清晰那一层拼成的图——**这就是要拿去检测的那一张**。关掉可以省一次 select_grayvalues_from_channels，但那样本节点就只剩深度图了</source>
            <translation>The image assembled pixel by pixel from the sharpest layer — **this is the one to inspect**. Turning it off saves one select_grayvalues_from_channels call, but then this node outputs only the depth map</translation>
        </message>
        <message>
            <source>逐字差异</source>
            <translation>Per-char differences</translation>
        </message>
        <message>
            <source>逐斑排序</source>
            <translation>Blob order</translation>
        </message>
        <message>
            <source>逐行文本</source>
            <translation>Text per line</translation>
        </message>
        <message>
            <source>递增一次 = 丢掉当前训练态，从头开始</source>
            <translation>Each increment = discard the current training state and start over</translation>
        </message>
        <message>
            <source>递增一次 = 把「训练文件夹」里的图一次训完（会先清空当前训练态）</source>
            <translation>Each increment = train on all images in "Training folder" in one go (clears the current training state first)</translation>
        </message>
        <message>
            <source>递增一次 = 把下一帧分割出的字存成字模（外接框外扩 2 px，每字一张），填了字模文件就落盘。只认那一帧：示教时送一件印得好的</source>
            <translation>Increment once = store the characters segmented in the next frame as templates (bounding box plus 2 px, one per character), saved to the template file if one is set. Only that one frame counts: present a well-printed part when teaching</translation>
        </message>
        <message>
            <source>递增一次 = 把下一帧并进模型。界面的「训练」按钮改的就是它</source>
            <translation>Each increment = merge the next frame into the model. This is what the "Train" button changes</translation>
        </message>
        <message>
            <source>递增一次 = 收尾（prepare 并落盘），之后才能比对</source>
            <translation>Each increment = finish up (prepare and save to disk); comparison is possible only after that</translation>
        </message>
        <message>
            <source>递增一次 = 用参考图重训一次。界面的「训练」按钮改的就是它（与形状匹配、NCC 同一套机制）</source>
            <translation>Each increment = retrain once from the reference image. This is what the "Train" button changes (same mechanism as Shape Match and NCC)</translation>
        </message>
        <message>
            <source>递增一次 = 用参考图重训一次。界面的「训练」按钮改的就是它（与形状匹配、差分比对同一套机制）</source>
            <translation>Each increment = retrain once from the reference image. This is what the "Train" button changes (same mechanism as Shape Match and Variation Compare)</translation>
        </message>
        <message>
            <source>递增一次 = 用训练图把全部模板重训一次。界面的「训练」按钮改的就是它</source>
            <translation>Incrementing it once retrains all templates from the training images. The "Train" button changes this</translation>
        </message>
        <message>
            <source>逗号分隔、一格一个，* 表示这一格不管（例：红,黑,*,白）；空 = 只要求每格都认出颜色（没有 unknown）</source>
            <translation>Comma separated, one per cell, * means do not care about that cell (e.g. red,black,*,white); empty = only require every cell to be recognized (no unknown)</translation>
        </message>
        <message>
            <source>逗号分隔的多码制清单，取值须在「码制」枚举内（不含 auto）；非空时覆盖单选的「码制」参数，以多值传给 find_bar_code</source>
            <translation>Comma-separated list of code types; values must come from the "Code type" enum (excluding auto). When not empty it overrides the single-choice "Code type" parameter and is passed to find_bar_code as multiple values</translation>
        </message>
        <message>
            <source>逗号分隔，取值须在「类型」枚举内；非空时覆盖单选的「类型」。**HALCON 没有二维码的自动判别**——建模时类型就定死了，所以这里是「建 N 个模型按清单顺序试，第一个读到就收手」，N 种类型最坏要解 N 遍，节拍按最坏算。**顺序有讲究**：GS1 DataMatrix 与 Data Matrix ECC 200 会读出同一个物理符号（码文不同——GS1 那档会拆应用标识符），把想要的那一档排前面</source>
            <translation>Comma-separated; values must come from the "Type" enum. When not empty it overrides the single-choice "Type". **HALCON has no automatic 2D code type detection** — the type is fixed when the model is created, so this means "build N models, try them in list order, stop at the first successful read"; with N types the worst case decodes N times, so budget cycle time for the worst case. **Order matters**: GS1 DataMatrix and Data Matrix ECC 200 read the same physical symbol (with different text — the GS1 option splits out the application identifiers), so put the one you want first</translation>
        </message>
        <message>
            <source>通信</source>
            <translation>Communication</translation>
        </message>
        <message>
            <source>通用 数字+大写</source>
            <translation>Universal digits + uppercase</translation>
        </message>
        <message>
            <source>通用 纯数字</source>
            <translation>Universal digits only</translation>
        </message>
        <message>
            <source>通过</source>
            <translation>Passed</translation>
        </message>
        <message>
            <source>通道</source>
            <translation>Channel</translation>
        </message>
        <message>
            <source>通道提取</source>
            <translation>Channel extraction</translation>
        </message>
        <message>
            <source>通道提取：取 R/G/B/H/S/V 中的一个当灰度图交给下游；颜色距离：给一个参考色，输出「越像越暗」的距离图——一个容差顶三对通道阈值，整体明暗漂移时也不会全线失守；拆成三张：出 imageR / imageG / imageB（image = R）；转灰度：彩图转一张灰度图（中途的彩图要灰度时用）</source>
            <translation>Channel: pass one of R/G/B/H/S/V downstream as a gray image; Color distance: give a reference color, output a distance image that is darker the closer it is — one tolerance replaces three pairs of channel thresholds and survives overall brightness drift; Split into three: output imageR / imageG / imageB (image = R); To gray: convert a color image to one gray image (when a color image midway needs to be gray)</translation>
        </message>
        <message>
            <source>逻辑</source>
            <translation>Logic</translation>
        </message>
        <message>
            <source>邻域尺寸</source>
            <translation>Neighborhood size</translation>
        </message>
        <message>
            <source>邻接方向</source>
            <translation>Neighbor direction</translation>
        </message>
        <message>
            <source>部署新模型时自动记下的上一版交付包目录；「样本」页的「退回上一版」把它与「模型交付包」互换。手改没有必要</source>
            <translation>The previous delivery package folder, recorded automatically when a new model is deployed; "Roll back" on the Samples page swaps it with "Model package". No need to edit it by hand</translation>
        </message>
        <message>
            <source>都是为了把背景压掉、让缺陷凸出来，各治一种背景：
**高斯低通**——压细噪点，留划痕/破洞这类大一点的突变（书 16.2/16.3）；
**高斯差分带通**——同时压掉细噪点**和**渐变照明，只留中间那一段尺度（书 16.5 污染区域）；
**正弦带通**——专治**周期纹理**（网纹布、点阵、丝网），把那一个频率抠掉（书 16.4）；
**Laws**——按方向找纹理异常（折痕、跳线）（书 7.4）；
**顶帽**——只留比结构元**小**的亮东西（毛刺、亮点），**底帽**留暗的（书 8.3）</source>
            <translation>All of these suppress the background so defects stand out; each one targets a different kind of background:
**Gaussian low-pass** — suppresses fine noise and keeps larger abrupt changes such as scratches/holes (book 16.2/16.3);
**DoG band-pass** — suppresses fine noise **and** gradual illumination changes at the same time, keeping only the middle range of scales (book 16.5, contaminated areas);
**Sine band-pass** — made for **periodic textures** (mesh fabric, dot matrix, screen mesh), notching out that one frequency (book 16.4);
**Laws** — finds texture anomalies by direction (creases, skipped threads) (book 7.4);
**Top-hat** — keeps only bright things **smaller** than the structuring element (burrs, bright spots); **bottom-hat** keeps the dark ones (book 8.3)</translation>
        </message>
        <message>
            <source>采集</source>
            <translation>Acquire</translation>
        </message>
        <message>
            <source>重采样的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性，与卡尺等测量算子同一口径</source>
            <translation>Resampling points almost always fall between pixels, and nearest neighbor wipes out subpixel information; bilinear by default, the same convention as Caliper and the other measuring tools</translation>
        </message>
        <message>
            <source>量到个数</source>
            <translation>Measured count</translation>
        </message>
        <message>
            <source>量到个数下限</source>
            <translation>Min measured count</translation>
        </message>
        <message>
            <source>量到的角度相对 ROI 角度允许偏多少度，1e9 = 不判。只给容差不给上下限是有意的：角度是循环量，上下限窗口在 ±90° 处必然留盲区</source>
            <translation>How many degrees the measured angle may deviate from the ROI angle; 1e9 = not judged. Giving only a tolerance and no upper/lower limits is deliberate: angle is cyclic, and a limit window always leaves a blind spot at ±90°</translation>
        </message>
        <message>
            <source>量区间的区域</source>
            <translation>Region for the range</translation>
        </message>
        <message>
            <source>量宽=每个卡尺量一对边的距离（缝宽、壁厚）；找位=量单条边相对路径的有符号偏移（轮廓起伏、跳动）</source>
            <translation>Width = each caliper measures the distance between a pair of edges (gap width, wall thickness); Position = measures the signed offset of a single edge from the path (contour undulation, runout)</translation>
        </message>
        <message>
            <source>量测</source>
            <translation>Measure</translation>
        </message>
        <message>
            <source>量测值</source>
            <translation>Measured value</translation>
        </message>
        <message>
            <source>量测值上限</source>
            <translation>Max measured value</translation>
        </message>
        <message>
            <source>量测值下限</source>
            <translation>Min measured value</translation>
        </message>
        <message>
            <source>量测切向半宽</source>
            <translation>Measure tangential half-width</translation>
        </message>
        <message>
            <source>量测半宽</source>
            <translation>Measure half-width</translation>
        </message>
        <message>
            <source>量测半长</source>
            <translation>Measure half-length</translation>
        </message>
        <message>
            <source>量测框沿切向平均的是弦而非弧，半径被系统性拉小 L²/(6R)（L=量测半宽、R=半径）；开启后按该解析式补偿。半宽越大、圆越小，影响越大：L=5、R=20 时半径偏小约 0.21 px</source>
            <translation>The measure box averages along the tangent over a chord, not the arc, so the radius is systematically pulled smaller by L²/(6R) (L = measure half-width, R = radius); when on, this analytic term is compensated. The larger the half-width and the smaller the circle, the bigger the effect: at L=5, R=20 the radius reads about 0.21 px too small</translation>
        </message>
        <message>
            <source>量测模式</source>
            <translation>Measure mode</translation>
        </message>
        <message>
            <source>量测点数</source>
            <translation>Measure points</translation>
        </message>
        <message>
            <source>量测矩形</source>
            <translation>Measure rectangle</translation>
        </message>
        <message>
            <source>量测阈值</source>
            <translation>Measure threshold</translation>
        </message>
        <message>
            <source>量线宽</source>
            <translation>Measure line width</translation>
        </message>
        <message>
            <source>金字塔层数</source>
            <translation>Pyramid levels</translation>
        </message>
        <message>
            <source>锐化</source>
            <translation>Sharpen</translation>
        </message>
        <message>
            <source>锐化 emphasize 提高边缘对比；直方图均衡与拉满量程都是**全局**变换，会改变灰度分布——下游若用固定灰度阈值（斑点的固定阈值档、浓淡检测的上下限）必须一起重标</source>
            <translation>Sharpen (emphasize) raises edge contrast; histogram equalization and full-range stretch are **global** transforms that change the gray-level distribution — if downstream tools use fixed gray thresholds (the fixed-threshold mode of Blob, the limits of Intensity Check), recalibrate them as well</translation>
        </message>
        <message>
            <source>锐化强度</source>
            <translation>Sharpen strength</translation>
        </message>
        <message>
            <source>锐化掩码</source>
            <translation>Sharpen mask</translation>
        </message>
        <message>
            <source>锐化窗口</source>
            <translation>Sharpen window</translation>
        </message>
        <message>
            <source>锐化（快，最稳）</source>
            <translation>Sharpen (fast, most stable)</translation>
        </message>
        <message>
            <source>锐化：不问模糊怎么来的，只把已有边缘的对比度拉高——最快最稳、不会出振铃，但它**没有恢复任何信息**，只是让眼睛更容易看见；去散焦/去运动：真正的反卷积，模糊半径给对了细节是真解回来的，给大了边缘旁会出一圈鬼影</source>
            <translation>Sharpen: ignores how the blur arose and only raises the contrast of existing edges — fastest and most stable, no ringing, but it **recovers no information at all**, it only makes things easier for the eye to see; Defocus / motion removal: true deconvolution — with the right blur radius the detail is genuinely recovered, while too large a radius leaves a ghost ring beside edges</translation>
        </message>
        <message>
            <source>错误号</source>
            <translation>Error no.</translation>
        </message>
        <message>
            <source>错误码</source>
            <translation>Error code</translation>
        </message>
        <message>
            <source>错误说明</source>
            <translation>Error text</translation>
        </message>
        <message>
            <source>镜像</source>
            <translation>Mirror</translation>
        </message>
        <message>
            <source>镜像方向</source>
            <translation>Mirror direction</translation>
        </message>
        <message>
            <source>长出来不足这么多像素的区域直接丢（书缺省 100）。与「筛选」组的面积下限是两道门：这一道在生长时就把碎片扔了</source>
            <translation>Regions that grow to fewer than this many pixels are discarded outright (book default 100). This and the min area in the "Filter" group are two separate gates: this one throws fragments away already during growing</translation>
        </message>
        <message>
            <source>长半轴</source>
            <translation>Semi-major axis</translation>
        </message>
        <message>
            <source>长半轴上限</source>
            <translation>Max semi-major axis</translation>
        </message>
        <message>
            <source>长半轴下限</source>
            <translation>Min semi-major axis</translation>
        </message>
        <message>
            <source>长度</source>
            <translation>Length</translation>
        </message>
        <message>
            <source>长度值（近似）</source>
            <translation>Length value (approx.)</translation>
        </message>
        <message>
            <source>长度方向</source>
            <translation>Length direction</translation>
        </message>
        <message>
            <source>长轴角度</source>
            <translation>Major axis angle</translation>
        </message>
        <message>
            <source>闭区间终点；小于起点时只试起点那一个</source>
            <translation>Inclusive range end; if smaller than the start, only the start template is tried</translation>
        </message>
        <message>
            <source>闭环</source>
            <translation>Closed loop</translation>
        </message>
        <message>
            <source>闭环对位</source>
            <translation>Closed-Loop Alignment</translation>
        </message>
        <message>
            <source>闭运算</source>
            <translation>Closing</translation>
        </message>
        <message>
            <source>闭运算半径</source>
            <translation>Closing radius</translation>
        </message>
        <message>
            <source>闭运算宽</source>
            <translation>Closing width</translation>
        </message>
        <message>
            <source>闭运算高</source>
            <translation>Closing height</translation>
        </message>
        <message>
            <source>间距容差</source>
            <translation>Spacing tolerance</translation>
        </message>
        <message>
            <source>间隙宽</source>
            <translation>Gap widths</translation>
        </message>
        <message>
            <source>阈值</source>
            <translation>Threshold</translation>
        </message>
        <message>
            <source>阈值 = max(绝对阈值, 方差倍数 × 该像素的标准差)。**这一项才是方差模型的意义**：训练时波动大的地方（边缘、纹理）自动放宽，稳定的地方自动收紧。调大 = 更宽容。改了即时生效，不必重训</source>
            <translation>Threshold = max(absolute threshold, variance factor × the standard deviation of that pixel). **This term is the whole point of the variance model**: places that fluctuated a lot during training (edges, texture) are loosened automatically, stable places are tightened. Larger = more tolerant. Changes take effect immediately, no retraining needed</translation>
        </message>
        <message>
            <source>阈值方式</source>
            <translation>Threshold method</translation>
        </message>
        <message>
            <source>阴影校正</source>
            <translation>Shading correction</translation>
        </message>
        <message>
            <source>阵列里除少数几个外每个卡尺都带角度，取样点落在像素之间，最近邻会抹平亚像素信息；缺省双线性</source>
            <translation>In an array nearly every caliper is rotated, so sampling points fall between pixels and nearest neighbor wipes out subpixel information; bilinear by default</translation>
        </message>
        <message>
            <source>阶段</source>
            <translation>Phase</translation>
        </message>
        <message>
            <source>阶段号</source>
            <translation>Phase number</translation>
        </message>
        <message>
            <source>降序</source>
            <translation>Descending</translation>
        </message>
        <message>
            <source>随机种子</source>
            <translation>Random seed</translation>
        </message>
        <message>
            <source>非线性标定</source>
            <translation>Nonlinear calibration</translation>
        </message>
        <message>
            <source>靠什么判断「这一层清不清晰」。带通对噪声更稳；高通更灵敏但噪声大时容易把噪点当成清晰细节</source>
            <translation>What decides "whether this layer is sharp". Band-pass is more robust to noise; high-pass is more sensitive but under heavy noise tends to take noise for sharp detail</translation>
        </message>
        <message>
            <source>面积</source>
            <translation>Area</translation>
        </message>
        <message>
            <source>面积从大到小</source>
            <translation>Area, largest first</translation>
        </message>
        <message>
            <source>面积值（近似）</source>
            <translation>Area value (approx.)</translation>
        </message>
        <message>
            <source>面积占比</source>
            <translation>Area ratio</translation>
        </message>
        <message>
            <source>面积占比上限</source>
            <translation>Max area ratio</translation>
        </message>
        <message>
            <source>面积占比下限</source>
            <translation>Min area ratio</translation>
        </message>
        <message>
            <source>顶点 x（列）</source>
            <translation>Corner x (column)</translation>
        </message>
        <message>
            <source>顶点 y（行）</source>
            <translation>Corner y (row)</translation>
        </message>
        <message>
            <source>顶点列</source>
            <translation>Corner column</translation>
        </message>
        <message>
            <source>顶点应当是多少度。这里的夹角是**有向**的 0–180°：90 是直角、180 是一条直线、小于 90 是锐角——与「两条无向直线的夹角」不同，后者分不出 120° 和 60°</source>
            <translation>What angle the corner should have. The angle here is **directed**, 0–180°: 90 is a right angle, 180 is a straight line, below 90 is acute — unlike "the angle between two undirected lines", which cannot tell 120° from 60°</translation>
        </message>
        <message>
            <source>顶点朝向</source>
            <translation>Corner direction</translation>
        </message>
        <message>
            <source>顶点行</source>
            <translation>Corner row</translation>
        </message>
        <message>
            <source>顺八字</source>
            <translation>Forward eight-shape</translation>
        </message>
        <message>
            <source>须为奇数。取「照明变化的空间尺度」，通常是目标特征的好几倍——取小了会把特征本身当成背景减掉</source>
            <translation>Must be odd. Use the "spatial scale of the illumination variation", usually several times the target feature size — too small and the feature itself is subtracted as background</translation>
        </message>
        <message>
            <source>须为奇数。取目标边缘的宽度量级</source>
            <translation>Must be odd. Use roughly the width of the target edges</translation>
        </message>
        <message>
            <source>须为奇数。均值是掩码边长，中值取的是半径（边长 = 2×半径+1，算子内部换算）</source>
            <translation>Must be odd. For mean it is the mask side length; for median it is taken as the radius (side = 2×radius+1, converted internally)</translation>
        </message>
        <message>
            <source>须为奇数。矩形结构元的边长</source>
            <translation>Must be odd. Side length of the rectangular structuring element</translation>
        </message>
        <message>
            <source>预处理</source>
            <translation>Preprocess</translation>
        </message>
        <message>
            <source>预期方向</source>
            <translation>Expected orientation</translation>
        </message>
        <message>
            <source>频域正弦带通</source>
            <translation>FFT sine band-pass</translation>
        </message>
        <message>
            <source>频域滤波与 Laws 的原始输出是有正有负的实数，得压回 0–255 才能给下游。**开**：按本帧极值拉满（对比最强，但阈值随帧漂）；**关**：带通类以 128 为零点、低通/顶帽保持原灰度（阈值稳定，对比弱）。下游用固定阈值时关</source>
            <translation>The raw output of frequency-domain filters and Laws is signed real values and must be squeezed back into 0–255 before going downstream. **On**: stretch to the extremes of this frame (strongest contrast, but thresholds drift from frame to frame); **Off**: band-pass modes use 128 as zero, low-pass/top-hat keep the original gray levels (stable thresholds, weaker contrast). Turn it off when downstream uses fixed thresholds</translation>
        </message>
        <message>
            <source>频域高斯低通</source>
            <translation>FFT Gaussian low-pass</translation>
        </message>
        <message>
            <source>频域高斯差分带通</source>
            <translation>FFT DoG band-pass</translation>
        </message>
        <message>
            <source>颗粒度</source>
            <translation>Granularity</translation>
        </message>
        <message>
            <source>颜色</source>
            <translation>Color</translation>
        </message>
        <message>
            <source>颜色容差</source>
            <translation>Color tolerance</translation>
        </message>
        <message>
            <source>颜色序列</source>
            <translation>Color sequence</translation>
        </message>
        <message>
            <source>颜色提取</source>
            <translation>Color Extract</translation>
        </message>
        <message>
            <source>颜色识别</source>
            <translation>Color recognition</translation>
        </message>
        <message>
            <source>颜色距离</source>
            <translation>Color distance</translation>
        </message>
        <message>
            <source>首对</source>
            <translation>First pair</translation>
        </message>
        <message>
            <source>首对 / 末对 / 最宽：量测值取那一对的宽度；全部：量测值取全部宽度的均值。最宽与全部都会取回所有边对，拿到两对以上时另出间隙宽（gaps）、中心距（pitches）与节距统计</source>
            <translation>First / last / widest: the measured value is that pair's width; all: the measured value is the mean of all widths. Widest and all both fetch every pair and, with two pairs or more, also output gap widths (gaps), center distances (pitches) and pitch statistics</translation>
        </message>
        <message>
            <source>首边</source>
            <translation>First edge</translation>
        </message>
        <message>
            <source>高位字在前</source>
            <translation>High word first</translation>
        </message>
        <message>
            <source>高度场</source>
            <translation>Height field</translation>
        </message>
        <message>
            <source>高度重建方法</source>
            <translation>Height reconstruction method</translation>
        </message>
        <message>
            <source>高斯</source>
            <translation>Gaussian</translation>
        </message>
        <message>
            <source>高斯尺寸</source>
            <translation>Gaussian size</translation>
        </message>
        <message>
            <source>高斯尺寸，0 或 ≥3 的奇数；0 = 自动（纹理模板时逐级 3→9 试）。训练与查找两侧同做</source>
            <translation>Gaussian size: 0 or an odd number ≥ 3; 0 = auto (with Textured template, tries 3→9 step by step). Applied on both the training and the search side</translation>
        </message>
        <message>
            <source>高斯平滑的 sigma。噪点多就往大调（1.5~3），会同时抹掉细边；要保住细节就往小调</source>
            <translation>Sigma of the Gaussian smoothing. With lots of noise raise it (1.5–3), which also wipes out fine edges; lower it to keep detail</translation>
        </message>
        <message>
            <source>高斯形</source>
            <translation>Gaussian</translation>
        </message>
        <message>
            <source>高通（更灵敏）</source>
            <translation>High-pass (more sensitive)</translation>
        </message>
        <message>
            <source>高阈值</source>
            <translation>High threshold</translation>
        </message>
        <message>
            <source>高（抗反光）</source>
            <translation>High (glare-resistant)</translation>
        </message>
        <message>
            <source>鲁棒法的 ClippingFactor：离群判据 = 系数 × 残差的标准差，越小剔得越狠</source>
            <translation>ClippingFactor of the robust methods: outlier threshold = factor × standard deviation of the residuals; smaller removes more</translation>
        </message>
        <message>
            <source>黑顶帽</source>
            <translation>Black top-hat</translation>
        </message>
        <message>
            <source>默认 1：没识别到任何字符判 NG，与一维码/二维码一致；可选文字（如可能缺失的标签）设 0</source>
            <translation>Default 1: NG if no character is recognized, consistent with Barcode/2D Code; set 0 for optional text (e.g. a label that may be missing)</translation>
        </message>
    </context>
</TS>
