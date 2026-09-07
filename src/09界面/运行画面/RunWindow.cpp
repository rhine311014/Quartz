#include "RunWindow.h"
#include "Logger.h"
#include "Theme.h"
#include "TriggerModeText.h"   // 20260907 ZJH U1-b Task 4：原文件内 triggerModeCn() 抽成两窗口共用头，本文件改调 triggerModeText()
#include "Watchdog.h"   // 20260905 ZJH S2-b Task 4：onWatchdogAlarm 要把信号带来的 int 转回 Watchdog::State 比较，不裸写数字
#include <QCloseEvent>
#include <QMessageBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>   // 20260907 ZJH T5 终审 I3：运行态心跳定时器（见构造函数末尾），原文件未用过 QTimer
#include <QVBoxLayout>
#include <algorithm>

namespace quartz::ui {

RunWindow::RunWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
                      const QVector<vision::PluginRecord>& records, const QString& strSolutionPath, QWidget* pParent)
    : QMainWindow(pParent), m_solution(solution), m_registry(registry), m_strSolutionPath(strSolutionPath) {
    // 20260907 ZJH U1-a 决议：窗口标题与初始尺寸按控制端裁定改为「Quartz 运行画面」/ 1600×900，不强制全屏——
    // main.cpp 现有的 window.show() 调用本就不是 showMaximized()，这里不新加
    setWindowTitle(QStringLiteral("Quartz 运行画面"));
    resize(1600, 900);

    // ============================================================================
    // 五区固定布局（设计 §6.1，简报 Task 4）：TopBar（固定高 44）/ 水平分割器（RailBar | HalconView | 右栏）/
    // StatusFooter（固定高 32）。中央部件是一个装 QVBoxLayout 的裸 QWidget，不再用 QMainWindow 的 dock 机制——
    // dock 允许用户拖拽出悬浮/重排，与"五区固定布局"这条硬指标本身相悖（简报原文"固定布局"）
    // ============================================================================

    m_pTopBar = new TopBar(this);
    m_pTopBar->setFixedHeight(44);   // 20260907 ZJH TopBar 自己不设定高度（外层布局决定"摆哪儿多大"），固定高由本类按布局表钉死

    m_pRail = new RailBar(this);   // 20260907 ZJH 不再挂进 QDockWidget，直接作为分割器的第一个子部件
    m_pView = new HalconView(this);

    // 20260907 ZJH 右栏：判定块（固定高 160）在上，页签在下吃满剩余高度。三个页签共用同一份 solution/registry 引用——
    // 「参数」页签的 PropertyPanel 与旧抽屉逻辑相同，只是 setReadOnly(true) 之后不再产生任何 setParam 调用
    auto* pRightCol = new QWidget(this);
    auto* pRightLayout = new QVBoxLayout(pRightCol);
    pRightLayout->setContentsMargins(0, 0, 0, 0);
    pRightLayout->setSpacing(0);

    m_pVerdict = new VerdictBlock(pRightCol);
    m_pVerdict->setFixedHeight(160);   // 20260907 ZJH 简报硬指标：判定块固定高 160（VerdictBlock::sizeHint 只是建议值，真正定死靠这里）
    pRightLayout->addWidget(m_pVerdict);

    auto* pTabs = new QTabWidget(pRightCol);
    m_pChecks = new CheckItemTable(pTabs);
    m_pStats = new StatsPanel(pTabs);
    m_pProps = new PropertyPanel(m_solution, m_registry, pTabs);
    m_pProps->setReadOnly(true);   // 20260907 ZJH 运行画面只看不改：ROI 编辑与训练链已随本任务删除，改配方迁 U1-b 编辑器
    pTabs->addTab(m_pChecks, QStringLiteral("判定"));
    pTabs->addTab(m_pStats, QStringLiteral("统计"));
    pTabs->addTab(m_pProps, QStringLiteral("参数"));
    pRightLayout->addWidget(pTabs, 1);

    auto* pSplit = new QSplitter(Qt::Horizontal, this);
    pSplit->addWidget(m_pRail);
    pSplit->addWidget(m_pView);
    pSplit->addWidget(pRightCol);
    // 20260907 ZJH 评审修复轮 1 M1：原简报硬指标 {180,1200,360} 合计 1740，超过窗口初始宽度 1600（上面
    // resize(1600,900)），QSplitter 没有第四份"分割器手柄宽度"的余量可借，超出部分只能从后加入的部件身上扣，
    // 实测右栏被压到 330（1600-180-1200 之后再减手柄），恰好比 CheckItemTable 五列展开所需宽度还窄，是 I2
    // 表格显示不全的直接外因之一。改成 1060：180+1060+360=1600，与初始窗口宽度严丝合缝，不用分割器再帮忙压缩
    // 任何一栏。三个 setStretchFactor 补窗口被拖宽/拖窄时的空间分配策略——RailBar/右栏是"内容驱动宽度"的
    // 侧栏（工位名长度、检查项列宽），窗口变化不该按比例跟着变，伸缩因子给 0；HalconView 是唯一"越大越有用"
    // 的区域，吃掉全部新增/减少的空间，伸缩因子给 1。setCollapsible(1,false) 锁住中间图像区不能被拖到 0 宽——
    // 分割器默认允许把任意一块拖没，图像区一旦被拖没就没有拖手柄边界可再抓回来（两侧内容顶到一起），等于
    // 图像区永久消失，必须显式关掉这个默认行为
    pSplit->setSizes({180, 1060, 360});
    pSplit->setStretchFactor(0, 0);
    pSplit->setStretchFactor(1, 1);
    pSplit->setStretchFactor(2, 0);
    pSplit->setCollapsible(1, false);

    m_pFooter = new StatusFooter(this);
    m_pFooter->setFixedHeight(32);   // 20260907 ZJH 同 TopBar：固定高由本类钉死，StatusFooter 自己不管

    auto* pCentral = new QWidget(this);
    auto* pMainLayout = new QVBoxLayout(pCentral);
    pMainLayout->setContentsMargins(0, 0, 0, 0);
    pMainLayout->setSpacing(0);
    pMainLayout->addWidget(m_pTopBar, 0);
    pMainLayout->addWidget(pSplit, 1);   // 20260907 ZJH 唯一吃伸缩空间的区域：TopBar/StatusFooter 固定高之后，剩下的全归它
    pMainLayout->addWidget(m_pFooter, 0);
    setCentralWidget(pCentral);
    // 20260907 ZJH 本类不调 statusBar()：QMainWindow::statusBar() 首次调用即懒建一条原生状态栏，五区布局已经有
    // StatusFooter 专职做这件事，绝不能让两条"状态栏"同时存在——干脆一次都不调，这条原生状态栏全程不会被创建

    // 20260904 ZJH 连接必须排在下面 setStations() 之前：setStations() 对非空方案会同步 emit stationSelected(第一个
    // 工位)，这一条信号要能被 onStationSelected 接住（播种窄栏灰色节点链、清空属性表/判定块），窗口才算从"刚起来"就
    // 处在正确的初始态，不用等用户手动点一次工位才补上
    connect(m_pRail, &RailBar::stationSelected, this, &RunWindow::onStationSelected);
    connect(m_pRail, &RailBar::nodeSelected, this, &RunWindow::onNodeSelected);
    // 20260907 ZJH U1-a Task 4：RailBar::selectionRefused（ROI 编辑期间锁定选中态时发出）不再连接——
    // ROI 编辑链整体删除后，本类再也不会调 RailBar::setSelectionLocked(true)，这个信号在本类里已是死信号，
    // 接一个永远不会触发的槽只会误导读代码的人以为还有什么地方在锁定选中态
    connect(m_pTopBar, &TopBar::runToggleClicked, this, &RunWindow::onToggleRun);
    // 20260907 ZJH T5 终审 D4 改线：原先 TopBar → HalconView 单向直连（控制端 S1-b/S2-b 期间的裁定「freezeToggled
    // 单向驱动视图，视图不会自己改冻结态」，ROI 自动冻结/解冻那套双向同步逻辑已随 ROI 删除，这条大方向不变）。
    // 改接本类的 onFreezeToggled：冻结方向第一步仍是原样调 m_pView->setFrozen(bFrozen)，解冻方向额外补一次
    // "右栏三件 + 图像"一起追上最新缓存记录（该槽实现处有完整推导），单向直连做不到这一步，必须由本类接管
    connect(m_pTopBar, &TopBar::freezeToggled, this, &RunWindow::onFreezeToggled);
    // 20260907 ZJH 主题：TopBar 只喊"有人点了"，本类才是真正认识 Theme 单例的那一层（TopBar 分层要求见其类头注释）
    connect(m_pTopBar, &TopBar::themeToggleClicked, &Theme::instance(), &Theme::toggle);
    // 20260907 ZJH 编辑流程：信号转信号直连，U1-b 接入编辑器之前 main.cpp 暂接一个提示（见 RunWindow.h 类头注释）
    connect(m_pTopBar, &TopBar::editFlowClicked, this, &RunWindow::editFlowRequested);

    // 20260907 ZJH T5 终审 I3：顶栏运行态 chip 的常规刷新点只有两处——setRunControl 注入时刷一次、onFlushed
    // 每条记录到达时顺手刷一次（:235 一带）。装配器自行停机（比如某工位反复异常触发看门狗后自我停机，不经过
    // onToggleRun 这条用户点按钮的路径）时记录流同时断掉，onFlushed 从此不再执行，:235 那句也就再也不会跑，
    // chip 会一直停留在「运行中」的假象上。独立 1 秒心跳兜底：不管有没有新记录到达，每秒现问一次 m_fnIsRunning()
    // 并同步顶栏——onFlushed 末尾那句不删（有记录时它更及时，心跳只管"完全没有记录了"这种极端场景）。
    // 定时器父对象是 this，随窗口一起构造/销毁，不需要在析构函数里手动 stop()/delete
    auto* pRunStateTimer = new QTimer(this);
    connect(pRunStateTimer, &QTimer::timeout, this, [this] {
        if (m_fnIsRunning) m_pTopBar->setRunning(m_fnIsRunning());
    });
    pRunStateTimer->start(1000);

    // 20260904 ZJH 窄栏只装本地执行的工位（strExecutor=="local"）；从机工位（strExecutor=="slave:xxx"）不在本机
    // 界面上跑，S3/S4 才有从机自己的画面。空方案时 lstStations 为空，setStations 内部处理为窄栏留空、不发信号
    QStringList lstStations;
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strExecutor == QStringLiteral("local")) lstStations << station.strName;
    }
    m_pRail->setStations(lstStations);

    // 20260907 ZJH U1-a 决议：records（插件加载明细）不再单独开一块面板/对话框显示——旧版状态栏基串与悬浮
    // 插件表在五区布局里都没有容身之处，聚合成一句「已加载 N 跳过 M」挂在方案 chip 的 tooltip 上
    int nLoaded = 0;
    for (const vision::PluginRecord& rec : records) {
        if (rec.bLoaded) ++nLoaded;
    }
    m_pTopBar->setSolutionName(m_solution.strName,
                               QStringLiteral("插件 已加载 %1 跳过 %2").arg(nLoaded).arg(records.size() - nLoaded));
}

void RunWindow::setRunControl(RunControlFn fnStart, RunControlFn fnStop, std::function<bool()> fnIsRunning) {
    // 20260904 ZJH 缺陷 2：由组合根（main.cpp）在构造之后注入启停能力。std::move 而不是拷贝——三个都是可能捕获
    // 了引用的闭包对象，拷贝一份没有意义
    m_fnStart = std::move(fnStart);
    m_fnStop = std::move(fnStop);
    m_fnIsRunning = std::move(fnIsRunning);
    // 20260904 ZJH 三个必须齐全才认这套能力：少任何一个都会让「按下去发生什么」或「按钮该显示什么字」无从判断，
    // 与其半残地摆一个按钮出来，不如当作没给（TopBar 隐藏启停按钮，也不显示运行态）
    const bool bReady = m_fnStart && m_fnStop && m_fnIsRunning;
    m_pTopBar->setRunControlAvailable(bReady);
    // 20260904 ZJH 字样按此刻的真实运行态定（main.cpp 是在 startAll 成功之后才调过来的，此时应显示「停止」）——
    // TopBar::setRunning 内部同时刷新按钮文字与运行态 chip，不需要再像旧版 updateRunButton() 那样单独调一次
    if (bReady) m_pTopBar->setRunning(m_fnIsRunning());
}

void RunWindow::setStatsProvider(std::function<vision::RuntimeStats()> fn) {
    m_pStats->setProvider(fn);   // 20260905 ZJH 面板自己的 1 秒轮询用它（仅「统计」页签当前可见时才真正轮询）
    m_fnStats = std::move(fn);   // 窗口自留一份，onCameraLinkChanged 现问 cameraStations 时用；先拷给面板、
                                  // 最后一份用 move 存自己，两处各自持有独立的 std::function 对象，互不干扰
}

void RunWindow::footerHint(const QString& strText, int nMs) {
    m_pFooter->showHint(strText, nMs);
}

void RunWindow::onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail) {
    Q_UNUSED(strDetail);   // 20260905 ZJH strDetail 是原始故障详情（供日志/未来扩展），本槽的提示文案按简报口径固定，不直接透出它
    // 20260905 ZJH 用最近一次 collectStats() 的 cameraStations 查这台相机喂给哪些工位。面板此刻可能没打开
    // （StatsPanel 不在前台页签时自己不轮询），这里现问一次 provider，保证映射不是陈旧的（决议原文）
    if (m_fnStats) {
        const vision::RuntimeStats stats = m_fnStats();
        m_mapCameraStations = stats.cameraStations;
    }
    const QStringList lstStations = m_mapCameraStations.value(strCam);
    if (bConnected) {
        // 20260905 ZJH 恢复：清掉这台相机名下每个工位的告警，底栏留一句临时提示——红底感叹号一撤，操作员
        // 也该被明确告知"刚才断的那台相机回来了"，不能只是窄栏悄悄变回正常颜色没有任何提示
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, QString());
        m_pFooter->showHint(QStringLiteral("相机 %1 已恢复（第 %2 次重连）").arg(strCam).arg(nReconnects), 5000);
        // 20260907 ZJH U1-a Task 4：TopBar 相机 chip 同步刷新——它只反映"最近一次变化的那台相机"，多相机场景下
        // 逐台的完整状态仍要去「统计」页签的相机分组看（StatsPanel 已经按相机分子树展示），顶栏这颗 chip 只做
        // 一眼级别的"有没有相机在闹脾气"提示，不是取代统计面板的多相机汇总
        m_pTopBar->setCameraLink(QStringLiteral("相机 %1 已恢复").arg(strCam), true);
    } else {
        // 20260905 ZJH 断开：给这台相机名下每个工位挂告警文本，RailBar::setStationAlarm 内部处理红底白字与
        // tooltip；不弹底栏临时提示——红底感叹号是常驻指示，不需要额外的一次性提示跟它抢地方
        // 20260905 ZJH S2-b 终审修复波（M3）：nAttempt 可能是 0（比如 attachSupervisor() 里 m_pSupervisor->start()
        // 失败时直接把状态置 Offline，从未真正进过一次重试）——原样显示会印出"第 0 次"这种不通顺的文案，
        // 用 std::max(1, nAttempt) 兜底成"至少第一次"，不影响正常重试路径（nAttempt 本就从 1 起数）
        const QString strAlarm = QStringLiteral("相机 %1 离线（重连中，第 %2 次）").arg(strCam).arg(std::max(1, nAttempt));
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, strAlarm);
        m_pTopBar->setCameraLink(strAlarm, false);
    }
}

void RunWindow::onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs) {
    // 20260905 ZJH 只在 Alarm 态才打扰操作员——Warn 是"还在观察"的中间态，真正说明"这个 worker 卡住了"的
    // 只有 Alarm（Watchdog 类头注释：沉默超过 10 倍周期才升 Alarm）。nState 是 Watchdog::State 的整数值
    // （信号注释原文），这里转回枚举比较，不裸写数字
    if (nState != static_cast<int>(foundation::Watchdog::State::Alarm)) return;
    m_pFooter->showHint(QStringLiteral("看门狗告警：%1 已静默 %2 ms").arg(strWorker).arg(nSilentMs), 5000);
}

void RunWindow::onFlowChanged(const QString& strStation) {
    // 20260907 ZJH U1-b Task 6：Solution::replaceFlow 成功那一刻同步回调（main.cpp 的 solution.setFlowChanged
    // 接线）。旧缓存是按旧拓扑产生的，节点集合、检查项、参数键都可能已经对不上新流程，先丢掉——下一条 onFlushed
    // 到达前，这个工位没有"最近一条"可回放，切过去看会退到全灰初始态（同 onStationSelected 缓存未命中分支）
    m_mapLatest.remove(strStation);
    // 20260907 ZJH 按新 flow 重播种左栏节点表：用 Flow::topoOrder 而不是像构造函数/onStationSelected 那样直接
    // 按 flow.nodes 的存储顺序取——那两处读的是"从 JSON 载入、从未被改过"的方案，存储顺序本就是拓扑序；这里的
    // flow 刚被编辑器的草稿整段替换过，画布上拖节点/连线不保证 nodes 数组的物理顺序等于执行顺序，topoOrder 是
    // 唯一的真相来源（成环的草稿会被 Solution::replaceFlow 内部的 Flow::validate 拒在替换之前，走不到这里，
    // 但 topoOrder 万一算出空表也不崩——RailBar 只是暂时没有节点可显示）
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        QString strTopoErr;
        m_pRail->setNodeNames(strStation, vision::Flow::topoOrder(pStation->flow, &strTopoErr));
    }
    if (strStation != m_pRail->currentStation()) return;   // 20260907 ZJH 非当前选中工位：窄栏已经刷新，右栏四处此刻没人看，不用跟着动
    // 20260907 ZJH 评审自查：这里比简报多两行 setNodeFilter(QString())——HalconView/CheckItemTable 的按节点
    // 过滤是"记一个节点名、此后每次刷新都按它过滤"的持久状态（HalconView.cpp 的 m_strNodeFilter、
    // CheckItemTable.cpp 的 m_strNodeFilter），不会被下面的 clear()/setItems(空) 顺带重置。若用户编辑前正好
    // 选中了这个工位刚被删掉的那个节点，两个过滤器会一直卡在一个不存在的节点名上——重新开始出数据后过滤结果
    // 永远是空，界面看起来像"卡住了"，用户还得先点别的节点再点回来才能碰巧复位。onStationSelected 切工位时
    // 就是这么做的（同一文件、同一份两行代码），这里同理需要，不清掉的话是本任务会引入的一个新缺陷
    // 20260907 ZJH 终审 F2：连窄栏自己记着的"当前选中节点"也要一并清掉。上面 setNodeNames 已经把节点列表
    // 按新拓扑整批重建，但 RailBar::m_strNode 不在它的职责内（该方法注释原文："m_strNode 是否清空由调用方
    // 负责"）——不清的话它会一直指着一个可能已经被删掉的节点名，用户下次点回那一行时 currentRowChanged 的
    // 去重逻辑会认为"没变"而不发信号，右栏再也刷不出来。必须排在下面两条 setNodeFilter 之前概念上属同一件事：
    // 三处记着的都是"我们此刻在看哪个节点"，要清就一起清
    m_pRail->clearCurrentNode();
    m_pView->setNodeFilter(QString());
    m_pChecks->setNodeFilter(QString());
    m_pView->clear();
    // 20260907 ZJH 判定块摆 Idle（"根本没在跑"）而不是 None（"跑着但答不出合格与否"，VerdictBlock.h 类头
    // 注释）：此刻装配器技术上还没真正停机（EditorWindow::applyTopology 先 replaceFlow 后调 fnApplyTopology，
    // 后者才会 stopAll()），但停机重启就在同一次调用链的下一步，几百毫秒内就会发生（设计 §7）。摆 Idle 更贴近
    // 操作员马上就会看到的事实，也不会让人误以为旧拓扑还在正常出结果——本类原来只有 onToggleRun 停止成功那
    // 一处调用 setIdle()，这是第二处，语义仍然是"这个工位当前没有可信的运行画面"
    m_pVerdict->setIdle();
    m_pChecks->setItems(QVector<abi::CheckItem>());
    m_pProps->showNode(strStation, QString());   // 空节点名 = 清空（PropertyPanel::showNode 注释原文）
    m_pFooter->showHint(QStringLiteral("工位 %1 流程已更新").arg(strStation), 4000);
}

void RunWindow::refreshParams() {
    // 20260907 ZJH U1-b Task 6：接 EditorWindow::paramCommitted（main.cpp 接线）。「参数」页签是只读镜像，
    // 不需要知道编辑器改的是哪个 station/node——PropertyPanel::refresh() 自己认它当前 showNode() 定住的是哪一个，
    // 重读一份其实没变的值代价可以忽略，比对"是不是同一个节点"反而多一处可能漏判的分支
    m_pProps->refresh();
}

QString RunWindow::currentStation() const {
    return m_pRail->currentStation();
}

QString RunWindow::currentNode() const {
    return m_pRail->currentNode();
}

// 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：判断"这条记录里的节点名，方案当前流程还认不认"，
// onFlushed 写缓存与 replayStationFromCache() 里 setNodes 之前都要过这一闸，避免各自核一遍时漏改一处。
// pDisplay 为空（只带计数不带显示包的记录）没有节点名可核，视为放行；查不到工位（方案里已删掉它）按
// "不认得"处理，与原来内联在 onFlushed 里的判断等价（只是从"只挡 setNodes"扩到"缓存写入也要挡"）
bool RunWindow::nodesKnown(const QString& strStation, const vision::DisplayPack* pDisplay) const {
    if (!pDisplay) return true;
    const vision::StationDef* pStation = m_solution.station(strStation);
    if (!pStation) return false;   // 查不到工位同样按"不认得"处理，不喂节点/不进缓存
    for (const vision::NodeBrief& brief : pDisplay->nodes) {
        if (!pStation->flow.node(brief.strNode)) return false;   // 一个陌生名字就够判定整条记录过期
    }
    return true;
}

void RunWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters) {
    // 20260904 ZJH DisplayThrottle::flushed：每工位最多 10 次/秒，主线程直连调用。累计态对所有工位都要更新——
    // 不管这个工位现在是不是被选中，切回去看的时候数字不能是断的
    const auto it = m_mapCounter.constFind(strStation);
    // 20260905 ZJH S2-b Task 4：软触发超时报警——趁 it 还指向"上一条快照"（下面 m_mapCounter[strStation]=counters
    // 一旦执行就把它盖掉了），先取出待比较的 nTimeouts。只在这一条比上一条真的涨了才弹一次提示，不是每条
    // onFlushed（≤10 次/秒）都重复报同一次超时
    const quint64 nTimeoutsBefore = it == m_mapCounter.constEnd() ? 0 : it->nTimeouts;
    m_mapCounter[strStation] = counters;
    // 20260907 ZJH 评审修复轮 1 M3：原先这里还有一行 nBefore/m_nTotal += counters.nRuns - nBefore，累计一个
    // "全部工位总产量"——五区布局定稿后底栏/顶栏/判定块没有任何一处展示这个总数（`grep -rn m_nTotal src` 只有
    // 声明和这一处自增，找不到第三处读取者），是从旧版状态栏基串搬过来时没跟着一起删掉的死状态。字段与
    // 计算一并删除，不再徒增一次 QMap::constFind 结果的解引用
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：原先这里无条件写缓存，节点名过不过闸只影响下面
    // 的 setNodes——被闸挡下的旧拓扑记录本体照样进了 m_mapLatest，而 replayStationFromCache()（切工位/解冻
    // 都会调）直接拿缓存 setNodes 不再过闸，鬼影行就从这条路复活。改为先算好 nodesKnown 结果，写缓存与下面
    // 的 setNodes 共用同一次判断——过不了闸的记录只在上面更新了 m_mapCounter，缓存与节点回填都跳过，等下一条
    // 新拓扑记录到达再补上
    const bool bNodesKnown = nodesKnown(strStation, latest.pDisplay.get());
    if (bNodesKnown) {
        m_mapLatest[strStation] = latest;       // 20260904 ZJH 留一份"这个工位最近一条"，切工位回来时 onStationSelected 要用
    }

    if (counters.nTimeouts > nTimeoutsBefore) {
        m_pFooter->showHint(QStringLiteral("工位 %1 软触发超时（累计 %2）").arg(strStation).arg(counters.nTimeouts), 4000);
    }

    m_pRail->setStationState(strStation, counters, latest.bOk);
    // 20260904 ZJH 节点级明细只喂给"当前选中工位"：RailBar 只有一份 m_pNodes，推非当前工位的数据进去也白推
    // （下次真选中它时 onStationSelected 会重新播种），latest.pDisplay 判空防那种"只带计数不带显示包"的记录
    if (strStation == m_pRail->currentStation() && latest.pDisplay) {
        // 20260907 ZJH 终审 F1 纵深防御（第二道闸）：节流器那一侧已经在 replaceFlow 那一刻 dropStation 过
        // （main.cpp 的 setFlowChanged 接线），这里再核一次"这一条记录里的节点名，方案的新流程还认不认"。
        // 认不到就只更新计数、不喂 setNodes——RailBar 的合并模型见到陌生名字会新建一行灰"未跑"，那就是鬼影行。
        // 会走到这里的是「dropStation 之后、装配器重启之前，旧拓扑的工位线程又发布了一条记录」这条窄缝：
        // EditorWindow::applyTopology 是先 replaceFlow（触发 dropStation）后 fnApplyTopology（才 stopAll），
        // 中间这几百毫秒里旧线程仍在跑，第一道闸挡不住它之后新产生的记录。判断结果已在上面算好（bNodesKnown），
        // 这里直接复用，不重复遍历一次 latest.pDisplay->nodes
        if (bNodesKnown) m_pRail->setNodes(strStation, latest.pDisplay->nodes);
    }

    // 20260907 ZJH U1-a Task 4：判定块/检查项表/图像/底栏计数四个"这个工位当前长什么样"的展示，只对当前选中
    // 工位更新——非当前工位此刻没人看，往这四处推数据也白推（下次真选中它时 onStationSelected 会从 m_mapLatest/
    // m_mapCounter 重播）。这与旧版 updateStatusBar() 每条 onFlushed 都无条件重刷不同：旧版重刷是因为它每次都要
    // 重新问一遍"当前选中工位是谁"再查缓存，効果与本写法在稳态下完全等价（缓存内容不变，重算结果也不变），
    // 只是本写法省掉了非选中工位触发时的多余计算/重绘，报告里写了这处优化
    if (strStation != m_pRail->currentStation()) return;

    // 20260907 ZJH T5 终审 I4／Ruling 10：冻结＝「把这一帧看仔细」——右栏的本帧数据三件（判定块、检查项表、
    // 底栏件号与节拍）随图像一起冻住，不能在操作员盯着冻结画面研究细节时被下一条记录悄悄换掉；底栏的跨帧
    // 累计（OK/NG/丢帧）继续走，操作员仍需要看到"冻结期间流水线还在产多少件、丢了几帧"。理由同 HalconView
    // 终审 I3 与修复轮 I3：判定与实测值必须和屏幕上这张图同源，图像没换、右栏三件却换了就是同一类不同源缺陷。
    // HalconView::showRecord 内部自己在冻结时直接返回（不换底图，也不缓存这一条），本类不重复调用它，只处理
    // 「跨帧累计要不要继续」这一半
    if (m_pView->frozen()) {
        m_pFooter->setCumulative(counters.nPass, counters.nNotOk, counters.nDropped);
        return;
    }

    // 20260907 ZJH 件号：pFrame 为空（桥在途上限，或 bHasFrame=false 的超时记录）时按 Frame.h 的既有约定
    // "nPartNo==0 表示未知"处理，VerdictBlock 会把 0 渲染成「件号 —」，不是显示一个会被误读成"第 0 件"的数字
    const quint64 nPartNo = latest.pFrame ? latest.pFrame->nPartNo : 0;
    // 20260907 ZJH 判定块：bHasFrame 为假（超时，没有帧也没有判定）一律 Ng，不看 latest.bOk 里可能残留的值——
    // 控制端裁定：宁可保守报"不合格"，也不信任一条本就没跑完的记录里的判定字段
    // 20260907 ZJH T5 终审 m3（D10）：耗时改用端到端时延 nLatencyUs（=完成时刻-取帧时刻，SignalBridge.cpp 填），
    // 不再是 nTotalUs（节流器合帧/引擎内部耗时，与底栏"节拍"是同一个数——判定块与底栏该显示两件不同的事）
    m_pVerdict->setVerdict(latest.bHasFrame ? (latest.bOk ? VerdictBlock::Verdict::Ok : VerdictBlock::Verdict::Ng)
                                             : VerdictBlock::Verdict::Ng,
                            nPartNo, latest.nLatencyUs);
    m_pChecks->setItems(latest.pDisplay ? latest.pDisplay->items : QVector<abi::CheckItem>());
    m_pView->showRecord(latest);   // 20260904 ZJH 冻结时 HalconView 内部直接返回（终审 I3），本类不重复判断
    m_pFooter->setCounters(nPartNo, counters.nPass, counters.nNotOk, latest.nTotalUs, counters.nDropped);
    // 20260907 ZJH 评审修复轮 1 M7：顶栏运行态 chip 只在用户点「启动/停止」按钮时由 onToggleRun 主动刷新
    // （见该函数），装配器自己因故停止（比如某工位反复异常触发看门狗后自我停机）不会经过 onToggleRun 这条路径，
    // chip 会一直停留在「运行中」——这里趁每条记录到达时顺手用 m_fnIsRunning() 现问一次真实运行态，与显示
    // 同步。放在函数末尾（同 strStation 是否为当前选中工位一个判断域）而不是函数最开头：不需要每工位每条
    // 记录都问一次同一个全局状态，等真正要刷新界面这一刻问一次即可，语义上也更贴近"界面这一帧该显示什么"
    if (m_fnIsRunning) m_pTopBar->setRunning(m_fnIsRunning());
}

void RunWindow::onStationSelected(const QString& strStation) {
    // 20260907 ZJH 评审修复轮 1 I3：冻结中切工位——TopBar::freezeToggled 经本类 onFreezeToggled 转发给
    // HalconView::setFrozen（构造函数注释；T5 终审 D4 起不再是直连，但冻结方向的行为等价），视图冻结后只挡
    // "换底图"这一件事（HalconView::showRecord 内部实现），本类下面几行照样会把新
    // 工位的判定块/检查项表/底栏计数刷成新工位的数据，于是出现"A 工位的图配 B 工位的判定"——图像还停在冻结
    // 前那个工位最后一帧，其余四处却已经是新工位的实况，评审截图能看到这处不一致。修复恢复 S1-b Ruling 14
    // 的语义：窗口驱动按钮、按钮驱动视图——发现视图仍处于冻结态就先解冻，视图解冻后 showRecord 才会真正换底图，
    // 紧接着下面 it!=m_mapLatest.constEnd() 分支的 m_pView->showRecord(it.value()) 用的就是新工位缓存的最近一帧，
    // 图像与判定块/检查项表/底栏这一次能对上。TopBar::setFrozen 内部用 QSignalBlocker 挡住 setChecked
    // 触发的 freezeToggled 回环，只是把按钮外观掰回"未冻结"，不会绕一圈又调回 HalconView::setFrozen
    if (m_pView->frozen()) {
        m_pView->setFrozen(false);
        m_pTopBar->setFrozen(false);
    }
    // 20260904 ZJH RailBar::stationSelected：用户点了别的工位行，或 setStations() 选中第一项时触发（主线程直连）。
    // 切工位先回到"看这个工位全貌"的初始态：叠加、检查项表、参数页签都清掉节点级过滤
    m_pView->setNodeFilter(QString());
    m_pChecks->setNodeFilter(QString());
    m_pProps->showNode(strStation, QString());   // 空节点名 = 清空（PropertyPanel::showNode 注释原文）

    // 20260904 ZJH Ruling 10 播种（Ruling 11 改用显式入口）：选中工位后、第一条记录到达前，先把这个工位在
    // 方案里的完整节点链铺一遍灰色，操作员不用等流水线跑完一轮就能看到链条有几步、叫什么名字
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        QStringList lstNodeNames;
        lstNodeNames.reserve(pStation->flow.nodes.size());
        for (const vision::FlowNode& node : pStation->flow.nodes) lstNodeNames << node.strName;
        m_pRail->setNodeNames(strStation, lstNodeNames);
        // 20260907 ZJH U1-a Task 4：TopBar「工位」chip——与上面播种节点链同一处取 StationDef，顺手把触发模式
        // 亮出来。20260907 ZJH T5 终审 m1：原样透出 Station.h 的英文名对操作员不友好，改用 triggerModeText()
        // 转成中文再显示；Station.h/.cpp 本身的英文名不动（那是方案 JSON 的持久化字面量）。20260907 ZJH U1-b
        // Task 4：triggerModeText() 抽成 TriggerModeText.h 共用头后直接收 TriggerMode 本身，不用再先调
        // triggerModeName() 转一道
        m_pTopBar->setStation(strStation, triggerModeText(pStation->trigger));
    }

    // 20260904 ZJH 切过去不该是黑屏（简报原文）：这个工位如果之前已经产出过记录（哪怕当时没被选中，工位仍在
    // 后台跑），立刻用缓存的最近一条刷一次判定块/图像/检查项表/底栏计数，不等下一次节流器 tick。没缓存（这个
    // 工位自进程启动起从没发布过记录）时四处都退到各自的空/灰初始态，等第一条 onFlushed 自然补上
    if (m_mapLatest.contains(strStation)) {
        // 20260907 ZJH T5 终审 D4：原地展开的四步（图像/检查项表/节点回填/判定块+底栏）抽成 replayStationFromCache()，
        // 与 onFreezeToggled() 解冻时的追上逻辑共用同一份实现，见该方法声明处注释（RunWindow.h）与实现处注释
        replayStationFromCache(strStation);
    } else {
        // 20260904 ZJH 终审 C2：缓存未命中（这个工位自进程启动从没发布过记录——相机没起来、软触发还没来、
        // bLoop=false 的回放还没开始）时必须**显式清空**，不能让控件保持原样，否则操作员会把旧工位的画面
        // 当成新工位的实况读。视图的帧与显示包归 HalconView::clear()（内部 redraw() 会 ClearWindow 涂黑），
        // 检查项表给一份空表，判定块回到 None（灰底「--」，不是 Idle——这个工位是否在跑，本类无从单独得知，
        // "已停止"那句话只应由真正停机时的 onToggleRun 说出口，见该函数），底栏计数清零。窄栏节点链已由上面
        // 的 setNodeNames 播种成全灰，不用再动
        m_pView->clear();
        m_pChecks->setItems(QVector<abi::CheckItem>());
        m_pVerdict->setVerdict(VerdictBlock::Verdict::None, 0, 0);
        m_pFooter->setCounters(0, 0, 0, 0, 0);
    }
}

void RunWindow::replayStationFromCache(const QString& strStation) {
    // 20260907 ZJH T5 终审 D4：从 onStationSelected 原来的"缓存命中"分支原样抽出来，改为本方法与
    // onFreezeToggled() 解冻时共用；四步顺序不变：图像 → 检查项表 → 节点回填 → 判定块 + 底栏。
    // 20260904 ZJH Ruling 12（onStationSelected 调用场景下的顺序依据，原样保留）：切工位时上面已经先用
    // setNodeNames 播种过一次全灰的完整节点链——播种给出完整链条，这里的 setNodes 回填给出已知状态，两次
    // 调用缺一不可，顺序也有意义（必须先播种铺满整条链，再回填，回填只会覆盖 pDisplay->nodes 里真的报过的
    // 那些节点）。onFreezeToggled() 调用本方法时没有前置的播种步骤——RailBar 的工位/节点圆点从不受冻结影响
    // （onFlushed 里冻结判断插在 RailBar 更新之后才做，见该函数实现），这里的 setNodes 只是把已经是最新值的
    // 东西再镜像一遍，幂等、无害
    const auto it = m_mapLatest.constFind(strStation);
    if (it == m_mapLatest.constEnd()) return;   // 没有缓存：调用方各自决定要不要走别的分支（本方法只管有缓存的情况）
    m_pView->showRecord(it.value());
    m_pChecks->setItems(it->pDisplay ? it->pDisplay->items : QVector<abi::CheckItem>());
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：onFlushed 写缓存前已经过了 nodesKnown 这道闸，
    // 这里按道理应该总是 true。仍然原样再核一次——闸摆在"用缓存的这一刻"而不是只信任"写缓存那一刻检查过"，
    // 往后 m_mapLatest 的写入路径若有变化（或者被别的方法摆了一条进去），这里依旧兜得住，不依赖调用方记得
    // 同步维护这条不变量
    if (it->pDisplay && nodesKnown(strStation, it->pDisplay.get())) {
        m_pRail->setNodes(strStation, it->pDisplay->nodes);
    }
    const quint64 nPartNo = it->pFrame ? it->pFrame->nPartNo : 0;
    // 20260907 ZJH T5 终审 m3（D10）：判定块耗时同 onFlushed，改用端到端时延 nLatencyUs
    m_pVerdict->setVerdict(it->bHasFrame ? (it->bOk ? VerdictBlock::Verdict::Ok : VerdictBlock::Verdict::Ng)
                                          : VerdictBlock::Verdict::Ng,
                            nPartNo, it->nLatencyUs);
    const StationCounters c = m_mapCounter.value(strStation);
    m_pFooter->setCounters(nPartNo, c.nPass, c.nNotOk, it->nTotalUs, c.nDropped);
}

void RunWindow::onNodeSelected(const QString& strStation, const QString& strNode) {
    // 20260904 ZJH RailBar::nodeSelected：用户点了节点行；也可能在合并更新时因为原选中节点这一轮缺席而被
    // RailBar 自己清空选中态时触发，此时 strNode 是空串（RailBar.cpp 的防御性核对分支）。PropertyPanel::showNode
    // 对空节点名会正确显示"未选中节点"占位而不崩（同旧版属性抽屉的既有行为）。
    // 20260907 ZJH U1-a Task 4：不再像旧版那样强制 show()/raise() 把参数面板拉到最前——参数页签现在是
    // QTabWidget 的一个固定页，不会"弹出来"；是否切去看它由操作员自己点页签决定，这里只负责把内容准备好
    m_pView->setNodeFilter(strNode);
    m_pChecks->setNodeFilter(strNode);
    m_pProps->showNode(strStation, strNode);
}

void RunWindow::onToggleRun() {
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。没注入过启停回调时 TopBar 的启停按钮本该是隐藏的，走到这里
    // 只可能是编程错误（或将来有人改了可见性逻辑）；直接返回，绝不解引用空的 std::function（那是 std::bad_function_call）
    if (!m_fnStart || !m_fnStop || !m_fnIsRunning) return;
    // 20260904 ZJH 按「按下这一刻的真实运行态」决定做哪件事：现问 fnIsRunning() 而不是看按钮上写着什么字——
    // 按钮字样只是上一次刷新的结果，工位可能在这中间自己停了
    const bool bRunning = m_fnIsRunning();
    QString strErr;
    const bool bOk = bRunning ? m_fnStop(&strErr) : m_fnStart(&strErr);
    if (!bOk) {
        // 20260904 ZJH 失败必须弹框（同装配失败的既有处理）：产线软件里「按了没反应」是最坏的反馈，
        // 操作员会反复按。原因是回调写进 pErr 的那一句；万一回调返回假却没写原因，兜一句通用文案
        const QString strWhat = bRunning ? QStringLiteral("停止") : QStringLiteral("启动");
        QMessageBox::warning(this, QStringLiteral("Quartz"),
                             QStringLiteral("工位%1失败：%2").arg(strWhat, strErr.isEmpty() ? QStringLiteral("未知原因") : strErr));
        QZ_LOGW("RunWindow", QStringLiteral("工位%1失败：%2").arg(strWhat, strErr));
    } else {
        QZ_LOGI("RunWindow", bRunning ? QStringLiteral("用户停止工位") : QStringLiteral("用户启动工位"));
        // 20260905 ZJH S2-b 终审修复波（I2）：停止成功时清全部工位告警——CameraSupervisor 随 SolutionAssembler::
        // stopAll() 一起销毁（见该函数实现），停止之后不会再有任何一次 onCameraLinkChanged("已恢复") 回调，
        // RailBar 红底「!」和 tooltip 只能在这里主动撤，不然会在方案已经停止、相机根本没在跑的情况下永久残留，
        // 误导操作员以为还有工位在告警
        if (bRunning) {
            if (m_fnStats) {
                const vision::RuntimeStats stats = m_fnStats();
                m_mapCameraStations = stats.cameraStations;
            }
            for (auto it = m_mapCameraStations.constBegin(); it != m_mapCameraStations.constEnd(); ++it) {
                for (const QString& strStation : it.value()) m_pRail->setStationAlarm(strStation, QString());
            }
            // 20260907 ZJH 停止成功：判定块回到灰底「--」+ 小字「已停止」——这是本类唯一会调用 VerdictBlock::setIdle()
            // 的地方，其余场景（切工位没缓存、超时记录）用的都是 setVerdict(None/Ng, ...)，语义不同不能混用
            // （VerdictBlock.h 类头注释：None 是"跑着但答不出合格与否"，Idle 是"根本没在跑"）
            m_pVerdict->setIdle();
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
    // 20260904 ZJH 成功失败都要刷：成功时状态变了，失败时也要把 TopBar 拉回与真实状态一致（比如启动失败后
    // 装配器仍是「已停止」，字样必须还写着「启动」让用户能再试一次）
    m_pTopBar->setRunning(m_fnIsRunning());
    // 20260904 ZJH 停止之后记录不再到达，HalconView 会一直显示最后一帧——这是有意的（设计上「停了还能回看最后
    // 一张」比涂黑有用得多），所以这里**不**调 m_pView->clear()。TopBar 的运行态 chip 负责说清画面为什么不动了
}

void RunWindow::onFreezeToggled(bool bFrozen) {
    // 20260907 ZJH T5 终审 D4：原先 TopBar::freezeToggled 直连 HalconView::setFrozen，本类不经手；现在解冻这
    // 一刻需要追加"右栏三件 + 图像一起追上最新缓存记录"这一步，直连做不到，改成本类接管。
    // 冻结方向（bFrozen==true）：只做这一件事，与原直连行为等价——HalconView::showRecord 之后自己会在
    // m_bFrozen 为真时直接返回，不换底图；RunWindow::onFlushed 也已经在 D4 的改动里把本帧三件跟着冻住。
    // 解冻方向（bFrozen==false）：m_mapLatest 全程不受冻结影响（onFlushed 顶部无条件更新，早于冻结判断），
    // 操作员盯着冻结画面研究的这段时间里，工位可能已经又跑了好几条记录——若只翻标志位不追赶，图像要等下一条
    // onFlushed 到达（最长一个节流周期）才会真正换底图，中间会有一段"右栏是不是也该等"的暧昧状态。这里让
    // 图像和右栏用同一条缓存记录立即一起追上，不留哪怕一个节流周期的不同源窗口——与本文件其余"同源"类注释
    // （HalconView 终审 I3、onFlushed 的 D4 注释）是同一条道理，只是应用在"解冻"这个时间点上
    m_pView->setFrozen(bFrozen);
    if (!bFrozen) {
        replayStationFromCache(m_pRail->currentStation());
    }
}

void RunWindow::closeEvent(QCloseEvent* pEvent) {
    // 20260904 ZJH 关窗自动存（设计 §6.5）：只有脏了才存，没改过参数的方案不需要重写文件。S1-b 不引入「另存为」，
    // 存回**这份方案实际读进来的那个文件**（终审 C1）——原实现无条件写 Solution::defaultPath()，于是
    // `quartz.exe --solution recipes/产线A.json` 改完关窗，改动一个字都没进产线A.json（丢改动），
    // default.json 反而被整个换成产线A 的内容（覆盖另一份配方），一次操作两处静默损坏。
    // m_strSolutionPath 由 main.cpp 把它自己算出来的加载路径原样传进来；空串 = 内建缺省方案，此时目标是
    // defaultPath()，文件还不存在就顺手建出来（与原行为一致：内建缺省方案本来就该落到缺省路径上）。
    // 20260907 ZJH U1-a Task 4 附记：本任务把参数页签固定只读、ROI/训练链整体删除后，运行画面自身已经没有
    // 任何路径会再把 solution 改脏——这段检查在当前切片形同防御性剩余逻辑，为将来（U1-b 编辑器接回写入
    // 路径、或方案支持热加载）预留，不删；StationRunner 只读自己那份热更新后的快照，不会跟主线程一起碰同一个
    // Solution 对象，在 stopAll() 之前存仍然是安全的
    const QString strSavePath = m_strSolutionPath.isEmpty() ? vision::Solution::defaultPath() : m_strSolutionPath;
    if (m_solution.isDirty()) {
        QString strErr;
        if (!m_solution.save(strSavePath, &strErr)) {
            // 20260904 ZJH 存失败不阻止退出（设计 §6.5 明文）：产线软件不能因为一次存盘失败（磁盘满/网络盘断开/
            // 权限问题）就卡在关不掉的窗口上——弹框把原因摆出来，用户自己决定是不是要先处理好磁盘问题再重开
            QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("方案保存失败：%1").arg(strErr));
        } else {
            QZ_LOGI("RunWindow", QStringLiteral("关窗前已保存方案到 %1").arg(strSavePath));
        }
    }
    pEvent->accept();   // 20260904 ZJH 无论存没存、存没存成功，窗口都真正关闭——这里不是"是否允许关闭"的门禁
}

}
