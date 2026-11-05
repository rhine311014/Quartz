// 20260915 ZJH M3-T5：日志面板（见 LogPanel.h 头注）
#include "LogPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include <QComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 建筛选行（级别、关键字、刷新、行数）与等宽正文，接好自动刷新
LogPanel::LogPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 竖向：上筛选行、下正文
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    auto* pBar = new QHBoxLayout;              // 20261031 ZJH 筛选行，横向
    m_pLevel = new QComboBox(this);            // 20261031 ZJH 级别筛选下拉
    for (LogLevelFilter f : {LogLevelFilter::All, LogLevelFilter::WarnAndUp, LogLevelFilter::ErrorOnly}) {  // 20261031 ZJH 三档筛选依次加进下拉
        m_pLevel->addItem(logLevelFilterName(f), static_cast<int>(f));  // 20261031 ZJH 显示译名，档位值挂在项上
    }
    m_pLevel->setCurrentIndex(1);   // 缺省「警告及以上」：现场看日志是来找问题的，INFO 的流水先收起来
    m_pSearch = new QLineEdit(this);  // 20261031 ZJH 关键字框
    m_pSearch->setPlaceholderText(tr("关键字（模块名、相机名、件号…）"));  // 20261031 ZJH 空着时提示可以搜什么
    m_pSearch->setClearButtonEnabled(true);                 // 20261031 ZJH 带一键清空
    auto* pRefresh = new QPushButton(tr("刷新"), this);       // 20261031 ZJH 手动刷新按钮
    m_pCount = new QLabel(this);  // 20261031 ZJH 「显示几行 / 共几行」
    pBar->addWidget(m_pLevel);    // 20261031 ZJH 筛选行从左到右：级别
    pBar->addWidget(m_pSearch, 1);  // 20261031 ZJH 关键字框吃剩余宽度
    pBar->addWidget(pRefresh);      // 20261031 ZJH 刷新按钮
    pBar->addWidget(m_pCount);      // 20261031 ZJH 行数说明
    pLayout->addLayout(pBar);       // 20261031 ZJH 筛选行放在最上面

    m_pText = new QPlainTextEdit(this);  // 20261031 ZJH 日志正文
    m_pText->setReadOnly(true);          // 20261031 ZJH 只读
    m_pText->setLineWrapMode(QPlainTextEdit::NoWrap);                        // 20261031 ZJH 不折行，长行横向滚
    m_pText->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));   // 等宽：时间戳与级别列才对得齐
    m_pText->setMaximumBlockCount(5000);   // 环形缓冲本身有上限，这里只是再兜一层
    pLayout->addWidget(m_pText, 1);        // 20261031 ZJH 正文吃满剩余高度

    m_pTimer = new QTimer(this);           // 20261031 ZJH 自动刷新定时器（只在可见时开）
    m_pTimer->setInterval(2000);           // 20261031 ZJH 每 2 秒拉一次快照
    connect(m_pTimer, &QTimer::timeout, this, &LogPanel::refresh);  // 20261031 ZJH 到点刷新
    connect(pRefresh, &QPushButton::clicked, this, &LogPanel::refresh);  // 20261031 ZJH 点「刷新」立刻刷
    connect(m_pLevel, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });  // 20261031 ZJH 换级别档立刻重筛
    connect(m_pSearch, &QLineEdit::textChanged, this, [this](const QString&) { refresh(); });  // 20261031 ZJH 关键字每改一个字立刻重筛
    refresh();  // 20261031 ZJH 先刷一次（多半还没注入快照函数）
}

// 20261031 ZJH 注入取快照的函数并立刻刷一次
void LogPanel::setSnapshotFn(SnapshotFn fn) {
    m_fnSnapshot = std::move(fn);  // 20261031 ZJH 记下注入的函数
    refresh();                     // 20261031 ZJH 有了数据源，当场刷一次
}

// 20261031 ZJH 拉快照、按级别与关键字筛、写进正文并刷新行数
void LogPanel::refresh() {
    const QStringList lstAll = m_fnSnapshot ? m_fnSnapshot() : QStringList{};  // 20261031 ZJH 没注入函数时当空日志
    const auto filter = static_cast<LogLevelFilter>(m_pLevel->currentData().toInt());  // 20261031 ZJH 下拉当前项挂的筛选档
    const QStringList lst = filterLogLines(lstAll, filter, m_pSearch->text().trimmed());  // 20261031 ZJH 关键字去掉首尾空白再筛
    // 20260915 ZJH 用户往上翻了就别把他拽回底部；停在底部时刷新后仍停底部（看最新的）
    QScrollBar* pBar = m_pText->verticalScrollBar();  // 20261031 ZJH 正文的竖向滚动条
    const bool bAtBottom = pBar->value() >= pBar->maximum() - 2;  // 20261031 ZJH 刷新前是不是停在底部（留 2 的余量）
    m_pText->setPlainText(lst.join(QLatin1Char('\n')));           // 20261031 ZJH 换上筛完的行
    if (bAtBottom) pBar->setValue(pBar->maximum());               // 20261031 ZJH 原来在底部：仍滚到底部看最新的
    m_pCount->setText(tr("%1 / %2 行").arg(lst.size()).arg(lstAll.size()));  // 20261031 ZJH 显示了几行、快照共几行
}

// 20261031 ZJH 面板露出来：立刻刷一次，再开自动刷新
void LogPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先走基类的显示处理
    refresh();           // 20261031 ZJH 露出来先刷一次
    m_pTimer->start();   // 只在可见时轮询
}

// 20261031 ZJH 面板藏起来：停掉自动刷新
void LogPanel::hideEvent(QHideEvent* pEvent) {
    m_pTimer->stop();  // 20261031 ZJH 看不见就不再拉快照
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 再走基类的隐藏处理
}

}
