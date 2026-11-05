// 20261011 ZJH Q2a-T7 重放与工步字段（见头文件；设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）
#include "AsmReplay.h"
#include "AsmRuntime.h"       // 胶囊、参数镜像、引擎变量
#include "AsmStepCore.h"      // pipelineSettingsOf：此刻的计算段参数
#include "AsmTrunk.h"         // 节点类型名
#include "AsmToolsPick.h"     // 20261013 ZJH Q9c-T3 拾取的判定门限（在线与重放同一套）
#include "CheckItem.h"        // abi::kFieldOk
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 胶囊时刻
#include <QSet>
#include <algorithm>          // std::sort
#include <cmath>              // std::isnan
#include <cstring>            // std::memcmp：double 按位比

namespace quartz::assembly {

namespace {

// 20261011 ZJH 一组 CoordPos 写成 X / Y / 角三列
void putCoords(AsmFields* pF, const std::vector<align::CoordPos>& vec, const char* szX, const char* szY, const char* szD) {
    QVariantList lstX, lstY, lstD;   // 20261011 ZJH 平行列表
    for (const align::CoordPos& c : vec) {  // 20261031 ZJH 逐点拆成三列
        lstX << c.vPos.dX;                  // 20261031 ZJH X
        lstY << c.vPos.dY;                  // 20261031 ZJH Y
        lstD << c.dAngle;                   // 20261031 ZJH 角度
    }
    pF->insert(QLatin1String(szX), lstX);   // 20261031 ZJH X 列
    pF->insert(QLatin1String(szY), lstY);   // 20261031 ZJH Y 列
    pF->insert(QLatin1String(szD), lstD);   // 20261031 ZJH 角度列
}

// 20261011 ZJH 点号列
QVariantList pointList(const QVector<int>& vec) {
    QVariantList lst;   // 20261011 ZJH 结果
    for (int n : vec) lst << n;  // 20261031 ZJH 逐个点号放进列表
    return lst;                  // 20261031 ZJH 交回
}

// 20261011 ZJH 三个标量
void putTriple(AsmFields* pF, const char* szX, const char* szY, const char* szD, double dX, double dY, double dD) {
    pF->insert(QLatin1String(szX), QVariantList{dX});  // 20261031 ZJH X（单元素列表）
    pF->insert(QLatin1String(szY), QVariantList{dY});  // 20261031 ZJH Y（单元素列表）
    pF->insert(QLatin1String(szD), QVariantList{dD});  // 20261031 ZJH 第三个量（单元素列表）
}

// 20261011 ZJH 两个值逐位相同（类型也要相同；double 按位，NaN 与 NaN 算相同；嵌套列表逐个比）
bool sameValue(const QVariant& a, const QVariant& b) {
    if (a.metaType() != b.metaType()) return false;   // 20261011 ZJH 类型不同（整数 1 与浮点 1.0）就不同
    if (a.typeId() == QMetaType::Double) {                 // 20261031 ZJH 浮点：按位比，不按值比
        const double x = a.toDouble(), y = b.toDouble();   // 20261011 ZJH 两个值
        if (std::isnan(x) && std::isnan(y)) return true;    // 20261011 ZJH NaN 的载荷位可能不同，一律算相同
        return std::memcmp(&x, &y, sizeof(double)) == 0;    // 20261011 ZJH 按位（差一个 ulp、+0 与 −0 都算不同）
    }
    if (a.typeId() == QMetaType::QVariantList) return asmFieldsEqual(a.toList(), b.toList());   // 20261011 ZJH 嵌套
    return a == b;   // 20261011 ZJH 其余（整数、布尔、字符串）按值
}

}   // namespace

// 20261031 ZJH 两组字段值逐个逐位比，长度和每一项都相同才算相等
bool asmFieldsEqual(const QVariantList& a, const QVariantList& b) {
    if (a.size() != b.size()) return false;   // 20261011 ZJH 长度不同
    for (qsizetype i = 0; i < a.size(); ++i) {            // 20261031 ZJH 逐项比
        if (!sameValue(a.at(i), b.at(i))) return false;   // 20261011 ZJH 有一个不同
    }
    return true;   // 20261011 ZJH 全同
}

// 20261031 ZJH 两组字段里值不同的键（只一边有的也算），升序交回
QStringList asmFieldsDiff(const AsmFields& a, const AsmFields& b) {
    QSet<QString> setKeys;   // 20261011 ZJH 两边的键
    for (auto it = a.cbegin(); it != a.cend(); ++it) setKeys.insert(it.key());  // 20261031 ZJH 收 a 的键
    for (auto it = b.cbegin(); it != b.cend(); ++it) setKeys.insert(it.key());  // 20261031 ZJH 收 b 的键
    QStringList lst;         // 20261011 ZJH 不同的键
    for (const QString& k : setKeys) {   // 20261031 ZJH 逐键比
        // 20261031 ZJH 只一边有或值不同：记下
        if (!a.contains(k) || !b.contains(k) || !asmFieldsEqual(a.value(k), b.value(k))) lst << k;
    }
    std::sort(lst.begin(), lst.end());   // 20261011 ZJH 升序（界面与用例稳定）
    return lst;  // 20261031 ZJH 交回不同的键
}

// 20261031 ZJH 像素换世界那一步的输入字段：逐点的位置名、像素、角度、拍照轴位、标定有没有
AsmFields asmComputeInFields(const AsmComputeIn& in) {
    AsmFields f;   // 20261011 ZJH 结果
    // 20261031 ZJH 各列（平行列表，下标 = 点的序号）
    QVariantList lstPoint, lstTarPos, lstTarU, lstTarV, lstTarA, lstObjPos, lstObjU, lstObjV, lstObjA, lstAx, lstAy, lstAd, lstCalib;
    for (int i = 0; i < in.vecObjects.size(); ++i) {  // 20261031 ZJH 按对象逐点取
        const AsmPointIn& o = in.vecObjects.at(i);                                       // 20261011 ZJH 对象
        const AsmPointIn* pT = i < in.vecTargets.size() ? &in.vecTargets.at(i) : nullptr;   // 20261011 ZJH 同序的目标
        lstPoint << o.nPoint;  // 20261031 ZJH 点号
        lstTarPos << (pT ? pT->strPosition : QString());  // 20261031 ZJH 目标位置名（没有目标时空）
        lstTarU << (pT ? pT->img.vPos.dX : 0.0);          // 20261031 ZJH 目标像素 U
        lstTarV << (pT ? pT->img.vPos.dY : 0.0);          // 20261031 ZJH 目标像素 V
        lstTarA << (pT ? pT->img.dAngle : 0.0);           // 20261031 ZJH 目标图里的角度
        lstObjPos << o.strPosition;                       // 20261031 ZJH 对象位置名
        lstObjU << o.img.vPos.dX;  // 20261031 ZJH 对象像素 U
        lstObjV << o.img.vPos.dY;  // 20261031 ZJH 对象像素 V
        lstObjA << o.img.dAngle;   // 20261031 ZJH 对象图里的角度
        lstAx << o.axis.dX;        // 20261031 ZJH 对象拍照轴位 X
        lstAy << o.axis.dY;        // 20261031 ZJH 对象拍照轴位 Y
        lstAd << o.axis.dD;        // 20261031 ZJH 对象拍照轴位 D
        lstCalib << (o.calib.bValid && pT && pT->calib.bValid);   // 20261011 ZJH 两侧标定都有效
    }
    f.insert(QStringLiteral("point"), lstPoint);                  // 20261031 ZJH 点号列
    f.insert(QStringLiteral("tarPosition"), lstTarPos);           // 20261031 ZJH 目标位置名列
    f.insert(QStringLiteral("tarU"), lstTarU);                    // 20261031 ZJH 目标像素 U 列
    f.insert(QStringLiteral("tarV"), lstTarV);                    // 20261031 ZJH 目标像素 V 列
    f.insert(QStringLiteral("tarAngle"), lstTarA);                // 20261031 ZJH 目标角度列
    f.insert(QStringLiteral("objPosition"), lstObjPos);           // 20261031 ZJH 对象位置名列
    f.insert(QStringLiteral("objU"), lstObjU);                    // 20261031 ZJH 对象像素 U 列
    f.insert(QStringLiteral("objV"), lstObjV);                    // 20261031 ZJH 对象像素 V 列
    f.insert(QStringLiteral("objAngle"), lstObjA);                // 20261031 ZJH 对象角度列
    f.insert(QStringLiteral("objAxisX"), lstAx);                  // 20261031 ZJH 对象拍照轴位 X 列
    f.insert(QStringLiteral("objAxisY"), lstAy);                  // 20261031 ZJH 对象拍照轴位 Y 列
    f.insert(QStringLiteral("objAxisD"), lstAd);                  // 20261031 ZJH 对象拍照轴位 D 列
    f.insert(QStringLiteral("calibOk"), lstCalib);                // 20261031 ZJH 两侧标定都有效列
    return f;   // 20261011 ZJH 交回
}

// 20261031 ZJH 像素换世界那一步的输出字段：点号、对象与目标的世界坐标、基准轴位 a0
AsmFields asmWorldFields(const AsmWorldPoints& w) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));  // 20261031 ZJH 点号
    putCoords(&f, w.vecObj, "objX", "objY", "objD");            // 20261031 ZJH 对象世界坐标
    putCoords(&f, w.vecTar, "tarX", "tarY", "tarD");            // 20261031 ZJH 修正后的目标世界坐标
    putTriple(&f, "a0X", "a0Y", "a0D", w.a0.dX, w.a0.dY, w.a0.dD);  // 20261031 ZJH 基准轴位 a0
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 补偿那一步的输出字段：补偿后的对象点、用的补偿量、EWMA 偏置、组号
AsmFields asmCompFields(const AsmWorldPoints& w, const AsmCompensated& c, int nGroup) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));  // 20261031 ZJH 点号
    putCoords(&f, c.vecObj, "objX", "objY", "objD");            // 20261031 ZJH 补偿后的对象点
    putTriple(&f, "offX", "offY", "offD", c.used.dX, c.used.dY, c.used.dD);  // 20261031 ZJH 合成后用的补偿量
    putTriple(&f, "biasX", "biasY", "biasD", c.poseBiasUsed.dX, c.poseBiasUsed.dY, c.poseBiasUsed.dDeg);   // 20261012 ZJH Q7：这一次加上的 EWMA 偏置
    f.insert(QStringLiteral("group"), QVariantList{nGroup});                 // 20261031 ZJH 补偿组号
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 求解那一步的输入字段：补偿后的对象点与目标点
AsmFields asmCompInFields(const AsmWorldPoints& w, const AsmCompensated& c) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));  // 20261031 ZJH 点号
    putCoords(&f, c.vecObj, "objX", "objY", "objD");            // 20261031 ZJH 补偿后的对象点
    putCoords(&f, c.vecTar, "tarX", "tarY", "tarD");            // 20261031 ZJH 补偿后的目标点
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 求解那一步的输出字段：产品位姿原始量、平台位姿、分支、点数
AsmFields asmSolveFields(const AsmSolved& s) {
    AsmFields f;   // 20261011 ZJH 结果
    // 20261031 ZJH 产品位姿原始量
    putTriple(&f, "rawX", "rawY", "rawD", s.poseProduct.dX, s.poseProduct.dY, s.poseProduct.dDeg);
    // 20261031 ZJH 平台位姿
    putTriple(&f, "platX", "platY", "platD", s.posePlatform.dX, s.posePlatform.dY, s.posePlatform.dDeg);
    f.insert(QStringLiteral("branch"), QVariantList{s.nBranch});  // 20261031 ZJH 走的求解分支
    f.insert(QStringLiteral("n"), QVariantList{s.nPoints});       // 20261031 ZJH 点数
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 判定那一步的输出字段：产品偏差 P、平台位移 C、超限、精度内
AsmFields asmJudgeFields(const AsmJudged& j) {
    AsmFields f;   // 20261011 ZJH 结果
    const align::AlignOutputs& o = j.out;   // 20261011 ZJH P / C
    putTriple(&f, "dX", "dY", "dD", o.poseProduct.dX, o.poseProduct.dY, o.poseProduct.dDeg);  // 20261031 ZJH 产品偏差 P
    // 20261031 ZJH 平台位移 C（显示版）
    putTriple(&f, "cX", "cY", "cD", o.posePlatformDisplay.dX, o.posePlatformDisplay.dY, o.posePlatformDisplay.dDeg);
    f.insert(QStringLiteral("overrun"), QVariantList{j.bOverrun});  // 20261031 ZJH 超限没有
    f.insert(QStringLiteral("precOk"), QVariantList{j.bPrecOk});    // 20261031 ZJH 精度内没有
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 实轴字段：逐根实轴目标（可带增量）、实轴根数、轴名
AsmFields asmStageFields(const AsmStageOut& st, bool bWithInc) {
    AsmFields f;   // 20261011 ZJH 结果
    QStringList lstNames;   // 20261011 ZJH 轴名（数据，不译）
    for (int i = 0; i < st.target.nCount && i < align::kStageAxisMax; ++i) {  // 20261031 ZJH 逐根实轴，至多上限根
        const std::size_t k = static_cast<std::size_t>(i);                    // 20261031 ZJH 下标转成无符号，取数组元素
        lstNames << QString::fromStdString(align::stageAxisName(st.stage, i));  // 20261031 ZJH 收轴名
        f.insert(QStringLiteral("stageAxis%1").arg(i + 1), QVariantList{st.target.arrV[k]});               // 20261011 ZJH 实轴目标
        if (bWithInc) f.insert(QStringLiteral("stageInc%1").arg(i + 1), QVariantList{st.inc.arrV[k]});   // 20261011 ZJH 实轴增量
    }
    f.insert(QStringLiteral("stageAxisCount"), QVariantList{st.target.nCount});            // 20261011 ZJH 实轴根数
    f.insert(QStringLiteral("stageAxes"), QVariantList{lstNames.join(QLatin1Char(','))});   // 20261011 ZJH 「X1,X2,Y」
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 运动输出字段：实轴目标与增量，再加虚拟 A、平台运动量 O、虚拟增量与 D 轴单位
AsmFields asmMotionFields(const AsmWorldPoints& w, const align::AlignOutputs& o, const AsmStageOut& st) {
    AsmFields f = asmStageFields(st, true);   // 20261011 ZJH Q4-T4 先放实轴目标与增量，下面再放虚拟 A、O、增量
    // 20261031 ZJH 虚拟绝对目标 A
    putTriple(&f, "axisX", "axisY", "axisD", o.axisAbsolute.dX, o.axisAbsolute.dY, o.axisAbsolute.dD);
    // 20261031 ZJH 平台运动量 O
    putTriple(&f, "moveX", "moveY", "moveD", o.posePlatformMotion.dX, o.posePlatformMotion.dY, o.posePlatformMotion.dDeg);
    // 20261031 ZJH 虚拟增量 = A 减 a0
    putTriple(&f, "incX", "incY", "incD", o.axisAbsolute.dX - w.a0.dX, o.axisAbsolute.dY - w.a0.dY, o.axisAbsolute.dD - w.a0.dD);
    // 20261011 ZJH D 轴单位：直线驱动（臂长 > 0）时 A 的 D 是 mm，否则是度
    const bool bLine = w.plat.eDDrive == align::DDriveType::Line && w.plat.dRotationLength > 1e-9;
    // 20261031 ZJH D 轴单位：直线驱动 mm，否则度
    f.insert(QStringLiteral("unitD"), QVariantList{bLine ? QStringLiteral("mm") : QStringLiteral("°")});
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 拾取那一步的字段：料坐标系、槽、抓取位姿、料偏差、离示教的平移、判定超了没有，转得到时带实轴
AsmFields asmPickFields(const AsmPickFrame& fr, int nSlot, const AsmPickSolved& s, const AsmStageOut& st, bool bWithStage, bool bLimitNg,
                        const align::PlatformParam& plat) {
    AsmFields f = bWithStage ? asmStageFields(st, true) : AsmFields();   // 20261013 ZJH Q9c-T3 实轴（转不到时不写，同运动输出）
    f.insert(QStringLiteral("originX"), QVariantList{fr.vOrigin.dX});   // 20261013 ZJH 料坐标系
    f.insert(QStringLiteral("originY"), QVariantList{fr.vOrigin.dY});   // 20261031 ZJH 料坐标系原点 Y
    f.insert(QStringLiteral("originDeg"), QVariantList{fr.dDeg});       // 20261031 ZJH 料坐标系朝向（度）
    f.insert(QStringLiteral("span"), QVariantList{fr.dSpanMm});         // 20261031 ZJH 两个 Mark 的间距
    f.insert(QStringLiteral("marks"), QVariantList{fr.nMarks});         // 20261031 ZJH 用了几个 Mark
    f.insert(QStringLiteral("slot"), QVariantList{nSlot});              // 20261013 ZJH 用的槽
    f.insert(QStringLiteral("taught"), QVariantList{false});            // 20261013 ZJH 拾取这一支不示教
    putTriple(&f, "axisX", "axisY", "axisD", s.axisPick.dX, s.axisPick.dY, s.axisPick.dD);   // 20261013 ZJH 抓取位姿
    const align::Pose dev = asmPickDevOutput(s.poseDev, plat);                              // 20261013 ZJH Q9c 评审 A-I1：输出版（同计算的 P）
    putTriple(&f, "devX", "devY", "devD", dev.dX, dev.dY, dev.dDeg);                          // 20261013 ZJH 料相对示教
    f.insert(QStringLiteral("shiftMm"), QVariantList{s.dShiftMm});                         // 20261013 ZJH 离示教抓取位
    f.insert(QStringLiteral("limitNg"), QVariantList{bLimitNg});                           // 20261013 ZJH 判定超了（重放改门限时看得出变化）
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 转不到时的运动输出字段：只留虚拟 A、O、增量，实轴字段全删
AsmFields asmMotionFieldsVirtual(const AsmWorldPoints& w, const align::AlignOutputs& o) {
    AsmFields f = asmMotionFields(w, o, AsmStageOut{});   // 20261012 ZJH 先按完整的造
    const QStringList lstKeys = f.keys();                 // 20261031 ZJH 先拷一份键表，边遍历边删不出错
    for (const QString& strKey : lstKeys) {               // 20261031 ZJH 逐键看
        if (strKey.startsWith(QStringLiteral("stage"))) f.remove(strKey);   // 20261012 ZJH 实轴字段一个都不留
    }
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 标定求解那一步的输入字段：各相机、用的位置、点数、求精次数、基准轴位
AsmFields asmCalibWalkFields(const AsmCalibWalk& walk) {
    AsmFields f;   // 20261011 ZJH 结果
    QVariantList lstCam, lstPos, lstPoints, lstRefines;   // 20261011 ZJH 逐相机
    QVariantList lstBaseX, lstBaseY, lstBaseD;             // 20261012 ZJH Q9b-T4 每台相机那一组的基准
    for (const AsmCalibCamWalk& cw : walk.vecCams) {       // 20261031 ZJH 逐台相机
        lstBaseX << cw.axisBase.dX;                        // 20261031 ZJH 这台相机那组的基准 X
        lstBaseY << cw.axisBase.dY;                        // 20261031 ZJH 基准 Y
        lstBaseD << cw.axisBase.dD;                        // 20261031 ZJH 基准 D
        lstCam << cw.strCamera;  // 20261031 ZJH 相机名
        lstPos << cw.strPosition;  // 20261031 ZJH 位置名
        lstPoints << static_cast<int>(cw.vecImg.size());   // 20261031 ZJH 走位点数
        lstRefines << static_cast<int>(cw.vecRefine.size());  // 20261031 ZJH 求精次数
    }
    f.insert(QStringLiteral("camera"), lstCam);               // 20261031 ZJH 相机列
    f.insert(QStringLiteral("position"), lstPos);             // 20261031 ZJH 位置列
    f.insert(QStringLiteral("points"), lstPoints);            // 20261031 ZJH 点数列
    f.insert(QStringLiteral("refines"), lstRefines);          // 20261031 ZJH 求精次数列
    // 20261031 ZJH 整次走位的基准轴位
    putTriple(&f, "baseX", "baseY", "baseD", walk.axisBase.dX, walk.axisBase.dY, walk.axisBase.dD);
    f.insert(QStringLiteral("camBaseX"), lstBaseX);   // 20261012 ZJH Q9b-T4
    f.insert(QStringLiteral("camBaseY"), lstBaseY);   // 20261031 ZJH 各相机基准 Y 列
    f.insert(QStringLiteral("camBaseD"), lstBaseD);   // 20261031 ZJH 各相机基准 D 列
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 标定求解那一步的输出字段：逐相机分辨率、φ、残差、B、评价、镜像、拟合口径
AsmFields asmCalibSolveFields(const QVector<AsmCalibCamResult>& vec) {
    AsmFields f;   // 20261011 ZJH 结果
    QVariantList lstCam, lstRes, lstPhi, lstMax, lstBx, lstBy, lstEval, lstMirror;   // 20261011 ZJH 逐相机
    QVariantList lstFit;   // 20261012 ZJH Q9b-T1 逐相机的拟合口径
    for (const AsmCalibCamResult& r : vec) {  // 20261031 ZJH 逐台相机
        lstFit << asmCalibFitText(r.eFit);    // 20261031 ZJH 拟合口径（给人看的）
        lstCam << r.strCamera;                // 20261031 ZJH 相机名
        lstRes << r.eval.dResolution;         // 20261031 ZJH 分辨率
        lstPhi << r.info.dImageToPlatformDeg;  // 20261031 ZJH 像素到平台的转角 φ
        lstMax << r.extra.dMaxResidual;        // 20261031 ZJH 最大残差
        lstBx << r.info.vBenchPlatform.dX;     // 20261031 ZJH 基准点平台坐标 B 的 X
        lstBy << r.info.vBenchPlatform.dY;     // 20261031 ZJH 基准点平台坐标 B 的 Y
        lstEval << r.bEvalOk;                  // 20261031 ZJH 评价过没过
        lstMirror << r.bMirror;                // 20261031 ZJH 镜像没有
    }
    f.insert(QStringLiteral("camera"), lstCam);  // 20261031 ZJH 相机列
    f.insert(QStringLiteral("resolution"), lstRes);  // 20261031 ZJH 分辨率列
    f.insert(QStringLiteral("phi"), lstPhi);         // 20261031 ZJH φ 列
    f.insert(QStringLiteral("maxResidual"), lstMax);  // 20261031 ZJH 最大残差列
    f.insert(QStringLiteral("benchX"), lstBx);        // 20261031 ZJH B 的 X 列
    f.insert(QStringLiteral("benchY"), lstBy);        // 20261031 ZJH B 的 Y 列
    f.insert(QStringLiteral("evalOk"), lstEval);      // 20261031 ZJH 评价列
    f.insert(QStringLiteral("mirror"), lstMirror);    // 20261031 ZJH 镜像列
    f.insert(QStringLiteral("fit"), lstFit);   // 20261012 ZJH Q9b-T1
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 一组字段写进结果表（这个节点名下）
void asmPutFields(abi::ToolContext& ctx, const AsmFields& f) {
    for (auto it = f.cbegin(); it != f.cend(); ++it) ctx.table().setScalar(ctx.strNode, it.key(), it.value());   // 20261011 ZJH 逐键写
}

// 20261031 ZJH 从结果表读回这个节点声明的输出字段（结论另放，不抄）
AsmFields asmFieldsFromTable(abi::ToolContext& ctx, const QVector<abi::FieldDesc>& vecFields) {
    AsmFields f;   // 20261011 ZJH 结果
    for (const abi::FieldDesc& d : vecFields) {  // 20261031 ZJH 逐个声明的字段
        if (d.strName == QLatin1String(abi::kFieldOk) || d.strName == QLatin1String("err")) continue;   // 20261011 ZJH 结论另放
        const QString strKey = abi::ResultTable::keyOf(ctx.strNode, d.strName);   // 20261011 ZJH 「节点.字段」
        if (ctx.table().hasScalar(strKey)) f.insert(d.strName, ctx.table().scalar(strKey));   // 20261011 ZJH 写过的才抄
    }
    return f;  // 20261031 ZJH 交回
}

// 20261031 ZJH 构造：记下节点名、类型、轮次、时刻与参数（镜像改过的键叠上去）
AsmCapsuleScope::AsmCapsuleScope(AsmRuntime& rt, abi::ToolContext& ctx, const QString& strType, const abi::ParamSet& psTool,
                                 const QVector<abi::FieldDesc>& vecFields, const QString& strNoReplay)
    : m_rt(rt), m_ctx(ctx), m_vecFields(vecFields), m_strNoReplay(strNoReplay) {
    m_cap.strNode = ctx.strNode;                                     // 20261011 ZJH 节点名
    m_cap.strType = strType;                                         // 20261011 ZJH 类型
    m_cap.nRunSeq = ctx.pRun ? ctx.pRun->nRunSeq : 0;                // 20261011 ZJH 哪一轮
    m_cap.nTsMs = QDateTime::currentMSecsSinceEpoch();               // 20261011 ZJH 时刻
    m_cap.params = psTool;                                           // 20261011 ZJH 工具生效值（含缺省）
    const abi::ParamSet psMirror = rt.nodeParams(ctx.strNode);       // 20261011 ZJH 镜像里改过的键叠上去（取值以镜像为准，裁定 Q2a-2）
    for (const QString& k : psMirror.keys()) m_cap.params.set(k, psMirror.value(k));  // 20261031 ZJH 镜像改过的键逐个覆盖
}

// 20261031 ZJH 析构即收尾：从结果表抄输出与结论，没算成就记为不能重放，交给运行时
AsmCapsuleScope::~AsmCapsuleScope() {
    // 20261011 ZJH run 已经从某个出口返回：done / fail 写好的结论与输出照结果表抄
    m_cap.outputs = asmFieldsFromTable(m_ctx, m_vecFields);
    // 20261031 ZJH 读结果表里本节点的结论字段
    const QVariantList lstOk = m_ctx.table().scalar(abi::ResultTable::keyOf(m_ctx.strNode, QLatin1String(abi::kFieldOk)));
    // 20261031 ZJH 读结果表里本节点的错误码
    const QVariantList lstErr = m_ctx.table().scalar(abi::ResultTable::keyOf(m_ctx.strNode, QStringLiteral("err")));
    m_cap.bOk = !lstOk.isEmpty() && lstOk.first().toBool();  // 20261031 ZJH 结论：有且为真才算成
    m_cap.nErr = lstErr.isEmpty() ? 0 : lstErr.first().toInt();  // 20261031 ZJH 错误码：没有记 0
    m_cap.strErr = m_ctx.strError;  // 20261031 ZJH 失败原因原样带上
    if (!m_bReplay) {               // 20261031 ZJH 没调过 setReplay：不能重放
        // 20261011 ZJH 不能重放：本来就不能（拍照 / 动平台 / 写标定），或者这一轮没算成（没有可重放的输入）
        m_cap.bReplayable = false;
        // 20261031 ZJH 原因：本来就不能重放的给构造时的原因，否则说上次没算成
        m_cap.strNoReplay = !m_strNoReplay.isEmpty() ? m_strNoReplay : QCoreApplication::translate("AsmReplay", "上次没算成：%1").arg(m_ctx.strError);
    }
    m_rt.noteCapsule(m_cap);   // 20261011 ZJH 交给运行时（每节点留最近一份）
}

// 20261031 ZJH 计算工步算成时调：标为可重放，带上本轮上下文与像素输入
void AsmCapsuleScope::setReplay(const AsmRound& round, const AsmComputeIn* pIn) {
    m_bReplay = true;                     // 20261011 ZJH 算成了
    m_cap.bReplayable = true;             // 20261031 ZJH 可重放
    m_cap.strNoReplay.clear();            // 20261031 ZJH 清掉不能重放的原因
    m_cap.round = round;                  // 20261011 ZJH 这一步开跑前的本轮上下文
    if (pIn) m_cap.computeIn = *pIn;      // 20261011 ZJH 像素→世界的输入
}

// 20261031 ZJH 重放一个节点：取最近一份胶囊，按类型用此刻参数重算，交回新输出与差异
AsmReplayResult asmReplay(AsmRuntime& rt, const QString& strNode) {
    AsmReplayResult r;   // 20261011 ZJH 结果
    AsmCapsule cap;      // 20261011 ZJH 上次那份
    if (!rt.capsule(strNode, &cap)) {  // 20261031 ZJH 没有胶囊
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」还没有在生产轮里跑过：没有胶囊可重放").arg(strNode);  // 20261031 ZJH 原因：还没在生产轮里跑过
        return r;                      // 20261031 ZJH 交回不成
    }
    if (!cap.bReplayable) {            // 20261031 ZJH 胶囊标为不能重放
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」不能重放：%2").arg(strNode, cap.strNoReplay);  // 20261031 ZJH 原因：带上胶囊里的原因
        return r;                // 20261031 ZJH 交回不成
    }
    QString strWhy;              // 20261011 ZJH 算不成的原因
    AsmErr e = AsmErr::None;     // 20261011 ZJH 结果码
    const QString& t = cap.strType;   // 20261011 ZJH 节点类型
    // 20261011 ZJH 补偿 / 求解 / 判定要此刻的计算段参数（参数镜像 + 引擎变量里的补偿表）
    AsmPipelineSettings set;
    if (t == QLatin1String(kTypeCompensate) || t == QLatin1String(kTypeAlignSolve) || t == QLatin1String(kTypeJudge)) {  // 20261031 ZJH 补偿、求解、判定三类要此刻的计算段参数
        // 20261031 ZJH 取此刻的计算段参数（参数镜像加引擎变量快照）
        e = pipelineSettingsOf(rt, rt.vars().snapshot(), &set, &strWhy);
        if (e != AsmErr::None) {  // 20261031 ZJH 参数取不出
            r.strWhy = strWhy;    // 20261031 ZJH 原因照给
            return r;             // 20261031 ZJH 交回不成
        }
    }
    const AsmRound& in = cap.round;   // 20261011 ZJH 这一步开跑前的本轮上下文
    if (t == QLatin1String(kTypePixelToWorld)) {  // 20261031 ZJH 像素换世界
        AsmWorldPoints w;             // 20261031 ZJH 世界点
        e = asmPixelToWorld(cap.computeIn, &w, &strWhy);  // 20261031 ZJH 用胶囊里的像素输入重算
        if (e == AsmErr::None) r.fields = asmWorldFields(w);  // 20261031 ZJH 算成了：出字段
    } else if (t == QLatin1String(kTypeCompensate)) {         // 20261031 ZJH 补偿
        AsmCompensated c;  // 20261031 ZJH 补偿结果
        e = asmCompensate(in.world, set.comp, &c, &strWhy);   // 20261031 ZJH 用本轮的世界点与此刻补偿设置重算
        if (e == AsmErr::None) r.fields = asmCompFields(in.world, c, set.nGroup);  // 20261031 ZJH 算成了：出字段
    } else if (t == QLatin1String(kTypeAlignSolve)) {         // 20261031 ZJH 求解
        AsmSolved s;  // 20261031 ZJH 求解结果
        e = asmSolve(in.world, in.comp, set.solve, &s, &strWhy);                   // 20261031 ZJH 用本轮的世界点、补偿结果与此刻求解设置重算
        if (e == AsmErr::None) r.fields = asmSolveFields(s);                       // 20261031 ZJH 算成了：出字段
    } else if (t == QLatin1String(kTypeJudge)) {  // 20261031 ZJH 判定
        AsmJudged j;  // 20261031 ZJH 判定结果
        e = asmJudge(in.world, in.solved, set.judge, &j, &strWhy);                 // 20261031 ZJH 用本轮的世界点、求解结果与此刻门限重算
        if (e == AsmErr::None) r.fields = asmJudgeFields(j);                       // 20261031 ZJH 算成了：出字段
    } else if (t == QLatin1String(kTypeMotionOut)) {  // 20261031 ZJH 运动输出
        align::AlignOutputs o;  // 20261031 ZJH 输出量
        e = asmMotionOut(in.world, in.solved, &o, &strWhy);                        // 20261031 ZJH 用本轮的世界点与求解结果重算
        AsmStageOut st;   // 20261011 ZJH Q4-T4 实轴（与在线同一口径：工位定义的物理平台）
        if (e == AsmErr::None) {  // 20261031 ZJH 算成了：再换实轴
            // 20261031 ZJH 按此刻工位定义的物理平台换实轴
            const AsmErr eSt = asmStageOut(rt.def().stage, o.axisAbsolute, in.world.a0, &st, &strWhy);
            if (eSt == AsmErr::None) r.fields = asmMotionFields(in.world, o, st);              // 20261031 ZJH 转得到：出完整字段
            else if (eSt == AsmErr::OverRun) r.fields = asmMotionFieldsVirtual(in.world, o);   // 20261012 ZJH Q4 评审 A-8：转不到 = 在线判 NG 那一支，照样重放
            else e = eSt;   // 20261012 ZJH 其它失败：算不成
        }
    } else if (t == QLatin1String(kTypeCalibSolve)) {  // 20261031 ZJH 标定求解
        // 20261011 ZJH 标定求解：H 自由度取参数镜像（同走位节点求精时的口径）
        const auto eDof = static_cast<align::HomographyDof>(rt.nodeParams(strNode).value(QStringLiteral("dof"), cap.params.value(QStringLiteral("dof"), 0)).toInt());
        // 20261012 ZJH Q9b-T1 拟合口径同在线：参数镜像（没有取胶囊里的）+ 工位定义此刻的平台构型
        const AssemblyDef defNow = rt.def();   // 20261012 ZJH 定义（拷贝）
        AsmCalibFitOpt fitOpt;                 // 20261031 ZJH 拟合选项
        // 20261031 ZJH 拟合口径：参数镜像优先，没有取胶囊里的
        fitOpt.eFit = asmCalibFitResolve(rt.nodeParams(strNode).value(QStringLiteral("fitAxes"), cap.params.value(QStringLiteral("fitAxes"), 0)).toInt(), defNow.stage);
        fitOpt.plat = defNow.platform;    // 20261031 ZJH 逻辑平台取此刻的
        QVector<AsmCalibCamResult> vec;   // 20261011 ZJH 各相机
        for (const AsmCalibCamWalk& cw : in.calibWalk.vecCams) {  // 20261031 ZJH 逐台相机重解
            AsmCalibCamResult res;        // 20261031 ZJH 这台相机的结果
            // 20261031 ZJH 用胶囊里的走位数据重解这台相机
            e = asmSolveCalibCam(cw, in.calibWalk.settings, eDof, cap.nTsMs, &res, &strWhy, -1, fitOpt);
            if (e != AsmErr::None) break;  // 20261031 ZJH 有一台解不出就停
            vec.push_back(res);            // 20261031 ZJH 收下这一台
        }
        if (e == AsmErr::None) r.fields = asmCalibSolveFields(vec);  // 20261031 ZJH 都解出来了：出字段
    } else if (t == QLatin1String(kTypePick)) {                      // 20261031 ZJH 拾取
        // 20261013 ZJH Q9c-T3 拾取：上次的料坐标系与那一槽示教，按此刻的门限（参数镜像叠在胶囊参数上）与平台构型重算；
        // 判定超了 / 实轴转不到 = 在线判 NG 那一支，照样出字段（同运动输出）
        abi::ParamSet ps = cap.params;
        const abi::ParamSet psNow = rt.nodeParams(strNode);  // 20261031 ZJH 此刻的参数镜像
        for (const QString& k : psNow.keys()) ps.set(k, psNow.value(k));  // 20261031 ZJH 镜像里的键逐个覆盖
        const AssemblyDef defNow = rt.def();   // 20261013 ZJH 定义（拷贝）
        AsmPickSolved s;                       // 20261031 ZJH 拾取求解结果
        // 20261031 ZJH 用上次的料坐标系与示教、此刻门限与轴向重算
        const AsmErr ePick = asmPickSolve(in.pickTeach, in.pickFrame, defNow.platform.sign, asmPickLimitsOf(ps), &s, &strWhy);
        e = ePick;  // 20261031 ZJH 结果码
        if (e == AsmErr::None || e == AsmErr::OverRun) {  // 20261031 ZJH 成功或判定超限都照样出字段
            AsmStageOut st;  // 20261031 ZJH 实轴目标
            QString strStageWhy;  // 20261031 ZJH 转不到的原因
            // 20261031 ZJH 抓取位姿换成实轴
            const AsmErr eSt = asmStageOut(defNow.stage, s.axisPick, in.pickAxisShot, &st, &strStageWhy);
            if (eSt == AsmErr::None || eSt == AsmErr::OverRun) {  // 20261031 ZJH 转得到或超范围：出字段
                // 20261031 ZJH 出拾取字段（转得到才带实轴，超限标记取判定结果）
                r.fields = asmPickFields(in.pickFrame, in.nPickSlot, s, st, eSt == AsmErr::None, ePick == AsmErr::OverRun, defNow.platform);
                e = AsmErr::None;  // 20261031 ZJH 判 NG 那一支照样算重放成功
            } else {               // 20261031 ZJH 其它失败
                e = eSt;           // 20261031 ZJH 结果码取换实轴的
                strWhy = strStageWhy;  // 20261031 ZJH 原因取换实轴的
            }
        }
    } else {  // 20261031 ZJH 其余类型
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」的类型 %2 不认得，不能重放").arg(strNode, t);  // 20261031 ZJH 原因：类型不认得
        return r;  // 20261031 ZJH 交回不成
    }
    if (e != AsmErr::None) {  // 20261031 ZJH 算不成
        r.strWhy = QCoreApplication::translate("AsmReplay", "重放算不成：%1").arg(strWhy);  // 20261031 ZJH 原因：带上算不成的原因
        return r;             // 20261031 ZJH 交回不成
    }
    r.bOk = true;                                     // 20261011 ZJH 成了
    r.lstChanged = asmFieldsDiff(r.fields, cap.outputs);   // 20261011 ZJH 与上次在线的差异
    return r;  // 20261031 ZJH 交回重放结果
}

}   // namespace quartz::assembly
