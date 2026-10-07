#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-4（C 阶段 L3）：对位引擎闭环用例的虚拟世界——虚拟 XYD 平台 + 固定相机 + 脚本 PLC。
//
// 几何（02 §2.2 的约定，平台坐标 = 世界坐标的平移，X 右、Y 下、D 顺时针为正，单位 mm / 度）：
//   · 旋转中心随 XY 轴走：C(a) = C0 + (s_x·a_x, s_y·a_y)；产品绕它转 s_d·a_d 度（标准旋转阵，Y 向下时正角 = 顺时针）；
//   · 对象 Mark i 在轴位 a 时的世界坐标 W_i(a) = C(a) + R(s_d·a_d)·(W_i(0) − C0)；目标 Mark 固定在世界里（目标不随平台移动）；
//   · 相机 k 固定：像素 u = u_c + M_k⁻¹(W − W_c)，M_k = scale·R(rot_k)。真值 H = M_k（像素偏移 → 平台偏移），
//     标定基准 Q 下的真值 m = 像素(W_k(Q))、B = W_k(Q) − C(Q)——与引擎的主公式 P = B − s⊙(a−Q) + H(u−m) 严格一致。
// 位置端口的计算函数按请求的节点名出像点：目标节点 "T" 看目标 Mark、对象 "O" / 标定 "C" 看对象 Mark（同一颗），加 σ 像素的高斯噪声。
// 20261006 ZJH P2-3：虚拟对象节点 "V" 看虚拟对象 Mark（vecVirtual0，与对象 Mark 同在产品上、随平台一起动）。
// 脚本 PLC（BvMemoryIo 写后钩子，跑在引擎线程上、LockedBvIo 的锁里）：看到 B+50 写 1 且 B+52 是 MMVA 码 3 → 读 B+64 载荷 → 平台按增益走过去 →
//   当前轴位写 B+14 → 指令块写 [1, 3, 回码]（到位）。可设成不回（超时）、回失败码、只走一部分（gain < 1）。
//   20261006 ZJH P2-2c bSingleWord：改按单字地址表——看 B+20 写 1 且 B+21 是 10 → 读 B+26 载荷 → 轴位写 B+6 → 块写 16 位 [1, 10, 回码（缺省 1）]。
// 锁序：端口锁 → 本类锁、PLC 锁 → 本类锁，本类从不反向拿锁，用例线程只拿本类锁。
// ============================================================================
#include "AlignEngineTestSupport.h"
#include "AlignTypes.h"
#include <QString>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <random>
#include <set>
#include <vector>

namespace quartz::test {

class VirtualXydPlatform {
public:
    // 20261005 ZJH 一台固定相机
    struct Camera {
        quartz::align::Vec2 vCenterWorld;   // 20261005 ZJH 图像中心看到的世界点（mm）
        double dScale = 0.01;               // 20261005 ZJH 像素当量（mm/px）
        double dRotDeg = 0.0;               // 20261005 ZJH 相机相对平台的转角（度）
        int nWidth = 2448;                  // 20261005 ZJH 图像宽
        int nHeight = 2048;                 // 20261005 ZJH 图像高
    };

    // ---------------- 配置（起引擎之前设好；之后只经锁里的接口改）----------------
    int nBase = AlignEngineRig::kB;                              // 20261005 ZJH PLC 基址
    double dUnit = 1000.0;                                       // 20261005 ZJH 整数化倍率（rig 缺省指数 3/3/3）
    quartz::align::AxisSign sign{1, -1, -1};                     // 20261005 ZJH 轴方向 s（BV XYD 出厂缺省）
    quartz::align::Vec2 vRotCenter0{0.0, 0.0};                   // 20261005 ZJH 轴位 0 时的旋转中心（世界）
    std::vector<quartz::align::Vec2> vecObject0;                 // 20261005 ZJH 轴位 0 时的对象 Mark（世界）
    std::vector<quartz::align::Vec2> vecTarget;                  // 20261005 ZJH 目标 Mark（世界，固定）
    std::vector<quartz::align::Vec2> vecVirtual0;                // 20261006 ZJH P2-3 轴位 0 时的虚拟对象 Mark（世界；产品上的另一组特征，随平台动）
    std::vector<Camera> vecCam;                                  // 20261005 ZJH 位置 k 的相机
    double dNoisePx = 0.0;                                       // 20261005 ZJH 像点噪声 σ（px）
    bool bRelativePayload = false;                               // 20261005 ZJH MMVA 载荷按增量解（标定相对量模式）
    bool bSingleWord = false;                                    // 20261006 ZJH P2-2c 脚本 PLC 按单字地址表（RegiterType=0）收发；起引擎前设，与台架的 eRegMode 一致
    // 20261005 ZJH 辅助点（2v2 方式 7/8 的重构用）：开了以后每颗 Mark 的 aux0 / aux1 = 主点像素 + 下面的像素偏移；关着全 0
    bool bWithAux = false;
    quartz::align::Vec2 vObjAux0Px, vObjAux1Px;                  // 20261005 ZJH 对象 aux0 / aux1 相对主点（px）
    quartz::align::Vec2 vTarAux0Px, vTarAux1Px;                  // 20261005 ZJH 目标 aux0 / aux1 相对主点（px）
    // 20261006 ZJH P2-2a：aux2（4v4 方式 8–11 权重解取圆相机的 aux2 当圆心）相对主点（px），缺省 0 = 圆心就在主点上
    quartz::align::Vec2 vObjAux2Px, vTarAux2Px;

    // 20261005 ZJH 缺省布景：N=2 不分离，两颗对象 Mark 相距 100 mm，两台相机分别看两颗目标 Mark
    // 参数: dDx/dDy/dDeg - 对象相对目标的初始错位（产品绕中点转 dDeg 再平移）；dNoise - 像点噪声 σ；uSeed - 噪声种子
    void setupDefault(double dDx, double dDy, double dDeg, double dNoise, unsigned uSeed = 20261005u) {
        vecTarget = {quartz::align::Vec2{-50.0, 0.0}, quartz::align::Vec2{50.0, 0.0}};   // 20261005 ZJH 目标 Mark
        vecObject0.clear();
        // 20261005 ZJH 对象 = 目标绕中点 (0,0) 转 dDeg 再平移 (dDx, dDy)
        for (const quartz::align::Vec2& t : vecTarget) {
            vecObject0.push_back(rotate(t, dDeg) + quartz::align::Vec2{dDx, dDy});
        }
        vRotCenter0 = quartz::align::Vec2{3.0, -4.0};   // 20261005 ZJH 旋转中心不在产品中点（更像现场）
        Camera c0;                                       // 20261005 ZJH 相机 0
        c0.vCenterWorld = vecTarget[0];
        c0.dRotDeg = 0.5;
        Camera c1;                                       // 20261005 ZJH 相机 1
        c1.vCenterWorld = vecTarget[1];
        c1.dRotDeg = -0.7;
        c1.dScale = 0.0105;
        vecCam = {c0, c1};
        dNoisePx = dNoise;
        m_rng.seed(uSeed);
    }

    // ---------------- 几何 ----------------
    static quartz::align::Vec2 rotate(const quartz::align::Vec2& p, double dDeg) {
        const double r = dDeg * 3.14159265358979323846 / 180.0;   // 20261005 ZJH 弧度
        return quartz::align::Vec2{std::cos(r) * p.dX - std::sin(r) * p.dY, std::sin(r) * p.dX + std::cos(r) * p.dY};
    }
    // 20261005 ZJH 轴位 a 时的旋转中心
    quartz::align::Vec2 rotCenter(const quartz::align::Axis3& a) const {
        return vRotCenter0 + quartz::align::Vec2{sign.nX * a.dX, sign.nY * a.dY};
    }
    // 20261005 ZJH 对象 Mark i 在轴位 a 时的世界坐标
    quartz::align::Vec2 objectWorld(int i, const quartz::align::Axis3& a) const {
        return rotCenter(a) + rotate(vecObject0[static_cast<std::size_t>(i)] - vRotCenter0, sign.nD * a.dD);
    }
    // 20261006 ZJH P2-3 虚拟对象 Mark i 在轴位 a 时的世界坐标（与对象 Mark 同一刚体）
    quartz::align::Vec2 virtualWorld(int i, const quartz::align::Axis3& a) const {
        return rotCenter(a) + rotate(vecVirtual0[static_cast<std::size_t>(i)] - vRotCenter0, sign.nD * a.dD);
    }
    // 20261005 ZJH 相机 k 下世界点的像素（不加噪声）
    quartz::align::Vec2 worldToPixel(int k, const quartz::align::Vec2& w) const {
        const Camera& c = vecCam[static_cast<std::size_t>(k)];
        const quartz::align::Vec2 d = rotate(w - c.vCenterWorld, -c.dRotDeg) * (1.0 / c.dScale);
        return quartz::align::Vec2{c.nWidth / 2.0 + d.dX, c.nHeight / 2.0 + d.dY};
    }
    // 20261005 ZJH 真值 H（像素偏移 → 平台偏移）= scale·R(rot)
    quartz::align::Homography trueH(int k) const {
        const Camera& c = vecCam[static_cast<std::size_t>(k)];
        const double r = c.dRotDeg * 3.14159265358979323846 / 180.0;
        quartz::align::Homography h;
        h.arrH = {c.dScale * std::cos(r), -c.dScale * std::sin(r), 0.0, c.dScale * std::sin(r), c.dScale * std::cos(r), 0.0, 0.0, 0.0, 1.0};
        return h;
    }
    // 20261005 ZJH 位置 k 在标定基准 Q 下的真值标定（不经 FCLB，直接给引擎用：结果精确）
    quartz::align::CalibInfo trueCalib(int k, const quartz::align::Axis3& q) const {
        quartz::align::CalibInfo info;
        info.h = trueH(k);
        info.vBenchImage = worldToPixel(k, objectWorld(k, q));
        info.vBenchPlatform = objectWorld(k, q) - rotCenter(q);
        info.axisBench = q;
        info.bValid = true;
        return info;
    }

    // ---------------- 端口计算函数（引擎线程，端口锁里）----------------
    quartz::align::PosResult compute(const quartz::align::PosRequest& req) {
        std::lock_guard<std::mutex> l(m_mutex);
        quartz::align::PosResult r;
        r.nPosition = req.nPosition;
        r.eSnap = quartz::align::PosSnapStatus::Ok;
        const int k = req.nPosition;
        const Camera& c = vecCam[static_cast<std::size_t>(k)];
        r.nImageWidth = c.nWidth;
        r.nImageHeight = c.nHeight;
        r.nCandidate = req.nCandStart;
        const bool bTarget = (req.strMarkNode == QStringLiteral("T"));
        // 20261005 ZJH Mark 丢失注入（对象 / 标定节点）
        if (!bTarget && m_setLost.count(k) != 0) {
            r.bOk = false;
            countSnapLocked(k);
            return r;
        }
        const bool bVirtual = (req.strMarkNode == QStringLiteral("V"));   // 20261006 ZJH P2-3 虚拟对象节点
        const quartz::align::Vec2 w = bTarget ? vecTarget[static_cast<std::size_t>(k)] : (bVirtual ? virtualWorld(k, m_axes) : objectWorld(k, m_axes));
        quartz::align::Vec2 px = worldToPixel(k, w);
        // 20261005 ZJH 高斯噪声
        if (dNoisePx > 0.0) {
            std::normal_distribution<double> nd(0.0, dNoisePx);
            px.dX += nd(m_rng);
            px.dY += nd(m_rng);
        }
        r.bOk = true;
        r.dX = px.dX;
        r.dY = px.dY;
        // 20261005 ZJH 辅助点（与主点同一份噪声）
        if (bWithAux) {
            const quartz::align::Vec2 a0 = px + (bTarget ? vTarAux0Px : vObjAux0Px);
            const quartz::align::Vec2 a1 = px + (bTarget ? vTarAux1Px : vObjAux1Px);
            r.arrAux[0] = quartz::align::PosAux{a0.dX, a0.dY, 0.0};
            r.arrAux[1] = quartz::align::PosAux{a1.dX, a1.dY, 0.0};
            const quartz::align::Vec2 a2 = px + (bTarget ? vTarAux2Px : vObjAux2Px);   // 20261006 ZJH P2-2a 圆心
            r.arrAux[2] = quartz::align::PosAux{a2.dX, a2.dY, 0.0};
        }
        r.dAngleDeg = (bTarget ? 0.0 : sign.nD * m_axes.dD) - c.dRotDeg;
        r.dScore = 0.95;
        // 20261005 ZJH 计数：只数对象 / 标定节点（目标拍照不算闭环里的「拍」）
        if (!bTarget) countSnapLocked(k);
        return r;
    }

    // ---------------- 脚本 PLC（引擎线程，PLC 锁里）----------------
    void onPlcWrite(BvMemoryIo& m, int nAddr, const QVector<quint16>& vecWords) {
        // 20261006 ZJH P2-2c 单字模式（05 §3.2 / §7.4）：视觉触发 B+20 写 1 个字 1、回显码 B+21 是 MMVA 单字码 10、载荷 B+26 起 3 个 32 位值
        //（合帧时一帧 B+20 起 [1, 10, 0×4, XL, XH, YL, YH, DL, DH]，写落地后同样从 B+21 / B+26 读得到）
        if (bSingleWord) {
            // 20261006 ZJH 只关心视觉触发 B+20 写 1
            if (nAddr != nBase + 20 || vecWords.isEmpty() || vecWords[0] != 1) {
                return;
            }
            // 20261006 ZJH B+21 不是 MMVA 单字码 10：普通回复
            if (m.peekWords(nBase + 21, 1)[0] != 10) {
                return;
            }
        } else if (nAddr != nBase + 50 || vecWords.size() < 2 || vecWords[0] != 1 || vecWords[1] != 0) {
            // 20261005 ZJH 只关心视觉触发 B+50 写 1
            return;
        } else if (m.peekDwords(nBase + 52, 1)[0] != 3) {
            // 20261005 ZJH B+52 不是 MMVA 码：普通回复
            return;
        }
        const std::vector<std::int32_t> p = m.peekDwords(nBase + (bSingleWord ? 26 : 64), 3);   // 20261005 ZJH 载荷 X、Y、D（XYD 顺序）；20261006 ZJH 单字 B+26
        std::lock_guard<std::mutex> l(m_mutex);
        const quartz::align::Axis3 cmd{p[0] / dUnit, p[1] / dUnit, p[2] / dUnit};
        m_vecPayloads.push_back(cmd);
        ++m_nMmva;
        // 20261005 ZJH 不回：模拟 PLC 走不动（超时 / 急停用例）
        if (!m_bAnswer) {
            return;
        }
        // 20261005 ZJH 走过去：绝对载荷 = 目标；增量载荷 = 当前 + 增量；gain < 1 时只走一部分
        const quartz::align::Axis3 target = bRelativePayload ? quartz::align::Axis3{m_axes.dX + cmd.dX, m_axes.dY + cmd.dY, m_axes.dD + cmd.dD} : cmd;
        m_axes = quartz::align::Axis3{m_axes.dX + m_dGain * (target.dX - m_axes.dX), m_axes.dY + m_dGain * (target.dY - m_axes.dY),
                                      m_axes.dD + m_dGain * (target.dD - m_axes.dD)};
        pokeAxesLocked(m);
        // 20261006 ZJH P2-2c 单字：PLC 自己的块是 16 位的 [触发, 10, 回码]，回码缺省 1（单字成功码，05 §7.3）
        if (bSingleWord) {
            const int nReply = m_bReplyCodeSet ? m_nReplyCode : 1;                                        // 20261006 ZJH 回码
            m.pokeWords(nBase, {1, 10, static_cast<quint16>(nReply & 0xFFFF)});                          // 20261006 ZJH 到位
            return;
        }
        m.pokeDwords(nBase, {1, 3, m_nReplyCode});   // 20261005 ZJH 到位：[触发, MMVA 码, 回码]
    }

    // ---------------- 用例线程的观测与注入（本类锁）----------------
    void setAxes(const quartz::align::Axis3& a) { std::lock_guard<std::mutex> l(m_mutex); m_axes = a; }
    quartz::align::Axis3 axes() { std::lock_guard<std::mutex> l(m_mutex); return m_axes; }
    void setGain(double d) { std::lock_guard<std::mutex> l(m_mutex); m_dGain = d; }
    void setAnswer(bool b) { std::lock_guard<std::mutex> l(m_mutex); m_bAnswer = b; }
    void setReplyCode(int n) { std::lock_guard<std::mutex> l(m_mutex); m_nReplyCode = n; m_bReplyCodeSet = true; }   // 20261006 ZJH P2-2c 记下「显式设过」
    void setLost(int k, bool b) { std::lock_guard<std::mutex> l(m_mutex); if (b) m_setLost.insert(k); else m_setLost.erase(k); }
    int mmvaCount() { std::lock_guard<std::mutex> l(m_mutex); return m_nMmva; }
    int snapCount() { std::lock_guard<std::mutex> l(m_mutex); return m_nSnaps; }        // 20261005 ZJH 对象 / 标定节点被拍的总次数（按位置计）
    int rounds() { std::lock_guard<std::mutex> l(m_mutex); return m_nRounds; }          // 20261005 ZJH 位置 0 的对象被拍的次数 = 闭环「拍」的轮数
    std::vector<quartz::align::Axis3> payloads() { std::lock_guard<std::mutex> l(m_mutex); return m_vecPayloads; }
    void clearCounters() { std::lock_guard<std::mutex> l(m_mutex); m_nMmva = 0; m_nSnaps = 0; m_nRounds = 0; m_vecPayloads.clear(); }
    // 20261005 ZJH 用例线程按 O（相对轴增量）走平台（FACO 的「PLC 自己走」），并写 B+14
    void moveRelative(LockedBvIo& io, const quartz::align::Axis3& d) {
        io.with([&](BvMemoryIo& m) {
            std::lock_guard<std::mutex> l(m_mutex);
            m_axes = quartz::align::Axis3{m_axes.dX + d.dX, m_axes.dY + d.dY, m_axes.dD + d.dD};
            pokeAxesLocked(m);
            return 0;
        });
    }
    // 20261005 ZJH 当前轴位写 B+14（起引擎前用）
    void publishAxes(LockedBvIo& io) {
        io.with([&](BvMemoryIo& m) {
            std::lock_guard<std::mutex> l(m_mutex);
            pokeAxesLocked(m);
            return 0;
        });
    }
    // 20261005 ZJH 挂脚本 PLC
    void attach(LockedBvIo& io, FakePositionPort& port) {
        io.with([this](BvMemoryIo& m) {
            m.setWriteHook([this](BvMemoryIo& mm, int nAddr, const QVector<quint16>& w) { onPlcWrite(mm, nAddr, w); });
            return 0;
        });
        port.setComputeFn([this](const quartz::align::PosRequest& req) { return compute(req); });
    }
    // 20261005 ZJH 真值残差（N=2）：目标位姿 − 对象位姿（中点平移、连线角差，度）
    quartz::align::Pose trueResidual() {
        std::lock_guard<std::mutex> l(m_mutex);
        const quartz::align::Vec2 o0 = objectWorld(0, m_axes);
        const quartz::align::Vec2 o1 = objectWorld(1, m_axes);
        const quartz::align::Vec2 t0 = vecTarget[0];
        const quartz::align::Vec2 t1 = vecTarget[1];
        const quartz::align::Vec2 oc = (o0 + o1) * 0.5;
        const quartz::align::Vec2 tc = (t0 + t1) * 0.5;
        const double aO = std::atan2(o1.dY - o0.dY, o1.dX - o0.dX) * 180.0 / 3.14159265358979323846;
        const double aT = std::atan2(t1.dY - t0.dY, t1.dX - t0.dX) * 180.0 / 3.14159265358979323846;
        double d = aT - aO;
        while (d >= 180.0) d -= 360.0;
        while (d < -180.0) d += 360.0;
        return quartz::align::Pose{tc.dX - oc.dX, tc.dY - oc.dY, d};
    }

private:
    // 20261005 ZJH 记一次对象 / 标定节点被拍（锁里调）
    void countSnapLocked(int k) {
        ++m_nSnaps;
        if (k == 0) ++m_nRounds;
    }
    // 20261006 ZJH P2-2c 当前轴位：双字 B+14、单字 B+6（都是 3 个 32 位值；合帧时就是指令块尾）
    void pokeAxesLocked(BvMemoryIo& m) {
        m.pokeDwords(nBase + (bSingleWord ? 6 : 14), {static_cast<std::int32_t>(std::llround(m_axes.dX * dUnit)), static_cast<std::int32_t>(std::llround(m_axes.dY * dUnit)),
                                  static_cast<std::int32_t>(std::llround(m_axes.dD * dUnit))});
    }

    std::mutex m_mutex;                                      // 20261005 ZJH 平台状态锁
    quartz::align::Axis3 m_axes;                             // 20261005 ZJH 当前轴位（PLC 读数）
    double m_dGain = 1.0;                                    // 20261005 ZJH 走位增益
    bool m_bAnswer = true;                                   // 20261005 ZJH 收到 MMVA 是否回到位
    int m_nReplyCode = 0;                                    // 20261005 ZJH 到位块里的回码（0 = 成功）
    bool m_bReplyCodeSet = false;                            // 20261006 ZJH P2-2c 用例显式设过回码（没设时单字按 1 = 单字成功码）
    std::set<int> m_setLost;                                 // 20261005 ZJH 找不到对象 Mark 的位置
    int m_nMmva = 0;                                         // 20261005 ZJH 收到的 MMVA 数
    int m_nSnaps = 0;                                        // 20261005 ZJH 对象 / 标定节点被拍的次数（按位置计）
    int m_nRounds = 0;                                       // 20261005 ZJH 位置 0 的对象 / 标定节点被拍的次数
    std::vector<quartz::align::Axis3> m_vecPayloads;         // 20261005 ZJH MMVA 载荷（物理单位）
    std::mt19937 m_rng{20261005u};                           // 20261005 ZJH 噪声（固定种子，结果确定）
};

}  // namespace quartz::test
