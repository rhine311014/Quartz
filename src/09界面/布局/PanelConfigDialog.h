#pragma once
// 20260915 ZJH M8-T3 第三刀（U-01 控件库）：「添加控件」小窗——选种类（数值 / 指示灯 / 按钮 / 单工位画面）、
// 绑到哪个工位、哪个结果键（或哪个动作）、标题。工位与结果键来自组合根喂的目录（PanelCatalog：方案里的工位 +
// 运行画面缓存里见过的检查项来源键）；下拉都可手填——方案还没跑过一轮时缓存是空的，现场照样能把控件先摆上
#include "ScreenLayout.h"

#include <QDialog>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QComboBox;
class QLabel;
class QLineEdit;

namespace quartz::ui {

struct PanelCatalog {
    QStringList                  stations;   // 本机跑的工位
    QHash<QString, QStringList>  sources;    // 工位 → 见过的检查项来源键（「找圆.diameter」…）
};

class PanelConfigDialog : public QDialog {
    Q_OBJECT
public:
    explicit PanelConfigDialog(const PanelCatalog& catalog, QWidget* pParent = nullptr);
    QString     kind() const;     // PanelId::kNumeric / kIndicator / kButton / kView
    QVariantMap config() const;   // 与 BoundWidgets::configure 同一套键：station / source / label / action

private:
    void refreshFields();   // 按种类显隐字段、按工位换来源键列表

    PanelCatalog m_catalog;
    QComboBox*   m_pKind = nullptr;
    QComboBox*   m_pStation = nullptr;
    QComboBox*   m_pSource = nullptr;
    QComboBox*   m_pAction = nullptr;
    QLineEdit*   m_pLabel = nullptr;
    QLabel*      m_pLblStation = nullptr;
    QLabel*      m_pLblSource = nullptr;
    QLabel*      m_pLblAction = nullptr;
};

}
