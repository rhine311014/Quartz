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
    // 20261028 ZJH P3-g（设计 §7，审核 V12）：停着写「待机」（原来 72 pt 黑体的「--」在截图里像两根白条、像坏字形）
    if (m_bIdle) return tr("待机");   // 20261028 ZJH 停着：待机（不是判定，画法见 paintEvent 的安静样式）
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
    // 20261028 ZJH P3-g（设计 §7）：停着的小字从「已停止」改成一句「启动后显示本件判定」——告诉人这块什么时候会有东西
    return m_bIdle
        ? tr("启动后显示本件判定")   // 20261028 ZJH 停着：说明这块什么时候有东西
        : (m_nPartNo == 0 ? tr("件号 — · 耗时 %1 ms").arg(m_nCycleUs / 1000)
                          : tr("件号 %1 · 耗时 %2 ms").arg(m_nPartNo).arg(m_nCycleUs / 1000));
}

QSize VerdictBlock::compactSize() const {
    const ThemeTokens& t = Theme::instance().tokens();
    const QFontMetrics fmBig(QFont(t.strFontFamily, t.nFontPt + 3, QFont::Black));   // 20261021 ZJH 色块里的大字
    const QFontMetrics fmSmall(QFont(t.strFontFamily, t.nFontPt));                    // 20261021 ZJH 右边的小字
    const int nPillW = compactPillWidth();   // 20261028 ZJH P3-g：色块宽按「NG」与「待机」里宽的那个定（换判定 / 停机不跳），与 paintEvent 同一个函数
    // 20261021 ZJH Q17 评审 A-13：小字宽按一个够长的固定模板量（件号七位、耗时五位），不随每条记录变——变了会每 100 ms 重排一次顶栏，提示区跟着抖
    const int nSmallW = std::max(fmSmall.horizontalAdvance(tr("件号 %1 · 耗时 %2 ms").arg(QStringLiteral("0000000"), QStringLiteral("00000"))),   // i18n: skip（量宽的样例数）
                                 fmSmall.horizontalAdvance(tr("启动后显示本件判定")));   // 20261028 ZJH P3-g：停着的小字换了句子，量宽跟着换
    return QSize(nPillW + 8 + nSmallW + 8, std::max(30, fmBig.height() + 8));
}

// 20261028 ZJH P3-g：小块左边色块的宽——按「NG」（黑体）与「待机」（常规）里宽的那个量，再加 20 px 左右留白；
// 返回: 色块宽（逻辑像素）。compactSize 与 paintEvent 共用，两处量法不会各写各的
int VerdictBlock::compactPillWidth() const {   // 20261028 ZJH 小块色块宽
    const ThemeTokens& t = Theme::instance().tokens();                                  // 20261028 ZJH 字族与字号取令牌
    const QFontMetrics fmVerdict(QFont(t.strFontFamily, t.nFontPt + 3, QFont::Black));   // 20261028 ZJH 判定字（OK / NG）黑体
    const QFontMetrics fmIdle(QFont(t.strFontFamily, t.nFontPt + 3));                    // 20261028 ZJH 「待机」常规字重
    return std::max(fmVerdict.horizontalAdvance(QStringLiteral("NG")), fmIdle.horizontalAdvance(tr("待机"))) + 20;   // 20261028 ZJH 取宽的那个 + 留白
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

    const bool bColoredBg = !m_bIdle && (m_verdict == Verdict::Ok || m_verdict == Verdict::Ng);   // 20261028 ZJH 真判定出结果（OK / NG 彩底）；大小两种画法共用这一条判据
    if (m_bCompact) {
        // 20261021 ZJH Q17-P3：一行小块——左边圆角色块写大字（停着 / 答不出时描边灰底），右边写小字
        // 20261028 ZJH P3-g：停着 / 答不出时色块里的字改常规字重、次要字色（「待机」不是判定，不该和 OK / NG 一样抢眼）
        const QFont fBig(t.strFontFamily, t.nFontPt + 3, bColoredBg ? QFont::Black : QFont::Normal);   // 20261028 ZJH 判定黑体、待机常规
        const int nPillW = compactPillWidth();   // 20261028 ZJH 同 compactSize（NG 与待机里宽的那个）
        const QRectF rcPill(0.5, 2.5, nPillW - 1.0, height() - 5.0);
        painter.setPen(bColoredBg ? QPen(Qt::NoPen) : QPen(t.colorBorder, 1.0));   // 20261028 ZJH 彩底不描边；停着 / 答不出描边
        painter.setBrush(colorBg);
        painter.drawRoundedRect(rcPill, t.nRadiusPx, t.nRadiusPx);
        painter.setPen(bColoredBg ? t.colorOnAccent : t.colorTextDim);   // 20261028 ZJH P3-g：彩底白字；停着次要字色
        painter.setFont(fBig);
        painter.drawText(rcPill, Qt::AlignCenter, strBig);
        QColor cSmall = t.colorText;   // 20261021 ZJH 小字在中性底上：正文色半透明
        cSmall.setAlpha(200);
        painter.setPen(cSmall);
        painter.setFont(QFont(t.strFontFamily, t.nFontPt));
        painter.drawText(QRect(nPillW + 8, 0, width() - nPillW - 8, height()), Qt::AlignLeft | Qt::AlignVCenter, smallText());
        return;
    }
    if (!bColoredBg) {   // 20261028 ZJH 停着或答不出：安静样式
        // 20261028 ZJH P3-g（设计 §7，审核 V12）：停着（待机）与答不出合格与否（--）走安静样式——面板底 + 1 px 边框，
        // 大字降到 ≤ 28 pt（大数字号）常规字重、次要字色，下面一行小字；两行作为一组在块里竖直居中。
        // 72 pt 黑体只留给真判定（OK / NG），原来空闲时的 72 pt「--」在截图里像两根白条
        painter.setPen(QPen(t.colorBorder, 1.0));                                                         // 20261028 ZJH 1 px 边框
        painter.setBrush(t.colorPanel);                                                                   // 20261028 ZJH 面板底
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), t.nRadiusPx, t.nRadiusPx);   // 20261028 ZJH 让出半像素：描边落在像素上不发虚
        const QFont fQuiet = Theme::fontFor(t, FontRole::BigNumber);                                      // 20261028 ZJH 大数字号（28 pt）常规字重
        const QFont fLine = Theme::fontFor(t, m_bIdle ? FontRole::Caption : FontRole::Body);              // 20261028 ZJH 待机说明用辅助字号；件号 · 耗时是数据，用正文字号
        const int nBigH = QFontMetrics(fQuiet).height();                                                  // 20261028 ZJH 大字行高
        const int nLineH = QFontMetrics(fLine).height();                                                  // 20261028 ZJH 小字行高
        const int nGap = t.nSpace1;                                                                       // 20261028 ZJH 两行之间 4 px
        const int nTop = std::max(0, (height() - nBigH - nGap - nLineH) / 2);                            // 20261028 ZJH 两行一组竖直居中（矮了贴顶）
        painter.setPen(t.colorTextDim);                                                                   // 20261028 ZJH 两行都用次要字色
        painter.setFont(fQuiet);   // 20261028 ZJH 大字字体
        painter.drawText(QRect(0, nTop, width(), nBigH), Qt::AlignCenter, strBig);                       // 20261028 ZJH 「待机」/「--」
        painter.setFont(fLine);   // 20261028 ZJH 小字字体
        painter.drawText(QRect(0, nTop + nBigH + nGap, width(), nLineH), Qt::AlignCenter, smallText());   // 20261028 ZJH 「启动后显示本件判定」/ 件号 · 耗时
        return;                         // 20261028 ZJH 安静样式画完收工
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
    // 20261028 ZJH P3-g：None / Idle 已在上面走了安静样式，到这里一定是彩底（判据 bColoredBg 挪到函数开头，大小两种画法共用）
    painter.setPen(t.colorOnAccent);   // 20261028 ZJH 彩底白字
    painter.setFont(QFont(t.strFontFamily, t.nVerdictFontPt, QFont::Black));
    painter.drawText(rcBig, Qt::AlignCenter, strBig);

    // 20260907 ZJH 小字的文字见 smallText()（20261021 ZJH Q17-P3：抽出来与顶栏小块共用；原注释随它搬过去）
    const QString strSmall = smallText();
    // 20260907 ZJH T5 终审 I2：小字（件号/耗时）与大字同一条理由（上面大字颜色那段「裁定 6」注释）——彩色底之上
    // colorText 对比度不够，NG 时件号恰恰是最需要读到的追溯数据，不能因为它只是"小字"就不修。bColoredBg
    // 复用上面已经算好的同一个布尔，两处判据必须是同一条，不能各自重算出可能不一致的结果
    QColor colorSmall = t.colorOnAccent;   // 20261028 ZJH P3-g：到这里一定是彩底
    colorSmall.setAlpha(180);   // 20260907 ZJH 简报原话"colorText 半透明"：只调 alpha 通道，RGB 仍然来自令牌，没有新写一个颜色字面量
    painter.setPen(colorSmall);
    painter.setFont(QFont(t.strFontFamily, t.nFontPt));
    painter.drawText(rcSmall, Qt::AlignCenter, strSmall);
}

}
