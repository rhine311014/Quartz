# Q11b 运动插件：厂商运动驱动的 C 边界、运动设备与设备窗口运动页（设计，2026-10-14）

> 路线 Q11「运动输出适配器」的后一段（前一段 Q11a：契约、构型守卫、周期交换，ADR 0022）。摸底 `docs/superpowers/research/2026-10-14-q11-code-survey.md`
> §E（相机 / IO 的 C ABI 适合照抄）、落点 9、13。Q11a 设计 §0 已把「运动插件 ABI、设备窗口运动页」划给本段。
> 照 IO 插件（`03相机/IoAbi.h`、`IoPluginHost`、`IoDevice`、`插件/假IO`、方案 `io.devices`、设备窗口 IO 页、`DeviceIoHooks`）的同一套写法。

## 0. 目标与不做

目标：
1. **运动插件 C 边界** `03相机/MotionAbi.h`：纯 C、只比版本号、函数表只许末尾追加（同 IoAbi）。**按轴**读写（一台控制器多根轴，可分给几个装配工位），
   状态按给定的几根轴合起来报；下发不阻塞；中止与复位故障；单位 mm / 度（与 Quartz 实轴同口径）。
2. **宿主与设备**：`MotionPluginHost`（扫 `plugins/motion`、按品牌登记、加载成功绝不卸载）、`MotionDevice`（函数表的薄包装，线程安全的读写）。
   `Paths::pluginsMotion()`；主程序、无头运行、宿主核心三处加载并注入装配器。
3. **假运动插件** `插件/假运动`：设备 `sim`（4 轴 X / Y / Z / R）与 `sim8`（8 轴），按速度插值走、中止停在半路、目标超软限位报故障、复位故障；
   另编三个核验变体（主版本 2、次版本 9、同品牌第二个）。
4. **方案 `motion.devices`**：名字 → {brand, device}；装配器开机时打开（打不开 / 没有这个品牌的插件 → 装配失败并点名，同 IO）。
5. **装配运动输出「运动插件」**（`motion.kind = "plugin"`）：`motion.device`（运动设备名）、`motion.axisMap`（第 k 根实轴用设备的哪根轴，缺省 0..n−1）；
   驱动 `AsmPluginMotion : IAsmAxisDrive`；组合根核设备在、轴号在设备轴数内；各装配工位之间同一台设备的同一根轴只给一个工位用。
6. **界面**：向导运动输出目录加「运动插件（厂商驱动）」（方案里有运动设备才能选）、设备下拉、说明行；改设置的合并 / 比较 / 审计、看板脚注；
   设备窗口新「运动」页：设备列表、状态与各轴位置、点动（经触发中枢借用、记审计）、停止、复位故障。
7. **文档**：ADR 0023（运动插件 C 边界）、SDK 文档运动插件一节、CONTEXT 术语、`new_camera.ps1 -Kind Motion` 脚手架。

不做：
- 真厂商驱动（ACS、PMAC、倍福 ADS、机器人品牌 SDK）——本段只给边界与假插件，现场按 SDK 文档写；
- 插值 / 联动轨迹、速度与加速度设置（插件按自己的默认走；以后要可在函数表末尾追加）；
- 回零、使能 / 去使能（现场在控制器自己的软件里做；以后可追加）；
- 轴映射的界面编辑（`motion.axisMap` 在方案 JSON 里改，同 `motion.pollMs`、机械手关键字的先例）。

## 1. C 边界（裁定 Q11b-R1）

```c
#define QUARTZ_MOTION_ABI_VERSION ((1u << 16) | 0u)
// 状态位（status 按给定的几根轴合起来报）
#define QUARTZ_MOTION_ST_READY  0x0001u   // 都就绪（能收指令）
#define QUARTZ_MOTION_ST_INPOS  0x0002u   // 都走到了各自最近一笔的目标
#define QUARTZ_MOTION_ST_FAULT  0x0004u   // 任一故障（故障码取第一根故障的）
#define QUARTZ_MOTION_ST_MOVING 0x0008u   // 任一在动（只给人看）

typedef struct QuartzMotionHostApi { void* pUser; void (*log)(void* pUser, int nLevel, const char* szText); } QuartzMotionHostApi;

typedef struct QuartzMotionVTable {
    unsigned int nStructSize;
    const char* (*brand)(void);
    int   (*enumerate)(char* pOut, int nOutBytes);
    void* (*create)(void);
    void  (*destroy)(void* h);
    int   (*open)(void* h, const char* szDevice, const QuartzMotionHostApi* pApi, char* pErr, int nErrBytes);
    void  (*close)(void* h);                       // 关之前中止本句柄下发过、还在走的轴（评审 A-M8）
    int   (*isConnected)(void* h);
    int   (*axisCount)(void* h);
    int   (*axisName)(void* h, int nAxis, char* pOut, int nOutBytes);
    int   (*moveAbs)(void* h, const int* pAxes, const double* pTargets, int nCount, char* pErr, int nErrBytes);
    int   (*readPos)(void* h, const int* pAxes, double* pOut, int nCount, char* pErr, int nErrBytes);
    int   (*status)(void* h, const int* pAxes, int nCount, unsigned int* pFlags, int* pFaultCode, char* pErr, int nErrBytes);
    int   (*halt)(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes);
    int   (*resetFault)(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes);   // 可空 = 不支持
} QuartzMotionVTable;
#define QUARTZ_MOTION_VTABLE_SIZE_V10 (offsetof(QuartzMotionVTable, resetFault) + sizeof(void*))
QUARTZ_MOTION_EXPORT unsigned int quartzMotionAbiVersion(void);
QUARTZ_MOTION_EXPORT const QuartzMotionVTable* quartzMotionVTable(void);
```

约定（头注写全）：
- **线程**：create / destroy / open / close 由宿主控制线程串行调；其余函数插件必须线程安全（工位线程下发、界面线程回读 / 点动、设备窗口定时回读会同时调）。
  log 由插件在任意线程调，宿主那边只写日志。
- **单位**：直线轴 mm、旋转轴度（与 Quartz 实轴同口径，D8）；脉冲 / 编码器计数由插件换算。
- **moveAbs 不阻塞**：收下就返回 0；**返回 0 之前插件必须把这几根轴的「到位」清掉**（到位位永远指最近一笔——真控制器状态有滞后时，插件自己记一个
  「下发了还没见到运动」的标记）；走的途中收新目标（按新目标走）；轴故障、没就绪时拒（非 0 + 原因）。
  **几根轴要么全收、要么一根都不动；返回非 0 必须保证一根都没送到**——拿不准（SDK 应答超时）时插件先中止再返回非 0 并写明；宿主被拒时也补发一次中止兜底
  （T6 补写；评审 A-I1）。
- **时限**（评审 A-I3）：除 open 外每个函数都要在有限时间内返回（建议 ≤ 1 s，界面线程也调）；宿主保证 close / destroy 不与别的线程的在途调用重叠
  （先挡新调用、再等在途返回；等不到就不再调插件、不 close / destroy，记致命日志）。
- **必需与可空**（评审 A-I4）：brand / create / destroy / open / close / axisCount / moveAbs / readPos / status / halt 必需，宿主加载时核、缺就不登记；
  enumerate / isConnected / axisName / resetFault 可空。
- **readPos 写满**（评审 A-I6）：成功时写满 nCount 个；宿主预填 NaN，漏填的当读不出。
- **就绪 = 能收指令，走的途中保持 1**（评审 A-M9）：掉使能 / 急停时清就绪或置故障，宿主途中看到就绪掉了按故障口径中止。
- **halt 是中止**：减速停下、不续走、到位位保持 0；之后新的 moveAbs 照收（插件里没有锁存的停止状态——设备窗口「停止」的锁存在宿主侧，R10）。
  close 之前插件中止本句柄下发过、还在走的轴，不碰没下发过的轴（评审 A-M8；宿主每次全量重装都会 close 再 open）。
- **status 合起来报**：给定的几根轴里就绪 = 都就绪、到位 = 都到了、故障 = 任一故障（故障码取第一根故障轴的）、运动中 = 任一在动。
- 返回 int 的一律 0 = 成功、非 0 = 失败（原因 UTF-8 写进 pErr）。轴号 0 起、越界拒。
- 版本：主版本必须相等；次版本插件可 ≤ 宿主；函数表首字段是大小，≥ 1.0 大小就认（同 IoAbi）。以后末尾追加的函数宿主用前**先判表大小、再判空**
  （1.0 插件被 1.1 宿主加载时表更短，只判空会读到表外；评审 B-M3）。

## 2. 宿主、设备与路径（R2）

- `MotionPluginHost`：照 `IoPluginHost`（共用 `PluginDllLoader`）：同名 json 清单的 runtimeDirs、SEH 包 LoadLibrary、加载成功绝不卸载、文件名排序、
  主版本 / 次版本 / 表大小 / 必需函数（评审 A-I4，缺了点名缺哪个）/ 品牌名 / 同品牌第二个，各有原因记录。
- `MotionDevice`：`name / brand / enumerate / open / close / isOpen / isConnected / axisCount / axisName / moveAbs / readPos / status / halt / resetFault`，
  失败一律带设备名把插件原话翻成一句（同 IoDevice 的 notReady / failed）。轴数组在包装层做（QVector），插件原话照带。
  评审后补：在途调用计数，close 先挡新调用再等归零（≤ 3 s），等不到就**中毒**（不再调插件、不 close / destroy、记 Fatal，A-I3）；
  读位置缓冲预填 NaN（A-I6）；插件写回的串按缓冲上界取（A-M5）；**手动停止锁存**（`setHeld`，锁着时 moveAbs 一律拒并说怎么解除，R10）。
- `Paths::pluginsMotion()` = `<root>/plugins/motion`。main.cpp、HeadlessRunner、HostCore 三处：加载、每条记录一行日志、`setMotionHost` 注入装配器
  （声明在装配器之前，装配器的设备用它的函数表）。

## 3. 方案与装配器（R3）

- 方案顶层新段 `motion`（同 `io`：空段不写，老方案存盘逐字节不变）：`{"devices": {"M1": {"brand": "Fake", "device": "sim"}}}`；`Solution::motionDeviceNames()`。
- `SolutionAssembler::buildMotionDevices`（在工位之前，同 IO）：没有宿主 / 没有这个品牌 / 打不开 → 装配失败并点名（已加载的品牌列出来）；
  `closeMotionDevices`（析构与重装配先关：插件 close 先中止本句柄在走的轴）；`motionDevice(name)`。
  评审后补：设备名首尾带空白拒（A-M1）；**同一台控制器（品牌 + 去空白的设备名）只许配一项**，配两项拒并点名两个名字（R11，A-I2；不同写法认不出，尽力查）；
  `setMotionHeld / isMotionHeld` 按名字记手动停止锁存、**跨重装保留**（重装后同名设备照样锁着，R10）。

## 4. 运动输出「运动插件」（R4–R6）

- `AsmMotionKind::Plugin = 5`（末尾追加）；`AsmMotionDef::strDevice`（JSON `motion.device`）、`vecAxisMap`（JSON `motion.axisMap`，整数数组；空 = 0..n−1），
  **非空就写，不看种类**（评审 A-S3 改：原来只在 plugin 时写，向导里切到别的运动输出再切回来，轴映射静默回到 0..n−1）。
  校验：要设备名；轴映射要么空、要么长度 = 平台实轴根数、元素 ≥ 0 且不重复（只在种类为 plugin 时核）。
- **驱动** `AsmPluginMotion : IAsmAxisDrive`（01 装配，借用 `vision::MotionDevice`）：
  - 下发：轴数不对 / 没接设备 / 已在停 → 不调插件；读状态（故障 → 拒并点名故障码；没就绪 → 拒）→ moveAbs（按轴映射）→ 按 `pollMs` 轮询状态
    （等待按片睡 ≤ 50 ms、不越过截止）：到位 → 成功；故障 → 中止、点名故障码；读状态失败 → 中止；停止旗 → 中止、按中止报；截止 → 中止、按超时报。
  - 评审后补：下发被拒补发一次中止（结果不计入停不住自述，A-I1）；途中掉就绪按故障口径中止（A-M9）；设备被手动停止锁住——下发前就拒、等的途中当场收手（R10）；
    轴映射项数要在 1..4 里，超了下发、读轴都拒（A-M6）。
  - 每次中止的结果如实进报错；中止失败时驱动自述临时改报停不住（同 Q11a 周期交换，裁定 Q11b-R5）。
  - 读当前：readPos（按轴映射），非有限数拒并点名轴。
  - 自述：种类「运动插件（品牌）」、停得住（插件有 halt 且最近一次中止成功）。
- **组合根**：运动设备没装配（方案里没有或打不开）→ 拒并点名；轴映射里的轴号超出设备轴数 → 拒并点名；`asmMotionOf` 照旧（XYθ 也包一层恒等换算）。
- **独占**（R6）：各装配工位之间，同一台运动设备的同一根轴只给一个工位（`asmCheckMotionAxisClaims`，点名设备、轴与两个工位）；不同轴可以分给不同工位
  （一台多轴控制器带两个平台是现场常态；所以 halt / status / resetFault 也按轴）。

## 5. 界面（R7）

- 运动输出目录 `asmMotionChoices` 加 `plugin`「运动插件（厂商驱动）」：方案里有运动设备才能选（没有就灰并说在方案 motion.devices 里配、设备窗口「运动」页可看——
  设备窗口只能看不能配，评审 B-M11 更正）。
- 向导模型：`setMotion("plugin", 设备)`、候选 = 方案里的运动设备；通道记忆照 Q11a 的键（plugin 自成一类）。向导页：通道下拉在 plugin 时列运动设备；
  说明行「实轴 k ← 设备轴 i」，轴号在方案 `motion.axisMap` 里改。第 1 步核设备还在方案里。
- `AsmCreate`：审计文字带设备与实际用的轴；改设置只合并 `strDevice`（轴映射保留方案里的，向导不改——R8；换了设备而轴映射超出新设备轴数时装配期点名拒），
  相同判定只在 plugin 时比设备。看板脚注「运动插件：设备 M1（轴 0 / 1 / 2）」。（T5 更正：原稿写「合并 strDevice / vecAxisMap」。）
- **设备窗口「运动」页**（照 IO 页）：左列方案里的运动设备（名 · 品牌）；右栏现建：状态行（品牌、连没连着、就绪 / 到位 / 故障码 / 运动中、锁没锁）、
  各轴表（轴号、轴名、位置、**这根轴自己的状态**——评审 A-M3，定时回读；轴名只在建右栏时取——A-M4）、点动（步长框 + 每根轴 − / + 两个钮）、
  「停止」「解除停止」「复位故障」。
  - 钩子 `DeviceMotionHooks`（10应用，照 DeviceIoHooks）：快照、点动、停止、复位。**点动经触发中枢借用**：用到这台设备这根轴的装配工位（按 `asmPluginAxisMap` 认轴）
    在跑动作 / 已借出时拒并点名，借了一定还；没用到这根轴的工位不借（分轴的另一个平台照常生产）。点动 = 读当前 + 步长、moveAbs 单轴就返回
    （**评审 A-S1 / B-S1 改成异步**：界面线程上的点动驱动每 20 ms 读一次状态，到位 / 故障 / 掉就绪 / 读不出 / 超时（≤ 5 s）/ 被停止 / 拆工位都收尾，
    没到位的中止这根轴；界面不阻塞，点动途中照样能按停止；一次只一笔，在走时点动钮灰；中枢按工位名现取归还，拆工位钩子键排在体检与装配之前）。
    下发了的点动记审计（旧 → 停在哪，没到位的注明原因）；复位**只复位报故障的轴**（都没报时照旧复位全部轴），记审计（复位前各轴的故障码 → 已复位）。
    审计只写中文（给人看的原因另按界面语言译，评审 B-M5）。
  - **停止不另查权限、不借中枢**（安全优先）：先**锁住这台设备**（R10），再中止设备全部轴、收掉在途点动、中止用到这台设备的装配工位在跑的动作
    （R9：它们当场回「被中止」，不等到位超时）；组合根还顺带中止精度体检（体检借着中枢走位时中枢的中止管不到它）。每条路都记审计（B-M9）。
  - **解除停止**（要「设备设置」权限、记审计）才放开锁存。
  - 快照读不出位置 / 状态时照样交回（位置 NaN、状态位 0）并带原因，状态行说「读不出：…」而不是「没就绪」。
  - 点动、复位、解除停止要「设备设置」权限；只读时右栏照显示，页面上停止不另加闸。注意设备窗口本身只在调机态、有「设备设置」权限时开得了，
    换人没了权限或回到生产态会被关掉——「只读也能按停止」在真程序里走不到（评审 A-I5 更正原稿「只读时停止照样能按」的说法）。

## 6. 兼容

- 老方案没有 `motion` 段：存盘逐字节不变；`motion.kind` 多认 `plugin`；`device` / `axisMap` 非空就写（评审 A-S3 改，老方案没有这两个键、不变）；
  老版本读到 `plugin` 会拒。
- 运动插件次版本以后可在函数表末尾追加（回零、使能、速度…），宿主用前先判表大小、再判空（评审 B-M3）。
- 已知代价（评审 B-M10）：方案里配了轴映射时在向导里换平台构型（实轴根数变了），第 1 步会报「轴映射有 3 项，UVW 平台有 4 根实轴」——向导里改不了，
  先去 JSON 改 `motion.axisMap`（或删掉回到缺省）。

## 7. 裁定

- **Q11b-R1 运动插件 C 边界按轴、状态合起来报、下发不阻塞、到位位永远指最近一笔** — 一台多轴控制器可以分给几个平台；进程内调用由插件保证到位不陈旧，
  省掉 Q11a 那套序号握手 — 代价：插件作者要自己处理真控制器状态的滞后（头注写明）。
- **Q11b-R2 宿主照 IoPluginHost、设备包装照 IoDevice** — 同一套加载约束（绝不卸载、版本规则），现场一套排查方法 — 代价：三份几乎相同的宿主代码。
- **Q11b-R3 运动设备放方案顶层 `motion.devices`，装配器开机时打开** — 设备是共用资源（设备窗口要看、几个工位可分轴），工位按名字引用 —
  代价：设备打不开时整个方案装配失败（同 IO 口径）。
- **Q11b-R4 halt 是中止、没有锁存状态** — 进程内调用，停就是调一次；不像周期交换那样要靠电平保证 — 代价：插件收到 halt 后要保证不续走。
- **Q11b-R5 驱动的失败口径与周期交换一致**（故障 / 读失败 / 被停 / 超时都中止，结果如实说，中止失败临时报停不住）— 同一套现场说法 — 代价：无。
- **Q11b-R6 同一根轴只给一个工位，不同轴可分** — 两个工位抢同一根轴必出事；分轴是现场常态 — 代价：按轴核（设备 + 轴号）。
- **Q11b-R7 点动经中枢借用、停止不借不要权限** — 不与生产抢运动输出；停止永远可按 — 代价：工位在跑时设备窗口不能点动（会点名在忙的工位）。
  **（评审 A-S1 / B-S1 后改：原来点动在界面线程上同步等到位、最长 5 s，这段时间停止按不下去——改成异步，点动途中照样能按停止。）**
- **Q11b-R8 轴映射只在 JSON 改** — 向导不加一排轴号框（窗口撑宽的老坑），缺省 0..n−1 覆盖多数现场 — 代价：轴号不连续的现场要改 JSON。
- **Q11b-R9 设备窗口「停止」顺带中止用到这台设备的工位在跑的动作**（T5 实现时补）— 只停设备的话，工位的驱动看到的是「停在半路、一直不到位」，
  要等满到位超时（标定走位缺省 10 s）才回、回的还是「超时」；中止动作让它当场回「被中止」，PLC / 操作员看到的是真实原因 — 代价：停止会让在跑的装配动作失败
  （设备都停了，动作本来也走不成）；精度体检这类借用者不受中枢中止管——**评审 A-S2 后改**：组合根的停止钩子顺带 `precisionCtl.abort()`，
  加上 R10 的锁存，体检之后的下发、回起点都当场被拒。
- **Q11b-R10 设备窗口「停止」在宿主侧锁存**（评审 A-S2）— 停止是一次性的话，体检回起点、体检下一项、PLC 重发都会让轴自己再动；锁住之后这台设备的
  下发一律拒（装配工位、精度体检、点动），等的途中当场收手，「解除停止」（要权限、记审计）才放开；按名字记、跨重装保留；插件 ABI 不变（R4 照旧）—
  代价：按过停止之后这台设备不动，要有人到设备窗口解除。
- **Q11b-R11 同一台控制器只配一项、设备名不带首尾空白**（评审 A-I2 / A-M1）— 配两项时按设备名独占、点动借中枢、停止中止动作全都失效 —
  代价：同一台控制器的不同写法（IP 与 IP:端口）认不出，只能尽力查（文档写明「一台控制器只配一项，各工位用 motion.axisMap 分轴」）。
