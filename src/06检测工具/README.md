# 06检测工具（每个算子一个 DLL）

每个子目录是一个独立的 SHARED target，产物 `plugins/tools/quartz_tool_<名字>.dll`。改一个算子只编译它自己，重启主程序即生效。

每个子目录两对文件加一个 `Plugin.cpp`：

| 文件 | 放什么 |
|---|---|
| `XxxTool.h/.cpp` | 算法与 `run`，继承 `quartz::abi::ITool` |
| `XxxParams.h/.cpp` | `ParamSpec` 声明与 `ParamSet` 到成员的映射 |
| `Plugin.cpp` | 两个导出函数：`quartzToolAbi()` 返回指纹，`quartzRegisterTools()` 登记工厂 |

算子只能链接 `quartz_abi.dll`、`quartz_foundation`、QtCore、HALCON、OpenCV，**不得链接 `quartz_vision`，不得出现 QtWidgets**。

| 子目录 | 类型名 | DLL | 分类 | 切片 |
|---|---|---|---|---|
| `00模板` | `Template` | `quartz_tool_template` | 输出 | S0-b2 |
| `01图像源` | `ImageSource` | `quartz_tool_imagesource` | 采集 | 已落地（S1-a） |
| `02形状匹配` | `ShapeMatch` | `quartz_tool_shapematch` | 定位 | 已落地（S1-a） |
| `03卡尺` | `Caliper` | `quartz_tool_caliper` | 测量 | 已落地（S1-a）+T2 P1 |
| `04找圆` | `FindCircle` | `quartz_tool_findcircle` | 测量 | 已落地（S1-a）+T2 P1 |
| `05像素转物理` | `PixelToPhysical` | `quartz_tool_pixeltophysical` | 测量 | S5 |
| `06判定` | `Judge` | `quartz_tool_judge` | 判定 | 已落地（S1-a） |
| `07PLC读` | `PlcRead` | `quartz_tool_plcread` | 通信 | S3 |
| `08PLC写` | `PlcWrite` | `quartz_tool_plcwrite` | 通信 | S3 |
| `09存图` | `ImageSave` | `quartz_tool_imagesave` | 输出 | S3 |
| `10斑点` | `Blob` | `quartz_tool_blob` | 检测 | 已落地（T1） |
| `11浓淡检测` | `Gray` | `quartz_tool_gray` | 检测 | 已落地（T1） |
| `12拟合直线` | `FitLine` | `quartz_tool_fitline` | 测量 | 已落地（T1） |
| `13几何运算` | `GeoCalc` | `quartz_tool_geocalc` | 测量 | 已落地（T1） |
| `14一维码` | `BarCode` | `quartz_tool_barcode` | 追溯 | 已落地（T1） |
| `15二维码` | `DataCode` | `quartz_tool_datacode` | 追溯 | 已落地（T1） |
| `16OCR` | `Ocr` | `quartz_tool_ocr` | 追溯 | 已落地（T1） |
| `17位置修正` | `Fixture` | `quartz_tool_fixture` | 定位 | 已落地（M2-T1） |
| `21预处理` | `Preprocess` | `quartz_tool_preprocess` | 采集 | 已落地（M6a） |
| `22几何校正` | `Rectify` | `quartz_tool_rectify` | 采集 | 已落地（M6a） |

分类（按 `category()` 现状，共 7 类）：采集、定位、测量、检测、判定、追溯、输出。（`05`/`07`/`08`/`09` 目录尚无代码，暂无「通信」分类。）

### `17位置修正`（Fixture，M2-T1）

基恩士 K8「位置修正是所有工具的第一步」对应的节点（缺口存档 A-06）。把「参考图上的某个位姿」与
「当前图上量到的同一个位姿」配成一对，算出基准坐标系 `base` 发进结果表，下游八个带 ROI 的算子经
`abi::BaseTransform` 消费它，ROI 就跟着来料走。形状匹配也会发 `base`，区别在于它要有可训练的模板，
而本节点只用几何量（一个孔的圆心、一条边的角度、两个孔的连线），不需要模板。

三种来源：`point`（只跟平移）、`pointAngle`（位置取 A、角度取 B 的角度字段）、`twoPoints`
（位置取 A、角度由 A→B 连线定，可选按两点距离比一并校正尺度）。找圆的圆心、几何运算的交点都直接当
「点」用——它们输出的就是 `row`/`col`。

**坐标口径是这个节点的命门**：`vector_angle_to_rigid` / `vector_to_similarity` 按 point_2d 口径解矩阵
（直接套矩阵），而下游消费 `base` 走的是像素口径（先 +0.5 再套再 −0.5），两者在带旋转时差整 1 px。
算子给喂进原语的坐标统一 +0.5 来对齐，判据是 `TestFixture.cpp` 第 ① 组（含 180° 姿态与「按错误口径
建矩阵会差 √2 px」的分辨力自证）。

示教没有回写通道（`applyParams` 是单向的）：把本节点某一帧输出的 `curRow`/`curCol`/`curAngle` 填进
`refRow`/`refCol`/`refAngle` 即完成示教，界面层按 M1-T5「以当前值生成」那套 `setParam` 做成按钮。

上游这一帧没量到（NaN）时**不发 base**：`ResultTable::frameMat` 对缺键返回单位阵，下游 ROI 原样停在
参考位置；反过来发一个含 NaN 的矩阵会让下游每个 ROI 的中心都变成 NaN，报出来的错误码与真实原因无关。

算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`。判定只由 `Judge` 发布，其它任何地方不再判一次。

- 跨键校验（如 sigma ≤ 0.5×量测半长、码制不支持的参数）一律在 `applyParams` 写成员之前拒绝，拒绝 = 参数一个字都没改，文案点名 HALCON 参数名。

## T2 P1 算子参数补齐（2026-09-10）

| 工具 | 新增参数键 | 新增输出字段 |
|---|---|---|
| `03卡尺`（Caliper） | `mode`、`edgeSelect`、`interpolation` | `count`、`distances`、`amplitude` |
| `04找圆`（FindCircle） | `sigma`、`distanceThreshold`、`randSeed` | 无 |
| `10斑点`（Blob） | `segMode`、`polarity`、`maskSize`、`dynOffset`、`varStdDev`、`varAbsThreshold`、`openRadius`、`closeRadius`、`circularityMin`、`anisometryMax`、`rectangularityMin`（共 11 个） | `usedThreshold` |
| `12拟合直线`（FitLine） | `sigma`、`distanceThreshold`、`randSeed` | 无 |
| `14一维码`（BarCode） | `elementSizeMax`、`orientation`、`orientationTol`、`measThresh`、`stopAfterResultNum`、`codeTypes`（共 6 个） | `types` |
| `15二维码`（DataCode） | `stopAfterResultNum`、`moduleSizeMin`、`moduleSizeMax`、`symbolSizeMin`、`symbolSizeMax`、`contrastMin`、`contrastTolerance`、`deformationTolerance`（共 8 个） | 无 |
| `16OCR`（Ocr） | 无新增键（`font` 枚举追加 `SEMI_Rej.omc`/`HandWritten_0-9_Rej.omc` 两项） | 无 |

- 基准系点变换统一走 `abi/BaseTransform.h`（`transformBasePoint`/`rotationOfBase`，affine_trans_pixel 像素口径，与 HALCON 图元变换同口径）——所有下游算子不得再直接调 `HHomMat2D::AffineTransPoint2d`。
- 流程引擎基准沿首前驱链继承：只有形状匹配发 `base`，中间隔着卡尺/找圆时下游仍拿得到。


### `21预处理`（Preprocess，M6a）

缺口存档 A-01。产出一张处理过的图放进结果表（键 `image`），下游把 `imageFrom` 指到这里就用上了；
原图原样留在上游，随时可以对照。

**五段定序流水，每段可关**：① 帧平均 ② 阴影校正 ③ 去噪 ④ 增强 ⑤ 灰度形态学。

计划里写的是「可串多步的步骤列表」，实现改成了定序，两条理由：
- **顺序不是自由的，物理上有对错**。帧平均必须在最前（它作用在原始帧上，放到滤波之后等于把已经抹平过的
  数据再平均一遍）；阴影校正（低频）在去噪（高频）之前，两者频段不同互不干扰；增强必须在去噪之后，
  否则等于把噪声一起放大；形态学放最后。把这条顺序固定下来，消掉一整类「参数都对但顺序摆错」的现场故障。
- 定序之后每个参数都是一等的 `ParamSpec`，属性面板今天就能渲染、带提示带范围带依赖显隐；
  一个 JSON 文本步骤列表这些全都没有，报错也报不到具体哪一步。真需要非常规顺序就串两个预处理节点。

**帧平均是唯一由我们自己写内核的一段**（`quartz::foundation::simd`）：它有跨帧状态（一个 uint32 累加器），
HALCON 没有对应算子。其余四段一律交给 HALCON——那些滤波它自己已经向量化且多线程，自研只会更慢还更容易错。
语义是「保持」：攒够 N 帧算一张平均图，之后一直输出这一张直到下一组攒满；第一组没满时原样出当前帧。
内存 O(1)，每帧都有图出，代价是输出比输入滞后最多 N 帧，且场景必须静止。
实测（`TestPreprocess.cpp` ①，注入噪声 σ=12）：单帧残差 RMS 12.01、4 帧 5.98（理论 6.01）、16 帧 3.01（理论 3.00）。

`mean`/`deviation` 由自研内核在**输出图**的连续缓冲上一遍扫出，不必为此建 HALCON 区域对象；
照明漂移、镜头脏污、增益被改都会先在这两个数上现形。

两处 HALCON 偏差写在代码注释里：中值滤波 `median_image` 取的是**半径**不是边长（界面统一给边长，算子内换算）；
四个灰度形态学的参数序是 `(MaskHeight, MaskWidth)`，**高在前**，与 `mean_image` 相反。

### `22几何校正`（Rectify，M6a）

缺口存档 A-02。与预处理的分工很清楚：**预处理改灰度，本节点改几何**。三种模式各自解决一类现场问题：

- **摆正**：用上游基准的**逆**把零件搬回参考位姿。之后下游 ROI 直接画在参考坐标里、**不必再接基准**；
  读码与 OCR 尤其受益，它们对倾斜远比对平移敏感。输出图幅**固定与输入相同**（不做成参数）——
  摆正的全部价值就是「输出坐标系 = 参考坐标系」，一旦让图幅跟着旋转外扩原点就漂了。
  代价是转出画面的边角被切掉，示教时把 ROI 留在中间区域即可。
  实测（`TestRectify.cpp` ②，整图转 25°）：摆正后圆心与参考位置偏差 **0.0029 px**；不接基准时找圆直接拟合失败。
- **圆环展开**：把一段圆环拉成矩形，角度成横轴、半径成纵轴。轴承、瓶盖、晶圆边缘这类圆形件，
  「沿圆周找缺陷 / 量壁厚」就退化成普通的沿直线量，卡尺、斑点、拟合直线全都能用。
  实测（计划的验收判据）：壁厚 20 px 的环，展开带跨度 60 → 输出高 120（径向放大 2 倍），
  卡尺量到 **39.70 px**（理论 40）；把放大改成 1 倍量到 **19.69**（理论 20）——后者是前者的分辨力对照。
- **裁剪缩放**：从大画幅切出一块，可再缩放。1.5 亿像素相机上，后面每个算子都在整幅图上跑是纯浪费。
  注意裁剪图**自带新原点**：下游坐标是裁剪图里的坐标。

三种模式的几何参数都**跟随基准**（中心、半径、ROI 经 `abi::BaseTransform`，与八个带 ROI 的算子同一套像素口径）。
裁剪跟随带旋转的基准时取变换后四角的**外接轴对齐包围盒**（`crop_rectangle1` 只能切轴对齐的），
这是有意的近似——真要跟着转，先用「摆正」把零件转正再裁，那条路径是精确的。

计划里还列了 projective（透视校正），v1 不做：它需要四组点对应或一份标定结果，前者要八个参数或四个上游节点
（参数面板会难用到没人会填），后者属于标定线的份额（M5）。等标定落地提供 `ICalibView` 之后，
本节点再加一个「按标定校正」的模式才是对的分工。

`affine_trans_image` 与 `transformBasePoint` **同属像素口径**，所以摆正直接用矩阵即可，
不需要像位置修正那样做 ±0.5 的换算——那是「从坐标构造矩阵」时才有的问题。