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
    for (const align::CoordPos& c : vec) {
        lstX << c.vPos.dX;
        lstY << c.vPos.dY;
        lstD << c.dAngle;
    }
    pF->insert(QLatin1String(szX), lstX);
    pF->insert(QLatin1String(szY), lstY);
    pF->insert(QLatin1String(szD), lstD);
}

// 20261011 ZJH 点号列
QVariantList pointList(const QVector<int>& vec) {
    QVariantList lst;   // 20261011 ZJH 结果
    for (int n : vec) lst << n;
    return lst;
}

// 20261011 ZJH 三个标量
void putTriple(AsmFields* pF, const char* szX, const char* szY, const char* szD, double dX, double dY, double dD) {
    pF->insert(QLatin1String(szX), QVariantList{dX});
    pF->insert(QLatin1String(szY), QVariantList{dY});
    pF->insert(QLatin1String(szD), QVariantList{dD});
}

// 20261011 ZJH 两个值逐位相同（类型也要相同；double 按位，NaN 与 NaN 算相同；嵌套列表逐个比）
bool sameValue(const QVariant& a, const QVariant& b) {
    if (a.metaType() != b.metaType()) return false;   // 20261011 ZJH 类型不同（整数 1 与浮点 1.0）就不同
    if (a.typeId() == QMetaType::Double) {
        const double x = a.toDouble(), y = b.toDouble();   // 20261011 ZJH 两个值
        if (std::isnan(x) && std::isnan(y)) return true;    // 20261011 ZJH NaN 的载荷位可能不同，一律算相同
        return std::memcmp(&x, &y, sizeof(double)) == 0;    // 20261011 ZJH 按位（差一个 ulp、+0 与 −0 都算不同）
    }
    if (a.typeId() == QMetaType::QVariantList) return asmFieldsEqual(a.toList(), b.toList());   // 20261011 ZJH 嵌套
    return a == b;   // 20261011 ZJH 其余（整数、布尔、字符串）按值
}

}   // namespace

bool asmFieldsEqual(const QVariantList& a, const QVariantList& b) {
    if (a.size() != b.size()) return false;   // 20261011 ZJH 长度不同
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (!sameValue(a.at(i), b.at(i))) return false;   // 20261011 ZJH 有一个不同
    }
    return true;   // 20261011 ZJH 全同
}

QStringList asmFieldsDiff(const AsmFields& a, const AsmFields& b) {
    QSet<QString> setKeys;   // 20261011 ZJH 两边的键
    for (auto it = a.cbegin(); it != a.cend(); ++it) setKeys.insert(it.key());
    for (auto it = b.cbegin(); it != b.cend(); ++it) setKeys.insert(it.key());
    QStringList lst;         // 20261011 ZJH 不同的键
    for (const QString& k : setKeys) {
        if (!a.contains(k) || !b.contains(k) || !asmFieldsEqual(a.value(k), b.value(k))) lst << k;
    }
    std::sort(lst.begin(), lst.end());   // 20261011 ZJH 升序（界面与用例稳定）
    return lst;
}

AsmFields asmComputeInFields(const AsmComputeIn& in) {
    AsmFields f;   // 20261011 ZJH 结果
    QVariantList lstPoint, lstTarPos, lstTarU, lstTarV, lstTarA, lstObjPos, lstObjU, lstObjV, lstObjA, lstAx, lstAy, lstAd, lstCalib;
    for (int i = 0; i < in.vecObjects.size(); ++i) {
        const AsmPointIn& o = in.vecObjects.at(i);                                       // 20261011 ZJH 对象
        const AsmPointIn* pT = i < in.vecTargets.size() ? &in.vecTargets.at(i) : nullptr;   // 20261011 ZJH 同序的目标
        lstPoint << o.nPoint;
        lstTarPos << (pT ? pT->strPosition : QString());
        lstTarU << (pT ? pT->img.vPos.dX : 0.0);
        lstTarV << (pT ? pT->img.vPos.dY : 0.0);
        lstTarA << (pT ? pT->img.dAngle : 0.0);
        lstObjPos << o.strPosition;
        lstObjU << o.img.vPos.dX;
        lstObjV << o.img.vPos.dY;
        lstObjA << o.img.dAngle;
        lstAx << o.axis.dX;
        lstAy << o.axis.dY;
        lstAd << o.axis.dD;
        lstCalib << (o.calib.bValid && pT && pT->calib.bValid);   // 20261011 ZJH 两侧标定都有效
    }
    f.insert(QStringLiteral("point"), lstPoint);
    f.insert(QStringLiteral("tarPosition"), lstTarPos);
    f.insert(QStringLiteral("tarU"), lstTarU);
    f.insert(QStringLiteral("tarV"), lstTarV);
    f.insert(QStringLiteral("tarAngle"), lstTarA);
    f.insert(QStringLiteral("objPosition"), lstObjPos);
    f.insert(QStringLiteral("objU"), lstObjU);
    f.insert(QStringLiteral("objV"), lstObjV);
    f.insert(QStringLiteral("objAngle"), lstObjA);
    f.insert(QStringLiteral("objAxisX"), lstAx);
    f.insert(QStringLiteral("objAxisY"), lstAy);
    f.insert(QStringLiteral("objAxisD"), lstAd);
    f.insert(QStringLiteral("calibOk"), lstCalib);
    return f;   // 20261011 ZJH 交回
}

AsmFields asmWorldFields(const AsmWorldPoints& w) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));
    putCoords(&f, w.vecObj, "objX", "objY", "objD");
    putCoords(&f, w.vecTar, "tarX", "tarY", "tarD");
    putTriple(&f, "a0X", "a0Y", "a0D", w.a0.dX, w.a0.dY, w.a0.dD);
    return f;
}

AsmFields asmCompFields(const AsmWorldPoints& w, const AsmCompensated& c, int nGroup) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));
    putCoords(&f, c.vecObj, "objX", "objY", "objD");
    putTriple(&f, "offX", "offY", "offD", c.used.dX, c.used.dY, c.used.dD);
    putTriple(&f, "biasX", "biasY", "biasD", c.poseBiasUsed.dX, c.poseBiasUsed.dY, c.poseBiasUsed.dDeg);   // 20261012 ZJH Q7：这一次加上的 EWMA 偏置
    f.insert(QStringLiteral("group"), QVariantList{nGroup});
    return f;
}

AsmFields asmCompInFields(const AsmWorldPoints& w, const AsmCompensated& c) {
    AsmFields f;   // 20261011 ZJH 结果
    f.insert(QStringLiteral("point"), pointList(w.vecPoints));
    putCoords(&f, c.vecObj, "objX", "objY", "objD");
    putCoords(&f, c.vecTar, "tarX", "tarY", "tarD");
    return f;
}

AsmFields asmSolveFields(const AsmSolved& s) {
    AsmFields f;   // 20261011 ZJH 结果
    putTriple(&f, "rawX", "rawY", "rawD", s.poseProduct.dX, s.poseProduct.dY, s.poseProduct.dDeg);
    putTriple(&f, "platX", "platY", "platD", s.posePlatform.dX, s.posePlatform.dY, s.posePlatform.dDeg);
    f.insert(QStringLiteral("branch"), QVariantList{s.nBranch});
    f.insert(QStringLiteral("n"), QVariantList{s.nPoints});
    return f;
}

AsmFields asmJudgeFields(const AsmJudged& j) {
    AsmFields f;   // 20261011 ZJH 结果
    const align::AlignOutputs& o = j.out;   // 20261011 ZJH P / C
    putTriple(&f, "dX", "dY", "dD", o.poseProduct.dX, o.poseProduct.dY, o.poseProduct.dDeg);
    putTriple(&f, "cX", "cY", "cD", o.posePlatformDisplay.dX, o.posePlatformDisplay.dY, o.posePlatformDisplay.dDeg);
    f.insert(QStringLiteral("overrun"), QVariantList{j.bOverrun});
    f.insert(QStringLiteral("precOk"), QVariantList{j.bPrecOk});
    return f;
}

AsmFields asmStageFields(const AsmStageOut& st, bool bWithInc) {
    AsmFields f;   // 20261011 ZJH 结果
    QStringList lstNames;   // 20261011 ZJH 轴名（数据，不译）
    for (int i = 0; i < st.target.nCount && i < align::kStageAxisMax; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        lstNames << QString::fromStdString(align::stageAxisName(st.stage, i));
        f.insert(QStringLiteral("stageAxis%1").arg(i + 1), QVariantList{st.target.arrV[k]});               // 20261011 ZJH 实轴目标
        if (bWithInc) f.insert(QStringLiteral("stageInc%1").arg(i + 1), QVariantList{st.inc.arrV[k]});   // 20261011 ZJH 实轴增量
    }
    f.insert(QStringLiteral("stageAxisCount"), QVariantList{st.target.nCount});            // 20261011 ZJH 实轴根数
    f.insert(QStringLiteral("stageAxes"), QVariantList{lstNames.join(QLatin1Char(','))});   // 20261011 ZJH 「X1,X2,Y」
    return f;
}

AsmFields asmMotionFields(const AsmWorldPoints& w, const align::AlignOutputs& o, const AsmStageOut& st) {
    AsmFields f = asmStageFields(st, true);   // 20261011 ZJH Q4-T4 先放实轴目标与增量，下面再放虚拟 A、O、增量
    putTriple(&f, "axisX", "axisY", "axisD", o.axisAbsolute.dX, o.axisAbsolute.dY, o.axisAbsolute.dD);
    putTriple(&f, "moveX", "moveY", "moveD", o.posePlatformMotion.dX, o.posePlatformMotion.dY, o.posePlatformMotion.dDeg);
    putTriple(&f, "incX", "incY", "incD", o.axisAbsolute.dX - w.a0.dX, o.axisAbsolute.dY - w.a0.dY, o.axisAbsolute.dD - w.a0.dD);
    // 20261011 ZJH D 轴单位：直线驱动（臂长 > 0）时 A 的 D 是 mm，否则是度
    const bool bLine = w.plat.eDDrive == align::DDriveType::Line && w.plat.dRotationLength > 1e-9;
    f.insert(QStringLiteral("unitD"), QVariantList{bLine ? QStringLiteral("mm") : QStringLiteral("°")});
    return f;
}

AsmFields asmPickFields(const AsmPickFrame& fr, int nSlot, const AsmPickSolved& s, const AsmStageOut& st, bool bWithStage, bool bLimitNg,
                        const align::PlatformParam& plat) {
    AsmFields f = bWithStage ? asmStageFields(st, true) : AsmFields();   // 20261013 ZJH Q9c-T3 实轴（转不到时不写，同运动输出）
    f.insert(QStringLiteral("originX"), QVariantList{fr.vOrigin.dX});   // 20261013 ZJH 料坐标系
    f.insert(QStringLiteral("originY"), QVariantList{fr.vOrigin.dY});
    f.insert(QStringLiteral("originDeg"), QVariantList{fr.dDeg});
    f.insert(QStringLiteral("span"), QVariantList{fr.dSpanMm});
    f.insert(QStringLiteral("marks"), QVariantList{fr.nMarks});
    f.insert(QStringLiteral("slot"), QVariantList{nSlot});              // 20261013 ZJH 用的槽
    f.insert(QStringLiteral("taught"), QVariantList{false});            // 20261013 ZJH 拾取这一支不示教
    putTriple(&f, "axisX", "axisY", "axisD", s.axisPick.dX, s.axisPick.dY, s.axisPick.dD);   // 20261013 ZJH 抓取位姿
    const align::Pose dev = asmPickDevOutput(s.poseDev, plat);                              // 20261013 ZJH Q9c 评审 A-I1：输出版（同计算的 P）
    putTriple(&f, "devX", "devY", "devD", dev.dX, dev.dY, dev.dDeg);                          // 20261013 ZJH 料相对示教
    f.insert(QStringLiteral("shiftMm"), QVariantList{s.dShiftMm});                         // 20261013 ZJH 离示教抓取位
    f.insert(QStringLiteral("limitNg"), QVariantList{bLimitNg});                           // 20261013 ZJH 判定超了（重放改门限时看得出变化）
    return f;
}

AsmFields asmMotionFieldsVirtual(const AsmWorldPoints& w, const align::AlignOutputs& o) {
    AsmFields f = asmMotionFields(w, o, AsmStageOut{});   // 20261012 ZJH 先按完整的造
    const QStringList lstKeys = f.keys();
    for (const QString& strKey : lstKeys) {
        if (strKey.startsWith(QStringLiteral("stage"))) f.remove(strKey);   // 20261012 ZJH 实轴字段一个都不留
    }
    return f;
}

AsmFields asmCalibWalkFields(const AsmCalibWalk& walk) {
    AsmFields f;   // 20261011 ZJH 结果
    QVariantList lstCam, lstPos, lstPoints, lstRefines;   // 20261011 ZJH 逐相机
    QVariantList lstBaseX, lstBaseY, lstBaseD;             // 20261012 ZJH Q9b-T4 每台相机那一组的基准
    for (const AsmCalibCamWalk& cw : walk.vecCams) {
        lstBaseX << cw.axisBase.dX;
        lstBaseY << cw.axisBase.dY;
        lstBaseD << cw.axisBase.dD;
        lstCam << cw.strCamera;
        lstPos << cw.strPosition;
        lstPoints << static_cast<int>(cw.vecImg.size());
        lstRefines << static_cast<int>(cw.vecRefine.size());
    }
    f.insert(QStringLiteral("camera"), lstCam);
    f.insert(QStringLiteral("position"), lstPos);
    f.insert(QStringLiteral("points"), lstPoints);
    f.insert(QStringLiteral("refines"), lstRefines);
    putTriple(&f, "baseX", "baseY", "baseD", walk.axisBase.dX, walk.axisBase.dY, walk.axisBase.dD);
    f.insert(QStringLiteral("camBaseX"), lstBaseX);   // 20261012 ZJH Q9b-T4
    f.insert(QStringLiteral("camBaseY"), lstBaseY);
    f.insert(QStringLiteral("camBaseD"), lstBaseD);
    return f;
}

AsmFields asmCalibSolveFields(const QVector<AsmCalibCamResult>& vec) {
    AsmFields f;   // 20261011 ZJH 结果
    QVariantList lstCam, lstRes, lstPhi, lstMax, lstBx, lstBy, lstEval, lstMirror;   // 20261011 ZJH 逐相机
    QVariantList lstFit;   // 20261012 ZJH Q9b-T1 逐相机的拟合口径
    for (const AsmCalibCamResult& r : vec) {
        lstFit << asmCalibFitText(r.eFit);
        lstCam << r.strCamera;
        lstRes << r.eval.dResolution;
        lstPhi << r.info.dImageToPlatformDeg;
        lstMax << r.extra.dMaxResidual;
        lstBx << r.info.vBenchPlatform.dX;
        lstBy << r.info.vBenchPlatform.dY;
        lstEval << r.bEvalOk;
        lstMirror << r.bMirror;
    }
    f.insert(QStringLiteral("camera"), lstCam);
    f.insert(QStringLiteral("resolution"), lstRes);
    f.insert(QStringLiteral("phi"), lstPhi);
    f.insert(QStringLiteral("maxResidual"), lstMax);
    f.insert(QStringLiteral("benchX"), lstBx);
    f.insert(QStringLiteral("benchY"), lstBy);
    f.insert(QStringLiteral("evalOk"), lstEval);
    f.insert(QStringLiteral("mirror"), lstMirror);
    f.insert(QStringLiteral("fit"), lstFit);   // 20261012 ZJH Q9b-T1
    return f;
}

void asmPutFields(abi::ToolContext& ctx, const AsmFields& f) {
    for (auto it = f.cbegin(); it != f.cend(); ++it) ctx.table().setScalar(ctx.strNode, it.key(), it.value());   // 20261011 ZJH 逐键写
}

AsmFields asmFieldsFromTable(abi::ToolContext& ctx, const QVector<abi::FieldDesc>& vecFields) {
    AsmFields f;   // 20261011 ZJH 结果
    for (const abi::FieldDesc& d : vecFields) {
        if (d.strName == QLatin1String(abi::kFieldOk) || d.strName == QLatin1String("err")) continue;   // 20261011 ZJH 结论另放
        const QString strKey = abi::ResultTable::keyOf(ctx.strNode, d.strName);   // 20261011 ZJH 「节点.字段」
        if (ctx.table().hasScalar(strKey)) f.insert(d.strName, ctx.table().scalar(strKey));   // 20261011 ZJH 写过的才抄
    }
    return f;
}

AsmCapsuleScope::AsmCapsuleScope(AsmRuntime& rt, abi::ToolContext& ctx, const QString& strType, const abi::ParamSet& psTool,
                                 const QVector<abi::FieldDesc>& vecFields, const QString& strNoReplay)
    : m_rt(rt), m_ctx(ctx), m_vecFields(vecFields), m_strNoReplay(strNoReplay) {
    m_cap.strNode = ctx.strNode;                                     // 20261011 ZJH 节点名
    m_cap.strType = strType;                                         // 20261011 ZJH 类型
    m_cap.nRunSeq = ctx.pRun ? ctx.pRun->nRunSeq : 0;                // 20261011 ZJH 哪一轮
    m_cap.nTsMs = QDateTime::currentMSecsSinceEpoch();               // 20261011 ZJH 时刻
    m_cap.params = psTool;                                           // 20261011 ZJH 工具生效值（含缺省）
    const abi::ParamSet psMirror = rt.nodeParams(ctx.strNode);       // 20261011 ZJH 镜像里改过的键叠上去（取值以镜像为准，裁定 Q2a-2）
    for (const QString& k : psMirror.keys()) m_cap.params.set(k, psMirror.value(k));
}

AsmCapsuleScope::~AsmCapsuleScope() {
    // 20261011 ZJH run 已经从某个出口返回：done / fail 写好的结论与输出照结果表抄
    m_cap.outputs = asmFieldsFromTable(m_ctx, m_vecFields);
    const QVariantList lstOk = m_ctx.table().scalar(abi::ResultTable::keyOf(m_ctx.strNode, QLatin1String(abi::kFieldOk)));
    const QVariantList lstErr = m_ctx.table().scalar(abi::ResultTable::keyOf(m_ctx.strNode, QStringLiteral("err")));
    m_cap.bOk = !lstOk.isEmpty() && lstOk.first().toBool();
    m_cap.nErr = lstErr.isEmpty() ? 0 : lstErr.first().toInt();
    m_cap.strErr = m_ctx.strError;
    if (!m_bReplay) {
        // 20261011 ZJH 不能重放：本来就不能（拍照 / 动平台 / 写标定），或者这一轮没算成（没有可重放的输入）
        m_cap.bReplayable = false;
        m_cap.strNoReplay = !m_strNoReplay.isEmpty() ? m_strNoReplay : QCoreApplication::translate("AsmReplay", "上次没算成：%1").arg(m_ctx.strError);
    }
    m_rt.noteCapsule(m_cap);   // 20261011 ZJH 交给运行时（每节点留最近一份）
}

void AsmCapsuleScope::setReplay(const AsmRound& round, const AsmComputeIn* pIn) {
    m_bReplay = true;                     // 20261011 ZJH 算成了
    m_cap.bReplayable = true;
    m_cap.strNoReplay.clear();
    m_cap.round = round;                  // 20261011 ZJH 这一步开跑前的本轮上下文
    if (pIn) m_cap.computeIn = *pIn;      // 20261011 ZJH 像素→世界的输入
}

AsmReplayResult asmReplay(AsmRuntime& rt, const QString& strNode) {
    AsmReplayResult r;   // 20261011 ZJH 结果
    AsmCapsule cap;      // 20261011 ZJH 上次那份
    if (!rt.capsule(strNode, &cap)) {
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」还没有在生产轮里跑过：没有胶囊可重放").arg(strNode);
        return r;
    }
    if (!cap.bReplayable) {
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」不能重放：%2").arg(strNode, cap.strNoReplay);
        return r;
    }
    QString strWhy;              // 20261011 ZJH 算不成的原因
    AsmErr e = AsmErr::None;     // 20261011 ZJH 结果码
    const QString& t = cap.strType;   // 20261011 ZJH 节点类型
    // 20261011 ZJH 补偿 / 求解 / 判定要此刻的计算段参数（参数镜像 + 引擎变量里的补偿表）
    AsmPipelineSettings set;
    if (t == QLatin1String(kTypeCompensate) || t == QLatin1String(kTypeAlignSolve) || t == QLatin1String(kTypeJudge)) {
        e = pipelineSettingsOf(rt, rt.vars().snapshot(), &set, &strWhy);
        if (e != AsmErr::None) {
            r.strWhy = strWhy;
            return r;
        }
    }
    const AsmRound& in = cap.round;   // 20261011 ZJH 这一步开跑前的本轮上下文
    if (t == QLatin1String(kTypePixelToWorld)) {
        AsmWorldPoints w;
        e = asmPixelToWorld(cap.computeIn, &w, &strWhy);
        if (e == AsmErr::None) r.fields = asmWorldFields(w);
    } else if (t == QLatin1String(kTypeCompensate)) {
        AsmCompensated c;
        e = asmCompensate(in.world, set.comp, &c, &strWhy);
        if (e == AsmErr::None) r.fields = asmCompFields(in.world, c, set.nGroup);
    } else if (t == QLatin1String(kTypeAlignSolve)) {
        AsmSolved s;
        e = asmSolve(in.world, in.comp, set.solve, &s, &strWhy);
        if (e == AsmErr::None) r.fields = asmSolveFields(s);
    } else if (t == QLatin1String(kTypeJudge)) {
        AsmJudged j;
        e = asmJudge(in.world, in.solved, set.judge, &j, &strWhy);
        if (e == AsmErr::None) r.fields = asmJudgeFields(j);
    } else if (t == QLatin1String(kTypeMotionOut)) {
        align::AlignOutputs o;
        e = asmMotionOut(in.world, in.solved, &o, &strWhy);
        AsmStageOut st;   // 20261011 ZJH Q4-T4 实轴（与在线同一口径：工位定义的物理平台）
        if (e == AsmErr::None) {
            const AsmErr eSt = asmStageOut(rt.def().stage, o.axisAbsolute, in.world.a0, &st, &strWhy);
            if (eSt == AsmErr::None) r.fields = asmMotionFields(in.world, o, st);
            else if (eSt == AsmErr::OverRun) r.fields = asmMotionFieldsVirtual(in.world, o);   // 20261012 ZJH Q4 评审 A-8：转不到 = 在线判 NG 那一支，照样重放
            else e = eSt;   // 20261012 ZJH 其它失败：算不成
        }
    } else if (t == QLatin1String(kTypeCalibSolve)) {
        // 20261011 ZJH 标定求解：H 自由度取参数镜像（同走位节点求精时的口径）
        const auto eDof = static_cast<align::HomographyDof>(rt.nodeParams(strNode).value(QStringLiteral("dof"), cap.params.value(QStringLiteral("dof"), 0)).toInt());
        // 20261012 ZJH Q9b-T1 拟合口径同在线：参数镜像（没有取胶囊里的）+ 工位定义此刻的平台构型
        const AssemblyDef defNow = rt.def();   // 20261012 ZJH 定义（拷贝）
        AsmCalibFitOpt fitOpt;
        fitOpt.eFit = asmCalibFitResolve(rt.nodeParams(strNode).value(QStringLiteral("fitAxes"), cap.params.value(QStringLiteral("fitAxes"), 0)).toInt(), defNow.stage);
        fitOpt.plat = defNow.platform;
        QVector<AsmCalibCamResult> vec;   // 20261011 ZJH 各相机
        for (const AsmCalibCamWalk& cw : in.calibWalk.vecCams) {
            AsmCalibCamResult res;
            e = asmSolveCalibCam(cw, in.calibWalk.settings, eDof, cap.nTsMs, &res, &strWhy, -1, fitOpt);
            if (e != AsmErr::None) break;
            vec.push_back(res);
        }
        if (e == AsmErr::None) r.fields = asmCalibSolveFields(vec);
    } else if (t == QLatin1String(kTypePick)) {
        // 20261013 ZJH Q9c-T3 拾取：上次的料坐标系与那一槽示教，按此刻的门限（参数镜像叠在胶囊参数上）与平台构型重算；
        // 判定超了 / 实轴转不到 = 在线判 NG 那一支，照样出字段（同运动输出）
        abi::ParamSet ps = cap.params;
        const abi::ParamSet psNow = rt.nodeParams(strNode);
        for (const QString& k : psNow.keys()) ps.set(k, psNow.value(k));
        const AssemblyDef defNow = rt.def();   // 20261013 ZJH 定义（拷贝）
        AsmPickSolved s;
        const AsmErr ePick = asmPickSolve(in.pickTeach, in.pickFrame, defNow.platform.sign, asmPickLimitsOf(ps), &s, &strWhy);
        e = ePick;
        if (e == AsmErr::None || e == AsmErr::OverRun) {
            AsmStageOut st;
            QString strStageWhy;
            const AsmErr eSt = asmStageOut(defNow.stage, s.axisPick, in.pickAxisShot, &st, &strStageWhy);
            if (eSt == AsmErr::None || eSt == AsmErr::OverRun) {
                r.fields = asmPickFields(in.pickFrame, in.nPickSlot, s, st, eSt == AsmErr::None, ePick == AsmErr::OverRun, defNow.platform);
                e = AsmErr::None;
            } else {
                e = eSt;
                strWhy = strStageWhy;
            }
        }
    } else {
        r.strWhy = QCoreApplication::translate("AsmReplay", "「%1」的类型 %2 不认得，不能重放").arg(strNode, t);
        return r;
    }
    if (e != AsmErr::None) {
        r.strWhy = QCoreApplication::translate("AsmReplay", "重放算不成：%1").arg(strWhy);
        return r;
    }
    r.bOk = true;                                     // 20261011 ZJH 成了
    r.lstChanged = asmFieldsDiff(r.fields, cap.outputs);   // 20261011 ZJH 与上次在线的差异
    return r;
}

}   // namespace quartz::assembly
