#include "StationTile.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "AppSettings.h"      // 20260913 ZJH H1 P3：读 view/engine 决定格内装哪个引擎
#include "ImageViewPorts.h"   // 20260913 ZJH H1 P3：两个引擎的适配器与工厂
#include "Theme.h"
#include <QContextMenuEvent>   // 20260915 ZJH M8-T3 第二刀
#include <QEvent>
#include <QHBoxLayout>
#include <QToolButton>   // 20261011 ZJH Q3-T6「改模板」
#include <QMenu>               // 20260915 ZJH M8-T3 第二刀
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：顶部状态条 + 格内视图，四边留 2 px 给选中外框，按当前主题上色
StationTile::StationTile(const QString& strStation, QWidget* pParent)
    : QWidget(pParent), m_strStation(strStation) {
    // 20260907 ZJH 垂直布局 0 间距（简报 Step 1 硬指标）：顶部条与 HalconView 之间不留缝，缝隙感由顶部条
    // 自己的高度与下方留边（下面 setContentsMargins）给出，不靠布局间距凑
    auto* pOuter = new QVBoxLayout(this);
    pOuter->setSpacing(0);  // 20261031 ZJH 顶部条与视图之间不留缝
    // 20260907 ZJH 评审修复轮 1 I2：四边都留 2px——这一圈空隙就是 paintEvent 画选中外框的地方，HalconView
    // 的原生窗口只占布局分给它的矩形，物理上够不到这圈空隙，外框才不会被原生窗口的置顶合成盖住。原版顶部
    // 留 0（理由是"顶部条本身贴着整格的上边缘，画不画都被它盖住"），但顶部条 m_pHeader 是精确 QWidget 实例
    // （不是 StationTile 这种子类），会被全局 QSS 的 `QWidget { background-color: ... }` 规则自动置
    // WA_StyledBackground 画一块不透明底（Qt 只对精确 QWidget 实例这么做，子类必须自己显式处理，见 Qt 文档
    // WA_StyledBackground 说明）——顶部留 0 时这块不透明底会一路铺到最上边，把外框的顶边整条盖住（评审 I2）。
    // 顶部也留 2px 后，m_pHeader 不再顶到最上边缘，外框四边都能露出来
    // （20261028 ZJH P3-a：全局样式表从此不给 QWidget 画底色了，上面说的那块不透明底不再出现；顶部 2px 照留，无害）
    pOuter->setContentsMargins(2, 2, 2, 2);

    // ---- 顶部条：22px，工位名·触发模式 / 弹簧 / 件号 / 迷你判定块 ----
    m_pHeader = new QWidget(this);
    m_pHeader->setFixedHeight(22);                // 20261031 ZJH 顶部条固定 22 px 高
    auto* pHeaderLay = new QHBoxLayout(m_pHeader);                      // 20261031 ZJH 顶部条横排：标题、弹簧、改模板、读数、件号、判定块
    pHeaderLay->setContentsMargins(hvMargins(uiTokens().nSpace2, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 0, 6, 0)
    pHeaderLay->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)

    m_pLblTitle = new ElidedChip(m_pHeader);   // 20261026 ZJH P2-e2b：会让路（窄格省略，全文在悬停提示）
    m_pLblTitle->setChipText(m_strStation);    // 20261031 ZJH 起始标题只有工位名，setHeader 再补触发模式
    // 20260907 ZJH 强制 PlainText：站名/触发模式文本来自配方 JSON（不完全可控），同 TopBar 三处 chip 已踩过
    // 并修过的同一类坑（TopBar.cpp 构造函数注释）——恰好含 '<'/'>' 时不能被当成没写全的 HTML 标签
    m_pLblTitle->setTextFormat(Qt::PlainText);
    pHeaderLay->addWidget(m_pLblTitle, 0, Qt::AlignVCenter);  // 20261031 ZJH 标题贴左，竖直居中
    pHeaderLay->addStretch(1);   // 20260907 ZJH 简报 Step 1：标题与件号/判定块之间唯一一处弹簧，标题贴左，其余两项贴右
    // 20261011 ZJH Q3-T6 现场改模板：标题条右侧一颗小按钮（QToolButton：没有 QPushButton 那 80 px 下限，3×3 窄格也放得下）；缺省藏着，宿主按有没有模板条目露
    m_pBtnTpl = new QToolButton(m_pHeader);
    m_pBtnTpl->setText(tr("改模板"));   // 20261031 ZJH 按钮文字
    m_pBtnTpl->setToolTip(tr("现场改这个工位的模板：用当前帧重训、自动回测，通过才生效（要能改参数的人登录）"));  // 20261031 ZJH 悬停说明改模板会做什么、要什么权限
    m_pBtnTpl->setFixedHeight(18);   // 20261011 ZJH 顶部条 22 px 高，按钮留上下各 2 px
    m_pBtnTpl->setCursor(Qt::PointingHandCursor);  // 20261031 ZJH 指上去显示手形，提示可点
    m_pBtnTpl->hide();               // 20261031 ZJH 缺省藏着，宿主按有没有模板条目再露
    connect(m_pBtnTpl, &QToolButton::clicked, this, [this] { emit templateEditRequested(m_strStation); });  // 20261031 ZJH 点了报「改模板」，带本格工位名
    pHeaderLay->addWidget(m_pBtnTpl, 0, Qt::AlignVCenter);  // 20261031 ZJH 按钮放在弹簧右边

    // 20260929 ZJH 工位格读数：件号左边一块读数胶囊，鼠标停在图上才显示（见 eventFilter）。用会让路的 ElidedChip 而不是 QLabel：
    // 读数长度随内容变，普通 QLabel 的最小宽度就是整段文字宽，3×3 窄格里会把件号 / 判定块挤出格子、甚至把整窗撑出屏幕
    //（顶栏 SPC 提示、底栏通信格踩过的同一个坑）；窄了就省略，全文在悬停提示里
    m_pChipReadout = new ElidedChip(m_pHeader);
    m_pChipReadout->setTextFormat(Qt::PlainText);   // 读数里的「底图」前缀、数字都不该被当成富文本
    // 20260929 ZJH 从左边省略：灰度值在句尾、是最要紧的，窄了先丢「底图 W×H」前缀。截尾（缺省）的话 3×3 窄格连 460 px 宽
    // 都只剩「底图 642×480 · x 320 y …」，值全被截掉（离屏驱动程序实测）；胶囊一离开图就收起，悬停提示也看不到全文
    m_pChipReadout->setElideMode(Qt::ElideLeft);
    m_pChipReadout->setVisible(false);              // 鼠标进图才显示
    pHeaderLay->addWidget(m_pChipReadout, 0, Qt::AlignVCenter);  // 20261031 ZJH 读数胶囊放在件号左边

    m_pLblPartNo = new QLabel(QStringLiteral("—"), m_pHeader);   // 20261031 ZJH 件号标签，没有件号时显示「—」
    m_pLblPartNo->setTextFormat(Qt::PlainText);                  // 20261031 ZJH 按纯文本显示
    pHeaderLay->addWidget(m_pLblPartNo, 0, Qt::AlignVCenter);    // 20261031 ZJH 件号贴在读数右边

    m_pLblVerdict = new QLabel(m_pHeader);                       // 20261031 ZJH 迷你判定块标签
    m_pLblVerdict->setFixedSize(40, 22);   // 20260907 ZJH 简报硬指标：40×22，正好吃满顶部条整个高度
    m_pLblVerdict->setAlignment(Qt::AlignCenter);                // 20261031 ZJH 判定字在块里居中
    pHeaderLay->addWidget(m_pLblVerdict, 0, Qt::AlignVCenter);   // 20261031 ZJH 判定块放在最右

    pOuter->addWidget(m_pHeader);              // 20261031 ZJH 顶部条放在整格最上面
    m_pHeader->setToolTip(tr("右键：弹出到独立窗口"));   // 20260915 ZJH M8-T3 第二刀：入口只有右键，不提示没人知道

    // ---- 图像视图：吃掉剩余全部空间 ----
    // 20260913 ZJH H1 P3：装哪个引擎由 AppSettings 的 view/engine 决定（缺省 halcon，认不出的值也回落 halcon）。
    // **在构造时读一次、之后不再变**：换引擎要重建部件（一个是原生 HWND，一个是 GL 表面），
    // 运行中热切换等于把整个网格拆了重搭，不值当；改设置后重启程序生效，与主题以外的其它设置项同口径
    m_pPort = makeImageViewPort(viewEngineFromName(AppSettings::viewEngine()), this);
    m_pView = m_pPort->widget();  // 20261031 ZJH 视图部件本体，事件过滤与布局用
    // 20260929 ZJH 工位格读数：视图把整句读数交给状态条上的胶囊（两个引擎同一写法，16 位图报原值）。
    // 回调里守 QPointer 的拷贝：状态条（连同胶囊）按创建先后比视图先销毁，视图析构途中若还发一次读数，不能去写一个已经没了的胶囊
    const QPointer<ElidedChip> pChip = m_pChipReadout;
    m_pPort->setReadoutSink([pChip](const QString& strText) {  // 20261031 ZJH 视图的读数交给状态条上的胶囊
        if (pChip) pChip->setChipText(strText);   // 胶囊还在才写
    });
    // 20260907 ZJH 评审修复轮 1 I4：HalconView 缺省继承整屏视图的最小尺寸（约 320×240），3×3 九格时
    // QGridLayout 的 minimumSizeHint 会顶到约 810px 高，顶穿常见 900px 高的窗口（拖不动、挤出滚动条甚至
    // 布局崩溃）。格子终究只是缩略预览，不需要整屏视图那个下限，收紧到一个"看得出内容大致形状"的最小值
    m_pView->setMinimumSize(120, 90);
    pOuter->addWidget(m_pView, 1);  // 20261031 ZJH 视图吃掉其余全部高度
    // 20260907 ZJH 简报 Step 1：HalconView 会吃掉自己矩形内的鼠标事件（原生窗口，不走 Qt 的事件转发链），
    // 装 eventFilter 补一份点击/双击转发；eventFilter() 里恒 return false，不拦截它自己的拖拽/缩放/双击适配
    m_pView->installEventFilter(this);

    // 20260907 ZJH 顶部条文字色与迷你判定块配色都是本类代码里读 tokens() 现算的（同 VerdictBlock 的既有
    // 设计），不会因为主题切换自动刷新，必须显式订阅 Theme::changed
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshHeaderColors(); });

    // 20260907 ZJH 构造完立刻按当前令牌与缺省状态（m_verdict=None）上一遍色，不等第一次 setXxx/主题切换——
    // 否则格子刚建出来时判定块是没上色的默认 QLabel 底，直到第一条记录到达才补上
    refreshHeaderColors();
}

// 20261031 ZJH 顶部条标题写成「工位名 · 触发模式」，悬停里提示右键入口
void StationTile::setHeader(const QString& strTriggerText) {
    m_pLblTitle->setChipText(QStringLiteral("%1 · %2").arg(m_strStation, strTriggerText));   // 20261026 ZJH 会让路的标签：窄了省略
    m_pLblTitle->setToolTip(m_pLblTitle->chipText() + QLatin1Char('\n') + tr("右键：弹出到独立窗口"));   // 20261026 ZJH 评审 M6：悬停照旧提示弹出入口（标签自己会把提示换成全文）
}

// 20261031 ZJH 换标题条整句（装配合格格用）
void StationTile::setTitle(const QString& strTitle) {
    m_pLblTitle->setChipText(strTitle);   // 20261026 ZJH 整句
    m_pLblTitle->setToolTip(strTitle + QLatin1Char('\n') + tr("右键：弹出到独立窗口"));   // 20261026 ZJH 评审 M6：同 setHeader
}

// 20261031 ZJH 标题条此刻的全文
QString StationTile::title() const {
    return m_pLblTitle->chipText();   // 20261026 ZJH 全文（不是省略后的）
}

// 20261031 ZJH 设件号：0 表示未知，显示「—」
void StationTile::setPartNo(quint64 nPartNo) {
    // 20260907 ZJH 0 = 未知（Frame.h 对 nPartNo 的既有约定，VerdictBlock.cpp 同款处理），显示「—」而不是「0」，
    // 避免被误读成"第 0 件"这个具体编号
    m_pLblPartNo->setText(nPartNo == 0 ? QStringLiteral("—") : QString::number(nPartNo));
}

// 20261019 ZJH 件号那一格此刻的字（见头文件）
QString StationTile::partNoText() const {
    return m_pLblPartNo->text();   // 20261019 ZJH 返回件号文字
}

// 20261031 ZJH 设迷你判定块并重新上色
void StationTile::setVerdict(VerdictBlock::Verdict verdict) {
    m_verdict = verdict;  // 20261031 ZJH 记下判定
    refreshVerdictStyle();  // 20261031 ZJH 按判定与当前令牌重设判定块样式
}

// 20261031 ZJH 设选中态，值变了才重画外框
void StationTile::setSelected(bool bSelected) {
    if (m_bSelected == bSelected) return;   // 20260907 ZJH 值没变不重复触发重绘
    m_bSelected = bSelected;                // 20261031 ZJH 记下选中态
    update();  // 20261031 ZJH 重画外框
}

// 20261031 ZJH 自绘：整格铺面板底色，再画一圈外框（选中 2 px，否则 1 px）
void StationTile::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 颜色取主题令牌
    QPainter painter(this);  // 20261031 ZJH 在本控件上画
    // 20260907 ZJH 评审修复轮 1 I2 订正：这里铺的 colorPanel 只覆盖 setContentsMargins 内缩出的那圈 2px
    // 留边（HalconView 四周）——顶部条 m_pHeader 不靠这层"透出来"，它是精确 QWidget 实例，会被全局 QSS 的
    // `QWidget { background-color: ... }` 规则自动置 WA_StyledBackground、自己画一块不透明底（Qt 只对精确
    // QWidget 实例这么做，StationTile 这种子类不会，必须像这里一样自己显式 fillRect）；m_pHeader 真正的
    // colorPanel 底色由 refreshHeaderColors() 里的局部 styleSheet 显式盖过去，见该方法实现处注释
    painter.fillRect(rect(), t.colorPanel);

    // 20260907 ZJH 评审修复轮 1 I2：外框贴着整格边缘画，四边都留了 2px（构造函数 setContentsMargins），
    // HalconView 与 m_pHeader 物理上都不会占到这一圈像素——HalconView 原生窗口再怎么置顶合成也盖不到这里，
    // m_pHeader 也不再顶到最上边缘，四边外框现在都能完整露出来（I2 之前顶部留 0，顶边被 m_pHeader 的不透明
    // 底整条盖住，只有侧/下三边可见）
    const qreal dPenW = m_bSelected ? 2.0 : 1.0;
    painter.setPen(QPen(m_bSelected ? t.colorSelected : t.colorBorder, dPenW));  // 20261031 ZJH 选中用选中色，否则用边框色
    painter.setBrush(Qt::NoBrush);  // 20261031 ZJH 外框只描边不填充
    const qreal dHalf = dPenW / 2.0;  // 20261031 ZJH 线宽的一半，往里收这么多让线条完整落在格内
    painter.drawRect(QRectF(rect()).adjusted(dHalf, dHalf, -dHalf, -dHalf));     // 20261031 ZJH 画外框
}

// 20261031 ZJH 顶部条 / 留边区域的单击：报 clicked 后交给基类
void StationTile::mousePressEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 顶部条/留边区域的点击：QLabel 默认不接受鼠标事件，未处理的鼠标事件会沿父子链一路冒泡到
    // 这里；HalconView 矩形内的点击走 eventFilter，两条路径合起来覆盖整格
    emit clicked(m_strStation);
    QWidget::mousePressEvent(pEvent);  // 20261031 ZJH 基类照常处理
}

// 20261031 ZJH 顶部条 / 留边区域的双击：报 doubleClicked 后交给基类
void StationTile::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    emit doubleClicked(m_strStation);  // 20261031 ZJH 带本格工位名
    QWidget::mouseDoubleClickEvent(pEvent);  // 20261031 ZJH 基类照常处理
}

// 20261031 ZJH 右键菜单：只有「弹出到独立窗口」一项
void StationTile::contextMenuEvent(QContextMenuEvent* pEvent) {
    // 20260915 ZJH M8-T3 第二刀（U-15）：只有一项也用菜单而不是右键直接弹——右键误触很常见，多一次确认不多余
    QMenu menu(this);
    QAction* pPop = menu.addAction(tr("弹出到独立窗口"));  // 20261031 ZJH 唯一的菜单项
    if (menu.exec(pEvent->globalPos()) == pPop) emit popOutRequested(m_strStation);  // 20261031 ZJH 在鼠标处弹菜单，选了这一项才报弹出
}

// 20261031 ZJH 偷看视图上的鼠标事件：转发单击 / 双击，进出图时显隐读数
bool StationTile::eventFilter(QObject* pObj, QEvent* pEvent) {
    if (pObj == m_pView) {  // 20261031 ZJH 只看格内视图的事件
        if (pEvent->type() == QEvent::MouseButtonPress) emit clicked(m_strStation);  // 20261031 ZJH 按下：报单击
        else if (pEvent->type() == QEvent::MouseButtonDblClick) emit doubleClicked(m_strStation);  // 20261031 ZJH 双击：报双击
        // 20260929 ZJH 工位格读数：鼠标进图才亮读数、离开就收起——不在图上时状态条不挂一行只有尺寸的字。
        // 两个引擎都收得到进出事件（HalconView 虽是原生子窗口，进出仍走 Qt 事件，它自己的 leaveEvent 就靠这个）
        else if (pEvent->type() == QEvent::Enter) { if (m_pChipReadout) m_pChipReadout->setVisible(true); }
        else if (pEvent->type() == QEvent::Leave) { if (m_pChipReadout) m_pChipReadout->setVisible(false); }  // 20261031 ZJH 鼠标离开图：收起读数
    }
    // 20260907 ZJH 恒返回 false：只是"偷看"一眼转发信号，不消费事件——HalconView 自己的 mousePressEvent/
    // mouseDoubleClickEvent（拖拽平移、双击适配窗口）必须照常跑到，返回 true 会让这些既有交互全部失灵
    return false;
}

// 20261031 ZJH 按主题令牌重设顶部条各部件的颜色，并重画整格
void StationTile::refreshHeaderColors() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 颜色取主题令牌
    // （20261028 ZJH P3-a：全局 QSS 已不给 QWidget 底色——下面这层局部样式表现在是 m_pHeader 唯一的底色来源，照留）
    // 20260907 ZJH 评审修复轮 1 I2：m_pHeader 是精确 QWidget 实例，会被全局 QSS 自动画一块不透明底（当时
    // 解析出来实际是 colorBg，不是设计要的 colorPanel）——局部 styleSheet 对同名属性优先级高于 app 级样式表，
    // 这里显式设 colorPanel 盖过去，即为"真正"的顶部条底色；随 Theme::changed 重设，深浅切换要跟着换
    m_pHeader->setStyleSheet(QStringLiteral("background-color: %1;").arg(t.colorPanel.name()));
    // 20260907 ZJH 顶部条文字：主标题 colorText，件号是次要信息用 colorTextDim（简报原话"文字 colorText/次要 colorTextDim"）
    m_pLblTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorText.name()));
    m_pLblPartNo->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));  // 20261031 ZJH 件号用次要字色
    // 20261011 ZJH Q3-T6「改模板」：顶部条是面板底色，按钮字用正文色、细边框（全局按钮样式在深色顶部条上看不清）
    if (m_pBtnTpl) {
        m_pBtnTpl->setStyleSheet(QStringLiteral("QToolButton { color: %1; background: transparent; border: 1px solid %2; border-radius: %4px; padding: 0px 6px; }"   // 20261028 ZJH P3-i：%4 圆角取令牌
                                                " QToolButton:hover { border-color: %3; }")
                                     .arg(t.colorText.name(), t.colorBorder.name(), t.colorSelected.name()).arg(t.nRadiusSm));   // i18n: skip（样式表）（20261028 ZJH P3-i：圆角取令牌「小」档，原 3px）
    }
    // 20260929 ZJH 工位格读数：次要文字色 + 等宽字体（与 ViewToolBar 的读数同款）——坐标、灰度数字跳动时不等宽会左右抖
    if (m_pChipReadout) {
        // 20261028 ZJH P3-z（设计 §6）：读数字族改走 readingFontFamilyCss()（Consolas + 雅黑 UI），原来是 Consolas, 'Courier New', monospace
        m_pChipReadout->setStyleSheet(QStringLiteral("color: %1; font-family: %2;")
                                          .arg(t.colorTextDim.name(), readingFontFamilyCss()));   // 20261028 ZJH %1 次要字色、%2 读数字族
    }
    refreshVerdictStyle();   // 判定块配色同样依赖令牌，主题切换要跟着重算
    update();                // 整格底色 + 外框颜色（colorPanel/colorSelected/colorBorder）也随令牌变，一并重绘
}

// 20261031 ZJH 按判定重设迷你判定块的底色、字色与文字
void StationTile::refreshVerdictStyle() {
    // 20260907 ZJH 评审修复轮 1 I3 订正：原版 None 用 colorTextDim 底 + colorOnAccent（固定白）字，深色主题下
    // 实测对比度约 2.5:1，不达标（colorTextDim 本是"次要文字"色阶，不够暗，压不住白字）。改按 VerdictBlock.cpp
    // 对 None/Idle 的既有映射对齐：None 用 colorPanel 底 + colorText 字（本控件确认过 colorText 在 colorPanel
    // 上对比度是够的——同一套底色，TopBar/PropertyPanel 等一票面板标题都是这么读的）。Ok/Ng 仍是 colorOk/
    // colorNg 饱和色块，字保持 colorOnAccent（colorText 是给中性背景设计的，压在饱和色块上依旧不够，这条
    // 判断不变）。I2 之后顶部条也是 colorPanel 底，None 态的判定块如果只填色不描边会跟顶部条融成一片、看不出
    // 这是一块独立徽标，统一给三态都补一道 1px colorBorder 描边（Ok/Ng 本来就靠饱和色够显眼，多这一圈边框
    // 不碍事，换来三态视觉语言一致，不必再分状态讨论要不要描边）
    const ThemeTokens& t = Theme::instance().tokens();
    QColor colorBg, colorText;  // 20261031 ZJH 判定块的底色与字色
    QString strText;            // 20261031 ZJH 判定块上的文字
    switch (m_verdict) {        // 20261031 ZJH 按判定三选一
    case VerdictBlock::Verdict::Ok:   colorBg = t.colorOk;      colorText = t.colorOnAccent; strText = QStringLiteral("OK"); break;  // 20261031 ZJH 合格：绿底白字「OK」
    case VerdictBlock::Verdict::Ng:   colorBg = t.colorNg;      colorText = t.colorOnAccent; strText = QStringLiteral("NG"); break;  // 20261031 ZJH 不合格：红底白字「NG」
    case VerdictBlock::Verdict::None:  // 20261031 ZJH 没有判定与其他值走同一支
    default:                          colorBg = t.colorPanel;   colorText = t.colorText;     strText = QStringLiteral("--"); break;  // 20261031 ZJH 面板底正文字「--」
    }
    m_pLblVerdict->setText(strText);   // 20261031 ZJH 写判定文字
    // 20261031 ZJH 判定块样式：底色、字色、1 px 边框、小圆角
    m_pLblVerdict->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; border: 1px solid %3; border-radius: %4px;")   // 20261028 ZJH P3-i：%4 圆角取令牌
            .arg(colorBg.name(), colorText.name(), t.colorBorder.name()).arg(t.nRadiusSm));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 3px）
}

// 20261011 ZJH Q3-T6「改模板」
void StationTile::setTemplateButtonVisible(bool bVisible) {
    if (m_pBtnTpl) m_pBtnTpl->setVisible(bVisible);   // 20261011 ZJH 宿主按这个工位有没有模板条目定
}

// 20261031 ZJH 「改模板」此刻是否显式露着
bool StationTile::templateButtonVisible() const {
    return m_pBtnTpl && !m_pBtnTpl->isHidden();   // 20261011 ZJH 显式藏没藏（格子不在当前页时也答得对）
}

}
