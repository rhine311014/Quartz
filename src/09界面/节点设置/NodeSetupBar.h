#pragma once
// 20260909 ZJH U1-d Task 5（设计 §5.1）：节点设置窗口的顶栏——与编辑器 EditorToolBar / 运行画面 TopBar 同高
// （44px）、同 chip 风格，但按钮集完全不同：这里只有「这一个节点」的事，没有工位下拉、没有应用/保存。
//   ┌ 「工位 · 节点 · 类型」chip │ 工作图来源：<当前来源> [换图…] [抓当前帧] │ [试跑] [运行到此] [关闭] ┐
//
// 20260909 ZJH 分层与 EditorToolBar 逐字同款：本类不认识 Solution / NodeSetupController / LocalFlowRunner，
// 只认字符串、布尔值和信号——NodeSetupWindow 从各自的数据源摘出标量喂给 setXxx，按钮点击只转发信号，
// 本类不判断"现在该不该试跑""这个节点能不能训练"这类业务逻辑，那是窗口的事。
//
// 20260909 ZJH 与简报 Produces 清单的偏差（有意，已在任务报告列明）：
//   ① 没有 setHint——提示行按同一份简报的版面图落在**窗口底部**（`NodeSetupWindow::m_pHint`），
//      顶栏再放一个提示区就会出现两处说同一件事、还各说各话；
//   ② 多一个 setSourceText——版面图里「工作图来源」那一格要显示当前工作图是哪来的（当前帧/某个文件/
//      本地试跑回填/尚无），那是这一栏存在的意义，没有 setter 就只能显示占位文字。
#include <QString>
#include <QWidget>

class QComboBox;   // 20260928 ZJH ⑤b P4：「看第几个」
class QLabel;      // 20261031 ZJH 前置声明，头文件里只用到指针
class QPushButton;  // 20261031 ZJH 前置声明，头文件里只用到指针

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口的顶栏，只摆控件与转发按钮信号
class NodeSetupBar : public QWidget {
    Q_OBJECT
public:
    explicit NodeSetupBar(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建好全部按钮与标签

    // 20260909 ZJH 标题 chip：「<工位> · <节点> · <类型中文名>」。三段都来自方案配置、不完全可控，
    // 内部强制 PlainText（同 TopBar/EditorToolBar 三处 chip 的既有防御）
    // 20260922 ZJH bEnabled = 这个节点在流程里有没有被勾上（用户 09-22 踩的坑：
    // 对着一个**已停用**的节点调了半天参数、试跑还报 OK，界面从头到尾一个字都没提，
    // 于是"为什么没有曲线"怎么也想不通）。停用态直接写进标题——这是整个窗口最显眼的位置
    void setTitle(const QString& strStation, const QString& strNode, const QString& strType, bool bEnabled = true);
    // 20260909 ZJH 工作图来源那一格的文字（「当前帧」/「文件：xxx.png」/「无工作图」/「本地试跑回填」）
    void setSourceText(const QString& strText);
    // 20260909 ZJH 「试跑」「运行到此」的可用性：本地执行器忙、或图上编辑会话进行中时禁用。
    // 与 EditorToolBar::setTrialRunEnabled 同一个理由——一次本地试跑从点下去到出结果之间有真实等待
    // （instantiate 可能触发形状匹配训练，秒级起步），按钮还亮着只会让用户连点几次却毫无反应
    void setRunEnabled(bool bEnabled);
    // 20260909 ZJH 「换图…」「抓当前帧」的可用性：图上编辑会话（掩模/负区域/检视/ROI）期间禁用——
    // 那几种态下底图是会话自己的静态图，此刻换工作图会把用户正在画的区域落到另一张图上
    void setGrabEnabled(bool bEnabled);
    // 20260928 ZJH ⑤b P4（R14）：「看第几个」的选项（「看 #1」「看 #3 · NG」…）与选中哪一个（0 起）。
    // 空表 = 本节点不是逐个的 / 还没跑出个数：收起。程序设值不发信号
    void setInstanceChoices(const QStringList& lstLabels, int nCurrent);

signals:
    void pickImageClicked();    // 「换图…」：窗口弹系统文件框选图
    void grabFrameClicked();    // 「抓当前帧」：窗口用 onFlushed 记下的同工位最近一帧
    void runAllClicked();       // 「试跑」：本地整条
    void runToNodeClicked();    // 「运行到此」：本地跑到本窗口这个节点（含）为止
    // 20260922 ZJH **确定 / 取消**（用户 09-22：「参数调整要实时生效但是不进最终保存，
    // 只有点击确定才保存」）。原来这里只有一颗「关闭」，语义含糊——改完参数点它，
    // 到底算保存还是算放弃？现在分成两颗，各自说清楚：
    //   · 确定 = 保留这次的全部改动，关窗
    //   · 取消 = **把参数逐键回滚到开窗那一刻**，关窗
    // 「关闭」保留但改成与「确定」同义（右上角的 × 也是），理由见 NodeSetupWindow::closeEvent：
    // 参数本来就已经立即生效了，默默丢弃比默默保留更意外
    void okClicked();
    void cancelClicked();       // 20261031 ZJH 「取消」：窗口把参数退回开窗那一刻并关窗
    void closeClicked();        // 「关闭」：窗口 close()（= 隐藏，见 NodeSetupWindow::closeEvent）
    void instanceChosen(int nInst);   // 20260928 ZJH ⑤b P4：用户在「看第几个」里选了一个（0 起）；只在用户操作时发

private:
    void refreshTitleColor();   // 产品名用 colorAccent，主题切换要跟着换（同 EditorToolBar::refreshTitleColor）

    QLabel*      m_pTitle    = nullptr;   // 产品名「节点设置」
    QLabel*      m_pChip     = nullptr;   // 「工位 · 节点 · 类型」
    QLabel*      m_pSource   = nullptr;   // 工作图来源
    QPushButton* m_pBtnPick  = nullptr;   // 20261031 ZJH 「换图…」按钮
    QPushButton* m_pBtnGrab  = nullptr;   // 20261031 ZJH 「抓当前帧」按钮
    QComboBox*   m_pInstPick = nullptr;   // 20260928 ZJH ⑤b P4：「看第几个」（不是逐个的节点收起）
    QPushButton* m_pBtnRun   = nullptr;   // 20261031 ZJH 「试跑一帧」按钮
    QPushButton* m_pBtnRunTo = nullptr;    // 20261031 ZJH 「运行到此」按钮
    QPushButton* m_pBtnOk     = nullptr;   // 20260922 ZJH 确定：保留改动
    QPushButton* m_pBtnCancel = nullptr;   // 20260922 ZJH 取消：回滚到开窗那一刻
    QPushButton* m_pBtnClose = nullptr;    // 20261031 ZJH 「关闭」按钮，永远可点
};

}
