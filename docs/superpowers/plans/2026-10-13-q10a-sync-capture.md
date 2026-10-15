# Q10a 计划：多相机同步采集与节拍

> 设计 `docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md`（R1–R8）；摸底 `docs/superpowers/research/2026-10-13-q10-code-survey.md`。
> 每个任务：先写用例跑红（TDD）→ 实现 → 相关用例绿 → 变异（每条修正 / 判断一条，构建 rc 逐条核）→ 全量 → DEVLOG → 显式路径提交。台账 `.superpowers/sdd/2026-10-13-q10a-sync-capture/progress.md`。

## T1 假相机的时间模型（R5）
- 假相机插件加参数 `SimTriggerCallUs`（softTrigger 调用阻塞）与 `SimFrameDelayUs`（> 0 时 softTrigger 只登记，产帧线程延时后产帧）；缺省 0 = 原行为。
- 读写走现有 setFeature / getFeature（参数描述里列出、只在取流前后都能写）；产帧线程随取流起停；停取流时登记未产的作废（不产帧、不漏块）。
- 用例：缺省同步产帧不变；SimTriggerCallUs 下 softTrigger 至少阻塞那么久；SimFrameDelayUs 下 softTrigger 立刻返回、帧在延时之后到；停取流时未产的不产。

## T2 并行软触发（R1）
- `SolutionAssembler::triggerCameras(名单, 锁等待, 结果, 锁忙)`：锁拿一次、逐台预检（同 triggerCamera）、专用触发线程池同时戳（实施时改定，见设计 §1）、记戳前时刻；单台在调用线程戳。
- 触发线程随 build 建、stopAll / 析构收（stopAll 先收触发线程再停相机；收的时候在途的戳一定回来）。
- 用例：8 台假相机 SimTriggerCallUs 20 ms——并行一拍的戳前时刻散布 < 20 ms（串行要 ≥ 140 ms）；预检拒的那台单独失败、别的照戳；锁被重连占着时整批锁忙；stopAll 与 triggerCameras 并发不崩不死锁。

## T3 端口用并行戳、时延与偏差（R1、R4）
- 端口 ④ 改用 triggerCameras（按相机去重一次），锁忙整批分片重试；留 `bSerialTrigger` 选项（基准用）。
- `PosResult::nTrigUs`；`AsmCaptureResult` 加 vecLatencyUs / nSkewUs / nShotUs；拍照工步输出 latencyMs（逐位置）/ skewMs / shotMs；阶段板拍照卡片逐行「出帧 x ms」、尾行「偏差 · 整拍」。
- 用例：端口经真装配器 + 4 台假相机拍一拍，nTrigUs 填了、时延 ≈ SimFrameDelayUs；串行选项下偏差 ≥ 3 × SimTriggerCallUs、并行下 < 1 ×；拍照工步输出三个字段（步进场景）；卡片行。

## T4 硬触发同步（R2、R3、R8）
- `TriggerMode::HwSync`（JSON HardwareSync）+ 工位 trigger.syncDevice / syncLine / syncPulseMs；triggerFeatureSequence 同 Hardware；工位的触发函数 = 打脉冲；
  装配器的「打脉冲」函数可注入（缺省 IoDevice::pulseOutput）；triggerCamera 拒 HwSync 相机（说「硬触发同步的相机由同步线触发」）。
- 端口：HwSync 组按「设备 + 线号」去重，全部上膛后每根线打一个脉冲；失败整线撤膛按没在采集报。
- 装配定义 `sync`（mode io / device / line / pulseMs，缺省不写）；位置工位与记录工位按它生成 HwSync；校验；装配时核设备在 io.devices。
- 别处按 Software 判的地方逐个核（体检说明、无头 soak、链路、BV 对位导入）：HwSync 当成「等触发」的一种。
- 用例：JSON 往返与校验；位置工位按 sync 生成；假线（注入函数戳假相机）下一拍全部位置拿到帧、偏差小；脉冲失败撤膛报错；假 IO 插件核脉冲打到线上；工位手动触发打脉冲。

## T5 满载基准（R6）
- 跳过型用例 `Q10a-T5 capture bench`（--no-skip，Release 版 quartz_tests；实施时由独立程序改定）：N = 1 / 4 / 8 / 16 台假相机（5 MB 帧、SimTriggerCallUs 1000、SimFrameDelayUs 20000），串行 / 并行 / 硬触发同步（假线）三种各 M 拍背靠背；报整拍 / 最慢出帧 / 偏差的均值与 P99、块池借不到、丢帧。
- 报告 `docs/reference/q10a-capture-bench.md`（Release 实测）；验收定数写进报告与 ADR 0019。
- 实施时加：「尾巴」一列、帧尺寸 / 曝光传输延时两个环境变量；硬触发同步的假相机触发调用记 0（一个脉冲同时到全部相机）。

## T5b 取帧与上膛的唤醒（R9，T5 实测撞见）
- 红用例两条：多媒体定时器名额被占满时插件相机「回调到达 → 交给处理器」均值 < 2 ms（改前 11.8 ms）；空闲软触发工位上膛后推进来的帧「推帧 → 认领 / 第一个节点开跑」均值 < 1 ms（改前 2.8 ms）。
- 改：采集线程门铃 + 50 ms 粗定时兜底；工位空闲等上膛（条件变量，上膛 / 停机叫醒）。变异：回调不敲门、排空不清门铃、不登记门铃、两处上膛不叫醒。
- 修后重跑 Release 基准，报告写修前 / 修后两张表。

## T6 界面（R8）
- 向导第 1 步「相机同步」一行（软触发并行 / IO 硬触发：设备、线号、脉宽）；设备窗口工位页触发模式认得「硬触发同步」（本来就是它时列出、只读，实施时改定见设计 §5）；看板「拍照」一行；阶段板卡片（T3 已做数据，这里做显示与截图）。
- 用例：向导模型的相机同步（选项、拒绝、切回保留）；向导界面一行（露藏、草稿跟上、窗口实宽不撑）；看板「拍照」一行（纯函数 + 看板控件）；绑定表取行 / 原样应用不改；下拉选项。

## T7 译文、术语、ADR 0019、截图、闸门
- 新串译文（界面 + 插件显示串，check 0 / 0 / 0）；CONTEXT 术语（并行软触发、硬触发同步、出帧时延、拍照偏差）；ADR 0019（同步采集的两种做法与节拍记录）；截图（向导相机同步一行、阶段板拍照卡片节拍行）。
- 评审前闸门：全目标干净重建 0 警告；全量两遍；i18n；节点健康。之后整分支评审两人 → 修正 → 取舍记录 → 收尾 → Q10b。
