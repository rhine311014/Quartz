// 20261012 ZJH Q9a 机械手通用 TCP 文本协议：设置与编解码（见 AsmRobotProtocol.h）
#include "AsmRobotProtocol.h"

#include <QCoreApplication>     // QCoreApplication::translate：原因文字
#include <QRegularExpression>   // 模板占位、数的分隔
#include <QStringList>
#include <algorithm>            // std::clamp / std::count
#include <cmath>                // std::isfinite

namespace quartz::assembly {

namespace {

// 20261012 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261012 ZJH 写出原因
    return false;               // 20261012 ZJH 统一返回失败
}

// 20261012 ZJH 关键字之后要剥掉的分隔（空白、逗号、分号、冒号）
bool isSep(QChar ch) {
    return ch.isSpace() || ch == QLatin1Char(',') || ch == QLatin1Char(';') || ch == QLatin1Char(':');
}

// 20261012 ZJH POS 字段表：逗号分开、去空白、小写
QStringList fieldsOf(const QString& strFields) {
    QStringList lst;   // 20261012 ZJH 结果
    for (const QString& s : strFields.split(QLatin1Char(','), Qt::SkipEmptyParts)) lst << s.trimmed().toLower();
    return lst;        // 20261012 ZJH 交回
}

// 20261012 ZJH 认得的占位 / 字段名（z / rx / ry 是恒定值；_ 只在 POS 字段里表示「这个数不要」）
const QStringList& knownNames() {
    static const QStringList s_lst = {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z"), QStringLiteral("rx"), QStringLiteral("ry"), QStringLiteral("rz")};
    return s_lst;
}

// 20261012 ZJH Q9b-T6 MOVE 模板认得的占位：位姿字段 + 增量 dx / dy / drz（POS 字段不认增量：读回的是绝对位姿）
const QStringList& knownMoveNames() {
    static const QStringList s_lst = knownNames() + QStringList{QStringLiteral("dx"), QStringLiteral("dy"), QStringLiteral("drz")};
    return s_lst;
}

}   // namespace

bool AsmRobotMotionDef::validate(QString* pErr) const {
    // 20261012 ZJH ⓪ Q9a 评审 A-M4：模板与关键字都得是一行字（回车、换行在线路上会变成两行，一问一答从此错位）
    const struct { const QString* pStr; const char* szWhat; } arrLine[] = {
        {&strMove, QT_TRANSLATE_NOOP("AsmRobotProtocol", "MOVE 模板")},
        {&strAck, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「接了」应答")},
        {&strError, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「拒了 / 出错」应答")},
        {&strDone, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「到位」行")},
        {&strGetPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "读位姿命令")},
        {&strPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿应答")},
        {&strPosFields, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿字段")},
    };
    for (const auto& l : arrLine) {
        if (!asmRobotTextIsOneLine(*l.pStr)) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的%1里有回车、换行等控制字符（要一行字）")
                                  .arg(QCoreApplication::translate("AsmRobotProtocol", l.szWhat)));
        }
    }
    // 20261012 ZJH ① MOVE 模板：占位都认得，x / y / rz 一个不能少（20261012 ZJH Q9b-T6 每根轴绝对或增量二选一：x 或 dx、y 或 dy、rz 或 drz）
    static const QRegularExpression s_reTok(QStringLiteral("\\{([^{}]*)\\}"));
    QStringList lstFound;   // 20261012 ZJH 模板里出现的占位
    for (auto it = s_reTok.globalMatch(strMove); it.hasNext();) {
        const QString strTok = it.next().captured(1);   // 20261012 ZJH 花括号里的名字
        if (!knownMoveNames().contains(strTok)) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手 MOVE 模板里的占位「{%1}」不认识（认得 {x} {y} {z} {rx} {ry} {rz}，增量 {dx} {dy} {drz}）").arg(strTok));
        }
        lstFound << strTok;
    }
    const struct { const char* szAbs; const char* szDelta; } arrAxis[] = {{"x", "dx"}, {"y", "dy"}, {"rz", "drz"}};   // 20261012 ZJH Q9b-T6 绝对 / 增量
    for (const auto& a : arrAxis) {
        if (!lstFound.contains(QLatin1String(a.szAbs)) && !lstFound.contains(QLatin1String(a.szDelta))) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手 MOVE 模板少了占位「{%1}」（或增量「{%2}」）")
                                  .arg(QLatin1String(a.szAbs), QLatin1String(a.szDelta)));
        }
    }
    // 20261012 ZJH ② 关键字不能空（不等 DONE 时到位关键字用不着）
    const struct { const QString* pKey; const char* szWhat; bool bNeed; } arrKey[] = {
        {&strAck, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「接了」应答"), true},
        {&strError, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「拒了 / 出错」应答"), true},
        {&strDone, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「到位」行"), bWaitDone},
        {&strGetPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "读位姿命令"), true},
        {&strPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿应答"), true},
    };
    for (const auto& k : arrKey) {
        if (k.bNeed && k.pKey->trimmed().isEmpty()) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的%1关键字不能空").arg(QCoreApplication::translate("AsmRobotProtocol", k.szWhat)));
        }
    }
    // 20261012 ZJH ③ POS 字段：认得、x / y / rz 各一个、别的最多一个（_ 不限）
    const QStringList lstFields = fieldsOf(strPosFields);
    for (const QString& f : lstFields) {
        if (f != QStringLiteral("_") && !knownNames().contains(f)) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段「%1」不认识（认得 x y z rx ry rz，_ 表示不要）").arg(f));
        }
        if (f != QStringLiteral("_") && lstFields.count(f) > 1) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段「%1」出现了不止一次").arg(f));
        }
    }
    for (const char* sz : {"x", "y", "rz"}) {
        if (!lstFields.contains(QLatin1String(sz))) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段里少了「%1」").arg(QLatin1String(sz)));
        }
    }
    // 20261012 ZJH ④ 数的范围（NaN 也拒）
    if (!(std::isfinite(dZ) && std::isfinite(dRx) && std::isfinite(dRy))) {
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的恒定 Z / Rx / Ry 要是有限数"));
    }
    if (nDecimals < 0 || nDecimals > 6) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的小数位 %1 不合法（要 0–6）").arg(nDecimals));
    if (!(dInPosMm > 0.0 && dInPosMm <= 10.0) || !(dInPosDeg > 0.0 && dInPosDeg <= 10.0)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的到位门限要在 (0, 10] 里（现在 %1 mm、%2°）").arg(dInPosMm).arg(dInPosDeg));
    }
    if (nAckTimeoutMs < 50 || nAckTimeoutMs > 2000) {
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手等应答的时限 %1 ms 不合法（要 50–2000：通道单次请求最长 2 秒）").arg(nAckTimeoutMs));
    }
    if (nPollMs < 10 || nPollMs > 1000) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手轮询到位的周期 %1 ms 不合法（要 10–1000）").arg(nPollMs));
    return true;   // 20261012 ZJH 合法
}

bool AsmRobotReqDef::validate(QString* pErr) const {
    // 20261012 ZJH ① 请求关键字
    if (strRequest.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的关键字不能空"));
    // 20261012 ZJH Q9a 评审 A-M4：一行字（回车、换行会让回复变成两行）
    if (!asmRobotTextIsOneLine(strRequest)) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的关键字里有回车、换行等控制字符（要一行字）"));
    // 20261012 ZJH ② 两个回复模板：不空、占位认得
    static const QRegularExpression s_reTok(QStringLiteral("\\{([^{}]*)\\}"));
    static const QStringList s_lstOk = {QStringLiteral("cmd"), QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("rz"), QStringLiteral("dx"),
                                        QStringLiteral("dy"), QStringLiteral("dd"), QStringLiteral("loops"), QStringLiteral("part")};
    static const QStringList s_lstNg = {QStringLiteral("cmd"), QStringLiteral("err"), QStringLiteral("part")};
    const struct { const QString* pTpl; const QStringList* pKnown; const char* szWhat; } arrTpl[] = {
        {&strOk, &s_lstOk, QT_TRANSLATE_NOOP("AsmRobotProtocol", "成功回复")},
        {&strNg, &s_lstNg, QT_TRANSLATE_NOOP("AsmRobotProtocol", "NG 回复")},
    };
    for (const auto& t : arrTpl) {
        const QString strWhat = QCoreApplication::translate("AsmRobotProtocol", t.szWhat);   // 20261012 ZJH 哪一个模板
        if (t.pTpl->trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板不能空").arg(strWhat));
        if (!asmRobotTextIsOneLine(*t.pTpl)) {   // 20261012 ZJH Q9a 评审 A-M4
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板里有回车、换行等控制字符（要一行字）").arg(strWhat));
        }
        for (auto it = s_reTok.globalMatch(*t.pTpl); it.hasNext();) {
            const QString strTok = it.next().captured(1);   // 20261012 ZJH 花括号里的名字
            if (!t.pKnown->contains(strTok)) {
                return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板里的占位「{%2}」不认识（认得 %3）")
                                      .arg(strWhat, strTok, QStringLiteral("{") + t.pKnown->join(QStringLiteral("} {")) + QStringLiteral("}")));
            }
        }
    }
    // 20261012 ZJH ③ 小数位
    if (nDecimals < 0 || nDecimals > 6) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求回复的小数位 %1 不合法（要 0–6）").arg(nDecimals));
    return true;   // 20261012 ZJH 合法
}

bool asmRobotLineIs(const QString& strKeyword, const QByteArray& line, QString* pRest) {
    const QString strKey = strKeyword.trimmed();               // 20261012 ZJH 关键字
    if (strKey.isEmpty()) return false;                        // 20261012 ZJH 空关键字什么都不认
    const QString strLine = QString::fromUtf8(line).trimmed();  // 20261012 ZJH 这一行
    if (!strLine.startsWith(strKey, Qt::CaseInsensitive)) return false;
    // 20261012 ZJH 关键字后面紧跟字母数字就不是这个词（OK 不认成 OKAY、POS 不认成 POSE）
    if (strLine.size() > strKey.size() && strLine.at(strKey.size()).isLetterOrNumber()) return false;
    if (pRest) {
        QString strRest = strLine.mid(strKey.size());   // 20261012 ZJH 关键字之后
        while (!strRest.isEmpty() && isSep(strRest.front())) strRest.remove(0, 1);
        while (!strRest.isEmpty() && isSep(strRest.back())) strRest.chop(1);
        *pRest = strRest;
    }
    return true;
}

QString asmRobotNumber(double dValue, int nDecimals) {
    QString str = QString::number(dValue, 'f', std::clamp(nDecimals, 0, 6));   // 20261012 ZJH 定点（C 口径小数点）
    // 20261012 ZJH −0（含 −0.000）写成 0：机器人程序拿到「-0.000」有的会解析出错
    if (str.startsWith(QLatin1Char('-'))) {
        bool bAllZero = true;   // 20261012 ZJH 负号后面全是 0 与小数点
        for (int i = 1; i < str.size(); ++i) {
            if (str.at(i) != QLatin1Char('0') && str.at(i) != QLatin1Char('.')) {
                bAllZero = false;
                break;
            }
        }
        if (bAllZero) str.remove(0, 1);
    }
    return str;   // 20261012 ZJH 交回
}

align::AxisVec asmRobotRoundedAxes(const AsmRobotMotionDef& def, const align::AxisVec& axes) {
    align::AxisVec out = axes;   // 20261012 ZJH 轴数与第 4 根照抄
    for (int i = 0; i < std::min(axes.nCount, 3); ++i) {
        out.arrV[static_cast<std::size_t>(i)] = asmRobotNumber(axes.arrV[static_cast<std::size_t>(i)], def.nDecimals).toDouble();   // 20261012 ZJH 与 MOVE 同一个写法再读回
    }
    return out;   // 20261012 ZJH 交回
}

bool asmRobotTextIsOneLine(const QString& str) {
    return !str.contains(QLatin1Char('\r')) && !str.contains(QLatin1Char('\n')) && !str.contains(QChar(0));   // 20261012 ZJH 一行字
}

bool asmRobotMoveNeedsCurrent(const AsmRobotMotionDef& def) {
    return def.strMove.contains(QStringLiteral("{dx}")) || def.strMove.contains(QStringLiteral("{dy}")) || def.strMove.contains(QStringLiteral("{drz}"));
}

double asmRobotWrapDeg(double dDeg) {
    double dWrapped = std::remainder(dDeg, 360.0);   // 20261012 ZJH [−180, 180]
    if (dWrapped <= -180.0) dWrapped += 360.0;       // 20261012 ZJH −180 归到 +180
    return dWrapped;                                 // 20261012 ZJH 交回
}

align::AxisVec asmRobotSentAxes(const AsmRobotMotionDef& def, const align::AxisVec& target, const align::AxisVec* pCurrent) {
    align::AxisVec out = asmRobotRoundedAxes(def, target);   // 20261012 ZJH 绝对占位：取整后的目标
    if (!pCurrent) return out;
    const char* arrDelta[3] = {"{dx}", "{dy}", "{drz}"};    // 20261012 ZJH 三根轴的增量占位
    for (int i = 0; i < std::min(target.nCount, 3); ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        if (!def.strMove.contains(QLatin1String(arrDelta[i]))) continue;   // 20261012 ZJH 这根轴走绝对
        double dDelta = target.arrV[k] - pCurrent->arrV[k];                // 20261012 ZJH 增量
        if (i == 2) dDelta = asmRobotWrapDeg(dDelta);                      // 20261012 ZJH Rz 走近的那一边
        out.arrV[k] = pCurrent->arrV[k] + asmRobotNumber(dDelta, def.nDecimals).toDouble();   // 20261012 ZJH 当前 + 机械手收到的增量
    }
    return out;   // 20261012 ZJH 交回
}

QByteArray asmRobotFormatMove(const AsmRobotMotionDef& def, const align::AxisVec& axes, const align::AxisVec* pCurrent) {
    // 20261012 ZJH Q9b-T6 有增量占位却没给当前位姿：交回空行（调用方据此不发）
    if (!pCurrent && asmRobotMoveNeedsCurrent(def)) return QByteArray();
    QString str = def.strMove;          // 20261012 ZJH 模板
    const int nDec = def.nDecimals;     // 20261012 ZJH 小数位
    // 20261012 ZJH Q9b-T6 增量占位（「{dx}」里没有「{x}」这个子串，先后无所谓）
    if (pCurrent) {
        str.replace(QStringLiteral("{dx}"), asmRobotNumber(axes.arrV[0] - pCurrent->arrV[0], nDec));
        str.replace(QStringLiteral("{dy}"), asmRobotNumber(axes.arrV[1] - pCurrent->arrV[1], nDec));
        str.replace(QStringLiteral("{drz}"), asmRobotNumber(asmRobotWrapDeg(axes.arrV[2] - pCurrent->arrV[2]), nDec));
    }
    // 20261012 ZJH 占位一个个换（{rx} 里没有「{x}」这个子串，先后无所谓）
    str.replace(QStringLiteral("{x}"), asmRobotNumber(axes.arrV[0], nDec));
    str.replace(QStringLiteral("{y}"), asmRobotNumber(axes.arrV[1], nDec));
    str.replace(QStringLiteral("{rz}"), asmRobotNumber(axes.arrV[2], nDec));
    str.replace(QStringLiteral("{z}"), asmRobotNumber(def.dZ, nDec));
    str.replace(QStringLiteral("{rx}"), asmRobotNumber(def.dRx, nDec));
    str.replace(QStringLiteral("{ry}"), asmRobotNumber(def.dRy, nDec));
    return str.toUtf8();   // 20261012 ZJH 交回（不带结束符）
}

bool asmRobotParsePos(const AsmRobotMotionDef& def, const QByteArray& line, align::AxisVec* pAxes, QString* pErr) {
    QString strRest;   // 20261012 ZJH 关键字之后的数
    if (!asmRobotLineIs(def.strPos, line, &strRest)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答看不懂（要「%1」开头）：%2").arg(def.strPos, QString::fromUtf8(line)));
    }
    const QStringList lstFields = fieldsOf(def.strPosFields);                    // 20261012 ZJH 各数的含义
    static const QRegularExpression s_reSep(QStringLiteral("[,;\\s]+"));          // 20261012 ZJH 数之间的分隔
    const QStringList lstNums = strRest.split(s_reSep, Qt::SkipEmptyParts);      // 20261012 ZJH 各数
    if (lstNums.size() != lstFields.size()) {
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答有 %1 个数，要 %2 个（%3）：%4")
                              .arg(lstNums.size()).arg(lstFields.size()).arg(def.strPosFields, QString::fromUtf8(line)));
    }
    double dX = 0.0, dY = 0.0, dRz = 0.0;   // 20261012 ZJH 要的三个
    for (int i = 0; i < lstNums.size(); ++i) {
        bool bOk = false;                                        // 20261012 ZJH 解析成没成
        const double dV = lstNums.at(i).toDouble(&bOk);          // 20261012 ZJH 这一个数（C 口径）
        if (!bOk || !std::isfinite(dV)) {
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答第 %1 个数「%2」不是数：%3").arg(i + 1).arg(lstNums.at(i), QString::fromUtf8(line)));
        }
        const QString& f = lstFields.at(i);   // 20261012 ZJH 它的含义
        if (f == QStringLiteral("x")) dX = dV;
        else if (f == QStringLiteral("y")) dY = dV;
        else if (f == QStringLiteral("rz")) dRz = dV;
    }
    if (pAxes) {
        align::AxisVec out;   // 20261012 ZJH 实轴 X / Y / Rz
        out.nCount = 3;
        out.arrV = {dX, dY, dRz, 0.0};
        *pAxes = out;
    }
    return true;   // 20261012 ZJH 成功
}

}   // namespace quartz::assembly
