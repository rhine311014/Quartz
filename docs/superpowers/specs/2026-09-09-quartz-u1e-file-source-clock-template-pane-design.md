# U1-e 设计：文件来源工位不开相机（内部节拍器）与模板制作界面的「模板」浏览窗

> 日期：2026-09-09　状态：用户已定（11:59「模拟相机为什么会常驻？不应该按照我配置的流程走吗」→ 12:02「顺便把下面这个一起修改了：制作模板界面增加一个浏览窗显示提取到的模板图片和轮廓掩模」）；按 plan-first 单次确认后直接实施。
> 上游：`docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`（U1-d）、`docs/验收记录-U1d.md`。

## 1. 用户决策

| # | 决策 |
|---|------|
| E1 | 工位的取图来源**以流程里的图像源节点为准**：来源是文件/文件夹时不开相机，节拍由工位内部节拍器给；来源是相机时与现在一样。 |
| E2 | 节点设置窗口（模板制作界面）增加「模板」浏览窗，常驻显示提取到的模板：参考图 + ROI 框 + 训练出的轮廓 + 掩模 + 负区域 + 一行信息；训练/掩模/负区域完成后自动刷新。 |

## 2. 现状与差距

- 装配器 `SolutionAssembler::build` 不看流程内容：每个工位按 `lstCameras` 开相机（`default.json` 的 `Sim1` 是"回放文件夹的模拟相机"），`startAll` 一律起流；U1-d 加的图像源「来源」只换像素、仍靠相机帧当节拍——于是两套"图从哪来"重叠、模拟相机白跑。
- 模板资产（`.model.json`/`.contours.hobj`/`.mask.hobj`/`.clutter.hobj`）只能通过「检视」模式临时叠到大图上，读文件的逻辑长在 `NodeSetupController::beginInspect` 里。

## 3. A：文件来源工位不开相机

### 3.1 判定规则（唯一定义，两处共用）
新增纯函数（`src/01视觉内核/StationFrameSource.h/.cpp`，quartz_vision）：
```cpp
enum class FrameSourceKind { Camera, File, Folder };
struct StationFrameSource { FrameSourceKind kind = FrameSourceKind::Camera; QString strNode; double dFps = 10.0; };
StationFrameSource frameSourceOf(const StationDef& def);   // 找第一个 type=="ImageSource" 的节点：params.source ∈ {"file","folder"} → File/Folder，fps 取 params.fps（缺省 10）；否则 Camera
```
装配器与运行画面都只问它，不各自解析键名。

### 3.2 图像源节点加「帧率」参数
`ImageSourceParams`：`fps`（Double，标签「帧率」，组「采集」，缺省 10.0，范围 0.1–200，1 位小数，后缀 fps，`strDependKey="source"`，`lstShowWhen={"file","folder"}`，提示「文件/文件夹来源时工位内部节拍器的出帧频率（连续模式）；软触发模式忽略」）；访问器 `fps()`；JSON 往返；`TestImageSource` 补断言（参数个数 4→5、缺省 10、往返）。

### 3.3 内部节拍器 `FrameClock`（`src/01视觉内核/FrameClock.h/.cpp`）
```cpp
class FrameClock {
public:
    using PushFn = std::function<void(const abi::FramePtr&)>;
    FrameClock(const QString& strStation, double dFps, abi::TriggerSource source);
    bool start(PushFn fnPush, bool bContinuous, QString* pErr);   // bContinuous=true 按 dFps 周期出帧；false 只等 tick()
    void stop();                                                    // 幂等；停线程后返回
    bool tick();                                                    // 立即出一帧（软触发用）；未 start 返回 false
    quint64 framesProduced() const;
};
```
帧：`nFrameId` 自增、`nTsUs=nowUs()`、`strCamera="文件回放"`、`source` 按工位触发模式、`hoImage` 空、`pKeepAlive` 空（不占任何池块）。线程用 `std::thread` + `std::atomic_bool`，周期睡眠分小段（≤50 ms）以便 `stop()` 及时；异常不外泄。

### 3.4 装配器改动（`SolutionAssembler`）
- `build()`：每个 local 工位先 `frameSourceOf(def)`。**File/Folder**：不为该工位创建/绑定任何相机（不进 `m_mapFanout`、不计 `nConsumers`；`lstCameras` 里的相机若没有别的工位消费就根本不建）；`Hardware` 触发 → `return false`「工位 X：图像源为文件/文件夹时不支持硬触发，请改连续或软触发」；`Comm` 沿用现有报错；建 `FrameClock`（fps 来自规则；Software 模式 `bContinuous=false` 并 `pRunner->setTriggerFn([pClock]{ return pClock->tick(); })`）存进 `m_mapClocks[strStation]`；日志 INFO「工位 X 图像源为文件来源，不开相机（Y）」。**Camera**：与现在完全一致。
- `startAll()`：工位启动后、相机起流前（或后，顺序无关）启动各节拍器，推帧到 `pRunner->queue()`；失败按相机同款回滚。`stopAllLocked()`/`stopAll()`：先停节拍器再停相机、工位。`resetContainers()` 清 `m_mapClocks`。
- `collectStats()`：`RuntimeStats::stations` 不变；新增 `RuntimeStats::clocks`（`QVector<QPair<QString, quint64>>` 工位 → 已出帧数）供统计页/日志。
- 池块规则不变（文件来源工位不是相机消费者）。

### 3.5 运行画面
`RunWindow::onStationSelected`（及刷新工位信息处）：`frameSourceOf(*pStation).kind != Camera` → `m_pTopBar->setCameraLink(QStringLiteral("文件回放（不开相机）"), true)`；Camera 保持现状。相机告警回调对没有相机的工位不会触发，无需改。

### 3.6 测试
- `TestStationFrameSource.cpp`：三种来源识别、fps 缺省/读取、无图像源节点 → Camera。
- `TestFrameClock.cpp`：连续 20 fps 1 s 内 ≥10 帧且帧号递增；tick() 单发；stop 幂等且 ≤200 ms 返回。
- `TestSolutionAssembler.cpp`（已有则追加）：文件来源工位 + `lstCameras=["Sim1"]` → `build` 成功、`camera("Sim1")==nullptr`（未创建）、`startAll` 后 1.5 s 内 ≥3 条记录、记录 `pFrame->hoImage.Width()` 为文件图宽（`displayFrameFor` 生效）、`stopAll` 干净；Software 模式 `softTrigger()` 恰好一条记录；Hardware → build 失败且文案含「不支持硬触发」；相机来源工位行为不变（`camera("Sim1")` 非空）。
- 无头 `default.json` 仍 `pass=20`（它是相机来源）。

## 4. B：模板制作界面的「模板」浏览窗

### 4.1 模板资产读取抽成公共函数（`src/09界面/节点设置/TemplateArtifacts.h/.cpp`）
```cpp
struct TemplateArtifacts {
    bool bValid = false; QString strError;            // 未训练/缺文件/摘要不完整/读失败 → bValid=false + 人话原因
    HalconCpp::HImage hoRef;                           // 参考图（灰度）
    QVector<abi::OverlayItem> overlays;                // ROI 框(Info) + 轮廓(Ok) + 负区域边界(Ng) + 原点十字(Ok)
    bool bHasMask = false; HalconCpp::HRegion hoMask;  // 掩模区域（半透明填充由视图画）
    QString strInfo;                                   // 「对比度 低/高/最小 = a/b/c · 层数 N · 训练于 T」
    QString strRefPath, strModelStem;
};
TemplateArtifacts loadTemplateArtifacts(const vision::Solution& solution, const QString& strStation, const QString& strNode);
```
逻辑从 `NodeSetupController::beginInspect`（含匿名命名空间里的 `contoursToOverlay`/`originCross` 与 `nodeParam`/`loadRefImage`）**逐字搬**；`beginInspect` 改为调用它后只负责进入检视模式（视图与 UI 收放），文案与判定不变。

### 4.2 `TemplatePane`（`src/09界面/节点设置/TemplatePane.h/.cpp`，QWidget）
- 一个 `HalconView`（静态图模式）+ 顶部标题「模板」+ 底部信息行（PlainText）。`void show(const TemplateArtifacts&)`：`beginStaticImage(hoRef)`、`setStaticOverlays(overlays)`、`bHasMask ? setEditRegion(hoMask, 掩模填充色) : clearEditRegion()`、信息行=strInfo；`void showEmpty(const QString& strWhy)`：清视图、信息行写原因（如「尚未训练」）。最小高度 240。
- 只读：不接 ROI/区域信号。

### 4.3 `NodeSetupWindow`
- 右栏改成 `QSplitter(Vertical){ PropertyPanel | TemplatePane }`（初始 60/40），整个右栏仍在原水平分割器里。
- `refreshTemplatePane()`：节点类型为 `ShapeMatch` → 显示并 `load`；其它类型 → 整块隐藏。调用点：`open()` 设完目标之后；`NodeSetupController::paramsChanged()`（训练成功、掩模/负区域完成都会发）；`onLocalRunFinished` 不调（模板不随试跑变）。
- 「检视」按钮保留。

### 4.4 测试
- `TestTemplateArtifacts.cpp`：临时 recipes 根 + 插件目录显式传入；用 `registry.create("ShapeMatch")` 按 `TestShapeMatch.cpp` 的 rig 训练一份模型（`refImage` 指向临时目录里落盘的例图、`modelRoi`、`trainRequest`）后 `loadTemplateArtifacts` → `bValid`、overlays 含 Rect 与 ≥1 条 Ok 轮廓与原点十字、`strInfo` 含「层数」；未训练 → `!bValid` 且 `strError` 含「尚未训练」；写一个掩模 `.hobj` 并设 `maskFile` → `bHasMask`。
- 界面：一次性驱动打开设置窗口（形状匹配节点，已训练）截图入库 `docs/images/u1e-template-pane.png`。

## 5. 不在本切片
- 模板浏览窗的缩放/拖拽交互（`HalconView` 已有滚轮缩放即可）；模板缩略图导出；`SimCamera` 目录回放的去留（演示与测试仍用）。

## 6. 提交与门槛
两项各自独立提交（A：`feat(core,app): 文件来源工位不开相机…`；B：`feat(ui): 节点设置窗口模板浏览窗…`），零警告、全量用例只增不减、无头 `pass=20`、12 s 冒烟；DEVLOG 各一条；验收记录 `docs/验收记录-U1d.md` §6 补一节「U1-e 追加」。
