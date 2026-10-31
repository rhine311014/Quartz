// 20260929 ZJH 规范审查 P0-6：异常描述（见 ExceptionText.h 头注）
#include "ExceptionText.h"

#include <HalconCpp.h>

namespace quartz::vision {

// 20261031 ZJH 把一个异常对象转成给人看的一句描述，HALCON 异常带错误码与算子名
QString describeException(const std::exception_ptr& p) noexcept {
    // 20260929 ZJH 外层 try：拼字符串时内存不够之类的二次异常绝不能冒出去（调用方可能正在崩溃处理里）
    try {
        if (!p) return QStringLiteral("（没有异常对象）");   // 不在 catch 块里调 describeCurrentException 时
        try {  // 20261031 ZJH 内层 try：重抛后按异常类型分拣
            std::rethrow_exception(p);   // 重抛一次，按类型分拣
        } catch (const HalconCpp::HException& e) {   // 20261031 ZJH HALCON 抛的异常
            // 20260929 ZJH HALCON：原文一般自带「#错误码」，没有就补在前面；算子名单独点出来（一个节点里常调七八个算子）
            const qlonglong nCode = static_cast<qlonglong>(e.ErrorCode());         // HALCON 错误码
            QString strText = QString::fromUtf8(e.ErrorMessage().Text());          // 原文
            if (!strText.contains(QString::number(nCode))) strText = QStringLiteral("HALCON #%1 %2").arg(nCode).arg(strText);  // 20261031 ZJH 原文里没带错误码就把「HALCON #码」补在前面
            const QString strProc = QString::fromUtf8(e.ProcName().Text());        // 出错的算子，可能为空
            return strProc.isEmpty() ? strText : QStringLiteral("%1（算子 %2）").arg(strText, strProc);  // 20261031 ZJH 有算子名就附在后面，便于定位是哪个算子出错
        } catch (const std::exception& e) {       // 20261031 ZJH 标准库异常
            return QString::fromUtf8(e.what());   // 标准异常：原样取 what()
        } catch (...) {  // 20261031 ZJH 其它类型的异常：拿不到文字，给固定说明
            return QStringLiteral("未知异常（既不是 std::exception，也不是 HALCON 的 HException）");  // 20261031 ZJH 返回固定说明文字
        }
    } catch (...) {         // 20261031 ZJH 拼描述时又出了异常
        return QString();   // 连描述都做不出来：交空串，调用方自己有兜底措辞
    }
}

// 20261031 ZJH 描述「当前正在处理的异常」，只能在 catch 块里调用
QString describeCurrentException() noexcept {
    return describeException(std::current_exception());   // 在 catch 块里调才取得到
}

// 20261031 ZJH 带异常保护地调用一个返回布尔的函数：返回真表示没抛异常，函数结果经 pResult 带回，抛了就把描述经 pErr 带回
bool invokeGuarded(const std::function<bool()>& fn, bool* pResult, QString* pErr) noexcept {
    try {  // 20261031 ZJH 接住函数里抛出的任何异常
        const bool bRet = fn ? fn() : false;   // 空函数当作「没处理」
        if (pResult) *pResult = bRet;          // 20261031 ZJH 调用方要结果才写回
        return true;                           // 正常返回
    } catch (...) {  // 20261031 ZJH 函数抛了异常
        const QString strWhat = describeCurrentException();   // 本身 noexcept
        // 20260929 ZJH 给出参赋值也可能因内存不够抛：再包一层，本函数的 noexcept 不能破
        try {
            if (pErr) *pErr = strWhat;         // 20261031 ZJH 调用方要错误描述才写回
        } catch (...) {                        // 20261031 ZJH 连赋值都失败：吞掉，保住 noexcept
        }
        return false;                          // 接住了一个异常
    }
}

}   // namespace quartz::vision
