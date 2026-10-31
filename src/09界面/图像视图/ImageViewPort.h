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
// 20260929 ZJH 工位格读数：加第八件 setReadoutSink——运行画面要在格子状态条上显示像素读数（用户 09-29 选「补上运行画面的读数」），
// 两个引擎都已有读数能力（HalconView::cursorReadout / GlImageView::cursorReadout，同一写法），缺的只是一条接到格子上的路
#include "Frame.h"
#include <QString>
#include <functional>

class QWidget;  // 20261031 ZJH 前置声明：widget 的返回类型

namespace quartz::ui {

struct RecordView;  // 20261031 ZJH 前置声明：一条运行记录的显示视图

// 20261031 ZJH 工位格图像视图的窄接口，两个引擎各有一个适配器实现
class ImageViewPort {
public:
    virtual ~ImageViewPort() = default;  // 20261031 ZJH 经基类指针删除时调到派生类析构

    // 20260913 ZJH 装进布局用的那个部件。返回裸指针不转移所有权：部件的父子关系由适配器构造时定好
    virtual QWidget* widget() = 0;

    virtual void showRecord(const RecordView& view) = 0;   // 节流器每 100 ms 一条
    virtual void clear() = 0;                               // 切到没出过记录的工位时清屏（终审 C2）
    virtual void setNodeFilter(const QString& strNode) = 0;  // 空串 = 画全部节点的图元
    virtual void setFrozen(bool bFrozen) = 0;               // 单帧步进
    virtual bool frozen() const = 0;                        // 20261031 ZJH 当前是否冻结在单帧上
    virtual void fitToWindow() = 0;  // 20261031 ZJH 缩放到整幅图正好装进控件
    virtual abi::FramePtr currentFrame() const = 0;         // 「抓当前帧」与设置窗口取工作图用
    // 20260929 ZJH 工位格读数：设收「整句读数文字」的回调。鼠标在图上报「底图 W×H · x 列 y 行 · 灰度 v」（原图真值），
    // 离开控件 / 落在图外只报尺寸，无图为空串——两个引擎同一写法（pixelReadoutText）。HalconView 转发它现成的 cursorReadout
    //（约 30 Hz 限速 + 尾沿补发 + 换帧重读），GlImageView 转发同名信号（去重 + 换帧重读）。再调一次**换掉**上一个回调，不叠加。
    // 回调在界面线程被调；它若引用别的部件，得自己防那个部件先死——Qt 子部件按创建先后销毁，工位格状态条比视图先死，
    // StationTile 用 QPointer 守
    virtual void setReadoutSink(std::function<void(const QString&)> fnSink) = 0;
    // 20261007 ZJH P2-5b 第九、十件：BV 对位「就地手动选点」（S-HSK-12，用户 09-30「主界面就地做、不弹窗」）。
    // setPickSink：左键在图上点一下（拖动不算）就回调一次，参数 = 画面那一帧的原图像素（x 列、y 行）；nullptr = 关。再调一次换掉上一个，不叠加。
    // setPickMarker：在图上标出点过的位置（十字 + 小圈，画在叠加之上）；bShow 假 = 去掉。两个引擎同一写法
    virtual void setPickSink(std::function<void(double dX, double dY)> fnSink) = 0;
    virtual void setPickMarker(bool bShow, double dX, double dY) = 0;  // 20261031 ZJH 在原图像素坐标处标出或去掉点选标记
};

}
