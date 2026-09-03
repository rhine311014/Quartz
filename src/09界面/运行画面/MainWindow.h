#pragma once
#include "CheckItemPanel.h"
#include "HalconView.h"
#include "PluginHost.h"
#include "PropertyDrawer.h"
#include "RailBar.h"
#include "RecordView.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QMainWindow>
#include <QMap>
#include <QVector>

class QPushButton;
class QTimer;

namespace quartz::ui {

// 20260904 ZJH 运行画面（设计 §6，布局 B2）：左窄栏切工位与节点，中间是 HALCON 图像视图，右侧属性抽屉悬浮，
// 底部检查项面板可折叠，状态栏显示记录数/丢帧/上轮耗时/方案脏标记。
// 界面只持 Solution& 与 ToolRegistry&（两者都比窗口活得久，见 main.cpp 的声明顺序），改参数一律走 PropertyDrawer →
// Solution::setParam → 装配器 → 工位（设计 §6.2），窗口不认识 StationRunner
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // 20260904 ZJH 终审 C1：strSolutionPath 是「这份方案是从哪个文件读进来的」，关窗自动存要原样写回它。
    // 空串 = 内建缺省方案（main.cpp 既没收到 --solution、recipes/default.json 也不存在），此时存回
    // Solution::defaultPath() 并顺带把这个文件建出来。窗口自己无从得知来源（Solution 不记录加载路径），
    // 只能由构造方给——否则 --solution 打开的方案，改动会写进 default.json，两个文件同时被毁
    MainWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
               const QVector<vision::PluginRecord>& records, const QString& strSolutionPath = QString(),
               QWidget* pParent = nullptr);

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏计数、图像与叠加、检查项表、状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20260904 ZJH 关窗自动存（设计 §6.5）
    void resizeEvent(QResizeEvent* pEvent) override; // 抽屉与浮动按钮跟着挪

private slots:
    void onStationSelected(const QString& strStation);
    void onNodeSelected(const QString& strStation, const QString& strNode);
    void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    void onRoiEdited(const QVariantMap& roi);
    void onRoiEditCancelled();
    void onDrawerButton(const QString& strKey);      // 训练链
    void onViewClicked();                            // 点图像空白处收起抽屉
    void onToggleFreeze();
    // 20260904 ZJH 终审 C3(b)：ROI 编辑期间用户点了窄栏另一行，RailBar 拒绝了这次切换并发信号过来——
    // 在状态栏留一句「先确定或取消」，否则用户只会看到点了没反应，以为窄栏卡死了
    void onSelectionRefused();

private:
    void layoutOverlayWidgets();   // 悬浮抽屉与浮动按钮按当前窗口尺寸摆位
    void updateStatusBar();
    // 20260904 ZJH 终审 C3(b) 配套：状态栏的临时提示活不过 100 ms——updateStatusBar() 在每一条 onFlushed
    // （每工位 ≤10 次/秒）末尾用无超时的 showMessage 重刷整条状态栏，QStatusBar 的临时消息立刻被顶掉。
    // 改成把提示连同截止时刻记进成员，由 updateStatusBar() 每次拼串时追加，到点自然消失
    void showStickyHint(const QString& strText, int nMs);
    // 20260904 ZJH Ruling 15 ②：把 ROI 流程自动加的那次冻结还回去（用户自己按下的冻结不动）
    void unfreezeAfterRoi();
    // 20260904 ZJH 把当前帧写成参考图并递增 trainRequest（设计 §6.4）。pRefPath 出参回传写出去的参考图
    // 绝对路径（终审 I1：成功弹框要点名到文件，光说"成功了"操作员还得自己去文件管理器里翻）
    bool trainCurrentNode(QString* pErr, QString* pRefPath = nullptr);

    vision::Solution&           m_solution;
    const vision::ToolRegistry& m_registry;
    HalconView*                 m_pView = nullptr;
    RailBar*                    m_pRail = nullptr;
    PropertyDrawer*             m_pDrawer = nullptr;
    CheckItemPanel*             m_pChecks = nullptr;
    QPushButton*                m_pBtnDrawer = nullptr;   // 20260904 ZJH 浮在图像右上角：开合抽屉
    QPushButton*                m_pBtnFreeze = nullptr;
    QPushButton*                m_pBtnRoiOk = nullptr;      // 20260904 ZJH Ruling 11 补：ROI 编辑期间浮出，贴图像底部居中——确定
    QPushButton*                m_pBtnRoiCancel = nullptr;  // 20260904 ZJH 同上——取消；两者平时隐藏，只在 m_pView->roiEditing() 为真时可见
    QMap<QString, StationCounters> m_mapCounter;
    QMap<QString, RecordView>      m_mapLatest;
    QString                     m_strRoiKey;              // 正在图上编辑的 Roi 参数键
    // 20260904 ZJH 终审 C3(a)：只记键名不够——同名键在真实方案里是常态（一个工件上放 2~4 把卡尺，每把都有
    // measureRoi），编辑期间若选中态被换掉，「确定」就会把框提交到另一个节点且能通过校验，静默毁配方。
    // 这两个字段钉住「这次编辑是从哪个工位的哪个节点发起的」，onRoiEdited 按它们提交，不看当前选中态
    QString                     m_strRoiStation, m_strRoiNode;
    quint64                     m_nTotal = 0;
    QString                     m_strStatusBase;
    // 20260904 ZJH 关窗自动存的目标文件（终审 C1）：空串表示内建缺省方案，存回 Solution::defaultPath()
    QString                     m_strSolutionPath;
    QString                     m_strStickyMsg;           // 20260904 ZJH 状态栏挂着的临时提示（空串 = 没有）
    qint64                      m_nStickyUntilMs = 0;     // 该提示的截止时刻（epoch 毫秒），过期即不再追加
    // 20260904 ZJH Ruling 15 ②：真 = 当前这次 ROI 编辑的冻结是本流程自动加的，收尾时该由本流程解开
    bool                        m_bRoiAutoFroze = false;
    QTimer*                     m_pStickyTimer = nullptr;   // 20260904 ZJH Ruling 15 ③：单次定时器，到点清掉 sticky 提示
};

}
