// 20260929 ZJH 规范审查 P0-5：界面进程的最后一道网（见 QuartzApplication.h 头注）
#include "QuartzApplication.h"

#include "ExceptionText.h"
#include "Logger.h"

#include <QCoreApplication>   // 20260930 ZJH 合并 main：报警那一份走翻译
#include <QEvent>

namespace quartz::app {

// 20261031 ZJH 构造：参数原样交给 QApplication
QuartzApplication::QuartzApplication(int& argc, char** argv) : QApplication(argc, argv) {}

// 20261031 ZJH 组合根注入「异常漏到事件循环」时的报警出口
void QuartzApplication::setEscapedHandler(std::function<void(const QString&)> fnHandler) {
    m_fnEscaped = std::move(fnHandler);   // 组合根注入：通常是往报警中心记一条
}

// 20261031 ZJH 覆写事件分发：基类分发里漏出的异常在此接住，不让它穿过 Qt 事件循环
bool QuartzApplication::notify(QObject* pReceiver, QEvent* pEvent) {
    bool bHandled = false;   // 基类分发的返回值（事件有没有被处理）
    QString strWhat;         // 漏出来的异常说成的人话
    // 20260929 ZJH 正常路径：原样交给基类，返回它的结论
    if (vision::invokeGuarded([&] { return QApplication::notify(pReceiver, pEvent); }, &bHandled, &strWhat)) return bHandled;
    // 20260929 ZJH 漏出来了：说清是谁、什么事件，记错误日志并报警；这个事件当作没处理
    try {
        // 20260930 ZJH 合并 main：日志照中文原文（P6 口径：日志不随语言变），报警那一份在产生处译（上界面）
        const QString strWho = pReceiver
                                   ? QStringLiteral("%1「%2」").arg(QLatin1String(pReceiver->metaObject()->className()),   // i18n: skip
                                                                   pReceiver->objectName())
                                   : QStringLiteral("（没有接收者）");   // 接收者的类名与对象名（i18n: skip）
        const int nEventType = pEvent ? static_cast<int>(pEvent->type()) : -1;   // 事件类型号
        const QString strMsg = QStringLiteral("界面事件处理漏出异常（%1，事件类型 %2）：%3")   // 日志用（i18n: skip）
                                   .arg(strWho)
                                   .arg(nEventType)
                                   .arg(strWhat.isEmpty() ? QStringLiteral("未知异常") : strWhat);   // i18n: skip
        QZ_LOGE("App", strMsg);  // 20261031 ZJH 错误日志记中文原文
        if (m_fnEscaped) {   // 报警出口：同一件事的译文
            // 20261031 ZJH 报警那一份走翻译，参数与日志那份相同
            m_fnEscaped(QCoreApplication::translate("quartz::app::QuartzApplication", "界面事件处理漏出异常（%1，事件类型 %2）：%3")
                            .arg(strWho)
                            .arg(nEventType)
                            .arg(strWhat.isEmpty() ? QCoreApplication::translate("quartz::app::QuartzApplication", "未知异常") : strWhat));
        }
    } catch (...) {  // 20261031 ZJH 记日志或报警本身抛出的任何异常都在这里吞掉
        // 20260929 ZJH 记日志 / 报警本身又抛了：到此为止，不能让它从 notify 冒出去
    }
    return false;   // 这一个事件当作没处理，进程继续跑
}

}   // namespace quartz::app
