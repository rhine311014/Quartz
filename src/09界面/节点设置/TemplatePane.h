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
#include "Overlay.h"   // 20260919 ZJH abi::OverlayItem：逐层轮廓按值存在本类里

#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前向声明：标题、信息行与层次标签
class QSlider;  // 20261031 ZJH 前向声明：金字塔层次滑块
class QWidget;  // 20261031 ZJH 前向声明：滑块那一行的容器

namespace quartz::ui {

class HalconView;  // 20261031 ZJH 前向声明：画参考图与叠加的 HALCON 视图
struct TemplateArtifacts;  // 20261031 ZJH 前向声明：一个节点的模板资产快照

// 20261031 ZJH 节点设置窗口右栏下半的「模板」浏览窗：只读地常驻显示已训练出的模板
class TemplatePane : public QWidget {
    Q_OBJECT
public:
    explicit TemplatePane(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：标题、视图、信息行、层次滑块一行

    // 20260909 ZJH 下面这个同名重载会把基类的无参 show() 藏进阴影里（C++ 名字查找按**名字**截断，不按签名），
    // 以后有人写 pPane->show() 会莫名其妙编不过。显式 using 把基类那个捞回来，两者共存
    using QWidget::show;
    // 20260909 ZJH 摆出一份模板资产：底图 + 叠加 + 掩模 + 信息行。调用方负责保证 art.bValid 为真
    void show(const TemplateArtifacts& art);
    // 20260909 ZJH 没有模板可看：清空画面，信息行写**原因**（loadTemplateArtifacts 的 strError 原样传进来，
    // 与「检视」弹框是同一句话）。不写"暂无"这种没有信息量的占位符——用户要知道的是"为什么没有"
    void showEmpty(const QString& strWhy);
    // 20260919 ZJH 用户 09-19 点名看创科：创科的模板设置对话框底部有一条**金字塔层次滑块**，
    // 拖它就能看模型在每一层长什么样。09-17 现场那个坑（自动层数在 20 MP 点阵图上只建 2 层，
    // 用户以为建了 5 层）当时只能靠临时脚本诊断，现在是界面里能拖的东西。
    // 传空表 = 读不到逐层轮廓（没模型/正在重训/版本不符），整条滑块连同标签一起藏掉——
    // 少一个诊断工具而已，不该为此在窗格上留一行报错
    void setLevelContours(const QVector<QVector<abi::OverlayItem>>& vecByLevel);

    HalconView* view() const { return m_pView; }   // 20260909 ZJH 一次性界面驱动程序断言用（界面层没有部件级夹具）

private:
    QLabel*     m_pTitle = nullptr;                // 20261031 ZJH 标题「模板」
    HalconView* m_pView  = nullptr;                // 20261031 ZJH 画参考图、叠加与掩模的视图
    QLabel*     m_pInfo  = nullptr;                // 20261031 ZJH 信息行：训练摘要或没有模板的原因
    // 20260919 ZJH 逐层轮廓与滑块。m_vecLevels[0] 是第 1 层（最细），下标 i 对应第 i+1 层
    QVector<QVector<abi::OverlayItem>> m_vecLevels;
    QVector<abi::OverlayItem>          m_vecFullOverlays;   // 滑块回到「全部」时要还原的那一份
    QWidget*    m_pLevelRow = nullptr;                      // 20261031 ZJH 层次滑块那一行（缺省隐藏）
    QSlider*    m_pLevelSlider = nullptr;                   // 20261031 ZJH 金字塔层次滑块，0 = 全部
    QLabel*     m_pLevelLabel = nullptr;                    // 20261031 ZJH 滑块左边的说明：全部 / 第几层几点
    void applyLevel(int nValue);   // 滑块值 → 画哪一份叠加
};

}   // namespace quartz::ui
