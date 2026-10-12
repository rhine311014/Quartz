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
    m.nTsMs = static_cast<qint64>(dTs);   // 20261010 ZJH 整毫秒
    const QJsonValue vPos = o.value(QStringLiteral("position"));   // 20261010 ZJH 位置名
    if (!vPos.isUndefined() && !vPos.isString()) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「%1」应当是文字").arg(strPath + QStringLiteral(".position")));
    }
    m.strPosition = vPos.toString();   // 20261010 ZJH 缺键 = 空串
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

}   // namespace

align::OffsetEntry AsmVarsData::offsetGroup(int nGroup) const {
    if (nGroup < 0 || nGroup >= vecOffsetGroups.size()) return align::OffsetEntry{};   // 20261011 ZJH 越界：零补偿
    return vecOffsetGroups.at(nGroup);                                                  // 20261011 ZJH 这一组
}

bool AsmVarsData::toJson(QJsonObject* pOut, QString* pErr) const {
    QJsonObject o = extra;   // 20261010 ZJH 从不认识的键起
    o.insert(QStringLiteral("version"), 2);   // 20261010 ZJH 格式版本（20261011 ZJH Q2a-T2 升 2：补偿表 25 组 + 基础 + 目标）
    if (!putMarks(&o, QStringLiteral("targets"), mapTargets, pErr)) return false;
    if (!putMarks(&o, QStringLiteral("objects"), mapObjects, pErr)) return false;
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
        oEwma.insert(QStringLiteral("calibTsMs"), static_cast<double>(ewma.nCalibTsMs));   // 20261012 ZJH 对应的标定时刻
        o.insert(QStringLiteral("ewma"), oEwma);
    }
    *pOut = o;     // 20261010 ZJH 全部写成才交出
    return true;   // 20261010 ZJH 成功
}

bool AsmVarsData::fromJson(const QJsonObject& o, AsmVarsData* pOut, QString* pErr) {
    AsmVarsData d;   // 20261010 ZJH 缺省起
    // 20261010 ZJH 认识的键；其余进 extra
    static const QStringList s_lstKnown = {QStringLiteral("version"), QStringLiteral("targets"), QStringLiteral("objects"), QStringLiteral("offset"),
                                           QStringLiteral("output"), QStringLiteral("residual"), QStringLiteral("axisCurrent"),
                                           QStringLiteral("offsetGroups"), QStringLiteral("baseOffset"), QStringLiteral("targetOffset"),
                                           QStringLiteral("ewma")};   // 20261012 ZJH Q7
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!s_lstKnown.contains(it.key())) d.extra.insert(it.key(), it.value());   // 20261010 ZJH 留着
    }
    if (!getMarks(o, QStringLiteral("targets"), &d.mapTargets, pErr)) return false;
    if (!getMarks(o, QStringLiteral("objects"), &d.mapObjects, pErr)) return false;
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
    // 20261012 ZJH Q7：EWMA 偏置段（没有 = 全零：老文件、没开过的工位）
    QJsonObject oEwma;
    if (!getObj(o, QStringLiteral("ewma"), QString(), &oEwma, pErr)) return false;
    if (!getTriple(oEwma, QStringLiteral("bias"), QStringLiteral("ewma"), &d.ewma.poseBias.dX, &d.ewma.poseBias.dY, &d.ewma.poseBias.dDeg, pErr)) return false;
    double dN = 0.0;   // 20261012 ZJH 件数（JSON 里是数）
    if (!getNum(oEwma, QStringLiteral("n"), QStringLiteral("ewma"), &dN, pErr)) return false;
    if (dN < 0.0 || dN > 2147483647.0 || dN != std::floor(dN)) {
        return fail(pErr, QCoreApplication::translate("AsmVars", "引擎变量「ewma.n」应当是非负整数"));
    }
    d.ewma.nUpdates = static_cast<int>(dN);
    if (!getBool(oEwma, QStringLiteral("hasLast"), QStringLiteral("ewma"), &d.ewma.bHasLast, pErr)) return false;
    if (!getTriple(oEwma, QStringLiteral("lastE"), QStringLiteral("ewma"), &d.ewma.poseLastE.dX, &d.ewma.poseLastE.dY, &d.ewma.poseLastE.dDeg, pErr)) return false;
    double dTs = 0.0, dCalibTs = 0.0;   // 20261012 ZJH 两个时刻（double 能精确存到 2^53 毫秒）
    if (!getNum(oEwma, QStringLiteral("tsMs"), QStringLiteral("ewma"), &dTs, pErr)) return false;
    if (!getNum(oEwma, QStringLiteral("calibTsMs"), QStringLiteral("ewma"), &dCalibTs, pErr)) return false;
    d.ewma.nUpdatedMs = static_cast<qint64>(dTs);
    d.ewma.nCalibTsMs = static_cast<qint64>(dCalibTs);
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
    QString strName = strProduct.trimmed();   // 20261010 ZJH 品种名
    // 20261010 ZJH Windows 文件名非法字符换下划线（品种名是现场填的，可能带 / : 之类）
    for (QChar& c : strName) {
        if (QStringLiteral("\\/:*?\"<>|").contains(c)) c = QLatin1Char('_');
    }
    if (strName.isEmpty()) strName = QStringLiteral("_");   // 20261010 ZJH 空名兜底
    return m_strDir + QLatin1Char('/') + strName + QStringLiteral(".vars.json");   // 20261010 ZJH 一品种一文件
}

bool AsmVarsStore::load(const QString& strProduct, QString* pWarn) {
    const QString strFile = fileOf(strProduct);   // 20261010 ZJH 这个品种的文件
    AsmVarsData d;                                // 20261010 ZJH 读到的（缺省 = 空）
    QString strWarn;                              // 20261010 ZJH 告警
    QJsonObject o;                                // 20261010 ZJH 文件内容
    bool bMissing = false;                        // 20261010 ZJH 文件不存在
    QString strErr;                               // 20261010 ZJH 读 / 解析的原因
    if (asmReadJsonObject(strFile, &o, &bMissing, &strErr)) {
        // 20261010 ZJH 读到了：字段不对也算坏（不静默取 0）
        if (!AsmVarsData::fromJson(o, &d, &strErr)) {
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

bool AsmVarsStore::save(QString* pErr) {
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
