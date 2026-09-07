#pragma once
#include "CheckItemTable.h"
#include "HalconView.h"
#include "PluginHost.h"
#include "PropertyPanel.h"
#include "RailBar.h"
#include "RecordView.h"
#include "RuntimeStats.h"   // 20260905 ZJH S2-b Task 4：setStatsProvider 的参数类型；纯数据结构（Task 1 就是为了给界面用而设计的 DTO），窗口认识它不算破分层——真正不能认识的是 SolutionAssembler 本身
#include "Solution.h"
#include "StatsPanel.h"
#include "StatusFooter.h"
#include "ToolRegistry.h"
#include "TopBar.h"
#include "VerdictBlock.h"
#include <QMainWindow>
#include <QMap>
#include <QVector>
#include <functional>   // 20260904 ZJH 缺陷 2：启停控制以 std::function 回调注入，窗口不认识装配器

namespace quartz::ui {

// 20260907 ZJH U1-a Task 4：运行画面五区固定布局重组（设计 §6.1），本类由 S1-b/S2-b 那版浮层式窗口类改名而来。
// 顶栏 TopBar（产品/方案/工位/运行态/相机链路 + 启停/冻结/编辑流程/主题四个按钮，固定高 44）→
// 水平分割器（RailBar 工位节点栏 | HalconView 图像视图拉伸 | 右栏：VerdictBlock 判定块固定高 160 + 页签
// {判定 CheckItemTable / 统计 StatsPanel / 参数 PropertyPanel(只读)}）→ 底栏 StatusFooter（计数 chip + 提示，固定高 32）。
// 界面只持 Solution& 与 ToolRegistry&（两者都比窗口活得久，见 main.cpp 的声明顺序），改参数一律走 U1-b 的流程编辑器→
// Solution::setParam → 装配器 → 工位（设计 §6.2），窗口不认识 StationRunner。
// 20260907 ZJH 重要：ROI 在图编辑与训练链（原 onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/
// trainCurrentNode 五个函数、两个确定/取消按钮、m_bRoiAutoFroze 标志位）本任务整体删除，不是遗漏——运行画面
// 从"边看边改配方"退回"只看不改"，参数页签 PropertyPanel 固定只读；改配方与在图圈 ROI 的能力迁到 U1-b 的
// 流程编辑器（独立窗口/页面），设计 §5、§6.4 已经把这块地方留给它。HalconView 的 beginRoiEdit/endRoiEdit/
// roiEdited/roiEditCancelled 四个接口原样保留不动——它们不认识"训练"是什么，U1-b 直接复用
class RunWindow : public QMainWindow {
    Q_OBJECT
public:
    // 20260904 ZJH 终审 C1：strSolutionPath 是「这份方案是从哪个文件读进来的」，关窗自动存要原样写回它。
    // 空串 = 内建缺省方案（main.cpp 既没收到 --solution、recipes/default.json 也不存在），此时存回
    // Solution::defaultPath() 并顺带把这个文件建出来。窗口自己无从得知来源（Solution 不记录加载路径），
    // 只能由构造方给——否则 --solution 打开的方案，改动会写进 default.json，两个文件同时被毁
    RunWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
              const QVector<vision::PluginRecord>& records, const QString& strSolutionPath = QString(),
              QWidget* pParent = nullptr);

    // 20260904 ZJH 缺陷 2：工位启停控制。返回是否成功，失败原因写进 pErr（成功时不碰 pErr）
    using RunControlFn = std::function<bool(QString* pErr)>;
    // 20260904 ZJH 分层（设计 §6.2 / §7）：窗口**不持** SolutionAssembler*/StationRunner*，只收三个回调——
    // 谁去启停、怎么启停由 main.cpp（组合根）决定，界面只负责「按钮按下时调哪一个」和「按当前状态显示什么字」。
    // 构造后立刻调（main.cpp 在 startAll 之后、show 之前）；三个都为空时启停按钮自己隐藏（TopBar::setRunControlAvailable(false)），
    // 绝不摆一个按下去没反应的按钮出来。fnIsRunning 每次要用时现问，窗口不自己缓存运行态——真正的状态在装配器那边，
    // 缓存一份只会在「启动失败」「工位自己挂了」这类情况下和事实对不上
    void setRunControl(RunControlFn fnStart, RunControlFn fnStop, std::function<bool()> fnIsRunning);

    // 20260905 ZJH S2-b Task 4：统计源注入，分层要求同 setRunControl 那三个 lambda——窗口不认识 SolutionAssembler，
    // 只收一个会返回 RuntimeStats 快照的函数。转给 StatsPanel（它自己 1 秒轮询一次，仅「统计」页签可见时才轮询），
    // 窗口自己也留一份：onCameraLinkChanged 断线时要用 cameraStations 查这台相机喂给哪些工位（决议：面板未显示时
    // 也可以直接现调一次 provider 拿最新映射，不依赖面板的轮询节奏）。main.cpp 在 window 构造之后、show() 之前调
    void setStatsProvider(std::function<vision::RuntimeStats()> fn);

    // 20260907 ZJH U1-a Task 4：TopBar::editFlowClicked 的落点在 main.cpp（组合根），本任务只把信号转发出去
    // （见下方 editFlowRequested）；U1-b 编辑器接上之前，main.cpp 暂时接一个 lambda 调这个公开方法在底栏留一句
    // 「编辑器将在下一切片提供」的提示，不让按钮显得毫无反应
    void footerHint(const QString& strText, int nMs);
    // 20260907 ZJH U1-b Task 6：main.cpp「编辑流程」接上编辑器时要带上运行画面当前选中的工位/节点
    // （editor.openStation(window.currentStation(), window.currentNode())）——本类不认识 EditorWindow，
    // 只转发 RailBar 已有的这两个只读访问器，同 setRunControl 三个 lambda 一样的分层要求（窗口互相不认识对方）
    QString currentStation() const;
    QString currentNode() const;

signals:
    // 20260907 ZJH TopBar::editFlowClicked 原样转发：窗口自己不认识"流程编辑器"是什么（那是 U1-b 的活），
    // 只负责把"有人点了编辑流程"这件事喊给组合根听，同 setRunControl 三个回调一样的分层要求
    void editFlowRequested();

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏、判定块、检查项表、图像、底栏计数
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::cameraLinkChanged 的下游槽——该信号内部经 QMetaObject::invokeMethod
    // (..., Qt::QueuedConnection) 投递，emit 时已在主线程，本槽只会被主线程调用，不需要另加锁。
    // 断开：给这台相机名下的每个工位挂 RailBar 告警（红底感叹号）+ TopBar 相机 chip 标红；恢复：清除告警 + 两处提示
    void onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::watchdogAlarm 的下游槽（同上，主线程调用）。nState 是
    // foundation::Watchdog::State 的整数值（信号注释原文）；只在 Alarm 态才弹底栏临时提示，Warn/Ok 不打扰操作员
    void onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs);
    // 20260907 ZJH U1-b Task 6：接 Solution::setFlowChanged（main.cpp 接线）——编辑器「应用到运行」把某工位的
    // flow 整段替换成功那一刻同步触发（调用线程即界面主线程）。此刻方案里的 flow 已经是新的，但装配器真正把
    // 运行接上（main.cpp 的 assembleAndStart）还要再等一步：重播种左栏节点表（按新 flow 的拓扑序）、清掉这个
    // 工位的显示缓存，是当前选中工位则连带把图像/判定块/检查项表/参数页签一起收回中性态——旧缓存是按旧拓扑
    // 产生的，节点集合、检查项、参数键都可能已经对不上新流程，继续显示只会误导操作员
    void onFlowChanged(const QString& strStation);
    // 20260907 ZJH U1-b Task 6：接 EditorWindow::paramCommitted（main.cpp 接线）——编辑器提交了一个参数（走
    // Solution::setParam 既有热更新链）之后调用。「参数」页签是只读镜像，重新从方案读一遍当前正显示的节点即可
    void refreshParams();

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20260904 ZJH 关窗自动存（设计 §6.5）

private slots:
    void onStationSelected(const QString& strStation);
    void onNodeSelected(const QString& strStation, const QString& strNode);
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。按当前运行态调对应回调，失败弹框说明原因，最后刷新 TopBar 运行态展示
    void onToggleRun();
    // 20260907 ZJH T5 终审 I4／Ruling 10：接管 TopBar::freezeToggled（原先直连 HalconView::setFrozen）。
    // 冻结方向与原直连行为等价；解冻方向额外把图像/判定块/检查项表/底栏一次性追上到当前选中工位最近一条缓存
    // 记录——不这样做的话，图像要等下一条 onFlushed 到达才会跟上，而 m_mapLatest 全程不受冻结影响，中间会有
    // 一段"右栏已经是新数据、图像还是冻结前那帧"的反向不一致（RunWindow.cpp 该函数实现处有完整推导）
    void onFreezeToggled(bool bFrozen);

private:
    // 20260907 ZJH T5 终审 D4：把"用这个工位最近一条缓存记录，把图像/判定块/检查项表/底栏摊开成它现在该有的
    // 样子"这段逻辑抽出来——onStationSelected 的缓存命中分支与 onFreezeToggled 解冻时的追上逻辑，此前是完全
    // 相同的一段代码，只是各自嵌在不同函数里；抽出来两处共用，以后要改这四处的顺序/字段不会漏改一处。
    // 没有缓存（这个工位从没发布过记录）时什么都不做——调用方各自决定要不要走别的分支
    void replayStationFromCache(const QString& strStation);
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：onFlushed 写 m_mapLatest 缓存之前、
    // replayStationFromCache() 里 setNodes 之前，都要用它核一遍"这条记录里的节点名，方案当前流程还认不认"——
    // 单独抽出来是因为两处原先各自核一遍容易漏改一处，且 replayStationFromCache 直接用缓存 setNodes 时
    // 原来完全没过这道闸。pDisplay 为空（只带计数不带显示包的记录）没有节点名可核，直接放行；查不到工位
    // （方案里已删掉它）按"不认得"处理，与原 onFlushed 那道闸行为一致
    bool nodesKnown(const QString& strStation, const vision::DisplayPack* pDisplay) const;
    // 20260907 ZJH U1-a Task 4：旧版 updateRunButton()/runStateText()/updateStatusBar()/showStickyHint()/
    // layoutOverlayWidgets() 五个私有方法整体删除——按钮字样、运行态展示、计数/提示分别下放给 TopBar::setRunning()
    // 与 StatusFooter::setCounters()/showHint() 自己维护，窗口不再拼一整条状态栏字符串，也没有浮层需要摆位

    vision::Solution&              m_solution;
    const vision::ToolRegistry&    m_registry;
    TopBar*                        m_pTopBar = nullptr;
    RailBar*                       m_pRail = nullptr;
    HalconView*                    m_pView = nullptr;
    VerdictBlock*                  m_pVerdict = nullptr;
    CheckItemTable*                m_pChecks = nullptr;
    StatsPanel*                    m_pStats = nullptr;    // 20260905 ZJH S2-b Task 4：统计面板；U1-a Task 4 起改嵌「统计」页签，不再悬浮
    PropertyPanel*                 m_pProps = nullptr;    // 20260907 ZJH U1-a Task 4：「参数」页签，构造后立刻 setReadOnly(true)——运行画面只看不改
    StatusFooter*                  m_pFooter = nullptr;
    QMap<QString, StationCounters> m_mapCounter;
    QMap<QString, RecordView>      m_mapLatest;
    // 20260907 ZJH 评审修复轮 1 M3：原有 quint64 m_nTotal（跨工位累计总产量）连同 onFlushed 里只为算它才存在
    // 的局部变量 nBefore 一并删除——五区布局定稿后没有任何控件展示这个总数，是从旧版状态栏基串搬过来时的
    // 遗留死状态，见 onFlushed 里的详细注释
    // 20260904 ZJH 关窗自动存的目标文件（终审 C1）：空串表示内建缺省方案，存回 Solution::defaultPath()
    QString                        m_strSolutionPath;
    // 20260904 ZJH 缺陷 2：三个启停回调（setRunControl 注入）。空 = 没人给窗口启停能力，此时 TopBar 隐藏启停按钮、
    // 也不显示运行态。三个是一套，setRunControl 要么三个都给要么都不给（内部按「三个都非空」判定可用）
    RunControlFn                   m_fnStart;
    RunControlFn                   m_fnStop;
    std::function<bool()>          m_fnIsRunning;
    // 20260905 ZJH S2-b Task 4：统计源（setStatsProvider 注入）。空 = 没人给窗口统计能力，onCameraLinkChanged
    // 此时查不到 cameraStations 映射，直接跳过告警标红（同 m_fnStart 一套"三个/一个都为空则功能不可用"的纪律）
    std::function<vision::RuntimeStats()> m_fnStats;
    // 20260905 ZJH 相机 → 工位映射缓存：来自最近一次 m_fnStats() 的 cameraStations。onCameraLinkChanged 断线时
    // 用它找出该给哪些工位挂告警——决议：面板未显示时也可以直接现调一次 provider 拿最新映射，不依赖面板轮询
    QMap<QString, QStringList>     m_mapCameraStations;
};

}
