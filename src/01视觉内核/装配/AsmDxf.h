#pragma once
// ============================================================================
// 20261012 ZJH Q8 工件外形（DXF）的读入、缓存与摆放（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.4）。
//
// 读：HALCON read_contour_xld_dxf，按 R12（AC1009）写的最稳；支持 LINE / POLYLINE / LWPOLYLINE / CIRCLE / ARC / ELLIPSE / SPLINE 等，
// 曲线按 HALCON 缺省的逼近误差折成折线。DXF 的 x → 列、y → 行原样取出（CAD 的 y 向上），单位按 mm 用。
// 20261012 ZJH Q8 评审 A-M1（hrunxl 实测）：遇到不支持的实体（TEXT、HATCH…）HALCON 不抛异常，只在 DxfStatus 里多一行
// 「The DXF entity TEXT is not supported by HALCON」（第一行恒为「N contour(s) read」）——这些行原样收进 lstWarnings，示意里说明。
// 摆放（DXF 原坐标 → 机台系）：先 y 取反（机台系 y 向下），再绕 DXF 原点转 θ（顺时针为正，同平台口径），再平移到锚点。
// 只在 01 层碰 HALCON：界面只拿点列画（TestSourceRules：界面层只有 HalconView 能调 HALCON）。
// ============================================================================
#include "AlignTypes.h"   // align::Vec2

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::assembly {

inline constexpr int kAsmDxfMaxPoints = 200000;               // 20261012 ZJH 点数上限：超了报错（不截半张图），先在 CAD 里简化
inline constexpr qint64 kAsmDxfMaxBytes = 20LL * 1024 * 1024;  // 20261012 ZJH Q8 评审 A-M4：文件大小上限（20 MB）：导入与读都核，大了不进 HALCON

// 20261012 ZJH 一份 DXF 的轮廓（DXF 原坐标：x 右、y 上）
struct AsmDxfShape {
    QVector<QVector<align::Vec2>> vecPolylines;   // 20261012 ZJH 折线（每条至少 2 点）
    int                           nPoints = 0;    // 20261012 ZJH 点总数
    QStringList                   lstWarnings;    // 20261012 ZJH Q8 评审 A-M1：HALCON 报的「这部分没读进来」（不支持的实体等，原文）
};

// 20261012 ZJH 读 DXF。读不出（不存在、太大、坏文件、没有可画的轮廓、点数超过 nMaxPoints）返回 false 并写原因（带 HALCON 原文）、不写输出；
// 读出一部分（HALCON 跳过了不支持的实体）照样成功，跳过的写进 lstWarnings
bool asmReadDxf(const QString& strPath, AsmDxfShape* pOut, QString* pErr, int nMaxPoints = kAsmDxfMaxPoints);

// 20261012 ZJH 带缓存地读：按「路径 + 大小 + 修改时刻」认，没变就给缓存的那份（读不出的也缓存原因，文件不变不重读）。
// 示意每秒取一次，不能每次都读 HALCON。线程安全；缓存最多留几份最近用过的
bool asmDxfCached(const QString& strPath, AsmDxfShape* pOut, QString* pErr);

// 20261012 ZJH Q8 评审 A-M4：把刚读好的一份按此刻的文件戳放进缓存（导入时已经读过一遍，示意那边就不再读第二遍）
void asmDxfCachePrime(const QString& strPath, const AsmDxfShape& shape);

// 20261012 ZJH 缓存真正去读 HALCON 的次数（用例核「没变不重读」）
int asmDxfReadCount();

// 20261012 ZJH 摆放：DXF 原坐标 → 机台系（先 y 取反，再绕 DXF 原点转 dDeg 度、顺时针为正，再平移到 vAnchor）
QVector<QVector<align::Vec2>> asmPlaceDxf(const AsmDxfShape& shape, const align::Vec2& vAnchor, double dDeg);

}   // namespace quartz::assembly
