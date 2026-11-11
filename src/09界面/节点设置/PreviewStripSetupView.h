#pragma once
// 20260909 ZJH U1-d Task 4（设计 §5.2）：ISetupView 在**编辑器**里的实现——一层薄适配器，把接口调用转给
// PreviewStrip 与它内部那个 HalconView，自己不带任何状态。为什么要它而不是让控制器直接认识 PreviewStrip：
// 控制器要被 Task 5 的独立节点设置窗口（画面不是预览条）与单元测试（不能构造部件）复用，画面这一侧必须可换。
//
// 20260909 ZJH 继承 QObject 只为了拿 Qt 的父子对象生命期管理（宿主 new 一个、挂在窗口下，随窗口一起析构），
// 本类没有信号槽，故不写 Q_OBJECT。基类顺序 QObject 在前是 Qt 的既有约定
#include "ISetupView.h"
#include <QObject>
#include <functional>   // 20261102 ZJH 钉图 P2：宿主注入的工作图取法

namespace quartz::ui {

class PreviewStrip;  // 20261031 ZJH 前置声明，头文件里只用到指针

// 20261031 ZJH ISetupView 的界面实现：把调用转给预览条与它里面的图像视图
class PreviewStripSetupView : public QObject, public ISetupView {
public:
    explicit PreviewStripSetupView(PreviewStrip* pStrip, QObject* pParent = nullptr);  // 20261031 ZJH 构造：记下要转发的预览条，父对象管生命期

    // 20260909 ZJH U1-d Task 5：静态工作图模式。节点设置窗口的画面不是"实时帧流"——它有一张**自己的**工作图
    // （打开时由调用方给的那一帧深拷贝、或「换图…」读的文件图、或本地试跑回填的算子实际看到的图），
    // 预览条内部那个 HalconView 的 currentFrame() 在那个窗口里始终是空的（从没喂过 RecordView）。
    // 设了工作图之后 workingImage() 直接返回它，不再走 currentFrame() 那条深拷贝路径；传一张**未初始化**的
    // HImage 即清除（回到原行为，编辑器一侧从不调本方法，行为一个字不变）。
    // 值语义存一份而不是存引用/指针：调用方给的那张图它自己也许马上就换掉了，本适配器要能独立持有
    void setWorkingImage(const HalconCpp::HImage& hoImage);
    // 20261102 ZJH 钉图 P2（P1 留下的：训练存参考图取的是预览条当前帧，产线在跑时会跟着记录流变）：工作图的取法，宿主注入——
    // 编辑器给「这个工位的调机图（按图像源转灰度）」，让「建模的图 = 试跑的图 = 眼前的图」。次序：静态工作图（20261102 ZJH 节点设置窗口给的）→ 这个取法 →
    // 预览条当前帧（老路：取法交回未初始化的图时，比如相机来源还没出过图）。取法交回的图不在相机池块上（调机图是读盘的或深拷贝过的）
    void setWorkingImageFn(std::function<HalconCpp::HImage()> fn) { m_fnWork = std::move(fn); }
    // 20261111 ZJH 仅测试用：只问宿主交来的取法（不退回预览条当前帧）——没给取法或它交空都是未初始化的空图
    HalconCpp::HImage hostWorkingImageForTest() const { return m_fnWork ? m_fnWork() : HalconCpp::HImage(); }

    // 20260909 ZJH 工作图 = 预览条当前那一帧的图的**深拷贝**（修复轮 1 / I3：不钉相机池块，可跨帧持有，
    // 契约见 ISetupView.h 与 Frame::pKeepAlive 的注释）；没有帧（还没跑过 / 刚清空）返回一张**未初始化**的 HImage，
    // 与原 FlowEditController::trainCurrentNode 里"pFrame 为空就礼貌拒绝"的判据一致。
    // 20260909 ZJH U1-d Task 5：setWorkingImage 设过图时**优先返回它**（那张图本就是脱离 FramePtr 的裸 HImage，
    // 不钉相机池块，满足 ISetupView 的跨帧持有契约，不必再拷一次）
    HalconCpp::HImage workingImage() const override;

    void beginStaticImage(const HalconCpp::HImage& hoImage) override;  // 20261031 ZJH 进入静态图模式，以这张图为底
    void endStaticImage() override;  // 20261031 ZJH 退出静态图模式
    void pushStaticImage(const HalconCpp::HImage& hoImage) override;   // 20261031 ZJH 在宿主底图之上再铺一层
    void popStaticImage() override;  // 20261031 ZJH 弹回宿主那一层
    void setStaticOverlays(const QVector<abi::OverlayItem>& vec) override;  // 20261031 ZJH 设静态叠加图形
    void setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) override;  // 20261031 ZJH 铺半透明的编辑区域
    void clearEditRegion() override;  // 20261031 ZJH 撤掉编辑区域
    void beginRoiEdit(const QString& strShape, const QVariantMap& roi) override;               // 20261031 ZJH 开始在图上编辑 ROI
    void endRoiEdit(bool bAccept) override;  // 20261031 ZJH 结束 ROI 编辑，参数说采纳还是放弃
    bool roiEditing() const override;        // 20261031 ZJH 是否正在编辑 ROI
    void setRegionBarMode(int nMode, const QString& strTitle) override;                        // 20261031 ZJH 设区域编辑条的模式与标题
    void setRegionInfo(const QString& strText) override;  // 20261031 ZJH 设区域编辑条的说明文字
    QString regionShape() const override;                 // 20261031 ZJH 区域编辑条当前形状
    int     regionVertexCount() const override;           // 20261031 ZJH 多边形顶点数
    int     regionBrushSize() const override;             // 20261031 ZJH 自由路径画笔直径
    void setRoiButtonsVisible(bool bVisible) override;    // 20261031 ZJH 显示或隐藏确定与取消按钮
    void setFrozen(bool bFrozen) override;                // 20261031 ZJH 冻结或解冻画面
    bool frozen() const override;       // 20261031 ZJH 画面是否冻结

private:
    PreviewStrip* m_pStrip = nullptr;   // 不持有：预览条由宿主窗口的版面拥有，本适配器只借用
    // 20260909 ZJH U1-d Task 5：静态工作图。未初始化 = 没有工作图，workingImage() 退回 currentFrame() 那条路
    // （编辑器一侧永远是这个状态）。HImage 是 HALCON 引用计数的句柄，存值成员即可，不必再包一层指针
    HalconCpp::HImage m_hoWork;
    std::function<HalconCpp::HImage()> m_fnWork;   // 20261102 ZJH 钉图 P2：宿主给的工作图取法（空 = 没接，走老路）
};

}
