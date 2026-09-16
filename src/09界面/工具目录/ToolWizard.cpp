// 20260916 ZJH M8-T5：见 ToolWizard.h 头注
#include "ToolWizard.h"

namespace quartz::ui {

QStringList wizardChain(ToolPurpose p) {
    // 20260916 ZJH 总体计划给的样板是「有无 = 图像源 → 位置修正 → 像素统计 → 判定」；像素统计这台机器上叫斑点（Blob）
    switch (p) {
    case ToolPurpose::Presence:  return {QStringLiteral("ImageSource"), QStringLiteral("Fixture"), QStringLiteral("Blob"), QStringLiteral("Judge")};
    case ToolPurpose::Position:  return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Fixture"), QStringLiteral("Judge")};
    case ToolPurpose::Dimension: return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Fixture"), QStringLiteral("Caliper"), QStringLiteral("Judge")};
    case ToolPurpose::Defect:    return {QStringLiteral("ImageSource"), QStringLiteral("Fixture"), QStringLiteral("Blob"), QStringLiteral("Judge")};
    case ToolPurpose::Code:      return {QStringLiteral("ImageSource"), QStringLiteral("DataCode"), QStringLiteral("Judge")};
    case ToolPurpose::Text:      return {QStringLiteral("ImageSource"), QStringLiteral("Ocr"), QStringLiteral("Judge")};
    case ToolPurpose::Color:     return {QStringLiteral("ImageSource"), QStringLiteral("Fixture"), QStringLiteral("Gray"), QStringLiteral("Judge")};
    case ToolPurpose::Logic:     // 逻辑与输出没有"一条链"可言：它们是接在别的链后面的，向导不替用户决定
    case ToolPurpose::Output:
    case ToolPurpose::Count:     break;
    }
    return {};
}

QStringList wizardChainAvailable(ToolPurpose p, const QStringList& lstInstalled) {
    QStringList lst;
    for (const QString& strType : wizardChain(p)) if (lstInstalled.contains(strType)) lst << strType;
    return lst.size() >= 2 ? lst : QStringList();
}

QString wizardChainText(const QStringList& lstTypes) {
    QStringList lstNames;
    for (const QString& strType : lstTypes) lstNames << ToolCatalog::info(strType).strDisplay;
    return lstNames.join(QStringLiteral(" → "));
}

}
