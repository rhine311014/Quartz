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

分类（按 `category()` 现状，共 7 类）：采集、定位、测量、检测、判定、追溯、输出。（`05`/`07`/`08`/`09` 目录尚无代码，暂无「通信」分类。）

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
