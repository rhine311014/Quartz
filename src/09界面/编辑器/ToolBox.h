#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 2）：流程编辑器左侧工具箱——按 ToolCatalog 分类的可拖拽工具列表 +
// 顶部搜索框。一级项 = 类别（可折叠），二级项 = 工具（类别色圆点图标 + 中文名，Qt::UserRole 存英文类型名，
// 供拖拽负载与画布落点用）。本类只认识 ToolCatalog 这一份静态目录，不认识 FlowCanvasModel/ToolRegistry——
// 往画布拖东西这件事完全由 FlowCanvas::dropEvent 接收 MIME 负载完成，两边只共享
// FlowCanvas::kMimeToolType 这一个字符串常量，不重复定义
#include <QString>
#include <QWidget>

class QLineEdit;

namespace quartz::ui {

// 20260907 ZJH 内部实现细节：QTreeWidget::mimeData()/startDrag() 是 protected virtual，组合（把 QTreeWidget
// 当成员变量）拿不到重写的机会，必须真的派生一个子类才能接管拖拽负载。ToolBox 对外的基类是 QWidget（Task 5
// 的 EditorWindow 按这个基类持有/布局它，"公开接口必须一字不差"），这个子类只在 ToolBox.cpp 内部定义使用，
// 不出现在任何公开头文件里，此处仅前置声明供 m_pTree 成员指针使用
class ToolBoxTree;

class ToolBox : public QWidget {
    Q_OBJECT
public:
    explicit ToolBox(QWidget* pParent = nullptr);

    // 20260907 ZJH Template 类算子（ToolInfo::bHiddenByDefault）缺省不进工具箱——它是给"录制模板"这类内部
    // 流程用的，摆在正常工具箱里容易被误当成一个可以随手拖进流程的普通算子。bShown 为真时连它一起列出来
    void setHiddenTypesShown(bool bShown);

private:
    void rebuildTree();                       // 按 ToolCatalog::all() 分组重建一级/二级项；受 m_bShowHidden 影响
    void applyFilter(const QString& strText);  // 搜索框 textChanged：逐项按中文名过滤，类别项在全部子项隐藏时也隐藏

    QLineEdit*   m_pSearch    = nullptr;
    ToolBoxTree* m_pTree      = nullptr;
    bool         m_bShowHidden = false;
};

}
