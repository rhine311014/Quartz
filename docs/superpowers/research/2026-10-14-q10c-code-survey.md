# Q10c 摸底：采集序列（2026-10-14）

> 只读子代理，2026-10-14，在 `worktree-q10c-acq-sequence` @6de865d（Q10b 收尾提交；Q3–Q10b 都还没合 main）上做。只看本工作树，没有 fetch 别的分支。
> 用途：Q10c 设计的事实底稿。前置文档：`docs/superpowers/research/2026-10-13-q10-code-survey.md`（Q10 三段共用）、Q10a 设计 `docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md`、M9 设计 `docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md`（第 34 行与「C6 细化」）、ADR 0003。
> 证据标记：【码】= 读代码确认；【测】= 读用例确认（没跑）；【文】= 读设计文档 / 手册；【推】= 推断，没有代码或实测证据。
> MERLIC 口径：手册解压件还在 `C:\Users\XL\AppData\Local\Temp\claude\E--DevelopmentTools-Quartz\81581cc8-d674-440a-8b46-17fd2e546481\scratchpad\merlic_doc\help\manual\zh-cn\Content\Image_acquisition\Acquisition_sequences\`（9 页），本次核了 types / structure_of_sequence_files / troubleshooting / referencing / viewing_and_activating 五页。原包 `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip`。

**路径缩写**：内核 = `src/01视觉内核/`；相机 = `src/03相机/`；应用 = `src/10应用/`；装配 = `内核/装配/`；测试 = `src/tests/`；
装配器 = `应用/SolutionAssembler.cpp`；端口 = `应用/AssemblerPositionPort.cpp`；运行器 = `内核/StationRunner.cpp`。

---

## A. C6 多帧采集现状

**A1 数据结构与 JSON 键【码】**
- `CaptureStep { QMap<QString,QString> mapFeatures; QMap<QString,int> mapLights; }`，工位上 `QVector<CaptureStep> vecCaptureSteps`（内核/Station.h:37-42、69-70）。
- JSON：工位 `capture: {steps: [{features: {名: 值}, lights: {"设备:通道": 亮度}}, …]}`。有 capture 段就至少一步，空数组拒（内核/Station.cpp:117-121）；没配不写这个键，步里 features / lights 为空也不写子键（Station.cpp:217-231）。capture 在已知键表里，不落进 extra（Station.cpp:49-52）。
- 一步也合法（M9 设计「一步也有用——拍照那一下开光源」）【文】。

**A2 每步能设什么【码】**
- 相机参数：任何即时参数，值存文本；结构参数（PixelFormat、ROI、合并 / 抽样）与触发参数（TriggerMode / Source / Activation / Delay）在解析时拒（Station.cpp:125-132；分类函数 相机/CameraSpec.h:52-53）。
- 光源：键「设备:通道」、亮度 0–1000（Station.cpp:134-149）；装配期核设备已装配、通道在路数内（装配器:307-322）；绑定预检核设备在方案 io.devices（内核/Solution.cpp:788-793）。
- 不能设：IO 输出（writeOutput / pulseOutput）、频闪（strobe）——IO 设备有这些接口（相机/IoDevice.h:37-42），步骤里没有对应键。
- 一步内参数的下发顺序 = QMap 字母序（Station.h:40；装配器:1148-1151），不是用户写的顺序。

**A3 执行顺序与时序【码】**
- 触发：softTrigger 在请求锁里写截止 / 件号 / 等帧位后，多帧工位直接返回真，不戳相机（运行器:210-220）。IO 沿走同一个 softTrigger（装配器:1224-1230）。
- 工作线程 loopOnce 看到等帧位后转 runCaptureSequence（运行器:338-343）。
- runCaptureSequence（运行器:634-680）：组开头清一次队列（:637）；逐步：钩子 applyCaptureStep（控制锁里写相机参数、锁外设光源，装配器:1143-1160）→ 触发函数（相机来源 = 第一台相机的 softTrigger，装配器:590-606）→ 在**每步各一个工位超时**（nTriggerTimeoutMs）内按 50 ms 一片 pop 一帧（运行器:658-663）。
- 步与步之间：没有延时、不丢帧、不清队列、不核「帧时刻是否晚于本步触发」。
- 改参在控制锁内（装配器:1145），但触发 `pCam->softTrigger()` 在锁外（装配器:604-605）——与单帧软触发工位同一条老路；Q10a 只把端口那条路搬进了锁（triggerCameras，装配器:1586-1655）。
- 一组最坏耗时 = N × 工位超时（由 :658 推出）。

**A4 参数是否恢复【码 + 测】**
- 不恢复：applyCaptureStep 只写相机、不 rememberFeature（装配器:1148-1151；SolutionAssembler.h:279-280）。跑完一组，相机停在最后一步的值、光源停在最后一步的亮度（测试/TestCapture.cpp:265-270 断言曝光 10000、光源 1000）。
- 只有断线重连 / 重启相机时按方案值重放（TestCapture.cpp:271-273 断言重启后回到方案值 3000）。
- 与 MERLIC「SetParameter 缺省每次执行后回滚」相反（Q10 摸底 I-8 已记）。

**A5 帧组怎么组成、怎么交给流程【码】**
- 收齐 N 帧才拼。buildFrameGroup（相机/FrameBuilder.cpp:151-191）：N 帧必须同尺寸、单通道、同像素类型（:157-171）；ConcatObj → ChannelsToImage → CopyImage 拷一份，不钉池块（:172-175）；身份、时刻、件号、相机、触发来源都取第一帧（:177-183）；`nGroupFrames = N`（:185）。
- `abi::Frame::nGroupFrames` 是 Frame 尾部字段（内核/abi/Frame.h:40-42）；Frame 尺寸快照 104 字节、kAbiVersion = 4（测试/TestAbi.cpp:49-59；内核/abi/ToolPluginAbi.h:20-22）。
- 拼好后 resetRunAbort → runOne(组帧)：跑一次流程、发布一条记录（运行器:678-679）。帧只有序号，没有名字。

**A6 图像源怎么按帧序号取图【码】**
- 参数 frameIndex（Int，-1..63，缺省 0，只在相机来源下显示）（06检测工具/01图像源/ImageSourceParams.cpp:80-93、105、113、123）。
- 运行：组帧时 k ≥ N 报 BadInput；-1 = 整组原样（N 通道、不转灰）；其余 AccessChannel(k+1)；单帧上 k > 0 报错，0 / -1 照常（ImageSourceTool.cpp:160-177）。
- 内核另有一份同口径实现 touchSourceImage（内核/取样/TouchSample.cpp:1033-1054），编辑器取样用（09界面/编辑器/FlowEditController.cpp:4012），合同用例钉住两份逐像素一致（测试/TestTouchContract.cpp:459）。

**A7 失败怎么报【码 + 测】**
- 钩子失败（相机拒参、光源设备不在）→ Warn 日志，整组 publishTimeout（运行器:649-652、669）。
- 触发失败 → 不当场记，等满这一步超时再整组超时（:653-657；TestCapture.cpp:207-214 核「等满 400 ms 以上才记」）。
- 某步没等到帧 → 后面的步不再走，整组超时（:664、669；TestCapture.cpp:200-205）。
- 拼帧组失败 → Warn + 整组超时（:671-677）。停机 → 这一组作废、不发记录（:668；TestCapture.cpp:217-227）。
- 「超时」= 一条无帧 NG 记录，计 nTimeouts、打 NG 结果脉冲（publishTimeout，运行器:564-608）；记录里不点名是哪一步，原因只在日志。

**A8 帧账【码 + 测】**
- 每台相机加「多帧采集收齐前在手」= 消费它的多帧工位各 (N−1) 之和，同时加进池块数与硬需求（装配器:407-419、453、488-489、544；内核/FramePoolPlan.h:46-47、.cpp:59-61；测试/TestFramePoolPlan.cpp:152；TestCapture.cpp:296）。

**A9 用例【测】**
- TestCapture.cpp:102「M9 C6c 拼帧组…」；:150「M9 C6c 工位多帧采集：一次触发按步调钩子…停机不挂」；:232「M9 C6c 装配层多帧采集整链：曝光阶梯三帧亮度递增…配错的采集装配期拒」；:296「M9 C6c 装配层多帧采集的池块…」。
- TestDeviceConfig.cpp:275（读写）、:311（绑定校验）；TestFramePoolPlan.cpp:152（帧账）；TestImageSource.cpp:365（帧序号）；TestDeviceModels.cpp:214（采集步数只读）；TestStationRunnerRequest.cpp:525-530（请求运行拒多帧工位）；TestTouchContract.cpp:459（帧组第 k 帧合同）。
- 全部用 Sim / Fake 相机；Fake 的 `ExposureBrightness=1` 让亮度随曝光变（相机/插件/假相机/FakeCamera.cpp:219-220）。
- 真机曝光阶梯（M9 设计放到 C7）没做：docs 下没有《验收记录-M9.md》【推：按缺文件判断】。
- 没有「HwSync + capture.steps」组合的用例（TestDeviceConfig.cpp 里两者是分开的用例：:275 / :389）。

**A10 界面【码】**
- 没有编辑界面：设备窗口「工位」页只在说明列只读显示「多帧采集 N 步（步骤在方案 capture 段里配）」（09界面/设备页/DeviceWindow.cpp:829；StationBindingModel.h:22、30，.cpp:53）。步骤只能改方案 JSON。
- 图像源的「帧序号」在属性表里能改（ParamSpec，只相机来源显示）。

## B. 多相机

**B1 一个工位列多台相机【码】**：装配期每台相机的扇出表都登记这个工位（装配器:375、583）；起流后每台相机的每一帧都推进这个工位的**同一条队列**，各自跑一轮流程（装配器:747-755）。没有「几台相机各一帧拼成一组」的机制。

**B2 触发只接第一台相机【码】**：软触发 / IO / HwSync 的触发函数只在 `strCam == lstCameras.first()` 时装（装配器:590-606）；端口 triggerCameraOf 也只取第一台（端口:1521-1528）。触发模式下第二台起永远不被戳。

**B3 C6 只支持一台相机【码】**：步骤钩子固定第一台（装配器:323-327）；这台相机不许被别的工位共用（装配器:631-639；Solution.cpp:781-787）。

**B4 Q10a 与多帧步骤能否共存、在哪互斥**
- 并行软触发 triggerCameras 只服务端口的「上膛 → 统一戳」（装配器:1586-1655；端口:752-787）；多帧工位不收 requestRun（运行器:697-701），所以进不了并行软触发这条路【码】。
- HwSync：工位触发函数换成 pulseSyncLine（装配器:591-602）。`waitsForTrigger(HwSync)` 为真（Station.cpp:39-41），多帧的装配期检查与绑定预检只问它（装配器:299；Solution.cpp:779），所以「HwSync + capture.steps」不会被拒【码】；报错文案仍写「只能用在软触发 / IO 触发工位」，已过时【码】。
  这种组合每步打一次脉冲；同一根线在「脉宽 + 1 ms」内再打会被拒（装配器:1515-1529），帧回来得比脉宽快时下一步触发失败 → 等满超时 → 整组超时【推，没有用例】；线上别的相机每步都跟着曝光【文：Q10a 设计 §2】。
- 互斥点汇总【码】：① requestRun 拒多帧（运行器:697-701）；② 多帧相机独占（装配器:631-639）；③ BV 对位装配拒（应用/AlignAssembler.cpp:450-453）；④ 精度体检判「不收单次请求」（应用/PrecisionWiring.cpp:250-256）。
- 时延 / 偏差统计只在端口那条路有：nTrigUs 只在端口里写（端口:762、802、864、887）；多帧工位没有逐步时延【码】。

## C. 装配一侧

**C1 位置工位怎么生成【码】**
- makePositionStation：一台相机、Software、超时 1000 ms、流程「图像源(toGray=false) → Mark(BvRoughLocate)」、extra.assemblyOwner（装配/AsmTrunk.cpp:386-404）。
- applyPositionTable：新建或保留位置工位；保留的只改 lstCameras 与触发方式，流程原样（AsmTrunk.cpp:469-480）——位置工位上手工加的 capture 段改表时会留着。
- 触发方式跟装配定义的相机同步：关 = Software；开 = HwSync + 同步线三项（AsmTrunk.cpp:367-380；装配/AssemblyDef.h:85-91，JSON 键 sync）。记录工位同（装配/AsmSlots.cpp:115-117、361-365）。
- 装配工位自己不取图：lstCameras 清空（AsmTrunk.cpp:485），帧源 = 节拍（内核/StationFrameSource.cpp:20-23）。
- 装配器核位置工位只看「等触发 + 相机来源」（应用/AssemblyAssembler.cpp:210-217），不看 capture 段。

**C2 端口一拍怎么上膛与取帧【码】**（端口 runPass 从 :410 起）
- ① 预检、按工位归组（同工位几个位置合成一次运行）:425-538；② 未请求的登记节点下发「待命」:539-562；预览占着的组失败 :563-571；
- ②b HwSync：上膛前等线上相机把上一个脉冲的帧交完 :572-603；
- ③ 每组 requestRun(bFire=false, bKeepFrame=true, nTimeoutMs) :604-669；③b 记录工位顺带上膛（同相机才上）:670-713；
- ④ 按相机去重：软触发 → 一次 triggerCameras（:752-787）；HwSync → 按（设备, 线号）一次 fireSyncLine（:830-881）；文件来源 → fireTrigger（:882-891）；
- ⑤ 等回复（50 ms 一片，看停止、关门、总截止）:892 起。
- 丢帧遍：PosRequest.bDropFirstFrame 先跑一遍不要结果（:379-404）；装配拍照组请求时不设这个字段（装配/AsmStepCore.cpp:88-118）。

**C3 一台相机管几个位置时怎么共用一帧【码】**
- AsmPosition.strCamera 可以重复（AssemblyDef.h:26 注释）；一台相机只能一种安装方式（AssemblyDef.cpp:791-800）。
- 每个位置一个位置工位、都列同一台相机；相机的一帧扇出给全部（装配器:754）；端口按相机去重只戳一次（端口:716-737、752-760）；各位置工位在各自线程上定位同一帧。

**C4 位置工位能不能带 capture.steps【码】**
- 方案层面写得进（StationDef 认识 capture），改表也不删（C1）。
- 运行期不行：端口每拍 requestRun，多帧工位一律拒（运行器:697-701）→ 端口按 Rejected 报（端口:655-665）。
- 一台相机管几个位置、或位置挂了只记录卡槽（记录工位同相机，AsmSlots.cpp:115）时，多帧的「相机独占」规则让整个方案装配失败（装配器:631-639；Solution.cpp:781-787）。

**C5 拍照阶段（AsmShot）、卡槽与多帧**
- AsmShot{Target, Object, Recheck, Calib, Pick}（装配/AsmTypes.h:90-96）。每拍端口给挂了影响回复卡槽的位置工位下发临时参数「拍照阶段.phase = eShot」并核卡槽判定（AsmStepCore.cpp:97-102）；只记录卡槽按阶段决定要不要顺带上膛记录工位（:103-116）；阶段门按 phase 放行（AsmSlots.h:6-7）【码】。
- 品种号随每个请求 `PosRequest.nProduct = def.nProduct` 下发（AsmStepCore.cpp:94-96）【码】。
- 与多帧无关：一个位置一拍就是一帧，阶段只决定流程里跑哪些节点，不影响采集【码】。若要「拍目标用序列 A、复检用序列 B」，AsmShot 是现成的选择键【推】。
- capturePositions 先读一次轴位、全部位置共用（AsmStepCore.cpp:77-85）；一拍里多次采集时「轴位 ↔ 帧」仍只有一份对应【推】。

## D. 参数集

**D1 ABI 没有参数集【码】**：函数表只有 setFeature / getFeature（字符串）与 1.1 的 getFeatureInfo（相机/CameraAbi.h:64-85）；ICamera 同（相机/ICamera.h:63-97）。在 `src/03相机/` 里搜不到 UserSet / 参数集。

**D2 唯一的「参数集」= 方案 cameras.<名>.features【码】**：CameraSpec::mapFeatures（QMap，相机/CameraSpec.h:26）；打开时按固定顺序重放（PixelFormat → Offset 归零 → Width → Height → Offset → 其余字母序，CameraSpec.h:40-43；相机/PluginCamera.cpp:136-138）。它属于流程层（内核/Solution.h:83-86）。

**D3 改参 / 读参入口（都在装配器）【码】**
- setCameraFeature：控制锁内写 + rememberFeature + 运行期副本，重连照它重放（装配器:1294-1318）；设备窗口在线改走它，先在线写、写成了再写方案（09界面/设备页/DeviceWindow.cpp:507-519）。
- setCameraFeatureTransient：控制锁 tryLock 带时限，只写相机、不记副本（装配器:1410-1441）；只有 BV 对位端口用（端口:1398-1416）。
- applyCaptureStep：多帧步骤，控制锁死等、只写相机（装配器:1143-1160）。
- cameraFeature / cameraFeatureInfo / cameraFeatureTimed：读值与描述（装配器:1320-1338、1659-1676）。
- 结构参数与触发参数：两个写入口都拒（装配器:1295-1302、1413-1421），步骤在解析时拒（A2）。

**D4 海康插件【码】**
- 别名表：ExposureTimeUs / ExposureTime → 厂商 ExposureTime；Model → DeviceModelName；PacketSize / PacketDelay（相机/插件/海康/HikCamera.cpp:58-68）。
- 写 ExposureTime 前关 ExposureAuto、写 Gain 前关 GainAuto，失败忽略（:442-446）；按「枚举 → 浮点 → 整型 → 布尔 → 字符串」依次试（:448-481）。
- **不执行命令节点**：只有 softTrigger 执行 TriggerSoftware（:599）。GenICam 的 UserSetLoad / UserSetSave 是命令，现在下发不了。
- 读浮点按 "%g"（6 位有效数字，:526-531）。

**D5 假相机 / 模拟相机【码】**：Fake 认 ExposureTime、Gain、ExposureBrightness、SimTriggerCallUs、SimFrameDelayUs 等（FakeCamera.cpp:201-237）；SimCamera 只记曝光 / 增益、不影响图案（相机/SimCamera.cpp:139-144）。

**D6 最接近「备选参数集」的现有东西在 BV 对位【码】**
- 模板级曝光表：每个位置 × 5 个候补槽各一组 {曝光开关 / 值、增益开关 / 值、Gamma}（内核/对位/配置/AlignProduct.h:67-83）；引擎拍前按（位置, 候补）下发（内核/对位/引擎/AlignEngineSnap.cpp:248-280）。
- 品种相机参数：AlignProductCamera{相机号, 曝光 ms, 增益}（AlignProduct.h:111-114、170）；切品种 FSPC 时下发、成为新基准（AlignEngineManage.cpp:113-157）。
- 基准与回退：端口第一次临时改某相机某键时先读当前值作基准，「回到基准」写回，品种级值替换基准（端口:1355-1396）；切曝光后丢一帧选项 QZ-23（应用/AlignAssembler.cpp:348-349；端口:379-404）。只管 ExposureTime 与 Gain（AlignAssembler.cpp:290-291；端口:1329-1332）。
- 装配引擎没用这些：setExposure 只有对位引擎调（AlignEngineSnap.cpp:264；AlignEngineManage.cpp:152）。

## E. 品种 / 配方

**E1 配方层不含相机参数【码】**：`recipes/<配方>.recipe.json` = 引用的流程名 + 每个节点的全量参数 + 资产目录（内核/RecipeDoc.h:10-28、42-52）；相机参数、工位触发、绑定都在流程层 `flows/<流程>.flow.json`（Solution.h:83-86）。配方里没有任何采集设置；RecipeDoc 有 extra 原样往返（RecipeDoc.h:53）。

**E2 换型 = 重装配【码】**：停机 → 换方案 → 重装配 → 启动，失败回滚（内核/RecipeManager.h:2-3、72-77）。每次 build 新建相机、按流程层 features 重放（装配器:388-508）。今天「换配方换相机参数」的唯一办法是不同配方引用不同流程。

**E3 装配品种不改相机【码】**：AssemblyDef.lstProducts / nProduct（装配/AssemblyDef.h:146-147；JSON products / product，AssemblyDef.cpp:468-477、606-607）。切品种（触发中枢在动作前切，AsmTriggerHub.cpp:93-100；手动 :226-248）只做：落盘旧品种变量、读新品种变量、EWMA 归零、通知组合根写回方案（AsmRuntime.cpp:88-124）。品种号经 PosRequest.nProduct → 临时参数 product 下发给 Mark 节点（AsmStepCore.cpp:94-96；AssemblerPositionPort.h:19）。

**E4 BV 对位品种会改相机【码】**：FSPC 切品种后下发品种级曝光 / 增益（AlignEngineManage.cpp:159-180），是全仓唯一「切品种改相机参数」的地方（见 D6）。

**E5 检测工位没有品种【码】**：普通检测工位没有品种概念；BV 粗定位节点的 products 参数（品种 → 模板集，内核/abi/BvProductTable.h:3-11）只换模板，不换相机。

## F. 与 MERLIC 采集序列对照的缺口清单

MERLIC 口径【文】：图像源配置下有多个序列；序列文件是 JSON（扩展名 .seq，文件版本 2.0），`Lanes[]` 每项 `DeviceType`（恒为 ImageSource）/ `DeviceId`（图像源名）/ `AlternativeParameterSet`（null = 主参数集）/ `Actions[]`，动作 `{Type, Attributes}`：
AcquireImage.ImageName（序列内唯一，也是图像源工具里选图的名字）、SetParameter.ParameterName / ParameterValue / ExcludeFromRollback（缺省执行完回滚）、Delay.Milliseconds、Barrier.BarrierName（同名屏障的通道互相等）。通道并行、通道内按序。
屏障死锁、图像重名 → 序列不可用。激活序列 = 把各通道的参数集加载进设备（丢掉设备上未保存的改动）。每个配置有默认序列；配方可引用序列，准备配方时激活（没写就激活默认序列），引用了有问题的序列则准备失败。

| # | MERLIC 项 | Quartz 现有 | 能复用的 | 缺口 |
|---|---|---|---|---|
| 1 | 图像源配置（一组相机） | 方案 cameras 段（流程层） | CameraSpec | 无（cameras 段就是唯一配置） |
| 2 | 主参数集 | cameras.<名>.features | orderedFeatures 重放、setCameraFeature | 无 |
| 3 | 备选参数集（按名） | 无；只有 BV 的曝光 / 增益两项表（D6） | 端口的基准 / 回退写法（端口:1355-1396） | 按相机存命名参数集、设备窗口另存 / 载入、激活下发 |
| 4 | 基本序列（每台主参数集、并行各一张） | 装配端口一拍 = 按相机去重并行戳（triggerCameras）；检测工位单帧 | triggerCameras + 触发线程池（装配器:86-87、1586-1655） | 显式化为「序列」（派生、不存盘）；检测工位没有「多台各一张合成一组」 |
| 5 | 托管序列（换备选参数集，缺的用主参数集） | 无 | — | 按参数集自动派生 |
| 6 | 自定义序列：按相机分通道并行 | C6：单相机、工位线程上串行 | 线程池、控制锁预检（usableLocked 等，装配器:1462-1509） | 多通道并行执行器 |
| 7 | AcquireImage + 唯一图像名；同一相机多张 | C6 每步一帧、只有序号；同一相机多张可以 | buildFrameGroup（同尺寸单通道）、frameIndex | 名字；跨相机（尺寸不同、彩色）的组；图像源按名取图 |
| 8 | SetParameter，缺省回滚，可设不回滚 | C6 改参不回滚；Transient 写不记副本；BV 基准回退 | applyCaptureStep、setCameraFeatureTransient、switchFeature | 每次执行后按逆序回滚；单项排除；动作有序 |
| 9 | Delay（ms） | 无（只有相机 TriggerDelay µs，归工位触发配置） | 端口「睡到差 16 ms 再让出」的等法（端口:853-858） | Delay 动作 |
| 10 | Barrier（同名跨通道同步） | 无；HwSync 一根线让线上相机同一刻曝光（硬件级） | fireSyncLine 的「一拍进锁、按线去重」（装配器:1552-1584） | 软件屏障，及失败时放开全部等待 |
| 11 | 序列校验：屏障死锁 / 图像重名 → 不可用 | 只有 C6 字段校验 + 绑定预检 | Solution::bindingProblem 的预检口径（Solution.cpp:757） | 死锁检测、重名检测、通道相机在 / 参数集在 |
| 12 | 激活序列（加载参数集进设备） | 无；只有起流 / 重连按方案值重放 | rememberFeature、startCameraLocked | 激活 = 下发参数集，并定它是否成为重连基准 |
| 13 | 默认序列 | 无 | — | 方案层默认序列 |
| 14 | 配方引用序列、准备配方时激活、坏序列让准备失败 | 配方只存节点参数；换型失败会回滚 | RecipeManager::switchTo 的回滚 | RecipeDoc 加序列键；合成 / 装配时校验与激活 |
| 15 | 工具里按图像名选图 | 图像源只有帧序号 | ImageSourceParams、TouchSample | imageName 参数（两份实现同改） |
| 16 | （Quartz 多出来的）每步光源 | C6 lights | IoDevice::setLight | MERLIC 没有；可保留为扩展动作（例如 SetLight） |
| 17 | （Quartz 已有）逐相机时延 / 偏差 | 端口逐位置 nTrigUs、latency、skew（AsmStepCore.cpp:141-162） | AsmCaptureResult | 序列里每个 AcquireImage 的时延 |

## G. 改动落点建议与最容易踩的坑

### G1 改动落点建议（不写代码，按依赖先后）

1. **纯数据与校验（内核，新文件，例 `内核/AcqSequence.h/.cpp`）**：序列 / 通道 / 动作结构 + fromJson / toJson + validate（图像重名、屏障死锁、通道相机在方案里、参数集存在、结构 / 触发参数拒）+「基本 / 托管序列由 cameras 段派生」的纯函数。全可单测、不碰相机。
   死锁判定建议：同名屏障在每条含它的通道里出现次数相等；把各通道的屏障先后合成一张图，有环即死锁【推：MERLIC 手册没写判定算法】。
2. **参数集（相机层 + 方案）**：CameraSpec 加命名参数集（名 → 有序键值）；Solution 加写回接口（置脏、审计、没变不动，同 setCameraFeature）；设备窗口相机参数表加「另存为参数集 / 载入」。
3. **执行器（应用层，新类，例 `应用/AcqSequenceRunner.*`，或 SolutionAssembler 新成员）**：每条通道一个任务；每个动作单独拿控制锁（tryLock 带时限、50 ms 分片，照端口）；
   AcquireImage = 记戳前时刻 → 软触发或打同步线 → 等「帧时刻 ≥ 戳前时刻」的第一帧（照 claimFrame，运行器:390）；SetParameter = 先记回滚值再写；Delay = 条件变量等、看停止；
   Barrier = 按名字的会合点，带超时，任何一条通道失败 / 停机都放开全部等待；结束时（成败都）按逆序回滚没排除的参数。
   不能直接用 triggerCameras 的线程池用法（它「全部就位再放行、戳完才放锁」，通道会在 Delay / Barrier 上阻塞）。
4. **帧从相机到执行器**：今天帧只扇给工位队列（装配器:747-755、m_mapFanout）。两条路：执行器在扇出表登记一条「序列收集队列」（能跨相机）；或序列只在一个采集工位的线程上跑（就是 C6 那条，改动小但单线程、单相机）【推，需裁定】。
5. **交给检测流程**：把 capture.steps 升级为「单通道自定义序列」（老键照读、原样时照写）；结果组 = 名字 → 帧。跨相机的组拼不成 N 通道图（同尺寸限制），两条路：
   改 abi::Frame 带图像数组 + 名字表（升 kAbiVersion 到 5、重编全部工具插件、改 TestAbi 快照）；或宿主在 RunContext.pTable 里预放名字表、图像源按名查序号（不动 ABI）【推，需裁定】。图像源加 imageName 参数，TouchSample 那份同改。
6. **装配侧**：端口 ④ 触发换成「执行这一拍的序列」，位置 ↔ 图像名映射（AsmPosition 加图像名，或按相机 + AcquireImage 次序）；序列按 AsmShot 选（拍目标 / 对象 / 复检 / 标定 / 拾取各一个）。
   requestRun 仍是一位置一帧：要么让位置工位收组帧（放开 requestRun 对多帧的拒绝），要么端口拿到序列结果后按名给各位置工位注帧【推，需裁定】。
7. **选择与激活**：方案层默认序列；RecipeDoc 加序列键（extra 已能往返，RecipeDoc.h:53）；装配定义可加「AsmShot → 序列」表；换型（RecipeManager::switchTo）里装配期校验失败就回滚（对应 MERLIC「坏序列让准备配方失败」）。
8. **界面**：设备窗口加「参数集」与「采集序列」（列表、问题图标、激活、默认）；MERLIC 自定义序列本身也只能改文件，界面可先只读。装配侧的序列选择放在向导「相机同步」那一行旁边（09界面/装配/AsmWizardPage.cpp:487-495）。

### G2 最容易踩的坑

1. **abi::Frame 尺寸快照**：加任何字段都要同一提交升 kAbiVersion、改 TestAbi.cpp:49-59；全部工具插件要重编——图像源本身就是插件（06检测工具/01图像源/CMakeLists.txt:1 `quartz_add_tool_plugin(quartz_tool_imagesource …)`）。C6 当年漏升过一次（ToolPluginAbi.h:20-21）。
2. **图像源逻辑有两份**（插件 ImageSourceTool.cpp:160-177、内核 TouchSample.cpp:1033-1054），合同用例 TestTouchContract.cpp:459 钉住，改一边必须同改。
3. **帧组只收同尺寸、单通道、同类型**（FrameBuilder.cpp:157-171）：跨相机（分辨率不同、彩色）拼不成 N 通道图。
4. **相机独占规则**（装配器:631-639；Solution.cpp:781-787）与装配「一台相机管几个位置、记录工位同相机」天然冲突：直接把 C6 搬进装配，整个方案装不上。
5. **请求运行拒多帧**（运行器:697-701）是端口、精度体检、BV 对位共同的前提（PrecisionWiring.cpp:254-256；AlignAssembler.cpp:450-453）；放开它要同时核这三处，以及体检的 bGrabOnly / bDiagnostic 两条分支（运行器:424-438）。
6. **控制锁**：整条序列（含 Delay / Barrier）都持 m_cameraCtrlMutex 会把重连、预览、起停卡住；只能按动作拿锁。反过来，今天工位自己的触发函数在锁外戳相机（装配器:604-605），并行通道沿用这条老路会与重连交叠（ICamera 线程契约，相机/ICamera.h:55-62）。
7. **回滚与重连**：Transient 写与 applyCaptureStep 都不记副本，重连回到方案值；ExcludeFromRollback 的值、「激活的参数集」要不要 rememberFeature 必须先定，否则一次掉线就悄悄回到主参数集。
   回滚值别用读回值：海康读浮点按 "%g" 只有 6 位有效数字（HikCamera.cpp:526-531），写回会有偏差；用「激活时参数集的值」更稳【推】。
8. **切曝光后首帧可能还是旧曝光**（BV X-65、QZ-23 丢帧选项，AlignAssembler.cpp:348-349）。C6 步骤没有丢帧选项，也没在真机上验过（缺《验收记录-M9》）；序列「SetParameter 紧跟 AcquireImage」在海康上要实测。
9. **陈帧**：runCaptureSequence 只在组开头清一次队列、每步不核帧时刻（运行器:637、661-663）。多通道并行后，上一次 AcquireImage 的晚到帧会被下一次收下。用「帧时刻 ≥ 戳前时刻」判；帧时刻是到达主机的时刻（Frame.h:21），不是曝光时刻。
10. **HwSync**：一个脉冲让线上全部相机曝光（Q10a 设计 §2），线复位间隔 = 脉宽 + 1 ms（装配器:1515-1545；SolutionAssembler.h:203）；同线的多条通道天然耦合（等于一道硬件屏障）；HwSync + capture.steps 今天不被拒、也没用例（B4）。
11. **单触发线程**：每台插件相机同一时刻只许一条线程戳（CameraAbi.h:49-54）；一条通道 = 一台相机正好满足，但序列运行期间 IO 沿、设备窗口「触发一次」、端口都不能再戳同一台（SolutionAssembler.h:182 的约定）。
12. **帧账**：今天按每台相机 N−1 算（装配器:417）。序列里一台相机 K 次 AcquireImage、组收齐前全在手，跨相机的组还要等最慢的通道——硬需求要重算，并过内存闸门（装配器:519-533）。
13. **落盘 / 显示**：组帧原样当显示帧（内核/DisplayPack.cpp:76-100），落盘写 N 通道图；ImageWriter 只处理「16 位退 png」（内核/ImageWriter.cpp:72-79），2 通道或 ≥4 通道写 bmp / png 很可能失败【推，没实测】。
14. **动作顺序**：C6 一步内参数是 QMap 字母序（Station.h:40），MERLIC 动作有先后；新结构要用有序表。
15. **老方案兼容**：capture.steps 照读（Station.cpp:117-152），新键只在非缺省时写（项目一贯做法，Station.cpp:184-231），否则方案比对、主从流程指纹都会多出差异。
16. **用例名用英文**：Windows 上 doctest 中文过滤匹配 0 例且 rc=0（项目记忆）；Q10a 用例已改英文名（如 TestSolutionAssemblerAlign.cpp:350）。
17. **定时**：Delay 别用 Qt 精确定时器或 msleep 轮询（Windows 每进程只有 16 个精确定时器名额，Q10a-R9，Q10a 设计 §4）；用条件变量 + 停止标志，16 ms 以内照端口:853-858 的自旋让出。
18. **测试相机**：SimCamera 改曝光不改图（SimCamera.cpp:139-144），验参数生效用 Fake + ExposureBrightness（FakeCamera.cpp:219-220）；并行通道的时延用 SimTriggerCallUs / SimFrameDelayUs 模拟（FakeCamera.cpp:236-237）。
19. **屏障失败传播**：一条通道超时 / 被停，等在同名屏障上的其它通道必须被放开并判失败，否则整拍挂到总超时；MERLIC 手册没写运行期语义【推】。
20. **激活会盖掉设备窗口的在线改动**（MERLIC：激活丢弃未保存改动）；Quartz 设备窗口是先在线写再写方案（DeviceWindow.cpp:507-519），激活与它的先后、审计口径要定。

---

## 改动落点清单

| # | 文件 | 函数 / 位置 | 要做的事 | 依据 |
|---|---|---|---|---|
| 1 | `内核/AcqSequence.h/.cpp`（新） | 结构、fromJson / toJson、validate、派生基本 / 托管序列 | 序列模型与校验（重名、屏障死锁、相机 / 参数集在） | F-6/7/11，G1-1 |
| 2 | `相机/CameraSpec.h/.cpp` | CameraSpec、fromJson | 命名参数集存盘与解析 | D2，F-3 |
| 3 | `内核/Solution.h/.cpp` | 新方案段（序列、默认序列）读写；bindingProblem（:757）；参数集写回接口 | 方案层存储与预检 | E1，F-11/13 |
| 4 | `内核/Station.h/.cpp` | StationDef 加序列引用；capture.steps 兼容（:117-152、:217-231） | 检测工位选序列；老键照读 | A1，G2-15 |
| 5 | `内核/StationRunner.h/.cpp` | runCaptureSequence（:634-680）；requestRun 多帧门（:697-701）；softTrigger 早退（:218-220） | 交执行器 / 收组帧；决定请求运行的口径 | A3，C4，G2-5 |
| 6 | `相机/FrameBuilder.cpp` | buildFrameGroup（:151-191） | 命名、跨相机（不同尺寸）的组 | A5，G2-3 |
| 7 | `内核/abi/Frame.h`、`内核/abi/ToolPluginAbi.h`、`测试/TestAbi.cpp` | Frame 尾部；kAbiVersion；尺寸快照 | 若名字放进帧：加字段、升版、改快照 | G2-1 |
| 8 | `06检测工具/01图像源/ImageSourceParams.cpp`、`ImageSourceTool.cpp`；`内核/取样/TouchSample.cpp` | frameIndex 旁加 imageName；run（:160-177）；touchSourceImage（:1033-1054） | 按名取图，两份同改 | A6，G2-2 |
| 9 | `应用/SolutionAssembler.h/.cpp` | build 多帧段（:297-328）、帧账（:407-419、453、488-489）、独占规则（:631-639）、applyCaptureStep（:1143-1160）、扇出（:747-755） | 序列装配期校验、参数集激活（是否 rememberFeature）、帧账、给执行器扇帧 | A2–A8，D3，G2-6/7/12 |
| 10 | `应用/AcqSequenceRunner.*`（新，或装配器新成员） | — | 通道并行、四种动作、屏障、延时、回滚、陈帧判定、时延统计 | F-6~10，G1-3 |
| 11 | `应用/AssemblerPositionPort.cpp` | runPass ④（:715-891）、上膛（:604-669） | 一拍执行序列；位置 ↔ 图像名 | C2，G1-6 |
| 12 | `装配/AssemblyDef.h/.cpp`、`装配/AsmStepCore.cpp` | AsmPosition / AssemblyDef；capturePositions（:65-191） | 按 AsmShot 选序列；请求带图像名 | C5 |
| 13 | `装配/AsmTrunk.cpp` | makePositionStation（:386-404）、applyPositionTable（:469-480） | 位置工位是否带序列引用；改表时保留 / 清理 | C1 |
| 14 | `内核/RecipeDoc.h/.cpp`、`内核/RecipeManager.cpp` | RecipeDoc、composeSolution、switchTo | 配方引用序列；换型时校验、激活、失败回滚 | E1–E2，F-14 |
| 15 | `内核/FramePoolPlan.h/.cpp` | nCaptureHold（.h:46-47、.cpp:59-61） | 序列在手帧的硬需求 | A8，G2-12 |
| 16 | `09界面/设备页/DeviceWindow.*`、`StationBindingModel.*` | 相机参数表（:470-529）、工位页说明列（:829） | 参数集另存 / 载入；序列列表、问题提示、激活、默认 | A10，F-3/12/13 |
| 17 | `09界面/装配/AsmWizardPage.cpp` | 相机同步一行（:487-495） | 装配侧序列选择 | G1-8 |
| 18 | `相机/插件/海康/HikCamera.cpp` | hikSetFeature 分派（:448-481） | 若要用相机内置 UserSet：支持命令节点 UserSetLoad / Save | D4 |
| 19 | `测试/TestAcqSequence.cpp`（新）、`TestCapture.cpp`、`TestIoAssembly.cpp`、`TestSolutionAssemblerAlign.cpp` | — | 校验纯函数、执行器（Fake 相机 + 时间模型）、HwSync 组合、端口整拍（英文用例名） | G2-16/18 |
