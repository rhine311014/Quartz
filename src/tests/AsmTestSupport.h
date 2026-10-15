#pragma once
// 20261010 ZJH Q1 装配用例的共用夹具（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md）。
// 这一份先放「内存字读写」：装配的 PLC 运动输出与 PLC 命令字触发都只认 align::IBvWordIo，
// 用例用一块内存扮 PLC 的寄存器，写钩子扮 PLC 程序（收到请求就走、到了置到位……），不必起 TCP
#include "AlignAngle.h"       // align::rotateDeg：世界模型里的旋转
#include "AlignTypes.h"       // align::Vec2 / Axis3 / CalibInfo / AxisSign
#include "AsmRuntime.h"       // 工步夹具：运行时
#include "AsmSimStage.h"      // 仿真平台（场景端口按它的当前轴位出 Mark）
#include "AsmStageMotion.h"   // 20261011 ZJH Q4-T5 平台换算（UVW / θXY 的步进夹具）
#include "AlignStage.h"       // 20261011 ZJH Q4-T5 正逆解（实轴 ↔ 虚拟位姿）
#include "AsmToolRegistry.h"  // 工步夹具：注册五个内置工具
#include "AsmTrunk.h"         // 工步夹具：生成主干
#include "Clock.h"            // 20261013 ZJH Q10a-T3 foundation::nowUs：场景端口给被戳 / 帧时刻
#include "FlowEngine.h"       // 工步夹具：跑主干
#include "IBvWordIo.h"
#include "IPositionPort.h"    // 场景端口实现的接口
#include "PluginHost.h"       // 工步夹具：载入条件插件
#include <doctest/doctest.h>  // 工步夹具里的 REQUIRE
#include <QCoreApplication>
#include <QHash>
#include <QTemporaryDir>
#include <QThread>            // 20261013 ZJH Q10a-T6 场景端口设了出帧时延时等到帧时刻
#include <QVariantMap>
#include <atomic>
#include <memory>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QVector>
#include <cmath>
#include <functional>
#include <map>
#include <random>
#include <vector>

namespace quartz::test {

// 20261010 ZJH 内存寄存器：线程安全；写之后同步调写钩子（钩子里可以再读写寄存器，扮 PLC 的即时反应）
class AsmMemoryIo final : public quartz::align::IBvWordIo {
public:
    using WriteHook = std::function<void(AsmMemoryIo& io, int nAddr, const QVector<quint16>& vecWords)>;

    explicit AsmMemoryIo(int nWords = 1024) : m_vec(nWords, 0) {}

    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError, QString* pMsg) override {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        ++m_nReads;
        // 20261010 ZJH 故障注入：读失败
        if (m_bFailRead || nAddr < 0 || nAddr + nCount > m_vec.size()) {
            if (pError) *pError = quartz::align::BvIoError::LinkDown;
            if (pMsg) *pMsg = QStringLiteral("内存寄存器读失败");
            return false;
        }
        if (pOut) *pOut = m_vec.mid(nAddr, nCount);   // 20261010 ZJH 拷出
        if (pError) *pError = quartz::align::BvIoError::None;
        return true;
    }

    bool writeWords(int nAddr, const QVector<quint16>& vecWords, quartz::align::BvIoError* pError, QString* pMsg) override {
        WriteHook hook;   // 20261010 ZJH 锁外调钩子（钩子会回头读写寄存器）
        {
            QMutexLocker lock(&m_mutex);
            ++m_nWrites;
            if (m_bFailWrite || nAddr < 0 || nAddr + vecWords.size() > m_vec.size()) {
                if (pError) *pError = quartz::align::BvIoError::LinkDown;
                if (pMsg) *pMsg = QStringLiteral("内存寄存器写失败");
                return false;
            }
            for (int i = 0; i < vecWords.size(); ++i) m_vec[nAddr + i] = vecWords.at(i);   // 20261010 ZJH 写入
            m_lstWriteLog.push_back(qMakePair(nAddr, vecWords));                           // 20261010 ZJH 记写序
            hook = m_hook;
            // 20261015 ZJH Q13a 评审 A-C1：扮「帧送到了、应答超时」——已经写进寄存器，却报失败（主站写超时不等于没送到）
            if (m_bLandButFail) {
                if (pError) *pError = quartz::align::BvIoError::Timeout;
                if (pMsg) *pMsg = QStringLiteral("应答超时（帧其实已送到）");
                return false;
            }
        }
        if (pError) *pError = quartz::align::BvIoError::None;
        if (hook) hook(*this, nAddr, vecWords);   // 20261010 ZJH 扮 PLC 的即时反应
        return true;
    }

    // 20261010 ZJH 用例直接看 / 改寄存器（不触发钩子）
    quint16 peek(int nAddr) { QMutexLocker lock(&m_mutex); return m_vec.value(nAddr); }
    QVector<quint16> peek(int nAddr, int nCount) { QMutexLocker lock(&m_mutex); return m_vec.mid(nAddr, nCount); }
    void poke(int nAddr, const QVector<quint16>& vec) {
        QMutexLocker lock(&m_mutex);
        for (int i = 0; i < vec.size(); ++i) m_vec[nAddr + i] = vec.at(i);
    }
    void setHook(WriteHook hook) { QMutexLocker lock(&m_mutex); m_hook = std::move(hook); }
    void setFailRead(bool b) { QMutexLocker lock(&m_mutex); m_bFailRead = b; }
    void setFailWrite(bool b) { QMutexLocker lock(&m_mutex); m_bFailWrite = b; }
    void setWriteLandsButFails(bool b) { QMutexLocker lock(&m_mutex); m_bLandButFail = b; }   // 20261015 ZJH 见 writeWords
    QList<QPair<int, QVector<quint16>>> writeLog() { QMutexLocker lock(&m_mutex); return m_lstWriteLog; }
    void clearWriteLog() { QMutexLocker lock(&m_mutex); m_lstWriteLog.clear(); }
    int reads() { QMutexLocker lock(&m_mutex); return m_nReads; }

private:
    QMutex                              m_mutex;            // 20261010 ZJH 保护下面全部
    QVector<quint16>                    m_vec;              // 20261010 ZJH 寄存器
    WriteHook                           m_hook;             // 20261010 ZJH 写钩子
    bool                                m_bFailRead = false;
    bool                                m_bFailWrite = false;
    bool                                m_bLandButFail = false;   // 20261015 ZJH 写进去了却报失败
    QList<QPair<int, QVector<quint16>>> m_lstWriteLog;      // 20261010 ZJH 写序（验「结果字在状态字之前写」）
    int                                 m_nReads = 0;
    int                                 m_nWrites = 0;
};

// 20261010 ZJH 像素级虚拟场景（Q1-8 / Q1-9 / Q1-10）：XYD 平台 + 固定相机。
// 目标 Mark 固定在世界里；对象 Mark 随平台走：objectWorld(p, a) = rotCenter(a) + R(sD·aD)(obj0[p] − rc0)，rotCenter(a) = rc0 + (sX·aX, sY·aY)。
// 对好时对象 Mark 与目标 Mark 重合（套环式 Mark：目标是环、对象是环心的点），产品偏差 P = T − O → 0。
// 相机：世界 → 像素 = 中心 + R(−rot)(w − c)/scale；真标定 H = scale·R(rot)、B = c − rotCenter(q)、m = 图心、Q = q、φ = rot
// 20261014 ZJH Q10b-T4 随动相机（eMount）：vCenterWorld / dRotDeg 是轴位 0 时的视野中心与转角；轴位 a 时视野中心 = rotCenter(a) + R(θc)(c0 − rc0)、
// 转角 = rot + θc，θc = 眼在手上 s_D·a_D、随 XY 0。真标定：随 XY  B = c0 − rc0、H = scale·R(rot)、φ = rot；
// 眼在手上 B = R(s_D·q_D)(c0 − rc0)、H = scale·R(rot + s_D·q_D)、φ = rot + s_D·q_D（P = R(θc − s_D·q_D)(B + H(u − m))，推导见设计 §1）
struct AsmSimCamera {
    quartz::align::Vec2 vCenterWorld;   // 视野中心（世界，mm）
    double dScale = 0.01;               // 像素当量（mm / px）
    double dRotDeg = 0.0;               // 相机相对世界的转角（度）
    int nWidth = 2448;                  // 图宽
    int nHeight = 2048;                 // 图高
    quartz::assembly::AsmMount eMount = quartz::assembly::AsmMount::Fixed;   // 20261014 ZJH Q10b-T4 安装方式
};

struct AsmVirtualScene {
    quartz::align::AxisSign sign{1, -1, -1};          // 平台轴向（与对位库缺省同）
    quartz::align::Vec2 vRc0{0.0, 0.0};               // 轴位 0 时的旋转中心（世界）
    std::vector<quartz::align::Vec2> vecTarget;       // 点 p（下标 p−1）的目标 Mark（世界）
    std::vector<double> vecTargetDeg;                 // 目标 Mark 的角度（世界，度）
    std::vector<quartz::align::Vec2> vecObject0;      // 对象 Mark 在轴位 0 时的世界位置
    std::vector<double> vecObjectDeg0;                // 对象 Mark 在轴位 0 时的角度
    std::vector<AsmSimCamera> vecCam;                 // 相机 k（下标 k−1）；点 p 用相机 p
    double dNoisePx = 0.0;                            // 定位噪声（像素，高斯 σ）
    std::mt19937 rng{20261010u};                      // 噪声种子（可复现）

    // 20261010 ZJH 在 60 × 40 mm 的矩形四角（及其中点）放 N 个点：目标在角上，对象 = 目标绕 rc0 转 dDeg 再平移 (dDx, dDy)
    void setupPoints(int nPoints, double dDx, double dDy, double dDeg, double dScale = 0.01) {
        static const double s_arr[8][2] = {{-30, -20}, {30, -20}, {30, 20}, {-30, 20}, {0, -20}, {30, 0}, {0, 20}, {-30, 0}};
        vecTarget.clear(); vecTargetDeg.clear(); vecObject0.clear(); vecObjectDeg0.clear(); vecCam.clear();
        for (int p = 0; p < nPoints; ++p) {
            const quartz::align::Vec2 t{s_arr[p][0], s_arr[p][1]};   // 20261010 ZJH 目标
            vecTarget.push_back(t);
            vecTargetDeg.push_back(0.0);
            const quartz::align::Vec2 o = quartz::align::rotateDeg(t - vRc0, dDeg) + vRc0 + quartz::align::Vec2{dDx, dDy};   // 20261010 ZJH 放偏的对象
            vecObject0.push_back(o);
            vecObjectDeg0.push_back(dDeg);
            AsmSimCamera cam;                       // 20261010 ZJH 相机对着目标
            cam.vCenterWorld = t;
            cam.dScale = dScale;
            cam.dRotDeg = 0.3 * (p + 1);            // 20261010 ZJH 每台相机装得歪一点点（检验 φ 与 H 的转角）
            vecCam.push_back(cam);
        }
    }
    quartz::align::Vec2 rotCenter(const quartz::align::Axis3& a) const {
        return vRc0 + quartz::align::Vec2{sign.nX * a.dX, sign.nY * a.dY};
    }
    quartz::align::Vec2 objectWorld(int nPoint, const quartz::align::Axis3& a) const {
        const quartz::align::Vec2 o0 = vecObject0.at(static_cast<std::size_t>(nPoint - 1));
        return rotCenter(a) + quartz::align::rotateDeg(o0 - vRc0, sign.nD * a.dD);
    }
    double objectDeg(int nPoint, const quartz::align::Axis3& a) const {
        return vecObjectDeg0.at(static_cast<std::size_t>(nPoint - 1)) + sign.nD * a.dD;
    }
    quartz::align::Vec2 worldToPixel(int nCam, const quartz::align::Vec2& w) const { return worldToPixelAt(nCam, w, quartz::align::Axis3{}); }
    // 20261014 ZJH Q10b-T4 相机 k 此刻跟着轴走了多少度（眼在手上 s_D·a_D；固定 / 随 XY 0）
    double camTurnDeg(int nCam, const quartz::align::Axis3& a) const {
        return vecCam.at(static_cast<std::size_t>(nCam - 1)).eMount == quartz::assembly::AsmMount::FollowRot ? sign.nD * a.dD : 0.0;
    }
    // 20261014 ZJH Q10b-T4 相机 k 在轴位 a 时的视野中心（固定：不动；随动：随旋转中心平移，眼在手上再绕它转）
    quartz::align::Vec2 camCenterAt(int nCam, const quartz::align::Axis3& a) const {
        const AsmSimCamera& c = vecCam.at(static_cast<std::size_t>(nCam - 1));
        if (c.eMount == quartz::assembly::AsmMount::Fixed) return c.vCenterWorld;
        return rotCenter(a) + quartz::align::rotateDeg(c.vCenterWorld - vRc0, camTurnDeg(nCam, a));
    }
    // 20261014 ZJH Q10b-T4 轴位 a 时世界点 w 在相机 k 里的像素
    quartz::align::Vec2 worldToPixelAt(int nCam, const quartz::align::Vec2& w, const quartz::align::Axis3& a) const {
        const AsmSimCamera& c = vecCam.at(static_cast<std::size_t>(nCam - 1));
        const quartz::align::Vec2 d = quartz::align::rotateDeg(w - camCenterAt(nCam, a), -(c.dRotDeg + camTurnDeg(nCam, a)));
        return quartz::align::Vec2{c.nWidth / 2.0 + d.dX / c.dScale, c.nHeight / 2.0 + d.dY / c.dScale};
    }
    // 20261010 ZJH 相机 k 在标定轴位 q 时的真标定
    quartz::align::CalibInfo trueCalib(int nCam, const quartz::align::Axis3& q) const {
        const AsmSimCamera& c = vecCam.at(static_cast<std::size_t>(nCam - 1));
        const double dTurnQ = camTurnDeg(nCam, q);   // 20261014 ZJH Q10b-T4 眼在手上：标定那一刻相机已转的角（其余 0）
        const double r = (c.dRotDeg + dTurnQ) * 3.14159265358979323846 / 180.0;
        quartz::align::CalibInfo info;
        info.h.arrH = {c.dScale * std::cos(r), -c.dScale * std::sin(r), 0.0, c.dScale * std::sin(r), c.dScale * std::cos(r), 0.0, 0.0, 0.0, 1.0};
        info.vBenchImage = quartz::align::Vec2{c.nWidth / 2.0, c.nHeight / 2.0};
        // 20261014 ZJH Q10b-T4 B：固定 = 视野中心 − 此刻旋转中心；随动 = 轴位 0 的偏置（眼在手上再转到标定那一刻）
        info.vBenchPlatform = c.eMount == quartz::assembly::AsmMount::Fixed ? c.vCenterWorld - rotCenter(q) : quartz::align::rotateDeg(c.vCenterWorld - vRc0, dTurnQ);
        info.axisBench = q;
        info.dImageToPlatformDeg = c.dRotDeg + dTurnQ;
        info.bValid = true;
        return info;
    }
    // 20261010 ZJH 点 p 在相机 nCam 里的像素与角度（目标 / 对象），带噪声
    void markPixel(int nCam, int nPoint, bool bTarget, const quartz::align::Axis3& a, double* pX, double* pY, double* pDeg) {
        const quartz::align::Vec2 w = bTarget ? vecTarget.at(static_cast<std::size_t>(nPoint - 1)) : objectWorld(nPoint, a);
        quartz::align::Vec2 px = worldToPixelAt(nCam, w, a);   // 20261014 ZJH Q10b-T4 随动相机按此刻轴位
        if (dNoisePx > 0.0) {
            std::normal_distribution<double> nd(0.0, dNoisePx);
            px.dX += nd(rng);
            px.dY += nd(rng);
        }
        *pX = px.dX;
        *pY = px.dY;
        const double dWorldDeg = bTarget ? vecTargetDeg.at(static_cast<std::size_t>(nPoint - 1)) : objectDeg(nPoint, a);
        *pDeg = dWorldDeg - vecCam.at(static_cast<std::size_t>(nCam - 1)).dRotDeg - camTurnDeg(nCam, a);   // 20261010 ZJH 图里的角度 = 世界角 − 相机转角（20261014 ZJH 眼在手上再减跟着转的）
    }
    // 20261010 ZJH 对象与目标的最大残差（mm）与角差（度）
    void residual(const quartz::align::Axis3& a, double* pMaxMm, double* pMaxDeg) const;
    // 20261013 ZJH Q9c-T5 平台在轴位 a 抓走料：料的世界位姿 (vPart, dPartDeg)，料上 vLocal（局部角 dLocalDeg）那一点从此随平台走——
    // 写成点 nPoint 的对象 Mark（轴位 0 时 x0 = R(−s_D·a_d)(w − rotCenter(a)) + rc0，角 = 料角 + 局部角 − s_D·a_d）
    void grasp(const quartz::align::Axis3& a, const quartz::align::Vec2& vPart, double dPartDeg, int nPoint, const quartz::align::Vec2& vLocal, double dLocalDeg) {
        const quartz::align::Vec2 w = vPart + quartz::align::rotateDeg(vLocal, dPartDeg);   // 20261013 ZJH 那一点此刻的世界位置
        const std::size_t k = static_cast<std::size_t>(nPoint - 1);
        vecObject0[k] = quartz::align::rotateDeg(w - rotCenter(a), -sign.nD * a.dD) + vRc0;
        vecObjectDeg0[k] = dPartDeg + dLocalDeg - sign.nD * a.dD;
    }
};

// 20261010 ZJH 场景位置端口：位置工位名 → （相机, 点, 目标 / 对象）；按仿真平台的当前轴位从场景算 Mark 像素（替真的位置工位取图定位）
class AsmScenePort final : public quartz::align::IPositionPort {
public:
    AsmScenePort(AsmVirtualScene* pScene, std::shared_ptr<quartz::assembly::AsmSimStage> pStage) : m_pScene(pScene), m_pStage(std::move(pStage)) {}
    void bind(const QString& strStation, int nCam, int nPoint, bool bTarget) { QMutexLocker l(&m_mutex); m_map.insert(strStation, Bind{nCam, nPoint, bTarget}); }
    void setLost(const QString& strStation, bool bLost) { QMutexLocker l(&m_mutex); m_mapLost.insert(strStation, bLost); }
    void setFailAll(bool b) { QMutexLocker l(&m_mutex); m_bFailAll = b; }
    // 20261011 ZJH Q4-T5 平台此刻的虚拟位姿从哪来（UVW / θXY：仿真平台存实轴，要先正解）；不设 = 仿真平台的轴位（XYθ）
    void setPoseFn(std::function<quartz::align::Axis3()> fn) { QMutexLocker l(&m_mutex); m_fnPose = std::move(fn); }
    int snaps() { QMutexLocker l(&m_mutex); return m_nSnaps; }
    // 20261012 ZJH Q8 评审 A-M3：没拍过就取不到图幅（模拟生产端口还没缓存帧、相机又报不出宽高）
    void setImageSizeNeedsSnap(bool b) { QMutexLocker l(&m_mutex); m_bSizeNeedsSnap = b; }
    // 20261011 ZJH Q2a-T9 某个位置工位里的某个卡槽节点判 NG（请求要核它时，像真端口一样把这个位置按失败报、点名节点）
    void setSlotNg(const QString& strStation, const QString& strNode) { QMutexLocker l(&m_mutex); m_mapSlotNg.insert(strStation, strNode); }
    // 20261011 ZJH Q2a-T9 最近一次拍照收到的请求（看拍照阶段与要核的卡槽）
    QVector<quartz::align::PosRequest> lastRequests() { QMutexLocker l(&m_mutex); return m_vecLast; }
    // 20261013 ZJH Q10a-T3 这个位置工位的出帧时延（设了才给被戳时刻与帧时刻：同一拍里各位置同一刻被戳、帧时刻 = 被戳 + 时延；不设两样都是 0）
    void setLatencyUs(const QString& strStation, qint64 nUs) { QMutexLocker l(&m_mutex); m_mapLatencyUs.insert(strStation, nUs); }

    bool isReady(const QString&, const std::atomic<bool>&, QString*) override { return true; }
    bool setExposure(const quartz::align::PosExposure&, const std::atomic<bool>&, QString*) override { return true; }
    bool imageSize(const QString& strStation, int* pnW, int* pnH, const std::atomic<bool>&, QString* pErr) override {
        QMutexLocker l(&m_mutex);
        if (m_bSizeNeedsSnap && m_nSnaps == 0) {   // 20261012 ZJH Q8 评审 A-M3：还没拍过
            if (pErr) *pErr = QStringLiteral("场景端口：还没拍过，取不到图幅");
            return false;
        }
        const Bind b = m_map.value(strStation);
        if (pnW) *pnW = m_pScene->vecCam.at(static_cast<std::size_t>(b.nCam - 1)).nWidth;
        if (pnH) *pnH = m_pScene->vecCam.at(static_cast<std::size_t>(b.nCam - 1)).nHeight;
        return true;
    }
    bool hasProductTemplate(const QString&, const QString&, int, const std::atomic<bool>&, QString*) override { return true; }
    bool snapAndSearch(const QVector<quartz::align::PosRequest>& vecReq, QVector<quartz::align::PosResult>* pOut, const std::atomic<bool>& bStop,
                       int nTimeoutMs, QString* pErr) override {
        Q_UNUSED(nTimeoutMs);
        QMutexLocker l(&m_mutex);
        pOut->clear();
        m_vecLast = vecReq;   // 20261011 ZJH Q2a-T9 记下这一次的请求
        const quartz::align::Axis3 a = m_fnPose ? m_fnPose() : (m_pStage ? m_pStage->axis() : quartz::align::Axis3{});   // 20261010 ZJH 平台此刻的轴位（Q4-T5 虚拟位姿）
        const qint64 nTrigUs = quartz::foundation::nowUs();   // 20261013 ZJH Q10a-T3 这一拍的被戳时刻（各位置同一刻）
        bool bAll = true;
        for (const quartz::align::PosRequest& q : vecReq) {
            quartz::align::PosResult r;
            r.nPosition = q.nPosition;
            if (bStop.load()) { r.eSnap = quartz::align::PosSnapStatus::Aborted; bAll = false; pOut->push_back(r); continue; }
            if (m_bFailAll || !m_map.contains(q.strStation)) { r.eSnap = quartz::align::PosSnapStatus::Timeout; bAll = false; pOut->push_back(r); continue; }
            const Bind b = m_map.value(q.strStation);
            r.eSnap = quartz::align::PosSnapStatus::Ok;
            r.bOk = !m_mapLost.value(q.strStation);
            m_pScene->markPixel(b.nCam, b.nPoint, b.bTarget, a, &r.dX, &r.dY, &r.dAngleDeg);
            r.dScore = 0.95;
            if (m_mapLatencyUs.contains(q.strStation)) {   // 20261013 ZJH Q10a-T3 设了出帧时延：给被戳与帧时刻
                r.nTrigUs = nTrigUs;
                r.nFrameTsUs = nTrigUs + m_mapLatencyUs.value(q.strStation);
            }
            r.nImageWidth = m_pScene->vecCam.at(static_cast<std::size_t>(b.nCam - 1)).nWidth;
            r.nImageHeight = m_pScene->vecCam.at(static_cast<std::size_t>(b.nCam - 1)).nHeight;
            // 20261011 ZJH Q2a-T9 定位成了、要核的卡槽里有判 NG 的：同真端口，这个位置按失败报并点名
            const QString strNg = m_mapSlotNg.value(q.strStation);
            if (r.bOk && !strNg.isEmpty() && q.lstVerdictNodes.contains(strNg)) {
                r.bOk = false;
                r.strNgNode = strNg;
                r.strErr = QStringLiteral("卡槽「%1」判 NG").arg(strNg);
            }
            pOut->push_back(r);
        }
        // 20261013 ZJH Q10a-T6 设了出帧时延：等到最晚那一帧的时刻再回（同真端口：帧到齐才回；不然「整拍」比「出帧」还短）
        qint64 nLastFrameUs = 0;   // 20261013 ZJH 最晚的帧时刻（0 = 都没设时延）
        for (const quartz::align::PosResult& r : *pOut) nLastFrameUs = r.nFrameTsUs > nLastFrameUs ? r.nFrameTsUs : nLastFrameUs;
        while (nLastFrameUs > 0 && quartz::foundation::nowUs() < nLastFrameUs) QThread::usleep(200);
        ++m_nSnaps;
        if (!bAll && pErr) *pErr = QStringLiteral("场景端口：有位置没拍到");
        return bAll;
    }

private:
    struct Bind { int nCam = 1; int nPoint = 1; bool bTarget = true; };
    QMutex m_mutex;
    AsmVirtualScene* m_pScene;
    std::shared_ptr<quartz::assembly::AsmSimStage> m_pStage;
    QHash<QString, Bind> m_map;
    QHash<QString, bool> m_mapLost;
    QHash<QString, qint64> m_mapLatencyUs;   // 20261013 ZJH Q10a-T3 位置工位 → 出帧时延
    QHash<QString, QString> m_mapSlotNg;                 // 20261011 ZJH Q2a-T9 位置工位 → 判 NG 的卡槽节点
    QVector<quartz::align::PosRequest> m_vecLast;        // 20261011 ZJH Q2a-T9 最近一次的请求
    std::function<quartz::align::Axis3()> m_fnPose;      // 20261011 ZJH Q4-T5 虚拟位姿（空 = 仿真平台的轴位）
    bool m_bFailAll = false;
    int m_nSnaps = 0;
    bool m_bSizeNeedsSnap = false;                       // 20261012 ZJH Q8 评审 A-M3：没拍过就取不到图幅
};

// 20261011 ZJH Q4-T5 实轴 → 虚拟位姿（XYθ 原样；正解失败给 NaN，比对时必然不过、不会被当成对位成功）
inline quartz::align::Axis3 virtualPoseOf(const quartz::align::StageParam& stage, const quartz::align::AxisVec& axes) {
    quartz::align::Pose p;
    if (quartz::align::stageForward(stage, axes, &p) != quartz::align::AlignStatus::Ok) {
        const double dNan = std::nan("");
        return quartz::align::Axis3{dNan, dNan, dNan};
    }
    return quartz::align::Axis3{p.dX, p.dY, p.dDeg};
}

inline void AsmVirtualScene::residual(const quartz::align::Axis3& a, double* pMaxMm, double* pMaxDeg) const {
    double dMm = 0.0, dDeg = 0.0;   // 20261010 ZJH 各点里最大的
    for (std::size_t i = 0; i < vecTarget.size(); ++i) {
        const quartz::align::Vec2 d = objectWorld(static_cast<int>(i) + 1, a) - vecTarget.at(i);
        dMm = std::max(dMm, std::hypot(d.dX, d.dY));
        dDeg = std::max(dDeg, std::fabs(objectDeg(static_cast<int>(i) + 1, a) - vecTargetDeg.at(i)));
    }
    *pMaxMm = dMm;
    *pMaxDeg = dDeg;
}

// 20261012 ZJH Q9b-T4 自定义位置表的一行：位置名、相机名与场景相机号、用途、点号；拍到的是场景里哪个点的目标 / 对象 Mark；标定基准位
struct AsmRigPos {
    QString strName;                                                       // 位置名
    QString strCamera;                                                     // 相机名
    int nCam = 1;                                                          // 场景相机号（1 起）
    quartz::assembly::AsmRole eRole = quartz::assembly::AsmRole::Target;   // 用途
    int nPoint = 1;                                                        // 点号（标定点 0）
    int nScenePoint = 1;                                                   // 拍场景里第几个点的 Mark
    bool bTargetMark = true;                                               // 拍目标 Mark（false = 对象 Mark：跟平台走）
    bool bBase = false;                                                    // 设了标定基准位
    quartz::align::Axis3 base;                                             // 标定基准位
};

// 20261010 ZJH 工步夹具（Q1-9 起）：N 点、每点一台相机管「目标 + 对象」两个位置；仿真平台 + 场景端口 + 真标定；注册表 = 插件（要条件节点）+ 五个内置工具；
// 主干由生成器出。run(动作) 走一遍 FlowEngine（节点开始喂运行时、一轮结束交运行时成条），扮演装配工位线程上的一轮
// 20261012 ZJH Q9b-T4 另一个构造收自定义位置表（场景由调用方先摆好）
struct AsmStepRig {
    QTemporaryDir tmp;                                                     // 引擎变量与标定的临时根
    AsmVirtualScene scene;                                                 // 世界
    std::shared_ptr<quartz::assembly::AsmSimStage> pStage;                 // 仿真平台
    std::unique_ptr<AsmScenePort> pPort;                                   // 场景端口
    std::shared_ptr<quartz::assembly::AsmRuntimeDirectory> pDir = std::make_shared<quartz::assembly::AsmRuntimeDirectory>();
    quartz::vision::ToolRegistry registry;                                 // 注册表
    quartz::assembly::AssemblyDef def;                                     // 装配定义
    quartz::align::StageParam stage;                                       // 20261011 ZJH Q4-T5 物理平台（缺省 XYθ）
    std::shared_ptr<quartz::assembly::AsmRuntime> pRt;                     // 运行时
    quartz::vision::FlowInstance inst;                                     // 主干实例
    std::atomic_bool bStop{false};                                         // 本轮停止旗
    quint64 nSeq = 0;                                                      // 轮次号

    // 20261011 ZJH Q4-T5 平台此刻的虚拟位姿（XYθ：仿真平台轴位；UVW / θXY：实轴正解）
    quartz::align::Axis3 virtualPose() const {
        return stage.eKind == quartz::align::StageKind::Xyd ? pStage->axis() : virtualPoseOf(stage, pStage->axes());
    }

    // 20261011 ZJH Q4-T5 stage = 物理平台（UVW / θXY）：仿真平台存实轴、运行时的运动输出包一层平台换算、场景与端口按虚拟位姿（逻辑轴向 +1）
    explicit AsmStepRig(int nPoints, double dDx = 0.3, double dDy = -0.2, double dDeg = 0.8, bool bMotion = true,
                        const quartz::align::StageParam& stageIn = quartz::align::StageParam{}) : stage(stageIn) {
        scene.setupPoints(nPoints, dDx, dDy, dDeg);
        QVector<AsmRigPos> vecLayout;   // 20261012 ZJH Q9b-T4 缺省位置表：点 p 用相机 p，目标在前
        for (int p = 1; p <= nPoints; ++p) {
            for (bool bTarget : {true, false}) {
                AsmRigPos lp;
                lp.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
                lp.strCamera = QStringLiteral("相机%1").arg(p);
                lp.nCam = p;
                lp.eRole = bTarget ? quartz::assembly::AsmRole::Target : quartz::assembly::AsmRole::Object;
                lp.nPoint = p;
                lp.nScenePoint = p;
                lp.bTargetMark = bTarget;
                vecLayout.push_back(lp);
            }
        }
        init(vecLayout, bMotion);
    }

    // 20261012 ZJH Q9b-T4 自定义位置表：fnScene 先摆场景（相机、目标、对象），位置表按 vecLayout；标定点不补标定（按相机的生产用途补）
    // 20261013 ZJH Q9c-T3 fnDef 可空：位置表进定义之后、建运行时与主干之前改定义（开拾取段、换模板）
    AsmStepRig(const std::function<void(AsmVirtualScene&)>& fnScene, const QVector<AsmRigPos>& vecLayout, bool bMotion = true,
               const quartz::align::StageParam& stageIn = quartz::align::StageParam{},
               const std::function<void(quartz::assembly::AssemblyDef&)>& fnDef = {}) : stage(stageIn), fnDefHook(fnDef) {
        fnScene(scene);
        init(vecLayout, bMotion);
    }
    std::function<void(quartz::assembly::AssemblyDef&)> fnDefHook;   // 20261013 ZJH Q9c-T3 改定义的钩子（init 里用一次）

    // 20261012 ZJH Q9b-T4 两个构造的共同部分（原构造的后半段）
    void init(const QVector<AsmRigPos>& vecLayout, bool bMotion) {
        const bool bPhys = stage.eKind != quartz::align::StageKind::Xyd;   // 20261011 ZJH Q4-T5 物理平台
        if (bPhys) {
            scene.sign = quartz::align::AxisSign{1, 1, 1};   // 20261011 ZJH 逻辑轴向 +1：虚拟位姿就是平台坐标
            quartz::align::AxisVec start;                     // 20261011 ZJH 虚拟零位的实轴
            REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{}, &start) == quartz::align::AlignStatus::Ok);
            pStage = std::make_shared<quartz::assembly::AsmSimStage>(quartz::assembly::AsmSimDef(), start, stage.eKind);   // 20261014 ZJH Q11a-T1 记住构型
        } else {
            pStage = std::make_shared<quartz::assembly::AsmSimStage>(quartz::assembly::AsmSimDef());
        }
        pPort = std::make_unique<AsmScenePort>(&scene, pStage);
        if (bPhys) {
            const quartz::align::StageParam st = stage;
            const std::shared_ptr<quartz::assembly::AsmSimStage> pSim = pStage;
            pPort->setPoseFn([st, pSim] { return virtualPoseOf(st, pSim->axes()); });
        }
        def.stage = stage;                                                                   // 20261011 ZJH Q4-T5 物理平台进定义
        if (bPhys) def.platform.sign = quartz::align::AxisSign{1, 1, 1};                     // 20261011 ZJH 逻辑轴向 +1
        for (const AsmRigPos& lp : vecLayout) {   // 20261012 ZJH Q9b-T4 按位置表（缺省：点 p 用相机 p）
            quartz::assembly::AsmPosition pos;
            pos.strName = lp.strName;
            pos.strCamera = lp.strCamera;
            pos.eRole = lp.eRole;
            pos.nPoint = lp.nPoint;
            pos.strStation = QStringLiteral("装配1·") + pos.strName;
            pos.bCalibBase = lp.bBase;
            pos.axisCalibBase = lp.base;
            def.vecPositions.push_back(pos);
            pPort->bind(pos.strStation, lp.nCam, lp.nScenePoint, lp.bTargetMark);
        }
        if (fnDefHook) fnDefHook(def);   // 20261013 ZJH Q9c-T3 改定义（开拾取段、换模板）
        pRt = std::make_shared<quartz::assembly::AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
        QStringList lstWarn;
        pRt->open(&lstWarn);
        // 20261012 ZJH Q9b-T4 按相机号补真标定；标定点不单独存（它那台相机的生产用途那份由目标 / 对象位置补）
        for (const AsmRigPos& lp : vecLayout) {
            if (lp.eRole == quartz::assembly::AsmRole::Calib) continue;
            pRt->calib().setCalibFor(lp.strCamera, lp.eRole, scene.trueCalib(lp.nCam, quartz::align::Axis3{}));
        }
        pRt->setPositionPort(pPort.get());
        if (bMotion) {
            QString strMotionErr;   // 20261014 ZJH Q11a-T1 与组合根同一个装配口（原来这里抄了一遍 bPhys 规则）
            std::shared_ptr<quartz::assembly::IAsmMotion> pMotion = quartz::assembly::asmMotionOf(pStage, stage, &strMotionErr);
            REQUIRE_MESSAGE(pMotion != nullptr, strMotionErr.toStdString());
            pRt->setMotion(pMotion);
        }
        pDir->add(pRt);
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        REQUIRE_MESSAGE(quartz::assembly::registerAssemblyTools(registry, pDir, &strErr), strErr.toStdString());
        const quartz::vision::Flow trunkFlow = quartz::assembly::generateTrunk(def, nullptr);   // 20261011 ZJH 主干
        for (const quartz::vision::FlowNode& node : trunkFlow.nodes) pRt->setNodeParams(node.strName, node.params);   // 20261011 ZJH Q2a-T3 参数镜像（同装配器）
        REQUIRE_MESSAGE(quartz::vision::FlowEngine::instantiate(trunkFlow, registry, inst, &strErr), strErr.toStdString());
    }

    // 20261010 ZJH 改一个工步的参数（整套交给它：没给的键回缺省）；20261011 ZJH Q2a-T3 运行时的参数镜像一起换（同方案改参经装配器那条路）
    void setParams(const QString& strNode, const QVariantMap& map) {
        quartz::abi::ParamSet ps;
        for (auto it = map.cbegin(); it != map.cend(); ++it) ps.set(it.key(), it.value());
        QString strErr;
        REQUIRE_MESSAGE(quartz::vision::FlowEngine::applyParams(inst, strNode, ps, &strErr), strErr.toStdString());
        pRt->setNodeParams(strNode, ps);
    }

    // 20261010 ZJH 跑一轮动作；pTable 给了就把结果表交回。
    // bProductionHook = 假：不经运行器的「节点开始」钩子跑（模拟编辑区试跑 / 单跑那条路，评审 C1）
    quartz::vision::RunReport run(quartz::assembly::AsmAction eAction, quartz::abi::ResultTable* pTable = nullptr, bool bProductionHook = true) {
        setParams(quartz::assembly::trunk::kAction, {{QStringLiteral("action"), static_cast<int>(eAction)}, {QStringLiteral("source"), 1}});
        quartz::abi::ResultTable local;
        quartz::abi::ResultTable& t = pTable ? *pTable : local;
        quartz::abi::RunContext rc;
        rc.pTable = &t;
        rc.pStop = &bStop;
        rc.strStation = QStringLiteral("装配1");
        rc.nRunSeq = ++nSeq;
        auto pRtCopy = pRt;
        const quint64 nThis = rc.nRunSeq;
        std::function<void(const QString&)> fnStart;   // 20261010 ZJH 节点开始钩子（生产运行器挂的那一个）
        if (bProductionHook) fnStart = [pRtCopy, nThis](const QString& strNode) { pRtCopy->noteNodeStart(nThis, strNode); };
        const quartz::vision::RunReport rep = quartz::vision::FlowEngine::run(inst, rc, QString(), QString(), fnStart);
        quartz::vision::RunRecord rec;
        rec.strStation = rc.strStation;
        rec.nRunSeq = nThis;
        rec.bHasFrame = true;
        rec.report = rep;
        rec.bOk = rep.bOk;
        pRt->finishRun(rec);
        return rep;
    }
};

// 20261010 ZJH 报告里某个节点
inline const quartz::vision::NodeReport* asmNodeOf(const quartz::vision::RunReport& rep, const QString& strNode) {
    for (const quartz::vision::NodeReport& nr : rep.nodes) {
        if (nr.strName == strNode) return &nr;
    }
    return nullptr;
}

}   // namespace quartz::test
