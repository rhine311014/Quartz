// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：标定文件 calib/NNN.json 的解析与写出（模型说明见 AlignCalibRecord.h）
#include "AlignCalibRecord.h"
#include "AlignJsonUtil.h"    // AlignJsonIn 与定长数组读写
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QJsonArray>         // 数组读写
#include <algorithm>          // std::max：缺省记录的形状
#include <cmath>              // std::isfinite：评价表的非有限数
#include <limits>             // std::numeric_limits：null 读回 NaN

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxSlots = 64;           // 20261005 ZJH 结果槽数上限（16 位置 ×（1+3 扩展））
constexpr int kMaxRefineTimes = 1000;   // 20261005 ZJH 求精次数上限（防御：配错成百万次时不让引擎去跑）
constexpr int kMaxDelayMs = 600000;     // 20261005 ZJH 延时上限（ms）

// 20261005 ZJH 读 N 个像点 [[u,v] × N]（12 个走位像点）
template <std::size_t N>
bool readPoints(AlignJsonIn& in, const char* szKey, std::array<Vec2, N>* pOut, QString* pErr) {
    QJsonArray arr;                                                   // 20261005 ZJH 数组
    bool bPresent = false;                                            // 20261005 ZJH 写没写
    if (!in.optArray(szKey, &arr, &bPresent, pErr)) return false;     // 20261005 ZJH 类型不对
    if (!bPresent) {                                                  // 20261005 ZJH 缺键：保留缺省（全 0）
        return true;                                                  // 20261005 ZJH 不算错
    }
    const QString strPath = in.pathOf(QString::fromLatin1(szKey));    // 20261005 ZJH 报错路径
    if (arr.size() != static_cast<qsizetype>(N)) {                    // 20261005 ZJH 恰好 N 个
        // 20261031 ZJH 个数不对：报出路径、应有个数与实际个数
        return fail(pErr, QCoreApplication::translate("AlignCalib", "%1 应为 %2 个点，当前 %3 个").arg(strPath).arg(N).arg(arr.size()));
    }
    std::array<Vec2, N> tmp{};                                        // 20261005 ZJH 临时表
    for (int i = 0; i < static_cast<int>(N); ++i) {                   // 20261005 ZJH 逐点，边界 = N
        if (!alignVec2From(arr.at(i), alignIndexPath(strPath, i), &tmp[static_cast<std::size_t>(i)], pErr)) return false;   // 20261005 ZJH 第 i 点
    }
    *pOut = tmp;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 写 N 个像点
template <std::size_t N>
QJsonArray pointsJson(const std::array<Vec2, N>& arrPoints) {
    QJsonArray arr;                         // 20261005 ZJH 结果
    for (const Vec2& v : arrPoints) {       // 20261005 ZJH 逐点
        arr.append(alignVec2Json(v));       // 20261005 ZJH [u, v]
    }
    return arr;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个 3×3 H（9 个数，行主序）
bool readH(AlignJsonIn& in, const char* szKey, Homography* pOut, QString* pErr) {
    return in.optDoubles(szKey, pOut->arrH.data(), 9, pErr);   // 20261005 ZJH 缺键保留单位阵
}

// 20261005 ZJH 写一个 H
QJsonArray hJson(const Homography& h) {
    return alignDoublesJson(h.arrH.data(), 9);   // 20261005 ZJH [h0..h8]
}

// 20261005 ZJH 读一个位置的标定参数
bool readPosition(const QJsonObject& o, const QString& strPath, AlignCalibPosition* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignCalibPosition pos;       // 20261005 ZJH 从 BV 构造缺省起（0.2 / 0.2 / 0.5°、求精 3 次、100 ms）
    CalibParam& p = pos.param;    // 20261005 ZJH 简写
    double adStep[3] = {p.poseStep.dX, p.poseStep.dY, p.poseStep.dDeg};   // 20261005 ZJH 平台步长
    if (!in.optDoubles("step", adStep, 3, pErr)) return false;            // 20261005 ZJH [Δx, Δy, Δθ]（符号由数学库 validateCalibParam 把关）
    p.poseStep = Pose{adStep[0], adStep[1], adStep[2]};                   // 20261005 ZJH 写回
    if (!in.optVec2("camStep", &p.vCameraStep, pErr)) return false;       // 20261005 ZJH 相机轴步长
    if (!in.optDouble("refineDeg", &p.dRefineMoveDeg, pErr)) return false;                      // 20261005 ZJH 求精角
    if (!in.optInt("refineTimes", &p.nRefineTimes, 0, kMaxRefineTimes, pErr)) return false;     // 20261005 ZJH 求精次数
    if (!in.optInt("searchDelayMs", &p.nSearchDelayMs, 0, kMaxDelayMs, pErr)) return false;     // 20261005 ZJH 到位后搜索延时
    if (!in.optInt("disCor", &p.nEnableDisCor, 0, 1, pErr)) return false;                       // 20261005 ZJH 畸变校正启用（P1 遇 1 报不支持，S-CAL-13）
    if (!in.optDouble("tileX", &p.dTileX, pErr)) return false;                                  // 20261005 ZJH 畸变格 X
    if (!in.optDouble("tileY", &p.dTileY, pErr)) return false;                                  // 20261005 ZJH 畸变格 Y
    if (!in.optBool("outPoints", &p.bOutPoints, pErr)) return false;                            // 20261005 ZJH 外围点
    if (!in.optInt("thre", &p.nThre, -1000000, 1000000, pErr)) return false;                    // 20261005 ZJH 畸变阈值
    if (!in.optEnum("markPattern", &p.eMarkPattern, 0, 4, pErr)) return false;                  // 20261005 ZJH 标定方式 0..4
    if (!in.optVec2("imageSize", &pos.vImageSize, pErr)) return false;                          // 20261005 ZJH 图像尺寸
    pos.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = pos;              // 20261005 ZJH 输出
    return true;              // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个位置的标定参数
QJsonObject positionJson(const AlignCalibPosition& pos) {
    const CalibParam& p = pos.param;                                                 // 20261005 ZJH 简写
    QJsonObject o = pos.extra;                                                       // 20261005 ZJH 先铺未知键
    const double adStep[3] = {p.poseStep.dX, p.poseStep.dY, p.poseStep.dDeg};        // 20261005 ZJH 平台步长
    o.insert(QStringLiteral("step"), alignDoublesJson(adStep, 3));                   // 20261005 ZJH [Δx, Δy, Δθ]
    o.insert(QStringLiteral("camStep"), alignVec2Json(p.vCameraStep));               // 20261005 ZJH 相机轴步长
    o.insert(QStringLiteral("refineDeg"), p.dRefineMoveDeg);                         // 20261005 ZJH 求精角
    o.insert(QStringLiteral("refineTimes"), p.nRefineTimes);                         // 20261005 ZJH 求精次数
    o.insert(QStringLiteral("searchDelayMs"), p.nSearchDelayMs);                     // 20261005 ZJH 搜索延时
    o.insert(QStringLiteral("disCor"), p.nEnableDisCor);                             // 20261005 ZJH 畸变启用
    o.insert(QStringLiteral("tileX"), p.dTileX);                                     // 20261005 ZJH 畸变格 X
    o.insert(QStringLiteral("tileY"), p.dTileY);                                     // 20261005 ZJH 畸变格 Y
    o.insert(QStringLiteral("outPoints"), p.bOutPoints);                             // 20261005 ZJH 外围点
    o.insert(QStringLiteral("thre"), p.nThre);                                       // 20261005 ZJH 畸变阈值
    o.insert(QStringLiteral("markPattern"), static_cast<int>(p.eMarkPattern));       // 20261005 ZJH 标定方式
    o.insert(QStringLiteral("imageSize"), alignVec2Json(pos.vImageSize));            // 20261005 ZJH 图像尺寸
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 评价表的一个浮点：null = 算不出（NaN / Inf 落盘时写成 null），缺键保留缺省，其余必须是有限数
bool readEvalDouble(AlignJsonIn& in, const char* szKey, double* pdOut, QString* pErr) {
    const QJsonValue v = in.value(szKey);   // 20261005 ZJH 原样取（区分缺键与 null）
    if (v.isUndefined()) {                  // 20261005 ZJH 缺键：保留缺省
        return true;                        // 20261005 ZJH 不算错
    }
    if (v.isNull()) {                       // 20261005 ZJH null：当时就算不出
        *pdOut = std::numeric_limits<double>::quiet_NaN();   // 20261005 ZJH 读回 NaN（Inf 与 NaN 不再区分，都表示「不可算」）
        return true;                        // 20261005 ZJH 成功
    }
    return in.optDouble(szKey, pdOut, pErr);   // 20261005 ZJH 普通数字走严格读取
}

// 20261005 ZJH 评价表的浮点写出：非有限写 null（JSON 写不出 NaN / Inf）
QJsonValue evalDoubleJson(double dValue) {
    return std::isfinite(dValue) ? QJsonValue(dValue) : QJsonValue(QJsonValue::Null);   // 20261005 ZJH 返回数字或 null
}

// 20261005 ZJH 读评价表
bool readEvaluation(const QJsonObject& o, const QString& strPath, CalibEvaluation* pOut, QJsonObject* pExtra, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    CalibEvaluation e;            // 20261005 ZJH 从缺省起
    // 20261005 ZJH 行 0–1：九宫格与旋转方向
    if (!readEvalDouble(in, "gridCross", &e.dGridCross, pErr) || !in.optBool("gridOk", &e.bGridOk, pErr)) return false;
    // 20261031 ZJH 旋转方向检查的叉积与是否通过
    if (!readEvalDouble(in, "rotateCross", &e.dRotateCross, pErr) || !in.optBool("rotateOk", &e.bRotateOk, pErr)) return false;
    // 20261005 ZJH 行 2–4：X / Y 步长、对角
    if (!readEvalDouble(in, "xStepMax", &e.dXStepMax, pErr) || !readEvalDouble(in, "xStepMin", &e.dXStepMin, pErr) ||
        !in.optBool("xStepOk", &e.bXStepOk, pErr)) return false;
    // 20261031 ZJH Y 步长的最大、最小值与是否通过
    if (!readEvalDouble(in, "yStepMax", &e.dYStepMax, pErr) || !readEvalDouble(in, "yStepMin", &e.dYStepMin, pErr) ||
        !in.optBool("yStepOk", &e.bYStepOk, pErr)) return false;
    // 20261031 ZJH 对角步长的最大、最小值与是否通过
    if (!readEvalDouble(in, "diagMax", &e.dDiagMax, pErr) || !readEvalDouble(in, "diagMin", &e.dDiagMin, pErr) ||
        !in.optBool("diagOk", &e.bDiagOk, pErr)) return false;
    // 20261005 ZJH 行 5：旋转弦
    if (!readEvalDouble(in, "dMoveRange", &e.dDMoveRange, pErr) || !in.optBool("dChordChecked", &e.bDChordChecked, pErr) ||
        !readEvalDouble(in, "dChordDeg", &e.dDChordDeg, pErr) || !in.optBool("dMoveOk", &e.bDMoveOk, pErr)) return false;
    // 20261005 ZJH 行 6：首尾点
    if (!readEvalDouble(in, "startEndDx", &e.dStartEndDx, pErr) || !readEvalDouble(in, "startEndDy", &e.dStartEndDy, pErr) ||
        !in.optBool("startEndOk", &e.bStartEndOk, pErr)) return false;
    // 20261005 ZJH 行 7：图像比与步长比
    if (!in.optBool("ratioValid", &e.bRatioValid, pErr) || !readEvalDouble(in, "imageRatio", &e.dImageRatio, pErr) ||
        !readEvalDouble(in, "stepRatio", &e.dStepRatio, pErr) || !in.optBool("ratioOk", &e.bRatioOk, pErr)) return false;
    // 20261005 ZJH 行 8–9：极差与 h0/h4
    if (!readEvalDouble(in, "rangeX", &e.dRangeX, pErr) || !readEvalDouble(in, "rangeY", &e.dRangeY, pErr)) return false;
    // 20261031 ZJH h0 与 h4 之比与尺度检查是否通过
    if (!readEvalDouble(in, "h0OverH4", &e.dH0OverH4, pErr) || !in.optBool("scaleOk", &e.bScaleOk, pErr)) return false;
    // 20261005 ZJH 行 13–16：求精、分辨率、轴夹角、视野
    if (!in.optVec2("refineOffset", &e.vRefineOffset, pErr) || !in.optBool("refineOk", &e.bRefineOk, pErr)) return false;
    // 20261031 ZJH 标定分辨率与两轴夹角（弧度）
    if (!readEvalDouble(in, "resolution", &e.dResolution, pErr) || !readEvalDouble(in, "axisAngleRad", &e.dAxisAngleRad, pErr)) return false;
    // 20261031 ZJH 是否算出视野，以及视野的 X、Y 尺寸
    if (!in.optBool("hasFov", &e.bHasFov, pErr) || !readEvalDouble(in, "fovX", &e.dFovX, pErr) ||
        !readEvalDouble(in, "fovY", &e.dFovY, pErr)) return false;
    *pOut = e;               // 20261005 ZJH 输出
    *pExtra = in.extra();    // 20261005 ZJH 未知键（新版多出的评价行原样带着）
    return true;             // 20261005 ZJH 成功
}

// 20261005 ZJH 写评价表
QJsonObject evaluationJson(const CalibEvaluation& e, const QJsonObject& extra) {
    QJsonObject o = extra;                                                      // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("gridCross"), evalDoubleJson(e.dGridCross));        // 20261005 ZJH 行 0
    o.insert(QStringLiteral("gridOk"), e.bGridOk);                              // 20261005 ZJH 行 0 判定
    o.insert(QStringLiteral("rotateCross"), evalDoubleJson(e.dRotateCross));    // 20261005 ZJH 行 1
    o.insert(QStringLiteral("rotateOk"), e.bRotateOk);                          // 20261005 ZJH 行 1 判定
    o.insert(QStringLiteral("xStepMax"), evalDoubleJson(e.dXStepMax));          // 20261005 ZJH 行 2
    o.insert(QStringLiteral("xStepMin"), evalDoubleJson(e.dXStepMin));          // 20261005 ZJH 行 2
    o.insert(QStringLiteral("xStepOk"), e.bXStepOk);                            // 20261005 ZJH 行 2 判定
    o.insert(QStringLiteral("yStepMax"), evalDoubleJson(e.dYStepMax));          // 20261005 ZJH 行 3
    o.insert(QStringLiteral("yStepMin"), evalDoubleJson(e.dYStepMin));          // 20261005 ZJH 行 3
    o.insert(QStringLiteral("yStepOk"), e.bYStepOk);                            // 20261005 ZJH 行 3 判定
    o.insert(QStringLiteral("diagMax"), evalDoubleJson(e.dDiagMax));            // 20261005 ZJH 行 4
    o.insert(QStringLiteral("diagMin"), evalDoubleJson(e.dDiagMin));            // 20261005 ZJH 行 4
    o.insert(QStringLiteral("diagOk"), e.bDiagOk);                              // 20261005 ZJH 行 4 判定
    o.insert(QStringLiteral("dMoveRange"), evalDoubleJson(e.dDMoveRange));      // 20261005 ZJH 行 5
    o.insert(QStringLiteral("dChordChecked"), e.bDChordChecked);                // 20261005 ZJH 行 5
    o.insert(QStringLiteral("dChordDeg"), evalDoubleJson(e.dDChordDeg));        // 20261005 ZJH 行 5
    o.insert(QStringLiteral("dMoveOk"), e.bDMoveOk);                            // 20261005 ZJH 行 5 判定
    o.insert(QStringLiteral("startEndDx"), evalDoubleJson(e.dStartEndDx));      // 20261005 ZJH 行 6
    o.insert(QStringLiteral("startEndDy"), evalDoubleJson(e.dStartEndDy));      // 20261005 ZJH 行 6
    o.insert(QStringLiteral("startEndOk"), e.bStartEndOk);                      // 20261005 ZJH 行 6 判定
    o.insert(QStringLiteral("ratioValid"), e.bRatioValid);                      // 20261005 ZJH 行 7
    o.insert(QStringLiteral("imageRatio"), evalDoubleJson(e.dImageRatio));      // 20261005 ZJH 行 7
    o.insert(QStringLiteral("stepRatio"), evalDoubleJson(e.dStepRatio));        // 20261005 ZJH 行 7
    o.insert(QStringLiteral("ratioOk"), e.bRatioOk);                            // 20261005 ZJH 行 7 判定
    o.insert(QStringLiteral("rangeX"), evalDoubleJson(e.dRangeX));              // 20261005 ZJH 行 8
    o.insert(QStringLiteral("rangeY"), evalDoubleJson(e.dRangeY));              // 20261005 ZJH 行 8
    o.insert(QStringLiteral("h0OverH4"), evalDoubleJson(e.dH0OverH4));          // 20261005 ZJH 行 9
    o.insert(QStringLiteral("scaleOk"), e.bScaleOk);                            // 20261005 ZJH 行 9 判定
    o.insert(QStringLiteral("refineOffset"), alignVec2Json(e.vRefineOffset));   // 20261005 ZJH 行 13
    o.insert(QStringLiteral("refineOk"), e.bRefineOk);                          // 20261005 ZJH 行 13 判定
    o.insert(QStringLiteral("resolution"), evalDoubleJson(e.dResolution));      // 20261005 ZJH 行 14
    o.insert(QStringLiteral("axisAngleRad"), evalDoubleJson(e.dAxisAngleRad));  // 20261005 ZJH 行 15
    o.insert(QStringLiteral("hasFov"), e.bHasFov);                              // 20261005 ZJH 行 16
    o.insert(QStringLiteral("fovX"), evalDoubleJson(e.dFovX));                  // 20261005 ZJH 行 16
    o.insert(QStringLiteral("fovY"), evalDoubleJson(e.dFovY));                  // 20261005 ZJH 行 16
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个结果槽
bool readSlot(const QJsonObject& o, const QString& strPath, AlignCalibSlot* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignCalibSlot s;             // 20261005 ZJH 从缺省起（未标定）
    CalibInfo& c = s.info;        // 20261005 ZJH 简写
    if (!in.optBool("valid", &c.bValid, pErr)) return false;                          // 20261005 ZJH Valid
    if (!readH(in, "h", &c.h, pErr)) return false;                                    // 20261005 ZJH PlatTMH
    if (!in.optVec2("benchPlatform", &c.vBenchPlatform, pErr)) return false;          // 20261005 ZJH MarkPlatCoord（B）
    if (!in.optVec2("benchImage", &c.vBenchImage, pErr)) return false;                // 20261005 ZJH MarkImgCoord（m）
    if (!in.optAxis3("axisBench", &c.axisBench, pErr)) return false;                  // 20261005 ZJH PlatAxisPos（Q）
    if (!in.optDouble("imageToPlatformDeg", &c.dImageToPlatformDeg, pErr)) return false;   // 20261005 ZJH Anlge（φ）
    if (!readPoints(in, "objectImg", &c.arrObjectImg, pErr)) return false;            // 20261005 ZJH 12 个走位像点
    if (!readPoints(in, "targetImg", &c.arrTargetImg, pErr)) return false;            // 20261005 ZJH 目标平面像点（P6）
    if (!in.optVec2("refineOffset", &c.vRefineOffset, pErr)) return false;            // 20261005 ZJH 求精增量
    if (!in.optVec2("refineOffsetH1", &c.vRefineOffsetH1, pErr)) return false;        // 20261005 ZJH 全局二维码 H1 误差
    if (!in.optVec2("refineOffsetH2", &c.vRefineOffsetH2, pErr)) return false;        // 20261005 ZJH 全局二维码 H2 误差
    if (!readH(in, "h1", &c.h1, pErr)) return false;                                  // 20261005 ZJH PlatTMH1
    if (!readH(in, "h2", &c.h2, pErr)) return false;                                  // 20261005 ZJH PlatTMH2
    if (!readH(in, "h3", &c.h3, pErr)) return false;                                  // 20261005 ZJH PlatTMH3
    if (!in.optDoubles("a", c.arrA.data(), 4, pErr)) return false;                    // 20261005 ZJH PlatTM（2×2）
    if (!in.optDoubles("camA", c.arrCamA.data(), 4, pErr)) return false;              // 20261005 ZJH CamTM（2×2）
    if (!in.optVec2("camAxisBench", &c.vCamAxisBench, pErr)) return false;            // 20261005 ZJH CamPlatAxisPos
    if (!in.optVec2("camAxisPlatformBench", &c.vCamAxisPlatformBench, pErr)) return false;   // 20261005 ZJH CamAxisPlatformAxisPos
    if (!in.optDoubles("distortionP", c.distortion.arrP.data(), kDistortionParamCount, pErr)) return false;   // 20261005 ZJH 畸变 p0..p14
    if (!in.optDouble("distortionRms", &c.distortion.dRms, pErr)) return false;       // 20261005 ZJH 畸变 RMS
    QJsonObject oEval;                                                                // 20261005 ZJH 评价子对象
    if (!in.optObject("evaluation", &oEval, pErr)) return false;                      // 20261005 ZJH 取子对象
    if (!oEval.isEmpty()) {                                                           // 20261005 ZJH 有评价
        if (!readEvaluation(oEval, in.pathOf(QStringLiteral("evaluation")), &s.evaluation, &s.evaluationExtra, pErr)) return false;   // 20261005 ZJH 读
        s.bHasEvaluation = true;                                                      // 20261005 ZJH 标记有评价
    }
    s.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = s;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个结果槽
QJsonObject slotJson(const AlignCalibSlot& s) {
    const CalibInfo& c = s.info;                                                         // 20261005 ZJH 简写
    QJsonObject o = s.extra;                                                             // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("valid"), c.bValid);                                         // 20261005 ZJH Valid
    o.insert(QStringLiteral("h"), hJson(c.h));                                           // 20261005 ZJH H
    o.insert(QStringLiteral("benchPlatform"), alignVec2Json(c.vBenchPlatform));          // 20261005 ZJH B
    o.insert(QStringLiteral("benchImage"), alignVec2Json(c.vBenchImage));                // 20261005 ZJH m
    o.insert(QStringLiteral("axisBench"), alignAxis3Json(c.axisBench));                  // 20261005 ZJH Q
    o.insert(QStringLiteral("imageToPlatformDeg"), c.dImageToPlatformDeg);               // 20261005 ZJH φ
    o.insert(QStringLiteral("objectImg"), pointsJson(c.arrObjectImg));                   // 20261005 ZJH 12 像点
    o.insert(QStringLiteral("targetImg"), pointsJson(c.arrTargetImg));                   // 20261005 ZJH 目标像点
    o.insert(QStringLiteral("refineOffset"), alignVec2Json(c.vRefineOffset));            // 20261005 ZJH 求精增量
    o.insert(QStringLiteral("refineOffsetH1"), alignVec2Json(c.vRefineOffsetH1));        // 20261005 ZJH H1 误差
    o.insert(QStringLiteral("refineOffsetH2"), alignVec2Json(c.vRefineOffsetH2));        // 20261005 ZJH H2 误差
    o.insert(QStringLiteral("h1"), hJson(c.h1));                                         // 20261005 ZJH H1
    o.insert(QStringLiteral("h2"), hJson(c.h2));                                         // 20261005 ZJH H2
    o.insert(QStringLiteral("h3"), hJson(c.h3));                                         // 20261005 ZJH H3
    o.insert(QStringLiteral("a"), alignDoublesJson(c.arrA.data(), 4));                   // 20261005 ZJH A
    o.insert(QStringLiteral("camA"), alignDoublesJson(c.arrCamA.data(), 4));             // 20261005 ZJH 相机 A
    o.insert(QStringLiteral("camAxisBench"), alignVec2Json(c.vCamAxisBench));            // 20261005 ZJH 相机轴基准
    o.insert(QStringLiteral("camAxisPlatformBench"), alignVec2Json(c.vCamAxisPlatformBench));   // 20261005 ZJH 相机所在轴基准
    o.insert(QStringLiteral("distortionP"), alignDoublesJson(c.distortion.arrP.data(), kDistortionParamCount));   // 20261005 ZJH 畸变参数
    o.insert(QStringLiteral("distortionRms"), c.distortion.dRms);                        // 20261005 ZJH 畸变 RMS
    if (s.bHasEvaluation) {                                                              // 20261005 ZJH 有评价才写
        o.insert(QStringLiteral("evaluation"), evaluationJson(s.evaluation, s.evaluationExtra));            // 20261005 ZJH 评价表
    }
    return o;   // 20261005 ZJH 返回
}

}  // namespace

// 20261031 ZJH 按工位形状造一份全未标定的缺省记录
AlignCalibRecord AlignCalibRecord::makeDefault(const AlignStoreShape& shape) {
    AlignCalibRecord rec;                                                 // 20261005 ZJH 结果
    rec.vecPositions.resize(std::max(0, shape.nPositionNum));            // 20261005 ZJH 每位置一组缺省参数
    rec.vecSlots.resize(std::max(0, shape.calibSlotCount()));            // 20261005 ZJH 全部槽未标定
    return rec;                                                           // 20261005 ZJH 返回
}

// 20261031 ZJH 从标定文件的 JSON 读出标定记录，任一项不合法就返回假并说明路径与原因，输出不动
bool AlignCalibRecord::fromJson(const QJsonObject& o, AlignCalibRecord* pOut, QString* pErr) {
    if (pOut == nullptr) {   // 20261005 ZJH 防御：调用方写错
        return fail(pErr, QCoreApplication::translate("AlignCalib", "AlignCalibRecord::fromJson：输出指针为空"));  // 20261031 ZJH 输出指针为空时直接报错
    }
    AlignJsonIn in(o, QStringLiteral("calib"));                                     // 20261005 ZJH 顶层读取器
    if (!alignReadEnvelope(in, kAlignKindCalib, nullptr, pErr)) return false;       // 20261005 ZJH 文件头
    AlignCalibRecord rec;                                                           // 20261005 ZJH 先在局部读
    if (!in.optString("name", &rec.strName, pErr)) return false;                    // 20261005 ZJH 方案名
    if (!in.optEnum("markPattern", &rec.eMarkPattern, 0, 4, pErr)) return false;    // 20261005 ZJH 标定方式
    if (!in.optEnum("homographyDof", &rec.eDof, 0, 4, pErr)) return false;          // 20261005 ZJH H 自由度
    if (!in.optInt("wholeCalibPos", &rec.nWholeCalibPos, 0, kMaxSlots, pErr)) return false;   // 20261005 ZJH 全局靶标位置
    if (!in.optBool("wholeCalibPosEnable", &rec.bWholeCalibPosEnable, pErr)) return false;    // 20261005 ZJH 使能
    QJsonArray arrPos;                                                              // 20261005 ZJH 位置参数
    if (!in.optArray("positions", &arrPos, nullptr, pErr)) return false;            // 20261005 ZJH 取数组
    if (arrPos.size() > kMaxSlots) {                                                // 20261005 ZJH 越界
        // 20261031 ZJH 位置组数超上限，报出路径与实际组数
        return fail(pErr, QCoreApplication::translate("AlignCalib", "%1 最多 %2 组，当前 %3 组").arg(in.pathOf(QStringLiteral("positions"))).arg(kMaxSlots).arg(arrPos.size()));
    }
    for (int k = 0; k < arrPos.size(); ++k) {                                       // 20261005 ZJH 逐个位置，边界 = 数组长度
        const QString strPath = alignIndexPath(in.pathOf(QStringLiteral("positions")), k);   // 20261005 ZJH 路径
        QJsonObject oPos;                                                           // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrPos.at(k), strPath, &oPos, pErr)) return false;     // 20261005 ZJH 必须是对象
        AlignCalibPosition pos;                                                     // 20261005 ZJH 一组参数
        if (!readPosition(oPos, strPath, &pos, pErr)) return false;                 // 20261005 ZJH 读
        rec.vecPositions.push_back(pos);                                            // 20261005 ZJH 收下
    }
    QJsonArray arrSlots;                                                            // 20261005 ZJH 结果槽
    if (!in.optArray("slots", &arrSlots, nullptr, pErr)) return false;              // 20261005 ZJH 取数组
    if (arrSlots.size() > kMaxSlots) {                                              // 20261005 ZJH 越界
        // 20261031 ZJH 结果槽数超上限，报出路径与实际组数
        return fail(pErr, QCoreApplication::translate("AlignCalib", "%1 最多 %2 组，当前 %3 组").arg(in.pathOf(QStringLiteral("slots"))).arg(kMaxSlots).arg(arrSlots.size()));
    }
    for (int c = 0; c < arrSlots.size(); ++c) {                                     // 20261005 ZJH 逐槽，边界 = 数组长度
        const QString strPath = alignIndexPath(in.pathOf(QStringLiteral("slots")), c);   // 20261005 ZJH 路径
        QJsonObject oSlot;                                                          // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrSlots.at(c), strPath, &oSlot, pErr)) return false;  // 20261005 ZJH 必须是对象
        AlignCalibSlot s;                                                           // 20261005 ZJH 一个槽
        if (!readSlot(oSlot, strPath, &s, pErr)) return false;                      // 20261005 ZJH 读
        rec.vecSlots.push_back(s);                                                  // 20261005 ZJH 收下
    }
    rec.extra = in.extra();   // 20261005 ZJH 顶层未知键
    *pOut = rec;              // 20261005 ZJH 全部合法，整体输出
    return true;              // 20261005 ZJH 成功
}

// 20261031 ZJH 把标定记录写成 JSON，读时保留的未知键原样带回
QJsonObject AlignCalibRecord::toJson() const {
    QJsonObject o = extra;                                              // 20261005 ZJH 先铺未知键
    alignWriteEnvelope(&o, kAlignKindCalib);                            // 20261005 ZJH 文件头
    o.insert(QStringLiteral("name"), strName);                          // 20261005 ZJH 方案名
    o.insert(QStringLiteral("markPattern"), static_cast<int>(eMarkPattern));   // 20261005 ZJH 标定方式
    o.insert(QStringLiteral("homographyDof"), static_cast<int>(eDof));  // 20261005 ZJH H 自由度
    o.insert(QStringLiteral("wholeCalibPos"), nWholeCalibPos);          // 20261005 ZJH 全局靶标位置
    o.insert(QStringLiteral("wholeCalibPosEnable"), bWholeCalibPosEnable);   // 20261005 ZJH 使能
    QJsonArray arrPos;                                                  // 20261005 ZJH 位置参数
    for (const AlignCalibPosition& pos : vecPositions) {                // 20261005 ZJH 逐个
        arrPos.append(positionJson(pos));                               // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("positions"), arrPos);                      // 20261005 ZJH 写入
    QJsonArray arrSlots;                                                // 20261005 ZJH 结果槽
    for (const AlignCalibSlot& s : vecSlots) {                          // 20261005 ZJH 逐槽
        arrSlots.append(slotJson(s));                                   // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("slots"), arrSlots);                        // 20261005 ZJH 写入
    return o;   // 20261005 ZJH 返回
}

// 20261031 ZJH 核对记录的组数与工位此刻的位置数、扩展数是否一致，对不上返回假并说原因
bool AlignCalibRecord::matchesShape(const AlignStoreShape& shape, QString* pErr) const {
    if (vecPositions.size() != shape.nPositionNum) {   // 20261005 ZJH 参数组数 ≠ 位置数：位置数改过，标定作废
        return fail(pErr, QCoreApplication::translate("AlignCalib", "标定参数有 %1 组，工位位置数是 %2（位置数改过的话要重新标定）")  // 20261031 ZJH 位置参数组数与位置数不一致
                              .arg(vecPositions.size()).arg(shape.nPositionNum));
    }
    if (vecSlots.size() != shape.calibSlotCount()) {   // 20261005 ZJH 结果槽数 ≠ N ×（1 + 扩展数）（S-CFG-15）
        return fail(pErr, QCoreApplication::translate("AlignCalib", "标定结果有 %1 组，应为 %2 组（位置数 %3 ×（1 + 扩展数 %4））")  // 20261031 ZJH 结果槽数与应有槽数不一致
                              .arg(vecSlots.size()).arg(shape.calibSlotCount()).arg(shape.nPositionNum).arg(shape.nExtensionNum));
    }
    return true;   // 20261005 ZJH 形状一致
}

// 20261031 ZJH 是否标定过：任一结果槽有效即算
bool AlignCalibRecord::isCalibrated() const {
    for (const AlignCalibSlot& s : vecSlots) {   // 20261005 ZJH 逐槽看
        if (s.info.bValid) {                     // 20261005 ZJH 有一个有效就算标过
            return true;                         // 20261005 ZJH 返回真
        }
    }
    return false;   // 20261005 ZJH 一个都没有
}

}  // namespace quartz::align
