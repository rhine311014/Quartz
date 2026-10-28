// 20260913 ZJH H1 P1：GPU 瓦片图像视图的实现。见 GlImageView.h 头注的职责与与 HalconView 的分野。
#include "GlImageView.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：圆角 / 边距取刻度令牌
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的叠加文字按界面语言上屏）
#include "Theme.h"
#include "Logger.h"   // 20260913 ZJH H1 P3：showRecord 里底图无法显示时记一条 Warn
#include "PixelReadout.h"   // 20260929 ZJH 16 位显示：读数的数值写法（pixelValueText）与 HalconView 共用
#include <QCursor>          // 20260929 ZJH 工位格读数：换帧时按光标位置重读
#include <QElapsedTimer>
#include <QMetaMethod>      // 20260929 ZJH 工位格读数：isSignalConnected 判「有没有人接读数」
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QSurfaceFormat>
#include <QVector4D>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {
namespace {

// 20260913 ZJH 顶点着色器：画的永远是一个单位方块（0,0)-(1,1)，由 uRect 把它摆到 NDC 的目标位置。
// uRect = (左上 x, 左上 y, 宽, 高)，NDC 的 y 轴朝上，所以往下走是 **减** uRect.w
const char* const kVertexSrc = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPos;
uniform vec4 uRect;
out vec2 vTex;
void main() {
    vTex = aPos;
    gl_Position = vec4(uRect.x + aPos.x * uRect.z, uRect.y - aPos.y * uRect.w, 0.0, 1.0);
}
)glsl";

// 20260913 ZJH 片元着色器：单通道图（GL_R8）只有 r 分量有值，复制到 rgb；三通道图直接用。
// 不做任何色调映射/伽马——量测界面上看到的灰度必须是像素的真值（设计 D-8 同一条原则）
// 20260929 ZJH 16 位显示：「真值」对 byte 图成立；非 byte 图的纹理是金字塔拉伸出的 8 位显示层（最小..最大 → 0..255，
// 与 HalconView 画面逐像素相同），画面只表相对明暗，真值看读数（读数读原图）。着色器本身仍不做任何映射
const char* const kFragmentSrc = R"glsl(
#version 330 core
in vec2 vTex;
uniform sampler2D uTex;
uniform bool uMono;
out vec4 fragColor;
void main() {
    vec4 t = texture(uTex, vTex);
    fragColor = uMono ? vec4(t.r, t.r, t.r, 1.0) : vec4(t.rgb, 1.0);
}
)glsl";

// 20260913 ZJH 顶层（总览层）一帧最多画几块。正方形大图的顶层通常就 1 块（256×256），
// 极端长宽比时可能几块；给个上限纯防御，免得某种畸形图幅让总览层自己变成负担
constexpr int kMaxOverviewTiles = 16;

// 20260913 ZJH H1 P2：带半透明底衬的文字标签。
// **第一版是"暗色副本偏移 1 px + 正色"的做法，实测（h1-p2-overlay-zoom 那张截图）小字会糊成双影、
// 压在晶粒细纹上根本读不出来**——QPainter 的 drawText 用笔色填字形，笔宽不产生描边，所谓"描一圈"
// 其实只是个错位的影子。改成工业 HMI 通用的做法：先铺一块半透明深色圆角底衬，再把字写在上面。
// 这样不论底图是亮区、暗区还是细纹，读数都有稳定的对比度，代价是每条标签多一次 drawRoundedRect
void drawLabel(QPainter& painter, const QPointF& ptAnchor, const QString& strText, const QColor& colorText) {
    if (strText.isEmpty()) return;
    const QFontMetricsF fm(painter.font());
    const QRectF rectText = fm.boundingRect(strText);
    // 20260913 ZJH 锚点是文字**基线左端**（QPainter::drawText(QPointF,...) 的约定），底衬按基线往上铺
    const double dPadX = 3.0, dPadY = 1.0;
    const QRectF rectChip(ptAnchor.x() - dPadX,
                          ptAnchor.y() - fm.ascent() - dPadY,
                          rectText.width() + 2 * dPadX,
                          fm.height() + 2 * dPadY);
    painter.setPen(Qt::NoPen);
    painter.setBrush(overlayLabelBacking());     // 半透明而不是不透明：底下的零件还要看得见（20261004 ZJH 评审：alpha 170→230，见该函数）
    painter.drawRoundedRect(rectChip, uiTokens().nRadiusSm, uiTokens().nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 3）
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(colorText, 1.0));
    painter.drawText(ptAnchor, strText);
}

}   // namespace

GlImageView::GlImageView(QWidget* pParent) : QOpenGLWidget(pParent) {
    // 20260913 ZJH 显式要 3.3 Core（设计 D-6）：2010 年的特性集，任何产线工控机都有；
    // 不要深度/模板/多重采样——本视图只贴纹理方块，要了就是白占显存与带宽
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(0);
    fmt.setStencilBufferSize(0);
    fmt.setSamples(0);
    setFormat(fmt);

    setMouseTracking(true);           // 不按键也要报坐标（P2 的读数要用）
    setFocusPolicy(Qt::StrongFocus);  // 将来键盘缩放/方向键平移要焦点
    // 20260913 ZJH 订阅主题变化（U-09 的教训：面板不订阅 Theme::changed，切主题要重开窗口才跟随）。
    // 本视图每帧现取令牌（底色 colorImageBg、图边 colorImageEdge、强调色与叠加判定色），收到就重绘
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { update(); });
}

GlImageView::~GlImageView() {
    // 20260913 ZJH GL 资源必须在**它自己的上下文当前**时删除，否则是静默泄漏（驱动层面泄漏，Qt 不会报）
    if (m_bGlReady) {
        makeCurrent();
        dropAllTextures();
        delete m_pProgram; m_pProgram = nullptr;
        if (m_pVbo) { m_pVbo->destroy(); delete m_pVbo; m_pVbo = nullptr; }
        if (m_pVao) { m_pVao->destroy(); delete m_pVao; m_pVao = nullptr; }
        doneCurrent();
    }
}

QSize GlImageView::deviceExtent() const {
    // 20260913 ZJH 物理像素尺寸。本机是 2560×1600 @150%，逻辑尺寸比物理小三分之一：
    // 选层与 1:1 都必须按物理像素算，否则 150% 缩放下会一直欠采样一级（HalconView 当年的 I1 同一条坑）
    const double dDpr = devicePixelRatioF();
    return QSize(std::max(1, static_cast<int>(std::lround(width() * dDpr))),
                 std::max(1, static_cast<int>(std::lround(height() * dDpr))));
}

bool GlImageView::setFrame(const abi::FramePtr& pFrame, QString* pErr) {
    if (!pFrame) {                                  // 空帧 = 清空（调用方显式要求清空时才走到这里）
        clear();
        return true;
    }
    m_pFrame = pFrame;                              // 先持住再建金字塔：建的过程就在读它的像素（设计 D-10）
    if (!m_pyramid.setImage(pFrame->hoImage, pErr)) {
        m_pFrame.reset();                           // 建失败就别留着这帧，白占一块池块
        clear();
        return false;
    }
    dropAllTextures();                              // 换图了，旧瓦片全部作废（金字塔已经是新的，旧纹理对不上）
    // 20260913 ZJH H1 P3：**只有图幅变了才重新适配**（与 HalconView::showRecord 同一条裁定）。
    // 实况每 100 ms 一帧，帧帧重置视野等于用户根本没法放大看一个地方——手一松就跳回整幅图
    const QSize szNew(m_pyramid.width(), m_pyramid.height());
    if (szNew != m_szImage || !m_bPartValid) {
        m_szImage = szNew;
        resetViewToFit();
    }
    update();
    refreshReadout();   // 20260929 ZJH 工位格读数：换帧了，鼠标还停在图上就按光标位置重读新帧（不然标签挂着上一帧的值）
    return true;
}

void GlImageView::showRecord(const RecordView& view) {
    // 20260913 ZJH ① 冻结与静态图会话：底图与叠加一起冻住，整条早退（理由见头文件那段契约注释）
    if (m_bFrozen || m_bStatic) return;
    // 20260913 ZJH 叠加图元跟着这一条记录换。pDisplay 可能为空（极早期/异常路径），那就画空
    m_vecOverlays = view.pDisplay ? view.pDisplay->overlays : QVector<abi::OverlayItem>();
    // 20260913 ZJH ② pFrame 为空时**保留原帧**：桥的在途上限会送来只带计数不带像素的记录，
    // 那不是"没有图"，清掉会以 10 Hz 闪黑
    if (view.pFrame) {
        QString strErr;
        if (!setFrame(view.pFrame, &strErr)) {
            // 20260913 ZJH 建金字塔失败（非 8 位图、未初始化图等）：记一条就走，绝不让它掀翻这一帧的界面刷新。
            // setFrame 内部已经 clear() 过，屏幕是底色而不是一张过期的图
            // 20260929 ZJH 16 位显示之后 16 位 / 浮点图已能显示；还会走到这里的是语义类型（direction / complex 等，错误串点名类型）、
            // 2 / 4 通道图、未初始化图
            QZ_LOGW("GlImageView", QStringLiteral("底图无法显示：%1").arg(strErr));
            return;
        }
        return;                                     // setFrame 里已经 update() 过
    }
    update();                                       // 只换了叠加
}

void GlImageView::setFrozen(bool bFrozen) {
    m_bFrozen = bFrozen;                            // 20260913 ZJH 纯开关：不主动重绘，冻结时屏幕本来就该保持原样
}

bool GlImageView::setStaticImage(const HalconCpp::HImage& hoImage, QString* pErr) {
    m_pFrame.reset();                               // 静态图不来自帧池，释放上一帧的持有
    if (!m_pyramid.setImage(hoImage, pErr)) {
        clear();
        return false;
    }
    dropAllTextures();
    m_szImage = QSize(m_pyramid.width(), m_pyramid.height());
    resetViewToFit();                               // 静态图是"换了一张要看的图"，总是重新适配
    update();
    refreshReadout();                               // 20260929 ZJH 工位格读数：换了图，读数跟着重读
    return true;
}

void GlImageView::clear() {
    m_pyramid.clear();
    m_pFrame.reset();
    m_bPartValid = false;
    m_szImage = QSize();          // 20260913 ZJH 清空后下一张图必定重新适配（图幅比对从"没有图幅"开始）
    m_vecOverlays.clear();
    dropAllTextures();
    update();
    refreshReadout();             // 20260929 ZJH 工位格读数：没图了，读数发空串（标签清空，不挂着旧图的值）
}

void GlImageView::dropAllTextures() {
    if (m_mapTex.isEmpty()) { m_lstLru.clear(); return; }
    // 20260913 ZJH H1 P3 修一处只在实况路径才暴露的缺陷：本函数原本只在「上下文恰好当前」时才真删纹理，
    // 否则**只清账本**。P1/P2 走的都是 bench 与静态图（换图很少，且多半从析构/paintGL 进来，上下文正好当前），
    // 所以没事；接进工位格后 setFrame 每帧都被节流器调一次，而那条路径上上下文**不是**当前的——
    // 于是每帧泄漏一批纹理，账本却显示为零。表现是跑十几分钟后显存被吃光。
    // 修法：上下文还在但不当前时，自己借一次（makeCurrent/doneCurrent 成对）；已经当前就不动它
    // （析构与 aboutToBeDestroyed 那两条路径是外层先 makeCurrent 的，这里再嵌一层 doneCurrent 会把
    // 外层的当前状态提前释放掉）。上下文已经销毁就只清账本——那时纹理已随上下文一起没了，不是泄漏
    const bool bHaveCtx = m_bGlReady && context() != nullptr;
    const bool bAlreadyCurrent = bHaveCtx && QOpenGLContext::currentContext() == context();
    if (bHaveCtx && !bAlreadyCurrent) makeCurrent();
    const bool bCanDelete = bHaveCtx && QOpenGLContext::currentContext() == context();
    for (auto it = m_mapTex.begin(); it != m_mapTex.end(); ++it) {
        if (bCanDelete && it->nId != 0) {
            const GLuint nId = it->nId;
            glDeleteTextures(1, &nId);
        }
    }
    if (bHaveCtx && !bAlreadyCurrent) doneCurrent();
    m_mapTex.clear();
    m_lstLru.clear();
    m_stats.nTexBytes = 0;
    m_stats.nTexCount = 0;
}

void GlImageView::resetViewToFit() {
    const QSize szDev = deviceExtent();
    m_part = fitRect(m_pyramid.width(), m_pyramid.height(), szDev.width(), szDev.height());
    m_bPartValid = m_pyramid.valid();
    if (m_bPartValid) emit zoomChanged(imagePixelsPerScreenPixel());
}

void GlImageView::fitToWindow() {
    if (!m_pyramid.valid()) return;
    resetViewToFit();
    update();
}

void GlImageView::setZoom1to1() {
    if (!m_pyramid.valid()) return;
    const QSize szDev = deviceExtent();
    // 20260913 ZJH 中心不动，可视矩形的尺寸改成正好等于物理像素数 → 一个图像像素对一个物理像素
    const double dCenterRow = (m_part.dRow1 + m_part.dRow2) * 0.5;
    const double dCenterCol = (m_part.dCol1 + m_part.dCol2) * 0.5;
    ViewRect rect;
    rect.dRow1 = dCenterRow - szDev.height() * 0.5;
    rect.dRow2 = dCenterRow + szDev.height() * 0.5;
    rect.dCol1 = dCenterCol - szDev.width() * 0.5;
    rect.dCol2 = dCenterCol + szDev.width() * 0.5;
    // 20260913 ZJH 过一遍 panRect(0,0) 借用它的"图像至少一半还在视野里"夹持，不自己再写一套边界规则（设计 D-9）
    m_part = panRect(rect, 0.0, 0.0, m_pyramid.width(), m_pyramid.height());
    m_bPartValid = true;
    emit zoomChanged(imagePixelsPerScreenPixel());
    update();
}

void GlImageView::zoomBy(double dFactor, double dAnchorRow, double dAnchorCol) {
    if (!m_pyramid.valid() || !m_bPartValid) return;
    m_part = zoomRect(m_part, dFactor, dAnchorRow, dAnchorCol, m_pyramid.width(), m_pyramid.height());
    emit zoomChanged(imagePixelsPerScreenPixel());
    update();
}

void GlImageView::panByImage(double dDeltaRow, double dDeltaCol) {
    if (!m_pyramid.valid() || !m_bPartValid) return;
    m_part = panRect(m_part, dDeltaRow, dDeltaCol, m_pyramid.width(), m_pyramid.height());
    update();
}

double GlImageView::imagePixelsPerScreenPixel() const {
    const QSize szDev = deviceExtent();
    return quartz::ui::imagePixelsPerScreenPixel(m_part, szDev.width(), szDev.height());
}

void GlImageView::setTextureBudgetBytes(quint64 nBytes) {
    m_nBudgetBytes = std::max<quint64>(nBytes, 4ull << 20);   // 下限 4 MB：再小连一屏都装不下，会每帧重传
    update();                                                 // 下一帧的 evict 会按新预算收
}

void GlImageView::setOverlays(const QVector<abi::OverlayItem>& vecOverlays) {
    m_vecOverlays = vecOverlays;
    update();
}

void GlImageView::clearOverlays() {
    if (m_vecOverlays.isEmpty()) return;      // 已经是空的就别白触发一次重绘
    m_vecOverlays.clear();
    update();
}

void GlImageView::setNodeFilter(const QString& strNode) {
    if (m_strNodeFilter == strNode) return;
    m_strNodeFilter = strNode;
    update();
}

void GlImageView::setCrosshairVisible(bool bVisible) {
    if (m_bCrosshair == bVisible) return;
    m_bCrosshair = bVisible;
    update();
}

void GlImageView::setMeasureMode(bool bOn) {
    if (m_bMeasure == bOn) return;
    m_bMeasure = bOn;
    // 20260913 ZJH 关掉测距就清点：留着上一次的线，下次开起来会看到一条莫名其妙的旧测量
    if (!bOn) { m_vecMeasurePts.clear(); emit measureChanged(-1.0); }
    setCursor(bOn ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void GlImageView::clearMeasure() {
    if (m_vecMeasurePts.isEmpty()) return;
    m_vecMeasurePts.clear();
    emit measureChanged(-1.0);
    update();
}

double GlImageView::measureDistance() const {
    if (m_vecMeasurePts.size() < 2) return -1.0;
    // 20260913 ZJH 端点存的是 (行, 列)，直接欧氏距离；图像像素是方的，两轴同权
    return std::hypot(m_vecMeasurePts.at(1).x() - m_vecMeasurePts.at(0).x(),
                      m_vecMeasurePts.at(1).y() - m_vecMeasurePts.at(0).y());
}

bool GlImageView::saveScreenshot(const QString& strPath) {
    if (!m_bGlReady) return false;
    // 20260913 ZJH grabFramebuffer 自己会驱动一次绘制并把结果读回 CPU，所以拿到的是"当前看到的这一帧"，
    // 含叠加层，且不受窗口被遮挡影响（与屏幕抓图的关键区别）
    const QImage img = grabFramebuffer();
    if (img.isNull()) return false;
    return img.save(strPath);
}

void GlImageView::emitCursorReadout(const QPointF& ptPosLogical) {
    const QSize szDev = deviceExtent();
    const double dDpr = devicePixelRatioF();
    double dRow = 0.0, dCol = 0.0;
    widgetToImage(m_part, szDev.width(), szDev.height(),
                  static_cast<int>(std::lround(ptPosLogical.x() * dDpr)),
                  static_cast<int>(std::lround(ptPosLogical.y() * dDpr)), &dRow, &dCol);
    m_ptCursorImage = QPointF(dRow, dCol);

    // 20260913 ZJH 取层 0 的原始像素值。取整用 floor 而不是 round：像素 (r,c) 覆盖的是 [r, r+1) 这一格，
    // round 会让光标落在 3.6 时报第 4 个像素的值，与"我正指着这一格"的直觉差半格
    const int nRow = static_cast<int>(std::floor(dRow));
    const int nCol = static_cast<int>(std::floor(dCol));
    double arrPixel[3] = {0.0, 0.0, 0.0};   // 20260929 ZJH 随 pixelAt 出参改 double（16 位 / 浮点原值装不进 quint8）
    int nChannels = 0;
    QString strPixel;
    bool bOnImage = false;                   // 20260929 ZJH 鼠标在图上且读到了值（取代原来 nGray = -1 的哨兵，理由见信号注释）
    if (m_pyramid.pixelAt(nRow, nCol, arrPixel, &nChannels)) {
        bOnImage = true;
        // 20260929 ZJH 16 位显示：值是原图真值（非 byte 图的画面是拉伸过的，读数不是）。写法用 pixelValueText，与 HalconView 的
        // 读数同一套：整数不带小数、浮点 5 位有效数字（原来 QString::number 对 int4 图的 1234567 会写成 1.23457e+06）
        strPixel = (nChannels == 3)
            ? QStringLiteral("R %1 G %2 B %3").arg(pixelValueText(arrPixel[0]), pixelValueText(arrPixel[1]),
                                                   pixelValueText(arrPixel[2]))
            : pixelValueText(arrPixel[0]);
    } else {
        m_ptCursorImage = QPointF(-1.0, -1.0);   // 图外：十字线与橡皮筋都据此停止跟随
    }
    emit mousePositionChanged(dRow, dCol, bOnImage, strPixel);
    // 20260929 ZJH 工位格读数：同一个位置再出一份整句读数（与 HalconView 同一写法）。本函数只在鼠标落在控件上时被调，
    // 所以「在控件上」恒为真；落在图外（留白带）时 readoutText 自己只报尺寸
    emitReadoutText(m_pyramid.readoutText(dRow, dCol, true));
}

void GlImageView::emitReadoutText(const QString& strText) {
    if (strText == m_strLastReadout) return;   // 20260929 ZJH 同样的字不重发：同一像素里挪、实况同值换帧都不白刷标签
    m_strLastReadout = strText;                // 记下这次发的，下一次据此去重
    emit cursorReadout(strText);
}

void GlImageView::refreshReadout() {
    // 20260929 ZJH 没人接读数就不算（对齐 HalconView::scheduleReadoutRefresh）：bench、独立视图这类没接标签的用法，
    // 每换一帧都去取一次光标位置纯属白做
    if (!isSignalConnected(QMetaMethod::fromSignal(&GlImageView::cursorReadout))) return;
    const QPoint ptLocal = mapFromGlobal(QCursor::pos());   // 光标此刻在本控件里的位置（逻辑像素）
    if (m_pyramid.valid() && underMouse() && rect().contains(ptLocal)) {
        emitCursorReadout(QPointF(ptLocal));                // 鼠标还停在图上：按光标位置重读新图（坐标与原值一起换）
    } else {
        emitReadoutText(m_pyramid.readoutText(0.0, 0.0, false));   // 不在上面：只报尺寸；无图时是空串
    }
}

void GlImageView::leaveEvent(QEvent* pEvent) {
    // 20260929 ZJH 工位格读数：鼠标走了只留尺寸，不挂着最后一个像素的值（HalconView::leaveEvent 同样只留尺寸）
    emitReadoutText(m_pyramid.readoutText(0.0, 0.0, false));
    QOpenGLWidget::leaveEvent(pEvent);
}

void GlImageView::resetStats() {
    const quint64 nBytes = m_stats.nTexBytes;   // 缓存占用是**当前状态**不是累计量，重置统计时要留着
    const int nCount = m_stats.nTexCount;
    m_stats = Stats();
    m_stats.nTexBytes = nBytes;
    m_stats.nTexCount = nCount;
}

void GlImageView::initializeGL() {
    m_bGlReady = initializeOpenGLFunctions();
    if (!m_bGlReady) {
        // 20260913 ZJH 设计 §7 风险二：拿不到 3.3 Core 就明确告诉调用方，让它回落 HalconView，
        // 而不是留一个黑窗口让人以为"图没出来"
        m_strGlInfo = QStringLiteral("无法初始化 OpenGL 3.3 Core 函数表");   // 20260930 ZJH P6e：只进日志（i18n: skip）
        emit glUnavailable(m_strGlInfo);
        return;
    }
    const char* pVer = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* pRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    m_strGlInfo = QStringLiteral("GL %1 · %2")
                      .arg(pVer ? QString::fromLatin1(pVer) : QStringLiteral("?"),
                           pRen ? QString::fromLatin1(pRen) : QStringLiteral("?"));

    // 20260913 ZJH 上下文销毁前必须把纹理删掉（窗口重建、显卡驱动重置都会走这条）
    if (QOpenGLContext* pCtx = context()) {
        connect(pCtx, &QOpenGLContext::aboutToBeDestroyed, this, [this] {
            dropAllTextures();
            delete m_pProgram; m_pProgram = nullptr;
            if (m_pVbo) { m_pVbo->destroy(); delete m_pVbo; m_pVbo = nullptr; }
            if (m_pVao) { m_pVao->destroy(); delete m_pVao; m_pVao = nullptr; }
            m_bGlReady = false;
        }, Qt::DirectConnection);
    }

    glDisable(GL_DEPTH_TEST);       // 只贴平面方块，深度测试纯开销
    glDisable(GL_BLEND);            // 瓦片本身不透明；叠加层由 QPainter 自己管混合
    // 20260913 ZJH **这里刻意不设 GL_UNPACK_ALIGNMENT**：它是全局状态，设了会一直留给之后所有用这个
    // 上下文的代码，包括 QPainter 画叠加层时上传字形位图的那条路。Qt 的字形缓存按 GL 默认值 4 上传，
    // 被我们改成 1 之后每行少读若干填充字节 → 字形逐行渐进错位 → 屏幕上每个字都拖出一道斜影。
    // 这个缺陷是 P2 看截图放大到像素才发现的（h1-p2-overlay-measure 第一版），远看只觉得"字有点糊"。
    // 正确做法：只在自己 glTexImage2D 的前后临时改，用完立刻恢复 4，见 textureFor
    ensureProgram();
}

bool GlImageView::ensureProgram() {
    if (m_pProgram != nullptr) return true;
    m_pProgram = new QOpenGLShaderProgram(this);
    if (!m_pProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexSrc)
        || !m_pProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentSrc)
        || !m_pProgram->link()) {
        m_strGlInfo = QStringLiteral("着色器编译/链接失败：%1").arg(m_pProgram->log());   // 20260930 ZJH P6e：只进日志（i18n: skip）
        delete m_pProgram;
        m_pProgram = nullptr;
        m_bGlReady = false;
        emit glUnavailable(m_strGlInfo);
        return false;
    }
    m_nLocRect = m_pProgram->uniformLocation("uRect");
    m_nLocMono = m_pProgram->uniformLocation("uMono");

    // 20260913 ZJH 单位方块：两个三角形六个顶点。Core Profile 下**必须**有 VAO，没有 VAO 的 draw call
    // 在 Core 上下文里什么都不画且不报错（最典型的"代码看着对但屏幕全黑"）
    static const float s_arrQuad[12] = {
        0.f, 0.f,  1.f, 0.f,  1.f, 1.f,
        0.f, 0.f,  1.f, 1.f,  0.f, 1.f,
    };
    m_pVao = new QOpenGLVertexArrayObject;
    m_pVao->create();
    m_pVao->bind();
    m_pVbo = new QOpenGLBuffer(QOpenGLBuffer::VertexBuffer);
    m_pVbo->create();
    m_pVbo->bind();
    m_pVbo->allocate(s_arrQuad, sizeof(s_arrQuad));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    m_pVao->release();
    m_pVbo->release();
    return true;
}

void GlImageView::resizeGL(int, int) {
    // 20260913 ZJH 刻意不用形参：QOpenGLWidget 的 resizeGL 参数在不同 Qt 版本/DPI 策略下是逻辑还是物理像素
    // 有歧义，而本类所有几何都以 deviceExtent() 为准，统一从一个出处取，不给自己留这种坑
    const QSize szDev = deviceExtent();
    if (m_bPartValid && m_szLastDevice.width() > 0 && m_szLastDevice.height() > 0) {
        // 20260913 ZJH 复用 ViewGeometry::resizeRect：保住缩放级别与中心，不拉伸也不跳回 fit（设计 D-9）
        m_part = resizeRect(m_part, m_szLastDevice.width(), m_szLastDevice.height(), szDev.width(), szDev.height());
    } else if (m_pyramid.valid()) {
        resetViewToFit();
    }
    m_szLastDevice = szDev;
}

quint32 GlImageView::textureFor(const TileKey& key, bool* pOutUploaded) {
    if (pOutUploaded) *pOutUploaded = false;
    auto it = m_mapTex.find(key);
    if (it != m_mapTex.end()) {                    // 命中：这是最常走的一支（平移回看过的位置、原地重绘）
        ++m_stats.nCacheHits;
        touchLru(key);
        return it->nId;
    }
    ++m_stats.nCacheMisses;

    QByteArray arrPixels;
    QSize szTile;
    if (!m_pyramid.tilePixels(key, &arrPixels, &szTile, nullptr)) return 0;   // 取不到就不画这块，不崩

    GLuint nId = 0;
    glGenTextures(1, &nId);
    if (nId == 0) return 0;
    glBindTexture(GL_TEXTURE_2D, nId);
    const bool bMono = (m_pyramid.channels() == 1);
    // 20260913 ZJH 瓦片的行字节数 = 列数 × 通道数，边缘块列数任意，所以不保证 4 对齐 → 上传前必须设 1，
    // 否则右边缘那些不足一整块的瓦片会斜着错位。**用完立刻恢复 GL 默认值 4**：这是全局状态，
    // 留着不恢复会把 QPainter 的字形上传一起带歪（见 initializeGL 里那段注释记的实测缺陷）
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, bMono ? GL_R8 : GL_RGB8, szTile.width(), szTile.height(), 0,
                 bMono ? GL_RED : GL_RGB, GL_UNSIGNED_BYTE, arrPixels.constData());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    // 20260913 ZJH 不生成 mipmap（金字塔是我们自己按层管的），所以 MIN 过滤**只能**是 LINEAR/NEAREST：
    // 留着缺省的 GL_NEAREST_MIPMAP_LINEAR 会让纹理"不完整"，采样结果恒为黑——又一个"代码对但全黑"
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // 20260913 ZJH 边缘夹取：瓦片之间不能取到对侧的像素，否则每条瓦片缝上都会出现一行脏边
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    Tex tex;
    tex.nId = nId;
    tex.nW = szTile.width();
    tex.nH = szTile.height();
    tex.nBytes = static_cast<quint64>(arrPixels.size());
    m_mapTex.insert(key, tex);
    m_lstLru.prepend(key);
    m_stats.nTexBytes += tex.nBytes;
    m_stats.nTexCount = static_cast<int>(m_mapTex.size());
    ++m_stats.nUploads;
    m_stats.nUploadBytes += tex.nBytes;
    if (pOutUploaded) *pOutUploaded = true;
    return nId;
}

void GlImageView::touchLru(const TileKey& key) {
    const qsizetype nIdx = m_lstLru.indexOf(key);   // 20260913 ZJH Qt 6 的 indexOf 返回 qsizetype，别收窄成 int
    if (nIdx > 0) {                       // 已在表头就什么都不做（原地重绘时是这种情形）
        m_lstLru.removeAt(nIdx);
        m_lstLru.prepend(key);
    } else if (nIdx < 0) {
        m_lstLru.prepend(key);            // 理论上不该发生（插入时已 prepend），防御
    }
}

void GlImageView::evictIfNeeded(const QList<TileKey>& lstKeep) {
    // 20260913 ZJH 从 LRU 表尾往前淘汰，直到回到预算内。**本帧要用的块一律不淘汰**——否则在
    // 预算刚好装不下一屏时会出现"传进来就被踢掉、下一帧再传"的抖动，帧率反而比没有缓存还差
    for (qsizetype nIdx = m_lstLru.size() - 1; nIdx >= 0 && m_stats.nTexBytes > m_nBudgetBytes; --nIdx) {
        const TileKey key = m_lstLru.at(nIdx);
        if (lstKeep.contains(key)) continue;
        auto it = m_mapTex.find(key);
        if (it != m_mapTex.end()) {
            const GLuint nId = it->nId;
            if (nId != 0) glDeleteTextures(1, &nId);
            m_stats.nTexBytes -= std::min(m_stats.nTexBytes, it->nBytes);
            m_mapTex.erase(it);
            ++m_stats.nEvicted;
        }
        m_lstLru.removeAt(nIdx);
        m_stats.nTexCount = static_cast<int>(m_mapTex.size());
    }
}

void GlImageView::drawTile(const TileKey& key, quint32 nTexId, bool bNearest) {
    const int nImgW = m_pyramid.width();
    const int nImgH = m_pyramid.height();
    const TileRect rect = tileBounds(key, nImgW, nImgH);
    if (rect.isEmpty()) return;
    const QSize szLevel = levelSize(nImgW, nImgH, key.nLevel);
    if (szLevel.isEmpty()) return;

    // 20260913 ZJH 瓦片在它那一层的像素范围 → 原图坐标。用层尺寸比而不是 2^level，与 visibleTiles 同一口径
    const double dScaleX = static_cast<double>(nImgW) / szLevel.width();
    const double dScaleY = static_cast<double>(nImgH) / szLevel.height();
    const double dImgCol0 = rect.nCol0 * dScaleX;
    const double dImgCol1 = rect.nCol1 * dScaleX;
    const double dImgRow0 = rect.nRow0 * dScaleY;
    const double dImgRow1 = rect.nRow1 * dScaleY;

    // 20260913 ZJH 原图坐标 → NDC（[-1,1]，y 轴朝上）。可视矩形的左上角映到 (-1, +1)
    const double dW = m_part.width();
    const double dH = m_part.height();
    if (dW <= 0.0 || dH <= 0.0) return;
    const float fX0 = static_cast<float>((dImgCol0 - m_part.dCol1) / dW * 2.0 - 1.0);
    const float fX1 = static_cast<float>((dImgCol1 - m_part.dCol1) / dW * 2.0 - 1.0);
    const float fY0 = static_cast<float>(1.0 - (dImgRow0 - m_part.dRow1) / dH * 2.0);   // 上边
    const float fY1 = static_cast<float>(1.0 - (dImgRow1 - m_part.dRow1) / dH * 2.0);   // 下边

    glBindTexture(GL_TEXTURE_2D, nTexId);
    // 20260913 ZJH 放大超过 1:1 时切最近邻（设计 D-8）：量测人员放到单像素级就是要看硬像素边界与真实灰度台阶，
    // 双线性会把相邻像素抹成渐变，量边位置时直接误导
    const GLint nFilter = bNearest ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nFilter);
    m_pProgram->setUniformValue(m_nLocRect, QVector4D(fX0, fY0, fX1 - fX0, fY0 - fY1));
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void GlImageView::paintGL() {
    QElapsedTimer timer;
    timer.start();
    ++m_stats.nPaints;

    // 20260913 ZJH H1 P2：一帧分两段——先原生 GL 贴瓦片，再用 QPainter 画叠加层。
    // beginNativePainting/endNativePainting 是两段之间的隔离带：Qt 在 begin 时把自己的 GL 状态存起来，
    // end 时恢复，中间我们可以随便改状态机。不加这一对的话，Qt 的绘制引擎会拿着我们留下的
    // VAO/program/纹理绑定继续画，症状是叠加层要么不出现要么画成一片乱纹
    QPainter painter(this);
    painter.beginNativePainting();

    const ThemeTokens& tokens = Theme::instance().tokens();
    const QColor colorBg = tokens.colorImageBg;       // 图像区底色由主题令牌给（深色近黑、浅色浅灰；20261004 ZJH 浅色原为深灰）
    glClearColor(static_cast<float>(colorBg.redF()), static_cast<float>(colorBg.greenF()),
                 static_cast<float>(colorBg.blueF()), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (!m_bGlReady || m_pProgram == nullptr || !m_pyramid.valid()) {
        painter.endNativePainting();                   // 早退也要配平，否则 Qt 的 GL 状态永远停在"已保存"
        m_stats.dLastPaintMs = timer.nsecsElapsed() / 1.0e6;
        return;                                        // 无图/无 GL：只留底色
    }
    const QSize szDev = deviceExtent();
    glViewport(0, 0, szDev.width(), szDev.height());
    if (!m_bPartValid) resetViewToFit();               // 首帧（构造时控件还没有尺寸，fit 算不出来）

    const int nImgW = m_pyramid.width();
    const int nImgH = m_pyramid.height();
    const int nLevel = chooseLevel(m_part, szDev.width(), szDev.height(), nImgW, nImgH);
    const int nTopLevel = m_pyramid.levels() - 1;
    const double dRatio = quartz::ui::imagePixelsPerScreenPixel(m_part, szDev.width(), szDev.height());
    const bool bNearest = (dRatio < 1.0);              // 放大超过 1:1 → 最近邻（设计 D-8）

    m_pProgram->bind();
    m_pVao->bind();
    // 20260913 ZJH 写成三目而不是直接传 bool：QOpenGLShaderProgram::setUniformValue 没有 bool 重载，
    // 传 bool 会在 GLint/GLuint/GLfloat 之间产生歧义；int 字面量精确匹配 GLint
    m_pProgram->setUniformValue(m_nLocMono, m_pyramid.channels() == 1 ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    m_pProgram->setUniformValue("uTex", 0);

    QList<TileKey> lstKeep;

    // 20260913 ZJH 第一层：总览层（金字塔顶层）。它很小（最短边 ≤ 256），几乎永远在缓存里。
    // 先把它铺满整个视野，细节层未命中的那些块就由它兜住——表现为"先糊后清"，而不是"缺一块黑的"。
    // 这是本视图"不卡顿"的另一半：任何一帧都有完整画面，绝不出现空洞
    if (nTopLevel > nLevel) {
        const QVector<TileKey> vecTop = visibleTiles(m_part, szDev.width(), szDev.height(), nImgW, nImgH, nTopLevel);
        int nDrawn = 0;
        for (const TileKey& key : vecTop) {
            if (nDrawn >= kMaxOverviewTiles) break;
            const quint32 nTexId = textureFor(key, nullptr);
            if (nTexId == 0) continue;
            lstKeep.push_back(key);
            drawTile(key, nTexId, false);              // 总览层一律线性过滤：它本来就是缩小的，最近邻只会更糙
            ++nDrawn;
        }
    }

    // 20260913 ZJH 第二层：当前细节层，盖在总览层之上。每帧上传块数有上限（kMaxUploadsPerPaint），
    // 超出的推到下一帧并立刻再请求重绘——用"多画几帧"换"每一帧都不超时"
    const QVector<TileKey> vecTiles = visibleTiles(m_part, szDev.width(), szDev.height(), nImgW, nImgH, nLevel);
    int nUploadedThisPaint = 0;
    int nDeferredThisPaint = 0;
    for (const TileKey& key : vecTiles) {
        const bool bCached = m_mapTex.contains(key);
        if (!bCached && nUploadedThisPaint >= kMaxUploadsPerPaint) {
            ++nDeferredThisPaint;                      // 本帧不传这块，总览层顶着
            continue;
        }
        bool bUploaded = false;
        const quint32 nTexId = textureFor(key, &bUploaded);
        if (nTexId == 0) continue;
        if (bUploaded) ++nUploadedThisPaint;
        lstKeep.push_back(key);
        drawTile(key, nTexId, bNearest);
    }

    m_pVao->release();
    m_pProgram->release();

    evictIfNeeded(lstKeep);                            // 画完再淘汰，保证本帧用到的块不会被自己踢掉

    m_stats.nLastLevel = nLevel;
    m_stats.nLastTiles = static_cast<int>(vecTiles.size());
    m_stats.nDeferred += static_cast<quint64>(nDeferredThisPaint);
    if (m_bSyncPaint) glFinish();                      // bench：让耗时包含 GPU 真正画完的时间

    painter.endNativePainting();
    // 20260913 ZJH 叠加层用逻辑尺寸（QPainter 的坐标系），不是上面 GL 用的物理尺寸
    paintOverlays(painter, size());

    m_stats.dLastPaintMs = timer.nsecsElapsed() / 1.0e6;
    m_stats.dMaxPaintMs = std::max(m_stats.dMaxPaintMs, m_stats.dLastPaintMs);

    if (nDeferredThisPaint > 0) update();              // 还有没传完的，接着下一帧传（逐帧收敛，必定终止）
}

void GlImageView::paintOverlays(QPainter& painter, const QSize& szLogical) {
    const int nW = szLogical.width();
    const int nH = szLogical.height();
    if (nW <= 0 || nH <= 0 || m_part.width() <= 0.0 || m_part.height() <= 0.0) return;
    const ThemeTokens& tokens = Theme::instance().tokens();

    // 20260913 ZJH 图像坐标 → 控件逻辑坐标的小工具，下面反复用。走 ViewGeometry::imageToWidget
    // （widgetToImage 的成对逆变换，有往返用例钉住），不在这里另推一遍公式
    const auto toWidget = [&](double dRow, double dCol) {
        double dX = 0.0, dY = 0.0;
        imageToWidget(m_part, nW, nH, dRow, dCol, &dX, &dY);
        return QPointF(dX, dY);
    };
    // 20260913 ZJH 每个图像像素占多少个控件逻辑像素（两轴一致：可视矩形的宽高比始终跟着视图走，
    // fitRect/zoomRect/panRect/resizeRect 四个都保比例）
    const double dScale = static_cast<double>(nW) / m_part.width();

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // ---- 图边描边 ----
    // 20261004 ZJH 用户 10-04「要变浅」：与 HalconView::redraw 同一件事——浅色留白带与白图只差 1.3:1，沿图像外沿勾一道
    // 1 px 线；令牌全透明（深色主题）不画。关抗锯齿画，免得 1 px 糊成两条淡线。
    // 坐标约定与 HALCON 不同：本视图像素 (r,c) 覆盖 [r, r+1)（同 emitCursorReadout），图像外沿是 0 ~ 尺寸；
    // HalconView 那边是像素中心约定，外沿是 -0.5 ~ 尺寸-0.5（评审：照抄会差半个像素）
    if (tokens.colorImageEdge.alpha() > 0 && m_pyramid.valid()) {
        const QPointF ptTopLeft = toWidget(0.0, 0.0);
        const QPointF ptBottomRight = toWidget(static_cast<double>(m_pyramid.height()), static_cast<double>(m_pyramid.width()));
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(QPen(tokens.colorImageEdge, 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(QRectF(ptTopLeft, ptBottomRight));
        painter.restore();
    }

    // ---- 算子叠加图元 ----
    QFont fontOverlay(tokens.strFontFamily, tokens.nFontPt);
    painter.setFont(fontOverlay);
    for (const abi::OverlayItem& item : m_vecOverlays) {
        // 20260913 ZJH 节点过滤：与 HalconView::setNodeFilter 同语义（选中某节点时只看它画的东西）
        if (!m_strNodeFilter.isEmpty() && item.strNode != m_strNodeFilter) continue;
        // 20260914 ZJH M0-T5（叠加防护）：与 HalconView::drawOverlayItems 同一道闸、同一个判据函数。
        // 本视图这一侧的后果比 HALCON 那侧轻（QPainter 吃到 NaN 不抛异常，只是画出无法预期的东西或什么都
        // 不画），但"无法预期的东西"照样会在屏幕上变成一条假轮廓；何况两个视图是同一份叠加数据的两种画法，
        // 判据必须同源，否则换个渲染引擎（AppSettings 的 view/engine）同一帧的表现就不一样了
        if (!overlayDrawable(item)) continue;
        const QColor color = overlayQColor(item.color);
        painter.setBrush(Qt::NoBrush);
        // 20261028 ZJH P3-f（设计 §6，审核 V3）：几何图元两遍画——先黑衬（线宽 + 2）、再本色；线宽 OK / 参考 2、NG 3（逻辑像素，Qt 自己乘缩放比，
        // 与 HALCON 引擎按物理像素换算后同粗）。文字那一支只画一次（drawLabel 自带底衬）
        for (const bool bHalo : {true, false}) {
        if (bHalo && item.kind == abi::OverlayKind::Text) continue;   // 20261028 ZJH 文字只画本色那一遍（drawLabel 自带底衬）
        // 20261028 ZJH 衬边：黑、比本色粗 2 px；本色：语义色、本色线宽；圆头圆角
        painter.setPen(QPen(bHalo ? overlayHaloColor() : color, overlayLineWidth(item.color) + (bHalo ? 2.0 : 0.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (item.kind) {
        case abi::OverlayKind::Polyline: {
            // 20260913 ZJH OverlayItem::pts 里 x = 列、y = 行（Overlay.h 明文约定），别按 (row,col) 读
            QPolygonF poly;
            poly.reserve(item.pts.size());
            for (const QPointF& pt : item.pts) poly.push_back(toWidget(pt.y(), pt.x()));
            if (poly.size() >= 2) painter.drawPolyline(poly);
            else if (poly.size() == 1) painter.drawPoint(poly.first());   // 单点轮廓：画个点而不是什么都不画
            break;
        }
        case abi::OverlayKind::Rect: {
            // 20260913 ZJH Rect 的 pts 是四个角（左上/右上/右下/左下，可能是旋转矩形），当闭合多边形画，
            // 不要用 drawRect(外接框)——旋转矩形的外接框比它本身大，画出来就是错的
            QPolygonF poly;
            poly.reserve(item.pts.size());
            for (const QPointF& pt : item.pts) poly.push_back(toWidget(pt.y(), pt.x()));
            if (poly.size() >= 3) painter.drawPolygon(poly);
            else if (poly.size() == 2) painter.drawLine(poly.first(), poly.last());
            break;
        }
        case abi::OverlayKind::Circle: {
            const QPointF ptCenter = toWidget(item.dRow, item.dCol);
            const double dR = item.dRadius * dScale;    // 半径也要按当前缩放换算
            painter.drawEllipse(ptCenter, dR, dR);
            break;
        }
        case abi::OverlayKind::Text: {
            // 20260913 ZJH Text 的锚点在 dRow/dCol（pts 为空时）或 pts[0]，两种来源都兼容：
            // 算子侧两种写法都出现过，界面这边宽容一点比让文字消失强
            const QPointF ptAnchor = item.pts.isEmpty() ? toWidget(item.dRow, item.dCol)
                                                        : toWidget(item.pts.first().y(), item.pts.first().x());
            drawLabel(painter, ptAnchor, trTool(item.strText), color);   // 20260930 ZJH P6g：插件给的叠加文字上屏译（没有译文原样）
            break;
        }
        }
        }   // 20261028 ZJH P3-f：两遍画的循环
    }

    // ---- 十字线 ----
    if (m_bCrosshair && m_ptCursorImage.y() >= 0.0) {
        const QPointF pt = toWidget(m_ptCursorImage.x(), m_ptCursorImage.y());
        QColor colorCross = tokens.colorAccent;
        colorCross.setAlpha(160);                       // 半透明：十字线是辅助线，不该盖住被测的边
        painter.setPen(QPen(colorCross, 1.0));
        painter.drawLine(QPointF(pt.x(), 0), QPointF(pt.x(), nH));
        painter.drawLine(QPointF(0, pt.y()), QPointF(nW, pt.y()));
    }

    // ---- 20261007 ZJH P2-5b 手动选点的落点标记（十字 + 小圈；先黑色衬边再洋红本色，与 HalconView 同口径）----
    if (m_bPickMarker) {
        const QPointF pt = toWidget(m_ptPickMarker.x(), m_ptPickMarker.y());   // 20261007 ZJH 控件坐标
        painter.setBrush(Qt::NoBrush);                                         // 20261007 ZJH 圈不填充
        for (const bool bHalo : {true, false}) {
            painter.setPen(QPen(bHalo ? overlayHaloColor() : overlayEditColor(), bHalo ? 4.0 : 2.0));   // 20261028 ZJH P3-f：编辑色（原洋红）
            painter.drawLine(QPointF(pt.x() - 18.0, pt.y()), QPointF(pt.x() + 18.0, pt.y()));
            painter.drawLine(QPointF(pt.x(), pt.y() - 18.0), QPointF(pt.x(), pt.y() + 18.0));
            painter.drawEllipse(pt, 10.0, 10.0);
        }
    }

    // ---- 两点测距 ----
    if (m_bMeasure && !m_vecMeasurePts.isEmpty()) {
        const QPointF ptA = toWidget(m_vecMeasurePts.first().x(), m_vecMeasurePts.first().y());
        // 20260913 ZJH 只点了一个点时，第二个端点跟着光标走（橡皮筋），用户能边拖边看读数
        const bool bHasSecond = m_vecMeasurePts.size() >= 2;
        const QPointF ptB = bHasSecond
            ? toWidget(m_vecMeasurePts.at(1).x(), m_vecMeasurePts.at(1).y())
            : (m_ptCursorImage.y() >= 0.0 ? toWidget(m_ptCursorImage.x(), m_ptCursorImage.y()) : ptA);
        painter.setPen(QPen(tokens.colorAccent, 2.0, Qt::DashLine));
        painter.drawLine(ptA, ptB);
        painter.setPen(QPen(tokens.colorAccent, 2.0));
        painter.drawEllipse(ptA, 4.0, 4.0);
        painter.drawEllipse(ptB, 4.0, 4.0);
        const double dPx = bHasSecond ? measureDistance()
                                      : (m_ptCursorImage.y() >= 0.0
                                             ? std::hypot(m_ptCursorImage.x() - m_vecMeasurePts.first().x(),
                                                          m_ptCursorImage.y() - m_vecMeasurePts.first().y())
                                             : 0.0);
        const QString strLabel = QStringLiteral("%1 px").arg(dPx, 0, 'f', 2);
        drawLabel(painter, (ptA + ptB) / 2.0 + QPointF(6, -6), strLabel, tokens.colorOnAccent);
    }
}

void GlImageView::wheelEvent(QWheelEvent* pEvent) {
    if (!m_pyramid.valid()) { QOpenGLWidget::wheelEvent(pEvent); return; }
    const int nDelta = pEvent->angleDelta().y();
    if (nDelta == 0) { QOpenGLWidget::wheelEvent(pEvent); return; }
    // 20260913 ZJH 以光标所指的图像像素为锚（ViewGeometry::zoomRect 的语义：锚点在缩放前后不动）
    const QSize szDev = deviceExtent();
    const double dDpr = devicePixelRatioF();
    double dRow = 0.0, dCol = 0.0;
    widgetToImage(m_part, szDev.width(), szDev.height(),
                  static_cast<int>(std::lround(pEvent->position().x() * dDpr)),
                  static_cast<int>(std::lround(pEvent->position().y() * dDpr)), &dRow, &dCol);
    // 20260913 ZJH 一格 1.25 倍，与 HalconView 的手感保持同一量级；向上滚 = 放大 = 可视矩形变小 = 因子 < 1
    const double dFactor = (nDelta > 0) ? (1.0 / 1.25) : 1.25;
    zoomBy(dFactor, dRow, dCol);
    pEvent->accept();
}

void GlImageView::mousePressEvent(QMouseEvent* pEvent) {
    // 20260913 ZJH H1 P2：**中键拖动 = 平移**，两种模式下都有效。这条先判，因为它是测距模式下唯一还能
    // 平移的入口——那时左键被"落点"占用了，右键是"清除"
    if (pEvent->button() == Qt::MiddleButton && m_pyramid.valid()) {
        m_bDragging = true;
        m_ptDragLast = pEvent->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        pEvent->accept();
        return;
    }
    // 20260913 ZJH 测距模式下左键是"落点"而不是"拖动平移"——两个动作都绑左键必然互相打架
    if (m_bMeasure && pEvent->button() == Qt::LeftButton && m_pyramid.valid()) {
        emitCursorReadout(pEvent->position());          // 先按当前位置更新光标图像坐标
        if (m_ptCursorImage.y() >= 0.0) {               // 只有点在图上才算数
            if (m_vecMeasurePts.size() >= 2) m_vecMeasurePts.clear();   // 已量完一段：再点从头开始
            m_vecMeasurePts.push_back(m_ptCursorImage);
            if (m_vecMeasurePts.size() == 2) emit measureChanged(measureDistance());
            update();
        }
        pEvent->accept();
        return;
    }
    if (m_bMeasure && pEvent->button() == Qt::RightButton) {
        clearMeasure();                                  // 测距模式下右键清除
        pEvent->accept();
        return;
    }
    if (pEvent->button() == Qt::LeftButton && m_pyramid.valid()) {
        m_bDragging = true;
        // 20260913 ZJH 用 position().toPoint() 而不是 pos()：Qt 6 里 QMouseEvent::pos() 已标记弃用，
        // 零警告闸门下会报 deprecated
        m_ptDragLast = pEvent->position().toPoint();
        m_ptPressPos = m_ptDragLast;   // 20261007 ZJH P2-5b 记下按下的位置（松手时判是不是点了一下）
        setCursor(Qt::ClosedHandCursor);
        pEvent->accept();
        return;
    }
    QOpenGLWidget::mousePressEvent(pEvent);
}

void GlImageView::mouseMoveEvent(QMouseEvent* pEvent) {
    const QSize szDev = deviceExtent();
    const double dDpr = devicePixelRatioF();
    if (m_bDragging && m_pyramid.valid()) {
        // 20260913 ZJH 屏幕位移 → 图像位移：一个屏幕像素对应 part.width()/视宽 个图像像素。
        // 符号：画面要跟着手走，所以图像坐标的位移与鼠标位移**反向**
        const QPoint ptDelta = pEvent->position().toPoint() - m_ptDragLast;
        m_ptDragLast = pEvent->position().toPoint();
        const double dPerPxX = m_part.width() / std::max(1, szDev.width());
        const double dPerPxY = m_part.height() / std::max(1, szDev.height());
        panByImage(-ptDelta.y() * dDpr * dPerPxY, -ptDelta.x() * dDpr * dPerPxX);
    }
    if (m_pyramid.valid()) {
        emitCursorReadout(pEvent->position());          // 更新 m_ptCursorImage 并发读数信号
        // 20260913 ZJH 只有十字线或测距橡皮筋真的要跟着动时才重绘。不加这个条件的话，鼠标每移动
        // 一个像素就是一次整帧重绘——单视图无所谓，九宫格工位下就是白烧 GPU
        if (m_bCrosshair || (m_bMeasure && m_vecMeasurePts.size() == 1)) update();
    }
    QOpenGLWidget::mouseMoveEvent(pEvent);
}

void GlImageView::mouseReleaseEvent(QMouseEvent* pEvent) {
    // 20260913 ZJH 左键与中键都可能在拖动（中键是测距模式下的平移入口），松开哪个都要收尾
    if ((pEvent->button() == Qt::LeftButton || pEvent->button() == Qt::MiddleButton) && m_bDragging) {
        m_bDragging = false;
        // 20261007 ZJH P2-5b 左键按下松开几乎没动 = 点了一下：带图像坐标发 pixelClicked（光标在图外不发）
        if (pEvent->button() == Qt::LeftButton && (pEvent->position().toPoint() - m_ptPressPos).manhattanLength() < 3) {
            emitCursorReadout(pEvent->position());   // 20261007 ZJH 按松手位置更新光标图像坐标
            if (m_ptCursorImage.y() >= 0.0) emit pixelClicked(m_ptCursorImage.x(), m_ptCursorImage.y());   // 20261007 ZJH 行、列
        }
        // 20260913 ZJH 测距模式的光标是十字，不能 unsetCursor 掉——那会退回箭头，用户以为测距关了
        setCursor(m_bMeasure ? Qt::CrossCursor : Qt::ArrowCursor);
        pEvent->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(pEvent);
}

void GlImageView::setPickMarker(bool bShow, double dRow, double dCol) {
    m_bPickMarker = bShow;                    // 20261007 ZJH P2-5b 开关
    m_ptPickMarker = QPointF(dRow, dCol);     // 20261007 ZJH 落点（行、列）
    update();                                 // 20261007 ZJH 重画
}

void GlImageView::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton && m_pyramid.valid()) {
        fitToWindow();                    // 双击回到适配，与 HalconView 的习惯一致
        pEvent->accept();
        return;
    }
    QOpenGLWidget::mouseDoubleClickEvent(pEvent);
}

}
