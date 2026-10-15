# Q10 代码摸底（多相机与随动）

> 2026-10-13，只读子代理在 `worktree-q9c-pick-place` @a8da5f5 上做（与 Q10a 起点 b711bb5 的相机 / 采集 / 对位代码相同；b711bb5 只改了装配界面与 EWMA 清零）。
> 用途：Q10a（同步采集与节拍）、Q10b（随动安装与眼在手上）、Q10c（采集序列）三段的事实底稿；各段设计在 docs/superpowers/specs/ 下另写。
> 路径以仓库根为准（原报告写的是 q9c 工作树的绝对路径，换成相对路径）。


**路径约定**：下文路径都相对仓库根，并用缩写：
- 相机 = `src/03相机/`
- 内核 = `src/01视觉内核/`
- 装配 = `内核/装配/`
- 对位 = `内核/对位/`
- 应用 = `src/10应用/`
- 测试 = `src/tests/`
- BV = `docs/reference/bettervision/`
- 端口 = `应用/AssemblerPositionPort.cpp`

## A 相机与采集

**ABI**
- 插件只导出两样：版本号和函数表。函数表只在尾部增长，宿主按 nStructSize 认版本（相机/CameraAbi.h:63-94）。
- 宿主给插件四个回调：acquireBlock / releaseBlock / onFrame / log。池空时插件必须丢帧，不许自己 malloc；acquireBlock 和 onFrame 只许单生产者串行调用（:43-61）。
- 插件宿主按品牌登记，绝不 FreeLibrary（相机/CameraPluginHost.h:23-44）。

**取帧与零拷贝**
- PluginCamera::open：填回调 → 下发 features（跳过触发键）→ 按 payloadSize 建块池（相机/PluginCamera.cpp:102-190）。
- onFrame 只做三件事：反查块、盖主机到达时刻、推 SPSC（:492-560）。
- AcquisitionWorker 每 1 ms 轮询排空 SPSC（相机/AcquisitionWorker.cpp:17-52）。
- handler 里 buildFrame 用 GenImage1Extern 引用池块（零拷贝），pKeepAlive 保活池（相机/FrameBuilder.cpp:115-144）；之后同一个 FramePtr 扇出给各工位（应用/SolutionAssembler.cpp:713-721）。
- 工位队列：4 帧、帧龄 500 ms、丢最旧（相机/FrameQueue.h:19-28）。

**假相机**
- open 不看序列号，枚举只报 FAKE-0001。
- 触发模式下 softTrigger 在调用线程上同步产帧（相机/插件/假相机/FakeCamera.cpp:123-163,280-287）。

**触发怎么配**
- 工位级：trigger.mode 取 Continuous / Hardware / Software / Comm / Io，另有边沿、延时、IO 线（内核/Station.h:14,47-56）。
- 硬触发线是相机级的 triggerLine（相机/CameraSpec.h:23）。
- 起流前按第一个消费工位的模式下发 triggerFeatureSequence（应用/SolutionAssembler.cpp:135-160,676-708）；共用一台相机的工位必须同一触发模式（:579-596）。

**多帧采集（M9 C6c）**
- 工位配 capture.steps，每步是相机即时参数加光源（内核/Station.h:35-40）。
- 一次触发后，工位线程逐步执行「控制锁内改参 → 软触发 → 等一帧」，收齐后拼成 N 通道帧组（拷一份），只跑一次流程（内核/StationRunner.cpp:623-671；应用/SolutionAssembler.cpp:1109-1126；相机/FrameBuilder.cpp:151-191）。
- 做到的程度：只用工位的第一台相机，只限软 / IO 触发，相机不许共用，不收 requestRun（应用/SolutionAssembler.cpp:277-307,597-605；内核/StationRunner.cpp:688-692）。没有跨相机同步、延时、屏障。

## B 装配引擎里怎么拍照

**流程**
- captureRole 选出同一用途的位置，交给 capturePositions。
- capturePositions 先读一次当前轴位，再调一次 snapAndSearch；所有 Mark 共用这一个轴位和同一个墙钟时刻（装配/AsmStepCore.cpp:14-62,76-133）。
- 端口这一侧：① 按工位逐个 requestRun(bFire=false) 上膛；② 按相机去重，在 for 循环里逐台 triggerCamera；③ 按 50 ms 一片等全部回复（端口:573-635,681-808）。
- triggerCamera 在全局 m_cameraCtrlMutex 内调 softTrigger（应用/SolutionAssembler.cpp:1409-1447，.h:308）。每个工位只戳 lstCameras.first()（端口:1382-1388）。

**串行还是并行，触发几次**
- 上膛和触发都是串行；各位置工位的流程在各自线程上并行。
- 每次请求里每台相机触发 1 次；开 bDropFirstFrame 时多一遍丢帧（端口:377-393），装配不开。

**节拍 / 耗时统计**
- 有：工步追踪记各节点耗时和子步（装配/AsmTrace.h:16-51）；闭环每轮的「拍对象」子步在装配/AsmToolsSteps.cpp:213-229，标定走位每步在装配/AsmToolsCalib.cpp:316-341；工位级 p50 到 max 分位数（内核/StationRunner.h:39-63）；胶囊不带时序（装配/AsmCapsule.h:19-35）。
- 没有：逐相机的「触发 → 出帧」时延统计。PosResult::nFrameTsUs 端口已经填了（端口:882），装配侧没用。

## C 像素→平台换算与标定模型

**公式**
- P = B − Z(s⊙(a−Q)) + H(u−m) [+c+e]（对位/数学/AlignPixelToPlatform.h:6-11）。
- 实现：先 shiftedBench 算 B′，再 P = B′ + H(u−m)；平台不是 XYD 或 eCam≠SepFix 一律返回 NotSupported（.cpp:16-40,86-119）。
- 这个 P 相对「拍照那一刻的旋转中心」。换到机台系是 P + s⊙a = B + s⊙Q + H(u−m)，与 a 无关（装配/AsmMachine.h:5-9）。

**CalibInfo 字段**
- H、B、m、Q、φ，另有三个没用上的相机轴字段 arrCamA / vCamAxisBench / vCamAxisPlatformBench。
- CamPlatformType 只有 SepFix / SepX / SepXY / ShareX，没有 ShareXY / ShareXYD（对位/数学/AlignTypes.h:124-131,344-364）。

**a 出现在哪（随动时这些都要改）**
- asmPixelToWorld：对象、目标各按自己的拍照轴位换算，目标再按 NoMove 规则做轴修正（装配/AsmPipeline.cpp:137-168）。
- 料的绝对坐标 = P + s⊙a（装配/AsmStepCore.cpp:315-325）。
- 机台示意按 a=0 画，假定相机固定（装配/AsmMachine.h:5-9）。
- 体检走位只认固定相机（应用/PrecisionWiring.cpp:221-224）。

**已有的随动开关**
- 枚举 AsmMount{Fixed, Follow}（装配/AsmTypes.h:48-52），挂在每个位置的 eMount 上（装配/AssemblyDef.h:28）。
- JSON 键 mount 能读写 follow（装配/AssemblyDef.cpp:259-263,289）；validate 拒绝并点名 Q10（:752-755）。
- 向导和位置表里「随动」是灰的（装配/AsmCreate.cpp:416-420；src/09界面/装配/AsmPositionTable.cpp:185-192）。

## D 标定流程

- **标定来源**：每台相机标定点优先，其次点号最小的对象位置，都没有就拒（装配/AsmCalibCore.cpp:131-157）；按基准位分组（:159-194）；走位 12 点（:256-269），相机为 ShareX 时不支持（对位/数学/AlignCalib.h:60）。
- **每步做什么**：走到位 → 等稳 → capturePositions。每台相机存 12 个像点、12 个读回轴位，求精每次 3 步，像点和轴位同样存（装配/AsmToolsCalib.cpp:316-408；装配/AsmCalibCore.h:89-105）。
- **拟合**：命令口径：Δu 对未带符号的步长，即按「Mark 随平台走」拟合（对位/数学/AlignCalib.h:76-84）。读回口径：用 s⊙(a_k − a_0) 和读回转角（装配/AsmCalibCore.cpp:309-327）。
- **存标定**：键是「相机/object|target」；标定点和料经 asmCalibRoleOf 落到这两份之一（装配/AsmCalibStore.cpp:303-309；装配/AsmCalibCore.cpp:228-254）。落盘字段：h / B / m / Q / phi / valid，加走位附带信息（装配/AsmCalibStore.cpp:68-137）。
- **眼在手上需要的数据**：像点和读回位姿已经逐步记下。但标定来源规则和拟合符号都按「Mark 随平台走」写死；没有「相机随 D 转」的项，也没有存它的字段。

## E BetterVision 资料

- **BV/02-对位算法库与标定数学.md:393-399**（ShareXY = 相机在 XY 上，ShareXYD = 相机在 XYD 机械手上）：轴走 +δ，Mark 在图里表现为 −δ；走位：XY 段 10 点 + D 段 4 点；相机在 XYD 上用 12 点并叠加方向取反；九点拟合用平台位移的相反数，B=0、φ=0；换算 P = B + O + H(u−m)，随动时 O = s⊙a（加的是轴绝对位）；ShareXYD 漏了相机随 D 转。
- **同文 :450-496**：主公式第 7 步的相机运动项 c+e。ShareX 用平台 X 读数抵消 −ΔA_x；SepX / SepXY 用矩阵 K，其中 SepX 用 K12、SepXY 用 K21 求 Y 分量，行列不一致，疑似笔误。
- **其它出处**：BV/07-配置数据模型与持久化.md:266-301：PickCamPlatformType，配置工具只开放 SepFix / ShareXY / ShareXYD；BV/notes/alignlib-03.md:67-71,187-191：O 取当前轴位；5 点版和 9 点版符号相反；BV/notes/process-vsBaseVisionAlign-04.md:337-344：ShareXY 标定只登记不计算，ShareXYD 走 _XYD 走位。
- **Quartz 已有裁定 Q9b-R1**：眼在手上并进 Q10，与随动同一套数学，要补随 D 转（docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md:16,79）。

## F MERLIC 采集序列

**在哪**
- 仓库 docs 下没有采集序列笔记。只有 docs/superpowers/research/2026-10-11-q2-survey-merlic-ui.md:5-9 记了手册来源。
- 手册原包：`E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`。E:\DevelopmentTools 下没有解压目录。
- 一份解压版 HTML 留在上次会话的临时目录：`C:\Users\XL\AppData\Local\Temp\claude\E--DevelopmentTools-Quartz\81581cc8-d674-440a-8b46-17fd2e546481\scratchpad\merlic_doc\help\manual\zh-cn\Content\Image_acquisition\Acquisition_sequences\`，共 9 页，类型说明在 types_of_acq_sequences.html，文件格式在 structure_of_sequence_files.html。

**要点**
- 基本序列：本身就是托管序列。用主参数集，每次执行从每个图像源并行各采一张。
- 托管序列：按备选参数集自动生成，只换参数集，不改采集行为。
- 自定义序列：.seq 格式的 JSON 文件，按图像源分 Lane，各 Lane 并行；Lane 内按顺序执行 AcquireImage / SetParameter / Delay / Barrier；可以从同一台相机采多张，跨相机用屏障同步；图像按唯一名字引用；改过的参数默认每次执行完回滚。

## G 仿真

- **步进场景**：AsmVirtualScene 注明「XYD 平台 + 固定相机」，相机中心 vCenterWorld 固定，worldToPixel 和 trueCalib 都不看轴位（测试/AsmTestSupport.h:101-169）；AsmScenePort 按平台当前轴位出像点（:227-259）。
- **图像级**：AsmSceneCamera.vCenter 固定（装配/AsmSceneRenderer.h:20-28）；renderAt 只移动对象 Mark（.cpp:446-475）；worldToPixel 和 trueCalib 用固定中心（:336-365）。仿真平台到位回调里重画；autoCalib 按真几何写标定（应用/AssemblyAssembler.cpp:129-167,244-256）。
- **最小改动点**：上面这两处的相机位姿，即 worldToPixel、trueCalib 和两个相机结构体。Q9 摸底已记下缺「装在法兰上的相机」（docs/superpowers/research/2026-10-12-q9-code-survey.md:17）。

## H 测试与基准

- **吞吐基准**：scripts/run_bench.ps1 包一层无头 soak，判两条：池借不到为 0、私有提交收敛；recipes/bench_*.json 四档都是 Sim 相机、连续模式，结果见 docs/架构基线-HC1.md:29-55；无头 soak 对软触发工位每秒只戳一次（应用/HeadlessRunner.cpp:325-328）。
- **装配节拍**：quartz_asm_bench（应用/评测/AsmBench.cpp，2 台相机，不经真取帧），报告 docs/reference/q1-assembly-bench.md。
- **相关用例**：测试/TestCapture.cpp:150,232,296（多帧采集）；测试/TestSolutionAssemblerAlign.cpp:158,225（共用相机戳一次；触发与重连并发）；测试/AsmImageRig.h 加 TestAsmAssembler.cpp（图像级，4 台相机）；测试/TestAsmDef.cpp:183-190,235-240（位置数 1–16、随动被拒）。
- **16 台假相机从哪起手**：现在没有任何 16 相机的方案或用例。Fake 品牌的写法照 recipes/soak_fake.json；内存闸门可用 QUARTZ_MEM_BUDGET_MB 调（应用/SolutionAssembler.h:118-125）。

## I 最容易踩的坑

1. **全局控制锁**：16 台相机的触发、改参、重连共用一把锁，端口还是逐台戳（应用/SolutionAssembler.h:308；端口:709-747），所以「同时触发」实际是串行。一台相机重连会持锁几秒，其余相机这一拍按 Offline 失败（端口:734-738；对位/引擎/IPositionPort.h:19-20）。
2. **假相机同步产帧**：触发模式下在控制锁内同步产帧（FakeCamera.cpp:280-287），用它测出的满载节拍包含串行产帧时间，不代表真机。
3. **单触发线程**：每台插件相机只许一条线程触发（相机/CameraAbi.h:49-54；应用/SolutionAssembler.h:181），并行化时不能让 IO 沿和端口同时戳同一台。
4. **帧与轴位的时间对齐**：轴位在触发前读一次，全部位置共用（装配/AsmStepCore.cpp:77-84,132）；帧时刻是到达主机的时刻，不是曝光时刻（相机/PluginCamera.cpp:526-537；内核/StationRunner.cpp:377-384）；Frame 不带位姿，加字段会动工具插件 ABI 的尺寸快照（内核/abi/ToolPluginAbi.h:20-22；测试/TestAbi.cpp:50-59）。
5. **标定键冲突**：键只认 object / target，旧版本读到新键会把整份 calib.json 判坏（装配/AsmCalibStore.cpp:181-186,230-249）。另外安装方式按位置、标定按相机，同一台相机既有固定位置又有随动位置会撞键（装配/AssemblyDef.h:28）。
6. **老方案兼容**：mount 键一直写盘（装配/AssemblyDef.cpp:289），解封后历史上写成 follow 的位置会直接生效。固定相机的假设散在 AsmPipeline、AsmMachine、PrecisionWiring 几处（见 C）。
7. **线程数**：每台相机一条 1 ms 轮询采集线程，HImage 也在这条线程上建（相机/AcquisitionWorker.cpp:19-52），16 台就是 16 条。软触发工位空闲时睡 5 ms，触发多等 0–5.5 ms（内核/StationRunner.cpp:333）。
8. **多帧采集进不了装配拍照链**：配了 capture.steps 的工位不收 requestRun（内核/StationRunner.cpp:688-692），而装配位置工位走的正是请求（应用/AssemblyAssembler.cpp:203-209）。另外步骤改参不回滚（应用/SolutionAssembler.cpp:1115），与 MERLIC 默认回滚不同。
9. **硬触发同步进不了装配拍照链**：triggerCamera 拒绝不是软 / IO 触发的相机（应用/SolutionAssembler.cpp:1435-1440）。
