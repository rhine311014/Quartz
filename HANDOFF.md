# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-06 00:40
> 触发原因: 里程碑（S2 完成：S2-a 相机链路 + S2-b 监视与长跑；待真机验证）

## 1. 当前任务主题
S2 全部落地并过终审；真机验证因相机链路断开未做；下一步 S3（通信：MC 3E / PC-Link、PLC 读写算子、通信触发、换型）。

## 2. 已完成的关键步骤
- [x] S0-a … S1-b 见各 `docs/验收记录-*.md`
- [x] S2 设计 `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（D-S2-1..4）
- [x] S2-a 相机链路：八任务 + opus 终审修复波 5f48a40 + af93c27；`docs/验收记录-S2a.md`
- [x] S2-b 监视与长跑：六任务 + opus 终审修复波 54d8a55/b85fe54 + 轮 2 4f30873；`docs/验收记录-S2b.md`；两份计划末尾均有执行后记
- [x] 用例 179 跑 + 1 skip（含另一会话工具算子工作流的用例），零警告；`recipes/default.json --frames 20 --fps 20` pass=20；`recipes/soak_fake.json --soak 5` 六条判据全过

## 3. 未完成的工作 (重要!)
- [ ] **真机验证**（需用户先接回相机，网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`）：
  1. 删 `build/Debug` 下形状匹配 `.shm` 缓存；
  2. S2-a 九步（`docs/验收记录-S2a.md` §5）：`build/Debug/quartz_tests.exe -tc="真机*" --no-skip` 两遍、`quartz.exe --headless --solution recipes/hik.json --frames 30`、`nHostTimeStamp` 单位复核；
  3. S2-b 清单（`docs/验收记录-S2b.md` §5）：界面开着拔网线 → 工位红「!」+ 统计面板「离线（重连中，第 N 次）」→ 插回自动恢复；软触发超时与看门狗提示；`quartz.exe --headless --solution recipes/hik.json --soak 60` 六条判据（360 条 soak 行）。
- [ ] S3 前整理提交（S2-a/S2-b 复审分诊 defer 项）：M12 插件 include 目录只暴露 `CameraAbi.h`；M6 次版本拒绝 / I5 126-193 提示补用例；`startAll` 也用 tryLock；`SolutionAssembler.cpp:380` 的 `m_mapFanout[]`；`LogThrottle` 在插件日志上无界（加 `noteOk`/上限）；`CameraSupervisor::start()` 锁内赋 `m_pHost`；`m_fnState` 加锁；N 台同时掉线的重试节奏写进注释
- [ ] S3 设计：brainstorming（通信层 §7.2、通信触发把报文转软触发、换型）
- [ ] 另一会话仍在同一工作树并行做工具算子；提交只 add 具体路径
- [ ] main 领先 origin 80+ 提交未推送；推送需用户明确要求

## 4. 关键文件路径
- `docs/验收记录-S2a.md` / `docs/验收记录-S2b.md`: 裁定、评审链、终审、人工验收清单、遗留
- `src/03相机/`: CameraAbi.h、CameraPluginHost、CameraSpec、PluginCamera、AcquisitionWorker、CameraSupervisor、插件/假相机、插件/海康
- `src/07适配层/AlarmBridge.*`、`src/09界面/运行画面/StatsPanel.*`、`src/10应用/SoakVerdict.*`、`HeadlessRunner.cpp`（`--soak`）
- `recipes/hik.json`（真机）、`recipes/soak_fake.json`（假相机连跑）
- 海康 SDK `E:/DevelopmentTools/HIKMV/MVS/Development`；x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`

## 5. 下次会话应该做什么 (关键!)
1. 问用户相机是否已接回；是 → 按 §3 第一条跑真机验证，结果写进两份验收记录 §1；
2. 做「S3 前整理提交」（§3 第二条，一次提交，附用例）；
3. 用 brainstorming 开 S3（架构设计 §7.2 通信、§14 表 S3 行）。

## 6. 需要用户确认的决策
- 是否推送 main 到 origin。
