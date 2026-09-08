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

    // 20260909 ZJH 工作图 = 预览条当前那一帧的图的**深拷贝**（修复轮 1 / I3：不钉相机池块，可跨帧持有，
    // 契约见 ISetupView.h 与 Frame.h:30-32）；没有帧（还没跑过 / 刚清空）返回一张**未初始化**的 HImage，
    // 与原 EditorWindow::trainCurrentNode 里"pFrame 为空就礼貌拒绝"的判据一致
    HalconCpp::HImage workingImage() const override;

    void beginStaticImage(const HalconCpp::HImage& hoImage) override;
    void endStaticImage() override;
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
    void setRoiButtonsVisible(bool bVisible) override;
    void setFrozen(bool bFrozen) override;
    bool frozen() const override;
    void setFreezeEnabled(bool bEnabled) override;

private:
    PreviewStrip* m_pStrip = nullptr;   // 不持有：预览条由宿主窗口的版面拥有，本适配器只借用
};

}
