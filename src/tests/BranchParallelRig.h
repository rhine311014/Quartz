#pragma once
// ============================================================================
// 20261015 ZJH Q12b-T1 流程内两支并行的基准件（设计 docs/superpowers/specs/2026-10-15-quartz-q12b-branch-parallel-design.md §1，裁定 Q12b-R1）：
// 常驻助手线程（每个工位一条，条件变量交接、不每轮建线程）、一轮的跑法（串行或交给助手）、方式与每条线程的预算、合成图与三种算子负载。
// 只给用例与跳过型基准用，不进产品代码。
// 20261015 ZJH Q12b 评审修正（取舍记录 §3）：同一时刻只许一个调用方（重入当场报错，A-M2）；记下助手线程的预算设没设上（A-M3）；
// 一轮的跑法抽成 runRound（串行那条路也有常规用例，B-I5）；方式与预算抽成函数（基准体的分法有常规用例，B 变异 5）；负载参数提成常量（B 变异 4）；
// 形状匹配回报位置、测量回报每根竖条的边数（A-M8）。
// ============================================================================
#include "Clock.h"               // 20261015 ZJH foundation::nowUs（汇合等待）
#include "HalconEngine.h"        // 20261015 ZJH setThreadNum（与生产工位线程同一个入口）
#include "SolutionAssembler.h"   // 20261015 ZJH halconThreadsPerStation（与生产同一个分法）
#include <HalconCpp.h>           // 20261015 ZJH 合成图与负载
#include <QString>               // 20261015 ZJH 方式名、预算设不上的原因
#include <QtGlobal>              // 20261015 ZJH qint64
#include <algorithm>             // 20261015 ZJH std::max
#include <condition_variable>    // 20261015 ZJH 交接
#include <exception>             // 20261015 ZJH 助手线程上的异常带回调用方
#include <functional>            // 20261015 ZJH 两支的活
#include <mutex>                 // 20261015 ZJH 交接
#include <stdexcept>             // 20261015 ZJH 重入报错（std::logic_error）
#include <thread>                // 20261015 ZJH 助手线程
#include <vector>                // 20261015 ZJH 测量句柄、每根竖条的边数

namespace quartz::testrig {

// ---------------------------------------------------------------- 合成图与负载的参数（报告里写的就是这些数，B 变异 4：改了用例要红）
constexpr int    kBranchBackGray     = 60;     // 20261015 ZJH 底色
constexpr int    kBranchCrossGray    = 160;    // 20261015 ZJH 十字（比斑点阈值暗，不会被当成斑点）
constexpr int    kBranchSpotGray     = 240;    // 20261015 ZJH 亮斑
constexpr int    kBranchBarGray      = 140;    // 20261015 ZJH 竖条（比斑点阈值暗）
constexpr double kBranchNoiseAmp     = 10.0;   // 20261015 ZJH 白噪声幅度（±10，add_noise_white 均匀分布）
constexpr int    kBranchSpotRows     = 6;      // 20261015 ZJH 亮斑行数
constexpr int    kBranchSpotCols     = 8;      // 20261015 ZJH 亮斑列数（共 48 个）
constexpr double kBranchSpotRadius   = 6.0;    // 20261015 ZJH 亮斑半径
constexpr int    kBranchBars         = 10;     // 20261015 ZJH 竖条根数（每根两条边，共 20 条）
constexpr double kBranchCrossArm     = 60.0;   // 20261015 ZJH 十字半臂长（臂长 120）
constexpr double kBranchCrossHalfW   = 8.0;    // 20261015 ZJH 十字半臂宽（臂宽 16）
constexpr double kBranchAngleExtent  = 3.14159265358979;   // 20261015 ZJH 形状匹配角度范围 ±π
constexpr double kBranchMinScore     = 0.6;    // 20261015 ZJH 形状匹配最低分
constexpr int    kBranchGaussSize    = 7;      // 20261015 ZJH 斑点的高斯核
constexpr double kBranchBlobThresh   = 200.0;  // 20261015 ZJH 斑点阈值下限
constexpr double kBranchMinBlobArea  = 20.0;   // 20261015 ZJH 斑点面积下限
constexpr double kBranchMeasSigma    = 1.0;    // 20261015 ZJH 测量的平滑 sigma
constexpr double kBranchMeasThresh   = 30.0;   // 20261015 ZJH 测量的边幅度阈值（台阶 80，噪声平均后约 1）
constexpr int    kBranchMinFrameW    = 640;    // 20261015 ZJH 图宽下限：再窄一个测量矩形会量到邻条的边（A-M7）
constexpr int    kBranchMinFrameH    = 400;    // 20261015 ZJH 图高下限：再矮十字压进斑点带（A-M7）

// 20261015 ZJH 常驻助手线程：构造时起线程、在它身上设 tsp_thread_num；run(A, B) 在调用线程跑 A、交给助手跑 B、等它做完；析构停线程。
// 交接用序号：调用方发一个（m_nPosted 加一）、助手做完时把 m_nDone 追到它看到的序号，两边各等对方的序号——不丢不重。
// 一个工位一条，同一时刻只许一个调用方：上一轮没收完就再发（两条线程同时调、或在 A 里重入）当场抛 std::logic_error（A-M2），不静默丢掉前一轮的 B
class BranchHelper {
public:
    // 20261015 ZJH 起助手线程，等它设好预算、读回之后再返回（调用方马上可以读 helperTsp）
    explicit BranchHelper(int nTsp) : m_nTsp(nTsp) {
        m_thread = std::thread([this] { loop(); });   // 20261015 ZJH 起助手线程（成员都已初始化完）
        std::unique_lock<std::mutex> lk(m_mtx);       // 20261015 ZJH 等它起来
        m_cv.wait(lk, [this] { return m_bReady; });   // 20261015 ZJH 预算设好、读回之后才置
    }
    // 20261015 ZJH 停助手线程：置退出、叫醒、等它把已发的活做完再退（单调用方约定下 run 都已等完，不会有在跑的活）
    ~BranchHelper() {
        {
            std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 锁内置退出（与等待谓词同一把锁，不丢唤醒）
            m_bQuit = true;                          // 20261015 ZJH 要退出
        }
        m_cv.notify_all();                           // 20261015 ZJH 叫醒它
        if (m_thread.joinable()) m_thread.join();    // 20261015 ZJH 等它退出
    }
    BranchHelper(const BranchHelper&) = delete;              // 20261015 ZJH 线程不拷
    BranchHelper& operator=(const BranchHelper&) = delete;   // 20261015 ZJH 线程不赋值

    // 20261015 ZJH 跑一轮：返回汇合等待（A 做完之后还要等 B 多久，微秒；B 先完为 0）。A / B 抛的异常在两支都结束之后重新抛出（A 的优先）。
    // fnB 只在本调用期间被助手用（指针交出去，返回前等它做完）
    qint64 run(const std::function<void()>& fnA, const std::function<void()>& fnB) {
        quint64 nTicket = 0;   // 20261015 ZJH 这一轮的序号
        {
            std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 发活
            // 20261015 ZJH 上一轮没收完就又发：两个调用方、或在 A 里重入——不许（否则助手只跑最后发的那个 B、先发的那一方静默丢活）
            if (m_nDone != m_nPosted || m_pTask) throw std::logic_error("BranchHelper::run: one caller at a time, and not from inside a branch");
            m_pTask = &fnB;                          // 20261015 ZJH 助手跑 B
            nTicket = ++m_nPosted;                   // 20261015 ZJH 发出的序号
        }
        m_cv.notify_all();                           // 20261015 ZJH 敲门
        std::exception_ptr pErrA;                    // 20261015 ZJH A 抛的异常
        try {
            fnA();                                   // 20261015 ZJH 调用线程跑 A
        } catch (...) {
            pErrA = std::current_exception();        // 20261015 ZJH 先记下，等 B 结束再抛（不能丢下助手还在跑的 B：fnB 随本句结束就析构了）
        }
        const qint64 nAUs = foundation::nowUs();     // 20261015 ZJH A 做完的时刻
        qint64 nBUs = 0;                             // 20261015 ZJH B 做完的时刻
        std::exception_ptr pErrB;                    // 20261015 ZJH B 抛的异常
        {
            std::unique_lock<std::mutex> lk(m_mtx);  // 20261015 ZJH 等助手做完这一轮
            m_cv.wait(lk, [this, nTicket] { return m_nDone >= nTicket; });   // 20261015 ZJH 助手把完成序号追到这一轮
            nBUs = m_nDoneUs;                        // 20261015 ZJH 取 B 做完的时刻
            pErrB = m_pError;                        // 20261015 ZJH 取 B 的异常
            m_pError = nullptr;                      // 20261015 ZJH 交接完清掉（下一轮不串）
            m_pTask = nullptr;                       // 20261015 ZJH 指针作废（fnB 马上要析构）
        }
        if (pErrA) std::rethrow_exception(pErrA);    // 20261015 ZJH A 的异常优先
        if (pErrB) std::rethrow_exception(pErrB);    // 20261015 ZJH 再是 B 的
        return nBUs > nAUs ? nBUs - nAUs : 0;        // 20261015 ZJH 汇合等待（不为负）
    }
    // 20261015 ZJH 助手线程上读回的 tsp_thread_num（线程起来时读的一次；读不到 -1）
    int helperTsp() const {
        std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 与助手线程的写同一把锁
        return m_nReadTsp;                       // 20261015 ZJH 读回值
    }
    // 20261015 ZJH 助手线程上设预算失败的原因（设上了为空；A-M3：别吞掉，小机器上读回不对时要看得出为什么）
    QString helperTspError() const {
        std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 同上
        return m_strTspErr;                      // 20261015 ZJH 原因
    }
    // 20261015 ZJH 交给助手跑完过几轮
    int handedOff() const {
        std::lock_guard<std::mutex> lk(m_mtx);   // 20261015 ZJH 同上
        return static_cast<int>(m_nDone);        // 20261015 ZJH 完成序号 = 做完的轮数（单调用方约定下一轮一个）
    }

private:
    // 20261015 ZJH 助手线程：设预算、读回，然后等活 → 跑 → 记完成，直到退出
    void loop() {
        QString strErr;   // 20261015 ZJH 设预算失败的原因
        const bool bSet = quartz::vision::HalconEngine::setThreadNum(m_nTsp, &strErr);   // 20261015 ZJH 本线程的自动并行线程数（同生产工位线程的入口）
        int nRead = -1;   // 20261015 ZJH 读回（没设过的线程读回 -1）
        try {
            nRead = static_cast<int>(HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L());   // 20261015 ZJH 本线程的值（线程专属设定）
        } catch (...) {
            nRead = -1;   // 20261015 ZJH 读不到
        }
        std::unique_lock<std::mutex> lk(m_mtx);              // 20261015 ZJH 下面都在锁内
        m_nReadTsp = nRead;                                  // 20261015 ZJH 交出读回值
        m_strTspErr = bSet ? QString() : strErr;             // 20261015 ZJH 交出失败原因
        m_bReady = true;                                     // 20261015 ZJH 可以接活了
        m_cv.notify_all();                                   // 20261015 ZJH 构造函数在等
        quint64 nSeen = 0;                                   // 20261015 ZJH 做到第几轮
        for (;;) {                                           // 20261015 ZJH 直到退出
            m_cv.wait(lk, [this, nSeen] { return m_bQuit || m_nPosted > nSeen; });   // 20261015 ZJH 等新活或退出
            if (m_nPosted > nSeen) {                         // 20261015 ZJH 有活（退出前先把发来的做完：run 正等着）
                nSeen = m_nPosted;                           // 20261015 ZJH 这一轮的序号（单调用方约定下只会比上一轮大 1）
                const std::function<void()>* pTask = m_pTask;   // 20261015 ZJH 这一轮的 B
                lk.unlock();                                 // 20261015 ZJH 锁外跑活
                std::exception_ptr pErr;                     // 20261015 ZJH B 抛的异常
                try {
                    if (pTask) (*pTask)();                   // 20261015 ZJH 跑 B
                } catch (...) {
                    pErr = std::current_exception();         // 20261015 ZJH 带回调用方
                }
                const qint64 nDoneUs = foundation::nowUs();  // 20261015 ZJH 做完的时刻
                lk.lock();                                   // 20261015 ZJH 回锁内交结果
                m_pError = pErr;                             // 20261015 ZJH 异常
                m_nDoneUs = nDoneUs;                         // 20261015 ZJH 做完时刻
                m_nDone = nSeen;                             // 20261015 ZJH 完成序号追到这一轮
                m_cv.notify_all();                           // 20261015 ZJH run 在等
                continue;                                    // 20261015 ZJH 回去等下一轮
            }
            if (m_bQuit) break;                              // 20261015 ZJH 没活且要退出
        }
    }

    mutable std::mutex m_mtx;                        // 20261015 ZJH 保护下面全部
    std::condition_variable m_cv;                    // 20261015 ZJH 两个方向共用（只有两条线程，notify_all）
    const std::function<void()>* m_pTask = nullptr;  // 20261015 ZJH 这一轮的 B（run 返回前作废）
    quint64 m_nPosted = 0;                           // 20261015 ZJH 发出的序号
    quint64 m_nDone = 0;                             // 20261015 ZJH 完成序号
    qint64 m_nDoneUs = 0;                            // 20261015 ZJH 最近一轮做完的时刻
    std::exception_ptr m_pError;                     // 20261015 ZJH 最近一轮 B 抛的异常
    bool m_bReady = false;                           // 20261015 ZJH 线程起来了、预算设好了
    bool m_bQuit = false;                            // 20261015 ZJH 要退出
    int m_nReadTsp = -1;                             // 20261015 ZJH 读回的预算
    QString m_strTspErr;                             // 20261015 ZJH 设预算失败的原因
    int m_nTsp = 1;                                  // 20261015 ZJH 要设的预算
    std::thread m_thread;                            // 20261015 ZJH 助手线程（在构造函数体里起）
};

// 20261015 ZJH 跑一轮（基准与用例共用，B-I5）：pHelper 为空 = 串行（本线程先 A 后 B），否则 A 在本线程、B 交给助手；返回汇合等待（串行恒 0）
inline qint64 runRound(BranchHelper* pHelper, const std::function<void()>& fnA, const std::function<void()>& fnB) {
    if (!pHelper) {   // 20261015 ZJH 串行
        fnA();        // 20261015 ZJH 先 A
        fnB();        // 20261015 ZJH 再 B
        return 0;     // 20261015 ZJH 没有汇合
    }
    return pHelper->run(fnA, fnB);   // 20261015 ZJH 并行：B 交给助手
}

// 20261015 ZJH 两支的跑法：串行；两支各一条线程、预算减半；两支各一条线程、各用整份预算（超订）
enum class BranchMode { Serial, Half, Full };

// 20261015 ZJH 方式名 → 方式（serial / half / full；设计里的 parallel-half / parallel-full 也认）；认不得 *pbOk 为假、返回 Serial（A-M5：不静默按整份跑）
inline BranchMode parseBranchMode(const QString& strName, bool* pbOk) {
    const QString strKey = strName.trimmed().toLower();   // 20261015 ZJH 大小写、首尾空白不计
    if (pbOk) *pbOk = true;                               // 20261015 ZJH 先当认得
    if (strKey == QStringLiteral("serial")) return BranchMode::Serial;   // 20261015 ZJH 串行
    if (strKey == QStringLiteral("half") || strKey == QStringLiteral("parallel-half")) return BranchMode::Half;   // 20261015 ZJH 减半
    if (strKey == QStringLiteral("full") || strKey == QStringLiteral("parallel-full")) return BranchMode::Full;   // 20261015 ZJH 不减半
    if (pbOk) *pbOk = false;                              // 20261015 ZJH 认不得
    return BranchMode::Serial;                            // 20261015 ZJH 占位
}

// 20261015 ZJH 方式的短名（基准每行打印用）
inline const char* branchModeName(BranchMode eMode) {
    if (eMode == BranchMode::Half) return "half";   // 20261015 ZJH 减半
    if (eMode == BranchMode::Full) return "full";   // 20261015 ZJH 不减半
    return "serial";                                // 20261015 ZJH 串行
}

// 20261015 ZJH 每条线程的 tsp：工位预算 = 生产分法（核数 ÷ 工位数，至少 1）；减半时两条线程各一半（至少 1），串行与不减半用整份
inline int branchThreadBudget(int nStations, BranchMode eMode) {
    const int nBudget = quartz::app::SolutionAssembler::halconThreadsPerStation(nStations);   // 20261015 ZJH 工位预算
    return eMode == BranchMode::Half ? std::max(1, nBudget / 2) : nBudget;                   // 20261015 ZJH 每条线程的
}

// 20261015 ZJH 一个工位的负载件：合成图、训练好的形状模型、测量句柄（每个工位一份）。模型与测量句柄各两套（槽 0 给 A 支、槽 1 给 B 支）：
// HALCON 26.05 手册 find_generic_shape_model 写明它会改模型句柄的状态、跨线程用同一个模型必须自己同步——两支同时找就得两套模型；
// measure_pos 没有这一条，第二套测量句柄是多一层保险。图只读、两支共用（HALCON 图对象不可变，用到的算子都是可重入的）
struct BranchWork {
    HalconCpp::HImage hoImage;                        // 20261015 ZJH 合成图
    HalconCpp::HShapeModel arrModels[2];              // 20261015 ZJH 十字的形状模型（通用形状模型），两套
    std::vector<HalconCpp::HMeasure> arrMeasures[2];  // 20261015 ZJH 每根竖条一个测量矩形，两套
    int nSpots = 0;                                   // 20261015 ZJH 画了几个亮斑
    int nBars = 0;                                    // 20261015 ZJH 画了几根竖条
    double dCrossRow = 0.0;                           // 20261015 ZJH 十字中心行（形状匹配应找到这里）
    double dCrossCol = 0.0;                           // 20261015 ZJH 十字中心列
};

// 20261015 ZJH 十字区域（中心 dRow / dCol、臂长 120、臂宽 16）——只生成区域，画由调用方做
inline HalconCpp::HRegion crossRegion(double dRow, double dCol) {
    HalconCpp::HRegion hoV;   // 20261015 ZJH 竖臂
    hoV.GenRectangle1(dRow - kBranchCrossArm, dCol - kBranchCrossHalfW, dRow + kBranchCrossArm, dCol + kBranchCrossHalfW);   // 20261015 ZJH 竖臂矩形
    HalconCpp::HRegion hoH;   // 20261015 ZJH 横臂
    hoH.GenRectangle1(dRow - kBranchCrossHalfW, dCol - kBranchCrossArm, dRow + kBranchCrossHalfW, dCol + kBranchCrossArm);   // 20261015 ZJH 横臂矩形
    return hoV.Union2(hoH);   // 20261015 ZJH 十字
}

// 20261015 ZJH 造一个工位的负载件（nW×nH 的 8 位图，至少 640×400）：底色 60 + 中心一个十字（160）+ 上部 6×8 个亮斑（240，半径 6）+ 下部 10 根竖条（140，宽 30）+ ±10 白噪声。
// 十字与竖条比斑点阈值（200）暗，不会被当成斑点；每类区域先合成一个再画一次（20 MP 的图每画一次就是拷一整张）
inline BranchWork makeBranchWork(int nW, int nH) {
    BranchWork w;              // 20261015 ZJH 结果
    HalconCpp::HImage hoImg;   // 20261015 ZJH 画布
    hoImg.GenImageConst("byte", nW, nH);   // 20261015 ZJH 先建图（区域按进程见过的最大图幅裁，先建图再生成区域）
    // 20261106 ZJH 订正：裁剪范围按线程算（本线程第一次碰 HALCON 时抄全局值、之后只随本线程建的图长），不是全进程见过的最大图——这里先建图管用，是因为用例与算子在同一条线程上（见 TestRegionClipThread.cpp）
    HalconCpp::HRegion hoAll;  // 20261015 ZJH 全图
    hoAll.GenRectangle1(0.0, 0.0, nH - 1.0, nW - 1.0);   // 20261015 ZJH 全图矩形
    hoImg = hoImg.PaintRegion(hoAll, static_cast<double>(kBranchBackGray), "fill");   // 20261015 ZJH 底色
    w.dCrossRow = nH * 0.5;    // 20261015 ZJH 十字在图心
    w.dCrossCol = nW * 0.5;
    hoImg = hoImg.PaintRegion(crossRegion(w.dCrossRow, w.dCrossCol), static_cast<double>(kBranchCrossGray), "fill");   // 20261015 ZJH 画十字
    HalconCpp::HRegion hoSpots;   // 20261015 ZJH 亮斑（合成一个区域）
    hoSpots.GenEmptyRegion();     // 20261015 ZJH 从空区域开始并
    for (int nRow = 0; nRow < kBranchSpotRows; ++nRow) {        // 20261015 ZJH 6 行：图高 8%–32% 的带子里
        for (int nCol = 0; nCol < kBranchSpotCols; ++nCol) {    // 20261015 ZJH 8 列：图宽 10%–90%
            HalconCpp::HRegion hoSpot;   // 20261015 ZJH 一个斑
            hoSpot.GenCircle(nH * (0.08 + 0.048 * nRow), nW * (0.1 + 0.8 / (kBranchSpotCols - 1) * nCol), kBranchSpotRadius);   // 20261015 ZJH 斑的圆
            hoSpots = hoSpots.Union2(hoSpot);   // 20261015 ZJH 并进去
            ++w.nSpots;                          // 20261015 ZJH 计数
        }
    }
    hoImg = hoImg.PaintRegion(hoSpots, static_cast<double>(kBranchSpotGray), "fill");   // 20261015 ZJH 一次画上全部亮斑
    HalconCpp::HRegion hoBars;   // 20261015 ZJH 竖条（合成一个区域）
    hoBars.GenEmptyRegion();     // 20261015 ZJH 从空区域开始并
    for (int nBar = 0; nBar < kBranchBars; ++nBar) {   // 20261015 ZJH 10 根：图高 75%–85%、图宽 10%–90%
        const double dCol = nW * (0.1 + 0.8 / (kBranchBars - 1) * nBar);   // 20261015 ZJH 竖条中心列
        HalconCpp::HRegion hoBar;   // 20261015 ZJH 一根
        hoBar.GenRectangle1(nH * 0.75, dCol - 15.0, nH * 0.85, dCol + 15.0);   // 20261015 ZJH 宽 30
        hoBars = hoBars.Union2(hoBar);   // 20261015 ZJH 并进去
        // 20261015 ZJH 横穿这根竖条的测量矩形（phi = 0：沿列方向取剖面，量竖直的边；半长 40 > 半宽 15，两条边都在里面），两套各一个
        for (std::vector<HalconCpp::HMeasure>& vecMeas : w.arrMeasures) {   // 20261015 ZJH 两套
            vecMeas.emplace_back(nH * 0.8, dCol, 0.0, 40.0, 10.0, static_cast<Hlong>(nW), static_cast<Hlong>(nH), "nearest_neighbor");   // 20261015 ZJH 测量矩形
        }
        ++w.nBars;   // 20261015 ZJH 计数
    }
    hoImg = hoImg.PaintRegion(hoBars, static_cast<double>(kBranchBarGray), "fill");   // 20261015 ZJH 一次画上全部竖条
    w.hoImage = hoImg.AddNoiseWhite(kBranchNoiseAmp);   // 20261015 ZJH 白噪声（±10）
    // 20261015 ZJH 形状模型：在干净的 400×400 参考图上训十字（同产品形状匹配的通用形状模型 API），全角度、最低分 0.6、只要一个
    HalconCpp::HImage hoRef;   // 20261015 ZJH 参考图
    hoRef.GenImageConst("byte", 400, 400);   // 20261015 ZJH 先建图
    HalconCpp::HRegion hoRefAll;   // 20261015 ZJH 参考图全图
    hoRefAll.GenRectangle1(0.0, 0.0, 399.0, 399.0);   // 20261015 ZJH 全图矩形
    hoRef = hoRef.PaintRegion(hoRefAll, static_cast<double>(kBranchBackGray), "fill");   // 20261015 ZJH 底色
    const HalconCpp::HRegion hoRefCross = crossRegion(200.0, 200.0);   // 20261015 ZJH 参考十字（在参考图中心：模型原点 = 训练域重心 = 十字中心）
    hoRef = hoRef.PaintRegion(hoRefCross, static_cast<double>(kBranchCrossGray), "fill");   // 20261015 ZJH 画十字
    const HalconCpp::HImage hoTrain = hoRef.ReduceDomain(hoRefCross.DilationCircle(6.0));   // 20261015 ZJH 训练图（十字外扩 6 像素）
    for (HalconCpp::HShapeModel& hoModel : w.arrModels) {   // 20261015 ZJH 两套各训一次（句柄各自独立）
        hoModel.CreateGenericShapeModel();   // 20261015 ZJH 新建通用形状模型
        hoModel.SetGenericShapeModelParam(HalconCpp::HTuple("metric"), HalconCpp::HTuple("use_polarity"));       // 20261015 ZJH 极性一致
        hoModel.SetGenericShapeModelParam(HalconCpp::HTuple("angle_start"), HalconCpp::HTuple(-kBranchAngleExtent));   // 20261015 ZJH 角度下限（训练之前设）
        hoModel.SetGenericShapeModelParam(HalconCpp::HTuple("angle_end"), HalconCpp::HTuple(kBranchAngleExtent));      // 20261015 ZJH 角度上限
        hoModel.TrainGenericShapeModel(hoTrain);   // 20261015 ZJH 训练
        hoModel.SetGenericShapeModelParam(HalconCpp::HTuple("min_score"), HalconCpp::HTuple(kBranchMinScore));   // 20261015 ZJH 最低分
        hoModel.SetGenericShapeModelParam(HalconCpp::HTuple("num_matches"), HalconCpp::HTuple(static_cast<Hlong>(1)));   // 20261015 ZJH 只要一个
    }
    return w;   // 20261015 ZJH 负载件
}

// 20261015 ZJH 负载 shape：全幅找十字，返回找到几个；pRow / pCol 非空时给出第一个的位置（nSlot 选第几套模型：A 支 0、B 支 1）
inline int shapeFindAt(const BranchWork& w, int nSlot, double* pRow, double* pCol) {
    Hlong nCount = 0;   // 20261015 ZJH 个数
    const HalconCpp::HGenericShapeModelResult hoRes = w.arrModels[nSlot == 0 ? 0 : 1].FindGenericShapeModel(w.hoImage, &nCount);   // 20261015 ZJH 找
    if (nCount > 0 && (pRow || pCol)) {   // 20261015 ZJH 要位置：取第一个（结果下标 0 起）
        const HalconCpp::HTuple htFirst(static_cast<Hlong>(0));   // 20261015 ZJH 第一个
        if (pRow) *pRow = hoRes.GetGenericShapeModelResult(htFirst, "row")[0].D();      // 20261015 ZJH 行
        if (pCol) *pCol = hoRes.GetGenericShapeModelResult(htFirst, "column")[0].D();   // 20261015 ZJH 列
    }
    return static_cast<int>(nCount);   // 20261015 ZJH 找到几个
}

// 20261015 ZJH 负载 shape（基准用）：只要个数
inline int shapeFind(const BranchWork& w, int nSlot = 0) { return shapeFindAt(w, nSlot, nullptr, nullptr); }

// 20261015 ZJH 负载 blob：高斯 7 → 阈值 200–255 → 连通域 → 面积 ≥ 20，返回斑点个数（只读图，两支共用；nSlot 不用）
inline int blobCount(const BranchWork& w, int nSlot = 0) {
    (void)nSlot;   // 20261015 ZJH 没有句柄要分
    const HalconCpp::HRegion hoSel = w.hoImage.GaussFilter(kBranchGaussSize).Threshold(kBranchBlobThresh, 255.0).Connection()
                                         .SelectShape("area", "and", kBranchMinBlobArea, 1.0e9);   // 20261015 ZJH 平滑、阈值、连通、面积筛
    return static_cast<int>(hoSel.CountObj());   // 20261015 ZJH 个数
}

// 20261015 ZJH 负载 measure 的明细：每根竖条测到几条边（nSlot 选第几套测量句柄）
inline std::vector<int> measureEdgesPerBar(const BranchWork& w, int nSlot) {
    std::vector<int> vecEdges;   // 20261015 ZJH 每根的边数
    for (const HalconCpp::HMeasure& hoMeas : w.arrMeasures[nSlot == 0 ? 0 : 1]) {   // 20261015 ZJH 每根竖条
        HalconCpp::HTuple htRow, htCol, htAmp, htDist;   // 20261015 ZJH 边的位置、幅度、间距
        hoMeas.MeasurePos(w.hoImage, kBranchMeasSigma, kBranchMeasThresh, "all", "all", &htRow, &htCol, &htAmp, &htDist);   // 20261015 ZJH 两种极性的边都要
        vecEdges.push_back(static_cast<int>(htCol.Length()));   // 20261015 ZJH 这一根的边数
    }
    return vecEdges;   // 20261015 ZJH 每根的边数
}

// 20261015 ZJH 负载 measure（基准用）：测到的边数合计（每根两条）
inline int measureEdges(const BranchWork& w, int nSlot = 0) {
    int nEdges = 0;   // 20261015 ZJH 合计
    for (int n : measureEdgesPerBar(w, nSlot)) nEdges += n;   // 20261015 ZJH 累加
    return nEdges;    // 20261015 ZJH 边数
}

}   // namespace quartz::testrig
