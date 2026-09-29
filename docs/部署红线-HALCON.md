# 部署红线：HALCON 运行环境（2026-09-29）

> 来源：29 门讲义精读的交叉印证项，**逐条对 HALCON 26.05 官方文档核过**才收进来（讲义本身不可当 API 参考，
> 见 [`HALCON讲义精读汇总-2026-09-29.md`](HALCON讲义精读汇总-2026-09-29.md)）。每条后面写了原文出处。

## 1. 加密狗授权的机器必须装 CodeMeter Runtime（7×24 自动重启的红线）

- **现象**：HALCON 加密狗在短时间内被反复拔插（**20 分钟内超过 50 次**）会**自锁 5 分钟**；锁住期间**任何一次访问都会把 5 分钟重新计起**。
- **与我们的关系**：Windows 上**没装 Wibu CodeMeter Runtime 时，每启停一次 HALCON 进程都被加密狗当成一次拔插**。
  看门狗 / 服务守护把崩溃的 `quartz.exe` 几秒一拉的话，50 次很快就到；锁住后还在一直拉，锁就一直续——整条线停到有人来。
- **要求**：
  1. 用加密狗授权的工位机**必须装 CodeMeter Runtime**（不随 HALCON 分发，到 wibu.com 下载；用 CodeMeter 狗时版本 ≥ 6.00）。
     装了之后 HALCON 经由 CodeMeter Runtime 访问加密狗，进程启停不再算拔插。
  2. 自动重启要**退避**：连续失败后的重拉间隔要能拉长到 **5 分钟以上**，不能固定几秒一拉。
  3. 在加密狗授权、又没装 CodeMeter Runtime 的机器上，**不要跑全量用例**（大量子进程，每个都启停一次 HALCON）。
- **出处**：HALCON 26.05 Installation Guide，Troubleshooting「HALCON stops recognizing the dongle」（第 41 页）；§1.5.2「Limitations for Dongle-based Licenses」。

## 2. 任何跑 HALCON 的线程都不许用实时优先级

- **现象**：HALCON 缺省用**自旋锁**做线程间同步。只要有任何用到 HALCON 的线程跑在实时调度下
  （Windows 的 `REALTIME_PRIORITY_CLASS`，即任务管理器里的「实时」；Linux 的 `SCHED_FIFO / SCHED_RR / SCHED_DEADLINE`），**HALCON 可能死锁**。
- **与我们的关系**：Quartz 自己不设任何线程优先级（高并发架构线 HC5 实测后决定不做，见 [`架构基线-HC5-线程优先级.md`](架构基线-HC5-线程优先级.md)）。
  风险在**现场**：有人为了「保实时」在任务管理器里把 `quartz.exe` 调成实时，或飞拍 / 运动控制线把同步线程设成实时优先级。
- **要求**：
  1. 现场禁止把 `quartz.exe` 设成「实时」优先级；「高」及以下不受此限。
  2. 飞拍、运动控制等需要实时性的线程**不许调用任何 HALCON 算子**，与 HALCON 线程之间只经无锁队列交数据。
  3. `HSetUseSpinLock(0)` 可以关自旋锁，但必须在**第一个 HALCON 算子之前**调，之后再调是未定义行为；
     而且**自动并行（AOP）的线程池无论如何都用自旋锁**——所以它不是「可以开实时」的理由。
- **出处**：HALCON 26.05 Programmer's Guide §2.5.3「Spinlocks, the HALCON Thread Pool, and Real-time Scheduling」。

## 3. HALCON 授权到期要提前看见

- 每次启动日志里有一行「HALCON 26.05（文件版本 …，XL 版）库 … ；授权 … ；模块 …」，**离到期 ≤ 30 天落一条 WARN**。
  到期后所有算子报 #2042「Feature has expired」，产线整条停，此前没有任何地方提前说。
- 关于框里有「HALCON 授权」「HALCON 库」两行（与 Quartz 自己的「许可」是两回事）：报障截图时连同这两行一起截。
- 实际加载的库路径（`library_fullname`）也在日志里：混装 `halcon.dll` / `halconxl.dll`、PATH 上抓到旧版本，一眼照出。
- 授权类的 HALCON 错误码有两段：2003–2091 与 2300–2384（后者是 CodeMeter / 激活那一批，例如 2379「No CodeMeter Runtime installed」）。
- **出处**：`get_system` 的 `current_license_info` / `library_fullname` / `file_version`；`HErrorDef.h` 的 `H_ERR_LIC_*`。

## 4. 实数 FFT 优化数据：每台机器生成一次

- 表面纹理节点的 FFT 模式每帧做两次 `rft_generic`。`optimize_rft_speed` 能让它快 16–20%（本机 20 MP 往返 81 → 68 ms，2048² 11.6 → 9.3 ms；
  1024² 以下没收益），但一次要 1–5 秒，不能放在首帧里做。
- 做法：在工位机上跑一次
  `quartz.exe --optimize-fft=宽x高[,宽x高] [--root <运行根目录>]`（图幅写表面纹理节点实际处理的图幅，奇数宽按偶数算），
  生成 `<root>/config/halcon_fft_optimization.dat`；之后每次启动自动读（约 2 ms），日志里有「已载入 FFT 优化数据」。
- **换机器、升级 HALCON、在 Standard 与 Parallel HALCON 之间切换后要重新生成**（文档：数据只在生成它的机器上最优）；
  读不进只落 WARN、按未优化跑，读数不变。
- **文档没写的一条**：`write/read_fft_optimization_data` 的文档只说 `optimize_fft_speed`（复数 FFT），读的影响范围里也没列 `rft_generic`；
  09-29 三个独立进程实测 rft 的优化照样随文件带走。将来某个版本不再带走，后果只是慢回原样。
- **出处**：`optimize_rft_speed`、`write_fft_optimization_data`、`read_fft_optimization_data` 算子文档；本机实测（DEVLOG 09-29 P4）。

## 5. 单帧上限（超时）

- 形状匹配、灰度匹配、OCR 自动档（`find_text`）、轮廓缺陷（`edges_sub_pix`）、划痕（`lines_gauss`）都有「单帧上限」参数（隐藏档，键名 `timeoutMs`），
  **0 = 自动（10 秒兜底）**，超时按「没量到 / 没找到」判业务 NG，绝不无限期等待。
- 开超时的代价：文档说最多慢 10%；本机实测形状匹配 +0.1%～+4%、NCC −3%～+2%，在噪声里。
- 后三个用的是 `set_operator_timeout`，它是**本线程的持久状态**；算子里一律经 `ScopedOperatorTimeout` 守卫设置、出作用域即清，
  不会漏给同一工位线程上后面调同一算子的节点。
- **出处**：`set_generic_shape_model_param` / `set_ncc_model_param` 的 `'timeout'`；`set_operator_timeout`；
  `find_text` / `edges_sub_pix` / `lines_gauss` 的 Execution Information。
