#include "DeviceMotionHooks.h"
#include "AlignOutput.h"         // 20261029 ZJH 审核 A6-5：align::isAxisMoveOverRun（单次移动防撞限位）
#include "AlignStage.h"          // 20261029 ZJH 审核 A6-5：stageAxisIsAngle / stageAxisAlongX（这根实轴是转角、沿 X 还是沿 Y）
#include "AssemblyAssembler.h"   // 20261014 ZJH 装配工位（点动借中枢、停止中止在跑的动作）
#include "AssemblyDef.h"         // 20261014 ZJH AsmMotionKind / asmPluginAxisMap（哪个工位用到哪根轴）
#include "AsmRuntime.h"          // 20261014 ZJH 运行时手里的定义
#include "AsmTriggerHub.h"       // 20261014 ZJH 借用 / 还 / 中止
#include "Audit.h"               // 20261014 ZJH 点动、停止、解除、复位记审计
#include "MotionAbi.h"           // 20261014 ZJH 状态位 QUARTZ_MOTION_ST_*
#include "MotionDevice.h"
#include "SolutionAssembler.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

namespace quartz::app {

namespace {

constexpr int s_nJogPollMs = 20;   // 20261014 ZJH 点动驱动读状态的间隔（界面线程上的定时器）
std::atomic<int> s_nNextDriverId{1};   // 20261014 ZJH 点动驱动的编号（拆工位钩子的键用，进程内唯一）

// 20261014 ZJH 装配层里按名字现取运动设备；没有就说清原因（方案改了还没重建、或设备打不开）
vision::MotionDevice* motionOf(SolutionAssembler* pAssembler, const QString& strDev, QString* pErr) {
    vision::MotionDevice* pDev = pAssembler ? pAssembler->motionDevice(strDev) : nullptr;   // 20261014 ZJH 装配好的那台
    // 20261014 ZJH 没有：如实说
    if (!pDev && pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "装配层里没有运动设备「%1」（方案改了还没重建，或设备打不开）").arg(strDev);
    return pDev;   // 20261014 ZJH 可能为空
}

// 20261014 ZJH 这台设备的全部轴号 0..n−1（没打开 = 空）
QVector<int> allAxes(const vision::MotionDevice* pDev) {
    QVector<int> vec;   // 20261014 ZJH 交回
    const int nCount = pDev->axisCount();   // 20261014 ZJH 轴数（调一次插件）
    for (int k = 0; k < nCount; ++k) vec << k;   // 20261014 ZJH 逐根
    return vec;         // 20261031 ZJH 轴号清单
}

// 20261014 ZJH 用到这台设备的装配工位（运动输出走运动插件、设备名与装配器借设备时同一口径——原样比较）；nAxis ≥ 0 时只要轴映射里有这根轴的
QStringList stationsOn(AssemblyAssembler* pAsm, const QString& strDev, int nAxis) {
    QStringList lst;   // 20261014 ZJH 交回
    if (!pAsm) return lst;   // 20261014 ZJH 没有装配工位接线
    for (const QString& strSt : pAsm->stations()) {   // 20261014 ZJH 逐个装配工位
        const std::shared_ptr<assembly::AsmRuntime> pRt = pAsm->runtime(strSt);   // 20261014 ZJH 运行时（定义以它手里的为准）
        if (!pRt) continue;   // 20261014 ZJH 没运行时：跳过
        const assembly::AssemblyDef def = pRt->def();   // 20261014 ZJH 拷贝
        // 20261014 ZJH 不走运动插件、或用的是别的设备：与这台无关
        if (def.motion.eKind != assembly::AsmMotionKind::Plugin || def.motion.strDevice != strDev) continue;
        // 20261014 ZJH 只问某根轴时：映射里没有它也无关
        if (nAxis >= 0 && !assembly::asmPluginAxisMap(def).contains(nAxis)) continue;
        lst << strSt;   // 20261014 ZJH 收下
    }
    return lst;         // 20261031 ZJH 用到这台设备（或这根轴）的工位名
}

// 20261029 ZJH 审核 A6-5：点动这一步过不过限位（空 = 过）。用到这根轴的装配工位按它定义的单次移动防撞限位核（同精度体检走位的 isAxisMoveOverRun(def.limits)）：
// 20261029 ZJH 这根设备轴是工位平台的第几根实轴 → 转角轴核转角限位、沿 X 的直线轴核 X、其余核 Y；平台 / 物理轴的正负号与 XDPY 翻 Y 这里不换算，
// 20261029 ZJH 正反两个方向都核、按紧的那一边算（保守：点动只该小步走）。直线驱动 D 轴的读数是推杆行程（mm），照样按度数限位核（更严）。
// 20261029 ZJH 限位是 UVWR 管控（BV 原样：恒不超限）的工位不算给了限位；没有任何工位给这根轴定限位时单步最多 dFreeMax（mm 或 °）
QString jogLimitProblem(AssemblyAssembler* pAsm, const QString& strDev, int nAxis, double dStep, double dFreeMax) {
    bool bLimited = false;   // 20261029 ZJH 有没有工位给这根轴定了限位
    const auto fnN = [](double d) { return QString::number(d, 'f', 3); };   // 20261029 ZJH 数字写法（三位小数）
    for (const QString& strSt : stationsOn(pAsm, strDev, nAxis)) {   // 20261029 ZJH 用到这根轴的装配工位（stationsOn 已按轴映射筛过）
        const std::shared_ptr<assembly::AsmRuntime> pRt = pAsm->runtime(strSt);   // 20261029 ZJH 运行时（定义以它手里的为准）
        if (!pRt) continue;   // 20261029 ZJH 没运行时：跳过
        const assembly::AssemblyDef def = pRt->def();   // 20261029 ZJH 拷贝
        // 20261029 ZJH UVWR 管控（isAxisMoveOverRun 恒不超限）不算给了限位、按单步上限。装配定义眼下不存这个模式（读出来恒按上下限判），留着防以后加上
        if (def.limits.eMode == align::MoveLimitJudgeMode::Uvwr) continue;
        const int nIdx = static_cast<int>(assembly::asmPluginAxisMap(def).indexOf(nAxis));   // 20261029 ZJH 第几根实轴
        if (nIdx < 0) continue;   // 20261029 ZJH 映射里没有（stationsOn 已筛，兜底）
        bLimited = true;          // 20261029 ZJH 这个工位给了限位
        const bool bAngle = align::stageAxisIsAngle(def.stage, nIdx);               // 20261029 ZJH 转角轴
        const bool bAlongX = !bAngle && align::stageAxisAlongX(def.stage, nIdx);   // 20261029 ZJH 沿 X 的直线轴
        for (const double dSigned : {dStep, -dStep}) {   // 20261029 ZJH 正反两个方向
            align::Pose pose;   // 20261029 ZJH 只在这根轴的方向上有量
            if (bAngle) pose.dDeg = dSigned;          // 20261029 ZJH 转角
            else if (bAlongX) pose.dX = dSigned;      // 20261029 ZJH 沿 X
            else pose.dY = dSigned;                   // 20261029 ZJH 沿 Y
            if (!align::isAxisMoveOverRun(pose, def.limits)) continue;   // 20261029 ZJH 这个方向不超
            // 20261029 ZJH 超了：点名工位与哪条限位（三句分开写全，英文里语序不同）
            if (bAngle) {
                // 20261031 ZJH 转角超限：点名工位与转角限位
                return QCoreApplication::translate("quartz::app::DeviceMotionHooks", "点动 %1° 超出装配工位「%2」的转角单次移动限位（%3～%4°）：这根轴是它的转角轴")
                    .arg(fnN(dStep), strSt, fnN(def.limits.dMinD), fnN(def.limits.dMaxD));
            }
            if (bAlongX) {  // 20261031 ZJH 沿 X 的直线轴超限
                // 20261031 ZJH 点名工位与 X 限位
                return QCoreApplication::translate("quartz::app::DeviceMotionHooks", "点动 %1 mm 超出装配工位「%2」的 X 单次移动限位（%3～%4 mm）：这根轴是它沿 X 的轴")
                    .arg(fnN(dStep), strSt, fnN(def.limits.dMinX), fnN(def.limits.dMaxX));
            }
            // 20261031 ZJH 其余按沿 Y 的轴：点名工位与 Y 限位
            return QCoreApplication::translate("quartz::app::DeviceMotionHooks", "点动 %1 mm 超出装配工位「%2」的 Y 单次移动限位（%3～%4 mm）：这根轴是它沿 Y 的轴")
                .arg(fnN(dStep), strSt, fnN(def.limits.dMinY), fnN(def.limits.dMaxY));
        }
    }
    // 20261029 ZJH 没有工位定限位：按单步上限
    if (!bLimited && std::fabs(dStep) > dFreeMax) {
        // 20261031 ZJH 点名设备、轴、单步上限与这一步的量
        return QCoreApplication::translate("quartz::app::DeviceMotionHooks", "没有装配工位给运动设备「%1」轴 %2 定单次移动限位：点动单步最多 %3（mm 或 °），这一步 %4 太大")
            .arg(strDev, QString::number(nAxis), QString::number(dFreeMax), QString::number(dStep));
    }
    return QString();   // 20261029 ZJH 过
}

// 20261014 ZJH 审计里的位置（读不出写 NaN）
QString posText(double d) {
    return std::isfinite(d) ? QString::number(d, 'f', 4) : QStringLiteral("NaN");  // 20261031 ZJH 四位小数，非有限数写 NaN
}

// 20261014 ZJH 点动借中枢用的借用者名（中枢据此点名，也据此认人归还；同一次运行里译法不变）
QString jogBorrower() {
    return QCoreApplication::translate("quartz::app::DeviceMotionHooks", "设备窗口点动");  // 20261031 ZJH 按界面语言译
}

// ============================================================================
// 20261014 ZJH Q11b 评审 A-S1 / B-S1 点动驱动：界面线程上推进一笔点动（起一笔就返回，定时读状态收尾），界面不阻塞、途中照样能按停止。
// 一次只一笔。收尾：到位 / 故障 / 掉就绪 / 读不出 / 超时 / 被停止 / 拆工位 / 设备没了——没到位且设备还在的中止这根轴；记审计（中文）；
// 按工位名现取中枢归还（拆工位之后取到的是空或新中枢，没借给我们，归还是空操作）
// ============================================================================
class MotionJogDriver : public QObject {
public:
    // 20261031 ZJH 点动驱动：pSa 与 pAsm 借用，nWaitMs 是等到位的上限
    MotionJogDriver(SolutionAssembler* pSa, AssemblyAssembler* pAsm, int nWaitMs, double dFreeJogMaxStep)
        : m_pSa(pSa), m_pAsm(pAsm), m_nWaitMs(nWaitMs < 1 ? 1 : nWaitMs), m_dFreeJogMaxStep(dFreeJogMaxStep),   // 20261029 ZJH 审核 A6-5：没定限位的轴的单步上限
          m_strHookKey(QStringLiteral("0-motion-jog-%1").arg(s_nNextDriverId.fetch_add(1))) {   // 20261014 ZJH 键排在体检「0-precision」与装配「assembly」之前
        m_timer.setInterval(s_nJogPollMs);   // 20261014 ZJH 20 ms 读一次
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { poll(); });   // 20261014 ZJH 定时推进
        // 20261014 ZJH 拆工位钩子：重装 / 停机前收掉在途点动（中止这根轴、还中枢——中枢马上要拆）
        if (m_pSa) {
            // 20261031 ZJH 以本驱动独有的键挂拆工位钩子
            m_pSa->setExtraTeardownHook(m_strHookKey, [this] {
                // 20261031 ZJH 中止这根轴、还中枢，给人看的与审计的原因分开写
                cancel(QString(), true, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "装配要重建或停机"),
                       QStringLiteral("装配重建或停机"));   // i18n: skip（审计照旧中文）
            });
        }
    }

    // 20261031 ZJH 析构：摘钩子并收掉在途的那一笔
    ~MotionJogDriver() override {
        if (m_pSa) m_pSa->setExtraTeardownHook(m_strHookKey, {});   // 20261014 ZJH 摘钩子（装配器活得比本对象久）
        // 20261014 ZJH 程序收尾时还有一笔在走：中止、记审计、还中枢
        cancel(QString(), true, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "程序收尾"), QStringLiteral("程序收尾"));   // i18n: skip（审计照旧中文）
    }

    MotionJogDriver(const MotionJogDriver&) = delete;  // 20261031 ZJH 持有定时器与钩子，不许拷贝
    MotionJogDriver& operator=(const MotionJogDriver&) = delete;  // 20261031 ZJH 同上，不许拷贝赋值

    // 20261014 ZJH 起一笔：借中枢 → 读当前 → 下发「当前 + 步长」就返回（真）；之后定时器推进。起不了返回假并说明（已借的还掉）
    bool start(const QString& strDev, int nAxis, double dStep, QString* pErr) {
        // 20261014 ZJH 一次只一笔
        if (m_session) {
            // 20261031 ZJH 调用方要原因才写，点名还在走的设备与轴
            if (pErr) {
                *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "上一笔点动还没走完（运动设备「%1」轴 %2）")  // 20261031 ZJH 正在走的那笔的设备与轴号
                            .arg(m_session->strDev, QString::number(m_session->nAxis));
            }
            return false;  // 20261031 ZJH 拒绝起新的一笔
        }
        vision::MotionDevice* pDev = motionOf(m_pSa, strDev, pErr);   // 20261014 ZJH 现取
        if (!pDev) return false;  // 20261031 ZJH 设备不在，原因已写进 pErr
        // 20261014 ZJH 步长要是非零的有限数
        if (!std::isfinite(dStep) || dStep == 0.0) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "点动步长 %1 不对：要非零的有限数").arg(dStep);  // 20261031 ZJH 调用方要原因才写
            return false;  // 20261031 ZJH 步长不对，不点动
        }
        // 20261029 ZJH 审核 A6-5：核限位（用到这根轴的装配工位的单次移动限位；没有就按单步上限）——过不了拒并点名，这一步还没碰设备、不借中枢、不记审计
        const QString strLimit = jogLimitProblem(m_pAsm, strDev, nAxis, dStep, m_dFreeJogMaxStep);   // 20261029 ZJH 空 = 过
        if (!strLimit.isEmpty()) {        // 20261031 ZJH 过不了限位
            if (pErr) *pErr = strLimit;   // 20261029 ZJH 交回原因
            return false;                 // 20261029 ZJH 没点动
        }
        // 20261014 ZJH 被「停止」锁着：先解除（这一步还没碰设备，不记审计）
        if (pDev->isHeld()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」被「停止」锁住了：先按「解除停止」").arg(strDev);  // 20261031 ZJH 调用方要原因才写
            return false;          // 20261031 ZJH 锁着，不点动
        }
        // 20261014 ZJH 借用到这根轴的装配工位的中枢：借到期间 PLC / 手动动作回忙并点名；借不到（动作在跑 / 别人借着）拒并点名
        QStringList lstBorrowed;   // 20261014 ZJH 借到的工位名
        for (const QString& strSt : stationsOn(m_pAsm, strDev, nAxis)) {  // 20261031 ZJH 逐个用到这根轴的装配工位借中枢
            assembly::AsmTriggerHub* pHub = m_pAsm->hub(strSt);   // 20261014 ZJH 这个工位的中枢
            if (!pHub) continue;         // 20261031 ZJH 没中枢，跳过
            QString strWhy;   // 20261014 ZJH 借不到的原因
            if (!pHub->borrow(jogBorrower(), &strWhy)) {          // 20261031 ZJH 以「设备窗口点动」的名义借
                giveBack(lstBorrowed);   // 20261014 ZJH 已借到的还掉
                // 20261014 ZJH 中枢的原因自带工位名；空时补一句
                if (pErr) *pErr = strWhy.isEmpty() ? QCoreApplication::translate("quartz::app::DeviceMotionHooks", "装配工位「%1」在忙，没点动").arg(strSt) : strWhy;
                return false;       // 20261031 ZJH 有一个借不到就整笔不点动
            }
            lstBorrowed << strSt;   // 20261014 ZJH 记下好还
        }
        QVector<double> vecOld;   // 20261014 ZJH 点动前的位置
        // 20261014 ZJH 读不到（轴号越界、没打开等由设备说明）：还中枢
        if (!pDev->readPos({nAxis}, &vecOld, pErr)) {
            giveBack(lstBorrowed);  // 20261031 ZJH 还掉已借的中枢
            return false;           // 20261031 ZJH 原因已写进 pErr
        }
        // 20261014 ZJH 读回的不是一个有限数：没法算目标
        if (vecOld.size() != 1 || !std::isfinite(vecOld.at(0))) {
            giveBack(lstBorrowed);  // 20261031 ZJH 还掉已借的中枢
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」轴 %2 的位置读不出，没点动").arg(strDev, QString::number(nAxis));  // 20261031 ZJH 调用方要原因才写
            return false;           // 20261031 ZJH 不点动
        }
        const double dTarget = vecOld.at(0) + dStep;   // 20261014 ZJH 目标 = 当前 + 步长
        QString strMove;   // 20261014 ZJH 下发被拒的原因
        // 20261014 ZJH 下发被拒：评审 A-I1 拿不准有没有送到，补发一次中止；下发过就记审计
        if (!pDev->moveAbs({nAxis}, {dTarget}, &strMove)) {
            QString strHalt;   // 20261014 ZJH 补发中止失败的原因
            const bool bHalted = pDev->halt({nAxis}, &strHalt);  // 20261031 ZJH 补发中止，结果决定原因怎么说
            // 20261031 ZJH 记审计：点动前的位置，及没下发的说明
            foundation::Audit::record(QStringLiteral("运动设备点动 %1 轴 %2").arg(strDev, QString::number(nAxis)), posText(vecOld.at(0)),
                                      bHalted ? QStringLiteral("没下发（设备拒收，已补发中止）") : QStringLiteral("没下发（设备拒收，补发中止也失败）"));
            giveBack(lstBorrowed);  // 20261031 ZJH 还掉已借的中枢
            if (pErr) {             // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 设备拒收的原因，再接上补发中止的结果
                *pErr = bHalted ? QCoreApplication::translate("quartz::app::DeviceMotionHooks", "%1（已补发中止）").arg(strMove)
                                : QCoreApplication::translate("quartz::app::DeviceMotionHooks", "%1（补发中止也失败：%2）").arg(strMove, strHalt);
            }
            return false;  // 20261031 ZJH 没点动
        }
        // 20261014 ZJH 下发了：记下这一笔，交给定时器推进
        Session s;         // 20261031 ZJH 在走的这一笔
        s.strDev = strDev;  // 20261031 ZJH 设备名
        s.nAxis = nAxis;    // 20261031 ZJH 轴号
        s.dOld = vecOld.at(0);               // 20261031 ZJH 点动前的位置
        s.dTarget = dTarget;                 // 20261031 ZJH 目标位置
        s.lstStations = lstBorrowed;         // 20261031 ZJH 借了中枢的工位
        s.nGen = m_pSa->buildGeneration();   // 20261014 ZJH 按这一代装配借的设备与中枢
        s.timer.start();                     // 20261031 ZJH 开始计时，判超时用
        m_session = s;            // 20261031 ZJH 记下在走的一笔
        m_state.bActive = true;   // 20261014 ZJH 进度：在走
        m_state.strDevice = strDev;          // 20261031 ZJH 进度里的设备名
        m_state.nAxis = nAxis;    // 20261031 ZJH 进度里的轴号
        m_timer.start();          // 20261014 ZJH 开始推进
        return true;              // 20261031 ZJH 已下发，之后由定时器推进
    }

    ui::MotionJogState state() const { return m_state; }   // 20261014 ZJH 进度与最近一笔的结论

    // 20261014 ZJH 收掉在途的那一笔（strDev 空 = 不论哪台）：停止钩子（不单独中止——设备全部轴随后就停）、拆工位与收尾（中止这根轴）
    void cancel(const QString& strDev, bool bHalt, const QString& strWhyShown, const QString& strWhyAudit) {
        if (!m_session) return;                                        // 20261014 ZJH 没有在走的
        if (!strDev.isEmpty() && m_session->strDev != strDev) return;  // 20261014 ZJH 别的设备的：不管
        finish(false, strWhyShown, strWhyAudit, bHalt);                // 20261031 ZJH 收尾：没到位，要不要中止由 bHalt 定
    }

private:
    // 20261014 ZJH 在走的一笔
    struct Session {
        QString       strDev;        // 20261014 ZJH 设备
        int           nAxis = -1;    // 20261014 ZJH 轴
        double        dOld = 0.0;    // 20261014 ZJH 点动前的位置
        double        dTarget = 0.0;  // 20261014 ZJH 目标
        QStringList   lstStations;   // 20261014 ZJH 借了中枢的工位（按名字还）
        quint64       nGen = 0;      // 20261014 ZJH 借的时候是第几代装配
        QElapsedTimer timer;         // 20261014 ZJH 下发之后过了多久
    };

    // 20261014 ZJH 定时器：读这根轴的状态推进
    void poll() {
        if (!m_session) {   // 20261014 ZJH 没有在走的：停表
            m_timer.stop();              // 20261031 ZJH 没有在走的就不用再推进
            return;                      // 20261031 ZJH 本拍结束
        }
        const Session& s = *m_session;   // 20261014 ZJH 在走的那一笔
        // 20261014 ZJH 装配重建过（拆工位钩子本该先收掉，这里兜底）：设备与中枢都换了，不碰设备
        if (!m_pSa || m_pSa->buildGeneration() != s.nGen) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "装配重建了，点动中断"), QStringLiteral("装配重建了，点动中断"), false);   // i18n: skip（审计照旧中文）
            return;  // 20261031 ZJH 本拍结束
        }
        vision::MotionDevice* pDev = m_pSa->motionDevice(s.strDev);   // 20261014 ZJH 现取
        // 20261014 ZJH 设备没了：收尾（不中止）
        if (!pDev) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备没了"), QStringLiteral("运动设备没了"), false);   // i18n: skip（审计照旧中文）
            return;                // 20261031 ZJH 本拍结束
        }
        unsigned int nFlags = 0;   // 20261014 ZJH 这根轴的状态位
        int nFault = 0;            // 20261014 ZJH 故障码
        QString strErr;            // 20261014 ZJH 读状态失败的原因
        // 20261014 ZJH 读不出状态：中止、收尾
        if (!pDev->status({s.nAxis}, &nFlags, &nFault, &strErr)) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "读不出状态：%1").arg(strErr), QStringLiteral("读不出状态"), true);   // i18n: skip（审计照旧中文）
            return;  // 20261031 ZJH 本拍结束
        }
        // 20261014 ZJH 报故障：中止、收尾
        if (nFlags & QUARTZ_MOTION_ST_FAULT) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "报故障（故障码 %1）").arg(nFault), QStringLiteral("故障码 %1").arg(nFault), true);   // i18n: skip（审计照旧中文）
            return;  // 20261031 ZJH 本拍结束
        }
        // 20261014 ZJH 走的途中掉了就绪（同驱动的口径，评审 A-M9）：中止、收尾
        if (!(nFlags & QUARTZ_MOTION_ST_READY)) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "走的途中掉了就绪"), QStringLiteral("掉了就绪"), true);   // i18n: skip（审计照旧中文）
            return;  // 20261031 ZJH 本拍结束
        }
        // 20261014 ZJH 到位：收尾
        if (nFlags & QUARTZ_MOTION_ST_INPOS) {
            finish(true, QString(), QString(), false);  // 20261031 ZJH 到位，不中止
            return;  // 20261031 ZJH 本拍结束
        }
        // 20261014 ZJH 超时：中止、收尾
        if (s.timer.elapsed() >= m_nWaitMs) {
            finish(false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "等到位超时（%1 ms）").arg(m_nWaitMs),  // 20261031 ZJH 超时：说明给人看的原因与审计原因
                   QStringLiteral("超时 %1 ms").arg(m_nWaitMs), true);   // i18n: skip（审计照旧中文）
        }
    }

    // 20261014 ZJH 收尾一笔：要中止就中止这根轴（结果接进原因）、读停在哪、记审计、还中枢、更新进度
    void finish(bool bOk, const QString& strWhyShown, const QString& strWhyAudit, bool bHalt) {
        const Session s = *m_session;   // 20261014 ZJH 拷一份（下面就清掉）
        m_session.reset();              // 20261031 ZJH 清掉在走的一笔
        m_timer.stop();                   // 20261031 ZJH 不再推进
        QString strShown = strWhyShown;   // 20261014 ZJH 给人看的原因
        QString strAudit = strWhyAudit;   // 20261014 ZJH 审计的原因（中文）
        // 20261014 ZJH 同一代装配才碰设备（重建过的设备对象已经换了）
        vision::MotionDevice* pDev = (m_pSa && m_pSa->buildGeneration() == s.nGen) ? m_pSa->motionDevice(s.strDev) : nullptr;
        // 20261014 ZJH 要中止：中止这根轴，结果接在原因后面
        if (bHalt) {
            QString strHaltErr;   // 20261014 ZJH 中止失败的原因
            const bool bHalted = pDev && pDev->halt({s.nAxis}, &strHaltErr);              // 20261031 ZJH 设备在才中止，失败记原因
            // 20261031 ZJH 给人看的原因接上中止的结果
            strShown += bHalted ? QCoreApplication::translate("quartz::app::DeviceMotionHooks", "，已中止这根轴")
                                : QCoreApplication::translate("quartz::app::DeviceMotionHooks", "，中止也失败：%1（轴可能还在走）").arg(strHaltErr);
            strAudit += bHalted ? QStringLiteral("，已中止这根轴") : QStringLiteral("，中止也失败");   // i18n: skip（审计照旧中文）
        }
        double dNew = std::numeric_limits<double>::quiet_NaN();   // 20261014 ZJH 实际停在哪（读不出记 NaN）
        QVector<double> vecNew;  // 20261031 ZJH 读回的位置
        if (pDev && pDev->readPos({s.nAxis}, &vecNew, nullptr) && vecNew.size() == 1) dNew = vecNew.at(0);  // 20261031 ZJH 读得出就记实际位置
        // 20261014 ZJH 记审计（旧 → 新；没到位的在新值后注明原因）
        foundation::Audit::record(QStringLiteral("运动设备点动 %1 轴 %2").arg(s.strDev, QString::number(s.nAxis)), posText(s.dOld),
                                  bOk ? posText(dNew) : QStringLiteral("%1（%2）").arg(posText(dNew), strAudit));
        giveBack(s.lstStations);   // 20261014 ZJH 还中枢（按名字现取）
        m_state.bActive = false;   // 20261014 ZJH 进度：收尾了
        ++m_state.nSeq;            // 20261031 ZJH 进度序号加一，界面据此认出新结论
        m_state.bLastOk = bOk;     // 20261031 ZJH 最近一笔成没成
        // 20261031 ZJH 最近一笔的结论：成了报走了多少，没成报原因
        m_state.strLast = bOk ? QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」轴 %2 点动了 %3")
                                    .arg(s.strDev, QString::number(s.nAxis), QString::number(s.dTarget - s.dOld))
                              : QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」轴 %2 没走完：%3")
                                    .arg(s.strDev, QString::number(s.nAxis), strShown);
    }

    // 20261014 ZJH 按工位名现取中枢归还（认人：只放掉「设备窗口点动」借的；拆过的工位取到空或新中枢，归还是空操作）
    void giveBack(const QStringList& lstStations) {
        for (const QString& strSt : lstStations) {   // 20261014 ZJH 逐个工位
            assembly::AsmTriggerHub* pHub = m_pAsm ? m_pAsm->hub(strSt) : nullptr;   // 20261014 ZJH 现取
            if (pHub) pHub->giveBack(jogBorrower());   // 20261014 ZJH 认人还
        }
    }

    SolutionAssembler*      m_pSa;          // 20261014 ZJH 装配器（设备、代次、拆工位钩子）
    AssemblyAssembler*      m_pAsm;         // 20261014 ZJH 装配组合根（中枢；可空）
    int                     m_nWaitMs;      // 20261014 ZJH 等到位的上限
    double                  m_dFreeJogMaxStep;   // 20261029 ZJH 审核 A6-5：没有工位定限位的轴点动单步上限
    QString                 m_strHookKey;   // 20261014 ZJH 拆工位钩子的键
    QTimer                  m_timer;        // 20261014 ZJH 推进的定时器
    std::optional<Session>  m_session;      // 20261014 ZJH 在走的一笔
    ui::MotionJogState      m_state;        // 20261014 ZJH 进度与最近一笔的结论
};

}   // namespace

// 20261031 ZJH 给设备窗口的运动钩子接上实现：快照、点动、停止、解除、复位
void installMotionHooks(ui::DeviceHooks* pHooks, SolutionAssembler* pAssembler, AssemblyAssembler* pAsm, int nJogWaitMs, double dFreeJogMaxStep) {
    if (!pHooks) return;  // 20261031 ZJH 没钩子表可填，什么都不做
    // 20261014 ZJH 点动驱动：随钩子的拷贝共享，最后一份拷贝析构时摘钩子、收掉在途点动（20261029 ZJH 审核 A6-5：带上没定限位的轴的单步上限）
    auto pDriver = std::make_shared<MotionJogDriver>(pAssembler, pAsm, nJogWaitMs, dFreeJogMaxStep);
    // 20261014 ZJH 读设备此刻的样子：品牌、连没连着、锁没锁、能不能复位、各轴位置与各轴状态（合起来的状态由各轴合成）；bNames 才取轴名。
    // 位置 / 状态读不出时照样交回（位置 NaN、状态位 0）并带原因——页上能看出是读不出而不是「没就绪」
    pHooks->fnMotionSnapshot = [pAssembler](const QString& strDev, bool bNames, ui::MotionSnapshot* pOut, QString* pErr) {
        vision::MotionDevice* pDev = motionOf(pAssembler, strDev, pErr);   // 20261014 ZJH 现取
        if (!pDev || !pOut) return false;  // 20261031 ZJH 设备不在或没给输出位置就失败
        *pOut = ui::MotionSnapshot();   // 20261014 ZJH 从空的填
        pOut->strBrand = pDev->brand();                   // 20261031 ZJH 品牌
        pOut->bConnected = pDev->isConnected();           // 20261031 ZJH 此刻连没连着
        pOut->bHeld = pAssembler->isMotionHeld(strDev);   // 20261014 ZJH 评审 A-S2 锁着没有
        pOut->bCanReset = pDev->canResetFault();     // 20261031 ZJH 插件支不支持复位故障
        const QVector<int> vecAll = allAxes(pDev);   // 20261014 ZJH 全部轴
        const int nCount = static_cast<int>(vecAll.size());   // 20261014 ZJH 轴数
        pOut->nAxisCount = nCount;                   // 20261031 ZJH 轴数
        if (bNames) for (const int k : vecAll) pOut->lstAxisNames << pDev->axisName(k);   // 20261014 ZJH 评审 A-M4 轴名只在建右栏时取
        pOut->vecPos = QVector<double>(nCount, std::numeric_limits<double>::quiet_NaN());   // 20261014 ZJH 先当读不出
        pOut->vecAxisFlags = QVector<unsigned int>(nCount, 0u);  // 20261031 ZJH 各轴状态位先填 0
        pOut->vecAxisFault = QVector<int>(nCount, 0);            // 20261031 ZJH 各轴故障码先填 0
        if (vecAll.isEmpty()) return true;   // 20261014 ZJH 没打开：只有品牌与「断开了」
        QStringList lstErr;   // 20261014 ZJH 读不出的原因
        QVector<double> vecPos;              // 20261031 ZJH 各轴位置
        QString strErr;                      // 20261031 ZJH 读失败的原因
        // 20261014 ZJH 各轴位置（一次读全部）
        if (pDev->readPos(vecAll, &vecPos, &strErr) && vecPos.size() == vecAll.size()) pOut->vecPos = vecPos;
        else lstErr << strErr;     // 20261031 ZJH 读不出记原因，位置保持 NaN
        bool bStatusOk = true;     // 20261014 ZJH 各轴状态都读到了
        bool bAllReady = true;     // 20261014 ZJH 都就绪
        bool bAllInPos = true;     // 20261014 ZJH 都到位
        bool bAnyFault = false;    // 20261014 ZJH 任一故障
        bool bAnyMoving = false;   // 20261014 ZJH 任一在动
        int nCode = 0;             // 20261014 ZJH 第一根故障轴的故障码
        // 20261014 ZJH 评审 A-M3：各轴各读一次状态（各轴一行显示；合起来的由它们合成，同插件的合并口径）
        for (const int k : vecAll) {
            unsigned int nFlags = 0;   // 20261014 ZJH 这根轴的状态位
            int nFault = 0;            // 20261014 ZJH 这根轴的故障码
            strErr.clear();            // 20261031 ZJH 每根轴先清原因
            // 20261014 ZJH 读不出：只记第一条原因（别重复 n 遍）
            if (!pDev->status({k}, &nFlags, &nFault, &strErr)) {
                if (bStatusOk) lstErr << strErr;  // 20261031 ZJH 只在第一次失败时记原因
                bStatusOk = false;                // 20261031 ZJH 有一根没读到就不合成
                continue;
            }
            pOut->vecAxisFlags[k] = nFlags;   // 20261014 ZJH 这根轴
            pOut->vecAxisFault[k] = nFault;   // 20261031 ZJH 这根轴的故障码
            if (!(nFlags & QUARTZ_MOTION_ST_READY)) bAllReady = false;   // 20261014 ZJH 有一根没就绪
            if (!(nFlags & QUARTZ_MOTION_ST_INPOS)) bAllInPos = false;   // 20261014 ZJH 有一根没到
            // 20261014 ZJH 故障：记第一根的故障码
            if (nFlags & QUARTZ_MOTION_ST_FAULT) {
                if (!bAnyFault) nCode = nFault;  // 20261031 ZJH 只记第一根故障轴的码
                bAnyFault = true;                // 20261031 ZJH 有一根报故障
            }
            if (nFlags & QUARTZ_MOTION_ST_MOVING) bAnyMoving = true;     // 20261014 ZJH 有一根在走
        }
        // 20261014 ZJH 都读到了才合成（读不出时状态位 0，页上看原因）
        if (bStatusOk) {
            unsigned int nAll = 0;   // 20261014 ZJH 合起来的状态位
            if (bAllReady) nAll |= QUARTZ_MOTION_ST_READY;  // 20261031 ZJH 全就绪才置就绪位
            if (bAllInPos) nAll |= QUARTZ_MOTION_ST_INPOS;  // 20261031 ZJH 全到位才置到位位
            if (bAnyFault) nAll |= QUARTZ_MOTION_ST_FAULT;  // 20261031 ZJH 任一故障就置故障位
            if (bAnyMoving) nAll |= QUARTZ_MOTION_ST_MOVING;  // 20261031 ZJH 任一在走就置运动位
            pOut->nFlags = nAll;  // 20261031 ZJH 合成后的状态位
            pOut->nFaultCode = nCode;                       // 20261031 ZJH 第一根故障轴的故障码
        }
        pOut->strReadErr = lstErr.join(QCoreApplication::translate("quartz::app::DeviceMotionHooks", "；"));  // 20261031 ZJH 读不出的原因用「；」接起来
        return true;  // 20261031 ZJH 快照已填好，读不出的原因另附
    };
    // 20261014 ZJH 点动：起一笔就返回（见文件头）
    pHooks->fnMotionJog = [pDriver](const QString& strDev, int nAxis, double dStep, QString* pErr) {
        return pDriver->start(strDev, nAxis, dStep, pErr);  // 20261031 ZJH 起一笔就返回，之后由定时器推进
    };
    // 20261014 ZJH 点动的进度与最近一笔的结论
    pHooks->fnMotionJogState = [pDriver] { return pDriver->state(); };
    // 20261014 ZJH 停止（不另查权限；裁定 Q11b-R9 / R10）：锁住 → 中止全部轴 → 收掉在途点动 → 中止在跑的动作；每条路都记审计
    pHooks->fnMotionHalt = [pAssembler, pAsm, pDriver](const QString& strDev, QString* pErr) {
        // 20261014 ZJH ① 先锁住：之后装配工位、精度体检、点动、PLC 重发的下发一律拒（眼下装配层里没有这台也锁：装上后照样锁着）
        if (pAssembler) pAssembler->setMotionHeld(strDev, true);
        vision::MotionDevice* pDev = motionOf(pAssembler, strDev, pErr);   // 20261014 ZJH 现取
        QString strHaltErr;   // 20261014 ZJH 中止失败的原因
        bool bOk = false;     // 20261014 ZJH 停住了没有
        QString strAuditTo;   // 20261014 ZJH 审计的新值（中文）
        if (!pDev) {          // 20261031 ZJH 装配层里没有这台
            strAuditTo = QStringLiteral("没停：装配层里没有这台设备（已锁住）");   // i18n: skip（审计照旧中文）
        } else {              // 20261031 ZJH 有这台设备
            const QVector<int> vecAll = allAxes(pDev);   // 20261014 ZJH 全部轴
            // 20261014 ZJH 评审 A-M2：没有轴可停——说法按开没开分（插件断连后可能报 0 根）
            if (vecAll.isEmpty()) {
                const bool bOpen = pDev->isOpen();   // 20261014 ZJH 开着没有
                if (pErr) {  // 20261031 ZJH 调用方要原因才写
                    // 20261031 ZJH 开着报 0 根轴，没开说没打开
                    *pErr = bOpen ? QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」报 0 根轴，没有轴可停（已锁住）").arg(strDev)
                                  : QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」没打开，没有轴可停（已锁住）").arg(strDev);
                }
                strAuditTo = bOpen ? QStringLiteral("没停：设备报 0 根轴（已锁住）") : QStringLiteral("没停：设备没打开（已锁住）");   // i18n: skip（审计照旧中文）
            } else {  // 20261031 ZJH 有轴可停
                bOk = pDev->halt(vecAll, &strHaltErr);   // 20261014 ZJH ② 中止全部轴（安全优先）
                strAuditTo = bOk ? QStringLiteral("已中止全部轴并锁住") : QStringLiteral("中止失败（已锁住）");   // i18n: skip（审计照旧中文）
                if (!bOk && pErr) *pErr = strHaltErr;   // 20261014 ZJH 失败交回原因
            }
        }
        // 20261014 ZJH ③ 收掉在途的点动（设备全部轴刚停过，这里不单独中止）
        pDriver->cancel(strDev, false, QCoreApplication::translate("quartz::app::DeviceMotionHooks", "被停止"), QStringLiteral("被停止"));   // i18n: skip（审计照旧中文）
        // 20261014 ZJH ④ 中止用到这台设备的装配工位在跑的动作（设备没了 / 没打开也中止：它们的驱动拿着这台设备）——工步协作退出、当场回「被中止」
        for (const QString& strSt : stationsOn(pAsm, strDev, -1)) {
            if (assembly::AsmTriggerHub* pHub = pAsm->hub(strSt)) pHub->abort();  // 20261031 ZJH 有中枢就叫它中止在跑的动作
        }
        // 20261014 ZJH 评审 B-M9：每条路都记审计
        foundation::Audit::record(QStringLiteral("运动设备手动停止 %1").arg(strDev), QString(), strAuditTo);
        return bOk;  // 20261031 ZJH 真 = 全部轴中止成了
    };
    // 20261014 ZJH 解除停止：放开锁存（要权限由窗口查），记审计
    pHooks->fnMotionRelease = [pAssembler](const QString& strDev, QString* pErr) {
        // 20261014 ZJH 没锁着：不用解除
        if (!pAssembler || !pAssembler->isMotionHeld(strDev)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」没被「停止」锁住").arg(strDev);  // 20261031 ZJH 调用方要原因才写
            return false;  // 20261031 ZJH 没锁着，不用解除
        }
        pAssembler->setMotionHeld(strDev, false);   // 20261014 ZJH 放开
        foundation::Audit::record(QStringLiteral("运动设备解除停止 %1").arg(strDev), QStringLiteral("锁住"), QStringLiteral("放开"));  // 20261031 ZJH 记审计：锁住到放开
        return true;  // 20261031 ZJH 已解除
    };
    // 20261014 ZJH 复位故障（评审 A-M3：只复位报故障的轴；都没报时照旧复位全部轴，对没故障的轴是空操作）：复位了才记审计（复位前各轴的故障码 → 已复位）
    pHooks->fnMotionReset = [pAssembler](const QString& strDev, QString* pErr) {
        vision::MotionDevice* pDev = motionOf(pAssembler, strDev, pErr);   // 20261014 ZJH 现取
        if (!pDev) return false;                     // 20261031 ZJH 设备不在，原因已写进 pErr
        const QVector<int> vecAll = allAxes(pDev);   // 20261014 ZJH 全部轴
        // 20261014 ZJH 没打开：没有轴可复位
        if (vecAll.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceMotionHooks", "运动设备「%1」没打开，没有轴可复位").arg(strDev);  // 20261031 ZJH 调用方要原因才写
            return false;          // 20261031 ZJH 没复位
        }
        QVector<int> vecFaulted;   // 20261014 ZJH 报故障的轴
        QStringList lstFrom;       // 20261014 ZJH 审计的旧值（各轴故障码）
        bool bReadOk = true;       // 20261014 ZJH 各轴状态都读到了
        for (const int k : vecAll) {   // 20261014 ZJH 逐根看
            unsigned int nFlags = 0;   // 20261014 ZJH 这根轴的状态位
            int nFault = 0;            // 20261014 ZJH 这根轴的故障码
            // 20261014 ZJH 读不出：记一笔、接着看别的
            if (!pDev->status({k}, &nFlags, &nFault, nullptr)) {
                bReadOk = false;       // 20261031 ZJH 有读不出的轴，审计里写读不出
                continue;
            }
            // 20261014 ZJH 报故障的：要复位
            if (nFlags & QUARTZ_MOTION_ST_FAULT) {
                vecFaulted << k;  // 20261031 ZJH 记下要复位的轴
                lstFrom << QStringLiteral("轴 %1 故障码 %2").arg(QString::number(k), QString::number(nFault));   // i18n: skip（审计照旧中文）
            }
        }
        const QVector<int> vecTo = vecFaulted.isEmpty() ? vecAll : vecFaulted;   // 20261014 ZJH 复位哪几根
        if (!pDev->resetFault(vecTo, pErr)) return false;   // 20261014 ZJH 插件不支持 / 设备拒：没复位，不记审计
        // 20261031 ZJH 记审计：复位前各轴故障码，或没故障、或状态读不出
        foundation::Audit::record(QStringLiteral("运动设备复位故障 %1").arg(strDev),
                                  !lstFrom.isEmpty() ? lstFrom.join(QStringLiteral("、")) : (bReadOk ? QStringLiteral("没故障") : QStringLiteral("状态读不出")),
                                  QStringLiteral("已复位"));
        return true;  // 20261031 ZJH 已复位
    };
}

}
