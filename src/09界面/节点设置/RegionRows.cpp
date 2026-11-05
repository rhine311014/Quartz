// 20260914 ZJH M1-T6：「区域」页纯逻辑——形状枚举的识别与可见 Roi 行的过滤（见 RegionRows.h 头注）
#include "RegionRows.h"

namespace quartz::ui {

// 20261031 ZJH 由属性行集合算出区域页内容：先认形状枚举，再挑可见的 ROI 行
RegionView regionViewOf(const QVector<PropertyRow>& vecRows, const std::function<bool(const PropertyRow&)>& fnVisible) {
    RegionView view;  // 20261031 ZJH 结果，缺省没有形状下拉也没有 ROI 行
    // 20260914 ZJH 第一遍：找形状枚举。判据是「被某个 Roi 行的 strDependKey 指到的 Enum 行」——取第一个 Roi 行
    // 指到的那个；不按键名猜，segMode 之类与形状无关的枚举不会被误认
    QString strDependOfRoi;
    for (const PropertyRow& row : vecRows) {  // 20261031 ZJH 找第一个带依赖键的 ROI 行
        if (row.type != abi::ParamType::Roi || row.strDependKey.isEmpty()) continue;  // 20261031 ZJH 不是 ROI 或没有依赖键就看下一行
        strDependOfRoi = row.strDependKey;    // 20261031 ZJH 记下它指向的键
        break;
    }
    if (!strDependOfRoi.isEmpty()) {          // 20261031 ZJH 找到了依赖键才去认形状枚举
        for (const PropertyRow& row : vecRows) {  // 20261031 ZJH 在全部行里找这个键
            if (row.strKey != strDependOfRoi || row.type != abi::ParamType::Enum) continue;  // 20261031 ZJH 键不对或不是枚举就看下一行
            view.strShapeKey = row.strKey;        // 20261031 ZJH 记下形状枚举的键
            view.lstShapeText = row.lstEnumText;  // 20261031 ZJH 下拉显示文字
            view.lstShapeValue = row.lstEnumValue;  // 20261031 ZJH 与显示文字一一对应的存储值
            // 20260914 ZJH 当前值在表里的位置：按 QVariant 相等比（形状名都是字符串，方案里读回来也是字符串）。
            // 不在表里就 -1，页面据此把下拉留空而不是默默选第一项——那会让用户以为方案里存的就是第一项
            for (int i = 0; i < row.lstEnumValue.size(); ++i) {
                if (row.lstEnumValue[i] == row.varValue) { view.nShapeIndex = i; break; }  // 20261031 ZJH 找到当前值的位置就记下并停
            }
            break;
        }
    }
    // 20260914 ZJH 第二遍：可见的 Roi 行，保持声明顺序
    for (const PropertyRow& row : vecRows) {
        if (row.type != abi::ParamType::Roi) continue;  // 20261031 ZJH 只要 ROI 行
        if (fnVisible && !fnVisible(row)) continue;   // 依赖键的当前值不在 lstShowWhen 里：这一行现在不该显示
        RegionRoiRow r;  // 20261031 ZJH 新建一行区域页条目
        r.strKey = row.strKey;                        // 20261031 ZJH 参数键，在图上编辑时按它找
        r.strLabel = row.strLabel;                    // 20261031 ZJH 显示标签
        r.strShape = row.strRoiShape;                 // 20261031 ZJH 区域形状
        r.strTip = row.strTip;                        // 20261031 ZJH 算子写的提示
        r.roi = row.varValue.toMap();                 // 20261031 ZJH 当前区域值
        view.vecRois.push_back(r);                    // 20261031 ZJH 按声明顺序追加
    }
    return view;   // 形状下拉（可能为空）+ 可见 Roi 行
}

}
