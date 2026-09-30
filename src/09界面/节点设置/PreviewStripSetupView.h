#pragma once
// 20260909 ZJH U1-d Task 4（设计 §5.2）：ISetupView 在**编辑器**里的实现——一层薄适配器，把接口调用转给
// PreviewStrip 与它内部那个 HalconView，自己不带任何状态。为什么要它而不是让控制器直接认识 PreviewStrip：
// 控制器要被 Task 5 的独立节点设置窗口（画面不是预览条）与单元测试（不能构造部件）复用，画面这一侧必须可换。
//
// 20260909 ZJH 继承 QObject 只为了拿 Qt 的父子对象生命期管理（宿主 new 一个、挂在窗口下，随窗口一起析构），
// 本类没有信号槽，故不写 Q_OBJECT。基类顺序 QObject 在前是 Qt 的既有约定
#include "ISetupView.h"
#include <QObject>

namespace quartz::ui {

class PreviewStrip;

class PreviewStripSetupView : public QObject, public ISetupView {
public:
    explicit PreviewStripSetupView(PreviewStrip* pStrip, QObject* pParent = nullptr);

    // 20260909 ZJH U1-d Task 5：静态工作图模式。节点设置窗口的画面不是"实时帧流"——它有一张**自己的**工作图
    // （打开时由调用方给的那一帧深拷贝、或「换图…」读的文件图、或本地试跑回填的算子实际看到的图），
    // 预览条内部那个 HalconView 的 currentFrame() 在那个窗口里始终是空的（从没喂过 RecordView）。
    // 设了工作图之后 workingImage() 直接返回它，不再走 currentFrame() 那条深拷贝路径；传一张**未初始化**的
    // HImage 即清除（回到原行为，编辑器一侧从不调本方法，行为一个字不变）。
    // 值语义存一份而不是存引用/指针：调用方给的那张图它自己也许马上就换掉了，本适配器要能独立持有
    void setWorkingImage(const HalconCpp::HImage& hoImage);

    // 20260909 ZJH 工作图 = 预览条当前那一帧的图的**深拷贝**（修复轮 1 / I3：不钉相机池块，可跨帧持有，
    // 契约见 ISetupView.h 与 Frame::pKeepAlive 的注释）；没有帧（还没跑过 / 刚清空）返回一张**未初始化**的 HImage，
    // 与原 FlowEditController::trainCurrentNode 里"pFrame 为空就礼貌拒绝"的判据一致。
    // 20260909 ZJH U1-d Task 5：setWorkingImage 设过图时**优先返回它**（那张图本就是脱离 FramePtr 的裸 HImage，
    // 不钉相机池块，满足 ISetupView 的跨帧持有契约，不必再拷一次）
    HalconCpp::HImage workingImage() const override;

    void beginStaticImage(const HalconCpp::HImage& hoImage) override;
    void endStaticImage() override;
    void pushStaticImage(const HalconCpp::HImage& hoImage) override;
    void popStaticImage() override;
    void setStaticOverlays(const QVector<abi::OverlayItem>& vec) override;
    void setEditRegion(const HalconCpp::HRegion& hoRegion, const QString& strColor) override;
    void clearEditRegion() override;
    void beginRoiEdit(const QString& strShape, const QVariantMap& roi) override;
    void endRoiEdit(bool bAccept) override;
    bool roiEditing() const override;
    void setRegionBarMode(int nMode, const QString& strTitle) override;
    void setRegionInfo(const QString& strText) override;
    QString regionShape() const override;
    int     regionVertexCount() const override;
    int     regionBrushSize() const override;
    void setRoiButtonsVisible(bool bVisible) override;
    void setFrozen(bool bFrozen) override;
    bool frozen() const override;

private:
    PreviewStrip* m_pStrip = nullptr;   // 不持有：预览条由宿主窗口的版面拥有，本适配器只借用
    // 20260909 ZJH U1-d Task 5：静态工作图。未初始化 = 没有工作图，workingImage() 退回 currentFrame() 那条路
    // （编辑器一侧永远是这个状态）。HImage 是 HALCON 引用计数的句柄，存值成员即可，不必再包一层指针
    HalconCpp::HImage m_hoWork;
};

}
