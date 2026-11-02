find_package(doctest CONFIG REQUIRED)
# 20260905 ZJH S2-b Task 3：TestAlarmBridge.cpp 用 QSignalSpy 验证跨线程投递；顶层 CMakeLists.txt 只找了
# Core/Gui/Widgets（quartz.exe 本身用不到 Test 模块），Test 组件只有测试目标需要，单独在这里找，
# 不逼主程序也背上这个依赖。Qt6 的 find_package 允许对同一个包分次要不同组件，两次调用会合并
find_package(Qt6 REQUIRED COMPONENTS Test)
# 20260913 ZJH M4-P1：Qt6::Network 也要在**本目录**再找一次。
# quartz_comm 已经 PUBLIC 链了它，所以编译与链接本来就通；但下面拷 DLL 用的
# $<TARGET_FILE:Qt6::Network> 是裸生成表达式，它要求这个**导入目标在本目录作用域可见**，
# 而 find_package 建的导入目标默认只在调用它的那个目录及其子目录里可见，不随
# target_link_libraries 的 PUBLIC 传递。少了这一行，配置期就报「Error evaluating
# generator expression: $<TARGET_FILE:Qt6::Network>」——踩过一次
find_package(Qt6 REQUIRED COMPONENTS Network)
# 20260913 ZJH M4 串口切片：Qt6::SerialPort 同理要在**本目录**再找一次——
# 导入目标是目录作用域的，不随 PUBLIC 链接传递，下面拷 DLL 的裸生成表达式需要它可见
find_package(Qt6 REQUIRED COMPONENTS SerialPort)
# 20260927 ZJH ① 结果落库：Qt6::Sql 同理在本目录再找一次（下面拷 DLL 与 sqldrivers 插件的裸生成表达式要它可见）。
# 系统 Qt 里 Qt6Sql 与 qsqlite 都现成（摸底已核实），不引入 vcpkg 新包
find_package(Qt6 REQUIRED COMPONENTS Sql)

add_executable(quartz_tests
    TestMain.cpp
    TestSmoke.cpp
    TestClockPaths.cpp
    TestSpscRingQueue.cpp
    TestBoundedQueue.cpp
    # 20260913 ZJH HC1-T1：延迟分桶直方图。四种分布（均匀/对数正态/双峰/长尾）与离线排序逐一比对——
    # 产线延迟是双峰加长尾，这正是不用 P² 估计而用分桶的理由（HC1 设计 §3.1）
    TestLatencyHistogram.cpp
    # 20260913 ZJH HC3-T1：落盘出口的通用件。五条判据各照住一条**与显示出口相反**的语义——
    # 不阻塞提交方、队列满**拒绝最新**（不是丢最旧：落盘每条都是证据）、写失败计数可见、
    # 停机**排空**（不是丢掉）、以及两种溢出策略的对照（丢最晚 vs 丢最早）
    TestAsyncSink.cpp
    # 20260913 ZJH HC3-T2：异步存图。四条判据——写盘不在提交线程上、**持住源帧直到写完**
    # （与显示出口相反）、配额滚动删除按时间从旧到新且留 10% 余量、坏路径与坏格式计数可见
    # 20260927 ZJH ① P0：配额判据迁往清盘线程；加四种格式的实际扩展名、JPEG 质量、写完回报与在途令牌、20 MP 基准（缺省跳过）
    TestImageWriter.cpp
    # 20260927 ZJH ① P1：机器级落盘配置（缺省 / 坏文件 / 钳位 / 按工位覆盖 / 往返 / 数据根 / 摘要）与出口纯函数
    # （五种模式、抽样名额、工位目录名、路径形状、清盘认名）
    TestStorageConfig.cpp
    TestPersistPolicy.cpp
    # 20260927 ZJH ① P2：写库（插行读回、空闲即提交、图状态回报、修剪与暂停、新版本库不写、增量回收 + WAL、驱动部署）
    TestRecordStore.cpp
    # 20260927 ZJH ① P3：清盘（保留天数 / 容量 / 剩余的删除顺序、闸门回差、只删自己的文件、不钻联接点、占用与新文件、时钟前跳）
    TestDiskJanitor.cpp
    # 20261031 ZJH 审核 P3e 复核：00工程底座 TreeNoFollow（不钻联接点的删目录树）替换 removeRecursively 不丢语义（只读文件照删）
    TestTreeNoFollow.cpp
    # 20260927 ZJH ① P4：落盘出口整条链（真写图 + 真写库 + 真清盘：NG 存 OK 不存、来源分流、在途上限、闸门、数据根独占、清盘回报）
    TestPersistService.cpp
    # 20260927 ZJH ① P5：记录导出 CSV 与底栏「存图」格（纯函数）
    TestRecordExport.cpp
    TestPersistFooter.cpp
    # 20260913 ZJH HC4-T1：帧持有者账。五条判据——与 HC1 的账逐字一致、清单完备性
    # （漏登记一项会被抓到）、无头时界面那几项消失、落盘出口的份额恰好是 容量+1
    # （那正是 HC3 开的洞）、配不够时报告说得出差多少
    TestFramePoolPlan.cpp
    # 20260913 ZJH HC4-T2：HALCON 临时内存缓存策略。判据刻意**不测性能**——三档吞吐区间
    # 完全重叠，写成断言只会得到随机红灯；钉的是「真的设进了 HALCON」（从 HALCON 读回来，
    # 不是读自己的副本）、缺省 Idle 且环境变量可覆盖、以及策略名进得了日志
    TestHalconMemCache.cpp
    # 20260913 ZJH HC6-T1：件号汇总。七条判据，其中最要紧的是「缺席工位缺省判不合格」
    # （架构文档 §16-4 挂了很久的待裁定项）与「并发喂同一件，判定恰好出一次」——
    # 多出一次 = PLC 收到两个互相矛盾的信号，少出一次 = 那一件永远没有结论。
    # 超时全部靠 tick() 喂时间，用例是确定性的，不睡一秒
    TestPartAggregator.cpp
    TestGridTiles.cpp         # 20261026 ZJH P2-e2：生产网格的格子规划（多相机工位每台一格、记录拆给几格、显示出口逐台缩图）
    TestLineVerdict.cpp       # 20261026 ZJH P2-e1：单机整线判定（按件号 / 按计数、NG 点名、缺席超时、晚到丢弃、参与工位、整线条那一句）
    # 20260913 ZJH HC6-T2：链路帧格式。格式文档已定死，这八条照的是**健壮性**——
    # CRC-32 与公开向量对得上（互通性全押在这一条）、逐字节喂能拼回、垃圾后能重对齐、
    # 坏 CRC 不毁链路、长度被污染时分配前就拒、版本不认识时精确跳过而流仍对齐
    TestLinkFrame.cpp
    # 20260913 ZJH HC6-T3：消息集。有决策含量的是**握手**——三个版本任一不同即拒、
    # 口令不对即拒**且报文里绝不出现口令本身**、推方案前比对插件清单缺算子就拒推；
    # 外加「多出来的字段要被忽略」（滚动升级的前提）与「坏 JSON 给原因不崩」
    TestLinkMessage.cpp
    # 20260913 ZJH HC6-T4：主从会话。八条判据里最要紧的是**握手没过就不许发业务消息**
    # （接错机器时把别条线的方案推过去，那台机会照着跑）、版本/口令不符要**主动断开**
    # 而不是挂在半握手（挂着的话现场看到的是「连上了但什么都不动」），以及退避 100→5000 封顶、
    # 重连成功后归位。全部靠 poll(nNowUs) 喂时间 + 传输替身，确定性、不占端口
    # 20260913 ZJH HC6：链路的传输替身，与 FakePlc 同款定位——一处写好，碰链路的用例共用
    FakeLinkTransport.h
    TestLinkSession.cpp
    # 20260913 ZJH HC6-T5：工位执行器。九条判据里压舱的是 ⑨「同一段主机侧代码驱动本地与
    # 远程两者」——那是「单机是主从的特例」的可执行形式；以及 ①「触发带的件号要跟着结果回来」，
    # 没有它主机没法把结果与触发对上，按件号汇总整套落空
    TestStationExecutor.cpp
    # 20260913 ZJH HC6-T6：从机代理。十条判据里压舱的是失联缓冲三条——它们决定「网断过一段
    # 之后主机手里的数据是全的还是有洞的，以及主机知不知道有洞」
    TestSlaveAgent.cpp
    # 20260913 ZJH HC6-T7：时钟偏移估计。九条里有一条是**钉住已知局限**——非对称延迟
    # 这个方法测不出来，去程 10 ms 回程 0 ms 会让估计偏 5 ms。写成用例是为了不让后来者
    # 把它当 bug 去「修」
    TestTimeSync.cpp
    # 20260914 ZJH HC7-T1：方案里的 link 段。压舱的两条是「没有 link 段就是单机」
    # （既有方案行为不许变）与「role 写错要报错而不是静默回落」（整台机的身份错了，
    # 而界面上看不出异常）
    TestLinkConfig.cpp
    # 20260914 ZJH HC7-T2：链路线程。**必须用真 socket**——这个类存在的全部理由就是
    # 「托管一个有线程亲和的 socket」，拿替身测等于把要钉的那件事绕开了。
    # 压舱的是 ①（传输在工作线程上造）与 ③（别的线程 send 要入队代发）——后者正是
    # HC6 里「onRecord 直接写 socket」那个跨线程缺陷的正解
    TestLinkWorker.cpp
    # 20260914 ZJH HC7-T3/T4/T5：主从接线与**整条栈的收口判据**。⑤ 在同一个进程里起一主一从、
    # 走真 loopback TCP：主机触发 → 从机跑真流程 → 结果回传 → 件号汇总出全线判定。
    # 前面每一块都单独证明过自己，这一条证明它们接起来能跑
    TestLinkAssembler.cpp
    # 20260914 ZJH HC8-T1：线级件号源。压舱的两条是「跳变要算漏件并报」（漏了而没人知道，
    # 等于给一批没检过的件盖合格章）与「倒退要照常出件」（复位/换班清零/回绕都会让它变小，
    # 当错误丢掉的话现场看到的是「按了复位反而全停」）
    TestPlcPartSource.cpp
    # 20260914 ZJH HC9：件号发号器。压舱的是「没对齐过就发 0」——瞎猜一个起点的话，
    # 猜出来的号与主机对不上，而汇总会把对不上的号当成另一件，全线判定就全是「缺席」
    TestPartSequencer.cpp
    # 20260913 ZJH HC6-T8：生产传输绑定。整条主从链路上**唯一必须用真 socket 测**的一块——
    # 它存在的意义就是「接真 socket」，用替身测等于什么都没测。压舱的判据是
    # 「这一拍没数据要返回 true 而不是 false」：照搬底层的 false，会话每拍都以为断线
    TestCommLinkTransport.cpp
    # 20260913 ZJH HC2-T1：显示出口的降采样内核。三条核心判据——选级口径（选过头=欠采样，
    # 量测界面上等于抹掉一行缺陷）、逐级减半（设计 §2 实测：一次大倍率 weighted 反而更贵）、
    # **产出不引用源图内存**（源帧即相机池块，产出后必须能立刻归还，共享就是悬垂读）
    TestImageReducer.cpp
    # 20260913 ZJH HC2-T2：显示出口的工作线程。四条核心判据——每工位一槽覆盖即丢（给显示排队
    # 排出来的都是过时画面，且每条钉一块池块）、**产出后源帧被放掉**（不放掉就只是把活挪了个线程）、
    # 降采样确实不在调用线程上、以及关着/没帧/失败三条路都原样放行绝不吞帧
    TestDisplayWorker.cpp
    # 20260913 ZJH HC2-T3：显示出口的**收益证明**。判据不是「更快」（总 CPU 差不多，活没变少
    # 只是换了条线程），而是「**界面线程占用降一个数量级**」——那才是界面卡不卡的决定因素；
    # 外加「源帧被放掉」。实测 6 帧 12 MP：27584 us → 325 us
    TestDisplayOutletGain.cpp
    # 20260913 ZJH HC1-T2：进程内存与系统物理内存查询。判据是「分配 200 MB 后私有提交真的涨了」，
    # 而不是「函数返回了非零」——后者连把 KB 当字节这种单位错都抓不住
    TestProcMemory.cpp
    # 20260913 ZJH HC1-T4：池块公式与装配期内存闸门。三条公式判据里有一条**故意钉住旧公式不够用**——
    # 它是回归护栏，将来谁把公式改回 base+2N+2，那条会立刻炸（U1-c 延后项 M-8）
    TestPoolBudget.cpp
    TestObjectPool.cpp
    TestByteBlockPool.cpp
    TestLogger.cpp
    TestWatchdog.cpp
    TestWorkerHost.cpp
    TestCrashGuard.cpp
    TestAbi.cpp
    TestParamSet.cpp
    TestResultTable.cpp
    TestPluginHost.cpp
    TestFlow.cpp
    # 20261011 ZJH Q2d-T1：条件的默认支（边上的 branch 与格式版本）
    TestFlowBranch.cpp
    # 20261011 ZJH Q2d-T2：默认支的引擎语义（放行 / 关门集合、拆门支配点、落空）
    TestCondElse.cpp
    # 20261011 ZJH Q2d-T4：默认支在边结构的副本里不丢（审计、试跑拓扑键、主从指纹、剪贴板、撤销）
    TestEdgeBranchCopies.cpp
    # 20261011 ZJH Q2d-T7：内置工具「触发工位」（两个真工位、方案检查、试跑只记录）
    TestStationTrigger.cpp
    # 20261011 ZJH Q2d-T9：群组的数据规则与草稿编辑
    TestFlowGroups.cpp
    TestFlowEngine.cpp
    TestDisplayPack.cpp
    # 20260927 ZJH ④：应用流程审计的逐项差异
    TestFlowDiff.cpp
    # 20260927 ZJH ④ 条件跳过：条件算子本体与引擎语义（不适用集合 / 汇合 / 基准 / J3 / 落空 / 单跑）
    TestCondition.cpp
    TestCalc.cpp              # 20260929 ZJH P5b：「计算」节点（规则求值判上下限、真假规则、Warn、不适用、配置错 / 数据问题、固定槽）
    TestCondSkip.cpp
    TestStationRunner.cpp
    TestStationRunnerRequest.cpp   # 20261005 ZJH BV 对位 P1-4A：按请求跑一轮（配对、陈帧、临时参数、超时、取消、停机）
    TestSourceCameraEdit.cpp  # 20261026 ZJH P2-c3：图像源页就地改相机的写口（假钩子：方案没这台 / 没接相机拒、没会话不登记、读不回按方案原值撤、没变不压）
    TestStationMultiCam.cpp   # 20261026 ZJH P2-c1：多相机检测工位（图像源按相机挑帧、工位凑组、陈帧与不齐点名、软触发戳全部相机）
    TestSolution.cpp
    TestHc13AtomicSave.cpp    # 20261021 ZJH HC13-P1：方案 / 配方 / 流程原子写、留 .bak、读坏了退 .bak
    TestLegacyLocate.cpp      # 20261102 ZJH 第 3 刀 P1：老方案 BV 粗定位节点打开时换形状匹配
    TestHc13Lifecycle.cpp     # 20261021 ZJH HC13-P2：停线 / 装配的慢等待离开界面线程、工位先全部喊停
    TestHc13Missed.cpp        # 20261021 ZJH HC13-P3：硬触发工位丢帧 → 漏检记录与报警
    TestHc13AlarmJournal.cpp  # 20261021 ZJH HC13-P5：报警台账落盘、开机恢复未确认的、确认记审计
    TestHc13Logging.cpp       # 20261021 ZJH HC13-P5：日志级别可配、按天滚、归档保留
    TestHc13Csv.cpp           # 20261021 ZJH HC13-P5：CSV 防公式注入（记录导出与存结果插件同一口径）
    TestUiP1.cpp              # 20261022 ZJH 界面 P1：样式表不写字号、选择器不用裸类名、报警徽标与右栏页签的纯逻辑
    TestTemplatePlugin.cpp
    TestColorRecognize.cpp
    TestDataHistory.cpp
    TestFitPoints.cpp
    TestBvRoughLocate.cpp
    TestBvFineLocate.cpp           # 20261007 ZJH BV 对位 P2-4a：粗定位节点的卡尺精定位段（102 / 103 / 104 / 105 / 302）
    TestBvImageTransfer.cpp        # 20261007 ZJH BV 对位 P2-4b：位置级取图变换（旋转 / 镜像 / Bayer / 形态学）与端到端标定对位
    TestTrendEdge.cpp
    TestDlSegment.cpp
    TestDlAnomaly.cpp
    TestDlClassify.cpp
    TestImageSource.cpp
    # 20260919 ZJH 8 位灰度 BMP 快路径：判据是与 read_image 逐像素一致 + 各种变体悄悄回退（用户 09-19「压到 ms 级」）
    TestFastBmpRead.cpp
    TestJudge.cpp
    TestShapeMatch.cpp
    TestShapeMatchGenericApi.cpp
    TestShapeMatchMask.cpp
    TestShapeMatchMulti.cpp
    TestShapeMatchTexture.cpp
    TestRegionEdit.cpp
    # 20260908 ZJH SM Task 10：评测纯逻辑——配置解析/合成真值/CSV 与汇总报告
    TestEvalCore.cpp
    # 20260908 ZJH SM Task 11：评测端到端——经典/通用引擎跑合成用例，检出率与误检门槛
    TestEvalRunner.cpp
    # 20260909 ZJH T2 P1：基准系点变换口径判定——两条独立判据（AffineTransContourXld 落点、旋转 180° 的地面真值）
    TestBaseTransform.cpp
    # 20260913 ZJH M5 P1：标定模型承载。六组判据各照住一个设计选择——坐标口径（X∥col / Y∥row）、
    # 九点仿射对**未参与解算**的新点仍精确、**投影优于仿射的对照**（换成弱模型必须明显更差）、
    # 各向异性下长度依方向而变、标定板模式的非线性**存在证明**（精确映射与一阶近似必须拉开距离）、
    # load(save()) 恒等与「装载失败不留半套模型」
    TestCalibTable.cpp
    # 20260913 ZJH M5 P2：标定求解器，**真图**用例（HALCON 自带的 calib_distorted 畸变图 + caltab_100mm 板）。
    # 核心是第三组「同一批观测上畸变模型显著优于仿射」的对照——绝对残差看不出模型有没有生效，
    # 只有与弱模型摆在一起比才看得出；另有一组把起始内参排布与 MVTec 例程的实参逐位钉死
    TestCalibSolver.cpp
    # 20260913 ZJH M5-T2 Q1：标定质量评估。四组判据都照「会算错却看不出来」的地方——
    # σ 表与参数表**一一对上**（拿 MVTec 例程硬编码的下标当地面真值，等于让它独立验一遍槽位表）、
    # 姿态越多焦距不确定度越小（取错列时这条单调性会先塌）、覆盖度用凸包随姿态数上升、
    # 样本不足时必须给得出**可执行**的建议而不只是一个红灯
    TestCalibQuality.cpp
    # 20260913 ZJH M5-T2 Q2：留出法校验与实物校验。全文件只为证明一句话——**重投影误差不是精度**。
    # 核心判据「留出误差 > 拟合残差」是必然成立的，而这正是要点：既然必然，就说明拿拟合残差
    # 报给客户是不诚实的。另有除式/多项式的留出对照（过拟合的最终判据）与实物校验的符号约定
    TestCalibHoldout.cpp
    # 20260913 ZJH M5-T2 Q3：采点会话。核心用例只有一条——九个点里把第 4 个的机械坐标「输错一位」，
    # 会话必须**点名第 4 个点**。光看「谁的残差最大」不可靠：坏点会把最小二乘整体拖歪、拟合朝它让步，
    # 最大残差未必落在真凶身上；留一法（逐个拿掉重解看改善多少）才指得准。
    # 另守「不冤枉好人」——动不动点名好点的诊断，现场用两次就再也不看了
    TestCalibPointSession.cpp
    # 20260913 ZJH M5-T2 Q4：DataMatrix 编码棋盘格检测，**真板实拍图**（tests_data/calib/）。
    # 第一条就是 find_data_code_2d 的 stop_after_result_num 坑的回归护栏——默认 1，找到一个就收工，
    # 不设它回来的是 1 个且换套参数回来的还是不同的那一个，看着像检测不稳定
    TestCalibCodedBoard.cpp
    # 20260913 ZJH M5-T2 Q5：编码棋盘格 → HALCON 自定义标定物 → 标定，整条链。
    # 核心判据是「量一段已知长度」——板上相距 10 格就是 10.000 mm，这个真值来自板的制造、
    # 不来自标定，所以它是唯一能证明全局点表与逐图观测的下标没错位的判据
    TestCalibCodedSolve.cpp
    # 20260913 ZJH M5-T3：像素转物理节点。核心两条都是「精确档确实精确」的存在证明——
    # 带畸变的标定下两点距离必须等于「两端各自映到世界再求距离」而**不等于**「像素距离 × 标称比例」；
    # 各向异性下圆直径取两条对径弦的平均而非「半径 × 比例」。另有一条守产品决定：
    # 没有标定报 ConfigError，绝不退化成 1 mm/px（那会给出量纲对、数值全错的读数）
    TestPixelToPhysical.cpp
    # 20260913 ZJH A4-T2/T3：SIMD 三档运行时分发。守两条不变量——生效档位绝不高于探测档位
    # （高于就意味着会在不支持的机器上执行宽指令），以及三档内核结果**逐位**相等（整数累加，不给容差）
    TestSimdDispatch.cpp
    # 20260912 ZJH A2-T1：亚像素精度评测台。真值由 SyntheticEdge.h 解析渲染（阶跃 + 高斯 PSF + 像元面积积分）
    # 精确给出，不靠另一套算法反推；系统偏差与重复性分开判，门槛留实测值 1.5–3 倍余量并各自注了实测数
    TestSubpixelAccuracy.cpp
    TestCaliper.cpp
    TestFindCircle.cpp
    # 20261012 ZJH Q5 easyTouch 取样与一键调优：合成图上的算法用例（光标处候选、极性、阈值、原因）与
    # 合同用例（装真插件，把建议写进卡尺 / 找圆 / 拟合直线跑，量到的与真值对得上；键名一致性也在这里钉住）
    TestTouchSample.cpp
    TestRoiBase.cpp           # 20261026 ZJH P2-d1：按形状换算 ROI（rect2 / circle 往返、rect1 摆成转框、画正框按外接写）
    TestTouchContract.cpp
    TestTouchObjects.cpp
    TestTouchReaders.cpp
    TestTouchColor.cpp
    TestRectifyCalib.cpp
    # 20261012 ZJH Q6 精度体检：九步目录与适用性、阈值、报告；金样指标与比对、3σ、拟合圆、步进线性度（纯逻辑与合成图）
    TestPrecisionCheck.cpp
    # 20261012 ZJH Q6-T6 精度体检作业：假钩子 + 假平台（真旋转中心、当量误差、间隙、到位抖动已知）跑各步，含中止与走位失败回起点
    TestPrecisionJob.cpp
    # 20261012 ZJH Q6-T7 精度体检接线：接图像级装配场景真走第 2 / 4 / 7 / 8 步（符号约定的端到端证据），重装时体检先停
    TestPrecisionWiring.cpp
    # 20260913 ZJH M6b：找椭圆/找矩形/找顶点（A-11）。三条核心判据各自照住一个设计选择——
    # 椭圆的圆度比（平均直径分不开的两个零件，只有它判得出 5% 椭圆度）、
    # 矩形的整体拟合（缺一个角边长几乎不动）、顶点的有向夹角（120° 与 60° 必须分得开，
    # 按无向直线夹角算会把它们折成同一个数）
    TestFindEllipse.cpp
    TestFindRect.cpp
    TestFindCorner.cpp
    TestBlob.cpp
    # 20260913 ZJH M6c：轮廓缺陷（A-17）。核心判据是「稳健拟合 vs 非稳健拟合」的对照——
    # 同一个已知深度的缺口，稳健拟合量到真值、非稳健拟合被缺口拽偏而低报。只测"量到了 6.0"
    # 说明不了拟合是稳健的（非稳健在小缺口上也接近对），必须两者摆在一起比
    TestContourDefect.cpp
    # 20260913 ZJH M6c：差分比对（A-22）。核心判据是**两条缺一不可**——训练后既要容忍正常波动
    # （同分布的新 OK 图零差异）又要检出已知缺陷。只测后者的话，一个把所有波动都报出来的实现
    # 也能通过。另有两条 ConfigError（没训练过、图幅不符）与对位的分辨力自证
    TestVariationCompare.cpp
    TestGray.cpp
    # 20260929 ZJH 16 位图守护：注册表里每个吃图的算子跑 8 位 / 16 位各一遍，16 位不能比 8 位更糟（不许漏出 HALCON 原话 Failed）
    TestUint2Guard.cpp
    # 20261029 ZJH 审核 P3b1：出图节点失败早退不留上一轮的输出图（按类型名逐个跑）+ 出图节点名单齐全
    TestStaleOutputImage.cpp
    TestImageQuality.cpp
    TestParamCorrectionLog.cpp
    TestSurfaceTexture.cpp
    TestScratchLines.cpp
    TestNccMatch.cpp
    TestDeformableMatch.cpp
    # 20261029 ZJH 全仓审核 P3a：三个匹配节点输出的 row/col 是不是参考点的实际像素位置（超采样渲染器给口径无关的真值，
    # 0 / 90 / 180° 与任意角；含「形状匹配 → 位置修正 → 卡尺」链路）
    TestMatchPointPixel.cpp
    # 20260918 ZJH P3：二值化。核心判据是「四种阈值方式都数出同一块手算面积」——
    # 大津法与动态阈值走的是完全不同的代码路径，只测其中一档拦不住另一档没接通；
    # 另有一条「结果必须是真二值图」用直方图核对（只判 min/max 的话 0/128/255 三档也能蒙混过关）
    TestBinarize.cpp
    # 20260918 ZJH P3：图像运算。核心判据是五种运算的结果灰度**逐条手算对得上**（常数图让结果可预测），
    # 其中相乘那条专照 1/255 的掩模语义——少了它 180×255 会饱和成全白、灰度全丢
    TestImageMath.cpp
    # 20260918 ZJH P3：图像变换。核心判据是「旋转 180° 把像素精确搬到对角」——这条与旋转方向的
    # 正负号约定无关，钉死的是「绕图像中心、角度单位是度」；四点透视那条判「梯形被拉得铺满输出图」，
    # 那是唯一能照出源点与目标点写反的判据（写反了只剩一片黑，而且不报任何错）
    TestImageTransform.cpp
    # 20260918 ZJH P3：边缘图。看着最平淡的「常数图一条边都没有」其实是全组最硬的一条——
    # 实现要是把原图当幅值图交出去，一张全 180 的图会整幅超阈值、边缘占比顶到 1；
    # 另有一条「Canny 的边比 Sobel 细」，两档实现接反了立刻翻
    TestEdgeImage.cpp
    TestPhotometric.cpp
    TestEdof.cpp
    TestDeblur.cpp
    # 20260918 ZJH P3：颜色提取。核心判据是「半红半蓝的图上两次各选一半、合起来正好铺满」——
    # 它同时照出「忘了把通道转 real」那个坑：byte 图上负差被截断，两边都会选中太多、和超过 1.0
    TestColorExtract.cpp
    TestFitLine.cpp
    TestGeoCalc.cpp
    # 20260913 ZJH M2-T1：位置修正。四组判据——像素口径（基准把参考点精确映到当前点，含 180° 姿态）、
    # 三种来源与判定、端到端（图旋转后下游卡尺 ROI 跟随，含不接基准的分辨力自证）、参数校验与错误路径
    TestFixture.cpp
    # 20260913 ZJH M6a：预处理五段流水。重点两条——帧平均按约 √N 压低噪声（自研 SIMD 内核的生产消费者）、
    # 各段与直接调 HALCON 的结果逐字节相同（挡参数传错，尤其中值的边长→半径换算与形态学的 (高,宽) 参数序）
    TestPreprocess.cpp
    # 20260913 ZJH M6a：几何校正。核心判据是计划写明的「圆环展开后卡尺量宽」——展开图上量到的壁厚
    # 必须等于「真实壁厚 × 径向放大倍数」，并用改放大倍数的对照证明这条不是巧合
    TestRectify.cpp
    # 20260913 ZJH M6b：卡尺阵列。核心判据是「同心环与偏心环的均值几乎分不开（20.00 vs 20.10）、
    # 只有极差分得开（≈0 vs ≈10）」——那正是本节点相对单卡尺的全部价值；另有一条专照单边找位的
    # 符号（量测方向 (−sinφ,cosφ) 的行分量取负，φ=0 时看不出来，必须用带角度的卡尺照）
    TestCaliperArray.cpp
    TestBarCode.cpp
    TestDataCode.cpp
    TestOcr.cpp
    # 20260930 ZJH P8b：OCR 的字模比对（OCV）——合成字示教、挪位合格、断笔糊墨少字不合格、落盘重载、位深
    TestOcv.cpp
    # 20260906 ZJH T1 终审修复波 F（延后项 ⑤ 落地）：参数不变量回归，守 Ruling 18 两级 validate 钳制的坑
    # 与 Enum 默认值不在表内会让算子加载即失败——遍历全部已登记算子的 paramSpecs()，不针对单个算子
    TestParamSpecInvariants.cpp
    TestSimCamera.cpp
    TestCameraAbi.cpp
    TestCameraPluginHost.cpp
    TestCameraSpec.cpp
    TestPluginCamera.cpp
    TestAcquisitionWorker.cpp
    TestCameraSupervisor.cpp
    TestHikCamera.cpp
    TestHeadless.cpp
    TestSignalBridge.cpp
    # 20260914 ZJH 预览帧桥。只有一条行为要守但很要紧：被覆盖的那一帧**当场释放**（用 use_count 断言，
    # 不是断言"取到的是最后一帧"——后者在"队列但只取队尾"的实现下照样通过，而那种实现仍会把帧池块攒光）
    TestPreviewBridge.cpp
    TestDisplayThrottle.cpp
    TestViewGeometry.cpp
    # 20260913 ZJH H1 P1：瓦片金字塔。照的是"会算错却看不出来"的四处——层尺寸的 ceil、选层取两轴较小者
    # （取较大者=欠采样，量测界面上等于抹掉一行缺陷）、可视矩形正好压在瓦片边界时不多取一排、
    # 以及按 HALCON 真实行间距取像素（像素级比对是唯一照得出偏移错的判据）。GL 那一半靠 bench 与 GUI 冒烟
    TestTileGrid.cpp
    # 20260913 ZJH H2 P1：SPC 纯函数。全部精确期望值——SPC 的常数（d₂/A₂/D₄）写错时
    # "自洽往返"式的判据照不出来，只有手算值能照出
    TestSpcMath.cpp
    # 20260913 ZJH H2 P1：SPC 存储。三条最要紧的判据——每件都进（钉住接入点选择）、
    # 基线冻结后限线逐位不变、规格一变即重置
    TestSpcStore.cpp
    TestSpcGroups.cpp   # 20260928 ZJH ⑤b P7b：SPC 面板两级选择与各穴对比
    TestSolutionAssembler.cpp
    TestSolutionAssemblerAlign.cpp   # 20261005 ZJH BV 对位 P1-4A：临时改相机参数、控制锁内软触发、拆工位钩子
    TestRuntimeStats.cpp
    TestTriggerWiring.cpp
    TestDeviceConfig.cpp   # 20260929 ZJH M9 C4：设备窗口的数据层（工位触发边沿 / 延时、方案写回、绑定校验）
    TestDeviceModels.cpp   # 20260929 ZJH M9 C4b：设备窗口的两块纯逻辑（参数表模型、工位绑定模型）
    TestHalconAcqCamera.cpp   # 20260929 ZJH M9 C5：通用 GenICam 相机（HALCON 文件接口全链）
    TestIoDevice.cpp          # 20260929 ZJH M9 C6a：IO / 光源设备插件（宿主、包装类、假插件回环）
    TestIoAssembly.cpp        # 20260929 ZJH M9 C6b：塔灯；装配层接 IO（沿触发工位、结果脉冲、塔灯随起停与报警）
    TestMotionDevice.cpp      # 20261014 ZJH Q11b-T1 / T2：运动插件宿主、设备包装、假运动插件、方案 motion 段与装配器开设备
    TestAsmPluginMotion.cpp   # 20261014 ZJH Q11b-T3：运动插件实轴驱动（进程内可编排的假函数表）
    TestAsmPluginAssembly.cpp # 20261014 ZJH Q11b-T3：运动插件的组合根（假插件 DLL 端到端、点名、跨工位轴独占）
    TestDeviceMotionHooks.cpp # 20261014 ZJH Q11b-T5：设备窗口运动页的钩子（快照、点动经借用、忙时拒并点名、超时 / 故障中止、停止中止动作、复位、审计）
    TestCommPage.cpp          # 20261020 ZJH Q15b-P1：通讯页的纯模型（状态、访问等级、分组、编辑器值、消息条、能不能、改动摘要打码、内置条目）
    TestDeviceCommHooks.cpp   # 20261020 ZJH Q15b-P1：通讯页的钩子（真宿主 + 假通讯插件：添加取缺省并存盘、改参数、启停与开机启动、删除、审计打码）
    TestCommUndo.cpp          # 20261025 ZJH P2-b3b：通讯插件实例的撤 / 重做（假钩子：改 / 加 / 删各自撤回重做、别处改过就拒、原来在跑的加回再起）
    TestAsmVarsUndo.cpp       # 20261025 ZJH P2-b5c：引擎变量与装配标定的撤销步（真运行时 + 临时目录：只换回那一段、换了品种拒、标定文件换回并重读）
    TestCommPluginKit.cpp     # 20261020 ZJH Q15c-P1 / P2：通讯插件工具头（JSON 读写、查询循环、实例配置）与 TCP 文本协议纯逻辑（命令、应答、模板、校验）
    TestShippedCommPlugins.cpp   # 20261020 ZJH Q15c-P1 / P2：出厂通讯插件端到端（真宿主 + 假产线 + plugins/comm 的真 DLL；事件记录、TCP 文本服务端 / 客户端）
    TestMqttCodec.cpp         # 20261020 ZJH Q15d-P1 / P2：MQTT 3.1.1 编解码（标准字节）、jsonDump、MQTT 插件纯逻辑（动作、状态 / 配方 / 结果 / 错误载荷、校验）
    TestRestHttp.cpp          # 20261020 ZJH Q15e-P1：REST 插件的 HTTP/1.1 编解码（请求拆包、上限、百分号解码、应答字节）
    TestRestApi.cpp           # 20261020 ZJH Q15e-P2：REST 插件纯逻辑（内存数据库、分页、事件 → 库、各端点 JSON、动作校验）
    TestRestPlugin.cpp        # 20261020 ZJH Q15e-P3：REST 插件端到端（用例当 HTTP 客户端：状态 / 动作 / 作业 / 结果 / 错误、管线化、上限）
    TestMqttPlugin.cpp        # 20261020 ZJH Q15d-P2：MQTT 插件端到端（用例当 broker：连接订阅、retained、动作 QoS 1 / 2、结果与错误、重连、拒绝、只监视、配方表变了）
    TestSaveResultsCsv.cpp    # 20261020 ZJH Q15f-P2：存结果插件纯逻辑（参数、校验、环境变量、三种文件名、照 MERLIC 的表头与行）
    TestSaveResultsPlugin.cpp # 20261020 ZJH Q15f-P3：存结果插件端到端（真宿主 + 假产线 + 真 DLL、临时目录：开关文件、另开、按日追加、按配方号覆盖）
    TestOpcUaModel.cpp        # 20261020 ZJH Q15g-P2：OPC UA 插件纯逻辑（参数、校验、状态映射、方法可调表、类型、结果拆值、环形与队列）
    TestLatencyProbe.cpp      # 20261014 ZJH Q12a-T1：延迟探针（开关、按键打点、清零、换表、并发；经真链路每一段都打上且先后不减）
    TestLatencyBench.cpp      # 20261014 ZJH Q12a-T2：延迟基准（跳过型，--no-skip 才跑；Release 下作数）
    TestProcessQos.cpp        # 20261014 ZJH Q12a-T3 C1：进程的节能调度设定（设了读回、收尾交回系统）
    CaptureBenchRig.h         # 20261014 ZJH Q12a-T1：采集基准的方案构造与统计（Q10a 满载基准、Q12a 延迟基准、探针用例共用）
    TestBranchParallelBench.cpp   # 20261015 ZJH Q12b-T1：流程内两支并行的基准件用例与跳过型基准
    BranchParallelRig.h       # 20261015 ZJH Q12b-T1：常驻助手线程、合成图与三种负载（只给用例与基准）
    TestUiThreadIoBench.cpp   # 20261015 ZJH Q12c-T1：界面线程上那几类读写盘的耗时（跳过型基准）
    TestCapture.cpp           # 20260929 ZJH M9 C6c：多帧采集（拼帧组、工位编排、装配层整链）
    TestExpr.cpp              # 20260929 ZJH P5a：表达式引擎（运算、引用、短路、错误行列、引用抽取与改名、性能）
    TestDlPackage.cpp         # 20260930 ZJH P7a：深度学习交付包底座（清单校验、预处理照抄姊妹项目、模型缓存、区域映回原图）
    TestPropertyModel.cpp
    TestRecipeDoc.cpp
    TestAlarmBridge.cpp
    TestSoakVerdict.cpp
    # 20260906 ZJH U1-a Task 1：主题引擎令牌表 + QSS 生成 + 深浅切换/持久化用例
    TestTheme.cpp
    # 20261028 ZJH P3-b 视觉体系：Lucide 图标着色 / 按缩放比渲染 / 缓存、图标名表、Qt6Svg 部署
    TestIcons.cpp
    TestAppSettings.cpp
    # 20260929 ZJH P6a：界面语言——缺省中文、中文不装译文、英文装上后界面字是英文、译文文件没有没译完的条目
    TestI18n.cpp
    # 20260906 ZJH U1-a Task 2：工具目录（类型名→中文名/类别/类别色）与检查项行生成（五列文本+行状态）用例，纯数据/纯函数
    TestToolCatalog.cpp
    TestCheckItemRows.cpp
    # 20260907 ZJH U1-b Task 1：Solution::replaceFlow 整段替换工位流程——校验通过才替换/置脏/回调，无效流程原方案不变
    TestSolutionReplaceFlow.cpp
    TestSolutionStations.cpp   # 20261023 ZJH P2-a1 新增 / 删除检测工位
    TestNewSolution.cpp        # 20261023 ZJH P2-a2 新建方案（工位表 → 方案 → 两级文件）
    TestStationEdit.cpp        # 20261024 ZJH P2-a3 左栏增删工位的组合根那一跳（产线闸、重装、清孤儿配方键）
    TestStationRename.cpp      # 20261024 ZJH P2-a5 工位改名：盘上改写、计划与退回、组合根那一跳
    TestRecipeMenus.cpp        # 20261024 ZJH P2-a4 顶栏方案 / 配方下拉该列什么、新建配方两种起点
    TestRecipeConnections.cpp  # 20261024 ZJH P2-a5 工具之间的连线归方案（合成取流程的、配方不写）
    TestUndoSession.cpp        # 20261025 ZJH P2-b 方案级撤销栈：工位标记、栈外写入清栈、快照命令按差量还原、合并
    # 20260907 ZJH U1-b Task 2：FlowCanvasModel 纯模型——去重命名/缺省参数/成环拒绝/删节点连带删边/自动布局
    TestFlowCanvasModel.cpp
    # 20260907 ZJH U1-c Task 1：gridShape 工位数→行列映射 + StepGate 逐帧步进状态机，两段纯 QtCore 逻辑
    TestGridShape.cpp
    TestStationPager.cpp
    TestStepGate.cpp
    # 20260908 ZJH U1-d Task 2：LocalFlowRunner——本地执行器工作线程跑草稿流程、按拓扑键缓存实例、
    # 相机来源无帧报错、stopAfter、源图回填、异步 start/finished 用例
    TestLocalFlowRunner.cpp
    # 20260927 ZJH ③ P1：试跑通信替身（拦截 / 真发路由 / 撤销令牌 / 当场审计 / 模式真值表）
    TestTrialComm.cpp
    # 20260909 ZJH U1-d Task 3 修复轮 1（I1 附带）：节点卡「运行到此」▶ 热区的几何契约——runButtonRect() 是
    # static 纯函数（不碰图元状态、不需要 QGuiApplication），是 mousePressEvent/mouseReleaseEvent/paint 三处
    # 共用的唯一判据，改歪了三处会一起走样且不报编译错误。文件头注释写明了为何只测几何、不测事件
    TestNodeItemHitZone.cpp
    # 20260914 ZJH M1-T1：应用态（Run/Setup 两态 + 正交的换型忙态）。M1 整个操作骨架的地基——主窗口
    # 两态布局、Run 态"一个改参入口都没有"那条硬约束、换型灰化全从它读。不含部件，QCoreApplication 够用。
    # 覆盖：持久化往返、autoStart 对启动态的压制（且不擦用户存的值）、变了才发信号、busy 与 mode 正交
    TestAppMode.cpp
    # 20260914 ZJH M1-T1：五步导航的状态判据。五步 × 三态 × 若干前置组合，靠看截图验不住，
    # 摘成纯函数后就是一条条断言。最要紧的一条：Blocked 按「依赖的事实不成立」判，不按
    # 「前一步 chip 不是 Done」——后者会把五步连成僵硬的链，把用户卡在毫无道理的地方
    TestSetupSteps.cpp
    # 20260914 ZJH 「界面编辑」的布局判据。测到这个密度是因为布局由现场自己拖出来、我们无法预演；
    # 拖坏的后果不是"不好看"——判定块被压住，操作员就看不到 OK/NG，而他只会报"软件显示不全"
    TestScreenLayout.cpp
    TestLayoutSet.cpp
    # 20261019 ZJH Q14a 设计器文档模型：旧布局逐像素换算（老用户的屏一个像素不变）、version 2 往返不丢东西、读坏能修就修且说出来、出厂随方案换
    TestUiDoc.cpp
    # 20261019 ZJH Q14a 设计器几何（吸网格、映射相邻边仍相邻、对齐、手柄、整群挪、遮挡）与编辑会话（拖到哪行不行、粘贴编号、撤销回到哪）
    TestUiGeometry.cpp
    TestUiEditSession.cpp
    TestBoundLookup.cpp
    TestAboutInfo.cpp
    TestDiagBundle.cpp
    TestToolWizard.cpp
    # 20260914 ZJH 主从状态上屏的文案判据。测它是因为代价真实：Connecting 写成「失败」会让现场去
    # 重启机器（而它正在自己恢复），件号错位那句话少了处置指引就等于那个故障永远清不掉
    TestLinkStatusText.cpp
    # 20260914 ZJH 主从推送桥。专门有一条用例**真起一条线程发**：元类型没注册时跨线程投递会被 Qt
    # 静默拒绝（同线程那条照样通过），漏掉它的话问题只会在真机上出现，而且极难往回查
    TestLinkBridge.cpp
    # 20260914 ZJH M1-T5：±公差算错一位小数用户会以为改没生效；上下限参数键猜错会把公差写进不存在的参数，
    # 尤其不能把 Field/Expert 里那些 xxxMin（搜索范围）当成判定限改了——见文件头注
    TestJudgeMath.cpp
    # 20260929 ZJH P5e-2：计算节点规则页的纯逻辑——表格装不下的原文不拆（不交半张表）、逐行检查与计算节点同一份解析、试算栏按名对
    TestCalcRulesTable.cpp
    # 20260914 ZJH M1-T6：「区域」页的形状枚举识别与可见 Roi 行——segMode 之类的枚举若被误认成形状，
    # 用户在「区域」页改的就是分割方式
    TestRegionRows.cpp
    # 20260919 ZJH 用户 09-19「制作模板的过程有点反人类了」：建模主线与默认框。核心判据是
    # 「只有从没画过才替用户塞默认框」——错了的表现是用户换一张图幅不同的工作图，
    # 画好的模型框被悄悄冲掉且毫无提示，属于替用户改画面上的东西、最难发现的那一类
    TestModelSetup.cpp
    TestTemplateList.cpp
    # 20260919 ZJH P3「自动建议」。核心判据是**亮件暗底与暗件亮底各来一条**——只试一种极性的实现
    # 会在其中一条上给出罩住整个背景的框，而那正是「错的建议比没有建议更糟」的情形
    TestModelSuggest.cpp
    # 20260919 ZJH 模型区体检。核心判据是**纹理块要被照出来**——09-17 现场就栽在这里：
    # 点阵纹理件框进去训出 549243 个模型点，训练不报错、跑起来又慢又不准
    TestModelHealth.cpp
    # 20260919 ZJH 标准形状建模。核心判据是四种形状的**面积关系**（方>圆>圆环>十字，且各自对得上手算）——
    # 只测「画出来了」的话，一个不管选哪种都画圆的实现照样通过
    TestStandardShape.cpp
    # 20260919 ZJH 模板存/装载。核心判据是**该带的带、不该带的不带**——查找参数与判定上下限不跟着走。
    # 模板跑到另一条产线上盖掉人家调好的现场设置，是「装上之后一切看着正常、只是结果不对」的错
    TestTemplateBundle.cpp
    # 20260914 ZJH M1-T7：每条命令 do/undo 往返后模型 JSON 逐字相等（含节点/边下标）；50 步全撤销回起点、全重做回终点
    TestFlowCommands.cpp
    # 20260914 ZJH M1-T7b：复制只带内部边、粘贴去重起名参数跟着走、一步撤销全回去；对齐按边缘、分布首尾不动
    TestFlowClipboard.cpp
    TestNodeAlign.cpp
    # 20260914 ZJH M1-T7c：上移/下移只在直线段里改边（分叉/汇合处拒绝）；行表拓扑序 + 结果按名字合并
    # 20260918 ZJH P1「连线即数据」：连线时把下游的输入图键绑到上游那条链出的图（规则本身是纯函数）
    TestImageBinding.cpp
    TestMultiKeyInput.cpp
    TestEditorKeys.cpp
    TestNodeRunState.cpp
    TestThemeContrast.cpp
    TestNodeRefs.cpp
    # 20260927 ZJH ②：节点参数引用的编辑期体检（每条规则正反例、随仓库方案零误报、种类守护、按有效值改写）
    TestNodeRefCheck.cpp
    # 20260928 ZJH ⑤a：输出字段声明守护（插件全加载、列表必声明元素类型、实例轴名单、保留字段单值）
    TestFieldDecl.cpp
    # 20260929 ZJH 规范审查 P1-3 / P1-4：源码规则扫描（依赖方向、插件互不编译、界面层不直接画 HALCON、注释不写本项目行号）
    TestSourceRules.cpp
    # 20260928 ZJH ⑤b：逐个检测区（谁在区里、区里的问题、执行顺序、可逐个跑的类型正向登记）
    TestInstanceRegions.cpp
    # 20260928 ZJH ⑤b P2：引擎逐个执行（隔离、按发出者换基准、写回、合并报告、没有可测、停止 / 截止 / 单跑；真形状匹配 + 真卡尺端到端）
    TestPerInstanceEngine.cpp
    # 20260928 ZJH ⑤b P5b：固定穴位的共用几何（解析、容差、归位、对齐、两项检查、叠加）与跟随基准的多条登记
    TestCavityAssign.cpp
    # 20260929 ZJH 规范审查 P2-a：并进 06检测工具/00公共 的公共件（资产锁、PLC 字编解码、dbl()）与 kUnlimited 常量
    TestToolCommon.cpp
    # 20260928 ZJH ⑤b P6a：「穴位」页的纯逻辑（编号按行带聚类与起点角、增删拒重合、按输入基准反投影、JSON）
    TestCavityTeach.cpp
    TestFlowReorder.cpp
    TestFlowListRows.cpp
    # 20260915 ZJH M3-T5：报警中心去重/环形/两条规则"报一次"；日志行按级别标记与关键字筛
    TestAlarmCenter.cpp
    TestLogFilter.cpp
    # 20260915 ZJH M3-T4：缩略图按长边缩且不放大、三通道像素对得上；台账环形/NG 过滤/缩略图策略/绝不持帧
    TestThumbnail.cpp
    TestHistoryStore.cpp
    # 20260915 ZJH M3-T3：图集扫描的三来源原判定与坏索引；批跑逐张成帧、坏文件记失败往下走、汇总误判、异步三信号
    TestImageSet.cpp
    TestBatchRunner.cpp
    # 20260915 ZJH M3-T3 第四项：聚合跳过没跑通与 NaN；边距按极差、取整方向保样本、零极差不出死限
    TestImageSetStats.cpp
    # 20261027 ZJH A3-a3a：样本库读写往返、与盘上对账、查重、门槛三种 × 边界
    TestSampleLibrary.cpp
    # 20261027 ZJH A4-a4a / a4b：训练作业状态机、作业记录、姊妹作业目录读回、交付包核对；执行器用假命令行走本机 / 训练机 / 放弃 / 重启 / 标注
    TestTrainJob.cpp
    FakeSisterCli.h
    # 20260915 ZJH U-06：纵轴范围覆盖曲线/候选/±阈值/0、值↔像素往返、过阈值计数
    TestProfileMath.cpp
    # 20260915 ZJH M5-T2：标定向导三种模式各走一遍（比例 / 合成九点 / HALCON 自带 4 张板图），错误要说清是哪一步
    TestCalibWizardLogic.cpp
    # 20260915 ZJH M8-T1：能力表、用户表（PBKDF2/缺省账户/最后一个管理员/存读）、权限门（放行/提权/拒绝）
    TestPermissions.cpp
    # 20260925 ZJH B6：闲置降权的判定（预警线、到点、32 位 tick 回绕）
    TestIdleLogout.cpp
    # 20260925 ZJH B7：配方对比——规格补齐、资产按内容比、判定档置顶、整节点差异
    TestRecipeDiff.cpp
    # 20260926 ZJH B7 后半：推参数的规划（改 / 一样 / 钳位 / 跳过）与落盘（备份 + 原子存）
    TestRecipePush.cpp
    # 20260925 ZJH B8：判定上下限总表——只列判定档、现值读方案、实测图集优先、格子文字不露哨兵
    TestLimitSheet.cpp
    # 20260914 ZJH M1-T4：Solution::setNodeExtra——写入/置脏/往返不丢、工位节点不存在拒绝不新建
    TestSolutionNodeExtra.cpp
    # 20261015 ZJH Q13c：方案接口——开放标记读写、收齐、核对、位号、抄值；Solution::setNodeExposes 与运行器清单
    TestSolutionInterface.cpp
    # 20260914 ZJH M1-T2（D4）：方案库扫描与编号。测到这个密度是因为 recipeNo 是上位机换型号与方案的
    # 一一对应关系——答错一个数产线就拿错配方测错件。重号与"新增方案不许挤走别人的号"这两条尤其要紧，
    # 靠跑一遍看看验不出来（要恰好构造出撞号的目录）
    TestRecipeCatalog.cpp
    # 20260914 ZJH M1-T2：换型编排与**回滚**。回滚只在出错时才走，靠手工操作几乎撞不到，而它出错的
    # 后果是最坏的一档——产线停着、方案半旧不新、界面上却只有一句"换型失败"
    TestRecipeManager.cpp
    # 20260909 ZJH U1-d Task 4：NodeSetupController（训练链/掩模-负区域会话/检视/ROI 收放）——视图依赖走
    # ISetupView 假实现，控制器不碰任何部件，本测试进程只有 QCoreApplication 也能跑
    TestNodeSetupController.cpp
    # 20260925 ZJH P1 复查 R3：节点设置窗口的逐节点快照——换过节点再「取消」，不能把 A 的值写进 B
    TestParamSnapshots.cpp
    # 20260925 ZJH A6：本节点胶囊 / 流程清单底部合计的措辞与口径（单跑不写「到此」、停用不写 OK）
    TestRunSummary.cpp
    # 20260925 ZJH A8：底栏已运行 / 内存 / 停用 N 的文字
    TestFooterText.cpp
    # 20260925 ZJH B1：像素读数文字
    TestPixelReadout.cpp
    # 20260925 ZJH B5：预览可切选项——输入取 imageFrom、输出按声明顺序只列写出的
    TestNodeImageViews.cpp
    # 20260925 ZJH B2：「选…」的候选：上游全部节点（BFS）、数值过滤、哪些参数给按钮、试跑值预览
    TestFieldPicker.cpp
    # 20260909 ZJH U1-d Task 7（终审 m4）：LocalRunHint 三函数——编辑器与节点设置窗口共用的那句提示。
    # 守 Ruling 6 的措辞分野（整条试跑才写 OK/NG，「运行到此」一律只报事实）、异常节点只列第一个、
    # （冻结尾句已随按钮删除）。纯 QtCore + vision，无部件依赖
    TestLocalRunHint.cpp
    # 20260909 ZJH U1-e A：工位取图来源的唯一判据（纯函数）与文件来源工位的内部节拍器（std::thread，不依赖 Qt 事件循环）
    TestStationFrameSource.cpp
    TestFrameClock.cpp
    # 20260909 ZJH U1-e B：loadTemplateArtifacts——模板资产读取的唯一实现（「检视」链与模板浏览窗共用）。
    # 用真算子训练一份模型再读回来，钉住 stem 规则/缺键校验/轮廓平移；本身也是"不依赖 QWidget"那条约束的回归保护
    TestTemplateArtifacts.cpp
    # 20260903 ZJH 终审 I4/I6：装配器的热更新接线与共用相机冲突要在进程内真跑（不是起 quartz.exe 看输出），
    # 而 SolutionAssembler.cpp 属于 quartz 这个可执行目标、没有独立库可链，只能把这一个源文件也编进测试。
    # main.cpp / HeadlessRunner.cpp 的符号一个都用不上，不要编进来——那会把 main() 与 doctest 的 main 撞在一起
    ${CMAKE_SOURCE_DIR}/src/10应用/SolutionAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/DeviceIoHooks.cpp   # 20260929 ZJH M9 C6d：设备窗口 IO 页的钩子（TestIoAssembly 接真装配器测）
    ${CMAKE_SOURCE_DIR}/src/10应用/DeviceMotionHooks.cpp   # 20261014 ZJH Q11b-T5：设备窗口运动页的钩子（TestDeviceMotionHooks、界面场景 devicemotion 接真装配器测）
    ${CMAKE_SOURCE_DIR}/src/10应用/DeviceCommHooks.cpp     # 20261020 ZJH Q15b-P1：设备窗口通讯页的钩子（TestDeviceCommHooks、界面场景 devicecomm 接真宿主测）
    ${CMAKE_SOURCE_DIR}/src/10应用/CommLinkTransport.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/LinkAssembler.cpp
    # 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段）：对位接线与位置端口（组合根源文件，同 LinkAssembler.cpp 直接编进测试目标）
    ${CMAKE_SOURCE_DIR}/src/10应用/AlignAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/AssemblerPositionPort.cpp
    # 20261014 ZJH Q10c-T2 采集序列执行器（组合根源文件，同理编进测试目标）
    ${CMAKE_SOURCE_DIR}/src/10应用/AcqSequenceRunner.cpp
    # 20261010 ZJH Q1-11 装配工位的组合根接线（虚拟场景、运行时、位置端口、运动输出、触发中枢、PLC 命令字），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/AssemblyAssembler.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/StationEdit.cpp   # 20261024 ZJH P2-a3：左栏增删工位那一跳（TestStationEdit）
    ${CMAKE_SOURCE_DIR}/src/10应用/StationRename.cpp   # 20261024 ZJH P2-a5：工位改名的盘上那一层（TestStationRename）
    # 20261029 ZJH 审核 A6-2：不跟随联接点的删 / 核（StationRename、AlignImport 共用）原在这里编 10应用/TreeNoFollow.cpp；
    # 20261031 ZJH 审核 P3e：已下沉到 00工程底座（quartz_foundation 静态库，测试目标经链接拿到），这里不再列
    # 20261012 ZJH Q9a-T3 机械手运动输出：01 的一行一问一答 → 04 文本通道，同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/TextLineIo.cpp
    # 20261012 ZJH Q6-T7 精度体检的组合根接线，同理编进测试目标（TestPrecisionWiring 接图像级装配场景测）
    ${CMAKE_SOURCE_DIR}/src/10应用/PrecisionWiring.cpp
    # 20261015 ZJH Q13a-T2 产线运行时的生命周期步骤（main 与 TestLineSteps 共用一份），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/LineSteps.cpp
    # 20261015 ZJH Q13a-T4 产线控制服务（机器级配置 + 自建通道 + 控制块），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/LineControlService.cpp
    # 20261018 ZJH Q13e-T3 IO 控制线服务（机器级配置 + 自开 IO 设备 + 控制线），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/LineIoService.cpp
    # 20261020 ZJH Q15a-T2 通讯插件的纯逻辑，同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/CommPluginModel.cpp
    # 20261020 ZJH Q15a-T3 通讯插件宿主，同理编进测试目标（TestCommPluginHost 接假通讯插件真 DLL 测）
    ${CMAKE_SOURCE_DIR}/src/10应用/CommPluginHost.cpp
    # 20261012 ZJH Q8 机台示意的组合根接线，同理编进测试目标（TestAsmMachine 的 T4 用例直接测）
    ${CMAKE_SOURCE_DIR}/src/10应用/AsmMachineWiring.cpp
    # 20261006 ZJH P1-5b：BV 配置导入的组合根（导入 → 位置工位 + 节点参数 + 资产 + 运行数据），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/AlignImport.cpp
    # 20261006 ZJH P1-6b：对位界面钩子的组合根实现（重装 / 导入后重装 / 状态映射 / 起停），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/AlignWiring.cpp
    # 20261007 ZJH P2-5a：按品种编辑模板的组合根钩子，同理编进测试目标（TestBvTemplateEdit 用真钩子驱动逻辑层）
    ${CMAKE_SOURCE_DIR}/src/10应用/BvTemplateWiring.cpp
    # 20261007 ZJH P2-5b：手动选点端口与品种动作同步的组合根源文件，同理编进测试目标（TestAlignP25bWiring）
    ${CMAKE_SOURCE_DIR}/src/10应用/ManualPickBroker.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/AlignProductOps.cpp
    # 20260927 ZJH ③ P2：试跑通信的组合根接线（校验件适配 + 试跑自有池），同理编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/TrialCommAdapter.cpp
    # 20260927 ZJH ① 结果落库与按条件存图：10应用/存储 的写库 / 清盘同理编进测试目标（宿主 DLL 不编，它不背 Qt6Sql）
    ${CMAKE_SOURCE_DIR}/src/10应用/存储/RecordStore.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/存储/DiskJanitor.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/存储/PersistService.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/存储/RecordExport.cpp
    # 20261011 ZJH Q2c-T6 最近生产图（同理编进测试目标）
    ${CMAKE_SOURCE_DIR}/src/10应用/存储/RecentImages.cpp
    # 20260905 ZJH S2-b Task 5：soakVerdict() 是纯函数（不依赖 Qt 事件循环/相机/工位任何运行期对象），同理
    # 属于 quartz 可执行目标却没有独立库可链，跟 SolutionAssembler.cpp 一样直接把源文件编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/SoakVerdict.cpp
    # 20261021 ZJH HC13-P5：日志级别的解析与取用顺序（logLevelFromText / resolveLogLevel，见 TestHc13Logging.cpp）
    ${CMAKE_SOURCE_DIR}/src/10应用/CommandLine.cpp
    # 20260908 ZJH SM Task 10：EvalConfig/EvalSynth/EvalReport 是纯函数（无 Qt 事件循环/相机/工位依赖），
    # 同样属于 quartz 可执行目标却没有独立库可链，跟上面两个源文件一样直接把源文件编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalConfig.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalSynth.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalReport.cpp
    # 20260908 ZJH SM Task 11：EvalEngine（经典内联 HALCON 分类算子 + 通用真插件包装）与 EvalRunner（主循环）同理直接编源文件
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalRunner.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P2：Modbus TCP。报文**逐字节**钉住手册——往返自洽的用例照不出
    # 「我和别人算得不一样」，而协议长得不一样就完全不通。另照长度字段的差一坑（总长 6+len 不是 7+len）
    TestModbusTcp.cpp
    # 20260913 ZJH M4-P2：三菱 MC 3E。照两处最容易错的——副头之后一律小端（刚写完全大端的
    # Modbus 接着写它最容易顺手写错）、请求数据长算的是「它之后」的字节数。两处都不是往返自洽能照出的
    TestMitsubishiMc3e.cpp
    # 20260913 ZJH M4-P2：基恩士 PC-Link。核心判据是应答数值为**十进制定宽五位**——
    # 当十六进制解会把 00123 读成 291；另有一条专照 toUInt 的基数（前导零不许被当八进制）
    TestKeyencePcLink.cpp
    # 20260913 ZJH M4-P2：自定义 ASCII 模板。两个校验算法用**公认测试向量**钉住而非自洽往返——
    # 自己算自己验照不出「我和对方算得不一样」，而校验算不同就完全不通，且报文肉眼看着全对
    TestAsciiTemplate.cpp
    # 20260913 ZJH M4-P2 收口：假 PLC 夹具 + 三协议端到端。判据是「写进去再读回来，
    # 并从 PLC 那一侧 peek 核对」而不是回声——回声式假设备会让编码与解码一起错却照样对上
    FakePlc.h
    FakePlc.cpp
    # 20261012 ZJH Q9a-T3：假机械手（真 TCP、一行一问一答、故障注入）与文本通道回环
    FakeRobot.h
    FakeRobot.cpp
    TestTextChannel.cpp
    TestAsmRobotAssembler.cpp   # 20261012 ZJH Q9a-T3 装配器 + 文本通道 + 假机械手的端到端
    TestFakePlcLoop.cpp
    # 20260913 ZJH M4-P3：寄存器映像与 Modbus 从站。两条核心判据——一次 write 的 N 个字
    # 对读方是**原子的**（成对的量撕裂会让机械手走到从未存在过的点）、算子侧写映像**不进网络**
    #（那是从站形态相对主站形态的全部价值）。从站用自家主站通道当客户端连，两边理解一致才算通
    TestSlaveChannel.cpp
    # 20260913 ZJH M4-P4：方案 comm 段解析与通道池。最要紧的一条是**空段合法**——
    # default.json 与 grid_demo.json 都没有 comm 段，它们的无头闸门一个字节都不能因此受影响
    TestCommPool.cpp
    # 20260913 ZJH M4-P4：装配层注入。最要紧的一条是「**没有 comm 段的方案照旧装配成功**」——
    # default.json 与 grid_demo.json 都属这类，它们的无头闸门不能因为通信层的到来而变
    TestCommInjection.cpp
    # 20260927 ZJH ③ P2：试跑校验件报错与真通道逐字对照、套壳字节与真服务端对照、试跑自有池只建主站并真写到假 PLC
    TestCommDryRun.cpp
    # 20260913 ZJH M4-P5：三个通信算子。三条核心判据——32 位字序两档结果必须**不同**
    # （只跑一档照不出字序错，而弄反在真机上是天文数字级的错值）、f32 是位模式重解释而非整数转浮点、
    # PLC 写失败时**一个字都不许落**（写了一半会让 PLC 拿到新旧混合的一组数）
    TestCommTools.cpp
    # 20260913 ZJH M4 串口切片：Modbus RTU。三处与 TCP 的实质差异各有判据——没有 MBAP 头、
    # CRC **低字节在前**（有一条专门的对照用例证明写反会得到不同报文）、
    # 分帧从请求推长度且**异常应答比正常应答短**（不先认它会一直等到超时）
    TestModbusRtu.cpp
    # 20260913 ZJH M4 串口切片：串口传输。参数校验与错误路径不需要硬件；
    # 真实收发要虚拟串口对，靠环境变量 QUARTZ_TEST_SERIAL_PAIR 开启
    TestSerialTransport.cpp
    # 20260913 ZJH 宿主接口：同进程只测得了「已有 Qt 应用实例时明确拒绝」与字符串出参约定，
    # 因为本测试进程的 main() 自己就建了 QCoreApplication。正常路径走 quartz_host_probe.exe 子进程
    TestHostApi.cpp
    # 20260913 ZJH 宿主接口：烧叠加图的纯逻辑。OverlayPainter.cpp 不依赖 HALCON、不依赖 DLL，
    # 直接把源文件编进来测形状（照 SolutionAssembler.cpp 的既有做法）。
    # 文字用例不在这里——drawText 要字体数据库、要 QGuiApplication，本进程只有 QCoreApplication
    TestOverlayPainter.cpp
    ${CMAKE_SOURCE_DIR}/src/11宿主/OverlayPainter.cpp
    # 20260930 ZJH P7a：深度学习底座——公共目录不是目标，源文件编进用它的插件与这里
    ${CMAKE_SOURCE_DIR}/src/06检测工具/00公共/DlPackage.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-1（A 阶段）：对位数学库 quartz_align_math 的规格用例，
    # 用例名以 10 章规格编号开头（S-NUM / S-CAL / S-PIX / S-REG / S-FRM），数值全部取自 02、10 章原文与出厂样例
    # 20261005 ZJH 共用的断言宏与出厂样例标定数据（只抄一份，改样例不会各文件各自漂移）
    AlignTestSupport.h
    TestAlignAngle.cpp
    TestAlignCalib.cpp
    TestAlignPixel.cpp
    TestBvNumeric.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：补偿 / 求解（含 01 §1.3.3 贯穿例 TestAlignChain）/ 输出 / 迭代
    # 的规格用例（S-OFS / S-SOL / S-OUT / S-ITR / S-NUM-03）
    TestAlignOffset.cpp
    TestAlignSolve.cpp
    TestAlignOutput.cpp
    TestAlignIterate.cpp
    # 20261011 ZJH Q4-T1：运控平台构型的正逆解（BV 10 组测试向量、往返、奇点、无实根、增根、四轴矛盾、θXY）
    TestAlignStage.cpp
    # 20261012 ZJH Q9a-T1：机械手构型（sign 换算、工作范围只核下发目标、轴信息、参数校验点名）
    TestAlignStageRobot.cpp
    # 20261006 ZJH BetterVision 对位复刻 P2-1：3v3 / 4v4 / 5v5 求解（最优化、权重、自选点）、4v4 / 5v5 重构、
    # 对角 / 八字 / 目标固定 / 分区域补偿、居中基准、scRect 与仿射矩形（S-SOL-04/05/06、S-PIX-09、S-OFS-03/07/08/09、
    # S-ITR-07、S-NUM-09/10）的规格用例
    TestAlignSolveMulti.cpp
    TestAlignOffsetP2.cpp
    # 20261006 ZJH BetterVision 对位复刻 P2-2b：尺寸复核纯数学（边编号、判据、局部检查、K-24 不支持即通过、X-47 角度）
    TestAlignSizeCheck.cpp
    # 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark（求偏移 / 回放 / 两个照抄怪行为）、位置虚拟（实拍子集、轴位、补角点、
    # 标定虚拟拷贝）、Case3 目标轴修正（S-PIX-09、S-PIX-06）
    TestAlignVirtual.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段）：通信层扩展。基恩士上位链路 BV 口径方言的帧逐字节（G1 / G6）、
    # UDP 传输（协议号 36，G2 帧经 UDP 逐字节）、FakePlc 新能力自测（.H / CRLF / 开链路 / 原文记录 / 钩子 / 第 N 笔失败 / 回放 / UDP）、
    # 主站通道「发送前清接收方向」与失败分类、单帧上限、固定重连间隔。用例名以 S-FRM / 05-AC / G 编号开头
    TestKeyencePcLinkBv.cpp
    TestUdpTransport.cpp
    TestFakePlcBv.cpp
    TestMasterChannelBv.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段）：BV 语义层 quartz_align。寄存器地图与指令码表（S-REG-01…03）、
    # P 参数解码（S-REG-05…07）、协议语义（内存版字读写，S-HSK / S-MV / S-REG-04、10、11 与 05 §14 的 AC）、
    # golden 回放（G1–G6：FakePlc 回放模式喂日志应答，经真通道逐字节比对，S-FRM-06 / 05-AC-31）
    BvMemoryIo.h
    TestBvRegisterMap.cpp
    TestBvParamDecode.cpp
    TestBvLink.cpp
    TestBvGolden.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位配置数据模型与持久化。方案 align 段 ↔ AlignConfig（缺省取 BV 结构缺省、
    # 组合约束、点名报错、未知键往返、空段不写出、引用检查、P1 不支持项、生效倍率，S-CFG-08…12 / S-REG-09）；
    # 运行数据独立文件与 AlignDataStore（恒等往返、原子写、版本、失败不留半套、中断恢复、坏文件不重建、并发读写不撕裂，S-CFG-14…17 / S-RT-11）
    TestAlignConfig.cpp
    TestAlignDataStore.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器。手写夹具 tests_data/bv_import/ok（不拷 BV 样例）上的正常导入、
    # 按名查找与顺序无关、缺键 / 假缺省 / 跨位置复用、报错点名不导入、不支持开关、协议号映射、通道合并、落盘失败不覆盖；
    # 本机有 BV 样例目录时另跑整套导入核对 07 章 §10（S-CFG-01…17、X-96、X-97、QZ-14、S-RT-11）
    TestBvConfigImporter.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：对位引擎骨架 + 管理族 + 拍照族。夹具 = 线程安全的内存 PLC + 假位置端口 + 临时运行数据，
    # 引擎在自己的线程上跑、用例线程扮 PLC（03-AC 与 S-HSK / S-SNP / S-CMD / S-REG / S-RT 管理与拍照类条目）
    AlignEngineTestSupport.h
    TestAlignEngineCore.cpp
    # 20261005 ZJH P1-4（C 阶段）：对位族 / 标定族与 L3 闭环。虚拟 XYD 平台（真值旋转中心、相机外参、轴符号）+ 按平台位姿出 Mark 像点的端口
    # + 脚本 PLC（收到 MMVA 走平台、写到位）：FACO / FALG / 拍完即对位 / FCCI / 补偿号 / R-002 的规格用例，FCLB 走位与 H / 旋转中心回归、
    # FACO 迭代收敛、FAAL 次数状态机、超限、Mark 丢失、MMVA 超时、急停、FSPC 恢复（S-CAL / S-ITR / S-MV / S-CMD / S-OFS / S-PIX-10）
    AlignEngineSimSupport.h
    TestAlignEngineAlign.cpp
    TestAlignEngineLoop.cpp
    # 20261006 ZJH P2-2a：引擎接线与对位族指令。同一套虚拟 XYD 平台 / 假端口：FMCO（03-AC-25）、FAFO 求取与落盘、固定目标验证中 FACO 不回复
    #（03-AC-23）、分区域补偿（03-AC-26）、居中基准 Bench 区、多目标槽与多标定扩展槽的写入与装载、八字 L3、3v3 / 4v4 / 5v5 L3 收敛
    TestAlignEngineP2.cpp
    # 20261006 ZJH P2-2b：引擎侧 P2 指令扩展。R-066（对位工具状态跨启停 / 切品种保留）、跨 PC 目标（FGTW / FGTP 写临时区、FACO 等读临时区）、
    # FGAP / FGTC / FTGG / FOBG / FWLD / FWDR / FGOW、FSPE、FCPI、FPEP / FPCP / FPRN、尺寸复核（CheckMode）、手动选点（替身界面）
    TestAlignEngineP2b.cpp
    # 20261006 ZJH P2-2c：单字寄存器模式（RegiterType=0）的引擎端到端。同一组场景双字 / 单字各跑一遍、按 05 §3.2 / §4.1 / §7 换算逐笔比对
    #（P1 / P2 已实现的全部指令，分体与合帧）；05 §4.1 单字列手写期望；单字 L3 闭环（FCLB + FAAL）；X-39、视觉状态、FRST / FCHK 状态码
    TestAlignEngineWord.cpp
    # 20261006 ZJH P2-3：虚拟对象 Mark 与位置虚拟的引擎端到端。FVAS / FVPC（参数例外、越界归 0、读尺寸、X-26）、码 11 的虚拟子集、
    # X-33 闭环拍对象、分派与拒绝、标定虚拟拷贝；L3：位置虚拟 8 相机 FAAL / FACO 收敛、FAFO 自洽，虚拟对象示教 → FAAL 收敛
    TestAlignEngineVirtual.cpp
    # 20261006 ZJH P1-4（D 阶段）：组合根端到端。真装配器 + 模拟相机 + 计算节点出 Mark 坐标的位置工位 + FakePlc（基恩士 65 BV 方言、真 TCP）：
    # FTGT / FOBJ / FACO 一轮走通、帧与回复正确；共用相机一帧多站；重装期间请求被中止并回失败；停止时引擎先停、通道后停；适配器的分类与上限
    TestAlignAssembler.cpp
    # 20261006 ZJH P1-5b：BV 配置导入到可运行。手写夹具（tests_data/bv_import）+ 用例里合成的 Model.bmp / Model.xml：生成的工位 / 节点 / 参数 / 资产、
    # 失败不改方案与数据、警告不算失败、别的品种模板登记；端到端：真装配器 + 模拟相机出合成标记图 + 导入生成的位置工位 + 位置端口拿到 Mark
    # （候补 0 失败、候补 1 成功；同工位另一个定位节点待命）；可选：本机 BV 样例 VSConfig 整套导入后可装配
    TestAlignImport.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-6a：对位界面里不依赖引擎的部分。测试进程只有 QCoreApplication（不能建 QWidget），
    # 所以驱动的是逻辑层 AlignPageModel（替身钩子 + 内存方案 + 临时目录里的 AlignDataStore）：结构项停手 1.5 s 写方案并重装一次、
    # 非法值退回、品种项即时写入并落盘、切品种只在停着时、导入失败不改数据、审计；
    # 以及纯函数：字段表路径对得上 P1-3 的 JSON、JSON 路径读写、标定页的行（含 NaN）、运行页 / 对位面板的状态行
    TestAlignWindow.cpp
    TestAlignViews.cpp
    # 20261007 ZJH P2-5a：按品种编辑模板的逻辑层（选品种 / 槽 → 缓冲载入 → 写回 products、对不上按品种模板重载、提交闸与 validateFine 点名、
    # 新建 / 清候补 / 删品种、精定位编辑、缺省 = 对位当前品种）与端到端缓存失效；B7 编辑器工位下拉随方案刷新的纯逻辑
    TestBvTemplateEdit.cpp
    TestEditorStationList.cpp
    # 20261007 ZJH P2-5a 评审修正：「BV 模板」条与编辑器的界面冒烟（起自己这个 exe 的 --ui-child 子进程：QApplication + offscreen + 真编辑器）
    TestBvTemplateUi.cpp
    # 20261006 ZJH P1-6b：对位界面接线。AlignBridge 的跨线程投递与合并（用例线程扮引擎线程、QCoreApplication 事件循环推进）、
    # 运行数据改动经桥转到界面模型；组合根钩子的端到端在 TestAlignAssembler（重装停起顺序、起停、状态映射与开销）与 TestAlignImport（导入 → 重装 → 引擎在跑）
    TestAlignWiring.cpp
    # 20261007 ZJH P2-5b：对位界面其余 P2 条目。纯逻辑（就地手动选点队列、虚拟对象示教前置校验、FCPI 切显示、μm 显示换算与字段表）；
    # 组合根（手动选点端口经真引擎 + 取图变换换算、品种动作同步定位模板、桥投递、共用相机三个以上位置的变换来源、配置项）；
    # 界面冒烟（自身 exe 的 --align-ui-child 子进程：就地选点提示条、虚拟对象示教页、μm 显示、导入勾选）
    TestAlignRunAssist.cpp
    TestAlignP25bWiring.cpp
    TestAlignUi.cpp
    # 20261010 ZJH Q1 装配工艺引擎底座（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md）：
    # Q1-1 装配工位定义（JSON 往返、拍照位置表校验点名、装配工位识别）
    TestAsmDef.cpp
    # 20261010 ZJH Q1-2 主干生成（节点 / 连线 / 门参数逐个钉住、与点数无关、重生成保参数、结构校验）与位置工位增删（只动本装配工位拥有的、出错原样不动）
    TestAsmTrunk.cpp
    # 20261010 ZJH Q1-3 引擎变量（往返、切品种、坏文件不覆盖、非有限数拒落盘、并发快照完整）与标定存取（往返逐位相同）
    TestAsmVars.cpp
    # 20261012 ZJH Q7 贴后复检闭环（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）：
    # T1 EWMA 增量写法收敛到 d（经典写法停在 d / 2）、保护（合理范围、单次 / 总量限幅、非有限数）、口径换算、引擎变量往返
    TestAsmEwma.cpp
    # 20261012 ZJH Q8 机台示意（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md）：
    # 视野四角真值、跨轴位同点、镜像角度、基线、旋转中心、目标沿用对象、说明点名、图幅入标定
    TestAsmMachine.cpp
    # 20261012 ZJH Q9a 机械手文本协议（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4）：
    # 编解码（模板、关键字、POS 解析、设置校验）；驱动（等 DONE / 轮询、各种失败都不重发、停止旗只停等、步进夹具全链）；内存版一行一问一答
    AsmMemoryLineIo.h
    TestAsmRobotProtocol.cpp
    TestAsmRobotDrive.cpp
    # 20261013 ZJH Q9c-T1 拾取数学（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3）：
    # 料坐标系、刚体性质（吸嘴偏心照样落在新料抓取点上）、分槽边界、Δθ 折叠、三项判定、两种轴向
    TestAsmPick.cpp
    # 20261013 ZJH Q9c-T3 拾取段（主干、动作 7 / 8、拍料写料表、拾取求解的示教 / 拾取 / 分槽 / 抓取位来源、引擎变量往返、拍照阶段、重放）
    TestAsmPickSection.cpp
    # 20261013 ZJH Q9c-T5 拾取的仿真（步进场景 grasp 与「示教 → 换料 → 拾取 → 抓 → 放」端到端、渲染器料盘、图像级端到端）
    TestAsmPickSim.cpp
    # 20261014 ZJH Q10b 随动安装与眼在手上（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md）：
    # T3 安装方式读写与校验、标定记录带安装方式、换算输入 / 料坐标 / 指纹按位置的安装方式
    TestAsmFollowMount.cpp
    # 20261014 ZJH Q10c 采集序列（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md）：
    # T1 序列模型与校验（MERLIC v2 读写往返、Io / SetLight 扩展、六类问题、屏障死锁、方案采集段、相机参数集）
    TestAcqSequence.cpp
    # 20261014 ZJH Q10c-T2 执行器（假设备：屏障先后、延时、逆序回滚 / 排除回滚、参数集、失败传播、停止、截止、陈帧、基本相机、上膛回调、并行）
    TestAcqSequenceRunner.cpp
    # 20261014 ZJH Q10c-T3 接进装配（装配定义按拍照阶段选序列、拍照请求带序列名与图像名、位置端口执行序列按图分批上膛）
    TestAcqSequenceAsm.cpp
    # 20261014 ZJH Q10c-T4 界面逻辑（向导的序列目录与阶段、模型选序列与相机同步互斥、设备窗口列表行与导入 .seq）
    TestAcqSequenceUi.cpp
    # 20261010 ZJH Q1-4 运行器两个钩子（节点开始按序带轮次号、一轮结束先于发布且超时也报）、装配工位节拍帧源（requestRun 一轮、件号用请求的）、无像素帧不存图
    TestAsmRunnerHooks.cpp
    # 20261010 ZJH Q1-5 动作门控（1–5 只跑本动作那几段、0 全关、6 参数层拒）、动作节点输出、工步追踪（顺序 / 偏移 / 子步 / 环 50 条）、服务注入点名、切品种
    TestAsmEngine.cpp
    # 20261010 ZJH Q1-6 运动输出适配器（编解码 × 1000 远离零 / 低字在前 / 超范围拒、仿真平台走到率 / 超时 / 停止、PLC 四相握手 / 超时 / 停止 / 通道故障）
    TestAsmMotion.cpp
    # 20261014 ZJH Q11a-T3 周期交换（32 位浮点与字序编解码、设置校验、序号握手、迟到的到位不算、故障 / 没就绪不下发、停止与超时置停止位、四轴布局、一次读完输入块）
    TestAsmCyclicMotion.cpp
    # 20261014 ZJH Q11a-T2 / T4 运动输出适配器的组合根（从站映像放不下映射区拒、周期交换配到文本通道拒、周期交换经真 Modbus TCP 端到端）
    TestAsmMotionAdapters.cpp
    # 20261010 ZJH Q1-7 触发中枢（动作校验、忙、品种、结局映射、结果取法、中止）与 PLC 命令字握手（状态 0→1→2/3/4→0、结果先于状态、忙 / 未知命令、轮询线程）
    TestAsmTrigger.cpp
    # 20261010 ZJH Q1-8 计算核心（N = 1 / 2 / 4 / 6 按 A 摆平台后与目标重合、目标轴修正、点名的失败、补偿偏置的点数限制、超限判 C）
    TestAsmCompute.cpp
    TestAsmPipeline.cpp
    # 20261011 ZJH Q2a-T5 标定（φ、按相机分组、九点求解与真标定吻合、求精、噪声、镜像角度；标定三节点与动作 6）
    TestAsmCalib.cpp
    # 20261011 ZJH Q2a-T7 胶囊与重放（参数不变重放 == 在线、改补偿组 / 精度后按新值、不能重放的点名、字段逐位比对）
    TestAsmReplay.cpp
    # 20261011 ZJH Q2a-T9 阶段卡槽（拍照阶段节点、挂载结构 / 摘除逐字恢复 / 重挂不变、改卡槽表与位置表、拍照请求带阶段与卡槽核验、
    # 卡槽判 NG 点名、图像级：阶段 1 卡槽 NG → 拍对象回 NG、阶段 4 只在复检时跑）；AsmImageRig.h 是图像级场景夹具（与 TestAsmAssembler 共用）
    TestAsmSlots.cpp
    AsmImageRig.h
    AsmMarkParams.h
    # 20261011 ZJH Q2e-T3 新建 / 删除装配工位（建出位置工位 + 主干 + 卡槽、失败方案逐字节不变、只删自己拥有的工位）、缺省工位名与定义、向导选项目录
    TestAsmCreate.cpp
    # 20261012 ZJH Q5-T7 装配向导一键调优的核心（装配工位名下启用的卡尺按各工位最近一帧调、没图跳过点名、停用的不动、已合适不写）
    TestAsmAutoTune.cpp
    # 20261010 ZJH Q1-9 拍照定位（逐位置多行、部分失败记无效、端口超时）、对位计算（读引擎变量、超限是判定）、注册；
    # 闭环与复检（全流程 N = 1 / 2 / 4 收敛且复检残差 < 0.005、欠冲、没收敛、超限不动、停止、无运动输出、追踪子步）
    TestAsmTools.cpp
    TestAsmLoop.cpp
    # 20261010 ZJH Q1-10 与 AlignEngine FACO 逐位比对（N = 2 / 4，P / C / O / A 四个量 ==）
    TestAsmVsAlignEngine.cpp
    # 20261010 ZJH Q1-11 图像级端到端（虚拟场景 → 模拟相机 → 粗定位 → 主干闭环，N = 1 / 2 / 4）、组合根拒装点名、PLC 命令字经 FakePlc 一轮
    TestAsmAssembler.cpp
    # 20261010 ZJH Q1-13 阶段板与工步追踪的显示文字（四列与门标题、卡片状态与逐行细节、最近结果、追踪列表与时间轴）
    TestAsmBoardRows.cpp
    # 20261011 ZJH Q2e-T5 向导模型（缺省、每步能不能往下走与原因、位置数增减保留已填、工步预览与可选工段、标定行、试跑汇总、选项出处）
    TestAsmWizardModel.cpp
    # 20261010 ZJH Q1-13 装配界面冒烟（子进程 --asm-ui-child：调机态换格、点卡片选中节点、全流程追踪、忙时按钮灰、工位切换、主干锁定）
    TestAsmUi.cpp
    # 20261010 ZJH Q1-15 演示方案 recipes/demo_assembly.json（与生成器一致、能装、一轮全流程收敛）
    TestAsmDemo.cpp
    # 20261011 ZJH Q2b-T1 检测工位工具流程的几何（自动排布、直角连线、连线分类、搜索、本轮没执行）
    TestToolFlowGeometry.cpp
    # 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（插入计划、候选、引用值改写、断开后边的去留）
    TestToolConnect.cpp
    # 20261011 ZJH Q2b 检测工位两栏编辑的界面子进程用例（--toolflow-ui-child：编辑器写入口、工具流程、工作区、版面）
    TestToolFlowUi.cpp
    # 20261019 ZJH Q14a 操作员界面设计器的界面子进程用例（--uidesign-ui-child）：生产态自由摆放、设计页
    TestUiDesignerUi.cpp
    # 20261011 ZJH Q2b-T5 工具工作区显示模型（参数 / 结果页签、前后卡片、触发卡片）
    TestToolWorkspaceRows.cpp
    # 20261015 ZJH Q13c-T4「配方参数和结果」页的显示模型（分组排序、可改、值、问题、候选）
    TestExposePageRows.cpp
    # 20261011 ZJH Q2c-T1 形状匹配「参考图路径与建模输入同变先读盘」（模板制作页的候选离线建好，生效时产线不重训）
    TestShapeMatchReuse.cpp
    # 20261011 ZJH Q2c-T2 训练能力表（逐键对插件规格）与模板制作页清单条目（检测 / 装配 / 按品种）
    TestTrainKinds.cpp
    TestTemplateEntries.cpp
    # 20261026 ZJH P2-t1 模板页建模参数行表（自动值读回、勾 / 取消勾写什么）
    TestTemplateParamRows.cpp
    # 20261026 ZJH P2-t2 模板页效果条的内容（结论、蓝带、刻度、信息）
    TestTemplateEffect.cpp
    # 20261026 ZJH P2-t3 查找期自动按实拍定值、告警
    TestTemplateAuto.cpp
    # 20261026 ZJH P2-t5 点选擦边
    TestTemplateErase.cpp
    # 20261026 ZJH P2-g1 用途「目标+对象」
    TestAsmTargetRef.cpp
    # 20261011 ZJH Q2c-T3 条目读写
    TestTemplateAccess.cpp
    # 20261011 ZJH Q2c-T4 模板版本库
    TestTemplateVersions.cpp
    # 20261011 ZJH Q2c-T5 候选
    TestTemplateCandidate.cpp
    # 20261011 ZJH Q2c-T6 最近生产图
    TestRecentImages.cpp
    # 20261011 ZJH Q2c-T7 回测判据与离线评估 / 回测作业
    TestBacktestJudge.cpp
    TestTemplateEval.cpp
    # 20261011 ZJH Q2c-T8 模板制作页控制器
    TestTemplatePageController.cpp
    # 20261011 ZJH Q2c-T9 装配主干按当前品种取 Mark 模板
    TestAsmProductMark.cpp
    # 20261011 ZJH Q2c-T11 方案保护（口令锁）
    TestSolutionLock.cpp
    # 20261011 ZJH Q3-T2 模板状态（版本 / 最近回测 / 连续定位失败）
    TestTemplateStatus.cpp
    # 20261015 ZJH Q12c-T3 模板状态服务（快照 + 读盘拆分、清单缓存、合并请求、作废、后台线程限时停）
    TestTemplateStatusService.cpp
    # 20261011 ZJH Q3-T4 装配看板的显示文字
    TestAsmDashboardRows.cpp
    # 20261012 ZJH Q8-T5 机台示意视图的纯函数（适配 / 缩放锚点不动 / 平移 / 互逆、图例只列有的类、摘要、悬停、刻度尺）
    TestAsmMachineRows.cpp
    # 20261015 ZJH Q13a-T1 产线运行时（状态机、命令准拒、优雅停止、开机、重装、换型接入、写入权限、审计）
    TestLineRuntime.cpp
    # 20261015 ZJH Q13a-T2 生命周期步骤 + 组合根回归（换型 / 回滚 / 停启 / 复位之后装配工位 PLC 轮询照常起来）
    TestLineSteps.cpp
    # 20261015 ZJH Q13a-T4 产线控制块（握手、遗留命令、错误队列与确认、心跳、状态写入节流、读写失败、停机状态）
    TestLineControlBlock.cpp
    # 20261015 ZJH Q13a-T4 产线控制服务（机器级配置解析、FakePlc 端到端、单帧字数核）
    TestLineControlService.cpp
    # 20261015 ZJH Q13a-T5 顶栏运行态 chip 与启停按钮的显示（纯函数）
    TestLineStateView.cpp
    # 20261019 ZJH Q14c-T1 控件连开放项的纯逻辑（下拉过滤、按名字找、值与文字、组合框清单、灯、参数控件状态）
    TestExposeBinding.cpp
    # 20261019 ZJH Q14e-T1 数据可视化的纯逻辑（趋势缓存、表格单元格与填格、函数图量程与刻度、拷图）
    TestDataVizModel.cpp
    # 20261019 ZJH Q14g-T1 用户界面文字的多语言（可翻的键、套译文、视图名、收拾、导出 / 导入 .ts）
    TestUiI18n.cpp
    # 20261015 ZJH Q13d-T2 产线结果汇集器（单次归并、连续每条一结果、结果号、清单、收件人）
    TestLineResults.cpp
    # 20261015 ZJH Q13d-T5 产线控制块的结果区与迭代参数区（布局、结果编码逐字、迭代参数解码、字符串）
    TestLineControlLayout.cpp
    # 20261018 ZJH Q13e-T2 IO 控制线（单次运行电平重复、Ready 拉低期、准备配方号位与号 0、出错锁存、沿与优先级、去抖、清零、写序、读写失败）
    TestLineIoControl.cpp
    # 20261018 ZJH Q13e-T4 装配工位数字 I/O 触发的组合根（设备不在 / 线号超路数拒、工位触发设成 IO 拒、经假 IO 回环端到端）
    TestAsmIoAssembler.cpp
    # 20261018 ZJH Q13e-T3 IO 控制线服务（配置各条、线号对路数、与方案同一台设备拒、端到端：运行时 + 汇集器 + 内存 IO）
    TestLineIoService.cpp
    # 20261018 ZJH Q13e-T2 用例专用的内存 IO 函数表（按设备名共享、直接设输入、不回环、注入失败、记写序）
    MemIo.h
    # 20261020 ZJH Q15a-T2 通讯插件的纯逻辑（配置修复、参数收拾、校验、动作解析、事件 / 结果 / 快照 JSON、事件队列、结果仓库）
    TestCommPluginModel.cpp
    # 20261020 ZJH Q15a-T3 通讯插件宿主（发现、起停与 Shutdown、事件扇出、动作与 ActionDone、受控位与接管、查询、日志、失败与崩溃隔离）
    TestCommPluginHost.cpp
)
# 20260903 ZJH 上面那一个源文件的 #include "SolutionAssembler.h" 要找得到；其余头文件目录（vision/相机/abi/底座、Qt）
# 由 quartz_ui 的 PUBLIC 链接一路传递过来，不必再列
target_include_directories(quartz_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/10应用 ${CMAKE_SOURCE_DIR}/src/10应用/评测 ${CMAKE_SOURCE_DIR}/src/10应用/存储)
# 20261020 ZJH Q15a：通讯插件的 C 边界（CommAbi.h）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件")
# 20261020 ZJH Q15c-P2：TCP 文本插件的纯逻辑头（TcpTextProtocol.h，header-only，插件与用例共用）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件/插件/TCP文本")
# 20261020 ZJH Q15d：MQTT 插件的编解码与纯逻辑头（header-only，插件与用例共用；用例当 broker 也用编解码）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件/插件/MQTT")
# 20261020 ZJH Q15e：REST 插件的 HTTP 编解码、内存数据库与 API 纯逻辑头（header-only，插件与用例共用）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件/插件/REST")
# 20261020 ZJH Q15f：存结果插件的纯逻辑头（SaveResultsCsv.h，header-only，插件与用例共用）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件/插件/存结果")
# 20261020 ZJH Q15g：OPC UA 插件的纯逻辑头（OpcUaModel.h）；装了 open62541 才编端到端（用例当客户端：UA_Client 与插件同一个 DLL）
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件/插件/OPCUA")
find_package(open62541 CONFIG QUIET)
if(TARGET open62541::open62541 AND TARGET quartz_comm_opcua)
    target_sources(quartz_tests PRIVATE TestOpcUaPlugin.cpp)   # 20261020 ZJH Q15g-P2…P4：OPC UA 插件端到端
    target_link_libraries(quartz_tests PRIVATE open62541::open62541)
    add_dependencies(quartz_tests quartz_comm_opcua)   # 20261020 ZJH 插件 DLL 与 open62541.dll（构建后拷到 exe 旁）先就位
endif()
# 20260928 ZJH ⑤b P5b：算子共用的 header-only 助手（CavityAssign.h）直接在测试进程里测纯几何
target_include_directories(quartz_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/06检测工具/00公共")
# 20260903 ZJH 改链 quartz_ui：本任务新增的 SignalBridge/运行画面窗口类编进这个静态库，quartz_vision/quartz_abi/
# quartz_foundation 的头文件目录、Qt6::Core 经它的 PUBLIC 链接依次传递过来，不必再单独列；Qt6Widgets 的 DLL
# 由下面 quartz 目标的 POST_BUILD 拷到同一输出目录，add_dependencies(quartz_tests quartz) 保证先于测试构建完成
# 20260913 ZJH M4-P1：加链 quartz_comm（通信层静态库）。它 PUBLIC 链了 Qt6::Network，
# 头文件目录也经 PUBLIC 传过来，所以用例里 #include "TcpClientTransport.h" 不必再列路径
# 20260913 ZJH 宿主切片：加链 quartz_host。它把 quartz_host.h 装在 PUBLIC 接口上，
# 所以 TestHostApi.cpp 的 #include "quartz_host.h" 不必另写路径
target_link_libraries(quartz_tests PRIVATE quartz_ui quartz_comm quartz_host doctest::doctest Qt6::Core Qt6::Test Qt6::Sql)
# 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库（纯标准库静态库，头文件目录经 PUBLIC 传过来）
target_link_libraries(quartz_tests PRIVATE quartz_align_math)
# 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段）：BV 寄存器协议语义层（头文件目录 协议/ 经 PUBLIC 传过来）
target_link_libraries(quartz_tests PRIVATE quartz_align)
# 20261010 ZJH Q1 装配工艺引擎底座：quartz_assembly（头文件目录 装配/ 经 PUBLIC 传过来）
target_link_libraries(quartz_tests PRIVATE quartz_assembly)
# 20261015 ZJH Q13 运行时与流程集成：quartz_runtime（头文件目录 运行时/ 经 PUBLIC 传过来）
target_link_libraries(quartz_tests PRIVATE quartz_runtime)
# 20260921 ZJH TestHeadless 原先拷 exe 旁的 recipes/default.json —— 那是**用户在界面里配好的现场版**
# （QuartzSeedRecipes.cmake 的头注写明这个目录同时担着种子与现场两个角色）。用户一在软件里改方案，
# 测试就红。基准必须取仓库里那份不会被现场改动的原件，把它的目录编进来
target_compile_definitions(quartz_tests PRIVATE QUARTZ_REPO_RECIPES="${CMAKE_SOURCE_DIR}/recipes")
# 20260929 ZJH P6a：界面语言的英文译文（resources/i18n/quartz_en.ts，scripts/i18n.py 维护）——lrelease 成 .qm、嵌进测试程序的 :/i18n/（TestI18n 装它）；
# 译文目录也编进来（TestI18n 查 .ts 里没有没译完的条目）
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
# 20260930 ZJH P6g：tools_en.ts = 插件给界面的显示串（上下文 Tools，scripts/i18n.py tools-update 生成），同样 lrelease 进 :/i18n/
qt_add_lrelease(TS_FILES ${CMAKE_SOURCE_DIR}/resources/i18n/quartz_en.ts ${CMAKE_SOURCE_DIR}/resources/i18n/tools_en.ts LRELEASE_TARGET quartz_tests_lrelease
    QM_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/i18n QM_FILES_OUTPUT_VARIABLE QZ_TEST_QM_FILES)
qt_add_resources(quartz_tests "quartz_tests_i18n" PREFIX "/i18n" BASE ${CMAKE_CURRENT_BINARY_DIR}/i18n FILES ${QZ_TEST_QM_FILES})
target_compile_definitions(quartz_tests PRIVATE QUARTZ_REPO_I18N="${CMAKE_SOURCE_DIR}/resources/i18n")
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20260905 ZJH S2-b Task 3：QSignalSpy 所在的 Qt6::Test 也是共享库，同一个理由再拷一份
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Test>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20261028 ZJH P3-b：quartz_ui 链了 Qt6::Svg（界面图标），测试进程也要能加载 Qt6Svg.dll（只建测试目标时 quartz 的 POST_BUILD 不跑）
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Svg>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20260913 ZJH M4-P1：quartz_comm 链了 Qt6::Network，它的 DLL 同理要拷。
# 漏拷的表现是测试进程启动即「找不到 Qt6Network.dll」——与 CLAUDE.md #9 记的 HttpServer 同一类坑
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Network>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20260913 ZJH M4 串口切片：Qt6SerialPort.dll 同理要拷，理由见上面 Network 那条
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::SerialPort>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20260927 ZJH ① 结果落库：Qt6Sql.dll 与 SQLite 驱动插件（sqldrivers/qsqlite(d).dll）。开发机装了 Qt，驱动能从 Qt 安装目录加载，
# 漏拷也照样跑——现场机器上没有 Qt，漏拷的表现是运行时「QSQLITE driver not loaded」，编译期看不出来（CLAUDE.md #8/#9 同一类坑）。
# TestRecordStore 的部署用例直接看这里拷没拷
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Sql>
        $<TARGET_FILE_DIR:quartz_tests>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz_tests>/sqldrivers
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::QSQLiteDriverPlugin>
        $<TARGET_FILE_DIR:quartz_tests>/sqldrivers)

# 20260903 ZJH 无头测试要跑 quartz.exe：quartz_tests 只声明链接 quartz_vision，构建期不会自动把 quartz 这个可执行目标编出来，
# 必须显式加编译期依赖，否则单独编 quartz_tests 时 TestHeadless.cpp 会因为找不到 quartz.exe 而 REQUIRE 失败
add_dependencies(quartz_tests quartz)
# 20260913 ZJH 宿主切片：quartz_host.dll 要先于测试构建完成——链接关系本已隐含这一条，
# 显式写上是为了将来加进来的探针可执行目标（Task 2）能挂在同一行上
add_dependencies(quartz_tests quartz_host)
# 20260913 ZJH 探针是子进程用例的被测对象。不加这条，单独编 quartz_tests 时探针还没生成，
# TestHostApi.cpp 会因为找不到 quartz_host_probe.exe 而 REQUIRE 失败——与 TestHeadless 依赖 quartz 同款
add_dependencies(quartz_tests quartz_host_probe)
# 20261020 ZJH Q15c：出厂通讯插件要先于用例构建完成（TestShippedCommPlugins 从 <exe 目录>/plugins/comm 加载真 DLL）
add_dependencies(quartz_tests quartz_comm_eventlogger quartz_comm_tcptext quartz_comm_mqtt quartz_comm_rest quartz_comm_saveresults)   # 20261020 ZJH Q15f：加存结果
# 20261020 ZJH Q15c 评审修正：出厂插件用例里对端半关要直接调 Winsock 的 shutdown（QTcpSocket 没有半关）
target_link_libraries(quartz_tests PRIVATE ws2_32)
# 20261028 ZJH 并入界面子进程退出修复（fix/ui-child-exit）后 TestAsmUi.cpp 的节数超过 COFF 缺省上限（C1128），只给这一个文件开 /bigobj
if(MSVC)
    set_source_files_properties(TestAsmUi.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()

# 20260903 ZJH 必须放在 add_executable(quartz_tests ...) 之后：plugins/CMakeLists.txt 里的 add_dependencies 才找得到这个目标
add_subdirectory(plugins)
