#pragma once
// ============================================================================
// 20261105 ZJH P6 评审 3（对位 Mark 可选七种定位工具）：定位节点参数的「认主」与按类型暂存。
// 拍照位置的定位方式（节点类型）存在方案里，Mark 节点的参数随配方——配方 A 里把形状匹配换成找圆再切到配方 B，
// B 存的还是形状匹配那份参数，却挂在找圆节点上。参数里记两个键：
//   locatorOf    = 这份参数属于哪种定位节点（节点类型名，如 ShapeMatch / FindCircle）
//   locatorStash = 别的类型的参数（{类型名: 参数表}），换回那种时原样还原（训过的模板、调好的搜索框不丢）
// 合成配方之后（RecipeDoc）、改拍照位置表换类型时（assembly::applyPositionTable）都走这里，口径一份。
// 只认带 locatorOf 的节点：别的节点一个键不碰
// ============================================================================
#include "Flow.h"       // vision::FlowNode
#include "ParamSet.h"   // abi::ParamSet

#include <QString>

namespace quartz::vision {

inline constexpr const char* kLocatorOfKey = "locatorOf";         // 参数属于哪种定位节点
inline constexpr const char* kLocatorStashKey = "locatorStash";   // 别的类型的参数

// 20261105 ZJH 某种定位节点刚换上时的参数（没暂存过它）：找顶点开「输出基准」（位置工位的卡槽跟着它走），别的空（节点按规格缺省补）
abi::ParamSet locatorDefaultParams(const QString& strType);
// 20261105 ZJH 节点参数从「属于 strFrom」换成「属于 strTo」：此刻这份进暂存（按 strFrom），strTo 的从暂存还原（没有用缺省），
// 认主改成 strTo。节点类型不在这里改（调用方改）
void swapLocatorParams(FlowNode* pNode, const QString& strFrom, const QString& strTo);
// 20261105 ZJH 认主与节点类型对不上（合成配方后：配方里存的是换类型之前那种的参数）：按 swapLocatorParams 换位；
// 没有认主 / 对得上：不动。交回动没动
bool reconcileLocatorParams(FlowNode* pNode);

}   // namespace quartz::vision
