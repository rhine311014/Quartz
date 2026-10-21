#include "VerdictBlock.h"
#include "Theme.h"
#include <QFont>
#include <QFontMetrics>   // 20261021 ZJH Q17-P3：小块量字宽
#include <algorithm>      // 20261021 ZJH std::max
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
    update();          // 20261021 ZJH Q17 评审 A-13：小块的宽按固定模板量（compactSize），不跟着每条记录重排顶栏
    if (m_pMirror) m_pMirror->setVerdict(v, nPartNo, nCycleUs);   // 20261021 ZJH Q17-P3：镜像同步
}

void VerdictBlock::setIdle() {
    m_bIdle = true;
    update();
    if (m_pMirror) m_pMirror->setIdle();   // 20261021 ZJH Q17-P3：镜像同步
}

void VerdictBlock::setCompact(bool bCompact) {
    m_bCompact = bCompact;
    updateGeometry();   // 20261021 ZJH 尺寸要求变了
    update();
}

void VerdictBlock::setMirror(VerdictBlock* pMirror) {
    m_pMirror = pMirror;
    if (!pMirror) return;   // 20261021 ZJH 摘掉
    if (m_bIdle) pMirror->setIdle();                          // 20261021 ZJH 抄一遍此刻的样子
    else pMirror->setVerdict(m_verdict, m_nPartNo, m_nCycleUs);
}

QString VerdictBlock::bigText() const {
    if (m_bIdle) return QStringLiteral("--");   // 20261021 ZJH 停着：一律「--」
    switch (m_verdict) {
    case Verdict::Ok: return QStringLiteral("OK");
    case Verdict::Ng: return QStringLiteral("NG");
    case Verdict::None: break;
    }
    return QStringLiteral("--");   // 20261021 ZJH 答不出合格与否
}

QString VerdictBlock::smallText() const {
    // 20260907 ZJH 小字：Idle 与其余情况（含 None）分道扬镳——Idle 显示"已停止"，其余显示"件号 N · 耗时 M ms"。
    // 耗时按 us→ms 整数截断，与旧版状态栏"上轮 %3 ms"（nLastUs / 1000）同一口径，数字含义不因为搬进新控件
    // 而换算法，操作员看惯的读数不变。
    // 20260907 ZJH 件号 0：Frame.h 对 nPartNo 的既有约定是"0 表示未知"（超时记录没有帧，RunWindow 按此约定
    // 传 0 进来），显示"件号 0"会被误读成"第 0 件"这个具体编号，改显示「件号 —」更准确地传达"这条没有件号"
    return m_bIdle
        ? tr("已停止")
        : (m_nPartNo == 0 ? tr("件号 — · 耗时 %1 ms").arg(m_nCycleUs / 1000)
                          : tr("件号 %1 · 耗时 %2 ms").arg(m_nPartNo).arg(m_nCycleUs / 1000));
}

QSize VerdictBlock::compactSize() const {
    const ThemeTokens& t = Theme::instance().tokens();
    const QFontMetrics fmBig(QFont(t.strFontFamily, t.nFontPt + 3, QFont::Black));   // 20261021 ZJH 色块里的大字
    const QFontMetrics fmSmall(QFont(t.strFontFamily, t.nFontPt));                    // 20261021 ZJH 右边的小字
    const int nPillW = fmBig.horizontalAdvance(QStringLiteral("NG")) + 20;              // 20261021 ZJH 色块宽按最宽的「NG」定（换判定不跳）
    // 20261021 ZJH Q17 评审 A-13：小字宽按一个够长的固定模板量（件号七位、耗时五位），不随每条记录变——变了会每 100 ms 重排一次顶栏，提示区跟着抖
    const int nSmallW = std::max(fmSmall.horizontalAdvance(tr("件号 %1 · 耗时 %2 ms").arg(QStringLiteral("0000000"), QStringLiteral("00000"))),   // i18n: skip（量宽的样例数）
                                 fmSmall.horizontalAdvance(tr("已停止")));
    return QSize(nPillW + 8 + nSmallW + 8, std::max(30, fmBig.height() + 8));
}

QSize VerdictBlock::minimumSizeHint() const {
    return m_bCompact ? compactSize() : QWidget::minimumSizeHint();   // 20261021 ZJH 大块照旧
}

QSize VerdictBlock::sizeHint() const {
    // 20260907 ZJH 高 160 是简报硬指标（架构 §10 判定块字号下限反推的最小可读高度）；宽度只是给布局的建议值，
    // Task 4 的右栏是 QVBoxLayout，实际宽度会跟着右栏（初始 360）横向撑满，这里给个不离谱的默认值即可
    if (m_bCompact) return compactSize();   // 20261021 ZJH Q17-P3：顶栏小块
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
    const QString strBig = bigText();   // 20261021 ZJH Q17 评审 B-F22：大字只在 bigText() 里定一处（与顶栏小块共用）
    if (!m_bIdle) {
        switch (m_verdict) {
        case Verdict::Ok:   colorBg = t.colorOk; break;
        case Verdict::Ng:   colorBg = t.colorNg; break;
        case Verdict::None: colorBg = t.colorPanel; break;
        }
    }

    if (m_bCompact) {
        // 20261021 ZJH Q17-P3：一行小块——左边圆角色块写大字（停着 / 答不出时描边灰底），右边写小字
        const bool bColored = !m_bIdle && (m_verdict == Verdict::Ok || m_verdict == Verdict::Ng);
        const QFont fBig(t.strFontFamily, t.nFontPt + 3, QFont::Black);
        const int nPillW = QFontMetrics(fBig).horizontalAdvance(QStringLiteral("NG")) + 20;   // 20261021 ZJH 同 compactSize
        const QRectF rcPill(0.5, 2.5, nPillW - 1.0, height() - 5.0);
        painter.setPen(bColored ? QPen(Qt::NoPen) : QPen(t.colorBorder, 1.0));
        painter.setBrush(colorBg);
        painter.drawRoundedRect(rcPill, t.nRadiusPx, t.nRadiusPx);
        painter.setPen(bColored ? t.colorOnAccent : t.colorText);
        painter.setFont(fBig);
        painter.drawText(rcPill, Qt::AlignCenter, strBig);
        QColor cSmall = t.colorText;   // 20261021 ZJH 小字在中性底上：正文色半透明
        cSmall.setAlpha(200);
        painter.setPen(cSmall);
        painter.setFont(QFont(t.strFontFamily, t.nFontPt));
        painter.drawText(QRect(nPillW + 8, 0, width() - nPillW - 8, height()), Qt::AlignLeft | Qt::AlignVCenter, smallText());
        return;
    }
    painter.setPen(Qt::NoPen);          // 20260907 ZJH 色块不描边，圆角矩形只填充
    painter.setBrush(colorBg);
    painter.drawRoundedRect(rect(), t.nRadiusPx, t.nRadiusPx);   // 20260907 ZJH rect() 已是控件自身坐标系（左上角 0,0），不用再转换

    // 20260907 ZJH 竖直方向切两块：上面大字占大头，下面留 32px 给小字，各自在自己的矩形内居中——
    // 比手算基线位置简单，也不会因为换字体/换字号而需要重新调整常量
    const int nSmallH = 32;
    const QRect rcBig(0, 0, width(), height() - nSmallH);
    const QRect rcSmall(0, height() - nSmallH, width(), nSmallH);

    // 20260907 ZJH U1-a Task 4 控制端裁定 6：大字颜色改成——底为 colorOk/colorNg（真判定出结果）时固定白字，
    // None/Idle 灰底才用 colorText。样稿 09-06 走查发现浅色主题下 colorText 是深灰近黑字（ThemeTokens 里
    // colorText 定义成"在 colorBg/colorPanel 这类中性背景上保证可读"），压在 colorOk/colorNg 这种饱和彩色块上
    // 对比度不够、字几乎融进底色里；固定白字是唯一在深浅两套主题、OK/NG 两种饱和色底上都读得清的写法，
    // 同 Theme.cpp 里 QTabBar::tab:selected 白字那处（主色底）与 RailBar.cpp 里 paintAlarm 白字那处（危险底）
    // 同一条道理——彩色底之上专用 colorOnAccent 令牌（U1-b Task 2 收拢，两套主题都是白，视觉不变）
    const bool bColoredBg = !m_bIdle && (m_verdict == Verdict::Ok || m_verdict == Verdict::Ng);
    painter.setPen(bColoredBg ? t.colorOnAccent : t.colorText);
    painter.setFont(QFont(t.strFontFamily, t.nVerdictFontPt, QFont::Black));
    painter.drawText(rcBig, Qt::AlignCenter, strBig);

    // 20260907 ZJH 小字的文字见 smallText()（20261021 ZJH Q17-P3：抽出来与顶栏小块共用；原注释随它搬过去）
    const QString strSmall = smallText();
    // 20260907 ZJH T5 终审 I2：小字（件号/耗时）与大字同一条理由（上面大字颜色那段「裁定 6」注释）——彩色底之上
    // colorText 对比度不够，NG 时件号恰恰是最需要读到的追溯数据，不能因为它只是"小字"就不修。bColoredBg
    // 复用上面已经算好的同一个布尔，两处判据必须是同一条，不能各自重算出可能不一致的结果
    QColor colorSmall = bColoredBg ? t.colorOnAccent : t.colorText;
    colorSmall.setAlpha(180);   // 20260907 ZJH 简报原话"colorText 半透明"：只调 alpha 通道，RGB 仍然来自令牌，没有新写一个颜色字面量
    painter.setPen(colorSmall);
    painter.setFont(QFont(t.strFontFamily, t.nFontPt));
    painter.drawText(rcSmall, Qt::AlignCenter, strSmall);
}

}
