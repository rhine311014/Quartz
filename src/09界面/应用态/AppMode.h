#pragma once
// 20260914 ZJH M1-T1：应用态——界面现在摆成「运行」还是「设置」那一套，以及是否处在"别动"的忙时段。
//
// 这是 M1 操作骨架的地基：主窗口两态布局、Run 态"一个改参入口都没有"那条硬约束、换型期间的界面灰化，
// 全都从这里读。设计文档 docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §3。
//
// **为什么放在 09界面/ 而不是 07适配层/**：这是个纯界面概念（"界面摆成哪一套"），内核与算子对它
// 一无所知、也不该知道。摆进适配层会诱使将来有人从内核去读它，那一读就把"界面长什么样"变成了
// 内核行为的输入，两边从此解不开。
//
// **本类不含任何部件**，只是个带两个状态的 QObject——所以它能在只有 QCoreApplication 的测试进程里
// 被完整覆盖（见 src/tests/TestAppMode.cpp），不必把整个测试二进制拖成 QGuiApplication。
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20261031 ZJH 应用态单例：记界面摆成生产还是调机、此刻是否处在忙时段，两件事各自发信号
class AppMode : public QObject {
    Q_OBJECT
public:
    // 20260914 ZJH 只有两个值。Run = 生产，只看不改；Setup = 调机，全部能力开放。
    // **换型（Switching）刻意不是第三个值**——总体计划 M1-T2 原本那么写，本设计的 D1a 改掉了：
    // 换型是**正交**的一件事（Run 态换型号、Setup 态试另一个方案都成立），换完要回到原来那个态。
    // 做成第三个枚举值的话，① 每个 switch(mode()) 的消费者都得多写一支；② "换型前是哪个态"这个
    // 状态并没有因此消失，只是被藏到别处去记。改用下面正交的 busy 标志，消费者要么关心态、要么
    // 关心忙，互不牵连
    enum class Mode { Run, Setup };

    static AppMode& instance();  // 20261031 ZJH 全程序唯一一份，各界面都从这里读态

    Mode mode() const { return m_mode; }  // 20261031 ZJH 读当前态，生产或调机
    // 20260914 ZJH 值真变了才发 modeChanged 并落盘。不是为了省几次重绘：主窗口接到信号会重排整个
    // 布局（换左右两侧 QStackedWidget 的页），每次重排都丢焦点与滚动位置——一个"设成原值"的调用
    // 若也触发重排，用户正在填的输入框会莫名其妙失焦
    void setMode(Mode mode);
    // 20260925 ZJH A2：**只切态、不落盘**。给"身份不够、被强制退出调机态"用。
    // 为什么不能落盘：工程师存下的「上次停在调机态」是他的偏好，一次注销就把它擦成 run，
    // 他下次开机登录后还得自己再切一次——与 loadStartupMode「autoStart 压制但**不擦**存的值」同一条规矩
    void forceMode(Mode mode);

    // 20260925 ZJH A2：**这个身份此刻允许待在哪一态**。bMayEnterSetup = 当前身份有没有「进调机」能力。
    // 规则只有一条：没有能力而想待在调机态 → 只能是生产态；其余原样放行。
    // 做成纯函数是为了能在测试进程里钉住——挂规则的那两处（换人、启动）都在 QWidget 里，测不到
    static Mode allowedMode(Mode wanted, bool bMayEnterSetup) {
        return (wanted == Mode::Setup && !bMayEnterSetup) ? Mode::Run : wanted;  // 20261031 ZJH 想进调机却没能力就压回生产，其余原样放行
    }

    bool busy() const { return m_bBusy; }  // 20261031 ZJH 是否处在换型、应用拓扑这类忙时段
    // 20260914 ZJH 忙时段：换型、应用拓扑这类"界面此刻不该被动"的过程。strWhat 是给用户看的那句话
    // （如「换型中：方案 3」），随信号一起送出去，调用方不必另找地方存它。同 setMode，值没变不发信号
    // ——界面灰化是整窗口 setEnabled，重复调会吃掉焦点
    void setBusy(bool bBusy, const QString& strWhat = QString());
    QString busyText() const { return m_strBusyWhat; }  // 20261031 ZJH 忙时段给用户看的那句话，不忙时为空

    // 20260914 ZJH 启动该摆成哪一态。**不是**直接读设置：`AppSettings::autoStart()` 为真时恒返回 Run。
    // 理由见设计 §3.2——autoStart 存在的全部理由是"无人值守产线断电重启能自恢复"，若昨晚有人停在
    // Setup 态就下班了，今早断电恢复后机器带着一整排工程师面板起来、判定区还是小的，恰好砸在它要守的
    // 那个场景上。压制**不擦**存的值：用户手动关掉 autoStart 后仍回到他上次停的态
    static Mode loadStartupMode();

    // 20260914 ZJH 态名与字符串互转，落盘用。存字符串不存枚举序号——序号会在将来插入新态时让用户
    // 已有的配置整体错位（同 AppSettings::viewEngine 的既有口径）
    static const char* modeName(Mode mode);
    static bool modeFromName(const QString& strName, Mode* pOut);  // 20261031 ZJH 名字认得出就写进出参并返回真，认不出返回假且不动出参

signals:
    void modeChanged(Mode mode);  // 20261031 ZJH 态真变了才发，携带新态，主窗口据此重排两态布局
    void busyChanged(bool bBusy, const QString& strWhat);  // 20261031 ZJH 忙标志或文案变了才发，携带是否忙与要显示的那句话

private:
    AppMode() = default;          // 20261031 ZJH 构造私有，只能经 instance 取单例
    Mode    m_mode = Mode::Run;   // 20260914 ZJH 缺省 Run：对一台还不知道自己该是什么样的机器，少给能力比多给安全
    bool    m_bBusy = false;      // 20261031 ZJH 缺省不忙：刚启动时没有换型在进行
    QString m_strBusyWhat;        // 20261031 ZJH 忙时段的说明文字，随忙标志一起变
};

}
