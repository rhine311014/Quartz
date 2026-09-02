# S0-a 验收记录：骨架、队列与池

> 记录时间：2026-09-02 15:32
> 对应计划：docs/superpowers/plans/2026-09-02-quartz-s0a-foundation-queues-pools.md
> 自动化基线：scripts/run_tests.ps1 → total=24 passed=24 failed=0

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 配置期不需要 HALCON 与 OpenCV，只找 Qt6::Core 与 doctest | 通过 | cmake --preset vs2026 输出 |
| 2 | 全部 target 带 HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN | 通过 | 顶层 add_compile_definitions |
| 3 | SPSC 队列 1 生产 1 消费 100000 项顺序不乱、零丢弃 | 通过 | TestSpscRingQueue |
| 4 | 有界队列 DropOldest 丢最旧、帧龄过期、stop 唤醒 | 通过 | TestBoundedQueue |
| 5 | 对象池后进先出、reset 归还、拒绝外来与重复归还 | 通过 | TestObjectPool |
| 6 | 固定块内存池 64 字节对齐、拒绝外来与重复归还、并发不串块 | 通过 | TestByteBlockPool |
| 7 | 池被析构时仍有块在外会告警 | 部分 | 只有 qWarning，无自动化断言；S0-b 接 Logger 后补 |

## 遗留 Minor（评审记录，不阻塞本切片，交终审与后续切片处理）

1. `TestSmoke.cpp` 未检查 `kVersionMinor`。
2. `Foundation.cpp`、`TestSmoke.cpp` 等无 `20260902 ZJH` 注释；多处成员声明与 return 行注释密度低于 CLAUDE.md 逐行详注。
3. 无测试覆盖 `Paths::setRoot("")` 恢复默认；`TestClockPaths` 删掉临时目录后未 `setRoot("")` 复位，`s_strRoot` 指向已删路径。
4. `TestSpscRingQueue` 并发用例的监视线程忙等不 `yield`，占满一个核。
5. `BoundedQueue` 缺「析构前必须 `stop()` 并 join 所有生产消费线程」的前置条件注释。
6. `ObjectPool`：`acquire/release/preheat` 三处重复同步统计可抽 `syncStatsLocked()`；`preheat()` 注释缺前缀；`preheat()` 工厂返回空不计 `nFailed` 且无测试；`PoolReleaser` 持裸指针，池先于句柄析构会 UAF，属调用方前置条件，建议注释。
7. `ByteBlockPool`：`init` 注释缺前缀；`nRounded * count` 无溢出保护且 `resize` 可能在 `m_pArena` 已赋值后抛出（配置期内部值，暂不处理）。
8. 实施报告类：断言计数与 diff 不一致、修复轮未点名覆盖测试文件（不涉及代码）。
