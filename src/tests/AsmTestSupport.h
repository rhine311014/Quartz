#pragma once
// 20261010 ZJH Q1 装配用例的共用夹具（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md）。
// 这一份先放「内存字读写」：装配的 PLC 运动输出与 PLC 命令字触发都只认 align::IBvWordIo，
// 用例用一块内存扮 PLC 的寄存器，写钩子扮 PLC 程序（收到请求就走、到了置到位……），不必起 TCP
#include "AlignAngle.h"       // align::rotateDeg：世界模型里的旋转
#include "AlignTypes.h"       // align::Vec2 / Axis3 / CalibInfo / AxisSign
#include "IBvWordIo.h"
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
    QList<QPair<int, QVector<quint16>>> writeLog() { QMutexLocker lock(&m_mutex); return m_lstWriteLog; }
    void clearWriteLog() { QMutexLocker lock(&m_mutex); m_lstWriteLog.clear(); }
    int reads() { QMutexLocker lock(&m_mutex); return m_nReads; }

private:
    QMutex                              m_mutex;            // 20261010 ZJH 保护下面全部
    QVector<quint16>                    m_vec;              // 20261010 ZJH 寄存器
    WriteHook                           m_hook;             // 20261010 ZJH 写钩子
    bool                                m_bFailRead = false;
    bool                                m_bFailWrite = false;
    QList<QPair<int, QVector<quint16>>> m_lstWriteLog;      // 20261010 ZJH 写序（验「结果字在状态字之前写」）
    int                                 m_nReads = 0;
    int                                 m_nWrites = 0;
};

// 20261010 ZJH 像素级虚拟场景（Q1-8 / Q1-9 / Q1-10）：XYD 平台 + 固定相机。
// 目标 Mark 固定在世界里；对象 Mark 随平台走：objectWorld(p, a) = rotCenter(a) + R(sD·aD)(obj0[p] − rc0)，rotCenter(a) = rc0 + (sX·aX, sY·aY)。
// 对好时对象 Mark 与目标 Mark 重合（套环式 Mark：目标是环、对象是环心的点），产品偏差 P = T − O → 0。
// 相机：世界 → 像素 = 中心 + R(−rot)(w − c)/scale；真标定 H = scale·R(rot)、B = c − rotCenter(q)、m = 图心、Q = q、φ = rot
struct AsmSimCamera {
    quartz::align::Vec2 vCenterWorld;   // 视野中心（世界，mm）
    double dScale = 0.01;               // 像素当量（mm / px）
    double dRotDeg = 0.0;               // 相机相对世界的转角（度）
    int nWidth = 2448;                  // 图宽
    int nHeight = 2048;                 // 图高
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
    quartz::align::Vec2 worldToPixel(int nCam, const quartz::align::Vec2& w) const {
        const AsmSimCamera& c = vecCam.at(static_cast<std::size_t>(nCam - 1));
        const quartz::align::Vec2 d = quartz::align::rotateDeg(w - c.vCenterWorld, -c.dRotDeg);
        return quartz::align::Vec2{c.nWidth / 2.0 + d.dX / c.dScale, c.nHeight / 2.0 + d.dY / c.dScale};
    }
    // 20261010 ZJH 相机 k 在标定轴位 q 时的真标定
    quartz::align::CalibInfo trueCalib(int nCam, const quartz::align::Axis3& q) const {
        const AsmSimCamera& c = vecCam.at(static_cast<std::size_t>(nCam - 1));
        const double r = c.dRotDeg * 3.14159265358979323846 / 180.0;
        quartz::align::CalibInfo info;
        info.h.arrH = {c.dScale * std::cos(r), -c.dScale * std::sin(r), 0.0, c.dScale * std::sin(r), c.dScale * std::cos(r), 0.0, 0.0, 0.0, 1.0};
        info.vBenchImage = quartz::align::Vec2{c.nWidth / 2.0, c.nHeight / 2.0};
        info.vBenchPlatform = c.vCenterWorld - rotCenter(q);
        info.axisBench = q;
        info.dImageToPlatformDeg = c.dRotDeg;
        info.bValid = true;
        return info;
    }
    // 20261010 ZJH 点 p 在相机 nCam 里的像素与角度（目标 / 对象），带噪声
    void markPixel(int nCam, int nPoint, bool bTarget, const quartz::align::Axis3& a, double* pX, double* pY, double* pDeg) {
        const quartz::align::Vec2 w = bTarget ? vecTarget.at(static_cast<std::size_t>(nPoint - 1)) : objectWorld(nPoint, a);
        quartz::align::Vec2 px = worldToPixel(nCam, w);
        if (dNoisePx > 0.0) {
            std::normal_distribution<double> nd(0.0, dNoisePx);
            px.dX += nd(rng);
            px.dY += nd(rng);
        }
        *pX = px.dX;
        *pY = px.dY;
        const double dWorldDeg = bTarget ? vecTargetDeg.at(static_cast<std::size_t>(nPoint - 1)) : objectDeg(nPoint, a);
        *pDeg = dWorldDeg - vecCam.at(static_cast<std::size_t>(nCam - 1)).dRotDeg;   // 20261010 ZJH 图里的角度 = 世界角 − 相机转角
    }
    // 20261010 ZJH 对象与目标的最大残差（mm）与角差（度）
    void residual(const quartz::align::Axis3& a, double* pMaxMm, double* pMaxDeg) const {
        double dMm = 0.0, dDeg = 0.0;
        for (std::size_t i = 0; i < vecTarget.size(); ++i) {
            const quartz::align::Vec2 d = objectWorld(static_cast<int>(i) + 1, a) - vecTarget.at(i);
            dMm = std::max(dMm, std::hypot(d.dX, d.dY));
            dDeg = std::max(dDeg, std::fabs(objectDeg(static_cast<int>(i) + 1, a) - vecTargetDeg.at(i)));
        }
        *pMaxMm = dMm;
        *pMaxDeg = dDeg;
    }
};

}   // namespace quartz::test
