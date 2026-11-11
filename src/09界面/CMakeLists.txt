# 20260903 ZJH 界面静态库（spec §12：07 到 09 都进 quartz_ui）；07适配层 是内核到界面的唯一通道，只依赖 QtCore 与 vision
set(QZ_ADAPTER_DIR "${CMAKE_SOURCE_DIR}/src/07适配层")
add_library(quartz_ui STATIC
    # 20260929 ZJH M9 C4b：设备窗口的两块纯逻辑（参数表模型、工位绑定模型），见 TestDeviceModels.cpp
    设备页/DeviceFeatureModel.h
    设备页/DeviceFeatureModel.cpp
    设备页/StationBindingModel.h
    设备页/StationBindingModel.cpp
    设备页/AcqSequenceListModel.cpp   # 20261014 ZJH Q10c-T4 设备窗口「采集序列」页的纯逻辑（列表行、导入 .seq）
    # 20261020 ZJH Q15b-P1 设备窗口「通讯」页：界面侧类型与钩子、纯模型（见 TestCommPage.cpp）
    设备页/CommUiTypes.h
    设备页/CommPageModel.h
    设备页/CommPageModel.cpp
    设备页/CommPage.h                 # 20261020 ZJH Q15b-P2 设备窗口「通讯」页（界面子进程场景 devicecomm 测）
    设备页/CommPage.cpp
    设备页/CommUndo.h                 # 20261025 ZJH P2-b3b 通讯插件实例的撤 / 重做（方案会话撤销栈的反向命令；见 TestCommUndo.cpp）
    设备页/CommUndo.cpp
    # 20260929 ZJH M9 C4b：设备窗口（相机页 + 工位页），组合根栈上单例，见 main.cpp
    设备页/DeviceWindow.h
    设备页/DeviceWindow.cpp
    # 20261010 ZJH Q1-13 装配工位界面（设计 §6）：钩子与界面层数据（AssemblyHooks，含装配库的数据头）、
    # 阶段板与工步追踪的显示文字（纯函数，见 TestAsmBoardRows.cpp）
    装配/AssemblyHooks.h
    装配/AsmBoardRows.h
    装配/AsmBoardRows.cpp
    # 20261011 ZJH Q3-T4 装配看板的显示文字（判定 / 引导量 / 运动输出 / 残差摘要 / 最近触发 / 单次触发，见 TestAsmDashboardRows.cpp）
    装配/AsmDashboardRows.h
    装配/AsmDashboardRows.cpp
    # 20261011 ZJH Q3-T5 装配看板部件（内建面板 asmBoard：运行 / 判定 / 引导量 / 运动输出 / 模板 / 残差散点 / 最近触发）
    装配/AsmDashboard.h
    装配/AsmDashboard.cpp
    # 20261011 ZJH Q2a-T8 检查器的显示文字（纯函数）与检查器部件
    装配/AsmInspectorRows.h
    装配/AsmInspectorRows.cpp
    装配/AsmInspector.h
    装配/AsmInspector.cpp
    # 20261102 ZJH 第 2 刀 P1（对照 A8）：目标+对象位置的基准面板（检查器「拍照定位·对象」页与向导第 4 步共用；数框改完即生效，没有「填入」）
    装配/AsmRefPanel.h
    装配/AsmRefPanel.cpp
    # 20261010 ZJH Q1-13：阶段板（动作条 + 四列工步卡片，门画成段标题）与工步追踪面板（最近 50 次 + 时间轴），
    # 调机态当前工位是装配工位时换掉编辑器的图像格与画布格（RunWindow::applyPanels）；子进程界面用例见 TestAsmUi.cpp
    装配/AsmStageBoard.h
    装配/AsmStageBoard.cpp
    # 20261012 ZJH Q8 机台示意：视图的纯函数（视口变换 / 图例 / 摘要 / 刻度尺，见 TestAsmMachineRows.cpp）、自画视图、阶段板的「机台」页
    装配/AsmMachineRows.h
    装配/AsmMachineRows.cpp
    装配/AsmMachineView.h
    装配/AsmMachineView.cpp
    装配/AsmMachinePanel.h
    装配/AsmMachinePanel.cpp
    装配/AsmTracePanel.h
    装配/AsmTracePanel.cpp
    # 20261010 ZJH Q1-14：拍照位置表（阶段板下方可折叠；增删行 1–16、随动灰（Q10）、停手即生效经 fnApplyTable 重生成主干与位置工位）
    # 20261014 ZJH Q10b 更正：安装三项都能选、按相机联动
    装配/AsmPositionTable.h
    装配/AsmPositionTable.cpp
    # 20261011 ZJH Q2e-T5 新建装配工位向导：组合根钩子与向导模型（纯逻辑：步骤、草稿定义、工步预览、标定行、试跑汇总，见 TestAsmWizardModel.cpp）
    装配/AsmWizardHooks.h
    装配/AsmWizardModel.h
    装配/AsmWizardModel.cpp
    # 20261011 ZJH Q2e-T6 向导页（调机态第三页：四个步骤签 + 一步一页 + 页内删除；第 2 步嵌一块真阶段板）
    # 20261103 ZJH P5：改成对位工位调机的六步页（不盖满全屏、不新建；左栏主干、六步步骤条）
    装配/AsmWizardPage.h
    装配/AsmWizardPage.cpp
    # 20261103 ZJH P5 六步的纯逻辑（每一步做没做完、还差什么、主干卡背后的节点，见 TestAsmSteps.cpp）、步骤条、左栏对位主干
    装配/AsmSteps.h
    装配/AsmSteps.cpp
    装配/AsmStepStrip.h
    装配/AsmStepStrip.cpp
    装配/AsmTrunkRail.h
    装配/AsmTrunkRail.cpp
    # 20261104 ZJH P5-2 一排 Mark 卡（② 标定模板、③ 产品 Mark：训没训、小图、定位方式、就地训练 / 收起）
    装配/AsmMarkCards.h
    装配/AsmMarkCards.cpp
    # 20261109 ZJH 对位 Mark 工具链条（③ / ② 页开着的卡下面：工具芯片、加工具、取数、交点）
    装配/AsmMarkChainBar.h
    装配/AsmMarkChainBar.cpp
    # 20261105 ZJH P6-1 定位方式下拉的共用填法（七种；标定点只给三种匹配）：卡片、① 位置表、六步页 ① 表同一份
    装配/AsmLocatorUi.h
    装配/AsmLocatorUi.cpp
    # 20261104 ZJH P5-3 ④ 闭环试对的关键参数卡（对位求解 / 补偿 / 超限判定 / 闭环 / 复检，「打开」进那个节点的工作区）
    装配/AsmKeyParams.h
    装配/AsmKeyParams.cpp
    # 20261025 ZJH P2-b5c：引擎变量与装配标定的撤销步（只换回这一次改的那一段；运行时按工位现取）
    装配/AsmVarsUndo.h
    装配/AsmVarsUndo.cpp
    # 20261011 ZJH Q2b 检测工位照 MERLIC 两栏编辑：工具流程的几何（自动排布、直角连线、连线分类、搜索——纯函数，见 TestToolFlowGeometry.cpp）
    工具流程/ToolFlowGeometry.h
    工具流程/ToolFlowGeometry.cpp
    # 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（插入计划、参数侧 / 结果侧候选、引用值改写、断开后边的去留——纯函数，见 TestToolConnect.cpp）
    工具流程/ToolConnect.h
    工具流程/ToolConnect.cpp
    # 20261011 ZJH Q2b-T4 工具流程面板（自绘方框与直角箭头、斜纹、角标、搜索、缩放、右键插入；只读，写动作发信号给编辑器）
    工具流程/ToolFlowView.h
    工具流程/ToolFlowView.cpp
    # 20261011 ZJH Q2b-T5 工具工作区：显示模型（纯函数，见 TestToolWorkspaceRows.cpp）
    工具流程/ToolWorkspaceRows.h
    工具流程/ToolWorkspaceRows.cpp
    # 20261101 ZJH P2 PLC 读 / 写在工具面板上：通道候选、新建通道的表单与校验、分配表摘要（纯函数，见 TestToolWorkspaceRows.cpp）；
    # 「新建 PLC 通道」「输出分配表」两个一级小对话框（界面子进程场景 plcchannel / plcrows 测）
    工具流程/PlcEdit.h
    工具流程/PlcEdit.cpp
    工具流程/PlcDialogs.h
    工具流程/PlcDialogs.cpp
    # 20261011 ZJH Q2b-T5 工具工作区部件（名称签、连接器页签、前后卡片与弧线、放置区、快速信息、状态栏、图像位；只发信号）
    工具流程/ToolWorkspace.h
    工具流程/ToolWorkspace.cpp
    # 20261104 ZJH P2a 整页右栏上块的参数（工具说明、未标定提示、图像源位、判定 / 专家 / 显示三组一行一项；只发信号，写走工作区页签同一条写入口）
    工具流程/SideParamPanel.h
    工具流程/SideParamPanel.cpp
    # 20261015 ZJH Q13c-T4「配方参数和结果」页：显示模型（纯函数，见 TestExposePageRows.cpp）与部件（两张表、添加 / 删除；只发信号）
    工具流程/ExposePageRows.h
    工具流程/ExposePageRows.cpp
    工具流程/ExposePage.h
    工具流程/ExposePage.cpp
    # 20261011 ZJH Q2c-T2 模板制作页：训练能力表（工具类型 → 训练方式 + 查找期键 / 建模键，见 TestTrainKinds.cpp）与清单条目（见 TestTemplateEntries.cpp）
    模板制作/TrainKinds.h
    模板制作/TrainKinds.cpp
    # 20261026 ZJH P2-t1 模板页建模参数行表（名称 | 值 | ☑自动 | 自动值，见 TestTemplateParamRows.cpp）
    模板制作/TemplateParamRows.h
    模板制作/TemplateParamRows.cpp
    # 20261026 ZJH P2-t2 模板页图下沿效果条（分数条 / 角度刻度 / 信息，见 TestTemplateEffect.cpp）
    模板制作/TemplateEffect.h
    模板制作/TemplateEffect.cpp
    模板制作/TemplateEffectBar.h
    模板制作/TemplateEffectBar.cpp
    # 20261026 ZJH P2-t3 查找期「自动」按实拍定值与告警（见 TestTemplateAuto.cpp）
    模板制作/TemplateAuto.h
    模板制作/TemplateAuto.cpp
    # 20261026 ZJH P2-t5 点选擦边（最近那条轮廓的那一段 → 带状掩模，见 TestTemplateErase.cpp）
    模板制作/TemplateErase.h
    模板制作/TemplateErase.cpp
    # 20261104 ZJH P5-6 模板掩模的涂抹账目（照 VisionPro 三色：不关注 / 不关注但计分 / 关注；选区复制粘贴，见 TestMaskPaint.cpp）
    模板制作/MaskPaint.h
    模板制作/MaskPaint.cpp
    # 20261106 ZJH 现场简化 P2：定位点放到图形中心（框里提边缘取外接框中心，见 TestTemplateOrigin.cpp）
    模板制作/TemplateOrigin.h
    模板制作/TemplateOrigin.cpp
    模板制作/TemplateEntries.h
    模板制作/TemplateEntries.cpp
    # 20261011 ZJH Q2c-T3 条目读写（单份 / 多模板平键同步 / BV 按品种经编辑器，见 TestTemplateAccess.cpp）
    模板制作/TemplateAccess.h
    模板制作/TemplateAccess.cpp
    # 20261011 ZJH Q2c-T5 候选（带标签的新名 / BV 按内容命名、从不覆盖、丢弃删干净，见 TestTemplateCandidate.cpp）
    模板制作/TemplateCandidate.h
    模板制作/TemplateCandidate.cpp
    # 20261011 ZJH Q2c-T8 模板制作页控制器（选中、草稿、换图评估、训练 → 回测 → 生效 / 丢弃、撤回、拷贝、多模板增删；见 TestTemplatePageController.cpp）
    模板制作/TemplatePageController.h
    模板制作/TemplatePageController.cpp
    # 20261111 ZJH S2 模板页的穴位会话（示教 / 补新穴 / 归位 / 核对 / 增删改写回，在调机图上试跑；见 TestCavityTemplateUi.cpp）
    模板制作/CavitySession.h
    模板制作/CavitySession.cpp
    # 20261111 ZJH S3 模板页的「更多」会话与右栏部件（存 / 装模板包、标准形状、模型区体检、自动建议、金字塔层；见 TestTemplateExtrasUi.cpp）
    模板制作/TemplateExtras.h
    模板制作/TemplateExtras.cpp
    模板制作/TemplateExtrasPanel.h
    模板制作/TemplateExtrasPanel.cpp
    # 20261101 ZJH P1-1 工位「调机当前图」的规则（编辑器预览帧 / 运行格子帧取新的，都没有读图像源自己的图；见 TestTemplatePageController.cpp）
    模板制作/SetupImage.h
    模板制作/SetupImage.cpp
    # 20261011 ZJH Q2c-T9 模板制作页部件（三栏：清单 / 图上编辑 / 参数 + 回测 + 版本；决策都在控制器）
    模板制作/TemplatePage.h
    模板制作/TemplatePage.cpp
    # 20261012 ZJH Q6-T7 精度体检页（调机态第 4 页）：控制器（工位 / 对象、阈值与参数按工位存、结果表、一键测纯视觉项、金标巡检、设金样、手工录入、导出报告）与部件
    精度体检/PrecisionPageController.h
    精度体检/PrecisionPageController.cpp
    精度体检/PrecisionCheckPage.h
    精度体检/PrecisionCheckPage.cpp
    # 20261011 ZJH Q3-T2 模板状态（A 面「模板状态」面板与装配看板「当前品种的模板」共用：版本 / 最近回测 / 连续定位失败，见 TestTemplateStatus.cpp）
    模板制作/TemplateStatus.h
    模板制作/TemplateStatus.cpp
    # 20261011 ZJH Q3-T5 模板状态面板（内建面板 tplStatus）
    模板制作/TemplateStatusPanel.h
    模板制作/TemplateStatusPanel.cpp
    # 20261015 ZJH Q12c-T3 界面层后台读写线程（限时停、宿主没了不投收尾）与模板状态服务（后台读版本库、合并请求、作废、清单缓存），见 TestTemplateStatusService.cpp
    模板制作/BackgroundIo.h
    模板制作/BackgroundIo.cpp
    模板制作/TemplateStatusService.h
    模板制作/TemplateStatusService.cpp
    ${QZ_ADAPTER_DIR}/RecordView.h
    ${QZ_ADAPTER_DIR}/SignalBridge.h
    ${QZ_ADAPTER_DIR}/SignalBridge.cpp
    ${QZ_ADAPTER_DIR}/AlarmBridge.h
    ${QZ_ADAPTER_DIR}/AlarmBridge.cpp
    # 20260915 ZJH M3-T5：报警台账 + 两条按记录流算的规则（连续 NG / 良率），QObject，见 TestAlarmCenter.cpp
    ${QZ_ADAPTER_DIR}/AlarmCenter.cpp
    # 20261021 ZJH HC13-P5：报警台账落盘（按天的 JSON 行文件、开机恢复未确认的），只依赖 QtCore，见 TestHc13AlarmJournal.cpp
    ${QZ_ADAPTER_DIR}/AlarmJournal.cpp
    # 20260916 ZJH M8-T5（O-15）：诊断包的纯逻辑（挑文件 / 环境文本 / 落盘），见 TestDiagBundle.cpp
    ${QZ_ADAPTER_DIR}/DiagBundle.h
    ${QZ_ADAPTER_DIR}/DiagBundle.cpp
    # 20260915 ZJH M3-T4：HImage → QImage 缩略图（适配层唯一的一次拷贝）与历史台账（绝不持帧），见 TestThumbnail.cpp / TestHistoryStore.cpp
    ${QZ_ADAPTER_DIR}/Thumbnail.cpp
    ${QZ_ADAPTER_DIR}/HistoryStore.cpp
    # 20260915 ZJH M3-T3：图集扫描（纯函数）与图集批跑（持 LocalFlowRunner，逐张读文件成帧），见 TestImageSet.cpp / TestBatchRunner.cpp
    ${QZ_ADAPTER_DIR}/ImageSet.cpp
    ${QZ_ADAPTER_DIR}/BatchRunner.cpp
    ${QZ_ADAPTER_DIR}/ImageSetStats.cpp   # 20260915 ZJH M3-T3 第四项：按检查项统计 + 边距定限（TestImageSetStats.cpp）
    # 20261027 ZJH A3-a3a：AI 工具的样本库（目录 + index.json + 门槛纯函数），见 TestSampleLibrary.cpp
    ${QZ_ADAPTER_DIR}/SampleLibrary.h
    ${QZ_ADAPTER_DIR}/SampleLibrary.cpp
    # 20261027 ZJH A3 评审 S1：从试跑结果裁「送进模型的那张图」（与推理同一份裁剪数学 01视觉内核/abi/DlCropMath.h），见 TestSampleLibrary.cpp
    ${QZ_ADAPTER_DIR}/SampleCrop.h
    ${QZ_ADAPTER_DIR}/SampleCrop.cpp
    # 20261027 ZJH A4-a4a：训练作业（状态机、作业记录、姊妹作业目录读回、交付包核对），见 TestTrainJob.cpp
    ${QZ_ADAPTER_DIR}/TrainJob.h
    ${QZ_ADAPTER_DIR}/TrainJob.cpp
    # 20260914 ZJH 用户 09-14 要求的「预览」态用的帧桥：相机线程丢帧进来、界面线程取走显示。
    # **只留最新一帧**——FramePtr 每持有一份就钉住一块定长帧池的块，预览时相机按帧率一直产，
    # 攒起来会把池吃光，那时连"退出预览重启产线"都拿不到块（见 TestPreviewBridge.cpp）
    ${QZ_ADAPTER_DIR}/PreviewBridge.h
    ${QZ_ADAPTER_DIR}/PreviewBridge.cpp
    # 20260914 ZJH 跨线协调（架构线 → 界面线）：主从三个推送出口的桥。架构线给的是 std::function 回调，
    # 在链路线程/汇总线程上被调，本桥照 AlarmBridge 的样板投递到主线程再发信号。
    # **元类型必须注册**——不注册时 Qt 只在控制台吐一句话、信号永远不到，界面表现为"主从状态永远不更新"
    ${QZ_ADAPTER_DIR}/LinkBridge.h
    ${QZ_ADAPTER_DIR}/LinkBridge.cpp
    ${QZ_ADAPTER_DIR}/DisplayThrottle.h
    ${QZ_ADAPTER_DIR}/DisplayThrottle.cpp
    # 20260913 ZJH HC2-T1：显示出口的降采样内核。只有 QtCore + HALCON（无部件、无 GL），
    # 因此能放到任意工作线程上跑——把「把大图缩成能上屏的尺寸」这件事挪出界面线程，
    # 是 HC2 的全部意义（150 MP 下那件事在界面线程上要占 61%，见 HC2 设计 §2 实测）
    ${QZ_ADAPTER_DIR}/ImageReducer.h
    ${QZ_ADAPTER_DIR}/ImageReducer.cpp
    # 20260913 ZJH HC2-T2：显示出口的工作线程。把降采样挪出界面线程，产出小图后立刻放掉源帧
    # （池块当场归还）。与 DisplayThrottle 的分工：那个管多久刷一次，这个管每次刷多大
    ${QZ_ADAPTER_DIR}/DisplayImage.h
    # 20261106 ZJH 界面线程撑大区域裁剪范围的转交口（界面不直连引擎层，见 RegionClip.h）
    ${QZ_ADAPTER_DIR}/RegionClip.h
    ${QZ_ADAPTER_DIR}/DisplayWorker.h
    ${QZ_ADAPTER_DIR}/DisplayWorker.cpp
    # 20260908 ZJH U1-d Task 2：本地执行器——工作线程跑草稿流程（instantiate/run/buildDisplayPack）、
    # 按拓扑键缓存 FlowInstance（改参数不重建、改拓扑重建）、源图回填，供编辑器/节点设置窗口本地试跑复用
    ${QZ_ADAPTER_DIR}/LocalFlowRunner.h
    ${QZ_ADAPTER_DIR}/LocalFlowRunner.cpp
    # 20261011 ZJH Q2c-T7 模板制作页的回测判据（纯函数，见 TestBacktestJudge.cpp）与离线评估 / 回测作业（专用执行器、自己一条线程，见 TestTemplateEval.cpp）
    ${QZ_ADAPTER_DIR}/BacktestJudge.h
    ${QZ_ADAPTER_DIR}/BacktestJudge.cpp
    ${QZ_ADAPTER_DIR}/TemplateEval.h
    ${QZ_ADAPTER_DIR}/TemplateEval.cpp
    # 20261012 ZJH Q5 评审 A-4 / A-5：装配向导一键调优的作业（专用执行器：各工位按最近一帧试跑一轮，取工具真读的图与这一帧的基准再调，见 TestAsmAutoTune.cpp）
    ${QZ_ADAPTER_DIR}/AsmTuneJob.h
    ${QZ_ADAPTER_DIR}/AsmTuneJob.cpp
    # 20261012 ZJH Q6-T6 精度体检作业（逐步执行器 + 作业线程；钩子由组合根注入，见 TestPrecisionJob.cpp）
    ${QZ_ADAPTER_DIR}/PrecisionCheckJob.h
    ${QZ_ADAPTER_DIR}/PrecisionCheckJob.cpp
    ${QZ_ADAPTER_DIR}/AppSettings.cpp
    # 20260929 ZJH P6a：界面语言（装译文、认得的语言；切换重启生效——见 TestI18n.cpp）
    ${QZ_ADAPTER_DIR}/I18n.h
    ${QZ_ADAPTER_DIR}/I18n.cpp
    # 20260909 ZJH U1-d Task 5：本地试跑之后提示区那句话（整条写 OK/NG、「运行到此」只报事实）。原本是
    # FlowEditController.cpp 匿名命名空间里的文件静态函数，节点设置窗口要报同一件事、简报要求"与编辑器同口径"，
    # 靠复制维持同口径迟早分叉成两句话，故整段搬到这里由两个窗口共用（只依赖 QtCore + vision，无部件）
    ${QZ_ADAPTER_DIR}/LocalRunHint.h
    ${QZ_ADAPTER_DIR}/LocalRunHint.cpp
    # 20260927 ZJH ③（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：本地试跑的通信替身——写 / 发拦下（按产线同口径校验）、
    # 读不给占位值、真发只走能主动去连的主站并当场审计。只依赖 QtCore + abi；校验实现在 04通信，由组合根注入
    ${QZ_ADAPTER_DIR}/TrialComm.h
    ${QZ_ADAPTER_DIR}/TrialComm.cpp
    运行画面/RunWindow.h
    运行画面/ViewGeometry.h
    运行画面/ViewGeometry.cpp
    运行画面/RunWindow.cpp
    运行画面/HalconView.h
    运行画面/HalconView.cpp
    运行画面/PropertyModel.h
    运行画面/PropertyModel.cpp
    运行画面/PropertyPanel.h
    运行画面/PropertyPanel.cpp
    运行画面/RailBar.h
    运行画面/RailBar.cpp
    运行画面/StatsPanel.h
    运行画面/StatsPanel.cpp
    运行画面/CheckItemRows.h
    运行画面/CheckItemRows.cpp
    运行画面/VerdictBlock.h
    运行画面/VerdictBlock.cpp
    运行画面/CheckItemTable.h
    运行画面/CheckItemTable.cpp
    运行画面/LimitEditDialog.h    # 20260915 ZJH M8-T2：运行画面双击检查项改上下限
    运行画面/LimitEditDialog.cpp
    运行画面/TopBar.h
    运行画面/TopBar.cpp
    # 20261015 ZJH Q13a-T5 运行态 chip 与启停按钮显示什么（纯函数：产线状态、控制方、控制块通断 → 文字、色调、tooltip、按钮字样与命令）
    运行画面/LineStateView.h
    运行画面/LineStateView.cpp
    运行画面/StatusFooter.h
    运行画面/StatusFooter.cpp
    # 20260907 ZJH U1-b Task 4：触发模式中文映射，从 RunWindow.cpp 抽成头文件，供运行画面与 U1-b 编辑器共用
    运行画面/TriggerModeText.h
    # 20260907 ZJH U1-c Task 1：网格排布（工位数→行列）+ 逐帧步进状态机，两段纯 QtCore 逻辑，供 Task 2 网格控件
    # 与 Task 3 RunWindow 接线消费
    运行画面/GridShape.h
    运行画面/GridShape.cpp
    运行画面/StepGate.h
    运行画面/StepGate.cpp
    # 20260907 ZJH U1-c Task 2：多工位网格控件——StationTile 单格（顶部条 + HalconView + 选中外框），
    # StationGrid 按 GridShape 结果把 N 个 StationTile 排进 QGridLayout，供 Task 3 RunWindow 接线消费
    运行画面/StationTile.h
    运行画面/StationTile.cpp
    运行画面/StationGrid.h
    运行画面/StationGrid.cpp
    # 20261026 ZJH P2-e2：生产网格的格子规划（多相机工位每台一格、一条记录拆给几格；纯函数，TestGridTiles.cpp）
    运行画面/GridTiles.h
    运行画面/GridTiles.cpp
    # 20261026 ZJH P2-e1：单机整线条的那一句（纯函数，TestLineVerdict.cpp）
    运行画面/LineVerdictText.h
    运行画面/LineVerdictText.cpp
    # 20260915 ZJH M8-T3 第二刀（U-15）：>9 工位分页（纯逻辑 StationPager，见 TestStationPager.cpp）+ 工位独立弹窗
    运行画面/StationPager.h
    运行画面/StationPager.cpp
    运行画面/StationPopOut.h
    运行画面/StationPopOut.cpp
    # 20260915 ZJH M8-T3 第三刀：数值 / 指示灯 / 按钮控件（含 Q_OBJECT）与它们的纯逻辑（见 TestBoundLookup.cpp）
    运行画面/BoundLookup.h
    运行画面/BoundLookup.cpp
    运行画面/BoundWidgets.h
    运行画面/BoundWidgets.cpp
    # 20261019 ZJH Q14a：标签 / 矩形两种样式控件（运行画面与设计页预览同一个类）、生产态自由摆放（按设计矩形 setGeometry，中央区改尺寸重算）
    运行画面/DesignWidgets.h
    运行画面/DesignWidgets.cpp
    运行画面/FreePlacer.h
    运行画面/FreePlacer.cpp
    # 20261019 ZJH Q14b：执行控制 / 执行状态 / 接管开关（运行画面与设计页预览同一个类）
    运行画面/SystemWidgets.h
    运行画面/SystemWidgets.cpp
    # 20261019 ZJH Q14c：控件连开放项的纯逻辑、改开放参数的三种控件（运行画面与设计页预览同一个类）
    运行画面/ExposeBinding.h
    运行画面/ExposeBinding.cpp
    运行画面/ExposeWidgets.h
    运行画面/ExposeWidgets.cpp
    # 20261019 ZJH Q14d：对话框按钮 / 选项卡视图 / 对话框窗口
    运行画面/ViewWidgets.h
    运行画面/ViewWidgets.cpp
    # 20261019 ZJH Q14e：数据可视化的纯逻辑（趋势缓存、表格填格、量程、拷图）与控件（表格、函数图、图片框、视图背景层）
    运行画面/DataVizModel.h
    运行画面/DataVizModel.cpp
    运行画面/DataVizWidgets.h
    运行画面/DataVizWidgets.cpp
    # 20261019 ZJH Q14f：交互补齐的三种参数控件（滑动条 / 单选按钮组 / 文本框）
    运行画面/InteractWidgets.h
    运行画面/InteractWidgets.cpp
    主题/ThemeTokens.h
    主题/Theme.h
    主题/Theme.cpp
    主题/ToolCatalog.h
    主题/ToolCatalog.cpp
    # 20260907 ZJH U1-b Task 4：图标圆点，从 RailBar.cpp 抽成头文件，供 RailBar 与 ToolBox 共用
    主题/DotIcon.h
    # 20261028 ZJH P3-a / P3-b 视觉体系：刻度与字号角色帮手、Lucide 图标（着色 + 按缩放比渲染 + 缓存）与图标名表
    主题/UiMetrics.h
    主题/Icons.h
    主题/Icons.cpp
    主题/IconNames.h
    # 20261028 ZJH P3-d：代理样式（勾选 / 单选指示器、树箭头、下拉与数值框箭头按令牌自绘）
    主题/QuartzStyle.h
    主题/QuartzStyle.cpp
    # 20261028 ZJH P3-e / g / h / i：行内横幅、空状态、ⓘ 悬停说明、区块标题条
    主题/ThemedWidgets.h
    主题/ThemedWidgets.cpp
    # 20261104 ZJH P2b：换行排布（原 ToolBox.cpp 内部类，工具页卡片行与图下读数也用）
    主题/WrapLayout.h
    主题/WrapLayout.cpp
    # 20261028 ZJH P3-e：跟主题走的行内样式表（登记按令牌生成样式表的函数，切主题重设；审核 V18）
    主题/ThemedStyle.h
    # 20260907 ZJH U1-b Task 2：流程编辑器画布的纯模型层（不依赖 QGraphicsScene，Task 3 场景层消费它）
    编辑器/FlowCanvasModel.h
    编辑器/FlowCanvasModel.cpp
    # 20260914 ZJH M1-T7：撤销/重做命令层。每条命令包一个模型写动作，undo 按**原下标**还原节点与边
    # （Flow::predecessors 按 edges 顺序分双输入算子的 A/B，追加还原会把 A/B 换位）——见 TestFlowCommands.cpp
    编辑器/FlowCommands.h
    编辑器/FlowCommands.cpp
    # 20261025 ZJH P2-b：方案级撤销栈（一个方案会话一份；编辑器命令与事后登记的快照命令都进它，见 TestUndoSession.cpp）
    编辑器/UndoSession.h
    编辑器/UndoSession.cpp
    # 20261026 ZJH P2-c3：「图像源」页就地改相机——写口（纯逻辑，TestSourceCameraEdit.cpp）与页上的相机区（Q_OBJECT）
    编辑器/SourceCameraEdit.h
    编辑器/SourceCameraEdit.cpp
    编辑器/SourceCameraPanel.h
    编辑器/SourceCameraPanel.cpp
    # 20260914 ZJH M1-T7b：节点整体复制/粘贴（编码只带内部边、粘贴去重起名、一步宏撤销）与多选对齐/分布的几何——
    # 两者都是纯逻辑，见 TestFlowClipboard.cpp / TestNodeAlign.cpp
    编辑器/FlowClipboard.h
    编辑器/FlowClipboard.cpp
    编辑器/NodeAlign.h
    编辑器/NodeAlign.cpp
    # 20260914 ZJH M1-T7c：向导视图。FlowReorder（直线段里换位的边计划）与 FlowListRows（拓扑序行表 + 结果合并）
    # 是纯函数（TestFlowReorder.cpp / TestFlowListRows.cpp）；FlowListView 含 Q_OBJECT，只摆与转发
    编辑器/FlowReorder.h
    编辑器/FlowReorder.cpp
    编辑器/ImageBinding.cpp        # 20260918 ZJH P1「连线即数据」：连线时把下游的 imageFrom 绑到上游那条链出的图
    编辑器/FlowListRows.h
    编辑器/FlowListRows.cpp
    编辑器/FlowListView.h
    编辑器/FlowListView.cpp
    # 20260907 ZJH U1-b Task 3：画布场景层（N1 卡片节点 + 端口、贝塞尔连线、QGraphicsView 画布）。
    # NodeItem.h 含 Q_OBJECT（QGraphicsObject 派生，要发 moved/renameRequested），靠顶层 CMAKE_AUTOMOC 处理
    编辑器/NodeItem.h
    编辑器/NodeItem.cpp
    编辑器/WireItem.h
    编辑器/WireItem.cpp
    编辑器/FlowCanvas.h
    编辑器/FlowCanvas.cpp
    # 20260907 ZJH U1-b Task 4：编辑器三个周边控件——工具箱、编辑器顶栏、预览条（消费 Task 2/3 的模型与画布）
    编辑器/ToolBox.h
    编辑器/ToolBox.cpp
    编辑器/EditorToolBar.h
    编辑器/EditorToolBar.cpp
    # 20261007 ZJH P1-收尾 B7：编辑器工位下拉随方案刷新的纯逻辑（见 TestEditorStationList.cpp）
    编辑器/EditorStationList.h
    编辑器/EditorStationList.cpp
    编辑器/PreviewStrip.h
    编辑器/PreviewStrip.cpp
    # 20261103 ZJH 卡尺波形图（用户 11-03 照 DEMO：拉直区域图 + 投影 / 滤波 / 门槛 / 峰 / 量到的边，单击锁边）
    编辑器/CaliperWaveChart.h
    编辑器/CaliperWaveChart.cpp
    # 20261104 ZJH P3c 卡尺工具页的波形标题行与图下读数说明（纯函数，见 TestCaliperWaveText.cpp）
    编辑器/CaliperWaveText.h
    编辑器/CaliperWaveText.cpp
    # 20260907 ZJH SM Task 8：区域编辑会话纯状态机
    编辑器/RegionEditSession.h
    编辑器/RegionEditSession.cpp
    # 20260907 ZJH U1-b Task 5：流程编辑控制器——把 Task 2~4 的部件组装起来，并恢复 U1-a 从运行画面
    # 20260923 ZJH 原名 EditorWindow、原本是独立窗口；窗口收敛（D1）之后它不再显示自己，
    # 部件交给运行画面的调机态去摆，本体退化成不露面的控制器，遂改名
    # 移除的 ROI 在图编辑链与形状匹配训练链。含 Q_OBJECT（QMainWindow 派生，要发 paramCommitted/topologyApplied
    # 并有一批 private slots），靠顶层 CMAKE_AUTOMOC 处理
    编辑器/FlowEditController.h
    编辑器/FlowEditController.cpp
    # 20261027 ZJH A3-a3b：工作区说明栏「样本」页（AI 工具的样本库；只摆字与按钮，做事在 FlowEditController）
    编辑器/SamplePanel.h
    编辑器/SamplePanel.cpp
    # 20261027 ZJH A4-a4b：送去训练的执行器（姊妹项目命令行的缝 + 作业轮询；读状态走 BackgroundIo，所以在界面层）
    编辑器/TrainRunner.h
    编辑器/TrainRunner.cpp
    # 20260925 ZJH A6：一次本地试跑之后两个常驻位置写什么（节点设置窗口的本节点胶囊 / 流程清单底部合计）。
    # 纯函数，TestRunSummary.cpp 离屏钉住
    编辑器/RunSummary.h
    编辑器/RunSummary.cpp
    # 20260925 ZJH B2：引用参数的「选…」——候选（纯逻辑，TestFieldPicker.cpp）与选择窗
    # 20260925 ZJH B4：按钮语气（普通 / 主色 / 琥珀）集中一处设
    主题/ButtonTone.h
    # 20260925 ZJH B5：预览「底图 / 输入 / 输出」的可切选项（纯函数，TestNodeImageViews.cpp）
    编辑器/NodeImageViews.h
    编辑器/NodeImageViews.cpp
    编辑器/FieldPicker.h
    编辑器/FieldPicker.cpp
    编辑器/FieldPickerDialog.h
    编辑器/FieldPickerDialog.cpp
    # 20260925 ZJH B2 第三段：编辑器右栏「结果」页（含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC）
    编辑器/NodeResultView.h
    编辑器/NodeResultView.cpp
    # 20260909 ZJH U1-d Task 4：节点设置控制器——训练链/掩模-负区域会话/检视/ROI 收放从 FlowEditController 整段搬出，
    # 画面依赖走 ISetupView（编辑器给 PreviewStrip 的薄适配器，单元测试给假视图），供 Task 5 的独立设置窗口复用。
    # NodeSetupController.h 含 Q_OBJECT（QObject 派生，有 public slots 与两个信号），靠顶层 CMAKE_AUTOMOC 处理
    节点设置/ISetupView.h
    # 20260909 ZJH U1-e B：模板资产读取的唯一实现（参考图 + .model.json + .contours.hobj + 掩模/负区域 → 一份
    # 可直接画的叠加）。从 NodeSetupController::beginInspect 整段搬出，供「检视」链与模板浏览窗两个消费者共用；
    # **不含任何 QWidget**，单元测试进程（只有 QCoreApplication）能直接跑
    节点设置/TemplateArtifacts.h
    节点设置/TemplateArtifacts.cpp
    节点设置/NodeSetupController.h
    节点设置/NodeSetupController.cpp
    # 20260925 ZJH P1 复查 R3：节点设置窗口「取消」要退回的参数快照，按（工位, 节点）逐个存。
    # 不含 QWidget（TestParamSnapshots.cpp 在测试进程里直接跑）
    节点设置/ParamSnapshots.h
    # 20260925 ZJH A8：底栏新增几格（已运行 / 内存 / 停用 N）的文字。纯函数，TestFooterText.cpp
    运行画面/FooterText.h
    运行画面/FooterText.cpp
    # 20260927 ZJH ① 结果落库与按条件存图：底栏「存图」格的文字 / 色调与报警记账（纯函数，TestPersistFooter.cpp）
    运行画面/PersistFooter.h
    运行画面/PersistFooter.cpp
    # 20260925 ZJH B7：配方对比（只读）。对比逻辑是纯函数（TestRecipeDiff.cpp），对话框只管摆
    运行画面/RecipeDiff.h
    运行画面/RecipeDiff.cpp
    # 20261027 ZJH P2-h1：对比表由对话框改成配方管理页右栏里的一块
    运行画面/RecipeDiffPanel.h
    运行画面/RecipeDiffPanel.cpp
    # 20260926 ZJH B7 后半：把勾选的参数写进其它配方文件。规划纯函数（TestRecipePush.cpp），窗只管勾目标与预览
    运行画面/RecipePush.h
    运行画面/RecipePush.cpp
    # 20261027 ZJH P2-h1：「写入其它配方」由对话框改成页右栏里的一块；配方管理页（两栏，调机态第 5 号子页）
    运行画面/RecipePushPanel.h
    运行画面/RecipePushPanel.cpp
    # 20261027 ZJH P2-h6：生产画面「对话框按钮」打开的视图层（主窗口里的一层，取代顶层对话框）
    运行画面/ViewLayer.h
    运行画面/ViewLayer.cpp
    运行画面/RecipeManagerPage.h
    运行画面/RecipeManagerPage.cpp
    # 20260925 ZJH B8：调机态「④ 判定」上下限总表。建表逻辑是纯函数（TestLimitSheet.cpp），面板只管摆与写回
    运行画面/LimitSheet.h
    运行画面/LimitSheet.cpp
    运行画面/LimitSheetPanel.h
    运行画面/LimitSheetPanel.cpp
    # 20260925 ZJH B1：像素读数文字。纯函数，TestPixelReadout.cpp
    运行画面/PixelReadout.h
    运行画面/PixelReadout.cpp
    节点设置/ParamSnapshots.cpp
    节点设置/PreviewStripSetupView.h
    节点设置/PreviewStripSetupView.cpp
    # 20260909 ZJH U1-d Task 5：独立的节点设置窗口——静态工作图 + 可编辑参数面板 + 控制器四条链 + 本地试跑，
    # 用户点名要的「模板在单独界面做、生产时也能改」的载体。两个类都含 Q_OBJECT（NodeSetupWindow 派生
    # QMainWindow 有信号与一批槽，NodeSetupBar 派生 QWidget 有五个按钮信号），靠顶层 CMAKE_AUTOMOC 处理。
    # 入口接线（编辑器/运行画面/main.cpp）是 Task 6，本切片只建窗口与工具条
    节点设置/NodeSetupBar.h
    节点设置/NodeSetupBar.cpp
    # 20260909 ZJH U1-e B：右栏下半的「模板」浏览窗（只读，常驻显示这个节点已训练出的参考图/轮廓/掩模/负区域）。
    # 含 Q_OBJECT（QWidget 派生），靠顶层 CMAKE_AUTOMOC 处理
    节点设置/TemplatePane.h
    节点设置/TemplatePane.cpp
    节点设置/NodeSetupWindow.h
    节点设置/NodeSetupWindow.cpp
    # 20261027 ZJH P2-h2：系统设置页（主窗口里的一页：常规 / 存储与存图 / 用户 / 日志与诊断；原 SettingsDialog、LogViewerDialog）
    系统页/SystemSettingsPage.h
    系统页/SystemSettingsPage.cpp
    # 20260927 ZJH ① 结果落库与按条件存图：存储与存图设置（系统设置与底栏「存图」格两处入口，组合根注入；20261027 ZJH P2-h2 由对话框改成页里的一节）
    系统页/StorageSettingsPanel.h
    系统页/StorageSettingsPanel.cpp
    # 20260915 ZJH M8-T4（U-08 版本上屏）：关于框（含 Q_OBJECT）与它的信息收集/文案（纯函数，见 TestAboutInfo.cpp）
    系统页/AboutDialog.h
    系统页/AboutDialog.cpp
    # 20260916 ZJH M8-T5：首次运行三步引导（U-10），含 Q_OBJECT（日志查看器 20261027 ZJH P2-h2 并进系统设置页）
    系统页/FirstRunGuide.h
    系统页/FirstRunGuide.cpp
    # 20261023 ZJH P2-a2 新建方案：工位表 → 内存方案 → 两级文件（flows + 第一个配方），20261024 ZJH 从 10应用 挪来与「新建方案」框同处（框要调它）
    系统页/NewSolution.h
    系统页/NewSolution.cpp
    # 20261024 ZJH P2-a2 「新建方案」框（第 2 级，含 Q_OBJECT）：方案名、第一个配方名、工位表
    系统页/NewSolutionDialog.h
    系统页/NewSolutionDialog.cpp
    # 20261024 ZJH P2-a3 「加工位」小框（第 2 级，含 Q_OBJECT）与调机态左栏工位列表（含 Q_OBJECT）
    系统页/AddStationDialog.h
    系统页/AddStationDialog.cpp
    # 20261024 ZJH P2-a5 「改工位名」小框（第 2 级，左栏「改名…」/ 双击工位行）
    系统页/RenameStationDialog.h
    系统页/RenameStationDialog.cpp
    运行画面/SetupStationList.h
    运行画面/SetupStationList.cpp
    # 20261103 ZJH S1a 调机态整页右栏：上块参数（P1 只有图像源页）、下块页签（最近一次 + 工作区说明栏）
    运行画面/SetupSideColumn.h
    运行画面/SetupSideColumn.cpp
    # 20261103 ZJH S1b 检测工位调机态步骤条：六步的纯模型（判据、说明、去哪）、步骤条部件、判定 / 输出 / 运行三个步骤页
    运行画面/InspectSteps.h
    运行画面/InspectSteps.cpp
    运行画面/StepBar.h
    运行画面/StepBar.cpp
    运行画面/StepPages.h
    运行画面/StepPages.cpp
    # 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」该列什么（纯逻辑）与「新建配方」小框（第 2 级，含 Q_OBJECT）
    运行画面/RecipeMenus.h
    运行画面/RecipeMenus.cpp
    系统页/NewRecipeDialog.h
    系统页/NewRecipeDialog.cpp
    运行画面/AboutInfo.h
    运行画面/AboutInfo.cpp
    # 20260913 ZJH H1 P1：GPU 瓦片金字塔图像视图（设计 docs/superpowers/specs/2026-09-13-quartz-h1-gl-image-view-design.md）。
    # 三层分得很开，为的是让"会算错却看不出来"的那部分能进单元用例：
    #   TileGrid      纯算术（层选择/可见瓦片集），无 GL 无 HALCON，单元用例直接跑
    #   ImagePyramid  HALCON 侧（懒建各层 + 按瓦片取像素），无 QWidget，单元用例也能直接跑
    #   GlImageView   QOpenGLWidget（纹理上传/LRU/交互），这一层只能靠 bench 与 GUI 冒烟验
    # GlImageView.h 含 Q_OBJECT（QOpenGLWidget 派生，有信号与事件重载），靠顶层 CMAKE_AUTOMOC 处理
    图像视图/TileGrid.h
    图像视图/TileGrid.cpp
    图像视图/ImagePyramid.h
    图像视图/ImagePyramid.cpp
    图像视图/GlImageView.h
    图像视图/GlImageView.cpp
    # 20260913 ZJH H1 P2：图像视图工具条（U-02）。刻意不认识 GlImageView 的构造——按钮与读数靠 attach()
    # 接线，于是它能被放在容器里换绑不同的视图（P3 九宫格每格一个视图、工具条只有一条）
    图像视图/ViewToolBar.h
    图像视图/ViewToolBar.cpp
    # 20260913 ZJH H1 P3：工位格图像视图的窄接口 + 两个引擎的适配器 + 按设置选引擎的工厂。
    # 接口只有运行画面真正用到的七件事；HalconView 一行未动（适配器转发，不让它去继承新接口）
    图像视图/ImageViewPort.h
    图像视图/ImageViewPorts.h
    图像视图/ImageViewPorts.cpp
    # 20260913 ZJH H2 P1：SPC 控制图（设计 docs/superpowers/specs/2026-09-13-quartz-h2-spc-charts-design.md）。
    # SpcMath 是纯算术（无 Qt 部件、无 HALCON），单元用例用手算值逐条钉住常数与口径
    统计/SpcMath.h
    统计/SpcMath.cpp
    # 20260913 ZJH H2 P1：SPC 数据层。接 SignalBridge::recordReady（不是节流器，那会丢件），
    # 每序列一条环形缓冲 + 冻结的基线限线。含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理
    统计/SpcStore.h
    统计/SpcStore.cpp
    # 20260928 ZJH ⑤b P7b：SPC 面板两级选择与各穴对比的纯逻辑（TestSpcGroups.cpp）
    统计/SpcGroups.h
    统计/SpcGroups.cpp
    # 20260913 ZJH H2 P2：控制图自绘控件（I 图与 MR 图共用一个类，靠 bMovingRange 区分）。
    # 含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理
    统计/SpcChart.h
    统计/SpcChart.cpp
    # 20260913 ZJH H2 P2：右栏 SPC 页签，含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理
    统计/SpcPanel.h
    统计/SpcPanel.cpp
    # 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md）：能力计算与取值的纯函数（复用 SpcMath）、
    # 页签数据层（异步回填 + 来一件加一件）、右栏页签「CPK」、调机态判定页下面的 CPK 设置。见 TestCpk.cpp 与界面场景 cpkp1
    统计/CpkStats.h
    统计/CpkStats.cpp
    统计/CpkStore.h
    统计/CpkStore.cpp
    统计/CpkPanel.h
    统计/CpkPanel.cpp
    统计/CpkSettingsPanel.h
    统计/CpkSettingsPanel.cpp
    # 20261109 ZJH CPK 统计 P3：班次与时间段的纯函数（TestCpk.cpp「CPK3」）、直方图（Sturges 分箱 + 拟合正态曲线）、独立统计页（界面场景 cpkp3）
    统计/CpkShifts.h
    统计/CpkShifts.cpp
    统计/CpkHistogram.h
    统计/CpkHistogram.cpp
    统计/CpkStatsPage.h
    统计/CpkStatsPage.cpp
    # 20261109 ZJH CPK 统计 P4：统计页导出两份 CSV 的纯函数（汇总行 / 明细宽表 / 缺省文件名 / 写盘；TestCpk.cpp「CPK4」，界面场景 cpkp4）
    统计/CpkExport.h
    统计/CpkExport.cpp
    # 20261110 ZJH P3 一键进 CPK：工具页读数右键「加入 CPK 统计」的纯逻辑（哪些结果能加、带节点判定限当规格、不重复加；TestCpk.cpp「P3 cpk quick add」）
    统计/CpkQuickAdd.h
    统计/CpkQuickAdd.cpp

    # 20260914 ZJH M1-T1：应用态（Run/Setup + 换型忙态）。含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理。
    # 不含任何部件，所以测试进程只有 QCoreApplication 也能完整覆盖它（见 TestAppMode.cpp）
    应用态/AppMode.h
    应用态/AppMode.cpp

    # 20260914 ZJH M1-T1：设置态五步导航的纯逻辑层（有哪五步、每步什么状态、还差什么）。
    # 不碰 QWidget 也不认识 Solution，因而 chip 条画成什么样这件事可被单测（见 TestSetupSteps.cpp）
    设置导航/SetupSteps.h
    设置导航/SetupSteps.cpp
    # 20260914 ZJH M1-T1：设置态左侧的五步 chip 条。含 Q_OBJECT，靠顶层 CMAKE_AUTOMOC 处理。
    # 本类不判断任何业务，状态与提示全从 SetupSteps 那层现算
    设置导航/SetupNavigator.h
    设置导航/SetupNavigator.cpp

    # 20260914 ZJH 用户 09-14 要求的「界面编辑」（自由拖拽布局）的纯逻辑层：有哪些面板、各占屏幕哪一块、
    # 怎么落点、怎么存取。**拖拽自由、落点在网格**，且绝不允许重叠——布局是现场自己拖出来的，
    # 判定块被压住时操作员看不到 OK/NG，他不会想到是自己拖的（见 TestScreenLayout.cpp）
    # 20261019 ZJH Q14a：画面改成像素布局（UiDoc），本层只剩旧格式读入与出厂（迁移用）；旧「界面编辑」对话框与添加控件小窗随之删除
    布局/ScreenLayout.h
    布局/ScreenLayout.cpp
    # 20260915 ZJH M8-T3（U-01）：两套画面（操作员/工程师）+ 随方案存（<方案>.layout.json）。纯逻辑，见 TestLayoutSet.cpp
    # 20261019 ZJH Q14a：只剩读入（version 1 / 单份旧格式经它读成两套再换算成视图）
    布局/LayoutSet.h
    布局/LayoutSet.cpp
    # 20261019 ZJH Q14a 操作员界面设计器的纯逻辑层：控件种类表（分类 / 尺寸 / 单例 / 属性规格）、文档模型（视图 / 运行视图 / 网格，
    # version 2 读写、旧 12 × 8 布局逐像素换算、读坏能修就修、出厂随方案换）、几何纯函数（吸网格 / 映射 / 对齐 / 手柄 / 遮挡），
    # 见 TestUiDoc.cpp / TestUiGeometry.cpp
    布局/UiCatalog.h
    布局/UiCatalog.cpp
    布局/UiDoc.h
    布局/UiDoc.cpp
    布局/UiGeometry.h
    布局/UiGeometry.cpp
    # 20261019 ZJH Q14g-T1 用户界面文字的多语言（可翻的键、套译文、视图名、收拾、导出 / 导入 .ts），见 TestUiI18n.cpp
    布局/UiI18n.h
    布局/UiI18n.cpp
    # 20261019 ZJH Q14a 设计页的编辑会话（选中 / 插入 / 拖动 / 层次 / 对齐 / 剪贴 / 视图 / 整份快照撤销），设计页只做翻译，见 TestUiEditSession.cpp
    布局/UiEditSession.h
    布局/UiEditSession.cpp
    # 20261019 ZJH Q14a 设计页（调机态第 4 号子页，含 Q_OBJECT）：工作区（预览 + 选择层 + 鼠标键盘翻译）、属性面板（改了就生效）、设计页本体（工具条 / 控件库 / 页签 / 状态行 / 停手存盘）
    布局/UiDesignCanvas.h
    布局/UiDesignCanvas.cpp
    布局/UiPropertyPanel.h
    布局/UiPropertyPanel.cpp
    布局/UiDesignerPage.h
    布局/UiDesignerPage.cpp

    # 20260914 ZJH 跨线协调（架构线 → 界面线，docs/跨线协调-主从上屏.md）：主从状态上屏的纯文案层。
    # 两条判据的代价是真实的停机时间与流出不良品：① Connecting 绝不能写成「失败」（它是正在退避重试，
    # 正确处置是等，写成失败会让现场去重启机器）；② 件号错位那句话必须自带处置指引（架构线故意不自动
    # 对齐，不点「复位对齐」失准状态永远清不掉）。见 TestLinkStatusText.cpp
    主从/LinkStatusText.h
    主从/LinkStatusText.cpp
    # 20260914 ZJH 主从状态那一条横栏：一台从机一个 chip、漏件计数、件号错位横幅 + 「复位对齐」按钮。
    # 含 Q_OBJECT。四档显示成什么字/色在 LinkStatusText 那层，本类只摆与刷
    主从/LinkStatusStrip.h
    主从/LinkStatusStrip.cpp

    # 20260914 ZJH M1-T3（学基恩士 K3）：按目的选工具的对话框。含 Q_OBJECT。判据（目的表、别名、搜索）
    # 全在 ToolCatalog 那层（有用例），本类只摆卡片、报用户选了谁
    工具目录/ToolPicker.h
    工具目录/ToolPicker.cpp
    # 20260916 ZJH M8-T5（U-05）：目的 → 骨架链的静态表与过滤（纯函数，见 TestToolWizard.cpp）
    工具目录/ToolWizard.h
    工具目录/ToolWizard.cpp

    # 20260914 ZJH M1-T5（学基恩士 K5「判定页」）：纯逻辑层（±公差 → 上下限；检查项 → 上下限参数键）
    # 与页面本身。键名不能从 strSource 统一推导（找圆 diameterMin/Max、卡尺裸 min/max、圆度单边），
    # 所以按算子的 ParamSpec 表解析、只认 Judge 档——见 TestJudgeMath.cpp
    节点设置/JudgeMath.h
    节点设置/JudgeMath.cpp
    节点设置/JudgePage.h
    节点设置/JudgePage.cpp
    # 20260914 ZJH M1-T4（学基恩士 K11）：「输出」页——勾选送给上位机的字段，存节点 extra["outputs"]，
    # 消费方是 M4 的输出分配表（页面提示明说"接通后生效"）
    节点设置/OutputPage.h
    节点设置/OutputPage.cpp
    # 20260914 ZJH M1-T6（学基恩士 K4「区域页」）：纯逻辑层（哪个枚举是形状、哪些 Roi 行可见——见 TestRegionRows.cpp）
    # 与页面本身。形状枚举不按键名猜，按"被 Roi 行依赖"认，沿用斑点/浓淡已有的 shape 枚举 + 每形状一个 Roi 参数的做法
    # 20260929 ZJH P5e-2（表达式判定）：计算节点「规则」页的纯逻辑（JSON ↔ 行、逐行检查、插入引用、试算栏、按名改限——见 TestCalcRulesTable.cpp）
    节点设置/CalcRulesTable.h
    节点设置/CalcRulesTable.cpp
    # 20260929 ZJH P5e-3：「规则」页本身（表格 + 表达式编辑行 + 插入字段 + 原文；逻辑都在 CalcRulesTable）
    节点设置/RulesPage.h
    节点设置/RulesPage.cpp
    节点设置/RegionRows.h
    节点设置/RegionRows.cpp
    # 20260919 ZJH 用户 09-19「制作模板的过程有点反人类了」：建模主线的纯逻辑层
    # （五步主线 + 默认框按图幅现算 + 只在没画过时才塞——见 TestModelSetup.cpp）
    # 20260921 ZJH 左侧节点栏：换节点不关窗（用户 09-21「每次绘制 ROI 都要单开一个界面」）
    节点设置/NodeRail.h
    节点设置/NodeRail.cpp
    节点设置/ModelSetup.h
    节点设置/ModelSetup.cpp
    # 20260920 ZJH 多模板清单的纯逻辑（解析/规范序列化/唯一名/校验）——见 TestTemplateList.cpp。
    # 序列化必须逐字稳定：算子侧 modelBuildInputsDiffer 比的是整串，不稳就等于打开一次页面便触发重训判据
    节点设置/TemplateList.h
    节点设置/TemplateList.cpp
    # 20260919 ZJH P3「自动建议」（对标 MERLIC 的 easyTouch）：打开建模页时先替用户猜一个框，
    # 大津法 + 最大连通域，两个极性都试；猜不出来明说，不给凑合的框（见 TestModelSuggest.cpp）
    节点设置/ModelSuggest.h
    节点设置/ModelSuggest.cpp
    # 20260919 ZJH 「建模」页：五步主线 + 自动建议 + 一颗「完成建模」（对标康耐视 PatMax 的 OK，
    # 没有单独的训练按钮）。只摆与转发，判断全在 ModelSetup / ModelSuggest
    节点设置/ModelPage.h
    节点设置/ModelPage.cpp
    # 20260919 ZJH 模型区体检（用户 09-19「训练模型还是很麻烦」）：量反差与边缘占比，
    # 在框完的那一刻就告诉用户这块能不能做出好模型——占比过高那一条专照 09-17 那个纹理坑
    节点设置/ModelHealth.h
    节点设置/ModelHealth.cpp
    # 20260919 ZJH 标准形状建模（用户 09-19 点名看创科，对标它「标准形状…」那一档）：
    # 手边没样品时直接拿圆/方/十字/圆环合成一张图去建模，Mark 点这类标准件最常用
    节点设置/StandardShape.h
    节点设置/StandardShape.cpp
    # 20260919 ZJH 模板存/装载（用户 09-19 点名看创科后定的第一优先，三家都有而我们没有）：
    # 一个目录 = ref.png + mask/clutter.hobj + template.json，按参数组挑要跟着走的参数
    节点设置/TemplateBundle.h
    节点设置/TemplateBundle.cpp
    节点设置/RegionPage.h
    节点设置/RegionPage.cpp
    # 20260915 ZJH U-06 调参辅助（界面侧）：幅值曲线的纯几何（TestProfileMath.cpp）与控件（曲线 + 边候选 + 可拖阈值线）
    节点设置/ProfileMath.h
    节点设置/ProfileMath.cpp
    # 20260928 ZJH ⑤b P6a：「穴位」页的纯逻辑（编号、增删、反投影、穴位 JSON；TestCavityTeach.cpp）
    节点设置/CavityTeach.h
    节点设置/CavityTeach.cpp
    # 20260928 ZJH ⑤b P6b：「穴位」页（示教、编号、增删、容差、核对；判据全在 CavityTeach）
    节点设置/CavityPage.h
    节点设置/CavityPage.cpp
    节点设置/ProfileChart.h
    节点设置/ProfileChart.cpp
    # 20260915 ZJH M5-T2（标定页向导 O-10）：非界面部分（三模式输入/求解/摘要，TestCalibWizardLogic.cpp 把三种模式各走一遍）
    # 与五步向导对话框（含 Q_OBJECT）
    标定页/CalibWizardLogic.h
    标定页/CalibWizardLogic.cpp
    标定页/CalibWizard.h
    标定页/CalibWizard.cpp
    # 20260915 ZJH M8-T1（权限与审计 O-09）：08权限 按其 README 归 quartz_ui——能力表 / 用户表（JSON + PBKDF2）/ 权限门
    # 都不含 QWidget（TestPermissions.cpp）；登录框与用户管理在 登录/
    ${CMAKE_SOURCE_DIR}/src/08权限/Role.h
    ${CMAKE_SOURCE_DIR}/src/08权限/Capability.h
    ${CMAKE_SOURCE_DIR}/src/08权限/Capability.cpp
    ${CMAKE_SOURCE_DIR}/src/08权限/UserStore.h
    ${CMAKE_SOURCE_DIR}/src/08权限/UserStore.cpp
    ${CMAKE_SOURCE_DIR}/src/08权限/PermGuard.h
    ${CMAKE_SOURCE_DIR}/src/08权限/PermGuard.cpp
    # 20260925 ZJH P1 复查 R3：审计记在谁头上由那段代码自己说（降权回滚记「系统」，不记成操作员）
    ${CMAKE_SOURCE_DIR}/src/08权限/ScopedAuditActor.h
    # 20260925 ZJH B6：闲置自动退回操作员（GetLastInputInfo + 纯判定，TestIdleLogout.cpp）与口令规矩（TestPermissions.cpp）
    ${CMAKE_SOURCE_DIR}/src/08权限/IdleLogout.h
    ${CMAKE_SOURCE_DIR}/src/08权限/IdleLogout.cpp
    ${CMAKE_SOURCE_DIR}/src/08权限/PasswordPolicy.h
    ${CMAKE_SOURCE_DIR}/src/08权限/PasswordPolicy.cpp
    # 20261029 ZJH 审核 A8-7：账户登录连错的递增延时（登录框与进调机框共用；纯逻辑，TestPermissions.cpp）
    ${CMAKE_SOURCE_DIR}/src/08权限/LoginThrottle.h
    ${CMAKE_SOURCE_DIR}/src/08权限/LoginThrottle.cpp
    # 20261011 ZJH Q2c-T11 方案保护（口令锁：PBKDF2 + 常量时间比较 + 本会话解锁表；纯逻辑，TestSolutionLock.cpp；ADR 0009）
    ${CMAKE_SOURCE_DIR}/src/08权限/SolutionLock.h
    ${CMAKE_SOURCE_DIR}/src/08权限/SolutionLock.cpp
    登录/LoginDialog.h
    登录/LoginDialog.cpp
    # 20260925 ZJH B6：弱口令「现在修改」的改口令框
    登录/ChangePasswordDialog.h
    登录/ChangePasswordDialog.cpp
    登录/UserManagerPanel.h
    登录/UserManagerPanel.cpp
    # 20261027 ZJH P2-h5：进调机的闸门框（身份 / 改口令 / 方案口令 / 接管一个框问完）
    登录/SetupGateDialog.h
    登录/SetupGateDialog.cpp
    # 20261011 ZJH Q2c-T11 方案保护的界面层：界面闸（受保护且本会话没解过 → 问口令）与配方管理「保护」三件事（TestSolutionLock.cpp）
    登录/ProtectionDialogs.h
    登录/ProtectionDialogs.cpp
    # 20260915 ZJH M3-T5（报警 O-08 / 面板 U-12）：报警面板（台账表 + 确认）与日志面板（RingSink 快照，级别/关键字筛选）。
    # 两块都是缺省不上屏的布局面板；筛选是纯函数（TestLogFilter.cpp）
    运行画面/LogFilter.h
    运行画面/LogFilter.cpp
    # 20260920 ZJH 会让路的 chip：顶栏中间的动态文案压不窄就会把「退出」挤出界面（用户 09-20）
    运行画面/ElidedChip.h
    运行画面/ElidedChip.cpp
    # 20261012 ZJH Q8 评审 B-I2：没焦点的输入控件不吃滚轮（属性面板与机台页设置栏共用）
    运行画面/WheelGuard.h
    运行画面/LogPanel.h
    运行画面/LogPanel.cpp
    运行画面/AlarmPanel.h
    运行画面/AlarmPanel.cpp
    # 20260915 ZJH M3-T4（历史与 NG 墙 U-11）：最近 N 件列表 + NG 缩略图墙 + 回看（图 + 检查项）；缺省不上屏的布局面板
    运行画面/NodeErrors.h
    运行画面/HistoryPanel.h
    运行画面/HistoryPanel.cpp
    运行画面/SideTabsPanel.h      # 20261022 ZJH 界面 P1-b：右栏页签（模板 / 历史 / 报警）
    运行画面/SideTabsPanel.cpp
    # 20260915 ZJH M3-T3（图集 / 模拟运行 / 工具调整导航 O-05，学基恩士 K9）：调机态第 ② 步的面板
    图集/ImageSetPanel.h
    图集/ImageSetPanel.cpp
)
target_include_directories(quartz_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/运行画面 ${QZ_ADAPTER_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/主题 ${CMAKE_CURRENT_SOURCE_DIR}/编辑器 ${CMAKE_CURRENT_SOURCE_DIR}/节点设置 ${CMAKE_CURRENT_SOURCE_DIR}/系统页 ${CMAKE_CURRENT_SOURCE_DIR}/图像视图 ${CMAKE_CURRENT_SOURCE_DIR}/统计 ${CMAKE_CURRENT_SOURCE_DIR}/应用态 ${CMAKE_CURRENT_SOURCE_DIR}/设置导航 ${CMAKE_CURRENT_SOURCE_DIR}/布局 ${CMAKE_CURRENT_SOURCE_DIR}/主从 ${CMAKE_CURRENT_SOURCE_DIR}/工具目录 ${CMAKE_CURRENT_SOURCE_DIR}/图集 ${CMAKE_CURRENT_SOURCE_DIR}/标定页 ${CMAKE_CURRENT_SOURCE_DIR}/登录 ${CMAKE_CURRENT_SOURCE_DIR}/设备页 ${CMAKE_CURRENT_SOURCE_DIR}/装配 ${CMAKE_CURRENT_SOURCE_DIR}/工具流程 ${CMAKE_CURRENT_SOURCE_DIR}/模板制作 ${CMAKE_CURRENT_SOURCE_DIR}/精度体检 ${CMAKE_SOURCE_DIR}/src/08权限)
# 20260913 ZJH H1 P1：Qt6::OpenGLWidgets 带 QOpenGLWidget，Qt6::OpenGL 带 QOpenGLFunctions_3_3_Core /
# QOpenGLShaderProgram / QOpenGLBuffer / QOpenGLVertexArrayObject。PUBLIC：GlImageView.h 在头文件里就
# #include <QOpenGLWidget>，下游（main.cpp、bench、P3 的工位格）包含它时必须拿到同一份 include 目录
target_link_libraries(quartz_ui PUBLIC quartz_vision Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets)
# 20261028 ZJH P3-b：图标渲染用 QSvgRenderer（只在 Icons.cpp 里用，PRIVATE）；SVG 本体编进资源 :/icons/<名字>.svg。
# 静态库上的 qt_add_resources 会生成对象库并随链接传给下游（quartz、quartz_tests），资源初始化不用手写 Q_INIT_RESOURCE
target_link_libraries(quartz_ui PRIVATE Qt6::Svg)
file(GLOB QZ_ICON_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/resources/icons/*.svg)
qt_add_resources(quartz_ui "quartz_icons" PREFIX "/icons" BASE ${CMAKE_SOURCE_DIR}/resources/icons FILES ${QZ_ICON_FILES})
# 20261005 ZJH quartz_align_math（01视觉内核/对位，09 可以依赖 01）：界面用到对位数学的位姿与轴位类型（如装配向导钩子里的 align::Pose / Axis3）。
# 20261102 ZJH 第 3 刀 P3：BV 协议 / 配置 / 引擎（原 quartz_align）删除，只链数学库
target_link_libraries(quartz_ui PUBLIC quartz_align_math)
# 20261010 ZJH Q1-13：装配界面要读装配库的数据（主干清单、追踪、引擎变量、触发中枢的完成；01视觉内核/装配，09 可以依赖 01）。
# PUBLIC：AssemblyHooks.h 在头里就含 AsmTriggerHub.h / AsmTrace.h
target_link_libraries(quartz_ui PUBLIC quartz_assembly)
# 20261015 ZJH Q13a-T3：quartz_runtime（产线运行时：运行画面的启停、运行态 chip、写入权限）
target_link_libraries(quartz_ui PUBLIC quartz_runtime)
# 20260929 ZJH P5e-2：规则页要调计算规则的解析。20260930 ZJH 合 main：CalcRules 搬进 abi（quartz_abi.dll），经 quartz_vision 的 PUBLIC 链接拿到
