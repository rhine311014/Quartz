#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R1 / R13）：生产态中央区的自由摆放。
//
// 运行视图的控件按设计矩形逐个 setGeometry（映射规则 uiMapRect：横竖各按各的比例铺满中央区），按先后 raise 定 Z 顺序；
// 中央区改尺寸时（事件过滤器收 Resize）整批重算。**不进网格布局**：子部件的最小尺寸不再经布局一层层往上顶窗口——
// 「无边框全屏窗口被撑出屏幕」那一整类故障在生产态没有了（记忆 qt-fullscreen-window-outgrows-screen）。
// 部件仍是中央区（宿主）的孩子、不换父（内建面板里有原生 HALCON 窗口）。本类只认部件与设计矩形，不认识视图 / 文档。
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QVector>

class QWidget;  // 20261031 ZJH 前置声明：宿主与被摆部件只用指针

namespace quartz::ui {

// 20261031 ZJH 自由摆放器：按设计矩形比例摆部件，宿主改尺寸时重算
class FreePlacer : public QObject {
    Q_OBJECT
public:
    // 20261019 ZJH 一个要摆的部件：设计矩形（相对工作区左上角，设计像素）
    struct Item {
        QPointer<QWidget> pWidget;   // 20261019 ZJH 部件（QPointer：实例控件 deleteLater 之后自动变空，重算时跳过）
        QRect             rcDesign;  // 20261019 ZJH 设计矩形
    };

    // 20261019 ZJH pHost = 中央区；本类以它为父、在它上面装事件过滤器
    explicit FreePlacer(QWidget* pHost);

    // 20261019 ZJH 按先后摆上（setGeometry + show + raise：后面的在上）。上一次摆着、这次不在名单里的不管——调用方先藏好
    void place(const QVector<Item>& vecItems, const QSize& szDesign);
    // 20261019 ZJH 不再管（调机态：网格布局接手；部件由调用方藏 / 摆）
    void clear();

    const QVector<Item>& items() const { return m_vecItems; }   // 20261019 ZJH 此刻管着的（用例核几何用）
    QSize designSize() const { return m_szDesign; }   // 20261019 ZJH 这批部件所在视图的工作区尺寸

protected:
    bool eventFilter(QObject* pObj, QEvent* pEvent) override;   // 20261019 ZJH 宿主改尺寸 → 重算

private:
    void relayout();   // 20261019 ZJH 按宿主此刻的尺寸重设每个部件的几何（不动显隐与先后）

    QPointer<QWidget> m_pHost;      // 20261019 ZJH 中央区
    QVector<Item>     m_vecItems;   // 20261019 ZJH 管着的部件（先后 = Z 顺序）
    QSize             m_szDesign;   // 20261019 ZJH 这批部件所在视图的工作区尺寸
};

}
