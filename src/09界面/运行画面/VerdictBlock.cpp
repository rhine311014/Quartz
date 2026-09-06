#include "VerdictBlock.h"
#include "Theme.h"
#include <QFont>
#include <QPaintEvent>
#include <QPainter>

namespace quartz::ui {

VerdictBlock::VerdictBlock(QWidget* pParent) : QWidget(pParent) {
    // 20260907 ZJH 全部视觉都在 paintEvent 里现读令牌画出来，没有任何属性会因为主题切换自动触发重绘（QSS 重新
    // 生成只影响样式表驱动的控件，本控件的颜色是 C++ 代码里读 tokens() 现算的）；必须显式订阅 Theme::changed
    // 主动 update() 一次，否则深浅切换那一刻判定块会停在旧配色上，直到下一条记录到达才会因 setVerdict 顺带刷新
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void VerdictBlock::setVerdict(Verdict v, quint64 nPartNo, qint64 nCycleUs) {
    m_verdict = v;
    m_nPartNo = nPartNo;
    m_nCycleUs = nCycleUs;
    m_bIdle = false;   // 20260907 ZJH 收到一条真实记录：不再是"停止态"，哪怕这一条本身是 None（有记录但没判定节点）
    update();
}

void VerdictBlock::setIdle() {
    m_bIdle = true;
    update();
}

QSize VerdictBlock::sizeHint() const {
    // 20260907 ZJH 高 160 是简报硬指标（架构 §10 判定块字号下限反推的最小可读高度）；宽度只是给布局的建议值，
    // Task 4 的右栏是 QVBoxLayout，实际宽度会跟着右栏（初始 360）横向撑满，这里给个不离谱的默认值即可
    return QSize(200, 160);
}

void VerdictBlock::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);   // 20260907 ZJH 圆角边缘与大号字体在这种尺寸下没有抗锯齿会很粗糙

    // 20260907 ZJH 底色与大字文本三选一，Idle 优先于 m_verdict 判断——即使上一条判定是 Ok，一停止就必须立刻
    // 变灰，不能让旧的绿/红色块因为 m_verdict 还没被清空而继续挂着（setIdle 本身不碰 m_verdict，靠这里的
    // if/else 顺序保证互斥，不用额外把 m_verdict 重置成 None 才能生效）
    QColor colorBg = t.colorPanel;
    QString strBig = QStringLiteral("--");
    if (!m_bIdle) {
        switch (m_verdict) {
        case Verdict::Ok:   colorBg = t.colorOk; strBig = QStringLiteral("OK"); break;
        case Verdict::Ng:   colorBg = t.colorNg; strBig = QStringLiteral("NG"); break;
        case Verdict::None: colorBg = t.colorPanel; strBig = QStringLiteral("--"); break;
        }
    }

    painter.setPen(Qt::NoPen);          // 20260907 ZJH 色块不描边，圆角矩形只填充
    painter.setBrush(colorBg);
    painter.drawRoundedRect(rect(), t.nRadiusPx, t.nRadiusPx);   // 20260907 ZJH rect() 已是控件自身坐标系（左上角 0,0），不用再转换

    // 20260907 ZJH 竖直方向切两块：上面大字占大头，下面留 32px 给小字，各自在自己的矩形内居中——
    // 比手算基线位置简单，也不会因为换字体/换字号而需要重新调整常量
    const int nSmallH = 32;
    const QRect rcBig(0, 0, width(), height() - nSmallH);
    const QRect rcSmall(0, height() - nSmallH, width(), nSmallH);

    // 20260907 ZJH 大字颜色：简报没给"判定块大字"这个专门令牌字段，选 colorText——它的定义就是"在这套主题的
    // 背景上保证可读"，colorOk/colorNg 两套主题下都不是极端饱和色，colorText 压上去对比度实测够，不必像
    // QTabBar::tab:selected 那样另开一个白字例外（那处是因为 colorPrimary 两套主题同值，此处 colorOk/colorNg 不同值）
    painter.setPen(t.colorText);
    painter.setFont(QFont(t.strFontFamily, t.nVerdictFontPt, QFont::Black));
    painter.drawText(rcBig, Qt::AlignCenter, strBig);

    // 20260907 ZJH 小字：Idle 与其余情况（含 None）分道扬镳——Idle 显示"已停止"，其余显示"件号 N · 耗时 M ms"。
    // 耗时按 us→ms 整数截断，与 MainWindow::updateStatusBar 的"上轮 %3 ms"（c.nLastUs / 1000）同一口径，
    // 数字含义不因为搬进新控件而换算法，操作员看惯的读数不变
    const QString strSmall = m_bIdle
        ? QStringLiteral("已停止")
        : QStringLiteral("件号 %1 · 耗时 %2 ms").arg(m_nPartNo).arg(m_nCycleUs / 1000);
    QColor colorSmall = t.colorText;
    colorSmall.setAlpha(180);   // 20260907 ZJH 简报原话"colorText 半透明"：只调 alpha 通道，RGB 仍然来自令牌，没有新写一个颜色字面量
    painter.setPen(colorSmall);
    painter.setFont(QFont(t.strFontFamily, t.nFontPt));
    painter.drawText(rcSmall, Qt::AlignCenter, strSmall);
}

}
