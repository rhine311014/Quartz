#include "EditorWindow.h"

#include "EditorToolBar.h"
#include "FlowCanvas.h"
#include "HalconView.h"
#include "Logger.h"
// 20260909 ZJH U1-d Task 4：训练链/掩模-负区域会话/检视/ROI 收放整段迁到 NodeSetupController；本窗口构造它、
// 给它三个钩子（锁界面 / ROI 提交打到属性面板 / 写提示区），信号槽改连到它身上
#include "NodeSetupController.h"
#include "Paths.h"
#include "PreviewStrip.h"
#include "PreviewStripSetupView.h"
#include "PropertyPanel.h"
#include "Theme.h"
#include "ToolBox.h"
// 20260909 ZJH U1-d Task 3：原本这里 include "TriggerModeText.h"，唯一的使用点是旧 onTrialRunClicked 里
// 「%1模式下画面即实时，不需要试跑」那句提示。试跑改成本地执行、不再挑触发模式之后没有第二个使用点，一并删掉
// 20260909 ZJH U1-d Task 4：Overlay.h / QJsonDocument / QJsonObject / QFile / <algorithm> 一并删除——它们的
// 唯一使用点（检视叠加、读 .model.json、读区域文件、算候选图形半径）都随四条链搬去 NodeSetupController.cpp 了

#include <QCloseEvent>
#include <QMessageBox>
#include <QFileDialog>   // 20260908 ZJH 图像源「浏览…」：由用户在系统文件框里挑图片
#include <QFileInfo>
#include "PathExpand.h"  // 20260908 ZJH 文件框起始目录用当前 imageFile 展开 ${VAR} 后的所在目录
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>

namespace quartz::ui {

namespace {
// 20260909 ZJH U1-d Task 3：一个节点算不算"异常"，判据与 NodeItem::setBrief 的配色逐条对齐——
// status 非 Ok（Failed/ConfigError/Timeout…）或 status Ok 但自判 bOk 为假（判定节点判 NG），都算。
// 提示区的"有 M 个节点异常"必须和画布上"有 M 张卡片不是绿的"是同一个数，否则用户会去数第二遍
bool isNodeAbnormal(const vision::NodeBrief& brief) {
    return !(brief.status == abi::ToolStatus::Ok && brief.bOk);
}

// 20260909 ZJH U1-d Task 3：第一个异常节点的「名字：原因」。原因优先取引擎报告里的 strErr（那是算子自己写的
// 人话），算子没写就退回状态名；status 是 Ok 只是自判 NG 的（判定节点），说"判定不通过"。找不到异常节点返回空串。
// 为什么要两份数据对着找——bOk 只在 NodeBrief 里有，strErr 只在 RunReport 里有，两者按节点名对齐
QString firstAbnormalText(const vision::RunReport& report, const QVector<vision::NodeBrief>& vecNodes) {
    for (const vision::NodeBrief& brief : vecNodes) {
        if (!isNodeAbnormal(brief)) continue;                 // 绿的跳过，只找第一张不绿的卡片
        QString strWhy;
        for (const vision::NodeReport& node : report.nodes) {   // 按名字在报告里找同一个节点，取它的错误文本
            if (node.strName != brief.strNode) continue;
            strWhy = node.strErr;
            break;
        }
        if (strWhy.isEmpty()) {
            // 20260909 ZJH 算子没留错误文本：Ok 状态说明它跑通了、只是判定不合格；其余状态直接报英文状态名
            // （NotFound/BadInput/ConfigError/Failed/Timeout/Aborted），那几个词日志里到处都是，运维认得
            strWhy = brief.status == abi::ToolStatus::Ok ? QStringLiteral("判定不通过")
                                                         : QString::fromLatin1(abi::toolStatusName(brief.status));
        }
        return QStringLiteral("%1：%2").arg(brief.strNode, strWhy);
    }
    return QString();
}

// 20260909 ZJH U1-d Task 3：一次成功的本地运行在提示区该说的那句话。两种措辞，分野在"跑没跑完整条"：
// ① 整条试跑（strLocalNode 空）才敢写 OK/NG——那是工位判定口径（DisplayPack::bOk 的三道闸门）；
// ② 「运行到此」截断了流程，判定节点很可能压根没跑到，此时 pDisplay->bOk 会退化成"合格"（三道闸门里
//    「有判定节点就看它」那一条因为列表为空而恒真）。拿这个值去写 OK 是对用户撒谎——他会以为这条流程
//    判合格了，其实只是判定还没轮到。所以截断的那一路一律只报事实：跑到哪、跑了几个、有没有异常节点
// 20260909 ZJH 修复轮 1（C1 附带）：bOfferUnfreeze 决定要不要带上那句「点「冻结」取消可回到实时」。
// ROI 编辑 / 区域会话 / 检视期间冻结键已经被 enterRoiUi 经 setFreezeEnabled(false) **禁用**了，还去教用户
// "点冻结取消"是一句他照做不了的指令——那种情形下改由调用方补一句"编辑期预览不刷新，画布已上色"
QString localRunHint(const quartz::ui::LocalRunResult& result, const QString& strLocalNode,
                     const QVector<vision::NodeBrief>& vecNodes, bool bOfferUnfreeze) {
    int nAbnormal = 0;                                       // 非绿节点数，与画布配色同一个判据
    for (const vision::NodeBrief& brief : vecNodes) {
        if (isNodeAbnormal(brief)) ++nAbnormal;
    }
    const QString strMs = QStringLiteral("%1 ms").arg(result.nTotalUs / 1000.0, 0, 'f', 1);   // 与卡片体内第二行同格式
    const QString strBad = firstAbnormalText(result.report, vecNodes);
    // 20260909 ZJH 数字先转成字符串，下面一律走 QString::arg 的**多参数**重载：单参数连调（.arg(a).arg(b)）是
    // 逐次替换，若前一个参数的内容里恰好含有 "%2" 这样的串（节点名是用户起的，做得到），后一次 arg 就会替换
    // 进那段内容里去。多参数重载一次性替换全部占位符，没有这个洞
    const QString strCount = QString::number(vecNodes.size());
    // 20260909 ZJH 「点『冻结』取消可回到实时」两条措辞共用：本地结果态下冻结键的语义就是这个，
    // 不说的话用户会以为画面卡死了（连续模式下画面确实不再动）。冻结键此刻被禁用时（编辑态）不说这句
    const QString strTail = bOfferUnfreeze ? QStringLiteral("；点「冻结」取消可回到实时") : QString();
    if (!strLocalNode.isEmpty()) {
        QString strText = nAbnormal == 0
            ? QStringLiteral("已跑到「%1」：%2 个节点，全部正常，%3").arg(strLocalNode, strCount, strMs)
            : QStringLiteral("已跑到「%1」：%2 个节点，有 %3 个节点异常，%4").arg(strLocalNode, strCount, QString::number(nAbnormal), strMs);
        if (!strBad.isEmpty()) strText += QStringLiteral("（%1）").arg(strBad);
        return strText + strTail;
    }
    const bool bPassed = result.view.pDisplay && result.view.pDisplay->bOk;   // 整条跑完才认这个工位判定口径
    QString strText = QStringLiteral("试跑完成：%1，%2 个节点，%3")
                          .arg(bPassed ? QStringLiteral("OK") : QStringLiteral("NG"), strCount, strMs);
    if (!bPassed && !strBad.isEmpty()) strText += QStringLiteral("（%1）").arg(strBad);
    return strText + strTail;
}
}

EditorWindow::EditorWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
                            const QString& strSolutionPath, QWidget* pParent)
    : QMainWindow(pParent), m_solution(solution), m_registry(registry), m_strSolutionPath(strSolutionPath) {
    setWindowTitle(QStringLiteral("Quartz 编辑器 · %1").arg(m_solution.strName));
    resize(1500, 900);
    // 20260907 ZJH 关闭 = 隐藏（简报 Step 6）：main.cpp 把本窗口当单例持有，用户每次点「编辑流程」都回到
    // 同一个对象。WA_DeleteOnClose 本来就默认为假，这里显式写出来是为了让"关窗不会析构本对象"成为一条
    // 读代码时看得见的约定——closeEvent 里丢弃草稿后重载、保存方案那些收尾动作全都建立在"对象还活着"之上
    setAttribute(Qt::WA_DeleteOnClose, false);

    // ============================================================================
    // E1 版面（简报 Step 1）：顶栏 EditorToolBar（固定高 44，与运行画面 TopBar 同高）+
    // 水平分割器{ ToolBox | 竖向分割器{ FlowCanvas | PreviewStrip } | PropertyPanel }。
    // 与 RunWindow 一样用"中央部件 + QVBoxLayout"而不是 QMainWindow::setMenuWidget()：两个窗口的顶栏
    // 摆法保持同一种，将来调高度/间距只需看一处；menuWidget 还会被 QMainWindow 当菜单区特殊对待
    // （与 dock / 工具条区互相影响），这里不需要那些行为
    // ============================================================================

    m_pToolBar = new EditorToolBar(this);
    m_pToolBar->setFixedHeight(44);   // 20260907 ZJH 同 RunWindow：控件自己不设高度，固定高由窗口按版面表钉死

    m_pToolBox = new ToolBox(this);
    m_pToolBox->setMinimumWidth(160);   // 20260907 ZJH 简报硬指标：工具箱最小 160（再窄类别名 + 中文工具名就要截断）

    m_pCanvas  = new FlowCanvas(this);
    m_pPreview = new PreviewStrip(this);
    // 20260907 ZJH 属性面板**不调** setReadOnly(true)：PropertyPanel 缺省即可编辑（见其头文件 m_bReadOnly 处
    // 注释"缺省可编辑…只读是显式选择"）。运行画面那一份是只读的，编辑器这一份是唯一能改配方的地方
    m_pProps = new PropertyPanel(m_solution, m_registry, this);

    m_pMidSplit = new QSplitter(Qt::Vertical, this);
    m_pMidSplit->addWidget(m_pCanvas);
    m_pMidSplit->addWidget(m_pPreview);
    m_pMidSplit->setSizes({520, 220});      // 简报硬指标：画布 520 / 预览 220
    m_pMidSplit->setStretchFactor(0, 1);     // 窗口拉高时多出来的高度全给画布——预览条是"看一眼"的辅助区，节点越多越需要画布
    m_pMidSplit->setStretchFactor(1, 0);
    // 20260908 ZJH 用户实测：拖预览分割条，画面留一排「预览/冻结」重影 + 白块。根因是预览条里嵌的是原生 HALCON
    // 窗口（HalconView 设了 WA_PaintOnScreen，不进 Qt 合成栈），而 QSplitter 默认"拖动即时重排"（opaque），拖动
    // 途中原生窗口与它上沿那条标题被反复搬位却擦不干净。关掉即时重排：拖动时只画一条橡皮筋，松手才真正重排+重绘，
    // 原生窗口就不会在拖动途中留下轨迹。横向主分割条同理（它也会改变中列里那个原生视图的宽度），一并关
    // 20260907 ZJH 简报硬指标：画布不可被拖到 0 高。分割器默认允许把任意一块拖没，画布一旦拖没，两侧内容
    // 顶到一起就再没有可抓的边界能把它拉回来（同 RunWindow 对图像区 setCollapsible(1,false) 的既有理由）。
    // 预览条保持可折叠：它折没了还能从画布那一侧的手柄拖回来，而且"暂时不想看预览"是合理诉求
    m_pMidSplit->setCollapsible(0, false);
    m_pMidSplit->setCollapsible(1, false);   // 20260908 ZJH 预览条同样不许折叠到 0 高：里面是原生 HALCON 窗口，0 高既没意义又给 SetWindowExtents 喂非法尺寸（用户实测 #5154），与 RunWindow 图像区 setCollapsible(1,false) 同款

    auto* pMainSplit = new QSplitter(Qt::Horizontal, this);
    pMainSplit->addWidget(m_pToolBox);
    pMainSplit->addWidget(m_pMidSplit);
    pMainSplit->addWidget(m_pProps);
    // 20260907 ZJH 三份合计 200+940+360 = 1500，与上面 resize(1500,900) 的宽度严丝合缝——不留超出量让分割器
    // 自己去压缩某一栏（RunWindow 评审修复轮 1 M1 就是被这个坑住的：合计超过窗口宽，右栏被压到放不下内容）
    pMainSplit->setSizes({200, 940, 360});
    pMainSplit->setStretchFactor(0, 0);   // 工具箱：内容驱动宽度，窗口变宽不该跟着变
    pMainSplit->setStretchFactor(1, 1);   // 中列：唯一"越大越有用"的区域，吃掉全部增减
    pMainSplit->setStretchFactor(2, 0);   // 属性面板：同工具箱
    m_pMidSplit->setOpaqueResize(false);   // 20260908 ZJH 见上：原生 HALCON 窗口 + 即时重排 = 拖动残留
    pMainSplit->setOpaqueResize(false);
    pMainSplit->setCollapsible(1, false);

    auto* pCentral = new QWidget(this);
    auto* pMainLayout = new QVBoxLayout(pCentral);
    pMainLayout->setContentsMargins(0, 0, 0, 0);
    pMainLayout->setSpacing(0);
    pMainLayout->addWidget(m_pToolBar, 0);
    pMainLayout->addWidget(pMainSplit, 1);
    setCentralWidget(pCentral);

    // 20260907 ZJH 画布认草稿模型：setModel 内部会 rebuildScene() 一次（此刻模型还是空的，画个空场景），
    // 真正的内容要等下面 setStations 触发的第一次 loadStation
    m_pCanvas->setModel(&m_model);

    // 20260907 ZJH 评审修复轮 1（M3）：把方案名填进工具栏的 chip。Task 4 摆出了这颗 chip 却没有 setter，
    // 于是它一直显示占位的「方案 —」；窗口标题虽然也带方案名，但顶栏一眼扫过去看到的是 chip
    m_pToolBar->setSolutionName(m_solution.strName);

    // ============================================================================
    // 连接：全部排在下面 setStations() 之前——setStations 对非空工位表会同步补发一次 stationChanged(首项)，
    // 那一条要能被 onStationChanged 接住，窗口才算从"刚构造完"就处在正确的初始态（同 RunWindow 构造函数
    // 里对 RailBar::setStations 的既有处理）
    // ============================================================================
    connect(m_pToolBar, &EditorToolBar::stationChanged,  this, &EditorWindow::onStationChanged);
    connect(m_pToolBar, &EditorToolBar::applyClicked,    this, &EditorWindow::onApplyClicked);
    connect(m_pToolBar, &EditorToolBar::trialRunClicked, this, &EditorWindow::onTrialRunClicked);
    connect(m_pToolBar, &EditorToolBar::saveClicked,     this, &EditorWindow::onSaveClicked);
    // 20260907 ZJH 主题：工具栏只喊"有人点了"，本类才是认识 Theme 单例的那一层（同 RunWindow 对 TopBar 的既有接法）
    connect(m_pToolBar, &EditorToolBar::themeClicked, &Theme::instance(), &Theme::toggle);

    // 20260907 ZJH 画布三条信号：任何写模型的动作之后重算「应用到运行」的高亮；被拒的动作（成环/重名/
    // 锁定期）原样摆进提示区；单选变化转给属性面板与预览
    // 20260907 ZJH 修复轮 1（I5）：高亮取「草稿脏 || 运行待重建」两个事实的或，不再只看 dirty()
    connect(m_pCanvas, &FlowCanvas::modelChanged, this, [this] { refreshApplyPending(); });
    connect(m_pCanvas, &FlowCanvas::rejected,     this, [this](const QString& strReason) { m_pToolBar->setHint(strReason, true); });
    connect(m_pCanvas, &FlowCanvas::nodeSelected, this, &EditorWindow::onNodeSelected);
    // 20260909 ZJH U1-d Task 3：第四条——卡片 ▶ / 右键「运行到此」。它与前三条不同，不写模型也不改选中，
    // 只是请本窗口派一次本地运行
    connect(m_pCanvas, &FlowCanvas::runToNodeRequested, this, &EditorWindow::onRunToNode);

    // 20260909 ZJH U1-d Task 3：本地执行器。父对象给 this，随窗口析构（它的析构会 requestStop + quit + wait
    // 等工作线程收尾）。finished 是队列连接投回主线程的，槽里可以放心碰部件
    m_pLocalRunner = new LocalFlowRunner(m_registry, this);
    connect(m_pLocalRunner, &LocalFlowRunner::finished, this, &EditorWindow::onLocalRunFinished);

    // 20260909 ZJH U1-d Task 4：节点设置控制器。视图适配器与控制器都挂在 this 底下，随窗口析构；控制器
    // 必须建在下面 setStations() 之前——那一句会同步补发 stationChanged(首项) → onStationChanged → loadStation，
    // 而 loadStation 里要调 m_pSetup->setTarget()，控制器那时必须已经存在
    m_pSetupView = new PreviewStripSetupView(m_pPreview, this);
    m_pSetup     = new NodeSetupController(m_solution, m_registry, *m_pSetupView, this);
    m_pSetup->setHooks(
        // 锁/解本窗口的界面：原 enterRoiUi/finishRoiUi 里对画布选中、工位下拉、中列分割条的那几行
        [this](bool bLock) { lockEditorUiForSetup(bLock); },
        // ROI 提交：仍旧只有 PropertyPanel::applyRoi 这一条路（设计 §6.2），控制器把发起时钉住的工位/节点
        // 一并交回来，本窗口据此决定要不要先把面板与预览指回去（终审 C3(a)，逐字保留在下面的实现里）
        [this](const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
            // 20260904 ZJH C3(b) 的画布选中锁生效时这两个名字与面板当前节点本来就相同，这一支是给"将来有别的
            // 代码路径改动了选中态"留的兜底，走到就记一条 Warn（正常操作不会出现）
            if (m_pProps->station() != strStation || m_pProps->node() != strNode) {
                QZ_LOGW("EditorWindow", QStringLiteral("ROI 提交目标与面板当前节点不一致，按发起时的 %1/%2 提交").arg(strStation, strNode));
                m_pProps->showNode(strStation, strNode);
                // 20260907 ZJH 修复轮 1（M4）：预览的叠加过滤也要一起指回去。只把面板掰回来、预览还停在别的节点上，
                // 用户会看着另一个节点的图元去核对刚画好的这个框——比两处都不对还难发现
                m_strPreviewNode = strNode;
            }
            m_pProps->applyRoi(strKey, roi);
        },
        // 提示区：控制器四条链里的每一句人话都从这里出去
        [this](const QString& strText, bool bError) { m_pToolBar->setHint(strText, bError); });
    // 20260909 ZJH 修复轮 1（I2）：控制器九处 QMessageBox 的父窗口。取值器每次现问"本窗口此刻可不可见"——
    // 可见就拿本窗口当父（弹框摆在编辑器上方、跟着它所在的那块屏、任务栏不多一项）；正在隐去时退回
    // nullptr 让它作为顶层窗口摆到最前面，否则弹框会跟着一起被藏起来、用户看不见却又被模态挡住
    // （与 EditorWindow::noticeRebuildPending 里 `isVisible() ? this : nullptr` 的既有口径逐字一致）
    m_pSetup->setParentWidgetFn([this]() -> QWidget* { return isVisible() ? this : nullptr; });
    connect(m_pSetup, &NodeSetupController::sessionStateChanged, this, &EditorWindow::onSetupSessionStateChanged);
    // 20260909 ZJH 控制器改过方案里的参数（训练两连击 / 区域会话完成）后要刷新面板——PropertyModel 不会自己
    // 感知外部对 Solution 的改动，这一条接的就是原来那两处 m_pProps->refresh()
    connect(m_pSetup, &NodeSetupController::paramsChanged, m_pProps, &PropertyPanel::refresh);

    // 20260907 ZJH 属性面板三条信号：ROI 在图编辑、Button 参数（训练）、参数提交转发
    connect(m_pProps, &PropertyPanel::roiEditRequested, m_pSetup, &NodeSetupController::onRoiEditRequested);
    connect(m_pProps, &PropertyPanel::buttonPressed,    this, &EditorWindow::onPropButton);
    // 20260907 ZJH 简报 Step 6：面板只知道"哪个键提交了"，工位/节点要由本类补上——补的是面板此刻的
    // station()/node()，那正是刚被改的那个节点（提交是同步发生的，中间没有机会切换选中）
    connect(m_pProps, &PropertyPanel::paramCommitted, this, [this](const QString& strKey) {
        emit paramCommitted(m_pProps->station(), m_pProps->node(), strKey);
    });

    // 20260907 ZJH 预览条三条信号：确定/取消按钮只负责把动作转成 endRoiEdit，真正的界面收尾统一由本类在
    // roiEdited / roiEditCancelled 两个槽里做（同 S1-b 的既有分工——按钮不自己收拾界面，否则"确定"与
    // "HALCON 自己把编辑结束掉"两条路径会各留一套收尾逻辑，迟早改歪一边）
    connect(m_pPreview, &PreviewStrip::roiAccept, this, [this] { m_pPreview->view()->endRoiEdit(true); });
    connect(m_pPreview, &PreviewStrip::roiCancel, this, [this] { m_pPreview->view()->endRoiEdit(false); });
    connect(m_pPreview, &PreviewStrip::freezeToggled, this, &EditorWindow::onFreezeToggled);

    connect(m_pPreview->view(), &HalconView::roiEdited,        m_pSetup, &NodeSetupController::onRoiEdited);
    connect(m_pPreview->view(), &HalconView::roiEditCancelled, m_pSetup, &NodeSetupController::onRoiEditCancelled);

    // 20260907 ZJH SM Task 8：区域编辑条六个动作按钮——掩模/负区域编辑会话（onPropButton 的 editMask/editClutter
    // 分支进入）由这六个槽驱动 m_session + HalconView 的交互式绘制，会话未激活时六个槽各自顶部短路
    connect(m_pPreview, &PreviewStrip::regionNewShape, m_pSetup, &NodeSetupController::onRegionNewShape);
    connect(m_pPreview, &PreviewStrip::regionAdd,       m_pSetup, &NodeSetupController::onRegionAdd);
    connect(m_pPreview, &PreviewStrip::regionUndo,      m_pSetup, &NodeSetupController::onRegionUndo);
    connect(m_pPreview, &PreviewStrip::regionClear,     m_pSetup, &NodeSetupController::onRegionClear);
    connect(m_pPreview, &PreviewStrip::regionFinish,    m_pSetup, &NodeSetupController::onRegionFinish);
    connect(m_pPreview, &PreviewStrip::regionCancel,    m_pSetup, &NodeSetupController::onRegionCancel);

    // 20260907 ZJH 工位表只装本地执行的工位（strExecutor=="local"）：从机工位不在本机跑，编辑它的拓扑之后
    // 本机既无法应用也无法试跑（同 RunWindow 给 RailBar 喂工位表的既有口径）。空方案时表为空，
    // EditorToolBar::setStations 内部处理成"下拉留空、不发 stationChanged"，m_strStation 就一直是空串
    QStringList lstStations;
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strExecutor == QStringLiteral("local")) lstStations << station.strName;
    }
    m_pToolBar->setStations(lstStations);
}

void EditorWindow::setApplyTopology(ApplyTopologyFn fn) {
    // 20260907 ZJH std::move 而不是拷贝：闭包可能捕获了装配器的引用，拷一份没有意义（同 RunWindow::setRunControl）
    m_fnApplyTopology = std::move(fn);
}

abi::FramePtr EditorWindow::previewFrame() const {
    // 20260909 ZJH U1-d Task 3：预览条当前显示的那一帧（可空）。转调 HalconView::currentFrame() 而不是自己
    // 另存一份——多存一份就多一处会和视图分叉的地方（冻结、清空、ROI 静态图都会改视图那一份）
    return m_pPreview->view()->currentFrame();
}

void EditorWindow::openStation(const QString& strStation, const QString& strNode) {
    // 20260907 ZJH 终审 I1：与 closeEvent 首句同款闸，理由也同。ROI 编辑期被从运行画面重新打开时，下面
    // loadStation 会解冻、清预览并 redraw，而 HalconView::clear() 不 detach drawing object——界面会停在
    // 「手柄看不见、下拉打不开、画布点不动」的半残状态。先按"取消"收掉，onRoiEditCancelled 会把界面
    // （画布锁、冻结、按钮、分割器份额）全部复原。放在函数最前面：下面每一条 return 分支都可能顺带 show()
    // 把窗口摆到用户面前，任何一条走出去时都不该留着一把没解开的选中锁
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
    // 20260907 ZJH 修复轮 1（M2）：只有本机执行的工位才在工具栏的工位表里，也才谈得上"应用到运行"与"试跑"。
    // 运行画面把一个从机工位（strExecutor=="slave:xxx"）传进来时不能硬载——载了下拉对不上、应用与试跑
    // 全都会失败，用户看到的是一连串没头没尾的报错。当场说清楚，窗口照常显示（他按了「编辑流程」）
    // 20260907 ZJH 终审 I1 追加空工位名短路：运行画面还没选中任何工位时传进来的是空串，它当然不 local，
    // 原判据会弹一句主语是空串的「工位「」不在本机执行」。空串不是"从机工位"，只是"没指定"，不该报错
    if (!strStation.isEmpty() && !isLocalStation(strStation)) {
        m_pToolBar->setHint(QStringLiteral("工位 %1 不在本机执行，无法编辑").arg(strStation), true);
        show();
        raise();
        activateWindow();
        return;
    }
    // 20260907 ZJH 终审 I1：空工位名只把窗口摆出来，保持它当前载着的工位不动——用户按「编辑流程」的意图是
    // "打开编辑器"，没有指定要编哪个工位，下面那些 loadStation/selectNode 都无从谈起
    if (strStation.isEmpty()) {
        show();
        raise();
        activateWindow();
        return;
    }
    const bool bSameStation = (strStation == m_strStation);
    // 20260907 ZJH 换工位且草稿还脏：不能不打招呼就重载——那等于把用户没应用的改动静默丢掉。走与工具栏
    // 切换完全相同的三选一；用户取消（或应用失败）就留在原工位，窗口照样显示出来——他本来就是要回编辑器。
    // 20260907 ZJH 修复轮 1（M1）：m_strStation 为空（还没载过任何工位，比如空方案下第一次打开）时不问——
    // 此刻 m_model 还是默认构造的空模型，它的 dirty() 恒为真（同 onStationChanged 里那一支的理由），
    // 不加这个条件会弹出一句主语是空串的「工位「」有未应用的拓扑改动」
    if (!bSameStation && !m_strStation.isEmpty() && m_model.dirty()) {
        const DraftChoice choice = askDraft();
        // 20260907 ZJH 应用失败（校验不过 / 运行重建失败）与取消同样处理：失败原因已经由 applyTopology
        // 弹过框、写过提示区，这里不再叠一层提示
        if (choice == DraftChoice::Cancel || (choice == DraftChoice::Apply && !applyTopology())) {
            show();
            raise();
            activateWindow();
            return;
        }
    }
    // 20260907 ZJH "同一个工位 + 草稿还脏"是唯一不重载的情形：用户点「编辑流程」是想回来接着改，不是想从头
    // 来过。其余情形（换工位、或本工位草稿干净）都重载一次，把方案里可能被别处改过的内容一并读进来
    if (!bSameStation || !m_model.dirty()) {
        // 20260907 ZJH 修复轮 1（I3）：原来这里经一层私有壳去 findChild<QComboBox*> 自己掰下拉，现在直调
        // 正式接口（它内部用 QSignalBlocker 挡住 stationChanged，不会把这次程序化定位当成用户切换）
        m_pToolBar->setCurrentStation(strStation);
        loadStation(strStation);
    }
    // 20260907 ZJH 带节点打开：先把属性面板与预览指过去（未应用的节点由 showNodeIfApplied 给提示），
    // 再让画布把对应卡片选中。修复轮 1（I3）之前只做了前半句，画布上没有任何卡片高亮，右栏说的是一个
    // 节点、画面上却看不出是哪个，两处对不上。
    // 20260907 ZJH 终审 m（注释订正）：这段原文说"『画布上找不到』恰好等价于『它还没应用到画布上』，
    // showNodeIfApplied 那一支本来也没显示任何东西，两者不会打架"——这句只对一半。两者判据不同：
    // showNodeIfApplied 查的是**方案**（m_solution 的 flow），selectNode 查的是**草稿**（画布上的卡片）。
    // 「节点还在方案里、但用户在草稿里已经把它删了、还没应用」这一种，方案查得到 ⇒ 面板正常显示它的参数，
    // 画布查不到 ⇒ 选中被清空。实际行为就是：右栏显示着一个画布上已经没有卡片的节点，直到用户应用为止。
    // 这不是缺陷（面板显示的确实是当前正在运行的那份参数，改它走的也是既有热更新链），但它与原注释所说的
    // "不会打架"不是一回事，如实记在这里，免得下一个读代码的人按旧措辞去推断
    if (!strNode.isEmpty()) {
        showNodeIfApplied(strNode);
        m_pCanvas->selectNode(strNode);
    }
    show();
    raise();
    activateWindow();
}

bool EditorWindow::isLocalStation(const QString& strStation) const {
    // 20260907 ZJH 与构造函数里喂给 setStations 的那份表同一个判据（strExecutor=="local"），不另存一份
    // 副本——方案在运行期理论上可以被换（S3/S4 的从机接管），现问一次永远不会过期
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strName == strStation) return station.strExecutor == QStringLiteral("local");
    }
    return false;   // 方案里根本没有这个工位：同样不可编辑
}

void EditorWindow::leaveLocalResult() {
    // 20260909 ZJH 修复轮 1（I3）：退出本地结果态的唯一出口（理由见头文件声明处）。两件事必须一起做——
    // ① 清标志，让 onFlushed 重新放行；② clearBriefs，因为标志清掉之后到"下一条实时记录真的到达"之间有一段
    // 空窗期（软触发工位可能好几分钟），画布上挂着的还是本地那次的配色，它会在这段时间里冒充实时结论。
    // ③ ++Epoch（修复轮 1 I2）：正在路上的那次本地运行到此作废——用户既然按了"回实时"，就不该在两秒后被
    // 一次早就发出去的试跑结果重新拽回本地结果态。
    // 本函数**不碰冻结**：三个调用点对冻结的处理各不相同（用户按冻结键的那一路，按钮已经自己弹起来了；
    // unfreezeAfterRoi 那一路紧接着自己解冻；loadStation 那一路后面统一 setFrozen(false)+清预览），
    // 在这里再解一次会跟调用点的处理打架
    m_bLocalResult = false;
    ++m_nLocalEpoch;
    m_pCanvas->clearBriefs();
}

void EditorWindow::loadStation(const QString& strStation) {
    // 20260907 ZJH 修复轮 1（I5）：真的换工位（不是同工位重载）之前，若上一个工位还欠一次运行重建，先说
    // 一句再把标志清掉——它说的是"那个工位的运行没跟上"，新工位的按钮态不该继承它。同工位重载（关窗
    // 丢弃、openStation 回到本工位）不动标志：那一份重建仍然欠着，按钮该继续亮
    if (m_bRebuildPending && strStation != m_strStation) noticeRebuildPending(true);
    m_strStation = strStation;
    m_strPreviewNode.clear();   // 新工位没有"当前节点"可言，预览先回到"全部节点叠加"
    // 20260909 ZJH U1-d Task 3：本地结果态一并清掉。画布上那份配色与预览里那一帧都是**上一个工位**（或本工位
    // 上一份拓扑）本地跑出来的，换工位之后一个字都不算数；不清的话 onFlushed 会因为 m_bLocalResult 为真而
    // 整条早退，新工位的实时记录永远画不上去，画布会一直停在灰色未跑态。下面 setFrozen(false) 顺带把预览
    // 从"看本地结果"的冻结态解开——那两件事本来就是同一个态的两半
    // 20260909 ZJH 修复轮 1（I3）：改走统一出口（顺带 ++Epoch 作废在途的那次本地运行——换了工位之后它的
    // 结果属于上一个工位，绝不能画到新画布上）。它内部的 clearBriefs 与下面那句重复，但 clearBrief 自带
    // 增量守卫（值没变直接走人），重复一次是 no-op，为此把出口拆成两个版本反而更容易漏
    leaveLocalResult();

    const vision::StationDef* pDef = m_solution.station(strStation);
    if (pDef) {
        m_model.load(pDef->flow, m_registry);
    } else {
        // 20260907 ZJH 工位不存在（空方案 / 名字打错 / 从机工位）：载一份空流程，而不是把上一个工位的草稿
        // 留在画布上——留着就会出现"标题说工位B、画布画的是工位A"这种界面撒谎，是最难查的一类缺陷
        m_model.load(vision::Flow(), m_registry);
    }
    m_pCanvas->rebuildScene();
    m_pCanvas->clearBriefs();     // 上一个工位的 OK/NG 配色一律作废，等本工位第一条记录到达再上色
    m_pProps->showNode(strStation, QString());
    // 20260909 ZJH U1-d Task 4：控制器的作用目标跟着面板走。换工位时若还有图上编辑在跑，setTarget 内部会
    // 先 cancelAll 收干净——会话钉着的是**上一个**工位的节点，留着它跨工位继续跑，收尾时会把区域写进一个
    // 界面上早已看不见的节点
    m_pSetup->setTarget(strStation, QString());

    // 20260907 ZJH 预览条清空，三步顺序有讲究：① 先解冻——HalconView::showRecord 冻结时第一句就 return，
    // 不解冻的话下面两步都写不进去，画面会一直停在上一个工位那一帧（同 Ruling 14「切工位解冻」的理由：
    // 冻结是为了"把这一帧看仔细"，工位都换了，那一帧已经没有意义）；② showRecord(空记录, 空节点) 复位
    // 标题、检查项摘要与节点过滤；③ view()->clear() 才是真正丢掉帧与显示包并涂黑（终审 C2 的那一套，
    // 顺带把那一块相机池块还给池子）
    m_pPreview->setFrozen(false);
    m_pPreview->showRecord(RecordView(), QString());
    m_pPreview->view()->clear();

    refreshApplyPending();   // 20260907 ZJH 修复轮 1（I5）：不只看 dirty()，同工位重载时 m_bRebuildPending 仍可能为真
}

void EditorWindow::onStationChanged(const QString& strStation) {
    if (strStation.isEmpty()) return;                // 下拉清空重建时的空串，不当一次切换
    if (strStation == m_strStation) return;          // 已经在这个工位（含 setCurrentStation 之后可能的回声），无事可做
    if (m_strStation.isEmpty()) {
        // 20260907 ZJH 构造函数里 setStations 补发的第一条：此刻还没有任何草稿，m_model 仍是默认构造出来的
        // 空模型——它的 dirty() 比的是"空流程的 toJson()"与"空 QJsonObject 基线"，恒为真。若不在这里短路，
        // 窗口一构造就会弹一次"有未应用的拓扑改动"，而那显然是假的
        loadStation(strStation);
        return;
    }
    // 20260907 ZJH ROI 编辑期拒绝换工位：下拉此刻本已被 enterRoiUi 经 EditorToolBar::setStationEnabled 禁用，
    // 走不到这里。这一支保留作兜底——stationChanged 是公开信号，将来别的代码路径也可能驱动它；真换了工位，
    // 画布与面板都会重载，正在编辑的那个 ROI 就提交无门了
    if (m_pPreview->view()->roiEditing()) {
        m_pToolBar->setCurrentStation(m_strStation);
        m_pToolBar->setHint(QStringLiteral("正在图上编辑 ROI：请先点「确定」或「取消」，再切换工位"), true);
        return;
    }
    if (m_model.dirty()) {
        const DraftChoice choice = askDraft();
        if (choice == DraftChoice::Cancel) {
            m_pToolBar->setCurrentStation(m_strStation);   // 取消：把下拉退回原工位，界面不能停在一个没真正切过去的选项上
            return;
        }
        if (choice == DraftChoice::Apply && !applyTopology()) {
            m_pToolBar->setCurrentStation(m_strStation);   // 应用失败也留在原工位：草稿还在，用户可以改完再切
            return;
        }
    }
    loadStation(strStation);
}

EditorWindow::DraftChoice EditorWindow::askDraft() {
    // 20260907 ZJH 三键而不是"是/否"：这里有三种真实意图（提交上去、扔掉重来、我还没改完），两键会逼用户
    // 把"取消"当成"丢弃"用。默认键给「应用」（最常见也最无损），Esc 给「取消」（误触的安全出口），
    // 「丢弃」挂 DestructiveRole——它是唯一会真的弄丢用户工作的选项，交给样式把它摆在该在的位置
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Quartz"));
    box.setIcon(QMessageBox::Question);
    box.setText(QStringLiteral("工位「%1」有未应用的拓扑改动。").arg(m_strStation));
    box.setInformativeText(QStringLiteral("应用 = 提交到运行；丢弃 = 退回已应用的那一份；取消 = 留在这里继续改。"));
    QPushButton* pApply   = box.addButton(QStringLiteral("应用"), QMessageBox::AcceptRole);
    QPushButton* pDiscard = box.addButton(QStringLiteral("丢弃"), QMessageBox::DestructiveRole);
    QPushButton* pCancel  = box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(pApply);
    box.setEscapeButton(pCancel);
    box.exec();
    if (box.clickedButton() == pApply)   return DraftChoice::Apply;
    if (box.clickedButton() == pDiscard) return DraftChoice::Discard;
    return DraftChoice::Cancel;   // 点了取消、按了 Esc、或直接关掉对话框：一律当"什么都别做"
}

void EditorWindow::onNodeSelected(const QString& strNode) {
    showNodeIfApplied(strNode);
}

void EditorWindow::showNodeIfApplied(const QString& strNode) {
    // 20260907 ZJH 预览节点先定下来：无论这个节点应用没应用，下一条记录到达时预览都按它过滤叠加
    // （空串 = 全部节点）。属性面板则要看它在不在**已应用**的方案里——PropertyPanel 读的是 Solution，
    // 草稿里刚拖进来还没应用的节点在 Solution 里根本不存在，面板只会显示一张空表，用户会以为"这个算子
    // 没有参数"。宁可明说一句"先点应用"
    m_strPreviewNode = strNode;
    if (strNode.isEmpty()) {
        m_pProps->showNode(m_strStation, QString());   // 取消选中或变成多选：面板清空
        m_pSetup->setTarget(m_strStation, QString());  // 20260909 ZJH U1-d Task 4：控制器的作用目标与面板逐句同步
        return;
    }
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    if (pDef && pDef->flow.node(strNode)) {
        m_pProps->showNode(m_strStation, strNode);
        m_pSetup->setTarget(m_strStation, strNode);
        return;
    }
    m_pProps->showNode(m_strStation, QString());
    m_pSetup->setTarget(m_strStation, QString());
    m_pToolBar->setHint(QStringLiteral("该节点尚未应用到运行，先点「应用到运行」再改参数"), false);
}

// ============================================================================
// 应用到运行 / 试跑 / 保存（简报 Step 3）
// ============================================================================

void EditorWindow::onApplyClicked() {
    // 20260907 ZJH 修复轮 1（I5）：草稿不脏、只欠一次运行重建时，不必再走 replaceFlow——方案里已经就是这份
    // 内容，重来一遍纯属空转，还会把方案再置一次脏（多一次无谓的关窗存盘）。只重试"让运行跟上"这一步
    if (!m_model.dirty() && m_bRebuildPending) {
        retryRebuild();
        return;
    }
    applyTopology();   // 20260907 ZJH 返回值只有"内部调用方"（切工位、关窗）关心；用户手点这一路，成败都已在界面上说过了
}

void EditorWindow::refreshApplyPending() {
    // 20260907 ZJH 修复轮 1（I5）：按钮高亮说的是"这里还有一件事没做完"，而"没做完"有两种互不相同的原因——
    // 草稿还没提交（dirty），或者方案已提交但运行没重建（rebuildPending）。任一为真就该亮
    m_pToolBar->setApplyPending(m_model.dirty() || m_bRebuildPending);
}

void EditorWindow::noticeRebuildPending(bool bLeavingStation) {
    if (!m_bRebuildPending) return;
    // 20260907 ZJH 修复轮 1（I5）：这里**不能**用三选一。三选一的「丢弃」承诺"退回已应用的那一份"，而此刻
    // 草稿与方案本来就一模一样，丢无可丢、方案照样会落盘——那是一句做不到的承诺。只陈述事实：方案会存，
    // 运行还没跟上，下次进来再点一次
    // 20260907 ZJH 终审 m3：父窗口按"编辑器此刻是不是还看得见"来定。本方法也会被 closeEvent 调到——那一刻
    // 窗口正在隐去，拿一个即将不可见的窗口当父，弹框会跟着它一起被藏在别的窗口后面，用户看不见却又被模态
    // 挡住。不可见时传 nullptr，让它作为顶层窗口摆到最前面
    QMessageBox::information(isVisible() ? this : nullptr, QStringLiteral("Quartz"),
                             QStringLiteral("运行尚未按新方案重建，方案会照常保存；下次打开编辑器可再点「应用到运行」。"));
    if (bLeavingStation) {
        m_bRebuildPending = false;
        refreshApplyPending();
    }
}

void EditorWindow::retryRebuild() {
    // 20260907 ZJH 修复轮 1（I5）：只重试 fnApplyTopology 这一步。回调不见了（理论上注入之后不会被撤销）
    // 就没有"运行"这一侧可跟，标志留着只会让按钮永远亮着，直接清掉
    if (!m_fnApplyTopology) {
        m_bRebuildPending = false;
        refreshApplyPending();
        return;
    }
    m_pToolBar->setHint(QStringLiteral("正在应用…"), false);
    QString strErr;
    if (!m_fnApplyTopology(m_strStation, &strErr)) {
        const QString strMsg = QStringLiteral("运行重建仍未成功：%1").arg(strErr);
        QMessageBox::warning(this, QStringLiteral("Quartz"), strMsg);
        m_pToolBar->setHint(strMsg, true);
        return;   // 标志保持真，按钮继续亮着——用户改完外部条件（相机接回来之类）还能再点
    }
    m_bRebuildPending = false;
    // 20260909 ZJH U1-d Task 3：与 applyTopology 成功路径同一件事——「应用到运行」被 I5 拆成了两条成功路径
    // （整份应用 / 只重试重建），两条都得清本地结果态。只在一条清的话，走这一条时下面 clearBriefs 把颜色抹了
    // 而 m_bLocalResult 还是真，onFlushed 继续早退，画布会永远停在灰色未跑态直到用户手动解冻
    // 20260909 ZJH 修复轮 1（I2+I4）：先记下"进来时是不是本地结果态"，清标志的同时 ++Epoch（作废在途的那次
    // 本地运行——拓扑都重建过了，旧结果画到新画布上是假信息）。这里**不调** leaveLocalResult：它内部无条件
    // clearBriefs，而本方法下一句本来就要 clearBriefs，语义上也不该由它代劳（applyTopology 那一侧的
    // clearBriefs 还带着「只挪版面就不回灰」的 Minor② 条件，两侧必须各自保留自己的判断）
    const bool bWasLocal = m_bLocalResult;
    m_bLocalResult = false;
    ++m_nLocalEpoch;
    refreshApplyPending();
    m_pCanvas->clearBriefs();   // 20260907 ZJH 同 applyTopology 成功路径（I1）：重建之后旧结论作废
    // 20260909 ZJH 修复轮 1（I4 / 控制端 Ruling 7）：只清标志不解冻，会留下「画布已经跟着实时记录在变、
    // 图像却停在本地那一帧且冻结键还按着」的自相矛盾画面。三个编辑态（ROI / 区域会话 / 检视）下不解——
    // 那三种态里画面本就该钉死，解了正在拖的手柄底下的底图就换了（判据与 onFreezeToggled 的三条件一致）
    if (bWasLocal && !m_pPreview->view()->roiEditing() && !m_pSetup->sessionActive()) {
        m_pPreview->setFrozen(false);
    }
    // 20260907 ZJH 终审 m2：重建成功之后同样补一次面板刷新——本方法是"上一轮 replaceFlow 成功、只欠重建"
    // 那条路径的收尾，方案里早就有新节点了，属性面板不该还停在应用之前的空状态。两行与 applyTopology
    // 成功路径逐字相同（含 selectedNode() 为空时退到 m_strPreviewNode 的 I4 保底），排在写 hint 之前
    const QString strSelected = m_pCanvas->selectedNode();
    showNodeIfApplied(strSelected.isEmpty() ? m_strPreviewNode : strSelected);
    m_pToolBar->setHint(QStringLiteral("已应用并重建"), false);   // 20260907 ZJH 终审 I2：本方法只在真重建成功时走到这里，措辞与 applyTopology 的同款分支一致
    emit topologyApplied(m_strStation);
}

bool EditorWindow::applyTopology() {
    QString strErr;
    // 20260907 ZJH 第一道闸：草稿自身的结构与类型（无环、名字唯一、算子已注册）。不过就地拒绝，连
    // replaceFlow 都不调——Solution 里那份还在跑的流程绝不能被一份自己都过不了校验的草稿碰一下
    if (!m_model.validate(&strErr)) {
        m_pToolBar->setHint(strErr, true);
        return false;
    }
    // 20260907 ZJH 第二道闸：Solution::replaceFlow 内部再用带注册表的 Flow::validate 查一遍并置脏。
    // 失败一律不改方案（该函数的契约），所以这里失败 = 什么都没发生，弹框把原因摆出来即可
    // 20260908 ZJH 用户实测 bug：改了图像源来源/路径再点应用，参数回退成相机。草稿是 loadStation 时的值拷贝，属性面板
    // 的参数改动走 Solution::setParam 直接进方案（并热更新到运行），草稿不知道；这里若把草稿整份写回去就把那些改动
    // 覆盖掉了。改成 flowForApply：拓扑/坐标来自草稿，方案里已有同名同类型节点的参数以方案现行为准
    const vision::StationDef* pLiveDef = m_solution.station(m_strStation);
    const vision::Flow flowToApply = pLiveDef ? m_model.flowForApply(pLiveDef->flow) : m_model.flow();
    if (!m_solution.replaceFlow(m_strStation, flowToApply, m_registry, &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("应用失败：%1").arg(strErr));
        m_pToolBar->setHint(strErr, true);
        return false;
    }
    // ------------------------------------------------------------------------
    // 20260907 ZJH 越过这一行，方案**已经**被改了。下面 fnApplyTopology 是"让运行中的工位线程跟上这份新
    // 拓扑"（main.cpp 里的 stopAll → build → startAll），它失败不代表方案没变——文案必须把这个半成功状态
    // 说清楚，否则用户会以为"应用失败 = 什么都没发生"，转头关窗时那份改动却已经被存盘写进文件了
    // ------------------------------------------------------------------------
    // 20260907 ZJH 终审 I2（Ruling 20）：只挪了几个卡片位置的草稿不该换来一次停机重装（几百毫秒无帧、
    // 相机重开、模型重载）。坐标不参与运行，上面的 replaceFlow 已经把新坐标写进方案（关窗照常存盘），
    // 运行侧无事可跟。structureDirty() 比较的是"除坐标之外的一切"，见 FlowCanvasModel::structureDirty。
    // 或上 m_bRebuildPending：上一轮应用在重建这一步失败过、运行至今还停在旧拓扑上，那笔债跟这次草稿动没动
    // 结构无关，必须还——否则下方成功路径会把标志清成假，运行永远停在旧拓扑而按钮不再亮着提醒
    const bool bNeedRebuild = m_model.structureDirty() || m_bRebuildPending;
    bool bRebuilt = false;   // 20260907 ZJH 本次是否真的重建过运行，只用来决定最后那句提示的措辞
    if (m_fnApplyTopology && bNeedRebuild) {
        // 20260907 ZJH 先摆一句"正在应用"：stopAll → build → startAll 可能要好几百毫秒（相机重开、模型重建），
        // 这段时间界面是卡住的（同步调用），没有这一句用户只看到点了按钮却毫无反应
        m_pToolBar->setHint(QStringLiteral("正在应用…"), false);
        QString strApplyErr;
        if (!m_fnApplyTopology(m_strStation, &strApplyErr)) {
            const QString strMsg = QStringLiteral("方案已更新，运行重建失败：%1").arg(strApplyErr);
            QMessageBox::warning(this, QStringLiteral("Quartz"), strMsg);
            // 20260907 ZJH 修复轮 1（I5 / Ruling 15）：这里**必须** markApplied。草稿与方案此刻确实一致了，
            // 把 dirty() 硬留成真去充当"还有事没做完"的提示，会让 askDraft 的「丢弃」变成一句假话——丢弃后
            // 草稿内容与方案完全相同，什么都退不掉，方案还是会照常落盘。改成：如实记 markApplied，另用
            // m_bRebuildPending 记住"运行没跟上"这个**另一个**事实，按钮照样亮（refreshApplyPending 取或），
            // 用户再点一次会走 onApplyClicked 的 retryRebuild 分支（只重试重建，不再空转一次 replaceFlow）
            m_model.markApplied();
            m_bRebuildPending = true;
            refreshApplyPending();
            // 20260907 ZJH 终审 m2：这条失败路径上 replaceFlow 已经成功、新节点已经进了方案，属性面板
            // 该能显示它了——与下面成功路径同样的两行，理由也同（免得出现"应用了、面板还是空的、得再点
            // 一次节点"）。排在写 hint 之前：showNodeIfApplied 内部也可能写提示区，紧跟其后那句失败提示
            // 才是最终结论，顺序不能反过来
            const QString strSelectedOnFail = m_pCanvas->selectedNode();
            showNodeIfApplied(strSelectedOnFail.isEmpty() ? m_strPreviewNode : strSelectedOnFail);
            m_pToolBar->setHint(strMsg, true);
            return false;
        }
        bRebuilt = true;   // 20260907 ZJH 终审 I2：走到这里说明真的停机重装过一次，最后那句提示要说"并重建"
    }
    // 20260907 ZJH 没注入回调（无头 / 冒烟 / 单元测试）时只做 replaceFlow：方案改了就算应用成功，
    // 本来就没有"运行"这一侧要跟上
    m_model.markApplied();
    m_bRebuildPending = false;   // 20260907 ZJH I5：这一次连运行也跟上了，上一轮欠的重建（如果有）一并了结
    // 20260909 ZJH U1-d Task 3：本地结果态清掉。这份草稿已经提交给运行了，接下来产线跑出来的就是这条流程的
    // 真结果，没有理由再拿本地那次试跑的配色挡着实时记录（下面 bNeedRebuild 为真时还会 clearBriefs 把颜色也清了）
    // 20260909 ZJH 修复轮 1（I2+I4）：同 retryRebuild 那一侧——记住进来时的态、清标志时 ++Epoch 作废在途的
    // 本地运行，收尾处按 bWasLocal 决定要不要顺手解冻。同样不走 leaveLocalResult：本方法下面那句 clearBriefs
    // 带着「只挪版面（bNeedRebuild 为假）就不回灰」的复审 Minor② 条件，交给统一出口会把这条既有行为误伤掉
    const bool bWasLocal = m_bLocalResult;
    m_bLocalResult = false;
    ++m_nLocalEpoch;
    refreshApplyPending();
    // 20260907 ZJH 修复轮 1（I1）：FlowCanvas.h 的 clearBriefs 契约写明"换工位 / 拓扑应用之后全部回灰"。
    // 拓扑刚被重建，画布上挂着的还是**上一份拓扑**跑出来的判定色——节点名对得上不代表结论还算数，何况
    // 软触发工位可能很久都不来下一条记录，那片旧颜色会一直摆在那儿冒充新拓扑的结论
    // 20260907 ZJH 复审 Minor②：上面这条理由只在 bNeedRebuild 为真时成立——bNeedRebuild 为假走的是终审
    // I2（Ruling 20）「只挪了几个卡片位置」那条分支，拓扑（结构）压根没变，运行侧也没有跟着停机重装，
    // 画布上挂着的判定色仍是当前这份拓扑跑出来的，不该被这里误伤回灰。判断用 bNeedRebuild 而不是「是否
    // 真的调了回调」（bRebuilt）：无回调注入（无头/冒烟/单元测试）时 bRebuilt 恒为假，但只要结构确实变了
    // bNeedRebuild 仍为真，这条路径原本就该 clearBriefs，用 bRebuilt 判断会把这条既有行为一并误伤
    if (bNeedRebuild) m_pCanvas->clearBriefs();
    // 20260909 ZJH 修复轮 1（I4 / 控制端 Ruling 7）：进来时是本地结果态就顺手解冻，理由与 retryRebuild 那一侧
    // 逐字相同——只清标志不解冻会留下「画布跟着实时记录在变、图像却停在本地那一帧且冻结键还按着」的矛盾画面。
    // 三个编辑态下不解（画面本就该钉死），判据与 onFreezeToggled 的三条件一致
    if (bWasLocal && !m_pPreview->view()->roiEditing() && !m_pSetup->sessionActive()) {
        m_pPreview->setFrozen(false);
    }
    // 20260907 ZJH 刚被应用进去的新节点此刻才真正存在于 Solution 里，属性面板该能显示它了——补这一次
    // 刷新，免得出现"拖工具→选中→提示先应用→应用→面板还是空的，得再点一次节点"这种多此一举的一步。
    // 修复轮 1（I4）保底：画布无选中时（带节点打开、用户没点过画布的主路径）selectedNode() 是空串，
    // 直接传下去会把面板与预览一起清掉——退到 m_strPreviewNode（右栏此刻正看着的那个节点）
    const QString strSelected = m_pCanvas->selectedNode();
    showNodeIfApplied(strSelected.isEmpty() ? m_strPreviewNode : strSelected);
    // 20260907 ZJH 终审 I2：三种结局各自的措辞——真停机重装过说"已应用并重建"；只挪了版面、运行没动过说
    // "已应用（仅版面）"（用户看到没有那几百毫秒的卡顿，得知道这是设计如此，不是应用没生效）；结构确实变了
    // 但根本没注入回调（无头 / 冒烟 / 单元测试）时保持原来那句"已应用"，因为这一路本就没有"运行"这一侧
    const QString strDone = bRebuilt      ? QStringLiteral("已应用并重建")
                          : bNeedRebuild  ? QStringLiteral("已应用")
                                          : QStringLiteral("已应用（仅版面）");
    m_pToolBar->setHint(strDone, false);   // 排在 showNodeIfApplied 之后：后者可能也写提示区，这一句才是最终结论
    emit topologyApplied(m_strStation);
    return true;
}

void EditorWindow::onTrialRunClicked() {
    // 20260909 ZJH U1-d Task 3：「试跑一帧」= 本地整条。原来这里有一大段"必须是软触发工位、必须注入过
    // SoftTriggerFn、发一次软触发再等产线把结果送回来"的逻辑，整段删除——用户的诉求是"我改了参数，现在就想
    // 看这条流程跑出来什么"，那与工位是什么触发模式、产线跑没跑都无关。空串 = 不截断，整条跑到底
    runLocal(QString());
}

void EditorWindow::onRunToNode(const QString& strNode) {
    // 20260909 ZJH U1-d Task 3：画布 ▶ / 右键菜单「运行到此」。节点名空串在这里没有意义（那是"整条试跑"的
    // 编码），画布也不会发空串出来；真收到就当无事发生，绝不悄悄退化成整条跑——用户点的是某个节点，
    // 跑成整条会让后面那些他此刻不想跑的重算子（形状匹配、大图卡尺）白跑一遍
    if (strNode.isEmpty()) return;
    runLocal(strNode);
}

void EditorWindow::runLocal(const QString& strStopAfter) {
    // 20260909 ZJH 第一道闸：草稿自身的结构与类型，与 applyTopology 用的是同一个 validate。不过就地拒绝——
    // 一份自己都过不了校验的草稿（成环、名字重复、算子没注册）连 instantiate 都不用试，报的错还更难懂
    QString strErr;
    if (!m_model.validate(&strErr)) {
        m_pToolBar->setHint(strErr, true);
        return;
    }
    // 20260909 ZJH 第二道闸：执行器忙。理论上按钮此刻已被下面的 setTrialRunEnabled(false) 禁掉，但「运行到此」
    // 那两个入口（卡片 ▶、右键菜单）没有"禁用"这一说，忙态时照样点得动，这里是它们的正式闸门
    if (m_pLocalRunner->busy()) {
        m_pToolBar->setHint(QStringLiteral("试跑进行中"), false);
        return;
    }
    LocalRunRequest req;
    // 20260909 ZJH 跑哪一份流程：草稿拓扑 + 方案现行参数，与「应用到运行」用的是同一份合并视图（flowForApply）。
    // 为什么不直接用草稿 m_model.flow()——草稿是 loadStation 那一刻的值拷贝，之后属性面板改的参数走
    // Solution::setParam 直接进方案、草稿并不知道；拿纯草稿去跑，用户刚改的参数一个都不会生效，试跑就成了
    // 骗人的。方案里没有这个工位（空方案 / 名字对不上）时退回纯草稿，那种情形下方案侧本来就没有参数可合并
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    req.flow         = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();
    req.strStation   = m_strStation;
    req.strStopAfter = strStopAfter;
    // 20260909 ZJH 帧取预览条当前那一帧（可空）：相机来源必须有帧（执行器会先查、没有就报人话错误不执行），
    // 文件/文件夹来源自己从盘上读、这一帧只当节拍。用户看着哪一帧就用哪一帧跑，所见即所跑
    req.pFrame       = m_pPreview->view()->currentFrame();
    req.nBudgetMs    = pDef ? pDef->nBudgetMs : 0;   // 工位的节拍预算；查不到工位就不限时（0）
    // 20260909 ZJH 修复轮 1（M4）：空流程闸门挪到这里，判的是 **req.flow**（真正要跑的那一份）而不是
    // m_model.flow()（纯草稿）。两者在 flowForApply 之后未必同形，判 A 跑 B 是一处会静默走样的地方；
    // 挪到组完请求之后，判的与跑的是同一个对象。空流程过得了 validate 也真能"跑完"，会报出一句
    // 「试跑完成：OK，0 个节点」并把预览冻上——对着空画布说 OK 是撒谎，冻结键还会莫名其妙按下去
    if (req.flow.nodes.isEmpty()) {
        m_pToolBar->setHint(QStringLiteral("画布上没有节点，无可试跑"), true);
        return;
    }
    m_strLocalNode   = strStopAfter;                 // 完成时按它决定预览过滤与提示措辞，start() 之后不再改
    // 20260909 ZJH 修复轮 1（I2）：把当前世代号抄进 m_nPendingEpoch。这次 start() 与它的 finished 之间，
    // 用户完全来得及换工位 / 点「应用到运行」，那些动作会 ++m_nLocalEpoch；结果回来时两者对不上就整条丢弃
    m_nPendingEpoch  = m_nLocalEpoch;
    // 20260909 ZJH 忙态：按钮禁用 + 提示区说一句。这两件事必须在 start() **之前**做完——start 是异步派工，
    // 但极端情况下（工作线程已经空转就绪）finished 可能很快回来，先把界面摆成忙态才不会出现"先恢复再禁用"的错序
    m_pToolBar->setTrialRunEnabled(false);
    m_pToolBar->setHint(strStopAfter.isEmpty() ? QStringLiteral("试跑中…")
                                               : QStringLiteral("运行到「%1」…").arg(strStopAfter), false);
    m_pLocalRunner->start(req);
}

void EditorWindow::onLocalRunFinished(const quartz::ui::LocalRunResult& result) {
    // 20260909 ZJH 无论成败，按钮先恢复：这一句放在所有分支之前，任何一条提前 return 都不会把按钮永远禁死
    m_pToolBar->setTrialRunEnabled(true);
    // 20260909 ZJH 修复轮 1（I2）：陈旧结果整条丢弃。本地运行是异步的，派工到结果回来之间用户来得及换工位、
    // 点「应用到运行」——那些动作都 ++m_nLocalEpoch。世代对不上说明这次结果描述的是**另一份**拓扑/工位，
    // 画到当前画布上就是假信息，还会把 m_bLocalResult 重新置真、从此永久挡住实时记录。排在恢复按钮之后：
    // 按钮该恢复是无条件的（这次派工确实结束了），丢弃的只是"把结果画出来"这件事。丢弃不写提示区——
    // 那里此刻摆的是换工位/应用留下的最新结论，被一句过期的试跑结果盖掉反而误导
    if (m_nPendingEpoch != m_nLocalEpoch) return;
    if (!result.bOk) {
        // 20260909 ZJH 执行本身没跑成（相机来源没帧、instantiate 失败、引擎抛异常）：strError 里已经点了节点名
        // 与原因。画布**一个字都不动**——上一次的配色还是当时那次运行的真实结论，用一次失败的运行把它抹成灰色
        // 会让用户以为"刚才那次结果也没了"
        m_pToolBar->setHint(result.strError, true);
        return;
    }
    // 20260909 ZJH 显示包理论上不会为空（bOk 为真时执行器必然打过包），仍然防一手：拿空表去 applyBriefs 会把
    // 全部节点置灰，那不是这次运行的事实
    if (!result.view.pDisplay) {
        m_pToolBar->setHint(QStringLiteral("试跑完成，但没有可显示的结果"), true);
        return;
    }
    const QVector<vision::NodeBrief>& vecNodes = result.view.pDisplay->nodes;
    m_pCanvas->applyBriefs(vecNodes);   // 没跑到的节点不在表里，applyBriefs 会把它们置灰——正是「运行到此」该有的样子
    // 20260909 ZJH 修复轮 1（C1，Critical）：预览三步整体上闸。三个编辑态（ROI 在图编辑 / 区域会话 / 检视）
    // 期间**一步都不能做**——① `setFrozen(false)` 之后 showRecord 会把底图换成这次运行的图，用户正在拖的
    // ROI 手柄底下就换了一张图，画完的框会落到另一张图上、提交进配方；② 就算不换图，`PreviewStrip::showRecord`
    // 第一步 `HalconView::setNodeFilter` 末尾是**无条件 redraw()**，不看冻结标志，会把挂着 drawing object 的
    // 窗口整个重画一遍，手柄被涂掉。这与 onFlushed 里那条既有的 `if (!roiEditing) showRecord` 是同一个坑，
    // 只是本地试跑这条路径当初漏了闸——而且比 onFlushed 更凶：那边只是"每 100 ms 涂一次白"，这边直接换底图。
    // 判据用与 onFreezeToggled 完全相同的三条件，"什么情况下画面不该被动"全项目只有这一种说法
    const bool bPreviewLocked = m_pPreview->view()->roiEditing() || m_pSetup->sessionActive();
    if (!bPreviewLocked) {
        // 20260909 ZJH 预览三步：解冻 → 画 → 再冻上。第一步不可少——showRecord 在冻结态下第一句就 return，
        // 用户若在试跑前自己冻过画面，结果就一个像素都画不出来；第三步把画面钉住，否则连续模式下 100 ms 后
        // 就被下一条实时记录冲掉（虽然 m_bLocalResult 已经会挡住 onFlushed，但冻结键的按下态同时也是给用户看的
        // "现在画面不是实时的"这个事实的唯一标记，必须一致）
        m_pPreview->setFrozen(false);
        m_pPreview->showRecord(result.view, m_strLocalNode.isEmpty() ? m_strPreviewNode : m_strLocalNode);
        m_pPreview->setFrozen(true);
    }
    // 20260909 ZJH 编辑态下也照样置真：画布已经被上面的 applyBriefs 上过色了，那份配色同样需要 m_bLocalResult
    // 挡住实时记录才留得住（否则下一条记录一到就被冲掉，提示里"画布已上色"就成了空话）。退出这个态的出口
    // 对编辑态同样有效——三条编辑路径收尾都经 finishRoiUi → unfreezeAfterRoi，那里已经接上 leaveLocalResult（I3）
    m_bLocalResult = true;
    QString strHint = localRunHint(result, m_strLocalNode, vecNodes, !bPreviewLocked);
    // 20260909 ZJH 修复轮 1（C1）：编辑态下预览没刷新，提示必须说清楚——不说的话用户会以为"跑了但图没变 =
    // 没跑成"，转头去点第二次。措辞点明"画布已上色"，指路他该看哪里
    if (bPreviewLocked) strHint += QStringLiteral("（编辑期预览不刷新，画布已上色）");
    m_pToolBar->setHint(strHint, false);
}

void EditorWindow::onSaveClicked() {
    // 20260907 ZJH 存回**这份方案实际读进来的那个文件**，规则与 RunWindow::closeEvent 完全一致（终审 C1）：
    // 空串 = 内建缺省方案，目标是 Solution::defaultPath()。无条件写而不像关窗那样只在脏时写——用户手点
    // 「保存」就是明确要求落盘一次，不该因为"我觉得没改过"而静默什么都不做
    const QString strSavePath = m_strSolutionPath.isEmpty() ? vision::Solution::defaultPath() : m_strSolutionPath;
    QString strErr;
    if (!m_solution.save(strSavePath, &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("方案保存失败：%1").arg(strErr));
        m_pToolBar->setHint(strErr, true);
        return;
    }
    m_pToolBar->setHint(QStringLiteral("已保存 %1").arg(strSavePath), false);
    QZ_LOGI("EditorWindow", QStringLiteral("已保存方案到 %1").arg(strSavePath));
}

// ============================================================================
// 图上编辑期"本窗口这一侧"的界面收放（U1-d Task 4）：ROI 在图编辑 / 掩模-负区域会话 / 检视三条链的逻辑
// 本身已整段迁到 NodeSetupController（09界面/节点设置），留在这里的只有两件**只有编辑器才做得到**的事——
// 锁画布选中 + 禁工位下拉 + 把预览拉高（控制器经 LockUiFn 成对调用），以及"图上编辑收尾了，本地结果态
// 该不该跟着退出"这条本地态判断
// ============================================================================

void EditorWindow::lockEditorUiForSetup(bool bLock) {
    // 20260904 ZJH 终审 C3(b)：编辑期间锁住画布的选中态。画布一直可点，用户换个节点再点「确定」就会走进
    // C3 描述的串台路径；锁上之后 FlowCanvas 会把选中原地退回并发 rejected，由提示区说明原因
    m_pCanvas->setSelectionLocked(bLock);
    // 20260907 ZJH T4 评审提示补的两处之一：换工位这个入口在编辑期要关掉。修复轮 1（I3）起改走正式接口，
    // 不再 findChild 摸子部件——也不必再自己记"下拉原来可不可用"了：EditorToolBar::setStationEnabled 内部
    // 与"工位数 > 1"取与，单工位方案里传 true 回去它照样是禁用的（那份"记忆"放在调用方手里，中途
    // setStations 改了工位数就会拿着过期值去还原）
    m_pToolBar->setStationEnabled(!bLock);
    if (bLock) {
        // 20260907 ZJH 设计 §6.4「底部预览拉高」：ROI 手柄要拖得准就得有足够大的画面。记下拉高前的份额，
        // 收尾时原样还回去——用户自己调过的分割比例不该被一次 ROI 编辑永久改掉。
        // 预览本来就已经占了一半以上时什么都不做（也不记份额）：那说明用户自己就想要大预览，替他"拉高"反而是缩小
        const QList<int> lstSizes = m_pMidSplit->sizes();
        if (lstSizes.size() != 2) return;   // 中列固定两块；不是两块说明版面被改过，宁可不动
        const int nTotal = lstSizes.at(0) + lstSizes.at(1);
        const int nWant  = nTotal / 2;
        if (nWant <= lstSizes.at(1)) return;
        m_lstMidSizesBeforeRoi = lstSizes;
        m_pMidSplit->setSizes({nTotal - nWant, nWant});
        return;
    }
    // 20260907 ZJH 收尾这一侧自带守卫：只有真拉高过（份额记下来了）才还原——控制器的 finishRoiUi 在
    // beginRoiEdit 同步失败那条路径上也会调到本函数，那时份额是空的，不会拿着陈旧值去改用户的版面
    if (m_lstMidSizesBeforeRoi.size() == 2) {
        m_pMidSplit->setSizes(m_lstMidSizesBeforeRoi);
        m_lstMidSizesBeforeRoi.clear();   // 用完即清：下一次编辑重新记，免得拿着过期份额去还原
    }
}

void EditorWindow::onSetupSessionStateChanged(bool bActive) {
    // 20260909 ZJH U1-d Task 3 修复轮 1（I3）在本任务里的落点。原来这一句写在 unfreezeAfterRoi 中间
    // （`if (m_bLocalResult) leaveLocalResult();`）：那条路径经 PreviewStrip::setFrozen(false) 解冻，而它内部
    // 用 QSignalBlocker 挡掉了 freezeToggled，onFreezeToggled 里"解冻 = 回实时"的处理根本收不到通知——界面
    // 显示未冻结、按钮已弹起，m_bLocalResult 却还是真，onFlushed 于是永远早退，画面再也不动，看起来就是卡死。
    // 控制器不认识"本地结果态"，改由它在收尾时发一次 sessionStateChanged(false)，本窗口在这里补上同一句判断，
    // 三条收尾路径（ROI 编辑 / 区域会话 / 检视）仍然共用这一个出口。
    // 为什么还要看 !frozen()：控制器只解**它自己加的**那一次冻结（m_bRoiAutoFroze）；用户在进入编辑之前就
    // 自己按下过冻结时，收尾后画面仍然冻着，那是他自己的选择，此刻还在"看这一帧"的态里，不该替他退出
    if (!bActive && m_bLocalResult && !m_pPreview->frozen()) leaveLocalResult();
}

void EditorWindow::onFreezeToggled(bool bFrozen) {
    // 20260909 ZJH U1-d Task 3：本地结果态下，冻结键的语义就是「看本地结果 ⇄ 回实时」——用户按下取消（解冻）
    // 就是在说"别看那次试跑了，我要看产线现在跑成什么样"。三个条件全不成立时才生效（ROI 编辑 / 区域会话 /
    // 检视期间画面本就该钉死，那三种态下的解冻会被下面转调的那段回弹掉，不该顺带把本地结果也清了）。
    // clearBriefs 是必须的：清掉 m_bLocalResult 只是让 onFlushed 重新放行，而下一条实时记录到达之前画布上
    // 还挂着本地那次的配色，中间这段空窗期它会冒充实时结论——软触发工位可能好几分钟都不来下一条
    // 20260909 ZJH U1-d Task 4：原来的三条件（roiEditing / m_session.active / m_bInspecting）现在归控制器管，
    // 合成 sessionActive() 一问。roiEditing() 那一条 sessionActive() 内部已经含着，这里显式留着只为读起来
    // 与上面那段注释逐条对得上，判断结果完全相同
    if (!bFrozen && m_bLocalResult && !m_pPreview->view()->roiEditing() && !m_pSetup->sessionActive()) {
        leaveLocalResult();   // 20260909 ZJH 修复轮 1（I3）：清标志 + clearBriefs + ++Epoch 三件事收在一处
        m_pToolBar->setHint(QStringLiteral("已回到实时画面，等下一条记录上色"), false);
        // 20260909 ZJH 不 return：下面那道兜底在这三个条件都不成立时本来就是直接 return，落下去结果完全相同，
        // 少一条出口就少一处将来改动时会漏掉的分支
    }
    // 20260909 ZJH U1-d Task 4：图上编辑期"解冻就把画面重新冻上"的那道兜底整段迁到
    // NodeSetupController::onFreezeToggled——判据里那三个标志现在都归它管，提示文案也随之走 HintFn 出来。
    // 转调排在本地结果态处理之后，与原文里两段的先后顺序一致
    m_pSetup->onFreezeToggled(bFrozen);
}

// ============================================================================
// 属性面板 Button 参数的分发（原「训练链」一节；简报 Step 5，源头是旧 MainWindow::onDrawerButton）。
// 20260909 ZJH U1-d Task 4：训练/掩模/负区域/检视四条链的实现已整段迁到 NodeSetupController，本节只剩
// "按键名分发 + 两道重入闸 + 训练成败的两个弹框"，以及不属于图上交互的 pickImage（系统文件框）
// ============================================================================

void EditorWindow::onPropButton(const QString& strKey) {
    // 20260904 ZJH PropertyPanel::buttonPressed：目前唯一的 Button 类型参数是形状匹配的「训练」（key=="train"）。
    // 按键名分发，不认识的键什么都不做——不猜测语义，以后哪个算子加了别的 Button 参数再在这里补一支
    // 20260907 ZJH SM Task 8：形状匹配又加了两个 Button——「编辑掩模」「编辑负区域」，进各自一种 Kind 的区域会话；
    // 「检视」交给 Task 9 的 beginInspect
    // 20260909 ZJH U1-d Task 4：四个动作的实现都在 NodeSetupController 里，本槽只做"按键名分发 + 两道重入闸"。
    // 分发这一层暂时留在编辑器（设计 §5.3 要到 Task 6 才改成 emit nodeSetupRequested 转交给独立设置窗口）
    // 20260908 ZJH 裁定 T8-1：会话/检视期间四个 Button 都不准重入——属性面板在会话/检视期只锁了画布选中、
    // 面板本身仍可交互，第二次点这几个键会顶掉当前会话正占用的静态底图/drawing object，或者用不同的 Kind
    // 悄悄覆盖累计区域（比如掩模编辑到一半又点了负区域）。一次只能有一种"进会话/检视/训练"的动作在跑
    // 20260909 ZJH 判据用 regionOrInspectActive() 而**不是** sessionActive()：后者把普通 ROI 编辑也算进来，
    // 会连带把「训练」在 ROI 编辑期一并挡掉——而训练只读工作图、不碰 drawing object，原本就是允许的（见下一道闸）
    if (m_pSetup->regionOrInspectActive() &&
        (strKey == QStringLiteral("train") || strKey == QStringLiteral("editMask") ||
         strKey == QStringLiteral("editClutter") || strKey == QStringLiteral("inspect"))) {
        m_pToolBar->setHint(QStringLiteral("请先完成或取消当前的区域编辑/检视"), true);
        return;
    }
    // 20260908 ZJH 裁定 T8-1 反向：普通 ROI 编辑（PropertyPanel「在图上编辑」发起，不是控制器的区域会话）进行中时，
    // 「编辑掩模」「编辑负区域」「检视」都会另开静态底图 + enterRoiUi，跟正在跑的那个 ROI 编辑抢同一个
    // drawing object——train 分支不受影响（训练只读工作图，不碰 ROI/drawing object，维持原行为）
    if (m_pPreview->view()->roiEditing() && !m_pSetup->regionOrInspectActive() &&
        (strKey == QStringLiteral("editMask") || strKey == QStringLiteral("editClutter") || strKey == QStringLiteral("inspect"))) {
        m_pToolBar->setHint(QStringLiteral("请先点「确定」或「取消」结束 ROI 编辑"), true);
        return;
    }
    if (strKey == QStringLiteral("editMask")) { m_pSetup->beginRegionSession(RegionEditSession::Kind::Mask); return; }
    if (strKey == QStringLiteral("editClutter")) { m_pSetup->beginRegionSession(RegionEditSession::Kind::Clutter); return; }
    if (strKey == QStringLiteral("inspect")) { m_pSetup->beginInspect(); return; }
    if (strKey == QStringLiteral("pickImage")) {
        // 20260908 ZJH 图像源「浏览…」（用户 09-08「无法更改加载图像」）：弹系统文件框由用户自己挑图，选中后走与手改
        // 「图片文件」文本框完全相同的通路（Solution::setParam → 热更新 → 工位线程 applyParams 让缓存失效、下一轮重读），
        // 不另开写路径。起始目录取当前 imageFile 展开 ${VAR} 后的所在目录，没有或不存在就退到 recipes 目录
        // 20260909 ZJH U1-d Task 4：本分支留在编辑器（设计 §5.3 明文）——它是系统文件框，不是图上交互，
        // 与 NodeSetupController 那四条链没有共用的状态
        const QString strStation = m_pProps->station();
        const QString strNode = m_pProps->node();
        QString strStart = foundation::Paths::recipes();
        if (const vision::StationDef* pStation = m_solution.station(strStation)) {
            if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {
                const QString strCur = abi::expandEnv(pNode->params.value(QStringLiteral("imageFile")).toString());
                if (!strCur.isEmpty() && QFileInfo::exists(strCur)) strStart = QFileInfo(strCur).absolutePath();
            }
        }
        const QString strFile = QFileDialog::getOpenFileName(this, QStringLiteral("选择图片文件"), strStart,
                                                             QStringLiteral("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
        if (strFile.isEmpty()) return;   // 用户取消：什么都不改
        QString strPickErr;
        QStringList lstFixes;
        if (!m_solution.setParam(strStation, strNode, QStringLiteral("imageFile"), strFile, m_registry, &strPickErr, &lstFixes)) {
            QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("写入图片路径失败：%1").arg(strPickErr));
            return;
        }
        m_pProps->refresh();   // 面板里「图片文件」那行此刻还是旧值，重读方案才会显示新路径
        m_pToolBar->setHint(QStringLiteral("已选择图片：%1（下一轮生效）").arg(strFile), false);
        return;
    }
    if (strKey != QStringLiteral("train")) return;
    QString strErr;
    QString strRefPath;
    if (!m_pSetup->trainCurrentNode(&strErr, &strRefPath)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
        return;
    }
    // 20260904 ZJH 终审 I1：成功也必须弹框。文案措辞要准：两次 setParam 成功只代表"参数进了方案"，真正的
    // create_shape_model 在工位线程的 applyParams 里异步执行（设计 §3.2），此刻还没发生，不能说成"已建模"
    QMessageBox::information(this, QStringLiteral("Quartz"),
                             QStringLiteral("已保存参考图并提交训练请求：\n%1\n\n建模在下一轮由工位线程执行，"
                                            "请看画布该节点的颜色确认结果。").arg(strRefPath));
}

// ============================================================================
// 记录流与关闭（简报 Step 6）
// ============================================================================

void EditorWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest,
                              const quartz::ui::StationCounters& counters) {
    // 20260907 ZJH 编辑器只关心"正在编辑的这个工位"：别的工位的记录与画布上这张图无关，画上去就是假信息。
    // 与 RunWindow 不同，这里也不缓存别的工位的最新记录——换工位时 loadStation 把预览整个清空，本来就不会
    // 去回放缓存（编辑器的定位是"改配方时顺带看一眼画面"，不是监控台）
    if (strStation != m_strStation) return;
    // 20260909 ZJH U1-d Task 3：本地结果态整条早退。画布上的配色与预览里那一帧都来自用户刚点的那次本地试跑，
    // 实时记录一到就把它们覆盖掉的话，连续模式下用户连看一眼的机会都没有（100 ms 一条）。**整条**早退而不是
    // 只跳过预览：画布 applyBriefs 同样会把本地结果的配色冲掉。退出这个态的三条路见 m_bLocalResult 声明处注释。
    // 位置有讲究——排在工位名判断之后：别的工位的记录本来就该丢，那一条与本地结果态无关，先各管各的
    if (m_bLocalResult) return;
    // 20260907 ZJH 计数（产量/OK/NG/丢帧）在编辑器版面里没有容身之处——那是运行画面底栏的职责。参数照收是
    // 为了与 RunWindow::onFlushed 保持同一个签名，main.cpp 才能把同一条 DisplayThrottle::flushed 连到两处
    Q_UNUSED(counters);
    // 20260907 ZJH 显示包可能为空（桥的在途上限那一条只带计数不带像素/显示包）：传空表进去，画布会把所有
    // 节点置灰——那正是"这一轮没有节点结论可言"的诚实表达。显式构造空 QVector 而不是在三元表达式里写裸
    // 花括号（`{}` 不是有类型的表达式，不能当条件运算符的第三操作数）
    const QVector<vision::NodeBrief> vecNodes = latest.pDisplay ? latest.pDisplay->nodes : QVector<vision::NodeBrief>{};
    m_pCanvas->applyBriefs(vecNodes);
    // 20260907 ZJH 冻结判断在 HalconView::showRecord 内部（冻结时第一句就 return），本类不重复判断——
    // 重复判断就会出现两处"什么算冻结"的定义，迟早分叉。
    // 20260907 ZJH 修复轮 1（I2）：但 ROI 编辑期必须整条跳过，光靠冻结拦不住——PreviewStrip::showRecord
    // 会**先**调 HalconView::setNodeFilter，而那个方法末尾无条件 redraw()，redraw 不看冻结标志；帧为空时
    // 它走的是 ClearWindow + FlushBuffer 那一支，于是每 100 ms 就把挂着 drawing object 的窗口涂一次白，
    // 用户正在拖的手柄会闪成一片（S1-b 那版的做法就是编辑期一笔都不画）。画布 applyBriefs 不受影响——
    // 节点配色与 ROI 手柄不在同一个窗口上，照常刷新反而让用户能看见工位还在跑
    if (!m_pPreview->view()->roiEditing()) m_pPreview->showRecord(latest, m_strPreviewNode);
}

void EditorWindow::closeEvent(QCloseEvent* pEvent) {
    // 20260909 ZJH 修复轮 1（M2）：关窗先把**进行中的一切**图上交互收掉——不只是 ROI 编辑，还有掩模/负区域
    // 会话与检视。它们比 ROI 编辑留下的烂摊子更大：静态底图还挂着、区域编辑条还占着高度、画布选中锁与工位
    // 下拉还禁着、中列分割条还停在拉高后的份额上；窗口只是隐藏不是销毁，下次打开就是这副半残样子。
    // cancelAll 内部按"检视 → 区域会话 → 光有一个 ROI 编辑挂着"分派，每一支都走各自的成对收尾（endInspect /
    // endRegionSession / endRoiEdit(false) → onRoiEditCancelled），锁与份额都会归还
    m_pSetup->cancelAll();
    // 20260907 ZJH ROI 编辑中直接关窗：先按"取消"把 drawing object 收掉。endRoiEdit(false) 会同步发
    // roiEditCancelled，onRoiEditCancelled 顺带把界面（画布锁、冻结、按钮、分割器份额）全部复原——窗口只是
    // 隐藏不是销毁，下次打开必须是干净的，不能留一个挂在 HALCON 窗口上的孤儿手柄和一把没解开的选中锁
    // 20260909 ZJH 修复轮 1（M2）：上面 cancelAll 之后这一句正常情况下已是 no-op，保留作兜底——roiEditing()
    // 是视图自己的事实，将来若有别的代码路径在 cancelAll 与这里之间重新开了一个编辑态，仍会被它收掉
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);

    if (m_model.dirty()) {
        const DraftChoice choice = askDraft();
        if (choice == DraftChoice::Cancel) {
            pEvent->ignore();   // 用户说"我还没改完"：窗口不关，草稿原样留着
            return;
        }
        if (choice == DraftChoice::Apply) {
            // 20260907 ZJH 应用失败不关窗：关掉（= 隐藏）会让用户以为改动已经处理完了，下次打开才发现
            // 按钮还高亮着。失败原因 applyTopology 已经弹过框。
            // 20260907 ZJH 终审 m（注释订正）：原文写的是"草稿此刻还在"，那是修复轮 1（I5）之前的事实。
            // 现在失败分两种：① 校验/replaceFlow 就没过——方案一字未动、草稿确实还在（dirty 仍为真）；
            // ② replaceFlow 成功、只是运行重建失败——applyTopology 那一支**已经** markApplied，草稿与方案
            // 一致（dirty 为假），留下的是 m_bRebuildPending 这个"运行还没跟上"的另一个事实。两种情形下
            // 「不关窗」的理由都成立，但成立的原因不同，不能再笼统说成"草稿还在"
            if (!applyTopology()) {
                pEvent->ignore();
                return;
            }
        } else {
            // 20260907 ZJH 丢弃：立刻从方案重载一份干净草稿，而不是等下次 openStation 才收拾。窗口只是隐藏，
            // 对象连同画布上那份已经被用户放弃的拓扑一起活着；隐藏期间 onFlushed 仍会按草稿给节点上色，
            // 状态必须当场对上事实
            loadStation(m_strStation);
        }
    }

    // 20260907 ZJH 修复轮 1（I5）：走到这里草稿已经不脏了（要么应用成功、要么丢弃后重载），但运行可能还
    // 欠一次重建。用信息框而不是三选一说清楚（三选一的「丢弃」在这个状态下是句假话，理由见 noticeRebuildPending），
    // 说完照常关窗、照常存盘。**不清标志**：窗口只是隐藏，下次打开同一工位时按钮还该亮着让用户重试
    noticeRebuildPending(false);

    // 20260907 ZJH 关窗自动存（设计 §6.5），规则与 RunWindow::closeEvent 逐字一致（终审 C1）：只有脏了才存，
    // 存回这份方案实际读进来的那个文件；空串 = 内建缺省方案，目标是 defaultPath()
    const QString strSavePath = m_strSolutionPath.isEmpty() ? vision::Solution::defaultPath() : m_strSolutionPath;
    if (m_solution.isDirty()) {
        QString strErr;
        if (!m_solution.save(strSavePath, &strErr)) {
            // 20260904 ZJH 存失败不阻止关闭（设计 §6.5 明文）：产线软件不能因为一次存盘失败（磁盘满 /
            // 网络盘断开 / 权限问题）就卡在关不掉的窗口上——弹框把原因摆出来，用户自己决定怎么处理
            QMessageBox::warning(this, QStringLiteral("Quartz"), QStringLiteral("方案保存失败：%1").arg(strErr));
        } else {
            QZ_LOGI("EditorWindow", QStringLiteral("关窗前已保存方案到 %1").arg(strSavePath));
        }
    }
    pEvent->accept();   // 20260907 ZJH 走到这里就一定关（= 隐藏）；存盘成败不是"是否允许关闭"的门禁
}

}
