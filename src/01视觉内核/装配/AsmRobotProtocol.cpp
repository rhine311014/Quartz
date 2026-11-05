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
    return ch.isSpace() || ch == QLatin1Char(',') || ch == QLatin1Char(';') || ch == QLatin1Char(':');  // 20261031 ZJH 空白、逗号、分号、冒号都算分隔
}

// 20261012 ZJH POS 字段表：逗号分开、去空白、小写
QStringList fieldsOf(const QString& strFields) {
    QStringList lst;   // 20261012 ZJH 结果
    // 20261031 ZJH 逗号切开，丢空段，每段去空白转小写
    for (const QString& s : strFields.split(QLatin1Char(','), Qt::SkipEmptyParts)) lst << s.trimmed().toLower();
    return lst;        // 20261012 ZJH 交回
}

// 20261012 ZJH 认得的占位 / 字段名（z / rx / ry 是恒定值；_ 只在 POS 字段里表示「这个数不要」）
const QStringList& knownNames() {
    // 20261031 ZJH 位姿字段认得的六个名字
    static const QStringList s_lst = {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z"), QStringLiteral("rx"), QStringLiteral("ry"), QStringLiteral("rz")};
    return s_lst;  // 20261031 ZJH 交回同一份静态表
}

// 20261012 ZJH Q9b-T6 MOVE 模板认得的占位：位姿字段 + 增量 dx / dy / drz（POS 字段不认增量：读回的是绝对位姿）
const QStringList& knownMoveNames() {
    // 20261031 ZJH 位姿字段名再加三个增量名
    static const QStringList s_lst = knownNames() + QStringList{QStringLiteral("dx"), QStringLiteral("dy"), QStringLiteral("drz")};
    return s_lst;  // 20261031 ZJH 交回同一份静态表
}

}   // namespace

// 20261031 ZJH 核机械手运动协议设置：一行字、占位认得且三轴齐、关键字不空、字段合法、数在范围里
bool AsmRobotMotionDef::validate(QString* pErr) const {
    // 20261012 ZJH ⓪ Q9a 评审 A-M4：模板与关键字都得是一行字（回车、换行在线路上会变成两行，一问一答从此错位）
    const struct { const QString* pStr; const char* szWhat; } arrLine[] = {
        {&strMove, QT_TRANSLATE_NOOP("AsmRobotProtocol", "MOVE 模板")},  // 20261031 ZJH 每项：要核的字段与它给人看的名字
        {&strAck, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「接了」应答")},
        {&strError, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「拒了 / 出错」应答")},
        {&strDone, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「到位」行")},
        {&strGetPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "读位姿命令")},
        {&strPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿应答")},
        {&strPosFields, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿字段")},
    };
    for (const auto& l : arrLine) {  // 20261031 ZJH 逐项核是不是一行字
        if (!asmRobotTextIsOneLine(*l.pStr)) {  // 20261031 ZJH 含回车、换行或空字符
            // 20261031 ZJH 原因：点名哪一项
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的%1里有回车、换行等控制字符（要一行字）")
                                  .arg(QCoreApplication::translate("AsmRobotProtocol", l.szWhat)));
        }
    }
    // 20261012 ZJH ① MOVE 模板：占位都认得，x / y / rz 一个不能少（20261012 ZJH Q9b-T6 每根轴绝对或增量二选一：x 或 dx、y 或 dy、rz 或 drz）
    static const QRegularExpression s_reTok(QStringLiteral("\\{([^{}]*)\\}"));
    QStringList lstFound;   // 20261012 ZJH 模板里出现的占位
    // 20261031 ZJH 逐个取出 MOVE 模板里的占位
    for (auto it = s_reTok.globalMatch(strMove); it.hasNext();) {
        const QString strTok = it.next().captured(1);   // 20261012 ZJH 花括号里的名字
        if (!knownMoveNames().contains(strTok)) {       // 20261031 ZJH 不认识的占位
            // 20261031 ZJH 原因：点名占位，列出认得的
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手 MOVE 模板里的占位「{%1}」不认识（认得 {x} {y} {z} {rx} {ry} {rz}，增量 {dx} {dy} {drz}）").arg(strTok));
        }
        lstFound << strTok;  // 20261031 ZJH 记下出现过的占位
    }
    const struct { const char* szAbs; const char* szDelta; } arrAxis[] = {{"x", "dx"}, {"y", "dy"}, {"rz", "drz"}};   // 20261012 ZJH Q9b-T6 绝对 / 增量
    for (const auto& a : arrAxis) {  // 20261031 ZJH 三根轴逐根核
        if (!lstFound.contains(QLatin1String(a.szAbs)) && !lstFound.contains(QLatin1String(a.szDelta))) {             // 20261031 ZJH 绝对与增量占位都没有
            // 20261031 ZJH 原因：点名少了哪根轴的占位
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手 MOVE 模板少了占位「{%1}」（或增量「{%2}」）")
                                  .arg(QLatin1String(a.szAbs), QLatin1String(a.szDelta)));
        }
    }
    // 20261012 ZJH ② 关键字不能空（不等 DONE 时到位关键字用不着）
    const struct { const QString* pKey; const char* szWhat; bool bNeed; } arrKey[] = {
        {&strAck, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「接了」应答"), true},  // 20261031 ZJH 每项：关键字、给人看的名字、要不要非空
        {&strError, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「拒了 / 出错」应答"), true},
        {&strDone, QT_TRANSLATE_NOOP("AsmRobotProtocol", "「到位」行"), bWaitDone},
        {&strGetPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "读位姿命令"), true},
        {&strPos, QT_TRANSLATE_NOOP("AsmRobotProtocol", "位姿应答"), true},
    };
    for (const auto& k : arrKey) {  // 20261031 ZJH 逐个核关键字
        if (k.bNeed && k.pKey->trimmed().isEmpty()) {  // 20261031 ZJH 要用到却是空的
            // 20261031 ZJH 原因：点名哪个关键字
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的%1关键字不能空").arg(QCoreApplication::translate("AsmRobotProtocol", k.szWhat)));
        }
    }
    // 20261012 ZJH ③ POS 字段：认得、x / y / rz 各一个、别的最多一个（_ 不限）
    const QStringList lstFields = fieldsOf(strPosFields);
    for (const QString& f : lstFields) {  // 20261031 ZJH 逐个核位姿字段
        if (f != QStringLiteral("_") && !knownNames().contains(f)) {  // 20261031 ZJH 不是占位符「_」也不认识
            // 20261031 ZJH 原因：点名字段，列出认得的
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段「%1」不认识（认得 x y z rx ry rz，_ 表示不要）").arg(f));
        }
        if (f != QStringLiteral("_") && lstFields.count(f) > 1) {     // 20261031 ZJH 同一个字段出现了不止一次
            // 20261031 ZJH 原因：点名重复的字段
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段「%1」出现了不止一次").arg(f));
        }
    }
    for (const char* sz : {"x", "y", "rz"}) {  // 20261031 ZJH x / y / rz 三个必须都有
        if (!lstFields.contains(QLatin1String(sz))) {  // 20261031 ZJH 少了其中一个
            // 20261031 ZJH 原因：点名少了哪个
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手位姿应答的字段里少了「%1」").arg(QLatin1String(sz)));
        }
    }
    // 20261012 ZJH ④ 数的范围（NaN 也拒）
    if (!(std::isfinite(dZ) && std::isfinite(dRx) && std::isfinite(dRy))) {
        // 20261031 ZJH 原因：恒定 Z / Rx / Ry 不是有限数
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的恒定 Z / Rx / Ry 要是有限数"));
    }
    // 20261031 ZJH 小数位要在 0 到 6
    if (nDecimals < 0 || nDecimals > 6) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手协议的小数位 %1 不合法（要 0–6）").arg(nDecimals));
    if (!(dInPosMm > 0.0 && dInPosMm <= 10.0) || !(dInPosDeg > 0.0 && dInPosDeg <= 10.0)) {  // 20261031 ZJH 到位门限要在 (0, 10] 里（NaN 也不过）
        // 20261031 ZJH 原因：带上现在的两个门限
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的到位门限要在 (0, 10] 里（现在 %1 mm、%2°）").arg(dInPosMm).arg(dInPosDeg));
    }
    if (nAckTimeoutMs < 50 || nAckTimeoutMs > 2000) {  // 20261031 ZJH 应答时限要在 50 到 2000 ms
        // 20261031 ZJH 原因：带上现在的时限
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手等应答的时限 %1 ms 不合法（要 50–2000：通道单次请求最长 2 秒）").arg(nAckTimeoutMs));
    }
    // 20261031 ZJH 轮询周期要在 10 到 1000 ms
    if (nPollMs < 10 || nPollMs > 1000) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手轮询到位的周期 %1 ms 不合法（要 10–1000）").arg(nPollMs));
    return true;   // 20261012 ZJH 合法
}

// 20261031 ZJH 核机器人请求设置：关键字不空且一行、两个回复模板合法、小数位在范围里
bool AsmRobotReqDef::validate(QString* pErr) const {
    // 20261012 ZJH ① 请求关键字
    if (strRequest.trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的关键字不能空"));
    // 20261012 ZJH Q9a 评审 A-M4：一行字（回车、换行会让回复变成两行）
    if (!asmRobotTextIsOneLine(strRequest)) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的关键字里有回车、换行等控制字符（要一行字）"));
    // 20261012 ZJH ② 两个回复模板：不空、占位认得
    static const QRegularExpression s_reTok(QStringLiteral("\\{([^{}]*)\\}"));
    // 20261031 ZJH 成功回复认得的占位
    static const QStringList s_lstOk = {QStringLiteral("cmd"), QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("rz"), QStringLiteral("dx"),
                                        QStringLiteral("dy"), QStringLiteral("dd"), QStringLiteral("loops"), QStringLiteral("part")};
    // 20261031 ZJH NG 回复认得的占位
    static const QStringList s_lstNg = {QStringLiteral("cmd"), QStringLiteral("err"), QStringLiteral("part")};
    // 20261031 ZJH 两个模板逐个核：模板、认得的占位、给人看的名字
    const struct { const QString* pTpl; const QStringList* pKnown; const char* szWhat; } arrTpl[] = {
        {&strOk, &s_lstOk, QT_TRANSLATE_NOOP("AsmRobotProtocol", "成功回复")},  // 20261031 ZJH 每项：模板、认得的占位表、给人看的名字
        {&strNg, &s_lstNg, QT_TRANSLATE_NOOP("AsmRobotProtocol", "NG 回复")},
    };
    for (const auto& t : arrTpl) {               // 20261031 ZJH 逐个模板核
        const QString strWhat = QCoreApplication::translate("AsmRobotProtocol", t.szWhat);   // 20261012 ZJH 哪一个模板
        // 20261031 ZJH 模板不能空
        if (t.pTpl->trimmed().isEmpty()) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板不能空").arg(strWhat));
        if (!asmRobotTextIsOneLine(*t.pTpl)) {   // 20261012 ZJH Q9a 评审 A-M4
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板里有回车、换行等控制字符（要一行字）").arg(strWhat));  // 20261031 ZJH 原因：点名哪个模板
        }
        for (auto it = s_reTok.globalMatch(*t.pTpl); it.hasNext();) {  // 20261031 ZJH 逐个取出模板里的占位
            const QString strTok = it.next().captured(1);   // 20261012 ZJH 花括号里的名字
            if (!t.pKnown->contains(strTok)) {              // 20261031 ZJH 不认识的占位
                // 20261031 ZJH 原因：点名占位，列出这个模板认得的
                return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求的%1模板里的占位「{%2}」不认识（认得 %3）")
                                      .arg(strWhat, strTok, QStringLiteral("{") + t.pKnown->join(QStringLiteral("} {")) + QStringLiteral("}")));
            }
        }
    }
    // 20261012 ZJH ③ 小数位
    if (nDecimals < 0 || nDecimals > 6) return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机器人请求回复的小数位 %1 不合法（要 0–6）").arg(nDecimals));
    return true;   // 20261012 ZJH 合法
}

// 20261031 ZJH 这一行是不是以关键字开头（不分大小写，整词）；是的话交回关键字之后的部分
bool asmRobotLineIs(const QString& strKeyword, const QByteArray& line, QString* pRest) {
    const QString strKey = strKeyword.trimmed();               // 20261012 ZJH 关键字
    if (strKey.isEmpty()) return false;                        // 20261012 ZJH 空关键字什么都不认
    const QString strLine = QString::fromUtf8(line).trimmed();  // 20261012 ZJH 这一行
    if (!strLine.startsWith(strKey, Qt::CaseInsensitive)) return false;  // 20261031 ZJH 不是这个关键字开头
    // 20261012 ZJH 关键字后面紧跟字母数字就不是这个词（OK 不认成 OKAY、POS 不认成 POSE）
    if (strLine.size() > strKey.size() && strLine.at(strKey.size()).isLetterOrNumber()) return false;
    if (pRest) {  // 20261031 ZJH 调用方要关键字之后的部分
        QString strRest = strLine.mid(strKey.size());   // 20261012 ZJH 关键字之后
        while (!strRest.isEmpty() && isSep(strRest.front())) strRest.remove(0, 1);  // 20261031 ZJH 剥掉开头的分隔
        while (!strRest.isEmpty() && isSep(strRest.back())) strRest.chop(1);        // 20261031 ZJH 剥掉结尾的分隔
        *pRest = strRest;  // 20261031 ZJH 写出
    }
    return true;           // 20261031 ZJH 是这个关键字
}

// 20261031 ZJH 数写成定点文字：小数位钳到 0–6，负零写成 0
QString asmRobotNumber(double dValue, int nDecimals) {
    QString str = QString::number(dValue, 'f', std::clamp(nDecimals, 0, 6));   // 20261012 ZJH 定点（C 口径小数点）
    // 20261012 ZJH −0（含 −0.000）写成 0：机器人程序拿到「-0.000」有的会解析出错
    if (str.startsWith(QLatin1Char('-'))) {
        bool bAllZero = true;   // 20261012 ZJH 负号后面全是 0 与小数点
        for (int i = 1; i < str.size(); ++i) {  // 20261031 ZJH 看负号后面每一个字符
            if (str.at(i) != QLatin1Char('0') && str.at(i) != QLatin1Char('.')) {  // 20261031 ZJH 有非零数字
                bAllZero = false;               // 20261031 ZJH 不是全零
                break;
            }
        }
        if (bAllZero) str.remove(0, 1);  // 20261031 ZJH 全零：去掉负号
    }
    return str;   // 20261012 ZJH 交回
}

// 20261031 ZJH 前三根按协议小数位取整（与 MOVE 写出去的一样），轴数与第 4 根照抄
align::AxisVec asmRobotRoundedAxes(const AsmRobotMotionDef& def, const align::AxisVec& axes) {
    align::AxisVec out = axes;   // 20261012 ZJH 轴数与第 4 根照抄
    for (int i = 0; i < std::min(axes.nCount, 3); ++i) {  // 20261031 ZJH 至多前三根
        out.arrV[static_cast<std::size_t>(i)] = asmRobotNumber(axes.arrV[static_cast<std::size_t>(i)], def.nDecimals).toDouble();   // 20261012 ZJH 与 MOVE 同一个写法再读回
    }
    return out;   // 20261012 ZJH 交回
}

// 20261031 ZJH 是不是一行字：没有回车、换行、空字符
bool asmRobotTextIsOneLine(const QString& str) {
    return !str.contains(QLatin1Char('\r')) && !str.contains(QLatin1Char('\n')) && !str.contains(QChar(0));   // 20261012 ZJH 一行字
}

// 20261031 ZJH MOVE 模板里有没有增量占位（有就得先读当前位姿）
bool asmRobotMoveNeedsCurrent(const AsmRobotMotionDef& def) {
    // 20261031 ZJH 三个增量占位有一个就算
    return def.strMove.contains(QStringLiteral("{dx}")) || def.strMove.contains(QStringLiteral("{dy}")) || def.strMove.contains(QStringLiteral("{drz}"));
}

// 20261031 ZJH 角度折到 (−180, 180]
double asmRobotWrapDeg(double dDeg) {
    double dWrapped = std::remainder(dDeg, 360.0);   // 20261012 ZJH [−180, 180]
    if (dWrapped <= -180.0) dWrapped += 360.0;       // 20261012 ZJH −180 归到 +180
    return dWrapped;                                 // 20261012 ZJH 交回
}

// 20261031 ZJH 机械手真正收到的目标：绝对轴取整，增量轴等于当前加取整后的增量
align::AxisVec asmRobotSentAxes(const AsmRobotMotionDef& def, const align::AxisVec& target, const align::AxisVec* pCurrent) {
    align::AxisVec out = asmRobotRoundedAxes(def, target);   // 20261012 ZJH 绝对占位：取整后的目标
    if (!pCurrent) return out;  // 20261031 ZJH 没给当前位姿：全按绝对算
    const char* arrDelta[3] = {"{dx}", "{dy}", "{drz}"};    // 20261012 ZJH 三根轴的增量占位
    for (int i = 0; i < std::min(target.nCount, 3); ++i) {  // 20261031 ZJH 至多前三根
        const std::size_t k = static_cast<std::size_t>(i);                 // 20261031 ZJH 下标转成无符号，取数组元素
        if (!def.strMove.contains(QLatin1String(arrDelta[i]))) continue;   // 20261012 ZJH 这根轴走绝对
        double dDelta = target.arrV[k] - pCurrent->arrV[k];                // 20261012 ZJH 增量
        if (i == 2) dDelta = asmRobotWrapDeg(dDelta);                      // 20261012 ZJH Rz 走近的那一边
        out.arrV[k] = pCurrent->arrV[k] + asmRobotNumber(dDelta, def.nDecimals).toDouble();   // 20261012 ZJH 当前 + 机械手收到的增量
    }
    return out;   // 20261012 ZJH 交回
}

// 20261031 ZJH 按 MOVE 模板填占位成一行；有增量占位却没给当前位姿时交回空行
QByteArray asmRobotFormatMove(const AsmRobotMotionDef& def, const align::AxisVec& axes, const align::AxisVec* pCurrent) {
    // 20261012 ZJH Q9b-T6 有增量占位却没给当前位姿：交回空行（调用方据此不发）
    if (!pCurrent && asmRobotMoveNeedsCurrent(def)) return QByteArray();
    QString str = def.strMove;          // 20261012 ZJH 模板
    const int nDec = def.nDecimals;     // 20261012 ZJH 小数位
    // 20261012 ZJH Q9b-T6 增量占位（「{dx}」里没有「{x}」这个子串，先后无所谓）
    if (pCurrent) {
        // 20261031 ZJH X 增量 = 目标减当前
        str.replace(QStringLiteral("{dx}"), asmRobotNumber(axes.arrV[0] - pCurrent->arrV[0], nDec));
        // 20261031 ZJH Y 增量 = 目标减当前
        str.replace(QStringLiteral("{dy}"), asmRobotNumber(axes.arrV[1] - pCurrent->arrV[1], nDec));
        // 20261031 ZJH Rz 增量折到 ±180，走近的那一边
        str.replace(QStringLiteral("{drz}"), asmRobotNumber(asmRobotWrapDeg(axes.arrV[2] - pCurrent->arrV[2]), nDec));
    }
    // 20261012 ZJH 占位一个个换（{rx} 里没有「{x}」这个子串，先后无所谓）
    str.replace(QStringLiteral("{x}"), asmRobotNumber(axes.arrV[0], nDec));
    // 20261031 ZJH Y 目标
    str.replace(QStringLiteral("{y}"), asmRobotNumber(axes.arrV[1], nDec));
    // 20261031 ZJH Rz 目标
    str.replace(QStringLiteral("{rz}"), asmRobotNumber(axes.arrV[2], nDec));
    // 20261031 ZJH 恒定 Z
    str.replace(QStringLiteral("{z}"), asmRobotNumber(def.dZ, nDec));
    // 20261031 ZJH 恒定 Rx
    str.replace(QStringLiteral("{rx}"), asmRobotNumber(def.dRx, nDec));
    // 20261031 ZJH 恒定 Ry
    str.replace(QStringLiteral("{ry}"), asmRobotNumber(def.dRy, nDec));
    return str.toUtf8();   // 20261012 ZJH 交回（不带结束符）
}

// 20261031 ZJH 解析位姿应答：关键字开头、数的个数对得上字段表、都是有限数，取出 X / Y / Rz
bool asmRobotParsePos(const AsmRobotMotionDef& def, const QByteArray& line, align::AxisVec* pAxes, QString* pErr) {
    QString strRest;   // 20261012 ZJH 关键字之后的数
    if (!asmRobotLineIs(def.strPos, line, &strRest)) {  // 20261031 ZJH 不是位姿关键字开头
        // 20261031 ZJH 原因：说要什么开头、实际来了什么
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答看不懂（要「%1」开头）：%2").arg(def.strPos, QString::fromUtf8(line)));
    }
    const QStringList lstFields = fieldsOf(def.strPosFields);                    // 20261012 ZJH 各数的含义
    static const QRegularExpression s_reSep(QStringLiteral("[,;\\s]+"));          // 20261012 ZJH 数之间的分隔
    const QStringList lstNums = strRest.split(s_reSep, Qt::SkipEmptyParts);      // 20261012 ZJH 各数
    if (lstNums.size() != lstFields.size()) {  // 20261031 ZJH 数的个数与字段表对不上
        // 20261031 ZJH 原因：带上实际个数、要的个数与字段表
        return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答有 %1 个数，要 %2 个（%3）：%4")
                              .arg(lstNums.size()).arg(lstFields.size()).arg(def.strPosFields, QString::fromUtf8(line)));
    }
    double dX = 0.0, dY = 0.0, dRz = 0.0;   // 20261012 ZJH 要的三个
    for (int i = 0; i < lstNums.size(); ++i) {                   // 20261031 ZJH 逐个数解析
        bool bOk = false;                                        // 20261012 ZJH 解析成没成
        const double dV = lstNums.at(i).toDouble(&bOk);          // 20261012 ZJH 这一个数（C 口径）
        if (!bOk || !std::isfinite(dV)) {                        // 20261031 ZJH 不是数或不是有限数
            // 20261031 ZJH 原因：点名第几个数与整行
            return fail(pErr, QCoreApplication::translate("AsmRobotProtocol", "机械手的位姿应答第 %1 个数「%2」不是数：%3").arg(i + 1).arg(lstNums.at(i), QString::fromUtf8(line)));
        }
        const QString& f = lstFields.at(i);   // 20261012 ZJH 它的含义
        if (f == QStringLiteral("x")) dX = dV;  // 20261031 ZJH x 字段：记下
        else if (f == QStringLiteral("y")) dY = dV;  // 20261031 ZJH y 字段：记下
        else if (f == QStringLiteral("rz")) dRz = dV;  // 20261031 ZJH rz 字段：记下，其余字段不要
    }
    if (pAxes) {              // 20261031 ZJH 调用方要结果才写
        align::AxisVec out;   // 20261012 ZJH 实轴 X / Y / Rz
        out.nCount = 3;       // 20261031 ZJH 三根实轴
        out.arrV = {dX, dY, dRz, 0.0};  // 20261031 ZJH 第 4 根置 0
        *pAxes = out;                   // 20261031 ZJH 写出
    }
    return true;   // 20261012 ZJH 成功
}

}   // namespace quartz::assembly
