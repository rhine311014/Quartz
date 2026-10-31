#pragma once
// 20260928 ZJH ⑤b P6a（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R11）：
// 节点设置窗口「穴位」页的纯逻辑——编号、增删、反投影、穴位 JSON。不含部件：TestCavityTeach.cpp 在测试进程里直接跑。
//
// 口径（与算子 06检测工具/00公共/CavityAssign.h、视觉内核 cavityCountOf 同一套）：
//   · 穴位存参考系坐标，JSON 数组 [{"r": 行, "c": 列}, …]，数组顺序就是穴位号（第 k 个 = k+1 号穴）；
//   · 示教时在当前图上找到的位置，按 inv(示教时本节点看到的输入基准) 反投影回参考系——之后每件按当时的基准正投影回来（「有上游基准就跟」）；
//   · 位姿六元组与 abi::homToTuple 同一布局：[a, b, c, d, e, f]，行' = a·行 + b·列 + c，列' = d·行 + e·列 + f（HALCON 的 x 是行）
#include "Flow.h"        // 20260928 ZJH ⑤b P6b：cavityTeachFlow（临时示教流程）
#include "ParamSpec.h"   // 20260928 ZJH ⑤b P6b：查找个数的规格（示教放开到多少、写回钳到多少）

#include <QHash>
#include <QPair>
#include <QStringList>
#include <QString>
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

// 20260928 ZJH 一个穴（参考系坐标）
struct CavityPt {
    double dRow = 0.0;   // 行
    double dCol = 0.0;   // 列
};

// 20260928 ZJH 编号顺序：先行后列（一行一行地数）/ 先列后行（一列一列地数）
enum class CavityOrder { RowMajor, ColMajor };
// 20260928 ZJH 起点：从哪个角数起（决定行、列各自的方向）
enum class CavityCorner { TopLeft, TopRight, BottomLeft, BottomRight };

// 20260928 ZJH 编号（R11 ②）：先把位置按「行带」聚类——行差小于 dBand 的算同一行（件摆得不齐时同一行不出锯齿），
// 行带之间按起点角的上下方向排，带内按左右方向排；先列后行同理（列带）。dBand ≤ 0 时每个位置自成一带
QVector<CavityPt> numberCavities(const QVector<CavityPt>& vec, CavityOrder order, CavityCorner corner, double dBand);

// 20260928 ZJH ⑤b P6b：两份穴位列表逐个相同（个数、顺序、坐标都一样）——「穴位」页重喂时列表没变就不重摆表格
bool sameCavities(const QVector<CavityPt>& a, const QVector<CavityPt>& b);

// 20260928 ZJH 解析 / 生成穴位 JSON。解析：缺 r / c 的元素不认、坏 JSON 得空；生成：坐标保留两位小数（只为认件，不是测量值）
QVector<CavityPt> parseCavityJson(const QString& strJson);
QString cavityJson(const QVector<CavityPt>& vec);  // 20261031 ZJH 把穴位列表生成 JSON 字符串

// 20260928 ZJH 位姿六元组：正投影（参考系 → 当前图）与求逆。六元组坏（不是 6 个有限数）或不可逆时求逆返回假
CavityPt applyPose(const QVariantList& lstPose, const CavityPt& pt);
bool invertPose(const QVariantList& lstPose, QVariantList* pInv);  // 20261031 ZJH 求位姿的逆，结果写到「pInv」
// 20260928 ZJH 反投影（R11）：当前图上的位置按 inv(输入基准) 换回参考系。基准缺 / 坏 / 不可逆按单位阵（没有上游基准时就是这样）
QVector<CavityPt> toReference(const QVector<CavityPt>& vecImage, const QVariantList& lstInputBase);

// 20260928 ZJH 加穴（R11 ③）：离已有的每个穴都 ≥ dMinGap 才加（拒重合），返回加没加
bool addCavity(QVector<CavityPt>* pVec, const CavityPt& pt, double dMinGap);
// 20260928 ZJH 把这次找到的件里离已有穴都 ≥ dMinGap 的补成新穴（接在末尾，已有编号不动），返回补了几个
int mergeNewCavities(QVector<CavityPt>* pVec, const QVector<CavityPt>& vecFound, double dMinGap);

// 20260928 ZJH 相邻穴最小间距的一半（自动容差、编号行带的缺省宽度）；少于 2 个穴返回 0
double halfMinSpacing(const QVector<CavityPt>& vec);

// ============================================================================
// 20260928 ZJH ⑤b P6b：「穴位」页接线用的纯函数（窗口只管派工与写回，判据都在这里、有用例）
// ============================================================================

// 20260928 ZJH 这一轮找到的位置：本节点 rows / cols 两个列表逐个配对（按短的那个），无效 / 非有限值的个跳过
QVector<CavityPt> foundPositions(const QVariantList& lstRows, const QVariantList& lstCols);

// 20260928 ZJH 「这个件在不在已有的穴上」的距离（补新穴、重新归位用），与算子归位同口径：用户容差（0 = 自动）钳到相邻穴间距的一半；
// 只有一个穴时间距取这次找到的件的（整盘里件与件的间距）；两边都不到两个又没设容差时定不出，返回 0
double cavityGap(const QVector<CavityPt>& vecCavities, const QVector<CavityPt>& vecFound, double dTol);

// 20260928 ZJH 删掉几个穴（下标 0 起，可乱序、可重复、越界的不理）；*pNos 回写删了哪几号（升序，1 起）。后面的号往前补
QVector<CavityPt> removeCavities(const QVector<CavityPt>& vec, QVector<int> vecRows, QStringList* pNos);

// 20260928 ZJH 按新模型重新归位（模型改过之后）——每个穴换成离它最近、还没被别的穴占的新位置（在 dTol 以内）；
// 找不到的穴原样留着（编号不动）。*pnMoved 回写换了几个
QVector<CavityPt> relocateCavities(const QVector<CavityPt>& vecOld, const QVector<CavityPt>& vecFound, double dTol, int* pnMoved);

// 20260928 ZJH 示教时查找个数放开到多少：规格允许 0（= 找全部）就给 0，否则给上限（形状匹配 1..100）；没有这个键给 0
int teachMatchCount(const QVector<abi::ParamSpec>& vecSpecs);
// 20260928 ZJH 示教 / 补穴 / 归位那一轮本节点的参数：清掉穴位（按变长找全部）、查找个数放开
void prepareTeachParams(abi::ParamSet* pParams, const QVector<abi::ParamSpec>& vecSpecs);

// 20260928 ZJH 写穴位时一起写的键（R11），按这个顺序写：cavities = JSON、cavityFp = 模型指纹、numMatches = 穴位数 + 1（钳到规格上限）。
// 清空（vec 空）时只写 cavities = "" 与 cavityFp = ""——回到变长模式，查找个数不动（个数由人定）
QVector<QPair<QString, QVariant>> cavityWritePlan(const QVector<CavityPt>& vec, const QString& strFp, const QVector<abi::ParamSpec>& vecSpecs);

// 20260928 ZJH 「在参考图上示教」跑的临时流程：一个相机来源（帧 = 参考图）接本节点的副本（prepareTeachParams + 读那个来源的图）。
// 没有上游 → 输入基准是单位阵，找到的位置就是参考图坐标（= 参考系，R11）。节点不在流程里返回空流程
vision::Flow cavityTeachFlow(const vision::Flow& flow, const QString& strNode, const QVector<abi::ParamSpec>& vecSpecs);

// 20260928 ZJH 页上的几句话（纯文字，窗口与页都不自己拼）
// 核对结果（R11 ⑤）：「6 个穴 5 个有料，1 个穴位外（空：3 号）」；lstFilled = 这一轮的 cavityFilled
QString cavityVerifyText(int nCavities, const QVariantList& lstFilled, int nOutside);
// 这一轮本节点是穴位模式（出了 cavityFilled）就给核对的话，不是（没示教 / 没跑到）给空
QString cavityVerifyOf(const QHash<QString, QVariantList>& mapScalars, const QString& strNode);
// 容差提示（R11 ④）：0 = 自动写自动值（还没示教 / 只有一个穴 / 多个穴三种说法）；大于半间距写会被钳住；其余写用户值与自动值对照
QString cavityToleranceText(double dTol, double dHalf, int nCavities);
// 示教结果（R11 ①）：找到 0 个 / 参考图上不到 2 个（Ruling ⑤b-o：提示改用当前工作图）/ 示教了 N 个
QString cavityTeachText(int nFound, bool bOnReference);
// 示教结果能不能写：找到 0 个不写；参考图上不到 2 个不写（不是整盘的图）；当前工作图上一个也写（单穴料盘）
bool cavityTeachUsable(int nFound, bool bOnReference);

}   // namespace quartz::ui
