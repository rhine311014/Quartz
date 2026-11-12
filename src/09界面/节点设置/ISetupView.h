#pragma once
// 20260909 ZJH U1-d Task 4（设计 §5.2）：节点设置控制器要用到的**视图能力**接口。
//
// 为什么要这一层：训练链 / 掩模-负区域会话 / 检视 / ROI 在图编辑这四条链原本长在 FlowEditController 里，直接调
// PreviewStrip 与它内部的 HalconView。Task 5 的独立节点设置窗口要复用同一套逻辑，但它的画面不是编辑器的预览条（20261111 ZJH S5：窗口已撤，接口留给编辑器与单元测试）；
// 单元测试更是连一个 QWidget 都不能构造（测试进程只有 QCoreApplication）。把"控制器对画面提的要求"收成一个
// 纯虚接口，编辑器给它一个 PreviewStrip 的薄适配器（PreviewStripSetupView），测试给它一个假视图，控制器
// 本身一行部件代码都没有。
//
// 20260909 ZJH 接口只出现"控制器真的会调"的那些方法，不做成 PreviewStrip 的完整镜像——多一个没人调的虚函数，
// 就多一处将来实现方必须跟着写却没人验证的空壳。
#include "Overlay.h"   // 20260909 ZJH abi::OverlayItem：检视模式把 ROI/轮廓/原点拼成静态叠加交给视图
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20260909 ZJH 区域编辑条三态的 int 编码。为什么不直接用 PreviewStrip::RegionBarMode——那会把界面部件的头文件
// 拖进控制器与单元测试（测试进程不能碰部件）。数值与 PreviewStrip::RegionBarMode 的枚举值逐一对应，
// PreviewStripSetupView.cpp 里有 static_assert 钉住两者，改歪一边会编译期报错而不是运行期悄悄画错模式
namespace SetupRegionBar {
// 20261031 ZJH 区域编辑条的三种模式
enum Mode {
    Hidden  = 0,   // 缺省：区域编辑条不占高度
    Edit    = 1,   // 掩模/负区域编辑会话：形状下拉 + 新图形/加入/撤销/清空/完成/取消
    Inspect = 2    // 检视：只看标题与信息，按钮收敛成一个「关闭」
};
}

// 20261031 ZJH 控制器对画面的全部要求：编辑器给预览条适配器，测试给假视图
class ISetupView {
public:
    virtual ~ISetupView() = default;  // 20261031 ZJH 虚析构：经接口指针删除时也能走到实现类的析构

    // 20260909 ZJH 当前工作图（训练参考图的来源）。编辑器的适配器给预览条当前那一帧的图，设置窗口给它自己
    // 那张静态工作图；两边都可能没有图，此时返回一张**未初始化**的 HImage（调用方用 IsInitialized() 判）。
    // 20260909 ZJH 修复轮 1（I3）——**实现方必须遵守的契约**：返回的图不钉相机池块，可以跨帧持有。
    // 理由见 src/01视觉内核/abi/Frame.h 里 Frame::pKeepAlive 的注释：相机来源的 Frame::hoImage 像素坐落在相机池块上，只在该帧的
    // pKeepAlive 还活着期间有效；而本方法返回的是脱离 FramePtr 的裸 HImage，调用方（训练写文件、区域会话/
    // 检视的整场底图）必然会持有它超过那一帧的寿命。所以实现方若拿的是相机帧，**必须 CopyImage() 深拷贝**
    // 再返回（见 PreviewStripSetupView::workingImage）；返回值而不是指针也是这个意思——调用方拿到的这张图，
    // 生命期由它自己说了算
    virtual HalconCpp::HImage workingImage() const = 0;

    // ---- 静态底图会话（区域编辑与检视共用）----
    virtual void beginStaticImage(const HalconCpp::HImage& hoImage) = 0;   // 底图换成固定的一张，忽略新帧
    virtual void endStaticImage() = 0;                                     // 恢复最近一帧（内部一并清静态叠加与编辑区域）
    // 20260921 ZJH 区域会话专用的那一对：会话是**嵌在宿主已经铺好的工作图之上**的一层，
    // 结束时要弹回宿主那张，而不是退出静态模式回实况帧（后者在节点设置窗里就是一片黑，
    // 因为那里工位根本没在跑、实况帧是空的——用户 09-21 撞的就是它）
    virtual void pushStaticImage(const HalconCpp::HImage& hoImage) = 0;    // 在宿主底图之上再铺一层
    virtual void popStaticImage() = 0;                                     // 弹回宿主那一层
    virtual void setStaticOverlays(const QVector<abi::OverlayItem>& vec) = 0;  // 20261031 ZJH 静态叠加：检视时把 ROI、轮廓、原点一并画在底图上

    // ---- 半透明编辑区域（掩模/负区域的累计区域、检视里的只读掩模）----
    virtual void setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) = 0;
    virtual void clearEditRegion() = 0;  // 20261031 ZJH 撤掉半透明编辑区域

    // ---- 图上交互式绘制（HALCON drawing object）----
    virtual void beginRoiEdit(const QString& strShape, const QVariantMap& roi) = 0;
    virtual void endRoiEdit(bool bAccept) = 0;  // 20261031 ZJH 结束图上绘制：真 = 确认落值，假 = 取消
    virtual bool roiEditing() const = 0;        // 20261031 ZJH 此刻是否正在图上绘制 ROI

    // ---- 区域编辑条 ----
    virtual void setRegionBarMode(int nMode, const QString& strTitle) = 0;   // nMode 取 SetupRegionBar::Mode
    virtual void setRegionInfo(const QString& strText) = 0;                  // 20261031 ZJH 区域编辑条上的说明文字
    virtual QString regionShape() const = 0;         // "rect1" / "rect2" / "circle" / "polygon"
    virtual int     regionVertexCount() const = 0;   // polygon 的顶点数
    virtual int     regionBrushSize() const = 0;     // 20260921 ZJH 自由路径的画笔直径（px，缺省 30）

    // ---- ROI 编辑期的画面收放 ----
    virtual void setRoiButtonsVisible(bool bVisible) = 0;   // 确定/取消
    virtual void setFrozen(bool bFrozen) = 0;               // 20261031 ZJH 冻结或解冻画面，冻住时不再换新帧
    virtual bool frozen() const = 0;                        // 20261031 ZJH 画面此刻是否冻结
};

}
