# 验收记录 — S2-b 相机监视与长跑

> 2026-09-05 ZJH。设计：`docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（§5.4/§7/§8/§10/§11/§12 归 S2-b）；计划：`docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`。
> 执行方式：subagent-driven-development，六个任务（T1 RuntimeStats 与相机级启停、T2 CameraSupervisor 掉线重连、T3 AlarmBridge 告警桥、T4 StatsPanel 统计面板、T5 `--soak` 长跑判据、T6 本收尾）各经实施 → 任务评审 → （T2 一轮修复）→ 复审。台账：`.superpowers/sdd/2026-09-05-quartz-s2b-supervisor-stats-soak/progress.md`。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | 178 跑 + 1 skipped（真机用例默认跳过），**178 passed / 0 failed**，2156 项断言全过；3 遍稳定（本任务新增 `TestCameraSupervisor.cpp` 整链集成用例后从 177→178）。执行期间一度看到 `TestOcr.cpp` 1 条失败——并行会话「工具库」任务在途未提交代码（`src/06检测工具/16OCR/*`），与 S2-b/相机链路零交集，该会话随后自行修复并提交（`95982ce`），本文档口径按修复后的最终全绿结果 |
| 警告 | 0（`/W4 /permissive- /utf-8`，`quartz`/`quartz_tests` 及全部插件全量构建） |
| `--soak 5` 假相机连跑 | `result=pass`，退出码 0，30 条 `soak` 采样、8944 帧、平均 fps≈29.8、六条判据全 ✓（详见 §6 首次尝试被打断的记录与重跑结果、本任务报告 `task-6-report.md` 的完整头尾数据） |
| 真机 1 小时 `--soak 60` | **待链路恢复**——网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`，与 S2-a 相同，见 `docs/验收记录-S2a.md` §5 |
| 本切片提交 | 见 §3 评审链各任务提交号；T6（本次）见文末 |

## 2. 控制端裁定（Ruling 1–7）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型：T1/T2/T5/T6 sonnet（有完整用例与接口）、T3 sonnet、T4 sonnet（界面无自动化用例，闸门 = 零警告 + 全量绿 + 冒烟 + 人工验收）；T2 评审 opus（线程 + 状态机），其余评审 sonnet；无终审（S2-b 无独立终审波，T6 收尾即验收） | 成本 |
| 2 | 日期 2026-09-05，注释 `20260905 ZJH`；用例基线以实测为准（另一会话并行加用例） | 无 |
| 3 | 共享文件纪律同 S2-a：只 `git add` 具体路径、改前重读、最小 Edit；`.tmp_test` 用 `s2b-<task>` 子目录 | 无 |
| 4 | T1 计划缺口：brief 只在第一条用例 `loadAll` 工具插件，后两条用 `makeDefault()`（带模板节点）不加载会装配失败——三条用例都补 `loadAll` | 无 |
| 5 | T1 评审 minor ①②③ 并入 T2（都在 `SolutionAssembler`，T2 本就要改它）：① 注释写明 `collectStats()` 不与自身并发调用；② `build()` 时问一次 `getFeature("Model")` 填 `CameraRuntime.strModel`，`collectStats()` 插件分支取用；③ 抽 `cameraNotFound(str)` 辅助去掉两处重复文案。④ for 循环 `const auto&`、⑤ 用例未用的 `<QElapsedTimer>` 两条 drop | 无 |
| 6 | T2 评审（opus）Needs fixes 后的修复轮 1 裁定：C1 加 `m_bAborting` 协作取消 + 每轮最多一次重启（多相机同时掉线时避免 `stopAll()` 因巡检线程卡在慢重启里被强杀而永锁 `m_cameraCtrlMutex`）；I1 `add()` 播种 `nStartedGrabUs` 为 `now()` + 补测试钩子 `seedStartedGrabForTests`；I2 `PluginCamera::onFrame` 改记主机 `nowUs()`（不用厂商时间戳，两者纪元不同源）；I3 `m_statsMutex` 护跨线程回调赋值；I4 每台相机之间额外 `beat()` 一次；M1/M2 顺手修，M3/M4 不动，M5（重启成功即清 attempt）留到 soak 观察 | 返工一轮 |
| 7 | T2 复审后分诊：过期注释 ⑥（`CameraSupervisor.cpp:190`）并入 S2-b T6 收尾一并改写；其余 minor（⑦–⑱）与 S2-a 复审遗留 M12/M6/I5/S2-a⑯ 一并进本文档 §5 遗留 | 无 |

## 3. 评审链与结论

| 任务 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|
| T1 RuntimeStats 与相机级启停拆分 | sonnet | 通过（0 C / 0 I / 5 M，minor ①②③ 并入 T2，④⑤ drop，裁定 5） | `42dd048`，161 跑 + 1 skip，3 遍稳定 |
| T2 CameraSupervisor 掉线重连 | opus → sonnet 复审 | 需修 → 修复轮 1 → 通过（0 C / 0 I / 4 M，M3/M4/M5 留观察） | C1 巡检不可取消（多相机断网串行重启 4–6 s/台，超巡检停机上限即永锁相机控制锁，`stopAll()` 挂死）；I1 起流时刻未播种（判据窗口误判）；I2 厂商时间戳与 `steady_clock` 纪元不同源（判据永远算不出真实差值）；I3 状态回调指针跨线程无锁赋值 UB；I4 每轮只喂一次狗（慢重启期间可能被巡检线程自己的看门狗登记误判）。修复见裁定 6。`ae327bd` + `8959c75`，167 跑 + 1 skip，3 遍稳定 |
| T3 AlarmBridge 告警桥与超时节流 | sonnet | 通过（0 C / 0 I / 2 M：⑪ 错误早退分支未显式 `setCallback(nullptr)`——`shutdownFoundation` 的 join 已保证安全；⑫ 无突发超时/恢复的 `StationRunner` 集成用例——brief 自限） | `bf37639`，170 跑 + 1 skip |
| T4 StatsPanel 统计面板与界面标红 | sonnet（闸门 = 零警告 + 全量绿 + 两条界面冒烟 + 人工代码走查，界面无自动化用例） | 通过（0 C / 0 I / 2 M：⑬ 面板高度取视图一半无边距；⑭ 块字节无单位换算） | `8876e0f`，170 跑 + 1 skip（不减），两条界面冒烟（缺省方案、`hik.json` 未接真机的装配失败提示）均通过 |
| T5 `--soak` 无头连跑与六条判据 | sonnet | 通过（0 C / 0 I / 4 M：⑮ `soakVerdict` 无符号差分无单调守卫——当前计数器均累计型；⑯ RSS 双零静默通过；⑰ `softTrigger` 循环两处近似重复；⑱ exit 7 路径仅代码审阅） | `b7688e0`，177 跑 + 1 skip，3 遍稳定，`--soak 1`（缺省刹车盘方案）实跑 60 秒六条判据全 ✓ |
| T6 收尾（本任务） | — | 整链集成用例 GREEN（验证 T1–T5 落地的重连链，非新功能）；`--soak 5` 假相机连跑 `result=pass`；文档四份 + `CameraSupervisor.cpp` 过期注释一处 | 见文末提交 |

## 4. 人工验收清单（需真机，链路恢复后逐条走）

冒烟前先删 `build/Debug` 下形状匹配 `.shm` 缓存（`find build/Debug -name "*.shm" -delete`；本切片方案不用形状匹配，习惯保持，S2-a §5 同款教训）。

| # | 步骤 | 预期 | 对应自动用例 |
|---|---|---|---|
| 0 | `Get-NetAdapter` 确认承载 192.168.99.250 的网口 `MediaConnectionState=Connected`，`ping 192.168.99.253` 通 | 链路正常 | — |
| 1 | 界面启动，打开 `recipes/hik.json`，启动运行；物理拔掉相机网线 | 数秒内 `RailBar` 对应工位标红「!」（`● 工位名  !`，红底白字），鼠标悬停 tooltip 显示「相机 Cam1 离线（重连中，第 N 次）」；`StatsPanel`（若已打开）相机分组顶层行与「状态」叶子行同步变红，显示「离线（重连中，第 N 次）」 | `TestCameraSupervisor` 整链集成用例（Fake 插件路径，状态机与回调同一份代码） |
| 2 | 插回网线 | `RailBar` 红「!」在下一次巡检（≤ 500 ms 判据 + 退避重试）后消失、恢复正常配色；状态栏弹出 sticky 提示「相机 Cam1 已恢复（第 M 次重连）」；`StatsPanel` 状态行变回默认色、显示「Connected」 | 同上（`isConnected()` 恢复 → `restartCamera()` 成功 → `nReconnects` 递增路径） |
| 3 | 打开 `StatsPanel`（「统计」浮动按钮），核对四组齐全有值 | 相机组（14 项：状态/型号/序列号/帧数/fps/丢包/池饿/SPSC 丢/重连次数/池总/在用/峰值/借不到/块字节）、队列组（6 项：推入/取出/丢弃/过期/峰值/最近帧龄）、工位组（6 项：runs/pass/notOk/aborted/timeouts/平均 ms）、看门狗组（2 项：周期/状态）均有数字、每秒刷新、折叠状态不被强制展开 | 无（界面无自动化用例，S1-b/S2-b 一贯闸门 = 人工核对 + 代码走查） |
| 4 | 方案改 `trigger.mode="Software"`，触发但相机不出帧（如遮挡镜头或拔线后再触发） | 状态栏弹出「工位 X 软触发超时（累计 N）」sticky 提示，多次超时后累计数字递增（不是每条 `onFlushed` 都重复弹） | `TestStationRunner` 超时用例（数值判据）；界面提示本身无自动化 |
| 5 | 人为制造某 worker 长时间不喂狗（如调试断点卡住） | 状态栏弹出「看门狗告警：`<worker>` 已静默 `<ms>` ms」 | `TestWatchdog`（数值判据）；界面转发无自动化 |
| 6 | 真机 `build/Debug/quartz.exe --headless --solution recipes/hik.json --soak 60` 跑满 1 小时 | 60 条 `soak` 行、六条判据全部 ✓（崩溃目录数不变；池/丢帧 < 0.1%；队列丢弃后半段增量 ≤ 前半段 ×1.5；最大帧龄全程 < 上限；RSS 增长 < 5%；看门狗告警数末值为 0），`result=pass`，退出码 0 | `TestSoakVerdict`（六条判据的纯函数用例） |

## 5. 遗留

**S2-b 本轮台账延后**（评审 minor，未在 S2-b 内处理，编号沿台账原文）：
⑦ N 台相机同时掉线时重试节奏退化为 N × 单台重启时长（接受的设计代价，代码注释未写明）；
⑧ 单次慢重启仍可能让 `camsup`（监视线程自身的看门狗登记）短暂进 Warn；
⑨ `start()` 在 `m_mutex` 内赋 `m_pHost`（双 `start()` 会自锁，契约本就禁止双 `start()`，用例未覆盖这条契约违反的行为）；
⑩ `m_fnState` 状态回调指针无锁（契约要求 `start()` 前设好，用例未覆盖违反契约的场景）；
⑪ `AlarmBridge` 错误早退分支未显式 `setCallback(nullptr)`（`shutdownFoundation` 的 join 已保证不会晚到，纯防御性缺口）；
⑫ 无突发超时/恢复交替的 `StationRunner` 集成用例（brief 自限范围）；
⑬ `StatsPanel` 面板高度取视图高度一半、无边距余量；
⑭ 块字节数指标未做单位换算（原始字节数直接显示）；
⑮ `soakVerdict` 六条判据里累计型计数器差分未做单调性防御（当前实现下均为只增计数器，理论安全）；
⑯ RSS 基准样本与末值同为 0 时判据静默判「增长 < 5%」通过（未特判"双零"这种异常输入）；
⑰ `HeadlessRunner` 里 `softTrigger` 循环两处近似重复实现；
⑱ `--soak` 的 exit 7（判据 fail）路径仅代码审阅、未造出真实 fail 场景回归。

**S2-a 复审遗留分诊**（`docs/验收记录-S2a.md` §6 / `HANDOFF.md` 历史记录延后到本次分诊）：
- **M12**（插件 include 目录暴露 Qt 头，只暴露 `CameraAbi.h` 更贴合 C-ABI 边界意图）→ 不属于 S2-b 范围，转 **S3 前的整理提交**处理。
- **M6/I5**（S2-a 评审留下的补用例项）→ 同上，转 **S3 前的整理提交**一并补齐。
- **S2-a ⑯**（单次 handler > 2000 ms 饿看门狗）→ S2-b 已把这条限制量化清楚：站级 `heartbeatMs` 缺省 2000 ms（`Station.h::nHeartbeatMs`，`StationRunner` 用它登记 `Watchdog` 周期），`Watchdog` 沉默超过 **3× 周期**记 Warn、超过 **10× 周期**升 Alarm（`Watchdog.h` 既有阈值）——单帧 handler 处理时间必须持续超过 3 个心跳周期（6 s）才会真正触发 Warn，正常算子耗时远在此之下。S2-b 未新增独立心跳线程把"喂狗"与"handler 执行时长"解耦，**记为已知限制**（架构代价：极端慢算子仍可能短暂占用喂狗窗口），不在本切片处理。

## 6. 执行环境备注

- 同一工作树上有另一会话并行做「T1 工具算子库」工作流（一维码/二维码/OCR 等检测算子），提交交错；本切片所有提交只 `git add` 具体路径。
- 流看门狗判停：S2-b 期间代理被判停 2 次（延续 S2-a 的计数，S2-a 结束于第 5 次）——T2 代理读文件阶段第 7 次、T4 代理读 `main.cpp` 第 8 次，均无改动丢失，恢复同一代理续做。
- **`--soak 5` 假相机连跑首次尝试被并发构建打断**：本任务执行期间另一会话的 `MSBuild`（`-m` 多进程并行，15 个 worker 进程，22:29:27 起持续运行超过 10 分钟）与本任务的 `--soak 5` 运行窗口重叠；`quartz.exe` 进程已 `LoadLibrary` 加载 `quartz_tool_ocr.dll`（该 DLL 属于并行会话正在改动的工具插件），对方构建在 22:36:03 前后成功重新链接了这个已被本进程加载的 DLL——Windows 下 MSVC `/INCREMENTAL` 增量链接会原地修补已有的 `.dll` 文件，与仍在执行该文件代码的运行中进程之间没有互斥保护，是已知的构建工具风险类别。首次尝试的 `quartz.exe` 进程在 soak 运行到约 90–100 秒（10 条 `soak` 采样中的第 9 条之后）无声终止，Windows 应用程序事件日志、`logs/crash/` 均无对应记录（排除本进程自身逻辑异常：终止前的 9 条采样帧数/fps/池/队列数值全部健康、单调递增，无一条 WARN/ERROR）。按任务约束预案（"若 soak 中途因对方重编导致进程被替换，重跑一次并在报告说明"）处理：15 个 `MSBuild.exe` 进程本身长时间不退出（MSBuild 默认节点复用，进程常驻但不代表一直在编译），改用 CPU 占用与产物 mtime 是否还在变动判断是否仍在活跃构建——确认 `quartz_tool_ocr.dll` 等关键 DLL 已静置数分钟、各 `MSBuild.exe` 累计 CPU 时间不再增长后判定"当前无活跃编译"，随即重跑一次：完整跑满 300 秒，30 条 `soak` 采样无中断，`result=pass`、退出码 0，8944 帧、六条判据全 ✓，详见 §1 与任务报告 `task-6-report.md` 的完整头尾数据。
