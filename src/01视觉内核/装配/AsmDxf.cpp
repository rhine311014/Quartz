// 20261012 ZJH Q8 工件外形（DXF）的读入、缓存与摆放（见 AsmDxf.h）
#include "AsmDxf.h"

#include <HalconCpp.h>              // HXLDCont::ReadContourXldDxf / GetContourXld
#include <QCoreApplication>         // QCoreApplication::translate：原因文字
#include <QDateTime>                // 修改时刻
#include <QDir>                     // toNativeSeparators
#include <QFileInfo>                // 大小、修改时刻、存在
#include <QHash>                    // 缓存表
#include <QMutex>                   // 缓存的锁
#include <QMutexLocker>
#include <QRegularExpression>       // 20261012 ZJH Q8 评审 A-M1：认出 DxfStatus 里「N contour(s) read」那一行
#include <atomic>                   // 读 HALCON 的次数
#include <cmath>                    // std::cos / std::sin

namespace quartz::assembly {

namespace {

constexpr int kCacheMax = 4;                                     // 20261012 ZJH 缓存最多留几份（一个程序里装配工位不多）
constexpr double kRadPerDeg = 3.14159265358979323846 / 180.0;    // 20261012 ZJH 度 → 弧度
constexpr double kBytesPerMb = 1024.0 * 1024.0;                  // 20261012 ZJH 字节 → MB（报大小用）

// 20261012 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261012 ZJH 写出原因
    return false;               // 20261012 ZJH 统一返回失败
}

// 20261012 ZJH 缓存里的一份
struct CacheEntry {
    qint64      nSize = -1;      // 20261012 ZJH 读时的文件大小
    qint64      nMtimeMs = 0;    // 20261012 ZJH 读时的修改时刻（毫秒）
    bool        bOk = false;     // 20261012 ZJH 读成没有
    AsmDxfShape shape;           // 20261012 ZJH 读成的轮廓
    QString     strErr;          // 20261012 ZJH 读不出的原因
    quint64     nUse = 0;        // 20261012 ZJH 最近用到的序号（淘汰最久没用的）
};

QMutex                      s_mutexCache;      // 20261012 ZJH 保护下面三项
QHash<QString, CacheEntry>  s_mapCache;        // 20261012 ZJH 绝对路径 → 一份
quint64                     s_nUseSeq = 0;     // 20261012 ZJH 用到的序号
std::atomic<int>            s_nReads{0};       // 20261012 ZJH 真正去读 HALCON 的次数

// 20261012 ZJH 放进缓存（调用方已持锁）：超了淘汰最久没用的
void insertLocked(const QString& strKey, CacheEntry entry) {
    entry.nUse = ++s_nUseSeq;           // 20261012 ZJH 记为最近用到
    s_mapCache.insert(strKey, entry);
    while (s_mapCache.size() > kCacheMax) {
        auto itOld = s_mapCache.begin();   // 20261012 ZJH 最久没用的那份
        for (auto itScan = s_mapCache.begin(); itScan != s_mapCache.end(); ++itScan) {
            if (itScan->nUse < itOld->nUse) itOld = itScan;
        }
        s_mapCache.erase(itOld);
    }
}

}   // namespace

bool asmReadDxf(const QString& strPath, AsmDxfShape* pOut, QString* pErr, int nMaxPoints) {
    const QFileInfo fi(strPath);   // 20261012 ZJH 文件
    if (!fi.isFile()) {
        return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形文件「%1」不存在").arg(QDir::toNativeSeparators(strPath)));
    }
    // 20261012 ZJH Q8 评审 A-M4：大小先核（不论导入还是示意读盘，大了都不交给 HALCON 在界面线程上啃）
    if (fi.size() > kAsmDxfMaxBytes) {
        return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形「%1」太大（%2 MB，上限 20 MB）")
                              .arg(fi.fileName(), QString::number(static_cast<double>(fi.size()) / kBytesPerMb, 'f', 1)));
    }
    AsmDxfShape shape;   // 20261012 ZJH 结果（读全了才写出）
    try {
        HalconCpp::HXLDCont hoXld;   // 20261012 ZJH 读出来的轮廓（每个实体一条）
        const QByteArray baPath = QDir::toNativeSeparators(fi.absoluteFilePath()).toUtf8();   // 20261012 ZJH 路径（UTF-8，同全仓 HALCON 文件口径）
        const HalconCpp::HTuple htStatus = hoXld.ReadContourXldDxf(HalconCpp::HString(baPath.constData()), HalconCpp::HTuple(), HalconCpp::HTuple());
        // 20261012 ZJH Q8 评审 A-M1：DxfStatus 第一行是「N contour(s) read」，其余是「这部分没读进来」的原文
        static const QRegularExpression s_reCount(QStringLiteral("^\\d+ contours? read$"));
        for (Hlong i = 0; i < htStatus.Length(); ++i) {
            const QString strLine = QString::fromUtf8(htStatus[i].S().Text()).trimmed();   // 20261012 ZJH 这一行
            if (!strLine.isEmpty() && !s_reCount.match(strLine).hasMatch()) shape.lstWarnings << strLine;
        }
        const Hlong nCount = hoXld.CountObj();   // 20261012 ZJH 轮廓条数
        for (Hlong i = 1; i <= nCount; ++i) {
            HalconCpp::HTuple htRow;   // 20261012 ZJH 行 = DXF 的 y
            HalconCpp::HTuple htCol;   // 20261012 ZJH 列 = DXF 的 x
            hoXld.SelectObj(i).GetContourXld(&htRow, &htCol);
            const Hlong nLen = htRow.Length();   // 20261012 ZJH 点数
            if (nLen < 2) continue;              // 20261012 ZJH 单点（POINT）连不成线：不画
            if (shape.nPoints + nLen > nMaxPoints) {
                return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形「%1」的点太多（超过 %2 个）：先在 CAD 里简化再导入")
                                      .arg(fi.fileName(), QString::number(nMaxPoints)));
            }
            QVector<align::Vec2> vecLine;   // 20261012 ZJH 这一条（DXF 原坐标）
            vecLine.reserve(static_cast<int>(nLen));
            for (Hlong k = 0; k < nLen; ++k) vecLine.push_back(align::Vec2{htCol[k].D(), htRow[k].D()});
            shape.vecPolylines.push_back(vecLine);
            shape.nPoints += static_cast<int>(nLen);
        }
    } catch (const HalconCpp::HException& e) {
        return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形「%1」读不出（只认 R12 / AC1009 的 DXF）：%2")
                              .arg(fi.fileName(), QString::fromUtf8(e.ErrorMessage().Text())));
    }
    if (shape.vecPolylines.isEmpty()) {
        return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形「%1」里没有可画的轮廓（认 LINE / POLYLINE / LWPOLYLINE / CIRCLE / ARC / ELLIPSE / SPLINE）")
                              .arg(fi.fileName()));
    }
    if (pOut) *pOut = shape;   // 20261012 ZJH 写出
    return true;               // 20261012 ZJH 成功
}

bool asmDxfCached(const QString& strPath, AsmDxfShape* pOut, QString* pErr) {
    const QFileInfo fi(strPath);   // 20261012 ZJH 文件（每次现取大小与时刻）
    if (!fi.isFile()) {
        return fail(pErr, QCoreApplication::translate("AsmDxf", "工件外形文件「%1」不存在").arg(QDir::toNativeSeparators(strPath)));   // 20261012 ZJH 不存在不缓存
    }
    const QString strKey = fi.absoluteFilePath();                    // 20261012 ZJH 缓存键
    const qint64 nSize = fi.size();                                  // 20261012 ZJH 大小
    const qint64 nMtime = fi.lastModified().toMSecsSinceEpoch();     // 20261012 ZJH 修改时刻
    {
        QMutexLocker lock(&s_mutexCache);
        auto it = s_mapCache.find(strKey);
        // 20261012 ZJH 命中：文件没变，给缓存的（读不出的给缓存的原因）
        if (it != s_mapCache.end() && it->nSize == nSize && it->nMtimeMs == nMtime) {
            it->nUse = ++s_nUseSeq;
            if (!it->bOk) return fail(pErr, it->strErr);
            if (pOut) *pOut = it->shape;
            return true;
        }
    }
    // 20261012 ZJH 没命中：锁外读（HALCON 读可能几十毫秒；两处同时读同一份最多多读一次，结果一样）
    AsmDxfShape shape;   // 20261012 ZJH 读成的轮廓
    QString strErr;      // 20261012 ZJH 读不出的原因
    const bool bOk = asmReadDxf(strPath, &shape, &strErr);
    ++s_nReads;
    {
        QMutexLocker lock(&s_mutexCache);
        CacheEntry entry;   // 20261012 ZJH 记下这一份（读不出的原因也记：文件不变不重读）
        entry.nSize = nSize;
        entry.nMtimeMs = nMtime;
        entry.bOk = bOk;
        entry.shape = shape;
        entry.strErr = strErr;
        insertLocked(strKey, entry);
    }
    if (!bOk) return fail(pErr, strErr);
    if (pOut) *pOut = shape;   // 20261012 ZJH 写出
    return true;               // 20261012 ZJH 成功
}

void asmDxfCachePrime(const QString& strPath, const AsmDxfShape& shape) {
    const QFileInfo fi(strPath);   // 20261012 ZJH 此刻的文件戳
    if (!fi.isFile()) return;      // 20261012 ZJH 不存在：不放
    CacheEntry entry;              // 20261012 ZJH 读成的一份
    entry.nSize = fi.size();
    entry.nMtimeMs = fi.lastModified().toMSecsSinceEpoch();
    entry.bOk = true;
    entry.shape = shape;
    QMutexLocker lock(&s_mutexCache);
    insertLocked(fi.absoluteFilePath(), entry);
}

int asmDxfReadCount() {
    return s_nReads.load();   // 20261012 ZJH 读 HALCON 的次数
}

QVector<QVector<align::Vec2>> asmPlaceDxf(const AsmDxfShape& shape, const align::Vec2& vAnchor, double dDeg) {
    const double dRad = dDeg * kRadPerDeg;   // 20261012 ZJH 转角（弧度）
    const double dCos = std::cos(dRad);      // 20261012 ZJH 一次算好，逐点用
    const double dSin = std::sin(dRad);
    QVector<QVector<align::Vec2>> vecOut;    // 20261012 ZJH 结果
    vecOut.reserve(shape.vecPolylines.size());
    for (const QVector<align::Vec2>& vecLine : shape.vecPolylines) {
        QVector<align::Vec2> vecPlaced;   // 20261012 ZJH 这一条（机台系）
        vecPlaced.reserve(vecLine.size());
        for (const align::Vec2& p : vecLine) {
            const double dX = p.dX;    // 20261012 ZJH ① y 取反：CAD 的 y 向上 → 机台系 y 向下
            const double dY = -p.dY;
            // 20261012 ZJH ② 绕 DXF 原点转（R(θ)，机台系 y 向下时正角是顺时针）③ 平移到锚点
            vecPlaced.push_back(align::Vec2{dCos * dX - dSin * dY + vAnchor.dX, dSin * dX + dCos * dY + vAnchor.dY});
        }
        vecOut.push_back(vecPlaced);
    }
    return vecOut;   // 20261012 ZJH 交回
}

}   // namespace quartz::assembly
