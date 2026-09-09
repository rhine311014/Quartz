#pragma once
// 20260909 ZJH U1-e B（设计 §4.2）：节点设置窗口右栏下半的「模板」浏览窗——把这个节点**已经训练出来**的东西
// 常驻摆出来：参考图 + 训练时圈的 ROI 框 + 模型轮廓 + 负区域边界 + 原点十字 + 掩模（半透明填充）+ 一行摘要。
//
// 用户 2026-09-09 12:02 原话：「制作模板界面增加一个浏览窗显示提取到的模板图片和轮廓掩模，这些都应该放在
// 模板制作界面」。在此之前这些东西只能靠「检视」按钮**临时**叠到中间那张大工作图上看一眼，看完就得退出——
// 于是"我现在这个模板长什么样"与"我正在调的参数"没法同屏对照，改一个参数就要点一次检视。
//
// 20260909 ZJH 只读（硬约束）：本类不接任何 ROI/区域编辑信号，也不写任何文件。要改模板走中间那张工作图上的
// 训练/掩模/负区域链（控制器那一套），本窗格永远只是那条链的**结果显示**。这条分工让它可以在任何时刻被刷新
// （包括控制器正开着区域会话时），不必担心两处抢同一个 drawing object
#include <QString>
#include <QWidget>

class QLabel;

namespace quartz::ui {

class HalconView;
struct TemplateArtifacts;

class TemplatePane : public QWidget {
    Q_OBJECT
public:
    explicit TemplatePane(QWidget* pParent = nullptr);

    // 20260909 ZJH 下面这个同名重载会把基类的无参 show() 藏进阴影里（C++ 名字查找按**名字**截断，不按签名），
    // 以后有人写 pPane->show() 会莫名其妙编不过。显式 using 把基类那个捞回来，两者共存
    using QWidget::show;
    // 20260909 ZJH 摆出一份模板资产：底图 + 叠加 + 掩模 + 信息行。调用方负责保证 art.bValid 为真
    void show(const TemplateArtifacts& art);
    // 20260909 ZJH 没有模板可看：清空画面，信息行写**原因**（loadTemplateArtifacts 的 strError 原样传进来，
    // 与「检视」弹框是同一句话）。不写"暂无"这种没有信息量的占位符——用户要知道的是"为什么没有"
    void showEmpty(const QString& strWhy);

    HalconView* view() const { return m_pView; }   // 20260909 ZJH 一次性界面驱动程序断言用（界面层没有部件级夹具）

private:
    QLabel*     m_pTitle = nullptr;
    HalconView* m_pView  = nullptr;
    QLabel*     m_pInfo  = nullptr;
};

}   // namespace quartz::ui
