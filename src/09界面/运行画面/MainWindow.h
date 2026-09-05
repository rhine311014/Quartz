#pragma once
#include "CheckItemPanel.h"
#include "HalconView.h"
#include "PluginHost.h"
#include "PropertyDrawer.h"
#include "RailBar.h"
#include "RecordView.h"
#include "RuntimeStats.h"   // 20260905 ZJH S2-b Task 4：setStatsProvider 的参数类型；纯数据结构（Task 1 就是为了给界面用而设计的 DTO），窗口认识它不算破分层——真正不能认识的是 SolutionAssembler 本身
#include "Solution.h"
#include "StatsPanel.h"     // 20260905 ZJH S2-b Task 4：统计面板，浮层写法同 PropertyDrawer
#include "ToolRegistry.h"
#include <QMainWindow>
#include <QMap>
#include <QVector>
#include <functional>   // 20260904 ZJH 缺陷 2：启停控制以 std::function 回调注入，窗口不认识装配器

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

    // 20260904 ZJH 缺陷 2：工位启停控制。返回是否成功，失败原因写进 pErr（成功时不碰 pErr）
    using RunControlFn = std::function<bool(QString* pErr)>;
    // 20260904 ZJH 分层（设计 §6.2 / §7）：窗口**不持** SolutionAssembler*/StationRunner*，只收三个回调——
    // 谁去启停、怎么启停由 main.cpp（组合根）决定，界面只负责「按钮按下时调哪一个」和「按当前状态显示什么字」。
    // 直接把装配器指针塞进窗口是最省事的写法，但那等于让界面层认识应用层的具体类型，属性表改参数那条链
    // （PropertyDrawer → Solution::setParam → 装配器 → 工位）为了避开这件事绕的一大圈就白绕了。
    // 构造后立刻调（main.cpp 在 startAll 之后、show 之前）；三个都为空时启停按钮自己隐藏，绝不摆一个按下去
    // 没反应的按钮出来。fnIsRunning 每次要用时现问，窗口不自己缓存运行态——真正的状态在装配器那边，
    // 缓存一份只会在「启动失败」「工位自己挂了」这类情况下和事实对不上
    void setRunControl(RunControlFn fnStart, RunControlFn fnStop, std::function<bool()> fnIsRunning);

    // 20260905 ZJH S2-b Task 4：统计源注入，分层要求同 setRunControl 那三个 lambda——窗口不认识 SolutionAssembler，
    // 只收一个会返回 RuntimeStats 快照的函数。转给 StatsPanel（它自己 1 秒轮询一次），窗口自己也留一份：
    // onCameraLinkChanged 断线时要用 cameraStations 查这台相机喂给哪些工位（决议：面板未显示时也可以直接现调
    // 一次 provider 拿最新映射，不依赖面板的轮询节奏）。main.cpp 在 window 构造之后、show() 之前调
    void setStatsProvider(std::function<vision::RuntimeStats()> fn);

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏计数、图像与叠加、检查项表、状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::cameraLinkChanged 的下游槽——该信号内部经 QMetaObject::invokeMethod
    // (..., Qt::QueuedConnection) 投递，emit 时已在主线程，本槽只会被主线程调用，不需要另加锁。
    // 断开：给这台相机名下的每个工位挂 RailBar 告警（红底感叹号）；恢复：清除告警 + 状态栏临时提示
    void onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::watchdogAlarm 的下游槽（同上，主线程调用）。nState 是
    // foundation::Watchdog::State 的整数值（信号注释原文）；只在 Alarm 态才弹状态栏临时提示，Warn/Ok 不打扰操作员
    void onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs);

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
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。按当前运行态调对应回调，失败弹框说明原因，最后刷新按钮字样与状态栏
    void onToggleRun();
    // 20260904 ZJH 终审 C3(b)：ROI 编辑期间用户点了窄栏另一行，RailBar 拒绝了这次切换并发信号过来——
    // 在状态栏留一句「先确定或取消」，否则用户只会看到点了没反应，以为窄栏卡死了
    void onSelectionRefused();

private:
    void layoutOverlayWidgets();   // 悬浮抽屉与浮动按钮按当前窗口尺寸摆位
    void updateStatusBar();
    // 20260904 ZJH 缺陷 2：按 fnIsRunning() 的现问结果刷新启停按钮的字样与提示（运行中显示「停止」，反之「启动」）
    void updateRunButton();
    // 20260904 ZJH 缺陷 3：状态栏里那一小段运行态文字。没装启停回调时返回空串（不谎报「已停止」）
    QString runStateText() const;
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
    StatsPanel*                 m_pStats = nullptr;       // 20260905 ZJH S2-b Task 4：统计面板，浮在图像左下角
    QPushButton*                m_pBtnDrawer = nullptr;   // 20260904 ZJH 浮在图像右上角：开合抽屉
    QPushButton*                m_pBtnStats = nullptr;    // 20260905 ZJH 「统计」按钮，与「属性」同排；纯视图开关，与 m_pBtnRun 不同，恒可见
    QPushButton*                m_pBtnFreeze = nullptr;
    // 20260904 ZJH 缺陷 2：启停按钮。与「冻结」刻意分开——冻结只停显示（工位照跑、计数照走），这个是真停工位
    QPushButton*                m_pBtnRun = nullptr;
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
    // 20260904 ZJH 缺陷 2：三个启停回调（setRunControl 注入）。空 = 没人给窗口启停能力，此时按钮隐藏、
    // 状态栏也不显示运行态。三个是一套，setRunControl 要么三个都给要么都不给（内部按「三个都非空」判定可用）
    RunControlFn                m_fnStart;
    RunControlFn                m_fnStop;
    std::function<bool()>       m_fnIsRunning;
    // 20260905 ZJH S2-b Task 4：统计源（setStatsProvider 注入）。空 = 没人给窗口统计能力，onCameraLinkChanged
    // 此时查不到 cameraStations 映射，直接跳过告警标红（同 m_fnStart 一套"三个/一个都为空则功能不可用"的纪律）
    std::function<vision::RuntimeStats()> m_fnStats;
    // 20260905 ZJH 相机 → 工位映射缓存：来自最近一次 m_fnStats() 的 cameraStations。onCameraLinkChanged 断线时
    // 用它找出该给哪些工位挂告警——决议：面板未显示时也可以直接现调一次 provider 拿最新映射，不依赖面板轮询
    QMap<QString, QStringList>  m_mapCameraStations;
};

}
