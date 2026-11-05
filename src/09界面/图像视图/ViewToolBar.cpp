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
    QToolButton* pBtn = new QToolButton;  // 20261031 ZJH 新按钮，由调用方挂进布局后归布局的父部件管
    pBtn->setText(strText);               // 20261031 ZJH 按钮上的字
    pBtn->setToolTip(strTip);             // 20261031 ZJH 悬停说明
    pBtn->setCheckable(bCheckable);      // 20261031 ZJH 十字线与测距是开关型，其余是一次性动作
    pBtn->setAutoRaise(true);            // 平面样式，不抢图像区的视觉重心
    pBtn->setFocusPolicy(Qt::NoFocus);   // 点按钮不该把焦点从视图上抢走（滚轮缩放要焦点在视图）
    return pBtn;  // 20261031 ZJH 交回建好的按钮
}

}   // namespace

// 20261031 ZJH 构造：建五个按钮与读数标签，排成一行，订阅主题，先不接视图
ViewToolBar::ViewToolBar(QWidget* pParent) : QWidget(pParent) {
    m_pBtnFit     = makeButton(tr("适配"), tr("整幅图落进视图（双击图像也可以）"), false);  // 20261031 ZJH 适配：整幅图落进视图
    m_pBtn1to1    = makeButton(QStringLiteral("1:1"), tr("一个图像像素对一个屏幕物理像素"), false);  // 20261031 ZJH 1:1：一个图像像素对一个物理像素
    m_pBtnCross   = makeButton(tr("十字线"), tr("十字线跟随鼠标"), true);                       // 20261031 ZJH 十字线：开关型
    m_pBtnMeasure = makeButton(tr("测距"), tr("左键点两点量距离，右键清除；中键拖动平移"), true);           // 20261031 ZJH 测距：开关型
    m_pBtnShoot   = makeButton(tr("截图"), tr("把当前画面（含叠加）存到 captures/"), false);        // 20261031 ZJH 截图：存当前画面

    m_pLblReadout = new QLabel;  // 20261031 ZJH 右侧读数标签
    m_pLblReadout->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 读数要能选中复制（现场记数据用）
    m_pLblReadout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);      // 20261031 ZJH 读数靠右、竖直居中

    QHBoxLayout* pLay = new QHBoxLayout(this);  // 20261031 ZJH 整条工具条的水平布局
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pLay->addWidget(m_pBtnFit);             // 20261031 ZJH 按钮从左往右依次排
    pLay->addWidget(m_pBtn1to1);            // 20261031 ZJH 1:1 按钮
    pLay->addWidget(m_pBtnCross);           // 20261031 ZJH 十字线按钮
    pLay->addWidget(m_pBtnMeasure);         // 20261031 ZJH 测距按钮
    pLay->addWidget(m_pBtnShoot);           // 20261031 ZJH 截图按钮
    pLay->addStretch(1);                    // 20261031 ZJH 弹簧把读数推到最右
    pLay->addWidget(m_pLblReadout);         // 20261031 ZJH 读数标签放最右

    connect(m_pBtnShoot, &QToolButton::clicked, this, &ViewToolBar::onShoot);  // 20261031 ZJH 截图按钮自己处理，不依赖视图信号
    // 20260913 ZJH 订阅主题（U-09 的教训：不订阅就要重开窗口才跟随）
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { applyTheme(); });
    applyTheme();         // 20261031 ZJH 先按当前主题上一次色
    attach(nullptr);      // 还没绑视图：按钮先灰着，避免点了没反应
}

// 20261031 ZJH 按当前主题给读数标签上字色与字族
void ViewToolBar::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    // 20260913 ZJH 读数用等宽风格的次要文字色：坐标数字跳动时不等宽会左右抖，看久了很累
    // 20261028 ZJH P3-z（设计 §6）：读数字族改走 readingFontFamilyCss()（Consolas + 雅黑 UI），原来是 Consolas, 'Courier New', monospace
    m_pLblReadout->setStyleSheet(QStringLiteral("color: %1; font-family: %2;")
                                     .arg(t.colorTextDim.name(), readingFontFamilyCss()));   // 20261028 ZJH %1 次要字色、%2 读数字族
}

// 20261031 ZJH 把工具条接到一个视图上，传空等于解绑并灰化
void ViewToolBar::attach(GlImageView* pView) {
    // 20260913 ZJH 先断开与旧视图的全部连接。用 disconnect(旧视图, nullptr, this, nullptr) 而不是逐条断：
    // 逐条断漏掉一条的表现是"换了工位，读数还在显示上一个工位的坐标"，极难归因
    if (m_pView) {
        disconnect(m_pView, nullptr, this, nullptr);  // 20261031 ZJH 断开视图发给本条的全部信号
        disconnect(m_pBtnFit, nullptr, m_pView, nullptr);  // 20261031 ZJH 断开按钮发给旧视图的连接
        disconnect(m_pBtn1to1, nullptr, m_pView, nullptr);  // 20261031 ZJH 同上
        disconnect(m_pBtnCross, nullptr, m_pView, nullptr);  // 20261031 ZJH 同上
        disconnect(m_pBtnMeasure, nullptr, m_pView, nullptr);  // 20261031 ZJH 同上
    }
    m_pView = pView;  // 20261031 ZJH 换成新视图

    const bool bOn = (pView != nullptr);  // 20261031 ZJH 有没有视图可接
    m_pBtnFit->setEnabled(bOn);           // 20261031 ZJH 没视图时按钮全灰
    m_pBtn1to1->setEnabled(bOn);          // 20261031 ZJH 同上
    m_pBtnCross->setEnabled(bOn);         // 20261031 ZJH 同上
    m_pBtnMeasure->setEnabled(bOn);       // 20261031 ZJH 同上
    m_pBtnShoot->setEnabled(bOn);         // 20261031 ZJH 同上
    m_strPos.clear();                     // 20261031 ZJH 清掉上一个视图的坐标读数
    m_strZoom.clear();                    // 20261031 ZJH 清掉缩放比
    m_strMeasure.clear();                 // 20261031 ZJH 清掉测距结果
    updateReadout();                      // 20261031 ZJH 读数标签跟着清空
    if (!bOn) return;                     // 20261031 ZJH 解绑到此为止

    connect(m_pBtnFit, &QToolButton::clicked, m_pView, &GlImageView::fitToWindow);  // 20261031 ZJH 适配按钮接视图的适应窗口
    connect(m_pBtn1to1, &QToolButton::clicked, m_pView, &GlImageView::setZoom1to1);  // 20261031 ZJH 1:1 按钮接视图的一比一缩放
    connect(m_pBtnCross, &QToolButton::toggled, m_pView, &GlImageView::setCrosshairVisible);  // 20261031 ZJH 十字线按钮的开关接到视图
    connect(m_pBtnMeasure, &QToolButton::toggled, m_pView, &GlImageView::setMeasureMode);     // 20261031 ZJH 测距按钮的开关接到视图
    // 20260913 ZJH 勾选态跟随视图的当前状态（换绑时视图可能已经开着十字线）
    m_pBtnCross->setChecked(m_pView->crosshairVisible());
    m_pBtnMeasure->setChecked(m_pView->measureMode());  // 20261031 ZJH 测距勾选态同样跟随视图

    // 20261031 ZJH 鼠标移动：刷坐标与像素值那一段
    connect(m_pView, &GlImageView::mousePositionChanged, this,
            [this](double dRow, double dCol, bool bOnImage, const QString& strPixel) {
                // 20260913 ZJH 行列都按图像坐标报，保留一位小数（亚像素）；灰度报层 0 的原始值。
                // nGray < 0 = 鼠标在图外，这时把坐标段清空而不是显示一个图外的坐标
                // 20260929 ZJH 16 位显示：改看 bOnImage——拿 nGray < 0 判图外，会把 int2 / real 图上真实为负的像素当成图外；
                // 值是原图真值（16 位图报 16 位的数），不是画面上拉伸后的灰度
                m_strPos = bOnImage
                    ? tr("行 %1  列 %2  值 %3").arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(strPixel)
                    : QString();
                updateReadout();  // 20261031 ZJH 拼进右侧读数
            });
    // 20261031 ZJH 缩放变了：刷缩放比那一段
    connect(m_pView, &GlImageView::zoomChanged, this, [this](double dRatio) {
        // 20260913 ZJH 报成放大倍数（屏幕像素 ÷ 图像像素）而不是 dRatio 本身：现场说的是"放大 8 倍"，
        // 不是"一个屏幕像素 0.125 个图像像素"
        if (dRatio <= 0.0) { m_strZoom.clear(); }
        else { m_strZoom = tr("缩放 %1×").arg(1.0 / dRatio, 0, 'f', 2); }  // 20261031 ZJH 换算成放大倍数显示
        updateReadout();  // 20261031 ZJH 拼进右侧读数
    });
    // 20261031 ZJH 测距结果变了：刷距离那一段，负值表示清除
    connect(m_pView, &GlImageView::measureChanged, this, [this](double dPx) {
        m_strMeasure = (dPx < 0.0) ? QString() : tr("距离 %1 px").arg(dPx, 0, 'f', 2);  // 20261031 ZJH 负值清空，否则显示像素距离
        updateReadout();  // 20261031 ZJH 拼进右侧读数
    });
}

// 20261031 ZJH 把三段读数里非空的拼起来写进标签
void ViewToolBar::updateReadout() {
    QStringList lstParts;  // 20261031 ZJH 待拼的各段
    if (!m_strPos.isEmpty()) lstParts << m_strPos;  // 20261031 ZJH 坐标段非空才放
    if (!m_strZoom.isEmpty()) lstParts << m_strZoom;  // 20261031 ZJH 缩放段非空才放
    if (!m_strMeasure.isEmpty()) lstParts << m_strMeasure;  // 20261031 ZJH 测距段非空才放
    m_pLblReadout->setText(lstParts.join(QStringLiteral("   ")));  // 20261031 ZJH 各段之间留几个空格
}

// 20261031 ZJH 截图：存到程序所在目录下的 captures 文件夹，文件名带毫秒时间戳
void ViewToolBar::onShoot() {
    if (m_pView == nullptr) return;  // 20261031 ZJH 没接视图时不做
    // 20260913 ZJH 落到 exe 旁的 captures/（与 recipes/ 同级，总体计划 M1-T6 定的位置）。
    // 用 applicationDirPath 而不是当前工作目录：双击启动时工作目录可能是任何地方
    const QString strDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("captures"));
    if (!QDir().mkpath(strDir)) {  // 20261031 ZJH 目录建不出来时
        emit screenshotFailed(tr("建不出目录 %1").arg(strDir));  // 20261031 ZJH 报失败原因
        return;                    // 20261031 ZJH 不再往下存
    }
    // 20260913 ZJH 文件名带毫秒：连点两下截图不该互相覆盖
    const QString strPath = QDir(strDir).filePath(
        QStringLiteral("view_%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss_zzz"))));
    if (m_pView->saveScreenshot(strPath)) emit screenshotSaved(strPath);  // 20261031 ZJH 存成功报路径
    else emit screenshotFailed(tr("写文件失败：%1").arg(strPath));              // 20261031 ZJH 存失败报原因
}

}
