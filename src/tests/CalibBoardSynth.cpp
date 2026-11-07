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
}

// 20261107 ZJH 特征点的图案坐标（格距数，原点在图案区左上角；行优先，同 AlignSim featurePointsInPitch 去掉留白）
std::vector<QPointF> featurePattern(const CalibGridBoardSpec& spec) {
    std::vector<QPointF> vec;   // 20261107 ZJH 交回值
    if (spec.eType == CalibGridBoardType::Chessboard) {   // 20261107 ZJH 棋盘格：内角点
        for (int i = 1; i < spec.nRows; ++i) for (int j = 1; j < spec.nCols; ++j) vec.emplace_back(j, i);
    } else if (spec.eType == CalibGridBoardType::CircleAsymmetric) {   // 20261107 ZJH 非对称圆点：交错
        for (int i = 0; i < spec.nRows; ++i) for (int j = 0; j < spec.nCols; ++j) vec.emplace_back(2.0 * j + (i % 2) + 0.5, i + 0.5);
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
            return ((ix + iy) % 2 == 0) ? dFg : dBg;   // 20261107 ZJH 交回格色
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

// 20261107 ZJH 渲染一张
HImage renderSynthBoard(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose,
                        const SynthScene& scene, QVector<QPointF>* pTruth) {
    const PoseRt rt = poseRt(pose);   // 20261107 ZJH 位姿
    Renderer rd{spec, cam, scene};    // 20261107 ZJH 反投影器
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

}   // namespace quartz::test
