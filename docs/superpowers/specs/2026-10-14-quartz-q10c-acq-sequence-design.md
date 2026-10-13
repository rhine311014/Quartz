# Q10c 采集序列——设计（2026-10-14）

> 路线 Q10 第三段（Q10a 同步采集与节拍、Q10b 随动安装与眼在手上已完成）。摸底 `docs/superpowers/research/2026-10-14-q10c-code-survey.md`（A–G），
> 对标 MERLIC 26.03 手册「配置采集序列」9 页（类型、序列文件结构 v2.0、样例、排错、配方引用、查看与激活）。
> 用户 10-11 定的节奏：Q2–Q16 连续做、中途不停不问，本段的取舍自己裁（§8），Q16 结束统一给用户测。

## 0. 目标与不做

**要解决的现场问题**（装配工位为主）：一次拍照里同一台相机要用不同的曝光 / 光源各拍一张（目标打背光、对象打同轴光）；几台相机要按先后、带延时拍（等振动停、等光源亮）；
光源要在拍照那一刻才亮、拍完灭。今天端口每拍是「按相机去重、并行各戳一下、每台一帧」，参数只能是相机的方案值。

**做**：
- 采集序列模型（对齐 MERLIC v2 序列文件的 Lanes / Actions，可直接导入 MERLIC 的 `.seq`）：通道按设备并行、通道内动作按序；动作 AcquireImage / SetParameter / Delay / Barrier，加 Quartz 扩展 SetLight（IO 设备通道）。
- 序列校验（图像重名、屏障死锁、设备 / 参数集在方案里、不许改结构 / 触发参数），不可用的序列点名原因。
- 相机的命名参数集（MERLIC 的备选参数集）：通道开头写入、执行完回滚。
- 执行器：通道并行、屏障会合、延时、参数逆序回滚、陈帧判定、逐张出帧时延。
- 装配：按拍照阶段（拍目标 / 拍对象 / 复检 / 拾取 / 标定走位）选序列；图像名 = 拍照位置名；位置工位按图分批上膛。
- 界面：向导第 1 步按拍照阶段选序列；设备窗口「采集序列」页只读列出（含不可用原因）并能导入 `.seq`。

**不做**：托管序列（按参数集自动派生）；「激活」状态（参数集常驻设备）；检测工位用序列（要跨相机帧组与按名取图，升 ABI，见 R10）；
序列的界面编辑器（同 MERLIC：自定义序列只能改文件）；相机内置 UserSet 命令；硬触发同步下用序列（R7）。

## 1. 序列模型（裁定 Q10c-R1）

方案新段 `acquisition`（只在有序列时写）：

```json
"acquisition": {
  "sequences": {
    "双光源": {
      "Version": "2.0",
      "Lanes": [
        { "DeviceType": "ImageSource", "DeviceId": "相机1", "AlternativeParameterSet": null,
          "Actions": [ {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 800}},
                       {"Type": "Barrier", "Attributes": {"BarrierName": "背光亮"}},
                       {"Type": "AcquireImage", "Attributes": {"ImageName": "目标1"}} ] },
        { "DeviceType": "Io", "DeviceId": "光源控制器", "Actions": [
                       {"Type": "SetLight", "Attributes": {"Channel": 0, "Level": 800}},
                       {"Type": "Delay", "Attributes": {"Milliseconds": 5}},
                       {"Type": "Barrier", "Attributes": {"BarrierName": "背光亮"}} ] }
      ]
    }
  }
}
```

- 键名、大小写照 MERLIC v2（`Lanes` / `DeviceType` / `DeviceId` / `AlternativeParameterSet` / `Actions` / `Type` / `Attributes`），`$schema`、`Version` 认不认都收（`Version` 主版本不是 2 拒）。
- DeviceType：`ImageSource`（方案 cameras 段的相机）或 Quartz 扩展 `Io`（方案 io.devices 的设备，只收 SetLight / Delay / Barrier）。
- 动作：AcquireImage{ImageName}、SetParameter{ParameterName, ParameterValue, ExcludeFromRollback?}、Delay{Milliseconds}、Barrier{BarrierName}、SetLight{Channel, Level, ExcludeFromRollback?}。
  ParameterValue 存文本（数字照写成文本，同 C6 的 features）。认不得的动作类型拒（不忽略：忽略一个动作会悄悄改变时序）。
- 读写往返：动作顺序、通道顺序保持；只在有值时写可选键。

## 2. 校验（R5）

序列不可用（列出全部问题，界面逐条点名）：
1. 没有通道 / 通道没有动作 / 通道的设备不在方案里 / 同一设备两条通道（每台相机同一时刻只许一条线程戳）。
2. AcquireImage 的图像名为空或在整条序列里重名；Io 通道里有 AcquireImage / SetParameter。
3. SetParameter 改结构参数（PixelFormat、ROI、合并 / 抽样）或触发参数（TriggerMode / Source / Activation / Delay），同相机参数在线写入的口径。
4. AlternativeParameterSet 指的参数集在这台相机上没有。
5. Delay 不在 0–10000 ms；SetLight 通道越界或亮度不在 0–1000。
6. 屏障死锁：把每条通道只看屏障名的先后，反复「某屏障名在所有含它（还没走完）的通道里都排在最前就一起放行」，放不动还有剩下的 = 死锁（含一条通道里先 A 后 B、另一条先 B 后 A；同名屏障在各通道出现次数不等）。

## 3. 参数集（R2）

- 方案 `cameras.<相机>.paramSets: { "<集名>": { "<参数>": "<值>", … } }`（有序写入：按参数名排序之外不另保证顺序，同 features）。
- 通道开头写入参数集的每一项（与 SetParameter 同一条路：先记回滚值再写），执行完回滚。
- 不做「激活」状态（参数集常驻设备直到换）——每次执行都写、都回滚，代价是每次多写几项（ms 级）。

## 4. 执行器（R3 / R4 / R8）

- 一次执行：序列 + 本拍要拍的相机（序列里没有通道的相机补一条「AcquireImage 空名」通道 = 基本序列的一张）+ 钩子（每个 AcquireImage 戳之前回调调用方）。
- 每条通道一个任务（专用线程池，不与 Q10a 的触发线程池混用：通道会在延时 / 屏障上阻塞）。通道内按序：
  - SetParameter / 参数集：先读回滚值（读不出时用方案值），再经装配器 setCameraFeatureTransient 写（控制锁 50 ms 分片、看停止）；ExcludeFromRollback 的不记回滚。
  - SetLight：先 getLight 记回滚值，再 setLight。
  - AcquireImage：回调调用方（端口给这张图的位置上膛）→ 记戳前时刻 → triggerCameras（单台在本线程戳）→ 等这台相机「帧时刻 ≥ 戳前时刻」的一帧到主机（装配器的帧到达通知，不复制帧），带单张超时。
  - Delay：条件变量等、看停止（不用 Qt 定时器、不 msleep 轮询）。
  - Barrier：按名会合；有通道失败 / 被停 / 整次截止到了，放开全部等待并判失败。
- 收尾（成败都走）：每条通道按逆序回滚它记下的参数与光源。
- 结果：成败、失败原因（点名通道与动作序号）、每张图的戳前时刻与出帧时延、整次耗时。

## 5. 装配接入（R6 / R7 / R9）

- 装配定义 `acqSequences: { "target": "<序列名>", "object": …, "recheck": …, "pick": …, "calib": … }`（只写设了的）；没设 = 基本（今天的并行软触发）。
- 图像名 = 拍照位置名：位置找它相机通道里同名的 AcquireImage；没有同名的用这条通道的第一张；序列里没有这台相机的通道就按基本拍一张。
- 端口：本拍阶段有序列时，③ 不预先上膛，④ 换成「执行序列」：每个 AcquireImage 戳之前只给这张图的位置工位（及其只记录卡槽的记录工位）上膛；其余照旧（等回复、点名失败、逐位置时延）。
- 装配期校验（组合根）：引用的序列在方案里且可用；相机同步开着（硬触发同步）时不许用序列；序列里拍的相机若有一个位置也对不上图名，照用第一张（不拒）。

## 6. 界面（R11）

- 向导第 1 步「采集序列」一行：按拍照阶段各一个下拉（基本 + 方案里的序列；不可用的列出来灰掉并说原因），相机同步是硬触发时整行灰。
- 设备窗口新页「采集序列」：列出方案里的序列（通道数、图像名、可用 / 问题），「导入 .seq 文件」（名字取文件名，重名问覆盖，导入后照常校验）。

## 7. 帧账与统计（R12）

- 帧账：序列里一台相机 K 张图时，那几个位置工位各自只收它那一张，账照旧（每个位置工位一帧）。
- 统计：每个位置的被戳时刻、出帧时延取它那张图的；偏差、整拍照旧。

## 8. 裁定

- **Q10c-R1 序列存在方案的采集段、格式对齐 MERLIC v2，可导入 .seq** — 现场工程师能照 MERLIC 手册写、能直接搬 MERLIC 的文件 — 代价：Quartz 扩展（Io 通道、SetLight）MERLIC 读不了。
- **Q10c-R2 参数集挂在相机上，通道开头写入、执行完回滚，不做激活状态** — 少一份「设备此刻是哪个参数集」的状态（重连、预览、设备窗口在线改都要同步它）— 代价：每次执行多写几项参数。
- **Q10c-R3 动作照 MERLIC 四种 + SetLight；SetParameter / SetLight 缺省执行完逆序回滚** — 同 MERLIC，序列之间不互相污染 — 代价：ExcludeFromRollback 的值不进方案，重连回方案值。
- **Q10c-R4 屏障失败传播**：一条通道失败 / 被停 / 截止到，放开全部等待、整次失败 — 不让整拍挂到总超时 — 代价：无。
- **Q10c-R5 校验点名全部问题，不可用的序列不能被装配工位引用（装配期拒）** — 同 MERLIC「引用了有问题的序列，准备配方失败」— 代价：无。
- **Q10c-R6 装配按拍照阶段选序列、图像名 = 位置名** — 拍照阶段是现成的选择键；位置名已唯一，不另加一列 — 代价：一个位置在一拍里只取一张图。
- **Q10c-R7 序列只用于软触发并行（相机同步关）** — 硬触发同步一个脉冲让线上全部相机曝光，与通道里逐张戳、改参数相冲 — 代价：要序列就不能用硬触发同步。
- **Q10c-R8 帧到位靠装配器的帧到达通知（每台相机最近一帧时刻），陈帧按「帧时刻 ≥ 戳前时刻」判** — 不复制帧、不改工位队列 — 代价：帧时刻是到主机的时刻，不是曝光时刻（同 Q10a）。
- **Q10c-R9 位置工位按图分批上膛**（执行器在每张图戳之前回调端口）— 同一台相机几张图时，每个位置只收自己那一张 — 代价：上膛挪到戳之前，几十微秒。
- **Q10c-R10 检测工位的 C6 多帧采集不动，检测工位用序列以后再做** — 要跨相机帧组（尺寸不同）与按名取图，得升工具插件 ABI — 代价：检测工位暂时只有单相机多帧。
- **Q10c-R11 界面只选序列、只读列出与导入 .seq，不做序列编辑器** — 同 MERLIC 自定义序列只能改文件 — 代价：写序列要改 JSON 或导入文件。
- **Q10c-R12 逐张出帧时延进拍照结果** — 沿用 Q10a 的看板与阶段板 — 代价：无。
