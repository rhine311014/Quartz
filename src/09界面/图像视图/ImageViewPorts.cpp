// 20260913 ZJH H1 P3：两个引擎的适配器实现。逐条转发，不加逻辑。
#include "ImageViewPorts.h"
#include "GlImageView.h"
#include "HalconView.h"
#include "Logger.h"
#include <QWidget>

namespace quartz::ui {

ViewEngine viewEngineFromName(const QString& strName) {
    // 20260913 ZJH 认不出一律回落 Halcon：配置文件被手改坏、或从新版本回退到老版本时，
    // 宁可用那条久经验证的路径，也不要因为一个拼错的字符串开不出图
    return (strName.compare(QStringLiteral("gl"), Qt::CaseInsensitive) == 0) ? ViewEngine::Gl : ViewEngine::Halcon;
}

const char* viewEngineName(ViewEngine engine) {
    return engine == ViewEngine::Gl ? "gl" : "halcon";
}

// ---------------- HalconView ----------------

HalconViewPort::HalconViewPort(QWidget* pParent) : m_pView(new HalconView(pParent)) {}
HalconViewPort::~HalconViewPort() = default;   // 20260913 ZJH 部件归 Qt 父子树管，这里不 delete
QWidget* HalconViewPort::widget() { return m_pView; }
void HalconViewPort::showRecord(const RecordView& view) { m_pView->showRecord(view); }
void HalconViewPort::clear() { m_pView->clear(); }
void HalconViewPort::setNodeFilter(const QString& strNode) { m_pView->setNodeFilter(strNode); }
void HalconViewPort::setFrozen(bool bFrozen) { m_pView->setFrozen(bFrozen); }
bool HalconViewPort::frozen() const { return m_pView->frozen(); }
void HalconViewPort::fitToWindow() { m_pView->fitToWindow(); }
abi::FramePtr HalconViewPort::currentFrame() const { return m_pView->currentFrame(); }
void HalconViewPort::setReadoutSink(std::function<void(const QString&)> fnSink) {
    QObject::disconnect(m_connReadout);   // 20260929 ZJH 换回调：先断开上一条（再调一次是替换，不是叠加）
    // 20260929 ZJH 上下文对象用视图本身：视图一死连接自动断，回调不会在视图析构之后被调。
    // 连上之后 HalconView 才开始在换帧时重读（它自己判 isSignalConnected），没接读数的老用法零开销
    if (fnSink) m_connReadout = QObject::connect(m_pView, &HalconView::cursorReadout, m_pView, std::move(fnSink));
}

void HalconViewPort::setPickSink(std::function<void(double, double)> fnSink) {
    QObject::disconnect(m_connPick);   // 20261007 ZJH P2-5b 换回调：先断开上一条（替换不叠加）
    // 20261007 ZJH HalconView 报（行、列），点选回调要（列、行）——在这里转置；上下文用视图本身（视图一死连接自动断）
    if (fnSink) {
        m_connPick = QObject::connect(m_pView, &HalconView::pixelClicked, m_pView, [fn = std::move(fnSink)](double dRow, double dCol) { fn(dCol, dRow); });
    }
}

void HalconViewPort::setPickMarker(bool bShow, double dX, double dY) { m_pView->setPickMarker(bShow, dY, dX); }   // 20261007 ZJH P2-5b 视图按（行、列）存

// ---------------- GlImageView ----------------

GlViewPort::GlViewPort(QWidget* pParent) : m_pView(new GlImageView(pParent)) {}
GlViewPort::~GlViewPort() = default;
QWidget* GlViewPort::widget() { return m_pView; }
void GlViewPort::showRecord(const RecordView& view) { m_pView->showRecord(view); }
void GlViewPort::clear() { m_pView->clear(); }
void GlViewPort::setNodeFilter(const QString& strNode) { m_pView->setNodeFilter(strNode); }
void GlViewPort::setFrozen(bool bFrozen) { m_pView->setFrozen(bFrozen); }
bool GlViewPort::frozen() const { return m_pView->frozen(); }
void GlViewPort::fitToWindow() { m_pView->fitToWindow(); }
abi::FramePtr GlViewPort::currentFrame() const { return m_pView->currentFrame(); }
void GlViewPort::setReadoutSink(std::function<void(const QString&)> fnSink) {
    QObject::disconnect(m_connReadout);   // 20260929 ZJH 同 HalconViewPort：替换不叠加
    if (fnSink) m_connReadout = QObject::connect(m_pView, &GlImageView::cursorReadout, m_pView, std::move(fnSink));
}

void GlViewPort::setPickSink(std::function<void(double, double)> fnSink) {
    QObject::disconnect(m_connPick);   // 20261007 ZJH P2-5b 同 HalconViewPort：替换不叠加
    if (fnSink) {
        m_connPick = QObject::connect(m_pView, &GlImageView::pixelClicked, m_pView, [fn = std::move(fnSink)](double dRow, double dCol) { fn(dCol, dRow); });
    }
}

void GlViewPort::setPickMarker(bool bShow, double dX, double dY) { m_pView->setPickMarker(bShow, dY, dX); }   // 20261007 ZJH P2-5b 视图按（行、列）存

std::unique_ptr<ImageViewPort> makeImageViewPort(ViewEngine engine, QWidget* pParent) {
    // 20260913 ZJH 每个进程记一条「现在用的是哪个引擎」。工位格有 1–9 个，用静态标志只记第一次——
    // 现场排查"图不对/卡"时第一个要确认的就是这件事，而从界面上看不出来；日志里有这一行，
    // 远程看日志就能判断该不该让对方把 view/engine 改回 halcon 再试
    static bool s_bLogged = false;
    if (!s_bLogged) {
        s_bLogged = true;
        QZ_LOGI("ImageView", QStringLiteral("工位格图像引擎：%1").arg(QLatin1String(viewEngineName(engine))));
    }
    if (engine == ViewEngine::Gl) return std::make_unique<GlViewPort>(pParent);
    return std::make_unique<HalconViewPort>(pParent);
}

}
