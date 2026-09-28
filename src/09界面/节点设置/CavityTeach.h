#pragma once
// 20260928 ZJH ⑤b P6a（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R11）：
// 节点设置窗口「穴位」页的纯逻辑——编号、增删、反投影、穴位 JSON。不含部件：TestCavityTeach.cpp 在测试进程里直接跑。
//
// 口径（与算子 06检测工具/00公共/CavityAssign.h、视觉内核 cavityCountOf 同一套）：
//   · 穴位存参考系坐标，JSON 数组 [{"r": 行, "c": 列}, …]，数组顺序就是穴位号（第 k 个 = k+1 号穴）；
//   · 示教时在当前图上找到的位置，按 inv(示教时本节点看到的输入基准) 反投影回参考系——之后每件按当时的基准正投影回来（「有上游基准就跟」）；
//   · 位姿六元组与 abi::homToTuple 同一布局：[a, b, c, d, e, f]，行' = a·行 + b·列 + c，列' = d·行 + e·列 + f（HALCON 的 x 是行）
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

// 20260928 ZJH 解析 / 生成穴位 JSON。解析：缺 r / c 的元素不认、坏 JSON 得空；生成：坐标保留两位小数（只为认件，不是测量值）
QVector<CavityPt> parseCavityJson(const QString& strJson);
QString cavityJson(const QVector<CavityPt>& vec);

// 20260928 ZJH 位姿六元组：正投影（参考系 → 当前图）与求逆。六元组坏（不是 6 个有限数）或不可逆时求逆返回假
CavityPt applyPose(const QVariantList& lstPose, const CavityPt& pt);
bool invertPose(const QVariantList& lstPose, QVariantList* pInv);
// 20260928 ZJH 反投影（R11）：当前图上的位置按 inv(输入基准) 换回参考系。基准缺 / 坏 / 不可逆按单位阵（没有上游基准时就是这样）
QVector<CavityPt> toReference(const QVector<CavityPt>& vecImage, const QVariantList& lstInputBase);

// 20260928 ZJH 加穴（R11 ③）：离已有的每个穴都 ≥ dMinGap 才加（拒重合），返回加没加
bool addCavity(QVector<CavityPt>* pVec, const CavityPt& pt, double dMinGap);
// 20260928 ZJH 把这次找到的件里离已有穴都 ≥ dMinGap 的补成新穴（接在末尾，已有编号不动），返回补了几个
int mergeNewCavities(QVector<CavityPt>* pVec, const QVector<CavityPt>& vecFound, double dMinGap);

// 20260928 ZJH 相邻穴最小间距的一半（自动容差、编号行带的缺省宽度）；少于 2 个穴返回 0
double halfMinSpacing(const QVector<CavityPt>& vec);

}   // namespace quartz::ui
