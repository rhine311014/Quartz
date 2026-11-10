#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4）：从记录库读一个工位的逐件检查项值。
// 照 RecordExport / RecentImages 的写法：独立的**只读**连接（不跟写库线程抢写锁），连接名唯一，用完 removeDatabase；
// 在调用它的线程上建连接、用完就关（页签的数据层在后台线程上调它）。
//   · 只认这个工位、没中止、有帧的行（运行时来一件加一件同口径），按 runs_station_ts 索引取，新到旧取、交回时间升序；
//   · 时间范围 [nFromMs, nToMs]（0 = 不限）、最近 N 件（nLastN > 0）；一次最多 nMaxRows 件，超了截断（留最近的）并标出；
//   · 每一件的 items JSON 经 cpkValuesOfItemsJson 抽值（节点 + 名对上、分穴合并、null 跳过），顺带收见过的检查项；
//   · bCancel 置位（程序退出 / 又排了更新的一次）时尽快交回（逐行看一眼）。
// 20261109 ZJH P2：多读 run_seq（与 ts_ms 一起认件）与 vals（schema 2：工具字段 / 对位结果，经 cpkValuesOfRow 与 items 一起抽）；
//   老库还没补 vals 列（写库线程还没开库）时按全空读、不报错；请求带配方名时只要这个配方的件（AND recipe = ?）
// 界面层看不见 10应用 的头文件——组合根把它包成 CpkFetchFn 注入页签的数据层。本文件编进 quartz 与 quartz_tests（同 RecordStore）
// ============================================================================
#include "CpkStats.h"   // 20261109 ZJH 请求 / 结果的结构与抽值函数（09界面/统计）

#include <QString>
#include <atomic>

namespace quartz::app {

// 20261109 ZJH 读一个工位的逐件值。库不在 / 打不开 / 查询失败：bOk 假、strError 说原因
ui::CpkFetchResult fetchCpkRecords(const QString& strDbPath, const ui::CpkFetchRequest& req, const std::atomic_bool& bCancel);

}   // namespace quartz::app
