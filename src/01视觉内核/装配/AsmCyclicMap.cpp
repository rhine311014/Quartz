// 20261014 ZJH Q11a-T3 周期交换的设置：校验与写法（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3）
#include "AsmCyclicMap.h"
#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译

namespace quartz::assembly {

namespace {

// 20261014 ZJH 失败：写原因、返回假
bool fail(QString* pWhy, const QString& strText) {
    if (pWhy) *pWhy = strText;   // 20261014 ZJH 调用方要原因才写
    return false;                // 20261014 ZJH 统一返回假
}

}   // namespace

bool AsmCyclicDef::validate(int nAxes, QString* pWhy) const {
    const int nOut = cyclicmap::outWords(nAxes);   // 20261014 ZJH 输出块字数
    const int nIn = cyclicmap::inWords(nAxes);     // 20261014 ZJH 输入块字数
    // 20261014 ZJH 基址非负、最后一个字不超过 65535（超了写寄存器时地址回绕或被对端拒，现场只看到「写失败」）
    // 20261014 ZJH 评审 A-M1：比较写成「基址 > 65536 − 字数」——基址接近 INT_MAX 时「基址 + 字数」有符号溢出（未定义行为，回绕后会放行）
    if (nOutBase < 0 || nOutBase > 65536 - nOut) {
        return fail(pWhy, QCoreApplication::translate("AsmCyclicMap", "周期交换的输出块基址 %1 不合法：输出块占 %2 个字，要在 0–%3 之间")
                              .arg(nOutBase).arg(nOut).arg(65536 - nOut));
    }
    if (nInBase < 0 || nInBase > 65536 - nIn) {
        return fail(pWhy, QCoreApplication::translate("AsmCyclicMap", "周期交换的输入块基址 %1 不合法：输入块占 %2 个字，要在 0–%3 之间")
                              .arg(nInBase).arg(nIn).arg(65536 - nIn));
    }
    // 20261014 ZJH 两块不重叠：重叠时视觉写的目标会被当成执行机构的状态读回来（或反过来）
    const bool bApart = nOutBase + nOut <= nInBase || nInBase + nIn <= nOutBase;   // 20261014 ZJH 一块在另一块之前结束
    if (!bApart) {
        return fail(pWhy, QCoreApplication::translate("AsmCyclicMap", "周期交换的输出块（地址 %1–%2）与输入块（地址 %3–%4）重叠了")
                              .arg(nOutBase).arg(nOutBase + nOut - 1).arg(nInBase).arg(nInBase + nIn - 1));
    }
    return true;   // 20261014 ZJH 合法
}

QString asmWordFormatKey(AsmWordFormat e) {
    switch (e) {   // 20261014 ZJH 不写 default：漏枚举值由 /w44062 报出来
    case AsmWordFormat::I32k: return QStringLiteral("i32k");   // 20261014 ZJH × 1000 整数
    case AsmWordFormat::F32: return QStringLiteral("f32");     // 20261014 ZJH 32 位浮点
    }
    return QStringLiteral("f32");   // 20261014 ZJH 越界值（读入只认两种，到不了这里）
}

bool asmWordFormatOf(const QString& strKey, AsmWordFormat* pOut) {
    if (strKey == QStringLiteral("i32k")) { if (pOut) *pOut = AsmWordFormat::I32k; return true; }   // 20261014 ZJH × 1000 整数
    if (strKey == QStringLiteral("f32")) { if (pOut) *pOut = AsmWordFormat::F32; return true; }     // 20261014 ZJH 32 位浮点
    return false;   // 20261014 ZJH 认不得
}

QString asmWordOrderKey(AsmWordOrder e) {
    switch (e) {   // 20261014 ZJH 不写 default
    case AsmWordOrder::LowFirst: return QStringLiteral("lowFirst");     // 20261014 ZJH 低字在前
    case AsmWordOrder::HighFirst: return QStringLiteral("highFirst");   // 20261014 ZJH 高字在前
    }
    return QStringLiteral("lowFirst");   // 20261014 ZJH 越界值（到不了）
}

bool asmWordOrderOf(const QString& strKey, AsmWordOrder* pOut) {
    if (strKey == QStringLiteral("lowFirst")) { if (pOut) *pOut = AsmWordOrder::LowFirst; return true; }     // 20261014 ZJH 低字在前
    if (strKey == QStringLiteral("highFirst")) { if (pOut) *pOut = AsmWordOrder::HighFirst; return true; }   // 20261014 ZJH 高字在前
    return false;   // 20261014 ZJH 认不得
}

QString asmWordFormatText(AsmWordFormat e) {
    switch (e) {   // 20261014 ZJH 不写 default
    case AsmWordFormat::I32k: return QCoreApplication::translate("AsmCyclicMap", "× 1000 整数");
    case AsmWordFormat::F32: return QCoreApplication::translate("AsmCyclicMap", "32 位浮点");
    }
    return QString();   // 20261014 ZJH 越界值（到不了）
}

QString asmWordOrderText(AsmWordOrder e) {
    switch (e) {   // 20261014 ZJH 不写 default
    case AsmWordOrder::LowFirst: return QCoreApplication::translate("AsmCyclicMap", "低字在前");
    case AsmWordOrder::HighFirst: return QCoreApplication::translate("AsmCyclicMap", "高字在前");
    }
    return QString();   // 20261014 ZJH 越界值（到不了）
}

}   // namespace quartz::assembly
