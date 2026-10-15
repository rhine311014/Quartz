#pragma once
// 20260914 ZJH 用户 09-14 要求的「界面编辑」对话框：现场自己拖面板、改大小、勾显隐。
//
// 分层与全项目一致：**所有判据都在 ScreenLayout 那个纯逻辑层**（有 11 条用例），本类只做三件事——
// 把格子画出来、把鼠标动作翻译成"想摆到第几列第几行"、把结果交给 ScreenLayout 裁决。
// 于是"拖到这里合不合法"这件事不必靠看截图验，而本类里再没有值得出错的判断。
//
// 交互：拖块体 = 移动；拖右下角那个小三角 = 改大小。落点吸到格子（ScreenLayout::snapToCell）。
// 被拒的拖拽**弹回原位**并在底部说明原因——比"尽量摆一个差不多的位置"可预测得多。
#include "LayoutSet.h"   // 20260915 ZJH M8-T3：两套画面
#include "PanelConfigDialog.h"   // 20260915 ZJH M8-T3 第三刀：添加控件（PanelCatalog）
#include "ScreenLayout.h"

#include <QDialog>
#include <QPoint>
#include <QString>

class QComboBox;   // 20260915 ZJH M8-T3：正在编辑哪一套画面
class QLabel;
class QListWidget;
class QPushButton;

namespace quartz::ui {

// 20260914 ZJH 画格子与块的那块画布。单独成类而不是全塞进对话框：它要重写 paintEvent 与三个鼠标事件，
// 混在对话框里会让对话框的按钮布局与画布的坐标换算纠缠在一起
class LayoutCanvas : public QWidget {
    Q_OBJECT
public:
    explicit LayoutCanvas(QWidget* pParent = nullptr);

    void setLayout(const ScreenLayout& layout);
    const ScreenLayout& layout() const { return m_layout; }

signals:
    // 20260914 ZJH 布局变了（拖完一次、且被 ScreenLayout 接受）。对话框据此刷新右边的显隐勾选列表
    void layoutChanged();
    // 20260914 ZJH 一次拖拽被拒，带上原因。对话框摆到底部——用户得知道自己撞上了谁
    void placementRejected(const QString& strWhy);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

private:
    // 20260914 ZJH 一格在屏幕上是多少像素。画布尺寸随对话框缩放，所以每次画/每次算都现取，不缓存
    double cellW() const;
    double cellH() const;
    QRectF rectOf(const PanelPlacement& p) const;
    // 20260914 ZJH 鼠标点在哪块面板上（从后往前找：后画的在上层，点击也该先命中它）
    const PanelPlacement* panelAt(const QPoint& pt) const;
    // 20260914 ZJH 是不是点在右下角那个改大小的小三角上
    bool onResizeHandle(const PanelPlacement& p, const QPoint& pt) const;

    ScreenLayout m_layout;
    QString m_strDragId;      // 正在拖的那块；空 = 没在拖
    bool    m_bResizing = false;
    QPoint  m_ptGrabOffset;   // 按下点相对块左上角的偏移（移动时保持手感：块不会跳到鼠标下）
};

class LayoutEditor : public QDialog {
    Q_OBJECT
public:
    // 20260914 ZJH 收当前布局、返回改过的。**不自己存盘**：存哪儿（全局设置 / 跟方案走）是调用方的事，
    // 本类不认识 AppSettings 也不认识 Solution
    // 20260915 ZJH M8-T3：收两套画面、返回改过的两套。initial 是一打开先编辑哪一套（组合根按当前登录的角色给：
    // 工程师打开编辑器多半是想改自己看的那屏）。顶部下拉可随时切到另一套，切换时当前画布先存回去
    LayoutEditor(const LayoutSet& current, Screen initial, QWidget* pParent = nullptr);
    LayoutSet result() const;
    // 20260915 ZJH M8-T3 第三刀：「添加控件」用的目录（工位、见过的结果键）。组合根在打开编辑器前喂；不喂也能用，下拉手填
    void setCatalog(const PanelCatalog& catalog) { m_catalog = catalog; }
    // 20261011 ZJH Q3-T3：「恢复出厂布局」按方案类型取那一套（有装配工位 = 装配出厂，否则检测出厂）。组合根在打开编辑器前喂；不喂 = 检测出厂
    void setAssemblyDefault(bool bAssembly) { m_bAssemblyDefault = bAssembly; }

private:
    void rebuildPanelList();
    void storeCanvas();            // 20260915 ZJH 画布上的那份存回 m_set[m_screen]
    void switchScreen(Screen s);   // 20260915 ZJH 存回当前 → 换画布 → 刷列表

    LayoutSet     m_set;
    Screen        m_screen = Screen::Operator;
    QComboBox*    m_pScreen = nullptr;
    PanelCatalog  m_catalog;
    QPushButton*  m_pBtnRemove = nullptr;   // 20260915 ZJH 只对控件实例可用
    bool          m_bAssemblyDefault = false;   // 20261011 ZJH Q3-T3：恢复出厂取装配出厂（方案有装配工位）

    LayoutCanvas* m_pCanvas = nullptr;
    QListWidget*  m_pList = nullptr;    // 显隐勾选
    QLabel*       m_pHint = nullptr;    // 被拒原因
};

}
