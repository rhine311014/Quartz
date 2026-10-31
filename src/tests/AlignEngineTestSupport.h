#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：对位引擎用例的夹具——线程安全的内存 PLC、假位置端口、引擎装配台。
//
// · LockedBvIo：把单线程的 BvMemoryIo 包一把锁。引擎线程经 IBvWordIo 读写，用例线程经 with() 戳寄存器 / 看操作日志；
//   脚本 PLC 的钩子在引擎线程上、锁里执行，钩子只能用传进来的 BvMemoryIo&（不能再调 with，会自锁）。
// · FakePositionPort：按位置工位配好「每个候补模板找没找到、坐标多少」，snapAndSearch 按请求的候补区间与启用表
//   逐个试（模板 0 恒参与、首个成功即停，同 BV 线程层），失败带回末模板的辅助点；也可以装一个计算函数（虚拟平台，C 阶段 L3 用）。
//   记录每次调用（请求、上限、时刻）、每次切曝光，可注入：采图结局、接下来 n 次全部找不到、阻塞到停止。
// · AlignEngineRig：临时目录里的运行数据 + 一个 BV 工位的结构配置（缺省双字分体、B=100、指数 3/3/3、N=2 不分离）+ 引擎；
//   runCommand 模拟 PLC：清视觉触发 → 写指令块 → 等引擎处理完（指令计数涨）→ 读回结果区。
//   20261006 ZJH P2-2c：ws.comm.eRegMode 置成单字时按单字地址表收发（05 §3.2），见 runCommand 的注释。
// ============================================================================
#include "AlignDataStore.h"
#include "AlignEngine.h"
#include "BvMemoryIo.h"
#include "Clock.h"
#include "IPositionPort.h"
#include <QElapsedTimer>
#include <QHash>
#include <QSet>           // 20261006 ZJH P1-7 没有模板的「工位|节点|品种」
#include <QTemporaryDir>
#include <QThread>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace quartz::test {

// ----------------------------------------------------------------------------
// 20261005 ZJH 线程安全的内存 PLC
// ----------------------------------------------------------------------------
class LockedBvIo final : public quartz::align::IBvWordIo {
public:
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError, QString* pMsg) override {
        std::lock_guard<std::mutex> lock(m_mutex);                        // 20261005 ZJH 与用例线程互斥
        return m_io.readWords(nAddr, nCount, pOut, pError, pMsg);        // 20261005 ZJH 转给内存版
    }
    bool writeWords(int nAddr, const QVector<quint16>& vecWords, quartz::align::BvIoError* pError, QString* pMsg) override {
        std::lock_guard<std::mutex> lock(m_mutex);                        // 20261005 ZJH 与用例线程互斥
        return m_io.writeWords(nAddr, vecWords, pError, pMsg);           // 20261005 ZJH 转给内存版
    }
    bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError, QString* pMsg) override {
        std::lock_guard<std::mutex> lock(m_mutex);                        // 20261005 ZJH 与用例线程互斥
        return m_io.readWordsOpenLinkOnReject(nAddr, nCount, pOut, pError, pMsg);   // 20261005 ZJH 转给内存版
    }
    void reopenIfFaulted() override {
        std::lock_guard<std::mutex> lock(m_mutex);   // 20261005 ZJH 与用例线程互斥
        m_io.reopenIfFaulted();                      // 20261005 ZJH 内存版只计数
    }
    // 20261005 ZJH 用例线程在锁里操作内存 PLC（戳寄存器、看日志、挂钩子、注故障）
    template <class Fn>
    auto with(Fn fn) {
        std::lock_guard<std::mutex> lock(m_mutex);   // 20261005 ZJH 加锁
        return fn(m_io);                             // 20261005 ZJH 执行
    }

private:
    BvMemoryIo m_io;      // 20261005 ZJH 寄存器与操作日志
    std::mutex m_mutex;   // 20261005 ZJH 锁
};

// ----------------------------------------------------------------------------
// 20261005 ZJH 假位置端口
// ----------------------------------------------------------------------------
class FakePositionPort final : public quartz::align::IPositionPort {
public:
    // 20261005 ZJH 一个候补模板在这个位置上的定位结果
    struct Mark {
        bool bFound = true;                                      // 20261005 ZJH 找到没有
        double dX = 100.0;                                       // 20261005 ZJH 主点 x
        double dY = 200.0;                                       // 20261005 ZJH 主点 y
        double dAngle = 0.0;                                     // 20261005 ZJH 角度
        std::array<quartz::align::PosAux, 4> arrAux{};           // 20261005 ZJH 辅助点
    };
    // 20261005 ZJH 一个位置工位的设定
    struct Station {
        std::array<Mark, quartz::align::kPosCandidateSlots> arrCand{};   // 20261005 ZJH 每个候补模板的结果（缺省全找到）
        int nWidth = 2448;                                       // 20261005 ZJH 图像宽
        int nHeight = 2048;                                      // 20261005 ZJH 图像高
        quartz::align::PosSnapStatus eSnap = quartz::align::PosSnapStatus::Ok;   // 20261005 ZJH 采图结局
        bool bReady = true;                                      // 20261005 ZJH isReady
        bool bExposureOk = true;                                 // 20261005 ZJH setExposure 成不成
    };
    // 20261005 ZJH 一次 snapAndSearch 的记录
    struct Call {
        QVector<quartz::align::PosRequest> vecReq;               // 20261005 ZJH 请求
        int nTimeoutMs = 0;                                      // 20261005 ZJH 上限
        qint64 nTsUs = 0;                                        // 20261005 ZJH 进来的时刻
    };
    using ComputeFn = std::function<quartz::align::PosResult(const quartz::align::PosRequest&)>;   // 20261005 ZJH 虚拟平台：按请求算结果

    void setStation(const QString& strStation, const Station& st) { std::lock_guard<std::mutex> l(m_mutex); m_mapStations[strStation] = st; }
    Station station(const QString& strStation) { std::lock_guard<std::mutex> l(m_mutex); return m_mapStations.value(strStation); }
    void setFailSearches(int n) { std::lock_guard<std::mutex> l(m_mutex); m_nFailSearches = n; }        // 20261005 ZJH 接下来 n 次全部找不到
    void setBlockUntilStop(bool b) { std::lock_guard<std::mutex> l(m_mutex); m_bBlock = b; }           // 20261005 ZJH 阻塞到停止
    // 20261006 ZJH 评审 F1：切曝光阻塞到停止（模拟相机控制锁被断线重连长时间占着：生产端口在锁忙时 ≤50 ms 一片地重试、片间看停止标志）
    void setBlockExposureUntilStop(bool b) { std::lock_guard<std::mutex> l(m_mutex); m_bBlockExposure = b; }
    void setComputeFn(ComputeFn fn) { std::lock_guard<std::mutex> l(m_mutex); m_fnCompute = std::move(fn); }
    QVector<Call> calls() { std::lock_guard<std::mutex> l(m_mutex); return m_vecCalls; }
    QVector<quartz::align::PosExposure> exposures() { std::lock_guard<std::mutex> l(m_mutex); return m_vecExposures; }
    void clearRecords() { std::lock_guard<std::mutex> l(m_mutex); m_vecCalls.clear(); m_vecExposures.clear(); }
    bool blocking() { std::lock_guard<std::mutex> l(m_mutex); return m_bInBlock; }                     // 20261005 ZJH 正阻塞在调用里

    bool isReady(const QString& strStation, const std::atomic<bool>&, QString* pErr) override {   // 20261006 ZJH 评审 F1：接口带停止标志（假端口不等，用不上）
        std::lock_guard<std::mutex> l(m_mutex);                      // 20261005 ZJH 锁
        const bool bReady = m_mapStations.value(strStation).bReady;  // 20261005 ZJH 没配置的工位缺省就绪
        if (!bReady && pErr != nullptr) *pErr = QStringLiteral("not ready");
        return bReady;
    }

    bool snapAndSearch(const QVector<quartz::align::PosRequest>& vecReq, QVector<quartz::align::PosResult>* pOut,
                       const std::atomic<bool>& bStop, int nTimeoutMs, QString* pErr) override {
        using namespace quartz::align;
        bool bBlock = false;   // 20261005 ZJH 这次要不要阻塞
        {
            std::lock_guard<std::mutex> l(m_mutex);                                       // 20261005 ZJH 锁
            m_vecCalls.push_back(Call{vecReq, nTimeoutMs, quartz::foundation::nowUs()});  // 20261005 ZJH 记录
            bBlock = m_bBlock;
            m_bInBlock = bBlock;
        }
        // 20261005 ZJH 阻塞模式：每 10 ms 看一次停止标志（端口契约 ≤50 ms）
        if (bBlock) {
            while (!bStop.load()) QThread::msleep(10);
            pOut->clear();
            for (const PosRequest& req : vecReq) {
                PosResult r;
                r.nPosition = req.nPosition;
                r.eSnap = PosSnapStatus::Aborted;
                pOut->push_back(r);
            }
            { std::lock_guard<std::mutex> l(m_mutex); m_bInBlock = false; }
            if (pErr != nullptr) *pErr = QStringLiteral("stopped");
            return false;
        }
        std::lock_guard<std::mutex> l(m_mutex);   // 20261005 ZJH 锁住算结果
        const bool bFailAll = m_nFailSearches > 0;   // 20261005 ZJH 这次全部找不到
        if (m_nFailSearches > 0) --m_nFailSearches;
        bool bAllFrames = true;   // 20261005 ZJH 全部拿到帧
        pOut->clear();
        for (const PosRequest& req : vecReq) {
            const Station st = m_mapStations.value(req.strStation);   // 20261005 ZJH 该工位设定
            PosResult r;
            r.nPosition = req.nPosition;
            r.nImageWidth = st.nWidth;
            r.nImageHeight = st.nHeight;
            r.nFrameTsUs = quartz::foundation::nowUs();
            r.eSnap = st.eSnap;
            // 20261005 ZJH 采图失败
            if (st.eSnap != PosSnapStatus::Ok) {
                bAllFrames = false;
                pOut->push_back(r);
                continue;
            }
            // 20261005 ZJH 虚拟平台：交给计算函数
            if (m_fnCompute) {
                PosResult rc = m_fnCompute(req);
                rc.nPosition = req.nPosition;
                rc.eSnap = PosSnapStatus::Ok;
                if (rc.nImageWidth == 0) rc.nImageWidth = st.nWidth;
                if (rc.nImageHeight == 0) rc.nImageHeight = st.nHeight;
                pOut->push_back(rc);
                continue;
            }
            r.nCandidate = req.nCandStart;   // 20261005 ZJH 失败时 = 区间起点
            // 20261005 ZJH 线程层：区间 [s, e] 逐个试，模板 0 恒参与、未启用的跳过、首个成功即停
            for (int j = req.nCandStart; j <= req.nCandEnd && j < kPosCandidateSlots; ++j) {
                if (j > 0 && !req.arrCandEnabled[static_cast<std::size_t>(j)]) continue;
                const Mark& mk = st.arrCand[static_cast<std::size_t>(j)];
                r.arrAux = mk.arrAux;   // 20261005 ZJH 末模板的辅助点（失败也带）
                if (mk.bFound && !bFailAll) {
                    r.bOk = true;
                    r.dX = mk.dX;
                    r.dY = mk.dY;
                    r.dAngleDeg = mk.dAngle;
                    r.dScore = 0.9;
                    r.nCandidate = j;
                    break;
                }
            }
            pOut->push_back(r);
        }
        if (!bAllFrames && pErr != nullptr) *pErr = QStringLiteral("snap failed");
        return bAllFrames;
    }

    bool setExposure(const quartz::align::PosExposure& exp, const std::atomic<bool>& bStop, QString* pErr) override {   // 20261006 ZJH 评审 F1：同上
        bool bBlock = false;   // 20261006 ZJH 这次要不要阻塞
        {
            std::lock_guard<std::mutex> l(m_mutex);   // 20261005 ZJH 锁
            m_vecExposures.push_back(exp);            // 20261005 ZJH 记录
            bBlock = m_bBlockExposure;                // 20261006 ZJH 阻塞模式
        }
        // 20261006 ZJH 阻塞模式：每 10 ms 看一次停止标志（端口契约 ≤50 ms），置位即失败返回
        if (bBlock) {
            while (!bStop.load()) QThread::msleep(10);
            if (pErr != nullptr) *pErr = QStringLiteral("stopped");
            return false;
        }
        std::lock_guard<std::mutex> l(m_mutex);   // 20261006 ZJH 锁住读设定
        const bool bOk = m_mapStations.value(exp.strStation).bExposureOk;
        if (!bOk && pErr != nullptr) *pErr = QStringLiteral("exposure rejected");
        return bOk;
    }

    bool imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>&, QString*) override {   // 20261006 ZJH 评审 F1：同上
        std::lock_guard<std::mutex> l(m_mutex);                 // 20261005 ZJH 锁
        const Station st = m_mapStations.value(strStation);     // 20261005 ZJH 该工位
        *pnWidth = st.nWidth;
        *pnHeight = st.nHeight;
        return true;
    }

    // 20261006 ZJH P1-7 某工位某定位节点没有品种 nProduct 的模板（hasProductTemplate 回假）
    // 20261006 ZJH D-103 / R-037 照 BV 后引擎不再调 hasProductTemplate：用例登记「没有」再核 templateQueries 不涨，钉住拍照族与 FCLB 都不预查
    void setMissingTemplate(const QString& strStation, const QString& strNode, int nProduct) {
        std::lock_guard<std::mutex> l(m_mutex);                 // 20261006 ZJH 锁
        m_setMissing.insert(strStation + QLatin1Char('|') + strNode + QLatin1Char('|') + QString::number(nProduct));   // 20261006 ZJH 登记
    }
    int templateQueries() { std::lock_guard<std::mutex> l(m_mutex); return m_nTemplateQueries; }   // 20261006 ZJH 被问过几次

    bool hasProductTemplate(const QString& strStation, const QString& strMarkNode, int nProduct, const std::atomic<bool>&, QString* pErr) override {
        std::lock_guard<std::mutex> l(m_mutex);                 // 20261006 ZJH 锁
        ++m_nTemplateQueries;                                   // 20261006 ZJH 计数
        const bool bMissing = m_setMissing.contains(strStation + QLatin1Char('|') + strMarkNode + QLatin1Char('|') + QString::number(nProduct));
        if (bMissing && pErr != nullptr) *pErr = QStringLiteral("no template");   // 20261006 ZJH 原因
        return !bMissing;                                       // 20261006 ZJH 没登记 = 有
    }

private:
    QSet<QString> m_setMissing;                  // 20261006 ZJH P1-7 「工位|节点|品种」没有模板
    int m_nTemplateQueries = 0;                  // 20261006 ZJH P1-7 hasProductTemplate 被问过几次
    std::mutex m_mutex;                          // 20261005 ZJH 锁（引擎线程调接口、用例线程配置与观测）
    QHash<QString, Station> m_mapStations;       // 20261005 ZJH 工位设定（没配置的取缺省）
    QVector<Call> m_vecCalls;                    // 20261005 ZJH 调用记录
    QVector<quartz::align::PosExposure> m_vecExposures;   // 20261005 ZJH 切曝光记录
    int m_nFailSearches = 0;                     // 20261005 ZJH 接下来几次全部找不到
    bool m_bBlock = false;                       // 20261005 ZJH 阻塞到停止
    bool m_bInBlock = false;                     // 20261005 ZJH 正阻塞
    bool m_bBlockExposure = false;               // 20261006 ZJH 切曝光阻塞到停止（评审 F1）
    ComputeFn m_fnCompute;                       // 20261005 ZJH 虚拟平台
};

// ----------------------------------------------------------------------------
// 20261005 ZJH PLC 看到的一次回复
// ----------------------------------------------------------------------------
struct PlcReply {
    bool bDone = false;                     // 20261005 ZJH 引擎处理完了（指令计数涨了）
    bool bTriggered = false;                // 20261005 ZJH 视觉触发 B+50 == 1
    std::int32_t nCode = 0;                 // 20261005 ZJH B+52 回显码
    std::int32_t nR = 0;                    // 20261005 ZJH B+54 结果码
    std::vector<std::int32_t> vecExtra;     // 20261005 ZJH B+56、B+58
    std::vector<std::int32_t> vecMovePos;   // 20261005 ZJH B+64..（3 个双字）
    std::vector<std::int32_t> vecBackup;    // 20261005 ZJH B+72..（3 个双字）
    std::vector<BvMemoryIo::Op> vecOps;     // 20261005 ZJH 这条指令期间的全部读写
    // 20261005 ZJH 清触发之后有没有写（不回复 = 只有一笔清 B+0 的写）
    int writesAfterClear() const {
        int n = 0;
        bool bCleared = false;
        for (const BvMemoryIo::Op& op : vecOps) {
            if (!op.bWrite) continue;
            if (!bCleared) { bCleared = true; continue; }   // 20261005 ZJH 第一笔写是清 B+0
            ++n;
        }
        return n;
    }
    // 20261005 ZJH 读过某地址几次
    int readsAt(int nAddr) const {
        int n = 0;
        for (const BvMemoryIo::Op& op : vecOps) {
            if (!op.bWrite && op.nAddr == nAddr) ++n;
        }
        return n;
    }
};

// ----------------------------------------------------------------------------
// 20261005 ZJH 引擎装配台
// ----------------------------------------------------------------------------
struct AlignEngineRig {
    static constexpr int kB = 100;              // 20261005 ZJH 基址
    QTemporaryDir dir;                          // 20261005 ZJH 运行数据根（临时）
    LockedBvIo io;                              // 20261005 ZJH PLC
    FakePositionPort port;                      // 20261005 ZJH 位置端口
    quartz::align::AlignWorkstationConfig ws;   // 20261005 ZJH 结构配置
    quartz::align::AlignSystemConfig sys;       // 20261005 ZJH 系统级
    quartz::align::AlignEngineOptions opts;     // 20261005 ZJH 引擎选项（节拍调短）
    std::unique_ptr<quartz::align::AlignDataStore> store;   // 20261005 ZJH 运行数据
    std::unique_ptr<quartz::align::AlignEngine> engine;     // 20261005 ZJH 引擎（最后建、最先拆）

    // 20261005 ZJH nPositionNum 个位置、分离与否；位置 k 映射工位 "S<k>"、目标节点 "T"、对象节点 "O"、标定节点 "C"、相机 k
    explicit AlignEngineRig(int nPositionNum = 2, bool bSeparate = false) {
        ws.strName = QStringLiteral("WS0");
        ws.nPositionNum = nPositionNum;
        ws.nCameraNum = nPositionNum;
        ws.bTargetObjectSeparate = bSeparate;
        for (int k = 0; k < nPositionNum; ++k) {
            quartz::align::AlignPositionConfig pos;
            pos.nIndex = k;
            pos.strStation = QStringLiteral("S%1").arg(k);
            pos.nCamIndex = k;
            pos.target.strNode = QStringLiteral("T");
            pos.object.strNode = QStringLiteral("O");
            pos.calib.strNode = QStringLiteral("C");   // 20261005 ZJH C 阶段：标定 Mark 节点（FCLB）
            ws.vecPositions.push_back(pos);
        }
        ws.comm.strChannel = QStringLiteral("plc");
        ws.comm.nProtocol = 65;
        ws.comm.nRegAddress = kB;
        sys.unitExp.nXY = 3;   // 20261005 ZJH 现场生效 3/3（C-11）：1 mm → 1000
        sys.unitExp.nD = 3;
        sys.nMaxFaJobNums = 3;  // 20261005 ZJH 3 个品种
        opts.nStartupDelayMs = 0;
        opts.nPollIdleMs = 5;
        opts.nAfterCommandMs = 1;
        opts.nSnapTimeoutMs = 500;
        opts.nWatchdogPeriodMs = 0;
    }
    ~AlignEngineRig() {
        if (engine) engine->stop(true);
    }

    // 20261005 ZJH 建运行数据（不存在就建 3 个品种）
    bool prepareStore(QString* pErr = nullptr) {
        if (store) return true;
        store = std::make_unique<quartz::align::AlignDataStore>(quartz::align::AlignDataStore::dirFor(dir.path(), ws.strName), ws.storeShape());
        QString e;
        if (!store->load(&e)) { if (pErr) *pErr = e; return false; }
        if (!store->ensureProductCount(ws.productCount(sys), &e)) { if (pErr) *pErr = e; return false; }
        return true;
    }
    // 20261005 ZJH 改一个品种（落盘）
    bool editProduct(int nIndex, const std::function<void(quartz::align::AlignProduct&)>& fn) {
        if (!prepareStore()) return false;
        QString e;
        return store->editProducts([&](quartz::align::AlignProductTable* pT, QString*) {
            fn(pT->vecProducts[nIndex]);
            return true;
        }, &e);
    }
    // 20261005 ZJH 建引擎并启动
    bool start(QString* pErr = nullptr) {
        if (!prepareStore(pErr)) return false;
        if (!engine) engine = std::make_unique<quartz::align::AlignEngine>(ws, sys, &io, &port, store.get(), opts);
        return engine->start(pErr);
    }
    quartz::align::AlignEngineStatus status() const { return engine->status(); }

    // 20261005 ZJH 等条件成立（最多 nMaxMs）
    static bool waitUntil(const std::function<bool()>& fn, int nMaxMs = 5000) {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < nMaxMs) {
            if (fn()) return true;
            QThread::msleep(2);
        }
        return fn();
    }

    // 20261006 ZJH P2-2c：本台架是不是单字模式（按结构配置的 RegiterType；缺省双字，老用例不变）
    bool singleWord() const { return ws.comm.eRegMode == quartz::align::BvRegMode::SingleWord; }
    // 20261006 ZJH P2-2c：按模式的 PLC 侧地址（05 §3.1 / §3.2）——当前轴位 B+14 / 单字 B+6，备用轴位 B+22 / 单字 B+14
    int addrCurrentAxis() const { return kB + (singleWord() ? 6 : 14); }
    int addrBackupAxis() const { return kB + (singleWord() ? 14 : 22); }

    // 20261005 ZJH PLC 写备用轴位 B+22（mm / 度，指数 3）；20261006 ZJH P2-2c 单字模式写 B+14（同样 3 个 32 位值）
    void plcBackupAxis(double dX, double dY, double dD) {
        io.with([&](BvMemoryIo& m) {
            m.pokeDwords(addrBackupAxis(), {static_cast<std::int32_t>(std::lround(dX * 1000)), static_cast<std::int32_t>(std::lround(dY * 1000)),
                                            static_cast<std::int32_t>(std::lround(dD * 1000))});
            return 0;
        });
    }
    // 20261005 ZJH PLC 写当前轴位 B+14（mm / 度，指数 3）；20261006 ZJH P2-2c 单字模式写 B+6（合帧时就是指令块尾）
    void plcCurrentAxis(double dX, double dY, double dD) {
        io.with([&](BvMemoryIo& m) {
            m.pokeDwords(addrCurrentAxis(), {static_cast<std::int32_t>(std::lround(dX * 1000)), static_cast<std::int32_t>(std::lround(dY * 1000)),
                                             static_cast<std::int32_t>(std::lround(dD * 1000))});
            return 0;
        });
    }

    // 20261005 ZJH 模拟 PLC 发一条指令并等引擎处理完：清 B+50 → 清操作日志与故障 →（fnPrep 注故障）→ 写 [1, 码, P1..P5]（合帧另写块尾轴位）
    // → 等指令计数涨。fnPrep 与写指令块在同一把锁里：引擎的下一笔读一定是读到这条指令的那次轮询（操作下标 0），清零写是 1，之后依次。
    // 20261006 ZJH P2-2c 单字模式（ws.comm.eRegMode = SingleWord）：nCode 按线上原值写（调用方给单字码）；块是 16 位的 [1, 码, P1..P4]
    //（没有 P5，anP[4] 不写），块尾轴位是 B+6 起 3 个 32 位值；回复从 B+20 起按字读（触发 / 码 / R / 附加值各 1 个字、按 int16 符号扩展），
    // MOVE_POS 读 B+26、备份区读 B+34（都是 32 位）
    PlcReply runCommand(int nCode, std::array<int, 5> anP = {}, const std::vector<std::int32_t>& vecAxisTail = {}, int nMaxMs = 5000,
                        const std::function<void(BvMemoryIo&)>& fnPrep = {}) {
        PlcReply rep;
        const quint64 nBefore = engine->status().nCommandCount;   // 20261005 ZJH 发之前的计数
        const bool bWord = singleWord();                           // 20261006 ZJH P2-2c 单字模式
        io.with([&](BvMemoryIo& m) {
            // 20261006 ZJH P2-2c 按模式清视觉触发与上次的结果：双字 B+50 起 5 个双字，单字 B+20 起 5 个字
            if (bWord) {
                m.pokeWords(kB + 20, {0, 0, 0, 0, 0});              // 20261006 ZJH 单字：B+20..B+24 五个字
            } else {
                m.pokeDwords(kB + 50, {0, 0, 0, 0, 0});            // 20261005 ZJH PLC 清视觉触发与上次的结果
            }
            m.clearOps();
            m.clearFaults();
            if (fnPrep) fnPrep(m);
            // 20261006 ZJH P2-2c 单字：触发 / 码 / P1..P4 各一个 16 位字（低 16 位原样），块尾轴位 B+6 起 32 位
            if (bWord) {
                QVector<quint16> vecW;   // 20261006 ZJH 指令块的前 6 个字
                for (int n : {1, nCode, anP[0], anP[1], anP[2], anP[3]}) vecW.push_back(static_cast<quint16>(n & 0xFFFF));   // 20261006 ZJH 低 16 位
                m.pokeWords(kB, vecW);                                         // 20261006 ZJH 写指令块
                if (!vecAxisTail.empty()) m.pokeDwords(kB + 6, vecAxisTail);   // 20261006 ZJH 合帧块尾（与当前轴位同址）
                return 0;                                                      // 20261006 ZJH 锁内 lambda 的返回值（无意义）
            }
            std::vector<std::int32_t> vec = {1, nCode, anP[0], anP[1], anP[2], anP[3], anP[4]};
            for (std::int32_t v : vecAxisTail) vec.push_back(v);   // 20261005 ZJH 合帧块尾
            m.pokeDwords(kB, vec);
            return 0;
        });
        rep.bDone = waitUntil([&] { return engine->status().nCommandCount > nBefore; }, nMaxMs);
        io.with([&](BvMemoryIo& m) {
            // 20261006 ZJH P2-2c 单字：B+20..B+24 五个字（触发、码、R、附加值 P2 / P3），按 int16 符号扩展；数据区仍是 32 位
            if (bWord) {
                const QVector<quint16> w = m.peekWords(kB + 20, 5);                                       // 20261006 ZJH B+20..B+24
                rep.bTriggered = (w[0] == 1);                                                             // 20261006 ZJH 视觉触发 B+20
                rep.nCode = static_cast<std::int16_t>(w[1]);                                              // 20261006 ZJH 回显码 B+21
                rep.nR = static_cast<std::int16_t>(w[2]);                                                 // 20261006 ZJH 结果码 B+22
                rep.vecExtra = {static_cast<std::int16_t>(w[3]), static_cast<std::int16_t>(w[4])};        // 20261006 ZJH 附加值 B+23 / B+24
                rep.vecMovePos = m.peekDwords(kB + 26, 3);                                                // 20261006 ZJH MOVE_POS（32 位）
                rep.vecBackup = m.peekDwords(kB + 34, 3);                                                 // 20261006 ZJH 备份区（32 位）
                rep.vecOps = m.ops();                                                                     // 20261006 ZJH 读写日志
                return 0;                                                                                 // 20261006 ZJH 锁内 lambda 的返回值（无意义）
            }
            const std::vector<std::int32_t> res = m.peekDwords(kB + 50, 5);
            rep.bTriggered = (res[0] == 1);
            rep.nCode = res[1];
            rep.nR = res[2];
            rep.vecExtra = {res[3], res[4]};
            rep.vecMovePos = m.peekDwords(kB + 64, 3);
            rep.vecBackup = m.peekDwords(kB + 72, 3);
            rep.vecOps = m.ops();
            return 0;
        });
        return rep;
    }
};

}  // namespace quartz::test
