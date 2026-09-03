# 01视觉内核

分两半。`abi/` 子目录进 `quartz_abi.dll`，是主程序与全部算子 DLL 共用的契约；其余进 `quartz_vision` 静态库，只有主程序用，算子看不见。两半都是 QtCore 加 HALCON，**禁止 QtGui 与 QtWidgets**。

命名的一条例外（终审 M8）：**与 JSON 键一一对应的 DTO 公开成员沿用键名，不加类型前缀**——`Flow::nodes/edges/extra`、`Solution::stations/comm/assets`、`StationDef::flow`、`FlowInstance::order/tools/preds`、`RunRecord::report/queueStats` 都是这一类，改成 `vecNodes`/`mapTools` 反而会破坏「读 JSON 就知道对应哪个成员」的往返可读性，与既有 abi 结构（`RunContext::frame`、`pTable`）也是一脉相承。这是有意的取舍，不是疏漏，别顺手「修正」。**私有成员一律按规范**：`m_` + 类型前缀。

## abi/（quartz_abi.dll，共享库）

| 文件 | 放什么 |
|---|---|
| `AbiExport.h` | `QUARTZ_ABI_API` 导出宏（S0-b2 已落地） |
| `Frame.h` | 不可变帧：帧号、时间戳、件号、相机名、触发来源、`pKeepAlive`（持住像素所在的池）、HImage；`FramePtr`。**`pKeepAlive` 必须声明在 `hoImage` 之前**（成员逆序析构，池要比引用它内存的 HImage 后死），别调换；算子把 `frame()->hoImage` 拷出去且寿命超过 `FramePtr` 时，必须同时持住 `pKeepAlive` 或先 `CopyImage()` 深拷贝 |
| `ITool.h` | 算子唯一接口；虚函数只准尾部追加 |
| `ParamSpec.h` | 参数静态声明：键、显示名、层级、分组、类型、范围、枚举、显示条件、奇数约束 |
| `ParamSet.h/.cpp` | 校验后的参数值集 |
| `FieldDesc.h` | 输出字段自描述 |
| `ToolStatus.h` | 算子状态码 |
| `ResultTable.h/.cpp` | 标量表、坐标系表、图像表，点云槽位 |
| `RunContext.h` | 一次运行共享的上下文 |
| `ToolContext.h` | 单个节点的运行上下文 |
| `IToolRegistry.h` | 主程序实现、递给插件的注册接口 |
| `IInferenceEngine.h` | 推理引擎接口（从 02引擎 挪来，ToolContext 持其指针） |
| `ToolPluginAbi.h/.cpp` | 插件指纹结构与两个导出函数的签名（S0-b2 已落地） |
| `CheckItem.h` | 检查项结构与 QVariantMap 往返（S1-a 已落地） |
| `Overlay.h` | 叠加图元结构与 QVariantMap 往返（S1-a 已落地） |
| `PathExpand.h` | 路径展开与相对 recipes 路径解析（S1-a 已落地） |
| `ICommAccess.h` `ICalibView.h` | 算子访问通信与标定的只读接口，实现在主程序 |

## 其余（quartz_vision，静态库）

| 文件 | 放什么 |
|---|---|
| `ToolRegistry.h/.cpp` | `IToolRegistry` 的实现，类型名到工厂，重名拒绝（S0-b2 已落地） |
| `PluginHost.h/.cpp` | 扫描 `plugins/tools/`、SEH 下加载、指纹校验、调注册函数、绝不卸载（S0-b2 已落地） |
| `Flow.h/.cpp` | DAG 数据模型，连线只定顺序（S0-b3） |
| `FlowEngine.h/.cpp` | 全静态可重入执行器，v1 串行（S0-b3） |
| `Station.h/.cpp` | 工位定义（S0-b3） |
| `StationRunner.h/.cpp` | 工位线程：触发、取帧、跑流程、发布（S0-b3） |
| `RunRecord.h` | 一次运行的冻结结果（S0-b3） |
| `DisplayPack.h` | 显示包：叠加图元、检查项、节点状态（S1-a 已落地） |
| `LogThrottle.h` | 日志节流器（S1-a 已落地） |
| `Solution.h/.cpp` | 方案文件读写、`setParam` 热更新、脏标记（S0-b3） |
| `CalibTable.h/.cpp` | 工位标定结果（mm/px、坐标系），对位扩展的落点（S5） |
