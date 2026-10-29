// 20261010 ZJH Q1-3 引擎变量：按工位 × 品种落盘（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.2）
#include "AsmVars.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错 / 告警文字过翻译
#include <QDir>               // 建目录
#include <QFile>              // 读文件、另存坏文件
#include <QFileInfo>          // 取目录
#include <QJsonArray>         // 20261011 ZJH Q2a-T2：补偿表
#include <QJsonDocument>      // JSON 解析与序列化
#include <QMutexLocker>       // 锁
#include <QSaveFile>          // 临时文件 + 改名（写一半断电不留半个文件）
#include <cmath>              // std::isfinite

namespace quartz::assembly {

namespace {

// 20261010 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261010 ZJH 写出原因
    return false;               // 20261010 ZJH 统一返回失败
}

// 20261010 ZJH 写一个数：非有限时报错并点名字段路径
bool putNum(QJsonObject* pObj, const QString& strKey, double dValue, const QString& strPath, QString* pErr) {
    if (!std::isfinite(dValue)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」不是有限数，拒绝落盘").arg(strPath + QLatin1Char('.') + strKey));
    }
    pObj->insert(strKey, dValue);   // 20261010 ZJH 写入
    return true;                    // 20261010 ZJH 成功
}

// 20261010 ZJH 读一个数：缺键保持缺省；不是数报错并点名
bool getNum(const QJsonObject& o, const QString& strKey, const QString& strPath, double* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：缺省
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isDouble()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是数").arg(strPath + QLatin1Char('.') + strKey));
    }
    *pOut = v.toDouble();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

// 20261010 ZJH 读一个布尔：缺键保持缺省；不是布尔报错
bool getBool(const QJsonObject& o, const QString& strKey, const QString& strPath, bool* pOut, QString* pErr) {
    if (!o.contains(strKey)) return true;   // 20261010 ZJH 缺键：缺省
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isBool()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是 true / false").arg(strPath + QLatin1Char('.') + strKey));
    }
    *pOut = v.toBool();   // 20261010 ZJH 写出
    return true;          // 20261010 ZJH 成功
}

// 20261010 ZJH 读一个子对象：缺键给空对象；不是对象报错
bool getObj(const QJsonObject& o, const QString& strKey, const QString& strPath, QJsonObject* pOut, QString* pErr) {
    if (!o.contains(strKey)) { *pOut = QJsonObject(); return true; }   // 20261010 ZJH 缺键：空
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isObject()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是对象").arg(strPath.isEmpty() ? strKey : strPath + QLatin1Char('.') + strKey));
    }
    *pOut = v.toObject();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

// 20261010 ZJH 三元组（轴位 / 位姿共用 x / y / d 三个键）
bool putTriple(QJsonObject* pParent, const QString& strKey, double dX, double dY, double dD, const QString& strPath, QString* pErr) {
    QJsonObject o;   // 20261010 ZJH 三元组
    const QString strSub = strPath.isEmpty() ? strKey : strPath + QLatin1Char('.') + strKey;   // 20261010 ZJH 路径
    if (!putNum(&o, QStringLiteral("x"), dX, strSub, pErr)) return false;
    if (!putNum(&o, QStringLiteral("y"), dY, strSub, pErr)) return false;
    if (!putNum(&o, QStringLiteral("d"), dD, strSub, pErr)) return false;
    pParent->insert(strKey, o);   // 20261010 ZJH 写入
    return true;                  // 20261010 ZJH 成功
}
bool getTriple(const QJsonObject& o, const QString& strKey, const QString& strPath, double* pX, double* pY, double* pD, QString* pErr) {
    QJsonObject t;   // 20261010 ZJH 三元组
    const QString strSub = strPath.isEmpty() ? strKey : strPath + QLatin1Char('.') + strKey;   // 20261010 ZJH 路径
    if (!getObj(o, strKey, strPath, &t, pErr)) return false;
    return getNum(t, QStringLiteral("x"), strSub, pX, pErr) && getNum(t, QStringLiteral("y"), strSub, pY, pErr)
           && getNum(t, QStringLiteral("d"), strSub, pD, pErr);   // 20261010 ZJH 三个都读成才算
}

// 20261012 ZJH Q7 评审 A-M8：毫秒时刻（JSON 里是 double）——先判范围再转整数（超出 qint64 的转换是未定义行为）
bool msOf(double dValue, const QString& strPath, qint64* pOut, QString* pErr) {
    if (!(dValue >= 0.0 && dValue <= 9007199254740992.0) || dValue != std::floor(dValue)) {   // 20261012 ZJH 0 到 2^53 的整数
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是非负整数毫秒").arg(strPath));
    }
    *pOut = static_cast<qint64>(dValue);   // 20261012 ZJH 范围内：精确
    return true;                           // 20261012 ZJH 成功
}

// 20261012 ZJH Q7：EWMA 段 JSON → 状态（缺键 = 缺省；读坏返回 false 并点名）
bool ewmaFromJson(const QJsonObject& oEwma, AsmEwmaState* pOut, QString* pErr) {
    AsmEwmaState s;   // 20261012 ZJH 缺省起
    if (!getTriple(oEwma, QStringLiteral("bias"), QStringLiteral("ewma"), &s.poseBias.dX, &s.poseBias.dY, &s.poseBias.dDeg, pErr)) return false;
    double dN = 0.0;   // 20261012 ZJH 件数（JSON 里是数）
    if (!getNum(oEwma, QStringLiteral("n"), QStringLiteral("ewma"), &dN, pErr)) return false;
    if (dN < 0.0 || dN > 2147483647.0 || dN != std::floor(dN)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「ewma.n」应当是非负整数"));
    }
    s.nUpdates = static_cast<int>(dN);   // 20261012 ZJH 范围内：精确
    if (!getBool(oEwma, QStringLiteral("hasLast"), QStringLiteral("ewma"), &s.bHasLast, pErr)) return false;
    if (!getTriple(oEwma, QStringLiteral("lastE"), QStringLiteral("ewma"), &s.poseLastE.dX, &s.poseLastE.dY, &s.poseLastE.dDeg, pErr)) return false;
    double dTs = 0.0;   // 20261012 ZJH 最近更新时刻
    if (!getNum(oEwma, QStringLiteral("tsMs"), QStringLiteral("ewma"), &dTs, pErr)) return false;
    if (!msOf(dTs, QStringLiteral("ewma.tsMs"), &s.nUpdatedMs, pErr)) return false;
    // 20261012 ZJH Q7 评审 A-I3：标定指纹（字符串；缺键 = 空）
    if (oEwma.contains(QStringLiteral("calibKey"))) {
        if (!oEwma.value(QStringLiteral("calibKey")).isString()) {
            return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「ewma.calibKey」应当是字符串"));
        }
        s.strCalibKey = oEwma.value(QStringLiteral("calibKey")).toString();   // 20261012 ZJH 指纹
    }
    // 20261012 ZJH Q7 评审 A-I1：瞄准令牌（缺键 = 没有）
    QJsonObject oAim;
    if (!getObj(oEwma, QStringLiteral("aim"), QStringLiteral("ewma"), &oAim, pErr)) return false;
    if (!getBool(oAim, QStringLiteral("valid"), QStringLiteral("ewma.aim"), &s.bAimValid, pErr)) return false;
    if (!getTriple(oAim, QStringLiteral("bias"), QStringLiteral("ewma.aim"), &s.poseAimBias.dX, &s.poseAimBias.dY, &s.poseAimBias.dDeg, pErr)) return false;
    // 20261012 ZJH Q7 评审 A-M7：最近一次归零（缺键 = 没归零过）
    QJsonObject oReset;
    if (!getObj(oEwma, QStringLiteral("reset"), QStringLiteral("ewma"), &oReset, pErr)) return false;
    double dKind = 0.0, dResetTs = 0.0;   // 20261012 ZJH 原因、时刻
    if (!getNum(oReset, QStringLiteral("kind"), QStringLiteral("ewma.reset"), &dKind, pErr)) return false;
    if (!(dKind >= 0.0 && dKind <= 3.0) || dKind != std::floor(dKind)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「ewma.reset.kind」应当是 0–3 的整数"));
    }
    s.nResetKind = static_cast<int>(dKind);   // 20261012 ZJH 范围内：精确
    if (!getNum(oReset, QStringLiteral("tsMs"), QStringLiteral("ewma.reset"), &dResetTs, pErr)) return false;
    if (!msOf(dResetTs, QStringLiteral("ewma.reset.tsMs"), &s.nResetMs, pErr)) return false;
    *pOut = s;     // 20261012 ZJH 全部读成才交出
    return true;   // 20261012 ZJH 成功
}

// 20261010 ZJH 一个 Mark ↔ JSON
bool putMark(QJsonObject* pParent, int nPoint, const AsmMark& m, const QString& strPath, QString* pErr) {
    QJsonObject o;                                                        // 20261010 ZJH 这个 Mark
    const QString strSub = strPath + QLatin1Char('.') + QString::number(nPoint);   // 20261010 ZJH 路径（targets.1）
    o.insert(QStringLiteral("valid"), m.bValid);                          // 20261010 ZJH 有效
    if (!putNum(&o, QStringLiteral("x"), m.dX, strSub, pErr)) return false;
    if (!putNum(&o, QStringLiteral("y"), m.dY, strSub, pErr)) return false;
    if (!putNum(&o, QStringLiteral("angle"), m.dAngle, strSub, pErr)) return false;
    if (!putNum(&o, QStringLiteral("score"), m.dScore, strSub, pErr)) return false;
    if (!putTriple(&o, QStringLiteral("axis"), m.axis.dX, m.axis.dY, m.axis.dD, strSub, pErr)) return false;
    o.insert(QStringLiteral("tsMs"), static_cast<double>(m.nTsMs));      // 20261010 ZJH 时刻（double 能精确存到 2^53 毫秒）
    o.insert(QStringLiteral("position"), m.strPosition);                  // 20261010 ZJH 位置名
    if (m.bSpent) o.insert(QStringLiteral("spent"), true);                // 20261026 ZJH P2-g2 用过了（只在真时写：老文件逐字节不变）
    if (!m.strLocator.isEmpty()) o.insert(QStringLiteral("locator"), m.strLocator);   // 20261027 ZJH A2 评审重要 7：只在找顶点时写
    pParent->insert(QString::number(nPoint), o);                          // 20261010 ZJH 键 = 点号
    return true;                                                          // 20261010 ZJH 成功
}
bool getMark(const QJsonObject& o, const QString& strPath, AsmMark* pOut, QString* pErr) {
    AsmMark m;   // 20261010 ZJH 缺省起
    if (!getBool(o, QStringLiteral("valid"), strPath, &m.bValid, pErr)) return false;
    if (!getNum(o, QStringLiteral("x"), strPath, &m.dX, pErr)) return false;
    if (!getNum(o, QStringLiteral("y"), strPath, &m.dY, pErr)) return false;
    if (!getNum(o, QStringLiteral("angle"), strPath, &m.dAngle, pErr)) return false;
    if (!getNum(o, QStringLiteral("score"), strPath, &m.dScore, pErr)) return false;
    if (!getTriple(o, QStringLiteral("axis"), strPath, &m.axis.dX, &m.axis.dY, &m.axis.dD, pErr)) return false;
    double dTs = 0.0;   // 20261010 ZJH 时刻
    if (!getNum(o, QStringLiteral("tsMs"), strPath, &dTs, pErr)) return false;
    // 20261029 ZJH 审核 A3-7：先判 0–2^53 的整数再转（同 msOf；原来直接 static_cast，手改成 1e30 是未定义行为）——越界按文件坏了
    if (!msOf(dTs, strPath + QStringLiteral(".tsMs"), &m.nTsMs, pErr)) return false;   // 20261010 ZJH 整毫秒
    const QJsonValue vPos = o.value(QStringLiteral("position"));   // 20261010 ZJH 位置名
    if (!vPos.isUndefined() && !vPos.isString()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是文字").arg(strPath + QStringLiteral(".position")));
    }
    m.strPosition = vPos.toString();   // 20261010 ZJH 缺键 = 空串
    if (!getBool(o, QStringLiteral("spent"), strPath, &m.bSpent, pErr)) return false;   // 20261026 ZJH P2-g2（缺键 = 没用过）
    const QJsonValue vLoc = o.value(QStringLiteral("locator"));   // 20261027 ZJH A2 评审重要 7 定位方式（缺键 = Mark 模板）
    if (!vLoc.isUndefined() && !vLoc.isString()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是文字").arg(strPath + QStringLiteral(".locator")));
    }
    m.strLocator = vLoc.toString();
    *pOut = m;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH 点号 → Mark 表 ↔ JSON 对象（键是点号文字）
bool putMarks(QJsonObject* pParent, const QString& strKey, const QMap<int, AsmMark>& map, QString* pErr) {
    QJsonObject o;   // 20261010 ZJH 表
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        if (!putMark(&o, it.key(), it.value(), strKey, pErr)) return false;   // 20261010 ZJH 逐点
    }
    pParent->insert(strKey, o);   // 20261010 ZJH 写入
    return true;                  // 20261010 ZJH 成功
}
bool getMarks(const QJsonObject& o, const QString& strKey, QMap<int, AsmMark>* pOut, QString* pErr) {
    QJsonObject t;   // 20261010 ZJH 表
    if (!getObj(o, strKey, QString(), &t, pErr)) return false;
    QMap<int, AsmMark> map;   // 20261010 ZJH 结果
    for (auto it = t.constBegin(); it != t.constEnd(); ++it) {
        bool bInt = false;                          // 20261010 ZJH 键是不是整数
        const int nPoint = it.key().toInt(&bInt);   // 20261010 ZJH 点号
        const QString strPath = strKey + QLatin1Char('.') + it.key();   // 20261010 ZJH 路径
        if (!bInt || nPoint < 1) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」的点号不合法").arg(strPath));
        if (!it.value().isObject()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是对象").arg(strPath));
        AsmMark m;   // 20261010 ZJH 这一点
        if (!getMark(it.value().toObject(), strPath, &m, pErr)) return false;
        map.insert(nPoint, m);   // 20261010 ZJH 收下
    }
    *pOut = map;   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261013 ZJH Q9c-T3 拾取段 → JSON（示教槽只写示教过的；记下的抓取位、最近一次拾取只在有时写）
// 20261013 ZJH Q9c 评审 A-M4：拾取段里必填的三元组——缺键、不是对象、少一个分量都算读坏（原来缺了按 0：一槽只剩槽号也读成「示教过」，机械手会被送到按零示教算的位姿）
bool getTripleRequired(const QJsonObject& o, const QString& strKey, const QString& strPath, double* pX, double* pY, double* pD, QString* pErr) {
    const QString strSub = strPath + QLatin1Char('.') + strKey;   // 20261013 ZJH 报错路径
    if (!o.value(strKey).isObject()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」缺或不是对象").arg(strSub));
    const QJsonObject t = o.value(strKey).toObject();
    for (const char* sz : {"x", "y", "d"}) {
        if (!t.contains(QLatin1String(sz))) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」缺 %2").arg(strSub, QLatin1String(sz)));
    }
    return getTriple(o, strKey, strPath, pX, pY, pD, pErr);
}

bool pickToJson(const AsmPickVars& p, QJsonObject* pOut, QString* pErr) {
    QJsonObject o;            // 20261013 ZJH 拾取段
    QJsonArray arrSlots;      // 20261013 ZJH 示教过的槽
    for (int k = 0; k < p.vecSlots.size(); ++k) {
        const AsmPickTeach& t = p.vecSlots.at(k);
        if (!t.bValid) continue;   // 20261013 ZJH 没示教的槽不写
        const QString strPath = QStringLiteral("pick.slots[%1]").arg(k);   // 20261013 ZJH 报错路径
        QJsonObject s;   // 20261013 ZJH 这一槽
        s.insert(QStringLiteral("slot"), k);
        if (!putTriple(&s, QStringLiteral("origin"), t.frame.vOrigin.dX, t.frame.vOrigin.dY, t.frame.dDeg, strPath, pErr)) return false;   // 20261013 ZJH 料坐标系（d = 朝向）
        if (!putNum(&s, QStringLiteral("span"), t.frame.dSpanMm, strPath, pErr)) return false;
        s.insert(QStringLiteral("marks"), t.frame.nMarks);
        if (!putTriple(&s, QStringLiteral("grip"), t.axisGrip.dX, t.axisGrip.dY, t.axisGrip.dD, strPath, pErr)) return false;   // 20261013 ZJH 抓取位
        s.insert(QStringLiteral("tsMs"), static_cast<double>(t.nTsMs));
        if (!t.strKey.isEmpty()) s.insert(QStringLiteral("key"), t.strKey);   // 20261013 ZJH Q9c 评审 A-M1 示教指纹（空不写）
        arrSlots.append(s);
    }
    if (!arrSlots.isEmpty()) o.insert(QStringLiteral("slots"), arrSlots);
    if (p.bHasGrip) {   // 20261013 ZJH 记下的抓取位
        if (!putTriple(&o, QStringLiteral("grip"), p.axisGrip.dX, p.axisGrip.dY, p.axisGrip.dD, QStringLiteral("pick"), pErr)) return false;
        o.insert(QStringLiteral("gripTsMs"), static_cast<double>(p.nGripMs));
    }
    if (p.bHasLast) {   // 20261013 ZJH 最近一次拾取
        QJsonObject l;
        if (!putTriple(&l, QStringLiteral("axis"), p.axisLast.dX, p.axisLast.dY, p.axisLast.dD, QStringLiteral("pick.last"), pErr)) return false;
        if (!putTriple(&l, QStringLiteral("dev"), p.poseLastDev.dX, p.poseLastDev.dY, p.poseLastDev.dDeg, QStringLiteral("pick.last"), pErr)) return false;
        l.insert(QStringLiteral("slot"), p.nLastSlot);
        l.insert(QStringLiteral("tsMs"), static_cast<double>(p.nLastMs));
        o.insert(QStringLiteral("last"), l);
    }
    *pOut = o;     // 20261013 ZJH 全部写成才交出
    return true;
}

// 20261013 ZJH Q9c-T3 读一个 0…nMax 的整数（JSON 里是数）
bool getIntIn(const QJsonObject& o, const QString& strKey, const QString& strPath, int nMin, int nMax, int* pOut, QString* pErr) {
    double dV = *pOut;   // 20261013 ZJH 缺键保持原值
    if (!getNum(o, strKey, strPath, &dV, pErr)) return false;
    if (!(dV >= nMin && dV <= nMax) || dV != std::floor(dV)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是 %2–%3 的整数").arg(strPath + QLatin1Char('.') + strKey).arg(nMin).arg(nMax));
    }
    *pOut = static_cast<int>(dV);   // 20261013 ZJH 范围内：精确
    return true;
}

// 20261013 ZJH Q9c-T3 JSON → 拾取段（缺键 = 缺省；读坏返回 false 并点名）
bool pickFromJson(const QJsonObject& o, AsmPickVars* pOut, QString* pErr) {
    AsmPickVars p;   // 20261013 ZJH 缺省起
    if (o.contains(QStringLiteral("slots"))) {
        const QJsonValue vSlots = o.value(QStringLiteral("slots"));
        if (!vSlots.isArray()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「pick.slots」应当是数组"));
        const QJsonArray arr = vSlots.toArray();
        for (int i = 0; i < arr.size(); ++i) {
            const QString strPath = QStringLiteral("pick.slots[%1]").arg(i);   // 20261013 ZJH 报错路径
            if (!arr.at(i).isObject()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是对象").arg(strPath));
            const QJsonObject s = arr.at(i).toObject();
            int nSlot = -1;   // 20261013 ZJH 槽号（必填）
            if (!s.contains(QStringLiteral("slot"))) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」缺槽号").arg(strPath));
            if (!getIntIn(s, QStringLiteral("slot"), strPath, 0, kAsmPickSlots - 1, &nSlot, pErr)) return false;
            if (p.vecSlots.at(nSlot).bValid) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「pick.slots」里槽 %1 出现了两次").arg(nSlot));
            AsmPickTeach t;   // 20261013 ZJH 这一槽
            t.bValid = true;
            // 20261013 ZJH Q9c 评审 A-M4：原点、Mark 个数、抓取位必填（两个 Mark 时间距也必填）
            if (!getTripleRequired(s, QStringLiteral("origin"), strPath, &t.frame.vOrigin.dX, &t.frame.vOrigin.dY, &t.frame.dDeg, pErr)) return false;
            if (!s.contains(QStringLiteral("marks"))) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」缺 Mark 个数").arg(strPath));
            if (!getIntIn(s, QStringLiteral("marks"), strPath, 1, kAsmMaxPartMarks, &t.frame.nMarks, pErr)) return false;
            if (t.frame.nMarks == 2 && !s.contains(QStringLiteral("span"))) {
                return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」两个 Mark 却缺间距").arg(strPath));
            }
            if (!getNum(s, QStringLiteral("span"), strPath, &t.frame.dSpanMm, pErr)) return false;
            if (!getTripleRequired(s, QStringLiteral("grip"), strPath, &t.axisGrip.dX, &t.axisGrip.dY, &t.axisGrip.dD, pErr)) return false;
            if (s.contains(QStringLiteral("key"))) {   // 20261013 ZJH Q9c 评审 A-M1 示教指纹（缺键 = 老数据，空）
                if (!s.value(QStringLiteral("key")).isString()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1.key」应当是字符串").arg(strPath));
                t.strKey = s.value(QStringLiteral("key")).toString();
            }
            double dTs = 0.0;
            if (!getNum(s, QStringLiteral("tsMs"), strPath, &dTs, pErr)) return false;
            if (!msOf(dTs, strPath + QStringLiteral(".tsMs"), &t.nTsMs, pErr)) return false;
            p.vecSlots[nSlot] = t;
        }
    }
    if (o.contains(QStringLiteral("grip"))) {   // 20261013 ZJH 记下的抓取位
        p.bHasGrip = true;
        // 20261013 ZJH Q9c 评审 A-M4：三个分量必填（"grip":{} 原来读成记下了 (0, 0, 0)）
        if (!getTripleRequired(o, QStringLiteral("grip"), QStringLiteral("pick"), &p.axisGrip.dX, &p.axisGrip.dY, &p.axisGrip.dD, pErr)) return false;
        double dTs = 0.0;
        if (!getNum(o, QStringLiteral("gripTsMs"), QStringLiteral("pick"), &dTs, pErr)) return false;
        if (!msOf(dTs, QStringLiteral("pick.gripTsMs"), &p.nGripMs, pErr)) return false;
    }
    if (o.contains(QStringLiteral("last"))) {   // 20261013 ZJH 最近一次拾取
        QJsonObject l;
        if (!getObj(o, QStringLiteral("last"), QStringLiteral("pick"), &l, pErr)) return false;
        p.bHasLast = true;
        if (!getTriple(l, QStringLiteral("axis"), QStringLiteral("pick.last"), &p.axisLast.dX, &p.axisLast.dY, &p.axisLast.dD, pErr)) return false;
        if (!getTriple(l, QStringLiteral("dev"), QStringLiteral("pick.last"), &p.poseLastDev.dX, &p.poseLastDev.dY, &p.poseLastDev.dDeg, pErr)) return false;
        if (!getIntIn(l, QStringLiteral("slot"), QStringLiteral("pick.last"), 0, kAsmPickSlots - 1, &p.nLastSlot, pErr)) return false;
        double dTs = 0.0;
        if (!getNum(l, QStringLiteral("tsMs"), QStringLiteral("pick.last"), &dTs, pErr)) return false;
        if (!msOf(dTs, QStringLiteral("pick.last.tsMs"), &p.nLastMs, pErr)) return false;
    }
    *pOut = p;     // 20261013 ZJH 全部读成才交出
    return true;
}

}   // namespace

bool AsmPickVars::isEmpty() const {
    for (const AsmPickTeach& t : vecSlots) {
        if (t.bValid) return false;   // 20261013 ZJH 有一槽示教过
    }
    return !bHasGrip && !bHasLast;    // 20261013 ZJH 也没记抓取位、没拾取过
}

align::OffsetEntry AsmVarsData::offsetGroup(int nGroup) const {
    if (nGroup < 0 || nGroup >= vecOffsetGroups.size()) return align::OffsetEntry{};   // 20261011 ZJH 越界：零补偿
    return vecOffsetGroups.at(nGroup);                                                  // 20261011 ZJH 这一组
}

bool AsmVarsData::toJson(QJsonObject* pOut, QString* pErr) const {
    QJsonObject o = extra;   // 20261010 ZJH 从不认识的键起
    o.insert(QStringLiteral("version"), 2);   // 20261010 ZJH 格式版本（20261011 ZJH Q2a-T2 升 2：补偿表 25 组 + 基础 + 目标）
    if (!putMarks(&o, QStringLiteral("targets"), mapTargets, pErr)) return false;
    if (!putMarks(&o, QStringLiteral("objects"), mapObjects, pErr)) return false;
    if (!mapParts.isEmpty() && !putMarks(&o, QStringLiteral("parts"), mapParts, pErr)) return false;   // 20261013 ZJH Q9c-T3 料：空不写（老文件逐字节不变）
    if (!mapRefs.isEmpty()) {   // 20261026 ZJH P2-g1 目标+对象的基准：空不写（老文件逐字节不变）
        QJsonObject oRefs;      // 20261026 ZJH 位置工位名 → {x, y, d, camera}
        for (auto it = mapRefs.cbegin(); it != mapRefs.cend(); ++it) {
            if (!putTriple(&oRefs, it.key(), it.value().dX, it.value().dY, it.value().dDeg, QStringLiteral("refs"), pErr)) return false;
            QJsonObject oOne = oRefs.value(it.key()).toObject();      // 20261027 ZJH 补上相机
            oOne.insert(QStringLiteral("camera"), it.value().strCamera);
            if (!it.value().strLocator.isEmpty()) oOne.insert(QStringLiteral("locator"), it.value().strLocator);   // 20261027 ZJH A2-a2b 只在找顶点时写
            oRefs.insert(it.key(), oOne);
        }
        o.insert(QStringLiteral("refs"), oRefs);
    }
    // 20261011 ZJH Q2a-T2 补偿表：25 组，每组一个 {x, y, d}；旧的单个 offset 键不再写
    QJsonArray arrGroups;   // 20261011 ZJH 补偿表
    for (int i = 0; i < vecOffsetGroups.size(); ++i) {
        QJsonObject g;   // 20261011 ZJH 一组（借 putTriple 的非有限数检查：先写进临时对象再取出来）
        const align::OffsetEntry& e = vecOffsetGroups.at(i);
        if (!putTriple(&g, QStringLiteral("g"), e.dX, e.dY, e.dD, QStringLiteral("offsetGroups[%1]").arg(i), pErr)) return false;
        arrGroups.append(g.value(QStringLiteral("g")));
    }
    o.insert(QStringLiteral("offsetGroups"), arrGroups);
    if (!putTriple(&o, QStringLiteral("baseOffset"), baseOffset.dX, baseOffset.dY, baseOffset.dD, QString(), pErr)) return false;
    if (!putTriple(&o, QStringLiteral("targetOffset"), targetOffset.dX, targetOffset.dY, targetOffset.dD, QString(), pErr)) return false;
    QJsonObject oOut;   // 20261010 ZJH 最近一次输出
    oOut.insert(QStringLiteral("has"), bHasOutput);
    if (!putTriple(&oOut, QStringLiteral("axis"), axisOutput.dX, axisOutput.dY, axisOutput.dD, QStringLiteral("output"), pErr)) return false;
    if (!putTriple(&oOut, QStringLiteral("product"), poseProduct.dX, poseProduct.dY, poseProduct.dDeg, QStringLiteral("output"), pErr)) return false;
    o.insert(QStringLiteral("output"), oOut);
    QJsonObject oRes;   // 20261010 ZJH 最近一次残差
    oRes.insert(QStringLiteral("has"), bHasResidual);
    if (!putTriple(&oRes, QStringLiteral("pose"), poseResidual.dX, poseResidual.dY, poseResidual.dDeg, QStringLiteral("residual"), pErr)) return false;
    o.insert(QStringLiteral("residual"), oRes);
    if (!putTriple(&o, QStringLiteral("axisCurrent"), axisCurrent.dX, axisCurrent.dY, axisCurrent.dD, QString(), pErr)) return false;
    // 20261012 ZJH Q7：EWMA 偏置段——全零不写（关着、从没进过滤波的工位文件逐字节不变）
    if (!ewma.isEmpty()) {
        QJsonObject oEwma;   // 20261012 ZJH EWMA 段
        if (!putTriple(&oEwma, QStringLiteral("bias"), ewma.poseBias.dX, ewma.poseBias.dY, ewma.poseBias.dDeg, QStringLiteral("ewma"), pErr)) return false;
        oEwma.insert(QStringLiteral("n"), ewma.nUpdates);                // 20261012 ZJH 进过滤波的件数
        oEwma.insert(QStringLiteral("hasLast"), ewma.bHasLast);          // 20261012 ZJH 有过一次 E
        if (!putTriple(&oEwma, QStringLiteral("lastE"), ewma.poseLastE.dX, ewma.poseLastE.dY, ewma.poseLastE.dDeg, QStringLiteral("ewma"), pErr)) return false;
        oEwma.insert(QStringLiteral("tsMs"), static_cast<double>(ewma.nUpdatedMs));        // 20261012 ZJH 最近更新时刻
        if (!ewma.strCalibKey.isEmpty()) oEwma.insert(QStringLiteral("calibKey"), ewma.strCalibKey);   // 20261012 ZJH Q7 评审 A-I3：标定指纹
        if (ewma.bAimValid) {   // 20261012 ZJH Q7 评审 A-I1：瞄准令牌（没有不写）
            QJsonObject oAim;   // 20261012 ZJH 令牌
            oAim.insert(QStringLiteral("valid"), true);
            if (!putTriple(&oAim, QStringLiteral("bias"), ewma.poseAimBias.dX, ewma.poseAimBias.dY, ewma.poseAimBias.dDeg, QStringLiteral("ewma.aim"), pErr)) return false;
            oEwma.insert(QStringLiteral("aim"), oAim);
        }
        if (ewma.nResetKind != 0) {   // 20261012 ZJH Q7 评审 A-M7：最近一次归零（没有不写）
            QJsonObject oReset;   // 20261012 ZJH 归零说明
            oReset.insert(QStringLiteral("kind"), ewma.nResetKind);
            oReset.insert(QStringLiteral("tsMs"), static_cast<double>(ewma.nResetMs));
            oEwma.insert(QStringLiteral("reset"), oReset);
        }
        o.insert(QStringLiteral("ewma"), oEwma);
    }
    // 20261013 ZJH Q9c-T3 拾取段：全空不写
    if (!pick.isEmpty()) {
        QJsonObject oPick;
        if (!pickToJson(pick, &oPick, pErr)) return false;
        o.insert(QStringLiteral("pick"), oPick);
    }
    *pOut = o;     // 20261010 ZJH 全部写成才交出
    return true;   // 20261010 ZJH 成功
}

bool AsmVarsData::fromJson(const QJsonObject& o, AsmVarsData* pOut, QString* pErr, QString* pWarn) {
    AsmVarsData d;   // 20261010 ZJH 缺省起
    // 20261010 ZJH 认识的键；其余进 extra
    static const QStringList s_lstKnown = {QStringLiteral("version"), QStringLiteral("targets"), QStringLiteral("objects"), QStringLiteral("offset"),
                                           QStringLiteral("output"), QStringLiteral("residual"), QStringLiteral("axisCurrent"),
                                           QStringLiteral("offsetGroups"), QStringLiteral("baseOffset"), QStringLiteral("targetOffset"),
                                           QStringLiteral("ewma"),   // 20261012 ZJH Q7
                                           QStringLiteral("parts"), QStringLiteral("pick"),   // 20261013 ZJH Q9c-T3
                                           QStringLiteral("refs")};                          // 20261026 ZJH P2-g1
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!s_lstKnown.contains(it.key())) d.extra.insert(it.key(), it.value());   // 20261010 ZJH 留着
    }
    if (!getMarks(o, QStringLiteral("targets"), &d.mapTargets, pErr)) return false;
    if (!getMarks(o, QStringLiteral("objects"), &d.mapObjects, pErr)) return false;
    if (!getMarks(o, QStringLiteral("parts"), &d.mapParts, pErr)) return false;   // 20261013 ZJH Q9c-T3 料（缺键 = 空）
    {
        QJsonObject oRefs;   // 20261026 ZJH P2-g1 基准（缺键 = 空；某一项不是对象 / 不是数点名报坏）
        if (!getObj(o, QStringLiteral("refs"), QString(), &oRefs, pErr)) return false;
        for (auto it = oRefs.constBegin(); it != oRefs.constEnd(); ++it) {
            AsmRefPose pose;   // 20261026 ZJH 这一个位置的基准
            if (!getTriple(oRefs, it.key(), QStringLiteral("refs"), &pose.dX, &pose.dY, &pose.dDeg, pErr)) return false;
            // 20261027 ZJH 评审次要 7：三个数必须齐（缺键按 0 = 拿原点当基准，违背「没设基准不能拿 0 去算」）；相机是文字
            const QJsonObject oOne = it.value().toObject();
            if (!oOne.contains(QStringLiteral("x")) || !oOne.contains(QStringLiteral("y")) || !oOne.contains(QStringLiteral("d"))) {
                return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「refs.%1」缺 x / y / d").arg(it.key()));
            }
            const QJsonValue vCam = oOne.value(QStringLiteral("camera"));
            if (!vCam.isUndefined() && !vCam.isString()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「refs.%1.camera」应当是文字").arg(it.key()));
            pose.strCamera = vCam.toString();
            const QJsonValue vLoc = oOne.value(QStringLiteral("locator"));   // 20261027 ZJH A2-a2b 定位方式（缺 = Mark 模板）
            if (!vLoc.isUndefined() && !vLoc.isString()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「refs.%1.locator」应当是文字").arg(it.key()));
            pose.strLocator = vLoc.toString();
            d.mapRefs.insert(it.key(), pose);
        }
    }
    // 20261011 ZJH Q2a-T2 补偿表：有 offsetGroups 就按它（不足 25 组补零、超过报错）；只有 Q1 的单个 offset 时当第 0 组
    if (o.contains(QStringLiteral("offsetGroups"))) {
        const QJsonValue vGroups = o.value(QStringLiteral("offsetGroups"));   // 20261011 ZJH 原值
        if (!vGroups.isArray()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「offsetGroups」应当是数组"));
        const QJsonArray arr = vGroups.toArray();   // 20261011 ZJH 各组
        if (arr.size() > kAsmOffsetGroups) {
            return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「offsetGroups」有 %1 组，超过 %2 组").arg(arr.size()).arg(kAsmOffsetGroups));
        }
        for (int i = 0; i < arr.size(); ++i) {
            const QString strPath = QStringLiteral("offsetGroups[%1]").arg(i);   // 20261011 ZJH 路径（报错点名）
            if (!arr.at(i).isObject()) return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是对象").arg(strPath));
            QJsonObject wrap;   // 20261011 ZJH 借 getTriple 的逐键检查
            wrap.insert(QStringLiteral("g"), arr.at(i));
            align::OffsetEntry& e = d.vecOffsetGroups[i];
            if (!getTriple(wrap, QStringLiteral("g"), strPath, &e.dX, &e.dY, &e.dD, pErr)) return false;
        }
    } else if (!getTriple(o, QStringLiteral("offset"), QString(), &d.vecOffsetGroups[0].dX, &d.vecOffsetGroups[0].dY, &d.vecOffsetGroups[0].dD, pErr)) {
        return false;   // 20261011 ZJH Q1 旧格式的单个 offset 读坏
    }
    if (!getTriple(o, QStringLiteral("baseOffset"), QString(), &d.baseOffset.dX, &d.baseOffset.dY, &d.baseOffset.dD, pErr)) return false;
    if (!getTriple(o, QStringLiteral("targetOffset"), QString(), &d.targetOffset.dX, &d.targetOffset.dY, &d.targetOffset.dD, pErr)) return false;
    QJsonObject oOut;   // 20261010 ZJH 最近一次输出
    if (!getObj(o, QStringLiteral("output"), QString(), &oOut, pErr)) return false;
    if (!getBool(oOut, QStringLiteral("has"), QStringLiteral("output"), &d.bHasOutput, pErr)) return false;
    if (!getTriple(oOut, QStringLiteral("axis"), QStringLiteral("output"), &d.axisOutput.dX, &d.axisOutput.dY, &d.axisOutput.dD, pErr)) return false;
    if (!getTriple(oOut, QStringLiteral("product"), QStringLiteral("output"), &d.poseProduct.dX, &d.poseProduct.dY, &d.poseProduct.dDeg, pErr)) return false;
    QJsonObject oRes;   // 20261010 ZJH 最近一次残差
    if (!getObj(o, QStringLiteral("residual"), QString(), &oRes, pErr)) return false;
    if (!getBool(oRes, QStringLiteral("has"), QStringLiteral("residual"), &d.bHasResidual, pErr)) return false;
    if (!getTriple(oRes, QStringLiteral("pose"), QStringLiteral("residual"), &d.poseResidual.dX, &d.poseResidual.dY, &d.poseResidual.dDeg, pErr)) return false;
    if (!getTriple(o, QStringLiteral("axisCurrent"), QString(), &d.axisCurrent.dX, &d.axisCurrent.dY, &d.axisCurrent.dD, pErr)) return false;
    // 20261012 ZJH Q7：EWMA 偏置段（没有 = 全零：老文件、没开过的工位）。20261012 ZJH Q7 评审 A-M8：读坏只丢这一段、说一声——
    // B 是可再学的软数据，不能让它连坐人工补偿表与 Mark（整份按空起会在下一次落盘时把补偿表抹掉）
    if (o.contains(QStringLiteral("ewma"))) {
        QString strEwmaErr;   // 20261012 ZJH 这一段的原因
        const QJsonValue vEwma = o.value(QStringLiteral("ewma"));   // 20261012 ZJH 原值
        if (!vEwma.isObject()) {
            strEwmaErr = QCoreApplication::translate("AsmVars", "引擎变量「ewma」应当是对象");
        } else {
            ewmaFromJson(vEwma.toObject(), &d.ewma, &strEwmaErr);   // 20261012 ZJH 全部读成才写出：读坏时 d.ewma 留缺省（读了一半的不会漏进来）
        }
        if (!strEwmaErr.isEmpty() && pWarn) {
            *pWarn = QCoreApplication::translate("AsmVars", "引擎变量的 EWMA 偏置段读不进来（%1），这一段按空起（B 重新学），其余照常").arg(strEwmaErr);
        }
    }
    // 20261013 ZJH Q9c-T3 拾取段：读坏只丢这一段、说一声（同 EWMA 段：不能连坐补偿表与 Mark）——示教要重做
    if (o.contains(QStringLiteral("pick"))) {
        QString strPickErr;   // 20261013 ZJH 这一段的原因
        const QJsonValue vPick = o.value(QStringLiteral("pick"));
        if (!vPick.isObject()) {
            strPickErr = QCoreApplication::translate("AsmVars", "引擎变量「pick」应当是对象");
        } else {
            pickFromJson(vPick.toObject(), &d.pick, &strPickErr);   // 20261013 ZJH 全部读成才写出：读坏时 d.pick 留缺省
        }
        if (!strPickErr.isEmpty() && pWarn) {
            const QString strMsg = QCoreApplication::translate("AsmVars", "引擎变量的拾取段读不进来（%1），这一段按空起（拾取要重新示教），其余照常").arg(strPickErr);
            *pWarn = pWarn->isEmpty() ? strMsg : *pWarn + QStringLiteral("；") + strMsg;   // i18n: skip（两句原因拼接）
        }
    }
    *pOut = d;     // 20261010 ZJH 全部读成才交出
    return true;   // 20261010 ZJH 成功
}

bool asmWriteJsonAtomic(const QString& strPath, const QJsonObject& o, QString* pErr) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261010 ZJH 目录不存在就建
    QSaveFile f(strPath);                                // 20261010 ZJH 先写临时文件，commit 时改名
    if (!f.open(QIODevice::WriteOnly)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "写不了「%1」：%2").arg(strPath, f.errorString()));
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));   // 20261010 ZJH 缩进写（现场能直接看）
    if (!f.commit()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "写不了「%1」：%2").arg(strPath, f.errorString()));
    }
    return true;   // 20261010 ZJH 成功
}

bool asmReadJsonObject(const QString& strPath, QJsonObject* pOut, bool* pMissing, QString* pErr) {
    if (pMissing) *pMissing = false;   // 20261010 ZJH 先当存在
    // 20261010 ZJH 文件不存在：不是错，调用方按空起
    if (!QFile::exists(strPath)) {
        if (pMissing) *pMissing = true;
        return false;
    }
    QFile f(strPath);   // 20261010 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, f.errorString());   // 20261010 ZJH 打不开
    QJsonParseError pe;   // 20261010 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);   // 20261010 ZJH 解析
    if (pe.error != QJsonParseError::NoError) return fail(pErr, pe.errorString());   // 20261010 ZJH 不是合法 JSON
    if (!doc.isObject()) return fail(pErr, QCoreApplication::translate("AsmVars", "顶层不是对象"));   // 20261010 ZJH 不是对象
    *pOut = doc.object();   // 20261010 ZJH 写出
    return true;            // 20261010 ZJH 成功
}

void asmKeepBadFile(const QString& strPath) {
    const QString strBad = strPath + QStringLiteral(".bad");   // 20261010 ZJH 另存名
    QFile::remove(strBad);                                     // 20261010 ZJH 旧的 .bad 让位（只留最近一次坏的）
    QFile::copy(strPath, strBad);                              // 20261010 ZJH 拷一份：原文件留给下一次落盘覆盖
}

QString asmSafeDirName(const QString& strName) {
    // 20261011 ZJH Windows 文件名非法字符 → 全角（看上去还是那个字，不像下划线那样丢信息）；s_strBad 与 s_strFull 逐位对应
    static const QString s_strBad = QStringLiteral("<>:\"/\\|?*");
    static const QString s_strFull = QStringLiteral("＜＞：＂／＼｜？＊");   // i18n: skip（全角符号）
    QString str = strName;   // 20261011 ZJH 工作副本
    for (QChar& c : str) {
        const qsizetype n = s_strBad.indexOf(c);   // 20261011 ZJH 是不是非法字符
        if (n >= 0) c = s_strFull.at(n);
    }
    // 20261011 ZJH 结尾的点与空格：Windows 建目录时悄悄去掉（「装配.」与「装配」撞进同一个目录）——换成全角点 / 全角空格
    for (qsizetype i = str.size() - 1; i >= 0; --i) {
        if (str.at(i) == QLatin1Char('.')) str[i] = QChar(0xFF0E);        // 20261011 ZJH 全角点「．」
        else if (str.at(i) == QLatin1Char(' ')) str[i] = QChar(0x3000);   // 20261011 ZJH 全角空格
        else break;                                                       // 20261011 ZJH 碰到别的字就停：中间的点与空格不动
    }
    if (str.isEmpty()) str = QStringLiteral("_");   // 20261011 ZJH 空名兜底
    return str;                                      // 20261011 ZJH 交回
}

AsmVarsStore::AsmVarsStore(const QString& strDir) : m_strDir(strDir) {}

QString AsmVarsStore::fileOf(const QString& strProduct) const {
    return fileFor(m_strDir, strProduct);   // 20261012 ZJH Q8 同一套命名（静态函数也给组合根用）
}

QString AsmVarsStore::fileFor(const QString& strDir, const QString& strProduct) {
    QString strName = strProduct.trimmed();   // 20261010 ZJH 品种名
    // 20261010 ZJH Windows 文件名非法字符换下划线（品种名是现场填的，可能带 / : 之类）
    for (QChar& c : strName) {
        if (QStringLiteral("\\/:*?\"<>|").contains(c)) c = QLatin1Char('_');
    }
    if (strName.isEmpty()) strName = QStringLiteral("_");   // 20261010 ZJH 空名兜底
    return strDir + QLatin1Char('/') + strName + QStringLiteral(".vars.json");   // 20261010 ZJH 一品种一文件
}

bool AsmVarsStore::load(const QString& strProduct, QString* pWarn) {
    const QString strFile = fileOf(strProduct);   // 20261010 ZJH 这个品种的文件
    AsmVarsData d;                                // 20261010 ZJH 读到的（缺省 = 空）
    QString strWarn;                              // 20261010 ZJH 告警
    QJsonObject o;                                // 20261010 ZJH 文件内容
    bool bMissing = false;                        // 20261010 ZJH 文件不存在
    QString strErr;                               // 20261010 ZJH 读 / 解析的原因
    if (asmReadJsonObject(strFile, &o, &bMissing, &strErr)) {
        // 20261010 ZJH 读到了：字段不对也算坏（不静默取 0）；20261012 ZJH Q7 评审 A-M8：EWMA 段读坏只丢这一段，告警照交回
        QString strEwmaWarn;   // 20261012 ZJH EWMA 段的告警
        if (AsmVarsData::fromJson(o, &d, &strErr, &strEwmaWarn)) {
            strWarn = strEwmaWarn;
        } else {
            d = AsmVarsData();   // 20261010 ZJH 按空起
            strWarn = QCoreApplication::translate("AsmVars", "引擎变量文件「%1」读不进来（%2），按空变量起，原文件另存为 .bad").arg(strFile, strErr);
            asmKeepBadFile(strFile);   // 20261010 ZJH 留证据
        }
    } else if (!bMissing) {
        // 20261010 ZJH 文件在但坏了
        strWarn = QCoreApplication::translate("AsmVars", "引擎变量文件「%1」读不进来（%2），按空变量起，原文件另存为 .bad").arg(strFile, strErr);
        asmKeepBadFile(strFile);   // 20261010 ZJH 留证据
    }
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 换品种与数据在一把锁里
        m_strProduct = strProduct;     // 20261010 ZJH 当前品种
        m_data = d;                    // 20261010 ZJH 数据
    }
    m_nRevision.fetch_add(1);     // 20261010 ZJH 界面要刷新
    if (pWarn) *pWarn = strWarn;  // 20261010 ZJH 交回告警（空 = 一切正常）
    return true;                  // 20261010 ZJH 工位照常能用
}

QString AsmVarsStore::product() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_strProduct;           // 20261010 ZJH 当前品种
}

AsmVarsData AsmVarsStore::snapshot() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_data;                 // 20261010 ZJH 拷贝
}

quint64 AsmVarsStore::revision() const {
    return m_nRevision.load();   // 20261010 ZJH 改动计数
}

void AsmVarsStore::update(const std::function<void(AsmVarsData&)>& fn) {
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁里改：快照永远完整
        if (fn) fn(m_data);            // 20261010 ZJH 调用方的改动
    }
    m_nRevision.fetch_add(1);   // 20261010 ZJH 改动计数
}

bool AsmVarsStore::updateForProduct(const QString& strProduct, const std::function<void(AsmVarsData&)>& fn) {
    {
        QMutexLocker lock(&m_mutex);                  // 20261012 ZJH 品种与数据在同一把锁里核
        if (m_strProduct != strProduct) return false; // 20261012 ZJH 品种刚换了：不改
        if (fn) fn(m_data);                           // 20261012 ZJH 调用方的改动
    }
    m_nRevision.fetch_add(1);   // 20261012 ZJH 改动计数
    return true;                // 20261012 ZJH 改了
}

bool AsmVarsStore::save(QString* pErr) {
    QMutexLocker saveLock(&m_saveMutex);   // 20261012 ZJH Q7 评审 B-Q1：落盘一个一个来——界面线程的立即落盘与工位线程的一轮收尾撞上时，后拷的后写
    QString strProduct;   // 20261010 ZJH 当前品种（锁里取）
    AsmVarsData d;        // 20261010 ZJH 数据（锁里拷）
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁只罩拷贝，写盘在锁外（界面读快照不被 I/O 卡住）
        strProduct = m_strProduct;
        d = m_data;
    }
    QJsonObject o;   // 20261010 ZJH 序列化结果
    if (!d.toJson(&o, pErr)) return false;   // 20261010 ZJH 有非有限数：拒，文件不动
    return asmWriteJsonAtomic(fileOf(strProduct), o, pErr);   // 20261010 ZJH 写这个品种的文件
}

QString AsmVarsStore::filePath() const {
    return fileOf(product());   // 20261010 ZJH 当前品种的文件
}

}   // namespace quartz::assembly
