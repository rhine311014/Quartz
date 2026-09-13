#pragma once
// 20260913 ZJH H1 P3：工位格图像视图的**窄接口**。运行画面对格内视图只用到七件事，这里就只有七件。
//
// 为什么要这一层：两个引擎（HalconView 与 GlImageView）要能互换，但 HalconView 是经过多轮终审的既有类，
// 让它去继承一个新接口会改动它的类头与全部实现——收益全无、风险全在。改用**适配器**：接口是纯抽象类
// （不是 QObject，没有信号槽），两个适配器各自持有对应部件的裸指针并逐条转发。HalconView 一行不动。
//
// 为什么只有七件：`grep -o "\->[a-zA-Z]*(" RunWindow.cpp StationGrid.cpp` 数出来的就这些——
// setNodeFilter / clear / showRecord / frozen / setFrozen / fitToWindow / currentFrame。
// 接口窄到只覆盖真实用量，换引擎才不会漏掉某条路径的行为差异；ROI 在图编辑、区域会话、模板检视
// 这些**只有 HalconView 有**的能力一概不进接口，节点设置窗口照旧直接用 HalconView（设计 §6 P3 明文）。
#include "Frame.h"
#include <QString>

class QWidget;

namespace quartz::ui {

struct RecordView;

class ImageViewPort {
public:
    virtual ~ImageViewPort() = default;

    // 20260913 ZJH 装进布局用的那个部件。返回裸指针不转移所有权：部件的父子关系由适配器构造时定好
    virtual QWidget* widget() = 0;

    virtual void showRecord(const RecordView& view) = 0;   // 节流器每 100 ms 一条
    virtual void clear() = 0;                               // 切到没出过记录的工位时清屏（终审 C2）
    virtual void setNodeFilter(const QString& strNode) = 0; // 空串 = 画全部节点的图元
    virtual void setFrozen(bool bFrozen) = 0;               // 单帧步进
    virtual bool frozen() const = 0;
    virtual void fitToWindow() = 0;
    virtual abi::FramePtr currentFrame() const = 0;         // 「抓当前帧」与设置窗口取工作图用
};

}
