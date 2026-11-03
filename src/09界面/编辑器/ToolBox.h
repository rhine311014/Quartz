#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 2）：流程编辑器左侧工具箱——按 ToolCatalog 分类的可拖拽工具列表 +
// 顶部搜索框。一级项 = 类别（可折叠），二级项 = 工具（类别色圆点图标 + 中文名，Qt::UserRole 存英文类型名，
// 供拖拽负载与画布落点用）。本类只认识 ToolCatalog 这一份静态目录，不认识 FlowCanvasModel/ToolRegistry——
// 往画布拖东西这件事完全由 FlowCanvas::dropEvent 接收 MIME 负载完成，两边只共享
// FlowCanvas::kMimeToolType 这一个字符串常量，不重复定义
// 20261028 ZJH P3-z（设计 §2，原型 A）订正：类别色从工具行的圆点挪到类别行——一级项挂「类别色方块 + 白色类别图标」，二级项只有中文名
#include "ToolCatalog.h"   // 20261103 ZJH S1b：focusCategories 的参数类型（ToolCategory）

#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLineEdit;         // 20261031 ZJH 前置声明：搜索框
class QPushButton;       // 20261103 ZJH S1b 前置声明：标题条右侧「添加工具…」
class QTreeWidgetItem;   // 20261011 ZJH Q2b-T4：activateItem 的形参

namespace quartz::ui {

// 20260907 ZJH 内部实现细节：QTreeWidget::mimeData()/startDrag() 是 protected virtual，组合（把 QTreeWidget
// 当成员变量）拿不到重写的机会，必须真的派生一个子类才能接管拖拽负载。ToolBox 对外的基类是 QWidget（Task 5
// 的 FlowEditController 按这个基类持有/布局它，"公开接口必须一字不差"），这个子类只在 ToolBox.cpp 内部定义使用，
// 不出现在任何公开头文件里，此处仅前置声明供 m_pTree 成员指针使用
class ToolBoxTree;
class RegionHeader;   // 20261028 ZJH P3-i：区块标题条

// 20260907 ZJH 终审 m：本类**故意**不订阅 Theme::changed。树里唯一按主题取色的东西是二级项的类别圆点
// （dotIcon(ToolCatalog::categoryColor(...))），而 Theme.cpp 两套令牌表里的六个 colorNode*
// 令牌写的是同一批字面量——深浅切换时圆点颜色根本不变，订阅了也是白重建一次树，还会顺带把用户
// 展开/折叠的类别状态与搜索框的过滤结果一并打回原形。**哪天把两套 colorNode* 改成不同值，本类必须补上
// Theme::changed 订阅并在槽里 rebuildTree()**，否则工具箱会一直停在切换前那套配色上（同 RailBar/FlowCanvas
// 已有的 repaintTheme() 做法）
// 20261028 ZJH P3-z 订正：圆点已换成类别行的彩底方块图标（themedTileIcon），图标引擎在**画的那一刻**按当前令牌取类别色——
// 两套 colorNode* 哪天改成不同值也跟得上，仍然不必订阅 Theme::changed、不必重建树
class ToolBox : public QWidget {
    Q_OBJECT
public:
    explicit ToolBox(QWidget* pParent = nullptr);  // 20261031 ZJH 建标题条、搜索框与工具树，并按目录填好树

    // 20260907 ZJH Template 类算子（ToolInfo::bHiddenByDefault）缺省不进工具箱——它是给"录制模板"这类内部
    // 流程用的，摆在正常工具箱里容易被误当成一个可以随手拖进流程的普通算子。bShown 为真时连它一起列出来
    void setHiddenTypesShown(bool bShown);
    // 20261011 ZJH Q2b-T4 用例：按类型名找到工具项并「双击」它（与用户双击同一条路）；树里没有返回假
    bool activateTool(const QString& strType);
    RegionHeader* regionHeader() const { return m_pHeader; }   // 20261028 ZJH P3-i：顶上的「工具库」标题条（用例看）
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1「添加工具…：挪到工具库标题栏」）：标题条右侧「添加工具…」露不露。
    // 缺省藏（独立编辑器与装配排法照旧用编辑器顶栏那颗）；检测工位调机态由运行画面打开，同时藏掉顶栏那颗
    void setAddToolShown(bool bShown);
    QPushButton* addToolButton() const { return m_pBtnAddTool; }   // 20261103 ZJH 用例：标题条上的「添加工具…」
    // 20261103 ZJH S1b：步骤条点「定位 / 测量」而流程里还没有这类工具——清掉搜索词、只展开这几类（别的收起）、滚到第一类并选中它、搜索框拿焦点
    void focusCategories(const QVector<ToolCategory>& vecCategories);
    QStringList expandedCategories() const;   // 20261103 ZJH 用例：此刻展开着的类别名（树上的顺序）

signals:
    // 20261011 ZJH Q2b-T4（MERLIC 工具库）：双击 / 回车 / 空格一个工具 = 把它加进流程（编辑器插到选中工具下方，没选中插到最后）
    void toolActivated(const QString& strType, const QString& strDisplay);
    void addToolClicked();   // 20261103 ZJH S1b：点了标题条上的「添加工具…」（编辑器接到与原顶栏那颗同一条路：按目的选工具框）

private:
    void activateItem(QTreeWidgetItem* pItem);   // 20261011 ZJH 工具项 → toolActivated（类别项不发）
    void rebuildTree();                       // 按 ToolCatalog::all() 分组重建一级/二级项；受 m_bShowHidden 影响
    void applyFilter(const QString& strText);  // 搜索框 textChanged：逐项按中文名过滤，类别项在全部子项隐藏时也隐藏

    RegionHeader* m_pHeader   = nullptr;   // 20261028 ZJH P3-i：「工具库」区块标题条
    QPushButton* m_pBtnAddTool = nullptr;  // 20261103 ZJH S1b：标题条右侧「添加工具…」（缺省藏）
    QLineEdit*   m_pSearch    = nullptr;   // 20261031 ZJH 顶部搜索框
    ToolBoxTree* m_pTree      = nullptr;   // 20261031 ZJH 工具树（自定义子类，负责拖出）
    bool         m_bShowHidden = false;    // 20261031 ZJH 是否连缺省隐藏的工具也列出
};

}
