# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-05 00:40
> 触发原因: T7 完成、真机链路断开待用户处理；刷新状态防再断

## 1. 当前任务主题
S2-a 相机链路（真海康相机插件）按 `docs/superpowers/plans/2026-09-04-quartz-s2a-camera-chain.md` 用 subagent-driven-development 逐任务执行中。

## 2. 已完成的关键步骤
- [x] 真机探测：MV-CU120-10GM，4024x3036 Mono8，单帧 11.65 MB，千兆网 9.17 fps 零丢包，触发源 Software/Line0/Line2/Counter0
- [x] 用户四条 S2 决策（硬触发无真实信号→降级验收；软触发超时产 NG 并报警；掉线自动重连+界面标红；池 8/队列 4/帧龄 500ms）
- [x] S2 设计 `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（03d114d），分 S2-a 相机链路 / S2-b 监视长跑
- [x] S2-a 计划（64ec2e0），八个任务，用例 123→148
- [x] Task 1 C-ABI + 假相机插件：c8cc47b + 5de94a8，评审通过，126 用例
- [x] Task 2 插件宿主：971807c + 6e8e92b（改 SetDllDirectoryW），评审通过，130 用例
- [x] Task 3 相机段解析 CameraSpec：cdfcb56，评审通过，135 用例
- [x] Task 4 PluginCamera：3d776ee，评审（opus）通过，141 用例
- [x] Task 5 采集线程 + T4 七条加固：7f6f42b + d52d7d4 + ef2fdfe（修复轮 1：过载不再撞停机超时），复审通过，146 用例
- [x] Task 6 装配层按品牌分发 + 四种触发下发：364794d，评审通过，151 用例（含外来 TestBlob），无头 pass=20
- [x] Task 7 海康插件：d058cf7 + 13215b0，153 用例（1 条真机用例默认 skip），评审进行中

## 3. 未完成的工作 (重要!)
- [ ] **真机链路断开**：00:37 复核，承载 192.168.99.250 的以太网口 MediaConnectState=Disconnected，ping 192.168.99.253 无响应（早上 10:20 探测时正常）。用户接回网线/上电后跑：`build/Debug/quartz_tests.exe -tc="真机*" --no-skip`（两遍），再 `build/Debug/quartz.exe --headless --solution recipes/hik.json --frames 30`
- [ ] Task 7 评审结论（sonnet 进行中）→ 可能的修复轮
- [ ] Task 8 recipes/hik.json、§16 两条回填（StationRunner.h / FrameQueue.h 决策块）、README、DEVLOG 更正（T5 条目多写了 CameraAbi.h）、端到端冒烟
- [ ] 终审（opus 全分支，BASE c93878a，需排除外来 tools 提交 84b1e88/09ad643/b3dd03d/3fae45d/5cc463b/321bab5）→ 一波修复 → 定向复审 → 删工作区 → `docs/验收记录-S2a.md`
- [ ] 之后写 S2-b 计划（CameraSupervisor 重连、RuntimeStats+StatsPanel、看门狗出口、--soak 连跑）
- [ ] **另一会话在同一工作树并行做 tools 工作流**：共享 `src/tests/CMakeLists.txt`/`DEVLOG.md`/顶层 `CMakeLists.txt` 已发生过一次写覆盖（T6 代理磁盘核对后重加）；本切片所有提交只 add 具体路径
- [ ] main 领先 origin 30+ 提交未推送；推送需用户明确要求

## 4. 关键文件路径
- `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/progress.md`: **执行台账**（每任务的 BASE、提交、评审结论、Ruling 1–8、延后 minor ①–⑨）——恢复时以它和 git log 为准
- `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/task-N-brief.md` / `task-N-report.md`: 各任务需求与报告
- `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`: S2 设计（§1 用户决策、§3 C-ABI、§6 四种触发、§14 切片划分）
- `src/03相机/CameraAbi.h`、`CameraPluginHost.*`、`CameraSpec.*`、`PluginCamera.*`、`插件/假相机/`: S2-a 已落地/进行中的文件
- 海康 SDK：`E:/DevelopmentTools/HIKMV/MVS/Development`（Includes + Libraries/win64/MvCameraControl.lib），x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`

## 5. 下次会话应该做什么 (关键!)
1. `git log --oneline -5` + `git status --short` + 读台账末尾，确定 Task 4 是否已提交；
2. 台账里 Task 7 若无 `complete` 行：读 task-7-report.md 与评审结论，做修复轮或标 complete；
3. 按台账继续 Task 8（收尾），注意打包 review 时 BASE 用本任务提交的父提交（可能是外来提交），流程 = 派实施（sonnet）→ `scripts/review-package` 打包 → 派评审（sonnet）→ 裁定/修复 → 台账记 complete；
4. 八个任务全完成后派 opus 终审全分支（BASE c93878a）。

## 6. 需要用户确认的决策
- 是否推送 main 到 origin（本地领先 20+ 提交）。
