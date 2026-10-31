#pragma once
// 20260913 ZJH H1 P3：两个引擎的适配器 + 一个按设置建实例的工厂。
// 两个适配器都是**逐条转发**，不加任何自己的逻辑——加了就意味着两条路径的行为开始分叉，
// 而 P3 的全部意义是"换引擎不换行为"。
#include "ImageViewPort.h"
#include <QMetaObject>   // 20260929 ZJH 工位格读数：QMetaObject::Connection，换回调时断开上一条
#include <QString>
#include <memory>

class QWidget;  // 20261031 ZJH 前置声明：父部件与 widget 的返回类型

namespace quartz::ui {

class HalconView;  // 20261031 ZJH 前置声明：被适配的 HALCON 视图
class GlImageView;  // 20261031 ZJH 前置声明：被适配的 OpenGL 视图

// 20260913 ZJH 引擎选择。存进 QSettings 的是字符串（"halcon" / "gl"），不是枚举序号——
// 序号会在将来插入新引擎时整体错位，而用户的配置文件不会跟着改
enum class ViewEngine { Halcon, Gl };
ViewEngine viewEngineFromName(const QString& strName);      // 认不出的名字一律回落 Halcon
const char* viewEngineName(ViewEngine engine);              // 20261031 ZJH 引擎枚举到设置里存的名字

// 20260913 ZJH HalconView 的适配器。HalconView 本身一行未动
class HalconViewPort : public ImageViewPort {
public:
    explicit HalconViewPort(QWidget* pParent);  // 20261031 ZJH 构造：在父部件下新建一个 HalconView
    ~HalconViewPort() override;                 // 20261031 ZJH 析构：部件归父子树管，这里不删
    QWidget* widget() override;                 // 20261031 ZJH 交回被包着的 HalconView
    void showRecord(const RecordView& view) override;  // 20261031 ZJH 转发：显示一条运行记录
    void clear() override;                      // 20261031 ZJH 转发：清屏
    void setNodeFilter(const QString& strNode) override;  // 20261031 ZJH 转发：只画某个节点的图元
    void setFrozen(bool bFrozen) override;                // 20261031 ZJH 转发：冻结或解冻
    bool frozen() const override;               // 20261031 ZJH 转发：是否冻结
    void fitToWindow() override;                // 20261031 ZJH 转发：适应窗口
    abi::FramePtr currentFrame() const override;          // 20261031 ZJH 转发：当前显示的那一帧
    void setReadoutSink(std::function<void(const QString&)> fnSink) override;   // 20260929 ZJH 转发 HalconView::cursorReadout
    void setPickSink(std::function<void(double, double)> fnSink) override;      // 20261007 ZJH P2-5b 转发 HalconView::pixelClicked（行、列 → 列、行）
    void setPickMarker(bool bShow, double dX, double dY) override;              // 20261007 ZJH P2-5b 转发 HalconView::setPickMarker
    HalconView* view() { return m_pView; }      // 20260913 ZJH 只给还需要 HalconView 独有能力的老路径用
private:
    HalconView* m_pView = nullptr;              // 由父部件持有所有权（Qt 父子树），本类不 delete
    QMetaObject::Connection m_connReadout;      // 20260929 ZJH 当前读数回调的那条连接（换回调时先断开，不叠加）
    QMetaObject::Connection m_connPick;         // 20261007 ZJH P2-5b 当前点选回调的那条连接（同上）
};

// 20260913 ZJH GlImageView 的适配器
class GlViewPort : public ImageViewPort {
public:
    explicit GlViewPort(QWidget* pParent);  // 20261031 ZJH 构造：在父部件下新建一个 GlImageView
    ~GlViewPort() override;                 // 20261031 ZJH 析构：部件归父子树管，这里不删
    QWidget* widget() override;             // 20261031 ZJH 交回被包着的 GlImageView
    void showRecord(const RecordView& view) override;  // 20261031 ZJH 转发：显示一条运行记录
    void clear() override;                  // 20261031 ZJH 转发：清屏
    void setNodeFilter(const QString& strNode) override;  // 20261031 ZJH 转发：只画某个节点的图元
    void setFrozen(bool bFrozen) override;                // 20261031 ZJH 转发：冻结或解冻
    bool frozen() const override;           // 20261031 ZJH 转发：是否冻结
    void fitToWindow() override;            // 20261031 ZJH 转发：适应窗口
    abi::FramePtr currentFrame() const override;          // 20261031 ZJH 转发：当前显示的那一帧
    void setReadoutSink(std::function<void(const QString&)> fnSink) override;   // 20260929 ZJH 转发 GlImageView::cursorReadout
    void setPickSink(std::function<void(double, double)> fnSink) override;      // 20261007 ZJH P2-5b 转发 GlImageView::pixelClicked
    void setPickMarker(bool bShow, double dX, double dY) override;              // 20261007 ZJH P2-5b 转发 GlImageView::setPickMarker
    GlImageView* view() { return m_pView; }     // 20261031 ZJH 只给还要用 GlImageView 独有能力的路径用
private:
    GlImageView* m_pView = nullptr;             // 20261031 ZJH 由父部件持有所有权，本类不删
    QMetaObject::Connection m_connReadout;      // 20260929 ZJH 同 HalconViewPort
    QMetaObject::Connection m_connPick;         // 20261007 ZJH P2-5b 同 HalconViewPort
};

// 20260913 ZJH 按引擎建一个端口，父部件同时是它的 Qt 父对象
std::unique_ptr<ImageViewPort> makeImageViewPort(ViewEngine engine, QWidget* pParent);

}
