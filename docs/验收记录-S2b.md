# 验收记录 — S2-b 相机监视与长跑

> 2026-09-05 ZJH。设计：`docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（§5.4/§7/§8/§10/§11/§12 归 S2-b）；计划：`docs/superpowers/plans/2026-09-05-quartz-s2b-supervisor-stats-soak.md`。
> 执行方式：subagent-driven-development，六个任务（T1 RuntimeStats 与相机级启停、T2 CameraSupervisor 掉线重连、T3 AlarmBridge 告警桥、T4 StatsPanel 统计面板、T5 `--soak` 长跑判据、T6 本收尾）各经实施 → 任务评审 → （T2 一轮修复）→ 复审。台账：`.superpowers/sdd/2026-09-05-quartz-s2b-supervisor-stats-soak/progress.md`。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | 178 跑 + 1 skipped（真机用例默认跳过），**178 passed / 0 failed**，2156 项断言全过；3 遍稳定（本任务新增 `TestCameraSupervisor.cpp` 整链集成用例后从 177→178）。执行期间一度看到 `TestOcr.cpp` 1 条失败——并行会话「工具库」任务在途未提交代码（`src/06检测工具/16OCR/*`），与 S2-b/相机链路零交集，该会话随后自行修复并提交（`95982ce`），本文档口径按修复后的最终全绿结果 |
| 警告 | 0（`/W4 /permissive- /utf-8`，`quartz`/`quartz_tests` 及全部插件全量构建） |
| `--soak 5` 假相机连跑 | `result=pass`，退出码 0，30 条 `soak` 采样、8944 帧、平均 fps≈29.8、六条判据全 ✓（首尾数据见下；§7 有首次尝试被打断的完整记录） |
| 真机 1 小时 `--soak 60` | **待链路恢复**——网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`，与 S2-a 相同，见 `docs/验收记录-S2a.md` §5 |
| 本切片提交 | 见 §3 评审链各任务提交号；T6 见 `2cef9e6`；终审修复波见文末 §4 |

**`--soak 5` 首尾各 3 条 `soak` 行**（贴自 `task-6-report.md` §2，终审 I3 要求不再只引用）：

```
soak t=10 frames=299 fps=0.0 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=44 wdAlarms=0
soak t=20 frames=598 fps=29.9 lost=0 pool=1/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=30 frames=896 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
...
soak t=280 frames=8348 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=290 frames=8646 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=300 frames=8944 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
```

六行总表（这次跑在终审修复波之前，判据④尚是修复前的纯帧龄口径，未印 `expired=`；本波修复后的 `--soak 1` 冒烟结果见文末新增的「终审」一节）：

```
① 崩溃目录：首=0 末=0 ✓
② 池借不到：0 / 总帧 8944 = 0.0000% ✓
③ 队列丢弃：前半段增量=0 后半段增量=0 ✓
④ 帧龄：峰值 1793 us / 上限 500000 us ✓
⑤ RSS：基准(#3)=45.18MB 末值=45.29MB 增长=0.2357% ✓
⑥ 看门狗 Alarm：末值=0 ✓
```

## 2. 控制端裁定（Ruling 1–7）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型：T1/T2/T5/T6 sonnet（有完整用例与接口）、T3 sonnet、T4 sonnet（界面无自动化用例，闸门 = 零警告 + 全量绿 + 冒烟 + 人工验收）；T2 评审 opus（线程 + 状态机），其余评审 sonnet；终审 opus | 成本 |
| 2 | 日期 2026-09-05，注释 `20260905 ZJH`；用例基线以实测为准（另一会话并行加用例） | 无 |
| 3 | 共享文件纪律同 S2-a：只 `git add` 具体路径、改前重读、最小 Edit；`.tmp_test` 用 `s2b-<task>` 子目录 | 无 |
| 4 | T1 计划缺口：brief 只在第一条用例 `loadAll` 工具插件，后两条用 `makeDefault()`（带模板节点）不加载会装配失败——三条用例都补 `loadAll` | 无 |
| 5 | T1 评审 minor ①②③ 并入 T2（都在 `SolutionAssembler`，T2 本就要改它）：① 注释写明 `collectStats()` 不与自身并发调用；② `build()` 时问一次 `getFeature("Model")` 填 `CameraRuntime.strModel`，`collectStats()` 插件分支取用；③ 抽 `cameraNotFound(str)` 辅助去掉两处重复文案。④ for 循环 `const auto&`、⑤ 用例未用的 `<QElapsedTimer>` 两条 drop | 无 |
| 6 | T2 评审（opus）Needs fixes 后的修复轮 1 裁定：C1 加 `m_bAborting` 协作取消 + 每轮最多一次重启（多相机同时掉线时避免 `stopAll()` 因巡检线程卡在慢重启里被强杀而永锁 `m_cameraCtrlMutex`）；I1 `add()` 播种 `nStartedGrabUs` 为 `now()` + 补测试钩子 `seedStartedGrabForTests`；I2 `PluginCamera::onFrame` 改记主机 `nowUs()`（不用厂商时间戳，两者纪元不同源）；I3 `m_statsMutex` 护跨线程回调赋值；I4 每台相机之间额外 `beat()` 一次；M1/M2 顺手修，M3/M4 不动，M5（重启成功即清 attempt）留到 soak 观察 | 返工一轮 |
| 7 | T2 复审后分诊：过期注释 ⑥（`CameraSupervisor.cpp:190`）并入 S2-b T6 收尾一并改写；其余 minor（⑦–⑱）与 S2-a 复审遗留 M12/M6/I5/S2-a⑯ 一并进本文档 §6 遗留 | 无 |

## 3. 评审链与结论

| 任务 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|
| T1 RuntimeStats 与相机级启停拆分 | sonnet | 通过（0 C / 0 I / 5 M，minor ①②③ 并入 T2，④⑤ drop，裁定 5） | `42dd048`，161 跑 + 1 skip，3 遍稳定 |
| T2 CameraSupervisor 掉线重连 | opus | opus 需修 → 修复轮 1 → opus 复审通过（0 C / 0 I / 4 M，M3/M4/M5 留观察） | C1 巡检不可取消（多相机断网串行重启 4–6 s/台，超巡检停机上限即永锁相机控制锁，`stopAll()` 挂死）；I1 起流时刻未播种（判据窗口误判）；I2 厂商时间戳与 `steady_clock` 纪元不同源（判据永远算不出真实差值）；I3 状态回调指针跨线程无锁赋值 UB；I4 每轮只喂一次狗（慢重启期间可能被巡检线程自己的看门狗登记误判）。修复见裁定 6。`ae327bd` + `8959c75`，167 跑 + 1 skip，3 遍稳定 |
| T3 AlarmBridge 告警桥与超时节流 | sonnet | 通过（0 C / 0 I / 2 M：⑪ 错误早退分支未显式 `setCallback(nullptr)`——`shutdownFoundation` 的 join 已保证安全；⑫ 无突发超时/恢复的 `StationRunner` 集成用例——brief 自限） | `bf37639`，170 跑 + 1 skip |
| T4 StatsPanel 统计面板与界面标红 | sonnet（闸门 = 零警告 + 全量绿 + 两条界面冒烟 + 人工代码走查，界面无自动化用例） | 通过（0 C / 0 I / 2 M：⑬ 面板高度取视图一半无边距；⑭ 块字节无单位换算） | `8876e0f`，170 跑 + 1 skip（不减），两条界面冒烟（缺省方案、`hik.json` 未接真机的装配失败提示）均通过 |
| T5 `--soak` 无头连跑与六条判据 | sonnet | 通过（0 C / 0 I / 4 M：⑮ `soakVerdict` 无符号差分无单调守卫——当前计数器均累计型；⑯ RSS 双零静默通过；⑰ `softTrigger` 循环两处近似重复；⑱ exit 7 路径仅代码审阅） | `b7688e0`，177 跑 + 1 skip，3 遍稳定，`--soak 1`（缺省刹车盘方案）实跑 60 秒六条判据全 ✓ |
| T6 收尾（本任务） | — | 整链集成用例 GREEN（验证 T1–T5 落地的重连链，非新功能）；`--soak 5` 假相机连跑 `result=pass`；文档四份 + `CameraSupervisor.cpp` 过期注释一处 | 见文末提交 |

## 4. 终审（opus）

> opus 对整条 S2-b 分支（`00c4324..2cef9e6`，T1–T6 全部提交，排除并行会话的工具库改动）做的独立终审。台账 `progress.md`「Final review (opus)」行：**Needs rework**——2 Critical / 5 Important / 9 Minor（M1–M9）。同一轮里 T6 收尾本身的文档/用例也先被挑出 3 处文字问题（`Ruling 9`），与终审的实质性发现并成一波（`Ruling 10`）一次改完。本节逐条记一句话结论与本波修复去向；代码+文档提交 `54d8a55`（第二条 commit 只改本文档，把这份提交号从占位符回填到下表，不使用 `--amend`）。下表的 M1–M9 是本轮终审独立给出的编号，与 §2 Ruling 6 里 T2 修复轮 1 内部的 M1–M5、§6「遗留」里的 ①–⑱ 是两套不同的编号体系，同名不同指，请勿混淆。

| # | 一句话 | 处理 |
|---|---|---|
| C1 | `collectStats()` 在非控制线程调 `PluginCamera::isConnected()`，与监视线程 `restartCamera()` 的 `close()/open()` 并发摸同一个 SDK 句柄，真机上是未定义行为 | 已修复，`54d8a55`——`strState` 改只读监视器落盘的 `rt.strState`，`collectStats()` 不再问插件；`attachSupervisor()` 的 `m_pSupervisor->start()` 失败分支补 `rt.strState="Offline"` |
| C2 | 监视线程若在 `restartCamera()` 里被 `WorkerHost::stop()` 超时强杀，`m_cameraCtrlMutex` 永久上锁，`stopAll()`（进而界面「停止」按钮/主线程）无超时地等这把锁，永久挂死 | 已修复，`54d8a55`——`stopAll()` 改 `tryLock(3000)`，拿不到只记一条 `QZ_LOGF` 并跳过停相机，工位停止不受影响照常执行 |
| I1 | 无帧判据判定掉线时，`StatsPanel`/`RailBar` 仍显示 `Connected`（`collectStats()` 现查 `isConnected()` 与判据实际使用的状态不是同一份真相） | 随 C1 一并修复，`54d8a55`——`strState` 单一真相来源之后，两处显示与判据天然一致 |
| I2 | 离线期间点「停止」后，`RailBar` 红「!」永久残留——监视器随 `stopAll()` 销毁，不会再有恢复回调去清它 | 已修复，`54d8a55`——`MainWindow::onToggleRun` 停止成功分支主动清全部工位告警 |
| I3 | §11「重连后 feature 被重放」零断言——集成用例的方案 features（`Width:64,Height:48`）与假相机默认值完全相同，回读测不出重放与否 | 已修复，`54d8a55`——改用 `96×72`（与假相机默认不同）+ 断开期间扰动 `AcquisitionFrameRate`，重连后三项特征回读断言 |
| I4 | §8-3 相机侧高频错误未节流——`PluginCamera::log()` 逐帧 Warn/Error 会在掉线/超时期间把 Logger 队列刷满 | 已修复，`54d8a55`——`PluginCamera` 加实例级 `LogThrottle`（1 s 窗口），Warn/Error 节流，Debug/Info 不节流 |
| I5 | soak 判据④只看 `nMaxAgeUs` 峰值，队列过期帧从未被这个字段看到，全程批量过期仍可能判 pass | 已修复，`54d8a55`——`SoakSample` 新增 `nQueueExpired`，判据④补「过期帧占比 < 0.1%」子判据，`soak` 行追加 `expired=` |
| M1 | `startCameraLocked()` 的 `m_mapFanout[strCamera]` 用 `operator[]`，找不到键会静默插入空 vector，与 `collectStats()` 无锁遍历同一张表存在理论竞态 | 已修复，`54d8a55`——改 `find()` + 判空，不再有结构性修改 |
| M2 | 人工验收清单第 6 条把 60 分钟长跑写成「60 条 `soak` 行」，实际应为 360 条（每 10 秒一条，60 分钟 ×60/10=360） | 已修复，`54d8a55`——本文档 §5 已改 |
| M3 | 离线文案 `nAttempt` 可能是 0（监视器启动失败直接置 Offline 时），显示「第 0 次」不通顺 | 已修复，`54d8a55`——`StatsPanel.cpp`/`MainWindow.cpp` 两处离线文案改 `std::max(1, nAttempt)` |
| M4–M7、M9 | 台账 `progress.md` 的终审记录以「M1–M9」合记，未逐条展开一句话文本 | 本波未展开、未选中处理——`Ruling 10` 只把 M1/M2/M3 与下面 M8 四条纳入本波修复范围，其余五条未定性，视同随 §6 遗留的历史 minor 池一并 defer，留待后续整理提交时补齐台账原文再逐条处理（本行是如实记录这一空缺，不是虚构五条内容） |
| M8 | `collectStats()` 并发注释写「唯一调用方是界面定时器 / soak 循环」，与实际存在的第三个调用点（`onCameraLinkChanged` 链路回调槽）不符 | 已修复，`54d8a55`——注释改「只在一条线程上串行调用（界面定时器 / 链路回调槽 / soak 循环都在主线程或无头控制线程）」，如实列出三个调用点并说明为什么互不并发 |

T6 自身评审另发现的 3 处文字问题（`Ruling 9` 并入本波一起改，均属本文档自身）：

| # | 一句话 | 处理 |
|---|---|---|
| T6-a | 裁定表 Ruling 1 误写「无终审」，与台账 `progress.md` Ruling 1 原文「…终审 opus」不符 | 已修复，`54d8a55`——本文档 §2 Ruling 1 改回「终审 opus」 |
| T6-b | 评审链 T2 行把复审模型写成 sonnet，实际台账记录复审也是 opus | 已修复，`54d8a55`——本文档 §3 T2 行改「opus 需修 → 修复轮 1 → opus 复审通过」 |
| T6-c | §1/§6（原编号）只引用 `task-6-report.md` 的首尾 soak 数据与六行总表，未贴原文 | 已修复，`54d8a55`——本文档 §1、§7 均已贴入原文 |

外加集成用例 minor 一处：`TestCameraSupervisor.cpp` 帧继续增长断言前少一处 `isEmpty()` 守卫，与前面三处 `waitUntilTrue` lambda 的守卫风格不一致——已修复，`54d8a55`。

**遗留分诊**（按本轮终审结论更新；②③ 是 S2-b Task 1 评审的 minor 编号，⑥ 是 Task 2 复审延后项编号，⑪ 是 Task 3 评审 minor 编号）：
- **②③⑥⑪ 已修/安全删除，不再列入遗留**：② 插件相机 `strModel` 为空——T2 已把 `build()` 时 `getFeature("Model")` 填 `CameraRuntime.strModel` 折进代码；③「相机 %1 不存在」两处重复——T2 已抽 `cameraNotFound()` 折进代码；⑥ `CameraSupervisor.cpp:190` 过期注释——T6 已改写；⑪ `AlarmBridge` 错误早退分支未显式 `setCallback(nullptr)`——终审复核确认 `shutdownFoundation()` 的 join 已经保证安全，是纯防御性缺口，判定不需要代码改动，从遗留移除（②③⑥ 三条此前就已经不在 §6 遗留列表里，这里只是终审确认其去向；⑪ 是本轮唯一实际从列表移除的一条）。
- **其余保留，标 defer**：§6「遗留」列出的 ⑦⑧⑨⑩⑫⑬⑭⑮⑯⑰⑱ 与 S2-a 复审遗留 M12/M6/I5/S2-a⑯ 均维持原判——本波终审未推翻其中任何一条的既有分诊结论，继续 defer，不在本波处理范围内。

**修复轮 2 重跑 `--soak 1` 冒烟**（`recipes/soak_fake.json`，验证 I5 判据④新口径与 `expired=` 字段确实生效；复审 M7 指出本节与 `fix-wave-report.md` §3 此前各贴了一次不同批次的输出——帧龄峰值分别是 1612us/1306us，数值不同是因为两次是独立的两次运行，soak 场景下帧龄峰值本就随线程调度小幅波动，不代表结果不稳定，但两处贴不同批次的输出会让人怀疑数据被篡改，容易误导；本节与 `fix-wave-report.md` §3 现在贴的是同一次运行的同一份输出，往后如再重跑，两处需一并同步替换）：

```
soak t=10 frames=299 fps=0.0 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=44 wdAlarms=0
soak t=20 frames=597 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=30 frames=895 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=40 frames=1193 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=50 frames=1491 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=60 frames=1789 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 expired=0 maxAgeMs=1 rssMB=45 wdAlarms=0
station 假相机工位 runs=1789 ok=1789 pass=1789 notOk=0 aborted=0 timeouts=0 avgUs=149 pushed=1789 popped=1789 dropped=0 expired=0 peak=1
① 崩溃目录：首=0 末=0 ✓
② 池借不到：0 / 总帧 1789 = 0.0000% ✓
③ 队列丢弃：前半段增量=0 后半段增量=0 ✓
④ 帧龄：峰值 1462 us / 上限 500000 us；过期帧：增量 0 / 总帧 1789 = 0.0000% ✓
⑤ RSS：基准(#1)=45.06MB 末值=45.13MB 增长=0.1454% ✓
⑥ 看门狗 Alarm：末值=0 ✓
result=pass
```

退出码 0（`EXIT=0`）。6 条 `soak` 行（t=10 至 t=60，1 分钟 ×6/10s），`soak` 行与判据④摘要均已印出 `expired=`/「过期帧」字样，判据④新口径确认生效。

**本波修复提交**：`54d8a55`（代码 + 文档一并提交，含本节与 §2/§3/§5 的文字修正）；本节内出现的 SHA 由第二条 commit（只改本文档）回填，不使用 `--amend`。


**修复波复审**：轮 1（opus）发现本波引入两条 Important——`rt.strState` 从不复位（掉线时停止、再启动后统计面板永久假红）与 `PluginCamera::log()` 节流的单线程前提被 `hikStopGrab` 控制线程的 Error 证伪——加六条 minor；轮 2 修复 `4f30873`（`attachSupervisor` 开头复位状态、`m_logMutex` 护节流、Offline 文案、判据④注释、用例失败原因断言、`--soak 1` 证据重跑对齐），轮 2 复审（sonnet）通过，零新问题。

## 5. 人工验收清单（需真机，链路恢复后逐条走）

冒烟前先删 `build/Debug` 下形状匹配 `.shm` 缓存（`find build/Debug -name "*.shm" -delete`；本切片方案不用形状匹配，习惯保持，S2-a §5 同款教训）。

| # | 步骤 | 预期 | 对应自动用例 |
|---|---|---|---|
| 0 | `Get-NetAdapter` 确认承载 192.168.99.250 的网口 `MediaConnectionState=Connected`，`ping 192.168.99.253` 通 | 链路正常 | — |
| 1 | 界面启动，打开 `recipes/hik.json`，启动运行；物理拔掉相机网线 | 数秒内 `RailBar` 对应工位标红「!」（`● 工位名  !`，红底白字），鼠标悬停 tooltip 显示「相机 Cam1 离线（重连中，第 N 次）」；`StatsPanel`（若已打开）相机分组顶层行与「状态」叶子行同步变红，显示「离线（重连中，第 N 次）」 | `TestCameraSupervisor` 整链集成用例（Fake 插件路径，状态机与回调同一份代码） |
| 2 | 插回网线 | `RailBar` 红「!」在下一次巡检（≤ 500 ms 判据 + 退避重试）后消失、恢复正常配色；状态栏弹出 sticky 提示「相机 Cam1 已恢复（第 M 次重连）」；`StatsPanel` 状态行变回默认色、显示「Connected」 | 同上（`isConnected()` 恢复 → `restartCamera()` 成功 → `nReconnects` 递增路径） |
| 3 | 打开 `StatsPanel`（「统计」浮动按钮），核对四组齐全有值 | 相机组（14 项：状态/型号/序列号/帧数/fps/丢包/池饿/SPSC 丢/重连次数/池总/在用/峰值/借不到/块字节）、队列组（6 项：推入/取出/丢弃/过期/峰值/最近帧龄）、工位组（6 项：runs/pass/notOk/aborted/timeouts/平均 ms）、看门狗组（2 项：周期/状态）均有数字、每秒刷新、折叠状态不被强制展开 | 无（界面无自动化用例，S1-b/S2-b 一贯闸门 = 人工核对 + 代码走查） |
| 4 | 方案改 `trigger.mode="Software"`，触发但相机不出帧（如遮挡镜头或拔线后再触发） | 状态栏弹出「工位 X 软触发超时（累计 N）」sticky 提示，多次超时后累计数字递增（不是每条 `onFlushed` 都重复弹） | `TestStationRunner` 超时用例（数值判据）；界面提示本身无自动化 |
| 5 | 人为制造某 worker 长时间不喂狗（如调试断点卡住） | 状态栏弹出「看门狗告警：`<worker>` 已静默 `<ms>` ms」 | `TestWatchdog`（数值判据）；界面转发无自动化 |
| 6 | 真机 `build/Debug/quartz.exe --headless --solution recipes/hik.json --soak 60` 跑满 1 小时 | 360 条（每 10 秒一条）`soak` 行、六条判据全部 ✓（崩溃目录数不变；池/丢帧 < 0.1%；队列丢弃后半段增量 ≤ 前半段 ×1.5；最大帧龄全程 < 上限且过期帧占比 < 0.1%；RSS 增长 < 5%；看门狗告警数末值为 0），`result=pass`，退出码 0 | `TestSoakVerdict`（六条判据的纯函数用例） |

## 6. 遗留

**S2-b 本轮台账延后**（评审 minor，未在 S2-b 内处理，编号沿台账原文；⑪ 经 §4 终审复核确认安全、已移出本列表，去向见 §4「遗留分诊」）：
⑦ N 台相机同时掉线时重试节奏退化为 N × 单台重启时长（接受的设计代价，代码注释未写明）；
⑧ 单次慢重启仍可能让 `camsup`（监视线程自身的看门狗登记）短暂进 Warn；
⑨ `start()` 在 `m_mutex` 内赋 `m_pHost`（双 `start()` 会自锁，契约本就禁止双 `start()`，用例未覆盖这条契约违反的行为）；
⑩ `m_fnState` 状态回调指针无锁（契约要求 `start()` 前设好，用例未覆盖违反契约的场景）；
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

## 7. 执行环境备注

- 同一工作树上有另一会话并行做「T1 工具算子库」工作流（一维码/二维码/OCR 等检测算子），提交交错；本切片所有提交只 `git add` 具体路径。
- 流看门狗判停：S2-b 期间代理被判停 2 次（延续 S2-a 的计数，S2-a 结束于第 5 次）——T2 代理读文件阶段第 7 次、T4 代理读 `main.cpp` 第 8 次，均无改动丢失，恢复同一代理续做。
- **`--soak 5` 假相机连跑首次尝试被并发构建打断**：本任务执行期间另一会话的 `MSBuild`（`-m` 多进程并行，15 个 worker 进程，22:29:27 起持续运行超过 10 分钟）与本任务的 `--soak 5` 运行窗口重叠；`quartz.exe` 进程已 `LoadLibrary` 加载 `quartz_tool_ocr.dll`（该 DLL 属于并行会话正在改动的工具插件），对方构建在 22:36:03 前后成功重新链接了这个已被本进程加载的 DLL——Windows 下 MSVC `/INCREMENTAL` 增量链接会原地修补已有的 `.dll` 文件，与仍在执行该文件代码的运行中进程之间没有互斥保护，是已知的构建工具风险类别。首次尝试的 `quartz.exe` 进程在 soak 运行到约 90–100 秒（10 条 `soak` 采样中的第 9 条之后）无声终止，Windows 应用程序事件日志、`logs/crash/` 均无对应记录（排除本进程自身逻辑异常：终止前的 9 条采样帧数/fps/池/队列数值全部健康、单调递增，无一条 WARN/ERROR）。按任务约束预案（"若 soak 中途因对方重编导致进程被替换，重跑一次并在报告说明"）处理：15 个 `MSBuild.exe` 进程本身长时间不退出（MSBuild 默认节点复用，进程常驻但不代表一直在编译），改用 CPU 占用与产物 mtime 是否还在变动判断是否仍在活跃构建——确认 `quartz_tool_ocr.dll` 等关键 DLL 已静置数分钟、各 `MSBuild.exe` 累计 CPU 时间不再增长后判定"当前无活跃编译"，随即重跑一次：完整跑满 300 秒，30 条 `soak` 采样无中断，`result=pass`、退出码 0，8944 帧、六条判据全 ✓。首尾各 3 条 `soak` 行（终审 I3 要求贴原文，与 §1 同一份数据）：

```
soak t=10 frames=299 fps=0.0 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=44 wdAlarms=0
soak t=20 frames=598 fps=29.9 lost=0 pool=1/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=30 frames=896 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
...
soak t=280 frames=8348 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=290 frames=8646 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
soak t=300 frames=8944 fps=29.8 lost=0 pool=0/1/0 q=0/1/0 maxAgeMs=1 rssMB=45 wdAlarms=0
```

六行总表：

```
① 崩溃目录：首=0 末=0 ✓
② 池借不到：0 / 总帧 8944 = 0.0000% ✓
③ 队列丢弃：前半段增量=0 后半段增量=0 ✓
④ 帧龄：峰值 1793 us / 上限 500000 us ✓
⑤ RSS：基准(#3)=45.18MB 末值=45.29MB 增长=0.2357% ✓
⑥ 看门狗 Alarm：末值=0 ✓
```
