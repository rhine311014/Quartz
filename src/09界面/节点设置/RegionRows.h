#pragma once
// 20260914 ZJH M1-T6（总体计划「ROI 新形状」的界面侧；学基恩士 K4「区域页」）：节点设置窗口「区域」页的纯逻辑层。
// 从属性表模型的行集合里挑出两样东西：
//   ① **形状下拉**——算子若允许用户选形状，仓库里既定的做法（BlobParams.cpp / GrayParams.cpp）是一个 Enum 参数
//      （如 shape）+ 每种形状一个 Roi 参数，Roi 参数用 strDependKey 指向那个枚举、lstShowWhen 只显示当前形状那一行。
//      本层**不写死键名 "shape"**：凡被某个 Roi 行 strDependKey 指到的 Enum 行就是形状枚举——别的算子用别的键名照样认；
//   ② **当前可见的 Roi 行**——按模型的可见性规则过滤（依赖键的当前值不在 lstShowWhen 里的行不列）。
// 不含任何 QWidget：TestRegionRows.cpp 用手工造的行离屏钉住这两条规则。页面本身（RegionPage）只摆与转发
#include "PropertyModel.h"

#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>

namespace quartz::ui {

// 20260914 ZJH 「区域」页上的一行 ROI：键、标签、形状（rect1/rect2/circle/polygon/ellipse/annulus）、提示、当前值
struct RegionRoiRow {
    QString     strKey;  // 20261031 ZJH 参数键
    QString     strLabel;  // 20261031 ZJH 显示标签
    QString     strShape;  // 20261031 ZJH 区域形状名
    QString     strTip;    // 20261031 ZJH 算子写的提示，可能为空
    QVariantMap roi;       // 20261031 ZJH 当前区域值
};

// 20260914 ZJH 「区域」页要显示的全部内容
struct RegionView {
    QString               strShapeKey;      // 形状枚举参数的键；空 = 这个算子不给选形状（下拉整行隐藏）
    QStringList           lstShapeText;     // 下拉的显示文字（算子给的中文名）
    QVariantList          lstShapeValue;    // 与上面一一对应的存储值（形状名）
    int                   nShapeIndex = -1;  // 当前值在 lstShapeValue 里的下标；-1 = 当前值不在表里（方案手改坏了）
    QVector<RegionRoiRow> vecRois;          // 当前可见的 Roi 行，保持算子声明的顺序
};

// 20260914 ZJH 由属性行集合算出「区域」页内容。fnVisible 由调用方给（正常是 PropertyModel::isVisible），
// 这样本函数不必持有模型、也不必知道可见性规则的细节——规则若变，只变一处
RegionView regionViewOf(const QVector<PropertyRow>& vecRows, const std::function<bool(const PropertyRow&)>& fnVisible);

}
