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
