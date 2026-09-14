#pragma once
// 20260913 ZJH H1 P3：两个引擎的适配器 + 一个按设置建实例的工厂。
// 两个适配器都是**逐条转发**，不加任何自己的逻辑——加了就意味着两条路径的行为开始分叉，
// 而 P3 的全部意义是"换引擎不换行为"。
#include "ImageViewPort.h"
#include <QString>
#include <memory>

class QWidget;

namespace quartz::ui {

class HalconView;
class GlImageView;

// 20260913 ZJH 引擎选择。存进 QSettings 的是字符串（"halcon" / "gl"），不是枚举序号——
// 序号会在将来插入新引擎时整体错位，而用户的配置文件不会跟着改
enum class ViewEngine { Halcon, Gl };
ViewEngine viewEngineFromName(const QString& strName);      // 认不出的名字一律回落 Halcon
const char* viewEngineName(ViewEngine engine);

// 20260913 ZJH HalconView 的适配器。HalconView 本身一行未动
class HalconViewPort : public ImageViewPort {
public:
    explicit HalconViewPort(QWidget* pParent);
    ~HalconViewPort() override;
    QWidget* widget() override;
    void showRecord(const RecordView& view) override;
    void clear() override;
    void setNodeFilter(const QString& strNode) override;
    void setFrozen(bool bFrozen) override;
    bool frozen() const override;
    void fitToWindow() override;
    abi::FramePtr currentFrame() const override;
    HalconView* view() { return m_pView; }      // 20260913 ZJH 只给还需要 HalconView 独有能力的老路径用
private:
    HalconView* m_pView = nullptr;              // 由父部件持有所有权（Qt 父子树），本类不 delete
};

// 20260913 ZJH GlImageView 的适配器
class GlViewPort : public ImageViewPort {
public:
    explicit GlViewPort(QWidget* pParent);
    ~GlViewPort() override;
    QWidget* widget() override;
    void showRecord(const RecordView& view) override;
    void clear() override;
    void setNodeFilter(const QString& strNode) override;
    void setFrozen(bool bFrozen) override;
    bool frozen() const override;
    void fitToWindow() override;
    abi::FramePtr currentFrame() const override;
    GlImageView* view() { return m_pView; }
private:
    GlImageView* m_pView = nullptr;
};

// 20260913 ZJH 按引擎建一个端口，父部件同时是它的 Qt 父对象
std::unique_ptr<ImageViewPort> makeImageViewPort(ViewEngine engine, QWidget* pParent);

}
