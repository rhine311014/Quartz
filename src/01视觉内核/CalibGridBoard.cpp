#include "CalibGridBoard.h"
#include "HalconEngine.h"     // 20261107 ZJH ensureRegionClipFits：本线程区域裁剪范围撑到图幅（不然膨胀出的窗口会被裁成 128×128）
#include <QCoreApplication>   // 20261107 ZJH 报错原因在产生处译（QCoreApplication::translate）
#include <QHash>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

using namespace HalconCpp;    // 20261107 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

// ---------------------------------------------------------------------------- 门槛（都在合成图与 AlignSim 默认板上量过，见各自注释）
constexpr int    kMinSide = 3;              // 20261107 ZJH 行列数下限：棋盘格内角点至少 2×2 才有内部方格定方向；圆点 3 行起才排得出格
constexpr int    kMaxCandidates = 4000;     // 20261107 ZJH 候选点上限：再多说明分割出了满屏杂点（噪声 / 纹理），排格既慢又不可靠
constexpr int    kNeighbors = 8;            // 20261107 ZJH 每个候选看几个近邻定起步格向量（方格网里内部点的 8 邻 = 4 条边 + 4 条对角）
constexpr int    kMaxRing = 6;              // 20261107 ZJH 近邻搜索最多扩几圈格子（再远的点不算近邻）
constexpr double kSeedTol = 0.25;           // 20261107 ZJH 起步格向量验证容差（相对格向量长度）
constexpr double kSeedMinSin = 0.35;        // 20261107 ZJH 两个格向量夹角的正弦下限（约 20°–160°）：太扁的一对不是格
constexpr double kStepTol = 0.30;           // 20261107 ZJH 生长时「下一格应在哪」的容差（相对本格步长）：透视下相邻两格步长变化远小于 30%
constexpr double kAreaRatioMax = 2.5;       // 20261107 ZJH 相邻两个圆点的面积比上限：透视下相邻圆大小差不了这么多，黑块、杂点差得多
constexpr double kMinBlobArea = 12.0;       // 20261107 ZJH 圆点最小面积（px²，直径约 4 px）：再小定不准圆心，也多半是噪声
constexpr double kMinConvexity = 0.80;      // 20261107 ZJH 凸度下限：圆 / 椭圆接近 1，屏幕边框、粘连块远低于它
constexpr double kFillLo = 0.75;            // 20261107 ZJH 面积 / 等效椭圆面积 下限（椭圆 ≈ 1）
constexpr double kFillHi = 1.25;            // 20261107 ZJH 同上 上限
constexpr double kMaxAnisometry = 6.0;      // 20261107 ZJH 长短轴比上限：再扁就不是倾斜 80° 以内的圆了
constexpr double kDynOffset = 8.0;          // 20261107 ZJH 局部阈值比邻域均值暗 / 亮多少才算前景（灰度级；σ2–3 的噪声下不出碎点）
constexpr double kSaddleThreshold = 5.0;    // 20261107 ZJH saddle_points_sub_pix 的 Hessian 特征值门槛（HALCON 缺省值）
constexpr double kDupRadius = 2.0;          // 20261107 ZJH 鞍点去重半径（px）：同一个角点偶尔出两个响应
constexpr double kMinContrast = 5.0;        // 20261107 ZJH 圆心细化时前景与底色至少差几级：差太小就用分割重心
constexpr double kPi = 3.14159265358979323846;   // 20261107 ZJH 圆周率
// 20261107 ZJH T2 Halcon 风格圆点板定向三角：原点圆心沿两条格向量往外各退 0.7 格（AlignSim 三角重心在图案区 (0.3, 0.3) 格距、原点圆心在 (1, 1)；
// 官方 caltab 三角从外框外角起两腿 1 格距，同一点也在三角里）。别的角同一位置是底色（离外框还有 0.05–0.15 格距）
constexpr double kTriangleBack = 0.7;
constexpr double kTriangleSample = 0.05;      // 20261107 ZJH 取样点：中心 + 沿两条格向量 ±0.05 格四点，取中位数（贴近框边的那一两个点不左右结果）
constexpr double kTriangleMinScore = 0.5;     // 20261107 ZJH 三角得分下限：(取样灰度 − 底色) / (圆点色 − 底色)，三角 ≈ 1、底色 ≈ 0
constexpr double kTriangleMinGap = 0.3;       // 20261107 ZJH 最高与次高得分至少差这么多才算分得清

// 20261107 ZJH 一个候选点：圆点斑块的重心或一个鞍点（x = 列、y = 行）
struct Cand {
    double dRow = 0.0;      // 20261107 ZJH 行
    double dCol = 0.0;      // 20261107 ZJH 列
    double dArea = 0.0;     // 20261107 ZJH 斑块面积（鞍点为 0，不比面积）
    Hlong  nRegion = -1;    // 20261107 ZJH 斑块在筛后区域组里的序号（1 起；鞍点 −1）
};

// 20261107 ZJH 格坐标 (m, n) 拼成哈希键（负数也安全）
qint64 latKey(int m, int n) {
    return static_cast<qint64>((static_cast<quint64>(static_cast<quint32>(m)) << 32) | static_cast<quint32>(n));   // 20261107 ZJH 高 32 位 m、低 32 位 n
}

// 20261107 ZJH 候选点的格子索引：按位置分桶，近邻与「下一格附近有没有点」都只查附近几个桶
class CandGrid {
public:
    // 20261107 ZJH 建桶：桶边长取平均点距量级
    CandGrid(const std::vector<Cand>& vec, double dCell) : m_vec(vec), m_dCell(std::max(1.0, dCell)) {
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) m_map[latKey(cellOf(vec[i].dCol), cellOf(vec[i].dRow))].push_back(i);   // 20261107 ZJH 每个点落进它的桶
    }
    // 20261107 ZJH 在 (x, y) 半径 r 内找最近的、没被占用的点；没有交回 −1
    int nearest(double x, double y, double r, const std::vector<char>& vecUsed) const {
        int nBest = -1;           // 20261107 ZJH 最近的点
        double dBest = r * r;     // 20261107 ZJH 最近距离平方（初值 = 半径平方）
        for (int cy = cellOf(y - r); cy <= cellOf(y + r); ++cy) {      // 20261107 ZJH 覆盖圆的桶（行）
            for (int cx = cellOf(x - r); cx <= cellOf(x + r); ++cx) {  // 20261107 ZJH 覆盖圆的桶（列）
                const auto it = m_map.constFind(latKey(cx, cy));       // 20261107 ZJH 这个桶
                if (it == m_map.constEnd()) continue;                  // 20261107 ZJH 空桶
                for (int j : *it) {                                    // 20261107 ZJH 桶里的点
                    if (vecUsed[static_cast<size_t>(j)]) continue;     // 20261107 ZJH 已被占用
                    const double d2 = (m_vec[static_cast<size_t>(j)].dCol - x) * (m_vec[static_cast<size_t>(j)].dCol - x)
                                      + (m_vec[static_cast<size_t>(j)].dRow - y) * (m_vec[static_cast<size_t>(j)].dRow - y);   // 20261107 ZJH 距离平方
                    if (d2 <= dBest) { dBest = d2; nBest = j; }        // 20261107 ZJH 更近：记下
                }
            }
        }
        return nBest;   // 20261107 ZJH 交回最近的点（或 −1）
    }
    // 20261107 ZJH 第 i 个点的 k 近邻（按距离升序，不含自己）
    std::vector<int> knn(int i, int k) const {
        const Cand& p = m_vec[static_cast<size_t>(i)];                 // 20261107 ZJH 这个点
        const int cx0 = cellOf(p.dCol), cy0 = cellOf(p.dRow);          // 20261107 ZJH 它的桶
        std::vector<std::pair<double, int>> vecBest;                   // 20261107 ZJH （距离平方，点）
        for (int ring = 0; ring <= kMaxRing; ++ring) {                 // 20261107 ZJH 一圈一圈往外扩
            for (int cy = cy0 - ring; cy <= cy0 + ring; ++cy) {        // 20261107 ZJH 这一圈的桶（行）
                for (int cx = cx0 - ring; cx <= cx0 + ring; ++cx) {    // 20261107 ZJH 这一圈的桶（列）
                    if (std::max(std::abs(cx - cx0), std::abs(cy - cy0)) != ring) continue;   // 20261107 ZJH 只看这一圈的边（里面的扫过了）
                    const auto it = m_map.constFind(latKey(cx, cy));   // 20261107 ZJH 这个桶
                    if (it == m_map.constEnd()) continue;              // 20261107 ZJH 空桶
                    for (int j : *it) {                                // 20261107 ZJH 桶里的点
                        if (j == i) continue;                          // 20261107 ZJH 不含自己
                        const Cand& q = m_vec[static_cast<size_t>(j)]; // 20261107 ZJH 另一点
                        vecBest.emplace_back((q.dCol - p.dCol) * (q.dCol - p.dCol) + (q.dRow - p.dRow) * (q.dRow - p.dRow), j);   // 20261107 ZJH 收下
                    }
                }
            }
            if (static_cast<int>(vecBest.size()) >= k) {               // 20261107 ZJH 够 k 个了：看第 k 个是不是一定比没扫的近
                std::nth_element(vecBest.begin(), vecBest.begin() + (k - 1), vecBest.end());   // 20261107 ZJH 第 k 近
                const double dKth = std::sqrt(vecBest[static_cast<size_t>(k - 1)].first);      // 20261107 ZJH 第 k 近的距离
                if (dKth <= ring * m_dCell) break;                     // 20261107 ZJH 没扫的桶里的点都比它远：停
            }
        }
        std::sort(vecBest.begin(), vecBest.end());                     // 20261107 ZJH 按距离排
        std::vector<int> vecOut;                                       // 20261107 ZJH 交回值
        for (size_t t = 0; t < vecBest.size() && static_cast<int>(t) < k; ++t) vecOut.push_back(vecBest[t].second);   // 20261107 ZJH 取前 k 个
        return vecOut;   // 20261107 ZJH 交回
    }
private:
    int cellOf(double v) const { return static_cast<int>(std::floor(v / m_dCell)); }   // 20261107 ZJH 坐标 → 桶号
    const std::vector<Cand>& m_vec;                  // 20261107 ZJH 候选点
    double m_dCell = 1.0;                            // 20261107 ZJH 桶边长（px）
    QHash<qint64, std::vector<int>> m_map;           // 20261107 ZJH 桶 → 点
};

// 20261107 ZJH 一对起步格向量（x = 列、y = 行）及它解释了几个近邻
struct Basis {
    double ax = 0.0, ay = 0.0;   // 20261107 ZJH 格向量 a（格坐标 m 方向）
    double bx = 0.0, by = 0.0;   // 20261107 ZJH 格向量 b（格坐标 n 方向）
    int    nScore = 0;           // 20261107 ZJH ±a、±b、±(a+b)、±(a−b) 里对上近邻的个数（内部点 8、角上的点 3）
    double dLen = 0.0;           // 20261107 ZJH |a| + |b|（同分时短的优先）
};

// 20261107 ZJH 第 i 个候选的起步格向量：在近邻向量里挑一对，使 ±a、±b、±(a+b)、±(a−b) 对上的近邻最多——
// 这样挑出来的一定是格的基（挑成对角线那一对只生成一半的格点，对上的近邻少一半）
Basis seedBasis(int i, const std::vector<Cand>& vec, const std::vector<int>& vecNb, bool bArea) {
    Basis best;   // 20261107 ZJH 最好的一对
    const Cand& p = vec[static_cast<size_t>(i)];   // 20261107 ZJH 这个点
    std::vector<std::pair<double, double>> vecV;   // 20261107 ZJH 近邻向量
    for (int j : vecNb) {   // 20261107 ZJH 逐个近邻
        const Cand& q = vec[static_cast<size_t>(j)];   // 20261107 ZJH 近邻
        if (bArea) {        // 20261107 ZJH 圆点：大小差太多的不是同一块板上的邻点
            const double dRatio = q.dArea / std::max(1e-9, p.dArea);   // 20261107 ZJH 面积比
            if (dRatio > kAreaRatioMax || dRatio < 1.0 / kAreaRatioMax) continue;   // 20261107 ZJH 跳过
        }
        vecV.emplace_back(q.dCol - p.dCol, q.dRow - p.dRow);   // 20261107 ZJH 收下近邻向量
    }
    // 20261107 ZJH 近邻向量里有没有一条落在 (x, y) 附近
    auto fnHas = [&vecV](double x, double y, double dTol) {
        for (const auto& v : vecV) if (std::hypot(v.first - x, v.second - y) <= dTol) return true;   // 20261107 ZJH 对上
        return false;   // 20261107 ZJH 没对上
    };
    for (size_t s = 0; s < vecV.size(); ++s) {            // 20261107 ZJH 第一条
        for (size_t t = s + 1; t < vecV.size(); ++t) {    // 20261107 ZJH 第二条
            const double ax = vecV[s].first, ay = vecV[s].second, bx = vecV[t].first, by = vecV[t].second;   // 20261107 ZJH 这一对
            const double la = std::hypot(ax, ay), lb = std::hypot(bx, by);   // 20261107 ZJH 长度
            if (la < 1e-9 || lb < 1e-9 || la / lb > 2.0 || lb / la > 2.0) continue;   // 20261107 ZJH 长短差一倍以上：不是一个格的两边
            if (std::fabs(ax * by - ay * bx) / (la * lb) < kSeedMinSin) continue;    // 20261107 ZJH 太扁：共线
            const double dTol = kSeedTol * std::min(la, lb);   // 20261107 ZJH 验证容差
            int nScore = 2;   // 20261107 ZJH a、b 自己
            if (fnHas(-ax, -ay, dTol)) ++nScore;               // 20261107 ZJH −a
            if (fnHas(-bx, -by, dTol)) ++nScore;               // 20261107 ZJH −b
            if (fnHas(ax + bx, ay + by, dTol)) ++nScore;       // 20261107 ZJH a+b
            if (fnHas(-ax - bx, -ay - by, dTol)) ++nScore;     // 20261107 ZJH −(a+b)
            if (fnHas(ax - bx, ay - by, dTol)) ++nScore;       // 20261107 ZJH a−b
            if (fnHas(bx - ax, by - ay, dTol)) ++nScore;       // 20261107 ZJH b−a
            const double dLen = la + lb;                       // 20261107 ZJH 同分时短的优先
            if (nScore > best.nScore || (nScore == best.nScore && dLen < best.dLen)) {   // 20261107 ZJH 更好
                best = Basis{ax, ay, bx, by, nScore, dLen};    // 20261107 ZJH 记下
            }
        }
    }
    return best;   // 20261107 ZJH 交回（nScore < 3 表示这里不像格点）
}

// 20261107 ZJH 从一个种子长出来的一片格：格坐标 (m, n) → 候选点
struct Lattice {
    QHash<qint64, int> mapCand;                  // 20261107 ZJH 格坐标 → 候选
    std::vector<std::pair<int, int>> vecNodes;   // 20261107 ZJH 格坐标（按长出来的顺序）
    Basis basis;                                 // 20261107 ZJH 种子的格向量
};

// 20261107 ZJH 从种子长格：逐格按「沿同一条格线接着走一步」预测下一格，在容差内找最近的点收下——
// 透视与轻度畸变下格线是缓变的，直线外推的误差是二阶小量；离开板的那一步预测处没有点，生长自然停在板边
Lattice growLattice(int nSeed, const Basis& basis, const std::vector<Cand>& vec, const CandGrid& grid, bool bArea) {
    Lattice lat;                                 // 20261107 ZJH 交回值
    lat.basis = basis;                           // 20261107 ZJH 记下格向量
    std::vector<char> vecUsed(vec.size(), 0);    // 20261107 ZJH 这一片里占用过的点
    lat.mapCand.insert(latKey(0, 0), nSeed);     // 20261107 ZJH 种子在 (0, 0)
    lat.vecNodes.emplace_back(0, 0);             // 20261107 ZJH 记下
    vecUsed[static_cast<size_t>(nSeed)] = 1;     // 20261107 ZJH 占用
    // 20261107 ZJH 格点的像素位置（不在格里交回假）
    auto fnPos = [&](int m, int n, double* pX, double* pY) {
        const auto it = lat.mapCand.constFind(latKey(m, n));   // 20261107 ZJH 找
        if (it == lat.mapCand.constEnd()) return false;        // 20261107 ZJH 不在
        *pX = vec[static_cast<size_t>(*it)].dCol;              // 20261107 ZJH 列
        *pY = vec[static_cast<size_t>(*it)].dRow;              // 20261107 ZJH 行
        return true;                                           // 20261107 ZJH 在
    };
    // 20261107 ZJH 从 (m, n) 朝 (dm, dn) 走一步的步长：优先本格线上的上一步，其次相邻格线上同方向的一步，最后用种子格向量
    auto fnStep = [&](int m, int n, int dm, int dn, double* pSx, double* pSy) {
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // 20261107 ZJH 两个格点的位置
        if (fnPos(m, n, &x1, &y1) && fnPos(m - dm, n - dn, &x0, &y0)) { *pSx = x1 - x0; *pSy = y1 - y0; return; }   // 20261107 ZJH 本格线上的上一步
        const int em = std::abs(dn), en = std::abs(dm);   // 20261107 ZJH 垂直方向
        for (int s = -1; s <= 1; s += 2) {                // 20261107 ZJH 两侧相邻格线
            const int pm = m + s * em, pn = n + s * en;   // 20261107 ZJH 相邻格线上与本格并排的格
            if (fnPos(pm + dm, pn + dn, &x1, &y1) && fnPos(pm, pn, &x0, &y0)) { *pSx = x1 - x0; *pSy = y1 - y0; return; }   // 20261107 ZJH 并排格往前一步
            if (fnPos(pm, pn, &x1, &y1) && fnPos(pm - dm, pn - dn, &x0, &y0)) { *pSx = x1 - x0; *pSy = y1 - y0; return; }   // 20261107 ZJH 并排格的上一步
        }
        *pSx = dm * basis.ax + dn * basis.bx;   // 20261107 ZJH 兜底：种子格向量
        *pSy = dm * basis.ay + dn * basis.by;
    };
    static const int s_arrDir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};   // 20261107 ZJH 四个方向
    for (size_t nHead = 0; nHead < lat.vecNodes.size(); ++nHead) {        // 20261107 ZJH 广度优先
        const int m = lat.vecNodes[nHead].first, n = lat.vecNodes[nHead].second;   // 20261107 ZJH 当前格
        const int nCur = lat.mapCand.value(latKey(m, n));                 // 20261107 ZJH 当前格的点
        for (const auto& d : s_arrDir) {                                  // 20261107 ZJH 四个方向
            if (lat.mapCand.contains(latKey(m + d[0], n + d[1]))) continue;   // 20261107 ZJH 已经有了
            double sx = 0.0, sy = 0.0;                                    // 20261107 ZJH 步长
            fnStep(m, n, d[0], d[1], &sx, &sy);                           // 20261107 ZJH 估步长
            const double dTol = std::max(1.0, kStepTol * std::hypot(sx, sy));   // 20261107 ZJH 容差
            const int j = grid.nearest(vec[static_cast<size_t>(nCur)].dCol + sx, vec[static_cast<size_t>(nCur)].dRow + sy, dTol, vecUsed);   // 20261107 ZJH 预测处最近的点
            if (j < 0) continue;                                          // 20261107 ZJH 没有：这个方向到头
            if (bArea) {                                                  // 20261107 ZJH 圆点：大小要接近
                const double dRatio = vec[static_cast<size_t>(j)].dArea / std::max(1e-9, vec[static_cast<size_t>(nCur)].dArea);   // 20261107 ZJH 面积比
                if (dRatio > kAreaRatioMax || dRatio < 1.0 / kAreaRatioMax) continue;   // 20261107 ZJH 大小差太多：不收
            }
            lat.mapCand.insert(latKey(m + d[0], n + d[1]), j);            // 20261107 ZJH 收下
            lat.vecNodes.emplace_back(m + d[0], n + d[1]);                // 20261107 ZJH 排进队
            vecUsed[static_cast<size_t>(j)] = 1;                          // 20261107 ZJH 占用
        }
    }
    return lat;   // 20261107 ZJH 交回
}

// 20261107 ZJH 板的模板：每个特征点（行优先）在「近邻格」坐标里的位置、它的板格坐标
struct Template {
    std::vector<std::pair<int, int>> vecLat;    // 20261107 ZJH 近邻格坐标（对称 = (j, i)；非对称 = ((X+Y)/2, (Y−X)/2)）
    std::vector<std::pair<int, int>> vecCell;   // 20261107 ZJH 板格坐标（对称 = (j, i)；非对称 = (2j + i%2, i)）
    int nPerRow = 0;                            // 20261107 ZJH 每行几个特征点
    int nRowsF = 0;                             // 20261107 ZJH 几行特征点
};

// 20261107 ZJH 按规格建模板。非对称板的圆心 (X, Y) = (2j + i%2, i) 满足 X + Y 为偶数，是转了 45° 的方格网：
// 最近邻是四条对角（(±1, ±1)），格向量取 u = (1, 1)、v = (−1, 1)（右手），格坐标 = ((X+Y)/2, (Y−X)/2)
Template makeTemplate(const CalibGridBoardSpec& spec) {
    Template t;   // 20261107 ZJH 交回值
    const bool bChess = (spec.eType == CalibGridBoardType::Chessboard);   // 20261107 ZJH 棋盘格
    t.nPerRow = bChess ? spec.nCols - 1 : spec.nCols;   // 20261107 ZJH 每行特征点数
    t.nRowsF = bChess ? spec.nRows - 1 : spec.nRows;    // 20261107 ZJH 特征点行数
    for (int i = 0; i < t.nRowsF; ++i) {          // 20261107 ZJH 逐行
        for (int j = 0; j < t.nPerRow; ++j) {     // 20261107 ZJH 逐个
            if (spec.eType == CalibGridBoardType::CircleAsymmetric) {   // 20261107 ZJH 非对称：交错
                const int X = 2 * j + (i % 2), Y = i;                   // 20261107 ZJH 板格坐标
                t.vecLat.emplace_back((X + Y) / 2, (Y - X) / 2);        // 20261107 ZJH 近邻格坐标
                t.vecCell.emplace_back(X, Y);                           // 20261107 ZJH 板格坐标
            } else {                                                    // 20261107 ZJH 对称圆点 / 棋盘格内角点
                t.vecLat.emplace_back(j, i);                            // 20261107 ZJH 近邻格坐标
                t.vecCell.emplace_back(j, i);                           // 20261107 ZJH 板格坐标
            }
        }
    }
    return t;   // 20261107 ZJH 交回
}

// 20261107 ZJH 保持手性的小整数格变换（行列式 +1、元素取 −1 / 0 / 1）：四个 90° 转角 + 一阶剪切。
// 生长用的格向量可能是基的任意一种取法（板很斜时对角线比边短），模板匹配时把这些取法都试一遍
const std::vector<std::array<int, 4>>& unimodularMaps() {
    static const std::vector<std::array<int, 4>> s_vec = [] {   // 20261107 ZJH 只算一次
        std::vector<std::array<int, 4>> v;   // 20261107 ZJH 交回值
        for (int p = -1; p <= 1; ++p) for (int q = -1; q <= 1; ++q) for (int r = -1; r <= 1; ++r) for (int s = -1; s <= 1; ++s) {
            if (p * s - q * r == 1) v.push_back({p, q, r, s});   // 20261107 ZJH 行列式 +1：保持手性、可逆
        }
        return v;   // 20261107 ZJH 交回
    }();
    return s_vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH 在一片格里找出所有「模板整块落进去」的放法：每种放法交回特征点 → 候选点的对应
std::vector<std::vector<int>> matchTemplate(const Lattice& lat, const Template& tpl) {
    std::vector<std::vector<int>> vecOut;   // 20261107 ZJH 交回值
    const size_t nF = tpl.vecLat.size();    // 20261107 ZJH 特征点数
    if (lat.vecNodes.size() < nF || nF == 0) return vecOut;   // 20261107 ZJH 点不够：不可能放下
    // 20261107 ZJH 手性：图像坐标（x 右、y 下）里 a × b < 0 时格坐标是镜像的，把 n 取反纠正（板正面朝相机时像不镜像）
    const int nSign = (lat.basis.ax * lat.basis.by - lat.basis.ay * lat.basis.bx) < 0.0 ? -1 : 1;
    for (const std::array<int, 4>& u : unimodularMaps()) {   // 20261107 ZJH 每种格变换
        QHash<qint64, int> mapS;                              // 20261107 ZJH 变换后的格坐标 → 候选
        std::vector<std::pair<int, int>> vecS;                // 20261107 ZJH 变换后的格坐标
        vecS.reserve(lat.vecNodes.size());                    // 20261107 ZJH 预留
        for (const auto& nd : lat.vecNodes) {                 // 20261107 ZJH 逐个格点
            const int m = nd.first, n = nSign * nd.second;    // 20261107 ZJH 纠正手性
            const int m2 = u[0] * m + u[1] * n, n2 = u[2] * m + u[3] * n;   // 20261107 ZJH 变换
            mapS.insert(latKey(m2, n2), lat.mapCand.value(latKey(nd.first, nd.second)));   // 20261107 ZJH 记下
            vecS.emplace_back(m2, n2);                        // 20261107 ZJH 记下
        }
        for (const auto& s : vecS) {                          // 20261107 ZJH 每个格点都试着当模板第 0 个点
            const int om = s.first - tpl.vecLat[0].first, on = s.second - tpl.vecLat[0].second;   // 20261107 ZJH 平移
            std::vector<int> vecIdx(nF, -1);                  // 20261107 ZJH 这种放法的对应
            bool bAll = true;                                 // 20261107 ZJH 模板整块都落在格点上
            for (size_t f = 0; f < nF; ++f) {                 // 20261107 ZJH 逐个特征点
                const auto it = mapS.constFind(latKey(tpl.vecLat[f].first + om, tpl.vecLat[f].second + on));   // 20261107 ZJH 该落的位置
                if (it == mapS.constEnd()) { bAll = false; break; }   // 20261107 ZJH 缺：这种放法不行
                vecIdx[f] = *it;                              // 20261107 ZJH 对上
            }
            if (bAll && std::find(vecOut.begin(), vecOut.end(), vecIdx) == vecOut.end()) vecOut.push_back(vecIdx);   // 20261107 ZJH 收下（同一对应只收一次）
        }
    }
    return vecOut;   // 20261107 ZJH 交回
}

// 20261107 ZJH 排格的结果
struct GridFind {
    std::vector<int> vecIdx;     // 20261107 ZJH 成功时：特征点（行优先）→ 候选点
    int  nBestCluster = 0;       // 20261107 ZJH 最大一片格有几个点（找不全时报「找到 N 个」）
    bool bTooMany = false;       // 20261107 ZJH 放得下不止一处（行列数填少了）
    bool bShapeMismatch = false; // 20261107 ZJH 点够多却放不下模板（排法对不上：行列数或板型）
    bool bColorMismatch = false; // 20261107 ZJH 棋盘格：放得下，但左上角方格颜色与「反色」不符
    bool bNoOrientation = false; // 20261107 ZJH T2 Halcon 风格圆点板：格认出来了，但看不出定向三角在哪个角（被挡住 / 反光），不猜方向
};

// 20261107 ZJH 在候选点里认出板：长出所有格片 → 大的先试模板 → 唯一一处放法 → 定方向。
// fnColor（棋盘格用，可空）：一种放法的颜色判定 +1 = 与「反色」相符、−1 = 不符、0 = 看不出
// 20261107 ZJH T2 fnOrient（Halcon 风格圆点板用，可空）：一种朝向的「原点旁是不是定向三角」得分（≈ 1 像三角、≈ 0 像底色）；
// 给了就按它定方向（得分最高且明显高过其余朝向），不给按「图上最靠左上的点为原点」
// 20261108 ZJH T3：长出候选点里的全部格片（findGrid 原来的前半段抽出来，认板型数行列也用）。
// 交回点数 ≥ nMinKeep 的格片、大的在前；*pBestCluster 写最大一片的点数（不论留没留）
std::vector<Lattice> growLattices(const std::vector<Cand>& vec, bool bArea, size_t nMinKeep, int* pBestCluster) {
    std::vector<Lattice> vecLat;                  // 20261107 ZJH 长出的格片（交回值）
    const int n = static_cast<int>(vec.size());   // 20261107 ZJH 候选点数
    *pBestCluster = 0;                            // 20261108 ZJH 缺省：一片也没有
    if (n < 4) { *pBestCluster = n > 0 ? 1 : 0; return vecLat; }   // 20261107 ZJH 太少：排不成格
    // 20261107 ZJH 桶边长：候选点外接框面积 / 点数 开方（均匀分布时的平均点距）
    double dMinX = 1e300, dMinY = 1e300, dMaxX = -1e300, dMaxY = -1e300;   // 20261107 ZJH 外接框
    for (const Cand& c : vec) { dMinX = std::min(dMinX, c.dCol); dMaxX = std::max(dMaxX, c.dCol); dMinY = std::min(dMinY, c.dRow); dMaxY = std::max(dMaxY, c.dRow); }
    const CandGrid grid(vec, std::sqrt(std::max(1.0, (dMaxX - dMinX) * (dMaxY - dMinY)) / n));   // 20261107 ZJH 建桶
    // 20261107 ZJH 每个点的起步格向量，按「像格点」的程度排种子顺序
    std::vector<Basis> vecBasis(static_cast<size_t>(n));   // 20261107 ZJH 起步格向量
    std::vector<int> vecOrder;                             // 20261107 ZJH 种子顺序
    for (int i = 0; i < n; ++i) {                          // 20261107 ZJH 逐点
        vecBasis[static_cast<size_t>(i)] = seedBasis(i, vec, grid.knn(i, kNeighbors), bArea);   // 20261107 ZJH 起步格向量
        if (vecBasis[static_cast<size_t>(i)].nScore >= 3) vecOrder.push_back(i);                 // 20261107 ZJH 至少像个格角才当种子
    }
    std::stable_sort(vecOrder.begin(), vecOrder.end(), [&vecBasis](int a, int b) {   // 20261107 ZJH 分高的先长（内部点长出整片）
        return vecBasis[static_cast<size_t>(a)].nScore > vecBasis[static_cast<size_t>(b)].nScore;
    });
    std::vector<char> vecVisited(static_cast<size_t>(n), 0);   // 20261107 ZJH 已经长进某片格的点不再当种子
    for (int s : vecOrder) {                                    // 20261107 ZJH 逐个种子
        if (vecVisited[static_cast<size_t>(s)]) continue;       // 20261107 ZJH 已在别的片里
        Lattice lat = growLattice(s, vecBasis[static_cast<size_t>(s)], vec, grid, bArea);   // 20261107 ZJH 长
        for (const auto& nd : lat.vecNodes) vecVisited[static_cast<size_t>(lat.mapCand.value(latKey(nd.first, nd.second)))] = 1;   // 20261107 ZJH 标记
        *pBestCluster = std::max(*pBestCluster, static_cast<int>(lat.vecNodes.size()));   // 20261107 ZJH 最大一片
        if (lat.vecNodes.size() >= nMinKeep) vecLat.push_back(std::move(lat));          // 20261107 ZJH 点数够的才留着
    }
    std::sort(vecLat.begin(), vecLat.end(), [](const Lattice& a, const Lattice& b) { return a.vecNodes.size() > b.vecNodes.size(); });   // 20261107 ZJH 大的在前
    return vecLat;   // 20261108 ZJH 交回
}

// 20261108 ZJH T3：同一处的几种朝向（对称板转 180°、方板转 90°）里挑原点：图上最靠左上的点（行 + 列最小），
// 并列（差不到半个像素）时取「行沿图像 x 增大」更正的那种（findGrid 原来的末段抽出来，认板型数行列也按这一条定朝向）
const std::vector<int>* pickTopLeft(const std::vector<std::vector<int>>& vecM, const std::vector<Cand>& vec) {
    const std::vector<int>* pBest = nullptr;   // 20261107 ZJH 选中的朝向
    double dBestKey = 0.0, dBestDir = 0.0;     // 20261107 ZJH 它的原点位置量与行方向量
    for (const auto& m : vecM) {               // 20261107 ZJH 逐种朝向
        const Cand& o = vec[static_cast<size_t>(m[0])];   // 20261107 ZJH 原点
        const Cand& o1 = vec[static_cast<size_t>(m[1])];  // 20261107 ZJH 行上第二个点
        const double dKey = o.dCol + o.dRow;              // 20261107 ZJH 越小越靠左上
        const double dLen = std::max(1e-9, std::hypot(o1.dCol - o.dCol, o1.dRow - o.dRow));   // 20261107 ZJH 行向长度
        const double dDir = (o1.dCol - o.dCol) / dLen;    // 20261107 ZJH 行方向与图像 x 的夹角余弦
        if (!pBest || dKey < dBestKey - 0.5 || (std::fabs(dKey - dBestKey) <= 0.5 && dDir > dBestDir)) {   // 20261107 ZJH 更靠左上，或并列时行向更正
            pBest = &m; dBestKey = dKey; dBestDir = dDir;  // 20261107 ZJH 记下
        }
    }
    return pBest;   // 20261108 ZJH 交回（vecM 空时为空指针）
}

GridFind findGrid(const std::vector<Cand>& vec, const Template& tpl, bool bArea, const std::function<int(const std::vector<int>&)>& fnColor,
                  const std::function<double(const std::vector<int>&)>& fnOrient = nullptr) {
    GridFind out;   // 20261107 ZJH 交回值
    // 20261108 ZJH T3：长格抽成 growLattices（点数够模板的才留着试模板，大的先试）
    const std::vector<Lattice> vecLat = growLattices(vec, bArea, tpl.vecLat.size(), &out.nBestCluster);
    for (const Lattice& lat : vecLat) {                         // 20261107 ZJH 逐片
        std::vector<std::vector<int>> vecM = matchTemplate(lat, tpl);   // 20261107 ZJH 所有放法
        if (vecM.empty()) { out.bShapeMismatch = true; continue; }      // 20261107 ZJH 点够却放不下：排法对不上
        if (fnColor) {                                                  // 20261107 ZJH 棋盘格：按左上角方格颜色筛
            std::vector<std::vector<int>> vecOk, vecUndecided;          // 20261107 ZJH 相符 / 看不出
            for (const auto& m : vecM) {                                // 20261107 ZJH 逐种放法
                const int v = fnColor(m);                               // 20261107 ZJH 颜色判定
                if (v > 0) vecOk.push_back(m);                          // 20261107 ZJH 相符
                else if (v == 0) vecUndecided.push_back(m);             // 20261107 ZJH 看不出
            }
            if (vecOk.empty() && vecUndecided.empty()) { out.bColorMismatch = true; continue; }   // 20261107 ZJH 全不符：反色没选对
            vecM = vecOk.empty() ? vecUndecided : vecOk;                // 20261107 ZJH 相符的优先
        }
        // 20261107 ZJH 不同放法若用到的点集不同 = 板在格里放得下不止一处（行列数填少了）：不猜
        std::vector<int> vecSet0 = vecM.front();                        // 20261107 ZJH 第一种放法的点集
        std::sort(vecSet0.begin(), vecSet0.end());                      // 20261107 ZJH 排序后比
        bool bOnePlace = true;                                          // 20261107 ZJH 只有一处
        for (const auto& m : vecM) {                                    // 20261107 ZJH 逐种放法
            std::vector<int> v = m;                                     // 20261107 ZJH 点集
            std::sort(v.begin(), v.end());                              // 20261107 ZJH 排序
            if (v != vecSet0) { bOnePlace = false; break; }             // 20261107 ZJH 另一处
        }
        if (!bOnePlace) { out.bTooMany = true; continue; }              // 20261107 ZJH 放得下不止一处
        if (fnOrient) {   // 20261107 ZJH T2：定向三角定方向——几种朝向各量一次原点旁的三角得分
            const std::vector<int>* pTri = nullptr;   // 20261107 ZJH 得分最高的朝向
            double dTop = -1e9, dSecond = -1e9;       // 20261107 ZJH 最高与次高得分
            for (const auto& m : vecM) {              // 20261107 ZJH 逐种朝向
                const double d = fnOrient(m);         // 20261107 ZJH 这种朝向原点旁像不像三角
                if (d > dTop) { dSecond = dTop; dTop = d; pTri = &m; }   // 20261107 ZJH 新的最高
                else if (d > dSecond) dSecond = d;                       // 20261107 ZJH 新的次高
            }
            // 20261107 ZJH 最高的要像三角（≥ 0.5），且明显高过次高（差 ≥ 0.3）：三角被挡住、反光或四个角都像底色时不猜
            if (!pTri || dTop < kTriangleMinScore || dTop - dSecond < kTriangleMinGap) { out.bNoOrientation = true; continue; }
            out.vecIdx = *pTri;   // 20261107 ZJH 选中
            return out;           // 20261107 ZJH 交回：认出来了
        }
        // 20261107 ZJH 同一处的几种朝向（对称板转 180°、方板转 90°）：原点取图上最靠左上的点（20261108 ZJH T3 抽成 pickTopLeft）
        out.vecIdx = *pickTopLeft(vecM, vec);   // 20261107 ZJH 选中（vecM 非空，必有一个）
        return out;            // 20261107 ZJH 交回：认出来了
    }
    return out;   // 20261107 ZJH 交回：没认出
}

// 20261107 ZJH 转成 8 位单通道（彩色取亮度、多通道取第一通道、非 8 位按最大值拉伸）
HImage toGrayByte(const HImage& hoIn) {
    HImage ho = hoIn;   // 20261107 ZJH 起点
    const Hlong nCh = ho.CountChannels()[0].L();   // 20261107 ZJH 通道数
    if (nCh == 3) ho = ho.Rgb1ToGray();             // 20261107 ZJH 彩色：亮度
    else if (nCh > 1) ho = ho.AccessChannel(1);     // 20261107 ZJH 多通道（帧组）：第一通道
    if (QString::fromUtf8(ho.GetImageType()[0].S().Text()) != QLatin1String("byte")) ho = ho.ScaleImageMax().ConvertImageType("byte");   // 20261107 ZJH 非 8 位：拉伸后转
    return ho;   // 20261107 ZJH 交回
}

// 20261107 ZJH 圆点斑块：分割 → 连通域 → 按面积 / 凸度 / 椭圆度筛 → 重心当粗圆心
struct Blobs {
    HRegion hoRegions;        // 20261107 ZJH 筛后的斑块（与 vecCand 的 nRegion 对应，1 起）
    std::vector<Cand> vecCand;   // 20261107 ZJH 候选点
};

// 20261107 ZJH nMethod：0 = 全局最大类间方差阈值；1、2 = 局部均值阈值（窗口为短边的 1/6、1/16，扛不均匀的光照 / 屏幕渐晕）
Blobs circleBlobs(const HImage& hoGray, Hlong nW, Hlong nH, bool bDarkFg, int nMethod, int nExpect) {
    Blobs out;   // 20261107 ZJH 交回值
    out.hoRegions.GenEmptyObj();   // 20261107 ZJH 零个区域（不是未初始化句柄）
    const char* szPol = bDarkFg ? "dark" : "light";   // 20261107 ZJH 前景比底暗还是亮
    HRegion hoSeg;   // 20261107 ZJH 前景
    if (nMethod == 0) {   // 20261107 ZJH 全局阈值
        HTuple htUsed;    // 20261107 ZJH 用到的阈值（不用）
        hoSeg = hoGray.BinaryThreshold(HString("max_separability"), HString(szPol), &htUsed);
    } else {              // 20261107 ZJH 局部阈值：比邻域均值暗 / 亮 kDynOffset 以上
        Hlong nM = std::min(nW, nH) / (nMethod == 1 ? 6 : 16);   // 20261107 ZJH 均值窗口
        nM = std::clamp<Hlong>(nM | 1, 15, 1001);                 // 20261107 ZJH 奇数、裁到合理范围
        hoSeg = hoGray.DynThreshold(hoGray.MeanImage(nM, nM), kDynOffset, szPol);   // 20261107 ZJH 局部阈值
    }
    const HRegion hoConn = hoSeg.Connection();   // 20261107 ZJH 连通域
    const Hlong nObj = hoConn.CountObj();        // 20261107 ZJH 个数
    if (nObj < 1) return out;                    // 20261107 ZJH 没有前景
    HTuple htRow, htCol, htRb, htPhi, htR1, htC1, htR2, htC2;   // 20261107 ZJH 特征
    const HTuple htArea = hoConn.AreaCenter(&htRow, &htCol).TupleReal();   // 20261107 ZJH 面积与重心
    const HTuple htRa = hoConn.EllipticAxis(&htRb, &htPhi);                // 20261107 ZJH 等效椭圆半轴
    const HTuple htConv = hoConn.Convexity();                              // 20261107 ZJH 凸度
    hoConn.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);                 // 20261107 ZJH 外接框（贴图边的是不全的圆）
    const double dMaxArea = static_cast<double>(nW) * static_cast<double>(nH) / std::max(2, 2 * nExpect);   // 20261107 ZJH 一个圆点不可能比这还大
    HTuple htKeep;   // 20261107 ZJH 留下的序号（1 起）
    for (Hlong k = 0; k < nObj; ++k) {   // 20261107 ZJH 逐个连通域
        const double dArea = htArea[k].D();   // 20261107 ZJH 面积
        if (dArea < kMinBlobArea || dArea > dMaxArea) continue;   // 20261107 ZJH 太小（噪声）/ 太大（边框、背景）
        if (htR1[k].L() <= 0 || htC1[k].L() <= 0 || htR2[k].L() >= nH - 1 || htC2[k].L() >= nW - 1) continue;   // 20261107 ZJH 贴图边：圆不全、重心偏
        if (htConv[k].D() < kMinConvexity) continue;   // 20261107 ZJH 不够凸：粘连 / 边框 / 杂物
        const double dRa = htRa[k].D(), dRb = htRb[k].D();   // 20261107 ZJH 半轴
        if (!(dRb > 0.5) || dRa / dRb > kMaxAnisometry) continue;   // 20261107 ZJH 太扁
        const double dFill = dArea / (kPi * dRa * dRb);       // 20261107 ZJH 与等效椭圆的面积比
        if (dFill < kFillLo || dFill > kFillHi) continue;     // 20261107 ZJH 不像椭圆
        htKeep.Append(HTuple(k + 1));                          // 20261107 ZJH 留下
        Cand c;                                                // 20261107 ZJH 候选点
        c.dRow = htRow[k].D();                                 // 20261107 ZJH 重心行
        c.dCol = htCol[k].D();                                 // 20261107 ZJH 重心列
        c.dArea = dArea;                                       // 20261107 ZJH 面积
        c.nRegion = static_cast<Hlong>(out.vecCand.size()) + 1;   // 20261107 ZJH 在筛后组里的序号
        out.vecCand.push_back(c);                              // 20261107 ZJH 收下
    }
    if (!out.vecCand.empty()) out.hoRegions = hoConn.SelectObj(htKeep);   // 20261107 ZJH 筛后的斑块
    return out;   // 20261107 ZJH 交回
}

// 20261107 ZJH 圆心细化：覆盖率加权重心。每个圆在斑块外扩一圈的窗口里，像素权重 = (灰度 − 底色) / (前景 − 底色) 裁到 [0, 1]，
// 抗锯齿的边缘像素按覆盖率计——对称的灰度过渡不改变重心（AlignSim 的说法），比二值重心准一个量级。
// 底色取窗口外一圈环带的均值、前景取斑块往里收一圈的均值；窗口与环带都不越过到邻圆的一半间隙
// 20261107 ZJH pArea：每个圆的覆盖面积（权重和，px²；没细化的取分割面积）——量实测直径比用
void refineCircleCenters(const HImage& hoGray, const Blobs& blobs, const std::vector<int>& vecIdx, std::vector<double>* pRow, std::vector<double>* pCol,
                         std::vector<double>* pArea) {
    const size_t nF = vecIdx.size();   // 20261107 ZJH 特征点数
    pRow->assign(nF, 0.0);             // 20261107 ZJH 交回的行
    pCol->assign(nF, 0.0);             // 20261107 ZJH 交回的列
    pArea->assign(nF, 0.0);            // 20261107 ZJH 交回的面积
    for (size_t f = 0; f < nF; ++f) {  // 20261107 ZJH 逐个圆
        const Cand& c = blobs.vecCand[static_cast<size_t>(vecIdx[f])];   // 20261107 ZJH 这个圆
        (*pRow)[f] = c.dRow;           // 20261107 ZJH 缺省：分割重心
        (*pCol)[f] = c.dCol;
        (*pArea)[f] = c.dArea;         // 20261107 ZJH 缺省：分割面积
        double dSpace = 1e300;         // 20261107 ZJH 到最近的另一个圆心
        for (size_t g = 0; g < nF; ++g) {   // 20261107 ZJH 逐个别的圆
            if (g == f) continue;           // 20261107 ZJH 不比自己
            const Cand& o = blobs.vecCand[static_cast<size_t>(vecIdx[g])];   // 20261107 ZJH 另一个圆
            dSpace = std::min(dSpace, std::hypot(o.dCol - c.dCol, o.dRow - c.dRow));   // 20261107 ZJH 更近
        }
        const double dReq = std::sqrt(c.dArea / kPi);   // 20261107 ZJH 等效半径
        const double dGap = dSpace - 2.0 * dReq;        // 20261107 ZJH 到邻圆的间隙
        if (dGap < 3.0) continue;                       // 20261107 ZJH 间隙太窄（直径比接近 1）：放不下环带，用分割重心
        try {
            const HRegion hoR = blobs.hoRegions.SelectObj(c.nRegion);   // 20261107 ZJH 这个斑块
            const double dIn = std::clamp(0.3 * dReq, 1.0, std::max(1.0, 0.35 * dGap));   // 20261107 ZJH 窗口外扩（盖住抗锯齿与分割误差）
            const HRegion hoWin = hoR.DilationCircle(dIn + 0.5);                          // 20261107 ZJH 加权窗口
            const double dOut = std::min(dIn + 0.5 + std::max(1.5, std::min(3.0, 0.25 * dGap)), std::max(dIn + 1.5, 0.45 * dGap));   // 20261107 ZJH 环带外沿（不过半个间隙）
            const HRegion hoRing = hoR.DilationCircle(dOut).Difference(hoWin);            // 20261107 ZJH 底色环带
            HRegion hoCore = hoR.ErosionCircle(std::min(2.0, std::max(0.5, 0.3 * dReq))); // 20261107 ZJH 前景内核
            HTuple htAr, htAc;                                                            // 20261107 ZJH 面积重心（只要面积）
            if (hoCore.AreaCenter(&htAr, &htAc)[0].D() < 1.0) hoCore = hoR;              // 20261107 ZJH 收没了：用整个斑块
            if (hoRing.AreaCenter(&htAr, &htAc)[0].D() < 1.0) continue;                  // 20261107 ZJH 没有环带：用分割重心
            HTuple htDev;                                                                 // 20261107 ZJH 标准差（不用）
            const double dBg = hoRing.Intensity(hoGray, &htDev)[0].D();                   // 20261107 ZJH 底色
            const double dFg = hoCore.Intensity(hoGray, &htDev)[0].D();                   // 20261107 ZJH 前景
            if (std::fabs(dFg - dBg) < kMinContrast) continue;                           // 20261107 ZJH 对比太低：用分割重心
            HTuple htR, htC;                                                              // 20261107 ZJH 窗口像素
            hoWin.GetRegionPoints(&htR, &htC);
            const HTuple htG = hoGray.GetGrayval(htR, htC).TupleReal();                   // 20261107 ZJH 灰度
            const HTuple htRr = htR.TupleReal(), htCr = htC.TupleReal();                  // 20261107 ZJH 行列转实数
            double dSw = 0.0, dSr = 0.0, dSc = 0.0;                                       // 20261107 ZJH 权重和、加权行、加权列
            for (Hlong k = 0; k < htG.Length(); ++k) {                                    // 20261107 ZJH 逐像素
                const double w = std::clamp((htG[k].D() - dBg) / (dFg - dBg), 0.0, 1.0);  // 20261107 ZJH 覆盖率
                dSw += w; dSr += w * htRr[k].D(); dSc += w * htCr[k].D();                 // 20261107 ZJH 累加
            }
            if (dSw > 0.0) { (*pRow)[f] = dSr / dSw; (*pCol)[f] = dSc / dSw; (*pArea)[f] = dSw; }   // 20261107 ZJH 加权重心与覆盖面积
        } catch (HException&) {}   // 20261107 ZJH 细化失败：用分割重心
    }
}

// 20261107 ZJH 鞍点候选（棋盘格内角点）：saddle_points_sub_pix 亚像素，去重、去掉贴图边的
std::vector<Cand> saddleCands(const HImage& hoGray, Hlong nW, Hlong nH, double dSigma) {
    std::vector<Cand> vec;   // 20261107 ZJH 交回值
    HTuple htRow, htCol;     // 20261107 ZJH 鞍点
    hoGray.SaddlePointsSubPix(HString("facet"), dSigma, kSaddleThreshold, &htRow, &htCol);   // 20261107 ZJH 找鞍点
    for (Hlong k = 0; k < htRow.Length(); ++k) {   // 20261107 ZJH 逐个
        const double r = htRow[k].D(), c = htCol[k].D();   // 20261107 ZJH 位置
        if (r < 3.0 || c < 3.0 || r > nH - 4.0 || c > nW - 4.0) continue;   // 20261107 ZJH 贴图边：不可靠
        bool bDup = false;   // 20261107 ZJH 与已收的重了
        for (const Cand& o : vec) if (std::hypot(o.dRow - r, o.dCol - c) < kDupRadius) { bDup = true; break; }   // 20261107 ZJH 同一个角点的第二个响应
        if (bDup) continue;  // 20261107 ZJH 丢掉
        Cand cd;             // 20261107 ZJH 收下
        cd.dRow = r;
        cd.dCol = c;
        vec.push_back(cd);
        if (static_cast<int>(vec.size()) > kMaxCandidates) break;   // 20261107 ZJH 满屏鞍点：不再收
    }
    return vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH 棋盘格角点细化：梯度正交法（窗口里每个像素的灰度梯度都应垂直于「像素 → 角点」连线，最小二乘解角点
// q = (Σ g·gᵀ)⁻¹ · Σ g·gᵀ·p，迭代 3 次）。saddle_points_sub_pix 的 facet 档在合成图上单点最大约 0.06 px，细化后与圆心同一量级。
// 窗口半宽取到最近邻角点距离的 0.4（不碰邻角），梯度在 3×3 高斯平滑后的图上按中心差分取
void refineChessCorners(const HImage& hoGray, const std::vector<Cand>& vec, const std::vector<int>& vecIdx, std::vector<double>* pRow, std::vector<double>* pCol) {
    const size_t nF = vecIdx.size();   // 20261107 ZJH 角点数
    pRow->assign(nF, 0.0);             // 20261107 ZJH 交回的行
    pCol->assign(nF, 0.0);             // 20261107 ZJH 交回的列
    Hlong nW = 0, nH = 0;              // 20261107 ZJH 图幅
    hoGray.GetImageSize(&nW, &nH);
    const HImage hoSmooth = hoGray.GaussFilter(3);   // 20261107 ZJH 轻平滑压噪声（中心差分对噪声敏感）
    for (size_t f = 0; f < nF; ++f) {   // 20261107 ZJH 逐个角点
        const Cand& c = vec[static_cast<size_t>(vecIdx[f])];   // 20261107 ZJH 鞍点位置
        double qr = c.dRow, qc = c.dCol;                        // 20261107 ZJH 当前估计
        (*pRow)[f] = qr;                                        // 20261107 ZJH 缺省：鞍点
        (*pCol)[f] = qc;
        double dNear = 1e300;   // 20261107 ZJH 最近邻角点距离
        for (size_t g = 0; g < nF; ++g) {   // 20261107 ZJH 逐个别的角点
            if (g == f) continue;           // 20261107 ZJH 不比自己
            const Cand& o = vec[static_cast<size_t>(vecIdx[g])];   // 20261107 ZJH 另一个
            dNear = std::min(dNear, std::hypot(o.dCol - c.dCol, o.dRow - c.dRow));   // 20261107 ZJH 更近
        }
        const int nHalf = static_cast<int>(std::clamp(0.4 * dNear, 3.0, 20.0));   // 20261107 ZJH 窗口半宽
        try {
            for (int nIter = 0; nIter < 3; ++nIter) {   // 20261107 ZJH 迭代（窗口跟着估计走）
                const int r0 = static_cast<int>(std::lround(qr)), c0 = static_cast<int>(std::lround(qc));   // 20261107 ZJH 窗口中心
                if (r0 - nHalf - 1 < 0 || c0 - nHalf - 1 < 0 || r0 + nHalf + 1 >= nH || c0 + nHalf + 1 >= nW) break;   // 20261107 ZJH 窗口出图：不细化
                const int nSide = 2 * nHalf + 3;   // 20261107 ZJH 取灰度的方块边长（窗口外扩 1 圈给差分用）
                std::vector<double> vecR, vecC;    // 20261107 ZJH 方块像素坐标
                vecR.reserve(static_cast<size_t>(nSide * nSide)); vecC.reserve(static_cast<size_t>(nSide * nSide));
                for (int dr = -nHalf - 1; dr <= nHalf + 1; ++dr) for (int dc = -nHalf - 1; dc <= nHalf + 1; ++dc) { vecR.push_back(r0 + dr); vecC.push_back(c0 + dc); }   // 20261107 ZJH 逐像素
                const HTuple htG = hoSmooth.GetGrayval(HTuple(vecR.data(), static_cast<Hlong>(vecR.size())), HTuple(vecC.data(), static_cast<Hlong>(vecC.size()))).TupleReal();   // 20261107 ZJH 灰度
                auto fnG = [&](int dr, int dc) { return htG[static_cast<Hlong>((dr + nHalf + 1) * nSide + (dc + nHalf + 1))].D(); };   // 20261107 ZJH 方块里取灰度
                double a = 0.0, b = 0.0, d = 0.0, br = 0.0, bc = 0.0;   // 20261107 ZJH Σ g gᵀ（[a b; b d]）与 Σ g gᵀ p
                for (int dr = -nHalf; dr <= nHalf; ++dr) {          // 20261107 ZJH 窗口内逐行
                    for (int dc = -nHalf; dc <= nHalf; ++dc) {      // 20261107 ZJH 逐列
                        if (dr * dr + dc * dc > nHalf * nHalf) continue;   // 20261107 ZJH 圆形窗口
                        const double gx = 0.5 * (fnG(dr, dc + 1) - fnG(dr, dc - 1));   // 20261107 ZJH 列向梯度
                        const double gy = 0.5 * (fnG(dr + 1, dc) - fnG(dr - 1, dc));   // 20261107 ZJH 行向梯度
                        const double pr = r0 + dr, pc = c0 + dc;    // 20261107 ZJH 像素位置
                        a += gy * gy; b += gy * gx; d += gx * gx;   // 20261107 ZJH 累加 g gᵀ（行在前）
                        br += gy * gy * pr + gy * gx * pc;          // 20261107 ZJH 累加 g gᵀ p 的行分量
                        bc += gy * gx * pr + gx * gx * pc;          // 20261107 ZJH 列分量
                    }
                }
                const double det = a * d - b * b;   // 20261107 ZJH 行列式
                if (!(det > 1e-9 * (a + d) * (a + d))) break;   // 20261107 ZJH 退化（只有一个方向的边）：不细化
                const double nr = (d * br - b * bc) / det, nc = (a * bc - b * br) / det;   // 20261107 ZJH 解 2×2
                if (std::hypot(nr - c.dRow, nc - c.dCol) > 0.5 * nHalf) break;   // 20261107 ZJH 跑远了：不信
                const double dMove = std::hypot(nr - qr, nc - qc);   // 20261107 ZJH 本轮挪了多少
                qr = nr; qc = nc;                                    // 20261107 ZJH 更新
                (*pRow)[f] = qr; (*pCol)[f] = qc;                    // 20261107 ZJH 记下
                if (dMove < 0.01) break;                             // 20261107 ZJH 收敛
            }
        } catch (HException&) {}   // 20261107 ZJH 细化失败：用鞍点
    }
}

// 20261107 ZJH 棋盘格一种放法的颜色判定：内部方格（相邻四个内角点围成）里，(i + j) 为偶数的应是图案色（左上角方格为黑，反色为白）。
// 交回 +1 相符、−1 不符、0 看不出（对比太低）
int chessColorVerdict(const HImage& hoGray, const std::vector<Cand>& vec, const std::vector<int>& vecIdx, int nPerRow, int nRowsF, bool bInvert) {
    std::vector<double> vecR, vecC;   // 20261107 ZJH 取样点
    std::vector<int> vecSign;         // 20261107 ZJH 每个方格的符号（+1 应是图案色）
    for (int i = 0; i + 1 < nRowsF; ++i) {        // 20261107 ZJH 逐行内部方格
        for (int j = 0; j + 1 < nPerRow; ++j) {   // 20261107 ZJH 逐个
            const Cand* p[4] = {&vec[static_cast<size_t>(vecIdx[static_cast<size_t>(i * nPerRow + j)])], &vec[static_cast<size_t>(vecIdx[static_cast<size_t>(i * nPerRow + j + 1)])],
                                &vec[static_cast<size_t>(vecIdx[static_cast<size_t>((i + 1) * nPerRow + j)])], &vec[static_cast<size_t>(vecIdx[static_cast<size_t>((i + 1) * nPerRow + j + 1)])]};   // 20261107 ZJH 四个角
            const double cr = 0.25 * (p[0]->dRow + p[1]->dRow + p[2]->dRow + p[3]->dRow);   // 20261107 ZJH 方格中心行
            const double cc = 0.25 * (p[0]->dCol + p[1]->dCol + p[2]->dCol + p[3]->dCol);   // 20261107 ZJH 方格中心列
            vecR.push_back(cr); vecC.push_back(cc);   // 20261107 ZJH 中心取一点
            for (const Cand* q : p) { vecR.push_back(0.5 * (cr + q->dRow)); vecC.push_back(0.5 * (cc + q->dCol)); }   // 20261107 ZJH 中心到四角的中点各取一点
            vecSign.push_back(((i + j) % 2 == 0) ? 1 : -1);   // 20261107 ZJH 偶数格应是图案色
        }
    }
    if (vecSign.empty()) return 0;   // 20261107 ZJH 没有内部方格：看不出
    const HTuple htG = hoGray.GetGrayvalInterpolated(HTuple(vecR.data(), static_cast<Hlong>(vecR.size())),
                                                     HTuple(vecC.data(), static_cast<Hlong>(vecC.size())), HString("bilinear")).TupleReal();   // 20261107 ZJH 取灰度
    double dMean = 0.0;   // 20261107 ZJH 全部方格均值
    std::vector<double> vecSq(vecSign.size(), 0.0);   // 20261107 ZJH 每个方格的均值
    for (size_t s = 0; s < vecSign.size(); ++s) {     // 20261107 ZJH 逐格
        for (int t = 0; t < 5; ++t) vecSq[s] += htG[static_cast<Hlong>(s * 5 + static_cast<size_t>(t))].D() / 5.0;   // 20261107 ZJH 5 点平均
        dMean += vecSq[s] / static_cast<double>(vecSign.size());   // 20261107 ZJH 累加
    }
    double dScore = 0.0, dSpread = 0.0;   // 20261107 ZJH 带符号偏差均值、偏差绝对值均值
    for (size_t s = 0; s < vecSign.size(); ++s) {   // 20261107 ZJH 逐格
        dScore += vecSign[s] * (vecSq[s] - dMean) / static_cast<double>(vecSign.size());   // 20261107 ZJH 偶数格暗 → 负
        dSpread += std::fabs(vecSq[s] - dMean) / static_cast<double>(vecSign.size());       // 20261107 ZJH 对比量级
    }
    if (dSpread < kMinContrast || std::fabs(dScore) < 0.5 * dSpread) return 0;   // 20261107 ZJH 对比太低 / 格色不随奇偶交替：看不出
    const bool bEvenDark = dScore < 0.0;   // 20261107 ZJH 偶数格比奇数格暗
    return (bEvenDark == !bInvert) ? 1 : -1;   // 20261107 ZJH 不反色要偶数格暗，反色要偶数格亮
}

// 20261107 ZJH 排好行列的结果写成检测结果（行优先，板格坐标 × 格距）
void fillDetection(const CalibGridBoardSpec& spec, const Template& tpl, const std::vector<double>& vecRow, const std::vector<double>& vecCol, CalibBoardDetection* pOut) {
    pOut->vecCorners.clear();   // 20261107 ZJH 重来
    for (size_t f = 0; f < tpl.vecCell.size(); ++f) {   // 20261107 ZJH 逐个特征点
        CalibBoardCorner c;                              // 20261107 ZJH 一个点
        c.dRow = vecRow[f];                              // 20261107 ZJH 亚像素行
        c.dCol = vecCol[f];                              // 20261107 ZJH 亚像素列
        c.nCellX = tpl.vecCell[f].first;                 // 20261107 ZJH 板格 X
        c.nCellY = tpl.vecCell[f].second;                // 20261107 ZJH 板格 Y
        c.dXMm = c.nCellX * spec.dPitchMm;               // 20261107 ZJH 物理 X
        c.dYMm = c.nCellY * spec.dPitchMm;               // 20261107 ZJH 物理 Y
        pOut->vecCorners.push_back(c);                   // 20261107 ZJH 收下
    }
    // 20261107 ZJH 实测格距（px）：同行相邻两个特征点距离的中位数（非对称板同行相邻是 2 格，折半）
    std::vector<double> vecD;   // 20261107 ZJH 相邻距离
    for (int i = 0; i < tpl.nRowsF; ++i) for (int j = 0; j + 1 < tpl.nPerRow; ++j) {
        const CalibBoardCorner& a = pOut->vecCorners[static_cast<size_t>(i * tpl.nPerRow + j)];       // 20261107 ZJH 这一个
        const CalibBoardCorner& b = pOut->vecCorners[static_cast<size_t>(i * tpl.nPerRow + j + 1)];   // 20261107 ZJH 右边一个
        vecD.push_back(std::hypot(a.dCol - b.dCol, a.dRow - b.dRow) / (b.nCellX - a.nCellX));        // 20261107 ZJH 折成一格
    }
    if (!vecD.empty()) {   // 20261107 ZJH 有相邻对
        std::nth_element(vecD.begin(), vecD.begin() + static_cast<std::ptrdiff_t>(vecD.size() / 2), vecD.end());   // 20261107 ZJH 中位数
        pOut->dCellPitchPx = vecD[vecD.size() / 2];   // 20261107 ZJH 记下
    }
}

// 20261107 ZJH 实测直径比：每个圆的覆盖面积折成直径，除以该处局部格距（同行邻点与下一行同列点张成的平行四边形面积 / 它的板格面积，开方），取中位数。
// 面积比在局部仿射下不变，所以倾斜的图也量得准
double measuredDiameterRatio(const Template& tpl, const CalibBoardDetection& det, const std::vector<double>& vecArea) {
    std::vector<double> vecRatio;   // 20261107 ZJH 每个圆的直径比
    for (int i = 0; i < tpl.nRowsF; ++i) {        // 20261107 ZJH 逐行
        for (int j = 0; j < tpl.nPerRow; ++j) {   // 20261107 ZJH 逐个
            const int f = i * tpl.nPerRow + j;                                  // 20261107 ZJH 这个圆
            const int g = i * tpl.nPerRow + (j + 1 < tpl.nPerRow ? j + 1 : j - 1);   // 20261107 ZJH 同行邻点
            const int h = (i + 1 < tpl.nRowsF ? i + 1 : i - 1) * tpl.nPerRow + j;    // 20261107 ZJH 下一行（末行取上一行）同列点
            const CalibBoardCorner& pf = det.vecCorners[static_cast<size_t>(f)];    // 20261107 ZJH 三个点
            const CalibBoardCorner& pg = det.vecCorners[static_cast<size_t>(g)];
            const CalibBoardCorner& ph = det.vecCorners[static_cast<size_t>(h)];
            const double dCrossPx = std::fabs((pg.dCol - pf.dCol) * (ph.dRow - pf.dRow) - (pg.dRow - pf.dRow) * (ph.dCol - pf.dCol));   // 20261107 ZJH 像素平行四边形面积
            const double dCrossCell = std::fabs(static_cast<double>((pg.nCellX - pf.nCellX) * (ph.nCellY - pf.nCellY) - (pg.nCellY - pf.nCellY) * (ph.nCellX - pf.nCellX)));   // 20261107 ZJH 板格面积
            if (!(dCrossPx > 0.0) || !(dCrossCell > 0.0)) continue;            // 20261107 ZJH 退化：跳过
            const double dPitchPx = std::sqrt(dCrossPx / dCrossCell);           // 20261107 ZJH 局部格距（px）
            vecRatio.push_back(2.0 * std::sqrt(vecArea[static_cast<size_t>(f)] / kPi) / dPitchPx);   // 20261107 ZJH 直径 / 格距
        }
    }
    if (vecRatio.empty()) return 0.0;   // 20261107 ZJH 量不了
    std::nth_element(vecRatio.begin(), vecRatio.begin() + static_cast<std::ptrdiff_t>(vecRatio.size() / 2), vecRatio.end());   // 20261107 ZJH 中位数
    return vecRatio[vecRatio.size() / 2];   // 20261107 ZJH 交回
}

// 20261107 ZJH T2 Halcon 风格圆点板：一种朝向（m 行优先、每行 nPerRow 个）的原点旁是不是定向三角——原点圆心沿行、列两条格向量各往外退 0.7 格取样（中位数），
// 按 (取样 − 底色) / (圆点色 − 底色) 归一（底色取原点与行上邻点的中点，圆点色取原点圆心），反色也一样。像三角 ≈ 1、像底色 ≈ 0；有一点出图算 0
// 20261108 ZJH T3：原来是 detect 里的 lambda，抽出来给认板型（calibSurveyCircleGrid）共用
double triangleScore(const HImage& hoGray, Hlong nW, Hlong nH, const std::vector<Cand>& vecCand, const std::vector<int>& m, int nPerRow) {
    const Cand& p0 = vecCand[static_cast<size_t>(m[0])];                          // 20261107 ZJH 原点
    const Cand& p1 = vecCand[static_cast<size_t>(m[1])];                          // 20261107 ZJH 行上第二个
    const Cand& pc = vecCand[static_cast<size_t>(m[static_cast<size_t>(nPerRow)])];   // 20261107 ZJH 下一行第一个
    const double ax = p1.dCol - p0.dCol, ay = p1.dRow - p0.dRow;   // 20261107 ZJH 行向格向量
    const double bx = pc.dCol - p0.dCol, by = pc.dRow - p0.dRow;   // 20261107 ZJH 列向格向量
    const double sx = p0.dCol - kTriangleBack * (ax + bx), sy = p0.dRow - kTriangleBack * (ay + by);   // 20261107 ZJH 三角取样中心
    HTuple htR, htC;   // 20261107 ZJH 取样点：三角 5 点、圆点色 1 点、底色 1 点
    const double arrD[5][2] = {{0, 0}, {kTriangleSample, 0}, {-kTriangleSample, 0}, {0, kTriangleSample}, {0, -kTriangleSample}};
    for (const auto& d : arrD) { htR.Append(HTuple(sy + d[0] * ay + d[1] * by)); htC.Append(HTuple(sx + d[0] * ax + d[1] * bx)); }
    htR.Append(HTuple(p0.dRow)); htC.Append(HTuple(p0.dCol));                              // 20261107 ZJH 圆点色
    htR.Append(HTuple(p0.dRow + 0.5 * ay)); htC.Append(HTuple(p0.dCol + 0.5 * ax));        // 20261107 ZJH 底色（两圆之间）
    for (Hlong k = 0; k < htR.Length(); ++k) {   // 20261107 ZJH 有一点出图：这种朝向看不了，算 0
        if (htR[k].D() < 0.0 || htC[k].D() < 0.0 || htR[k].D() > nH - 1.0 || htC[k].D() > nW - 1.0) return 0.0;
    }
    const HTuple htG = hoGray.GetGrayvalInterpolated(htR, htC, HString("bilinear")).TupleReal();   // 20261107 ZJH 取灰度
    std::array<double, 5> arrS = {htG[0].D(), htG[1].D(), htG[2].D(), htG[3].D(), htG[4].D()};   // 20261107 ZJH 三角处 5 点
    std::nth_element(arrS.begin(), arrS.begin() + 2, arrS.end());                              // 20261107 ZJH 中位数
    const double dFg = htG[5].D(), dBg = htG[6].D();                                          // 20261107 ZJH 圆点色、底色
    if (std::fabs(dFg - dBg) < kMinContrast) return 0.0;                                      // 20261107 ZJH 没对比：看不出
    return (arrS[2] - dBg) / (dFg - dBg);                                                     // 20261107 ZJH 像三角 ≈ 1、像底色 ≈ 0
}

// 20261108 ZJH T3 认板型：一片格整块（点数正好）排成「每行 c 个 × r 行」的哪一种——对称排布（方格网）或 AlignSim 非对称（交错）。
// 试遍 c·r = 点数的全部 (c, r)（c、r ≥ nMin），模板整块放得下的都收；行列互换都放得下（方格网转 90°）时取「行」更接近图像水平的那一种
//（行向 = 按 pickTopLeft 定的原点到行上第二个点，与图像 x 轴夹角余弦的绝对值大的）——AlignSim「列数 × 行数」口径，照图像方向数。
// 交回是否排得成；排得成时 *pCols / *pRows 写列数、行数，*pIdx 写那种放法（行优先的候选下标，原点 = 图上最靠左上的点）
bool fitWholeLattice(const Lattice& lat, const std::vector<Cand>& vec, CalibGridBoardType eType, int nMin, int* pCols, int* pRows, std::vector<int>* pIdx) {
    const int nAll = static_cast<int>(lat.vecNodes.size());   // 20261108 ZJH 这一片的点数
    double dBestCos = -1.0;                                    // 20261108 ZJH 已收那种的行向水平程度（越大越水平）
    bool bAny = false;                                         // 20261108 ZJH 排得成没有
    for (int c = nMin; c <= nAll / std::max(1, nMin); ++c) {   // 20261108 ZJH 逐个每行个数
        if (nAll % c != 0 || nAll / c < nMin) continue;        // 20261108 ZJH 除不尽 / 行数太少：不是这种
        CalibGridBoardSpec spec;                               // 20261108 ZJH 试的规格（只用板型与行列数建模板）
        spec.eType = eType;                                    // 20261108 ZJH 对称（方格网）或非对称（交错）
        spec.nCols = c;                                        // 20261108 ZJH 每行 c 个
        spec.nRows = nAll / c;                                 // 20261108 ZJH r 行
        const std::vector<std::vector<int>> vecM = matchTemplate(lat, makeTemplate(spec));   // 20261108 ZJH 整块放得下的放法
        if (vecM.empty()) continue;                            // 20261108 ZJH 放不下：不是这个形状
        const std::vector<int>* pM = pickTopLeft(vecM, vec);   // 20261108 ZJH 按图上方向定原点（同检测器）
        const Cand& o = vec[static_cast<size_t>((*pM)[0])];    // 20261108 ZJH 原点
        const Cand& o1 = vec[static_cast<size_t>((*pM)[1])];   // 20261108 ZJH 行上第二个点
        const double dCos = std::fabs(o1.dCol - o.dCol) / std::max(1e-9, std::hypot(o1.dCol - o.dCol, o1.dRow - o.dRow));   // 20261108 ZJH 行向与图像 x 夹角余弦的绝对值
        if (!bAny || dCos > dBestCos + 1e-9) {                 // 20261108 ZJH 第一种，或行向更水平：收下
            bAny = true; dBestCos = dCos;                      // 20261108 ZJH 记下
            *pCols = spec.nCols; *pRows = spec.nRows; *pIdx = *pM;   // 20261108 ZJH 写出
        }
    }
    return bAny;   // 20261108 ZJH 交回
}

// 20261108 ZJH T3 认板型：一片圆点方格网 c × r 是不是 Halcon 风格圆点板——两种行列取法（c × r、r × c）各在全部放法里量原点旁的三角，
// 最高分像三角（≥ kTriangleMinScore）且明显高过次高（差 ≥ kTriangleMinGap）才算（同检测器 findGrid 的判据）。
// 三角定得出原点与行向（板的 x 方向），所以列 × 行按板自己的口径（gen_caltab 的 XNum × YNum），不按图像方向。交回认没认出；认出写 *pCols / *pRows
bool latticeTriangle(const Lattice& lat, const std::vector<Cand>& vec, const HImage& hoGray, Hlong nW, Hlong nH, int c, int r, int* pCols, int* pRows) {
    double dTopAll = -1e9;   // 20261108 ZJH 两种取法里最高的那一分
    bool bOk = false;        // 20261108 ZJH 认出没有
    for (int k = 0; k < 2; ++k) {   // 20261108 ZJH 两种行列取法
        const int nC = k == 0 ? c : r, nR = k == 0 ? r : c;   // 20261108 ZJH 这一种的每行个数、行数
        if (k == 1 && c == r) break;                           // 20261108 ZJH 方板：两种一样，试一次
        CalibGridBoardSpec spec;                               // 20261108 ZJH 只用来建模板
        spec.eType = CalibGridBoardType::CircleSymmetric;      // 20261108 ZJH 方格网
        spec.nCols = nC;                                       // 20261108 ZJH 每行个数
        spec.nRows = nR;                                       // 20261108 ZJH 行数
        const std::vector<std::vector<int>> vecM = matchTemplate(lat, makeTemplate(spec));   // 20261108 ZJH 全部放法（四个角各一种）
        double dTop = -1e9, dSecond = -1e9;                    // 20261108 ZJH 最高与次高
        for (const auto& m : vecM) {                           // 20261108 ZJH 逐种放法
            const double d = triangleScore(hoGray, nW, nH, vec, m, nC);   // 20261108 ZJH 这种放法原点旁像不像三角
            if (d > dTop) { dSecond = dTop; dTop = d; }        // 20261108 ZJH 新的最高
            else if (d > dSecond) dSecond = d;                 // 20261108 ZJH 新的次高
        }
        if (dTop >= kTriangleMinScore && dTop - dSecond >= kTriangleMinGap && dTop > dTopAll) {   // 20261108 ZJH 像三角、分得清、比另一种取法更像
            dTopAll = dTop; bOk = true; *pCols = nC; *pRows = nR;   // 20261108 ZJH 记下
        }
    }
    return bOk;   // 20261108 ZJH 交回
}

// 20261107 ZJH 找不全时的人话原因
QString notFoundReason(const CalibGridBoardSpec& spec, const GridFind& gf, int nCand, bool bOtherPolarityOk) {
    const int nExpect = calibGridBoardPointCount(spec);   // 20261107 ZJH 应有的点数
    const bool bChess = (spec.eType == CalibGridBoardType::Chessboard);   // 20261107 ZJH 棋盘格说角点
    // 20261107 ZJH 「10 列 × 7 行」或「内角点 9 × 6」
    const QString strShape = bChess ? QCoreApplication::translate("CalibGridBoard", "内角点 %1 × %2").arg(spec.nCols - 1).arg(spec.nRows - 1)
                                    : QCoreApplication::translate("CalibGridBoard", "%1 列 × %2 行").arg(spec.nCols).arg(spec.nRows);
    const QString strWhat = bChess ? QCoreApplication::translate("CalibGridBoard", "角点") : QCoreApplication::translate("CalibGridBoard", "圆点");   // 20261107 ZJH 点叫什么
    if (bOtherPolarityOk) {   // 20261107 ZJH 反过来能找全：反色没选对
        return QCoreApplication::translate("CalibGridBoard", "按当前「反色」设置只找到 %1 个排成格的%2，反过来能找全 %3 个（%4）：反色没选对——%5")
            .arg(gf.nBestCluster).arg(strWhat).arg(nExpect).arg(strShape)
            .arg(spec.bInvert ? QCoreApplication::translate("CalibGridBoard", "这块板是黑点白底，把「反色」去掉")
                              : QCoreApplication::translate("CalibGridBoard", "这块板是白点黑底，勾上「反色」"));
    }
    if (gf.bColorMismatch) {   // 20261107 ZJH 棋盘格：格认出来了但左上角颜色不符
        return QCoreApplication::translate("CalibGridBoard", "找到 %1 个排成格的角点（%2），但左上角方格的颜色与「反色」设置不符：反色没选对？")
            .arg(nExpect).arg(strShape);
    }
    if (gf.bNoOrientation) {   // 20261107 ZJH T2 Halcon 风格圆点板：格认出来了，定向三角看不出
        return QCoreApplication::translate("CalibGridBoard", "找到 %1 个排成格的圆点（%2），但看不出定向三角在哪个角（被挡住、反光或拍出了框）：Halcon 风格圆点板靠它定方向，不猜")
            .arg(nExpect).arg(strShape);
    }
    if (gf.bTooMany) {   // 20261107 ZJH 放得下不止一处
        return QCoreApplication::translate("CalibGridBoard", "找到 %1 个排成格的%2，比要的 %3 个（%4）多、放得下不止一种：行列数填少了？数一下板上每行几个、几行")
            .arg(gf.nBestCluster).arg(strWhat).arg(nExpect).arg(strShape);
    }
    if (gf.bShapeMismatch) {   // 20261107 ZJH 点够多却排不成这个形状
        return QCoreApplication::translate("CalibGridBoard", "找到 %1 个排成格的%2，但排不成 %3 的「%4」：行列数或板型填错了？")
            .arg(gf.nBestCluster).arg(strWhat).arg(strShape).arg(calibGridBoardTypeName(spec.eType));
    }
    if (nCand == 0) {   // 20261107 ZJH 一个像样的点都没有
        return QCoreApplication::translate("CalibGridBoard", "没找到像%1的东西（要 %2 个，%3）：板不在画面里、太小或对比太低%4")
            .arg(strWhat).arg(nExpect).arg(strShape)
            .arg(bChess ? QString() : QCoreApplication::translate("CalibGridBoard", "，或反色没选对"));
    }
    // 20261107 ZJH 找不全：找到 N 个、要 M 个
    return QCoreApplication::translate("CalibGridBoard", "找到 %1 个排成格的%2，要 %3 个（%4）：板没拍全、被遮挡或反光，%5")
        .arg(gf.nBestCluster).arg(strWhat).arg(nExpect).arg(strShape)
        .arg(bChess ? QCoreApplication::translate("CalibGridBoard", "或行列数填多了")
                    : QCoreApplication::translate("CalibGridBoard", "或行列数填多了、反色没选对"));
}

}   // namespace

// 20261107 ZJH 板型的界面名
QString calibGridBoardTypeName(CalibGridBoardType eType) {
    switch (eType) {   // 20261107 ZJH 按板型挑名字
    case CalibGridBoardType::Chessboard:       return QCoreApplication::translate("CalibGridBoard", "棋盘格");       // 20261107 ZJH 棋盘格
    case CalibGridBoardType::CircleSymmetric:  return QCoreApplication::translate("CalibGridBoard", "对称圆点");     // 20261107 ZJH 对称圆点
    case CalibGridBoardType::CircleAsymmetric: return QCoreApplication::translate("CalibGridBoard", "非对称圆点");   // 20261107 ZJH 非对称圆点
    case CalibGridBoardType::HalconCircle:     return QCoreApplication::translate("CalibGridBoard", "Halcon 风格圆点板");   // 20261107 ZJH Halcon 风格圆点板
    }
    return QString();   // 20261107 ZJH 枚举值越界：空串
}

// 20261107 ZJH 规格合法性
QString calibGridBoardSpecProblem(const CalibGridBoardSpec& spec) {
    if (spec.nCols < kMinSide || spec.nRows < kMinSide) {   // 20261107 ZJH 行列数太少
        return QCoreApplication::translate("CalibGridBoard", "列数、行数至少 %1（现在 %2 × %3）").arg(kMinSide).arg(spec.nCols).arg(spec.nRows);   // 20261107 ZJH 说清
    }
    if (spec.nCols > 200 || spec.nRows > 200) {   // 20261107 ZJH 行列数离谱（AlignSim 上限 200）
        return QCoreApplication::translate("CalibGridBoard", "列数、行数最多 200（现在 %1 × %2）").arg(spec.nCols).arg(spec.nRows);   // 20261107 ZJH 说清
    }
    if (!(spec.dPitchMm > 0.0) || !std::isfinite(spec.dPitchMm)) {   // 20261107 ZJH 格距不是有限正数（含 NaN）
        return QCoreApplication::translate("CalibGridBoard", "格距 / 圆心距必须是正数，收到 %1 mm").arg(spec.dPitchMm);   // 20261107 ZJH 说清
    }
    if (spec.eType != CalibGridBoardType::Chessboard && !(spec.dCircleRatio >= 0.1 && spec.dCircleRatio <= 0.9)) {   // 20261107 ZJH 直径比越界（AlignSim 0.1–0.9）
        return QCoreApplication::translate("CalibGridBoard", "直径比要在 0.1–0.9 之间，收到 %1").arg(spec.dCircleRatio);   // 20261107 ZJH 说清
    }
    return QString();   // 20261107 ZJH 合法
}

// 20261107 ZJH 特征点数
int calibGridBoardPointCount(const CalibGridBoardSpec& spec) {
    if (spec.eType == CalibGridBoardType::Chessboard) return std::max(0, spec.nCols - 1) * std::max(0, spec.nRows - 1);   // 20261107 ZJH 内角点
    return std::max(0, spec.nCols) * std::max(0, spec.nRows);   // 20261107 ZJH 圆
}

// 20261107 ZJH 物点（行优先，原点 = 第 0 个）
QVector<QPointF> calibGridBoardObjectPoints(const CalibGridBoardSpec& spec) {
    QVector<QPointF> vec;   // 20261107 ZJH 交回值
    if (spec.nCols < 2 || spec.nRows < 2) return vec;   // 20261107 ZJH 规格不成板：空
    const Template tpl = makeTemplate(spec);            // 20261107 ZJH 模板里就有板格坐标
    for (const auto& c : tpl.vecCell) vec.push_back(QPointF(c.first * spec.dPitchMm, c.second * spec.dPitchMm));   // 20261107 ZJH 格坐标 × 格距
    return vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH T2：棋盘格角点细化的公开入口（编码板严格档用）
void calibRefineChessCorners(const HImage& hoImage, QVector<QPointF>* pPts) {
    if (!pPts || pPts->size() < 2 || !hoImage.IsInitialized()) return;   // 20261107 ZJH 没点 / 没图：不做（窗口要靠最近邻定，至少两个点）
    try {
        HalconEngine::ensureRegionClipFits(hoImage);   // 20261107 ZJH 同 detect
        const HImage hoGray = toGrayByte(hoImage);     // 20261107 ZJH 8 位单通道
        std::vector<Cand> vec;                         // 20261107 ZJH 候选（就是这些角点）
        std::vector<int> vecIdx;                       // 20261107 ZJH 全部参与
        for (int k = 0; k < pPts->size(); ++k) {
            Cand c;                                    // 20261107 ZJH 一个角点
            c.dRow = (*pPts)[k].y();
            c.dCol = (*pPts)[k].x();
            vec.push_back(c);
            vecIdx.push_back(k);
        }
        std::vector<double> vecR, vecC;                // 20261107 ZJH 细化后的
        refineChessCorners(hoGray, vec, vecIdx, &vecR, &vecC);   // 20261107 ZJH 同棋盘格那条
        for (int k = 0; k < pPts->size(); ++k) (*pPts)[k] = QPointF(vecC[static_cast<size_t>(k)], vecR[static_cast<size_t>(k)]);   // 20261107 ZJH 写回
    } catch (HException&) {}   // 20261107 ZJH 细化失败：原样留着
}

// 20261107 ZJH T2：实测直径比的公开入口
double calibGridMeasuredDiameterRatio(const CalibGridBoardSpec& spec, const CalibBoardDetection& det, const QVector<double>& vecAreaPx) {
    const Template tpl = makeTemplate(spec);   // 20261107 ZJH 行列排法
    if (det.vecCorners.size() != static_cast<qsizetype>(tpl.vecLat.size()) || vecAreaPx.size() != det.vecCorners.size() || tpl.nPerRow < 2 || tpl.nRowsF < 2) return 0.0;   // 20261107 ZJH 点数不齐：量不了
    return measuredDiameterRatio(tpl, det, std::vector<double>(vecAreaPx.cbegin(), vecAreaPx.cend()));   // 20261107 ZJH 同检测器那条
}

// 20261107 ZJH 板描述（记进标定文件）
QString calibGridBoardDescription(const CalibGridBoardSpec& spec) {
    // 20261107 ZJH 「对称圆点 10×7，圆心距 1 mm（反色）」
    return QCoreApplication::translate("CalibGridBoard", "%1 %2×%3，%4 %5 mm%6")
        .arg(calibGridBoardTypeName(spec.eType)).arg(spec.nCols).arg(spec.nRows)
        .arg(spec.eType == CalibGridBoardType::Chessboard ? QCoreApplication::translate("CalibGridBoard", "格距") : QCoreApplication::translate("CalibGridBoard", "圆心距"))
        .arg(spec.dPitchMm, 0, 'g', 6)
        .arg(spec.bInvert ? QCoreApplication::translate("CalibGridBoard", "（反色）") : QString());
}

// 20261107 ZJH 检测
CalibBoardDetection CalibGridBoardDetector::detect(const HImage& hoImage, const CalibGridBoardSpec& spec) {
    CalibBoardDetection out;   // 20261107 ZJH 交回值，缺省失败
    const QString strSpec = calibGridBoardSpecProblem(spec);   // 20261107 ZJH 规格先查
    if (!strSpec.isEmpty()) { out.strError = strSpec; return out; }   // 20261107 ZJH 规格不合法：说清
    if (!hoImage.IsInitialized()) { out.strError = QCoreApplication::translate("CalibGridBoard", "没有板图"); return out; }   // 20261107 ZJH 没图
    try {   // 20261107 ZJH HALCON 运算可能抛异常，统一在末尾接住
        HalconEngine::ensureRegionClipFits(hoImage);   // 20261107 ZJH 本线程区域裁剪撑到图幅（任何线程调都不被裁成 128×128）
        const HImage hoGray = toGrayByte(hoImage);      // 20261107 ZJH 8 位单通道
        Hlong nW = 0, nH = 0;                           // 20261107 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);
        const Template tpl = makeTemplate(spec);        // 20261107 ZJH 模板
        const int nExpect = static_cast<int>(tpl.vecLat.size());   // 20261107 ZJH 应有的点数
        if (spec.eType == CalibGridBoardType::Chessboard) {   // 20261107 ZJH ---- 棋盘格：鞍点 → 排格 → 左上角黑格定方向
            GridFind gfBest;   // 20261107 ZJH 最好的一次失败（报原因用）
            int nCandBest = 0; // 20261107 ZJH 那一次的候选数
            for (double dSigma : {1.5, 3.0}) {   // 20261107 ZJH 先细后粗（离焦 / 大格子时粗的才出点）
                const std::vector<Cand> vec = saddleCands(hoGray, nW, nH, dSigma);   // 20261107 ZJH 鞍点
                out.nRawCorners = static_cast<int>(vec.size());                       // 20261107 ZJH 诊断：候选数
                const auto fnColor = [&](const std::vector<int>& m) { return chessColorVerdict(hoGray, vec, m, tpl.nPerRow, tpl.nRowsF, spec.bInvert); };   // 20261107 ZJH 颜色判定
                const GridFind gf = findGrid(vec, tpl, false, fnColor);              // 20261107 ZJH 排格
                if (!gf.vecIdx.empty()) {   // 20261107 ZJH 认出来了
                    std::vector<double> vecR, vecC;   // 20261107 ZJH 细化后的亚像素角点
                    refineChessCorners(hoGray, vec, gf.vecIdx, &vecR, &vecC);   // 20261107 ZJH 梯度正交法细化
                    fillDetection(spec, tpl, vecR, vecC, &out);   // 20261107 ZJH 写结果
                    out.bOk = true;                               // 20261107 ZJH 成功
                    // 20261107 ZJH 一句诊断：找到几个角点、实测格距
                    out.strHint = QCoreApplication::translate("CalibGridBoard", "找到 %1 个角点（内角点 %2 × %3），实测格距 %4 px")
                                      .arg(nExpect).arg(tpl.nPerRow).arg(tpl.nRowsF).arg(out.dCellPitchPx, 0, 'f', 1);
                    return out;   // 20261107 ZJH 交回
                }
                if (gf.nBestCluster >= gfBest.nBestCluster) { gfBest = gf; nCandBest = static_cast<int>(vec.size()); }   // 20261107 ZJH 记下最好的一次
            }
            out.strError = notFoundReason(spec, gfBest, nCandBest, false);   // 20261107 ZJH 说人话
            return out;   // 20261107 ZJH 交回失败
        }
        // 20261107 ZJH ---- 圆点：分割（全局 / 局部阈值）→ 筛斑块 → 排格 → 覆盖率重心
        const bool bDarkFg = !spec.bInvert;   // 20261107 ZJH 不反色 = 黑点白底
        GridFind gfBest;     // 20261107 ZJH 最好的一次失败
        int nCandBest = 0;   // 20261107 ZJH 那一次的候选数
        for (int nMethod = 0; nMethod < 3; ++nMethod) {   // 20261107 ZJH 三种分割依次试，先成先用
            const Blobs blobs = circleBlobs(hoGray, nW, nH, bDarkFg, nMethod, nExpect);   // 20261107 ZJH 斑块
            if (static_cast<int>(blobs.vecCand.size()) > kMaxCandidates) continue;          // 20261107 ZJH 满屏碎点：这种分割不用
            // 20261107 ZJH T2 Halcon 风格圆点板：一种朝向的原点旁是不是定向三角（20261108 ZJH T3 抽成 triangleScore，认板型也用）
            const auto fnTri = [&](const std::vector<int>& m) -> double { return triangleScore(hoGray, nW, nH, blobs.vecCand, m, tpl.nPerRow); };
            const bool bHalcon = (spec.eType == CalibGridBoardType::HalconCircle);   // 20261107 ZJH T2：Halcon 风格圆点板按定向三角定方向
            const GridFind gf = findGrid(blobs.vecCand, tpl, true, nullptr, bHalcon ? std::function<double(const std::vector<int>&)>(fnTri) : nullptr);   // 20261107 ZJH 排格
            if (!gf.vecIdx.empty()) {   // 20261107 ZJH 认出来了
                out.nRawCorners = static_cast<int>(blobs.vecCand.size());   // 20261107 ZJH 诊断：候选数
                std::vector<double> vecR, vecC, vecA;                        // 20261107 ZJH 细化后的圆心与覆盖面积
                refineCircleCenters(hoGray, blobs, gf.vecIdx, &vecR, &vecC, &vecA);   // 20261107 ZJH 覆盖率重心
                fillDetection(spec, tpl, vecR, vecC, &out);                  // 20261107 ZJH 写结果
                out.dMarkDiameterRatio = measuredDiameterRatio(tpl, out, vecA);   // 20261107 ZJH 实测直径比（求解的圆心透视校正用）
                out.bOk = true;                                              // 20261107 ZJH 成功
                // 20261107 ZJH 一句诊断：找到几个圆点、实测格距、直径比（填的直径比只作参考，这里给出实测的方便核对）
                out.strHint = QCoreApplication::translate("CalibGridBoard", "找到 %1 个圆点（%2 列 × %3 行），实测格距 %4 px，直径比约 %5（填的 %6）")
                                  .arg(nExpect).arg(spec.nCols).arg(spec.nRows).arg(out.dCellPitchPx, 0, 'f', 1)
                                  .arg(out.dMarkDiameterRatio, 0, 'f', 2).arg(spec.dCircleRatio, 0, 'g', 3);
                return out;   // 20261107 ZJH 交回
            }
            if (gf.nBestCluster >= gfBest.nBestCluster) { gfBest = gf; nCandBest = static_cast<int>(blobs.vecCand.size()); }   // 20261107 ZJH 记下最好的一次
        }
        // 20261107 ZJH 当前极性认不出：反过来试一次——认得出就是反色没选对（不悄悄换极性：反色是现场照板勾的，勾错了要让人知道）
        bool bOther = false;   // 20261107 ZJH 反过来认得出
        for (int nMethod = 0; nMethod < 2 && !bOther; ++nMethod) {   // 20261107 ZJH 全局与粗局部两种
            const Blobs blobs = circleBlobs(hoGray, nW, nH, !bDarkFg, nMethod, nExpect);   // 20261107 ZJH 反极性斑块
            if (static_cast<int>(blobs.vecCand.size()) > kMaxCandidates) continue;           // 20261107 ZJH 满屏碎点
            bOther = !findGrid(blobs.vecCand, tpl, true, nullptr).vecIdx.empty();             // 20261107 ZJH 认得出（只问排不排得成格，Halcon 风格板也不看三角）
        }
        out.nRawCorners = nCandBest;   // 20261107 ZJH 诊断：候选数
        out.strError = notFoundReason(spec, gfBest, nCandBest, bOther);   // 20261107 ZJH 说人话
        return out;   // 20261107 ZJH 交回失败
    } catch (HException& e) {   // 20261107 ZJH HALCON 抛了异常
        out.vecCorners.clear();   // 20261107 ZJH 不留半截
        out.strError = QCoreApplication::translate("CalibGridBoard", "标定板检测失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));   // 20261107 ZJH 报 HALCON 原文
        return out;   // 20261107 ZJH 交回失败
    }
}

// 20261107 ZJH 最大圆点簇（#8404 追加提示用）
int CalibGridBoardDetector::largestCircleCluster(const HImage& hoImage) {
    if (!hoImage.IsInitialized()) return 0;   // 20261107 ZJH 没图
    try {
        HalconEngine::ensureRegionClipFits(hoImage);   // 20261107 ZJH 同 detect
        const HImage hoGray = toGrayByte(hoImage);     // 20261107 ZJH 8 位单通道
        Hlong nW = 0, nH = 0;                          // 20261107 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);
        Template tpl;                                  // 20261107 ZJH 空模板：只长格、不匹配
        int nBest = 0;                                 // 20261107 ZJH 最大一簇
        for (bool bDark : {true, false}) {             // 20261107 ZJH 黑点、白点都试
            const Blobs blobs = circleBlobs(hoGray, nW, nH, bDark, 0, 12);   // 20261107 ZJH 全局阈值斑块（按至少 12 个点估最大面积）
            if (static_cast<int>(blobs.vecCand.size()) > kMaxCandidates) continue;   // 20261107 ZJH 满屏碎点
            const GridFind gf = findGrid(blobs.vecCand, tpl, true, nullptr);         // 20261107 ZJH 长格（空模板一律放不下，只要最大簇）
            nBest = std::max(nBest, gf.nBestCluster >= 4 ? gf.nBestCluster : 0);     // 20261107 ZJH 4 个以下不算成格
        }
        return nBest;   // 20261107 ZJH 交回
    } catch (HException&) {
        return 0;   // 20261107 ZJH 出错：当没看出
    }
}

// 20261108 ZJH T3 认板型：圆点数行列。黑点、白点两种极性 × 三种分割（同检测器）依次试，最大一片格整块排成方格网或交错的就停
CalibGridSurvey CalibGridBoardDetector::surveyCircles(const HImage& hoImage) {
    CalibGridSurvey out;                        // 20261108 ZJH 交回值，缺省没认出
    if (!hoImage.IsInitialized()) return out;   // 20261108 ZJH 没图
    try {
        HalconEngine::ensureRegionClipFits(hoImage);   // 20261108 ZJH 同 detect
        const HImage hoGray = toGrayByte(hoImage);     // 20261108 ZJH 8 位单通道
        Hlong nW = 0, nH = 0;                          // 20261108 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);
        for (bool bDark : {true, false}) {             // 20261108 ZJH 先黑点（不反色常见）、再白点
            for (int nMethod = 0; nMethod < 3; ++nMethod) {   // 20261108 ZJH 全局、两档局部阈值（同 detect）
                const Blobs blobs = circleBlobs(hoGray, nW, nH, bDark, nMethod, 12);   // 20261108 ZJH 斑块（按至少 12 个点估最大面积，同 largestCircleCluster）
                if (static_cast<int>(blobs.vecCand.size()) > kMaxCandidates) continue; // 20261108 ZJH 满屏碎点：这种分割不用
                int nBest = 0;                                                         // 20261108 ZJH 这一次最大一片
                const std::vector<Lattice> vecLat = growLattices(blobs.vecCand, true, 9, &nBest);   // 20261108 ZJH 长格（3 × 3 以上的才留）
                out.nCluster = std::max(out.nCluster, nBest);                          // 20261108 ZJH 诊断：最大一簇
                if (vecLat.empty()) continue;                                          // 20261108 ZJH 没有像样的格
                int nC = 0, nR = 0;                                                    // 20261108 ZJH 数出来的列、行
                std::vector<int> vecIdx;                                               // 20261108 ZJH 那种放法
                if (fitWholeLattice(vecLat.front(), blobs.vecCand, CalibGridBoardType::CircleSymmetric, kMinSide, &nC, &nR, &vecIdx)) {   // 20261108 ZJH 方格网
                    out.eType = CalibGridBoardType::CircleSymmetric;   // 20261108 ZJH 方格网（对称圆点 / Halcon 风格圆点板）
                    out.bTriangle = latticeTriangle(vecLat.front(), blobs.vecCand, hoGray, nW, nH, nC, nR, &out.nTriCols, &out.nTriRows);   // 20261108 ZJH 有没有定向三角
                } else if (fitWholeLattice(vecLat.front(), blobs.vecCand, CalibGridBoardType::CircleAsymmetric, kMinSide, &nC, &nR, &vecIdx)) {   // 20261108 ZJH 交错
                    out.eType = CalibGridBoardType::CircleAsymmetric;  // 20261108 ZJH 非对称圆点
                } else {
                    continue;                                          // 20261108 ZJH 最大一片排不成一块板（缺点、混了杂点）：换一种分割再看
                }
                out.bShape = true;       // 20261108 ZJH 排成了
                out.nCols = nC;          // 20261108 ZJH 列数（图像方向）
                out.nRows = nR;          // 20261108 ZJH 行数
                out.bInvert = !bDark;    // 20261108 ZJH 白点黑底 = 反色
                out.nCluster = std::max(out.nCluster, static_cast<int>(vecLat.front().vecNodes.size()));   // 20261108 ZJH 诊断
                return out;              // 20261108 ZJH 交回：认出了
            }
        }
    } catch (HException&) {}   // 20261108 ZJH 出错：当没认出
    return out;   // 20261108 ZJH 交回：没认出
}

// 20261108 ZJH T3 认板型：棋盘格数行列。鞍点（先细后粗两档 σ，同 detect）→ 最大一片格整块排成方格网 → 列 × 行 = 内角点 + 1；
// 反色按「图上最靠左上那种放法」的格色判（同检测器的颜色判定：偶数格应是图案色）
CalibGridSurvey CalibGridBoardDetector::surveyChess(const HImage& hoImage) {
    CalibGridSurvey out;                        // 20261108 ZJH 交回值，缺省没认出
    out.eType = CalibGridBoardType::Chessboard; // 20261108 ZJH 只认棋盘格
    if (!hoImage.IsInitialized()) return out;   // 20261108 ZJH 没图
    try {
        HalconEngine::ensureRegionClipFits(hoImage);   // 20261108 ZJH 同 detect
        const HImage hoGray = toGrayByte(hoImage);     // 20261108 ZJH 8 位单通道
        Hlong nW = 0, nH = 0;                          // 20261108 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);
        for (double dSigma : {1.5, 3.0}) {             // 20261108 ZJH 先细后粗（同 detect）
            const std::vector<Cand> vec = saddleCands(hoGray, nW, nH, dSigma);   // 20261108 ZJH 鞍点
            int nBest = 0;                                                       // 20261108 ZJH 最大一片
            const std::vector<Lattice> vecLat = growLattices(vec, false, 4, &nBest);   // 20261108 ZJH 长格（2 × 2 内角点以上）
            out.nCluster = std::max(out.nCluster, nBest);                        // 20261108 ZJH 诊断
            if (vecLat.empty()) continue;                                        // 20261108 ZJH 没有像样的格
            int nC = 0, nR = 0;                                                  // 20261108 ZJH 内角点每行个数、行数
            std::vector<int> vecIdx;                                             // 20261108 ZJH 那种放法
            if (!fitWholeLattice(vecLat.front(), vec, CalibGridBoardType::CircleSymmetric, kMinSide - 1, &nC, &nR, &vecIdx)) continue;   // 20261108 ZJH 排不成方格网
            out.bShape = true;            // 20261108 ZJH 排成了
            out.nCols = nC + 1;           // 20261108 ZJH 方格列数 = 内角点 + 1（AlignSim「列数」）
            out.nRows = nR + 1;           // 20261108 ZJH 方格行数
            out.bInvert = chessColorVerdict(hoGray, vec, vecIdx, nC, nR, false) < 0;   // 20261108 ZJH 偶数格是亮的 = 反色（看不出按不反色）
            return out;                   // 20261108 ZJH 交回：认出了
        }
    } catch (HException&) {}   // 20261108 ZJH 出错：当没认出
    return out;   // 20261108 ZJH 交回：没认出
}

}   // namespace quartz::vision
