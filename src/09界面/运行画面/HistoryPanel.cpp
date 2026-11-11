// 20260915 ZJH M3-T4：历史面板（见 HistoryPanel.h 头注）
#include "HistoryPanel.h"
#include "CheckItemTable.h"
#include "GridShape.h"         // 20261111 ZJH 多路回看：行列沿用运行画面网格的排法
#include "NodeErrors.h"
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "Logger.h"   // 20260915 ZJH 重摆耗时诊断

#include <QElapsedTimer>

#include <QCheckBox>
#include <QGridLayout>
#include <QFrame>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <QResizeEvent>      // 20261111 ZJH 多路回看：路格里的图随格子大小重缩
#include <cmath>

namespace quartz::ui {

namespace {
constexpr int kColPart = 0, kColTime = 1, kColResult = 2, kColLatency = 3;  // 20261031 ZJH 列表四列：件号、时间、结果、时延
QString resultText(const HistoryEntry& e) { return e.bAborted ? QCoreApplication::translate("quartz::ui::HistoryPanel", "已停止") : (e.bOk ? QStringLiteral("OK") : QStringLiteral("NG")); }  // 20261031 ZJH 结果列的字：中途停下的写「已停止」，否则 OK 或 NG
// 没件号就用运行序号，前面加「序」区分（20260928 ZJH ⑤b R1：原先加「#」，与逐个检测的「#3」撞了记法）
QString partText(const HistoryEntry& e) { return e.nPartNo > 0 ? QString::number(e.nPartNo) : QCoreApplication::translate("quartz::ui::HistoryPanel", "序 %1").arg(e.nRunSeq); }

// 20261111 ZJH 多路回看里一格的图：存着源小图，格子变大变小时按新大小等比重缩（QLabel 自己只会摆一张固定大小的 pixmap）。
// 尺寸策略用 Ignored：不让图的大小反过来撑大格子（否则缩回去时被自己的 pixmap 卡住）
class RouteImageLabel : public QLabel {
public:
    explicit RouteImageLabel(QWidget* pParent) : QLabel(pParent) {
        setAlignment(Qt::AlignCenter);   // 20261111 ZJH 图居中摆
        setMinimumSize(48, 36);          // 20261111 ZJH 小格子里也别缩成一条缝
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);   // 20261111 ZJH 大小由网格定，不由图定
    }
    void setImage(const QImage& img) {
        m_img = img;   // 20261111 ZJH 存下源小图
        setProperty("routeImage", img);   // 20261111 ZJH 同时挂成属性（用例按它核「这一格是哪一路的图」，不依赖缩放后的 pixmap）
        refit();       // 20261111 ZJH 按当前大小摆一次
    }
protected:
    void resizeEvent(QResizeEvent* pEvent) override {
        QLabel::resizeEvent(pEvent);   // 20261111 ZJH 先走基类
        refit();                       // 20261111 ZJH 格子大小变了：重缩
    }
private:
    void refit() {
        if (m_img.isNull()) { setPixmap(QPixmap()); return; }   // 20261111 ZJH 这一路没留图：不摆图
        setPixmap(QPixmap::fromImage(m_img).scaled(size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));   // 20261111 ZJH 等比缩到格子大小
    }
    QImage m_img;   // 20261111 ZJH 源小图（缩略图或回看大图）
};
}

// 20261031 ZJH 建左边两页与右边回看区，接好定时器与点选
HistoryPanel::HistoryPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QHBoxLayout(this);  // 20261031 ZJH 外层水平布局：只装一个分割器
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    auto* pSplit = new QSplitter(Qt::Horizontal, this);                // 20261031 ZJH 左右分割：左两页、右回看

    // ---- 左：两页 ----
    m_pTabs = new QTabWidget(this);
    auto* pListPage = new QWidget(this);  // 20261031 ZJH 「最近」页
    auto* pListLayout = new QVBoxLayout(pListPage);  // 20261031 ZJH 「最近」页的竖向布局
    pListLayout->setContentsMargins(0, 0, 0, 0);     // 20261031 ZJH 页内不留边
    m_pOnlyNg = new QCheckBox(tr("只看 NG"), pListPage);  // 20261031 ZJH 勾上后列表只列 NG
    pListLayout->addWidget(m_pOnlyNg);                  // 20261031 ZJH 勾选框放在列表上方
    m_pTable = new QTableWidget(0, 4, pListPage);       // 20261031 ZJH 最近 N 件列表，四列
    m_pTable->setHorizontalHeaderLabels({tr("件号"), tr("时间"), tr("结果"), tr("时延")});  // 20261031 ZJH 四列表头
    m_pTable->verticalHeader()->setVisible(false);      // 20261031 ZJH 不要行号列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);                  // 20261031 ZJH 点一格选整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);                 // 20261031 ZJH 一次只回看一件
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);                   // 20261031 ZJH 只读
    m_pTable->setShowGrid(false);  // 20261031 ZJH 不画格线
    // 20260915 ZJH 真机实测修正（两条）：① 时间列按内容、件号列吃剩余——面板被摆进 2×2 的小格子时时间被挤成"0…"；
    // ② **列宽不能用 ResizeToContents 自动模式**：那种模式下每一次 setItem 都让表头重量整列（O(行数)），200 行 × 4 列
    // 填一遍是 O(n²)——实测一次重摆 15.6 s，主线程"未响应"。改成 Interactive，填完之后 resizeColumnsToContents() 量一次
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(false);  // 20261031 ZJH 末列不拉伸（件号列另设拉伸）
    m_pTable->horizontalHeader()->setHighlightSections(false);   // 20261031 ZJH 选中时表头不加亮
    pListLayout->addWidget(m_pTable, 1);  // 20261031 ZJH 列表吃满剩余高度
    m_pTabs->addTab(pListPage, tr("最近"));                        // 20261031 ZJH 列表页挂进页签

    m_pWall = new QListWidget(this);      // 20261031 ZJH NG 墙：只放 NG 件的缩略图
    m_pWall->setViewMode(QListView::IconMode);                   // 20261031 ZJH 图标墙模式
    m_pWall->setIconSize(QSize(160, 120));                       // 20261031 ZJH 缩略图大小
    m_pWall->setResizeMode(QListView::Adjust);                   // 20261031 ZJH 窗口变宽变窄时重新排
    m_pWall->setMovement(QListView::Static);   // 20261031 ZJH 图块不许拖动
    m_pWall->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pWall->setWordWrap(true);                // 20261031 ZJH 件号与时刻两行字可以折行
    m_pTabs->addTab(m_pWall, tr("NG 墙"));      // 20261031 ZJH 墙挂进第二页
    pSplit->addWidget(m_pTabs);                // 20261031 ZJH 两页放在分割器左边

    // ---- 右：回看 ----
    auto* pRight = new QWidget(this);  // 20261031 ZJH 右半回看区
    auto* pRightLayout = new QVBoxLayout(pRight);  // 20261031 ZJH 回看区的竖向布局
    pRightLayout->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 回看区不留边
    m_pCaption = new QLabel(pRight);   // 20261028 ZJH P3-g：起始不写字（「点一件回看」改由下面的空状态说）
    // 20261028 ZJH P3-g（审核 V12）：还没点任何一件时，图位摆空状态（原来顶上一行「点一件回看」+ 一块空白）
    m_pImageEmpty = new EmptyState(pRight);   // 20261028 ZJH 空状态（住在回看图位）
    m_pImageEmpty->setContent(QString::fromLatin1(icons::kHistory), tr("点一件回看"), tr("左边点一行，或在「NG 墙」里点一张：图与检查项在这里"));   // 20261028 ZJH 图标 + 标题 + 两条入口
    m_pImage = new QLabel(pRight);      // 20261031 ZJH 回看图位
    m_pImage->setObjectName(QStringLiteral("historyImage"));   // 20261111 ZJH 用例按名字找单图位
    m_pImage->setMinimumSize(96, 72);   // 20260915 ZJH 小格子里也摆得下（图按可用大小缩放，最小只是别缩成一条缝）
    m_pImage->setAlignment(Qt::AlignCenter);  // 20261031 ZJH 图居中摆
    m_pImage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);  // 20261031 ZJH 图位随面板放大
    m_pChecks = new CheckItemTable(pRight);   // 20261031 ZJH 回看那一件的检查项表
    m_pChecks->setHeaderShown(false);   // 20261028 ZJH P3-i：回看里的检查项表嵌在右半边、下面紧跟图，不要区块标题条
    pRightLayout->addWidget(m_pCaption);         // 20261031 ZJH 最上一行：那一件的说明
    pRightLayout->addWidget(m_pImage, 2);        // 20261031 ZJH 图位占两份高度
    pRightLayout->addWidget(m_pImageEmpty, 2);   // 20261028 ZJH P3-g：与图同一格位（两者只露一个）
    // 20261111 ZJH 多路存图：多路工位点开一件时，大图区按路数分格并排看各路（与单图位同一格位，三者只露一个）
    m_pRouteGrid = new QWidget(pRight);   // 20261111 ZJH 分格区
    m_pRouteGrid->setObjectName(QStringLiteral("historyRouteGrid"));   // 20261111 ZJH 用例按名字找
    m_pRouteLayout = new QGridLayout(m_pRouteGrid);   // 20261111 ZJH 每路一格，行列在 fillRouteGrid 里按 gridShape 摆
    m_pRouteLayout->setContentsMargins(0, 0, 0, 0);   // 20261111 ZJH 分格区不留边
    m_pRouteLayout->setSpacing(uiTokens().nSpace2);   // 20261111 ZJH 格与格之间取刻度令牌
    pRightLayout->addWidget(m_pRouteGrid, 2);         // 20261111 ZJH 与图位同样占两份高度
    m_pRouteGrid->hide();                              // 20261111 ZJH 起始藏着：点开多路件才露
    m_pImage->hide();                            // 20261028 ZJH 起始没点：图位藏、空状态露（showEntry 换过来）
    pRightLayout->addWidget(m_pChecks, 1);       // 20261031 ZJH 检查项表占一份高度
    pSplit->addWidget(pRight);                   // 20261031 ZJH 回看区放在分割器右边
    pSplit->setStretchFactor(0, 1);              // 20261031 ZJH 左右各占一半
    pSplit->setStretchFactor(1, 1);              // 20261031 ZJH 左右各占一半
    pLayout->addWidget(pSplit);                  // 20261031 ZJH 分割器铺满整个面板

    m_pRebuildTimer = new QTimer(this);          // 20261031 ZJH 合并重摆用的定时器
    m_pRebuildTimer->setSingleShot(true);        // 20261031 ZJH 单发：一次变化只摆一次
    m_pRebuildTimer->setInterval(300);           // 20261031 ZJH 300 ms 内的多次变化合成一次
    connect(m_pRebuildTimer, &QTimer::timeout, this, &HistoryPanel::rebuild);  // 20261031 ZJH 时间到了整表重摆
    connect(m_pOnlyNg, &QCheckBox::toggled, this, [this](bool) { rebuild(); });  // 20261031 ZJH 切换「只看 NG」立刻重摆
    // 20261031 ZJH 列表选中一行：回看那一件
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this] {
        const QList<QTableWidgetItem*> lst = m_pTable->selectedItems();          // 20261031 ZJH 当前选中的格子
        if (lst.isEmpty()) return;  // 20261031 ZJH 没有选中（如清空选择时）不管
        const QTableWidgetItem* pItem = m_pTable->item(lst.first()->row(), kColPart);  // 20261031 ZJH 取那一行的件号格，工位与序号挂在它上面
        if (pItem) showEntry(pItem->data(Qt::UserRole).toString(), pItem->data(Qt::UserRole + 1).toULongLong());  // 20261031 ZJH 按工位与运行序号回看
    });
    // 20261031 ZJH 墙上点一张：回看那一件
    connect(m_pWall, &QListWidget::itemClicked, this, [this](QListWidgetItem* pItem) {
        if (pItem) showEntry(pItem->data(Qt::UserRole).toString(), pItem->data(Qt::UserRole + 1).toULongLong());  // 20261031 ZJH 按工位与运行序号回看
    });
    rebuild();  // 20261031 ZJH 先按空台账摆一次
}

// 20261031 ZJH 换台账：断开旧的、订阅新的、立刻重摆
void HistoryPanel::setStore(HistoryStore* pStore) {
    if (m_pStore) disconnect(m_pStore, nullptr, this, nullptr);  // 20261031 ZJH 有旧台账先断开它的全部连接
    m_pStore = pStore;  // 20261031 ZJH 记下新台账，不拥有
    if (m_pStore) connect(m_pStore, &HistoryStore::changed, this, &HistoryPanel::scheduleRebuild);  // 20261031 ZJH 新台账每变一次就排一次重摆
    rebuild();          // 20261031 ZJH 当场按新台账重摆
}

// 20261031 ZJH 面板露出来：补摆一次
void HistoryPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先走基类的显示处理
    rebuild();   // 藏着的时候没重摆，露出来先补一次
}

// 20261031 ZJH 台账变了：合并成一次重摆
void HistoryPanel::scheduleRebuild() {
    if (!isVisible()) return;                       // 看不见的面板不白摆
    if (!m_pRebuildTimer->isActive()) m_pRebuildTimer->start();   // 300 ms 内的多条合并成一次
}

// 20261031 ZJH 按台账重摆列表与 NG 墙，并刷新两页的件数
void HistoryPanel::rebuild() {
    QElapsedTimer timer;  // 20261031 ZJH 量重摆耗时，太慢时记日志
    timer.start();        // 20261031 ZJH 开始计时
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 主题色：结果列的字色
    const QVector<HistoryEntry> vec = m_pStore ? (m_pOnlyNg->isChecked() ? m_pStore->ngEntries() : m_pStore->entries()) : QVector<HistoryEntry>{};  // 20261031 ZJH 勾了只看 NG 取 NG 件，否则取全部，没台账为空
    {
        const QSignalBlocker blocker(m_pTable);         // 20261031 ZJH 填表期间不发选中变化，免得触发回看
        m_pTable->setUpdatesEnabled(false);   // 填表期间不重绘；列宽在填完后量一次（见构造函数里的注释）
        m_pTable->setRowCount(static_cast<int>(vec.size()));  // 20261031 ZJH 行数一次设好
        int nSelect = -1;                     // 20261031 ZJH 要重新选中的行，-1 = 不在表里
        for (int i = 0; i < vec.size(); ++i) {                // 20261031 ZJH 每一件一行，按台账顺序
            const HistoryEntry& e = vec[i];                   // 20261031 ZJH 这一件
            auto* pPart = new QTableWidgetItem(partText(e));  // 20261031 ZJH 件号格
            pPart->setData(Qt::UserRole, e.strStation);       // 20261031 ZJH 件号格挂工位名，回看时用
            pPart->setData(Qt::UserRole + 1, QVariant::fromValue(e.nRunSeq));  // 20261031 ZJH 件号格挂运行序号，回看时用
            auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("HH:mm:ss.zzz")));  // 20261031 ZJH 时间格：毫秒精度的时刻
            auto* pResult = new QTableWidgetItem(resultText(e));               // 20261031 ZJH 结果格
            pResult->setTextAlignment(Qt::AlignCenter);                        // 20261031 ZJH 结果居中
            pResult->setForeground(e.bAborted ? t.colorTextDim : (e.bOk ? t.colorOkText : t.colorNgText));  // 20261031 ZJH 已停止灰、OK 绿、NG 红
            auto* pLat = new QTableWidgetItem(QStringLiteral("%1 ms").arg(e.nLatencyUs / 1000.0, 0, 'f', 1));  // 20261031 ZJH 时延格：微秒换成毫秒，一位小数
            pLat->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);         // 20261031 ZJH 时延右对齐
            m_pTable->setItem(i, kColPart, pPart);  // 20261031 ZJH 放进件号列
            m_pTable->setItem(i, kColTime, pTime);  // 20261031 ZJH 放进时间列
            m_pTable->setItem(i, kColResult, pResult);  // 20261031 ZJH 放进结果列
            m_pTable->setItem(i, kColLatency, pLat);    // 20261031 ZJH 放进时延列
            if (e.strStation == m_strShownStation && e.nRunSeq == m_nShownSeq) nSelect = i;  // 20261031 ZJH 正是当前回看的那一件：记下行号
        }
        m_pTable->clearSelection();            // 20261031 ZJH 先清掉旧选中
        if (nSelect >= 0) m_pTable->selectRow(nSelect);  // 20261031 ZJH 回看那一件还在表里：重新选中
        m_pTable->resizeColumnsToContents();   // 一次性量列宽（O(n)），件号列随后吃剩余
        m_pTable->horizontalHeader()->setSectionResizeMode(kColPart, QHeaderView::Stretch);  // 20261031 ZJH 件号列吃剩余宽度
        m_pTable->setUpdatesEnabled(true);     // 20261031 ZJH 填完恢复重绘
    }
    // ---- NG 墙 ----
    {
        const QSignalBlocker blocker(m_pWall);  // 20261031 ZJH 重摆墙期间不发信号
        m_pWall->setUpdatesEnabled(false);   // IconMode + Adjust 每加一项都重排，先关重绘
        m_pWall->clear();                    // 20261031 ZJH 清掉旧图块
        const QVector<HistoryEntry> vecNg = m_pStore ? m_pStore->ngEntries() : QVector<HistoryEntry>{};  // 20261031 ZJH 墙上只放 NG 件，与「只看 NG」勾选无关
        for (const HistoryEntry& e : vecNg) {  // 20261031 ZJH 每件 NG 一张图块
            auto* pItem = new QListWidgetItem(m_pWall);  // 20261031 ZJH 新图块直接挂在墙上
            pItem->setIcon(e.imgThumb.isNull() ? QIcon() : QIcon(QPixmap::fromImage(e.imgThumb)));       // 20261031 ZJH 有缩略图就当图标，没有就空图标
            pItem->setText(QStringLiteral("%1\n%2").arg(partText(e), QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("HH:mm:ss"))));  // 20261031 ZJH 两行字：件号、时刻
            pItem->setData(Qt::UserRole, e.strStation);  // 20261031 ZJH 图块挂工位名，回看时用
            pItem->setData(Qt::UserRole + 1, QVariant::fromValue(e.nRunSeq));  // 20261031 ZJH 图块挂运行序号，回看时用
            pItem->setToolTip(tr("工位 %1 · 运行序号 %2").arg(e.strStation).arg(e.nRunSeq));  // 20261031 ZJH 悬停写工位与运行序号
        }
        m_pWall->setUpdatesEnabled(true);  // 20261031 ZJH 填完恢复重绘
    }
    m_pTabs->setTabText(0, tr("最近 %1 件").arg(m_pStore ? m_pStore->size() : 0));  // 20261031 ZJH 第一页页签写台账里的件数
    if (timer.elapsed() > 100) QZ_LOGW("HistoryPanel", QStringLiteral("重摆耗时 %1 ms（%2 行）").arg(timer.elapsed()).arg(vec.size()));  // 20261031 ZJH 重摆超过 100 ms 记警告
    m_pTabs->setTabText(1, tr("NG 墙 %1").arg(m_pStore ? m_pStore->ngEntries().size() : 0));  // 20261031 ZJH 第二页页签写 NG 件数
}

// 20261111 ZJH 多路件的回看分格：每路一格（上面一行路名角标、下面是那一路的图），行列沿用运行画面网格的 gridShape（2 路并排、3–4 路 2×2…），
// 超过 9 路时 gridShape 封顶 3×3 不够用，改按近似方阵排。每次都清了重摆——路数可能每件不同
void HistoryPanel::fillRouteGrid(const HistoryEntry& entry) {
    while (QLayoutItem* pItem = m_pRouteLayout->takeAt(0)) {   // 20261111 ZJH 清掉上一件的路格
        if (QWidget* pOld = pItem->widget()) {   // 20261111 ZJH 旧路格控件
            pOld->hide();           // 20261111 ZJH 先藏起来
            pOld->setParent(nullptr);   // 20261111 ZJH 摘出父子树（按名字找控件时不会再找到旧的）
            pOld->deleteLater();    // 20261111 ZJH 延后销毁
        }
        delete pItem;   // 20261111 ZJH 布局项本身
    }
    // 20261111 ZJH 评审：QGridLayout 的行列数只增不减、伸缩因子也留着——上一件 4 路（2×2）留下的第二行 / 第二列伸缩要复位，不然这一件 2 路时下半格空着
    for (int r = 0; r < m_pRouteLayout->rowCount(); ++r) m_pRouteLayout->setRowStretch(r, 0);         // 20261111 ZJH 每行伸缩清零
    for (int c = 0; c < m_pRouteLayout->columnCount(); ++c) m_pRouteLayout->setColumnStretch(c, 0);   // 20261111 ZJH 每列伸缩清零
    const int nRoutes = static_cast<int>(entry.vecRoutes.size());   // 20261111 ZJH 这一件的路数
    GridShape shape = gridShape(nRoutes);   // 20261111 ZJH 行列：运行画面网格同一个函数
    if (nRoutes > 9) {   // 20261111 ZJH 超过 9 路：近似方阵
        shape.nCols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(nRoutes))));   // 20261111 ZJH 列数 = ceil(√n)
        shape.nRows = (nRoutes + shape.nCols - 1) / shape.nCols;   // 20261111 ZJH 行数够放下
    }
    for (int i = 0; i < nRoutes; ++i) {   // 20261111 ZJH 逐路摆一格
        const HistoryRouteImage& ri = entry.vecRoutes.at(i);   // 20261111 ZJH 这一路的小图
        auto* pCell = new QFrame(m_pRouteGrid);   // 20261111 ZJH 一格：路名 + 图
        pCell->setObjectName(QStringLiteral("historyRouteCell"));   // 20261111 ZJH 用例按名字找
        auto* pCellLayout = new QVBoxLayout(pCell);   // 20261111 ZJH 格内竖排：角标在上、图在下
        pCellLayout->setContentsMargins(0, 0, 0, 0);  // 20261111 ZJH 格内不留边
        pCellLayout->setSpacing(uiTokens().nSpace1);  // 20261111 ZJH 角标与图贴近（取刻度令牌）
        auto* pName = new QLabel(ri.strLabel, pCell);   // 20261111 ZJH 角标：路名（图像源节点名 / 相机名，是用户起的名字，不翻译）
        pName->setObjectName(QStringLiteral("historyRouteName"));   // 20261111 ZJH 用例按名字找
        pName->setProperty("routeIndex", i);   // 20261111 ZJH 第几路（用例按它排序）
        QFont fontName = pName->font();   // 20261111 ZJH 路名用加粗字体（不走样式表，免得压掉全局字号）
        fontName.setBold(true);           // 20261111 ZJH 加粗，一眼看出这是哪一路
        pName->setFont(fontName);         // 20261111 ZJH 设上
        auto* pImg = new RouteImageLabel(pCell);   // 20261111 ZJH 这一路的图
        pImg->setObjectName(QStringLiteral("historyRouteImage"));   // 20261111 ZJH 用例按名字找
        pImg->setProperty("routeIndex", i);   // 20261111 ZJH 第几路
        const QImage& imgRoute = ri.imgPreview.isNull() ? ri.imgThumb : ri.imgPreview;   // 20261111 ZJH 有大图用大图，没有用缩略图
        pImg->setImage(imgRoute);   // 20261111 ZJH 摆图（空图 = 这一路没留）
        if (imgRoute.isNull()) pImg->setText(tr("这一路没留图"));   // 20261111 ZJH 没留图时写一句说明
        pCellLayout->addWidget(pName);       // 20261111 ZJH 角标
        pCellLayout->addWidget(pImg, 1);     // 20261111 ZJH 图占满格内剩余
        m_pRouteLayout->addWidget(pCell, i / shape.nCols, i % shape.nCols);   // 20261111 ZJH 按行列放进网格（先填满一行再下一行）
        m_pRouteLayout->setRowStretch(i / shape.nCols, 1);       // 20261111 ZJH 各行等高
        m_pRouteLayout->setColumnStretch(i % shape.nCols, 1);    // 20261111 ZJH 各列等宽
    }
}

// 20261031 ZJH 回看一件：换图、写说明、填检查项
void HistoryPanel::showEntry(const QString& strStation, quint64 nRunSeq) {
    if (!m_pStore) return;  // 20261031 ZJH 没台账：什么都不做
    const HistoryEntry* pEntry = m_pStore->find(strStation, nRunSeq);  // 20261031 ZJH 按工位与运行序号在台账里找
    if (!pEntry) { m_pCaption->setText(tr("这一件已经不在最近的台账里")); return; }  // 20261031 ZJH 已被挤出台账：只写一句说明
    m_strShownStation = strStation;  // 20261031 ZJH 记下当前回看的工位
    m_nShownSeq = nRunSeq;   // 20261031 ZJH 记下当前回看的序号
    m_pImageEmpty->hide();   // 20261028 ZJH P3-g：点了一件——空状态换成图位
    const bool bMulti = pEntry->vecRoutes.size() >= 2;   // 20261111 ZJH 多路件：大图区按路分格
    m_pRouteGrid->setVisible(bMulti);   // 20261111 ZJH 多路件露分格区，单路件收起
    m_pImage->setVisible(!bMulti);      // 20261028 ZJH P3-g：单路件图位露出来；多路件换成分格区
    if (bMulti) fillRouteGrid(*pEntry);   // 20261111 ZJH 多路件：摆各路的图与角标
    const QImage& img = pEntry->imgPreview.isNull() ? pEntry->imgThumb : pEntry->imgPreview;  // 20261031 ZJH 有大图用大图，没有用缩略图
    if (bMulti) {   // 20261111 ZJH 多路件：单图位用不上，清掉上一件的图免得留着过期的图
        m_pImage->setPixmap(QPixmap());   // 20261111 ZJH 清图
        m_pImage->setText(QString());     // 20261111 ZJH 清字
    } else if (img.isNull()) {      // 20261031 ZJH 一张图都没留
        m_pImage->setPixmap(QPixmap());  // 20261031 ZJH 清掉上一件的图
        m_pImage->setText(tr("这一件没留图（OK 件按节流留图，NG 件都留）"));  // 20261031 ZJH 写为什么没图
    } else {                 // 20261031 ZJH 有图：清掉文字摆图
        m_pImage->setText(QString());                       // 20261031 ZJH 清掉没图时的说明
        m_pImage->setPixmap(QPixmap::fromImage(img).scaled(m_pImage->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));  // 20261031 ZJH 按图位大小等比缩放摆上
    }
    // 20261031 ZJH 说明一行：件号、时刻、结果、时延
    m_pCaption->setText(tr("件号 %1 · %2 · %3 · 时延 %4 ms")
                            .arg(partText(*pEntry), QDateTime::fromMSecsSinceEpoch(pEntry->nTsMs).toString(QStringLiteral("HH:mm:ss.zzz")),
                                 resultText(*pEntry))
                            .arg(pEntry->nLatencyUs / 1000.0, 0, 'f', 1));
    m_pChecks->setContent(pEntry->pDisplay ? pEntry->pDisplay->items : QVector<abi::CheckItem>{}, nodeErrorsOf(pEntry->pDisplay.get()));  // 20261031 ZJH 检查项表：那一件的检查项与失败节点
}

}
