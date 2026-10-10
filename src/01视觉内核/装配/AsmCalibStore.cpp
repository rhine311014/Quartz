// 20261010 ZJH Q1-3 装配工位的标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.3）
#include "AsmCalibStore.h"
#include "AsmVars.h"          // asmWriteJsonAtomic / asmReadJsonObject / asmKeepBadFile（与引擎变量共用的落盘工具）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QJsonArray>         // 数组字段
#include <QJsonObject>
#include <QMutexLocker>
#include <cmath>              // std::isfinite

namespace quartz::assembly {

namespace {

// 20261010 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261010 ZJH 写出原因
    return false;               // 20261010 ZJH 统一返回失败
}

// 20261010 ZJH 数组 → 定长 double；长度不对或有非数返回 false
bool readArray(const QJsonObject& o, const QString& strKey, int nCount, double* pOut) {
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isArray()) return false;         // 20261010 ZJH 不是数组
    const QJsonArray arr = v.toArray();     // 20261010 ZJH 数组
    if (arr.size() != nCount) return false; // 20261010 ZJH 长度不对
    for (int i = 0; i < nCount; ++i) {
        if (!arr.at(i).isDouble()) return false;   // 20261010 ZJH 有非数
        pOut[i] = arr.at(i).toDouble();            // 20261010 ZJH 写出
    }
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH double 列 → JSON 数组；有非有限数返回 false
bool writeArray(const double* pIn, int nCount, QJsonArray* pOut) {
    QJsonArray arr;   // 20261010 ZJH 结果
    for (int i = 0; i < nCount; ++i) {
        if (!std::isfinite(pIn[i])) return false;   // 20261010 ZJH 非有限
        arr.append(pIn[i]);                         // 20261010 ZJH 收下
    }
    *pOut = arr;   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH 一份标定 → JSON（只存像素 → 平台要用的几项）
bool calibToJson(const align::CalibInfo& c, QJsonObject* pOut) {
    QJsonObject o;    // 20261010 ZJH 结果
    QJsonArray arr;   // 20261010 ZJH 临时数组
    if (!writeArray(c.h.arrH.data(), 9, &arr)) return false;   // 20261010 ZJH H（行主序）
    o.insert(QStringLiteral("h"), arr);
    const double arrB[2] = {c.vBenchPlatform.dX, c.vBenchPlatform.dY};   // 20261010 ZJH B
    if (!writeArray(arrB, 2, &arr)) return false;
    o.insert(QStringLiteral("B"), arr);
    const double arrM[2] = {c.vBenchImage.dX, c.vBenchImage.dY};         // 20261010 ZJH m
    if (!writeArray(arrM, 2, &arr)) return false;
    o.insert(QStringLiteral("m"), arr);
    const double arrQ[3] = {c.axisBench.dX, c.axisBench.dY, c.axisBench.dD};   // 20261010 ZJH Q
    if (!writeArray(arrQ, 3, &arr)) return false;
    o.insert(QStringLiteral("Q"), arr);
    if (!std::isfinite(c.dImageToPlatformDeg)) return false;   // 20261010 ZJH φ
    o.insert(QStringLiteral("phi"), c.dImageToPlatformDeg);
    o.insert(QStringLiteral("valid"), c.bValid);               // 20261010 ZJH 有效
    *pOut = o;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH JSON → 一份标定（缺项或类型不对返回 false）
bool calibFromJson(const QJsonObject& o, align::CalibInfo* pOut) {
    align::CalibInfo c;   // 20261010 ZJH 缺省起
    if (!readArray(o, QStringLiteral("h"), 9, c.h.arrH.data())) return false;
    double arrB[2] = {0.0, 0.0};
    double arrM[2] = {0.0, 0.0};
    double arrQ[3] = {0.0, 0.0, 0.0};
    if (!readArray(o, QStringLiteral("B"), 2, arrB) || !readArray(o, QStringLiteral("m"), 2, arrM) || !readArray(o, QStringLiteral("Q"), 3, arrQ)) return false;
    if (!o.value(QStringLiteral("phi")).isDouble() || !o.value(QStringLiteral("valid")).isBool()) return false;
    c.vBenchPlatform = align::Vec2{arrB[0], arrB[1]};
    c.vBenchImage = align::Vec2{arrM[0], arrM[1]};
    c.axisBench = align::Axis3{arrQ[0], arrQ[1], arrQ[2]};
    c.dImageToPlatformDeg = o.value(QStringLiteral("phi")).toDouble();
    c.bValid = o.value(QStringLiteral("valid")).toBool();
    *pOut = c;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

}   // namespace

AsmCalibStore::AsmCalibStore(const QString& strFile) : m_strFile(strFile) {}

bool AsmCalibStore::load(QString* pWarn) {
    QMap<QString, align::CalibInfo> map;   // 20261010 ZJH 读到的
    QString strWarn;                        // 20261010 ZJH 告警
    QJsonObject o;                          // 20261010 ZJH 文件内容
    bool bMissing = false;                  // 20261010 ZJH 不存在
    QString strErr;                         // 20261010 ZJH 原因
    if (asmReadJsonObject(m_strFile, &o, &bMissing, &strErr)) {
        const QJsonObject oPos = o.value(QStringLiteral("positions")).toObject();   // 20261010 ZJH 各位置
        for (auto it = oPos.constBegin(); it != oPos.constEnd(); ++it) {
            align::CalibInfo c;   // 20261010 ZJH 这一份
            // 20261010 ZJH 一份读不进来就整份文件当坏：半套标定比没有标定更危险（对位会在错的坐标系里算）
            if (!it.value().isObject() || !calibFromJson(it.value().toObject(), &c)) {
                strErr = QCoreApplication::translate("AsmCalibStore", "位置「%1」的标定字段不全或类型不对").arg(it.key());
                map.clear();
                break;
            }
            map.insert(it.key(), c);   // 20261010 ZJH 收下
        }
        if (!strErr.isEmpty()) {
            strWarn = QCoreApplication::translate("AsmCalibStore", "标定文件「%1」读不进来（%2），按没有标定起，原文件另存为 .bad").arg(m_strFile, strErr);
            asmKeepBadFile(m_strFile);   // 20261010 ZJH 留证据
        }
    } else if (!bMissing) {
        strWarn = QCoreApplication::translate("AsmCalibStore", "标定文件「%1」读不进来（%2），按没有标定起，原文件另存为 .bad").arg(m_strFile, strErr);
        asmKeepBadFile(m_strFile);   // 20261010 ZJH 留证据
    }
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        m_map = map;                   // 20261010 ZJH 换上
    }
    if (pWarn) *pWarn = strWarn;   // 20261010 ZJH 交回告警
    return true;                   // 20261010 ZJH 工位照常能用（没标定的位置在计算时报「没有标定」）
}

bool AsmCalibStore::save(QString* pErr) {
    QMap<QString, align::CalibInfo> map;   // 20261010 ZJH 锁里拷一份
    {
        QMutexLocker lock(&m_mutex);
        map = m_map;
    }
    QJsonObject oPos;   // 20261010 ZJH 各位置
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        QJsonObject oc;   // 20261010 ZJH 这一份
        if (!calibToJson(it.value(), &oc)) {
            return fail(pErr, QCoreApplication::translate("AsmCalibStore", "位置「%1」的标定有非有限数，拒绝落盘").arg(it.key()));
        }
        oPos.insert(it.key(), oc);   // 20261010 ZJH 收下
    }
    QJsonObject o;   // 20261010 ZJH 文件
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("positions"), oPos);
    return asmWriteJsonAtomic(m_strFile, o, pErr);   // 20261010 ZJH 临时文件 + 改名
}

bool AsmCalibStore::calib(const QString& strPosition, align::CalibInfo* pOut) const {
    QMutexLocker lock(&m_mutex);              // 20261010 ZJH 锁
    const auto it = m_map.constFind(strPosition);   // 20261010 ZJH 找
    if (it == m_map.cend()) return false;     // 20261010 ZJH 没有
    if (pOut) *pOut = it.value();             // 20261010 ZJH 写出
    return true;                              // 20261010 ZJH 有
}

void AsmCalibStore::setCalib(const QString& strPosition, const align::CalibInfo& info) {
    QMutexLocker lock(&m_mutex);     // 20261010 ZJH 锁
    m_map.insert(strPosition, info); // 20261010 ZJH 写入
}

QStringList AsmCalibStore::positions() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_map.keys();           // 20261010 ZJH QMap 的键天然升序
}

}   // namespace quartz::assembly
