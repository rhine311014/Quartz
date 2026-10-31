#pragma once
// 20260914 ZJH M1-T6（学基恩士 K4「区域页」）：节点设置窗口里专门管"看哪里"的那一页。
// 上面一行「形状」下拉（算子允许选形状时才出现），下面每个当前可见的 ROI 一行：标签 / 当前值摘要 / 「在图上编辑」。
//
// 分层与判定页一致：哪个枚举是形状、哪些 Roi 行该显示，全在 RegionRows（纯函数，有用例）；本类不认识 Solution
// 也不认识 ToolRegistry——内容由窗口喂进来（setView），改形状经注入的回调写回，「在图上编辑」只发信号，
// 真正开 drawing object 的是窗口既有的 runAction("roi", key) 那条路（与设定页的「在图上编辑」同一条）。
//
// 与「设定」页的关系：设定页照旧也列 Roi 行（那里是全量参数表）；本页是把"区域"这一件事单独拎出来，
// 让现场不用在几十行参数里找那一行——两处改的是同一个参数，改完互相刷新
#include "RegionRows.h"

#include <QString>
#include <QVariant>
#include <QWidget>
#include <functional>

class QComboBox;  // 20261031 ZJH 前置声明，头文件里只用到指针
class QLabel;     // 20261031 ZJH 前置声明，头文件里只用到指针
class QVBoxLayout;  // 20261031 ZJH 前置声明，头文件里只用到指针

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口的区域页：形状下拉加每个可见 ROI 一行
class RegionPage : public QWidget {
    Q_OBJECT
public:
    // 20260914 ZJH 写回一个参数（改形状用）。返回成不成，失败原因写进 pErr（Solution::setParam 的口径）。由窗口注入
    using SetParamFn = std::function<bool(const QString& strKey, const QVariant& value, QString* pErr)>;

    explicit RegionPage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建形状行、ROI 容器与底部说明

    void setSetParamFn(SetParamFn fn) { m_fnSetParam = std::move(fn); }  // 20261031 ZJH 窗口注入写回参数的回调
    // 20260914 ZJH 全量刷新页面内容。换节点、改形状、ROI 在图编辑完、设定页改了参数——窗口都重新喂一份
    void setView(const RegionView& view);

signals:
    // 20260914 ZJH 用户点了某个 ROI 行的「在图上编辑」。携带参数键；窗口据此走 runAction("roi", key)
    void editRequested(const QString& strKey);
    // 20260914 ZJH 形状写回成功了。携带形状枚举的键；窗口据此刷新设定页、重喂本页、去抖自动运行到此
    void shapeChanged(const QString& strKey);

private:
    void rebuild();                      // 20261031 ZJH 按当前内容重摆整页
    void onShapeActivated(int nIndex);   // 下拉被用户选了一项（activated：只有用户操作才发，程序设值不发）

    QWidget*     m_pShapeRow   = nullptr;   // 「形状」整行（无形状枚举时整行隐藏）
    QComboBox*   m_pShapeCombo = nullptr;   // 20261031 ZJH 形状下拉
    QWidget*     m_pRoiHost    = nullptr;   // ROI 行的容器
    QVBoxLayout* m_pRoiLayout  = nullptr;   // 20261031 ZJH ROI 行容器的布局，重摆时清空再加
    QLabel*      m_pHint       = nullptr;   // 底部一句说明 / 最近一次失败原因
    RegionView   m_view;                    // 20261031 ZJH 当前显示的内容，改形状时按它查键与值
    SetParamFn   m_fnSetParam;              // 20261031 ZJH 写回参数的回调，未注入时只读展示
};

}
