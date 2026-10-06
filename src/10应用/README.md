# 10应用（quartz.exe）

组合根：全项目唯一允许「什么都看得见」的一层（设计文档 §3）。它把 00～09 的对象装配成一张图、决定谁先起谁先停，
自己不放业务逻辑。主机与从机跑同一个可执行文件，角色由方案的 `link` 段决定。

<!-- 20260929 ZJH 规范审查 P2-a：原表列着不存在的 CompositionRoot.h/.cpp（组合根实际就是 main.cpp + 下面几个装配器），
     又漏了主从、落库、评测等后来加进来的文件；按目录现状重写 -->

| 文件 | 放什么 |
|---|---|
| `main.cpp` | 界面模式入口：崩溃守卫最先装、异常描述钩子注入、起日志、读用户表（`UserStore::bootstrap`）、装配方案、建主窗口；停机顺序也写在这里 |
| `QuartzApplication.h/.cpp` | `QApplication` 子类，覆写 `notify` 作界面线程的最后一道网：槽函数 / 事件处理里漏出的异常在这里接住、记错误日志、报警（经 `vision::invokeGuarded`），不让它穿过 Qt 事件循环 |
| `CommandLine.h/.cpp` | 命令行解析（`--headless` / `--frames` / `--soak` / `--eval` / `--optimize-fft` 等）；解析不退出进程，错误交给调用方 |
| `SolutionAssembler.h/.cpp` | 方案装配：相机去重与开相机、帧扇出、池块预算（`poolBlocksFor`）、装配期内存闸门、软触发接线、通信通道池 |
| `LinkAssembler.h/.cpp` | 主从接线：把方案的 `link` 段变成链路线程、工位执行器、从机代理、对时、件号汇总这组活对象；单机（`role=standalone` 或没有 `link` 段）什么都不建 |
| `AlignAssembler.h/.cpp` | BetterVision 对位接线（P1-4）：把方案的 `align` 段变成每个 BV 工位一个对位引擎（PLC 字读写适配器 `BvChannelWordIo` 包 `04通信` 的通道、运行数据 `recipes/align/<工位>/`、引擎线程）；在装配器上挂拆工位钩子（暂停接收 → 关位置端口 → 共同截止内等在途指令回失败 → 一起停引擎 → 解绑 PLC 适配器），结构配置不变的工位跨重装复用引擎；记下装配器代次，没按当前一代重建就拒绝启动；装配期点名拒绝共用给非位置工位的相机与定位节点不出对位方式所需辅助点的品种（2v2 方式 7/8、4v4 / 5v5 重构要 aux0 / aux1，4v4 权重方式还要 aux2，个数按 `alignAuxPointsNeeded`）；没有 `align` 段什么都不建 |
| `AssemblerPositionPort.h/.cpp` | 对位引擎的位置端口：按请求让位置工位拍一帧、跑流程、取回定位节点的原值（拆工位门——关门等读者有上限、超限作废；同工位合并、共用相机只戳一次、≤50 ms 分片等待且每片看引擎停止标志、辅助点 aux0..aux3 映射、切曝光只写相机不进重连副本；P1-5b：给同一位置工位里这一拍没请求的已登记定位节点下发「待命」） |
| `AlignImport.h/.cpp` | BV 配置导入的组合根（P1-5b）：`importBvAlign` 读 VSConfig → 每个 BV 位置生成一个位置工位（图像源 → BV 粗定位，软触发、等帧 1000 ms、相机按 BV 位置 ↔ 相机号）、**全部有模板的品种**的目标 / 对象 / 标定模板经 `bv::loadModelDir` + 节点重训校验转成节点的品种模板（`products`，P1-7 / D-102；同内容只读、校、训一次，顶层取当前品种的）、Model.bmp 按内容命名进资产目录（从不覆盖、同内容只存一份，D-096）；生成的工位带 `bvGenerated`，重导入只删带标记的旧位置工位（D-095）；P1-5b 的「别的品种模板不同就登记、引擎拒拍」与新品种登记（D-084 / D-098）P1-7 起撤销；某品种的标定模板 0 不可用则该品种整类不装（D-097）；全在副本与旁路里做完并自检才落盘与换上方案，失败什么都不动（连自建的空目录）；停对位走拆工位同款收尾；不存盘、不重装、不记审计（P1-6b 的 `fnImport` 接着存盘、重装，审计由界面模型记） |
| `AlignWiring.h/.cpp` | 对位界面钩子（`ui::AlignHooks`）的组合根实现（P1-6b）：`fnRebuild` 只重装对位（拆工位钩子同款收尾 → `AlignAssembler::build` → 品种数补齐 → 原来在跑且产线在跑才起，产线不停）；`fnImport` = 先了断编辑器草稿（取消 = 不导入）→ `importBvAlign` → 立即存方案 → 全量重装（main 给的与设备窗口重建同一套，只起产线）→ 原来对位在跑再单独起（起不来只告警、产线照跑）→ 通知组合根重铺工位并作废别处旧快照，重装失败进告警（D-099）；`fnStatus` 只读 `AlignBridge` 的主线程缓存 + 两个原子量（不调引擎 `status()`）；`fnStartStop` 起只在产线在跑时放行；审计由界面模型记 |
| `CommLinkTransport.h/.cpp` | 把 `04通信` 的 TCP 传输适配成主从会话要的传输接口（主机连从机 / 从机监听） |
| `TrialCommAdapter.h/.cpp` | 本地试跑的通信接线：把 `04通信` 的只校验不发送通道表包成 `07适配层` 的 `ICommDryRun` 注入执行器 |
| `IRunPersist.h` | 落盘出口接口（结果落库 + 按条件存图），工位线程只经它入队 |
| `HeadlessRunner.h/.cpp` | 无头模式：`quartz --headless --frames N [--root 目录] [--solution 文件]`，或 `--soak 分钟` 连跑后按六条判据给结论 |
| `SoakVerdict.h/.cpp` | 长跑判据：每 10 秒一条采样，纯函数按六条出结论——崩溃目录、池借不到、队列丢弃、帧龄与过期帧占比、内存增长、看门狗报警 |
| `存储/` | 落盘出口实现：`PersistService`（持写图 / 写库 / 清盘三条线程）、`RecordStore`（SQLite 攒批写库）、`RecordExport`（按日期导 CSV）、`DiskJanitor`（按天数 / 容量 / 剩余空间清盘） |
| `评测/` | 形状匹配评测：`--eval 配置` 进入，`EvalConfig` 读配置、`EvalSynth` 造合成样本与真值、`EvalEngine` 经典 / 插件两条路径、`EvalRunner` 主循环、`EvalReport` 出 CSV / Markdown / JSON 与门槛判定 |
