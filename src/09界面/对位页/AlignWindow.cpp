// 20261005 ZJH BetterVision 对位复刻 P1-6a：「对位」窗口（说明见 AlignWindow.h）
#include "AlignWindow.h"

#include "AlignCalibRecord.h"   // quartz::align::AlignCalibRecord：标定页
#include "AlignCalibRows.h"     // alignCalibRows / alignCalibPointRows / alignCalibSummary / alignCalibSlotTitle
#include "AlignFieldSpec.h"     // 字段表、位置映射列、补偿表路径
#include "AlignPageModel.h"     // 逻辑层
#include "AlignProduct.h"       // quartz::align::AlignProductTable：品种列表
#include "AlignStatusRows.h"    // alignStatusHeaders / alignStatusRows：运行页
#include "AlignTeachFlow.h"     // 20261007 ZJH P2-5b 虚拟对象示教页的前置校验
#include "BvTemplateEdit.h"     // 20261007 ZJH P2-5a 评审 m4：bvTemplateEntries（「改模板 ▾」按方案里的映射列入口）
#include "ButtonTone.h"         // setButtonTone：主色按钮
#include "PermGuard.h"          // 换人后刷新可编辑状态
#include "Theme.h"              // 主题令牌取色
#include "IconNames.h"          // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"      // 20261028 ZJH P3-g：空状态
#include "EditorKeys.h"         // 20261025 ZJH P2-b5b：撤销 / 重做的键

#include <QCheckBox>        // 布尔字段、位置使能、导入预演开关
#include <QCloseEvent>      // 关窗事件
#include <QShortcut>        // 20261025 ZJH P2-b5b：本窗口的 Ctrl+Z / Ctrl+Y
#include <QComboBox>        // 枚举字段、工位 / 节点 / 通道下拉
#include <QDoubleSpinBox>   // 小数字段
#include <QFileDialog>      // 选 VSConfig 目录
#include <QFont>            // 分节标题加粗
#include <QGridLayout>      // 字段网格
#include <QGroupBox>        // 字段分组
#include <QHBoxLayout>      // 横排
#include <QHeaderView>      // 表头列宽模式
#include <QJsonArray>       // 品种级相机数组
#include <QLabel>           // 标签与状态行
#include <QLineEdit>        // 文本字段、导入目录
#include <QListWidget>      // 品种列表
#include <QMenu>            // 20261007 ZJH P2-5a 位置映射表「改模板 ▾」
#include <QMessageBox>      // 删除工位 / 导入前确认
#include <QPlainTextEdit>   // 导入报告
#include <QPushButton>      // 按钮
#include <QRadioButton>     // 20261007 ZJH P2-5b 示教页的模式（在线搜索 / 手动输入偏移）
#include <QButtonGroup>     // 20261007 ZJH P2-5b 两个模式互斥
#include <QScrollArea>      // 字段区滚动
#include <QSignalBlocker>   // 重填控件时屏蔽信号
#include <QSpinBox>         // 整数字段
#include <QSplitter>        // 左右 / 上下分栏
#include <QTabWidget>       // 页签
#include <QTableWidget>     // 位置映射、补偿、标定、运行表
#include <QTimer>           // 推迟一拍、运行页定时刷新
#include <QToolButton>      // 20261007 ZJH P2-5a「改模板 ▾」
#include <QVBoxLayout>      // 竖排
#include <algorithm>        // std::max
#include <utility>          // 20261007 ZJH std::pair（四类 Mark 表）

namespace quartz::ui {

namespace {

// 20261005 ZJH 补偿类表格里数值格的路径存在这个角色里（空 = 这一格不能改）
constexpr int kRolePath = Qt::UserRole + 1;
// 20261005 ZJH 工位下拉每项另存的工位名
constexpr int kRoleWsName = Qt::UserRole + 2;
// 20261005 ZJH 补偿类表格显示的小数位（BV 品种补偿按 %.6f 存，S-CFG-04）
constexpr int kOffsetDecimals = 6;
// 20261005 ZJH 运行页刷新周期（ms）
constexpr int kRunRefreshMs = 500;
// 20261005 ZJH 字段区每行摆几组「标签 + 编辑器」
constexpr int kFieldPairsPerRow = 2;
// 20261005 ZJH 导入页在页签里的位置（结构 0 / 品种 1 / 标定 2 / 导入 3 / 运行 4）
constexpr int kTabImport = 3;

// 20261005 ZJH 按分组拆字段表（保持出现顺序）
QVector<QPair<QString, QVector<AlignFieldSpec>>> groupSpecs(const QVector<AlignFieldSpec>& vecSpecs) {
    QVector<QPair<QString, QVector<AlignFieldSpec>>> vecGroups;   // 20261005 ZJH 结果
    for (const AlignFieldSpec& s : vecSpecs) {                    // 20261005 ZJH 逐个字段
        if (vecGroups.isEmpty() || vecGroups.last().first != s.strGroup) {   // 20261005 ZJH 新的分组
            vecGroups.push_back({s.strGroup, {}});                // 20261005 ZJH 开一组
        }
        vecGroups.last().second.push_back(s);                     // 20261005 ZJH 放进当前组
    }
    return vecGroups;   // 20261005 ZJH 返回分组后的字段表
}

// 20261005 ZJH 主题里某个语气的文字色（Normal 返回无效色 = 跟主题正文色）
QColor toneColor(AlignTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261005 ZJH 当前主题令牌
    switch (eTone) {                                      // 20261005 ZJH 语气 → 令牌
        case AlignTone::Ok: return t.colorOkText;         // 20261005 ZJH 绿字
        case AlignTone::Ng: return t.colorNgText;         // 20261005 ZJH 红字
        case AlignTone::Warn: return t.colorWarnText;     // 20261005 ZJH 琥珀字
        case AlignTone::Dim: return t.colorTextDim;       // 20261005 ZJH 次要灰
        case AlignTone::Normal: break;                    // 20261005 ZJH 跟主题：落到下面
    }
    return QColor();   // 20261005 ZJH 返回无效色
}

// 20261005 ZJH 只读表格的公共设置（列宽 Interactive、填完量一次——别用 ResizeToContents + 逐格 setItem，O(n²) 卡死）
void setupReadOnlyTable(QTableWidget* pTable) {
    pTable->verticalHeader()->setVisible(false);                                 // 20261005 ZJH 不要行号
    pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);  // 20261005 ZJH 列宽手动 / 填完量一次
    pTable->horizontalHeader()->setStretchLastSection(true);                    // 20261005 ZJH 最后一列吃剩余
    pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);                 // 20261005 ZJH 只读
    pTable->setSelectionMode(QAbstractItemView::NoSelection);                   // 20261005 ZJH 不选中（选中行会盖掉判定色）
    pTable->setWordWrap(false);                                                 // 20261005 ZJH 不折行
}

// 20261005 ZJH 一格只读文字
QTableWidgetItem* readOnlyItem(const QString& strText) {
    auto* pItem = new QTableWidgetItem(strText);                     // 20261005 ZJH 新格
    pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);           // 20261005 ZJH 不可编辑
    return pItem;                                                    // 20261005 ZJH 返回（表格接管所有权）
}

// 20261005 ZJH 品种列表 / 下拉里的一项文字：「NNN 名称」，当前品种加标注
QString productItemText(int nIndex, const QString& strName, bool bCurrent, const QString& strCurrentMark) {
    QString strText = QStringLiteral("%1  %2").arg(nIndex + 1, 3, 10, QLatin1Char('0')).arg(strName);   // 20261005 ZJH NNN 与 BV Jobs\NNN 同口径
    if (bCurrent) strText += strCurrentMark;                                                             // 20261005 ZJH 当前品种标注
    return strText;                                                                                      // 20261005 ZJH 返回
}

}  // namespace

// 20261031 ZJH 构造：顶上工位下拉、六个页签，接上逻辑层的各路信号与两个定时器
AlignWindow::AlignWindow(AlignHooks hooks, QWidget* pParent) : QWidget(pParent, Qt::Window) {
    setWindowTitle(tr("对位"));   // 20261005 ZJH 窗口标题
    resize(1400, 900);            // 20261005 ZJH 初始大小（同设备窗口量级）
    m_pModel = new AlignPageModel(std::move(hooks), this);   // 20261005 ZJH 逻辑层（子对象，随窗口销毁）

    auto* pLayout = new QVBoxLayout(this);                   // 20261005 ZJH 整窗竖排
    auto* pTop = new QHBoxLayout();                          // 20261005 ZJH 顶上一行：工位下拉
    pTop->addWidget(new QLabel(tr("BV 工位"), this));        // 20261005 ZJH 下拉的标签
    m_pWsCombo = new QComboBox(this);                        // 20261005 ZJH 工位下拉
    m_pWsCombo->setMinimumContentsLength(16);                // 20261005 ZJH 给个宽度下限（全角字量窄会截半）
    pTop->addWidget(m_pWsCombo);                             // 20261005 ZJH 摆上
    pTop->addStretch(1);                                     // 20261005 ZJH 右边留空
    pLayout->addLayout(pTop);                                // 20261005 ZJH 顶行进整窗
    m_pTabs = new QTabWidget(this);                          // 20261005 ZJH 五个页签
    // 20261005 ZJH 0 结构
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：工位 / 品种 / 导入三页整页的说明（页里没有字段名可挂）收进各自页签上的 ⓘ（原来是页顶一段常驻说明，原字原样）
    addTabInfoTip(m_pTabs, m_pTabs->addTab(buildStructurePage(), tr("工位")),
                  tr("BV 工位的结构配置：平台、位置与相机、PLC 通信、平台选项与位置映射。改了停手片刻就校验、写进方案并重装对位；"
                     "值不合法会整批退回并标红说明。工位标识是运行数据目录名，不能改。"));
    // 20261005 ZJH 1 品种
    addTabInfoTip(m_pTabs, m_pTabs->addTab(buildProductPage(), tr("品种")),
                  tr("品种参数改了就写进运行数据，对位引擎下一条指令就用新值（写审计）。补偿值 0..25 不能超过平台选项「补偿上限」；"
                     "改补偿值不切当前补偿号。当前品种只在对位停着时能切（标定跟着同号）。"));
    m_pTabs->addTab(buildCalibPage(), tr("标定"));           // 20261005 ZJH 2 标定
    // 20261005 ZJH 3 导入（kTabImport）
    addTabInfoTip(m_pTabs, m_pTabs->addTab(buildImportPage(), tr("导入")),
                  tr("选 BetterVision 的 VSConfig 目录导入：BV 工位、平台、PLC 形态、品种表、标定与模板记录一起进来，模板按 Model.bmp 重训。"
                     "导入会整套替换现有对位配置与运行数据（旧数据留在备份里）；失败什么都不动。"
                     "报告列出导入了什么、补了什么缺省、哪些功能 P1 不执行或不支持。"));
    m_pTabs->addTab(buildRunPage(), tr("运行"));             // 20261005 ZJH 4 运行
    m_pTabs->addTab(buildTeachPage(), tr("虚拟对象"));       // 20261007 ZJH P2-5b 5 虚拟对象示教（BV「计算虚拟对象位置」对话框的 Quartz 形态，不弹窗）
    pLayout->addWidget(m_pTabs, 1);                          // 20261005 ZJH 页签吃满剩余高度

    // 20261005 ZJH 换工位：结构 / 品种 / 标定三页跟着换（下拉在滚动区外，不会被重建删掉）
    connect(m_pWsCombo, &QComboBox::currentIndexChanged, this, [this] { onWsChanged(); });
    // 20261005 ZJH 结构页状态行：模型说什么就显示什么（记下文字与语气，换主题时重新上色）
    connect(m_pModel, &AlignPageModel::structureStatus, this, [this](const QString& strText, AlignTone eTone) {
        m_strStructText = strText;                       // 20261005 ZJH 记下文字
        m_eStructTone = eTone;                           // 20261005 ZJH 记下语气
        setStatus(m_pLblStruct, strText, eTone);         // 20261005 ZJH 显示
    });
    // 20261005 ZJH 草稿整个换了（重读、退回、加删工位、导入）：下拉、结构页、品种页、标定页都跟着
    connect(m_pModel, &AlignPageModel::structureReloaded, this, [this] {
        refreshWsCombo();               // 20261005 ZJH 工位表可能变了
        scheduleStructureRebuild();     // 20261005 ZJH 推迟一拍重建结构页（可能是某个编辑器的信号引出来的）
        refreshProductPage();           // 20261005 ZJH 品种页跟着工位
        refreshCalibProducts();         // 20261005 ZJH 标定页跟着工位
    });
    // 20261005 ZJH 品种页状态行
    connect(m_pModel, &AlignPageModel::productStatus, this, [this](const QString& strText, AlignTone eTone) {
        m_strProductText = strText;                 // 20261005 ZJH 记下文字
        m_eProductTone = eTone;                     // 20261005 ZJH 记下语气
        setStatus(m_pLblProduct, strText, eTone);   // 20261005 ZJH 显示
    });
    // 20261005 ZJH 品种表写成功（携带工位下标，−1 = 全部工位）
    connect(m_pModel, &AlignPageModel::productsChanged, this, [this](int nWs) {
        if (nWs >= 0 && nWs != currentWs()) return;   // 20261005 ZJH 别的工位的品种表：本页不用动
        if (m_bOwnProductEdit) {                      // 20261005 ZJH 本页编辑器自己写的：编辑器里已经是新值，只刷列表文字与标定页下拉（重建会抢走正在输入的焦点）
            QTimer::singleShot(0, this, [this] {      // 20261005 ZJH 推迟一拍：正处在编辑器自己的信号里
                refreshProductListTexts();            // 20261005 ZJH 改名、当前标注
                refreshCalibProducts();               // 20261005 ZJH 标定页的品种下拉
            });
            return;                                   // 20261005 ZJH 不整页重建
        }
        QTimer::singleShot(0, this, [this] {          // 20261005 ZJH 外来的改动（导入、切品种）：整页重建，推迟一拍
            refreshProductPage();                     // 20261005 ZJH 品种页
            refreshCalibProducts();                   // 20261005 ZJH 标定页
        });
    });
    connect(m_pModel, &AlignPageModel::solutionEdited, this, &AlignWindow::solutionEdited);   // 20261005 ZJH 方案改了：转给组合根
    // 20261005 ZJH 对位引擎起停了：运行页按钮与状态、切品种按钮的可用状态
    connect(m_pModel, &AlignPageModel::engineStateChanged, this, [this] {
        refreshRunPage();               // 20261005 ZJH 起停按钮与状态
        if (m_pBtnSetCurrent) m_pBtnSetCurrent->setEnabled(m_pModel->canEdit() && !m_pModel->engineRunning());   // 20261005 ZJH 切品种只在停着时
    });
    m_pRunTimer = new QTimer(this);                                             // 20261005 ZJH 运行页定时刷新（窗口可见才跑）
    m_pRunTimer->setInterval(kRunRefreshMs);                                    // 20261005 ZJH 500 ms
    connect(m_pRunTimer, &QTimer::timeout, this, [this] { refreshRunPage(); });  // 20261005 ZJH 到点刷一次
    m_pTeachTimer = new QTimer(this);                                           // 20261007 ZJH P2-5b 示教等结果的轮询（只在等时跑）
    m_pTeachTimer->setInterval(150);                                            // 20261007 ZJH 150 ms
    connect(m_pTeachTimer, &QTimer::timeout, this, [this] { pollTeach(); });    // 20261007 ZJH 到点看一次
    // 20261007 ZJH P2-5b 示教页跟着：引擎起停、品种表变了（当前品种 / 虚拟对象使能）、草稿重读
    // 20261007 ZJH P2-5b 评审 m2：引擎起停了——引擎的结果槽重来，本页搜过的标志作废；在等的那一步随停机被引擎丢弃，不再等（评审 m3）
    connect(m_pModel, &AlignPageModel::engineStateChanged, this, [this] {
        if (m_bTeachWaiting) {                                                    // 20261007 ZJH 有一步在等
            setTeachWaiting(false);                                               // 20261007 ZJH 不等了
            // 20261031 ZJH 引擎起停了：在等的那一步作废，琥珀字请重做
            setTeachStatus(tr("对位引擎起停了：%1 作废，请重做").arg(alignTeachStepText(static_cast<AlignTeachStep>(m_nTeachPendingStep), m_nTeachPendingPos)), AlignTone::Warn);
        }
        clearTeachSession();                                                      // 20261007 ZJH 本页标志与偏移作废
        refreshTeachPage();                                                       // 20261007 ZJH 重摆
    });
    // 20261031 ZJH 品种表变了：推迟一拍重摆示教页
    connect(m_pModel, &AlignPageModel::productsChanged, this, [this](int) { QTimer::singleShot(0, this, [this] { refreshTeachPage(); }); });
    // 20261031 ZJH 草稿整个换了：推迟一拍重摆示教页
    connect(m_pModel, &AlignPageModel::structureReloaded, this, [this] { QTimer::singleShot(0, this, [this] { refreshTeachPage(); }); });
    // 20261005 ZJH 换主题：局部样式的状态行与表格判定色要重新上色
    connect(&Theme::instance(), &Theme::changed, this, [this] { reapplyTones(); });
    // 20261005 ZJH 换人：可编辑状态要跟（没权限的人组合根会直接关窗；这里只管窗口还开着的情形）
    connect(&PermGuard::instance(), &PermGuard::userChanged, this, [this] { if (isVisible()) refresh(); });
}

AlignWindow::~AlignWindow() = default;   // 20261005 ZJH 子对象随父对象销毁

// 20261031 ZJH 按方案现况刷新全部页，显示并置前
void AlignWindow::open() {
    refresh();         // 20261005 ZJH 按方案现况刷新
    show();            // 20261005 ZJH 显示
    raise();           // 20261005 ZJH 置前
    activateWindow();  // 20261005 ZJH 拿焦点
}

// 20261031 ZJH 挂成主窗口的一页、切到它时调：只刷新不弹窗
void AlignWindow::enterPage() {
    refresh();   // 20261027 ZJH P2-h3：同 open，只是不显示 / 置前（主窗口切页时摆上屏；运行页轮询跟着露面起）
}

// 20261031 ZJH 离开这一页：停手中的结构改动当场写掉
void AlignWindow::leavePage() {
    m_pModel->flushStructure();   // 20261005 ZJH 改完马上走：停手还没到 1.5 s 的改动当场写掉，不能丢（20261027 ZJH P2-h3：原来在 closeEvent 里）
}

// 20261031 ZJH 同一份方案的刷新：重读草稿，运行页跟着刷
void AlignWindow::refresh() {
    m_pModel->reload();   // 20261005 ZJH 重读方案（发 structureReloaded → 各页跟着刷）
    refreshRunPage();     // 20261005 ZJH 运行页
}

// 20261031 ZJH 换型之后的刷新：旧方案攒着的改动作废，按新方案重读
void AlignWindow::refreshForNewSolution() {
    m_pModel->reloadForNewSolution();   // 20261006 ZJH 评审 m3：旧方案的草稿作废，按新方案重读（发 structureReloaded → 各页跟着刷）
    refreshRunPage();                   // 20261006 ZJH 运行页
}

// 20261031 ZJH 逻辑层（组合根接信号、截图夹具用）
AlignPageModel* AlignWindow::model() const {
    return m_pModel;   // 20261005 ZJH 返回逻辑层
}

// 20261031 ZJH 关窗：先当离开处理，再交基类隐藏
void AlignWindow::closeEvent(QCloseEvent* pEvent) {
    leavePage();                  // 20261027 ZJH P2-h3：关窗 = 离开（停手中的结构改动当场写掉）
    QWidget::closeEvent(pEvent);  // 20261005 ZJH 关窗只隐藏（组合根栈上单例，不设 WA_DeleteOnClose）
}

// 20261031 ZJH 露面：开始轮询运行状态
void AlignWindow::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);   // 20261005 ZJH 基类
    m_pRunTimer->start();         // 20261005 ZJH 开始轮询运行状态
}

// 20261031 ZJH 隐藏：停止轮询
void AlignWindow::hideEvent(QHideEvent* pEvent) {
    m_pRunTimer->stop();          // 20261005 ZJH 看不见就不轮询
    QWidget::hideEvent(pEvent);   // 20261005 ZJH 基类
}

// ============================================================================
// 20261005 ZJH 公用
// ============================================================================

int AlignWindow::currentWs() const {
    return m_pWsCombo->currentIndex() >= 0 ? m_pWsCombo->currentData().toInt() : -1;   // 20261005 ZJH 下拉 data = 工位下标；没选中 −1
}

// 20261031 ZJH 按草稿重填工位下拉（按工位名选回原来那个），并定加删按钮可用
void AlignWindow::refreshWsCombo() {
    const QSignalBlocker blocker(m_pWsCombo);                                   // 20261005 ZJH 重填时不触发换工位
    const QString strOld = m_pWsCombo->currentData(kRoleWsName).toString();     // 20261005 ZJH 原来选中的工位名（按名选回：加删工位后下标会错开）
    m_pWsCombo->clear();                                                        // 20261005 ZJH 清空
    int nSelect = 0;                                                            // 20261005 ZJH 要选回的下标
    for (int i = 0; i < m_pModel->workstationCount(); ++i) {                    // 20261005 ZJH 逐个工位，边界 = 工位数
        m_pWsCombo->addItem(m_pModel->workstationTitle(i), i);                  // 20261005 ZJH 「WS0 预对位」，data = 下标
        m_pWsCombo->setItemData(i, m_pModel->workstationName(i), kRoleWsName);  // 20261005 ZJH 另存工位名
        if (m_pModel->workstationName(i) == strOld) nSelect = i;                // 20261005 ZJH 原来那个
    }
    if (m_pWsCombo->count() > 0) m_pWsCombo->setCurrentIndex(nSelect);          // 20261005 ZJH 选回
    m_pBtnRemoveWs->setEnabled(m_pWsCombo->count() > 0 && m_pModel->canEdit() && m_pModel->configValid());   // 20261005 ZJH 有工位、能改才能删
    m_pBtnAddWs->setEnabled(m_pModel->canEdit() && m_pModel->configValid() && m_pModel->hasSolution());     // 20261005 ZJH 能改才能加
}

// 20261031 ZJH 换了工位：结构、品种、标定、示教各页跟着换
void AlignWindow::onWsChanged() {
    scheduleStructureRebuild();   // 20261005 ZJH 结构页换成这个工位
    refreshProductPage();         // 20261005 ZJH 品种页
    refreshCalibProducts();       // 20261005 ZJH 标定页
    clearTeachSession();          // 20261007 ZJH P2-5b 换了工位：示教页算过的偏移与本页搜过的标志作废（评审 m2）
    m_teachState = AlignTeachState();   // 20261007 ZJH 引擎状态重取
    refreshTeachPage();           // 20261007 ZJH P2-5b 虚拟对象页
}

// 20261031 ZJH 用例与截图夹具：切到第几页
void AlignWindow::showPage(int nIndex) {
    if (nIndex >= 0 && nIndex < m_pTabs->count()) m_pTabs->setCurrentIndex(nIndex);   // 20261007 ZJH P2-5b 用例与截图夹具：切页
}

// 20261031 ZJH 用例：补偿表一格的显示文字
QString AlignWindow::productCellText(int nRow, int nCol) const {
    const QTableWidgetItem* pItem = m_pOffsetTable ? m_pOffsetTable->item(nRow, nCol) : nullptr;   // 20261007 ZJH 补偿表一格
    return pItem ? pItem->text() : QString();                                                     // 20261007 ZJH 显示文字
}

// 20261031 ZJH 用例：补偿表的表头文字
QStringList AlignWindow::offsetHeaders() const {
    QStringList lst;   // 20261007 ZJH 补偿表表头
    // 20261007 ZJH 逐列取表头文字
    for (int c = 0; m_pOffsetTable && c < m_pOffsetTable->columnCount(); ++c) {
        const QTableWidgetItem* pHead = m_pOffsetTable->horizontalHeaderItem(c);   // 20261007 ZJH 这一列的表头
        lst << (pHead ? pHead->text() : QString());                                // 20261007 ZJH 收下
    }
    return lst;   // 20261007 ZJH 交回
}

// 20261031 ZJH 用例：导入页「各位置用自己的取图变换」勾没勾
bool AlignWindow::importOwnTransferChecked() const {
    return m_pImportOwnTransfer && m_pImportOwnTransfer->isChecked();   // 20261007 ZJH 导入页勾选
}

// 20261031 ZJH 状态行：写文字，按语气取主题文字色
void AlignWindow::setStatus(QLabel* pLabel, const QString& strText, AlignTone eTone) {
    if (!pLabel) return;                          // 20261005 ZJH 防御：页还没建
    pLabel->setText(strText);                     // 20261005 ZJH 文字
    const QColor color = toneColor(eTone);        // 20261005 ZJH 语气色
    pLabel->setStyleSheet(color.isValid() ? QStringLiteral("color: %1;").arg(color.name()) : QString());   // 20261005 ZJH 有色才上，否则跟主题
}

// 20261031 ZJH 表格一格上色：有语气色就上，没有就跟主题
void AlignWindow::applyToneToItem(QTableWidgetItem* pItem, AlignTone eTone) const {
    if (!pItem) return;                       // 20261005 ZJH 防御
    const QColor color = toneColor(eTone);    // 20261005 ZJH 语气色
    if (color.isValid()) {                    // 20261005 ZJH 有色：上色
        pItem->setForeground(color);          // 20261005 ZJH 前景色
    } else {                                  // 20261005 ZJH 无色：清掉，跟主题
        pItem->setData(Qt::ForegroundRole, QVariant());   // 20261005 ZJH 去掉前景色
    }
}

// 20261031 ZJH 换主题后按记下的文字与语气重新上色各状态行，并重填两张带色的表
void AlignWindow::reapplyTones() {
    setStatus(m_pLblStruct, m_strStructText, m_eStructTone);     // 20261005 ZJH 结构页状态行
    setStatus(m_pLblProduct, m_strProductText, m_eProductTone);  // 20261005 ZJH 品种页状态行
    setStatus(m_pLblImport, m_strImportText, m_eImportTone);     // 20261005 ZJH 导入结论
    setStatus(m_pLblEngine, m_strEngineText, m_eEngineTone);     // 20261005 ZJH 引擎状态
    setStatus(m_pLblTeach, m_strTeachText, m_eTeachTone);       // 20261007 ZJH P2-5b 虚拟对象页状态行
    refreshCalibView();                                          // 20261005 ZJH 标定表判定色
    refreshRunPage();                                            // 20261005 ZJH 运行表
}

// 20261031 ZJH 按字段描述在网格里摆一组组「标签 + 编辑器」，每行摆满再换行
void AlignWindow::addFieldEditors(QGridLayout* pGrid, int* pnRow, const QVector<AlignFieldSpec>& vecSpecs, const QJsonObject& joValues,
                                  bool bEditable, const std::function<void(const QString&, const QJsonValue&)>& fnCommit) {
    int nCol = 0;   // 20261005 ZJH 本行已经摆了几组
    for (int c = 0; c < kFieldPairsPerRow; ++c) pGrid->setColumnStretch(c * 2 + 1, 1);   // 20261005 ZJH 编辑器列等分剩余宽度（标签列按内容）
    for (const AlignFieldSpec& spec : vecSpecs) {   // 20261005 ZJH 逐个字段
        auto* pLabel = new QLabel(spec.strLabel, pGrid->parentWidget());   // 20261005 ZJH 标签
        pLabel->setToolTip(spec.strHint);                                   // 20261005 ZJH 说明放悬停
        QWidget* pEditor = makeFieldEditor(spec, alignJsonGet(joValues, spec.strPath), bEditable, fnCommit);   // 20261005 ZJH 编辑器
        pEditor->setToolTip(spec.strHint);                                  // 20261005 ZJH 编辑器也带说明
        pGrid->addWidget(pLabel, *pnRow, nCol * 2);                         // 20261005 ZJH 标签列
        pGrid->addWidget(pEditor, *pnRow, nCol * 2 + 1);                    // 20261005 ZJH 编辑器列
        ++nCol;                                                             // 20261005 ZJH 本行多一组
        if (nCol >= kFieldPairsPerRow) {                                    // 20261005 ZJH 本行满了
            nCol = 0;                                                       // 20261005 ZJH 从第一组重新数
            ++(*pnRow);                                                     // 20261005 ZJH 换行
        }
    }
    if (nCol > 0) ++(*pnRow);   // 20261005 ZJH 最后一行没满也占一行
}

// 20261031 ZJH 建一个字段的编辑器：按字段种类挑控件，初值设好后才接提交信号
QWidget* AlignWindow::makeFieldEditor(const AlignFieldSpec& spec, const QJsonValue& value, bool bEditable,
                                      const std::function<void(const QString&, const QJsonValue&)>& fnCommit) {
    const QString strPath = spec.strPath;   // 20261005 ZJH 路径（被 lambda 按值捕获）
    switch (spec.eKind) {                   // 20261005 ZJH 按种类建编辑器；初值设好之后才接信号（建表时的赋值不算改动）
        case AlignFieldKind::Int: {         // 20261005 ZJH 整数框
            auto* pSpin = new QSpinBox(this);                                                     // 20261005 ZJH 新框
            pSpin->setRange(static_cast<int>(spec.dMin), static_cast<int>(spec.dMax));            // 20261005 ZJH 范围
            if (!spec.strUnit.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + spec.strUnit);       // 20261005 ZJH 单位
            pSpin->setValue(value.toInt());                     // 20261005 ZJH 初值（超范围会被钳；钳了不算改动，不提交）
            pSpin->setKeyboardTracking(false);                  // 20261005 ZJH 手打的数回车 / 离开才算（箭头照样实时）
            pSpin->setEnabled(bEditable);                       // 20261005 ZJH 可不可改
            connect(pSpin, &QSpinBox::valueChanged, pSpin, [fnCommit, strPath](int n) { fnCommit(strPath, QJsonValue(n)); });   // 20261005 ZJH 改了就提交
            return pSpin;                                       // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::Double: {      // 20261005 ZJH 小数框
            auto* pSpin = new QDoubleSpinBox(this);                                               // 20261005 ZJH 新框
            pSpin->setDecimals(spec.nDecimals);                                                   // 20261005 ZJH 小数位
            pSpin->setRange(spec.dMin, spec.dMax);                                                // 20261005 ZJH 范围
            if (!spec.strUnit.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + spec.strUnit);       // 20261005 ZJH 单位
            pSpin->setValue(value.toDouble());                  // 20261005 ZJH 初值
            pSpin->setKeyboardTracking(false);                  // 20261005 ZJH 同上
            pSpin->setEnabled(bEditable);                       // 20261005 ZJH 可不可改
            connect(pSpin, &QDoubleSpinBox::valueChanged, pSpin, [fnCommit, strPath](double d) { fnCommit(strPath, QJsonValue(d)); });   // 20261005 ZJH 改了就提交
            return pSpin;                                       // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::Bool: {        // 20261005 ZJH 勾选框
            auto* pCheck = new QCheckBox(this);                 // 20261005 ZJH 新框
            pCheck->setChecked(value.toBool());                 // 20261005 ZJH 初值
            pCheck->setEnabled(bEditable);                      // 20261005 ZJH 可不可改
            connect(pCheck, &QCheckBox::toggled, pCheck, [fnCommit, strPath](bool b) { fnCommit(strPath, QJsonValue(b)); });   // 20261005 ZJH 勾了就提交
            return pCheck;                                      // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::Enum: {        // 20261005 ZJH 下拉
            auto* pCombo = new QComboBox(this);                                                                // 20261005 ZJH 新下拉
            for (const QPair<int, QString>& item : spec.vecEnum) pCombo->addItem(item.second, item.first);     // 20261005 ZJH 枚举项（data = 存进 JSON 的值）
            const int nValue = value.toInt();                   // 20261005 ZJH 当前值
            if (pCombo->findData(nValue) < 0) {                 // 20261005 ZJH 当前值不在表里（导入的 BV 值、P1 不支持的值）：照原样列出，别被改丢
                pCombo->addItem(tr("其它（%1）").arg(nValue), nValue);   // 20261005 ZJH 追加一项
            }
            pCombo->setCurrentIndex(pCombo->findData(nValue));  // 20261005 ZJH 选中当前值
            pCombo->setEnabled(bEditable);                      // 20261005 ZJH 可不可改
            connect(pCombo, &QComboBox::activated, pCombo, [fnCommit, strPath, pCombo](int) {   // 20261005 ZJH 只认用户亲手选（程序化改不提交）
                fnCommit(strPath, QJsonValue(pCombo->currentData().toInt()));                  // 20261005 ZJH 提交选中项的值
            });
            return pCombo;                                      // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::Text: {        // 20261005 ZJH 文本框
            auto* pEdit = new QLineEdit(value.toString(), this);   // 20261005 ZJH 新框带初值
            pEdit->setEnabled(bEditable);                          // 20261005 ZJH 可不可改
            connect(pEdit, &QLineEdit::editingFinished, pEdit, [fnCommit, strPath, pEdit] {   // 20261005 ZJH 回车 / 离开才提交
                fnCommit(strPath, QJsonValue(pEdit->text().trimmed()));                       // 20261005 ZJH 去首尾空白后提交
            });
            return pEdit;                                          // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::Channel: {     // 20261005 ZJH 通道下拉：首项「（无）」，再列方案 comm 段里的通道；方案里没有、却指着的名字照原样列出
            auto* pCombo = new QComboBox(this);                                                  // 20261005 ZJH 新下拉
            pCombo->setMinimumContentsLength(10);                                                // 20261005 ZJH 宽度下限
            pCombo->addItem(tr("（无）"), QString());                                            // 20261005 ZJH 不指通道
            for (const QString& strCh : m_pModel->channelNames()) pCombo->addItem(strCh, strCh);  // 20261005 ZJH 方案里的通道
            const QString strCur = value.toString();            // 20261005 ZJH 当前通道名
            if (!strCur.isEmpty() && pCombo->findData(strCur) < 0) pCombo->addItem(tr("%1（方案里没有）").arg(strCur), strCur);   // 20261005 ZJH 照原样列出
            pCombo->setCurrentIndex(std::max(0, pCombo->findData(strCur)));   // 20261005 ZJH 选中当前
            pCombo->setEnabled(bEditable);                      // 20261005 ZJH 可不可改
            connect(pCombo, &QComboBox::activated, pCombo, [fnCommit, strPath, pCombo](int) {   // 20261005 ZJH 只认用户亲手选
                fnCommit(strPath, QJsonValue(pCombo->currentData().toString()));               // 20261005 ZJH 提交通道名
            });
            return pCombo;                                      // 20261005 ZJH 返回编辑器
        }
        case AlignFieldKind::ReadOnly: break;   // 20261005 ZJH 落到下面：只读显示
    }
    auto* pLabel = new QLabel(alignJsonValueText(value), this);   // 20261005 ZJH 只读显示（工位名、BV 序号）
    pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261005 ZJH 能选中复制
    return pLabel;                                                // 20261005 ZJH 返回只读标签
}

// ============================================================================
// 20261005 ZJH 工位页
// ============================================================================

QWidget* AlignWindow::buildStructurePage() {
    auto* pPage = new QWidget(this);          // 20261005 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);      // 20261005 ZJH 竖排
    // 20261005 ZJH 页说明——20261028 ZJH P3-h：挪到页签「工位」上的 ⓘ（构造函数里 addTabInfoTip）
    auto* pBtns = new QHBoxLayout();          // 20261005 ZJH 加删工位一行
    m_pBtnAddWs = new QPushButton(tr("添加工位"), pPage);      // 20261005 ZJH 添加
    m_pBtnRemoveWs = new QPushButton(tr("删除工位"), pPage);   // 20261005 ZJH 删除
    setButtonTone(m_pBtnRemoveWs, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删工位不可轻点——红描边红字（悬停红底白字）
    pBtns->addWidget(m_pBtnAddWs);            // 20261005 ZJH 摆上
    pBtns->addWidget(m_pBtnRemoveWs);         // 20261005 ZJH 摆上
    pBtns->addStretch(1);                     // 20261005 ZJH 右边留空
    // 20261007 ZJH P2-5b 专家项（Quartz 自己加的修正开关，如 D-149 FVAS / FVPC 立刻生效）缺省不摆
    m_pShowExpert = new QCheckBox(tr("显示专家项"), pPage);                                         // 20261007 ZJH 勾选框
    m_pShowExpert->setToolTip(tr("Quartz 自己加的修正开关（BV 没有、缺省照 BV）：勾上才摆出来"));   // 20261007 ZJH 悬停说明
    pBtns->addWidget(m_pShowExpert);                                                                 // 20261007 ZJH 摆上
    connect(m_pShowExpert, &QCheckBox::toggled, this, [this] { scheduleStructureRebuild(); });       // 20261007 ZJH 勾了重摆
    pLay->addLayout(pBtns);                   // 20261005 ZJH 进页
    connect(m_pBtnAddWs, &QPushButton::clicked, this, [this] { onAddWorkstation(); });        // 20261005 ZJH 点了加
    connect(m_pBtnRemoveWs, &QPushButton::clicked, this, [this] { onRemoveWorkstation(); });  // 20261005 ZJH 点了删
    m_pStructScroll = new QScrollArea(pPage);  // 20261005 ZJH 字段区（内容随工位重建）
    m_pStructScroll->setWidgetResizable(true);   // 20261005 ZJH 内容随宽度伸缩
    m_pStructScroll->setWidget(new QWidget());   // 20261005 ZJH 先放个空的（第一次重建时换掉）
    pLay->addWidget(m_pStructScroll, 1);      // 20261005 ZJH 吃满剩余高度
    m_pLblStruct = new QLabel(pPage);         // 20261005 ZJH 状态行
    m_pLblStruct->setWordWrap(true);          // 20261005 ZJH 折行（独立窗口，不会被撑出屏幕）
    pLay->addWidget(m_pLblStruct);            // 20261005 ZJH 摆在最下
    return pPage;                             // 20261005 ZJH 返回页
}

// 20261031 ZJH 推迟一拍重建结构页（发信号的编辑器自己不能在它的信号里被删）
void AlignWindow::scheduleStructureRebuild() {
    if (m_bStructRebuildQueued) return;   // 20261005 ZJH 已经排着了
    m_bStructRebuildQueued = true;        // 20261005 ZJH 排上
    QTimer::singleShot(0, this, [this] { rebuildStructureEditors(); });   // 20261005 ZJH 下一拍重建（发信号的编辑器先把它的信号处理完）
}

// 20261031 ZJH 按草稿重建结构页：系统级字段、选中工位的字段与位置映射表
void AlignWindow::rebuildStructureEditors() {
    m_bStructRebuildQueued = false;   // 20261005 ZJH 排队的这次到了
    const bool bEditable = m_pModel->canEdit() && m_pModel->configValid() && m_pModel->hasSolution();   // 20261005 ZJH 能不能改
    auto* pInner = new QWidget();                 // 20261005 ZJH 新的字段区
    auto* pV = new QVBoxLayout(pInner);           // 20261005 ZJH 竖排
    m_bRebuilding = true;                         // 20261005 ZJH 建编辑器期间的信号不算用户改动
    // 20261005 ZJH ---- 系统级 ----
    for (const auto& group : groupSpecs(alignSystemFieldSpecs())) {   // 20261005 ZJH 逐组
        auto* pBox = new QGroupBox(group.first, pInner);              // 20261005 ZJH 分组框
        auto* pGrid = new QGridLayout(pBox);                          // 20261005 ZJH 网格
        int nRow = 0;                                                 // 20261005 ZJH 行号
        // 20261031 ZJH 系统级字段：用户改了值按系统级提交
        addFieldEditors(pGrid, &nRow, group.second, m_pModel->draftSystem(), bEditable,
                        [this](const QString& strPath, const QJsonValue& v) { onStructureCommit(strPath, v, true); });   // 20261005 ZJH 系统级字段
        pV->addWidget(pBox);                                          // 20261005 ZJH 进字段区
    }
    const int nWs = currentWs();   // 20261005 ZJH 选中的工位
    m_pPosTable = nullptr;         // 20261005 ZJH 旧表随旧字段区一起删
    if (nWs < 0) {                 // 20261005 ZJH 一个对位工位都没有
        // 20261005 ZJH 提示；20261028 ZJH P3-g（审核 V12）：原来一行折行字，改成空状态（图标 + 标题 + 说明 + 主按钮「添加工位」）
        auto* pEmpty = new EmptyState(pInner);   // 20261028 ZJH P3-g：空状态（随字段区一起重建）
        pEmpty->setObjectName(QStringLiteral("alignNoWs"));   // 20261028 ZJH 用例按名字找
        pEmpty->setContent(QString::fromLatin1(icons::kAlign), tr("还没有对位工位"), tr("在「导入」页导入 BetterVision 配置，或点「添加工位」"));   // 20261028 ZJH 图标 + 标题 + 两条入口
        if (m_pBtnAddWs && m_pBtnAddWs->isEnabled()) {   // 20261028 ZJH 能加工位（有权限、能改）才给主按钮
            // 20261028 ZJH 排队再点：加工位会重建本字段区，当场做等于在空状态自己的信号里删它
            pEmpty->setAction(tr("添加工位"), [this] { QMetaObject::invokeMethod(this, [this] { if (m_pBtnAddWs) m_pBtnAddWs->click(); }, Qt::QueuedConnection); });   // 20261028 ZJH 主按钮 = 点「添加工位」（灰着时 click 不做事）
        }
        pV->addWidget(pEmpty);     // 20261005 ZJH 摆上
    } else {                       // 20261005 ZJH ---- 工位字段 ----
        const QJsonObject joWs = m_pModel->draftWorkstation(nWs);   // 20261005 ZJH 草稿里的工位
        QVector<AlignFieldSpec> vecWsSpecs;                                   // 20261007 ZJH P2-5b 专家项按勾选过滤
        // 20261031 ZJH 逐个工位字段：专家项只在勾了显示时摆
        for (const AlignFieldSpec& s : alignWorkstationFieldSpecs()) {
            if (!s.bExpert || (m_pShowExpert && m_pShowExpert->isChecked())) vecWsSpecs.push_back(s);   // 20261007 ZJH 不是专家项、或勾了显示
        }
        for (const auto& group : groupSpecs(vecWsSpecs)) {   // 20261005 ZJH 逐组
            auto* pBox = new QGroupBox(group.first, pInner);         // 20261005 ZJH 分组框
            auto* pGrid = new QGridLayout(pBox);                     // 20261005 ZJH 网格
            int nRow = 0;                                            // 20261005 ZJH 行号
            // 20261031 ZJH 工位字段：用户改了值按工位级提交
            addFieldEditors(pGrid, &nRow, group.second, joWs, bEditable,
                            [this](const QString& strPath, const QJsonValue& v) { onStructureCommit(strPath, v, false); });   // 20261005 ZJH 工位字段
            pV->addWidget(pBox);                                     // 20261005 ZJH 进字段区
        }
        // 20261005 ZJH ---- 位置映射表 ----
        auto* pPosBox = new QGroupBox(tr("位置映射（位置 ↔ Quartz 工位 ↔ Mark 定位节点 ↔ 候补数）"), pInner);   // 20261005 ZJH 分组框
        auto* pPosLay = new QVBoxLayout(pPosBox);                                                              // 20261005 ZJH 竖排
        m_pPosTable = new QTableWidget(0, static_cast<int>(AlignPosCol::Count) + 1, pPosBox);                  // 20261005 ZJH 第 0 列是位置名
        m_pPosTable->verticalHeader()->setVisible(false);                                                      // 20261005 ZJH 不要行号
        m_pPosTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);                       // 20261005 ZJH 填完量一次
        m_pPosTable->setMinimumHeight(220);                                                                    // 20261005 ZJH 至少看得见几行
        pPosLay->addWidget(m_pPosTable);                                                                       // 20261005 ZJH 摆上
        pV->addWidget(pPosBox);                                                                                // 20261005 ZJH 进字段区
    }
    pV->addStretch(1);                          // 20261005 ZJH 底部留空
    m_pStructScroll->setWidget(pInner);         // 20261005 ZJH 换上（旧字段区连同编辑器一起删）
    m_bRebuilding = false;                      // 20261005 ZJH 建完
    rebuildPositionTable();                     // 20261005 ZJH 填位置映射表
    refreshWsCombo();                           // 20261005 ZJH 加删按钮的可用状态
}

// 20261031 ZJH 推迟一拍重建位置映射表
void AlignWindow::schedulePositionRebuild() {
    if (m_bPosRebuildQueued) return;   // 20261005 ZJH 已经排着了
    m_bPosRebuildQueued = true;        // 20261005 ZJH 排上
    QTimer::singleShot(0, this, [this] { rebuildPositionTable(); });   // 20261005 ZJH 下一拍重建
}

// 20261031 ZJH 按草稿重填位置映射表：每个位置一行，各列是工位、相机、使能、三类 Mark 的节点与候补数，末列改模板
void AlignWindow::rebuildPositionTable() {
    m_bPosRebuildQueued = false;            // 20261005 ZJH 排队的这次到了
    if (!m_pPosTable) return;               // 20261005 ZJH 没有工位：没有表
    const int nWs = currentWs();            // 20261005 ZJH 选中的工位
    const int nPosNum = std::max(0, m_pModel->workstationPosNum(nWs));   // 20261005 ZJH 位置数
    const int nCamNum = std::max(1, m_pModel->workstationCamNum(nWs));   // 20261005 ZJH 相机数
    const bool bSeparate = m_pModel->draftWorkstation(nWs).value(QStringLiteral("targetObjectSeparate")).toBool();   // 20261005 ZJH 分离
    const bool bEditable = m_pModel->canEdit() && m_pModel->configValid() && m_pModel->hasSolution();   // 20261005 ZJH 能不能改
    const QStringList lstStations = m_pModel->stationNames();   // 20261005 ZJH 方案里的 Quartz 工位
    QStringList lstHeaders{tr("位置")};                          // 20261005 ZJH 表头第一列
    for (int c = 0; c < static_cast<int>(AlignPosCol::Count); ++c) lstHeaders << alignPositionColumnTitle(static_cast<AlignPosCol>(c));   // 20261005 ZJH 各列表头
    lstHeaders << tr("模板");                                    // 20261007 ZJH P2-5a 末列：「改模板 ▾」
    const int nTplCol = static_cast<int>(lstHeaders.size()) - 1;  // 20261007 ZJH 末列下标
    m_pPosTable->clearContents();                               // 20261005 ZJH 清掉旧格子（含格子里的控件）
    m_pPosTable->setColumnCount(static_cast<int>(lstHeaders.size()));   // 20261005 ZJH 列数
    m_pPosTable->setHorizontalHeaderLabels(lstHeaders);         // 20261005 ZJH 表头
    m_pPosTable->setRowCount(nPosNum);                          // 20261005 ZJH 每个位置一行
    for (int k = 0; k < nPosNum; ++k) {                         // 20261005 ZJH 逐个位置，边界 = 位置数
        const QJsonObject oPos = m_pModel->draftPosition(nWs, k);   // 20261005 ZJH 映射（没映射为空）
        // 20261005 ZJH 位置名：从 1 起；分离时注明对象 / 目标侧（[0, N/2) 对象、[N/2, N) 目标）
        QString strPosName = tr("位置 %1").arg(k + 1);                                       // 20261005 ZJH 位置名
        if (bSeparate) strPosName += (k < nPosNum / 2) ? tr("（对象）") : tr("（目标）");     // 20261005 ZJH 分离时注明哪一侧
        m_pPosTable->setItem(k, 0, readOnlyItem(strPosName));                                // 20261005 ZJH 第 0 列
        const QString strStation = oPos.value(QStringLiteral("station")).toString();         // 20261005 ZJH 映射的 Quartz 工位
        // 20261005 ZJH Quartz 工位下拉
        auto* pStation = new QComboBox(m_pPosTable);                                         // 20261005 ZJH 新下拉
        pStation->addItem(tr("（未映射）"), QString());                                      // 20261005 ZJH 首项：不映射
        for (const QString& s : lstStations) pStation->addItem(s, s);                        // 20261005 ZJH 方案里的工位
        if (!strStation.isEmpty() && pStation->findData(strStation) < 0) pStation->addItem(tr("%1（方案里没有）").arg(strStation), strStation);   // 20261005 ZJH 指着方案里没有的：照原样列出
        pStation->setCurrentIndex(std::max(0, pStation->findData(strStation)));              // 20261005 ZJH 选中当前
        pStation->setEnabled(bEditable);                                                     // 20261005 ZJH 可不可改
        connect(pStation, &QComboBox::activated, pStation, [this, nWs, k, pStation](int) {   // 20261005 ZJH 用户亲手选了工位
            m_pModel->setPositionValue(nWs, k, alignPositionColumnPath(AlignPosCol::Station), QJsonValue(pStation->currentData().toString()));   // 20261005 ZJH 写草稿
            schedulePositionRebuild();   // 20261005 ZJH 换了工位：节点下拉要换成新工位的节点（推迟一拍，别在下拉自己的信号里删它）
        });
        m_pPosTable->setCellWidget(k, static_cast<int>(AlignPosCol::Station) + 1, pStation);   // 20261005 ZJH 放进格子
        // 20261005 ZJH 相机号
        auto* pCam = new QSpinBox(m_pPosTable);                                // 20261005 ZJH 新框
        pCam->setRange(0, nCamNum - 1);                                        // 20261005 ZJH 0..相机数−1
        pCam->setValue(oPos.value(QStringLiteral("camIndex")).toInt(0));       // 20261005 ZJH 初值
        pCam->setKeyboardTracking(false);                                      // 20261005 ZJH 回车 / 离开才算
        pCam->setEnabled(bEditable);                                           // 20261005 ZJH 可不可改
        connect(pCam, &QSpinBox::valueChanged, pCam, [this, nWs, k](int n) {   // 20261005 ZJH 改了
            m_pModel->setPositionValue(nWs, k, alignPositionColumnPath(AlignPosCol::CamIndex), QJsonValue(n));   // 20261005 ZJH 写草稿
        });
        m_pPosTable->setCellWidget(k, static_cast<int>(AlignPosCol::CamIndex) + 1, pCam);   // 20261005 ZJH 放进格子
        // 20261005 ZJH 使能（没映射时缺省使能）
        auto* pEnabled = new QCheckBox(m_pPosTable);                                                         // 20261005 ZJH 新框
        pEnabled->setChecked(oPos.isEmpty() ? true : oPos.value(QStringLiteral("enabled")).toBool(true));   // 20261005 ZJH 初值
        pEnabled->setEnabled(bEditable);                                                                     // 20261005 ZJH 可不可改
        connect(pEnabled, &QCheckBox::toggled, pEnabled, [this, nWs, k](bool b) {                            // 20261005 ZJH 勾了
            m_pModel->setPositionValue(nWs, k, alignPositionColumnPath(AlignPosCol::Enabled), QJsonValue(b));   // 20261005 ZJH 写草稿
        });
        m_pPosTable->setCellWidget(k, static_cast<int>(AlignPosCol::Enabled) + 1, pEnabled);   // 20261005 ZJH 放进格子
        // 20261005 ZJH 三类 Mark：节点下拉 + 候补数
        const QStringList lstNodes = m_pModel->nodeNames(strStation);   // 20261005 ZJH 这个工位的节点
        const AlignPosCol aeNode[3] = {AlignPosCol::TargetNode, AlignPosCol::ObjectNode, AlignPosCol::CalibNode};   // 20261005 ZJH 节点列
        const AlignPosCol aeCand[3] = {AlignPosCol::TargetCand, AlignPosCol::ObjectCand, AlignPosCol::CalibCand};   // 20261005 ZJH 候补列
        for (int r = 0; r < 3; ++r) {   // 20261005 ZJH 目标 / 对象 / 标定，边界 = 3
            const QString strNodePath = alignPositionColumnPath(aeNode[r]);       // 20261005 ZJH 节点路径
            const QString strCandPath = alignPositionColumnPath(aeCand[r]);       // 20261005 ZJH 候补路径
            const QString strNode = alignJsonGet(oPos, strNodePath).toString();   // 20261005 ZJH 当前节点
            auto* pNode = new QComboBox(m_pPosTable);                             // 20261005 ZJH 节点下拉
            pNode->addItem(tr("（不做）"), QString());                            // 20261005 ZJH 首项：这一类不做
            for (const QString& s : lstNodes) pNode->addItem(s, s);              // 20261005 ZJH 工位里的节点
            if (!strNode.isEmpty() && pNode->findData(strNode) < 0) pNode->addItem(tr("%1（工位里没有）").arg(strNode), strNode);   // 20261005 ZJH 照原样列出
            pNode->setCurrentIndex(std::max(0, pNode->findData(strNode)));       // 20261005 ZJH 选中当前
            pNode->setEnabled(bEditable);                                        // 20261005 ZJH 可不可改
            connect(pNode, &QComboBox::activated, pNode, [this, nWs, k, strNodePath, pNode](int) {   // 20261005 ZJH 用户亲手选了节点
                m_pModel->setPositionValue(nWs, k, strNodePath, QJsonValue(pNode->currentData().toString()));   // 20261005 ZJH 写草稿
            });
            m_pPosTable->setCellWidget(k, static_cast<int>(aeNode[r]) + 1, pNode);   // 20261005 ZJH 放进格子
            auto* pCand = new QSpinBox(m_pPosTable);                                 // 20261005 ZJH 候补数框
            pCand->setRange(0, 4);                                                   // 20261005 ZJH 候补 M1..M4
            pCand->setValue(alignJsonGet(oPos, strCandPath).toInt(0));               // 20261005 ZJH 初值
            pCand->setKeyboardTracking(false);                                       // 20261005 ZJH 回车 / 离开才算
            pCand->setEnabled(bEditable);                                            // 20261005 ZJH 可不可改
            connect(pCand, &QSpinBox::valueChanged, pCand, [this, nWs, k, strCandPath](int n) {   // 20261005 ZJH 改了
                m_pModel->setPositionValue(nWs, k, strCandPath, QJsonValue(n));                    // 20261005 ZJH 写草稿
            });
            m_pPosTable->setCellWidget(k, static_cast<int>(aeCand[r]) + 1, pCand);   // 20261005 ZJH 放进格子
        }
        // 20261007 ZJH P2-5a「改模板 ▾」：这个位置映射的目标 / 对象 / 标定 / 虚拟对象节点各一项，点了跳到调机态编辑区就地改（不弹窗）
        auto* pBtnTpl = new QToolButton(m_pPosTable);                                // 20261007 ZJH 按钮
        pBtnTpl->setText(tr("改模板"));                                                             // 20261007 ZJH 按钮字
        pBtnTpl->setPopupMode(QToolButton::InstantPopup);                            // 20261007 ZJH 点就出菜单
        auto* pMenuTpl = new QMenu(pBtnTpl);                                         // 20261007 ZJH 菜单
        // 20261007 ZJH P2-5a 评审 m4：入口取**已经写进方案**的映射（与对位面板右键同一个 bvTemplateEntries），不取草稿——
        // 草稿里刚改、还没停手生效的映射，编辑区里未必有那个节点、产线也还没按它装
        for (const BvTemplateEntry& e : bvTemplateEntries(m_pModel->appliedAlign(), m_pModel->workstationName(nWs))) {   // 20261007 ZJH 这个 BV 工位的全部入口
            if (e.nPosition != k) continue;                                          // 20261007 ZJH 只列这个位置的
            const QString strEntStation = e.strStation;                              // 20261007 ZJH 拷工位名（建菜单时定下，不到点现查）
            const QString strEntNode = e.strNode;                                    // 20261007 ZJH 拷节点名
            QAction* pAct = pMenuTpl->addAction(tr("%1（%2）").arg(e.strKind, strEntNode));       // 20261007 ZJH 一项：类别（节点名）
            connect(pAct, &QAction::triggered, this, [this, strEntStation, strEntNode] { emit templateEditRequested(strEntStation, strEntNode); });  // 20261007 ZJH 点了交给组合根
        }
        pBtnTpl->setMenu(pMenuTpl);                                                                 // 20261007 ZJH 挂菜单
        pBtnTpl->setEnabled(!pMenuTpl->actions().isEmpty());                         // 20261007 ZJH 方案里这个位置没映射节点：灰
        pBtnTpl->setToolTip(pMenuTpl->actions().isEmpty() && !strStation.isEmpty()                  // 20261007 ZJH 草稿里映射了、方案里还没有
                                ? tr("这个位置的映射还没写进方案（停手片刻生效）：生效之后才能改模板")
                                : tr("切到调机态，编辑区跳到这个位置的定位节点，「BV 模板」条预选对位当前品种的模板 0（框选 / 训练 / 改参数即写回）"));  // 20261007 ZJH 悬停说明
        m_pPosTable->setCellWidget(k, nTplCol, pBtnTpl);                             // 20261007 ZJH 放进末列
    }
    m_pPosTable->resizeColumnsToContents();   // 20261005 ZJH 填完量一次列宽
}

// 20261031 ZJH 结构字段被改：写草稿，被拒就退回，有连带的排重建
void AlignWindow::onStructureCommit(const QString& strPath, const QJsonValue& value, bool bSystem) {
    if (m_bRebuilding) return;   // 20261005 ZJH 建编辑器期间的信号不算
    const int nWs = currentWs();  // 20261005 ZJH 选中的工位
    if (bSystem) {               // 20261005 ZJH 系统级
        if (!m_pModel->setSystemValue(strPath, value)) {   // 20261005 ZJH 被拒：编辑器退回原值
            scheduleStructureRebuild();                    // 20261031 ZJH 推迟一拍重建，编辑器退回原值
            return;              // 20261031 ZJH 被拒：后面的连带刷新都不做
        }
        // 20261007 ZJH P2-5b μm 显示开关：品种页按新单位重摆（存储不动）
        if (strPath == QStringLiteral("change2um")) QTimer::singleShot(0, this, [this] { rebuildProductEditors(); });
        return;                  // 20261005 ZJH 系统级没有别的连带
    }
    if (!m_pModel->setWorkstationValue(nWs, strPath, value)) {   // 20261005 ZJH 被拒（没权限等）
        scheduleStructureRebuild();                               // 20261005 ZJH 编辑器退回原值
        return;                                                   // 20261005 ZJH 结束
    }
    // 20261005 ZJH 位置数 / 相机数 / 分离改了：位置映射表的行数、相机号范围、对象目标标注都要变
    if (strPath == QStringLiteral("posNum") || strPath == QStringLiteral("camNum") || strPath == QStringLiteral("targetObjectSeparate")) {
        schedulePositionRebuild();   // 20261005 ZJH 推迟一拍重建位置表
    }
    if (strPath == QStringLiteral("displayName")) refreshWsCombo();   // 20261005 ZJH 显示名进工位下拉
}

// 20261031 ZJH 「添加工位」：加成功就选中新加的那个
void AlignWindow::onAddWorkstation() {
    if (!m_pModel->addWorkstation()) return;                   // 20261005 ZJH 加（发 structureReloaded → 下拉与结构页重建）；失败模型已标红
    m_pWsCombo->setCurrentIndex(m_pWsCombo->count() - 1);      // 20261005 ZJH 选中新加的
}

// 20261031 ZJH 「删除工位」：先确认，点了删除才删
void AlignWindow::onRemoveWorkstation() {
    const int nWs = currentWs();   // 20261005 ZJH 选中的工位
    if (nWs < 0) return;           // 20261005 ZJH 没有
    // 20261031 ZJH 确认框：说清运行数据留在盘上不删
    QMessageBox box(QMessageBox::Question, tr("删除对位工位"),
                    tr("从方案里删除对位工位「%1」？\n它的运行数据（品种、标定）留在盘上不删，重新添加同名工位还能用。").arg(m_pModel->workstationTitle(nWs)),
                    QMessageBox::NoButton, this);                                 // 20261005 ZJH 确认框
    QPushButton* pYes = box.addButton(tr("删除"), QMessageBox::AcceptRole);       // 20261005 ZJH 显式中文按钮（进程没装 Qt 自带的翻译）
    setButtonTone(pYes, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：确认框里的「删除」红描边红字，与「取消」分得开
    QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);        // 20261005 ZJH 取消
    box.setDefaultButton(pNo);    // 20261005 ZJH 缺省取消
    box.setEscapeButton(pNo);     // 20261005 ZJH Esc / × = 取消
    box.exec();                   // 20261005 ZJH 问
    if (box.clickedButton() != pYes) return;   // 20261005 ZJH 没点删除
    m_pModel->removeWorkstation(nWs);          // 20261005 ZJH 删
}

// ============================================================================
// 20261005 ZJH 品种页
// ============================================================================

QWidget* AlignWindow::buildProductPage() {
    auto* pPage = new QWidget(this);          // 20261005 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);      // 20261005 ZJH 竖排
    // 20261005 ZJH 页说明——20261028 ZJH P3-h：挪到页签「品种」上的 ⓘ（构造函数里 addTabInfoTip）
    auto* pSplit = new QSplitter(Qt::Horizontal, pPage);   // 20261005 ZJH 左：品种列表；右：参数
    auto* pLeft = new QWidget(pSplit);                     // 20261005 ZJH 左栏
    auto* pLeftLay = new QVBoxLayout(pLeft);               // 20261005 ZJH 左栏竖排
    pLeftLay->setContentsMargins(0, 0, 0, 0);              // 20261005 ZJH 不留边
    m_pProductList = new QListWidget(pLeft);               // 20261005 ZJH 品种列表
    pLeftLay->addWidget(m_pProductList, 1);                // 20261005 ZJH 吃满
    m_pBtnSetCurrent = new QPushButton(tr("设为当前品种"), pLeft);   // 20261005 ZJH 切品种按钮
    pLeftLay->addWidget(m_pBtnSetCurrent);                 // 20261005 ZJH 摆在列表下
    // 20261005 ZJH 换了选中品种：推迟一拍重建右侧（列表自己的信号里不删控件）
    connect(m_pProductList, &QListWidget::currentRowChanged, this, [this] { QTimer::singleShot(0, this, [this] { rebuildProductEditors(); }); });
    connect(m_pBtnSetCurrent, &QPushButton::clicked, this, [this] { onSetCurrentProduct(); });   // 20261005 ZJH 点了切品种
    auto* pRight = new QSplitter(Qt::Vertical, pSplit);    // 20261005 ZJH 右：上字段、下四张表
    m_pProductScroll = new QScrollArea(pRight);            // 20261005 ZJH 字段区
    m_pProductScroll->setWidgetResizable(true);            // 20261005 ZJH 内容随宽度伸缩
    m_pProductScroll->setWidget(new QWidget());            // 20261005 ZJH 先放个空的
    auto* pTables = new QTabWidget(pRight);                // 20261005 ZJH 四张表的页签
    const auto fnMakeTable = [this](QWidget* pParent, const QStringList& lstHeaders) {   // 20261005 ZJH 建一张可编辑数值表
        auto* pTable = new QTableWidget(0, static_cast<int>(lstHeaders.size()), pParent);   // 20261005 ZJH 新表
        pTable->setHorizontalHeaderLabels(lstHeaders);                                     // 20261005 ZJH 表头
        pTable->verticalHeader()->setVisible(false);                                       // 20261005 ZJH 不要行号
        pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);        // 20261005 ZJH 填完量一次（别用 ResizeToContents）
        pTable->horizontalHeader()->setStretchLastSection(true);                          // 20261005 ZJH 最后一列吃剩余
        connect(pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) { onOffsetItemChanged(pItem); });   // 20261005 ZJH 一格改了
        return pTable;                                                                     // 20261005 ZJH 返回新表
    };
    const QStringList lstOffsetHeaders{tr("组"), QStringLiteral("X mm"), QStringLiteral("Y mm"), QStringLiteral("θ °"), tr("备注")};   // 20261005 ZJH 补偿表头
    const QStringList lstPlainHeaders{tr("组"), QStringLiteral("X mm"), QStringLiteral("Y mm"), QStringLiteral("θ °")};               // 20261005 ZJH 下料 / 固定补偿表头
    m_pOffsetTable = fnMakeTable(pTables, lstOffsetHeaders);                              // 20261005 ZJH 补偿 0..25
    m_pBenchTable = fnMakeTable(pTables, lstPlainHeaders);                                // 20261005 ZJH 下料补偿
    m_pFixTable = fnMakeTable(pTables, lstPlainHeaders);                                  // 20261005 ZJH 目标固定补偿
    m_pCameraTable = fnMakeTable(pTables, {tr("相机号"), tr("曝光 µs"), tr("增益")});     // 20261005 ZJH 品种级相机（20261026 ZJH P2-c4：曝光显示 µs，存盘照旧 ms）
    pTables->addTab(m_pOffsetTable, tr("补偿 0..25"));     // 20261005 ZJH 页签 0
    pTables->addTab(m_pBenchTable, tr("下料补偿"));        // 20261005 ZJH 页签 1
    pTables->addTab(m_pFixTable, tr("目标固定补偿"));      // 20261005 ZJH 页签 2
    pTables->addTab(m_pCameraTable, tr("品种级曝光"));     // 20261005 ZJH 页签 3
    pSplit->setStretchFactor(0, 1);                        // 20261005 ZJH 左栏窄
    pSplit->setStretchFactor(1, 4);                        // 20261005 ZJH 右栏宽
    pLay->addWidget(pSplit, 1);                            // 20261005 ZJH 吃满剩余高度
    m_pLblProduct = new QLabel(pPage);                     // 20261005 ZJH 状态行
    m_pLblProduct->setWordWrap(true);                      // 20261005 ZJH 折行
    pLay->addWidget(m_pLblProduct);                        // 20261005 ZJH 摆在最下
    return pPage;                                          // 20261005 ZJH 返回页
}

// 20261031 ZJH 品种列表选中的品种（没选中为 -1）
int AlignWindow::currentProduct() const {
    const QListWidgetItem* pItem = m_pProductList->currentItem();   // 20261005 ZJH 选中项
    return pItem ? pItem->data(Qt::UserRole).toInt() : -1;          // 20261005 ZJH data = 品种下标；没选中 −1
}

// 20261031 ZJH 只刷品种列表的文字（改名、当前标注），不动选中、不重建编辑器
void AlignWindow::refreshProductListTexts() {
    const auto pTable = m_pModel->products(currentWs());   // 20261005 ZJH 品种表快照
    if (!pTable) return;                                   // 20261005 ZJH 没有
    for (int r = 0; r < m_pProductList->count(); ++r) {    // 20261005 ZJH 逐项，边界 = 列表项数
        QListWidgetItem* pItem = m_pProductList->item(r);  // 20261005 ZJH 这一项
        const int i = pItem->data(Qt::UserRole).toInt();   // 20261005 ZJH 品种下标
        if (i < 0 || i >= pTable->vecProducts.size()) continue;   // 20261005 ZJH 防御：越界跳过
        pItem->setText(productItemText(i, pTable->vecProducts.at(i).strName, i == pTable->nCurrentIndex, tr("（当前）")));   // 20261005 ZJH 只换文字（不动选中、不重建编辑器）
    }
}

// 20261031 ZJH 刷新品种页：重填品种列表并选回原来那个，再重建右侧编辑器
void AlignWindow::refreshProductPage() {
    const int nWs = currentWs();                                  // 20261005 ZJH 选中的工位
    const int nOldSel = currentProduct();                         // 20261005 ZJH 原来选中的品种
    const QString strProblem = m_pModel->storeProblem(nWs);       // 20261005 ZJH 运行数据能不能用
    const auto pTable = m_pModel->products(nWs);                  // 20261005 ZJH 品种表快照
    {
        const QSignalBlocker blocker(m_pProductList);             // 20261005 ZJH 重填时不触发换品种
        m_pProductList->clear();                                  // 20261005 ZJH 清空
        if (pTable) {                                             // 20261005 ZJH 有品种表
            for (int i = 0; i < pTable->vecProducts.size(); ++i) {   // 20261005 ZJH 逐个品种，边界 = 品种数
                // 20261031 ZJH 一项「NNN 名称」，当前品种带标注
                auto* pItem = new QListWidgetItem(productItemText(i, pTable->vecProducts.at(i).strName, i == pTable->nCurrentIndex, tr("（当前）")),
                                                  m_pProductList);   // 20261005 ZJH 一项「NNN 名称」
                pItem->setData(Qt::UserRole, i);                  // 20261005 ZJH 品种下标
            }
            const int nSel = (nOldSel >= 0 && nOldSel < m_pProductList->count()) ? nOldSel : pTable->nCurrentIndex;   // 20261005 ZJH 选回原来的，否则当前品种
            if (nSel >= 0 && nSel < m_pProductList->count()) m_pProductList->setCurrentRow(nSel);                     // 20261005 ZJH 选中
        }
    }
    m_pBtnSetCurrent->setEnabled(pTable && m_pModel->canEdit() && !m_pModel->engineRunning());   // 20261005 ZJH 切品种只在停着时
    if (!strProblem.isEmpty()) {   // 20261005 ZJH 不能用：说明原因
        m_strProductText = strProblem;                            // 20261005 ZJH 记下文字
        m_eProductTone = AlignTone::Warn;                         // 20261005 ZJH 琥珀
        setStatus(m_pLblProduct, strProblem, AlignTone::Warn);    // 20261005 ZJH 显示
    }
    rebuildProductEditors();       // 20261005 ZJH 右侧编辑器
}

// 20261031 ZJH 重建选中品种的字段编辑器与四张表（字段区整块换新）
void AlignWindow::rebuildProductEditors() {
    const int nWs = currentWs();                                   // 20261005 ZJH 工位
    const int nProduct = currentProduct();                         // 20261005 ZJH 品种
    const QJsonObject joProduct = m_pModel->productJson(nWs, nProduct);   // 20261005 ZJH 品种 JSON（不能用 / 越界为空）
    const bool bEditable = !joProduct.isEmpty() && m_pModel->canEdit() && m_pModel->storeProblem(nWs).isEmpty();   // 20261005 ZJH 能不能改
    auto* pInner = new QWidget();                                  // 20261005 ZJH 新的字段区
    auto* pV = new QVBoxLayout(pInner);                            // 20261005 ZJH 竖排
    if (joProduct.isEmpty()) {                                     // 20261005 ZJH 没有品种可显示
        // 20261005 ZJH 一句说明；20261028 ZJH P3-g（审核 V12）：改成空状态（图标 + 标题 + 说明）
        auto* pEmpty = new EmptyState(pInner);   // 20261028 ZJH P3-g：空状态（随字段区一起重建）
        pEmpty->setContent(QString::fromLatin1(icons::kInbox), tr("没有可显示的品种"), tr("先选一个对位工位；它的品种表读不开时看上面的提示"));   // 20261028 ZJH 图标 + 标题 + 说明
        pV->addWidget(pEmpty);   // 20261028 ZJH 摆进字段区
    } else {                                                       // 20261005 ZJH 有品种：按字段表摆
        // 20261007 ZJH P2-5b μm 显示（Change2um，UI-17 / R-39）：要换算的字段按 μm 摆（范围 × 1000、2 位小数），显示值 = 存储 × 1000；
        // 提交时 ÷ 1000 再写（存储与补偿上限判定始终是 mm，修正 BV Q9 的单位错配）
        const bool bUm = m_pModel->umDisplay();   // 20261007 ZJH 显示单位
        QJsonObject joShown = joProduct;          // 20261007 ZJH 显示用的一份
        QVector<AlignFieldSpec> vecSpecs;         // 20261007 ZJH 按显示单位改写过的字段表
        // 20261031 ZJH 逐个品种字段：按显示单位改写规格与显示值
        for (const AlignFieldSpec& s : alignProductFieldSpecs()) {
            vecSpecs.push_back(alignFieldForDisplay(s, bUm));               // 20261007 ZJH 范围 / 小数位 / 单位
            const QJsonValue v = alignJsonGet(joProduct, s.strPath);        // 20261007 ZJH 存储值
            // 20261007 ZJH 要换算的：显示值 × 1000
            if (bUm && alignUmScaledPath(s.strPath) && v.isDouble()) alignJsonSet(&joShown, s.strPath, QJsonValue(alignToDisplay(s.strPath, v.toDouble(), true)), nullptr);
        }
        for (const auto& group : groupSpecs(vecSpecs)) {   // 20261005 ZJH 逐组
            auto* pBox = new QGroupBox(group.first, pInner);              // 20261005 ZJH 分组框
            auto* pGrid = new QGridLayout(pBox);                          // 20261005 ZJH 网格
            int nRow = 0;                                                 // 20261005 ZJH 行号
            // 20261031 ZJH 摆这一组的编辑器，用户改了值换回存储单位再写
            addFieldEditors(pGrid, &nRow, group.second, joShown, bEditable, [this, nWs, nProduct, bUm](const QString& strPath, const QJsonValue& vShown) {
                // 20261007 ZJH P2-5b 显示值换回存储值（μm → mm；不换算的原样）
                const QJsonValue v = vShown.isDouble() ? QJsonValue(alignFromDisplay(strPath, vShown.toDouble(), bUm)) : vShown;
                m_bOwnProductEdit = true;                                       // 20261005 ZJH 接下来的 productsChanged 是本页自己引起的
                const bool bOk = m_pModel->setProductValue(nWs, nProduct, strPath, v);   // 20261005 ZJH 写
                m_bOwnProductEdit = false;                                      // 20261005 ZJH 复位
                if (!bOk) {                                                     // 20261005 ZJH 被拒：编辑器退回存着的值（推迟一拍）
                    QTimer::singleShot(0, this, [this] { rebuildProductEditors(); });   // 20261005 ZJH 下一拍重建
                }
            });
            pV->addWidget(pBox);                                          // 20261005 ZJH 进字段区
        }
    }
    pV->addStretch(1);                     // 20261005 ZJH 底部留空
    m_pProductScroll->setWidget(pInner);   // 20261005 ZJH 换上（旧的连编辑器一起删）
    fillOffsetTables(joProduct, bEditable);   // 20261005 ZJH 四张表
}

// 20261031 ZJH 填补偿、下料、目标固定补偿与品种级相机四张表（填表期间的改动不算用户的）
void AlignWindow::fillOffsetTables(const QJsonObject& joProduct, bool bEditable) {
    m_bFillingTables = true;   // 20261005 ZJH 填表期间 itemChanged 不算用户改动
    const bool bUm = m_pModel->umDisplay();   // 20261007 ZJH P2-5b μm 显示（补偿 0..25 的 X / Y；下料 / 目标固定补偿不换算）
    // 20261007 ZJH P2-5b 补偿表头跟着单位换（下料 / 目标固定补偿两张表不换）
    m_pOffsetTable->setHorizontalHeaderLabels({tr("组"), bUm ? QStringLiteral("X μm") : QStringLiteral("X mm"), bUm ? QStringLiteral("Y μm") : QStringLiteral("Y mm"),
                                               QStringLiteral("θ °"), tr("备注")});
    // 20261005 ZJH 一格数值：路径存进角色，能改才可编辑
    const auto fnNumItem = [bEditable, bUm](const QJsonObject& jo, const QString& strPath) {
        // 20261005 ZJH 6 位小数；20261007 ZJH P2-5b μm 模式下 X / Y 显示 × 1000、2 位，θ 4 位（07 §8.4）
        const double dShown = alignToDisplay(strPath, alignJsonGet(jo, strPath).toDouble(), bUm);
        // 20261031 ZJH 显示值按路径与单位定小数位
        auto* pItem = new QTableWidgetItem(QString::number(dShown, 'f', alignDisplayDecimals(strPath, bUm, kOffsetDecimals)));
        pItem->setData(kRolePath, strPath);                                       // 20261005 ZJH 路径
        if (!bEditable) pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);    // 20261005 ZJH 不能改
        return pItem;                                                             // 20261005 ZJH 返回
    };
    // 20261005 ZJH ---- 补偿 0（基础）+ 1..25 ----
    m_pOffsetTable->setRowCount(joProduct.isEmpty() ? 0 : quartz::align::kOffsetGroupCount + 1);   // 20261005 ZJH 26 行（没有品种 0 行）
    if (!joProduct.isEmpty()) {                                                                    // 20261005 ZJH 有品种才填
        m_pOffsetTable->setItem(0, 0, readOnlyItem(tr("0（基础）")));                               // 20261005 ZJH 基础补偿行名
        for (int a = 0; a < 3; ++a) m_pOffsetTable->setItem(0, a + 1, fnNumItem(joProduct, alignBaseOffsetPath(a)));   // 20261005 ZJH X / Y / θ
        m_pOffsetTable->setItem(0, 4, readOnlyItem(QString()));                                    // 20261005 ZJH 基础补偿没有备注
        for (int g = 0; g < quartz::align::kOffsetGroupCount; ++g) {                               // 20261005 ZJH 25 组，边界 = 25
            m_pOffsetTable->setItem(g + 1, 0, readOnlyItem(QString::number(g + 1)));               // 20261005 ZJH 组号从 1 起（BV 界面「补偿值 1..25」）
            for (int a = 0; a < 3; ++a) m_pOffsetTable->setItem(g + 1, a + 1, fnNumItem(joProduct, alignOffsetPath(AlignOffsetTable::Offset, g, a)));   // 20261005 ZJH X / Y / θ
            auto* pTip = new QTableWidgetItem(alignJsonGet(joProduct, QStringLiteral("offsetTips[%1]").arg(g)).toString());   // 20261005 ZJH 备注
            pTip->setData(kRolePath, QStringLiteral("offsetTips[%1]").arg(g));                     // 20261005 ZJH 路径
            if (!bEditable) pTip->setFlags(pTip->flags() & ~Qt::ItemIsEditable);                   // 20261005 ZJH 不能改
            m_pOffsetTable->setItem(g + 1, 4, pTip);                                               // 20261005 ZJH 放进表
        }
    }
    // 20261005 ZJH ---- 下料补偿 / 目标固定补偿 1..25 ----
    const QPair<QTableWidget*, AlignOffsetTable> aTables[2] = {{m_pBenchTable, AlignOffsetTable::Bench}, {m_pFixTable, AlignOffsetTable::TargetFix}};   // 20261005 ZJH 两张表
    for (const auto& t : aTables) {   // 20261005 ZJH 逐张
        t.first->setRowCount(joProduct.isEmpty() ? 0 : quartz::align::kOffsetGroupCount);   // 20261005 ZJH 25 行
        if (joProduct.isEmpty()) continue;                                                  // 20261005 ZJH 没有品种不填
        for (int g = 0; g < quartz::align::kOffsetGroupCount; ++g) {                        // 20261005 ZJH 25 组
            t.first->setItem(g, 0, readOnlyItem(QString::number(g + 1)));                   // 20261005 ZJH 组号
            for (int a = 0; a < 3; ++a) t.first->setItem(g, a + 1, fnNumItem(joProduct, alignOffsetPath(t.second, g, a)));   // 20261005 ZJH X / Y / θ
        }
    }
    // 20261005 ZJH ---- 品种级相机（Camera.xml；没有就是切品种不改相机）----
    const QJsonArray arrCams = joProduct.value(QStringLiteral("cameras")).toArray();   // 20261005 ZJH 相机参数
    m_pCameraTable->setRowCount(static_cast<int>(arrCams.size()));                     // 20261005 ZJH 每台一行
    for (int i = 0; i < arrCams.size(); ++i) {                                         // 20261005 ZJH 逐台，边界 = 台数
        m_pCameraTable->setItem(i, 0, readOnlyItem(QString::number(arrCams.at(i).toObject().value(QStringLiteral("cam")).toInt())));   // 20261005 ZJH 相机号
        m_pCameraTable->setItem(i, 1, fnNumItem(joProduct, QStringLiteral("cameras[%1].shutter").arg(i)));   // 20261005 ZJH 曝光
        m_pCameraTable->setItem(i, 2, fnNumItem(joProduct, QStringLiteral("cameras[%1].gain").arg(i)));      // 20261005 ZJH 增益
    }
    m_pCameraTable->setToolTip(arrCams.isEmpty() ? tr("这个品种没有品种级相机参数：切品种时不改相机") : QString());   // 20261005 ZJH 空表时说明
    // 20261026 ZJH P2-c4 评审：曝光列表头说清单位（显示 µs、存盘照 BV 的 ms）
    if (QTableWidgetItem* pHead = m_pCameraTable->horizontalHeaderItem(1)) pHead->setToolTip(tr("显示 µs（与设备窗口一致）；存盘照 BetterVision 的 ms"));
    for (QTableWidget* pT : {m_pOffsetTable, m_pBenchTable, m_pFixTable, m_pCameraTable}) pT->resizeColumnsToContents();   // 20261005 ZJH 填完量一次
    m_bFillingTables = false;   // 20261005 ZJH 填完
}

// 20261031 ZJH 补偿类表格一格被改：解析、写回，不论成败都按存着的值重填
void AlignWindow::onOffsetItemChanged(QTableWidgetItem* pItem) {
    if (m_bFillingTables || !pItem) return;                  // 20261005 ZJH 填表期间不算
    const QString strPath = pItem->data(kRolePath).toString();   // 20261005 ZJH 路径
    if (strPath.isEmpty()) return;                           // 20261005 ZJH 不是可改的格
    const int nWs = currentWs();                             // 20261005 ZJH 工位
    const int nProduct = currentProduct();                   // 20261005 ZJH 品种
    // 20261005 ZJH 按存着的值重填一次（推迟一拍，别在 itemChanged 里改表；这一拍里换了品种就不用填）
    const auto fnRefill = [this, nWs, nProduct] {
        // 20261031 ZJH 推迟一拍再重填（别在改表的信号里改表）
        QTimer::singleShot(0, this, [this, nWs, nProduct] {
            if (nWs != currentWs() || nProduct != currentProduct()) return;   // 20261005 ZJH 已经换了品种
            fillOffsetTables(m_pModel->productJson(nWs, nProduct), m_pModel->canEdit() && m_pModel->storeProblem(nWs).isEmpty());   // 20261005 ZJH 重填
        });
    };
    QJsonValue value;                                        // 20261005 ZJH 新值
    if (strPath.startsWith(QStringLiteral("offsetTips"))) {  // 20261005 ZJH 备注：文本
        value = QJsonValue(pItem->text());                   // 20261005 ZJH 原样
    } else {                                                 // 20261005 ZJH 数值
        bool bOk = false;                                    // 20261005 ZJH 解析成功没有
        const double d = pItem->text().trimmed().toDouble(&bOk);   // 20261005 ZJH 解析
        if (!bOk) {                                          // 20261005 ZJH 不是数字：退回（BV 同样回退到上次的合法值），状态行说一句
            m_strProductText = tr("「%1」不是数字，已退回").arg(pItem->text());   // 20261005 ZJH 记下文字
            m_eProductTone = AlignTone::Ng;                  // 20261005 ZJH 红
            setStatus(m_pLblProduct, m_strProductText, AlignTone::Ng);   // 20261005 ZJH 显示
            fnRefill();                                      // 20261005 ZJH 退回原值
            return;                                          // 20261005 ZJH 不写
        }
        value = QJsonValue(alignFromDisplay(strPath, d, m_pModel->umDisplay()));   // 20261005 ZJH 数值（20261007 ZJH P2-5b μm 显示时换回 mm 再写：上限按 mm 判）
    }
    m_bOwnProductEdit = true;                                // 20261005 ZJH 接下来的 productsChanged 是本页自己引起的
    m_pModel->setProductValue(nWs, nProduct, strPath, value);   // 20261005 ZJH 写（成败都已在状态行说了）
    m_bOwnProductEdit = false;                               // 20261005 ZJH 复位
    fnRefill();   // 20261005 ZJH 不论成败都按存着的值重填：成功时把显示规整成 6 位小数，失败时退回原值
}

// 20261031 ZJH 「设为当前品种」：交逻辑层切换
void AlignWindow::onSetCurrentProduct() {
    m_pModel->setCurrentProduct(currentWs(), currentProduct());   // 20261005 ZJH 切（成败都在状态行说；成功发 productsChanged 刷新列表）
}

// ============================================================================
// 20261005 ZJH 标定页
// ============================================================================

QWidget* AlignWindow::buildCalibPage() {
    auto* pPage = new QWidget(this);              // 20261005 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);          // 20261005 ZJH 竖排
    auto* pBar = new QHBoxLayout();               // 20261005 ZJH 顶上一行：品种、位置
    pBar->addWidget(new QLabel(tr("品种"), pPage));   // 20261005 ZJH 标签
    m_pCalibProduct = new QComboBox(pPage);       // 20261005 ZJH 品种下拉
    m_pCalibProduct->setMinimumContentsLength(16);   // 20261005 ZJH 宽度下限
    pBar->addWidget(m_pCalibProduct);             // 20261005 ZJH 摆上
    pBar->addWidget(new QLabel(tr("位置"), pPage));   // 20261005 ZJH 标签
    m_pCalibSlot = new QComboBox(pPage);          // 20261005 ZJH 槽下拉
    m_pCalibSlot->setMinimumContentsLength(10);   // 20261005 ZJH 宽度下限
    pBar->addWidget(m_pCalibSlot);                // 20261005 ZJH 摆上
    pBar->addStretch(1);                          // 20261005 ZJH 右边留空
    pLay->addLayout(pBar);                        // 20261005 ZJH 进页
    m_pLblCalibSummary = new QLabel(pPage);       // 20261005 ZJH 摘要 / 没标定提示
    m_pLblCalibSummary->setWordWrap(true);        // 20261005 ZJH 折行
    pLay->addWidget(m_pLblCalibSummary);          // 20261005 ZJH 摆上
    auto* pSplit = new QSplitter(Qt::Horizontal, pPage);   // 20261005 ZJH 左信息表、右像点表
    m_pCalibTable = new QTableWidget(0, 3, pSplit);   // 20261005 ZJH 项 / 值 / 判定
    m_pCalibTable->setHorizontalHeaderLabels({tr("项"), tr("值"), tr("判定")});   // 20261005 ZJH 表头
    setupReadOnlyTable(m_pCalibTable);            // 20261005 ZJH 只读设置
    m_pPointTable = new QTableWidget(0, 2, pSplit);   // 20261005 ZJH 12 个像点
    m_pPointTable->setHorizontalHeaderLabels({tr("走位点"), tr("像点 (u, v) px")});   // 20261005 ZJH 表头
    setupReadOnlyTable(m_pPointTable);            // 20261005 ZJH 只读设置
    pSplit->setStretchFactor(0, 3);               // 20261005 ZJH 信息表宽
    pSplit->setStretchFactor(1, 1);               // 20261005 ZJH 像点表窄
    pLay->addWidget(pSplit, 1);                   // 20261005 ZJH 吃满
    connect(m_pCalibProduct, &QComboBox::currentIndexChanged, this, [this] { refreshCalibView(); });   // 20261005 ZJH 换品种重填
    connect(m_pCalibSlot, &QComboBox::currentIndexChanged, this, [this] { refreshCalibView(); });      // 20261005 ZJH 换槽重填
    return pPage;                                 // 20261005 ZJH 返回页
}

// 20261031 ZJH 重填标定页的品种下拉与槽下拉，尽量选回原来那个
void AlignWindow::refreshCalibProducts() {
    const int nWs = currentWs();                                // 20261005 ZJH 工位
    const auto pTable = m_pModel->products(nWs);                // 20261005 ZJH 品种表
    {
        const QSignalBlocker blockP(m_pCalibProduct);           // 20261005 ZJH 重填不触发
        const QSignalBlocker blockS(m_pCalibSlot);              // 20261005 ZJH 重填不触发
        const int nOldProduct = m_pCalibProduct->currentData().isValid() ? m_pCalibProduct->currentData().toInt() : -1;   // 20261005 ZJH 原来选的品种
        const int nOldSlot = m_pCalibSlot->currentData().isValid() ? m_pCalibSlot->currentData().toInt() : 0;            // 20261005 ZJH 原来选的槽
        m_pCalibProduct->clear();                               // 20261005 ZJH 清空
        m_pCalibSlot->clear();                                  // 20261005 ZJH 清空
        if (pTable) {   // 20261005 ZJH 有品种表
            for (int i = 0; i < pTable->vecProducts.size(); ++i) {   // 20261005 ZJH 逐个品种
                m_pCalibProduct->addItem(productItemText(i, pTable->vecProducts.at(i).strName, i == pTable->nCurrentIndex, tr("（当前）")), i);   // 20261005 ZJH 一项
            }
            const int nSel = m_pCalibProduct->findData(nOldProduct >= 0 ? nOldProduct : pTable->nCurrentIndex);   // 20261005 ZJH 选回或选当前
            m_pCalibProduct->setCurrentIndex(std::max(0, nSel));   // 20261005 ZJH 选中
        }
        const int nPosNum = m_pModel->workstationPosNum(nWs);   // 20261005 ZJH 位置数
        const int nExt = m_pModel->draftWorkstation(nWs).value(QStringLiteral("calibExtensionNum")).toInt(0);   // 20261005 ZJH 扩展数
        for (int c = 0; c < nPosNum * (1 + nExt); ++c) {        // 20261005 ZJH 每个槽一项（S-CFG-15：N ×（1 + 扩展数））
            m_pCalibSlot->addItem(alignCalibSlotTitle(c, nPosNum), c);   // 20261005 ZJH 「位置 k」
        }
        m_pCalibSlot->setCurrentIndex(std::max(0, m_pCalibSlot->findData(nOldSlot)));   // 20261005 ZJH 选回
    }
    refreshCalibView();   // 20261005 ZJH 重填两张表
}

// 20261031 ZJH 按选中的品种与槽重填标定信息表与像点表
void AlignWindow::refreshCalibView() {
    if (!m_pCalibTable) return;   // 20261005 ZJH 还没建好
    const int nWs = currentWs();  // 20261005 ZJH 工位
    const int nProduct = m_pCalibProduct->currentData().isValid() ? m_pCalibProduct->currentData().toInt() : -1;   // 20261005 ZJH 品种
    const int nSlot = m_pCalibSlot->currentData().isValid() ? m_pCalibSlot->currentData().toInt() : -1;            // 20261005 ZJH 槽
    const auto pRec = m_pModel->calib(nWs, nProduct);        // 20261005 ZJH 标定快照
    const QString strProblem = m_pModel->storeProblem(nWs);  // 20261005 ZJH 运行数据能不能用
    m_pLblCalibSummary->setText(strProblem.isEmpty() ? alignCalibSummary(pRec.get()) : strProblem);   // 20261005 ZJH 摘要或原因
    QVector<AlignInfoRow> vecRows;                           // 20261005 ZJH 信息行
    QVector<AlignInfoRow> vecPoints;                         // 20261005 ZJH 像点行
    if (pRec && nSlot >= 0) {                                // 20261005 ZJH 有标定记录、选了槽
        vecRows = alignCalibRows(*pRec, nSlot, m_pModel->workstationPosNum(nWs));   // 20261005 ZJH 四节信息
        if (nSlot < pRec->vecSlots.size() && pRec->vecSlots.at(nSlot).info.bValid) {   // 20261005 ZJH 标定过才有像点
            vecPoints = alignCalibPointRows(pRec->vecSlots.at(nSlot).info);           // 20261005 ZJH 12 个像点
        }
    }
    m_pCalibTable->clearSpans();                             // 20261005 ZJH 分节标题的合并格先清掉
    m_pCalibTable->setRowCount(static_cast<int>(vecRows.size()));   // 20261005 ZJH 行数
    for (int i = 0; i < vecRows.size(); ++i) {               // 20261005 ZJH 逐行，边界 = 行数
        const AlignInfoRow& r = vecRows.at(i);               // 20261005 ZJH 这一行
        auto* pItem = readOnlyItem(r.strItem);               // 20261005 ZJH 项名格
        if (r.bSection) {                                    // 20261005 ZJH 分节标题：加粗、跨三列
            QFont font = pItem->font();                      // 20261005 ZJH 当前字体
            font.setBold(true);                              // 20261005 ZJH 加粗
            pItem->setFont(font);                            // 20261005 ZJH 用上
            m_pCalibTable->setItem(i, 0, pItem);             // 20261005 ZJH 第 0 列
            m_pCalibTable->setItem(i, 1, readOnlyItem(QString()));   // 20261005 ZJH 空格
            m_pCalibTable->setItem(i, 2, readOnlyItem(QString()));   // 20261005 ZJH 空格
            m_pCalibTable->setSpan(i, 0, 1, 3);              // 20261005 ZJH 跨三列
            continue;                                        // 20261005 ZJH 下一行
        }
        m_pCalibTable->setItem(i, 0, pItem);                 // 20261005 ZJH 项名
        auto* pValue = readOnlyItem(r.strValue);             // 20261005 ZJH 值格
        auto* pVerdict = readOnlyItem(r.strVerdict);         // 20261005 ZJH 判定格
        if (r.strVerdict.isEmpty()) applyToneToItem(pValue, r.eTone);   // 20261005 ZJH 不判定的行（状态）给值上色
        applyToneToItem(pVerdict, r.eTone);                  // 20261005 ZJH 判定 OK 绿 / NG 红
        m_pCalibTable->setItem(i, 1, pValue);                // 20261005 ZJH 值
        m_pCalibTable->setItem(i, 2, pVerdict);              // 20261005 ZJH 判定
    }
    m_pPointTable->setRowCount(static_cast<int>(vecPoints.size()));   // 20261005 ZJH 像点行数
    for (int i = 0; i < vecPoints.size(); ++i) {             // 20261005 ZJH 12 个像点
        m_pPointTable->setItem(i, 0, readOnlyItem(vecPoints.at(i).strItem));    // 20261005 ZJH P k
        m_pPointTable->setItem(i, 1, readOnlyItem(vecPoints.at(i).strValue));   // 20261005 ZJH (u, v)
    }
    m_pCalibTable->resizeColumnsToContents();                // 20261005 ZJH 填完量一次
    m_pPointTable->resizeColumnsToContents();                // 20261005 ZJH 填完量一次
}

// ============================================================================
// 20261005 ZJH 导入页
// ============================================================================

QWidget* AlignWindow::buildImportPage() {
    auto* pPage = new QWidget(this);              // 20261005 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);          // 20261005 ZJH 竖排
    // 20261005 ZJH 页说明——20261028 ZJH P3-h：挪到页签「导入」上的 ⓘ（构造函数里 addTabInfoTip）
    auto* pRow = new QHBoxLayout();               // 20261005 ZJH 目录一行
    m_pImportDir = new QLineEdit(pPage);          // 20261005 ZJH 目录框
    m_pImportDir->setPlaceholderText(tr("…/BetterVision/Bin/x64/VSConfig"));   // 20261005 ZJH 提示
    auto* pBtnBrowse = new QPushButton(tr("选择…"), pPage);   // 20261005 ZJH 选目录
    pRow->addWidget(m_pImportDir, 1);             // 20261005 ZJH 目录框吃宽
    pRow->addWidget(pBtnBrowse);                  // 20261005 ZJH 按钮
    pLay->addLayout(pRow);                        // 20261005 ZJH 进页
    m_pImportAllow = new QCheckBox(tr("有暂不支持的功能时照样导入、只标记（迁移预演；引擎装配时仍会拒绝）"), pPage);   // 20261005 ZJH 预演开关
    pLay->addWidget(m_pImportAllow);              // 20261005 ZJH 摆上
    // 20261007 ZJH P2-5b（P2-4b 评审交来，D-183 / R-127）：修正开关「共用相机的位置各用自己的取图变换」，缺省关 = 照 BV
    m_pImportOwnTransfer = new QCheckBox(tr("共用一台相机的各位置用自己的取图变换（须重训模板、重做标定；不勾 = 照 BetterVision：后面的位置沿用前面位置变换好的图）"), pPage);
    // 20261031 ZJH 悬停说明：BV 里同相机各位置怎么取图，勾上之后要重做什么
    m_pImportOwnTransfer->setToolTip(tr("BetterVision 里同一台相机的后一个位置直接拿前一个位置旋转 / 镜像 / 预处理过的图（没开「搜索切曝光」时整套沿用第一个位置的），"
                                        "它的模板图与标定都在那个坐标系里。勾上则各位置按自己 CamDisp 的变换导入，从 BV 带来的模板与标定要重做（导入报告逐个点名）"));   // 20261007 ZJH 悬停说明
    pLay->addWidget(m_pImportOwnTransfer);        // 20261007 ZJH 摆上
    m_pBtnImport = new QPushButton(tr("导入"), pPage);   // 20261005 ZJH 导入按钮
    setButtonTone(m_pBtnImport, ButtonTone::Primary);    // 20261005 ZJH 这一页要做的那件事：主色
    auto* pBtnRow = new QHBoxLayout();            // 20261005 ZJH 按钮一行
    pBtnRow->addWidget(m_pBtnImport);             // 20261005 ZJH 摆上
    pBtnRow->addStretch(1);                       // 20261005 ZJH 右边留空
    pLay->addLayout(pBtnRow);                     // 20261005 ZJH 进页
    m_pLblImport = new QLabel(pPage);             // 20261005 ZJH 结论一句
    m_pLblImport->setWordWrap(true);              // 20261005 ZJH 折行
    pLay->addWidget(m_pLblImport);                // 20261005 ZJH 摆上
    m_pImportReport = new QPlainTextEdit(pPage);  // 20261005 ZJH 报告全文
    m_pImportReport->setReadOnly(true);           // 20261005 ZJH 只读
    m_pImportReport->setLineWrapMode(QPlainTextEdit::NoWrap);   // 20261005 ZJH 不折行（出处路径长）
    pLay->addWidget(m_pImportReport, 1);          // 20261005 ZJH 吃满
    connect(pBtnBrowse, &QPushButton::clicked, this, [this] { onBrowseImport(); });   // 20261005 ZJH 点了选目录
    connect(m_pBtnImport, &QPushButton::clicked, this, [this] { onRunImport(); });    // 20261005 ZJH 点了导入
    return pPage;                                 // 20261005 ZJH 返回页
}

// 20261031 ZJH 「选择…」：弹目录框选 VSConfig 目录
void AlignWindow::onBrowseImport() {
    const QString strDir = QFileDialog::getExistingDirectory(this, tr("选择 BetterVision 的 VSConfig 目录"), m_pImportDir->text());   // 20261005 ZJH 选目录
    if (!strDir.isEmpty()) m_pImportDir->setText(strDir);   // 20261005 ZJH 选了才填
}

// 20261031 ZJH 「导入」：已有对位配置先确认，导入后把结论与报告摆出来
void AlignWindow::onRunImport() {
    const QString strDir = m_pImportDir->text().trimmed();   // 20261005 ZJH 目录
    if (m_pModel->workstationCount() > 0) {                  // 20261005 ZJH 已有对位配置：先确认（导入会整套替换）
        // 20261031 ZJH 确认框：说清会整套替换几个工位（旧数据留在备份里）
        QMessageBox box(QMessageBox::Question, tr("导入 BetterVision 配置"),
                        tr("导入会整套替换现有的 %1 个对位工位的配置与运行数据（品种、标定；旧数据留在备份里）。继续？").arg(m_pModel->workstationCount()),
                        QMessageBox::NoButton, this);                                  // 20261005 ZJH 确认框
        QPushButton* pYes = box.addButton(tr("导入"), QMessageBox::AcceptRole);        // 20261005 ZJH 显式中文按钮
        QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);         // 20261005 ZJH 取消
        box.setDefaultButton(pNo);    // 20261005 ZJH 缺省取消
        box.setEscapeButton(pNo);     // 20261005 ZJH Esc / × = 取消
        box.exec();                   // 20261005 ZJH 问
        if (box.clickedButton() != pYes) return;   // 20261005 ZJH 没点导入
    }
    AlignImportOutcome out;   // 20261005 ZJH 结果
    AlignImportChoice choice;                                         // 20261007 ZJH P2-5b 导入页的两个勾选
    choice.bAllowUnsupported = m_pImportAllow->isChecked();           // 20261007 ZJH 不支持的项只标记
    choice.bOwnPosTransfer = m_pImportOwnTransfer->isChecked();       // 20261007 ZJH 共用相机各位置用自己的取图变换（R-127）
    const bool bOk = m_pModel->runImport(strDir, choice, &out);       // 20261005 ZJH 导入
    QStringList lstHead;      // 20261005 ZJH 报告开头的摘要
    if (bOk) {                // 20261005 ZJH 成功
        lstHead << tr("导入成功：%1").arg(out.lstWorkstations.join(QStringLiteral(", ")));                      // 20261005 ZJH 导入了哪些工位
        if (!out.lstReplaced.isEmpty()) lstHead << tr("替换了现有数据：%1").arg(out.lstReplaced.join(QStringLiteral(", ")));   // 20261005 ZJH 替换
        if (!out.lstCreated.isEmpty()) lstHead << tr("新建：%1").arg(out.lstCreated.join(QStringLiteral(", ")));              // 20261005 ZJH 新建
        if (!out.strBackupDir.isEmpty()) lstHead << tr("旧数据备份在：%1").arg(out.strBackupDir);                            // 20261005 ZJH 备份
    } else {                  // 20261005 ZJH 失败
        lstHead << tr("导入失败（现有对位配置与数据都没动）：%1").arg(out.strError);   // 20261005 ZJH 原因
    }
    for (const QString& strWarn : out.lstWarnings) lstHead << tr("注意：%1").arg(strWarn);   // 20261005 ZJH 非致命问题
    m_pImportReport->setPlainText(lstHead.join(QLatin1Char('\n')) + QStringLiteral("\n\n") + out.report.toText());   // 20261005 ZJH 摘要 + 报告全文
    m_strImportText = lstHead.first();                       // 20261005 ZJH 结论一句（lstHead 至少一条）
    m_eImportTone = bOk ? AlignTone::Ok : AlignTone::Ng;     // 20261005 ZJH 成功绿 / 失败红
    setStatus(m_pLblImport, m_strImportText, m_eImportTone);  // 20261005 ZJH 显示
    m_pTabs->setCurrentIndex(kTabImport);                    // 20261005 ZJH 停在导入页（报告在这里）
}

// ============================================================================
// 20261005 ZJH 运行页
// ============================================================================

QWidget* AlignWindow::buildRunPage() {
    auto* pPage = new QWidget(this);              // 20261005 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);          // 20261005 ZJH 竖排
    auto* pBar = new QHBoxLayout();               // 20261005 ZJH 顶上一行：起停与状态
    m_pBtnStart = new QPushButton(tr("启动对位"), pPage);   // 20261005 ZJH 起
    m_pBtnStop = new QPushButton(tr("停止对位"), pPage);    // 20261005 ZJH 停
    setButtonTone(m_pBtnStart, ButtonTone::Primary);        // 20261005 ZJH 主色
    setButtonTone(m_pBtnStop, ButtonTone::Stop);            // 20261028 ZJH P3-e（审核 V9）：停对位（平台在动）——NG 红实心白字，一眼找得到
    pBar->addWidget(m_pBtnStart);                 // 20261005 ZJH 摆上
    pBar->addWidget(m_pBtnStop);                  // 20261005 ZJH 摆上
    m_pLblEngine = new QLabel(pPage);             // 20261005 ZJH 引擎状态
    m_pLblEngine->setWordWrap(true);              // 20261005 ZJH 折行
    pBar->addWidget(m_pLblEngine, 1);             // 20261005 ZJH 吃宽
    pLay->addLayout(pBar);                        // 20261005 ZJH 进页
    m_pRunTable = new QTableWidget(0, static_cast<int>(alignStatusHeaders(false).size()), pPage);   // 20261005 ZJH 状态表
    m_pRunTable->setHorizontalHeaderLabels(alignStatusHeaders(false));   // 20261005 ZJH 表头（与面板同一份文字）
    setupReadOnlyTable(m_pRunTable);              // 20261005 ZJH 只读设置
    pLay->addWidget(m_pRunTable, 1);              // 20261005 ZJH 吃满
    connect(m_pBtnStart, &QPushButton::clicked, this, [this] {   // 20261005 ZJH 点了启动
        QString strErr;                                          // 20261005 ZJH 失败原因
        if (!m_pModel->startStop(true, &strErr)) {               // 20261005 ZJH 起
            m_strEngineText = tr("启动失败：%1").arg(strErr);    // 20261005 ZJH 记下
            m_eEngineTone = AlignTone::Ng;                       // 20261005 ZJH 红
            setStatus(m_pLblEngine, m_strEngineText, m_eEngineTone);   // 20261005 ZJH 显示
        }
    });
    connect(m_pBtnStop, &QPushButton::clicked, this, [this] {    // 20261005 ZJH 点了停止
        QString strErr;                                          // 20261005 ZJH 失败原因
        if (!m_pModel->startStop(false, &strErr)) {              // 20261005 ZJH 停
            m_strEngineText = tr("停止失败：%1").arg(strErr);    // 20261005 ZJH 记下
            m_eEngineTone = AlignTone::Ng;                       // 20261005 ZJH 红
            setStatus(m_pLblEngine, m_strEngineText, m_eEngineTone);   // 20261005 ZJH 显示
        }
    });
    return pPage;                                 // 20261005 ZJH 返回页
}

// 20261031 ZJH 刷新运行页：起停按钮可用、引擎状态行、各工位状态表（定时调）
void AlignWindow::refreshRunPage() {
    if (!m_pRunTable) return;                          // 20261005 ZJH 还没建好
    const bool bRunning = m_pModel->engineRunning();   // 20261005 ZJH 引擎在不在跑
    const bool bCanEdit = m_pModel->canEdit();         // 20261005 ZJH 有没有权限
    m_pBtnStart->setEnabled(bCanEdit && !bRunning);    // 20261005 ZJH 停着才能起
    m_pBtnStop->setEnabled(bCanEdit && bRunning);      // 20261005 ZJH 跑着才能停
    if (m_eEngineTone != AlignTone::Ng) {              // 20261005 ZJH 起停失败的红字留着，别被定时刷新冲掉
        m_strEngineText = bRunning ? tr("对位引擎运行中") : tr("对位引擎已停止");   // 20261005 ZJH 状态文字
        m_eEngineTone = bRunning ? AlignTone::Ok : AlignTone::Dim;                  // 20261005 ZJH 绿 / 灰
        setStatus(m_pLblEngine, m_strEngineText, m_eEngineTone);                    // 20261005 ZJH 显示
    } else if (bRunning) {                             // 20261005 ZJH 失败之后又起来了：红字收回
        m_eEngineTone = AlignTone::Ok;                 // 20261005 ZJH 绿
        m_strEngineText = tr("对位引擎运行中");        // 20261005 ZJH 文字
        setStatus(m_pLblEngine, m_strEngineText, m_eEngineTone);   // 20261005 ZJH 显示
    }
    const QVector<AlignStatusRow> vecRows = alignStatusRows(m_pModel->status(), false);   // 20261005 ZJH 各工位状态行
    const bool bRowsChanged = m_pRunTable->rowCount() != vecRows.size();                  // 20261005 ZJH 行数变了才重量列宽
    m_pRunTable->setRowCount(static_cast<int>(vecRows.size()));                           // 20261005 ZJH 行数
    for (int r = 0; r < vecRows.size(); ++r) {        // 20261005 ZJH 逐行
        const AlignStatusRow& row = vecRows.at(r);    // 20261005 ZJH 这一行
        for (int c = 0; c < row.vecCells.size() && c < m_pRunTable->columnCount(); ++c) {   // 20261005 ZJH 逐列（防御：列数以表为准）
            QTableWidgetItem* pItem = m_pRunTable->item(r, c);   // 20261005 ZJH 复用旧格（每 500 ms 刷新，别反复 new）
            if (!pItem) {                                        // 20261005 ZJH 第一次：建格
                pItem = readOnlyItem(QString());                 // 20261005 ZJH 新格
                m_pRunTable->setItem(r, c, pItem);               // 20261005 ZJH 放进表
            }
            pItem->setText(row.vecCells.at(c).strText);          // 20261005 ZJH 文字
            pItem->setToolTip(row.strToolTip);                   // 20261005 ZJH 悬停看错误 / 通信细节
            applyToneToItem(pItem, row.vecCells.at(c).eTone);    // 20261005 ZJH 语气色
        }
    }
    if (bRowsChanged) m_pRunTable->resizeColumnsToContents();   // 20261005 ZJH 行数变了量一次
}

// ============================================================================
// 20261007 ZJH P2-5b 虚拟对象页（虚拟对象示教，08 §4.4.2、UI-34；BV CDlgCalcuVirtualObject 2 位版的 Quartz 形态）
// ============================================================================

namespace {

// 20261007 ZJH 示教表的列
constexpr int kTeachColPos = 0;        // 20261007 ZJH 位置名
constexpr int kTeachColSnapObj = 1;    // 20261007 ZJH 「搜对象」按钮
constexpr int kTeachColObj = 2;        // 20261007 ZJH 对象结果
constexpr int kTeachColSnapVir = 3;    // 20261007 ZJH 「搜虚拟对象」按钮
constexpr int kTeachColVir = 4;        // 20261007 ZJH 虚拟对象结果
constexpr int kTeachColManX = 5;       // 20261007 ZJH 手输偏移 X（mm）
constexpr int kTeachColManY = 6;       // 20261007 ZJH 手输偏移 Y（mm）
constexpr int kTeachColOffset = 7;     // 20261007 ZJH 算出的偏移
constexpr int kTeachCols = 8;          // 20261007 ZJH 列数
// 20261007 ZJH P2-5b 评审 m3：一步最多等「该工位手动选点上限 + 这么多」（拍照 + 读轴位通常 < 2 s；原来固定 30 s，比手动选点上限 60 s 还短）
constexpr qint64 kTeachWaitMarginMs = 30000;

}  // namespace

// 20261031 ZJH 建虚拟对象页：扩展号与模式、每个示教位置一行的表、计算与保存、状态行
QWidget* AlignWindow::buildTeachPage() {
    auto* pPage = new QWidget(this);          // 20261007 ZJH 页
    auto* pLay = new QVBoxLayout(pPage);      // 20261007 ZJH 竖排
    m_pLblTeachHint = new QLabel(pPage);      // 20261007 ZJH 页说明
    m_pLblTeachHint->setWordWrap(true);       // 20261007 ZJH 折行
    pLay->addWidget(m_pLblTeachHint);         // 20261007 ZJH 摆上
    auto* pBar = new QHBoxLayout();           // 20261007 ZJH 顶上一行：扩展号与模式
    pBar->addWidget(new QLabel(tr("扩展号"), pPage));   // 20261007 ZJH 标签
    m_pTeachEx = new QComboBox(pPage);        // 20261007 ZJH 扩展号下拉
    pBar->addWidget(m_pTeachEx);              // 20261007 ZJH 摆上
    pBar->addSpacing(24);                     // 20261007 ZJH 隔开
    m_pTeachOnline = new QRadioButton(tr("在线搜索虚拟对象"), pPage);   // 20261007 ZJH 模式 0
    m_pTeachManual = new QRadioButton(tr("手动输入偏移"), pPage);       // 20261007 ZJH 模式 1（BV 20260209 新增）
    m_pTeachOnline->setChecked(true);         // 20261007 ZJH 缺省在线搜索
    auto* pGroup = new QButtonGroup(pPage);   // 20261007 ZJH 互斥
    pGroup->addButton(m_pTeachOnline);        // 20261031 ZJH 在线搜索入组
    pGroup->addButton(m_pTeachManual);        // 20261031 ZJH 手动输入入组
    pBar->addWidget(m_pTeachOnline);          // 20261007 ZJH 摆上
    pBar->addWidget(m_pTeachManual);          // 20261007 ZJH 摆上
    pBar->addStretch(1);                      // 20261007 ZJH 右边留空
    pLay->addLayout(pBar);                    // 20261007 ZJH 进页
    m_pTeachTable = new QTableWidget(0, kTeachCols, pPage);   // 20261007 ZJH 每个示教位置一行
    // 20261031 ZJH 表头：位置、两步搜索及结果、手输偏移、算出的偏移
    m_pTeachTable->setHorizontalHeaderLabels({tr("位置"), tr("对象"), tr("对象结果"), tr("虚拟对象"), tr("虚拟对象结果"),
                                              tr("手输偏移 X mm"), tr("手输偏移 Y mm"), tr("算出的偏移 X / Y mm")});   // 20261007 ZJH 表头
    m_pTeachTable->verticalHeader()->setVisible(false);                                    // 20261007 ZJH 不要行号
    m_pTeachTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);     // 20261007 ZJH 填完量一次
    m_pTeachTable->horizontalHeader()->setStretchLastSection(true);                       // 20261007 ZJH 最后一列吃剩余
    m_pTeachTable->setSelectionMode(QAbstractItemView::NoSelection);                      // 20261007 ZJH 不选中
    pLay->addWidget(m_pTeachTable, 1);        // 20261007 ZJH 吃满
    auto* pBtns = new QHBoxLayout();          // 20261007 ZJH 计算 / 保存一行
    m_pBtnTeachCompute = new QPushButton(tr("计算偏移"), pPage);   // 20261007 ZJH 计算
    m_pBtnTeachSave = new QPushButton(tr("保存"), pPage);          // 20261007 ZJH 保存
    setButtonTone(m_pBtnTeachSave, ButtonTone::Primary);          // 20261007 ZJH 主色
    pBtns->addWidget(m_pBtnTeachCompute);     // 20261007 ZJH 摆上
    pBtns->addWidget(m_pBtnTeachSave);        // 20261007 ZJH 摆上
    pBtns->addStretch(1);                     // 20261007 ZJH 右边留空
    pLay->addLayout(pBtns);                   // 20261007 ZJH 进页
    m_pLblTeach = new QLabel(pPage);          // 20261007 ZJH 状态行
    m_pLblTeach->setWordWrap(true);           // 20261007 ZJH 折行
    pLay->addWidget(m_pLblTeach);             // 20261007 ZJH 摆上
    // 20261007 ZJH 计算：按模式走在线 / 手输
    connect(m_pBtnTeachCompute, &QPushButton::clicked, this, [this] {
        // 20261031 ZJH 手输模式走手输计算，否则在线计算
        onTeachStep(static_cast<int>(m_pTeachManual->isChecked() ? AlignTeachStep::ComputeManual : AlignTeachStep::Compute), 0);
    });
    connect(m_pBtnTeachSave, &QPushButton::clicked, this, [this] { onTeachStep(static_cast<int>(AlignTeachStep::Save), 0); });   // 20261007 ZJH 保存
    connect(m_pTeachManual, &QRadioButton::toggled, this, [this] { refreshTeachPage(); });   // 20261007 ZJH 换模式：手输框与「搜虚拟对象」可用状态跟着变
    // 20261007 ZJH 换扩展号：BV 切扩展号清空搜索标志、重载轴位——这里作废算过的偏移（偏移按扩展号存）
    // 20261007 ZJH P2-5b 评审 m2：BV 切扩展号同样清搜索标志（vbPosIndex / vbVirtualPosIndex），本页照做
    connect(m_pTeachEx, &QComboBox::activated, this, [this] {
        clearTeachSession();      // 20261007 ZJH 偏移与搜索标志作废
        refreshTeachPage();       // 20261007 ZJH 重摆
    });
    return pPage;                             // 20261007 ZJH 返回页
}

// 20261031 ZJH 示教页状态行：记下文字与语气再显示
void AlignWindow::setTeachStatus(const QString& strText, AlignTone eTone) {
    m_strTeachText = strText;                 // 20261007 ZJH 记下（换主题重新上色、用例读）
    m_eTeachTone = eTone;                     // 20261007 ZJH 语气
    setStatus(m_pLblTeach, strText, eTone);   // 20261007 ZJH 显示
}

// 20261031 ZJH 本页本次会话的搜索标志与算过的偏移一并作废
void AlignWindow::clearTeachSession() {
    m_vecTeachOffsets.clear();                // 20261007 ZJH 算过的偏移作废
    m_bTeachHasOffsets = false;               // 20261007 ZJH 没算过
    m_vecTeachObjFound.clear();               // 20261007 ZJH 对象：都没搜过
    m_vecTeachVirFound.clear();               // 20261007 ZJH 虚拟对象：都没搜过
}

// 20261031 ZJH 进入或结束「等一步」：下拉灰亮、轮询起停
void AlignWindow::setTeachWaiting(bool bWaiting) {
    m_bTeachWaiting = bWaiting;               // 20261007 ZJH 记下
    // 20261007 ZJH 等待中工位下拉灰着（评审 M2）；不等了亮（原来一直亮着）
    m_pWsCombo->setEnabled(!bWaiting);
    // 20261031 ZJH 开始等
    if (bWaiting) {
        m_pTeachTimer->start();               // 20261007 ZJH 开始轮询
    } else {  // 20261031 ZJH 不等了
        m_pTeachTimer->stop();                // 20261007 ZJH 不再轮询
    }
}

// 20261031 ZJH 按工位重摆示教页：说明、扩展号、位置行、结果与按钮可用
void AlignWindow::refreshTeachPage() {
    if (!m_pTeachTable) return;                                   // 20261007 ZJH 还没建好
    const int nWs = currentWs();                                  // 20261007 ZJH 工位
    AlignTeachContext ctx = m_pModel->teachContext(nWs);          // 20261007 ZJH 前置校验的上下文
    AlignTeachState st;                                           // 20261007 ZJH 引擎里的示教状态
    if (!m_bTeachWaiting && m_pModel->teachState(nWs, &st)) m_teachState = st;   // 20261007 ZJH 不在等的时候才取（等的时候 pollTeach 取）
    // 20261007 ZJH P2-5b 评审 m2：当前品种换了（PLC 切品种、品种页切）——本页搜过的标志与算过的偏移作废（偏移按当前品种存，算的是旧品种的）
    if (ctx.nProduct != m_nTeachProduct) {
        if (m_nTeachProduct != -2) clearTeachSession();           // 20261007 ZJH 第一次看不算「换了」
        m_nTeachProduct = ctx.nProduct;                           // 20261007 ZJH 记下
    }
    ctx.vecObjectOk = m_vecTeachObjFound;                         // 20261007 ZJH 评审 m2：本页搜成功过的对象位置
    ctx.vecVirtualOk = m_vecTeachVirFound;                        // 20261007 ZJH 评审 m2：本页搜成功过的虚拟对象位置
    ctx.bHasOffsets = m_bTeachHasOffsets;                         // 20261007 ZJH 算过没有
    const int nTeach = alignTeachPositionCount(ctx.nPositionNum, ctx.bSeparate);   // 20261007 ZJH 示教用的位置个数
    const bool bManualOk = alignTeachManualAllowed(ctx.nPositionNum, ctx.bSeparate);  // 20261007 ZJH 能不能手输
    if (!bManualOk && m_pTeachManual->isChecked()) m_pTeachOnline->setChecked(true);   // 20261007 ZJH 不能手输：退回在线
    m_pTeachManual->setEnabled(bManualOk);                        // 20261007 ZJH 只不分离 2 位置能手输
    const bool bManual = m_pTeachManual->isChecked();             // 20261007 ZJH 当前模式
    // 20261007 ZJH 页说明：品种没开虚拟对象时照 BV 说明为什么用不了（BV 干脆不显示入口按钮）
    QString strHint = tr("先「搜对象」各位置，再「搜虚拟对象」各位置（或选「手动输入偏移」填偏移），点「计算偏移」，核对后「保存」——偏移按扩展号写进当前品种并落盘。"
                         "每一步都由对位引擎执行（拍照、读 PLC 当前轴位），不回复 PLC。");
    // 20261031 ZJH 品种没开虚拟对象 Mark：换成说明为什么用不了
    if (ctx.bProductKnown && !ctx.bProductVirtual) strHint = tr("当前品种没有开启虚拟对象 Mark：在「品种」页打开后才能示教（BV 运行页同样不显示这个入口）。");
    // 20261031 ZJH 运行数据不能用：说明示教不了
    if (!ctx.bProductKnown) strHint = tr("这个工位的运行数据不能用，示教不了。");
    m_pLblTeachHint->setText(strHint);                            // 20261007 ZJH 显示
    // 20261007 ZJH 扩展号下拉（1..扩展数+1）
    {
        const QSignalBlocker blocker(m_pTeachEx);                 // 20261007 ZJH 重填不触发
        const int nOld = std::max(0, m_pTeachEx->currentIndex());  // 20261007 ZJH 原来选的
        m_pTeachEx->clear();  // 20261031 ZJH 清空重填
        for (int e = 0; e <= std::max(0, ctx.nExtensionNum); ++e) m_pTeachEx->addItem(QString::number(e + 1), e);   // 20261007 ZJH 一项
        m_pTeachEx->setCurrentIndex(std::min(nOld, m_pTeachEx->count() - 1));   // 20261007 ZJH 选回
    }
    // 20261007 ZJH 位置行：行数变了才重建（别冲掉手输框里正在输的数）
    if (m_pTeachTable->rowCount() != nTeach) {
        m_pTeachTable->clearContents();  // 20261031 ZJH 清掉旧格
        m_pTeachTable->setRowCount(nTeach);                       // 20261031 ZJH 一个示教位置一行
        for (int k = 0; k < nTeach; ++k) {                        // 20261007 ZJH 逐个示教位置
            m_pTeachTable->setItem(k, kTeachColPos, readOnlyItem(tr("位置 %1").arg(k + 1)));   // 20261007 ZJH 位置名（1 起）
            auto* pBtnObj = new QPushButton(tr("搜对象"), m_pTeachTable);       // 20261007 ZJH 搜对象
            auto* pBtnVir = new QPushButton(tr("搜虚拟对象"), m_pTeachTable);   // 20261007 ZJH 搜虚拟对象
            // 20261031 ZJH 点「搜对象」：投这个位置的搜对象一步
            connect(pBtnObj, &QPushButton::clicked, this, [this, k] { onTeachStep(static_cast<int>(AlignTeachStep::SnapObject), k); });
            // 20261031 ZJH 点「搜虚拟对象」：投这个位置的搜虚拟对象一步
            connect(pBtnVir, &QPushButton::clicked, this, [this, k] { onTeachStep(static_cast<int>(AlignTeachStep::SnapVirtual), k); });
            m_pTeachTable->setCellWidget(k, kTeachColSnapObj, pBtnObj);   // 20261007 ZJH 放进格子
            m_pTeachTable->setCellWidget(k, kTeachColSnapVir, pBtnVir);   // 20261007 ZJH 放进格子
            for (int c : {kTeachColManX, kTeachColManY}) {            // 20261007 ZJH 手输偏移 X / Y（BV 缺省 0.0000 mm）
                auto* pSpin = new QDoubleSpinBox(m_pTeachTable);      // 20261031 ZJH 手输偏移框
                pSpin->setDecimals(4);  // 20261031 ZJH 4 位小数
                pSpin->setRange(-1.0e4, 1.0e4);                       // 20261031 ZJH 范围正负一万 mm
                pSpin->setValue(0.0);   // 20261031 ZJH 缺省 0
                m_pTeachTable->setCellWidget(k, c, pSpin);            // 20261031 ZJH 放进格子
            }
            m_pTeachTable->setItem(k, kTeachColObj, readOnlyItem(QString()));      // 20261007 ZJH 对象结果
            m_pTeachTable->setItem(k, kTeachColVir, readOnlyItem(QString()));      // 20261007 ZJH 虚拟对象结果
            m_pTeachTable->setItem(k, kTeachColOffset, readOnlyItem(QString()));   // 20261007 ZJH 算出的偏移
        }
        m_pTeachTable->resizeColumnsToContents();                  // 20261007 ZJH 量一次列宽
    }
    const bool bCan = m_pModel->canEdit() && !m_bTeachWaiting;      // 20261007 ZJH 能不能点（没权限 / 正在等一步都不能）
    // 20261031 ZJH 逐个示教位置刷结果、偏移与按钮可用
    for (int k = 0; k < nTeach; ++k) {
        const bool bObjOk = k < m_vecTeachObjFound.size() && m_vecTeachObjFound.at(k);    // 20261007 ZJH 对象本页搜到没有（评审 m2）
        const bool bVirOk = k < m_vecTeachVirFound.size() && m_vecTeachVirFound.at(k);    // 20261007 ZJH 虚拟对象本页搜到没有（评审 m2）
        m_pTeachTable->item(k, kTeachColObj)->setText(bObjOk ? QStringLiteral("OK") : QStringLiteral("—"));   // 20261007 ZJH 对象结果
        applyToneToItem(m_pTeachTable->item(k, kTeachColObj), bObjOk ? AlignTone::Ok : AlignTone::Dim);       // 20261031 ZJH 搜到绿、没搜到灰
        m_pTeachTable->item(k, kTeachColVir)->setText(bManual ? tr("（手输）") : (bVirOk ? QStringLiteral("OK") : QStringLiteral("—")));   // 20261007 ZJH 虚拟对象结果
        applyToneToItem(m_pTeachTable->item(k, kTeachColVir), (!bManual && bVirOk) ? AlignTone::Ok : AlignTone::Dim);                  // 20261031 ZJH 在线模式搜到绿，其余灰
        // 20261031 ZJH 算出的偏移：算过且有这一位才写 X / Y，否则「—」
        const QString strOff = (m_bTeachHasOffsets && k < m_vecTeachOffsets.size())
                                   ? QStringLiteral("%1 / %2").arg(m_vecTeachOffsets.at(k).x(), 0, 'f', 4).arg(m_vecTeachOffsets.at(k).y(), 0, 'f', 4)
                                   : QStringLiteral("—");                    // 20261007 ZJH 算出的偏移（%.4f）
        m_pTeachTable->item(k, kTeachColOffset)->setText(strOff);            // 20261031 ZJH 写进偏移格
        if (QWidget* p = m_pTeachTable->cellWidget(k, kTeachColSnapObj)) p->setEnabled(bCan);              // 20261007 ZJH 搜对象
        if (QWidget* p = m_pTeachTable->cellWidget(k, kTeachColSnapVir)) p->setEnabled(bCan && !bManual);  // 20261007 ZJH 手输时禁用（同 BV）
        // 20261031 ZJH 手输偏移 X、Y 两格：只在手输模式且能点时可写
        for (int c : {kTeachColManX, kTeachColManY}) {
            if (QWidget* p = m_pTeachTable->cellWidget(k, c)) p->setEnabled(bCan && bManual);              // 20261007 ZJH 只手输时可写
        }
    }
    m_pBtnTeachCompute->setEnabled(bCan);                          // 20261007 ZJH 计算（前置条件点了再查，查不过说原因）
    m_pBtnTeachSave->setEnabled(bCan && m_bTeachHasOffsets);       // 20261007 ZJH 算过才能存
}

// 20261031 ZJH 用例：换顶上的工位下拉（与用户选一项同一条路）
void AlignWindow::selectWorkstationForTest(int nIndex) {
    if (nIndex >= 0 && nIndex < m_pWsCombo->count()) m_pWsCombo->setCurrentIndex(nIndex);   // 20261007 ZJH 与用户选一项同一条路（发 currentIndexChanged）
}

// 20261031 ZJH 用例：顶上工位下拉亮没亮
bool AlignWindow::workstationComboEnabled() const {
    return m_pWsCombo->isEnabled();   // 20261007 ZJH 顶上工位下拉亮没亮
}

// 20261031 ZJH 用例：「保存」亮没亮
bool AlignWindow::teachSaveEnabled() const {
    return m_pBtnTeachSave != nullptr && m_pBtnTeachSave->isEnabled();   // 20261007 ZJH 「保存」亮没亮
}

// 20261031 ZJH 用例：点一步（与点按钮同一条路）
QString AlignWindow::teachStepForTest(int nStep, int nPos) {
    return onTeachStep(nStep, nPos);   // 20261007 ZJH 与点按钮同一条路
}

// 20261031 ZJH 点了一步：前置校验，过了投给引擎并开始等，返回被拦下的原因
QString AlignWindow::onTeachStep(int nStep, int nPos) {
    const AlignTeachStep eStep = static_cast<AlignTeachStep>(nStep);   // 20261007 ZJH 哪一步
    const int nWs = currentWs();                                       // 20261007 ZJH 工位
    if (m_bTeachWaiting) return tr("上一步还没做完");                  // 20261007 ZJH 防重入（按钮这时是灰的）
    AlignTeachContext ctx = m_pModel->teachContext(nWs);               // 20261007 ZJH 前置校验的上下文
    AlignTeachState st;                                                // 20261007 ZJH 引擎里现在的示教状态
    if (m_pModel->teachState(nWs, &st)) m_teachState = st;             // 20261007 ZJH 取到就用最新的
    // 20261007 ZJH P2-5b 评审 m2：当前品种换了还没刷新到页上——标志与偏移先作废，再校验
    if (ctx.nProduct != m_nTeachProduct) {
        if (m_nTeachProduct != -2) clearTeachSession();                // 20261007 ZJH 第一次看不算「换了」
        m_nTeachProduct = ctx.nProduct;                                // 20261007 ZJH 记下
    }
    ctx.vecObjectOk = m_vecTeachObjFound;                              // 20261007 ZJH 评审 m2：本页搜成功过的对象位置（不看引擎结果槽）
    ctx.vecVirtualOk = m_vecTeachVirFound;                             // 20261007 ZJH 评审 m2：本页搜成功过的虚拟对象位置
    ctx.bHasOffsets = m_bTeachHasOffsets;                              // 20261007 ZJH 算过没有
    const bool bManual = m_pTeachManual->isChecked();                  // 20261007 ZJH 模式
    // 20261007 ZJH BV 对话框的前置校验：不过就说原因、不投
    const QString strWhy = alignTeachBlockReason(ctx, eStep, nPos, bManual);
    // 20261031 ZJH 前置校验不过：说原因，不投给引擎
    if (!strWhy.isEmpty()) {
        setTeachStatus(strWhy, AlignTone::Ng);  // 20261031 ZJH 状态行红字说原因
        return strWhy;  // 20261031 ZJH 交回原因
    }
    AlignTeachRequest req;                                             // 20261007 ZJH 请求
    req.eStep = eStep;                                                 // 20261007 ZJH 哪一步
    req.nPos = nPos;                                                   // 20261007 ZJH 位置
    req.nEx = m_pTeachEx->currentData().toInt();                       // 20261007 ZJH 扩展号（0 起）
    // 20261007 ZJH 手输偏移：示教位置的 X / Y（N 个，分离时后半补 0；引擎只认不分离 2 位置）
    if (eStep == AlignTeachStep::ComputeManual) {
        // 20261031 ZJH 每个位置一组 X / Y（表里没有的补 0）
        for (int k = 0; k < std::max(0, ctx.nPositionNum); ++k) {
            // 20261031 ZJH 这一行的手输 X 框（行不存在为空）
            const auto* pX = (k < m_pTeachTable->rowCount()) ? qobject_cast<QDoubleSpinBox*>(m_pTeachTable->cellWidget(k, kTeachColManX)) : nullptr;
            // 20261031 ZJH 这一行的手输 Y 框（行不存在为空）
            const auto* pY = (k < m_pTeachTable->rowCount()) ? qobject_cast<QDoubleSpinBox*>(m_pTeachTable->cellWidget(k, kTeachColManY)) : nullptr;
            // 20261031 ZJH 收下这一位的手输偏移（没有框按 0）
            req.vecManual.push_back(QPointF(pX ? pX->value() : 0.0, pY ? pY->value() : 0.0));
        }
    }
    if (eStep == AlignTeachStep::Save) req.vecOffsets = m_vecTeachOffsets;   // 20261007 ZJH 存的就是算出来的那组
    QString strErr;                                                    // 20261007 ZJH 投不进去的原因
    quint64 nReqId = 0;                                                // 20261007 ZJH 评审 m3：引擎分配的请求号
    // 20261031 ZJH 投给引擎，投不进去就说原因
    if (!m_pModel->postTeach(nWs, req, &strErr, &nReqId)) {
        setTeachStatus(tr("%1 没做：%2").arg(alignTeachStepText(eStep, nPos), strErr), AlignTone::Ng);   // 20261007 ZJH 红
        return QString();                                              // 20261007 ZJH 前置校验过了（钩子失败看状态行）
    }
    m_nTeachPendingReq = nReqId;                                       // 20261007 ZJH 评审 m3：按号认自己那一步
    m_strTeachPendingWs = m_pModel->workstationName(nWs);              // 20261007 ZJH 评审 M2：投给的是哪个工位
    m_teachPendingReq = req;                                           // 20261007 ZJH 评审 m1：保存成功后按它记审计
    // 20261007 ZJH 评审 m3：等待上限比这个工位的手动选点上限长 30 s（引擎可能正卡在一条等人点的指令上，示教排在它后面）
    m_nTeachWaitLimitMs = m_nTeachWaitLimitForTestMs > 0 ? m_nTeachWaitLimitForTestMs
                                                         : static_cast<qint64>(std::max(0, ctx.nManualPickTimeoutMs)) + kTeachWaitMarginMs;
    m_nTeachPendingStep = nStep;                                       // 20261007 ZJH 等的是哪一步
    m_nTeachPendingPos = nPos;                                         // 20261007 ZJH 位置
    m_teachWait.start();                                               // 20261007 ZJH 计时
    setTeachWaiting(true);                                             // 20261007 ZJH 开始等（下拉灰、轮询起）
    setTeachStatus(tr("正在%1…").arg(alignTeachStepText(eStep, nPos)), AlignTone::Warn);   // 20261007 ZJH 琥珀：在等
    refreshTeachPage();                                                // 20261007 ZJH 按钮变灰
    return QString();                                                  // 20261007 ZJH 投出去了
}

// 20261031 ZJH 定时轮询：等的那一步做完没有，做完按结果收场
void AlignWindow::pollTeach() {
    if (!m_bTeachWaiting) {                                            // 20261007 ZJH 不在等（防御）
        m_pTeachTimer->stop();                                         // 20261007 ZJH 停表
        return;                                                        // 20261007 ZJH 什么都不做
    }
    const AlignTeachStep eStep = static_cast<AlignTeachStep>(m_nTeachPendingStep);   // 20261007 ZJH 在等的那一步
    const QString strStep = alignTeachStepText(eStep, m_nTeachPendingPos);           // 20261007 ZJH 它的名字
    AlignTeachState st;                                                // 20261007 ZJH 引擎状态
    // 20261007 ZJH P2-5b 评审 M2：按**投递时的工位**取（不是此刻下拉选中的工位）
    const bool bOk = m_pModel->teachStateOf(m_strTeachPendingWs, &st);
    // 20261007 ZJH P2-5b 评审 m3：按请求号认自己那一步（超时作废的那一步迟到做完，号对不上，不会被这一步认领）
    const bool bDone = bOk && m_nTeachPendingReq != 0 && st.nLastRequestId == m_nTeachPendingReq;
    // 20261007 ZJH 还没做完：等（超过上限按没回应收场，按钮放开）
    if (!bDone) {
        if (m_teachWait.elapsed() > m_nTeachWaitLimitMs) {             // 20261007 ZJH 超过上限
            setTeachWaiting(false);                                    // 20261007 ZJH 不等了（下拉亮、停表）
            // 20261031 ZJH 超时：说引擎多久没回应，迟到的结果不算进下一步
            setTeachStatus(tr("%1：对位引擎 %2 s 没有回应（引擎停了或卡在别的指令上）；它之后若迟到做完，结果不算进下一步")
                               .arg(strStep).arg(m_nTeachWaitLimitMs / 1000), AlignTone::Ng);   // 20261007 ZJH 红
            refreshTeachPage();                                        // 20261007 ZJH 按钮放开
        }
        return;                                                        // 20261007 ZJH 接着等
    }
    // 20261007 ZJH P2-5b 评审 M2：做完了，但页上此刻是别的工位（下拉被程序换过：重读结构 / 导入）——不在别的工位页上收场，
    // 等切回投递时那个工位再按它的结果收场；下拉放开好让人切回去
    if (m_pModel->workstationName(currentWs()) != m_strTeachPendingWs) {
        m_pWsCombo->setEnabled(true);                                  // 20261007 ZJH 让人切回去
        setTeachStatus(tr("工位 %1 的「%2」已做完：切回 %1 看结果").arg(m_strTeachPendingWs, strStep), AlignTone::Warn);   // 20261007 ZJH 琥珀
        return;                                                        // 20261007 ZJH 先不收场
    }
    setTeachWaiting(false);                                            // 20261007 ZJH 做完了（下拉亮、停表）
    m_teachState = st;                                                 // 20261007 ZJH 用最新的
    const QString strEx = QString::number(m_teachPendingReq.nEx + 1);  // 20261007 ZJH 扩展号（投递时的，1 起）
    const bool bSnap = eStep == AlignTeachStep::SnapObject || eStep == AlignTeachStep::SnapVirtual;   // 20261007 ZJH 两步搜索
    // 20261007 ZJH P2-5b 评审 m2：搜索的成败记进本页标志（BV：成功置真、失败置假）
    if (bSnap && m_nTeachPendingPos >= 0) {
        QVector<bool>& vec = eStep == AlignTeachStep::SnapObject ? m_vecTeachObjFound : m_vecTeachVirFound;   // 20261007 ZJH 哪一张
        if (vec.size() <= m_nTeachPendingPos) vec.resize(m_nTeachPendingPos + 1, false);                       // 20261007 ZJH 不够长补假
        vec[m_nTeachPendingPos] = st.bLastOk;                                                                  // 20261007 ZJH 记成败
    }
    if (!st.bLastOk) {                                                 // 20261007 ZJH 这一步失败：照引擎的原因说（BV 弹框的那句）
        // 20261031 ZJH 失败：照引擎的原因说
        setTeachStatus(tr("%1 失败：%2").arg(strStep, st.strLastError), AlignTone::Ng);
    } else if (eStep == AlignTeachStep::Compute || eStep == AlignTeachStep::ComputeManual) {   // 20261007 ZJH 算出来了：记下等保存
        m_vecTeachOffsets = st.vecOffsets;                             // 20261007 ZJH 偏移
        m_bTeachHasOffsets = true;                                     // 20261007 ZJH 算过了
        // 20261031 ZJH 提示核对后再保存
        setTeachStatus(tr("偏移算好了：核对后点「保存」（扩展号 %1）").arg(strEx), AlignTone::Ok);
    } else if (eStep == AlignTeachStep::Save) {                        // 20261007 ZJH 存了
        m_pModel->auditTeachSaved(m_strTeachPendingWs, m_teachPendingReq);   // 20261007 ZJH P2-5b 评审 m1：引擎回成功才记审计
        // 20261031 ZJH 已写进当前品种并落盘
        setTeachStatus(tr("虚拟对象偏移已写进当前品种（扩展号 %1）并落盘，对位下一条指令起按它算").arg(strEx), AlignTone::Ok);
    } else {                                                           // 20261007 ZJH 搜到了
        // 20261031 ZJH 搜索成功
        setTeachStatus(tr("%1 完成").arg(strStep), AlignTone::Ok);
    }
    refreshTeachPage();                                                // 20261007 ZJH 结果与按钮
}

// 20261031 ZJH 接入主窗口的撤销与重做，第一次接时在本窗口建快捷键
void AlignWindow::setUndoRedoFn(std::function<QString(bool bUndo, bool* pOk)> fn) {
    const bool bFirst = !m_fnUndoRedo;   // 20261025 ZJH 快捷键只建一次
    m_fnUndoRedo = std::move(fn);        // 20261025 ZJH 记下
    if (!bFirst) return;                 // 20261025 ZJH 已建过
    if (!isWindow()) return;             // 20261027 ZJH P2-h3：挂成主窗口的页——主窗口的 Ctrl+Z 管这里（再建一个同键的两个都不响）
    const auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {   // 20261025 ZJH 建一个快捷键
        auto* pSc = new QShortcut(seq, this);   // 20261025 ZJH 本窗口的
        pSc->setContext(Qt::WindowShortcut);   // 20261025 ZJH 本窗口激活时；编辑框里打字时的 Ctrl+Z 照旧归编辑框（同主窗口、设备窗口）
        connect(pSc, &QShortcut::activated, this, [this, bUndo] {   // 20261025 ZJH 按下
            if (!m_fnUndoRedo) return;          // 20261025 ZJH 没接
            bool bOk = false;                   // 20261025 ZJH 撤成了没有
            const QString strMsg = m_fnUndoRedo(bUndo, &bOk);   // 20261025 ZJH 主窗口那一条路
            if (strMsg.isEmpty()) return;       // 20261025 ZJH 没话说
            const AlignTone eTone = bOk ? AlignTone::Ok : AlignTone::Warn;   // 20261025 ZJH 撤成了绿、没撤成琥珀
            emit m_pModel->structureStatus(strMsg, eTone);   // 20261025 ZJH 结构页状态行（主窗口底栏在后面看不见）
            emit m_pModel->productStatus(strMsg, eTone);     // 20261025 ZJH 评审 4：品种页状态行也写（人在哪一页都看得见）
        });
    };
    fnShortcut(keys::undo(), true);      // 20261025 ZJH Ctrl+Z
    fnShortcut(keys::redo(), false);     // 20261025 ZJH Ctrl+Y
    fnShortcut(keys::redoAlt(), false);  // 20261025 ZJH Ctrl+Shift+Z
}

}  // namespace quartz::ui
