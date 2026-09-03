#pragma once
#include "PropertyModel.h"
#include <QMap>
#include <QString>
#include <QVariantMap>
#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QLabel;

namespace quartz::ui {

// 20260904 ZJH 属性抽屉（设计 §6.1 的 B2 布局）：右侧悬浮，盖在图像上，点图像空白处收起。
// 只认 PropertyModel 的行，不认识任何具体算子；编辑完成（回车/失焦/选中变化）才提交，提交结果回显钳制后的值。
// 生命周期：持 Solution& 与 ToolRegistry& 的引用，两者都活得比窗口久（main.cpp 的声明顺序保证）
class PropertyDrawer : public QWidget {
    Q_OBJECT
public:
    PropertyDrawer(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    void showNode(const QString& strStation, const QString& strNode);   // 空节点名 = 清空
    void refresh();                                                      // 重新读方案里的值（训练后、外部改参后）
    QString station() const { return m_model.station(); }
    QString node() const { return m_model.node(); }

signals:
    // 20260904 ZJH 用户点了 Roi 行的「在图上编辑」：MainWindow 转给 HalconView 挂 drawing object
    void roiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    // 20260904 ZJH 用户点了 Button 类型参数（形状匹配的「训练」）：MainWindow 执行训练链
    void buttonPressed(const QString& strKey);
    // 20260904 ZJH 一个键提交成功：MainWindow 用它更新状态栏的脏标记
    void paramCommitted(const QString& strKey);

public slots:
    // 20260904 ZJH ROI 编辑确定后由 MainWindow 调回来：把新 ROI 提交进方案（与手改数值同一条通路）
    void applyRoi(const QString& strKey, const QVariantMap& roi);

private:
    void rebuild();                                    // 按行模型重建整棵树
    QWidget* makeEditor(const PropertyRow& row);       // 按 ParamType 造编辑器
    void commitFromEditor(const QString& strKey, const QVariant& value);
    void showCorrections(const QStringList& lstFixes, const QString& strErr);

    vision::Solution&            m_solution;
    const vision::ToolRegistry&  m_registry;
    PropertyModel                m_model;
    QTreeWidget*                 m_pTree = nullptr;
    QLabel*                      m_pTitle = nullptr;   // 20260904 ZJH 顶部标题「<工位> / <节点>」：简报 Step 1 给的字段表里没列（只在 Step 2 要点 1 的文字里提到要有这个标题），rebuild() 要能动态改它的文字，没有成员指针够不着；补一个私有成员指针，属简报头文件的缺口而非本任务的偏离（对齐 Task 2 简报 Ruling 7 同类缺口的处理方式）
    QLabel*                      m_pHint = nullptr;     // 20260904 ZJH 底部提示条：显示修正回显或拒绝原因
    QMap<QString, QWidget*>      m_mapEditors;          // 键 → 编辑器，refresh 时按值回写
};

}
