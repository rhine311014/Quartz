#include "PrecisionCheckJob.h"

#include "CalibSolver.h"     // 20261012 ZJH vision::CalibSolver::plateReprojection（第 5 步）
#include "GoldenSample.h"    // 20261012 ZJH 金样指标、比对、存取（第 1 步）
#include "Logger.h"          // 20261012 ZJH 评审 A-M3：回起点失败记错误日志（进报警 / 日志面板）
#include "PathExpand.h"      // 20261012 ZJH abi::resolveRecipePath（板描述文件在不在；与求解同一个解析）
#include "CalibPlateFiles.h"  // 20261108 ZJH T3：内置板描述文件（calibBuiltinPlateRef / calibResolvePlateDescr）
#include "PrecisionMath.h"   // 20261012 ZJH sigma3、rotationCenterFromTurn、stepLinearity

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QMetaObject>
#include <QSet>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace quartz::ui {

using vision::precision::PrecisionResult;  // 20261031 ZJH 下文直接用的体检结果类型
using vision::precision::PrecisionStatus;  // 20261031 ZJH 结局状态（没测、通过、超差、不适用、没测成、待录入）
using vision::precision::PrecisionStep;    // 20261031 ZJH 九步的步号
using vision::precision::PrecisionThresholds;  // 20261031 ZJH 各步阈值

namespace {

constexpr double kPi = 3.14159265358979323846;                       // 20261012 ZJH π（MSVC 缺省不给 M_PI）
constexpr double kUmPerMm = 1000.0;                                   // 20261012 ZJH mm → µm
const double kNaN = std::numeric_limits<double>::quiet_NaN();         // 20261012 ZJH 没有测值

// 20261012 ZJH 缺钩子的说法：点名缺哪个（组合根没接上），现场与日志一眼看出是接线问题不是机器问题
QString missingHook(const char* szName) {
    // 20261031 ZJH 点名缺的钩子
    return QCoreApplication::translate("PrecisionCheckJob", "缺钩子 %1（组合根没接上）").arg(QString::fromLatin1(szName));
}

// 20261012 ZJH 评审 A-I1：正在处理的异常说成一句话（只在 catch 块里调：里面会重抛一次再分类）
QString currentExceptionText() {
    try {        // 20261031 ZJH 按类型分别接住
        throw;   // 20261012 ZJH 重抛当前异常，按类型取原文
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH HALCON 异常：取它的错误文字
        // 20261031 ZJH 说 HALCON 异常与原文
        return QCoreApplication::translate("PrecisionCheckJob", "出了 HALCON 异常：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
    } catch (const std::exception& e) {  // 20261031 ZJH 标准库异常：取 what
        // 20261031 ZJH 说异常与原文
        return QCoreApplication::translate("PrecisionCheckJob", "出了异常：%1").arg(QString::fromUtf8(e.what()));
    } catch (...) {  // 20261031 ZJH 别的类型
        return QCoreApplication::translate("PrecisionCheckJob", "出了未知异常");  // 20261031 ZJH 说未知异常
    }
}

// 20261012 ZJH 中途中止的说法
QString abortedText() {
    return QCoreApplication::translate("PrecisionCheckJob", "中途中止");  // 20261031 ZJH 交回中止的说法
}

// 20261012 ZJH 坐标格式：mm 保留 4 位（0.1 µm），µm 保留 2 位
QString mmText(double d) { return QString::number(d, 'f', 4); }
QString umText(double d) { return QString::number(d, 'f', 2); }  // 20261031 ZJH µm 保留 2 位

// 20261012 ZJH 测值 ≤ 阈值算通过（NaN 不通过）
PrecisionStatus judge(double dValue, double dLimit) {
    return (std::isfinite(dValue) && dValue <= dLimit) ? PrecisionStatus::Pass : PrecisionStatus::Fail;   // 20261012 ZJH 返回判定
}

}   // 20261012 ZJH namespace

// 20261031 ZJH 猜板描述文件：标定只记了文件名，按 HALCON 自带的 calib 目录找，猜不出交回空（20261108 ZJH T3：内置的 22 个先走内置）
QString guessPlateDescr(const vision::CalibPlateData& plate) {
    const QString strName = QFileInfo(plate.strPlateDescr.trimmed()).fileName();   // 20261012 ZJH 标定只记了文件名
    // 20261012 ZJH 只认 HALCON 的板描述文件；编码棋盘格记的是一句描述，猜不出来
    if (!strName.endsWith(QStringLiteral(".descr"), Qt::CaseInsensitive) && !strName.endsWith(QStringLiteral(".cpd"), Qt::CaseInsensitive)) {
        return QString();   // 20261012 ZJH 返回空：要现场选
    }
    // 20261108 ZJH T3：名字是内置那 22 个之一 → 内置的（${APPDIR}/calib/<名>，现场没有 HALCON 安装目录也在）
    const QString strBuiltin = vision::calibBuiltinPlateNameOf(strName);
    if (!strBuiltin.isEmpty()) return vision::calibBuiltinPlateRef(strBuiltin);   // 20261108 ZJH 返回内置的写法
    return QStringLiteral("${HALCONROOT}/calib/") + strName;   // 20261012 ZJH 返回 HALCON 自带板目录下的同名文件（不是内置名的老规矩）
}

// 20261031 ZJH 第 9 步手工录入的结果：跳变取绝对值与阈值比，说明写手工录入与备注
PrecisionResult precisionManualResult(const PrecisionTarget& t, double dJumpUm, const QString& strNote, const PrecisionThresholds& thr) {
    PrecisionResult r;  // 20261031 ZJH 要交回的结果
    r.eStep = PrecisionStep::Placement;                                     // 20261012 ZJH 第 9 步
    r.strTarget = t.strLabel.isEmpty() ? t.strStation : t.strLabel;         // 20261012 ZJH 对象
    r.tsWhen = QDateTime::currentDateTime();                                // 20261012 ZJH 录入时刻
    r.dValue = std::fabs(dJumpUm);                                          // 20261012 ZJH 跳变按绝对值判
    r.dLimit = thr.dPlacementJumpUm;                                        // 20261012 ZJH 阈值
    r.strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    r.eStatus = judge(r.dValue, r.dLimit);                                  // 20261012 ZJH 与阈值比
    // 20261031 ZJH 说明：手工录入，有备注就接上
    r.strDetail = strNote.trimmed().isEmpty() ? QCoreApplication::translate("PrecisionCheckJob", "手工录入")
                                              : QCoreApplication::translate("PrecisionCheckJob", "手工录入：%1").arg(strNote.trimmed());
    // 20261031 ZJH 原始数据：录入的跳变
    r.lstData << QCoreApplication::translate("PrecisionCheckJob", "手工录入的跳变 %1 µm").arg(umText(dJumpUm));
    return r;   // 20261012 ZJH 返回录入结果
}

// ============================================================================
// 20261012 ZJH PrecisionRunner
// ============================================================================

PrecisionRunner::PrecisionRunner(PrecisionHooks hooks, const PrecisionThresholds& thr) : m_hooks(std::move(hooks)), m_thr(thr) {}

// 20261031 ZJH 跑一步：先判适用、手工步与中止，装配位置的拍照步先借中枢，按步号调对应的测法，异常兜住，没测成记错误
PrecisionResult PrecisionRunner::run(PrecisionStep eStep, const PrecisionTarget& t, const PrecisionParams& p, const std::atomic_bool& bAbort) {
    PrecisionResult r;  // 20261031 ZJH 这一步的结果
    r.eStep = eStep;                                                        // 20261012 ZJH 哪一步
    r.strTarget = t.strLabel.isEmpty() ? t.strStation : t.strLabel;         // 20261012 ZJH 对象
    r.tsWhen = QDateTime::currentDateTime();                                // 20261012 ZJH 测的时刻
    r.dValue = kNaN;                                                        // 20261012 ZJH 先当没有测值
    // 20261012 ZJH 不适用：一个钩子都不碰（不借中枢、不拍、不走），原因照适用性说
    if (m_hooks.fnContext) {
        QString strWhy;  // 20261031 ZJH 不适用的原因
        // 20261031 ZJH 按工位情况判这一步适不适用
        if (!vision::precision::precisionApplicable(eStep, m_hooks.fnContext(t), &strWhy)) {
            r.eStatus = PrecisionStatus::NotApplicable;  // 20261031 ZJH 结局：不适用
            r.strDetail = strWhy;                        // 20261031 ZJH 说明：不适用的原因
            return r;   // 20261012 ZJH 返回不适用
        }
    }
    // 20261012 ZJH 第 9 步：作业不测，体检页手工录入（precisionManualResult）
    if (eStep == PrecisionStep::Placement) {
        r.eStatus = PrecisionStatus::Manual;  // 20261031 ZJH 结局：待手工录入
        // 20261031 ZJH 说明：在体检页填测值
        r.strDetail = QCoreApplication::translate("PrecisionCheckJob", "这一步手工录入：在体检页填测值");
        return r;   // 20261012 ZJH 返回待录入
    }
    if (bAbort.load()) {   // 20261012 ZJH 还没开始就被中止
        r.eStatus = PrecisionStatus::NotRun;  // 20261031 ZJH 结局：没测
        r.strDetail = QCoreApplication::translate("PrecisionCheckJob", "已中止");  // 20261031 ZJH 说明：已中止
        return r;   // 20261012 ZJH 返回没测
    }
    // 20261012 ZJH 装配对象上要拍照的步（1 / 2 / 3）也借中枢（裁定 Q6-R10）：位置工位约定只由引擎触发，诊断请求与生产动作
    // 抢同一个工位会让生产那一拍被拒；借出期间 PLC / 手动动作回忙并点名「精度体检」，清楚。走位步在 runMotion 里自己借
    const bool bCameraStep = eStep == PrecisionStep::Ods || eStep == PrecisionStep::StaticRepeat || eStep == PrecisionStep::FeatureFit;
    bool bBorrowed = false;   // 20261012 ZJH 这一步借了中枢（结束要还）
    if (t.isAssembly() && bCameraStep) {  // 20261031 ZJH 装配位置上要拍照的步：先借中枢
        if (!m_hooks.fnBorrow || !m_hooks.fnGiveBack) {  // 20261031 ZJH 借还两个钩子缺一个就不测
            r.eStatus = PrecisionStatus::Error;          // 20261031 ZJH 结局：没测成
            r.strDetail = missingHook(m_hooks.fnBorrow ? "fnGiveBack" : "fnBorrow");  // 20261031 ZJH 点名缺借还是缺还
            return r;   // 20261012 ZJH 返回没测成：缺钩子
        }
        QString strErr;  // 20261031 ZJH 借不到的原因
        if (!m_hooks.fnBorrow(t.strStation, &strErr)) {  // 20261031 ZJH 借中枢
            r.eStatus = PrecisionStatus::Error;          // 20261031 ZJH 结局：没测成
            // 20261031 ZJH 说借不到与原因
            r.strDetail = QCoreApplication::translate("PrecisionCheckJob", "借不到装配工位：%1").arg(strErr);
            return r;   // 20261012 ZJH 返回没测成：中枢在忙 / 被别人借走
        }
        bBorrowed = true;  // 20261031 ZJH 借到了，结束要还
    }
    bool bOk = false;   // 20261012 ZJH 这一步测成了没有
    // 20261012 ZJH 评审 A-I1：钩子里的 HALCON / 内存异常不许漏出作业线程（std::thread 里漏出就是 terminate，整个 HMI 退出）；
    // 兜住记成「没测成」，借了的中枢照样还
    try {
        // 20261031 ZJH 按步号调对应的测法
        switch (eStep) {
        case PrecisionStep::Ods: bOk = stepOds(t, &r); break;  // 20261031 ZJH 第 1 步：对金样
        case PrecisionStep::StaticRepeat: bOk = stepRepeat(t, p, bAbort, &r); break;  // 20261031 ZJH 第 2 步：静止重复性
        case PrecisionStep::FeatureFit: bOk = stepFeatureFit(t, &r); break;           // 20261031 ZJH 第 3 步：特征拟合残差
        case PrecisionStep::MotionSettle:                      // 20261031 ZJH 第 4 步：动静态差（走位）
        case PrecisionStep::RotationCenter:                    // 20261031 ZJH 第 7 步：旋转中心偏心（走位）
        case PrecisionStep::StepLinearity: bOk = runMotion(eStep, t, p, bAbort, &r); break;  // 20261031 ZJH 第 8 步：当量与间隙（走位）
        case PrecisionStep::Intrinsics: bOk = stepIntrinsics(t, p, &r); break;               // 20261031 ZJH 第 5 步：畸变与内参
        // 20261012 ZJH Q9b-T5 装配位置能走位：九宫格反向验证（借中枢、走、回起点、还中枢）；否则照旧读上次标定的残差
        case PrecisionStep::HandEye:
            // 20261031 ZJH 能走位就九宫格反向验证，否则读上次标定的残差
            bOk = (m_hooks.fnContext && vision::precision::precisionHandEyeWalks(m_hooks.fnContext(t))) ? runMotion(eStep, t, p, bAbort, &r) : stepHandEye(t, &r);
            break;
        case PrecisionStep::Placement: break;   // 20261012 ZJH 上面已返回
        }
    } catch (...) {  // 20261031 ZJH 测法里漏出的异常
        bOk = false;   // 20261031 ZJH 算没测成
        r.strDetail = currentExceptionText();   // 20261012 ZJH 异常原文进说明
    }
    if (bBorrowed) {   // 20261012 ZJH 还中枢（测成没测成、抛没抛异常都还）
        try {          // 20261031 ZJH 还中枢的钩子也可能抛
            m_hooks.fnGiveBack(t.strStation);  // 20261031 ZJH 还中枢
        } catch (...) {                        // 20261031 ZJH 还中枢时抛了：只记错误日志
            QZ_LOGE("Precision", QStringLiteral("还装配工位「%1」时出了异常").arg(t.strStation));   // i18n: skip（日志）
        }
    }
    if (!bOk) {   // 20261012 ZJH 没测成：状态记「没测成」，原因在各步写好的说明里
        r.eStatus = PrecisionStatus::Error;  // 20261031 ZJH 结局：没测成
        r.dValue = kNaN;                     // 20261031 ZJH 没有测值
    }
    return r;   // 20261012 ZJH 返回这一步的结局
}

// 20261031 ZJH 等一段时间：有注入的等待就用它，否则真睡并且每 20 毫秒内看一次中止
void PrecisionRunner::sleepMs(int nMs, const std::atomic_bool& bAbort) {
    if (nMs <= 0) return;   // 20261012 ZJH 不用等
    if (m_hooks.fnSleep) { m_hooks.fnSleep(nMs, bAbort); return; }   // 20261012 ZJH 用例注入的假等待
    // 20261012 ZJH 真睡：每 ≤20 ms 看一次中止
    const auto tEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds(nMs);
    // 20261031 ZJH 没中止且没到点就接着睡
    while (!bAbort.load() && std::chrono::steady_clock::now() < tEnd) {
        // 20261031 ZJH 每次最多睡 20 毫秒
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(20, nMs)));
    }
}

// ---------------------------------------------------------------- 第 1 步：对金样
bool PrecisionRunner::stepOds(const PrecisionTarget& t, Result* pR) {
    using namespace vision::precision;                      // 20261031 ZJH 下文直接用金样相关的函数与类型
    if (!m_hooks.fnGoldenDir) { pR->strDetail = missingHook("fnGoldenDir"); return false; }  // 20261031 ZJH 缺金样目录钩子：没测成
    if (!m_hooks.fnGrab) { pR->strDetail = missingHook("fnGrab"); return false; }            // 20261031 ZJH 缺取帧钩子：没测成
    const QString strSt = t.imageStation();                 // 20261012 ZJH 拍图的工位（装配 = 位置工位）
    const QString strDir = m_hooks.fnGoldenDir(strSt);      // 20261012 ZJH 它的金样目录
    if (strDir.isEmpty()) {  // 20261031 ZJH 不知道金样放哪
        // 20261031 ZJH 说不知道这个工位的金样放哪
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "不知道「%1」的金样放哪（方案还没保存过？）").arg(strSt);
        return false;   // 20261012 ZJH 返回没测成：没有金样目录
    }
    GoldenRecord rec;   // 20261012 ZJH 金样
    QString strErr;     // 20261031 ZJH 读金样、取帧、量指标失败的原因
    if (!loadGolden(strDir, &rec, &strErr)) { pR->strDetail = strErr; return false; }   // 20261012 ZJH 还没有金样 / 读不了
    HalconCpp::HImage hoImage;   // 20261012 ZJH 现拍的一张
    if (!m_hooks.fnGrab(strSt, &hoImage, &strErr)) {  // 20261031 ZJH 现拍一张
        // 20261031 ZJH 说取帧失败与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "取帧失败：%1").arg(strErr);
        return false;   // 20261012 ZJH 返回没测成：取不到帧
    }
    GoldenMetrics cur;   // 20261012 ZJH 现在的指标（用金样那块 ROI 量）
    // 20261031 ZJH 用金样那块区域量现在的指标，失败就没测成
    if (!measureGolden(hoImage, rec.roi, &cur, &strErr)) { pR->strDetail = strErr; return false; }
    const GoldenVerdict v = compareGolden(cur, rec.metrics, m_thr);   // 20261012 ZJH 与金样比
    if (!v.bComparable) { pR->strDetail = v.strDetail; return false; }  // 20261012 ZJH 评审 A-M4：图幅不同没法比——没测成，不是超差
    // 20261012 ZJH 评审 A-M4：主测值取超差的那条判据（只有灰度衰减超差时报灰度，表格的测值 / 阈值 / 结论才对得上）
    if (v.bPeakOk && !v.bGrayOk) {
        pR->dValue = v.dGrayDropDn;  // 20261031 ZJH 主测值：灰度衰减（DN）
        pR->dLimit = m_thr.dOdsGrayDropDn;          // 20261031 ZJH 阈值：灰度衰减上限
        pR->strUnit = QStringLiteral("DN");         // 20261031 ZJH 单位
    } else {  // 20261031 ZJH 其余情况报梯度峰值变化
        pR->dValue = std::fabs(v.dPeakChangePct);   // 20261012 ZJH 主测值：梯度峰值变化的绝对值
        pR->dLimit = m_thr.dOdsPeakChangePct;       // 20261031 ZJH 阈值：峰值变化上限
        pR->strUnit = QStringLiteral("%");          // 20261031 ZJH 单位
    }
    pR->eStatus = v.bPass ? PrecisionStatus::Pass : PrecisionStatus::Fail;   // 20261012 ZJH 两条判据与图幅一起判（compareGolden）
    pR->strDetail = v.strDetail;                    // 20261031 ZJH 说明：比对给的那句话
    // 20261031 ZJH 原始数据：梯度峰值、灰度均值、边缘宽度、削顶与压黑，与金样对照
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "梯度峰值 %1（金样 %2），变化 %3%")
                       .arg(cur.dGradPeak, 0, 'f', 2).arg(rec.metrics.dGradPeak, 0, 'f', 2).arg(v.dPeakChangePct, 0, 'f', 2)
                << QCoreApplication::translate("PrecisionCheckJob", "灰度均值 %1（金样 %2），衰减 %3 DN（阈值 %4 DN）")
                       .arg(cur.dMeanGray, 0, 'f', 2).arg(rec.metrics.dMeanGray, 0, 'f', 2).arg(v.dGrayDropDn, 0, 'f', 2)
                       .arg(m_thr.dOdsGrayDropDn, 0, 'g', 4)
                << QCoreApplication::translate("PrecisionCheckJob", "边缘宽度 %1 px（金样 %2 px）")
                       .arg(cur.dEdgeWidthPx, 0, 'f', 2).arg(rec.metrics.dEdgeWidthPx, 0, 'f', 2)
                << QCoreApplication::translate("PrecisionCheckJob", "削顶 %1% / 压黑 %2%").arg(cur.dClipHighPct, 0, 'f', 2).arg(cur.dClipLowPct, 0, 'f', 2);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 2 步：静止重复性
bool PrecisionRunner::stepRepeat(const PrecisionTarget& t, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR) {
    const int nRepeat = std::clamp(p.nRepeat, 3, 1000);   // 20261012 ZJH 次数（3σ 至少 3 个样本）
    // 20261012 ZJH 装配：经位置端口诊断拍 Mark 取像素；检测：诊断运行取选定特征节点的 x / y
    if (t.isAssembly()) {
        if (!m_hooks.fnSnapMark) { pR->strDetail = missingHook("fnSnapMark"); return false; }  // 20261031 ZJH 缺拍 Mark 钩子：没测成
    } else {  // 20261031 ZJH 检测工位
        if (!m_hooks.fnDiagRun) { pR->strDetail = missingHook("fnDiagRun"); return false; }    // 20261031 ZJH 缺诊断运行钩子：没测成
        if (p.strFeatureNode.trimmed().isEmpty()) {  // 20261031 ZJH 没选特征节点
            // 20261031 ZJH 说没选特征节点
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "没选特征节点（第 2 步按它的坐标算 3σ）");
            return false;   // 20261012 ZJH 返回没测成：没选节点
        }
    }
    QVector<double> vecX, vecY;   // 20261012 ZJH 每一次的特征坐标（px）
    vecX.reserve(nRepeat); vecY.reserve(nRepeat);  // 20261031 ZJH 按次数预留
    const QString strKeyX = p.strFeatureNode + QLatin1Char('.') + p.strFieldX;   // 20261012 ZJH 检测：x 键
    const QString strKeyY = p.strFeatureNode + QLatin1Char('.') + p.strFieldY;   // 20261012 ZJH 检测：y 键
    for (int k = 0; k < nRepeat; ++k) {   // 20261012 ZJH 逐次拍 / 跑，两次之间看中止
        if (bAbort.load()) {              // 20261031 ZJH 中止
            // 20261031 ZJH 说中止并给出已测几次
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "%1（已测 %2 次）").arg(abortedText()).arg(k);
            return false;   // 20261012 ZJH 返回没测成：中止
        }
        QString strErr;     // 20261031 ZJH 这一次失败的原因
        if (t.isAssembly()) {  // 20261031 ZJH 装配位置：拍 Mark 取像素
            PrecisionMarkShot shot;  // 20261031 ZJH 这一拍
            if (!m_hooks.fnSnapMark(t, &shot, &strErr)) {  // 20261031 ZJH 拍一次 Mark
                // 20261031 ZJH 说第几次没拍成与原因
                pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "第 %1 次没拍成：%2").arg(k + 1).arg(strErr);
                return false;   // 20261012 ZJH 返回没测成
            }
            vecX.push_back(shot.dPxX); vecY.push_back(shot.dPxY);  // 20261031 ZJH 记下像素坐标
        } else {                // 20261031 ZJH 检测工位：诊断运行取特征节点坐标
            QVariantMap mapScalars;  // 20261031 ZJH 回传的标量
            // 20261031 ZJH 诊断运行一次，只回传特征节点
            if (!m_hooks.fnDiagRun(t.strStation, QStringList{p.strFeatureNode}, &mapScalars, &strErr)) {
                // 20261031 ZJH 说第几次没跑成与原因
                pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "第 %1 次没跑成：%2").arg(k + 1).arg(strErr);
                return false;   // 20261012 ZJH 返回没测成
            }
            bool bX = false, bY = false;  // 20261031 ZJH 两个坐标读成数没有
            // 20261031 ZJH 读 x、y 两个坐标
            const double dX = mapScalars.value(strKeyX).toDouble(&bX), dY = mapScalars.value(strKeyY).toDouble(&bY);
            if (!bX || !bY || !std::isfinite(dX) || !std::isfinite(dY)) {  // 20261031 ZJH 没出坐标或不是有限数
                // 20261031 ZJH 说第几次没出坐标，点名两个键
                pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "第 %1 次特征节点没出坐标（%2 / %3）").arg(k + 1).arg(strKeyX, strKeyY);
                return false;   // 20261012 ZJH 返回没测成：这一帧没找到特征
            }
            vecX.push_back(dX); vecY.push_back(dY);  // 20261031 ZJH 记下这一次的坐标
        }
    }
    const double d3x = vision::precision::sigma3(vecX), d3y = vision::precision::sigma3(vecY);   // 20261012 ZJH 两个方向的 3σ
    pR->dValue = std::max(d3x, d3y);   // 20261012 ZJH 主测值：较大的那个
    pR->dLimit = m_thr.dRepeat3SigmaPx;  // 20261031 ZJH 阈值：重复性 3σ 上限
    pR->strUnit = QStringLiteral("px");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：两个方向的 3σ 与次数
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "3σ x %1 px、y %2 px（%3 次）").arg(d3x, 0, 'f', 4).arg(d3y, 0, 'f', 4).arg(nRepeat);
    double dMeanX = 0.0, dMeanY = 0.0;   // 20261012 ZJH 均值（报告附录）
    for (int k = 0; k < vecX.size(); ++k) { dMeanX += vecX[k]; dMeanY += vecY[k]; }  // 20261031 ZJH 累加坐标
    dMeanX /= vecX.size(); dMeanY /= vecY.size();  // 20261031 ZJH 除以次数得均值
    // 20261031 ZJH 原始数据：均值与两个方向的 3σ
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "均值 (%1, %2) px").arg(dMeanX, 0, 'f', 4).arg(dMeanY, 0, 'f', 4)
                << QCoreApplication::translate("PrecisionCheckJob", "3σ x %1 px、y %2 px").arg(d3x, 0, 'f', 4).arg(d3y, 0, 'f', 4);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 3 步：特征鲁棒性
bool PrecisionRunner::stepFeatureFit(const PrecisionTarget& t, Result* pR) {
    if (!m_hooks.fnResidualKeys) { pR->strDetail = missingHook("fnResidualKeys"); return false; }  // 20261031 ZJH 缺残差键钩子：没测成
    // 20261012 ZJH 评审 A-I3 / B-I4：装配对象经位置端口拍（带品种与拍照阶段），检测工位直接诊断运行
    if (t.isAssembly() && !m_hooks.fnSnapDiagRun) { pR->strDetail = missingHook("fnSnapDiagRun"); return false; }
    if (!t.isAssembly() && !m_hooks.fnDiagRun) { pR->strDetail = missingHook("fnDiagRun"); return false; }  // 20261031 ZJH 检测工位缺诊断运行钩子：没测成
    const QString strSt = t.imageStation();                          // 20261012 ZJH 跑哪个工位
    const QStringList lstKeys = m_hooks.fnResidualKeys(strSt);       // 20261012 ZJH 要读的残差键
    if (lstKeys.isEmpty()) {  // 20261031 ZJH 流程里没有出残差的工具
        // 20261012 ZJH 流程里没有出残差的工具：这一步对它不适用（不是没测成）
        pR->eStatus = PrecisionStatus::NotApplicable;
        // 20261031 ZJH 说明：流程里没有出残差的工具
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "流程里没有拟合直线 / 找圆（第 3 步读它们的拟合残差）");
        return true;   // 20261012 ZJH 返回「测成」：结局是不适用
    }
    QStringList lstNodes;   // 20261012 ZJH 回传哪些节点（键「节点.字段」的节点部分，去重保序）
    QSet<QString> setSeen;  // 20261031 ZJH 去重用的已见节点
    // 20261031 ZJH 从残差键里取出节点名，去重保序
    for (const QString& strKey : lstKeys) {
        const QString strNode = strKey.section(QLatin1Char('.'), 0, -2);  // 20261031 ZJH 去掉最后一段字段名，剩下的是节点名
        // 20261031 ZJH 没见过的节点才收
        if (!strNode.isEmpty() && !setSeen.contains(strNode)) { setSeen.insert(strNode); lstNodes << strNode; }
    }
    QVariantMap mapScalars;  // 20261031 ZJH 回传的标量（键「节点.字段」）
    QString strErr;          // 20261031 ZJH 诊断运行失败的原因
    // 20261031 ZJH 装配位置经位置端口拍，检测工位直接诊断运行
    const bool bRan = t.isAssembly() ? m_hooks.fnSnapDiagRun(t, lstNodes, &mapScalars, &strErr)
                                     : m_hooks.fnDiagRun(strSt, lstNodes, &mapScalars, &strErr);   // 20261012 ZJH 跑一轮、回传残差节点
    if (!bRan) {        // 20261031 ZJH 没跑成
        // 20261031 ZJH 说诊断运行失败与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "诊断运行失败：%1").arg(strErr);
        return false;   // 20261012 ZJH 返回没测成
    }
    double dMax = -1.0;   // 20261012 ZJH 最大残差
    QString strWorst;     // 20261012 ZJH 最大的是哪个键
    for (const QString& strKey : lstKeys) {   // 20261012 ZJH 逐个读，没出数的记一笔跳过
        bool bNum = false;                    // 20261031 ZJH 读成数没有
        const double d = mapScalars.value(strKey).toDouble(&bNum);  // 20261031 ZJH 这个键的值
        if (!bNum || !std::isfinite(d)) {     // 20261031 ZJH 没出数或不是有限数
            // 20261031 ZJH 记一笔：这一帧没出数
            pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "%1：这一帧没出数").arg(strKey);
            continue;
        }
        pR->lstData << QStringLiteral("%1 = %2 px").arg(strKey).arg(d, 0, 'f', 4);  // 20261031 ZJH 原始数据：键与残差
        if (d > dMax) { dMax = d; strWorst = strKey; }  // 20261031 ZJH 记下最大的那个
    }
    if (dMax < 0.0) {   // 20261031 ZJH 一个都没出数
        // 20261031 ZJH 说明：这一帧上都没拟合出来
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "这一帧上它们都没拟合出来");
        return false;   // 20261012 ZJH 返回没测成
    }
    pR->dValue = dMax;  // 20261031 ZJH 主测值：最大拟合残差（px）
    pR->dLimit = m_thr.dFitRmsPx;  // 20261031 ZJH 阈值：拟合残差上限
    pR->strUnit = QStringLiteral("px");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：最大的是哪个键
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "最大的是 %1").arg(strWorst);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 5 步：畸变与内参
bool PrecisionRunner::stepIntrinsics(const PrecisionTarget& t, const PrecisionParams& p, Result* pR) {
    if (!m_hooks.fnPlateCalib) { pR->strDetail = missingHook("fnPlateCalib"); return false; }  // 20261031 ZJH 缺板标定钩子：没测成
    if (!m_hooks.fnGrab) { pR->strDetail = missingHook("fnGrab"); return false; }              // 20261031 ZJH 缺取帧钩子：没测成
    const QString strSt = t.imageStation();  // 20261031 ZJH 拍图的那个工位
    vision::CalibPlateData plate;   // 20261012 ZJH 工位现用的板标定
    QString strErr;                 // 20261031 ZJH 取板标定失败的原因
    // 20261031 ZJH 取工位现用的板标定，失败就没测成
    if (!m_hooks.fnPlateCalib(strSt, &plate, &strErr)) { pR->strDetail = strErr; return false; }
    // 20261012 ZJH 板描述文件：现场选了用现场的；没选按标定记下的文件名去 HALCON 自带目录找
    QString strDescr = p.strPlateDescr.trimmed();
    if (strDescr.isEmpty()) strDescr = guessPlateDescr(plate);  // 20261031 ZJH 没选：按标定记下的文件名猜
    if (strDescr.isEmpty()) {  // 20261031 ZJH 猜不出
        // 20261031 ZJH 说没选板描述文件，并给出标定里记的是什么
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "没选板描述文件（标定里记的是「%1」，不是 .descr / .cpd 文件）").arg(plate.strPlateDescr);
        return false;   // 20261012 ZJH 返回没测成：不知道用哪块板
    }
    if (!QFileInfo::exists(vision::calibResolvePlateDescr(strDescr))) {   // 20261012 ZJH 评审 A-M6：同 plateReprojection 的解析（20261108 ZJH T3 含内置映射）
        // 20261031 ZJH 说板描述文件不存在
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "板描述文件不存在：%1").arg(strDescr);
        return false;   // 20261012 ZJH 返回没测成：文件不在
    }
    HalconCpp::HImage hoImage;   // 20261012 ZJH 现拍的一张板图
    if (!m_hooks.fnGrab(strSt, &hoImage, &strErr)) {  // 20261031 ZJH 现拍一张板图
        // 20261031 ZJH 说取帧失败与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "取帧失败：%1").arg(strErr);
        return false;   // 20261012 ZJH 返回没测成
    }
    // 20261031 ZJH 按已有内参回算这张板图上标记点的重投影误差
    const vision::CalibPlateReprojection rep = vision::CalibSolver::plateReprojection(plate, strDescr, hoImage);
    if (!rep.bOk) { pR->strDetail = rep.strError; return false; }   // 20261012 ZJH 没找到板 / 图幅变了……
    pR->dValue = rep.dRmsPx;  // 20261031 ZJH 主测值：重投影均方根（px）
    pR->dLimit = m_thr.dReprojRmsPx;  // 20261031 ZJH 阈值：重投影均方根上限
    pR->strUnit = QStringLiteral("px");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：回算了几个标记点
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "按已有内参回算 %1 个标记点").arg(rep.nPoints);
    // 20261031 ZJH 原始数据：重投影与世界坐标下的均方根和最大值，以及板描述文件
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "重投影 RMS %1 px，最大 %2 px").arg(rep.dRmsPx, 0, 'f', 4).arg(rep.dMaxPx, 0, 'f', 4)
                << QCoreApplication::translate("PrecisionCheckJob", "换到世界坐标 RMS %1 µm，最大 %2 µm").arg(umText(rep.dRmsMm * kUmPerMm), umText(rep.dMaxMm * kUmPerMm))
                << QCoreApplication::translate("PrecisionCheckJob", "板描述文件 %1").arg(strDescr);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 6 步：手眼映射残差（上次标定的记录）
bool PrecisionRunner::stepHandEye(const PrecisionTarget& t, Result* pR) {
    if (!m_hooks.fnCalibResidual) { pR->strDetail = missingHook("fnCalibResidual"); return false; }  // 20261031 ZJH 缺标定残差钩子：没测成
    PrecisionCalibResidual res;  // 20261031 ZJH 上次标定的残差
    QString strErr;              // 20261031 ZJH 读不了的原因
    if (!m_hooks.fnCalibResidual(t, &res, &strErr)) { pR->strDetail = strErr; return false; }   // 20261012 ZJH 没标定 / 读不了
    pR->dValue = res.dMaxUm;   // 20261012 ZJH 主测值：最大残差
    pR->dLimit = m_thr.dHandEyeUm;  // 20261031 ZJH 阈值：手眼残差上限
    pR->strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    pR->strDetail = res.strSource;                // 20261031 ZJH 说明：标定的出处
    // 20261031 ZJH 原始数据：最大残差
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "最大残差 %1 µm").arg(umText(res.dMaxUm));
    // 20261031 ZJH 存了均方根就报
    if (std::isfinite(res.dRmsUm)) pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "均方根 %1 µm").arg(umText(res.dRmsUm));
    // 20261031 ZJH 没存就照实说
    else pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "均方根：这份标定没存（旧标定只存了最大值）");
    // 20261031 ZJH 知道点数就报
    if (res.nPoints > 0) pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "%1 个点").arg(res.nPoints);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 走位三步的固定套路
bool PrecisionRunner::runMotion(PrecisionStep eStep, const PrecisionTarget& t, const PrecisionParams& p, const std::atomic_bool& bAbort, Result* pR) {
    if (!t.isAssembly()) {   // 20261012 ZJH 走位只对装配位置（适用性已拦；这里兜底）
        // 20261031 ZJH 说只有装配位置能走位
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "只有装配工位的位置能走位");
        return false;        // 20261031 ZJH 没测成
    }
    if (!m_hooks.fnBorrow) { pR->strDetail = missingHook("fnBorrow"); return false; }  // 20261031 ZJH 缺借中枢钩子：没测成
    if (!m_hooks.fnGiveBack) { pR->strDetail = missingHook("fnGiveBack"); return false; }  // 20261031 ZJH 缺还中枢钩子：没测成
    if (!m_hooks.fnCurrentAxis) { pR->strDetail = missingHook("fnCurrentAxis"); return false; }  // 20261031 ZJH 缺读轴位钩子：没测成
    if (!m_hooks.fnMovePlatform) { pR->strDetail = missingHook("fnMovePlatform"); return false; }  // 20261031 ZJH 缺走平台钩子：没测成
    if (!m_hooks.fnSnapMark) { pR->strDetail = missingHook("fnSnapMark"); return false; }          // 20261031 ZJH 缺拍 Mark 钩子：没测成
    QString strErr;  // 20261031 ZJH 借中枢、读轴位失败的原因
    // 20261012 ZJH 先借中枢：借出期间 PLC / 手动动作一律回忙，走位不会和生产动作抢平台
    if (!m_hooks.fnBorrow(t.strStation, &strErr)) {
        // 20261031 ZJH 说借不到与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "借不到装配工位：%1").arg(strErr);
        return false;   // 20261012 ZJH 返回没测成：中枢在忙 / 被别人借走
    }
    bool bOk = false;            // 20261031 ZJH 这一步测成没有
    align::Axis3 axisStart;      // 20261012 ZJH 起始轴位（结束必回）
    bool bHaveStart = false;     // 20261012 ZJH 读到了起始轴位（走过位才需要回）
    m_nMovesIssued = 0;          // 20261012 ZJH 这一步还没发过走位
    try {   // 20261012 ZJH 评审 A-I1：步内抛异常也要走到下面的回起点与还中枢
        if (!m_hooks.fnCurrentAxis(t.strStation, &axisStart, &strErr)) {  // 20261031 ZJH 读起始轴位
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "读不到起始轴位：%1").arg(strErr);   // 20261012 ZJH 一步没走，不用回
        } else {  // 20261031 ZJH 读到了：按步号调对应的走位步
            bHaveStart = true;  // 20261031 ZJH 读到了起始轴位
            // 20261031 ZJH 第 4 步：动静态差
            if (eStep == PrecisionStep::MotionSettle) bOk = stepSettle(t, axisStart, p, bAbort, pR);
            // 20261031 ZJH 第 7 步：旋转中心偏心
            else if (eStep == PrecisionStep::RotationCenter) bOk = stepRotation(t, axisStart, p, bAbort, pR);
            else if (eStep == PrecisionStep::HandEye) bOk = stepHandEyeVerify(t, axisStart, p, bAbort, pR);   // 20261012 ZJH Q9b-T5
            else bOk = stepLinearity(t, axisStart, p, bAbort, pR);  // 20261031 ZJH 其余是第 8 步：当量与间隙
        }
    } catch (...) {  // 20261031 ZJH 步内漏出的异常
        bOk = false;  // 20261031 ZJH 算没测成
        pR->strDetail = currentExceptionText();  // 20261031 ZJH 说明：异常文本
    }
    if (bHaveStart && m_nMovesIssued > 0) {   // 20261012 ZJH 预检就拒了（一下都没走）：不用回
        // 20261012 ZJH 无论成败（含中止、异常）都走回起始轴位；回不去要大声说——平台停在半路，下一件会对歪
        QString strBack;
        bool bBack = false;   // 20261012 ZJH 回到了
        try {                 // 20261031 ZJH 走位钩子也可能抛
            // 20261031 ZJH 走回起始轴位（增量全 0）
            bBack = m_hooks.fnMovePlatform(t.strStation, axisStart, 0.0, 0.0, 0.0, &strBack);
        } catch (...) {       // 20261031 ZJH 回起点时抛了
            strBack = currentExceptionText();  // 20261031 ZJH 回不去的原因：异常文本
        }
        if (!bBack) {  // 20261031 ZJH 回不去起点
            bOk = false;                       // 20261031 ZJH 这一步一律算没测成
            // 20261031 ZJH 告警文字：起始轴位、失败原因、先手动回原位
            const QString strWarn = QCoreApplication::translate("PrecisionCheckJob", "回起始轴位 (%1, %2, %3) 失败：%4——平台停在半路，先手动回原位再生产")
                                        .arg(axisStart.dX, 0, 'f', 4).arg(axisStart.dY, 0, 'f', 4).arg(axisStart.dD, 0, 'f', 4).arg(strBack);
            // 20261031 ZJH 接到原有说明后面（原来没有就只写它）
            pR->strDetail = pR->strDetail.isEmpty() ? strWarn : pR->strDetail + QCoreApplication::translate("PrecisionCheckJob", "；") + strWarn;
            // 20261012 ZJH 评审 A-M3：中枢照样还（一直借着没人能放，产线就停死了）；改记错误日志进报警 / 日志面板，现场一定看得到
            QZ_LOGE("Precision", QStringLiteral("装配工位「%1」精度体检后回起始轴位失败，平台停在半路：%2").arg(t.strStation, strBack));   // i18n: skip（日志）
        }
    }
    try {  // 20261031 ZJH 还中枢的钩子也可能抛
        m_hooks.fnGiveBack(t.strStation);   // 20261012 ZJH 还中枢
    } catch (...) {  // 20261031 ZJH 还中枢时抛了：只记错误日志
        QZ_LOGE("Precision", QStringLiteral("还装配工位「%1」时出了异常").arg(t.strStation));   // i18n: skip（日志）
    }
    return bOk;   // 20261012 ZJH 返回这一步测成没有
}

// 20261031 ZJH 走位前预检：逐处问能不能走，一处走不了就交回假与原因
bool PrecisionRunner::checkMoves(const PrecisionTarget& t, const align::Axis3& axisStart, const QVector<align::Pose>& vecMoves, QString* pErr) {
    if (!m_hooks.fnCheckMove) return true;   // 20261012 ZJH 没注入：不预检（走位钩子自己仍会拒超限的那一下）
    for (const align::Pose& m : vecMoves) {   // 20261012 ZJH 逐处核
        QString strWhy;   // 20261012 ZJH 走不了的原因
        // 20261031 ZJH 问这一处能不能走
        if (!m_hooks.fnCheckMove(t.strStation, axisStart, m.dX, m.dY, m.dDeg, &strWhy)) {
            *pErr = strWhy;                   // 20261031 ZJH 交回钩子给的原因
            return false;   // 20261012 ZJH 返回：这一处走不了
        }
    }
    return true;   // 20261012 ZJH 返回：都能走
}

// 20261031 ZJH 走一下：先计数再调走位钩子
bool PrecisionRunner::movePlatform(const PrecisionTarget& t, const align::Axis3& axisStart, double dDxMm, double dDyMm, double dDDeg, QString* pErr) {
    ++m_nMovesIssued;   // 20261012 ZJH 发出去就算（失败的那一下平台也可能已经动了，收尾要回）
    return m_hooks.fnMovePlatform(t.strStation, axisStart, dDxMm, dDyMm, dDDeg, pErr);   // 20261012 ZJH 返回这一下到位没有
}

// 20261031 ZJH 拍 n 张 Mark 取平均的平台坐标，顺带交回散布与平均像素，任一张失败或中止就交回假
bool PrecisionRunner::snapPlatAverage(const PrecisionTarget& t, int nShots, const std::atomic_bool& bAbort, double* pdX, double* pdY,
                                      double* pdSpread, QString* pErr, double* pdPxX, double* pdPxY) {
    QVector<double> vecX, vecY;   // 20261012 ZJH 每一张的平台坐标
    double dSumPxX = 0.0, dSumPxY = 0.0;   // 20261012 ZJH Q9b-T5 像素之和（交回平均像素）
    for (int k = 0; k < nShots; ++k) {   // 20261012 ZJH 拍 n 张，两张之间看中止
        if (bAbort.load()) { *pErr = abortedText(); return false; }  // 20261031 ZJH 中止：交回已中止
        PrecisionMarkShot shot;          // 20261031 ZJH 这一张
        QString strErr;                  // 20261031 ZJH 拍不成的原因
        if (!m_hooks.fnSnapMark(t, &shot, &strErr)) {                // 20261031 ZJH 拍一张 Mark
            // 20261031 ZJH 说拍 Mark 失败与原因
            *pErr = QCoreApplication::translate("PrecisionCheckJob", "拍 Mark 失败：%1").arg(strErr);
            return false;   // 20261012 ZJH 返回失败：没拍成
        }
        if (!shot.bPlat) {   // 20261012 ZJH 评审（A 线范围外）：钩子说了原因（读轴位失败……）就照说
            // 20261031 ZJH 没标定或钩子给的原因，二选一
            *pErr = shot.strPlatWhy.isEmpty()
                        ? QCoreApplication::translate("PrecisionCheckJob", "这个位置没有标定，换不成平台坐标（先做九点标定）")
                        : QCoreApplication::translate("PrecisionCheckJob", "换不成平台坐标：%1").arg(shot.strPlatWhy);
            return false;   // 20261012 ZJH 返回失败：没有平台坐标
        }
        vecX.push_back(shot.dPlatX); vecY.push_back(shot.dPlatY);  // 20261031 ZJH 记下这一张的平台坐标
        dSumPxX += shot.dPxX;   // 20261012 ZJH Q9b-T5
        dSumPxY += shot.dPxY;   // 20261031 ZJH 像素 y 之和
    }
    if (pdPxX) *pdPxX = dSumPxX / vecX.size();   // 20261012 ZJH Q9b-T5 平均像素
    if (pdPxY) *pdPxY = dSumPxY / vecY.size();   // 20261031 ZJH 平均像素 y
    double dMx = 0.0, dMy = 0.0;                 // 20261031 ZJH 平台坐标均值
    for (int k = 0; k < vecX.size(); ++k) { dMx += vecX[k]; dMy += vecY[k]; }  // 20261031 ZJH 累加各张坐标
    dMx /= vecX.size(); dMy /= vecY.size();      // 20261031 ZJH 除以张数得均值
    double dSq = 0.0;   // 20261012 ZJH 离均值的平方和（散布：报不确定度用）
    // 20261031 ZJH 累加各张离均值的平方
    for (int k = 0; k < vecX.size(); ++k) dSq += (vecX[k] - dMx) * (vecX[k] - dMx) + (vecY[k] - dMy) * (vecY[k] - dMy);
    *pdX = dMx; *pdY = dMy;                      // 20261031 ZJH 交回均值
    *pdSpread = vecX.size() > 1 ? std::sqrt(dSq / (vecX.size() - 1)) : 0.0;  // 20261031 ZJH 散布：样本标准差（除以 n−1），一张时为 0
    return true;   // 20261012 ZJH 返回平均好的平台坐标
}

// ---------------------------------------------------------------- 第 6 步（装配位置能走位）：九宫格反向验证
bool PrecisionRunner::handEyeStep(const PrecisionTarget& t, const PrecisionParams& p, double dPxX, double dPxY, double* pdStep, QString* pstrHow,
                                  QString* pErr) {
    // 20261012 ZJH 参数给了：照参数（钳到 0.01–50 mm）
    if (p.dHandEyeStepMm > 0.0) {
        *pdStep = std::clamp(p.dHandEyeStepMm, 0.01, 50.0);  // 20261031 ZJH 钳到 0.01 到 50 mm
        *pstrHow = QCoreApplication::translate("PrecisionCheckJob", "参数给的");  // 20261031 ZJH 说明：参数给的
        return true;  // 20261031 ZJH 交回参数步长
    }
    // 20261013 ZJH Q9b-R13 「标定走位」步长 × 3：给按视野取的步长封顶，视野取不到时也按它——视野里还有别的图形（套环式 Mark 的目标方框）时，
    // 按视野 1/4 走会让 Mark 撞上它、找不到；标定走位走得开的范围是现场验证过的，放大 3 倍
    double dSx = 0.0, dSy = 0.0;   // 20261012 ZJH 标定走位步长
    const bool bCalibStep = m_hooks.fnCalibStep && m_hooks.fnCalibStep(t.strStation, &dSx, &dSy) && dSx > 0.0 && dSy > 0.0;   // 20261013 ZJH 取到了
    const double dCalibCap = bCalibStep ? std::clamp(3.0 * std::min(dSx, dSy), 0.01, 50.0) : 0.0;                              // 20261013 ZJH 封顶值
    // 20261012 ZJH 自动：视野短边的 1/4；Mark 离四边的余量（留视野 10%）放得下斜对角那一点（× √2）才行
    PrecisionFov fov;
    QString strFovWhy;  // 20261031 ZJH 视野取不到的原因
    // 20261031 ZJH 视野取得到且图幅、分辨率都有效
    if (m_hooks.fnFieldOfView && m_hooks.fnFieldOfView(t, &fov, &strFovWhy) && fov.nImageW > 0 && fov.nImageH > 0 && fov.dMmPerPx > 0.0) {
        const double dW = fov.nImageW * fov.dMmPerPx, dH = fov.nImageH * fov.dMmPerPx;   // 20261012 ZJH 视野（mm）
        const double dShort = std::min(dW, dH);                                          // 20261012 ZJH 短边
        const double dRoom = std::min({dPxX, fov.nImageW - dPxX, dPxY, fov.nImageH - dPxY}) * fov.dMmPerPx - 0.1 * dShort;   // 20261012 ZJH 离图边的余量
        const double dStep = std::min(0.25 * dShort, dRoom / std::sqrt(2.0));   // 20261012 ZJH 斜对角那一点也在视野里
        if (!(dStep >= 0.01)) {  // 20261031 ZJH 步长不到 0.01 mm（含 NaN）：走不开
            // 20261031 ZJH 说 Mark 离图边太近与余量，提示怎么办
            *pErr = QCoreApplication::translate("PrecisionCheckJob", "Mark 离图像边太近，九宫格走不开（余量 %1 mm）：把 Mark 挪到视野中间，或在参数里填走位步长").arg(dRoom, 0, 'f', 3);
            return false;   // 20261012 ZJH 返回：走不开
        }
        if (bCalibStep && dCalibCap < dStep) {   // 20261013 ZJH Q9b-R13 封顶
            *pdStep = dCalibCap;                 // 20261031 ZJH 用封顶值
            // 20261031 ZJH 说明：按视野自动取，再按标定走位步长封顶
            *pstrHow = QCoreApplication::translate("PrecisionCheckJob", "按视野 %1 × %2 mm 自动取，再按标定走位步长 × 3 封顶").arg(dW, 0, 'f', 2).arg(dH, 0, 'f', 2);
            return true;   // 20261013 ZJH 返回：封顶后的步长
        }
        *pdStep = dStep;   // 20261031 ZJH 用自动取的步长
        // 20261031 ZJH 说明：按视野与余量自动取
        *pstrHow = QCoreApplication::translate("PrecisionCheckJob", "按视野 %1 × %2 mm 与 Mark 离图边的余量自动取").arg(dW, 0, 'f', 2).arg(dH, 0, 'f', 2);
        return true;       // 20261031 ZJH 交回自动步长
    }
    // 20261012 ZJH 视野取不到：退回「标定走位」步长 × 3（20261013 ZJH Q9b-R13 同封顶值）
    if (bCalibStep) {
        *pdStep = dCalibCap;  // 20261031 ZJH 用标定走位步长的 3 倍
        // 20261031 ZJH 说明：视野取不到的原因，改按标定走位步长
        *pstrHow = QCoreApplication::translate("PrecisionCheckJob", "视野取不到（%1），按标定走位步长 × 3").arg(strFovWhy.isEmpty() ? QCoreApplication::translate("PrecisionCheckJob", "没有图幅") : strFovWhy);
        return true;          // 20261031 ZJH 交回退路步长
    }
    // 20261031 ZJH 两样都取不到：提示在参数里填步长
    *pErr = QCoreApplication::translate("PrecisionCheckJob", "取不到视野与标定走位步长：在参数里填走位步长");
    return false;   // 20261012 ZJH 返回：不知道走多远
}

// 20261031 ZJH 第 6 步的走位反向验证：九宫格走 8 点，跟着平台走的 Mark 在平台坐标里应不动，量它偏了多少
bool PrecisionRunner::stepHandEyeVerify(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort,
                                        Result* pR) {
    const int nShots = std::clamp(p.nHandEyeShots, 1, 20);   // 20261012 ZJH 每点拍几张
    QString strErr;  // 20261031 ZJH 走位或拍照失败的原因
    // 20261012 ZJH ① 起点拍 P0（顺带平均像素，自动步长要它）
    double dP0x = 0.0, dP0y = 0.0, dSpread0 = 0.0, dPxX = 0.0, dPxY = 0.0;
    // 20261031 ZJH 起点拍 n 张取平均，顺带平均像素
    if (!snapPlatAverage(t, nShots, bAbort, &dP0x, &dP0y, &dSpread0, &strErr, &dPxX, &dPxY)) { pR->strDetail = strErr; return false; }
    // 20261012 ZJH ② 步长
    double dStep = 0.0;   // 20261012 ZJH 九宫格步长（mm）
    QString strHow;       // 20261012 ZJH 怎么取的
    // 20261031 ZJH 取走位步长，失败就没测成
    if (!handEyeStep(t, p, dPxX, dPxY, &dStep, &strHow, &strErr)) { pR->strDetail = strErr; return false; }
    // 20261012 ZJH ③ 另外 8 点（同标定走位九宫格的顺序）：先全部预检，一处走不了一步都不走
    static const int s_arrGrid[8][2] = {{1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    QVector<align::Pose> vecMoves;   // 20261012 ZJH 相对起始轴位的平台增量
    // 20261031 ZJH 九宫格各点乘步长，成为平台增量
    for (const auto& g : s_arrGrid) vecMoves << align::Pose{g[0] * dStep, g[1] * dStep, 0.0};
    if (!checkMoves(t, axisStart, vecMoves, &strErr)) {  // 20261031 ZJH 先全部预检
        // 20261031 ZJH 说九宫格走不了与原因，提示调小步长
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "九宫格 ±%1 mm 走不了：%2。把走位步长调小").arg(dStep, 0, 'g', 4).arg(strErr);
        return false;   // 20261012 ZJH 返回没测成：一步没走
    }
    // 20261012 ZJH ④ 逐点走、拍：跟着平台走的 Mark 在平台坐标里应不动，e_k = |P_k − P0|
    double dMaxUm = 0.0, dSumSq = 0.0, dSpreadMax = dSpread0;   // 20261012 ZJH 最大偏差、平方和、最大散布
    QStringList lstPoints;                                      // 20261012 ZJH 每点一行
    // 20261031 ZJH 逐点走、拍
    for (const align::Pose& m : vecMoves) {
        if (bAbort.load()) { pR->strDetail = abortedText(); return false; }  // 20261031 ZJH 中止：没测成
        if (!movePlatform(t, axisStart, m.dX, m.dY, 0.0, &strErr)) {         // 20261031 ZJH 走到这一点，失败就没测成
            // 20261031 ZJH 说走到哪一点失败与原因
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "走到 (%1, %2) mm 失败：%3").arg(m.dX, 0, 'g', 4).arg(m.dY, 0, 'g', 4).arg(strErr);
            return false;  // 20261031 ZJH 没测成
        }
        double dPx = 0.0, dPy = 0.0, dSpread = 0.0;  // 20261031 ZJH 这一点 Mark 的平台坐标与散布
        if (!snapPlatAverage(t, nShots, bAbort, &dPx, &dPy, &dSpread, &strErr)) {  // 20261031 ZJH 拍不到 Mark
            // 20261013 ZJH 走开之后拍不到 Mark：多半是走出了 Mark 找得到的范围（撞上视野里别的图形、出了搜索框）——说清楚、让人把步长调小
            pR->strDetail = bAbort.load() ? strErr
                                          : QCoreApplication::translate("PrecisionCheckJob", "走到 (%1, %2) mm 后%3——可能走出了 Mark 找得到的范围（撞上视野里别的图形、出了搜索框）：把走位步长调小")
                                                .arg(m.dX, 0, 'g', 4).arg(m.dY, 0, 'g', 4).arg(strErr);
            return false;   // 20261013 ZJH 返回没测成（收尾回起点）
        }
        dSpreadMax = std::max(dSpreadMax, dSpread);  // 20261031 ZJH 记下最大散布
        const double dEx = (dPx - dP0x) * kUmPerMm, dEy = (dPy - dP0y) * kUmPerMm;   // 20261012 ZJH 偏差（µm）
        const double dE = std::hypot(dEx, dEy);      // 20261031 ZJH 这一点的偏差（µm）
        dMaxUm = std::max(dMaxUm, dE);               // 20261031 ZJH 记下最大偏差
        dSumSq += dE * dE;  // 20261031 ZJH 累加平方（算均方根）
        // 20261031 ZJH 原始数据：这一点的增量与偏差
        lstPoints << QCoreApplication::translate("PrecisionCheckJob", "(%1, %2) mm：偏 (%3, %4) µm")
                         .arg(m.dX, 0, 'g', 4).arg(m.dY, 0, 'g', 4).arg(umText(dEx), umText(dEy));
    }
    const double dRmsUm = std::sqrt(dSumSq / vecMoves.size());                          // 20261012 ZJH 均方根
    // 20261013 ZJH Q9b 评审 A-M4：不确定度 = √2·散布 / √张数（偏差是两次平均之差）；每点 1 张估不出（−1），不报测不准
    const double dUncUm = vision::precision::precisionWalkUncertaintyUm(dSpreadMax, nShots);
    // 20261012 ZJH 测不准：不确定度比阈值还大时通过 / 超差都不可信（同第 7 步口径）
    if (dUncUm > m_thr.dHandEyeUm) {
        // 20261031 ZJH 说测不准：不确定度比阈值大，提示多拍或先查重复性
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "测不准：估计不确定度约 %1 µm，比阈值 %2 µm 还大。多拍几张（每点张数），或先查第 2 步重复性")
                            .arg(umText(dUncUm), umText(m_thr.dHandEyeUm));
        return false;   // 20261012 ZJH 返回没测成：测不准
    }
    pR->dValue = dMaxUm;  // 20261031 ZJH 主测值：最大偏差（µm）
    pR->dLimit = m_thr.dHandEyeUm;  // 20261031 ZJH 阈值：手眼残差上限
    pR->strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：九宫格步长与取法、最大偏差与均方根
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "九宫格 ±%1 mm（%2）走 8 点：跟着平台走的 Mark 在平台坐标里最大偏 %3 µm、均方根 %4 µm")
                        .arg(dStep, 0, 'g', 4).arg(strHow).arg(umText(dMaxUm), umText(dRmsUm));
    // 20261013 ZJH Q9b 评审 A-M4：每点 1 张时不写「约 0.00 µm」
    pR->strDetail += dUncUm < 0.0 ? QCoreApplication::translate("PrecisionCheckJob", "；每点只拍 1 张，估不出不确定度（每点张数调到 2 以上）")
                                  : QCoreApplication::translate("PrecisionCheckJob", "；估计不确定度约 %1 µm").arg(umText(dUncUm));
    if (pR->eStatus == PrecisionStatus::Fail) {  // 20261031 ZJH 超差时补一句先查什么
        // 20261031 ZJH 提示先看重复性，再查标定的比例与斜切
        pR->strDetail += QCoreApplication::translate("PrecisionCheckJob", "。超差时先看第 2 步重复性（机械手重复性 ±10–20 µm 时这一步多半超差），再查 H 的比例 / 斜切（重标）");
    }
    pR->lstData << lstPoints;                    // 20261031 ZJH 原始数据：每点一行
    // 20261012 ZJH 上次标定的拟合残差：留作参考（有就报，没有不算错）
    if (m_hooks.fnCalibResidual) {
        PrecisionCalibResidual res;              // 20261031 ZJH 上次标定的残差
        QString strResWhy;                       // 20261031 ZJH 读不了的原因（不用）
        if (m_hooks.fnCalibResidual(t, &res, &strResWhy)) {  // 20261031 ZJH 读得到才报
            // 20261031 ZJH 原始数据：上次标定的最大拟合残差与出处，只作参考
            pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "上次标定的拟合残差（参考）：最大 %1 µm（%2）").arg(umText(res.dMaxUm), res.strSource);
        }
    }
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 4 步：动静态差
bool PrecisionRunner::stepSettle(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort,
                                 Result* pR) {
    const double dAway = std::clamp(p.dSettleAwayMm, 0.05, 10.0);   // 20261012 ZJH 走开多远
    QString strErr;  // 20261031 ZJH 预检或走位失败的原因
    // 20261012 ZJH 评审 B-S2：先核再走（单次移动防撞限位、平台转得到）
    if (!checkMoves(t, axisStart, {align::Pose{dAway, 0.0, 0.0}}, &strErr)) {
        // 20261031 ZJH 说走开多远走不了与原因，提示调小
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "走开 %1 mm 走不了：%2。把「先走开」调小").arg(dAway, 0, 'g', 4).arg(strErr);
        return false;   // 20261012 ZJH 返回没测成：一步没走
    }
    // 20261012 ZJH 先沿 X 走开，再回起点——回来那一下到位就拍（「到位即拍」），再等 nSettleMs 拍第二张（「停稳」）
    if (!movePlatform(t, axisStart, dAway, 0.0, 0.0, &strErr)) {
        // 20261031 ZJH 说走开失败与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "走开失败：%1").arg(strErr);
        return false;  // 20261031 ZJH 没测成
    }
    if (bAbort.load()) { pR->strDetail = abortedText(); return false; }  // 20261031 ZJH 中止：记已中止，没测成
    if (!movePlatform(t, axisStart, 0.0, 0.0, 0.0, &strErr)) {           // 20261031 ZJH 回起点，这一下到位就拍
        // 20261031 ZJH 说走回失败与原因
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "走回失败：%1").arg(strErr);
        return false;  // 20261031 ZJH 没测成
    }
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0, dSpread = 0.0;  // 20261031 ZJH 两次拍的 Mark 平台坐标与散布
    if (!snapPlatAverage(t, 1, bAbort, &dX1, &dY1, &dSpread, &strErr)) { pR->strDetail = strErr; return false; }   // 20261012 ZJH 到位即拍
    sleepMs(p.nSettleMs, bAbort);                                                                                   // 20261012 ZJH 等停稳
    if (!snapPlatAverage(t, 1, bAbort, &dX2, &dY2, &dSpread, &strErr)) { pR->strDetail = strErr; return false; }   // 20261012 ZJH 停稳再拍
    const double dJumpUm = std::hypot(dX2 - dX1, dY2 - dY1) * kUmPerMm;   // 20261012 ZJH 两张的物理坐标差
    pR->dValue = dJumpUm;  // 20261031 ZJH 主测值：两张的跳变（µm）
    pR->dLimit = m_thr.dSettleJumpUm;  // 20261031 ZJH 阈值：动静态跳变上限
    pR->strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：停稳等了多久、两张在 X、Y 上差多少
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "到位即拍与停稳 %1 ms 后再拍，Mark 差 (%2, %3) µm")
                        .arg(p.nSettleMs).arg(umText((dX2 - dX1) * kUmPerMm), umText((dY2 - dY1) * kUmPerMm));
    // 20261031 ZJH 原始数据：到位即拍、停稳后两张的坐标，以及走开多远
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "到位即拍 (%1, %2) mm").arg(mmText(dX1), mmText(dY1))
                << QCoreApplication::translate("PrecisionCheckJob", "停稳后 (%1, %2) mm").arg(mmText(dX2), mmText(dY2))
                << QCoreApplication::translate("PrecisionCheckJob", "先沿 X 走开 %1 mm 再回来").arg(dAway, 0, 'g', 4);
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 7 步：旋转中心偏心
bool PrecisionRunner::stepRotation(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p, const std::atomic_bool& bAbort,
                                   Result* pR) {
    const double dTurn = std::clamp(std::fabs(p.dTurnDeg), 0.1, 10.0);   // 20261012 ZJH 转角（度）
    const int nShots = std::clamp(p.nShotsPerAngle, 1, 20);              // 20261012 ZJH 每个角度拍几张
    QString strErr;             // 20261031 ZJH 走位或拍照失败的原因
    double dP0x = 0.0, dP0y = 0.0, dSpread0 = 0.0;   // 20261012 ZJH 起点的 Mark 平台坐标
    // 20261031 ZJH 起点拍 n 张取平均，失败就没测成
    if (!snapPlatAverage(t, nShots, bAbort, &dP0x, &dP0y, &dSpread0, &strErr)) { pR->strDetail = strErr; return false; }
    QPointF arrCenter[2];       // 20261012 ZJH +θ、−θ 各解出的中心（相对标定的旋转中心，mm）
    QPointF arrTurned[2];       // 20261012 ZJH 转后的 Mark 平台坐标
    double dSpreadMax = dSpread0;   // 20261012 ZJH 各角度里最大的散布（报不确定度）
    QVector<align::Pose> vecTurn;   // 20261012 ZJH +θ、−θ 两下（相对起始轴位的平台增量，含 XY 跟随）
    // 20261031 ZJH 算 +θ 与 −θ 两下的平台增量
    for (int i = 0; i < 2; ++i) {
        const double dDeg = (i == 0 ? 1.0 : -1.0) * dTurn;  // 20261031 ZJH 第一下 +θ，第二下 −θ
        const double dRad = dDeg * kPi / 180.0;             // 20261031 ZJH 换成弧度
        const double c = std::cos(dRad), s = std::sin(dRad);  // 20261031 ZJH 余弦与正弦
        // 20261012 ZJH XY 跟随 Δ = (I − R)·P0：按标定认为的中心，绕 Mark 自己转——Mark 留在视野里（不跟随时转 3°、
        // 离中心 50 mm 的 Mark 要跑出 2.6 mm）。平台坐标随命令平移一起扣掉，所以跟随不改下面的算法
        vecTurn << align::Pose{(1.0 - c) * dP0x + s * dP0y, -s * dP0x + (1.0 - c) * dP0y, dDeg};
    }
    // 20261012 ZJH 评审 B-S2 / A-M13：两下都先核——跟随量约 |P0|·θ 是隐含的（Mark 离旋转中心 100 mm、转 3° 就要走 5.2 mm），
    // 物理平台 +θ 转得到、−θ 转不到时也不白走一趟
    if (!checkMoves(t, axisStart, vecTurn, &strErr)) {
        const double dRadTurn = dTurn * kPi / 180.0;   // 20261012 ZJH 转角（弧度）
        const double dArmMm = std::hypot(dP0x, dP0y);    // 20261012 ZJH Mark 到标定旋转中心的距离
        // 20261031 ZJH 说转不了的原因，并算出要跟随多远，提示把转角调小
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "转 ±%1° 走不了：%2。XY 跟随约「Mark 到旋转中心的距离 × 转角」"
                                                                          "（这里 %3 mm × %4 rad ≈ %5 mm）：把转角调小")
                            .arg(dTurn, 0, 'g', 4).arg(strErr).arg(dArmMm, 0, 'f', 2).arg(dRadTurn, 0, 'f', 4).arg(dArmMm * dRadTurn, 0, 'f', 3);
        return false;   // 20261012 ZJH 返回没测成：一步没走
    }
    for (int i = 0; i < 2; ++i) {   // 20261012 ZJH 先 +θ 再 −θ
        if (bAbort.load()) { pR->strDetail = abortedText(); return false; }  // 20261031 ZJH 中止：没测成
        const double dDeg = vecTurn[i].dDeg;  // 20261031 ZJH 这一下的转角
        const double dRad = dDeg * kPi / 180.0;  // 20261031 ZJH 换成弧度
        // 20261031 ZJH 转到这一角度（带 XY 跟随），失败就没测成
        if (!movePlatform(t, axisStart, vecTurn[i].dX, vecTurn[i].dY, dDeg, &strErr)) {
            // 20261031 ZJH 说转到哪个角度失败与原因
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "转到 %1° 失败：%2").arg(dDeg, 0, 'g', 4).arg(strErr);
            return false;                        // 20261031 ZJH 没测成
        }
        double dPx = 0.0, dPy = 0.0, dSpread = 0.0;  // 20261031 ZJH 转后 Mark 的平台坐标与散布
        // 20261031 ZJH 转后拍 n 张取平均，失败就没测成
        if (!snapPlatAverage(t, nShots, bAbort, &dPx, &dPy, &dSpread, &strErr)) { pR->strDetail = strErr; return false; }
        dSpreadMax = std::max(dSpreadMax, dSpread);  // 20261031 ZJH 记下最大散布
        arrTurned[i] = QPointF(dPx, dPy);            // 20261031 ZJH 记下转后坐标
        QString strWhy;  // 20261031 ZJH 解不出中心的原因
        // 20261012 ZJH 已知转角线性解（裁定 Q6-R6）：c = (I − R)⁻¹(Pθ − R·P0) = 真中心相对标定中心的偏移
        if (!vision::precision::rotationCenterFromTurn(QPointF(dP0x, dP0y), arrTurned[i], dRad, &arrCenter[i], &strWhy)) {
            pR->strDetail = strWhy;  // 20261031 ZJH 说解不出的原因
            return false;            // 20261031 ZJH 没测成
        }
    }
    const QPointF ptC = (arrCenter[0] + arrCenter[1]) / 2.0;   // 20261012 ZJH 正反两次取平均
    const double dEccUm = std::hypot(ptC.x(), ptC.y()) * kUmPerMm;                                         // 20261012 ZJH 偏心
    const double dCrossUm = std::hypot(arrCenter[0].x() - arrCenter[1].x(), arrCenter[0].y() - arrCenter[1].y()) * kUmPerMm;   // 20261012 ZJH 正反互核
    // 20261012 ZJH 不确定度（设计 Q6-R6）：读数的误差约「Mark 定位误差 / 转角（弧度）」，转角小时会被放大几十倍。两样里取大：
    //   · 拍照散布 / √张数 / 转角——随机噪声那一份；
    //   · 正反两次解出的中心之差的一半——定位器在 Mark 转过之后的系统偏差（模板没开角度搜索时常见；图像级仿真里实测
    //     1° 时正反差 71 µm、4° 时 23 µm，随转角近似 1/θ 收敛）。它与方向成奇对称的那一份照不出来，报告里照实写
    const double dUncSpreadUm = dSpreadMax / std::sqrt(static_cast<double>(nShots)) / (dTurn * kPi / 180.0) * kUmPerMm;
    const double dUncUm = std::max(dUncSpreadUm, dCrossUm / 2.0);  // 20261031 ZJH 不确定度：两份里取大的
    pR->dValue = dEccUm;  // 20261031 ZJH 主测值：偏心（µm）
    pR->dLimit = m_thr.dEccentricityUm;  // 20261031 ZJH 阈值：偏心上限
    pR->strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    pR->eStatus = judge(pR->dValue, pR->dLimit);  // 20261031 ZJH 测值不超阈值算通过
    // 20261031 ZJH 说明：真中心偏离多少、正反两次相差多少、不确定度多大
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "真旋转中心偏离标定的旋转中心 (%1, %2) µm；正反 ±%3° 两次相差 %4 µm，估计不确定度约 %5 µm")
                        .arg(umText(ptC.x() * kUmPerMm), umText(ptC.y() * kUmPerMm)).arg(dTurn, 0, 'g', 4).arg(umText(dCrossUm), umText(dUncUm));
    // 20261031 ZJH 原始数据：偏心与不确定度、起点、正反两次的坐标与解出的中心、张数、局限说明
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "偏心 %1 µm，估计不确定度约 %2 µm（散布 %3 µm、正反差的一半 %4 µm 取大）")
                       .arg(umText(dEccUm), umText(dUncUm), umText(dUncSpreadUm), umText(dCrossUm / 2.0))
                << QCoreApplication::translate("PrecisionCheckJob", "起点 Mark (%1, %2) mm").arg(mmText(dP0x), mmText(dP0y))
                << QCoreApplication::translate("PrecisionCheckJob", "+%1° 后 (%2, %3) mm，解出中心 (%4, %5) µm")
                       .arg(dTurn, 0, 'g', 4).arg(mmText(arrTurned[0].x()), mmText(arrTurned[0].y()))
                       .arg(umText(arrCenter[0].x() * kUmPerMm), umText(arrCenter[0].y() * kUmPerMm))
                << QCoreApplication::translate("PrecisionCheckJob", "−%1° 后 (%2, %3) mm，解出中心 (%4, %5) µm")
                       .arg(dTurn, 0, 'g', 4).arg(mmText(arrTurned[1].x()), mmText(arrTurned[1].y()))
                       .arg(umText(arrCenter[1].x() * kUmPerMm), umText(arrCenter[1].y() * kUmPerMm))
                << QCoreApplication::translate("PrecisionCheckJob", "每个角度拍 %1 张取平均").arg(nShots)
                << QCoreApplication::translate("PrecisionCheckJob", "说明：读数是相对标定的——D 轴转角的比例误差（含直线驱动 D 的臂长误差）会给出约「比例误差 × Mark 到中心距离」的假偏心，正反互核照不出");
    // 20261012 ZJH 测不准：不确定度比阈值还大时，超差 / 通过都不可信——报「没测成」并说怎么办，别让现场按一个噪声读数去重标旋转中心
    if (dUncUm > m_thr.dEccentricityUm) {
        // 20261031 ZJH 说测不准：不确定度比阈值大，给出怎么办，偏心只作参考
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "测不准：估计不确定度约 %1 µm，比阈值 %2 µm 还大（正反 ±%3° 两次解出的中心差 %4 µm）。"
                                                                          "加大转角（最大 10°）、多拍几张，或给 Mark 模板开角度搜索再测；这一次算出的偏心 %5 µm 只作参考")
                            .arg(umText(dUncUm)).arg(m_thr.dEccentricityUm, 0, 'g', 4).arg(dTurn, 0, 'g', 4).arg(umText(dCrossUm), umText(dEccUm));
        return false;   // 20261012 ZJH 返回没测成：测不准
    }
    return true;   // 20261012 ZJH 返回测成
}

// ---------------------------------------------------------------- 第 8 步：当量与间隙
bool PrecisionRunner::stepLinearity(const PrecisionTarget& t, const align::Axis3& axisStart, const PrecisionParams& p,
                                    const std::atomic_bool& bAbort, Result* pR) {
    const double dStepMm = std::clamp(p.dStepUm, 1.0, 1000.0) / kUmPerMm;   // 20261012 ZJH 步长（mm）
    const int nSteps = std::clamp(p.nSteps, 2, 50);                          // 20261012 ZJH 去几步
    double arrLin[2] = {0.0, 0.0};    // 20261012 ZJH X、Y 的线性误差（%）
    double arrDead[2] = {0.0, 0.0};   // 20261012 ZJH X、Y 的死区（µm）
    const char* arrAxis[2] = {"X", "Y"};  // 20261031 ZJH 两根轴的名字
    QString strErr;                       // 20261031 ZJH 走位或拍照失败的原因
    // 20261012 ZJH 评审 B-S2：两根轴要去的最远两处（预紧退的一步、去程最远那一步）先核，一处走不了一步都不走
    const double dFarMm = nSteps * dStepMm;
    // 20261031 ZJH 核退一步与去程最远两处，X、Y 各两处
    if (!checkMoves(t, axisStart, {align::Pose{-dStepMm, 0.0, 0.0}, align::Pose{dFarMm, 0.0, 0.0}, align::Pose{0.0, -dStepMm, 0.0}, align::Pose{0.0, dFarMm, 0.0}},
                    &strErr)) {
        // 20261031 ZJH 说最远走到多少走不了，提示调小步长或步数
        pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "最远要走到 %1 µm（%2 µm × %3 步），走不了：%4。把步长或步数调小")
                            .arg(dFarMm * kUmPerMm, 0, 'g', 5).arg(dStepMm * kUmPerMm, 0, 'g', 4).arg(nSteps).arg(strErr);
        return false;   // 20261012 ZJH 返回没测成：一步没走
    }
    for (int nAxis = 0; nAxis < 2; ++nAxis) {   // 20261012 ZJH 先 X 后 Y
        auto fnMove = [&](double dCmdMm) {     // 20261012 ZJH 沿这根轴走到起点 + dCmdMm
            // 20261031 ZJH 按轴只动 X 或只动 Y
            return nAxis == 0 ? movePlatform(t, axisStart, dCmdMm, 0.0, 0.0, &strErr) : movePlatform(t, axisStart, 0.0, dCmdMm, 0.0, &strErr);
        };
        // 20261031 ZJH 这根轴失败：说哪根轴、什么原因，返回没测成
        auto fnFail = [&](const QString& strWhat) {
            // 20261031 ZJH 带上轴名
            pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "%1 轴：%2").arg(QString::fromLatin1(arrAxis[nAxis]), strWhat);
            return false;   // 20261012 ZJH 返回没测成
        };
        // 20261012 ZJH 先往负方向退一步再回起点：起点从去程方向逼近，间隙先吃掉，去程第一步才不被间隙吞掉
        if (!fnMove(-dStepMm) || !fnMove(0.0)) return fnFail(strErr);
        double dP0x = 0.0, dP0y = 0.0, dSpread = 0.0;  // 20261031 ZJH 起点 Mark 的平台坐标
        // 20261031 ZJH 起点拍一张，失败就没测成
        if (!snapPlatAverage(t, 1, bAbort, &dP0x, &dP0y, &dSpread, &strErr)) return fnFail(strErr);
        const double dP0 = nAxis == 0 ? dP0x : dP0y;   // 20261012 ZJH 起点这根轴的平台坐标
        QVector<double> vecCmd{0.0}, vecMeas{0.0};     // 20261012 ZJH 命令与实测（µm，相对起点）
        QStringList lstRow;                            // 20261012 ZJH 原始数据一行
        // 20261012 ZJH 去 n 步、回 n 步。命令平移 c 时平台坐标变化 = 实走 − 命令，所以实测 = 命令 + ΔP
        QVector<int> vecK;
        for (int k = 1; k <= nSteps; ++k) vecK << k;   // 20261031 ZJH 去程：1 到 n 步
        for (int k = nSteps - 1; k >= 0; --k) vecK << k;  // 20261031 ZJH 回程：n−1 步到 0
        // 20261031 ZJH 按去程、回程逐步走
        for (int k : vecK) {
            if (bAbort.load()) return fnFail(abortedText());  // 20261031 ZJH 中止：没测成
            const double dCmd = k * dStepMm;                  // 20261031 ZJH 这一步的命令位移（mm）
            if (!fnMove(dCmd)) return fnFail(strErr);         // 20261031 ZJH 走到这一步，失败就没测成
            double dPx = 0.0, dPy = 0.0;                      // 20261031 ZJH 这一步 Mark 的平台坐标
            // 20261031 ZJH 拍一张，失败就没测成
            if (!snapPlatAverage(t, 1, bAbort, &dPx, &dPy, &dSpread, &strErr)) return fnFail(strErr);
            const double dP = nAxis == 0 ? dPx : dPy;         // 20261031 ZJH 这根轴的平台坐标
            vecCmd << dCmd * kUmPerMm;                        // 20261031 ZJH 命令位移（µm）
            vecMeas << (dCmd + (dP - dP0)) * kUmPerMm;        // 20261031 ZJH 实测位移：命令加平台坐标变化（µm）
            // 20261031 ZJH 原始数据：命令到实测
            lstRow << QStringLiteral("%1→%2").arg(dCmd * kUmPerMm, 0, 'f', 1).arg(vecMeas.last(), 0, 'f', 2);
        }
        vision::precision::StepLinearity sl;                  // 20261031 ZJH 线性度拟合结果
        QString strWhy;  // 20261031 ZJH 拟合不成的原因
        // 20261031 ZJH 按去程、回程拟合线性度与死区，失败就没测成
        if (!vision::precision::stepLinearity(vecCmd, vecMeas, &sl, &strWhy)) return fnFail(strWhy);
        arrLin[nAxis] = sl.dLinearityPct;                     // 20261031 ZJH 这根轴的线性误差（%）
        arrDead[nAxis] = sl.dDeadZone;                        // 20261031 ZJH 这根轴的死区（µm）
        // 20261031 ZJH 原始数据：这根轴每步的命令与实测，以及两程斜率、线性误差、死区
        pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "%1 轴（命令→实测 µm）：%2").arg(QString::fromLatin1(arrAxis[nAxis]), lstRow.join(QCoreApplication::translate("PrecisionCheckJob", "，")))
                    << QCoreApplication::translate("PrecisionCheckJob", "%1 轴：去程斜率 %2、回程斜率 %3、线性误差 %4%、死区 %5 µm")
                           .arg(QString::fromLatin1(arrAxis[nAxis])).arg(sl.dGainForward, 0, 'f', 4).arg(sl.dGainBackward, 0, 'f', 4)
                           .arg(sl.dLinearityPct, 0, 'f', 2).arg(umText(sl.dDeadZone));
    }
    const double dLin = std::max(arrLin[0], arrLin[1]);     // 20261012 ZJH 主测值：较大的线性误差
    const double dDead = std::max(arrDead[0], arrDead[1]);  // 20261012 ZJH 较大的死区（第二条判据）
    // 20261012 ZJH 评审 A-M4：主测值取超差的那条判据——只有死区超差时报死区（µm），表格的测值 / 阈值 / 结论才对得上
    const bool bLinOk = std::isfinite(dLin) && dLin <= m_thr.dLinearityPct;
    const bool bDeadOk = std::isfinite(dDead) && dDead <= m_thr.dDeadZoneUm;  // 20261031 ZJH 死区没超阈值
    if (bLinOk && !bDeadOk) {  // 20261031 ZJH 线性过、死区超：主测值报死区
        pR->dValue = dDead;    // 20261031 ZJH 主测值：死区
        pR->dLimit = m_thr.dDeadZoneUm;  // 20261031 ZJH 阈值：死区上限
        pR->strUnit = QStringLiteral("µm");  // 20261031 ZJH 单位
    } else {                   // 20261031 ZJH 其余情况主测值报线性误差
        pR->dValue = dLin;                   // 20261031 ZJH 主测值：线性误差
        pR->dLimit = m_thr.dLinearityPct;    // 20261031 ZJH 阈值：线性误差上限
        pR->strUnit = QStringLiteral("%");   // 20261031 ZJH 单位
    }
    // 20261012 ZJH 两条判据都要过：线性误差 ≤ 阈值、死区 ≤ 死区阈值
    const bool bPass = std::isfinite(dLin) && dLin <= m_thr.dLinearityPct && std::isfinite(dDead) && dDead <= m_thr.dDeadZoneUm;
    pR->eStatus = bPass ? PrecisionStatus::Pass : PrecisionStatus::Fail;  // 20261031 ZJH 两条都过算通过，否则超差
    // 20261031 ZJH 说明：两轴的线性误差与死区、阈值、步长与步数
    pR->strDetail = QCoreApplication::translate("PrecisionCheckJob", "线性误差 X %1% / Y %2%（阈值 %3%）；死区 X %4 / Y %5 µm（阈值 %6 µm）；步长 %7 µm × %8 步")
                        .arg(arrLin[0], 0, 'f', 2).arg(arrLin[1], 0, 'f', 2).arg(m_thr.dLinearityPct, 0, 'g', 4)
                        .arg(umText(arrDead[0]), umText(arrDead[1])).arg(m_thr.dDeadZoneUm, 0, 'g', 4)
                        .arg(dStepMm * kUmPerMm, 0, 'g', 4).arg(nSteps);
    // 20261012 ZJH 这一步的局限写进报告：九点标定的 H 由同一组轴标出，标定时就有的当量比例误差被 H 吸收、量不出来
    pR->lstData << QCoreApplication::translate("PrecisionCheckJob", "说明：九点标定由同一组轴标出，标定时就有的当量比例误差已被标定吸收；"
                                                                    "这一步照的是标定之后当量的变化、非线性与反向间隙");
    return true;   // 20261012 ZJH 返回测成
}

// ============================================================================
// 20261012 ZJH PrecisionCheckJob
// ============================================================================

PrecisionCheckJob::PrecisionCheckJob(QObject* pParent) : QObject(pParent) {}

// 20261031 ZJH 析构：请求中止并等作业线程收尾
PrecisionCheckJob::~PrecisionCheckJob() {
    m_bAbort.store(true);   // 20261012 ZJH 请求中止（钩子里阻塞的那一拍做完就停）
    joinThread();           // 20261012 ZJH 等线程收尾；排队中的回调随本对象析构作废
}

// 20261031 ZJH 等上一次的作业线程收尾
void PrecisionCheckJob::joinThread() {
    if (m_thread.joinable()) m_thread.join();   // 20261012 ZJH 上一次的线程已经（或即将）退出
}

// 20261031 ZJH 发起一次体检：在跑或任务表空就拒绝，否则开一条作业线程逐条跑
bool PrecisionCheckJob::start(const PrecisionHooks& hooks, const PrecisionThresholds& thr, const QVector<PrecisionTask>& vecTasks,
                              ResultFn fnResult, ProgressFn fnProgress, DoneFn fnDone, QString* pErr) {
    if (m_bBusy.load()) {  // 20261031 ZJH 在跑：拒绝
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheckJob", "上一次体检还在跑");  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 返回拒绝：在跑
    }
    if (vecTasks.isEmpty()) {  // 20261031 ZJH 任务表空：拒绝
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheckJob", "没有要测的项");  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 返回拒绝：任务表空
    }
    joinThread();   // 20261012 ZJH 上一次的线程（已发出「全部完」）收尾
    m_bAbort.store(false);  // 20261031 ZJH 清中止标志
    m_bBusy.store(true);    // 20261031 ZJH 标为在跑
    m_fnResult = std::move(fnResult);  // 20261031 ZJH 这一次的结果回调
    m_fnProgress = std::move(fnProgress);  // 20261031 ZJH 这一次的进度回调
    m_fnDone = std::move(fnDone);          // 20261031 ZJH 这一次的全部完回调
    // 20261012 ZJH 作业线程：逐条跑，每条结果投回界面线程（以本对象为上下文的排队调用；本对象析构时排队的调用一并作废）
    m_thread = std::thread([this, hooks, thr, vecTasks]() {
        PrecisionRunner runner(hooks, thr);  // 20261031 ZJH 这一次的执行器（钩子与阈值按值拷进线程）
        bool bAborted = false;               // 20261031 ZJH 有没有被中止
        // 20261031 ZJH 按任务表逐条跑
        for (int i = 0; i < vecTasks.size(); ++i) {
            const PrecisionTask& task = vecTasks[i];  // 20261031 ZJH 这一条任务
            PrecisionResult r;       // 20261031 ZJH 这一条的结果
            if (m_bAbort.load()) {   // 20261012 ZJH 中止后没跑到的：各记一条「没测（已中止）」
                bAborted = true;     // 20261031 ZJH 记下被中止
                r.eStep = task.eStep;  // 20261031 ZJH 哪一步
                // 20261031 ZJH 对象名：有显示名用显示名，否则用工位名
                r.strTarget = task.target.strLabel.isEmpty() ? task.target.strStation : task.target.strLabel;
                r.eStatus = PrecisionStatus::NotRun;  // 20261031 ZJH 没测
                r.dValue = kNaN;                      // 20261031 ZJH 没有测值
                r.strDetail = QCoreApplication::translate("PrecisionCheckJob", "已中止");  // 20261031 ZJH 说明：已中止
                r.tsWhen = QDateTime::currentDateTime();  // 20261031 ZJH 记下时刻
            } else {  // 20261031 ZJH 没中止：报进度再跑
                // 20261031 ZJH 先把开始测第几条投回界面线程
                QMetaObject::invokeMethod(this, [this, i]() {
                    const ProgressFn fn = m_fnProgress;   // 20261012 ZJH 评审 A-M1：先拷出来再调
                    if (fn) fn(i);                        // 20261031 ZJH 有回调才调
                }, Qt::QueuedConnection);                 // 20261031 ZJH 排队到界面线程
                try {   // 20261012 ZJH 评审 A-I1：runner.run 已兜住步内异常，这里再兜一层（借中枢、读轴位这些步外的钩子）
                    r = runner.run(task.eStep, task.target, task.params, m_bAbort);  // 20261031 ZJH 跑这一条
                } catch (...) {  // 20261031 ZJH 漏出来的异常
                    r.eStep = task.eStep;  // 20261031 ZJH 哪一步
                    // 20261031 ZJH 对象名：有显示名用显示名，否则用工位名
                    r.strTarget = task.target.strLabel.isEmpty() ? task.target.strStation : task.target.strLabel;
                    r.eStatus = PrecisionStatus::Error;  // 20261031 ZJH 没测成
                    r.dValue = kNaN;                     // 20261031 ZJH 没有测值
                    r.strDetail = currentExceptionText();  // 20261031 ZJH 说明：异常文本
                    r.tsWhen = QDateTime::currentDateTime();  // 20261031 ZJH 记下时刻
                }
                if (m_bAbort.load()) bAborted = true;         // 20261031 ZJH 跑的过程中被中止也记下
            }
            // 20261031 ZJH 把这一条的结果投回界面线程
            QMetaObject::invokeMethod(this, [this, i, r]() {
                const ResultFn fn = m_fnResult;   // 20261012 ZJH 评审 A-M1：先拷出来——回调里再发起一次会给成员重新赋值
                if (fn) fn(i, r);                 // 20261031 ZJH 有回调才调
            }, Qt::QueuedConnection);             // 20261031 ZJH 排队到界面线程
        }
        // 20261031 ZJH 全部跑完：投回界面线程，先放闲再调全部完回调
        QMetaObject::invokeMethod(this, [this, bAborted]() {
            const DoneFn fn = m_fnDone;   // 20261012 ZJH 评审 A-M1：先拷出来——回调里调 start() 会给 m_fnDone 重新赋值，正在执行的闭包不能被销毁
            m_bBusy.store(false);         // 20261012 ZJH 先放闲：回调里可以立刻再发起一次
            if (fn) fn(bAborted);         // 20261031 ZJH 有回调才调，带是否中止
        }, Qt::QueuedConnection);         // 20261031 ZJH 排队到界面线程
    });
    return true;   // 20261012 ZJH 返回已开跑
}

// 20261031 ZJH 在作业线程上做一件别的事：在跑或没活就拒绝，做完把结论投回界面线程
bool PrecisionCheckJob::startWork(WorkFn fnWork, WorkDoneFn fnDone, QString* pErr) {
    if (m_bBusy.load()) {  // 20261031 ZJH 在跑：拒绝
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheckJob", "上一次体检还在跑");  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 返回拒绝：在跑
    }
    if (!fnWork) {      // 20261031 ZJH 没活：拒绝
        if (pErr) *pErr = QCoreApplication::translate("PrecisionCheckJob", "没有要做的事");  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 返回拒绝：空活
    }
    joinThread();   // 20261012 ZJH 上一次的线程收尾
    m_bAbort.store(false);  // 20261031 ZJH 清中止标志
    m_bBusy.store(true);    // 20261031 ZJH 标为在跑
    // 20261012 ZJH 作业线程上做完，把结论投回界面线程（以本对象为上下文；本对象析构时排队的调用一并作废）
    m_thread = std::thread([this, fnWork = std::move(fnWork), fnDone = std::move(fnDone)]() {
        bool bOk = false;   // 20261031 ZJH 做成没有
        QString strMsg;   // 20261012 ZJH 交回界面的一句话
        try {   // 20261012 ZJH 评审 A-I1：活里抛的异常不许漏出线程
            strMsg = fnWork(m_bAbort, &bOk);  // 20261031 ZJH 做这件事，它写成没成并交回一句话
        } catch (...) {                       // 20261031 ZJH 漏出来的异常
            bOk = false;                      // 20261031 ZJH 算没做成
            strMsg = currentExceptionText();  // 20261031 ZJH 一句话：异常文本
        }
        // 20261031 ZJH 把结论投回界面线程
        QMetaObject::invokeMethod(this, [this, fnDone, bOk, strMsg]() {
            m_bBusy.store(false);   // 20261012 ZJH 先放闲：回调里可以立刻再发起
            if (fnDone) fnDone(bOk, strMsg);  // 20261031 ZJH 有回调才调
        }, Qt::QueuedConnection);             // 20261031 ZJH 排队到界面线程
    });
    return true;   // 20261012 ZJH 返回已开做
}

}   // 20261012 ZJH namespace quartz::ui
