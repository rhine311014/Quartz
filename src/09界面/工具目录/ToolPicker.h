#pragma once
// 20260914 ZJH M1-T3（学基恩士 K3「按目的选工具」）：选工具的对话框。
// 左栏是**目的**（有没有 / 在哪里 / 多大 / …——新人的词），右栏是这个目的下的工具卡片（名 + 一句人话），
// 顶部一个搜索框，匹配中文名 / 类型名 / 别名 / 目的名。选中一张卡片按确定，返回算子类型名。
//
// 分层与全项目一致：目的表、别名、搜索判据全在 ToolCatalog（纯函数，有用例），本类只摆卡片、报用户选了谁。
// **它不加节点**——把"用户选了 FindCircle"变成"画布上多了一个找圆节点"是 EditorWindow 的事
// （它才知道当前工位、画布中心在哪），本类连 FlowCanvasModel 都不认识。
//
// 为什么不直接在工具箱树上做：树按**类别**分（定位/测量/读码），那是工程师的分法；新人拿着"我要量个直径"
// 这个问题去翻"测量"还是"定位"，两个都像。按目的分是基恩士那类产品让新人不看手册能上手的关键一步，
// 而它与按类别的树并存——工程师照旧拖树，新人点这个对话框
#include <QDialog>
#include <QString>

class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace quartz::ui {

class ToolPicker : public QDialog {
    Q_OBJECT
public:
    explicit ToolPicker(QWidget* pParent = nullptr);

    // 20260914 ZJH 一步到位的入口：弹出、等用户选、把类型名写进 pType。取消返回 false 且不碰 pType
    static bool pick(QWidget* pParent, QString* pType);

    QString selectedType() const { return m_strSelected; }

private:
    void rebuildTools();   // 按当前目的（或当前搜索词）重灌右栏卡片

    QLineEdit*   m_pSearch = nullptr;
    QListWidget* m_pPurposes = nullptr;   // 左栏：九个目的
    QListWidget* m_pTools = nullptr;      // 右栏：卡片
    QString      m_strSelected;
};

}
