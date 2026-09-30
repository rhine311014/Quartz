# 验收记录 — S2-a 相机链路（真海康相机插件）

> 2026-09-05 ZJH。设计：`docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`；计划：`docs/superpowers/plans/2026-09-04-quartz-s2a-camera-chain.md`（末尾有执行后记）。
> 执行方式：subagent-driven-development，八个任务各经实施 → 任务评审 → 修复轮 → 定向复审，最后 opus 全分支终审 + 一波修复 + 定向复审。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | 158 跑 + 1 skip（真机用例默认跳过），1738 断言全过，三遍稳定（基线 123；含另一并行工作流加入的若干条） |
| 警告 | 0（`/W4 /permissive- /utf-8`） |
| 无头回放回归 | `recipes/default.json --frames 20 --fps 20` → `pass=20` |
| 真机验证 | **未完成**——相机所在网口自 09-04 傍晚起物理断开（`MediaConnectState=Disconnected`），见 §5 |
| 本切片提交 | 见计划执行后记的表格；终审修复波 `5f48a40`，复审后控制端补 `af93c27`（11 项：I1 停机等待无条件执行；I2 触发模式不登记看门狗、连续模式周期 ≥ 3 s；I3 插件路径 buildFrame 往返用例；I4 池块规则与 Sim 统一并打日志；I5 清单缺失按系统默认搜索并补测；M4–M11 与文档指针） |

## 2. 真机实测基线（09-04 10:20，链路正常时）

MV-CU120-10GM / DA4634385，4024×3036 Mono8，单帧 11 216 864 B ≈ 11.65 MB，千兆网连续 9.17 fps 零丢包，
触发源 Software/Line0/Line2/Counter0，`TriggerActivation` 仅在 `TriggerMode=On` 时可访问。此基线是设计 §2 与四种触发下发顺序的依据。

## 3. 控制端裁定（12 条）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型：实施 sonnet，T4/T5 评审 opus，其余评审 sonnet；终审 opus | 成本 |
| 2 | 日期按系统时间；跨零点后 DEVLOG 新开当日段 | 无 |
| 3 | 计划里方法名与实际头文件不符时按头文件改，报告写明 | 无 |
| 4 | 相机插件与真机相关用例：真机用例 `doctest::skip()` 默认跳过，`-ts=hik_real --no-skip` 手动跑（09-29 更正：原写 `-tc="真机*"`，Windows 上中文用例名过滤一例都匹配不到、退出码却是 0） | 真机缺陷靠人工验收 |
| 5 | 署名尾行按当前所选模型 | 无 |
| 6 | T1 评审前先修：假插件 `softTrigger` 在 `TriggerMode=Off` 时不产帧（真相机语义；否则定时器线程与调用线程双生产者推 SPSC） | 无 |
| 7 | T2 的 `SetDllDirectoryA(toLocal8Bit)` 是计划自带缺陷，改 W 版；控制端自改自验不派复审（≤15 行） | 无 |
| 8 | T6 池块数：Sim 路径保留派生公式；插件路径取 `max(显式, 派生)` —— **终审 I4 推翻**，见裁定 12 | 多占内存 |
| 9 | T4 的两条 Important（闩锁不在 stopGrab 复位；单生产者约束未写进 ABI）与五条同文件 minor 并入 T5 | T5 diff 变大 |
| 10 | T5 修复轮：排空循环补 `stopRequested()`；为 Critical 补两条回归用例（用例数 144→146）；复现参数改「池 8 块 × handler 500 ms」（4 块 × 50 ms 撞不到 3 s 超时） | 用例数与计划差 2 |
| 11 | T7 修复轮：回调计数 `nInCallback` + `hikStopGrab` 有界等待 2 s，只剩「`MV_CC_StopGrabbing` 后无新回调」一条弱假设；陷阱③四字段以「用户名参与 open 匹配 + 开机日志」落真用途 | 真机若语义不同，有界等待以 Error 日志暴露 |
| 12 | 终审一波修复：I1–I5 + 若干 minor；I2 用既有 `m_bTriggerMode` 判定（触发模式只装 CrashGuard 不登记看门狗）；I4 统一为 Sim 规则「显式者胜 + 消费工位数」；I5 宿主保持品牌无关，「清单缺失 → 系统默认搜索顺序」改设计措辞并补测 | 返工一轮 |

## 4. 评审链与结论

| 任务 | 评审 | 结论 | 修复 |
|---|---|---|---|
| T1 C-ABI + 假插件 | sonnet | 通过（0 C / 0 I） | 评审前一轮（裁定 6） |
| T2 插件宿主 | sonnet | 通过（1 I 计划自带） | 控制端一行（裁定 7） |
| T3 CameraSpec | sonnet | 通过（0/0） | — |
| T4 PluginCamera | opus | 通过（0 C / 2 I / 8 M） | 并入 T5（裁定 9） |
| T5 采集线程 | opus → sonnet 复审 | 需修 → 通过 | C1 排空循环缺 `stopRequested()`：实测 `stopGrab` 3003 ms 超时强杀并漏 1 块 → 修后 <500 ms |
| T6 装配层 | sonnet | 通过（0/0/4 M） | — |
| T7 海康插件 | sonnet → sonnet 复审 | 需修 → 通过 | C1 回调线程与销毁无同步 → 计数 + 有界等待 |
| T8 收尾 | — | — | 实施者发现「§16」在架构设计而非 S1 设计，已更正 |
| 终审 | opus | 一波修复后可验收（0 C / 5 I / 12 M） | 5f48a40 一波修完 11 项，I2/I4 经 git stash 验证 RED→GREEN |
| 终审复审 | opus | 通过；1 条 Important（两标志机窄交错可留僵尸看门狗登记）由控制端一行修复 `af93c27`：stopGrab/close 无条件注销 | |

## 5. 人工验收清单（需真机，链路恢复后逐条走）

冒烟前先删 `build/Debug/recipes/assets/`（或 `build/Debug/assets/`）里的形状匹配 `.shm` 缓存：T6 冒烟曾因一份早上遗留的模型文件得到 `pass=11/28`，删掉后恢复 `pass=20`（终审分诊 ⑰，模型指纹校验转工具库工作流）。

| # | 步骤 | 预期 | 对应自动用例 |
|---|---|---|---|
| 0 | `Get-NetAdapter` 看承载 192.168.99.250 的网口 `MediaConnectionState` | Connected；`ping 192.168.99.253` 通 | — |
| 1 | `build/Debug/quartz_tests.exe -ts=hik_real --no-skip`（跑两遍；09-29 更正，见 §1 第 4 行） | 枚举到 `MV-CU120`，3 秒 ≥ 20 帧，4024×3036，`nUsed==0` | `TestHikCamera` 真机用例 |
| 2 | `build/Debug/quartz.exe --headless --solution recipes/hik.json --frames 30` | `runs>0`，退出码 0，日志无 ERROR | `TestTriggerWiring`（连续模式序列） |
| 3 | 用帧间隔核对 `nHostTimeStamp` 单位 | 相邻帧 `nTsUs` 差 ≈ 1e6/fps（毫秒假设成立）；若差 ≈ 1e3/fps 则改 `HikCamera.cpp` 一行去掉 ×1000 | — |
| 4 | 方案改 `trigger.mode = "Software"`，无头 `--frames 5` 跑软触发 | 每次 `softTrigger` 出一帧；看门狗**不**登记 `cam:Cam1`（终审 I2） | `TestPluginCamera` 触发模式用例 |
| 5 | 软触发后不给帧（拔网线再触发） | 产 NG 超时记录，`nTimeouts++`（D-S2-2） | `TestStationRunner` 超时用例 |
| 6 | 方案改 `trigger.mode = "Hardware"` | 配置下发成功；30 秒不出帧；切回 Continuous 立刻出帧（D-S2-1 降级验收） | `TestTriggerWiring` 硬触发序列 |
| 7 | 连续模式取流中 `stopAll` | 停机 < 1 s，日志无「callback still in flight」 | T7 C1 修复 |
| 8 | 界面起 `recipes/hik.json`，缩放窗口、启停两次 | 画面刷新、无残影、进程不崩、`logs/crash/` 无新目录 | — |
| 9 | 拔网线 | S2-a 只要求：日志有错误、进程不崩；自动重连是 S2-b | — |

## 6. 遗留（终审分诊后延后到 S2-b）

② 假插件停机三行重复；④ 空品牌名未拒；⑨ CameraSpec 补充校验无用例；⑮ 闩锁复位只间接覆盖；⑯ 单次 handler > 2000 ms 饿看门狗（S2-b 定周期时看）；⑳ Sim 的 Software/Hardware 分发无用例；M8 同⑯；M10 同②；M12 插件 include 目录暴露 Qt 头（只暴露 `CameraAbi.h` 更贴合 C 边界意图）；⑦ 后三条（主版本不符/结构不符/重复品牌）需造畸形 DLL；⑰ 模型缓存指纹校验（转工具库工作流）。
已 drop：③ 基线用例断言数漂动；⑤ 五段 reject 各不相同；⑫ 报告措辞；⑬ 不可达回滚保留防御；⑱ 外来提交；㉒ 硬触发的 Sim 相机不出帧更诚实。

## 7. 执行环境备注

同一工作树上有另一会话并行做工具算子工作流（斑点、浓淡），提交交错；共享的 `src/tests/CMakeLists.txt` 曾被写覆盖一次（T6 代理核对后重加）。本切片所有提交只 `git add` 具体路径。子代理被流看门狗判停 5 次（均在读大文件时），均恢复同一代理续做，无工作丢失。
