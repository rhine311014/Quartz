// 20260915 ZJH M3-T3：图集面板（见 ImageSetPanel.h 头注）
#include "ImageSetPanel.h"
#include "AppSettings.h"   // 20260915 ZJH 记住上次的图集目录
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

#include "Icons.h"           // 20261104 ZJH P3a：图集带展开 / 收起钮的箭头图标（themedIcon）

#include <QDir>               // 20261104 ZJH P3a：图集带里的目录按本机分隔符写
#include <QFileDialog>
#include <QHBoxLayout>
#include <QResizeEvent>       // 20261104 ZJH P3a：图集带宽度变了重新省略
#include <QToolButton>        // 20261104 ZJH P3a：图集带的展开 / 收起钮
#include <algorithm>          // 20261104 ZJH P3a：std::max
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColFile = 0, kColHint = 1, kColNow = 2, kColUs = 3, kColChange = 4;  // 20261031 ZJH 对比表五列的列号
// 20261031 ZJH 原判定的显示字：没有标注为横线，1 为 OK，其余为 NG
QString hintText(int nHint) { return nHint < 0 ? QStringLiteral("—") : (nHint == 1 ? QStringLiteral("OK") : QStringLiteral("NG")); }
}

// 20261031 ZJH 构造：上方目录条，中间对比表或空状态，下方汇总，再接各按钮与双击
ImageSetPanel::ImageSetPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 整个面板的竖直布局
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：四周 8 px（原 6，取刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：各行之间 4 px（刻度令牌）

    auto* pBar = new QHBoxLayout;  // 20261031 ZJH 顶部一行：目录框、两个按钮、进度
    m_pDir = new QLineEdit(this);  // 20261031 ZJH 显示当前图集目录
    m_pDir->setReadOnly(true);     // 20261031 ZJH 只读，改目录走「选目录…」
    m_pDir->setPlaceholderText(tr("图集目录（png/bmp/jpg/tif；子目录 OK/NG 或文件名前缀 OK_/NG_ 当原判定）"));  // 20261031 ZJH 没选目录时提示支持的格式与原判定的标法
    m_pPick = new QPushButton(tr("选目录…"), this);  // 20261031 ZJH 「选目录…」按钮
    m_pRun = new QPushButton(tr("模拟运行"), this);   // 20261031 ZJH 「模拟运行」按钮
    m_pRun->setEnabled(false);                    // 20261031 ZJH 还没图集，先不可点
    m_pProgress = new QLabel(this);               // 20261031 ZJH 进度标签
    pBar->addWidget(m_pDir, 1);                   // 20261031 ZJH 目录框占满剩余宽度
    pBar->addWidget(m_pPick);                     // 20261031 ZJH 选目录按钮
    pBar->addWidget(m_pRun);                      // 20261031 ZJH 模拟运行按钮
    pBar->addWidget(m_pProgress);                 // 20261031 ZJH 进度标签放最右
    pLayout->addLayout(pBar);                     // 20261031 ZJH 顶部一行挂进面板

    m_pTable = new QTableWidget(0, 5, this);      // 20261031 ZJH 五列的对比表
    m_pTable->setHorizontalHeaderLabels({tr("文件"), tr("原判定"), tr("现判定"), tr("耗时"), tr("变化")});  // 20261031 ZJH 列标题
    m_pTable->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要行号列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一下选中整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);                 // 20261031 ZJH 一次只选一行
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);                   // 20261031 ZJH 只看不改
    m_pTable->setShowGrid(false);  // 20261031 ZJH 不画网格线
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 同 HistoryPanel 的教训：填完量一次
    m_pTable->horizontalHeader()->setStretchLastSection(false);                     // 20261031 ZJH 最后一列不自动撑满
    m_pTable->setToolTip(tr("双击一行：在编辑区选中工具，拿这张图就地试跑（调机态）"));  // 20261031 ZJH 悬停提示双击的用途
    pLayout->addWidget(m_pTable, 1);                        // 20261031 ZJH 表格占满中间剩余高度
    // 20261028 ZJH P3-g（审核 V12）：还没选图集（或目录里没有图）时，表格位摆空状态，主按钮就是「选目录…」
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH P3-g：空状态（归本面板所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kFolderOpen), tr("还没有图集"), tr("选一个图集目录，再点「模拟运行」：每张图的原判定与现判定列在这里"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pEmpty->setAction(tr("选目录…"), [this] { m_pPick->click(); });   // 20261028 ZJH 同上面那颗「选目录…」（只弹选择框，不删本空状态）
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）
    m_pTable->hide();   // 20261028 ZJH 起始没有图集：先摆空状态（fillRows 按有没有图换）

    m_pSummary = new QLabel(this);   // 20261028 ZJH P3-gi 评审 7：起始不写字——原来那句「选一个图集目录，再点「模拟运行」」空状态的说明已经写了，不说两遍（载入 / 跑完由 loadDirectory 等填）
    m_pSummary->setWordWrap(true);   // 20261031 ZJH 汇总长句自动换行
    pLayout->addWidget(m_pSummary);  // 20261031 ZJH 汇总挂在最下方

    // 20260915 ZJH 上次用过的图集目录直接列出来（只扫目录名，不读像素，代价可忽略）；目录已不在就当没有
    const QString strLast = AppSettings::imageSetDir();
    if (!strLast.isEmpty()) loadDirectory(strLast);  // 20261031 ZJH 有上次的目录就直接载入
    connect(m_pPick, &QPushButton::clicked, this, &ImageSetPanel::onPickDir);  // 20261031 ZJH 选目录按钮接弹框
    connect(m_pRun, &QPushButton::clicked, this, &ImageSetPanel::onRunClicked);  // 20261031 ZJH 模拟运行按钮接开跑或停止
    // 20261031 ZJH 双击一行：转交宿主拿这张图打开节点设置窗口
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        if (nRow < 0 || nRow >= m_set.vecEntries.size()) return;                 // 20261031 ZJH 行号越界不处理
        emit openRequested(m_fnStation ? m_fnStation() : QString(), m_set.vecEntries[nRow].strPath);  // 20261031 ZJH 带上当前工位名与这张图的路径
    });
}

// 20261031 ZJH 注入批跑执行器与取流程、取工位名的回调
void ImageSetPanel::setSupport(BatchRunner* pRunner, FlowFn fnFlow, StationFn fnStation) {
    if (m_pRunner) disconnect(m_pRunner, nullptr, this, nullptr);  // 20261031 ZJH 先断开旧执行器的全部连接
    m_pRunner = pRunner;  // 20261031 ZJH 换成新执行器
    m_fnFlow = std::move(fnFlow);  // 20261031 ZJH 存下取流程的回调
    m_fnStation = std::move(fnStation);  // 20261031 ZJH 存下取工位名的回调
    if (m_pRunner) {                     // 20261031 ZJH 有执行器才接它的信号
        connect(m_pRunner, &BatchRunner::itemDone, this, &ImageSetPanel::onItemDone);  // 20261031 ZJH 每完成一张填一行
        connect(m_pRunner, &BatchRunner::finished, this, &ImageSetPanel::onFinished);  // 20261031 ZJH 全部跑完或被停写汇总
        // 20261031 ZJH 进度：已完成几张 / 共几张
        connect(m_pRunner, &BatchRunner::progress, this, [this](int nDone, int nTotal) {
            m_pProgress->setText(QStringLiteral("%1 / %2").arg(nDone).arg(nTotal));    // 20261031 ZJH 写进进度标签
        });
    }
    m_pRun->setEnabled(m_pRunner && !m_set.vecEntries.isEmpty());                      // 20261031 ZJH 有执行器且有图才能点模拟运行
}

// 20261031 ZJH 扫一个目录载入图集，失败在汇总行说明并返回假
bool ImageSetPanel::loadDirectory(const QString& strDir) {
    QString strErr;  // 20261031 ZJH 扫目录或读索引的错误说明
    ImageSet set;    // 20261031 ZJH 扫出来的图集
    if (!scanImageSet(strDir, &set, &strErr)) { m_pSummary->setText(strErr); return false; }  // 20261031 ZJH 扫不了就在汇总行说明，返回失败
    if (!applyIndexJson(&set, &strErr)) m_pSummary->setText(strErr);   // 索引坏了只提示，图照样列
    m_set = set;     // 20261031 ZJH 换成新图集
    m_vecResults.clear();  // 20261031 ZJH 旧结果作废
    m_pDir->setText(m_set.strDir);  // 20261031 ZJH 目录框显示新目录
    fillRows();                     // 20261031 ZJH 按新图集重建表格
    int nHinted = 0;                // 20261031 ZJH 带原判定的张数
    for (const ImageSetEntry& e : m_set.vecEntries) if (e.nHint >= 0) ++nHinted;  // 20261031 ZJH 数一数有几张带原判定
    // 20261031 ZJH 汇总：没图说没图，有图说共几张、几张带原判定
    QString strSummary = m_set.vecEntries.isEmpty() ? tr("这个目录里没有图片")
                                                    : tr("%1 张图，其中 %2 张带原判定；点「模拟运行」对比").arg(m_set.vecEntries.size()).arg(nHinted);   // 20261111 ZJH 汇总文字
    // 20261111 ZJH 评审 G1：跳过了同组帧就说一句（第二路起的图不进图集，免得统计翻倍）
    if (m_set.nSkippedPeers > 0) strSummary += tr("（已跳过 %1 张同组帧）").arg(m_set.nSkippedPeers);
    m_pSummary->setText(strSummary);
    m_pRun->setEnabled(m_pRunner && !m_set.vecEntries.isEmpty());                 // 20261031 ZJH 有执行器且有图才能点模拟运行
    m_pProgress->clear();  // 20261031 ZJH 进度清空
    emit loaded();         // 20261104 ZJH P3a：图集带那一行跟着换张数、目录
    return true;           // 20261031 ZJH 载入成功
}

// 20261104 ZJH P3a：带原判定的张数
int ImageSetPanel::hintedCount() const {
    int nHinted = 0;   // 20261104 ZJH 张数
    for (const ImageSetEntry& e : m_set.vecEntries) {
        if (e.nHint >= 0) ++nHinted;   // 20261104 ZJH 带原判定
    }
    return nHinted;   // 20261104 ZJH 交回
}

// ============================================================================
// 20261104 ZJH P3a 图集带（见头文件）
// ============================================================================

// 20261104 ZJH 构造：一行——「图集」、张数与目录（省略，全文悬停）、展开 / 收起钮；跟着面板载入换字
ImageSetStrip::ImageSetStrip(ImageSetPanel* pPanel, QWidget* pParent) : QFrame(pParent), m_pPanel(pPanel) {
    setObjectName(QStringLiteral("imageSetStrip"));   // 20261104 ZJH 用例按名字找
    auto* pL = new QHBoxLayout(this);                 // 20261104 ZJH 横排一行
    pL->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH 左右 8、上下 4
    pL->setSpacing(uiTokens().nSpace2);               // 20261104 ZJH 之间 8
    auto* pTitle = new QLabel(tr("图集"), this);      // 20261104 ZJH 名字（原型 .shd 的 b）
    pTitle->setObjectName(QStringLiteral("imageSetStripTitle"));   // 20261104 ZJH 用例按名字找
    QFont fnt = pTitle->font();                       // 20261104 ZJH 加粗
    fnt.setBold(true);
    pTitle->setFont(fnt);
    pL->addWidget(pTitle);                            // 20261104 ZJH 最左
    m_pInfo = new QLabel(this);                       // 20261104 ZJH 张数 · 目录
    m_pInfo->setObjectName(QStringLiteral("imageSetStripInfo"));   // 20261104 ZJH 用例按名字找
    m_pInfo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261104 ZJH 横向不报宽：目录长短不撑工作区（省略按此刻的宽现算）
    pL->addWidget(m_pInfo, 1);                        // 20261104 ZJH 吃满中间
    m_pToggle = new QToolButton(this);                // 20261104 ZJH 展开 / 收起
    m_pToggle->setObjectName(QStringLiteral("imageSetStripToggle"));   // 20261104 ZJH 用例按名字找
    m_pToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);       // 20261104 ZJH 图标 + 字
    m_pToggle->setAutoRaise(true);                    // 20261104 ZJH 扁平
    connect(m_pToggle, &QToolButton::clicked, this, &ImageSetStrip::toggleRequested);   // 20261104 ZJH 点了交宿主（宿主改网格、再回来 setExpanded）
    pL->addWidget(m_pToggle);                         // 20261104 ZJH 最右
    if (m_pPanel) connect(m_pPanel, &ImageSetPanel::loaded, this, &ImageSetStrip::refresh);   // 20261104 ZJH 面板换了图集：跟着换字
    setExpanded(false);                               // 20261104 ZJH 缺省收起（原型 imgsetOpen: false）
    refresh();                                        // 20261104 ZJH 先写一遍此刻的
}

// 20261104 ZJH 按面板此刻的图集写那一句：张数（几张带原判定）· 目录；没选目录说一句
void ImageSetStrip::refresh() {
    const QString strDir = m_pPanel ? m_pPanel->directory() : QString();   // 20261104 ZJH 目录
    QString strText;   // 20261104 ZJH 那一句
    if (strDir.isEmpty()) strText = tr("还没选图集目录：展开后点「选目录…」");   // 20261104 ZJH 没选
    else strText = tr("%1 张图，其中 %2 张带原判定 · %3").arg(m_pPanel->imageCount()).arg(m_pPanel->hintedCount()).arg(QDir::toNativeSeparators(strDir));   // 20261104 ZJH 张数 · 目录
    m_strFull = strText;   // 20261104 ZJH 记下全文
    m_pInfo->setToolTip(strText);   // 20261104 ZJH 全文在悬停
    m_pInfo->setText(fontMetrics().elidedText(strText, Qt::ElideMiddle, std::max(1, m_pInfo->width())));   // 20261104 ZJH 放不下中间省略（目录头尾都有用）
}

// 20261104 ZJH 展开 / 收起之后按钮换字与图标（宿主摆完网格调）
void ImageSetStrip::setExpanded(bool bOpen) {
    m_bOpen = bOpen;   // 20261104 ZJH 记下
    m_pToggle->setText(bOpen ? tr("收起") : tr("展开对比表"));   // 20261104 ZJH 字（原型：展开对比表 / 收起）
    m_pToggle->setIcon(themedIcon(QString::fromLatin1(bOpen ? icons::kChevronUp : icons::kChevronDown)));   // 20261104 ZJH 箭头走图标（界面文字里不放 ▾ ▴）
    m_pToggle->setToolTip(bOpen ? tr("收起图集：工作区占满中间那一格") : tr("展开图集：选目录、模拟运行、对比表摆在工作区下面"));   // 20261104 ZJH 悬停说会怎样
}

// 20261104 ZJH 宽度变了：按新宽重新省略
void ImageSetStrip::resizeEvent(QResizeEvent* pEvent) {
    QFrame::resizeEvent(pEvent);   // 20261104 ZJH 先照常
    m_pInfo->setText(fontMetrics().elidedText(m_strFull, Qt::ElideMiddle, std::max(1, m_pInfo->width())));   // 20261104 ZJH 再省略
}

// 20261104 ZJH 用例口：点展开 / 收起（与人点同一颗）
void ImageSetStrip::clickToggle() { m_pToggle->click(); }

// 20261031 ZJH 弹目录框选图集，载入成功就记进设置
void ImageSetPanel::onPickDir() {
    const QString strDir = QFileDialog::getExistingDirectory(this, tr("选择图集目录"), m_set.strDir);  // 20261031 ZJH 弹系统目录框，从当前目录开始
    if (strDir.isEmpty()) return;  // 20261031 ZJH 取消了就不做
    if (loadDirectory(strDir)) AppSettings::setImageSetDir(strDir);   // 下次打开第 ② 步直接列出来
}

// 20261031 ZJH 模拟运行按钮：在跑时请求停止，空闲时取当前流程开跑
void ImageSetPanel::onRunClicked() {
    if (!m_pRunner) return;  // 20261031 ZJH 没注入执行器不做
    if (m_pRunner->busy()) { m_pRunner->cancel(); m_pRun->setText(tr("正在停…")); m_pRun->setEnabled(false); return; }  // 20261031 ZJH 在跑：请求停止，按钮变「正在停…」并禁用
    if (!m_fnFlow || !m_fnStation) return;  // 20261031 ZJH 回调没注入不做
    const vision::Flow flow = m_fnFlow();   // 20261031 ZJH 取当前工位的流程
    if (flow.nodes.isEmpty()) { m_pSummary->setText(tr("当前工位没有流程，先去编辑流程")); return; }  // 20261031 ZJH 流程是空的：提示先去编辑流程
    m_vecResults.clear();                   // 20261031 ZJH 旧结果作废
    fillRows();  // 20261031 ZJH 结果列回到占位
    if (!m_pRunner->start(flow, m_fnStation(), m_set.vecEntries)) { m_pSummary->setText(tr("执行器正忙，稍后再试")); return; }  // 20261031 ZJH 执行器在忙开不了跑时提示
    setBusyUi(true);                        // 20261031 ZJH 进入在跑状态
}

// 20261031 ZJH 批跑完成一张：记结果，填现判定、耗时与变化三列
void ImageSetPanel::onItemDone(int nIndex, const BatchItemResult& result) {
    if (nIndex < 0 || nIndex >= m_pTable->rowCount()) return;  // 20261031 ZJH 行号越界不处理
    if (m_vecResults.size() <= nIndex) m_vecResults.resize(nIndex + 1);  // 20261031 ZJH 结果表不够长就扩到这一行
    m_vecResults[nIndex] = result;  // 20261031 ZJH 记下这张的结果
    const ThemeTokens& t = Theme::instance().tokens();                   // 20261031 ZJH 当前主题令牌，取文字色
    // 20261031 ZJH 往这一行某列写一格：居中、指定字色
    auto set = [this, nIndex](int nCol, const QString& strText, const QColor& color) {
        auto* pItem = new QTableWidgetItem(strText);                     // 20261031 ZJH 新的单元格
        pItem->setTextAlignment(Qt::AlignCenter);                        // 20261031 ZJH 居中
        pItem->setForeground(color);  // 20261031 ZJH 字色
        m_pTable->setItem(nIndex, nCol, pItem);  // 20261031 ZJH 放进表格，旧格由表格删掉
    };
    if (!result.bRan) {               // 20261031 ZJH 这张没跑成：读图或执行失败
        set(kColNow, tr("失败"), t.colorNgText);   // 20261031 ZJH 现判定写失败
        set(kColUs, QStringLiteral("—"), t.colorTextDim);  // 20261031 ZJH 耗时不适用
        set(kColChange, QStringLiteral("—"), t.colorTextDim);  // 20261031 ZJH 变化不适用
        m_pTable->item(nIndex, kColNow)->setToolTip(result.strError);  // 20261031 ZJH 失败原因放进悬停提示
        return;  // 20261031 ZJH 这一行填完
    }
    set(kColNow, result.bOk ? QStringLiteral("OK") : QStringLiteral("NG"), result.bOk ? t.colorOkText : t.colorNgText);  // 20261031 ZJH 现判定：OK 或 NG，配对应字色
    set(kColUs, QStringLiteral("%1 ms").arg(result.nUs / 1000.0, 0, 'f', 1), t.colorText);  // 20261031 ZJH 耗时，微秒换成毫秒
    if (result.entry.nHint < 0) set(kColChange, QStringLiteral("—"), t.colorTextDim);       // 20261031 ZJH 没有原判定：变化不适用
    else if ((result.entry.nHint == 1) == result.bOk) set(kColChange, tr("一致"), t.colorTextDim);  // 20261031 ZJH 原判定与现判定一致
    // 20261031 ZJH 不一致：标误判，写明从什么判成了什么
    else set(kColChange, tr("误判 %1→%2").arg(hintText(result.entry.nHint), result.bOk ? QStringLiteral("OK") : QStringLiteral("NG")), t.colorNgText);
}

// 20261031 ZJH 批跑结束或被停：存结果、退出在跑态、写汇总、重新量列宽
void ImageSetPanel::onFinished(const QVector<BatchItemResult>& vecResults, bool bCancelled) {
    m_vecResults = vecResults;  // 20261031 ZJH 存下全部结果
    setBusyUi(false);           // 20261031 ZJH 退出在跑状态
    const BatchSummary s = batchSummaryOf(vecResults);  // 20261031 ZJH 按全部结果汇总
    // 20261031 ZJH 汇总第一句：被停就加前缀，跑了几张、OK 几张、NG 几张
    QString strText = tr("%1跑了 %2 / %3 张：OK %4，NG %5").arg(bCancelled ? tr("已停止。") : QString()).arg(s.nRan).arg(s.nTotal).arg(s.nOk).arg(s.nNg);
    if (s.nFailed > 0) strText += tr("，读图/执行失败 %1").arg(s.nFailed);  // 20261031 ZJH 有失败的才补一句
    if (s.nHinted > 0) strText += tr("；带原判定 %1 张，误判 %2 张").arg(s.nHinted).arg(s.nMismatch);  // 20261031 ZJH 有原判定的才补误判数
    strText += tr("。改一个参数再跑一遍，看误判数变不变；双击一行在编辑区拿那一张就地试跑");               // 20261031 ZJH 结尾说下一步怎么用
    m_pSummary->setText(strText);  // 20261031 ZJH 写进汇总行
    m_pTable->resizeColumnsToContents();  // 20261031 ZJH 按内容量一次列宽
    m_pTable->horizontalHeader()->setSectionResizeMode(kColFile, QHeaderView::Stretch);  // 20261031 ZJH 文件列撑满剩余宽度
}

// 20261031 ZJH 按当前图集重建表格：文件与原判定按图集填，结果三列先放横线占位
void ImageSetPanel::fillRows() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题令牌，取文字色
    m_pTable->setUpdatesEnabled(false);                 // 20261031 ZJH 批量填表期间先停重画
    m_pTable->setRowCount(static_cast<int>(m_set.vecEntries.size()));  // 20261031 ZJH 行数等于图片张数
    m_pEmpty->setVisible(m_set.vecEntries.isEmpty());   // 20261028 ZJH P3-g：图集里一张图都没有 → 空状态代替表格
    m_pTable->setVisible(!m_set.vecEntries.isEmpty());  // 20261028 ZJH 有图才摆表
    // 20261031 ZJH 逐张图填一行
    for (int i = 0; i < m_set.vecEntries.size(); ++i) {
        const ImageSetEntry& e = m_set.vecEntries[i];   // 20261031 ZJH 这一张的条目
        auto* pFile = new QTableWidgetItem(e.strName);  // 20261031 ZJH 文件名格
        pFile->setToolTip(e.strPath);                   // 20261031 ZJH 悬停显示完整路径
        auto* pHint = new QTableWidgetItem(hintText(e.nHint));  // 20261031 ZJH 原判定格
        pHint->setTextAlignment(Qt::AlignCenter);               // 20261031 ZJH 居中
        pHint->setForeground(e.nHint < 0 ? t.colorTextDim : (e.nHint == 1 ? t.colorOkText : t.colorNgText));  // 20261031 ZJH 没标为暗字，OK 用合格字色，NG 用不合格字色
        m_pTable->setItem(i, kColFile, pFile);                  // 20261031 ZJH 放进文件列
        m_pTable->setItem(i, kColHint, pHint);                  // 20261031 ZJH 放进原判定列
        // 20261031 ZJH 结果三列先放横线占位
        for (int c : {kColNow, kColUs, kColChange}) {
            auto* p = new QTableWidgetItem(QStringLiteral("—"));  // 20261031 ZJH 占位格
            p->setTextAlignment(Qt::AlignCenter);                 // 20261031 ZJH 居中
            p->setForeground(t.colorTextDim);                     // 20261031 ZJH 暗字
            m_pTable->setItem(i, c, p);  // 20261031 ZJH 放进表格
        }
    }
    m_pTable->resizeColumnsToContents();  // 20261031 ZJH 按内容量一次列宽
    m_pTable->horizontalHeader()->setSectionResizeMode(kColFile, QHeaderView::Stretch);  // 20261031 ZJH 文件列撑满剩余宽度
    m_pTable->setUpdatesEnabled(true);    // 20261031 ZJH 填完恢复重画
}

// 20261031 ZJH 在跑与空闲两态切换按钮
void ImageSetPanel::setBusyUi(bool bBusy) {
    m_pRun->setText(bBusy ? tr("停止") : tr("模拟运行"));  // 20261031 ZJH 在跑显示「停止」，空闲显示「模拟运行」
    m_pRun->setEnabled(bBusy || (m_pRunner && !m_set.vecEntries.isEmpty()));  // 20261031 ZJH 在跑时可点停，空闲时有执行器且有图才可点
    m_pPick->setEnabled(!bBusy);                     // 20261031 ZJH 在跑时不许换目录
}

}
