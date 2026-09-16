// 20260914 ZJH M1-T6：「区域」页纯逻辑——形状枚举的识别与可见 Roi 行的过滤（见 RegionRows.h 头注）
#include "RegionRows.h"

namespace quartz::ui {

RegionView regionViewOf(const QVector<PropertyRow>& vecRows, const std::function<bool(const PropertyRow&)>& fnVisible) {
    RegionView view;
    // 20260914 ZJH 第一遍：找形状枚举。判据是「被某个 Roi 行的 strDependKey 指到的 Enum 行」——取第一个 Roi 行
    // 指到的那个；不按键名猜，segMode 之类与形状无关的枚举不会被误认
    QString strDependOfRoi;
    for (const PropertyRow& row : vecRows) {
        if (row.type != abi::ParamType::Roi || row.strDependKey.isEmpty()) continue;
        strDependOfRoi = row.strDependKey;
        break;
    }
    if (!strDependOfRoi.isEmpty()) {
        for (const PropertyRow& row : vecRows) {
            if (row.strKey != strDependOfRoi || row.type != abi::ParamType::Enum) continue;
            view.strShapeKey = row.strKey;
            view.lstShapeText = row.lstEnumText;
            view.lstShapeValue = row.lstEnumValue;
            // 20260914 ZJH 当前值在表里的位置：按 QVariant 相等比（形状名都是字符串，方案里读回来也是字符串）。
            // 不在表里就 -1，页面据此把下拉留空而不是默默选第一项——那会让用户以为方案里存的就是第一项
            for (int i = 0; i < row.lstEnumValue.size(); ++i) {
                if (row.lstEnumValue[i] == row.varValue) { view.nShapeIndex = i; break; }
            }
            break;
        }
    }
    // 20260914 ZJH 第二遍：可见的 Roi 行，保持声明顺序
    for (const PropertyRow& row : vecRows) {
        if (row.type != abi::ParamType::Roi) continue;
        if (fnVisible && !fnVisible(row)) continue;   // 依赖键的当前值不在 lstShowWhen 里：这一行现在不该显示
        RegionRoiRow r;
        r.strKey = row.strKey;
        r.strLabel = row.strLabel;
        r.strShape = row.strRoiShape;
        r.strTip = row.strTip;
        r.roi = row.varValue.toMap();
        view.vecRois.push_back(r);
    }
    return view;   // 形状下拉（可能为空）+ 可见 Roi 行
}

}
