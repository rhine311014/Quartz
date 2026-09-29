// 20260929 ZJH 规范审查 P0-5：界面进程的最后一道网（见 QuartzApplication.h 头注）
#include "QuartzApplication.h"

#include "ExceptionText.h"
#include "Logger.h"

#include <QEvent>

namespace quartz::app {

QuartzApplication::QuartzApplication(int& argc, char** argv) : QApplication(argc, argv) {}

void QuartzApplication::setEscapedHandler(std::function<void(const QString&)> fnHandler) {
    m_fnEscaped = std::move(fnHandler);   // 组合根注入：通常是往报警中心记一条
}

bool QuartzApplication::notify(QObject* pReceiver, QEvent* pEvent) {
    bool bHandled = false;   // 基类分发的返回值（事件有没有被处理）
    QString strWhat;         // 漏出来的异常说成的人话
    // 20260929 ZJH 正常路径：原样交给基类，返回它的结论
    if (vision::invokeGuarded([&] { return QApplication::notify(pReceiver, pEvent); }, &bHandled, &strWhat)) return bHandled;
    // 20260929 ZJH 漏出来了：说清是谁、什么事件，记错误日志并报警；这个事件当作没处理
    try {
        const QString strWho = pReceiver
                                   ? QStringLiteral("%1「%2」").arg(QLatin1String(pReceiver->metaObject()->className()),
                                                                   pReceiver->objectName())
                                   : QStringLiteral("（没有接收者）");   // 接收者的类名与对象名
        const QString strMsg = QStringLiteral("界面事件处理漏出异常（%1，事件类型 %2）：%3")
                                   .arg(strWho)
                                   .arg(pEvent ? static_cast<int>(pEvent->type()) : -1)
                                   .arg(strWhat.isEmpty() ? QStringLiteral("未知异常") : strWhat);
        QZ_LOGE("App", strMsg);
        if (m_fnEscaped) m_fnEscaped(strMsg);   // 报警出口
    } catch (...) {
        // 20260929 ZJH 记日志 / 报警本身又抛了：到此为止，不能让它从 notify 冒出去
    }
    return false;   // 这一个事件当作没处理，进程继续跑
}

}   // namespace quartz::app
