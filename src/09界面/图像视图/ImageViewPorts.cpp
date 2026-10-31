// 20260913 ZJH H1 P3：两个引擎的适配器实现。逐条转发，不加逻辑。
#include "ImageViewPorts.h"
#include "GlImageView.h"
#include "HalconView.h"
#include "Logger.h"
#include <QWidget>

namespace quartz::ui {

// 20261031 ZJH 设置里存的引擎名认回枚举，认不出回落 Halcon
ViewEngine viewEngineFromName(const QString& strName) {
    // 20260913 ZJH 认不出一律回落 Halcon：配置文件被手改坏、或从新版本回退到老版本时，
    // 宁可用那条久经验证的路径，也不要因为一个拼错的字符串开不出图
    return (strName.compare(QStringLiteral("gl"), Qt::CaseInsensitive) == 0) ? ViewEngine::Gl : ViewEngine::Halcon;
}

// 20261031 ZJH 引擎枚举到设置里存的名字
const char* viewEngineName(ViewEngine engine) {
    return engine == ViewEngine::Gl ? "gl" : "halcon";  // 20261031 ZJH 只有两个取值，三目直接返回
}

// ---------------- HalconView ----------------

HalconViewPort::HalconViewPort(QWidget* pParent) : m_pView(new HalconView(pParent)) {}
HalconViewPort::~HalconViewPort() = default;   // 20260913 ZJH 部件归 Qt 父子树管，这里不 delete
QWidget* HalconViewPort::widget() { return m_pView; }  // 20261031 ZJH 交回被包着的部件
void HalconViewPort::showRecord(const RecordView& view) { m_pView->showRecord(view); }  // 20261031 ZJH 原样转发给视图
void HalconViewPort::clear() { m_pView->clear(); }     // 20261031 ZJH 原样转发给视图
void HalconViewPort::setNodeFilter(const QString& strNode) { m_pView->setNodeFilter(strNode); }  // 20261031 ZJH 原样转发给视图
void HalconViewPort::setFrozen(bool bFrozen) { m_pView->setFrozen(bFrozen); }                    // 20261031 ZJH 原样转发给视图
bool HalconViewPort::frozen() const { return m_pView->frozen(); }  // 20261031 ZJH 原样转发给视图
void HalconViewPort::fitToWindow() { m_pView->fitToWindow(); }     // 20261031 ZJH 原样转发给视图
abi::FramePtr HalconViewPort::currentFrame() const { return m_pView->currentFrame(); }           // 20261031 ZJH 原样转发给视图
// 20261031 ZJH 设读数回调，接到视图的光标读数信号上
void HalconViewPort::setReadoutSink(std::function<void(const QString&)> fnSink) {
    QObject::disconnect(m_connReadout);   // 20260929 ZJH 换回调：先断开上一条（再调一次是替换，不是叠加）
    // 20260929 ZJH 上下文对象用视图本身：视图一死连接自动断，回调不会在视图析构之后被调。
    // 连上之后 HalconView 才开始在换帧时重读（它自己判 isSignalConnected），没接读数的老用法零开销
    if (fnSink) m_connReadout = QObject::connect(m_pView, &HalconView::cursorReadout, m_pView, std::move(fnSink));
}

// 20261031 ZJH 设点选回调，接到视图的像素点击信号上
void HalconViewPort::setPickSink(std::function<void(double, double)> fnSink) {
    QObject::disconnect(m_connPick);   // 20261007 ZJH P2-5b 换回调：先断开上一条（替换不叠加）
    // 20261007 ZJH HalconView 报（行、列），点选回调要（列、行）——在这里转置；上下文用视图本身（视图一死连接自动断）
    if (fnSink) {
        // 20261031 ZJH 视图报行列，回调要列行，在这里换过来
        m_connPick = QObject::connect(m_pView, &HalconView::pixelClicked, m_pView, [fn = std::move(fnSink)](double dRow, double dCol) { fn(dCol, dRow); });
    }
}

void HalconViewPort::setPickMarker(bool bShow, double dX, double dY) { m_pView->setPickMarker(bShow, dY, dX); }   // 20261007 ZJH P2-5b 视图按（行、列）存

// ---------------- GlImageView ----------------

GlViewPort::GlViewPort(QWidget* pParent) : m_pView(new GlImageView(pParent)) {}
GlViewPort::~GlViewPort() = default;  // 20261031 ZJH 析构：部件归父子树管，这里不删
QWidget* GlViewPort::widget() { return m_pView; }  // 20261031 ZJH 交回被包着的部件
void GlViewPort::showRecord(const RecordView& view) { m_pView->showRecord(view); }  // 20261031 ZJH 原样转发给视图
void GlViewPort::clear() { m_pView->clear(); }     // 20261031 ZJH 原样转发给视图
void GlViewPort::setNodeFilter(const QString& strNode) { m_pView->setNodeFilter(strNode); }  // 20261031 ZJH 原样转发给视图
void GlViewPort::setFrozen(bool bFrozen) { m_pView->setFrozen(bFrozen); }                    // 20261031 ZJH 原样转发给视图
bool GlViewPort::frozen() const { return m_pView->frozen(); }  // 20261031 ZJH 原样转发给视图
void GlViewPort::fitToWindow() { m_pView->fitToWindow(); }     // 20261031 ZJH 原样转发给视图
abi::FramePtr GlViewPort::currentFrame() const { return m_pView->currentFrame(); }           // 20261031 ZJH 原样转发给视图
// 20261031 ZJH 设读数回调，接到视图的光标读数信号上
void GlViewPort::setReadoutSink(std::function<void(const QString&)> fnSink) {
    QObject::disconnect(m_connReadout);   // 20260929 ZJH 同 HalconViewPort：替换不叠加
    if (fnSink) m_connReadout = QObject::connect(m_pView, &GlImageView::cursorReadout, m_pView, std::move(fnSink));  // 20261031 ZJH 有回调才连，上下文用视图本身，视图一死连接自动断
}

// 20261031 ZJH 设点选回调，接到视图的像素点击信号上
void GlViewPort::setPickSink(std::function<void(double, double)> fnSink) {
    QObject::disconnect(m_connPick);   // 20261007 ZJH P2-5b 同 HalconViewPort：替换不叠加
    if (fnSink) {                      // 20261031 ZJH 传空回调等于关掉点选，只断不连
        // 20261031 ZJH 视图报行列，回调要列行，在这里换过来
        m_connPick = QObject::connect(m_pView, &GlImageView::pixelClicked, m_pView, [fn = std::move(fnSink)](double dRow, double dCol) { fn(dCol, dRow); });
    }
}

void GlViewPort::setPickMarker(bool bShow, double dX, double dY) { m_pView->setPickMarker(bShow, dY, dX); }   // 20261007 ZJH P2-5b 视图按（行、列）存

// 20261031 ZJH 按引擎建一个视图端口，首次调用时记一条日志
std::unique_ptr<ImageViewPort> makeImageViewPort(ViewEngine engine, QWidget* pParent) {
    // 20260913 ZJH 每个进程记一条「现在用的是哪个引擎」。工位格有 1–9 个，用静态标志只记第一次——
    // 现场排查"图不对/卡"时第一个要确认的就是这件事，而从界面上看不出来；日志里有这一行，
    // 远程看日志就能判断该不该让对方把 view/engine 改回 halcon 再试
    static bool s_bLogged = false;
    if (!s_bLogged) {  // 20261031 ZJH 本进程还没记过
        s_bLogged = true;  // 20261031 ZJH 先置位，之后的格子不再记
        QZ_LOGI("ImageView", QStringLiteral("工位格图像引擎：%1").arg(QLatin1String(viewEngineName(engine))));  // 20261031 ZJH 日志里记下当前用的引擎
    }
    if (engine == ViewEngine::Gl) return std::make_unique<GlViewPort>(pParent);  // 20261031 ZJH 选了 OpenGL 引擎就建它的适配器
    return std::make_unique<HalconViewPort>(pParent);  // 20261031 ZJH 其余情况一律用 HALCON 视图
}

}
