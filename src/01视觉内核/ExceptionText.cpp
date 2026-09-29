// 20260929 ZJH 规范审查 P0-6：异常描述（见 ExceptionText.h 头注）
#include "ExceptionText.h"

#include <HalconCpp.h>

namespace quartz::vision {

QString describeException(const std::exception_ptr& p) noexcept {
    // 20260929 ZJH 外层 try：拼字符串时内存不够之类的二次异常绝不能冒出去（调用方可能正在崩溃处理里）
    try {
        if (!p) return QStringLiteral("（没有异常对象）");   // 不在 catch 块里调 describeCurrentException 时
        try {
            std::rethrow_exception(p);   // 重抛一次，按类型分拣
        } catch (const HalconCpp::HException& e) {
            // 20260929 ZJH HALCON：原文一般自带「#错误码」，没有就补在前面；算子名单独点出来（一个节点里常调七八个算子）
            const qlonglong nCode = static_cast<qlonglong>(e.ErrorCode());         // HALCON 错误码
            QString strText = QString::fromUtf8(e.ErrorMessage().Text());          // 原文
            if (!strText.contains(QString::number(nCode))) strText = QStringLiteral("HALCON #%1 %2").arg(nCode).arg(strText);
            const QString strProc = QString::fromUtf8(e.ProcName().Text());        // 出错的算子，可能为空
            return strProc.isEmpty() ? strText : QStringLiteral("%1（算子 %2）").arg(strText, strProc);
        } catch (const std::exception& e) {
            return QString::fromUtf8(e.what());   // 标准异常：原样取 what()
        } catch (...) {
            return QStringLiteral("未知异常（既不是 std::exception，也不是 HALCON 的 HException）");
        }
    } catch (...) {
        return QString();   // 连描述都做不出来：交空串，调用方自己有兜底措辞
    }
}

QString describeCurrentException() noexcept {
    return describeException(std::current_exception());   // 在 catch 块里调才取得到
}

bool invokeGuarded(const std::function<bool()>& fn, bool* pResult, QString* pErr) noexcept {
    try {
        const bool bRet = fn ? fn() : false;   // 空函数当作「没处理」
        if (pResult) *pResult = bRet;
        return true;                           // 正常返回
    } catch (...) {
        const QString strWhat = describeCurrentException();   // 本身 noexcept
        // 20260929 ZJH 给出参赋值也可能因内存不够抛：再包一层，本函数的 noexcept 不能破
        try {
            if (pErr) *pErr = strWhat;
        } catch (...) {
        }
        return false;                          // 接住了一个异常
    }
}

}   // namespace quartz::vision
