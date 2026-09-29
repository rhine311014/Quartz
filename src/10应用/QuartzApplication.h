#pragma once
// 20260929 ZJH 规范审查 P0-5：界面进程的最后一道网。工位线程与界面在同一个进程里，任何槽函数 / 事件处理里漏出的异常
// 穿过 Qt 事件循环都是未定义行为（MSVC 上实测多半直接 terminate）——整条线跟着停。覆写 notify：接住、记错误日志、
// 交给报警出口，这一个事件当作没处理，进程继续跑。
// 它只是最后一道网：各处该有的 try/catch 照样要写（如 NodeSetupController 的区域编辑），网上接住的一律当缺陷查
#include <QApplication>
#include <QString>
#include <functional>

namespace quartz::app {

class QuartzApplication : public QApplication {
public:
    // 20260929 ZJH argc 必须是左值且活得比本对象久（QApplication 的要求），main 里的 argc 满足
    QuartzApplication(int& argc, char** argv);

    // 20260929 ZJH 接住异常之后的报警出口（组合根在报警中心建好之后注入）；参数是一句说清谁、什么事件、什么异常的话
    void setEscapedHandler(std::function<void(const QString&)> fnHandler);

    // 20260929 ZJH 事件分发的总入口：经 vision::invokeGuarded 调基类，接住漏出来的一切
    bool notify(QObject* pReceiver, QEvent* pEvent) override;

private:
    std::function<void(const QString&)> m_fnEscaped;   // 报警出口；未注入时只记日志
};

}   // namespace quartz::app
