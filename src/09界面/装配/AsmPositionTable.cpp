// 20261010 ZJH Q1-14 拍照位置表（见头文件）
#include "AsmPositionTable.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "AsmCreate.h"     // 20261013 ZJH Q9b 评审 B-M4：asmPairPoint（换回目标 / 对象补缺伴的点号）
#include "AsmTrunk.h"      // positionStationName：新行的位置工位名
#include "ElidedChip.h"    // 会让路的 chip：状态行
#include "Theme.h"         // 主题令牌：错误色

#include <QComboBox>            // 相机 / 用途 / 安装
#include <QHBoxLayout>          // 按钮行
#include <QHeaderView>          // 表头
#include <QPushButton>          // 增删按钮
#include <QSet>                 // 名字去重
#include <QSignalBlocker>       // 20261012 ZJH Q9b-T3 点号框跟用途换范围（程序化改不算编辑）
#include <QSpinBox>             // 点号
#include <QStandardItemModel>   // 安装下拉：「随动」那一项灰掉（20261014 ZJH Q10b 更正：三项都能选，下面 followSelectable 还用它看项的状态）
#include "WheelGuard.h"          // 20261014 ZJH Q10b 评审 B-I3：没焦点的单元格控件不吃滚轮
#include <QTableWidget>         // 表
#include <QTimer>               // 停手定时器
#include <QToolButton>          // 折叠头
#include <QVBoxLayout>          // 竖排
#include <algorithm>              // 20261013 ZJH Q9c-T6 std::count_if：数料行

namespace quartz::ui {

namespace {

constexpr int kDebounceMs = 800;   // 20261010 ZJH 停手多久生效（毫秒）：比工位页的 1.5 s 短——这张表一次改一格，改完就想看结果
constexpr int kArmMs = 3000;       // 20261011 ZJH Q2a-T11（Q1 M10）「删这一行」待确认多久作废（毫秒）

// 20261014 ZJH Q10b 评审 B-I3：单元格控件不吃没焦点的滚轮（同向导第 1 步的表：滚表时指针扫过不改值）
void guardWheel(QWidget* pWidget) {
    pWidget->setFocusPolicy(Qt::StrongFocus);              // 20261014 ZJH 滚轮不给焦点（缺省 WheelFocus 时守卫拦不住）
    pWidget->installEventFilter(new WheelGuard(pWidget));  // 20261014 ZJH 没焦点的滚轮交给外层滚动区
}

// 20261010 ZJH 两份位置行一样不一样（逐字段比；不比整份定义——品种等字段不归这张表管）
bool samePositions(const QVector<assembly::AsmPosition>& a, const QVector<assembly::AsmPosition>& b) {
    if (a.size() != b.size()) return false;   // 20261010 ZJH 行数不同
    // 20261010 ZJH 逐行逐字段
    for (int i = 0; i < a.size(); ++i) {
        const assembly::AsmPosition& x = a.at(i);  // 20261031 ZJH a 的第 i 行
        const assembly::AsmPosition& y = b.at(i);  // 20261031 ZJH b 的第 i 行
        // 20261026 ZJH P2-g3 加看哪个 Mark、目标从哪来（漏比 = 只改它们的表当成没改）
        if (x.strName != y.strName || x.strCamera != y.strCamera || x.eRole != y.eRole || x.nPoint != y.nPoint
            || x.eMount != y.eMount || x.strStation != y.strStation || x.strMarkNode != y.strMarkNode || x.strLookAt != y.strLookAt
            || x.bTargetEvery != y.bTargetEvery || x.strLocator != y.strLocator) {   // 20261027 ZJH A2-a2b 定位方式
            return false;   // 20261010 ZJH 有一处不同
        }
    }
    return true;   // 20261010 ZJH 一样
}

// 20261013 ZJH Q9c-T6 点号的种类：0 = 标定点（固定 0、框灰掉）、1 = 料（Mark 序号 1–2）、2 = 目标 / 对象（点号 1–8，同点号配对）。
// 种类变了点号要重给（换回目标 / 对象补缺伴的点号、换成料给没用的 Mark 序号）；同种类之间换（目标 ⇄ 对象）点号不动
int pointKind(assembly::AsmRole eRole) {
    if (eRole == assembly::AsmRole::Calib) return 0;   // 20261013 ZJH 标定点
    if (eRole == assembly::AsmRole::Part) return 1;    // 20261013 ZJH 料
    if (eRole == assembly::AsmRole::TargetRef) return 3;   // 20261026 ZJH P2-g3 目标+对象：自己成点（换进 / 换出都重给空着的点号）
    return 2;                                          // 20261013 ZJH 目标 / 对象
}

// 20261013 ZJH 点号框按种类定范围、能不能改
void setPointRange(QSpinBox* pPoint, assembly::AsmRole eRole) {
    const int nKind = pointKind(eRole);   // 20261013 ZJH 种类
    // 20261031 ZJH 标定点固定 0，料 1 到料 Mark 上限，其余（目标 / 对象 / 目标+对象）1 到点数上限
    pPoint->setRange(nKind == 0 ? 0 : 1, nKind == 0 ? 0 : (nKind == 1 ? assembly::kAsmMaxPartMarks : assembly::kAsmMaxPoints));
    pPoint->setEnabled(nKind != 0);       // 20261013 ZJH 标定点灰掉
}

}  // namespace

// 20261031 ZJH 构造：折叠头、表、增删按钮、状态行，以及停手与待确认两个定时器
AsmPositionTable::AsmPositionTable(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261010 ZJH 折叠头 + 主体
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 外层不留边
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    // 20261010 ZJH 折叠头：箭头 + 「拍照位置表 · 4 个位置 · 2 点 · 2 台相机」
    m_pToggle = new QToolButton(this);
    m_pToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);  // 20261031 ZJH 箭头在字的左边
    m_pToggle->setAutoRaise(true);  // 20261031 ZJH 平时不画按钮框，像一行标题
    m_pToggle->setArrowType(Qt::RightArrow);                      // 20261031 ZJH 缺省收起：箭头朝右
    connect(m_pToggle, &QToolButton::clicked, this, [this] { setExpanded(!expanded()); });   // 20261010 ZJH 点头 = 展开 / 收起
    pLayout->addWidget(m_pToggle);  // 20261031 ZJH 折叠头摆在最上
    // 20261010 ZJH 主体：表 + 按钮行 + 状态行（缺省收起）
    m_pBody = new QWidget(this);
    auto* pBodyV = new QVBoxLayout(m_pBody);  // 20261031 ZJH 主体竖排：表、按钮行、状态行
    pBodyV->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 主体不留边
    pBodyV->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    // 20261031 ZJH 表：行数随位置，列按枚举
    m_pTable = new QTableWidget(0, ColCount, m_pBody);
    // 20261031 ZJH 列头文字，与列枚举一一对应
    m_pTable->setHorizontalHeaderLabels({tr("位置"), tr("相机"), tr("用途"), tr("点号"), tr("安装"), tr("看哪个 Mark"), tr("目标从哪来"), tr("定位方式"), tr("位置工位")});
    m_pTable->verticalHeader()->setVisible(false);                                  // 20261010 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261010 ZJH 列宽固定量一次（别用 ResizeToContents）
    m_pTable->horizontalHeader()->setStretchLastSection(true);                     // 20261010 ZJH 位置工位列吃剩余
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);                 // 20261010 ZJH 整行选（删哪一行）
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);                // 20261031 ZJH 一次只选一行
    m_pTable->setMinimumHeight(120);  // 20261031 ZJH 至少露几行，收得太矮看不见
    m_pTable->setColumnWidth(ColName, 90);  // 20261031 ZJH 位置名列宽
    m_pTable->setColumnWidth(ColCamera, 110);  // 20261031 ZJH 相机列宽
    m_pTable->setColumnWidth(ColRole, 70);     // 20261031 ZJH 用途列宽
    m_pTable->setColumnWidth(ColPoint, 60);    // 20261031 ZJH 点号列宽
    m_pTable->setColumnWidth(ColMount, 80);     // 20261031 ZJH 安装列宽
    m_pTable->setColumnWidth(ColLookAt, 100);   // 20261026 ZJH P2-g3
    m_pTable->setColumnWidth(ColFrom, 96);      // 20261026 ZJH P2-g3
    m_pTable->setColumnWidth(ColLocator, 96);   // 20261027 ZJH A2-a2b
    // 20261031 ZJH 表格里的文字格改了：只认两列文字格，其余列走各自控件的信号
    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        // 20261010 ZJH 位置名与（20261026 ZJH P2-g3）看哪个 Mark 是文字格（其余是下拉 / 数字框）
        if (pItem && (pItem->column() == ColName || pItem->column() == ColLookAt)) onCellEdited();
    });
    pBodyV->addWidget(m_pTable, 1);  // 20261031 ZJH 表吃主体剩下的高度
    auto* pBtns = new QHBoxLayout();  // 20261031 ZJH 按钮行
    m_pAdd = new QPushButton(tr("加一行"), m_pBody);  // 20261031 ZJH 「加一行」
    m_pAdd->setToolTip(tr("加一个拍照位置（最多 16 个）；有点号只配了目标或对象时，新行补上缺的那一个"));  // 20261031 ZJH 悬停说明：最多 16 个，会补缺伴
    connect(m_pAdd, &QPushButton::clicked, this, [this] { addRow(); });  // 20261031 ZJH 按下 = 加一行
    pBtns->addWidget(m_pAdd);                       // 20261031 ZJH 摆进按钮行
    m_pRemove = new QPushButton(tr("删这一行"), m_pBody);                    // 20261031 ZJH 「删这一行」
    setButtonTone(m_pRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删行不可轻点——红描边红字（悬停红底白字）
    m_pRemove->setToolTip(tr("删选中的那一行（没选中删最后一行；至少留 1 行）：点一下待确认，3 秒内再点一次才删"));              // 20261031 ZJH 悬停说明：要再点一次确认
    connect(m_pRemove, &QPushButton::clicked, this, &AsmPositionTable::onRemoveClicked);   // 20261011 ZJH Q2a-T11（Q1 M10）再点一次确认
    pBtns->addWidget(m_pRemove);           // 20261031 ZJH 摆进按钮行
    pBtns->addStretch(1);                  // 20261031 ZJH 按钮靠左，右边留空
    pBodyV->addLayout(pBtns);              // 20261031 ZJH 按钮行摆进主体
    m_pStatus = new ElidedChip(m_pBody);   // 20261010 ZJH 状态行（原因可能很长：会让路）
    pBodyV->addWidget(m_pStatus);          // 20261031 ZJH 状态行摆在按钮行下面
    pLayout->addWidget(m_pBody);           // 20261031 ZJH 主体摆在折叠头下面
    m_pBody->setVisible(false);            // 20261010 ZJH 缺省收起（阶段板是主体）
    m_pDebounce = new QTimer(this);        // 20261010 ZJH 停手定时器
    m_pDebounce->setSingleShot(true);      // 20261031 ZJH 只跑一次
    m_pDebounce->setInterval(kDebounceMs);  // 20261031 ZJH 停手 0.8 秒
    connect(m_pDebounce, &QTimer::timeout, this, [this] { applyNow(); });   // 20261010 ZJH 停手 → 校验 → 应用
    m_pArm = new QTimer(this);             // 20261011 ZJH Q2a-T11 「删这一行」待确认 3 s 自清
    m_pArm->setSingleShot(true);           // 20261031 ZJH 只跑一次
    m_pArm->setInterval(kArmMs);           // 20261031 ZJH 待确认 3 秒
    connect(m_pArm, &QTimer::timeout, this, [this] { setRemoveArmed(-1); });   // 20261011 ZJH 作废：按钮复原
    refreshButtons();                      // 20261031 ZJH 按钮可用性与折叠头摘要先摆一次
}

void AsmPositionTable::setApplyFn(ApplyFn fn) { m_fnApply = std::move(fn); }   // 20261010 ZJH 换上

void AsmPositionTable::setBusyFn(std::function<bool()> fn) { m_fnBusy = std::move(fn); }   // 20261011 ZJH 换上

// 20261031 ZJH 换相机下拉的候选（方案 cameras 段的名字）
void AsmPositionTable::setCameras(const QStringList& lstCameras) {
    if (lstCameras == m_lstCameras) return;   // 20261010 ZJH 没变
    m_lstCameras = lstCameras;                // 20261031 ZJH 记下新的候选
    rebuildRows();   // 20261010 ZJH 相机下拉的候选跟上（行内容按 m_vecRows，不丢改动）
}

// 20261031 ZJH 换工位 / 方案里的定义变了：按需重摆表
void AsmPositionTable::setDef(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNewStation = (strStation != m_strStation);   // 20261010 ZJH 换了工位
    m_strStation = strStation;  // 20261031 ZJH 记下当前工位
    m_defApplied = def;   // 20261010 ZJH 方案里那一份（比对与应用的底子）
    // 20261010 ZJH 换了工位、或没有在改：按方案重摆；同一工位正在改：不覆盖用户的改动（停手后照常比对、应用）
    if (bNewStation || !m_bPending) {
        m_bPending = false;  // 20261031 ZJH 没有待生效的改动了
        m_pDebounce->stop();  // 20261031 ZJH 停手定时器作废
        m_vecRows = def.vecPositions;                   // 20261031 ZJH 表上换成方案那一份
        rebuildRows();        // 20261031 ZJH 按它重摆
        if (bNewStation) setStatus(QString(), false);   // 20261010 ZJH 上一个工位的说法作废
    }
    refreshButtons();         // 20261031 ZJH 按钮可用性与摘要跟上
}

// 20261031 ZJH 按 m_vecRows 整表重摆：每格的控件都重建（只在定时器、增删行、换定义或相机候选时调，不在单元格回调里调）
void AsmPositionTable::rebuildRows() {
    setRemoveArmed(-1);  // 20261011 ZJH Q2a-T11 行重摆了：待确认的行号作废（不能让第二下删到换了位置的别的行）
    ++m_nRebuilds;       // 20261011 ZJH Q2a 评审：计数（用例核等忙期间不重摆）
    m_bFilling = true;   // 20261010 ZJH 下面的程序化改动不当成编辑
    m_pTable->setRowCount(0);  // 20261031 ZJH 先清空（旧的单元格控件随之删掉）
    m_pTable->setRowCount(static_cast<int>(m_vecRows.size()));  // 20261031 ZJH 按行数重开
    // 20261010 ZJH 逐行摆：位置名（文字格）、相机 / 用途 / 安装（下拉）、点号（数字框）、位置工位（只读）
    for (int r = 0; r < m_vecRows.size(); ++r) {
        const assembly::AsmPosition& p = m_vecRows.at(r);   // 20261010 ZJH 这一行
        m_pTable->setItem(r, ColName, new QTableWidgetItem(p.strName));  // 20261031 ZJH 位置名：文字格
        // 20261010 ZJH 相机：方案里的相机；当前值不在方案里也列出来（标明），不让它悄悄变成别的相机
        auto* pCam = new QComboBox(m_pTable);
        for (const QString& strCam : m_lstCameras) pCam->addItem(strCam, strCam);  // 20261031 ZJH 方案里的相机逐个列
        // 20261031 ZJH 当前相机不在方案里：也列出来并标明
        if (!p.strCamera.isEmpty() && !m_lstCameras.contains(p.strCamera)) pCam->addItem(tr("%1（不在方案里）").arg(p.strCamera), p.strCamera);
        pCam->setCurrentIndex(pCam->findData(p.strCamera));                        // 20261031 ZJH 选上当前相机
        guardWheel(pCam);   // 20261014 ZJH Q10b 评审 B-I3：滚表时指针扫过不换相机
        // 20261014 ZJH Q10b-T6 换了相机：先跟那台相机的安装方式（一台相机一种），再比对
        connect(pCam, &QComboBox::currentIndexChanged, this, [this, r] {
            // 20261031 ZJH 用户换的（不是程序化填表）
            if (!m_bFilling) {
                adoptMount(r);    // 20261031 ZJH 跟那台相机的安装方式
                adoptLookAt(r);   // 20261026 ZJH P2-g3 看哪个 Mark 空着：跟那台相机
            }
            onCellEdited();       // 20261031 ZJH 读回、比对
        });
        m_pTable->setCellWidget(r, ColCamera, pCam);  // 20261031 ZJH 放进相机列
        // 20261010 ZJH 用途
        auto* pRole = new QComboBox(m_pTable);
        pRole->addItem(tr("目标"), static_cast<int>(assembly::AsmRole::Target));  // 20261031 ZJH 目标
        pRole->addItem(tr("对象"), static_cast<int>(assembly::AsmRole::Object));  // 20261031 ZJH 对象
        // 20261012 ZJH Q9b-T3 标定点：平台 / 机械手带进这台相机视野的 Mark，只在标定走位时拍、不配对
        pRole->addItem(tr("标定点"), static_cast<int>(assembly::AsmRole::Calib));
        // 20261013 ZJH Q9b 评审 B-I3：写明同一高度
        // 20261014 ZJH Q10b 评审 B-I6：固定与随动相机下标定点的意思相反，两种都写
        pRole->setItemData(2, tr("标定点：只在标定走位时拍、不配对（点号 0）。固定相机：平台 / 机械手带进这台相机视野的 Mark；随动 / 眼在手上的相机：桌面上固定的 Mark，"
                                 "平台 / 机械手带着相机过去看它。这个 Mark 要和这台相机生产时拍的 Mark 在同一高度"),
                           Qt::ToolTipRole);
        // 20261013 ZJH Q9c-T6 料：有拾取段才列（这一行已经是料时也列：不让它悄悄变成别的用途，校验会说缺拾取段）
        if (m_defApplied.hasPick() || p.eRole == assembly::AsmRole::Part) {
            pRole->addItem(tr("料"), static_cast<int>(assembly::AsmRole::Part));  // 20261031 ZJH 料
            // 20261031 ZJH 料的悬停说明
            pRole->setItemData(pRole->count() - 1, tr("料：料盘相机拍的料 Mark（料在世界里固定、不随平台），只在拾取段拍、不配对；点号是 Mark 序号 1–2"), Qt::ToolTipRole);
        }
        // 20261026 ZJH P2-g3 目标+对象：固定上料相机一次拍，目标是设好的基准图像位置（20261102 ZJH 第 2 刀 P1：检查器「拍照定位·对象」页设基准，向导第 4 步同一个面板）
        pRole->addItem(tr("目标+对象"), static_cast<int>(assembly::AsmRole::TargetRef));
        // 20261031 ZJH 目标+对象的悬停说明
        pRole->setItemData(pRole->count() - 1, tr("目标+对象：一个位置自己成一个点——拍到的是对象，目标是事先设好的基准图像位置（检查器「拍照定位·对象」页「基准」里设）；只许固定安装"),
                           Qt::ToolTipRole);
        pRole->setCurrentIndex(pRole->findData(static_cast<int>(p.eRole)));  // 20261031 ZJH 选上当前用途
        guardWheel(pRole);   // 20261014 ZJH Q10b 评审 B-I3：不换用途
        connect(pRole, &QComboBox::currentIndexChanged, this, [this] { onCellEdited(); });  // 20261031 ZJH 换用途 = 一次编辑
        m_pTable->setCellWidget(r, ColRole, pRole);  // 20261031 ZJH 放进用途列
        // 20261010 ZJH 点号 1–8：同点号的目标与对象配成一对（20261012 ZJH Q9b-T3 标定点固定 0、框灰掉；20261013 ZJH Q9c-T6 料 1–2 = Mark 序号）
        auto* pPoint = new QSpinBox(m_pTable);
        setPointRange(pPoint, p.eRole);              // 20261031 ZJH 按用途定范围与能不能改
        pPoint->setValue(p.nPoint);                  // 20261031 ZJH 当前点号
        guardWheel(pPoint);   // 20261014 ZJH Q10b 评审 B-I3：不改点号
        connect(pPoint, &QSpinBox::valueChanged, this, [this] { onCellEdited(); });  // 20261031 ZJH 改点号 = 一次编辑
        m_pTable->setCellWidget(r, ColPoint, pPoint);  // 20261031 ZJH 放进点号列
        // 20261010 ZJH 安装：固定可选；随动灰掉（Q10），悬停说明
        // 20261014 ZJH Q10b-T6：固定 / 随动 / 眼在手上都能选（悬停说明装在哪、标定看什么），按相机联动
        auto* pMount = new QComboBox(m_pTable);
        // 20261031 ZJH 三种安装方式逐个列，各带悬停说明
        for (const assembly::AsmMount e : {assembly::AsmMount::Fixed, assembly::AsmMount::Follow, assembly::AsmMount::FollowRot}) {
            pMount->addItem(assembly::mountText(e), static_cast<int>(e));  // 20261031 ZJH 字与数据
            pMount->setItemData(pMount->count() - 1, assembly::mountTip(e), Qt::ToolTipRole);  // 20261031 ZJH 悬停说明
        }
        pMount->setCurrentIndex(pMount->findData(static_cast<int>(p.eMount)));                 // 20261031 ZJH 选上当前安装方式
        guardWheel(pMount);   // 20261014 ZJH Q10b 评审 B-I3：不换安装方式（滚一格就把整台相机换掉、停手生效、EWMA 偏置清零）
        // 20261031 ZJH 换安装：同一台相机的别的行跟着换，再读回比对
        connect(pMount, &QComboBox::currentIndexChanged, this, [this, r] {
            if (!m_bFilling) linkMount(r);   // 20261014 ZJH 同一台相机的别的行跟着换
            onCellEdited();                  // 20261031 ZJH 读回、比对
        });
        m_pTable->setCellWidget(r, ColMount, pMount);  // 20261031 ZJH 放进安装列
        // 20261026 ZJH P2-g3 看哪个 Mark：文字格，空着显示「按相机」占位（灰字）
        auto* pLook = new QTableWidgetItem(p.strLookAt);
        pLook->setToolTip(tr("这个位置看哪个 Mark（方案级，生产画面格子标题写它）；空 = 按相机"));  // 20261031 ZJH 悬停说明：空 = 按相机
        m_pTable->setItem(r, ColLookAt, pLook);  // 20261031 ZJH 放进「看哪个 Mark」列
        // 20261026 ZJH P2-g3 目标从哪来：只目标行能选
        auto* pFrom = new QComboBox(m_pTable);
        pFrom->addItem(tr("拍一次留着"), false);      // 20261031 ZJH 数据假 = 拍一次留着
        pFrom->addItem(tr("每次拍"), true);         // 20261031 ZJH 数据真 = 每次拍
        pFrom->setItemData(1, tr("每一件都重拍目标：这一件做完（有复检 = 复检之后，没有 = 对位之后）目标作废"), Qt::ToolTipRole);  // 20261031 ZJH 「每次拍」的悬停说明
        pFrom->setCurrentIndex(p.bTargetEvery ? 1 : 0);  // 20261031 ZJH 选上当前值
        pFrom->setEnabled(p.eRole == assembly::AsmRole::Target);  // 20261031 ZJH 只目标行能选
        guardWheel(pFrom);  // 20261031 ZJH 没焦点不吃滚轮
        connect(pFrom, &QComboBox::currentIndexChanged, this, [this] { onCellEdited(); });  // 20261031 ZJH 换了 = 一次编辑
        m_pTable->setCellWidget(r, ColFrom, pFrom);               // 20261031 ZJH 放进「目标从哪来」列
        // 20261027 ZJH A2-a2b 定位方式：Mark 模板（缺省）/ 找顶点（两边求交；边缘来源在找顶点节点里选卡尺 / AI 边缘）
        auto* pLoc = new QComboBox(m_pTable);
        pLoc->addItem(tr("Mark 模板"), QString());                  // 20261031 ZJH 数据空 = Mark 模板（缺省）
        pLoc->addItem(tr("找顶点"), QLatin1String(assembly::kAsmLocatorCorner));  // 20261031 ZJH 找顶点
        // 20261031 ZJH 「找顶点」的悬停说明
        pLoc->setItemData(1, tr("找顶点：两条边各拟合一条直线求交，角点 + 边 1 朝向当这个位置的点（不用训练 Mark；边缘来源可选 AI 边缘）。改了定位方式，位置工位的定位节点换掉、参数回缺省"),
                          Qt::ToolTipRole);
        pLoc->setCurrentIndex(p.strLocator.isEmpty() ? 0 : 1);                 // 20261031 ZJH 选上当前定位方式
        guardWheel(pLoc);  // 20261031 ZJH 没焦点不吃滚轮
        connect(pLoc, &QComboBox::currentIndexChanged, this, [this] { onCellEdited(); });  // 20261031 ZJH 换了 = 一次编辑
        m_pTable->setCellWidget(r, ColLocator, pLoc);  // 20261031 ZJH 放进定位方式列
        // 20261010 ZJH 位置工位：只读
        auto* pSt = new QTableWidgetItem(p.strStation);
        pSt->setFlags(pSt->flags() & ~Qt::ItemIsEditable);  // 20261031 ZJH 去掉可编辑
        m_pTable->setItem(r, ColStation, pSt);              // 20261031 ZJH 放进位置工位列
    }
    m_bFilling = false;  // 20261031 ZJH 程序化填表结束
    refreshButtons();    // 20261031 ZJH 按钮可用性与摘要跟上
}

// 20261031 ZJH 某一格改了：读回表上这一份，比对并起停手定时器
void AsmPositionTable::onCellEdited() {
    if (m_bFilling) return;   // 20261010 ZJH 程序化填表：不算
    readBack();               // 20261010 ZJH 表格 → 行（不重摆表：回调还在栈上）
    notePending();            // 20261010 ZJH 比对、起定时器
}

// 20261031 ZJH 表格读回 m_vecRows：用途换种类时点号重给，新行的位置工位名跟着位置名走
void AsmPositionTable::readBack() {
    // 20261010 ZJH 逐行读界面上的四个字段；新行的位置工位名跟着位置名走（已有的不变：位置工位里有现场做的模板）
    for (int r = 0; r < m_vecRows.size() && r < m_pTable->rowCount(); ++r) {
        assembly::AsmPosition& p = m_vecRows[r];   // 20261010 ZJH 这一行
        const bool bNew = isNewRow(r);             // 20261010 ZJH 先判（判据看位置工位名，下面可能改它）
        if (const QTableWidgetItem* pName = m_pTable->item(r, ColName)) p.strName = pName->text().trimmed();  // 20261031 ZJH 位置名（去掉首尾空白）
        // 20261031 ZJH 相机（取下拉的数据，不是显示字）
        if (const auto* pCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColCamera))) p.strCamera = pCam->currentData().toString();
        // 20261013 ZJH Q9b 评审 B-M3：改写之前的用途（原来拿点号框能不能点判「上次是不是标定点」，祖先控件灰掉时它恒为假）
        const assembly::AsmRole eWas = p.eRole;
        // 20261031 ZJH 用途
        if (const auto* pRole = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColRole))) p.eRole = static_cast<assembly::AsmRole>(pRole->currentData().toInt());
        // 20261031 ZJH 点号框
        if (auto* pPoint = qobject_cast<QSpinBox*>(m_pTable->cellWidget(r, ColPoint))) {
            // 20261012 ZJH Q9b-T3 点号框跟用途：标定点固定 0、框灰掉；换回目标 / 对象回 1–8（程序化改，不算一次编辑）
            // 20261013 ZJH Q9c-T6 按种类比（标定点 / 料 / 目标对象）：料换成对象原来留着 Mark 序号当点号，换成料原来留着 1–8 的点号
            if (pointKind(eWas) != pointKind(p.eRole)) {
                // 20261013 ZJH Q9b 评审 B-M4：换回目标 / 对象时补缺伴的那个点号（原来一律给 1，常撞「点 1 有两个对象」）；换成料给没用的 Mark 序号
                assembly::AssemblyDef d;   // 20261013 ZJH 表上这一份
                // 20261031 ZJH 拿表上的行算缺伴的点号
                d.vecPositions = m_vecRows;
                const int nPoint = assembly::asmPairPoint(d, r, p.eRole);   // 20261013 ZJH 标定点给 0
                const QSignalBlocker blk(pPoint);  // 20261031 ZJH 程序化改，不发信号
                setPointRange(pPoint, p.eRole);    // 20261031 ZJH 按新用途定范围
                pPoint->setValue(nPoint);          // 20261031 ZJH 换上新点号
            }
            p.nPoint = pPoint->value();            // 20261031 ZJH 点号
        }
        // 20261031 ZJH 安装下拉
        if (auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColMount))) {
            // 20261027 ZJH P2-g 评审次要 5：目标+对象只许固定——改成它时安装下拉跟着改固定、同一台相机的别的行联动（程序化改）
            if (p.eRole == assembly::AsmRole::TargetRef && pMount->currentData().toInt() != static_cast<int>(assembly::AsmMount::Fixed)) {
                const QSignalBlocker blk(pMount);  // 20261031 ZJH 程序化改，不发信号
                pMount->setCurrentIndex(pMount->findData(static_cast<int>(assembly::AsmMount::Fixed)));  // 20261031 ZJH 改成固定
                linkMount(r);                      // 20261031 ZJH 同一台相机的别的行跟着换
            }
            p.eMount = static_cast<assembly::AsmMount>(pMount->currentData().toInt());                   // 20261031 ZJH 安装方式
        }
        if (const QTableWidgetItem* pLook = m_pTable->item(r, ColLookAt)) p.strLookAt = pLook->text().trimmed();   // 20261026 ZJH P2-g3
        // 20261031 ZJH 「目标从哪来」下拉
        if (auto* pFrom = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColFrom))) {
            // 20261026 ZJH P2-g3 只目标行有：用途改走了回「拍一次留着」、框灰掉（程序化改，不算一次编辑）
            if (p.eRole != assembly::AsmRole::Target && pFrom->currentIndex() != 0) {
                const QSignalBlocker blk(pFrom);  // 20261031 ZJH 程序化改，不发信号
                pFrom->setCurrentIndex(0);        // 20261031 ZJH 回「拍一次留着」
            }
            pFrom->setEnabled(p.eRole == assembly::AsmRole::Target);  // 20261031 ZJH 只目标行能选
            p.bTargetEvery = p.eRole == assembly::AsmRole::Target && pFrom->currentData().toBool();  // 20261031 ZJH 只有目标行选了「每次拍」才算
        }
        if (const auto* pLoc = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColLocator))) p.strLocator = pLoc->currentData().toString();   // 20261027 ZJH A2-a2b
        // 20261010 ZJH 新行：位置工位名 =「装配工位·位置名」，界面上那一格跟着改（只改文字，不删项）
        if (bNew) {
            p.strStation = assembly::positionStationName(m_strStation, p.strName);  // 20261031 ZJH 位置工位名 =「装配工位·位置名」
            // 20261031 ZJH 界面上那一格跟着改
            if (QTableWidgetItem* pSt = m_pTable->item(r, ColStation)) {
                m_bFilling = true;  // 20261031 ZJH 程序化改：不当成编辑
                pSt->setText(p.strStation);  // 20261031 ZJH 只改字，不删项
                m_bFilling = false;          // 20261031 ZJH 程序化改完
            }
        }
    }
}

// 20261031 ZJH 这一行是不是方案里还没有的（看位置工位名）
bool AsmPositionTable::isNewRow(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261010 ZJH 越界
    const QString& strSt = m_vecRows.at(nRow).strStation;      // 20261010 ZJH 它的位置工位名
    if (strSt.isEmpty()) return true;                          // 20261010 ZJH 还没起名
    // 20261010 ZJH 方案那一份里没有这个位置工位 = 新行
    for (const assembly::AsmPosition& q : m_defApplied.vecPositions) {
        if (q.strStation == strSt) return false;               // 20261031 ZJH 方案里有：不是新行
    }
    return true;  // 20261031 ZJH 方案里没有：新行
}

// 20261031 ZJH 与方案那一份比：不同才算有改动，有改动就起停手定时器
void AsmPositionTable::notePending() {
    m_bPending = !samePositions(m_vecRows, m_defApplied.vecPositions);   // 20261010 ZJH 与方案不同才算改动
    // 20261010 ZJH 有改动：说一句、起停手定时器；改回一样：清掉说法、停定时器
    if (m_bPending) {
        const QString strClash = lookAtClash();   // 20261026 ZJH P2-g3 两台相机看同一处：提示（不拒）
        setStatus(strClash.isEmpty() ? tr("改动停手后生效…") : tr("改动停手后生效…（%1）").arg(strClash), false);  // 20261031 ZJH 有撞的就一并说
        m_pDebounce->start();                     // 20261031 ZJH 起停手定时器
    } else {  // 20261031 ZJH 改回和方案一样
        setStatus(QString(), false);              // 20261031 ZJH 清掉说法
        m_pDebounce->stop();                      // 20261031 ZJH 停定时器
    }
    refreshButtons();  // 20261031 ZJH 按钮可用性与摘要跟上
}

// 20261031 ZJH 校验并应用表上这一份：合法就交组合根，忙时留着等动作结束
bool AsmPositionTable::applyNow() {
    m_pDebounce->stop();   // 20261010 ZJH 手动 / 到点都只应用一次
    readBack();            // 20261010 ZJH 以界面为准（定时器到点前可能又改过）
    // 20261010 ZJH 与方案一样：没有要生效的
    if (samePositions(m_vecRows, m_defApplied.vecPositions)) {
        if (m_bPending) setStatus(tr("与方案里的表一样，没有要生效的改动"), false);  // 20261031 ZJH 原来有改动才说一句
        m_bPending = false;  // 20261031 ZJH 没有要生效的
        refreshButtons();    // 20261031 ZJH 摘要跟上
        return true;         // 20261031 ZJH 算成了
    }
    m_bPending = true;                        // 20261031 ZJH 有改动
    assembly::AssemblyDef d = m_defApplied;   // 20261010 ZJH 方案那一份为底（品种、平台、运动……不归这张表管）
    d.vecPositions = m_vecRows;               // 20261010 ZJH 只换位置行
    QString strErr;                           // 20261010 ZJH 不合法的原因
    // 20261010 ZJH 不合法（中间态：配对不全、重名……）：说原因，等接着改
    if (!d.validate(&strErr)) {
        setStatus(tr("还不能生效：%1").arg(strErr), true);  // 20261031 ZJH 标红说原因
        return false;  // 20261031 ZJH 等接着改
    }
    // 20261031 ZJH 组合根没给改表入口
    if (!m_fnApply) {
        setStatus(tr("没接上：组合根没给改表入口"), true);                   // 20261031 ZJH 标红说没接上
        return false;     // 20261031 ZJH 没改成
    }
    const QVector<assembly::AsmPosition> vecWant = m_vecRows;   // 20261010 ZJH 要生效的这一份
    m_bPending = false;   // 20261010 ZJH 先放下：应用途中宿主按新方案调 setDef 时照新的重摆
    QString strWhy;       // 20261010 ZJH 没改成的原因 / 改成了但附带的告警
    if (!m_fnApply(d, &strWhy)) {  // 20261031 ZJH 交组合根：重生成主干、增删位置工位
        // 20261010 ZJH 没改成：方案原样不动，用户的改动留着
        m_bPending = true;
        m_vecRows = vecWant;       // 20261031 ZJH 表上换回要生效的那一份
        // 20261011 ZJH Q2a-T11（Q1 M10）中枢忙被拒：改动留着、停手定时器重启——动作一结束自己生效，不用再改一格去「碰」它。
        // 20261011 ZJH Q2a 评审（次要 9 升重要）：忙时不重摆——组合根在改方案之前就拒了、宿主没重铺，表上就是 vecWant；
        // 每 0.8 s 重摆一次会把正在输入的格子、弹开的下拉一次次关掉（长动作如标定走位可达数十秒）
        if (m_fnBusy && m_fnBusy()) {
            setStatus(tr("动作进行中：改动先留着，动作一结束自动生效…"), false);  // 20261031 ZJH 说清楚会自己生效
            m_pDebounce->start();  // 20261031 ZJH 停手定时器重启
            refreshButtons();      // 20261031 ZJH 摘要跟上
            return false;          // 20261031 ZJH 这次没生效
        }
        rebuildRows();   // 20261010 ZJH 别的原因没改成：应用途中若被重摆过，摆回来
        setStatus(tr("没改成：%1").arg(strWhy), true);  // 20261031 ZJH 标红说原因
        return false;                      // 20261031 ZJH 没改成
    }
    m_defApplied.vecPositions = vecWant;   // 20261010 ZJH 方案那一份跟上（宿主若已 setDef 过，结果一样）
    const QString strClash = lookAtClash();   // 20261026 ZJH P2-g3 两台相机看同一处：生效后照样提示
    if (!strWhy.isEmpty()) setStatus(tr("表已生效，但：%1").arg(strWhy), true);  // 20261031 ZJH 成了但有告警：标红说
    else if (!strClash.isEmpty()) setStatus(tr("已生效；注意：%1").arg(strClash), false);  // 20261031 ZJH 成了，有撞的提示一句
    else setStatus(tr("已生效：主干与位置工位已按新表重生成"), false);                      // 20261031 ZJH 成了
    refreshButtons();  // 20261031 ZJH 摘要跟上
    emit applied();    // 20261031 ZJH 通知宿主：新表进了方案
    return true;       // 20261031 ZJH 成了
}

// 20261031 ZJH 增删按钮的可用性与折叠头的摘要
void AsmPositionTable::refreshButtons() {
    m_pAdd->setEnabled(canAddRow());          // 20261010 ZJH 最多 16 行
    m_pRemove->setEnabled(canRemoveRow());    // 20261010 ZJH 至少 1 行
    // 20261010 ZJH 折叠头的摘要：位置数 · 点数 · 相机数（有没生效的改动时加一句）
    QSet<int> setPoints;          // 20261010 ZJH 点号
    QSet<QString> setCams;        // 20261010 ZJH 相机
    // 20261031 ZJH 数点号与相机
    for (const assembly::AsmPosition& p : m_vecRows) {
        // 20261012 ZJH Q9b-T3 标定点不配对，不算一个点；20261013 ZJH Q9c-T6 料也不算（点号是 Mark 序号，裁定 Q9c-R13）
        // 20261026 ZJH P2-g3 目标+对象自己成一个点
        if (p.eRole == assembly::AsmRole::Target || assembly::asmObjectSide(p.eRole)) setPoints.insert(p.nPoint);
        setCams.insert(p.strCamera);  // 20261031 ZJH 相机去重计数
    }
    // 20261031 ZJH 位置数 · 点数 · 相机数
    QString str = tr("拍照位置表 · %1 个位置 · %2 点 · %3 台相机").arg(m_vecRows.size()).arg(setPoints.size()).arg(setCams.size());
    if (m_bPending) str += QStringLiteral(" · ") + tr("有改动未生效");  // 20261031 ZJH 有没生效的改动：加一句
    m_pToggle->setText(str);  // 20261031 ZJH 摆进折叠头
}

// 20261031 ZJH 状态行：摆字与悬停全文，按语气上色
void AsmPositionTable::setStatus(const QString& strText, bool bError) {
    m_pStatus->setChipText(strText);  // 20261031 ZJH 摆字（窄了会让路）
    m_pStatus->setToolTip(strText);   // 20261031 ZJH 悬停看全文
    bindThemedColor(m_pStatus, bError ? &ThemeTokens::colorNgText : &ThemeTokens::colorTextDim);   // i18n: skip（样式）；20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

// 20261031 ZJH 新行的位置名：从「位置」加行数加 1 起往上找第一个没用过的（名字里不带空格）
QString AsmPositionTable::newRowName() const {
    QSet<QString> setNames;   // 20261010 ZJH 已有的位置名
    for (const assembly::AsmPosition& p : m_vecRows) setNames.insert(p.strName);  // 20261031 ZJH 收下已有的位置名
    // 20261010 ZJH 从「位置 n+1」往上找第一个没用过的
    for (int k = static_cast<int>(m_vecRows.size()) + 1;; ++k) {
        const QString str = QStringLiteral("位置%1").arg(k);   // i18n: skip（位置名是数据：位置工位名由它派生）
        if (!setNames.contains(str)) return str;             // 20261031 ZJH 没用过就是它
    }
}

int AsmPositionTable::rowCount() const { return static_cast<int>(m_vecRows.size()); }   // 20261010 ZJH 行数

bool AsmPositionTable::canAddRow() const { return m_vecRows.size() < assembly::kAsmMaxPositions; }   // 20261010 ZJH 最多 16 行

bool AsmPositionTable::canRemoveRow() const { return m_vecRows.size() > 1; }   // 20261010 ZJH 至少 1 行

// 20261031 ZJH 按「加一行」：按表上已有的行猜新行的相机、安装、用途与点号
bool AsmPositionTable::addRow() {
    if (!canAddRow()) return false;   // 20261010 ZJH 到 16 行了
    readBack();                       // 20261010 ZJH 先收下界面上的改动
    assembly::AsmPosition p;          // 20261010 ZJH 新行
    p.strName = newRowName();         // 20261031 ZJH 不重名的位置名
    // 20261010 ZJH 相机：跟上一行（一台相机常管相邻几个位置）；没有行就取方案里第一台
    p.strCamera = !m_vecRows.isEmpty() ? m_vecRows.last().strCamera : m_lstCameras.value(0);
    // 20261014 ZJH Q10b 评审 B-I2：新行跟它那台相机已有行的安装方式（一台相机一种；同向导滑块加行）
    // 20261031 ZJH 跟这台相机已有行的安装方式
    for (const assembly::AsmPosition& q : m_vecRows) {
        if (q.strCamera != p.strCamera) continue;  // 20261031 ZJH 别的相机：跳过
        p.eMount = q.eMount;                       // 20261031 ZJH 跟它
        break;
    }
    // 20261027 ZJH P2-g 评审次要 5：上料工位（只有目标+对象、没有目标 / 对象行）加的也是目标+对象（下一个空着的点号、跟它的相机）
    if (std::any_of(m_vecRows.cbegin(), m_vecRows.cend(), [](const assembly::AsmPosition& q) { return q.eRole == assembly::AsmRole::TargetRef; })
        && std::none_of(m_vecRows.cbegin(), m_vecRows.cend(), [](const assembly::AsmPosition& q) { return q.eRole == assembly::AsmRole::Target || q.eRole == assembly::AsmRole::Object; })) {
        assembly::AssemblyDef d;   // 20261027 ZJH 表上这一份
        d.vecPositions = m_vecRows;  // 20261031 ZJH 拿表上的行算空着的点号
        // 20261031 ZJH 跟第一行目标+对象的相机
        for (const assembly::AsmPosition& q : m_vecRows) {
            if (q.eRole != assembly::AsmRole::TargetRef) continue;  // 20261031 ZJH 不是目标+对象：跳过
            p.strCamera = q.strCamera;  // 20261031 ZJH 同一台相机
            p.eMount = assembly::AsmMount::Fixed;                   // 20261031 ZJH 目标+对象只许固定安装
            break;
        }
        p.eRole = assembly::AsmRole::TargetRef;                     // 20261031 ZJH 用途：目标+对象
        p.nPoint = assembly::asmPairPoint(d, -1, assembly::AsmRole::TargetRef);  // 20261031 ZJH 下一个空着的点号
        p.strStation = assembly::positionStationName(m_strStation, p.strName);   // 20261031 ZJH 位置工位名按位置名起
        m_vecRows.push_back(p);  // 20261031 ZJH 加进表上这一份
        rebuildRows();           // 20261031 ZJH 重摆（按钮回调里，表格的项不在栈上）
        m_pTable->selectRow(static_cast<int>(m_vecRows.size()) - 1);             // 20261031 ZJH 选中新行
        notePending();           // 20261031 ZJH 比对、起停手定时器
        return true;             // 20261031 ZJH 加上了
    }
    // 20261013 ZJH Q9c-T6 只拾取（没有核心段，没有目标 / 对象可配）：加料（下一个空着的 Mark 序号）；两个都有了加标定点（料盘相机要靠它标）
    if (!m_defApplied.hasCore()) {
        assembly::AssemblyDef d;   // 20261013 ZJH 表上这一份
        d.vecPositions = m_vecRows;  // 20261031 ZJH 拿表上的行算空着的 Mark 序号
        const auto nParts = std::count_if(m_vecRows.cbegin(), m_vecRows.cend(), [](const assembly::AsmPosition& q) { return q.eRole == assembly::AsmRole::Part; });  // 20261031 ZJH 已有几个料
        p.eRole = nParts < assembly::kAsmMaxPartMarks ? assembly::AsmRole::Part : assembly::AsmRole::Calib;  // 20261031 ZJH 料不到上限加料，到了加标定点
        p.nPoint = assembly::asmPairPoint(d, -1, p.eRole);   // 20261013 ZJH 料给没用的 Mark 序号、标定点给 0
        p.strStation = assembly::positionStationName(m_strStation, p.strName);  // 20261031 ZJH 位置工位名按位置名起
        m_vecRows.push_back(p);  // 20261031 ZJH 加进表上这一份
        rebuildRows();           // 20261031 ZJH 重摆
        m_pTable->selectRow(static_cast<int>(m_vecRows.size()) - 1);            // 20261031 ZJH 选中新行
        notePending();           // 20261031 ZJH 比对、起停手定时器
        return true;             // 20261031 ZJH 加上了
    }
    // 20261010 ZJH 用途与点号：有点号只配了一个用途时补上缺的那个；否则开一个新点号做目标
    QHash<int, int> mapRoles;   // 20261010 ZJH 点号 → 已有用途的位掩码（1 目标、2 对象）
    int nMaxPoint = 0;          // 20261010 ZJH 最大点号
    // 20261031 ZJH 扫一遍：记下每个点号已有哪几种用途、最大点号
    for (const assembly::AsmPosition& q : m_vecRows) {
        // 20261012 ZJH Q9b-T3 标定点不配对：不当成点 0 的对象；20261013 ZJH Q9c-T6 料也不配对（原来按【二值】当成对象，点 1 会被认成配齐）
        if (q.eRole == assembly::AsmRole::TargetRef) {   // 20261026 ZJH P2-g3 目标+对象占着自己的点（新点不落在它上面）
            nMaxPoint = std::max(nMaxPoint, q.nPoint);   // 20261031 ZJH 最大点号算上它
            continue;
        }
        if (q.eRole != assembly::AsmRole::Target && q.eRole != assembly::AsmRole::Object) continue;  // 20261031 ZJH 只看目标与对象
        mapRoles[q.nPoint] |= (q.eRole == assembly::AsmRole::Target ? 1 : 2);                        // 20261031 ZJH 记下这个点号有了哪种用途
        nMaxPoint = std::max(nMaxPoint, q.nPoint);  // 20261031 ZJH 最大点号
    }
    bool bFilled = false;   // 20261010 ZJH 补上了缺的那一个
    // 20261031 ZJH 找只配了一种用途的点号
    for (auto it = mapRoles.cbegin(); it != mapRoles.cend(); ++it) {
        if (it.value() == 1 || it.value() == 2) {  // 20261031 ZJH 只有目标或只有对象
            p.nPoint = it.key();                   // 20261031 ZJH 用这个点号
            p.eRole = it.value() == 1 ? assembly::AsmRole::Object : assembly::AsmRole::Target;  // 20261031 ZJH 补上缺的那种用途
            bFilled = true;                        // 20261031 ZJH 补上了
            break;
        }
    }
    if (!bFilled) {  // 20261031 ZJH 都配齐了：开新点号做目标
        p.nPoint = std::min(nMaxPoint + 1, assembly::kAsmMaxPoints);   // 20261010 ZJH 新点号（到 8 为止）
        p.eRole = assembly::AsmRole::Target;  // 20261031 ZJH 新点号先做目标
    }
    p.strStation = assembly::positionStationName(m_strStation, p.strName);   // 20261010 ZJH 位置工位名
    m_vecRows.push_back(p);                   // 20261031 ZJH 加进表上这一份
    rebuildRows();                                                // 20261010 ZJH 按钮的点击回调里重摆：表格本身的项不在栈上
    m_pTable->selectRow(static_cast<int>(m_vecRows.size()) - 1);   // 20261010 ZJH 选中新行
    notePending();  // 20261031 ZJH 比对、起停手定时器
    return true;    // 20261031 ZJH 加上了
}

// 20261031 ZJH 换了相机、「看哪个 Mark」空着：跟那台相机已有行在看的那一处
void AsmPositionTable::adoptLookAt(int nRow) {
    QTableWidgetItem* pLook = m_pTable->item(nRow, ColLookAt);   // 20261026 ZJH 这一行的格
    const auto* pCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColCamera));  // 20261031 ZJH 这一行的相机下拉
    if (!pLook || !pCam || !pLook->text().trimmed().isEmpty()) return;   // 20261026 ZJH 填过的不动
    const QString strCam = pCam->currentData().toString();               // 20261026 ZJH 换成的相机
    // 20261031 ZJH 找同一台相机、填过「看哪个 Mark」的第一行
    for (int r = 0; r < m_pTable->rowCount(); ++r) {
        if (r == nRow) continue;  // 20261031 ZJH 跳过自己
        const auto* pOther = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColCamera));  // 20261031 ZJH 那一行的相机
        const QTableWidgetItem* pOtherLook = m_pTable->item(r, ColLookAt);                  // 20261031 ZJH 那一行「看哪个 Mark」的格
        if (!pOther || !pOtherLook || pOther->currentData().toString() != strCam || pOtherLook->text().trimmed().isEmpty()) continue;  // 20261031 ZJH 不是同一台相机或没填：跳过
        m_bFilling = true;   // 20261026 ZJH 程序化改：不算一次编辑（换相机那一下已算）
        pLook->setText(pOtherLook->text().trimmed());  // 20261031 ZJH 照抄那一处
        m_bFilling = false;  // 20261031 ZJH 程序化改完
        return;   // 20261026 ZJH 跟第一行
    }
}

// 20261031 ZJH 两台不同相机看同一处时的说法（没有 = 空）
QString AsmPositionTable::lookAtClash() const {
    QHash<QString, QString> mapCamOf;   // 20261026 ZJH 看的那一处 → 第一台看它的相机
    // 20261031 ZJH 逐行登记「看的那一处 → 相机」，撞上别的相机就交回说法
    for (const assembly::AsmPosition& p : m_vecRows) {
        if (p.strLookAt.isEmpty()) continue;  // 20261031 ZJH 没填：不参与
        const auto it = mapCamOf.constFind(p.strLookAt);  // 20261031 ZJH 这一处登记过没有
        if (it == mapCamOf.cend()) mapCamOf.insert(p.strLookAt, p.strCamera);  // 20261031 ZJH 头一次见：登记
        else if (it.value() != p.strCamera) return tr("相机「%1」与「%2」都在看「%3」（看同一个 Mark 的不同角也合法）").arg(it.value(), p.strCamera, p.strLookAt);  // 20261031 ZJH 已有别的相机在看：交回说法
    }
    return QString();   // 20261026 ZJH 没有
}

// 20261031 ZJH 用例口子：填「看哪个 Mark」
bool AsmPositionTable::setLookAt(int nRow, const QString& strLookAt) {
    QTableWidgetItem* pLook = m_pTable->item(nRow, ColLookAt);  // 20261031 ZJH 那一格
    if (!pLook) return false;    // 20261031 ZJH 没有这一行
    pLook->setText(strLookAt);   // 20261026 ZJH 与用户打字同一条路（itemChanged → onCellEdited）
    return true;                 // 20261031 ZJH 填上了
}

// 20261031 ZJH 「看哪个 Mark」格此刻的字（没有这一行 = 空）
QString AsmPositionTable::lookAtOf(int nRow) const {
    const QTableWidgetItem* pLook = m_pTable->item(nRow, ColLookAt);  // 20261031 ZJH 那一格
    return pLook ? pLook->text() : QString();  // 20261031 ZJH 交回它的字
}

// 20261031 ZJH 用例口子：选「目标从哪来」（只目标行能选）
bool AsmPositionTable::setTargetEvery(int nRow, bool bEvery) {
    auto* pFrom = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColFrom));  // 20261031 ZJH 那一格的下拉
    if (!pFrom || !pFrom->isEnabled()) return false;   // 20261026 ZJH 不是目标行
    pFrom->setCurrentIndex(bEvery ? 1 : 0);            // 20261031 ZJH 每次拍 / 拍一次留着
    return true;  // 20261031 ZJH 选上了
}

// 20261031 ZJH 用例口子：选定位方式
bool AsmPositionTable::setLocator(int nRow, const QString& strLocator) {
    auto* pLoc = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColLocator));  // 20261031 ZJH 那一格的下拉
    if (!pLoc) return false;       // 20261031 ZJH 没有这一行
    const int nIdx = pLoc->findData(strLocator);  // 20261031 ZJH 按数据找那一项
    if (nIdx < 0) return false;    // 20261031 ZJH 没有这种定位方式
    pLoc->setCurrentIndex(nIdx);   // 20261027 ZJH 与用户选下拉同一条路
    return true;                   // 20261031 ZJH 选上了
}

// 20261031 ZJH 「目标从哪来」能不能选（只目标行亮）
bool AsmPositionTable::fromEditable(int nRow) const {
    const auto* pFrom = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColFrom));  // 20261031 ZJH 那一格的下拉
    return pFrom && pFrom->isEnabled();  // 20261031 ZJH 有且亮着
}

// 20261031 ZJH 用例口子：选中第 nRow 行连按两下「删这一行」
bool AsmPositionTable::removeRow(int nRow) {
    if (!canRemoveRow() || nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261010 ZJH 只剩 1 行 / 越界
    return pressRemove(nRow) && pressRemove(nRow);   // 20261011 ZJH Q2a-T11 连按两下（与用户确认删除同一条路）
}

// 20261031 ZJH 用例口子：选中第 nRow 行按一下「删这一行」
bool AsmPositionTable::pressRemove(int nRow) {
    if (!canRemoveRow() || nRow < 0 || nRow >= m_vecRows.size()) return false;   // 20261011 ZJH 只剩 1 行 / 越界
    m_pTable->selectRow(nRow);   // 20261011 ZJH 选中这一行
    m_pRemove->click();          // 20261011 ZJH 按「删这一行」（与用户点同一条路）
    return true;                 // 20261031 ZJH 按过了
}

bool AsmPositionTable::removeArmed() const { return m_nArmedRow >= 0 && m_pArm->isActive(); }   // 20261011 ZJH 正待确认

QString AsmPositionTable::removeButtonText() const { return m_pRemove->text(); }   // 20261011 ZJH 按钮上的字

// 20261031 ZJH 按了「删这一行」：同一行 3 秒内第二下才删，否则只待确认
void AsmPositionTable::onRemoveClicked() {
    const int nSel = m_pTable->currentRow();                      // 20261011 ZJH 选中的行（没选为 −1）
    const int nRow = nSel >= 0 ? nSel : rowCount() - 1;           // 20261011 ZJH 没选中：最后一行
    if (!canRemoveRow() || nRow < 0 || nRow >= m_vecRows.size()) return;   // 20261011 ZJH 只剩 1 行 / 越界
    // 20261011 ZJH 同一行、3 秒内的第二下：删
    if (removeArmed() && m_nArmedRow == nRow) {
        setRemoveArmed(-1);  // 20261031 ZJH 先撤待确认
        doRemoveRow(nRow);   // 20261031 ZJH 真删
        return;              // 20261031 ZJH 删完就结束
    }
    setRemoveArmed(nRow);   // 20261011 ZJH 第一下（或换了一行）：待确认
}

// 20261031 ZJH 待确认第 nRow 行（越界或 −1 = 撤销待确认、按钮复原）
void AsmPositionTable::setRemoveArmed(int nRow) {
    // 20261028 ZJH P3-e：不再取主题令牌——待确认改用按钮语气（样式表按令牌给），不再自己拼字色
    m_nArmedRow = nRow;
    // 20261031 ZJH 行号有效：进入待确认
    if (nRow >= 0 && nRow < m_vecRows.size()) {
        // 20261011 ZJH 待确认：按钮换字换色，3 秒不点作废（不弹窗，用户 09-30「主界面就地」）
        m_pRemove->setText(tr("再点一次删除「%1」").arg(m_vecRows.at(nRow).strName));
        setButtonTone(m_pRemove, ButtonTone::Stop);   // 20261028 ZJH P3-e（审核 V9）：待确认 = 红实心白字（原来自己染琥珀字，切主题不换）
        m_pArm->start();  // 20261031 ZJH 起 3 秒倒计时
    } else {              // 20261031 ZJH 撤销待确认
        m_nArmedRow = -1;  // 20261031 ZJH 没有待确认的行
        m_pRemove->setText(tr("删这一行"));                 // 20261031 ZJH 按钮字复原
        setButtonTone(m_pRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e：撤了待确认，回平时的红描边
        m_pArm->stop();    // 20261031 ZJH 停倒计时
    }
}

// 20261031 ZJH 真删一行：先收下界面改动，删后重摆、比对
void AsmPositionTable::doRemoveRow(int nRow) {
    readBack();                       // 20261010 ZJH 先收下界面上的改动
    m_vecRows.removeAt(nRow);         // 20261031 ZJH 删掉这一行
    rebuildRows();                    // 20261011 ZJH 按钮的点击回调里重摆：表格本身的项不在栈上（同加一行）
    notePending();                    // 20261031 ZJH 比对、起停手定时器
}

// 20261031 ZJH 用例口子：改位置名
bool AsmPositionTable::setName(int nRow, const QString& strName) {
    QTableWidgetItem* pItem = m_pTable->item(nRow, ColName);   // 20261010 ZJH 位置名那一格
    if (!pItem) return false;  // 20261031 ZJH 没有这一行
    pItem->setText(strName);   // 20261010 ZJH 发 itemChanged → onCellEdited（与用户改字同一条路）
    return true;               // 20261031 ZJH 改了
}

// 20261031 ZJH 用例口子：选相机
bool AsmPositionTable::setCamera(int nRow, const QString& strCam) {
    auto* pCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColCamera));   // 20261010 ZJH 相机下拉
    const int nIdx = pCam ? pCam->findData(strCam) : -1;  // 20261031 ZJH 候选里找这台相机
    if (nIdx < 0) return false;   // 20261010 ZJH 没有这一行 / 候选里没有这台相机
    pCam->setCurrentIndex(nIdx);  // 20261010 ZJH 发 currentIndexChanged → onCellEdited
    return true;                  // 20261031 ZJH 选上了
}

// 20261031 ZJH 用例口子：选用途
bool AsmPositionTable::setRole(int nRow, assembly::AsmRole eRole) {
    auto* pRole = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColRole));   // 20261010 ZJH 用途下拉
    const int nIdx = pRole ? pRole->findData(static_cast<int>(eRole)) : -1;        // 20261031 ZJH 下拉里找这种用途
    if (nIdx < 0) return false;  // 20261031 ZJH 没有这一行或没有这种用途
    pRole->setCurrentIndex(nIdx);  // 20261031 ZJH 发 currentIndexChanged，走编辑那条路
    return true;                   // 20261031 ZJH 选上了
}

// 20261031 ZJH 点号框能不能改（标定点灰掉）
bool AsmPositionTable::pointEditable(int nRow) const {
    const auto* pPoint = qobject_cast<const QSpinBox*>(m_pTable->cellWidget(nRow, ColPoint));   // 20261012 ZJH 点号框
    return pPoint && pPoint->isEnabled();  // 20261031 ZJH 有且亮着
}

QString AsmPositionTable::summaryText() const { return m_pToggle->text(); }                    // 20261031 ZJH 折叠头上的摘要全文

// 20261031 ZJH 用途下拉此刻选的（没有这一行 = 目标）
assembly::AsmRole AsmPositionTable::roleOf(int nRow) const {
    const auto* pRole = qobject_cast<const QComboBox*>(m_pTable->cellWidget(nRow, ColRole));   // 20261012 ZJH 用途下拉
    return pRole ? static_cast<assembly::AsmRole>(pRole->currentData().toInt()) : assembly::AsmRole::Target;  // 20261031 ZJH 交回选的用途
}

// 20261031 ZJH 点号框里的数（没有这一行 = −1）
int AsmPositionTable::pointOf(int nRow) const {
    const auto* pPoint = qobject_cast<const QSpinBox*>(m_pTable->cellWidget(nRow, ColPoint));   // 20261012 ZJH 点号框
    return pPoint ? pPoint->value() : -1;  // 20261031 ZJH 交回点号
}

// 20261031 ZJH 用例口子：改点号
bool AsmPositionTable::setPoint(int nRow, int nPoint) {
    auto* pPoint = qobject_cast<QSpinBox*>(m_pTable->cellWidget(nRow, ColPoint));   // 20261010 ZJH 点号框
    if (!pPoint) return false;  // 20261031 ZJH 没有这一行
    pPoint->setValue(nPoint);   // 20261031 ZJH 发 valueChanged，走编辑那条路
    return true;                // 20261031 ZJH 改了
}

// 20261031 ZJH 第 nRow 行改了安装：同一台相机的别的行跟着换
void AsmPositionTable::linkMount(int nRow) {
    const auto* pSrc = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColMount));   // 20261014 ZJH 改的那一行的安装下拉
    const auto* pCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColCamera));  // 20261014 ZJH 它的相机
    if (!pSrc || !pCam) return;                    // 20261031 ZJH 没有这一行
    const QVariant vMount = pSrc->currentData();   // 20261014 ZJH 选的安装方式
    m_bFilling = true;                             // 20261014 ZJH 程序化改：不再连带
    // 20261031 ZJH 逐行看：同一台相机的跟着换
    for (int r = 0; r < m_pTable->rowCount(); ++r) {
        const auto* pOtherCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColCamera));                  // 20261031 ZJH 那一行的相机
        auto* pOther = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColMount));  // 20261031 ZJH 那一行的安装下拉
        if (r == nRow || !pOtherCam || !pOther || pOtherCam->currentData() != pCam->currentData()) continue;   // 20261014 ZJH 自己 / 别的相机
        pOther->setCurrentIndex(pOther->findData(vMount));  // 20261031 ZJH 换成同一种安装
    }
    m_bFilling = false;  // 20261031 ZJH 程序化改完
}

// 20261031 ZJH 第 nRow 行换了相机：跟那台相机已有行的安装方式
void AsmPositionTable::adoptMount(int nRow) {
    const auto* pCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColCamera));   // 20261014 ZJH 换了相机的那一行
    auto* pMine = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColMount));         // 20261031 ZJH 这一行的安装下拉
    if (!pCam || !pMine) return;  // 20261031 ZJH 没有这一行
    // 20261031 ZJH 找同一台相机的第一行
    for (int r = 0; r < m_pTable->rowCount(); ++r) {
        const auto* pOtherCam = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColCamera));                  // 20261031 ZJH 那一行的相机
        const auto* pOther = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, ColMount));                      // 20261031 ZJH 那一行的安装下拉
        if (r == nRow || !pOtherCam || !pOther || pOtherCam->currentData() != pCam->currentData()) continue;   // 20261014 ZJH 自己 / 别的相机
        m_bFilling = true;                                          // 20261014 ZJH 程序化改
        pMine->setCurrentIndex(pMine->findData(pOther->currentData()));   // 20261014 ZJH 跟那台相机已有的行
        m_bFilling = false;  // 20261031 ZJH 程序化改完
        return;              // 20261031 ZJH 跟第一行就够
    }
}

QWidget* AsmPositionTable::cellWidgetForTest(int nRow, int nCol) const { return m_pTable->cellWidget(nRow, nCol); }   // 20261014 ZJH Q10b 评审 B-I3 用例口子

// 20261031 ZJH 用例口子：选安装方式
bool AsmPositionTable::setMount(int nRow, assembly::AsmMount eMount) {
    auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColMount));   // 20261014 ZJH 安装下拉
    const int nIdx = pMount ? pMount->findData(static_cast<int>(eMount)) : -1;       // 20261031 ZJH 下拉里找这种安装
    if (nIdx < 0) return false;      // 20261031 ZJH 没有这一行或没有这种安装
    pMount->setCurrentIndex(nIdx);   // 20261014 ZJH 发 currentIndexChanged → 联动 → onCellEdited
    return true;                     // 20261031 ZJH 选上了
}

// 20261031 ZJH 安装下拉此刻选的（没有这一行 = 固定）
assembly::AsmMount AsmPositionTable::mountOf(int nRow) const {
    const auto* pMount = qobject_cast<const QComboBox*>(m_pTable->cellWidget(nRow, ColMount));  // 20261031 ZJH 那一格的下拉
    return pMount ? static_cast<assembly::AsmMount>(pMount->currentData().toInt()) : assembly::AsmMount::Fixed;  // 20261031 ZJH 交回选的安装方式
}

// 20261031 ZJH 安装下拉里「随动」那一项能不能选
bool AsmPositionTable::followSelectable(int nRow) const {
    const auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColMount));   // 20261010 ZJH 安装下拉
    const auto* pModel = pMount ? qobject_cast<const QStandardItemModel*>(pMount->model()) : nullptr;  // 20261031 ZJH 下拉背后的项模型（看项的可用状态）
    return pModel && pModel->item(1) && pModel->item(1)->isEnabled();   // 20261010 ZJH 「随动」那一项能不能选
}

// 20261031 ZJH 「随动」那一项的悬停说明
QString AsmPositionTable::followTip(int nRow) const {
    const auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, ColMount));  // 20261031 ZJH 那一格的下拉
    const auto* pModel = pMount ? qobject_cast<const QStandardItemModel*>(pMount->model()) : nullptr;  // 20261031 ZJH 下拉背后的项模型
    return (pModel && pModel->item(1)) ? pModel->item(1)->toolTip() : QString();                       // 20261031 ZJH 交回第 1 项的悬停说明
}

// 20261031 ZJH 位置工位列的文字
QString AsmPositionTable::stationOf(int nRow) const {
    const QTableWidgetItem* pItem = m_pTable->item(nRow, ColStation);   // 20261010 ZJH 位置工位那一格
    return pItem ? pItem->text() : QString();  // 20261031 ZJH 交回它的字
}

QString AsmPositionTable::statusText() const { return m_pStatus->chipText(); }   // 20261010 ZJH 状态行全文

bool AsmPositionTable::expanded() const { return !m_pBody->isHidden(); }   // 20261010 ZJH 展开着（不看祖先是否可见）

// 20261031 ZJH 展开 / 收起主体，箭头跟着变
void AsmPositionTable::setExpanded(bool bOn) {
    m_pBody->setVisible(bOn);                                           // 20261010 ZJH 主体显隐
    m_pToggle->setArrowType(bOn ? Qt::DownArrow : Qt::RightArrow);     // 20261010 ZJH 箭头跟上
}

}  // namespace quartz::ui
