# M9 相机与设备 · 设计（相机块 C0–C7）

> 日期：2026-09-29　分支 `worktree-ui-template-wizard`　上游计划：`docs/superpowers/plans/2026-09-09-quartz-master-development-plan.md` §M9（M9-T1…T5）
> 授权：用户 09-29「都做，海康相机我已经接好了」；整体方案四问（= 整体确认）：
> ① 硬件只有这台海康黑白相机（MV-CU120-10GM / DA4634385，192.168.99.253）——IO、光源、彩色一律假设备做全用例；
> ② 通用 GenICam（猫头鹰 ⑥）走 HALCON 采集接口（用户加装 GenICamTL）；③ 这一轮不做许可；④ 拔线、遮镜头等动手步骤攒到相机块最后一次做。
> 推送 / 开 PR / 合并每次都问；相机块做完开一个 PR。

## 0. 现状摸底（09-29 只读勘察，结论）

1. **海康帧的帧龄是错的**：`FrameQueue.h:28` 用 `nowUs() - nTsUs` 算帧龄，而海康帧的 `nTsUs` 是 `nHostTimeStamp × 1000`（厂商纪元，`HikCamera.cpp:175-178`）。
   队列 500 ms 过期、长跑判据 ④（最大帧龄、过期占比）在真机上都失准；假相机与 SimCamera 用单调时钟，用例照不出来。修法早有记录（`SignalBridge.cpp:33-36`）：帧里另存主机采集时刻。
2. **插件接口长不了**：`CameraPluginHost.cpp:180` 要求 `nStructSize == sizeof`，函数表一加尾部字段所有旧插件都被拒；`QuartzRawFrameC` 没有像素格式 / 位深字段，也没有大小字段。
3. **相机插件约定不链 Qt / HALCON**（`CameraAbi.h:4`、`QuartzCameraPlugin.cmake:2-3`）；本机 HALCON 只有 `hAcqFile`（文件接口），GenICamTL 接口要用户加装。
4. **在线改参不安全**：没有加锁的改参入口（只有起停 / 重启，`SolutionAssembler.h:123-127`）；断线重连按 `spec.mapFeatures` 重放，现场改的值被冲掉；
   预览模式直接 `pCam->setFeature` 不经 `m_cameraCtrlMutex`（`main.cpp` 预览段）。
5. **参数重放是字母序**（`CameraSpec.h:24` 的 QMap）：OffsetX / OffsetY 先于 Width 写，GenICam 的 ROI 约束下会失败；像素格式 / ROI 变化还撞「池只建一次」（`PluginCamera.cpp:162-169`）。
6. **触发延时 / 边沿**：`TriggerDelay` 若放 features 会在 `TriggerMode=On` 之前写；`TriggerActivation` 写死 RisingEdge（`SolutionAssembler.cpp:97`）。
7. **一次运行只有一帧**（`StationRunner.cpp:211-228`），软触发只打第一台相机；多帧采集要新的帧组层，并进 `FramePoolPlan` 记账。
8. **没有设备页 / 工位页**（`09界面/README.md:9` 规划了没建）；**没有 IO / 光源抽象**（`IoAbi` 等一概不存在）。
9. 清单与构建的坑：S2-a 清单写的 `-tc="真机*"` 在 Windows 上一例都匹配不到、退出码 0（记忆 doctest-chinese-filter-matches-nothing）；
   真机用例在 `-ts=hik_real --no-skip` 下才跑；`quartz_cam_fake` 不是 `quartz_tests` 的依赖（干净克隆上只建测试目标会缺假相机插件）。

## 1. 子阶段

| 段 | 内容 | 硬件 | 验收 |
|---|---|---|---|
| **C0** 连通与清单 | 网口改好后：枚举 → 打开 → 取 3 秒；S2-a / S2-b 清单改用 ASCII 选择器（`-ts=hik_real --no-skip`）；`quartz_cam_fake` 进 `quartz_tests` 依赖 | 海康 | 真机用例两遍都过 |
| **C1** 真机清单基线 | S2-a 自动步 1–4、6–8，S2-b 3、6（1 h 长跑）；先在 main 构建上跑一遍留基线，再在修好的分支上跑 | 海康 | 两份清单自动步逐条有判定；时间戳单位定论 |
| **C2** 帧龄用主机时刻 | 插件回调里 `nTsUs` 改取主机单调时钟（到达时刻），插件交来的厂商时间戳原样存进新字段 `nDeviceTsUs`（`RawFrame` 与 `abi::Frame` 末尾各加一个）；队列过期、帧龄统计、长跑判据、端到端时延、掉线判据自动全对 | — | 假相机加「纪元」时间戳模式（`DeviceClock=epoch`），先红后绿 |
| **C3** 接口 1.1 与像素格式 | 加载器放宽为「≥ 1.0 大小 + 新指针判空」；`QuartzRawFrameC` 尾部加 `nPixelFormat` / `nValidBits`（插件次版本 ≥ 1 才读）；建帧支持 Mono16（`uint2`）与 RGB 平面（`GenImage3Extern` + 块引用计数）；海康放开 Mono10 / Mono12（非 Packed）；假相机支持 Mono16 / RGB | 海康（Mono12 真机） | 旧插件照常加载；三种格式建帧用例；真机 Mono12 出 16 位帧 |
| **C4** 在线改参、设备页、工位页 | 函数表尾部加 `getFeatureInfo`（类型 / 范围 / 步长 / 枚举项 / 读写）；`SolutionAssembler::setCameraFeature` 在相机控制锁下改并同步到运行中的 spec；重放顺序固定（PixelFormat → Width → Height → OffsetX → OffsetY → 其余）；ROI / 像素格式变化走「重建相机对象」；方案 setter（相机参数、工位相机与触发）+ 审计 + 权限；工位触发加 `activation` / `delayUs` 进触发序列；新增 `09界面/设备页`（枚举、打开、实时预览、按范围改参、应用到方案 / 恢复方案值）与 `工位页`（工位 ↔ 相机 ↔ 触发绑定表） | 海康 | 真机改曝光即时生效、重连后不回退；ROI 改了能重建；页面冒烟截图 |
| **C5** 通用 GenICam（⑥） | 内置 `HalconAcqCamera : ICamera`（与 SimCamera 同层，链 HALCON，不做成插件）：品牌 `GenICam`，`interface`（缺省 GenICamTL）/ `device`；参数透传 `set_framegrabber_param`；取图线程 `grab_image_async` → 拷进池块（Mono8 / uint2 / RGB）；用 HALCON **文件接口**跑全链用例 | 装好接口后用海康 GenTL 驱动真机 | 文件接口 8 位 / 16 位 / 彩色全链用例；真机（接口装好后）取图 |
| **C6** IO、光源与多帧采集 | 第二类设备插件 C 接口 `IoAbi.h`（输入沿回调、输出、光源通道亮度 / 频闪）+ 设备宿主（绝不 FreeLibrary）+ 假 IO / 光源插件（输出回环到输入）；工位触发加 `Io` 模式；结果输出与塔灯映射；**多帧采集序列**（工位 `capture.steps`：每步相机参数 + 光源状态 → 软触发 → 收帧），N 帧成一个帧组跑一次流程；图像源加「帧序号」；帧组进 `FramePoolPlan` | 海康（曝光阶梯序列真机） | 假设备全链用例；真机 3 步曝光阶梯出 3 帧、亮度递增 |
| **C7** 动手步骤与验收 | 攒下的动手步骤一次走（S2-a 5、9，S2-b 1、2、4、5）；验收记录 `docs/验收记录-M9.md`；相机块 PR | 海康 + 用户动手 | 清单全部有判定 |

顺序：C0 / C1 等网口；网口没好之前按 C2 → C3 → C4 → C5 → C6 推进，网口一好插入 C0 / C1（C1 的基线在 main 构建上跑，与分支改动无关）。

## 2. 裁定（M9-a …）

- **M9-a**（C2 实做时改定）`nTsUs` 统一成主机单调时钟：插件相机取回调到达那一刻；厂商时间戳改存 `nDeviceTsUs`（`RawFrame` 与 `abi::Frame` 末尾各加一个）
  — 勘察发现 `nTsUs` 的全部使用方（队列帧龄、端到端时延、本地试跑的帧身份键、掉线判据）要的都是主机钟，没有一处依赖厂商纪元；
  比起「另加主机时刻字段、nTsUs 仍是厂商值」，这样所有使用方自动正确，也不用给漏设新字段的建帧点留兜底 — 代价：`abi::Frame` 尾部多一个字段（只追加，旧算子插件读前面的字段不受影响；仍建议同次构建）
- **M9-b** 相机接口升 1.1：加载器改「`nStructSize ≥ 1.0 大小`」，1.1 新函数指针用前判空；`QuartzRawFrameC` 靠插件次版本决定读不读尾部字段（结构体本身没有大小字段，加不了） — 现场换驱动不必整套重编的初衷不变 — 代价：宿主要按插件次版本分支读帧结构
- **M9-c** 彩色帧用平面 RGB（插件把像素解交织成三个平面放进同一块），`GenImage3Extern` 三个指针各挂释放回调，块带引用计数、三次都释放才归还；**释放次数用一条用例实测 HALCON 的真实行为**，不按猜 — 零拷贝且不怕通道被单独留用 — 代价：块登记要带计数
  （C3 实测：`GenImage3Extern` 的释放回调**每个通道各调一次**——用例单独留住绿色通道，帧放掉后块仍在用、绿色通道放掉才归还，引用计数设计成立）
- **M9-d** 海康只放开非 Packed 的 Mono10 / Mono12（按 16 位容器、低位对齐，`nValidBits` 记 10 / 12）；Packed 格式明确拒绝并提示改非 Packed — 解包要额外拷贝与 SDK 转换，这台相机非 Packed 就够 — 代价：带宽多用约 1/3
- **M9-l**（C4a 补）预览统一走装配层 `beginPreview / endPreview`（设备窗口与运行画面共用）：进预览摘下检测取流、关触发、按预览回调取流并记下「在预览」；
  断线重连照样接预览；`startAll` 跳过在预览的相机；退预览时**产线在跑才**接回检测；停机与重装配清掉预览。预览帧不另加帧账行 — 预览期间这台相机的检测取流是停的，
  工位队列那几块空着，预览桥 1 块 + 窗口显示 1 块落在其中 — 原来在 main 里直接摆弄相机的三处隐患（不经控制锁、重连后预览无声中断、退预览总把相机拉起来）一并消掉；代价：无
- **M9-k**（C3 补）海康插件这一轮不放开彩色（Bayer / RGB），彩色链路由假相机与通用 GenICam（文件接口喂彩色图）验 — 手上只有黑白相机，海康的解马赛克 / 转换代码写了也验不了，宁可明确拒绝 — 代价：接彩色海康相机时要补这一段并真机验
- **M9-e** 通用 GenICam 做成内置 `ICamera`（与 SimCamera 同层）而不是插件 — 相机插件不链 HALCON 是既有约定；HALCON 取来的图归 HALCON 所有，本来就要拷进池块 — 代价：主程序依赖 HALCON 采集接口 DLL 时只在用到时加载（open_framegrabber 动态加载接口），没装接口只影响该品牌
- **M9-f** 改参分两类：**即时参数**（曝光、增益、触发延时等不改负载大小的）在相机控制锁下直写并同步到运行中的 spec；**结构参数**（PixelFormat、Width、Height、OffsetX、OffsetY、Binning 等改负载的）走「保存到方案 → 重建相机对象」 — 池只建一次的约束不动 — 代价：改 ROI 时画面断一下
  （C4a 实做：`SolutionAssembler::setCameraFeature` 在相机控制锁内直写，成功后 `rememberFeature` 记进相机自己的 spec 与装配器的 `CameraRuntime::spec`；
  相机的 spec 从此只在控制线程读写——采集回调要的看门狗周期改为 startGrab 时算好存原子量）
- **M9-g** 参数重放顺序固定：PixelFormat → Width → Height → OffsetX → OffsetY → 其余按字母序；写 Width / Height 前先把 Offset 置 0 — GenICam 的 ROI 约束要求先缩后移 — 代价：无
- **M9-h** 光源不做流程节点，放在「工位光源预设」与「多帧采集步骤」里 — 流程节点在取图之后才跑，照不亮它正在处理的那一帧 — 代价：计划里的 `LightControl` 节点改成工位配置（M9-T4 口径调整，记在此处）
- **M9-i** 多帧采集只做软件编排（每步：改参 + 设光源 → 软触发 → 收帧），相机侧 Sequencer 与外部光源控制器频闪同步要真硬件，不在本轮 — 用户只有一台相机、没有光源控制器 — 代价：节拍受每步改参往返限制
- **M9-j** 设备页的改参要权限（新能力 `EditDevice`，工程师 / 管理员），每次写入进审计（旧值 → 新值） — 与判定上下限直改同一套口径 — 代价：操作员只能看

## 3. 风险

- 相机独占：MVS 客户端、别的会话开着相机时打不开 → 每次真机步骤前查占用（`Get-Process MVS*` 与本机其他会话）；长跑 1 h 期间不动相机。
- 海康 SDK 陷阱（CLAUDE.md「海康 MVS」五条）逐条对照：枚举后绝不 FreeLibrary（已守）、打开不强加触发缺省（已守）、定长数组有界转换（已守）、曝光 / 增益别名与自动模式（C4 补 getFeatureInfo 时一并核）、x64 运行时目录（清单 json 已配）。
- GenICamTL 接口要用户装；没装时 C5 只做文件接口全链用例，真机留到装好后补。
- 工作量大：C0–C7 约 7–9 个切片；会话会压缩，交接写在 HANDOFF 第 00000 节。
