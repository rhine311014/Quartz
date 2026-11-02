#pragma once
// ============================================================================
// 20261102 ZJH 第 3 刀 P1（对照 docs/界面与原型操作对照-2026-11-02.md U2：删 BV；用户 11-02 拍 D1）：老方案里的 BV 粗定位节点换成形状匹配。
// BV 复刻（BvRoughLocate）整套删掉之后，装配位置工位的产品 Mark / 标定点改用形状匹配；老方案打开时这里把 BvRoughLocate 节点就地换成
// ShapeMatch，输入图连线、训练图、训练框（几何方式的旋转框转成外接矩形）、掩模、门限、搜索角带过去——BV 的模板文件格式不同、不能沿用，
// 换完是「没训练」，现场在模板页点一下「训练」就行。
// 同一流程的别的配方里还存着 BV 的参数：切过去时合成出来的是「类型 ShapeMatch、参数是 BV 的键」——也认得、也照样换。
// 纯数据换算，不认识工具注册表；所有装载（开机、换型、编辑器打开、无头）都经 loadSolutionFile 走这里
// ============================================================================
#include "Solution.h"      // Solution / FlowNode：就地改节点
#include "abi/ParamSet.h"  // abi::ParamSet：参数换算

#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20261102 ZJH 老的 BV 粗定位节点类型名（数据里认它；工具本身已删）
inline constexpr const char* kLegacyBvLocateType = "BvRoughLocate";
// 20261102 ZJH 换成的形状匹配节点类型名
inline constexpr const char* kShapeMatchType = "ShapeMatch";

// 20261102 ZJH BV 粗定位的参数 → 形状匹配的参数（纯函数）：
//   imageFrom（输入图连线）/ refImage / maskFile 原样；区域 / 固定点方式取 modelRoi，几何方式把 geoRoi（旋转矩形）转成外接矩形，角点取整；
//   BV 报的参考点（指定点，或几何取旋转框中心、其余取框中心）用 originRow / originCol 保住（= 参考点 − 取整后框的中心；带掩模时重心会偏）；
//   acceptScore → minScore（钳进 0.1–1）；几何方式的搜索角（BV 屏幕顺时针为正）→ angleStart = −上限、angleExtent = 上限 − 下限
//  （形状匹配按 HALCON 逆时针为正）；区域 / 固定点方式没有搜索角，用形状匹配的缺省。其余 BV 键一律不带
abi::ParamSet legacyLocateToShapeMatch(const abi::ParamSet& bv);

// 20261102 ZJH 这个节点要不要换：类型还是 BvRoughLocate，或者已是 ShapeMatch 却带着 BV 的键（别的配方里存的那份，合成时整份套上来的）
bool isLegacyLocateNode(const FlowNode& node);

// 20261102 ZJH 整份方案就地换：交回换了几个；换了就置脏，并往 pWarn 追加一句（点名节点、说要重新训练），
// 原是固定点方式的、带掩模的各再点名一句，同时记审计与日志。pWarn 空 = 只为比对读盘：照换、置脏，不记审计不写日志。pSol 空交回 0
int upgradeLegacyLocateNodes(Solution* pSol, QStringList* pWarn);

}  // namespace quartz::vision
