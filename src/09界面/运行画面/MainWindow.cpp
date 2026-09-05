#include "MainWindow.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "Watchdog.h"   // 20260905 ZJH S2-b Task 4：onWatchdogAlarm 要把信号带来的 int 转回 Watchdog::State 比较，不裸写数字
#include <QCloseEvent>
#include <QDateTime>   // 20260904 ZJH 终审 C3(b) 配套：状态栏临时提示按 epoch 毫秒计时
#include <QDockWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QStatusBar>
#include <QTimer>   // 20260904 ZJH Ruling 15 ③：sticky 提示的自清定时器
#include <QTableWidget>
#include <algorithm>

// 20260904 ZJH HalconCpp::HImage/HException 靠 MainWindow.h → RecordView.h → Frame.h 传递 include 拿到，
// 不再重复 #include <HalconCpp.h>——对齐 HalconView.cpp 的同款写法（它同样直接用 HalconCpp::HException 却不
// 单独包这个头，因为 HalconView.h 自己已经包了）

namespace quartz::ui {

MainWindow::MainWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
                        const QVector<vision::PluginRecord>& records, const QString& strSolutionPath, QWidget* pParent)
    : QMainWindow(pParent), m_solution(solution), m_registry(registry), m_strSolutionPath(strSolutionPath) {
    setWindowTitle(QStringLiteral("Quartz"));
    resize(1280, 800);

    // 20260904 ZJH 中央部件：HALCON 图像视图。HalconView 是原生窗口（WA_PaintOnScreen/WA_NativeWindow，见
    // HalconView.h 类注释），装成 centralWidget 是唯一能让它拿到正确父 HWND、又能跟着 QMainWindow 一起缩放的用法
    m_pView = new HalconView(this);
    setCentralWidget(m_pView);

    // 20260904 ZJH 左侧：工位/节点窄栏。RailBar 自己管两段 QListWidget，这里只负责把它装进 dock
    auto* pRailDock = new QDockWidget(QStringLiteral("工位/节点"), this);
    m_pRail = new RailBar(pRailDock);
    pRailDock->setWidget(m_pRail);
    addDockWidget(Qt::LeftDockWidgetArea, pRailDock);

    // 20260904 ZJH 底部：检查项表。setFeatures 只留「可关闭 + 可移动」——可关闭即简报要的「可折叠」，操作员不需要
    // 它时能把这块地方让给图像；不给 DockWidgetFloatable，检查项表飘出主窗口以外没有意义
    auto* pChecksDock = new QDockWidget(QStringLiteral("检查项"), this);
    m_pChecks = new CheckItemPanel(pChecksDock);
    pChecksDock->setWidget(m_pChecks);
    pChecksDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    addDockWidget(Qt::BottomDockWidgetArea, pChecksDock);

    // 20260904 ZJH 底部：插件面板，S0-b2 那份原样搬过来（指纹不符的插件在这里写明原因，spec §5.7 加载流程第 3 步）
    auto* pPluginDock = new QDockWidget(QStringLiteral("插件"), this);
    auto* pTable = new QTableWidget(static_cast<int>(records.size()), 5, pPluginDock);
    pTable->setHorizontalHeaderLabels({QStringLiteral("文件"), QStringLiteral("名称"), QStringLiteral("版本"), QStringLiteral("状态"), QStringLiteral("原因")});
    pTable->horizontalHeader()->setStretchLastSection(true);
    pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    int nLoaded = 0;   // 20260904 ZJH 统计已加载个数，拼状态栏基串要用
    for (int i = 0; i < records.size(); ++i) {
        const vision::PluginRecord& rec = records[i];
        if (rec.bLoaded) ++nLoaded;
        pTable->setItem(i, 0, new QTableWidgetItem(rec.strFile));
        pTable->setItem(i, 1, new QTableWidgetItem(rec.strName));
        pTable->setItem(i, 2, new QTableWidgetItem(rec.strVersion));
        pTable->setItem(i, 3, new QTableWidgetItem(rec.bLoaded ? QStringLiteral("已加载") : QStringLiteral("已跳过")));
        pTable->setItem(i, 4, new QTableWidgetItem(rec.strReason));
    }
    pPluginDock->setWidget(pTable);
    addDockWidget(Qt::BottomDockWidgetArea, pPluginDock);

    // 20260904 ZJH 悬浮抽屉与两个浮动按钮：父必须是窗口本身而不是 m_pView——HalconView 不参与 Qt 的合成绘制栈
    // （paintEngine() 返回 nullptr），挂在它上面的子部件会被原生窗口盖住、根本画不出来（HalconView.h 类注释原文）。
    // 初始 hide()：还没选中任何节点，没什么可显示的，layoutOverlayWidgets() 在构造函数末尾先摆好位置
    m_pDrawer = new PropertyDrawer(m_solution, m_registry, this);
    m_pDrawer->raise();
    m_pDrawer->hide();

    // 20260905 ZJH S2-b Task 4：统计面板，同款浮层写法（父为窗口本身、raise()、初始 hide()）——HalconView 是
    // 原生窗口，普通子部件挂在它上面画不出来，理由同 m_pDrawer 那句类头注释。摆右上角的抽屉冲突，本面板
    // 摆左下角（layoutOverlayWidgets() 里算），两者天然不重叠
    m_pStats = new StatsPanel(this);
    m_pStats->raise();
    m_pStats->hide();

    m_pBtnDrawer = new QPushButton(QStringLiteral("属性 ☰"), this);
    m_pBtnDrawer->raise();
    // 20260905 ZJH S2-b Task 4：统计按钮，与属性按钮同排、紧挨着摆（layoutOverlayWidgets() 里的顺序注释写了
    // 为什么）。不像 m_pBtnRun 那样受 setRunControl 门控——纯视图开关，不改变产线状态，永远可点
    m_pBtnStats = new QPushButton(QStringLiteral("统计"), this);
    m_pBtnStats->raise();
    m_pBtnFreeze = new QPushButton(QStringLiteral("冻结"), this);
    m_pBtnFreeze->setCheckable(true);   // 20260904 ZJH 冻结是开关态，不是一次性动作
    m_pBtnFreeze->raise();

    // 20260904 ZJH 缺陷 2：启停按钮。与上面两个同款处理（以窗口为父 + raise()，HalconView 是原生窗口，
    // 普通兄弟部件会被它盖住），但**不** setCheckable——它不是开关态而是「按一下做一件事」：字样由
    // updateRunButton() 按 fnIsRunning() 现问的结果决定，而不是由按钮自己记的选中状态决定。运行态的真相在
    // 装配器那边（启动可能失败、工位也可能自己挂掉），按钮记一份只会说谎。
    // 初始 hide()：还没调 setRunControl（没有启停能力）时不摆这个按钮出来，setRunControl 里再 show()
    m_pBtnRun = new QPushButton(QStringLiteral("启动"), this);
    m_pBtnRun->raise();
    m_pBtnRun->hide();

    // 20260904 ZJH Ruling 11 补：设计 §6.1 原文「确定/取消按钮浮在控件上」——ROI 编辑没有专门的完成手势
    // 是计划的缺口，不是本任务的活儿该自己现凑一个。同其余悬浮部件一样以窗口为父（HalconView 原生窗口盖住
    // Qt 子部件的问题见类头注释），平时隐藏，只在 m_pView->roiEditing() 为真的这段时间可见（onRoiEditRequested
    // 成功进入编辑态时显示，onRoiEdited/onRoiEditCancelled 收尾时隐藏）
    m_pBtnRoiOk = new QPushButton(QStringLiteral("确定"), this);
    m_pBtnRoiOk->raise();   // 20260904 ZJH raise() 即使此刻隐藏也要调——同 m_pDrawer/m_pBtnDrawer/m_pBtnFreeze
                            // 的既有写法，先把 Qt 侧的叠放顺序排到 HalconView 那块原生 HWND 之上，等 show() 时才不会被原生窗口盖住
    m_pBtnRoiOk->hide();
    m_pBtnRoiCancel = new QPushButton(QStringLiteral("取消"), this);
    m_pBtnRoiCancel->raise();
    m_pBtnRoiCancel->hide();

    // 20260904 ZJH 连接必须排在下面 setStations() 之前：setStations() 对非空方案会同步 emit stationSelected(第一个
    // 工位)，这一条信号要能被 onStationSelected 接住（播种窄栏灰色节点链、清空属性表），窗口才算从"刚起来"就
    // 处在正确的初始态，不用等用户手动点一次工位才补上。这是本任务对简报 Step 2 要点 1 罗列顺序的一处主动调整，
    // 报告"声明顺序"一节写了为什么
    connect(m_pRail, &RailBar::stationSelected, this, &MainWindow::onStationSelected);
    connect(m_pRail, &RailBar::nodeSelected, this, &MainWindow::onNodeSelected);
    // 20260904 ZJH 终审 C3(b)：窄栏在 ROI 编辑期间拒绝切换时发这一条，窗口负责把原因说给用户听
    connect(m_pRail, &RailBar::selectionRefused, this, &MainWindow::onSelectionRefused);
    connect(m_pDrawer, &PropertyDrawer::roiEditRequested, this, &MainWindow::onRoiEditRequested);
    connect(m_pDrawer, &PropertyDrawer::buttonPressed, this, &MainWindow::onDrawerButton);
    // 20260904 ZJH paramCommitted 按 PropertyDrawer.h 的注释原文是"用它更新状态栏的脏标记"，直接接到
    // updateStatusBar——新式 connect 允许槽比信号少收参数（多出来的 strKey 被丢弃），不用另外包一层 lambda
    connect(m_pDrawer, &PropertyDrawer::paramCommitted, this, &MainWindow::updateStatusBar);
    connect(m_pView, &HalconView::roiEdited, this, &MainWindow::onRoiEdited);
    connect(m_pView, &HalconView::roiEditCancelled, this, &MainWindow::onRoiEditCancelled);
    connect(m_pView, &HalconView::viewClicked, this, &MainWindow::onViewClicked);
    connect(m_pBtnFreeze, &QPushButton::clicked, this, &MainWindow::onToggleFreeze);
    connect(m_pBtnRun, &QPushButton::clicked, this, &MainWindow::onToggleRun);   // 20260904 ZJH 缺陷 2：启停
    // 20260904 ZJH Ruling 11：「属性 ☰」恢复单一职责——开合抽屉，不再兼职 ROI 确定（那两下已经分给
    // m_pBtnRoiOk/m_pBtnRoiCancel 专职处理）
    connect(m_pBtnDrawer, &QPushButton::clicked, this, [this]() {
        if (m_pDrawer->isVisible()) m_pDrawer->hide();
        else { m_pDrawer->show(); m_pDrawer->raise(); }
    });
    // 20260905 ZJH S2-b Task 4：统计按钮同款开合逻辑。show()/hide() 触发 StatsPanel::showEvent/hideEvent，
    // 面板自己的 1 秒轮询定时器在那两个事件里起停，这里不用管定时器
    connect(m_pBtnStats, &QPushButton::clicked, this, [this]() {
        if (m_pStats->isVisible()) m_pStats->hide();
        else { m_pStats->show(); m_pStats->raise(); }
    });
    // 20260904 ZJH 按钮本身只做一件事：把用户的选择转给 HalconView::endRoiEdit(bAccept)。收尾（隐藏这两个
    // 按钮、把抽屉还回来）统一交给 onRoiEdited/onRoiEditCancelled 做——那两个槽本来就是 endRoiEdit 内部
    // emit 出来的信号的下游，一条路径，不在按钮点击处理器里重复
    connect(m_pBtnRoiOk, &QPushButton::clicked, this, [this]() { m_pView->endRoiEdit(true); });
    connect(m_pBtnRoiCancel, &QPushButton::clicked, this, [this]() { m_pView->endRoiEdit(false); });

    // 20260904 ZJH 窄栏只装本地执行的工位（strExecutor=="local"）；从机工位（strExecutor=="slave:xxx"）不在本机
    // 界面上跑，S3/S4 才有从机自己的画面。空方案时 lstStations 为空，setStations 内部处理为窄栏留空、不发信号
    QStringList lstStations;
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strExecutor == QStringLiteral("local")) lstStations << station.strName;
    }
    m_pRail->setStations(lstStations);

    // 20260904 ZJH 状态栏前半（版本/HALCON/插件统计/算子清单）存进成员 m_strStatusBase，updateStatusBar() 每次
    // 只在后面追加变化的部分。算子清单原来由 main.cpp 传 registry.typeNames() 进来，本任务窗口自己持 m_registry
    // 引用，改成窗口内部直接取（main.cpp 相应删掉这个参数，见 main.cpp 改动）
    const QStringList lstToolTypes = m_registry.typeNames();
    m_strStatusBase = QStringLiteral("Quartz %1 | HALCON %2 | 插件 已加载 %3 跳过 %4 | 算子 %5")
                                 .arg(QLatin1String(foundation::versionString()), vision::HalconEngine::versionString())
                                 .arg(nLoaded).arg(records.size() - nLoaded)
                                 .arg(lstToolTypes.isEmpty() ? QStringLiteral("（无）") : lstToolTypes.join(QLatin1Char(',')));
    statusBar()->showMessage(m_strStatusBase);

    // 20260904 ZJH 构造完就把悬浮部件摆到正确位置，不等第一次 resizeEvent——顶层窗口 resize() 在 show() 之前
    // 调不保证同步派发 QResizeEvent，且此刻 m_pView 等部件都已建好，直接算一次更省事、更不会闪一下错误位置
    layoutOverlayWidgets();

    // 20260904 ZJH Ruling 15 ③：sticky 提示的自清定时器。以 this 为父随窗口一起销毁；单次触发，showStickyHint
    // 每次 start() 都重新计时；回调只清文本再刷一次状态栏——不碰 m_nStickyUntilMs 的判据，两道各自独立成立
    m_pStickyTimer = new QTimer(this);
    m_pStickyTimer->setSingleShot(true);
    connect(m_pStickyTimer, &QTimer::timeout, this, [this]() {
        m_strStickyMsg.clear();
        updateStatusBar();
    });
}

void MainWindow::setRunControl(RunControlFn fnStart, RunControlFn fnStop, std::function<bool()> fnIsRunning) {
    // 20260904 ZJH 缺陷 2：由组合根（main.cpp）在构造之后注入启停能力。std::move 而不是拷贝——三个都是可能捕获
    // 了引用的闭包对象，拷贝一份没有意义
    m_fnStart = std::move(fnStart);
    m_fnStop = std::move(fnStop);
    m_fnIsRunning = std::move(fnIsRunning);
    // 20260904 ZJH 三个必须齐全才认这套能力：少任何一个都会让「按下去发生什么」或「按钮该显示什么字」无从判断，
    // 与其半残地摆一个按钮出来，不如当作没给（按钮保持隐藏、状态栏也不显示运行态）
    const bool bReady = m_fnStart && m_fnStop && m_fnIsRunning;
    m_pBtnRun->setVisible(bReady);
    if (bReady) {
        m_pBtnRun->raise();      // 20260904 ZJH show() 之后再排一次叠放顺序：原生 HWND 之上（同其余悬浮部件）
        updateRunButton();       // 字样按此刻的真实运行态定（main.cpp 是在 startAll 成功之后才调过来的，此时应显示「停止」）
    }
    updateStatusBar();           // 20260904 ZJH 缺陷 3：运行态这一段立刻出现在状态栏，不等第一条记录来才刷
}

void MainWindow::setStatsProvider(std::function<vision::RuntimeStats()> fn) {
    m_pStats->setProvider(fn);   // 20260905 ZJH 面板自己的 1 秒轮询用它
    m_fnStats = std::move(fn);   // 窗口自留一份，onCameraLinkChanged 现问 cameraStations 时用；先拷给面板、
                                  // 最后一份用 move 存自己，两处各自持有独立的 std::function 对象，互不干扰
}

void MainWindow::onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail) {
    Q_UNUSED(strDetail);   // 20260905 ZJH strDetail 是原始故障详情（供日志/未来扩展），本槽的提示文案按简报口径固定，不直接透出它
    // 20260905 ZJH 用最近一次 collectStats() 的 cameraStations 查这台相机喂给哪些工位。面板此刻可能没打开
    // （StatsPanel 隐藏时自己不轮询），这里现问一次 provider，保证映射不是陈旧的（决议原文）
    if (m_fnStats) {
        const vision::RuntimeStats stats = m_fnStats();
        m_mapCameraStations = stats.cameraStations;
    }
    const QStringList lstStations = m_mapCameraStations.value(strCam);
    if (bConnected) {
        // 20260905 ZJH 恢复：清掉这台相机名下每个工位的告警，状态栏留一句临时提示——红底感叹号一撤，操作员
        // 也该被明确告知"刚才断的那台相机回来了"，不能只是窄栏悄悄变回正常颜色没有任何提示
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, QString());
        showStickyHint(QStringLiteral(" | 相机 %1 已恢复（第 %2 次重连）").arg(strCam).arg(nReconnects), 5000);
    } else {
        // 20260905 ZJH 断开：给这台相机名下每个工位挂告警文本，RailBar::setStationAlarm 内部处理红底白字与
        // tooltip；不弹状态栏临时提示——红底感叹号是常驻指示，不需要额外的一次性提示跟它抢地方
        // 20260905 ZJH S2-b 终审修复波（M3）：nAttempt 可能是 0（比如 attachSupervisor() 里 m_pSupervisor->start()
        // 失败时直接把状态置 Offline，从未真正进过一次重试）——原样显示会印出"第 0 次"这种不通顺的文案，
        // 用 std::max(1, nAttempt) 兜底成"至少第一次"，不影响正常重试路径（nAttempt 本就从 1 起数）
        const QString strAlarm = QStringLiteral("相机 %1 离线（重连中，第 %2 次）").arg(strCam).arg(std::max(1, nAttempt));
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, strAlarm);
    }
}

void MainWindow::onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs) {
    // 20260905 ZJH 只在 Alarm 态才打扰操作员——Warn 是"还在观察"的中间态，真正说明"这个 worker 卡住了"的
    // 只有 Alarm（Watchdog 类头注释：沉默超过 10 倍周期才升 Alarm）。nState 是 Watchdog::State 的整数值
    // （信号注释原文），这里转回枚举比较，不裸写数字
    if (nState != static_cast<int>(foundation::Watchdog::State::Alarm)) return;
    showStickyHint(QStringLiteral(" | 看门狗告警：%1 已静默 %2 ms").arg(strWorker).arg(nSilentMs), 5000);
}

void MainWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters) {
    // 20260904 ZJH DisplayThrottle::flushed：每工位最多 10 次/秒，主线程直连调用。累计态对所有工位都要更新——
    // 不管这个工位现在是不是被选中，切回去看的时候数字不能是断的
    const auto it = m_mapCounter.constFind(strStation);
    const quint64 nBefore = it == m_mapCounter.constEnd() ? 0 : it->nRuns;   // 找不到旧记录当成 0（这个工位第一次到）
    // 20260905 ZJH S2-b Task 4：软触发超时报警——趁 it 还指向"上一条快照"（下面 m_mapCounter[strStation]=counters
    // 一旦执行就把它盖掉了），先取出待比较的 nTimeouts。只在这一条比上一条真的涨了才弹一次提示，不是每条
    // onFlushed（≤10 次/秒）都重复报同一次超时
    const quint64 nTimeoutsBefore = it == m_mapCounter.constEnd() ? 0 : it->nTimeouts;
    m_mapCounter[strStation] = counters;
    m_nTotal += counters.nRuns - nBefore;   // 20260904 ZJH 同 S0-b3 的算法：nRuns 是每工位累计值，总数按增量累加
    m_mapLatest[strStation] = latest;       // 20260904 ZJH 留一份"这个工位最近一条"，切工位回来时 onStationSelected 要用

    if (counters.nTimeouts > nTimeoutsBefore) {
        showStickyHint(QStringLiteral(" | 工位 %1 软触发超时（累计 %2）").arg(strStation).arg(counters.nTimeouts), 4000);
    }

    m_pRail->setStationState(strStation, counters, latest.bOk);
    // 20260904 ZJH 节点级明细只喂给"当前选中工位"：RailBar 只有一份 m_pNodes，推非当前工位的数据进去也白推
    // （下次真选中它时 onStationSelected 会重新播种），latest.pDisplay 判空防那种"只带计数不带显示包"的记录
    if (strStation == m_pRail->currentStation() && latest.pDisplay) {
        m_pRail->setNodes(strStation, latest.pDisplay->nodes);
    }

    // 20260904 ZJH 图像与检查项表同理，只画当前选中工位的——非当前工位此刻没人看，没必要往 HALCON 窗口画一遍
    if (strStation == m_pRail->currentStation()) {
        m_pView->showRecord(latest);
        m_pChecks->setItems(latest.pDisplay ? latest.pDisplay->items : QVector<abi::CheckItem>());
    }

    updateStatusBar();
}

void MainWindow::onStationSelected(const QString& strStation) {
    // 20260904 ZJH Ruling 14：切工位是「给我看别的」的明确动作，必须压过之前的冻结；否则清空后的画面永远
    // 等不到新底图。冻结中切到一个没有缓存记录的工位，下面的 clear() 会把画面清空，而 showRecord 在冻结期间
    // 直接返回（终审 I3），新工位的帧一张都进不来——用户看到的是一块永远不会填上的黑，而「冻结」按钮远在
    // 右上角，没人会把两件事联系起来。setFrozen 与按钮的选中态一起改：界面不能在模式上说谎
    if (m_pView->frozen()) {
        m_pView->setFrozen(false);
        m_pBtnFreeze->setChecked(false);   // 程序化 setChecked 不发 clicked()，不会绕一圈触发 onToggleFreeze
    }

    // 20260904 ZJH RailBar::stationSelected：用户点了别的工位行，或 setStations() 选中第一项时触发（主线程直连）。
    // 切工位先回到"看这个工位全貌"的初始态：叠加、检查项表、属性表都清掉节点级过滤
    m_pView->setNodeFilter(QString());
    m_pChecks->setNodeFilter(QString());
    m_pDrawer->showNode(strStation, QString());   // 空节点名 = 清空（PropertyDrawer::showNode 注释原文）

    // 20260904 ZJH Ruling 10 播种（Ruling 11 改用显式入口）：选中工位后、第一条记录到达前，先把这个工位在
    // 方案里的完整节点链铺一遍灰色，操作员不用等流水线跑完一轮就能看到链条有几步、叫什么名字。
    // RailBar::setNodeNames 是专为这个场景开的入口（不是借 setNodes 的"缺席回扫"side effect 变相播种——
    // 那种写法读代码的人看不出意图，见 Task 6 Ruling 11），只管把名字表按顺序摆成灰色「未跑」，不设选中、不发信号
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        QStringList lstNodeNames;
        lstNodeNames.reserve(pStation->flow.nodes.size());
        for (const vision::FlowNode& node : pStation->flow.nodes) lstNodeNames << node.strName;
        m_pRail->setNodeNames(strStation, lstNodeNames);
    }

    // 20260904 ZJH 切过去不该是黑屏（简报原文）：这个工位如果之前已经产出过记录（哪怕当时没被选中，工位仍在
    // 后台跑），立刻用缓存的最近一条刷一次图像与检查项表，不等下一次 100 ms 节流器 tick。没缓存（这个工位自
    // 进程启动起从没发布过记录）时两个控件保持各自的初始空态，等第一条 onFlushed 自然补上
    const auto it = m_mapLatest.constFind(strStation);
    if (it != m_mapLatest.constEnd()) {
        m_pView->showRecord(it.value());
        m_pChecks->setItems(it->pDisplay ? it->pDisplay->items : QVector<abi::CheckItem>());
        // 20260904 ZJH Ruling 12：播种给出完整链条，回填给出已知状态——两次调用缺一不可。上面的 setNodeNames
        // 只管把链条摆出来看，全部涂灰「未跑」；这里如果有缓存记录，再用 setNodes 的合并语义把已知的真实颜色
        // 回填上去（顺序也有意义：必须先播种铺满整条链，再回填，回填只会覆盖 pDisplay->nodes 里真的报过的那些
        // 节点，铺链这一步保证了没被回填到的节点仍然是灰色，而不是完全不存在）。不回填的话，重选一个已经产出
        // 过记录的工位会一直显示假的全灰——回放放完的工位（默认方案 SimCamera 的 loop 行为，本任务自己的冒烟
        // 日志就能看到）不会再有新的 onFlushed 来自然纠正颜色，这个假象会一直留着
        if (it->pDisplay) {
            m_pRail->setNodes(strStation, it->pDisplay->nodes);
        }
    } else {
        // 20260904 ZJH 终审 C2：缓存未命中（这个工位自进程启动从没发布过记录——相机没起来、软触发还没来、
        // bLoop=false 的回放还没开始）时必须**显式清空**，不能让两个控件保持原样。原实现没有这个 else 分支，
        // 于是窄栏高亮已经是「工位2」、抽屉已经换成工位2 的节点，图像与检查项表却还在显示工位1 的零件、
        // 实测值与合格/不合格——操作员据此判读就是「把一个错的测量当成对的看」。
        // 两个控件各清各的：视图的帧与显示包归 HalconView::clear()（内部 redraw() 会 ClearWindow 涂黑），
        // 检查项表给一份空表；窄栏节点链已由上面的 setNodeNames 播种成全灰，不用再动
        m_pView->clear();
        m_pChecks->setItems(QVector<abi::CheckItem>());
    }
}

void MainWindow::onNodeSelected(const QString& strStation, const QString& strNode) {
    // 20260904 ZJH RailBar::nodeSelected：用户点了节点行；也可能在合并更新时因为原选中节点这一轮缺席而被
    // RailBar 自己清空选中态时触发，此时 strNode 是空串（RailBar.cpp 的防御性核对分支）。按简报 Step 4 字面
    // 实现：即便 strNode 为空，PropertyDrawer::showNode 也会正确显示"未选中节点"占位而不崩，只是抽屉会在这
    // 个边缘场景里弹出来又是空的——一个很小的观感状况，报告里如实记了，没有为它加特殊分支
    m_pView->setNodeFilter(strNode);
    m_pChecks->setNodeFilter(strNode);
    m_pDrawer->showNode(strStation, strNode);
    m_pDrawer->show();
    m_pDrawer->raise();
}

void MainWindow::onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi) {
    // 20260904 ZJH PropertyDrawer::roiEditRequested：用户点了某个 Roi 行的「在图上编辑」。先把 drawing object 挂上去，
    // 记住编辑目标与自动冻结都排在它之后——理由见下面 if 块里的注释（Ruling 15 ①）
    m_pView->beginRoiEdit(strShape, roi);
    // 20260904 ZJH 只在真正进入编辑态时才让出画面、亮出确定/取消——beginRoiEdit 可能同步失败（窗口未就绪 /
    // ROI JSON 缺键 / HALCON 异常）并同步 emit roiEditCancelled()，那种情况 onRoiEditCancelled 已经在这一句
    // 调用内部跑完（清键、把抽屉 show() 回来），如果这里不加判断、无条件 hide() 抽屉，就会把它刚做完的事
    // 原地撤销一遍——这是本任务自查发现的一处时序坑，借这次改 ROI 按钮的机会一并修掉，不是新引入的分支
    if (m_pView->roiEditing()) {
        // 20260904 ZJH Ruling 15 ①：这三个字段必须在 beginRoiEdit **之后**才赋值。beginRoiEdit 第一句就是
        // `if (m_pDrawing) endRoiEdit(false);`，它会同步走到 onRoiEditCancelled 把这三个字段清空——先赋值就会
        // 被自己清掉。可达路径：编辑期间抽屉虽被 hide()，「属性 ☰」能把它叫回来，再点一次「在图上编辑」就是这条。
        // 字段被清空后「确定」会撞上 onRoiEdited 的空键提前返回，用户只得到一行日志，画好的框静默丢失
        m_strRoiKey = strKey;
        // 20260904 ZJH 终审 C3(a)：连同「这个键属于哪个工位的哪个节点」一起钉住。抽屉此刻正显示着这个 Roi 行，
        // 它的 station()/node() 就是发起编辑的那个节点；onRoiEdited 按这两个名字提交，不按提交那一刻的选中态——
        // 同名键（两把卡尺都有 measureRoi）会让「提交到当前选中节点」既通过校验又写错节点，是不会报错的配方损坏
        m_strRoiStation = m_pDrawer->station();
        m_strRoiNode = m_pDrawer->node();
        // 20260904 ZJH 在动的图上画框没法对齐（简报原文）：没冻结就自动冻结一下——用户此刻是要精确圈一个区域，
        // 画面还在随工位节拍换底图，手柄会跟着图跳，根本拖不准。同样排在 beginRoiEdit 之后（Ruling 15 ①/②）：
        // 上一次编辑被同步取消时 onRoiEditCancelled 会解除本流程加的冻结，先冻就会被那一步撤销，第二次编辑
        // 反而落在活动画面上。m_bRoiAutoFroze 记住「这次冻结是本流程加的」，编辑结束才知道该不该解——
        // 用户自己先按下的冻结不属于本流程，收尾时不能替他解开
        if (!m_pView->frozen()) {
            m_pBtnFreeze->setChecked(true);   // 20260904 ZJH 程序化 setChecked 不发 clicked()，不会绕一圈触发 onToggleFreeze
            m_pView->setFrozen(true);
            m_bRoiAutoFroze = true;
        }
        m_pDrawer->hide();   // 抽屉暂时让出画面：它和 ROI 手柄都在图像右侧区域，浮在上面会挡住正在拖的手柄
        m_pBtnRoiOk->show();
        m_pBtnRoiCancel->show();
        // 20260904 ZJH 终审 C3(b)：编辑期间锁住窄栏的选中态。抽屉虽然被 hide() 了，窄栏却一直可点，用户
        // 换个节点再点「确定」就会走进 C3 描述的串台路径；锁上之后 RailBar 会原地退回原选中行并发
        // selectionRefused，由 onSelectionRefused 在状态栏说明「先确定或取消」。
        // 只在真正进入编辑态时才锁——beginRoiEdit 同步失败的那条路径上 roiEditing() 为假，不该把窄栏锁死
        m_pRail->setSelectionLocked(true);
    }
}

void MainWindow::onRoiEdited(const QVariantMap& roi) {
    // 20260904 ZJH HalconView::roiEdited：用户点了「确定」按钮触发 endRoiEdit(true)。走与手改数值同一条提交
    // 通路——PropertyDrawer::applyRoi 内部转 commitFromEditor → PropertyModel::commit → Solution::setParam，
    // 钳制、拒绝、回显都在那一条线上，这里不重复处理；收尾把确定/取消按钮收起、抽屉换回来
    // 20260904 ZJH 终审 C3(a)：先把发起时钉住的三元组取出来，再清成员——下面的 showNode/applyRoi 都可能
    // 再发信号绕回本类，成员必须在那之前就回到「没有进行中的 ROI 编辑」状态
    const QString strKey = m_strRoiKey;
    const QString strStation = m_strRoiStation;
    const QString strNode = m_strRoiNode;
    m_strRoiKey.clear();
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    m_pRail->setSelectionLocked(false);   // 编辑结束，窄栏恢复可切换
    unfreezeAfterRoi();                   // 20260904 ZJH Ruling 15 ②：本流程加的冻结在这里还回去
    m_pBtnRoiOk->hide();
    m_pBtnRoiCancel->hide();
    m_pDrawer->show();
    if (strKey.isEmpty()) {
        // 20260904 ZJH 没有记录在案的编辑目标却收到了 roiEdited：理论不可能（beginRoiEdit 之前必然经过
        // onRoiEditRequested）。宁可丢掉这次结果也不猜一个目标，猜错就是把框写进别的节点
        QZ_LOGW("MainWindow", QStringLiteral("忽略 roiEdited：没有记录在案的 ROI 编辑目标"));
        return;
    }
    // 20260904 ZJH 终审 C3(a) 的落点：提交必须打到「发起编辑时的那个节点」。实现选的是「先把抽屉指回
    // 记住的节点，再走 applyRoi」，而不是在这里直接调 Solution::setParam——后者要在窗口里另开一条写通路，
    // 把钳制回显、拒绝提示、Roi 摘要刷新、paramCommitted 全部重写一遍，「提交只有一条路」这条设计 §6.2 的
    // 约束就破了。C3(b) 的窄栏锁生效时这两个名字与抽屉当前显示的节点本来就相同，这一支是给「将来有别的
    // 代码路径改动了选中态」留的兜底，走到就记一条 Warn（正常操作不会出现）
    if (m_pDrawer->station() != strStation || m_pDrawer->node() != strNode) {
        QZ_LOGW("MainWindow", QStringLiteral("ROI 提交目标与抽屉当前节点不一致，按发起时的 %1/%2 提交").arg(strStation, strNode));
        m_pDrawer->showNode(strStation, strNode);
    }
    m_pDrawer->applyRoi(strKey, roi);
}

void MainWindow::onRoiEditCancelled() {
    // 20260904 ZJH HalconView::roiEditCancelled：用户点了「取消」触发 endRoiEdit(false)；也可能是 beginRoiEdit
    // 自身失败（窗口未就绪 / ROI JSON 缺键 / HALCON 异常）时同步发出，或下一次 beginRoiEdit 顶部"先取消上一个"
    // 时发出。三种情况都只需要清掉正在编辑的键、把确定/取消按钮收起（本来就可能还没显示过，hide() 是 no-op）、
    // 抽屉还回来，不需要弹框——beginRoiEdit 内部已经用 QZ_LOGW 记过失败原因
    m_strRoiKey.clear();
    // 20260904 ZJH 终审 C3：取消同样要把发起目标与窄栏锁一并解除，三个字段与锁必须同生共死，
    // 否则一次失败的 beginRoiEdit 会把窄栏永久锁死（用户再也切不了工位/节点）
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    m_pRail->setSelectionLocked(false);
    unfreezeAfterRoi();                   // 20260904 ZJH Ruling 15 ②：本流程加的冻结在这里还回去
    m_pBtnRoiOk->hide();
    m_pBtnRoiCancel->hide();
    m_pDrawer->show();
}

void MainWindow::onSelectionRefused() {
    // 20260904 ZJH 终审 C3(b)：窄栏拒绝了一次切换。用挂得住的提示（showStickyHint）而不是 showMessage 的
    // 超时重载——后者会在下一条 onFlushed（≤100 ms）里被 updateStatusBar 顶掉，用户根本来不及看见
    showStickyHint(QStringLiteral(" | 正在图上编辑 ROI：请先点「确定」或「取消」，再切换工位/节点"), 4000);
}

void MainWindow::showStickyHint(const QString& strText, int nMs) {
    // 20260904 ZJH 记下提示与截止时刻，立刻重刷一次状态栏让它当场出现；到期后 updateStatusBar 自然不再追加
    m_strStickyMsg = strText;
    m_nStickyUntilMs = QDateTime::currentMSecsSinceEpoch() + nMs;
    updateStatusBar();
    // 20260904 ZJH Ruling 15 ③：给提示配一个自清定时器。原来它只被下一次 updateStatusBar() 挤掉，而那个函数
    // 只由 onFlushed / paramCommitted 驱动——工位停止发布记录（回放放完、相机断线、工位停机）之后就再没人调，
    // 陈旧提示会一直挂在状态栏上。定时器是单次的成员而不是自由函数 QTimer::singleShot：新提示直接 start() 重启
    // 计时，不会叠出好几个先后到期的回调（旧的那个会把新提示提前抹掉）
    m_pStickyTimer->start(nMs);
}

void MainWindow::unfreezeAfterRoi() {
    // 20260904 ZJH Ruling 15 ②：ROI 编辑收尾时把「本流程自动加的冻结」还回去，与 Ruling 14 的切工位解冻同款。
    // 不还的话画面在编辑结束后仍然是死的：终审 I3 之后底图与叠加一起冻住，整块图像区一动不动，唯一线索是
    // 右上角那个按下去的「冻结」按钮——这是走查里最像「软件卡死」的一刻。
    // 只解本流程加的那一次：用户在点「在图上编辑」之前自己就按下了冻结时 m_bRoiAutoFroze 为假，那是他的选择，
    // 不替他解开。标志位用完即清，下一次编辑重新判断
    if (!m_bRoiAutoFroze) return;
    m_bRoiAutoFroze = false;
    m_pView->setFrozen(false);
    m_pBtnFreeze->setChecked(false);   // 20260904 ZJH 按钮态跟着改：界面不能在模式上说谎（同 Ruling 14）
}

void MainWindow::onDrawerButton(const QString& strKey) {
    // 20260904 ZJH PropertyDrawer::buttonPressed：目前唯一的 Button 类型参数是形状匹配的「训练」（key=="train"）。
    // 按键名分发，不认识的键什么都不做——不猜测语义，以后哪个算子加了别的 Button 参数再在这里补一支
    if (strKey != QStringLiteral("train")) return;
    QString strErr;
    QString strRefPath;
    if (!trainCurrentNode(&strErr, &strRefPath)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
        return;
    }
    // 20260904 ZJH 终审 I1：成功也必须弹框。原实现只往状态栏写一句 5 秒临时消息，而 updateStatusBar() 在
    // 每一条 onFlushed（每工位 ≤10 次/秒）末尾用无超时的 showMessage 重刷整条状态栏，那句「已训练」平均
    // 活不过 100 ms——操作员点完训练看不到任何反应，只能去文件管理器里翻 .ref.png 存没存出来。
    // 文案措辞也要准：两次 setParam 成功只代表「参数进了方案」，真正的 create_shape_model 在工位线程的
    // applyParams 里异步执行（设计 §3.2），此刻还没发生，不能说成"已建模"
    QMessageBox::information(this, QStringLiteral("Quartz"),
                             QStringLiteral("已保存参考图并提交训练请求：\n%1\n\n建模在下一轮由工位线程执行，"
                                            "请看窄栏该节点的颜色确认结果。").arg(strRefPath));
}

bool MainWindow::trainCurrentNode(QString* pErr, QString* pRefPath) {
    // 20260904 ZJH 训练链只对"抽屉当前正看着的节点"生效——训练按钮就长在这个节点的参数树里，天然对应
    // m_pDrawer 此刻的 station()/node()，不需要另外记一份"正在训练哪个节点"
    const QString strStation = m_pDrawer->station();
    const QString strNode = m_pDrawer->node();

    // 20260904 ZJH pFrame 即使 bHasFrame 为真也可能是空指针（桥的在途上限，RecordView.h 注释原文）；
    // HalconView::currentFrame() 直接透传它内部的 m_pFrame，同样可能为空。训练要把这一帧写成文件，没有像素
    // 数据就没什么好训练的，礼貌拒绝而不是解引用空指针崩掉
    const abi::FramePtr pFrame = m_pView->currentFrame();
    if (!pFrame) {
        if (pErr) *pErr = QStringLiteral("当前没有可用的图，先让工位跑一帧或取消冻结");
        return false;
    }

    // 20260904 ZJH 两种路径分开算：写文件要磁盘上的真实绝对路径（HALCON WriteImage 认的是这个），存进方案的
    // 要相对 recipes 的相对路径（简报原文：方案要能搬机器，读侧由 abi::resolveRecipePath 负责把它还原成绝对
    // 路径——那是 ShapeMatchTool::train()/run() 的活，本函数只管写这一侧，不需要 #include "PathExpand.h"）
    const QString strAssetDir = foundation::Paths::recipes() + QStringLiteral("/assets/") + strStation;
    const QString strRelPath  = QStringLiteral("assets/%1/%2.ref.png").arg(strStation, strNode);
    const QString strFullPath = foundation::Paths::recipes() + QStringLiteral("/") + strRelPath;

    QString strDirErr;
    // 20260904 ZJH Paths::ensureDir 内部就是 QDir().mkpath()（Paths.cpp 核实过，两者等价），比简报字面写的裸
    // QDir().mkpath() 多一条错误文本可以往下传——建目录失败（只读介质/权限不足）时能告诉用户具体原因
    if (!foundation::Paths::ensureDir(strAssetDir, &strDirErr)) {
        if (pErr) *pErr = QStringLiteral("创建参考图目录失败：%1").arg(strDirErr);
        return false;
    }

    try {
        // 20260904 ZJH WriteImage("png", 0, path)：PNG 无损格式，第二个参数（压缩质量）对 PNG 无意义，HALCON
        // 接口要求给一个值，0 是文档示例里的写法；toStdString() 产生的临时对象在这一整条表达式求值期间存活，
        // c_str() 拿到的指针不会悬空
        pFrame->hoImage.WriteImage("png", 0, strFullPath.toStdString().c_str());
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QStringLiteral("写参考图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    } catch (...) {
        // 20260904 ZJH 兜底捕获：对齐 HalconView.cpp 全文件的 catch 习惯（ensureWindow/redraw 均是
        // HException + (...) 两段式）。这里在 Qt 槽的调用链最深处（onDrawerButton → trainCurrentNode），
        // 任何没被前一个 catch 接住的异常一旦穿出这个函数就会一路穿过 Qt 的事件循环——那是未定义行为，
        // 通常直接终止进程；不明种类的异常也要有明确处理（记错误、返回失败），不是空 catch
        if (pErr) *pErr = QStringLiteral("写参考图失败：未知异常");
        return false;
    }

    // 20260904 ZJH 两次提交，任一失败都要报出来（简报原文）：第一次只是把参考图路径记进方案，真正的建模发生在
    // trainRequest 那一次（形状匹配算子 applyParams 里的逻辑，本任务不碰），所以第一次失败就不用再试第二次
    QString strErr1;
    QStringList lstFixes1;
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("refImage"), strRelPath, m_registry, &strErr1, &lstFixes1)) {
        if (pErr) *pErr = QStringLiteral("提交参考图路径失败：%1").arg(strErr1);
        return false;
    }

    // 20260904 ZJH 旧值取"这个节点当前生效的 trainRequest"，缺省 0（简报原文："旧值从 PropertyModel 的当前值
    // 取"）。但 PropertyDrawer 的 public 接口只有 showNode/refresh/station/node 四个方法，没有把内部 PropertyModel
    // 的取值能力（PropertyModel::value）转出来给外部查——这是简报对既有代码的一处认知偏差，已按头文件核实。
    // PropertyModel::reload 本身也是直接读 pNode->params.value(key) 缺省退规格默认（PropertyModel.cpp:26），
    // 这里等价地跳过抽屉直接读同一份 m_solution 数据，不是新开一条通路，只是把"退到规格缺省"简化成"退到 0"——
    // 与简报明写的"缺省 0"一致，因为 trainRequest 的规格缺省值本来就是 0（ShapeMatchParams.cpp）
    qint64 nOldTrainRequest = 0;
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {
            nOldTrainRequest = pNode->params.value(QStringLiteral("trainRequest"), 0).toLongLong();
        }
    }

    QString strErr2;
    QStringList lstFixes2;
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("trainRequest"), nOldTrainRequest + 1, m_registry, &strErr2, &lstFixes2)) {
        // 20260904 ZJH 形状匹配的 applyParams 恰好在 trainRequest 这一次才真正建模（create_shape_model）；这里
        // 失败意味着 refImage 已经落进方案但模型没建出来——不是"什么都没发生"，是"半成功"，错误文本原样透传，
        // 让用户知道是建模那一步的问题（参考图区域太小、图幅不对之类），而不是路径没写对
        if (pErr) *pErr = QStringLiteral("提交训练计数失败（建模未执行）：%1").arg(strErr2);
        return false;
    }

    // 20260904 ZJH 两次提交都成功：抽屉里显示的 refImage/trainRequest 两行此刻还停在提交前的旧值（PropertyModel
    // 不会自己感知外部对 m_solution 的改动），refresh() 让它重新从方案读一遍，摘要文字才会更新
    m_pDrawer->refresh();
    // 20260904 ZJH 终审 I1：状态栏那一句留着（挂在 showStickyHint 上才活得过下一次 updateStatusBar），
    // 但它不再是唯一的反馈渠道——真正的结果由 onDrawerButton 弹框告诉用户。把写出去的那张参考图的
    // 绝对路径回传给调用方，弹框里点名到文件，用户不用去文件管理器里翻
    if (pRefPath) *pRefPath = strFullPath;
    showStickyHint(QStringLiteral(" | 已提交训练请求 %1/%2，下一轮生效").arg(strStation, strNode), 5000);
    return true;
}

void MainWindow::onViewClicked() {
    // 20260904 ZJH HalconView::viewClicked：点了图像空白处（非拖拽、非 ROI 编辑中，HalconView 自己已经排除了
    // 这两种情况才发这个信号）。只在抽屉当前可见时才收起，已经隐藏时 hide() 是 no-op，不必额外判断
    if (m_pDrawer->isVisible()) m_pDrawer->hide();
}

void MainWindow::onToggleFreeze() {
    // 20260904 ZJH 「冻结」按钮点击：QPushButton::setCheckable(true) 下 clicked() 触发时按钮自身的选中状态已经
    // 翻转过去了，isChecked() 读到的就是"点完之后"的新状态，直接转给 HalconView
    m_pView->setFrozen(m_pBtnFreeze->isChecked());
}

void MainWindow::onToggleRun() {
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。没注入过启停回调时按钮本该是隐藏的，走到这里只可能是编程错误
    // （或将来有人改了可见性逻辑）；直接返回，绝不解引用空的 std::function（那是 std::bad_function_call）
    if (!m_fnStart || !m_fnStop || !m_fnIsRunning) return;
    // 20260904 ZJH 按「按下这一刻的真实运行态」决定做哪件事：现问 fnIsRunning() 而不是看按钮上写着什么字——
    // 按钮字样只是上一次刷新的结果，工位可能在这中间自己停了
    const bool bRunning = m_fnIsRunning();
    QString strErr;
    const bool bOk = bRunning ? m_fnStop(&strErr) : m_fnStart(&strErr);
    if (!bOk) {
        // 20260904 ZJH 失败必须弹框（同装配失败/训练失败的既有处理）：产线软件里「按了没反应」是最坏的反馈，
        // 操作员会反复按。原因是回调写进 pErr 的那一句；万一回调返回假却没写原因，兜一句通用文案
        const QString strWhat = bRunning ? QStringLiteral("停止") : QStringLiteral("启动");
        QMessageBox::warning(this, QStringLiteral("Quartz"),
                             QStringLiteral("工位%1失败：%2").arg(strWhat, strErr.isEmpty() ? QStringLiteral("未知原因") : strErr));
        QZ_LOGW("MainWindow", QStringLiteral("工位%1失败：%2").arg(strWhat, strErr));
    } else {
        QZ_LOGI("MainWindow", bRunning ? QStringLiteral("用户停止工位") : QStringLiteral("用户启动工位"));
        // 20260905 ZJH S2-b 终审修复波（I2）：停止成功时清全部工位告警——CameraSupervisor 随 SolutionAssembler::
        // stopAll() 一起销毁（见该函数实现），停止之后不会再有任何一次 onCameraLinkChanged("已恢复") 回调，
        // RailBar 红底「!」和 tooltip 只能在这里主动撤，不然会在方案已经停止、相机根本没在跑的情况下永久残留，
        // 误导操作员以为还有工位在告警。若 m_fnStats 非空，先沿用 onCameraLinkChanged 同款"现问一次 provider"
        // 手法刷新 m_mapCameraStations（避免用陈旧映射漏清最近才挂上的工位）；随后不论是否刷新成功，都对
        // m_mapCameraStations 里缓存的每一个工位清一遍告警——即便这次没能刷新（provider 未注入这种防御性场景），
        // 也不能因此什么都不清，用上一次缓存兜底仍然好过让红字永久残留
        if (bRunning) {
            if (m_fnStats) {
                const vision::RuntimeStats stats = m_fnStats();
                m_mapCameraStations = stats.cameraStations;
            }
            for (auto it = m_mapCameraStations.constBegin(); it != m_mapCameraStations.constEnd(); ++it) {
                for (const QString& strStation : it.value()) m_pRail->setStationAlarm(strStation, QString());
            }
        } else if (m_fnStats) {
            // 20260906 ZJH 修复轮 2（M6）：刚成功启动时，若某台相机的监视器线程没能起来（attachSupervisor()
            // 的 start() 失败分支，见 SolutionAssembler.cpp），rt.strState 会被直接置 "Offline"——但这条路径
            // 不经过 CameraSupervisor 的状态回调（CameraLink 枚举只有 Connected/Reconnecting 两个值，
            // "Offline" 根本不在它的类型系统里，onCameraLinkChanged() 永远收不到这个通知），RailBar 对此
            // 毫无所知，会一直显示正常，操作员完全看不出监视器没在跑。现问一次 provider，把 strState==
            // "Offline" 的相机对应的每个工位显式挂上告警——这是 RailBar 唯一能得知"监视器没跑"这件事的入口
            const vision::RuntimeStats stats = m_fnStats();
            for (const vision::CameraStats& cam : stats.cameras) {
                if (cam.strState != QStringLiteral("Offline")) continue;
                const QString strAlarm = QStringLiteral("相机 %1 离线（监视器未运行）").arg(cam.strName);
                for (const QString& strStation : stats.cameraStations.value(cam.strName))
                    m_pRail->setStationAlarm(strStation, strAlarm);
            }
        }
    }
    // 20260904 ZJH 成功失败都要刷：成功时状态变了，失败时也要把按钮字样拉回与真实状态一致（比如启动失败后
    // 装配器仍是「已停止」，按钮必须还写着「启动」让用户能再试一次）
    updateRunButton();
    updateStatusBar();
    // 20260904 ZJH 停止之后记录不再到达，HalconView 会一直显示最后一帧——这是有意的（设计上「停了还能回看最后
    // 一张」比涂黑有用得多），所以这里**不**调 m_pView->clear()。状态栏的「已停止」负责说清画面为什么不动了
}

void MainWindow::closeEvent(QCloseEvent* pEvent) {
    // 20260904 ZJH 关窗自动存（设计 §6.5）：只有脏了才存，没改过参数的方案不需要重写文件。S1-b 不引入「另存为」，
    // 存回**这份方案实际读进来的那个文件**（终审 C1）——原实现无条件写 Solution::defaultPath()，于是
    // `quartz.exe --solution recipes/产线A.json` 改完关窗，改动一个字都没进产线A.json（丢改动），
    // default.json 反而被整个换成产线A 的内容（覆盖另一份配方），一次操作两处静默损坏。
    // m_strSolutionPath 由 main.cpp 把它自己算出来的加载路径原样传进来；空串 = 内建缺省方案，此时目标是
    // defaultPath()，文件还不存在就顺手建出来（与原行为一致：内建缺省方案本来就该落到缺省路径上）
    const QString strSavePath = m_strSolutionPath.isEmpty() ? vision::Solution::defaultPath() : m_strSolutionPath;
    if (m_solution.isDirty()) {
        QString strErr;
        if (!m_solution.save(strSavePath, &strErr)) {
            // 20260904 ZJH 存失败不阻止退出（设计 §6.5 明文）：产线软件不能因为一次存盘失败（磁盘满/网络盘断开/
            // 权限问题）就卡在关不掉的窗口上——弹框把原因摆出来，用户自己决定是不是要先处理好磁盘问题再重开
            QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("方案保存失败：%1").arg(strErr));
        } else {
            QZ_LOGI("MainWindow", QStringLiteral("关窗前已保存方案到 %1").arg(strSavePath));
        }
    }
    pEvent->accept();   // 20260904 ZJH 无论存没存、存没存成功，窗口都真正关闭——这里不是"是否允许关闭"的门禁
}

void MainWindow::resizeEvent(QResizeEvent* pEvent) {
    // 20260904 ZJH 先让 QMainWindow 自己的布局引擎把 dock/central widget 重新摆好，layoutOverlayWidgets() 读
    // m_pView->geometry() 时才是这一次 resize 之后的新值；顺序反过来的话读到的还是上一次的旧几何，浮动部件
    // 会比图像区的实际边界慢一拍
    QMainWindow::resizeEvent(pEvent);
    layoutOverlayWidgets();
}

void MainWindow::layoutOverlayWidgets() {
    // 20260904 ZJH 抽屉与两个按钮都以窗口为父（不是 m_pView 的子部件，见类头注释），但视觉上要跟着 m_pView
    // （图像区）的边界走。简报给的公式是从窗口顶部量菜单栏高度再加 8px 的偏移，这里改用 m_pView->geometry()
    // 直接换算——简报自己也点明"用 m_pView 的几何换算更稳"：QMainWindow 的中央区域实际矩形会随左侧/底部 dock
    // 的存在与否、大小、菜单栏是否显示而变，问 m_pView 现在真占了哪块地方，永远是当前实际布局的结果，不用在
    // 这里手算菜单栏高度这类容易随皮肤/DPI/以后加工具栏而漂移的中间量
    const QRect rcView = m_pView->geometry();   // m_pView 是 this 的直接子部件（centralWidget），坐标已经是 this 坐标系
    const int nMargin = 8;
    const int nDrawerWidth = 360;   // 20260904 ZJH 与 PropertyDrawer::setFixedWidth(360) 对齐（PropertyDrawer.cpp 构造函数）
    const int nDrawerHeight = std::max(0, rcView.height() - 2 * nMargin);
    m_pDrawer->setGeometry(rcView.right() - nDrawerWidth - nMargin, rcView.top() + nMargin, nDrawerWidth, nDrawerHeight);

    // 20260905 ZJH S2-b Task 4：统计面板贴 m_pView 左下角，宽度与抽屉同款 360，高度是视图高度的一半封顶——
    // 抽屉在右上角，这样摆两者天然不重叠，都是"浮在图像上但不挡满整个视图"的设计
    const int nStatsWidth = 360;
    const int nStatsHeight = std::max(0, rcView.height() / 2);
    m_pStats->setGeometry(rcView.left() + nMargin, rcView.bottom() - nStatsHeight - nMargin, nStatsWidth, nStatsHeight);

    // 20260904 ZJH 四个浮动按钮贴 m_pView 右上角横排：冻结靠最右边，属性按钮挨着它左边，统计再挨着属性，
    // 启停最靠左，中间各留 4px 缝。
    // 20260904 ZJH 缺陷 2：启停排在最左（离右边缘最远）是有意的——它是几个里唯一会真正改变产线状态的动作，
    // 放在最顺手的角落容易被误碰；隐藏时照样算它的几何，不依赖「此刻可不可见」这种运行期状态（同 ROI 那一对的写法）。
    // 20260905 ZJH S2-b Task 4：统计按钮插在属性与启停之间——它和属性一样是纯视图开关（不改变产线状态），
    // 紧挨着属性摆更符合直觉分组，也不挤占启停"离右边缘最远"这条既有安全考量
    const int nBtnW = 80, nBtnH = 28, nGap = 4;
    m_pBtnFreeze->setGeometry(rcView.right() - nBtnW - nMargin, rcView.top() + nMargin, nBtnW, nBtnH);
    m_pBtnDrawer->setGeometry(rcView.right() - 2 * nBtnW - nGap - nMargin, rcView.top() + nMargin, nBtnW, nBtnH);
    m_pBtnStats->setGeometry(rcView.right() - 3 * nBtnW - 2 * nGap - nMargin, rcView.top() + nMargin, nBtnW, nBtnH);
    m_pBtnRun->setGeometry(rcView.right() - 4 * nBtnW - 3 * nGap - nMargin, rcView.top() + nMargin, nBtnW, nBtnH);

    // 20260904 ZJH Ruling 11 补：ROI 确定/取消贴 m_pView 底部居中横排，与右上角这一对刻意分开摆——
    // 两对按钮的可见时机不重叠（确定/取消只在 roiEditing() 期间才 show()，见 onRoiEditRequested/onRoiEdited/
    // onRoiEditCancelled），但几何布局仍然各自独立算，不依赖"此刻另一对是不是隐藏的"这种运行期状态，
    // 少一个隐性依赖；底部居中是操作员完成一次编辑动作最顺手够到的位置，不会被右上角那两个常驻按钮遮挡
    const int nRoiBtnW = 80, nRoiBtnH = 32, nRoiGap = 8;
    const int nRoiTotalW = nRoiBtnW * 2 + nRoiGap;
    const int nRoiX = rcView.left() + (rcView.width() - nRoiTotalW) / 2;
    const int nRoiY = rcView.bottom() - nRoiBtnH - nMargin;
    m_pBtnRoiOk->setGeometry(nRoiX, nRoiY, nRoiBtnW, nRoiBtnH);
    m_pBtnRoiCancel->setGeometry(nRoiX + nRoiBtnW + nRoiGap, nRoiY, nRoiBtnW, nRoiBtnH);
}

void MainWindow::updateRunButton() {
    // 20260904 ZJH 缺陷 2：按钮上写的是「按下去会发生什么」，不是「现在是什么状态」——运行中就写「停止」。
    // 两种写法都常见，这里选前者是因为它和相邻的「冻结」（按下去会冻结）语义一致，同一排按钮不该一半是动作
    // 一半是状态。真实状态由旁边的状态栏文字回答（缺陷 3），两者互补不重复
    if (!m_fnIsRunning) return;   // 20260904 ZJH 没注入回调：按钮此刻是隐藏的，字样无所谓，也不能调空 function
    const bool bRunning = m_fnIsRunning();
    m_pBtnRun->setText(bRunning ? QStringLiteral("停止") : QStringLiteral("启动"));
    m_pBtnRun->setToolTip(bRunning ? QStringLiteral("停止所有本地工位与相机取流（画面停在最后一帧）")
                                   : QStringLiteral("启动所有本地工位与相机取流"));
}

QString MainWindow::runStateText() const {
    // 20260904 ZJH 缺陷 3：没注入启停回调时返回空串——此时窗口根本不知道工位跑没跑（比如将来某个只读的
    // 查看器场景），写死「运行中」是编造，写「已停止」同样是编造，那就什么都别说
    if (!m_fnIsRunning) return QString();
    return m_fnIsRunning() ? QStringLiteral(" | 运行中") : QStringLiteral(" | 已停止");
}

void MainWindow::updateStatusBar() {
    // 20260904 ZJH 丢帧与上轮耗时取"当前选中工位"的最新快照：简报公式里的 D/X 没写明按哪个工位取，
    // updateStatusBar() 不带参数、能查的只有按工位存的 m_mapCounter；选"当前选中工位"是和图像/检查项表
    // "只画当前工位"同一条原则——操作员此刻正看着这个工位，这两个数字答的也该是这个工位的情况。这是一处
    // 需要控制端确认的解读判断，报告里列出来了
    const StationCounters c = m_mapCounter.value(m_pRail->currentStation());
    // 20260904 ZJH 缺陷 3：运行态排在最前面（紧跟版本那一段）——它是操作员最需要一眼看到的信息：画面不动时，
    // 「已停止」立刻解释了为什么，否则只能靠猜是相机坏了还是软件卡了。与右上角按钮同源（都问 fnIsRunning()），
    // 两处永远说同一件事
    QString strMsg = m_strStatusBase + runStateText()
                   + QStringLiteral(" | 记录 %1 | 丢帧 %2 | 上轮 %3 ms").arg(m_nTotal).arg(c.nDropped).arg(c.nLastUs / 1000);
    if (m_solution.isDirty()) strMsg += QStringLiteral(" | ●");   // 20260904 ZJH 脏标记：方案有未保存的改动
    // 20260904 ZJH 终审 C3(b) 配套：未过期的临时提示每次都跟着拼进去。QStatusBar::showMessage 的超时重载在
    // 这里没用——本函数每 100 ms 就把整条状态栏重写一遍，临时消息活不到超时那一刻
    if (!m_strStickyMsg.isEmpty() && QDateTime::currentMSecsSinceEpoch() < m_nStickyUntilMs) strMsg += m_strStickyMsg;
    statusBar()->showMessage(strMsg);
}

}
