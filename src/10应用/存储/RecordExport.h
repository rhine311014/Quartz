#pragma once
// 20260927 ZJH ① 结果落库（设计修订 v2 R26；总体计划 M3-T2「CSV 导出（按日期范围）」）：把记录库导成 CSV。
// 产品评审把「库读不出来」排在第一位：落了库、软件里却没有任何地方能把数据拿出来，现场唯一能证明落库的只是一个行数。
// 在调用线程上开一条**独立的只读连接**（WAL 下读不挡写库线程），按天范围（本地日期）与工位筛，逐行写出；
// UTF-8 带 BOM（Excel 直接双击打开中文不乱码），字段按 RFC 4180 加引号
#include "CsvField.h"   // 20261109 ZJH CPK 统计 P4：csvField 下沉到 00工程底座（统计页导出也用），这里留转发
#include <QDate>
#include <QString>

namespace quartz::app {

// 20260927 ZJH strStation 空 = 全部工位。返回 false 并写 pErr；pRows 回报写了几行（不含表头）
bool exportRecordsCsv(const QString& strDbPath, const QDate& dFrom, const QDate& dTo, const QString& strStation,
                      const QString& strFile, QString* pErr, int* pRows);

// 20260927 ZJH CSV 字段转义（纯函数，用例直接断言）：含逗号、引号、换行或首尾空白时整体加引号、引号双写
// 20261109 ZJH CPK 统计 P4：实现下沉到 00工程底座 quartz::foundation::csvField（只此一份），老名字留成内联转发——记录导出与老用例不动
inline QString csvField(const QString& s) { return foundation::csvField(s); }

}
