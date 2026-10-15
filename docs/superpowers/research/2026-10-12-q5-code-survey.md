# Q5 easyTouch 代码摸底（2026-10-12）

> 只读子代理摸底原文整理（行号以 `worktree-q4-platform-kin` 分支尖 a812950 为准；Q4 评审修正之后行号可能略有出入，以文件为准）。
> MERLIC 对照见文末 §9（手册与教程视频帧，本机 26.03 中文手册）。

## 0. 结论（8 条）
1. 三个目标都是独立插件 DLL，类型 id `Caliper` / `FindCircle` / `FitLine`。参数全靠 `ParamSpec` 静态声明，ROI 一律存在参考图（基准系）坐标里，三者都登记为「跟随基准」（`src/01视觉内核/NodeRefs.cpp:374-378`）。
2. 三者 ROI 几何含义互不相同：卡尺 rect2 的 phi 是量测方向（垂直于边），len1 沿量测方向；拟合直线 rect2 的 phi 沿边，len2 是垂直方向搜索半宽；找圆只有 circle，径向搜索深度由 `measureLength1` 给。
3. 图上交互全在 `HalconView`（原生 HALCON 窗口）：drawing object 拖手柄、「方案 G」拖拽画框、每 150 ms 读手柄「松手就生效」。没有悬停预览，没有 Ctrl 等修饰键处理，`pixelClicked` 只带行列。
4. 源码规则（用例强制）：界面层只有 `HalconView.cpp` 能调 HALCON 绘图算子；`09界面` 不能包含 `06检测工具`（含 `00公共`）头文件；插件只能用 `00`、abi、`06/00公共`。
5. 写参数路径：`Solution::setParam/setParams` → 热更新进工位线程，两轮之间生效。编辑器 `LiveParamsCommand` 支持多键一步撤销。缺口：ROI 值在 `ParamSet::validate` 里不校验；跨键约束（sigma ≤ 0.5×半长）只在算子 `fromSet` 里查。
6. 「刚改过短暂高亮」没有现成机制。可挂：`ToolWorkspace` 属性选择器 QSS（必填没连标黄那套）；`PropertyPanel` 每次 refresh 整树重建，高亮状态存面板里重建时重贴。
7. 已有零件：大津法（`binary_threshold max_separability`）；梯度直方图分位（形状匹配局部 lambda，不可复用）；Sobel 幅值 p95 模型区体检；提边→选段→拟合整条链（轮廓缺陷节点）；卡尺 / 拟合直线幅值曲线（阈值 1.0 出全部边候选）。没有可复用的「边缘候选搜索」或「自动阈值」公共函数。
8. 一键调优占位：装配向导第 4 步按钮灰，文案「Q5 提供」，两条用例钉着。

## 1. 现有测量节点
### 1.1 卡尺 `Caliper`（`src/06检测工具/03卡尺/`：CaliperParams.h/.cpp、CaliperTool.h/.cpp、Plugin.cpp）
- 类 `quartz::tools::CaliperTool`，类型 id `CaliperTool.h:18`，显示名「卡尺」类别「测量」`:20-21`。
- 参数（CaliperParams.cpp）：`measureRoi` Roi rect2 Field 缺省 {row 256, col 320, phi 0, len1 100, len2 10}（相对基准，phi 弧度，len1 沿量测方向）`:10-11`；`sigma` Double Field 1.0 [0.4,10] `:12-15`；`threshold` 20 [1,255] `:16`；`transition` Enum Field all/positive(暗→亮)/negative(亮→暗)/三档 *_strongest `:17-23`；`pairSelect` first/last/widest（mode=pairs）`:24-27`；`mode` pairs/pos `:34-40`；`edgeSelect` first/last/strongest（mode=pos）`:41-45`；`interpolation` Expert bilinear `:54-57`；`outputProfile` Bool Expert false `:63-66`；`min/max` Judge ±1e9 `:31-32`；`imageFrom` Text Expert `图像源.image` `:28`。
- 跨键（fromSet）：sigma ≤ 0.5×len1 `:83-86`；单边模式拒 *_strongest `:89-92`。
- 输出（CaliperTool.cpp:30-45）：value、edge1Row/Col、edge2Row/Col、amplitude、count；列表 distances、profile/edgePos/edgeAmp；ok、items、overlay。
- 算子：HMeasure（gen_measure_rectangle2）`:116`；TranslateMeasure `:123`（句柄缓存理由 CaliperTool.h:8-15,37-46）；MeasurePos `:135`；MeasurePairs `:152`；MeasureProjection `:169`；「阈值 1.0、all/all」全量边候选 `:178`。带符号位置 Δcol·cosφ − Δrow·sinφ `:148`；幅值正 = 暗→亮 `:203`。
### 1.2 找圆 `FindCircle`（`src/06检测工具/04找圆/`，类型 id FindCircleTool.h:9）
- 参数（FindCircleParams.cpp）：`circleRoi` circle {row,col,radius 40} `:10-11`；`measureLength1` 径向半长 20 [2,500] `:12`；`measureLength2` 切向半宽 5 [1,100] `:13`；`numMeasures` 30 [5,360] `:14`；`threshold` 20 [1,255] `:15`；`transition` all/positive/negative `:16-17`；`minScore` 0.5 [0,1] `:18`；Expert `sigma` 1.0 [0.4,20] `:26-27`、`distanceThreshold` 3.5、`randSeed` 42、`interpolation`、`arcCorrection` true `:28-59`；Judge `diameterMin/Max`、`roundnessMax` `:20-21,69-73`。
- 跨键：sigma ≤ 0.5×measureLength1 `:88-91`。输出 row、col、radius、diameter、roundness、ok、items、overlay（FindCircleTool.cpp:11-16）。
- 算子：CreateMetrologyModel/SetMetrologyModelImageSize `:30-31`；AddMetrologyObjectCircleMeasure `:80`；ApplyMetrologyModel `:81`；GetMetrologyObjectResult `:82`；GetMetrologyObjectMeasures `:108`。弧弦修正半径 +L²/(6R)，L = measureLength2 `:95-99`（自动改 measureLength2 连带影响直径）。
### 1.3 拟合直线 `FitLine`（`src/06检测工具/12拟合直线/`，类型 id FitLineTool.h:9）
- 参数（FitLineParams.cpp）：`lineRoi` rect2 {100,100,0,60,20}「长轴沿边、短轴垂直搜索半宽」`:12-16`；`measureWidth` 5 [1,100] `:17`；`numMeasures` 30 `:18`；`threshold` 20 [1,255]（提示：20 MP 图阈值 20 要 19 ms，40 只要 0.65 ms）`:19-27`；`transition` `:28-29`；`minScore` 0.5 `:30`；Expert `sigma`、`distanceThreshold`、`randSeed`、`interpolation`、`outputProfile` `:60-86`；Judge `angleRef/angleTol`、`straightnessMax` `:38,63,96-100`。
- 跨键：sigma ≤ 0.5×lineRoi.len2 `:117-120`。HALCON 映射：MeasureLength1 = len2，MeasureLength2 = measureWidth（FitLineTool.cpp:118-129）。
- 输出（:37-56）：row1、col1、row2、col2、phi（度）、length、straightness、profile、profileLen、edgePos、edgeAmp、ok、items、overlay。
- 算子：AddMetrologyObjectLineMeasure `:128-129`、ApplyMetrologyModel `:130`；内点 used_edges `:238-239`；幅值曲线按 phi+90° 重建 N 个量测框各自 MeasureProjection/MeasurePos `:162-213`。
### 1.4 相关
- 卡尺阵列 `CaliperArray`（26卡尺阵列）、趋势边缘 `TrendEdge`（47趋势边缘）：路径是十来个独立 Double 键（CaliperArrayParams.cpp:13-44）；公共几何 `src/06检测工具/00公共/CaliperPath.h`：placeCaliperPath `:49`、句柄缓存 `:137`、measureSingleEdge `:204`。
- 边缘图 `EdgeImage`（38边缘图）：EdgesImage（canny）或 SobelAmp+Threshold（EdgeImageTool.cpp:51-67）。
- 找椭圆 / 找矩形 / 找顶点：FindEllipseTool.cpp:90、FindRectTool.cpp:81、FindCornerTool.cpp:115。
- 00公共/ToolHelpers.h：spec/field/listField `:61-133`；rectOverlay `:146-155`；centerOutsideImage `:163`；placeShapeRoi `:204`；angularDiffDeg `:269`；ScopedOperatorTimeout `:313`；halconErrorText `:340`。
### 1.5 注册与基类
- DLL 导出 quartzToolAbi / quartzRegisterTools（03卡尺/Plugin.cpp:9-18）；PluginHost::loadAll 扫 plugins/tools（src/01视觉内核/PluginHost.h:24-33）→ ToolRegistry（ToolRegistry.h:15-36）。
- 构建 src/06检测工具/CMakeLists.txt:5,6,12；界面目录 src/09界面/主题/ToolCatalog.cpp:64,70,75；加算子清单 src/06检测工具/README.md:77-113。
- 接口 src/01视觉内核/abi/ITool.h:17-31；任何改动升 kAbiVersion（ITool.h:12-16，当前 4，abi/ToolPluginAbi.h:22）。
- 叠加：结果表 overlay 字段 = OverlayItem 列表（abi/Overlay.h:10-48）：Polyline/Circle/Rect/Text；语义色 Ok/Ng/Info；点 (x=列, y=行)。
- 基准 ToolContext::hoBase（abi/ToolContext.h:13）；像素口径换算 abi/BaseTransform.h:28-100。

## 2. 图像视图与交互
- `src/09界面/运行画面/HalconView.h/.cpp`：原生子窗口，Qt 部件盖不上（.h:20-26）；入口 showRecord `:34`、beginRoiEdit/endRoiEdit `:46-48`、beginRoiDraw `:53`、setRoiLiveReport `:59`、setCurrentRoi `:61`、setStaticOverlays `:84`、setDisplayOverride `:100`、setPickMarker `:102`；信号 `:107-125`：roiEdited、roiDrawn、roiLiveChanged、viewClicked、pixelClicked(row,col)、cursorReadout。
- 画叠加：redraw() 整幅重画 ClearWindow+DispObj+图元+FlushBuffer（HalconView.cpp:1268-1306,1454）；drawOverlayItems `:1473-1530`（(x,y)→行在前 `:1493-1494`，overlayDrawable 挡坏坐标 `:1485`）；颜色 overlayColorName/overlayQColor：Ok/Ng/Info → colorOk/colorNg/colorAccent（ViewGeometry.cpp:206-213,243-245）；拖框预览青色+黑衬边 `:1421-1453`；手动选点标记 `:1351-1367`。
- 鼠标：构造 setMouseTracking(true) `:36`；press `:882-913`、move `:915-978`、release `:1060-1132`；pixelClicked 只在非 ROI 编辑且位移 < 3 px 时发、不带修饰键 `:1118-1128`；读数限速 33 ms 带尾沿 `:1004-1058`，qRound 取像素中心 `:1042-1045`；无 Ctrl 逻辑，Ctrl+点选先例 src/09界面/工具流程/ToolFlowView.cpp:85。
- 编辑模式是布尔状态 m_bRoiEditing、m_bRoiDrawing、m_bFreehand（.h:204-230）；ROI 编辑时鼠标交给 drawing object（.cpp:902-904）；rect2/circle/ellipse drawing object，圆环两个同心圆 `:430-471`，多边形 xld `:413-428`；没有线段 drawing object。
- 写回（src/09界面/编辑器/FlowEditController.cpp）：onRoiToolClicked `:888-926` → startRoiDraw 冻结画面锁界面 `:1010-1024`（lockEditorUiForRoi `:952-957`）；松手 roiDrawn → commitRoiLive → 挂手柄 `:616-630`；roiLiveChanged(bSettled) 提交 `:609-614`；NodeSetupController::commitRoi（src/09界面/节点设置/NodeSetupController.cpp:430）→ PropertyPanel::applyRoi（PropertyPanel.cpp:331）→ commitFromEditor `:735,790` → PropertyModel::commit → Solution::setParam；取消写回原值 `:1066-1088`；数值框改 ROI 走 roiFieldsEdited `:632-637`。视图能力接口 src/09界面/节点设置/ISetupView.h:31-75。
- 悬停预览：没有。ModelSuggest.h:2-14 写明「做不到鼠标划到哪就猜到哪」，只做打开时静态猜框。
- 节流：读数 33 ms（HalconView.cpp:1007-1008）；手柄 150 ms 停两拍（`:627-673`）；改参去抖 300 ms 自动重跑（FlowEditController.cpp:692-701、scheduleAutoRun `:2069-2076`）；同步 0 ms、产线跟进 1500 ms（`:684-691`）；节点设置窗口 300 ms（NodeSetupWindow.cpp:154）；记录节流 100 ms（src/07适配层/DisplayThrottle.h:17）。
- GlImageView（src/09界面/图像视图/GlImageView.h）：QPainter 叠加（:106-112，.cpp:699），十字线、测距、pixelClicked（.cpp:913-916）；ImageViewPort.h:24-49 故意不含 ROI 编辑；工作区用 HalconView。
- 预览条 src/09界面/编辑器/PreviewStrip.h：view() `:36`；RoiTool/setRoiTools/setRoiFields `:87-102`；底图/输入/输出切换 `:72-77`；读数接线 PreviewStrip.cpp:250。

## 3. 参数面板与改了就生效
- ToolWorkspace（src/09界面/工具流程/ToolWorkspace.h/.cpp，版式 .h:2-9）；显示模型 ToolWorkspaceRows.h/.cpp：WsParamTab `:31-49`、WsModel `:74-91`、operator== `:94-112`（加字段必须同步 ==）；左栏 ToolFlowView、工具库 编辑器/ToolBox；RunWindow 调机态摆放（RunWindow.cpp:1134-1148），预览条启动时换一次父挂进工作区图像位（:1141-1145，ToolWorkspace.cpp:411-417）。
- 页签 makeParamTab（ToolWorkspace.cpp:525-584）：图像页签、引用「↳ 值」、数值「‹ 值 ›」，显示名 trTool（:569）；样式表属性选择 QFrame#wsTabBody[unset="true"] 标黄（:359-373,533）；拖进来 hot 变蓝（:110-121）；数值页签只露 Field 档前 3 个数值参数（kWsBasicNumbers=3，ToolWorkspaceRows.h:20，.cpp:84-101）——卡尺露 sigma、threshold；找圆露 measureLength1/2、numMeasures；拟合直线露 measureWidth、numMeasures、threshold。
- 写入：工作区只发信号（FlowEditController.cpp:388-423）；setParamValue（:2425-2440）→ makeLiveParamCommand（:1408-1440）→ LiveParamsCommand（多键多轮写一步撤销，跨键拒的键再试一轮：src/09界面/编辑器/FlowCommands.h:247-279，FlowCommands.cpp:314-375；缺省命令名「粘贴参数到…」:311）；属性面板与图上框 ROI 不进撤销栈。
- PropertyPanel（src/09界面/运行画面/PropertyPanel.h/.cpp）：行模型 PropertyModel.h:12-29,74；显示串 PropertyModel.cpp:121-133 过 trTool；refresh() 整树重建（PropertyPanel.cpp:309-314,338-340,414-418，m_mapEditors、qzKey 属性）；提交闸 setCommitGuard（.h:42-46）。
- NodeSetupWindow（src/09界面/节点设置/NodeSetupWindow.h:66-80）：ProfileChart 拖阈值线 → setParam("threshold") → 自动运行（.cpp:174-184）；试跑请求副本强开 outputProfile（:1087-1093），主编辑器 runLocal 没有（FlowEditController.cpp:2685-2689）；纯计算 ProfileMath.h:23-41。
- 传到运行：Solution::setParam 校验→审计→回调（Solution.cpp:284-310）；setParams 整批校验一次回调（:313-364，Solution.h:53-63）；SolutionAssembler::bindSolution → StationRunner::setParam(s)（src/10应用/SolutionAssembler.cpp:623-647）；工位线程两轮之间 FlowEngine::applyParams（StationRunner.cpp:227-269，FlowEngine.h:131）。
- 单步重放：scheduleAutoRun → runLocal(strOnly=节点)；上游用缓存结果表，条件不满足退化成运行到此（LocalFlowRunner.h:39-44）。
- 高亮可挂点：ToolWorkspace 属性 QSS（加 [tuned="true"]）；PropertyPanel::rebuild 造编辑器处（:414-418）按「键→到期时间」重贴。蓝色用 colorAccent/colorPrimary（主题/Theme.cpp:38-39,78-79），colorSelected 是橙色。

## 4. 自动估计零件
- 大津：BlobTool.cpp:126-129,164、BinarizeTool.cpp:52-55；两极性都试、缩到 512：src/09界面/节点设置/ModelSuggest.cpp:35-78。
- 梯度分位：ShapeMatchTool.cpp:674-705（GaussFilter→SobelAmp sum_abs→GrayHisto，分位 0.995/0.99/0.98/0.96，低阈 0.7×高阈），局部不可复用。
- 对比度：ModelHealth.cpp:80-113（内外均值差 + SobelAmp sum_sqrt p95 + 超阈占比，缩到 1024，接口 ModelHealth.h:22-33）；ImageQualityTool.cpp:106-109（MinMaxGray 百分位）、Tenengrad :40-43。
- 提边拟合：ContourDefectTool.cpp:131-138（ReduceDomain + EdgesSubPix canny，超时守卫，阈值包 HTuple）；:153-174 选段 Union 取最长；:190-194 FitLineContourXld、:222-226 FitEllipseContourXld、:270-272 FitCircleContourXld；ShapeMatchTool.cpp:505-575。
- 边候选：CaliperTool.cpp:165-194、FitLineTool.cpp:162-213（outputProfile 打开时）。
- 精度依据：bilinear 比最近邻准约 23 倍（CaliperParams.cpp:46-53）；FindCircleParams.cpp:43-56。
- 01视觉内核 README.md:1-43：abi/ 编进 quartz_abi.dll（BaseTransform.h、Overlay.h、CheckItem.h 只头文件）；其余 quartz_vision 静态库；对位/数学/、装配/；无独立几何/预处理子目录；SIMD src/00工程底座/simd/Kernels.h:24-33。

## 5. 用例模式
- 单元：PluginHost::loadAll(applicationDirPath()+"/plugins/tools") → registry.create("Caliper")（src/tests/TestCaliper.cpp:17-21）；造图 GenImageConst→ScaleImage(0,30)→PaintRegion（barImage/steppedBarImage :22-47），圆盘 TestFindCircle.cpp:22-26；跑法 ResultTable+RunContext+ToolContext，table.scalar("卡尺.value")（TestCaliper.cpp:60-73）。
- 精确真值合成图 src/tests/SyntheticEdge.h：renderStepEdge :37-61（erf、高斯 PSF、子像素面积积分、mt19937 固定种子加噪）；renderDisc :67-92；biasStdOf :97-114；用法 TestSubpixelAccuracy.cpp:215-244。AddNoiseWhite 要先 seed_rand。
- 界面子进程：TestMain.cpp:47-64 拦 --toolflow-ui-child / --asm-ui-child；TestToolFlowUi.cpp 场景列表 :1-10、expect/pump :65-81、ToolUiRig :92-123、QUARTZ_SHOT_DIR 截图 :630-640；父进程 offscreen + QT_QPA_FONTDIR（:905-925）；子进程 CRT 报告、SetErrorMode、std::_Exit（:930-965）；用例名 ASCII 前缀（:981）；不合成鼠标，emit view()->roiDrawn(...)（TestAsmUi.cpp:1096-1097）；截图 :911-934。
- 过滤：scripts/run_tests.ps1:4-6,18-19,31（-Filter→-tc，-SourceFilter→-sf，0 匹配退出码 4）。
- 节点健康 scripts/check_node_health.ps1:1-33。
- 源码规则 src/tests/TestSourceRules.cpp：文件名全仓唯一 :127；依赖方向 :166-224（09 只许 00/abi/01/03/07/08）；只有 HalconView.cpp 能调 Disp*/SetColor :300-314；注释不写本项目「文件:行号」:318-335。另 TestParamSpecInvariants.cpp:17、TestFieldDecl.cpp、TestThemeContrast.cpp:97。

## 6. i18n 与文档
- 界面文字 tr()/QCoreApplication::translate()（src/07适配层/I18n.h:2-5）；Q_OBJECT 类上下文 quartz::ui::类名；纯函数 translate("quartz::ui::ViewGeometry",…)（ViewGeometry.cpp:304,342）、"quartz::ui::ToolWorkspaceRows"（ToolWorkspaceRows.cpp:151）；数据性中文 // i18n: skip（scripts/i18n.py:63）。
- 参数显示名：插件中文原文，界面显示处 trTool，上下文 Tools，译文 resources/i18n/tools_en.ts（I18n.h:27-34）；i18n.py tools-update，导出用例 -tc=P6g_dump_tool_strings --no-skip（i18n.py:11-14）；插件报错 translate("CaliperParams",…)（CaliperParams.cpp:84，清单 i18n.py:39）。
- 文档：docs/superpowers/specs/2026-09-03-quartz-s1-tools-playback-runscreen-design.md（§2.4 ROI 约定 :71、§3.3 卡尺 :114、§3.4 找圆 :128、§6 ROI 编辑器 :223）；2026-09-04-quartz-t1-tool-library-design.md:121（§5.3 拟合直线）；2026-09-09 t2 operator optimization p1；2026-09-12 a-node-audit-optimization；2026-09-08 u1d-local-run-node-setup；2026-09-13 h1-gl-image-view；2026-10-11 q2b-inspection-editor-design 与 q2b-rulings；docs/跨线协调-ROI形状.md；docs/竞品对比与缺口存档-2026-09-09.md:451,460（MERLIC easyTouch）；docs/superpowers/research/2026-10-11-q2-survey-merlic-ui.md:108；一键调优占位设计 q2e-asm-wizard-design.md:94-96；ADR 0007、0002（内置工具不升 ABI）。
- CONTEXT.md 无「卡尺」「找圆」「ROI」「极性」词条；相关：检查器、重放（:172-176）；工具流程、工具工作区、连接器（:181-190）；新建装配工位向导含「一键调优」（:207-209）；负区域（:226-227）。Q5 应补：取样（easyTouch）、一键调优、极性 / 边缘过渡、边缘完整性。
- 一键调优占位：src/09界面/装配/AsmWizardModel.cpp:243-250（bAvailable=false，「Q5 提供」）、AsmWizardPage.cpp:553-561,972-977；用例 TestAsmWizardModel.cpp:271-278、TestAsmUi.cpp:1635-1639。

## 7. 风险与缺口
1. 坐标系：ROI 是参考系坐标，画面是当前图坐标；现有框 ROI 链不反投影直接写视图坐标。示教要用试跑记下的 report.inputBases（LocalFlowRunner.cpp:346，FlowEngine.cpp:871-874；逐个检测区里的个不记）；编辑器没存 inputBases，只存 m_mapLastImages（FlowEditController.cpp:2838-2840）；反投影可复用 CavityTeach.h:43-47 invertPose/applyPose/toReference 或 BaseTransform.h；取对图：节点读的是 imageFrom 那张，不一定是底图（NodeImageViews.h:7-8,27，FlowEditController.cpp:2032-2033）。
2. 行列与 x/y 混用：OverlayItem.pts (x=列,y=行)（Overlay.h:13-19）；HalconView 轨迹点与拖框点 (x=行,y=列)（HalconView.h:212,224）；GlImageView 光标点 (行,列)（GlImageView.h:231-233）；ImageViewPort 选点回调 (行,列)→(列,行)（ImageViewPorts.cpp:43）。
3. 亚像素：HALCON 像素中心在整数坐标（SyntheticEdge.h:35）；affine_trans_pixel 与 point_2d 差 ±0.5（BaseTransform.h:9-18）；widgetToImage 按跨度、set_part 含端点，差 1 px，视野两端最多偏 ±0.5（TestViewGeometry.cpp:471-493）。
4. 极性方向：卡尺沿 rect2 phi，方向 (−sinφ, cosφ)，投影公式（CaliperTool.cpp:142-148）；拟合直线量测方向 phi+90°（FitLineTool.cpp:152-165）；找圆 / 拟合直线的 positive/negative 没有用例钉住，只有卡尺测了极性，需实测定号。
5. 写入校验缺口：Roi 在 validate 不校验（src/01视觉内核/abi/ParamSet.cpp:76-78，HalconView.cpp:539-544）；sigma ≤ 0.5×半长只在 fromSet；方案层能写进、工位 applyParams 整份拒收只落 WARN（SolutionAssembler.cpp:632-633）→ 自动调优要先自校验或临时实例 applyParams 预检。
6. 阈值上限 255（三处）；16 位图幅值被钳；上下界进参数签名（abi/ParamSignature.h:8-16），改了主从握不上手停线。
7. 界面线程 HALCON：HalconView::redraw 整幅 DispObj，悬停每动一下重画 20 MP 会卡；LocalFlowRunner 同时只接一个请求忙时忽略（LocalFlowRunner.h:101-108），工作线程 HALCON 线程预算 2（:111）；界面线程 HALCON 全局 16 线程无预算（docs/跨线协调-HALCON线程预算.md:61）；体检与建议靠缩图提速（ModelHealth.h:31-33，ModelSuggest.h:28-31）；拟合直线低阈值慢（FitLineParams.cpp:20-26）。
8. HALCON 坑：EdgesSubPix 阈值不包 HTuple 小数被截（ContourDefectTool.cpp:134-136）；set_operator_timeout 线程持久，经 ScopedOperatorTimeout（ToolHelpers.h:302-333）；clip_region（TestShapeMatchMask.cpp:126-138）；出参元组不能 DArr() 直接取（FindCircleTool.cpp:139-144）；空对象三种语义（ModelSuggest.cpp:42-46）。
9. Debug Qt 断言模态挂住：REQUIRE 先判长度；不在部件自己信号里删它（ToolWorkspace.cpp:457-465 用 deleteLater）。
10. 原生窗口：HalconView 上不能盖 Qt 浮层（HalconView.h:20-26）；预览条不能反复换父（RunWindow.cpp:1117-1119）；拖手柄时鼠标归 HALCON（HalconView.cpp:902-904）→ 悬停模式必须与 ROI 编辑互斥、像 startRoiDraw 先冻结画面。
11. 配色：语义色 Ok/Ng/Info，Info = colorAccent；悬停候选要能与 Info 区分；改主题过 TestThemeContrast.cpp:97。
12. 工作区页签只露 Field 前 3 个数值；sigma（找圆 / 拟合直线 Expert）、minScore 不在默认页签，高亮看不见。
13. 几何：09 不能用 06/00公共的 rectOverlay / CaliperPath；共用要放 01视觉内核/abi/ 只头文件、不进导出表、不升 ABI（同 BaseTransform.h）。
14. 线路径：没有图上拖线段交互；卡尺阵列 / 趋势边缘路径键不是 Roi 类型。

## 8. 落点建议
- 纯算法（参照 ModelSuggest / ModelHealth）：src/09界面/ 新子目录（如 取样/）或 src/01视觉内核/（无头 / 向导也用时）：光标附近边 / 圆 / 线候选，极性、对比度阈值、sigma、宽度、完整性估计，「工具类 → 参数键」映射；文件名全仓唯一。
- 只头文件共享几何（rect2 ↔ 线段 / 圆环、量测方向约定）：src/01视觉内核/abi/，不升 kAbiVersion。
- 后台计算 src/07适配层/，仿 LocalFlowRunner：工作线程、只认最新请求。
- 扩展：HalconView 取样 / 悬停模式（悬停叠加单独一层、节流 hover 信号、带修饰键点击信号，绘制只写在 HalconView.cpp）；PreviewStrip 标题行取样开关；FlowEditController 编排（冻结、锁界面、与 ROI 编辑互斥、取节点输入图、存 report.inputBases 反投影、LiveParamsCommand 改命令名或 Solution::setParams 一步写多键、试跑副本开 outputProfile）；PropertyPanel「刚调过的键 + 时长」高亮重建时重贴；ToolWorkspace 与 WsParamTab/WsModel 加 tuned 标记（同步 ==），样式表 [tuned="true"]；可选 abi::OverlayColor 末尾追加预览色（同步 ViewGeometry.cpp:206-249 与对比度用例）；AsmWizardModel::autoTuneChoice / AsmWizardPage::syncStep4 改可用并更新两条用例；用例 SyntheticEdge.h 造图、ASCII 前缀 Q5-Tn、界面子进程仿 TestToolFlowUi（发信号不合成鼠标，可选 QUARTZ_SHOT_DIR）、补找圆 / 拟合直线极性定号用例；CONTEXT.md 术语；quartz_en.ts / tools_en.ts 译文；按需 ADR「取样结果存参考系、反投影口径」。

## 9. MERLIC easyTouch 对照（手册原文要点 + 教程视频抽帧，2026-10-12 核）

依据：本机 `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip` → `MERLIC_Basic_Fileset.tar.gz` → `help/manual/zh-cn/`。
页面：`Content/Creator/Building_mvapps/Configuring_tools/adjusting_parameters.html`（「使用 easyTouch 和 easyTouch+」），
测量工具页 `Content/Tool_reference/Processing/Measuring/measure_*.html`；视频 `Content/Resources/Multimedia/zh_CN/using_easyTouch.mp4`（13.7 s，680×592，cv2 抽 13 帧）。

- **easyTouch**：鼠标移到工具图像上方，按鼠标所在位置分析图像、估值并给出直观反馈（预览）；合适就单击确认，参数随即自动确定；之后仍可在连接器手动改。每次改值都会重跑工具，立即看到结果。
- **easyTouch+**：先做首个选择；按住 Ctrl 单击确认第二个选择，加进首个选择，工具结果包含全部选择。MERLIC 会检查新选择是否符合上一选择的当前参数；不符（如鼠标停在边缘过渡相反的对象上）在图上立刻反馈（平行边那页写明「红色边缘色表示与之前训练的边缘对相反的边缘过渡」），仍可加入但参数相应调整。
- **视觉反馈（视频帧）**：悬停时候选高亮成**浅蓝**半透明；确认后的选择变**绿**；按住 Ctrl 再悬停，新候选浅蓝、已选的绿；单击处有一个蓝色涟漪圈。被 easyTouch 调过的参数值在连接器里显示成**蓝字几秒**（手册原文：「所有使用 easyTouch 和 easyTouch+ 调整过的参数值会以蓝色高亮显示几秒钟」），之后恢复黑字。
- **测量圆**（measure_circle）：鼠标移到圆的边缘上方 → 显示建议的圆；单击边缘确认 → 参数自动拟合选定的圆。自动确定的参数：边缘对比度（缺省 20）、边缘宽度（缺省 1 px）、边缘变换（由内到外：亮到暗 / 暗到亮）、最小边缘完整性（0–1，缺省 0.5，easyTouch 自动定）；半径容差（缺省 10 px：单个圆段与选定圆边半径相差多少还算同一个圆，超出的 easyTouch 不建议）。
- **最长线段 / 最长边缘段**：鼠标移到线上 → 预览最长段，单击确认；线宽度、线对比度随选择确定；没有 ROI 时工具在整幅图找最长段；用 easyTouch 时只用「处理区域」。
- **平行边 / 对边**：鼠标指针停在哪一侧，就在哪一侧找平行 / 对边（从边的一侧移到另一侧，建议的边对跟着变）；边缘变换按鼠标所在一侧的灰度定（停放一侧灰度高 → 暗到亮，由外到内）；对边的边缘变换按两边之间的区域比外侧亮还是暗定。
- **定向边缘段**：选中后 ROI 方向按边缘变换自动对齐；用 ROI 时边缘变换是搜索参数、不调。
- **一键调优**：MERLIC 手册里没有单独的「一键调优」按钮；这一项对应凌云光官网的「一键参数自动调优」（《机器视觉探索》5.4 节）。Quartz 的做法见设计。
