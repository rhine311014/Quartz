#include "PreviewStripSetupView.h"

#include "HalconView.h"
#include "PreviewStrip.h"

namespace quartz::ui {

// 20260909 ZJH ISetupView 的 int 化模式编码必须与 PreviewStrip::RegionBarMode 一一对应。钉在编译期：任何一侧
// 改了枚举顺序/取值，这三行会当场报错，而不是在运行期把「检视」画成「编辑」那种只有肉眼能发现的错
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Hidden)  == SetupRegionBar::Hidden,  "RegionBarMode::Hidden 与 SetupRegionBar::Hidden 必须同值");
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Edit)    == SetupRegionBar::Edit,    "RegionBarMode::Edit 与 SetupRegionBar::Edit 必须同值");
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Inspect) == SetupRegionBar::Inspect, "RegionBarMode::Inspect 与 SetupRegionBar::Inspect 必须同值");

PreviewStripSetupView::PreviewStripSetupView(PreviewStrip* pStrip, QObject* pParent)
    : QObject(pParent), m_pStrip(pStrip) {
    // 20260909 ZJH 不校验 pStrip 非空：宿主传空等于"没有画面可操作"，那是接线错误而不是运行期状态，
    // 下面每个方法自己短路（空指针解引用会当场崩，反倒比静默什么都不做更早暴露问题）
}

HalconCpp::HImage PreviewStripSetupView::workingImage() const {
    // 20260909 ZJH 与原 EditorWindow::trainCurrentNode 的 `m_pPreview->view()->currentFrame()` 逐点等价：
    // 帧指针为空（桥的在途上限只带计数不带像素，RecordView.h 注释原文）就返回未初始化的空图，
    // 调用方按 IsInitialized() 判"没有可用的图"
    const abi::FramePtr pFrame = m_pStrip->view()->currentFrame();
    return pFrame ? pFrame->hoImage : HalconCpp::HImage();
}

void PreviewStripSetupView::beginStaticImage(const HalconCpp::HImage& hoImage) { m_pStrip->view()->beginStaticImage(hoImage); }
void PreviewStripSetupView::endStaticImage() { m_pStrip->view()->endStaticImage(); }
void PreviewStripSetupView::setStaticOverlays(const QVector<abi::OverlayItem>& vec) { m_pStrip->view()->setStaticOverlays(vec); }
void PreviewStripSetupView::setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) { m_pStrip->view()->setEditRegion(hoRegion, strColor); }
void PreviewStripSetupView::clearEditRegion() { m_pStrip->view()->clearEditRegion(); }
void PreviewStripSetupView::beginRoiEdit(const QString& strShape, const QVariantMap& roi) { m_pStrip->view()->beginRoiEdit(strShape, roi); }
void PreviewStripSetupView::endRoiEdit(bool bAccept) { m_pStrip->view()->endRoiEdit(bAccept); }
bool PreviewStripSetupView::roiEditing() const { return m_pStrip->view()->roiEditing(); }

void PreviewStripSetupView::setRegionBarMode(int nMode, const QString& strTitle) {
    // 20260909 ZJH int → 枚举的唯一换算口子（上面三条 static_assert 保证两侧同值）
    m_pStrip->setRegionBarMode(static_cast<PreviewStrip::RegionBarMode>(nMode), strTitle);
}
void PreviewStripSetupView::setRegionInfo(const QString& strText) { m_pStrip->setRegionInfo(strText); }
QString PreviewStripSetupView::regionShape() const { return m_pStrip->regionShape(); }
int     PreviewStripSetupView::regionVertexCount() const { return m_pStrip->regionVertexCount(); }

// 20260909 ZJH 下面四个走 PreviewStrip 自己的接口而不是 view()：冻结与确定/取消按钮的**按钮态**由预览条
// 管着（setFrozen 内部 QSignalBlocker 把视图与按钮一起掰过去），绕过它直接调 HalconView 会让界面在模式上说谎
void PreviewStripSetupView::setRoiButtonsVisible(bool bVisible) { m_pStrip->setRoiButtonsVisible(bVisible); }
void PreviewStripSetupView::setFrozen(bool bFrozen) { m_pStrip->setFrozen(bFrozen); }
bool PreviewStripSetupView::frozen() const { return m_pStrip->frozen(); }
void PreviewStripSetupView::setFreezeEnabled(bool bEnabled) { m_pStrip->setFreezeEnabled(bEnabled); }

}
