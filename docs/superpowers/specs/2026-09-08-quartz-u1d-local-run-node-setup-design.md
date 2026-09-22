# U1-d 设计：编辑器本地执行（试跑/运行到此）与独立节点设置窗口

> 日期：2026-09-08　状态：用户已定方向、设计完成后直接实施（用户 22:35「开UI-D设计，设计完成后直接实施，明天我来检查」）
> 上游：`docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（U1 总设计）、`docs/验收记录-U1b.md` §6、`docs/验收记录-U1c.md` §6、`docs/验收记录-SM.md` §7.1（D1 异步训练失败不可见）
> 事实来源：2026-09-08 两份只读探索报告（内核执行路径 / UI 训练与 ROI 流程），文中 `文件:行` 均据此

## 1. 用户决策（2026-09-08）

| # | 决策 | 原话/依据 |
|---|------|-----------|
| D1 | 「试跑一帧」对**任何触发模式**都在编辑器本地用当前草稿 + 图像源真跑一遍整条流程，结果显示到预览与各节点 | 「节点没有单独运行按钮，点击试跑无反应」；AskUserQuestion 答复「两个都要」 |
| D2 | 另加「单节点运行」：跑到选中节点为止（含其上游） | 同上 |
| D3 | 模板/ROI/参数标定在**独立窗口**做，编辑器和运行画面都能打开，生产运行中也能改（参数/ROI 热更新即时生效、模型训完下一轮生效、不停机），**不在实时画面上做** | 「做模板还是跟之前一样在单独的界面做吧，这样在生产的时候也能修改模板参数，不在实时画面上做模板」；AskUserQuestion 答复「编辑器 + 运行画面都能开（推荐）」 |
| D4 | 设计完成后不再逐段征求确认，直接实施；不推送 | 「设计完成后直接实施明天我来检查」 |

## 2. 现状与差距（为什么用户看到「没反应」）

- 编辑器是**被动**的：只经 `DisplayThrottle::flushed → FlowEditController::onFlushed` 收产线跑出的帧。产线没跑就全「未跑」，预览空。
- 「试跑一帧」只对软触发工位发一次 `softTrigger`（`FlowEditController::onTrialRunClicked`），连续模式弹「画面即实时，不需要试跑」。09-08 日志证实用户三次在「停止」态点击启停按钮把产线停了——把「试跑」当成了「跑」。
- 内核只有「整条跑完」：`FlowEngine::run(inst, rc)`（`FlowEngine.h:49`）无「跑到某节点」参数；`NodeReport→DisplayPack` 打包内联在私有的 `StationRunner::runOne`（`StationRunner.cpp:202-233`），不可复用。
- 训练/掩模/负区域/检视/ROI 收放全部长在 `FlowEditController` 私有方法里（`FlowEditController.cpp:590-744, 829-1275`），只碰画布/工具栏两处；参考图取自编辑器实时预览的当前帧（`trainCurrentNode` :838），**依赖产线在跑**。
- 运行画面参数页只读（`RunWindow.cpp:69-77`），没有任何「打开节点设置」入口；`标定页/设备页` 等目录是空的，没有可落的空壳。

## 3. 总体结构

```
07适配层/LocalFlowRunner        本地执行器：草稿 Flow + 帧 → instantiate/run/打包 → RecordView（工作线程，信号回主线程）
01视觉内核/FlowEngine           run() 增 strStopAfter；buildDisplayPack() 抽成公开函数，StationRunner 复用
09界面/节点设置/NodeSetupWindow  独立窗口：静态工作图 + 参数面板 + 训练/区域/检视/ROI + 本地试跑
09界面/节点设置/NodeSetupController  从 FlowEditController 抽出的训练链/区域会话/检视/ROI 收放，经 ISetupView 操作视图
09界面/编辑器/FlowEditController       试跑=本地整条；节点卡 ▶ 运行到此；图上交互一律转交节点设置窗口
09界面/运行画面/RunWindow+TopBar 顶栏「模板设置」按钮 → nodeSetupRequested(station,node)
10应用/main.cpp                  三个窗口单例接线；LocalFlowRunner 由各窗口自持，共用同一 ToolRegistry
```

分层不变：内核不认识 Qt 部件；适配层只用 QObject/信号；界面层不 link `10应用`。

## 4. A 部分：编辑器本地执行

### 4.1 内核最小接口（`01视觉内核`）

1. `FlowEngine::run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter = QString())`：`strStopAfter` 非空时，按拓扑序跑到该节点（含）后**正常收尾**（其后节点不出现在 `RunReport::nodes`，`bOk` 只看已跑节点）；名字不在 `order` 里 → 与空串等价（跑完整条）。现有 `pStop`/`nDeadlineUs` 语义不变。
2. `vision::DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const FlowInstance& inst)`（新文件 `DisplayPack.cpp`，声明进 `DisplayPack.h`）：逐字搬 `StationRunner.cpp:202-233` 的三道闸门逻辑（全节点 ok、Judge 节点 ok、未中止），`StationRunner::runOne` 改为调用它。判定节点识别沿用 `tools.at(name)->typeName()=="Judge"`。
3. `FlowEngine::instantiate` 的 `ToolRegistry&` 若实现只读（`create()`/`paramSpecs()` 均 const）则改为 `const ToolRegistry&`；否则由 main.cpp 向窗口注入非 const 引用。裁定权在实施者，写进台账。

### 4.2 `LocalFlowRunner`（`07适配层/LocalFlowRunner.h/.cpp`，QObject，不含部件）

```cpp
struct LocalRunRequest {
    vision::Flow   flow;            // 要跑的流程（编辑器传 flowForApply(方案现行) 的合并副本；设置窗口传方案现行流程）
    QString        strStation;      // 只作 rc.strStation / RecordView.strStation
    QString        strStopAfter;    // 空=整条；否则跑到该节点为止
    abi::FramePtr  pFrame;          // 相机来源用的帧（可空）
    qint64         nBudgetMs = 0;   // 0=不限
};
struct LocalRunResult {
    bool               bOk = false;        // 执行本身是否成功（instantiate/帧规则失败为 false，strError 说明）
    QString            strError;
    vision::RunReport  report;             // 逐节点状态/耗时/错误文本
    ui::RecordView     view;               // pFrame = 算子实际看到的图；pDisplay = buildDisplayPack 结果
    qint64             nTotalUs = 0;
};
class LocalFlowRunner : public QObject {
    Q_OBJECT
public:
    explicit LocalFlowRunner(const vision::ToolRegistry& registry, QObject* pParent = nullptr);
    bool busy() const;
    void start(const LocalRunRequest& req);       // 异步：工作线程执行，finished 在主线程发出；busy 期间再调直接忽略并返回
    LocalRunResult runSync(const LocalRunRequest& req);   // 同步核心（工作线程内调用；单元测试直接调）
signals:
    void finished(const LocalRunResult& result);
};
```

规则：
- **实例缓存**：`runSync` 按「拓扑键」（节点名+类型+边，不含参数与坐标）缓存 `FlowInstance`。键相同 → 对每个节点调 `FlowEngine::applyParams(inst, node, params)`（工具自己决定是否重训/重读，ImageSource 只在路径变时重扫）；键不同或首次 → `instantiate`。这样连续「试跑」时文件夹来源逐张前进、形状匹配模型不反复读盘。
- **帧规则**：若流程里有 `ImageSource` 节点且其 `source` 为空/`camera`，`pFrame` 为空时 → `bOk=false, strError="相机来源需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹"`，不执行。文件/文件夹来源不要求帧；无帧时传一个空 `Frame`（帧只作节拍）。
- **回填源图**：结果 `view.pFrame` 指向一个新 `Frame`，其 `hoImage` = 结果表里第一个 `ImageSource` 节点的 `<节点>.image`（算子实际看到的图，文件/文件夹来源时与相机帧不同）；结果表没有该键时退回输入帧。`view.pDisplay` = `buildDisplayPack(...)`；`view.bHasFrame=true`、`bOk=pDisplay->bOk`、`bEngineOk=report.bOk`、`nRunSeq` 自增。
- **线程**：`start()` 用 `QThread` + 工作对象（或 `QtConcurrent::run`），工作线程持 `LocalFlowRunner` 自己的缓存实例（缓存只在工作线程访问）；`finished` 以队列连接回主线程。`instantiate/applyParams` 可能同步训练（形状匹配），绝不在 UI 线程执行。
- **工具实例隔离**：与运行工位共用同一 `ToolRegistry` 安全（每次 `create()` 都是新实例，无全局可变状态，见探索报告 Q5）。
- ~~已知限制（不在本切片修）：实时路径里文件/文件夹来源的预览底图仍是相机帧而非文件图~~ **2026-09-09 已修**：用户实测「改了图片运行还是旧图」正是它——`StationRunner::runOne` 发布前经 `displayFrameFor` 把文件/文件夹来源的显示帧换成算子实际看到的图（元数据与 pKeepAlive 从相机帧拷贝），相机来源不变。

### 4.3 编辑器接入（`FlowEditController`/`FlowCanvas`/`NodeItem`/`EditorToolBar`）

- 「试跑一帧」→ `runLocal(QString())`：流程取 `m_model.flowForApply(方案现行流程)`（草稿拓扑 + 方案现行参数，与「应用到运行」同一份合并视图；草稿无对应工位时用 `m_model.flow()`）；帧取 `m_pPreview->view()->currentFrame()`（可空）。不再发软触发；`FlowEditController::setSoftTrigger` 与 main.cpp 对应注入一并删除。
- 「运行到此」：节点卡右上角 ▶ 小按钮（`NodeItem` 头部区域命中即发 `FlowCanvas::runToNodeRequested(strName)`）+ 画布右键菜单同名项。→ `runLocal(strName)`。
- 忙态：`LocalFlowRunner::busy()` 期间「试跑一帧」/▶/右键项禁用，顶栏提示「试跑中…」；完成后恢复。
- 结果显示：`finished` → 若 `bOk`：`m_pCanvas->applyBriefs(pDisplay->nodes)`（未跑到的节点自然置灰）→ 预览 **解冻→showRecord(view, 运行到此的节点或当前预览节点)→冻结**，顶栏提示「试跑完成：OK/NG，N 个节点，耗时 X ms」（NG 时列出第一个非 Ok 节点与 `strErr`）；若 `!bOk`：提示 `strError`（红），画布不动。
- **本地结果态**：本地运行成功后置 `m_bLocalResult=true`；该态下 `onFlushed` 整条早退（画布与预览都不被实时记录覆盖）。退出条件：用户点「冻结」取消（`freezeToggled(false)`）、`loadStation`、`applyTopology` 成功后。「冻结」按钮此时的语义即「看本地结果 / 回实时」，提示区写明。
- 「该节点尚未应用到运行」类守卫不影响本地运行（本地跑的是草稿）；草稿校验失败（`m_model.validate`）→ 提示原因，不跑。
- 错误文本：`report.nodes[i].strErr` 非空的节点在提示区列出（最多两条，其余「…」）。

## 5. B 部分：独立节点设置窗口

### 5.1 `NodeSetupWindow`（`09界面/节点设置/`，`QMainWindow`，与 `FlowEditController` 同款单例约定）

版面：
```
┌ NodeSetupBar：工位 · 节点 · 类型 │ 工作图来源[当前帧|换图…|抓当前帧] │ 试跑 │ 运行到此 │ 关闭 ┐
├──────────────────────────────┬──────────────────┤
│ PreviewStrip（静态工作图 + 区域条 + 确定/取消）│ PropertyPanel（可编辑）│
├──────────────────────────────┴──────────────────┤
│ 提示行（本地试跑结果 / 训练结果 / 错误）                                            │
└─────────────────────────────────────────────────┘
```
- **工作图**：打开时由调用方传入一帧（编辑器传预览 `currentFrame()`，运行画面传所选工位格的 `currentFrame()`），窗口 **深拷贝**成 `HImage`（不钉相机池块）并 `beginStaticImage`；无帧则底图空、提示「无工作图：换图…或抓当前帧」。「换图…」= 文件框选图（png/bmp/jpg/tif）；「抓当前帧」= 用窗口订阅 `flushed` 收到的该工位最近一帧（窗口只在可见期间钉住最近一帧，关窗释放）。
- **本地试跑 / 运行到此**：同 4.2 的 `LocalFlowRunner`；流程取方案现行流程（`Solution::station(...)->flow`），帧取工作图；结果 `pDisplay->overlays` 经 `PreviewStrip` 显示在静态图上（静态图模式下走 `setStaticOverlays`，检查项摘要照常刷新；本节点过滤），并把 `view.pFrame->hoImage` 设为新的工作图（文件/文件夹来源时用户看到的就是算子看到的图）。「运行到此」对象是本窗口的节点。
- **参数**：`PropertyPanel` 可编辑，提交经现有 `PropertyModel::commit → Solution::setParam` 热更新（产线运行中即时生效，与编辑器一致）；`paramCommitted` 转发出去让编辑器与运行画面刷新面板。
- **训练/掩模/负区域/检视/ROI**：全部由 `NodeSetupController` 驱动（5.2），参考图 = 当前工作图（不再依赖产线在跑）。训练提交后自动做一次本地「运行到此」，把本地实例的训练结果（成功的匹配叠加 / `ConfigError`+`strErr`）同步显示——弥补 SM D1「异步训练失败不可见」。
- **关窗**：无草稿概念（改动即热更新进方案）；`closeEvent` 只 `hide()`（`WA_DeleteOnClose=false`），进行中的区域会话/ROI 编辑先取消；方案落盘沿用 `RunWindow` 的「脏则存」规则由 main.cpp 退出时统一处理，本窗口不存盘。
- 主题：标准部件随全局 QSS；`HalconView` 自己订阅 `Theme::changed`（已有）。

### 5.2 `NodeSetupController`（QObject，非部件）与 `ISetupView`

- 把 `FlowEditController` 的 `trainCurrentNode/bumpTrainRequest/nodeParam/loadRefImage`（:829-954）、`beginRegionSession/endRegionSession/refreshRegionOverlay/onRegion*`（:962-1157）、`beginInspect/endInspect`（:1165-1275）、`onRoiEditRequested/onRoiEdited/onRoiEditCancelled/enterRoiUi/finishRoiUi/unfreezeAfterRoi`（:590-744）整段搬入控制器，逻辑不变。
- 视图依赖抽成接口 `ISetupView`（`beginStaticImage/endStaticImage/setStaticOverlays/setEditRegion/clearEditRegion/beginRoiEdit/endRoiEdit/roiEditing/setRegionBarMode/setRegionInfo/regionShape/regionVertexCount/setRoiButtonsVisible/setFrozen/setFreezeEnabled/workingImage()`），由 `PreviewStrip` 的薄适配器实现；控制器另接两个可选回调 `fnLockUi(bool)`（原来锁画布选中/禁工位下拉的位置，设置窗口传空）。
- 参考图来源改为 `ISetupView::workingImage()`（静态工作图），落盘路径/键名/`bumpTrainRequest` 两连击**逐字不变**（`recipes/assets/<工位>/<节点>.ref.png`、`refImage`、`trainRequest`）。
- 单元测试用假视图（不构造部件）覆盖：训练落盘 + 两次 setParam 顺序；区域会话完成/取消的写盘与 `setParam` 语义；ROI 编辑三元组钉住时机；`fnLockUi` 成对调用。

### 5.3 入口与接线（`FlowEditController`/`RunWindow`/`TopBar`/`main.cpp`）

- `FlowEditController`：`onPropButton` 的 `train/editMask/editClutter/inspect` 与 `PropertyPanel::roiEditRequested` 改为 `emit nodeSetupRequested(station, node, strAction, strKey)`（`strAction ∈ {"", "train","editMask","editClutter","inspect","roi"}`）。编辑器预览不再进入 ROI/区域会话（`PreviewStrip` 的确定/取消/区域条在编辑器里保持隐藏），相关私有方法随 5.2 迁出。`pickImage` 分支保留在编辑器（文件框，不是图上交互）。新增槽 `refreshParams()`（面板 `refresh()`）。
- `RunWindow`：`TopBar` 加「模板设置」按钮（有选中节点才可用）→ `RunWindow::nodeSetupRequested(station, node)`；产线运行中可开。
- `main.cpp`：`NodeSetupWindow setup(solution, registry)` 单例；`editor.nodeSetupRequested`/`window.nodeSetupRequested` → `setup.open(station, node, action, key, 初始帧)`（初始帧：编辑器给 `previewFrame()`，运行画面给 `window.currentFrame(station)`，两者都是新增的只读访问器）；`throttle.flushed → setup.onFlushed`（只记最近一帧，不显示）；`setup.paramCommitted → window.refreshParams() & editor.refreshParams()`；`editor.paramCommitted → setup.refreshParams()`。`editor.setSoftTrigger` 接线删除。
- **相机池块规则**：`SolutionAssembler` 的 `+2×consumers+1` 中 consumers 数按「运行格 + 编辑器预览 + 节点设置窗口」计（+1），`docs` 中的池块说明同步更新。

## 6. 数据流与线程小结

```
[编辑器] 试跑/运行到此 ─┐                       ┌→ applyBriefs(nodes) → 画布
                        ├→ LocalFlowRunner(工作线程) ──┤
[设置窗口] 试跑/训练后自动运行到此 ┘   instantiate|applyParams → run(stopAfter) → buildDisplayPack
                                               └→ RecordView{源图, DisplayPack} → 预览/静态图叠加 + 提示
[设置窗口] 参数/ROI/训练 → Solution::setParam → paramChanged → StationRunner::setParam（两轮之间生效）
```
- UI 线程只做：构造请求、收结果、刷新部件。工作线程只碰本地实例与结果表。
- 同一 `Solution` 被三个窗口读写都在主线程，无并发。

## 7. 错误处理

| 场景 | 行为 |
|------|------|
| 草稿校验失败 | 不跑，提示原因（编辑器） |
| 相机来源无帧 | `LocalRunResult.bOk=false`，提示 4.2 那句 |
| instantiate 失败（插件缺、参数非法、训练失败） | `bOk=false`，`strError` 带节点名（`FlowEngine::instantiate` 已点名） |
| 某节点 Failed/ConfigError | 执行成功但 `pDisplay->bOk=false`，节点变红，提示区列 `strErr` |
| 训练落盘失败 | 控制器返回错误弹框（现有文案不变） |
| 设置窗口打开时节点不在方案里（草稿新节点） | 提示「该节点尚未应用到运行，先点『应用到运行』」，不开窗 |
| 忙态再点试跑 | 忽略，提示「试跑进行中」 |

## 8. 测试

- `TestFlowEngine`：`strStopAfter` 跑到中间节点（后续节点不在报告、`bOk` 只看已跑）；名字不存在等价整条。
- `TestDisplayPack`（新）：`buildDisplayPack` 三道闸门（全 Ok、Judge NG、中止）；`StationRunner` 现有用例（含无头 pass=20）保证重构无回归。
- `TestLocalFlowRunner`（新）：单张图片来源整条跑通、无帧可跑；相机来源无帧报错不执行；`strStopAfter`；文件夹来源连续两次 `runSync` 前进一张（实例缓存生效）；改参数不重建实例（文件夹下标延续）、改拓扑重建；源图回填（`view.pFrame->hoImage` 尺寸 = 文件图）。
- `TestNodeSetupController`（新，假视图）：5.2 所列。
- 界面：一次性驱动程序（`.tmp_test/`）截图三场景——编辑器试跑后画布上色+预览冻结、运行到此只上色前缀、设置窗口从编辑器/运行画面打开并本地试跑出叠加；全量用例只增不减、零警告、无头 pass=20、12 s 冒烟。

## 9. 明确不在 U1-d

- 实时路径下文件/文件夹来源预览底图仍是相机帧（4.2 已知限制）。
- 单节点「孤立运行」（不跑上游）；多工位同时本地试跑；本地试跑的耗时统计入产线统计。
- 设置窗口内的拓扑编辑；`PropertyPanel` 订阅 `Theme::changed`（U1-a 遗留，仍 defer）。
- 启停按钮防误触（09-08 观察到的误点）——本地试跑落地后再看是否仍需要。

## 10. 风险

- **抽控制器的回归风险**：训练/区域/检视代码量大（≈700 行）。对策：先抽（T4）保持编辑器行为不变并过用例，再换入口（T6）；假视图用例覆盖关键写盘/setParam 序。
- **`instantiate` 同步训练耗时**：设置窗口每次试跑若拓扑键变化会重训。对策：实例缓存 + `applyParams` 路径；提示区显示耗时。
- **形状匹配同一参考图被本地实例与工位实例各训一次**：CPU 翻倍但互不干扰；可接受。
- **池块**：设置窗口多钉一帧。对策：5.3 的 consumers+1；工作图深拷贝不占池块。
- **两处显示语义**：编辑器预览「冻结=看本地结果」需在提示区说清，否则用户会以为画面卡住。

## 11. 切片与顺序

单一计划、七个任务：T1 内核接口（stopAfter + buildDisplayPack）→ T2 `LocalFlowRunner` → T3 编辑器本地执行接入（试跑/运行到此/本地结果态）→ T4 抽 `NodeSetupController`+`ISetupView`（行为不变）→ T5 `NodeSetupWindow` → T6 入口与接线（编辑器转交、运行画面按钮、main.cpp、池块）→ T7 收尾（README/验收记录/截图/HANDOFF）。T3 完成即解决用户最急的「没反应」。

## 12. 实施后记（2026-09-09）

> 七个任务全部落地、整链 opus 终审「可结项——修复后可，2C/3I/7M」、唯一一波修复已实施。完整评审链、裁定表、终审分诊与人工验收清单见 `docs/验收记录-U1d.md`。本节只记**实现与本设计文档的偏差**——本文档其余部分保持原样（它是 09-08 那一刻的设计事实，不改写）。

### 12.1 接口层面的偏差

| # | 设计原文 | 实际落地 | 为什么 |
|---|---|---|---|
| 1 | §4.1 注 2：`buildDisplayPack(const RunReport&, const abi::ResultTable&, const FlowInstance&)` | `buildDisplayPack(const RunReport&, const abi::ResultTable&, const QStringList& lstJudgeNodes)` —— 第三参由 `FlowInstance` 改成**判定节点名表** | 本函数只需要知道"哪些名字是判定节点"，收整个 `FlowInstance` 会让它依赖 `tools` 里的活实例（`typeName()=="Judge"` 那一步）。改成名字表之后它变成无副作用纯函数，能在没有实例的场景（测试、以后可能的离线重算）里直接调；`typeName()=="Judge"` 的筛选留在调用方（`StationRunner::runOne` 与 `LocalFlowRunner`）。判定口径不变 |
| 2 | §5.2：控制器"另接两个可选回调 `fnLockUi(bool)`" | 实际是**四个**钩子：`LockUiFn(bool)` / `ApplyRoiFn(station, node, key, roi)` / `HintFn(text, bError)` / `ParentWidgetFn()` | `ApplyRoiFn` 比设计多带 `station`/`node` 二元组：原 `onRoiEdited` 在提交前有一段终审 C3(a) 的兜底——比对"面板此刻指着谁"与"发起编辑时钉住的是谁"，不一致就记 Warn + 回指 + 才提交；而 `PropertyPanel::applyRoi` 提交到的是**面板当前节点**，丢掉这段等于把"同名键写错节点"这类不报错的配方损坏放回来。"面板指着谁"只有宿主知道，接口里不带二元组宿主就无从判断。`ParentWidgetFn` 是评审 I2 补的（九处弹框此前父窗口为 `nullptr`，会跑到别的屏或被压在后面） |
| 3 | §5.2：`sessionStateChanged` 未定义语义 | 实现为**事实通知**而非状态快照：`enterRoiUi` 恒发 `true`、`finishRoiUi` 恒发 `false`，两处都**写死实参**、不现问 `sessionActive()` | `HalconView::endRoiEdit` 的次序是"先 `emit roiEdited`、后清 `m_bRoiEditing`"，控制器的收尾槽跑在那次 emit 的调用栈里，此刻现问出来的答案取决于调用栈在谁的 emit 里面——T4 首轮就是这么发出 `true` 的，把 T3 的 I3 整条回退成假死。宿主侧同理必须**记下通知**而不是回问（T5 的 C1 是同一根因的第二次显形）。若将来出现"进了 A 交互、未收尾就转进 B 交互"的路径，宿主会先收到一次 `false` 再收到 `true`，届时要重新审视这条语义 |
| 4 | §4.3：提示文案由 `FlowEditController` 自己生成 | `isNodeAbnormal` / `firstAbnormalText` / `localRunHint` 三个函数抽到 **`07适配层/LocalRunHint.h/.cpp`** | §5.1 要求设置窗口"提示文案与编辑器同口径"。复制一份维持"同口径"，第一次有人改措辞就会分叉成两句给同一个用户看的话。落点选 07适配层是因为它只依赖 QtCore + vision、没有一行部件代码，顺带变成可离屏单测的（`TestLocalRunHint`，终审 m4 落地） |
| 5 | §5.1：`open()` 末尾 `show/raise/activateWindow` | `show()` **提前**到"设工作图 + 动作分派"之前（`raise()`/`activateWindow()` 仍在最后） | `PreviewStrip` 里的 `HalconView` 是原生窗口，`HWindow` 要到第一次 `showEvent`（`ensureWindow`）才建得出来。不先 show，`beginRoiEdit` 会走 `HalconView.cpp:208` 的"窗口未就绪"分支直接 `emit roiEditCancelled()`，`beginStaticImage` 的 `redraw()` 也因 `!isVisible()` 早退——`strAction` 里 train 之外的三条会一路落空。功能性硬约束，不是风格选择 |
| 6 | §5.1 版面图：顶栏那一格是"工作图来源[当前帧\|换图…\|抓当前帧]" | `NodeSetupBar` 没有 `setHint`，那一格由 `setSourceText` 承担状态文字（「当前帧」/「换图」/「抓帧」/「试跑回填」）；提示行只在**窗口底部**一处 | 同一份版面图把提示行放在窗口底部，顶栏再放一个提示区会出现两处说同一件事、还各说各的。另：底部提示行**不自动清空**（编辑器顶栏是 5 秒自清）——这里的提示是"这次动作的结论"，用户要照着它调参数、来回看几遍 |
| 7 | §4.2：`FlowEngine::instantiate` 的 `ToolRegistry&` 是否改 const「裁定权在实施者」 | 改成 `const ToolRegistry&` | `create()`/`paramSpecs()`/`has()` 均 const，函数体内从未写过 `registry`；既有调用方传的都是非 const 左值引用，绑定到 `const&` 天然兼容，未改任何调用点 |
| 8 | §5.1：训练成功后"自动做一次本地运行到此" | 同时**去掉**了编辑器那条路径上「建模在下一轮由工位线程执行」的信息框 | 模态框会挡住紧接着就要看的本地运行结果；而且那句话在本窗口不再是全部事实——本地实例这一跑就会同步 `instantiate` 训练一次，失败当场以 `ConfigError` + `strErr` 摆出来 |

### 12.2 两处「规格与代码分叉」——以代码为准

评审把这两条列为 Minor 并裁定**代码为准**，本节按裁定记明，正文 §4.3 的措辞不改写（它是设计当时的意图）：

1. **忙态用闸门，不禁用入口**。§4.3 写「`LocalFlowRunner::busy()` 期间「试跑一帧」/▶/右键项禁用」。实际只有工具栏那颗「试跑一帧」按钮真的 `setEnabled(false)`；节点卡 ▶ 与右键菜单项**不禁用**，忙态由 `runLocal` 入口的 `busy()` 闸门拦下并给一句提示。理由：那两个入口本来就没有"禁用"这一说（一个是自绘热区、一个是即时构造的菜单项），而 ROI/区域编辑期正是用户最想跑一遍看效果的时候。代价记在验收记录 §6（终审 m7：忙态无灰化、无 tooltip）。
2. **异常节点只列第一个**。§4.3 写「最多两条，其余『…』」。实际只列第一个——顶栏提示区是单行 `QLabel`，两条错误文本会把整行挤到看不清。计数仍报全部异常节点数（提示区的「M 个节点异常」必须等于画布上不绿的卡片数）。

### 12.3 §9「明确不在 U1-d」的核对

四条全部保持：实时路径下文件/文件夹来源的预览底图仍是相机帧（**本地试跑这条路径已解决**，产线实时路径没有）；单节点「孤立运行」未做；设置窗口内不做拓扑编辑；`PropertyPanel` 仍不订阅 `Theme::changed`。§9 最后一条「启停按钮防误触——本地试跑落地后再看是否仍需要」：本地试跑已经落地，用户是否还会误点启停，留待明天的人工验收观察。
