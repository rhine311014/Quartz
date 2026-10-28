// 20260913 ZJH H1 P2：图像视图工具条的实现。见 ViewToolBar.h 头注说明为什么它不认识 GlImageView 的构造。
#include "ViewToolBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "GlImageView.h"
#include "Theme.h"
#include <QDateTime>
#include <QDir>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>

namespace quartz::ui {
namespace {

// 20260913 ZJH 建一个工具条按钮。文字型按钮（不是图标）：本项目"界面素材全部自绘自写"，
// 而这几个动作用两个汉字说清楚比画一个谁都要猜的图标强；等 M1-T3 那批自绘 svg 到位再换
QToolButton* makeButton(const QString& strText, const QString& strTip, bool bCheckable) {
    QToolButton* pBtn = new QToolButton;
    pBtn->setText(strText);
    pBtn->setToolTip(strTip);
    pBtn->setCheckable(bCheckable);
    pBtn->setAutoRaise(true);            // 平面样式，不抢图像区的视觉重心
    pBtn->setFocusPolicy(Qt::NoFocus);   // 点按钮不该把焦点从视图上抢走（滚轮缩放要焦点在视图）
    return pBtn;
}

}   // namespace

ViewToolBar::ViewToolBar(QWidget* pParent) : QWidget(pParent) {
    m_pBtnFit     = makeButton(tr("适配"), tr("整幅图落进视图（双击图像也可以）"), false);
    m_pBtn1to1    = makeButton(QStringLiteral("1:1"), tr("一个图像像素对一个屏幕物理像素"), false);
    m_pBtnCross   = makeButton(tr("十字线"), tr("十字线跟随鼠标"), true);
    m_pBtnMeasure = makeButton(tr("测距"), tr("左键点两点量距离，右键清除；中键拖动平移"), true);
    m_pBtnShoot   = makeButton(tr("截图"), tr("把当前画面（含叠加）存到 captures/"), false);

    m_pLblReadout = new QLabel;
    m_pLblReadout->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 读数要能选中复制（现场记数据用）
    m_pLblReadout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    QHBoxLayout* pLay = new QHBoxLayout(this);
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pLay->addWidget(m_pBtnFit);
    pLay->addWidget(m_pBtn1to1);
    pLay->addWidget(m_pBtnCross);
    pLay->addWidget(m_pBtnMeasure);
    pLay->addWidget(m_pBtnShoot);
    pLay->addStretch(1);
    pLay->addWidget(m_pLblReadout);

    connect(m_pBtnShoot, &QToolButton::clicked, this, &ViewToolBar::onShoot);
    // 20260913 ZJH 订阅主题（U-09 的教训：不订阅就要重开窗口才跟随）
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { applyTheme(); });
    applyTheme();
    attach(nullptr);      // 还没绑视图：按钮先灰着，避免点了没反应
}

void ViewToolBar::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260913 ZJH 读数用等宽风格的次要文字色：坐标数字跳动时不等宽会左右抖，看久了很累
    // 20261028 ZJH P3-z（设计 §6）：读数字族改走 readingFontFamilyCss()（Consolas + 雅黑 UI），原来是 Consolas, 'Courier New', monospace
    m_pLblReadout->setStyleSheet(QStringLiteral("color: %1; font-family: %2;")
                                     .arg(t.colorTextDim.name(), readingFontFamilyCss()));   // 20261028 ZJH %1 次要字色、%2 读数字族
}

void ViewToolBar::attach(GlImageView* pView) {
    // 20260913 ZJH 先断开与旧视图的全部连接。用 disconnect(旧视图, nullptr, this, nullptr) 而不是逐条断：
    // 逐条断漏掉一条的表现是"换了工位，读数还在显示上一个工位的坐标"，极难归因
    if (m_pView) {
        disconnect(m_pView, nullptr, this, nullptr);
        disconnect(m_pBtnFit, nullptr, m_pView, nullptr);
        disconnect(m_pBtn1to1, nullptr, m_pView, nullptr);
        disconnect(m_pBtnCross, nullptr, m_pView, nullptr);
        disconnect(m_pBtnMeasure, nullptr, m_pView, nullptr);
    }
    m_pView = pView;

    const bool bOn = (pView != nullptr);
    m_pBtnFit->setEnabled(bOn);
    m_pBtn1to1->setEnabled(bOn);
    m_pBtnCross->setEnabled(bOn);
    m_pBtnMeasure->setEnabled(bOn);
    m_pBtnShoot->setEnabled(bOn);
    m_strPos.clear();
    m_strZoom.clear();
    m_strMeasure.clear();
    updateReadout();
    if (!bOn) return;

    connect(m_pBtnFit, &QToolButton::clicked, m_pView, &GlImageView::fitToWindow);
    connect(m_pBtn1to1, &QToolButton::clicked, m_pView, &GlImageView::setZoom1to1);
    connect(m_pBtnCross, &QToolButton::toggled, m_pView, &GlImageView::setCrosshairVisible);
    connect(m_pBtnMeasure, &QToolButton::toggled, m_pView, &GlImageView::setMeasureMode);
    // 20260913 ZJH 勾选态跟随视图的当前状态（换绑时视图可能已经开着十字线）
    m_pBtnCross->setChecked(m_pView->crosshairVisible());
    m_pBtnMeasure->setChecked(m_pView->measureMode());

    connect(m_pView, &GlImageView::mousePositionChanged, this,
            [this](double dRow, double dCol, bool bOnImage, const QString& strPixel) {
                // 20260913 ZJH 行列都按图像坐标报，保留一位小数（亚像素）；灰度报层 0 的原始值。
                // nGray < 0 = 鼠标在图外，这时把坐标段清空而不是显示一个图外的坐标
                // 20260929 ZJH 16 位显示：改看 bOnImage——拿 nGray < 0 判图外，会把 int2 / real 图上真实为负的像素当成图外；
                // 值是原图真值（16 位图报 16 位的数），不是画面上拉伸后的灰度
                m_strPos = bOnImage
                    ? tr("行 %1  列 %2  值 %3").arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(strPixel)
                    : QString();
                updateReadout();
            });
    connect(m_pView, &GlImageView::zoomChanged, this, [this](double dRatio) {
        // 20260913 ZJH 报成放大倍数（屏幕像素 ÷ 图像像素）而不是 dRatio 本身：现场说的是"放大 8 倍"，
        // 不是"一个屏幕像素 0.125 个图像像素"
        if (dRatio <= 0.0) { m_strZoom.clear(); }
        else { m_strZoom = tr("缩放 %1×").arg(1.0 / dRatio, 0, 'f', 2); }
        updateReadout();
    });
    connect(m_pView, &GlImageView::measureChanged, this, [this](double dPx) {
        m_strMeasure = (dPx < 0.0) ? QString() : tr("距离 %1 px").arg(dPx, 0, 'f', 2);
        updateReadout();
    });
}

void ViewToolBar::updateReadout() {
    QStringList lstParts;
    if (!m_strPos.isEmpty()) lstParts << m_strPos;
    if (!m_strZoom.isEmpty()) lstParts << m_strZoom;
    if (!m_strMeasure.isEmpty()) lstParts << m_strMeasure;
    m_pLblReadout->setText(lstParts.join(QStringLiteral("   ")));
}

void ViewToolBar::onShoot() {
    if (m_pView == nullptr) return;
    // 20260913 ZJH 落到 exe 旁的 captures/（与 recipes/ 同级，总体计划 M1-T6 定的位置）。
    // 用 applicationDirPath 而不是当前工作目录：双击启动时工作目录可能是任何地方
    const QString strDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("captures"));
    if (!QDir().mkpath(strDir)) {
        emit screenshotFailed(tr("建不出目录 %1").arg(strDir));
        return;
    }
    // 20260913 ZJH 文件名带毫秒：连点两下截图不该互相覆盖
    const QString strPath = QDir(strDir).filePath(
        QStringLiteral("view_%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss_zzz"))));
    if (m_pView->saveScreenshot(strPath)) emit screenshotSaved(strPath);
    else emit screenshotFailed(tr("写文件失败：%1").arg(strPath));
}

}
