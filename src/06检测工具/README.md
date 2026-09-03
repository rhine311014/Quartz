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
| `03卡尺` | `Caliper` | `quartz_tool_caliper` | 测量 | 已落地（S1-a） |
| `04找圆` | `FindCircle` | `quartz_tool_findcircle` | 测量 | 已落地（S1-a） |
| `05像素转物理` | `PixelToPhysical` | `quartz_tool_pixeltophysical` | 测量 | S5 |
| `06判定` | `Judge` | `quartz_tool_judge` | 判定 | 已落地（S1-a） |
| `07PLC读` | `PlcRead` | `quartz_tool_plcread` | 通信 | S3 |
| `08PLC写` | `PlcWrite` | `quartz_tool_plcwrite` | 通信 | S3 |
| `09存图` | `ImageSave` | `quartz_tool_imagesave` | 输出 | S3 |

算子里所有 HALCON 调用必须 `try/catch (HException&)` 转成 `ToolStatus::Failed`。判定只由 `Judge` 发布，其它任何地方不再判一次。
