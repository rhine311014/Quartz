# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-04 20:55
> 触发原因: 会话曾中断（T4 实施中途进程退出），补一份最新状态防再断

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

## 3. 未完成的工作 (重要!)
- [ ] Task 4 PluginCamera（池、宿主回调、SPSC）：文件已写（PluginCamera.h/.cpp、TestPluginCamera.cpp、ICamera.h 加 pool()、两处 CMake），**未构建验证、未提交**；已让原实施代理接着做（构建、3 遍测试、DEVLOG、提交、报告）
- [ ] Task 5 采集线程 AcquisitionWorker
- [ ] Task 6 装配层按品牌分发 + 四种触发下发（注意台账 Ruling 8：Sim 路径保留池块派生公式，插件路径取 max；HeadlessRunner.cpp 也建装配器要一并改）
- [ ] Task 7 海康插件 quartz_cam_hik.dll（真机冒烟）
- [ ] Task 8 recipes/hik.json、§16 两条回填、README、HANDOFF、端到端冒烟
- [ ] 终审（opus 全分支）→ 一波修复 → 定向复审 → 删工作区 → 验收记录 `docs/验收记录-S2a.md`
- [ ] 之后写 S2-b 计划（CameraSupervisor 重连、RuntimeStats+StatsPanel、看门狗出口、--soak 连跑）
- [ ] main 领先 origin 20+ 提交未推送；推送需用户明确要求

## 4. 关键文件路径
- `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/progress.md`: **执行台账**（每任务的 BASE、提交、评审结论、Ruling 1–8、延后 minor ①–⑨）——恢复时以它和 git log 为准
- `.superpowers/sdd/2026-09-04-quartz-s2a-camera-chain/task-N-brief.md` / `task-N-report.md`: 各任务需求与报告
- `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`: S2 设计（§1 用户决策、§3 C-ABI、§6 四种触发、§14 切片划分）
- `src/03相机/CameraAbi.h`、`CameraPluginHost.*`、`CameraSpec.*`、`PluginCamera.*`、`插件/假相机/`: S2-a 已落地/进行中的文件
- 海康 SDK：`E:/DevelopmentTools/HIKMV/MVS/Development`（Includes + Libraries/win64/MvCameraControl.lib），x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`

## 5. 下次会话应该做什么 (关键!)
1. `git log --oneline -5` + `git status --short` + 读台账末尾，确定 Task 4 是否已提交；
2. 若未提交：检查工作树里 PluginCamera 三文件是否完整 → `cmake --build --preset debug` → `build/Debug/quartz_tests.exe`（期望 141）→ DEVLOG → 提交 → 打包 review（BASE cdfcb56）派评审；
3. 若已提交：按台账继续下一个没有 `complete` 行的任务，流程 = 派实施（sonnet）→ `scripts/review-package` 打包 → 派评审（sonnet）→ 裁定/修复 → 台账记 complete；
4. 八个任务全完成后派 opus 终审全分支（BASE c93878a）。

## 6. 需要用户确认的决策
- 是否推送 main 到 origin（本地领先 20+ 提交）。
