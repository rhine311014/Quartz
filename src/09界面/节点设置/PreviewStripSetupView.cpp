#include "PreviewStripSetupView.h"

#include "HalconView.h"
#include "PreviewStrip.h"

namespace quartz::ui {

// 20260909 ZJH ISetupView 的 int 化模式编码必须与 PreviewStrip::RegionBarMode 一一对应。钉在编译期：任何一侧
// 改了枚举顺序/取值，这三行会当场报错，而不是在运行期把「检视」画成「编辑」那种只有肉眼能发现的错
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Hidden)  == SetupRegionBar::Hidden,  "RegionBarMode::Hidden 与 SetupRegionBar::Hidden 必须同值");
// 20261031 ZJH 编辑态编码两侧必须同值
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Edit)    == SetupRegionBar::Edit,    "RegionBarMode::Edit 与 SetupRegionBar::Edit 必须同值");
// 20261031 ZJH 检视态编码两侧必须同值
static_assert(static_cast<int>(PreviewStrip::RegionBarMode::Inspect) == SetupRegionBar::Inspect, "RegionBarMode::Inspect 与 SetupRegionBar::Inspect 必须同值");

// 20261031 ZJH 构造：只记下要转发的预览条，由父对象管生命期
PreviewStripSetupView::PreviewStripSetupView(PreviewStrip* pStrip, QObject* pParent)
    : QObject(pParent), m_pStrip(pStrip) {
    // 20260909 ZJH 不校验 pStrip 非空：宿主传空等于"没有画面可操作"，那是接线错误而不是运行期状态，
    // 下面每个方法自己短路（空指针解引用会当场崩，反倒比静默什么都不做更早暴露问题）
}

// 20261031 ZJH 设静态工作图，传未初始化的图即清除
void PreviewStripSetupView::setWorkingImage(const HalconCpp::HImage& hoImage) {
    // 20260909 ZJH U1-d Task 5：只存句柄，不深拷贝——调用方（节点设置窗口）交过来的那张图本来就是它刚
    // CopyImage() 出来的独立副本（帧来源）或 ReadImage 读出来的新图（文件来源），像素不坐落在相机池块上；
    // 这里再拷一次是纯浪费（大图上是几十毫秒 + 一份内存）。HImage 自己带引用计数，两边各持一个句柄，
    // 窗口那边换图时本适配器手里这份不受影响
    m_hoWork = hoImage;
}

// 20261031 ZJH 取工作图：设过静态图就给它，否则深拷贝预览条当前帧
HalconCpp::HImage PreviewStripSetupView::workingImage() const {
    // 20260909 ZJH U1-d Task 5：设过静态工作图就直接给它。IsInitialized() 是"有没有图"的唯一判据（同
    // HalconView::setEditRegion 里对空 HRegion 的既有处理）；未初始化对象上调它本身不抛，但整段仍包 try/catch，
    // 与本文件下面那条"不让 HALCON 异常穿过 Qt 事件循环"的既有纪律一致
    try {
        if (m_hoWork.IsInitialized()) return m_hoWork;  // 20261031 ZJH 有静态工作图就直接返回它
    } catch (HalconCpp::HException&) {                  // 20261031 ZJH 判断本身抛异常时当作没有工作图
        // 20260909 ZJH 判"有没有图"这一步自己失败：当作没有工作图，落到下面的实时帧那条路，不把异常抛出去
    }
    // 20261102 ZJH 钉图 P2：宿主给了取法（编辑器：这个工位的调机图）就用它——预览条当前帧会跟着记录流 / 图集那张变，调机图不变
    if (m_fnWork) {
        const HalconCpp::HImage hoPinned = m_fnWork();   // 20261102 ZJH 宿主交来的那张
        try {                                            // 20261102 ZJH 判空同上面的纪律包一层
            if (hoPinned.IsInitialized()) return hoPinned;   // 20261102 ZJH 有图就是它
        } catch (HalconCpp::HException&) {               // 20261102 ZJH 判不了：当没有，走老路
        }
    }
    // 20260909 ZJH 帧指针为空（桥的在途上限只带计数不带像素，RecordView.h 注释原文）就返回未初始化的空图，
    // 调用方按 IsInitialized() 判"没有可用的图"。
    // 20260909 ZJH 修复轮 1（I3）：**必须 CopyImage() 深拷贝**，不能把 pFrame->hoImage 原样交出去。
    // Frame::pKeepAlive 注释里的契约写明：相机来源的 hoImage 像素坐落在相机池块上，只在 pKeepAlive 还活着期间有效；
    // 而本方法的返回值是脱离 FramePtr 的裸 HImage（HALCON 的引用计数只管 HImage 自己那份句柄，管不到池块），
    // 调用方一旦跨帧持有——训练链把它一路带到 WriteImage、区域会话/检视更是要当整场会话的底图——池块早已
    // 被相机侧回收，读到的就是别人的内存。深拷贝一张（训练是一次性动作，会话底图也只有一张）代价可接受，
    // 换来的是"这张图的生命期由调用方自己说了算"。
    // 与原 FlowEditController::trainCurrentNode 直接用 `currentFrame()->hoImage` 相比，这是有意的加固而非等价搬运
    const abi::FramePtr pFrame = m_pStrip->view()->currentFrame();
    if (!pFrame) return HalconCpp::HImage();  // 20261031 ZJH 没有帧就返回未初始化的空图
    try {  // 20261031 ZJH 拷贝可能抛异常，下面接住
        return pFrame->hoImage.CopyImage();   // 20261031 ZJH 深拷贝当前帧的图，脱离相机池块
    } catch (HalconCpp::HException&) {        // 20261031 ZJH 拷贝失败按没有图处理
        // 20260909 ZJH 帧里那张图万一是未初始化/异常对象，CopyImage 会抛。返回空图 = "没有可用的图"，
        // 调用方（trainCurrentNode 等）已经有这条分支的人话提示，不让异常穿过 Qt 事件循环
        return HalconCpp::HImage();
    }
}

void PreviewStripSetupView::beginStaticImage(const HalconCpp::HImage& hoImage) { m_pStrip->view()->beginStaticImage(hoImage); }  // 20261031 ZJH 进入静态图模式，交给预览条里的视图
void PreviewStripSetupView::endStaticImage() { m_pStrip->view()->endStaticImage(); }  // 20261031 ZJH 退出静态图模式
void PreviewStripSetupView::pushStaticImage(const HalconCpp::HImage& hoImage) { m_pStrip->view()->pushStaticImage(hoImage); }    // 20261031 ZJH 在宿主底图之上再铺一层静态图
void PreviewStripSetupView::popStaticImage() { m_pStrip->view()->popStaticImage(); }  // 20261031 ZJH 弹回宿主那一层底图
void PreviewStripSetupView::setStaticOverlays(const QVector<abi::OverlayItem>& vec) { m_pStrip->view()->setStaticOverlays(vec); }  // 20261031 ZJH 设静态叠加图形，画在静态底图上
void PreviewStripSetupView::setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) { m_pStrip->view()->setEditRegion(hoRegion, strColor); }  // 20261031 ZJH 铺一块半透明的编辑区域，带颜色名
void PreviewStripSetupView::clearEditRegion() { m_pStrip->view()->clearEditRegion(); }  // 20261031 ZJH 撤掉半透明编辑区域
void PreviewStripSetupView::beginRoiEdit(const QString& strShape, const QVariantMap& roi) { m_pStrip->view()->beginRoiEdit(strShape, roi); }                     // 20261031 ZJH 按形状和初值开始在图上编辑 ROI
void PreviewStripSetupView::endRoiEdit(bool bAccept) { m_pStrip->view()->endRoiEdit(bAccept); }  // 20261031 ZJH 结束 ROI 编辑，真为采纳、假为放弃
bool PreviewStripSetupView::roiEditing() const { return m_pStrip->view()->roiEditing(); }        // 20261031 ZJH 是否正在编辑 ROI

// 20261031 ZJH 设区域编辑条的模式与标题，模式按整数传
void PreviewStripSetupView::setRegionBarMode(int nMode, const QString& strTitle) {
    // 20260909 ZJH int → 枚举的唯一换算口子（上面三条 static_assert 保证两侧同值）
    m_pStrip->setRegionBarMode(static_cast<PreviewStrip::RegionBarMode>(nMode), strTitle);
}
void PreviewStripSetupView::setRegionInfo(const QString& strText) { m_pStrip->setRegionInfo(strText); }  // 20261031 ZJH 区域编辑条上的说明文字
QString PreviewStripSetupView::regionShape() const { return m_pStrip->regionShape(); }                   // 20261031 ZJH 区域编辑条当前选的形状
int     PreviewStripSetupView::regionVertexCount() const { return m_pStrip->regionVertexCount(); }       // 20261031 ZJH 多边形的顶点数
int     PreviewStripSetupView::regionBrushSize() const { return m_pStrip->regionBrushSize(); }           // 20261031 ZJH 自由路径的画笔直径

// 20260909 ZJH 下面四个走 PreviewStrip 自己的接口而不是 view()：冻结与确定/取消按钮的**按钮态**由预览条
// 管着（setFrozen 内部 QSignalBlocker 把视图与按钮一起掰过去），绕过它直接调 HalconView 会让界面在模式上说谎
void PreviewStripSetupView::setRoiButtonsVisible(bool bVisible) { m_pStrip->setRoiButtonsVisible(bVisible); }
void PreviewStripSetupView::setFrozen(bool bFrozen) { m_pStrip->setFrozen(bFrozen); }  // 20261031 ZJH 冻结或解冻画面，按钮态由预览条一起掰
bool PreviewStripSetupView::frozen() const { return m_pStrip->frozen(); }              // 20261031 ZJH 画面此刻是否冻结

}
