#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 4）：流程编辑器中列下半的预览条——第二个 HalconView（与运行画面那个
// 是各自独立的实例，互不影响）+ 确定/取消（ROI 编辑期才现身）+ 冻结 + 当前节点的检查项摘要。本类拥有并
// 直接管理自己的 HalconView 子部件（view() 只是把指针借给 FlowEditController 做 ROI 编辑与训练取当前帧用），
// 不认识 Solution/FlowCanvasModel——摘要行只从 RecordView::pDisplay 里已经打包好的 CheckItem 取，不反查内核
#include "RecordView.h"
#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;
class QComboBox;
class QSpinBox;

namespace quartz::ui {

class HalconView;

class PreviewStrip : public QWidget {
    Q_OBJECT
public:
    explicit PreviewStrip(QWidget* pParent = nullptr);

    // 20260907 ZJH SM Task 7：区域编辑条的三态——Hidden 缺省不占高度；Edit 供 Task 8 的掩模/负区域编辑会话
    // 全部控件现身；Inspect 供 Task 9「检视」模式只看标题+信息、按钮收敛成一个「关闭」
    enum class RegionBarMode { Hidden, Edit, Inspect };

    HalconView* view();   // 供 FlowEditController 做 ROI 编辑（beginRoiEdit/endRoiEdit/roiEditing）与训练（currentFrame）

    // 20260907 ZJH 顺序要求（简报原文）：内部先 setNodeFilter(strNode) 再 showRecord(v)——HalconView::showRecord
    // 画叠加时按"当前过滤条件"取舍图元，过滤条件必须先于这一帧画面到达，顺序反了会看见上一个节点的过滤结果。
    // 顶部标题「预览 · <节点>」与底部检查项摘要同步跟着这次调用刷新
    void showRecord(const RecordView& v, const QString& strNode);
    void setRoiButtonsVisible(bool bVisible);   // 确定/取消：只在 ROI 编辑期可见，缺省隐藏
    void setFrozen(bool bFrozen);               // 20260916 ZJH 「冻结」按钮已删（用户指令）：只转发到 view，供 ROI 编辑期与本地试跑结果态用
    bool frozen() const;
    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：冻结键的可用性。为什么需要这个方法——本类的冻结键是
    // 也拦不住它换帧；而 FlowEditController 在 ROI 编辑期必须堵死这个入口，否则用户能在 ROI 手柄底下把底图换成
    // 下一帧，画好的框落在另一张图上。原先 FlowEditController 靠 findChildren + isCheckable 从外面摸这个按钮，
    // 那是绕过公开接口的脆弱做法（本类内部一改结构就静默失效），改成正式方法

    // 20260907 ZJH SM Task 7：区域编辑条对外接口，Task 8/9 消费。setRegionBarMode 切三态并按模式收放控件与
    // 「取消/关闭」文案；setRegionInfo 只改右侧信息文本；regionShape/regionVertexCount 读当前形状选择与顶点数
    void setRegionBarMode(RegionBarMode mode, const QString& strTitle);
    void setRegionInfo(const QString& strText);
    QString regionShape() const;          // "rect1" / "rect2" / "circle" / "polygon"
    int     regionVertexCount() const;    // polygon 的顶点数：4 / 6 / 8 / 12
    // 20260921 ZJH 自由路径的**画笔直径**（px，缺省 30）。用户 09-21：「像画笔一样直接画，
    // 可以调整画笔大小，默认 30PX」。对标创科掩模编辑组里那个「画笔大小」
    int     regionBrushSize() const;

signals:
    void roiAccept();               // 「确定」按钮：直接转发，不自己调 endRoiEdit——由 FlowEditController 统一收尾（同 S1-b）
    void roiCancel();               // 「取消」按钮：同上

    // 20260907 ZJH SM Task 7：区域编辑条六个动作按钮的转发信号，Task 8 的编辑会话据此驱动 Halcon 交互式绘制
    void regionNewShape();   // 「新图形」：开始画一个新的候选图形
    void regionAdd();        // 「加入」：把当前候选图形并入区域
    // 20260919 ZJH 用户 09-19 点名看创科：创科的屏蔽编辑有「恢复」笔、奥普特有「擦除屏蔽」。
    // 与「加入」同一套节拍——先「新图形」画一个，再点这颗而不是「加入」
    void regionErase();      // 「擦除」：把当前候选图形从区域里减掉
    void regionUndo();       // 「撤销」：撤销上一次加入/擦除
    // 20260919 ZJH 「还原」：丢掉这一轮画的所有笔，保留盘上原有的那份（创科「恢复」/奥普特「还原」）。
    // 与「清空」是两件事：清空连盘上那份一起清
    void regionRestore();
    void regionClear();      // 「清空」：清空已加入的全部图形（含盘上原有那份）
    void regionFinish();     // 「完成」：结束编辑会话并提交
    void regionCancel();     // 「取消」（Edit）/「关闭」（Inspect）：结束编辑会话不提交

private:
    void refreshTitle();   // 按 m_strNode 刷新顶部「预览 · <节点>」标签；节点名为空时只显示「预览」

    QLabel*      m_pTitle     = nullptr;
    QPushButton* m_pBtnAccept = nullptr;
    QPushButton* m_pBtnCancel = nullptr;
    HalconView*  m_pView      = nullptr;
    QLabel*      m_pReadout   = nullptr;   // 20260925 ZJH B1：顶行右侧常驻的像素读数（HalconView::cursorReadout）
    QLabel*      m_pSummary   = nullptr;   // 「名 实测 判定 · 名 实测 判定 · …」，该节点无检查项时显示「—」
    QString      m_strNode;                // 最近一次 showRecord 的节点名，供 refreshTitle 复用

    QWidget*     m_pRegionBar    = nullptr;   // 20260907 ZJH 区域编辑条：掩模/负区域会话与检视共用，缺省隐藏
    QLabel*      m_pRegionTitle  = nullptr;
    QComboBox*   m_pShapeBox     = nullptr;
    QSpinBox*    m_pVertexBox    = nullptr;   // 只在 polygon 时可见（裁定 R6）
    QSpinBox*    m_pBrushBox  = nullptr;   // 20260921 ZJH 自由路径的画笔直径
    QPushButton* m_pBtnNewShape  = nullptr;
    QPushButton* m_pBtnAdd       = nullptr;
    QPushButton* m_pBtnErase     = nullptr;   // 20260919 ZJH 擦除一笔
    QPushButton* m_pBtnUndo      = nullptr;
    QPushButton* m_pBtnRestore   = nullptr;   // 20260919 ZJH 还原成刚进来的样子
    QPushButton* m_pBtnClear     = nullptr;
    QPushButton* m_pBtnFinish    = nullptr;
    QPushButton* m_pBtnRegionCancel = nullptr;   // Edit 模式文案「取消」，Inspect 模式「关闭」
    QLabel*      m_pRegionInfo   = nullptr;
};

}
