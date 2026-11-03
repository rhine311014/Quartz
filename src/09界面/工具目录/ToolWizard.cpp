// 20260916 ZJH M8-T5：见 ToolWizard.h 头注
#include "ToolWizard.h"

namespace quartz::ui {

// 20261031 ZJH 目的到节点链骨架的静态表，可能含本机没装的算子
QStringList wizardChain(ToolPurpose p) {
    // 20260916 ZJH 总体计划给的样板是「有无 = 图像源 → 位置修正 → 像素统计 → 判定」；像素统计这台机器上叫斑点（Blob）
    // 20261103 ZJH 用户 11-03「位置修正整个删掉」：定位一律用轮廓匹配（它自己发基准，后面的工具直接跟它走），骨架里的位置修正全换成 / 去掉
    switch (p) {
    // 20261031 ZJH 有没有：图像源、轮廓匹配、斑点、判定（20261103 ZJH 原第二格是位置修正）
    case ToolPurpose::Presence:  return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Blob"), QStringLiteral("Judge")};
    // 20261031 ZJH 在哪里：图像源、轮廓匹配、判定（20261103 ZJH 去掉匹配后面那个位置修正）
    case ToolPurpose::Position:  return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Judge")};
    // 20261031 ZJH 多大：图像源、轮廓匹配、卡尺、判定（20261103 ZJH 同上）
    case ToolPurpose::Dimension: return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Caliper"), QStringLiteral("Judge")};
    // 20261031 ZJH 缺陷：图像源、轮廓匹配、斑点、判定（20261103 ZJH 原第二格是位置修正）
    case ToolPurpose::Defect:    return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Blob"), QStringLiteral("Judge")};
    // 20261031 ZJH 读码：图像源、二维码、判定
    case ToolPurpose::Code:      return {QStringLiteral("ImageSource"), QStringLiteral("DataCode"), QStringLiteral("Judge")};
    // 20261031 ZJH 读字：图像源、字符识别、判定
    case ToolPurpose::Text:      return {QStringLiteral("ImageSource"), QStringLiteral("Ocr"), QStringLiteral("Judge")};
    // 20261031 ZJH 颜色：图像源、轮廓匹配、灰度、判定（20261103 ZJH 原第二格是位置修正）
    case ToolPurpose::Color:     return {QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Gray"), QStringLiteral("Judge")};
    case ToolPurpose::Logic:     // 逻辑与输出没有"一条链"可言：它们是接在别的链后面的，向导不替用户决定
    case ToolPurpose::Output:    // 20261031 ZJH 输出同样没有骨架
    case ToolPurpose::Count:     break;  // 20261031 ZJH 计数哨兵不是真目的
    }
    return {};                   // 20261031 ZJH 没有骨架时返回空表
}

// 20261031 ZJH 只留本机装了的算子，不到两个就不算骨架
QStringList wizardChainAvailable(ToolPurpose p, const QStringList& lstInstalled) {
    QStringList lst;  // 20261031 ZJH 过滤后的类型名序列
    for (const QString& strType : wizardChain(p)) if (lstInstalled.contains(strType)) lst << strType;  // 20261031 ZJH 按骨架顺序只收装了的
    return lst.size() >= 2 ? lst : QStringList();  // 20261031 ZJH 少于两个返回空，调用方据此报凑不齐、不搭骨架
}

// 20261031 ZJH 类型名序列转成箭头连起来的中文名，给界面显示
QString wizardChainText(const QStringList& lstTypes) {
    QStringList lstNames;  // 20261031 ZJH 每个类型的中文名
    for (const QString& strType : lstTypes) lstNames << ToolCatalog::info(strType).strDisplay;  // 20261031 ZJH 按目录查显示名
    return lstNames.join(QStringLiteral(" → "));  // 20261031 ZJH 用箭头连成一行
}

}
