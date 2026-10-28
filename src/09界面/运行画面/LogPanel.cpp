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

LogPanel::LogPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    auto* pBar = new QHBoxLayout;
    m_pLevel = new QComboBox(this);
    for (LogLevelFilter f : {LogLevelFilter::All, LogLevelFilter::WarnAndUp, LogLevelFilter::ErrorOnly}) {
        m_pLevel->addItem(logLevelFilterName(f), static_cast<int>(f));
    }
    m_pLevel->setCurrentIndex(1);   // 缺省「警告及以上」：现场看日志是来找问题的，INFO 的流水先收起来
    m_pSearch = new QLineEdit(this);
    m_pSearch->setPlaceholderText(tr("关键字（模块名、相机名、件号…）"));
    m_pSearch->setClearButtonEnabled(true);
    auto* pRefresh = new QPushButton(tr("刷新"), this);
    m_pCount = new QLabel(this);
    pBar->addWidget(m_pLevel);
    pBar->addWidget(m_pSearch, 1);
    pBar->addWidget(pRefresh);
    pBar->addWidget(m_pCount);
    pLayout->addLayout(pBar);

    m_pText = new QPlainTextEdit(this);
    m_pText->setReadOnly(true);
    m_pText->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_pText->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));   // 等宽：时间戳与级别列才对得齐
    m_pText->setMaximumBlockCount(5000);   // 环形缓冲本身有上限，这里只是再兜一层
    pLayout->addWidget(m_pText, 1);

    m_pTimer = new QTimer(this);
    m_pTimer->setInterval(2000);
    connect(m_pTimer, &QTimer::timeout, this, &LogPanel::refresh);
    connect(pRefresh, &QPushButton::clicked, this, &LogPanel::refresh);
    connect(m_pLevel, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    connect(m_pSearch, &QLineEdit::textChanged, this, [this](const QString&) { refresh(); });
    refresh();
}

void LogPanel::setSnapshotFn(SnapshotFn fn) {
    m_fnSnapshot = std::move(fn);
    refresh();
}

void LogPanel::refresh() {
    const QStringList lstAll = m_fnSnapshot ? m_fnSnapshot() : QStringList{};
    const auto filter = static_cast<LogLevelFilter>(m_pLevel->currentData().toInt());
    const QStringList lst = filterLogLines(lstAll, filter, m_pSearch->text().trimmed());
    // 20260915 ZJH 用户往上翻了就别把他拽回底部；停在底部时刷新后仍停底部（看最新的）
    QScrollBar* pBar = m_pText->verticalScrollBar();
    const bool bAtBottom = pBar->value() >= pBar->maximum() - 2;
    m_pText->setPlainText(lst.join(QLatin1Char('\n')));
    if (bAtBottom) pBar->setValue(pBar->maximum());
    m_pCount->setText(tr("%1 / %2 行").arg(lst.size()).arg(lstAll.size()));
}

void LogPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refresh();
    m_pTimer->start();   // 只在可见时轮询
}

void LogPanel::hideEvent(QHideEvent* pEvent) {
    m_pTimer->stop();
    QWidget::hideEvent(pEvent);
}

}
