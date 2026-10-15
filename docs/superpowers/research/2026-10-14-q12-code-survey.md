# Q12 性能 PoC 摸底（2026-10-14）

> 范围来源：效果原型 artifact 10-14 读不到（未找到）、桌面《机器视觉探索.md》不在，Q12「性能 PoC」按仓库里写明「归 Q12」的几处定：
> ADR 0019 §后果与 `docs/reference/q10a-capture-bench.md`「余下的」（16 台 5 MP 约 2.9 ms 尾巴：锁页内存 / 零拷贝 / 绑核归 Q12）、
> Q1 设计 §8（一条流程里两支并行跑，与 Q12 一起先测收益再定）、Q3 取舍记录 §3（模板状态每 5 s 在界面线程读全方案版本文件，网络盘再议）。
> 摸底另找到一条没人接的：Q2c 取舍 A-I8 / Q3-R6（模板页在界面线程读写大图，两次后延）。
> 已经做过、不重复的：HALCON 每工位线程预算（`docs/跨线协调-HALCON线程预算.md`）、临时内存缓存 idle（`docs/架构基线-HC4.md`）、
> 线程优先级与亲和实测不做（`docs/架构基线-HC5-线程优先级.md`）、采集门铃与工位等上膛（Q10a-R9）。
> 两份子代理报告原文在台账（Q12 收尾删），要点如下；路径相对 `src/`。

## A. 16 台同时出帧的尾巴

1. **帧到主机之后像素一次都没拷。** 假相机直接把像素写进借给它的池块（`03相机/插件/假相机/FakeCamera.cpp:112-120`）；真海康插件在 SDK 回调里 memcpy 一次进池块
   （`03相机/插件/海康/HikCamera.cpp:181`）——这一拷在「帧到主机时刻」之前（时刻在 `03相机/PluginCamera.cpp:533` 盖）。建帧零拷贝（`03相机/FrameBuilder.cpp:115-119`，
   GenImage1Extern 引用池块），一帧只建一个 Frame 扇出给各工位（`10应用/SolutionAssembler.cpp:752-761`）。基准流程的「模板」桩 delayMs 缺省 0，只读一次 `Width()`
   （`06检测工具/00模板/TemplateTool.cpp:47-87`）；显示包不含图（`01视觉内核/DisplayPack.cpp:99-100`）。**所以 640×512 帧也有 1.7–2.6 ms 尾巴——尾巴与搬像素无关。**
2. **一拍的链路与三次交接**（每台相机一条，端口等最慢那条）：
   - 插件线程 `onFrame`：取池锁反查块 → 盖时刻 → SPSC 无锁推 → 敲门铃（`PluginCamera.cpp:525-565`）。
   - **交接 1** 插件线程 → 采集线程：门铃用原子标志合并 + `invokeMethod` 排队事件（`03相机/AcquisitionWorker.cpp:39-44`），排空在 46-81；每台相机一条采集线程。
   - 采集线程：建帧 → 推各工位队列（`00工程底座/BoundedQueue.h:44-68`，QMutex + deque、锁外 wakeOne）→ 帧到达看板 note（全相机一把锁，`10应用/FrameArrivalBoard.h:23-30`）。
   - **交接 2** 采集线程 → 工位线程：工位在 `m_pQueue->pop(pFrame, 50)` 上等（`01视觉内核/StationRunner.cpp:345`）；认领 379-402 → 跑流程 504 → 显示包与统计 512-541 →
     一轮结束钩子 552 → 回复 555-560。工位循环每轮 `singleShot(0)` 回事件循环（31-34）。
   - **交接 3** 工位线程 → 端口线程：回复回调里读宽高、拷标量、加锁插表、`wakeAll`（`10应用/AssemblerPositionPort.cpp:685-714`）；端口每被叫醒一次就数一遍齐没齐
     （1068-1111，50 ms 一片），齐了之后逐位置映射结果（1145 起）。16 个回复最多叫醒端口 16 次。
3. **时间戳**全是 `foundation::nowUs()`（steady_clock，`00工程底座/Clock.h:8-11`）。基准四列在 `tests/TestIoAssembly.cpp:528-546`：尾巴 = 一拍返回时刻 − 最晚的帧时刻。
4. **块池**：一整块 `_aligned_malloc`（64 字节对齐）、init 时整块 memset 0（首次触碰已预热）、后进先出复用（`00工程底座/ByteBlockPool.cpp:31-38,54,70`）。
   5 MP Mono8 一块 5,013,504 B，每台 8 块 ≈ 40 MB，16 台 ≈ 640 MB。全仓没有 VirtualLock / SetProcessWorkingSetSize / 大页。
   帧释放在回复之后：BlockPoolRegistry 全局锁里逐池 `owns()`（O(池数)，`FrameBuilder.cpp:40-59`、`ByteBlockPool.cpp:94-99`），不在关键路径上但在尾巴窗口里抢 CPU。
5. **线程**：16 台时 16 条采集线程 + 16 条工位线程 + 端口线程 + 假相机每台 2 条（定时器线程、延时产帧线程）；全仓不设优先级 / 亲和（HC5 结论）。
   tsp_thread_num 只在工位线程设，= 逻辑核数 ÷ 工位数（16 台 = 1，`10应用/SolutionAssembler.cpp:136-140`）。
6. **假相机自己占核（我核的）**：延时产帧线程等到差 1.5 ms 后 `preciseWaitUs` 让出式自旋（`FakeCamera.cpp:76-81,300-321`）；并行软触发时每台的「触发调用 1 ms」也整段自旋
   （342-349）。16 台一起时，最后 1–2 ms 里最多 16 条自旋线程与采集 / 工位线程抢核——**真相机没有这一项**，基准量到的尾巴里可能有它。
7. **本机**：i9-12900HX，逻辑处理器 0–7 是大核（EfficiencyClass 1）、8–15 是小核（EfficiencyClass 0），无超线程（`GetLogicalProcessorInformationEx` 只读查询）；
   电源计划「平衡」。尾巴与空闲时长的关系（同是 640×512、16 台并行：曝光 2 ms 尾巴 0.97 ms、20 ms 时 2.62 ms；单台 0.12 对 0.28）指向「空闲之后的唤醒」，未实测。
8. **怎么拆**：同一只钟在每一跳打点，按「相机 × 拍」记，带上当时的逻辑处理器号（大核 / 小核、有没有迁移）；
   打点：门铃后 → 采集线程取出 → 建帧后 → 推完队列 → 工位取出 → 认领 → 流程前后 → 回复前 → 端口回调；端口凑齐、映射完。

## B. 流程内两支并行

1. **引擎纯串行**：拓扑序单线程逐节点（`01视觉内核/FlowEngine.h:89`、`FlowEngine.cpp:168,419-447`），逐个检测区内也串行（1110-1205）。现有并行只在：一个工位一条线程、
   端口让各位置工位并行定位（`AssemblerPositionPort.cpp:356`）、Q10a 触发池 / 采集序列池、HALCON 算子内部自动并行。
2. **结果表**是 4 个不加锁的 QHash（`abi/ResultTable.h:13-15,50-53`），每轮在工位线程上新建；在 abi 里，加成员要升 kAbiVersion。节点间传图是 HImage 句柄（引用计数，不拷像素）。
3. **两支并行要动的共享状态**：一轮的状态全是无锁 QHash / QSet（`FlowEngine.cpp:384-410`）；J3 与落空靠「拓扑序最后一个」（501-518）；`anyNgSoFar` 扫整表（48-57）；
   显示包依赖报告里的节点顺序（`StationRunner.cpp:507-523`）；逐个检测用 TableSwap 换表（`FlowEngine.cpp:99-106,1160`）；日志节流不加锁（`FlowEngine.h:70`）；
   **节点开始钩子写 thread_local 生产标记**（`StationRunner.cpp:491-503` → `01视觉内核/装配/AsmRuntime.cpp:20-31,177-188`，校验在 `AsmToolsSteps.cpp:79`、`AsmToolsAction.cpp:96`）；
   试跑钩子只有一个「当前节点」（`07适配层/LocalFlowRunner.cpp:360-361`）；tsp_thread_num 线程专属，分支线程要自己设并分预算；set_terminate 每线程（`00工程底座/CrashGuard.h:20-24`）。
   建议做法：每支一份 RunContext 与结果表、汇合处合并；不给 ResultTable 加锁。
4. **收益面窄**：装配主干每次触发只开一段、整条是链（`装配/AsmTrunk.cpp:127-165`）；检测向导与「插入工具」默认生成链（`09界面/.../ToolWizard.cpp:6-21`、`FlowEditController.cpp:1503-1515`）；
   位置工位门后挂 k 个卡槽 = k 个兄弟分支（`装配/AsmSlots.cpp:86-95`）。示例方案 default / grid_demo / aa_corner 各 2 支、t1_demo 最多 7 支，每支 1–2 个节点、单节点约 1 ms。
   HALCON 查找 4 线程就饱和、训练完全不并行（`docs/跨线协调-HALCON线程预算.md` §4）——工位少 + 两支都是重活时才可能有收益；对照要做「串行 tsp=N」对「两支各 tsp=N/2」。
5. **基准**：`10应用/评测/AsmBench.cpp` 绑着装配运行时与 ≤ 1000 μs 闸门，不宜直接扩成两支对比；另起目标，复用统计与输出格式，先拆成两个 FlowInstance 在常驻池上跑、
   汇合合表，量出收益上限再决定改不改引擎。另：`AsmBench.cpp:256-263` 的 `msleep(5)` 参考行已过时（运行器现在等上膛）。

## C. 界面线程上的读盘

1. **模板状态轮询**：`09界面/.../TemplateStatusPanel.cpp`（周期 :18、定时器 :53-55、刷新 :75-84）与 `AsmDashboard.cpp`（:31、:176-178、:536-545）各一个 5 s 定时器，
   在界面线程上经 `TemplateStatus.cpp:45-84` 对每条模板**整份读**版本清单（`TemplateVersions.cpp:108-134`：exists → readAll → 逐版解析）、再对模型文件 exists；没有缓存。
   文件数 = 当前方案当前品种的模板条目数；单个文件随版本数线性变大（从不删版，`TemplateVersions.h:29`）。自定义布局两块都露时每 5 s 读两遍。
2. **模板页读写大图**（Q2c A-I8、Q3-R6 两次后延）：`09界面/模板制作/TemplatePageController.cpp` 选中 / 换来源读图（`loadImage` 280-330，`ReadImage` 在 44）、
   撤回读那一版训练图（765）、存进训练文件夹写 PNG（1111）；「用当前帧训练」的候选图编 PNG 在 `TemplateCandidate.cpp:37`；节点设置写 PNG 在 `09界面/节点设置/NodeSetupController.cpp:184-193`。
   20 MP 下选一条卡 0.2–0.5 s、用当前帧训练卡 1–2 s（Q2c 取舍记录）。改异步要动「选中即有图」的同步语义，连带一批用例。

## D. 拆分（同 Q9–Q11 先例）

- **Q12a 采集尾巴与触发延迟**：先拆后改——延迟探针 + 基准分段报表；去掉基准自己的假象（假相机自旋）；候选改动做成开关 A/B，按门槛采纳；锁页内存 / 零拷贝 / 绑核按数据结项；
  AsmBench 刷新与节点数扫描。
- **Q12b 流程内两支并行**：另起基准量收益上限（串行 tsp=N 对两支各 tsp=N/2，1 / 4 / 16 工位负载），按数据裁定做不做引擎改动。
- **Q12c 界面线程卸载**：模板状态轮询挪出界面线程 + 按修改时间缓存；模板页 / 节点设置的读写大图改后台。
