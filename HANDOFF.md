# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-02 13:25:00
> 触发原因: 里程碑 —— 项目立项，架构设计文档已落盘，等用户审阅

## 1. 当前任务主题
从零设计一款工业视觉检测软件 Quartz：HALCON 为核、OpenCV 辅助，按博主「先瞳编码」三阶段架构分层，内核 DAG，界面工位工具链列表加属性表，支持主从多机，检测优先，对位后期扩展。**不参考现有软件搬运代码。**

## 2. 已完成的关键步骤
- [x] 读完公众号「先瞳编码」13 篇中的 12 篇（缺课时 8「工业日志系统与异常容错架构」，搜狗未收录）
- [x] 九项决策拍板（见设计文档 §1.3：D1 到 D9；D9 = 相机与检测工具都做成动态库，每算子一个 DLL）
- [x] 目录树建好，编号中文目录，每个源码目录有 README.md 说明
- [x] 架构设计文档 `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`
- [x] 顶层 README.md、.gitignore

## 3. 未完成的工作 (重要!)
- [x] S0-a 实施计划已写：`docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md`（7 任务，固定内存池是 Task 6）
- [ ] 执行 S0-a 前置：用户同意后 `vcpkg install doctest:x64-windows`（联网下载）；`git init -b main` 并取得提交授权
- [ ] 执行 S0-a（建议子代理驱动，每任务一个新子代理加评审）
- [ ] 写 S0-b 计划：WorkerHost、Logger、Watchdog、CrashGuard、`quartz_abi.dll`、插件宿主、SimCamera、空运行画面、无头模式
- [ ] 一个字节代码都还没写，CMakeLists.txt 与 CMakePresets.json 在 S0-a Task 1 里

## 4. 关键文件路径
- `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md`: 架构设计全文
- `README.md`: 环境、目录导览、编码约定、切片表
- `src/*/README.md`: 每个目录放什么

## 5. 下次会话应该做什么 (关键!)
1. 问用户设计文档是否通过，有改动先改文档。
2. 通过后：`Skill superpowers:writing-plans`，只写 S0 骨架与 S1 首切片两份计划，不要一次写全部切片。
3. 写代码前再确认一次 Qt 与 HALCON 路径（README §①），配置期就要让 `HALCON_ROOT` 写错直接报错。
4. 每次改动后更新 `DEVLOG.md`。

## 6. 需要用户确认的决策
- 设计文档 §16 的四处决策由用户亲自写，实施计划里会标出位置。
- 是否现在 `git init` 并首次提交设计文档。
