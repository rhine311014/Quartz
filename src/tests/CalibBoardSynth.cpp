// 20261107 ZJH 无码规则标定板的合成图生成器（见 CalibBoardSynth.h 头注）
#include "CalibBoardSynth.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace HalconCpp;   // 20261107 ZJH 用 HALCON 位姿类型

namespace quartz::test {
namespace {

using vision::CalibGridBoardSpec;   // 20261107 ZJH 板规格
using vision::CalibGridBoardType;   // 20261107 ZJH 板型

// ============================================================================
// 20261107 ZJH T2：Data Matrix ECC200 编码器（照搬 AlignSim src/sim/DataMatrix.cpp，ISO/IEC 16022：ASCII 模式含两位数字压缩、
// 正方形单数据区 10×10–26×26、单 RS 块；GF(256) 本原多项式 0x12D）。只给合成图用——HALCON 只读码不生成码
// ============================================================================
struct DmSymbol {
    int nSize = 0;                       // 20261107 ZJH 符号边长（模块数）
    std::vector<unsigned char> vecDark;  // 20261107 ZJH nSize × nSize，1 = 深色模块
    bool dark(int r, int c) const { return vecDark[static_cast<size_t>(r) * nSize + c] != 0; }   // 20261107 ZJH 第 r 行第 c 列是不是深色
};
// 20261107 ZJH 正方形单数据区符号：边长 / 数据码字容量 / 纠错码字数
struct DmSymbolInfo { int nSize; int nData; int nEcc; };
const DmSymbolInfo s_arrDmSymbols[9] = {{10, 3, 5}, {12, 5, 7}, {14, 8, 10}, {16, 12, 12}, {18, 18, 14},
                                         {20, 22, 18}, {22, 30, 20}, {24, 36, 24}, {26, 44, 28}};
// 20261107 ZJH GF(256) 指数 / 对数表
struct DmGalois {
    int arrExp[256] = {};   // 20261107 ZJH α^i
    int arrLog[256] = {};   // 20261107 ZJH log_α(x)
    DmGalois() {
        int x = 1;                                // 20261107 ZJH 从 α^0 起
        for (int i = 0; i < 255; ++i) {           // 20261107 ZJH 乘法群 255 个元素
            arrExp[i] = x; arrLog[x] = i;         // 20261107 ZJH 记表
            x <<= 1;                              // 20261107 ZJH 乘 α
            if (x & 0x100) x ^= 0x12D;            // 20261107 ZJH 超 8 位模本原多项式
        }
        arrExp[255] = arrExp[0];                  // 20261107 ZJH 指数取模后直接查
    }
    int mul(int a, int b) const { return (a == 0 || b == 0) ? 0 : arrExp[(arrLog[a] + arrLog[b]) % 255]; }   // 20261107 ZJH a·b
};
const DmGalois& dmGf() { static const DmGalois s_gf; return s_gf; }   // 20261107 ZJH 只建一次
// 20261107 ZJH 附录 F 码字排布：数据区每个模块属于哪个码字的哪一位（0 = 未分配、1 = 固定深色、码字号×10 + 位号）
class DmPlacer {
public:
    DmPlacer(int nRow, int nCol) : m_nRow(nRow), m_nCol(nCol), m_vec(static_cast<size_t>(nRow) * nCol, 0) {}
    const std::vector<int>& run() {
        int nChr = 1, r = 4, c = 0;   // 20261107 ZJH 码字序号、起点行列
        do {
            if (r == m_nRow && c == 0) corner1(nChr++);                                   // 20261107 ZJH 四种角落特殊形状
            if (r == m_nRow - 2 && c == 0 && (m_nCol % 4) != 0) corner2(nChr++);
            if (r == m_nRow - 2 && c == 0 && (m_nCol % 8) == 4) corner3(nChr++);
            if (r == m_nRow + 4 && c == 2 && (m_nCol % 8) == 0) corner4(nChr++);
            do {   // 20261107 ZJH 向右上斜扫
                if (r < m_nRow && c >= 0 && at(r, c) == 0) utah(r, c, nChr++);
                r -= 2; c += 2;
            } while (r >= 0 && c < m_nCol);
            r += 1; c += 3;
            do {   // 20261107 ZJH 向左下斜扫
                if (r >= 0 && c < m_nCol && at(r, c) == 0) utah(r, c, nChr++);
                r += 2; c -= 2;
            } while (r < m_nRow && c >= 0);
            r += 3; c += 1;
        } while (r < m_nRow || c < m_nCol);
        if (at(m_nRow - 1, m_nCol - 1) == 0) { at(m_nRow - 1, m_nCol - 1) = 1; at(m_nRow - 2, m_nCol - 2) = 1; }   // 20261107 ZJH 右下角固定图案
        return m_vec;   // 20261107 ZJH 交回分配表
    }
private:
    int& at(int r, int c) { return m_vec[static_cast<size_t>(r) * m_nCol + c]; }   // 20261107 ZJH 取格
    void module(int r, int c, int nChr, int nBit) {   // 20261107 ZJH 放一个模块（越界按附录 F 回绕）
        if (r < 0) { r += m_nRow; c += 4 - ((m_nRow + 4) % 8); }
        if (c < 0) { c += m_nCol; r += 4 - ((m_nCol + 4) % 8); }
        at(r, c) = nChr * 10 + nBit;
    }
    void utah(int r, int c, int n) {   // 20261107 ZJH 标准 Utah 形（8 模块）
        module(r - 2, c - 2, n, 1); module(r - 2, c - 1, n, 2); module(r - 1, c - 2, n, 3); module(r - 1, c - 1, n, 4);
        module(r - 1, c, n, 5); module(r, c - 2, n, 6); module(r, c - 1, n, 7); module(r, c, n, 8);
    }
    void corner1(int n) { module(m_nRow - 1, 0, n, 1); module(m_nRow - 1, 1, n, 2); module(m_nRow - 1, 2, n, 3); module(0, m_nCol - 2, n, 4);
                          module(0, m_nCol - 1, n, 5); module(1, m_nCol - 1, n, 6); module(2, m_nCol - 1, n, 7); module(3, m_nCol - 1, n, 8); }
    void corner2(int n) { module(m_nRow - 3, 0, n, 1); module(m_nRow - 2, 0, n, 2); module(m_nRow - 1, 0, n, 3); module(0, m_nCol - 4, n, 4);
                          module(0, m_nCol - 3, n, 5); module(0, m_nCol - 2, n, 6); module(0, m_nCol - 1, n, 7); module(1, m_nCol - 1, n, 8); }
    void corner3(int n) { module(m_nRow - 3, 0, n, 1); module(m_nRow - 2, 0, n, 2); module(m_nRow - 1, 0, n, 3); module(0, m_nCol - 2, n, 4);
                          module(0, m_nCol - 1, n, 5); module(1, m_nCol - 1, n, 6); module(2, m_nCol - 1, n, 7); module(3, m_nCol - 1, n, 8); }
    void corner4(int n) { module(m_nRow - 1, 0, n, 1); module(m_nRow - 1, m_nCol - 1, n, 2); module(0, m_nCol - 3, n, 3); module(0, m_nCol - 2, n, 4);
                          module(0, m_nCol - 1, n, 5); module(1, m_nCol - 3, n, 6); module(1, m_nCol - 2, n, 7); module(1, m_nCol - 1, n, 8); }
    int m_nRow, m_nCol;        // 20261107 ZJH 数据区行列数
    std::vector<int> m_vec;    // 20261107 ZJH 分配表
};
// 20261107 ZJH ASCII 模式数据码字：连续两位数字压成一个（130 + dd），其余 = ASCII + 1
std::vector<int> dmEncodeAscii(const std::string& str) {
    std::vector<int> vec;   // 20261107 ZJH 交回值
    for (size_t i = 0; i < str.size(); ++i) {   // 20261107 ZJH 逐字符
        const unsigned char ch = static_cast<unsigned char>(str[i]);   // 20261107 ZJH 当前字符（码内容只有 ASCII）
        const bool bPair = ch >= '0' && ch <= '9' && i + 1 < str.size() && str[i + 1] >= '0' && str[i + 1] <= '9';   // 20261107 ZJH 两位数字
        if (bPair) { vec.push_back(130 + (ch - '0') * 10 + (str[i + 1] - '0')); ++i; }   // 20261107 ZJH 压成一个
        else vec.push_back(ch + 1);                                                      // 20261107 ZJH 普通字符
    }
    return vec;   // 20261107 ZJH 交回
}
// 20261107 ZJH RS 纠错码字（生成多项式根 α^1..α^n，LFSR 求余式）
std::vector<int> dmReedSolomon(const std::vector<int>& vecData, int nEcc) {
    const DmGalois& f = dmGf();                 // 20261107 ZJH 域
    std::vector<int> vecGen{1};                 // 20261107 ZJH 生成多项式（最高次在前）
    for (int i = 1; i <= nEcc; ++i) {           // 20261107 ZJH 逐个乘 (x + α^i)
        std::vector<int> vecNext(vecGen.size() + 1, 0);
        for (size_t j = 0; j < vecGen.size(); ++j) { vecNext[j] ^= vecGen[j]; vecNext[j + 1] ^= f.mul(vecGen[j], f.arrExp[i]); }
        vecGen.swap(vecNext);
    }
    std::vector<int> vecEcc(static_cast<size_t>(nEcc), 0);   // 20261107 ZJH 余式
    for (int d : vecData) {                                  // 20261107 ZJH 逐码字移入
        const int fb = d ^ vecEcc[0];                        // 20261107 ZJH 反馈
        for (int k = 0; k < nEcc - 1; ++k) vecEcc[static_cast<size_t>(k)] = vecEcc[static_cast<size_t>(k) + 1] ^ f.mul(vecGen[static_cast<size_t>(k) + 1], fb);
        vecEcc[static_cast<size_t>(nEcc) - 1] = f.mul(vecGen[static_cast<size_t>(nEcc)], fb);
    }
    return vecEcc;   // 20261107 ZJH 交回
}
// 20261107 ZJH 最小能装下 n 个数据码字的符号边长（超容量 0）
int dmSymbolSizeFor(int nData) {
    for (const DmSymbolInfo& s : s_arrDmSymbols) if (s.nData >= nData) return s.nSize;   // 20261107 ZJH 从小到大第一个
    return 0;   // 20261107 ZJH 装不下
}
// 20261107 ZJH 文本 → 符号（边长至少 nMinSize，一块板上码等大）
bool dmEncode(const std::string& str, int nMinSize, DmSymbol* pOut) {
    std::vector<int> vecCw = dmEncodeAscii(str);   // 20261107 ZJH 数据码字
    const DmSymbolInfo* pInfo = nullptr;           // 20261107 ZJH 选中的规格
    for (const DmSymbolInfo& s : s_arrDmSymbols) if (s.nData >= static_cast<int>(vecCw.size()) && s.nSize >= nMinSize) { pInfo = &s; break; }
    if (!pInfo) return false;                      // 20261107 ZJH 装不下
    if (static_cast<int>(vecCw.size()) < pInfo->nData) vecCw.push_back(129);   // 20261107 ZJH 首个填充码字
    while (static_cast<int>(vecCw.size()) < pInfo->nData) {                     // 20261107 ZJH 其余填充按 253 状态伪随机
        const int nPos = static_cast<int>(vecCw.size()) + 1;
        int nPad = 129 + ((149 * nPos) % 253) + 1;
        if (nPad > 254) nPad -= 254;
        vecCw.push_back(nPad);
    }
    const std::vector<int> vecEcc = dmReedSolomon(vecCw, pInfo->nEcc);   // 20261107 ZJH 纠错码字
    vecCw.insert(vecCw.end(), vecEcc.begin(), vecEcc.end());
    const int nRegion = pInfo->nSize - 2;                                // 20261107 ZJH 数据区边长
    DmPlacer placer(nRegion, nRegion);
    const std::vector<int>& vecMap = placer.run();                       // 20261107 ZJH 排布
    const int n = pInfo->nSize;                                          // 20261107 ZJH 符号边长
    pOut->nSize = n;
    pOut->vecDark.assign(static_cast<size_t>(n) * n, 0);
    for (int r = 0; r < nRegion; ++r) for (int c = 0; c < nRegion; ++c) {   // 20261107 ZJH 数据区
        const int v = vecMap[static_cast<size_t>(r) * nRegion + c];
        bool bDark = (v == 1);                                                // 20261107 ZJH 固定深色
        if (v >= 10) bDark = ((vecCw[static_cast<size_t>(v / 10) - 1] >> (8 - v % 10)) & 1) != 0;   // 20261107 ZJH 码字的那一位
        pOut->vecDark[static_cast<size_t>(r + 1) * n + (c + 1)] = bDark ? 1 : 0;
    }
    for (int i = 0; i < n; ++i) {   // 20261107 ZJH 寻像（左列、底行实线）与时钟（顶行、右列虚线）
        pOut->vecDark[static_cast<size_t>(i) * n] = 1;
        pOut->vecDark[static_cast<size_t>(n - 1) * n + i] = 1;
        pOut->vecDark[static_cast<size_t>(i)] = (i % 2 == 0) ? 1 : 0;
        pOut->vecDark[static_cast<size_t>(i) * n + (n - 1)] = (i % 2 == 1) ? 1 : 0;
    }
    pOut->vecDark[static_cast<size_t>(n - 1) * n + (n - 1)] = 1;   // 20261107 ZJH 右下角属底行实线
    return true;   // 20261107 ZJH 成功
}

// 20261107 ZJH T2：DM 码棋盘格的码块（渲染时按格查）
struct DmBlocks {
    std::vector<int> vecCellToCode;      // 20261107 ZJH 方格 (ix, iy) → 码号（−1 = 不在码块里）
    std::vector<QPoint> vecCorner;       // 20261107 ZJH 码号 → 放码的内角点
    std::vector<DmSymbol> vecSym;        // 20261107 ZJH 码号 → 符号
    double dModule = 0.1;                // 20261107 ZJH 模块边长（格距数）
    double dOffset = 0.1;                // 20261107 ZJH 符号左上角相对码块左上角（格距数）
    int    nCols = 0;                    // 20261107 ZJH 方格列数
};

// 20261107 ZJH 板位姿的旋转与平移（板系 → 相机系：P = R·W + t）
struct PoseRt {
    double r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // 20261107 ZJH 行优先 3×3 旋转
    double t[3] = {0, 0, 0};                     // 20261107 ZJH 平移（米）
};

// 20261107 ZJH 位姿 → R、t：走 HALCON create_pose + pose_to_hom_mat3d（与 HALCON 自己的约定一致，不手写欧拉角）
PoseRt poseRt(const SynthPose& p) {
    HPose hoPose;   // 20261107 ZJH HALCON 位姿
    hoPose.CreatePose(p.dTx, p.dTy, p.dTz, p.dAlpha, p.dBeta, p.dGamma, "Rp+T", "gba", "point");   // 20261107 ZJH 建位姿
    const HTuple ht = hoPose.PoseToHomMat3d().ConvertToTuple();   // 20261107 ZJH 3×4 齐次矩阵，行优先 12 元
    PoseRt rt;   // 20261107 ZJH 交回值
    for (int i = 0; i < 3; ++i) {   // 20261107 ZJH 逐行拆
        for (int j = 0; j < 3; ++j) rt.r[i * 3 + j] = ht[i * 4 + j].D();   // 20261107 ZJH 旋转部分
        rt.t[i] = ht[i * 4 + 3].D();   // 20261107 ZJH 平移部分
    }
    return rt;   // 20261107 ZJH 交回
}

// 20261107 ZJH 图案区尺寸（格距数，不含留白；同 AlignSim patternSizeInPitch）
void patternSize(const CalibGridBoardSpec& spec, double* pW, double* pH) {
    *pW = spec.eType == CalibGridBoardType::CircleAsymmetric ? 2.0 * spec.nCols : spec.nCols;   // 20261107 ZJH 非对称每行横向占 2 格距
    *pH = spec.nRows;   // 20261107 ZJH 行数
    if (spec.eType == CalibGridBoardType::HalconCircle) { *pW = spec.nCols + 1.0; *pH = spec.nRows + 1.0; }   // 20261107 ZJH Halcon 风格：圆点四周各留半格 + 边框
}

// 20261107 ZJH 特征点的图案坐标（格距数，原点在图案区左上角；行优先，同 AlignSim featurePointsInPitch 去掉留白）
std::vector<QPointF> featurePattern(const CalibGridBoardSpec& spec) {
    std::vector<QPointF> vec;   // 20261107 ZJH 交回值
    if (spec.eType == CalibGridBoardType::Chessboard) {   // 20261107 ZJH 棋盘格：内角点
        for (int i = 1; i < spec.nRows; ++i) for (int j = 1; j < spec.nCols; ++j) vec.emplace_back(j, i);
    } else if (spec.eType == CalibGridBoardType::CircleAsymmetric) {   // 20261107 ZJH 非对称圆点：交错
        for (int i = 0; i < spec.nRows; ++i) for (int j = 0; j < spec.nCols; ++j) vec.emplace_back(2.0 * j + (i % 2) + 0.5, i + 0.5);
    } else if (spec.eType == CalibGridBoardType::HalconCircle) {   // 20261107 ZJH Halcon 风格：圆心 (j+1, i+1)（同 AlignSim featurePointsInPitch）
        for (int i = 0; i < spec.nRows; ++i) for (int j = 0; j < spec.nCols; ++j) vec.emplace_back(j + 1.0, i + 1.0);
    } else {   // 20261107 ZJH 对称圆点
        for (int i = 0; i < spec.nRows; ++i) for (int j = 0; j < spec.nCols; ++j) vec.emplace_back(j + 0.5, i + 0.5);
    }
    return vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH 图案坐标（格距数）→ 板系（米）：以图案中心为原点（位姿平移就是板中心的位置）
void patternToBoard(const CalibGridBoardSpec& spec, double u, double v, double* pX, double* pY) {
    double dW = 0.0, dH = 0.0;   // 20261107 ZJH 图案区尺寸
    patternSize(spec, &dW, &dH);
    const double dP = spec.dPitchMm * 0.001;   // 20261107 ZJH 格距（米）
    *pX = (u - 0.5 * dW) * dP;   // 20261107 ZJH 板 X
    *pY = (v - 0.5 * dH) * dP;   // 20261107 ZJH 板 Y
}

// 20261107 ZJH 正向投影：板系点 → 像素（HALCON 除式模型：无畸变 → 畸变 ũ = 2u / (1 + √(1 − 4κr²))）
bool projectBoardPoint(const PoseRt& rt, const SynthCamera& cam, double dX, double dY, double* pRow, double* pCol) {
    const double px = rt.r[0] * dX + rt.r[1] * dY + rt.t[0];   // 20261107 ZJH 相机系 x
    const double py = rt.r[3] * dX + rt.r[4] * dY + rt.t[1];   // 20261107 ZJH 相机系 y
    const double pz = rt.r[6] * dX + rt.r[7] * dY + rt.t[2];   // 20261107 ZJH 相机系 z
    if (!(pz > 0.0)) return false;                              // 20261107 ZJH 在镜头后面：投影不了
    const double u = cam.dFocusM * px / pz;                     // 20261107 ZJH 像面 u（米，无畸变）
    const double v = cam.dFocusM * py / pz;                     // 20261107 ZJH 像面 v
    const double dDisc = 1.0 - 4.0 * cam.dKappa * (u * u + v * v);   // 20261107 ZJH 判别式
    if (!(dDisc > 0.0)) return false;                           // 20261107 ZJH 畸变过大无解
    const double s = 2.0 / (1.0 + std::sqrt(dDisc));            // 20261107 ZJH 无畸变 → 畸变的缩放
    *pCol = s * u / cam.dSx + cam.dCx;                          // 20261107 ZJH 像素列
    *pRow = s * v / cam.dSy + cam.dCy;                          // 20261107 ZJH 像素行
    return true;                                                // 20261107 ZJH 投影成功
}

// 20261107 ZJH 3×3 求逆（行优先）；奇异交回假
bool invert3(const double m[9], double o[9]) {
    const double c00 = m[4] * m[8] - m[5] * m[7], c01 = m[5] * m[6] - m[3] * m[8], c02 = m[3] * m[7] - m[4] * m[6];   // 20261107 ZJH 第 0 行余子式
    const double det = m[0] * c00 + m[1] * c01 + m[2] * c02;   // 20261107 ZJH 行列式
    if (std::fabs(det) < 1e-30) return false;                   // 20261107 ZJH 奇异
    const double k = 1.0 / det;                                 // 20261107 ZJH 倒数
    o[0] = c00 * k; o[1] = (m[2] * m[7] - m[1] * m[8]) * k; o[2] = (m[1] * m[5] - m[2] * m[4]) * k;   // 20261107 ZJH 伴随矩阵第 0 行
    o[3] = c01 * k; o[4] = (m[0] * m[8] - m[2] * m[6]) * k; o[5] = (m[2] * m[3] - m[0] * m[5]) * k;   // 20261107 ZJH 第 1 行
    o[6] = c02 * k; o[7] = (m[1] * m[6] - m[0] * m[7]) * k; o[8] = (m[0] * m[4] - m[1] * m[3]) * k;   // 20261107 ZJH 第 2 行
    return true;   // 20261107 ZJH 成功
}

// 20261107 ZJH 逐像素反投影用的预算量
struct Renderer {
    const CalibGridBoardSpec& spec;   // 20261107 ZJH 板
    const SynthCamera& cam;           // 20261107 ZJH 相机
    const SynthScene& scene;          // 20261107 ZJH 场景
    double hinv[9] = {};              // 20261107 ZJH 归一化像面 → 板系（齐次）
    double dW = 0, dH = 0;            // 20261107 ZJH 图案区尺寸（格距数）
    double dR2 = 0;                   // 20261107 ZJH 圆半径平方（格距数²）
    QPointF ptHide{-1e9, -1e9};       // 20261107 ZJH 被抹掉的特征点（图案坐标）
    bool bHide = false;               // 20261107 ZJH 有没有抹点
    const DmBlocks* pDm = nullptr;    // 20261107 ZJH T2：DM 码棋盘格的码块（空 = 普通棋盘格）

    // 20261107 ZJH 图案坐标处的灰度
    double grayAt(double u, double v) const {
        const double m = scene.nMarginPitch;   // 20261107 ZJH 留白
        if (u < -m || v < -m || u >= dW + m || v >= dH + m) return scene.dOutside;   // 20261107 ZJH 板外
        const double dFg = spec.bInvert ? scene.dBackground : scene.dForeground;      // 20261107 ZJH 图案色（反色时对调）
        const double dBg = spec.bInvert ? scene.dForeground : scene.dBackground;      // 20261107 ZJH 底色
        if (u < 0.0 || v < 0.0 || u >= dW || v >= dH) return dBg;                     // 20261107 ZJH 留白
        if (spec.eType == CalibGridBoardType::Chessboard) {   // 20261107 ZJH 棋盘格：(行+列) 偶数的格是图案色（左上角为黑）
            if (bHide && (u - ptHide.x()) * (u - ptHide.x()) + (v - ptHide.y()) * (v - ptHide.y()) < 0.09) return dBg;   // 20261107 ZJH 抹掉的内角点：盖一块底色圆（半径 0.3 格）
            const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));   // 20261107 ZJH 第几格
            if (pDm) {   // 20261107 ZJH T2：DM 码块——整块图案色，符号的深色模块用底色（黑底白码）
                const int nCode = pDm->vecCellToCode[static_cast<size_t>(iy) * pDm->nCols + ix];   // 20261107 ZJH 这一格在哪个码块里
                if (nCode >= 0) {
                    const QPoint& pc = pDm->vecCorner[static_cast<size_t>(nCode)];           // 20261107 ZJH 码中心（内角点）
                    const DmSymbol& sym = pDm->vecSym[static_cast<size_t>(nCode)];           // 20261107 ZJH 符号
                    const double lu = u - (pc.x() - 1) - pDm->dOffset, lv = v - (pc.y() - 1) - pDm->dOffset;   // 20261107 ZJH 相对符号左上角（格距数）
                    const int mc = static_cast<int>(std::floor(lu / pDm->dModule)), mr = static_cast<int>(std::floor(lv / pDm->dModule));   // 20261107 ZJH 第几个模块
                    if (mc >= 0 && mr >= 0 && mc < sym.nSize && mr < sym.nSize && sym.dark(mr, mc)) return dBg;   // 20261107 ZJH 深色模块画成底色
                    return dFg;   // 20261107 ZJH 码块其余（含 1 模块黑边）图案色
                }
            }
            return ((ix + iy) % 2 == 0) ? dFg : dBg;   // 20261107 ZJH 交回格色
        }
        if (spec.eType == CalibGridBoardType::HalconCircle) {   // 20261107 ZJH T2：Halcon 风格——外框 + 定向三角 + 圆点（圆心在整数格点）
            const double t = scene.bOfficialCaltab ? 0.25 : 0.15;   // 20261107 ZJH 框厚（官方 caltab 0.25 p、AlignSim 0.15 p）
            if (u < t || v < t || u >= dW - t || v >= dH - t) return dFg;   // 20261107 ZJH 外框
            if (scene.bOfficialCaltab ? (u + v <= 1.0) : (u + v <= 2.0 * t + 0.45)) return dFg;   // 20261107 ZJH 定向三角（官方：直角在框外角、腿 1；AlignSim：直角在框内角、腿 0.45）
            const double cu = std::round(u), cv = std::round(v);   // 20261107 ZJH 最近的圆心
            if (cu < 1.0 || cv < 1.0 || cu > spec.nCols || cv > spec.nRows) return dBg;   // 20261107 ZJH 圆点阵列外
            if (bHide && std::fabs(cu - ptHide.x()) < 1e-9 && std::fabs(cv - ptHide.y()) < 1e-9) return dBg;   // 20261107 ZJH 抹掉的圆
            return ((u - cu) * (u - cu) + (v - cv) * (v - cv) < dR2) ? dFg : dBg;   // 20261107 ZJH 圆内图案色
        }
        double cu = 0.0, cv = 0.0;   // 20261107 ZJH 最近的圆心（图案坐标）
        const int i = static_cast<int>(std::floor(v));   // 20261107 ZJH 第几行
        if (spec.eType == CalibGridBoardType::CircleAsymmetric) {   // 20261107 ZJH 非对称：本行圆心 x = 2j + i%2 + 0.5
            const int j = static_cast<int>(std::lround((u - (i % 2) - 0.5) / 2.0));   // 20261107 ZJH 最近的第几个
            if (j < 0 || j >= spec.nCols) return dBg;   // 20261107 ZJH 行外
            cu = 2.0 * j + (i % 2) + 0.5;               // 20261107 ZJH 圆心 x
        } else {   // 20261107 ZJH 对称：圆心 x = j + 0.5
            cu = std::floor(u) + 0.5;                   // 20261107 ZJH 圆心 x
        }
        cv = i + 0.5;   // 20261107 ZJH 圆心 y
        if (bHide && std::fabs(cu - ptHide.x()) < 1e-9 && std::fabs(cv - ptHide.y()) < 1e-9) return dBg;   // 20261107 ZJH 抹掉的圆：底色
        return ((u - cu) * (u - cu) + (v - cv) * (v - cv) < dR2) ? dFg : dBg;   // 20261107 ZJH 圆内图案色
    }

    // 20261107 ZJH 像素坐标（行、列；像素中心在整数处）处的灰度：反投影到板上再取色
    double grayAtPixel(double dRow, double dCol) const {
        const double ut = (dCol - cam.dCx) * cam.dSx;   // 20261107 ZJH 畸变像面 ũ（米）
        const double vt = (dRow - cam.dCy) * cam.dSy;   // 20261107 ZJH 畸变像面 ṽ
        const double k = 1.0 / (1.0 + cam.dKappa * (ut * ut + vt * vt));   // 20261107 ZJH 除式模型去畸变（畸变 → 无畸变是闭式）
        const double a = ut * k / cam.dFocusM, b = vt * k / cam.dFocusM;   // 20261107 ZJH 归一化像面
        const double X = hinv[0] * a + hinv[1] * b + hinv[2];   // 20261107 ZJH 板系齐次 X
        const double Y = hinv[3] * a + hinv[4] * b + hinv[5];   // 20261107 ZJH 板系齐次 Y
        const double w = hinv[6] * a + hinv[7] * b + hinv[8];   // 20261107 ZJH 齐次分量（= 1 / 深度）
        if (!(w > 0.0)) return scene.dOutside;                  // 20261107 ZJH 视线不朝板：板外
        const double dP = spec.dPitchMm * 0.001;                // 20261107 ZJH 格距（米）
        return grayAt(X / w / dP + 0.5 * dW, Y / w / dP + 0.5 * dH);   // 20261107 ZJH 板系米 → 图案格距坐标 → 取色
    }
};

}   // namespace

// 20261107 ZJH 相机内参 tuple
HTuple synthCamParTuple(const SynthCamera& cam) {
    HTuple ht("area_scan_division");   // 20261107 ZJH 型号
    ht.Append(HTuple(cam.dFocusM)); ht.Append(HTuple(cam.dKappa));   // 20261107 ZJH 焦距、畸变
    ht.Append(HTuple(cam.dSx)); ht.Append(HTuple(cam.dSy));          // 20261107 ZJH 像元
    ht.Append(HTuple(cam.dCx)); ht.Append(HTuple(cam.dCy));          // 20261107 ZJH 主点
    ht.Append(HTuple(static_cast<Hlong>(cam.nWidth))); ht.Append(HTuple(static_cast<Hlong>(cam.nHeight)));   // 20261107 ZJH 图幅
    return ht;   // 20261107 ZJH 交回
}

// 20261107 ZJH 特征点在相机系下的 3D 坐标
void synthCameraPoints(const vision::CalibGridBoardSpec& spec, const SynthPose& pose,
                       QVector<double>* pX, QVector<double>* pY, QVector<double>* pZ) {
    const PoseRt rt = poseRt(pose);   // 20261107 ZJH 位姿
    for (const QPointF& p : featurePattern(spec)) {   // 20261107 ZJH 逐点
        double dX = 0.0, dY = 0.0;    // 20261107 ZJH 板系
        patternToBoard(spec, p.x(), p.y(), &dX, &dY);
        pX->push_back(rt.r[0] * dX + rt.r[1] * dY + rt.t[0]);   // 20261107 ZJH 相机系 x
        pY->push_back(rt.r[3] * dX + rt.r[4] * dY + rt.t[1]);   // 20261107 ZJH 相机系 y
        pZ->push_back(rt.r[6] * dX + rt.r[7] * dY + rt.t[2]);   // 20261107 ZJH 相机系 z
    }
}

// 20261107 ZJH 特征点真值像素
QVector<QPointF> synthTruthPoints(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose) {
    const PoseRt rt = poseRt(pose);   // 20261107 ZJH 位姿
    QVector<QPointF> vec;             // 20261107 ZJH 交回值
    for (const QPointF& p : featurePattern(spec)) {   // 20261107 ZJH 逐点投影
        double dX = 0.0, dY = 0.0, dRow = -1.0, dCol = -1.0;   // 20261107 ZJH 板系与像素
        patternToBoard(spec, p.x(), p.y(), &dX, &dY);
        projectBoardPoint(rt, cam, dX, dY, &dRow, &dCol);       // 20261107 ZJH 投影不了留 -1
        vec.push_back(QPointF(dCol, dRow));                     // 20261107 ZJH x = 列、y = 行
    }
    return vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH 渲染一张（T2：抽成内部实现，pDm 非空 = DM 码棋盘格的码块；普通板与 DM 码棋盘格共用这一段）
static HImage renderBoardImpl(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose,
                              const SynthScene& scene, QVector<QPointF>* pTruth, const DmBlocks* pDm) {
    const PoseRt rt = poseRt(pose);   // 20261107 ZJH 位姿
    Renderer rd{spec, cam, scene};    // 20261107 ZJH 反投影器
    rd.pDm = pDm;                     // 20261107 ZJH T2：码块（普通板为空）
    // 20261107 ZJH 板系 (X, Y, 1) → 归一化像面的单应 H = [r1 r2 t]（列），求逆得反投影
    const double h[9] = {rt.r[0], rt.r[1], rt.t[0], rt.r[3], rt.r[4], rt.t[1], rt.r[6], rt.r[7], rt.t[2]};
    invert3(h, rd.hinv);                                                          // 20261107 ZJH 求逆
    patternSize(spec, &rd.dW, &rd.dH);                                            // 20261107 ZJH 图案区尺寸
    rd.dR2 = 0.25 * spec.dCircleRatio * spec.dCircleRatio;                        // 20261107 ZJH 圆半径 = 直径比 / 2（格距数）
    const std::vector<QPointF> vecFeat = featurePattern(spec);                    // 20261107 ZJH 特征点（图案坐标）
    if (scene.nHideFeature >= 0 && scene.nHideFeature < static_cast<int>(vecFeat.size())) {   // 20261107 ZJH 要抹一个点
        rd.bHide = true;                                                          // 20261107 ZJH 开
        rd.ptHide = vecFeat[static_cast<size_t>(scene.nHideFeature)];             // 20261107 ZJH 抹哪个
    }
    const int W = cam.nWidth, H = cam.nHeight;   // 20261107 ZJH 图幅
    // 20261107 ZJH 像素角点（(r − 0.5, c − 0.5)）处的灰度：相邻像素共用，(W+1)×(H+1) 个
    std::vector<double> vecCorner(static_cast<size_t>(W + 1) * static_cast<size_t>(H + 1));
    for (int r = 0; r <= H; ++r) for (int c = 0; c <= W; ++c) vecCorner[static_cast<size_t>(r) * (W + 1) + c] = rd.grayAtPixel(r - 0.5, c - 0.5);
    std::vector<double> vecImg(static_cast<size_t>(W) * static_cast<size_t>(H));   // 20261107 ZJH 浮点图
    constexpr int kSub = 5;   // 20261107 ZJH 边缘像素 5×5 子采样
    for (int r = 0; r < H; ++r) {   // 20261107 ZJH 逐行
        for (int c = 0; c < W; ++c) {   // 20261107 ZJH 逐列
            const double g00 = vecCorner[static_cast<size_t>(r) * (W + 1) + c], g01 = vecCorner[static_cast<size_t>(r) * (W + 1) + c + 1];          // 20261107 ZJH 上两角
            const double g10 = vecCorner[static_cast<size_t>(r + 1) * (W + 1) + c], g11 = vecCorner[static_cast<size_t>(r + 1) * (W + 1) + c + 1];  // 20261107 ZJH 下两角
            const double gc = rd.grayAtPixel(r, c);   // 20261107 ZJH 中心
            double g = gc;   // 20261107 ZJH 这一像素的灰度
            if (g00 != gc || g01 != gc || g10 != gc || g11 != gc) {   // 20261107 ZJH 跨边缘：子采样求覆盖率
                double dSum = 0.0;   // 20261107 ZJH 子采样累加
                for (int a = 0; a < kSub; ++a) for (int b = 0; b < kSub; ++b) dSum += rd.grayAtPixel(r - 0.5 + (a + 0.5) / kSub, c - 0.5 + (b + 0.5) / kSub);
                g = dSum / (kSub * kSub);   // 20261107 ZJH 平均
            }
            vecImg[static_cast<size_t>(r) * W + c] = g;   // 20261107 ZJH 记下
        }
    }
    // 20261107 ZJH 杂物：屏幕边框（边上一圈黑带，带外是桌面灰）
    auto fnFill = [&](int r0, int c0, int r1, int c1, double g) {   // 20261107 ZJH 填一块矩形（含端点裁到图内）
        for (int r = std::max(0, r0); r <= std::min(H - 1, r1); ++r) for (int c = std::max(0, c0); c <= std::min(W - 1, c1); ++c) vecImg[static_cast<size_t>(r) * W + c] = g;
    };
    if (scene.bScreenFrame) {
        const int t = std::max(6, std::min(W, H) / 40);   // 20261107 ZJH 边框厚度
        fnFill(0, 0, t - 1, W - 1, 90.0); fnFill(H - t, 0, H - 1, W - 1, 90.0);        // 20261107 ZJH 最外一圈桌面（上下）
        fnFill(0, 0, H - 1, t - 1, 90.0); fnFill(0, W - t, H - 1, W - 1, 90.0);        // 20261107 ZJH 最外一圈桌面（左右）
        fnFill(t, t, 2 * t - 1, W - 1 - t, 12.0); fnFill(H - 2 * t, t, H - 1 - t, W - 1 - t, 12.0);   // 20261107 ZJH 黑边框（上下）
        fnFill(t, t, H - 1 - t, 2 * t - 1, 12.0); fnFill(t, W - 2 * t, H - 1 - t, W - 1 - t, 12.0);   // 20261107 ZJH 黑边框（左右）
    }
    for (const QRectF& rc : scene.vecDarkBlocks) fnFill(static_cast<int>(rc.top()), static_cast<int>(rc.left()), static_cast<int>(rc.bottom()), static_cast<int>(rc.right()), 15.0);   // 20261107 ZJH 黑块
    for (const QRectF& rc : scene.vecBrightBlocks) fnFill(static_cast<int>(rc.top()), static_cast<int>(rc.left()), static_cast<int>(rc.bottom()), static_cast<int>(rc.right()), scene.dBackground);   // 20261107 ZJH T2：亮块（底色）
    for (const QPointF& p : scene.vecDarkDots) {   // 20261107 ZJH 杂点：小黑圆（4×4 子采样抗锯齿）
        const double R = scene.dDotRadius;   // 20261107 ZJH 半径
        for (int r = static_cast<int>(p.y() - R - 2); r <= static_cast<int>(p.y() + R + 2); ++r) {
            for (int c = static_cast<int>(p.x() - R - 2); c <= static_cast<int>(p.x() + R + 2); ++c) {
                if (r < 0 || c < 0 || r >= H || c >= W) continue;   // 20261107 ZJH 图外
                int nIn = 0;   // 20261107 ZJH 落在圆内的子采样数
                for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) {
                    const double dy = r - 0.5 + (a + 0.5) / 4.0 - p.y(), dx = c - 0.5 + (b + 0.5) / 4.0 - p.x();   // 20261107 ZJH 子采样到圆心
                    if (dx * dx + dy * dy < R * R) ++nIn;   // 20261107 ZJH 圆内
                }
                double& g = vecImg[static_cast<size_t>(r) * W + c];   // 20261107 ZJH 这一像素
                g = g + (scene.dForeground - g) * nIn / 16.0;         // 20261107 ZJH 按覆盖率混黑
            }
        }
    }
    for (const QPointF& p : scene.vecRings) {   // 20261107 ZJH 杂点：黑圆环（4×4 子采样抗锯齿）
        const double Ro = scene.dRingOuter, Ri = scene.dRingInner;   // 20261107 ZJH 外 / 内半径
        for (int r = static_cast<int>(p.y() - Ro - 2); r <= static_cast<int>(p.y() + Ro + 2); ++r) {
            for (int c = static_cast<int>(p.x() - Ro - 2); c <= static_cast<int>(p.x() + Ro + 2); ++c) {
                if (r < 0 || c < 0 || r >= H || c >= W) continue;   // 20261107 ZJH 图外
                int nIn = 0;   // 20261107 ZJH 落在环上的子采样数
                for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) {
                    const double dy = r - 0.5 + (a + 0.5) / 4.0 - p.y(), dx = c - 0.5 + (b + 0.5) / 4.0 - p.x();   // 20261107 ZJH 子采样到圆心
                    const double d2 = dx * dx + dy * dy;   // 20261107 ZJH 距离平方
                    if (d2 < Ro * Ro && d2 >= Ri * Ri) ++nIn;   // 20261107 ZJH 环上
                }
                double& g = vecImg[static_cast<size_t>(r) * W + c];   // 20261107 ZJH 这一像素
                g = g + (scene.dForeground - g) * nIn / 16.0;         // 20261107 ZJH 按覆盖率混黑
            }
        }
    }
    for (const QPointF& p : scene.vecCheckerMarks) {   // 20261107 ZJH 杂点：小 2×2 棋盘（左上 / 右下黑）
        const int r0 = static_cast<int>(std::lround(p.y())), c0 = static_cast<int>(std::lround(p.x())), hh = static_cast<int>(scene.dCheckerHalf);   // 20261107 ZJH 中心与半边
        fnFill(r0 - hh, c0 - hh, r0 - 1, c0 - 1, scene.dForeground); fnFill(r0, c0, r0 + hh - 1, c0 + hh - 1, scene.dForeground);   // 20261107 ZJH 两块黑
        fnFill(r0 - hh, c0, r0 - 1, c0 + hh - 1, scene.dBackground); fnFill(r0, c0 - hh, r0 + hh - 1, c0 - 1, scene.dBackground);   // 20261107 ZJH 两块白
    }
    // 20261107 ZJH 高斯噪声 + 量化成 8 位
    std::mt19937 rng(scene.nSeed);                                  // 20261107 ZJH 固定种子
    std::normal_distribution<double> nd(0.0, scene.dNoiseSigma > 0.0 ? scene.dNoiseSigma : 1.0);   // 20261107 ZJH 噪声分布
    std::vector<unsigned char> vecByte(vecImg.size());              // 20261107 ZJH 8 位缓冲
    for (size_t i = 0; i < vecImg.size(); ++i) {   // 20261107 ZJH 逐像素
        const double g = vecImg[i] + (scene.dNoiseSigma > 0.0 ? nd(rng) : 0.0);   // 20261107 ZJH 加噪
        vecByte[i] = static_cast<unsigned char>(std::clamp(std::lround(g), 0L, 255L));   // 20261107 ZJH 量化
    }
    HImage hoImg;   // 20261107 ZJH 交回的图
    hoImg.GenImage1("byte", W, H, vecByte.data());   // 20261107 ZJH gen_image1 拷一份像素
    if (pTruth) *pTruth = synthTruthPoints(spec, cam, pose);   // 20261107 ZJH 真值
    return hoImg;   // 20261107 ZJH 交回
}

// 20261107 ZJH 渲染一张（普通板）
HImage renderSynthBoard(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose,
                        const SynthScene& scene, QVector<QPointF>* pTruth) {
    return renderBoardImpl(spec, cam, pose, scene, pTruth, nullptr);   // 20261107 ZJH 没有码块
}

// 20261107 ZJH T2：放码的内角点（同 AlignSim dmCodeCorners：主网格 X%s==0 且 Y%s==0，错排网格 X%s==s/2 且 Y%s==s/2）
QVector<QPoint> synthDmCodeCorners(const SynthDmBoard& board) {
    QVector<QPoint> vec;                                   // 20261107 ZJH 交回值
    const int s = std::max(4, board.nCodeSpacing / 2 * 2); // 20261107 ZJH 码间距取偶数（AlignSim normalized 同款）
    const int h = s / 2;                                   // 20261107 ZJH 错排偏移
    for (int y = 1; y < board.nRows; ++y) for (int x = 1; x < board.nCols; ++x) {   // 20261107 ZJH 逐个内角点
        if ((x % s == 0 && y % s == 0) || (x % s == h && y % s == h)) vec.push_back(QPoint(x, y));   // 20261107 ZJH 落在交错网格上
    }
    return vec;   // 20261107 ZJH 交回
}

// 20261107 ZJH T2：码内容。AlignSim 口径 "X,Y V1 P<格距> MM"（格距最短十进制，同 QString::number(…, 'g', 6)）；
// 真板口径把 X,Y 写成毫米（X·s, Y·s）、P2（码跨 2 格）
QString synthDmCodeText(const SynthDmBoard& board, int nX, int nY) {
    if (board.bCodeInMm) {   // 20261107 ZJH 真板口径
        return QStringLiteral("%1,%2 V1 P2 MM").arg(QString::number(nX * board.dPitchMm, 'g', 6), QString::number(nY * board.dPitchMm, 'g', 6));
    }
    return QStringLiteral("%1,%2 V1 P%3 MM").arg(nX).arg(nY).arg(QString::number(board.dPitchMm, 'g', 6));   // 20261107 ZJH AlignSim 口径
}

// 20261107 ZJH T2：渲染一张 DM 码棋盘格
HImage renderSynthDmBoard(const SynthDmBoard& board, const SynthCamera& cam, const SynthPose& pose,
                          const SynthScene& scene, QVector<SynthDmCorner>* pTruth) {
    vision::CalibGridBoardSpec spec;                  // 20261107 ZJH 底子是一块棋盘格
    spec.eType = CalibGridBoardType::Chessboard;
    spec.nCols = board.nCols;
    spec.nRows = board.nRows;
    spec.dPitchMm = board.dPitchMm;
    spec.bInvert = board.bInvert;
    DmBlocks blocks;                                  // 20261107 ZJH 码块
    blocks.nCols = board.nCols;
    blocks.vecCellToCode.assign(static_cast<size_t>(board.nCols) * static_cast<size_t>(board.nRows), -1);
    const QVector<QPoint> vecCorners = synthDmCodeCorners(board);   // 20261107 ZJH 放码的角点
    int nSymbol = 10;                                 // 20261107 ZJH 整板统一符号尺寸：取所有码所需的最大（至少 10，同 AlignSim dmLayout）
    for (const QPoint& p : vecCorners) nSymbol = std::max(nSymbol, dmSymbolSizeFor(static_cast<int>(dmEncodeAscii(synthDmCodeText(board, p.x(), p.y()).toStdString()).size())));
    for (const QPoint& p : vecCorners) {              // 20261107 ZJH 逐个码
        DmSymbol sym;                                 // 20261107 ZJH 符号
        if (!dmEncode(synthDmCodeText(board, p.x(), p.y()).toStdString(), nSymbol, &sym)) continue;   // 20261107 ZJH 编不出（不会发生：短 ASCII）
        const int nIdx = static_cast<int>(blocks.vecCorner.size());   // 20261107 ZJH 码号
        blocks.vecCorner.push_back(p);
        blocks.vecSym.push_back(sym);
        for (int dy = -1; dy <= 0; ++dy) for (int dx = -1; dx <= 0; ++dx) {   // 20261107 ZJH 以角点为中心的 2×2 格
            blocks.vecCellToCode[static_cast<size_t>(p.y() + dy) * board.nCols + (p.x() + dx)] = nIdx;
        }
    }
    // 20261107 ZJH 模块布局按 AlignSim dmLayout（像素格距 nPitchPx 下模块取整数像素、偏移取整），折回格距数
    const double dBlockPx = 2.0 * board.nPitchPx;                                          // 20261107 ZJH 码块边长（像素）
    const int nModPx = static_cast<int>(std::floor(dBlockPx / (nSymbol + 2)));             // 20261107 ZJH 模块（整数像素）
    const double dModPx = nModPx >= 1 ? nModPx : dBlockPx / (nSymbol + 2);                 // 20261107 ZJH 放不下 1 px 时用小数
    const double dOffPx = nModPx >= 1 ? std::floor((dBlockPx - dModPx * nSymbol) / 2.0) : (dBlockPx - dModPx * nSymbol) / 2.0;   // 20261107 ZJH 居中偏移
    blocks.dModule = dModPx / board.nPitchPx;                                              // 20261107 ZJH 模块（格距数）
    blocks.dOffset = dOffPx / board.nPitchPx;                                              // 20261107 ZJH 偏移（格距数）
    HImage hoImg = renderBoardImpl(spec, cam, pose, scene, nullptr, &blocks);              // 20261107 ZJH 渲染
    if (pTruth) {                                     // 20261107 ZJH 全部内角点的真值
        pTruth->clear();
        const QVector<QPointF> vecPx = synthTruthPoints(spec, cam, pose);   // 20261107 ZJH 棋盘格内角点（行优先，(nCols−1) 个一行）
        for (int y = 1; y < board.nRows; ++y) for (int x = 1; x < board.nCols; ++x) {
            SynthDmCorner c;                                                       // 20261107 ZJH 一个角点
            c.nX = x; c.nY = y;                                                    // 20261107 ZJH 格坐标
            c.ptPx = vecPx[(y - 1) * (board.nCols - 1) + (x - 1)];                // 20261107 ZJH 像素
            pTruth->push_back(c);
        }
    }
    return hoImg;   // 20261107 ZJH 交回
}

}   // namespace quartz::test
