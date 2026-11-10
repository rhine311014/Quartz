#pragma once
// 20261010 ZJH Q1-7 触发中枢（CONTEXT.md「触发源」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.1、§5.6）。
// 一个装配工位一个中枢：手动按钮、PLC 命令字、机器人请求（Q9）都经它发动作——校验动作、同一时刻只跑一个、按需切品种，
// 再用 requestRun 的临时参数把动作与来源下发给装配工位（跑完自动恢复，与触发原子）。回复到了整理成一份「完成」交给监听者。
// 线程：fire / abort 任意线程；回复与监听回调在工位线程上——监听者只能拷数据、唤醒自己的线程，不得写 PLC、不得阻塞（RunReplyFn 的契约）
#include "AsmRuntime.h"
#include "StationRunner.h"   // vision::RunRequest / RunReply / RunReplyFn / RunOutcome
#include <QHash>
#include <QMutex>
#include <QVector>   // 20261011 ZJH Q3-T1：残差环
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::assembly {

// 20261010 ZJH 一次触发请求
struct AsmRequest {
    AsmAction eAction = AsmAction::None;      // 动作（只认 1–kAsmMaxAction）
    AsmSource eSource = AsmSource::Manual;    // 来源
    int       nProduct = -1;                  // 品种下标（−1 = 不换）；20261102 ZJH 第 2 刀 P2（U1 / D3）：品种已并进配方——只认「不换」（−1、0、或装配定义里记着的那个），别的回品种号越界
    quint64   nPartNo = 0;                    // 件号（0 = 不知道）
};

// 20261010 ZJH 一次触发的完成
struct AsmCompletion {
    quint64             nReqId = 0;                                    // 请求号
    AsmRequest          req;                                           // 原请求
    vision::RunOutcome  outcome = vision::RunOutcome::Rejected;        // 运行器的结局
    bool                bOk = false;                                   // 判定
    AsmErr              eErr = AsmErr::None;                           // 错误码（bOk 时为 None）
    QString             strErr;                                        // 原因
    bool                bHasAxis = false;                              // 有目标轴位
    align::Axis3        axisOut;                                       // 目标轴位（计算 = 对位计算的；全流程 = 闭环最后一次的；20261013 ZJH Q9c-T4 拾取 = 抓取位姿）——虚拟 XYD
    bool                bHasStageAxes = false;                         // 20261011 ZJH Q4-T4 有实轴目标
    align::AxisVec      stageAxes;                                     // 20261011 ZJH Q4-T4 实轴目标（UVW 的 X1 / X2 / Y …；XYθ 时 = X / Y / D）——PLC 回复写它
    bool                bHasDev = false;                               // 有偏差 / 残差
    align::Pose         poseDev;                                       // 计算 = 产品偏差；复检 / 全流程 = 残差；20261013 ZJH Q9c-T4 拾取 = 料相对示教的偏差
    int                 nLoops = 0;                                    // 闭环次数
    quint64             nRunSeq = 0;                                   // 轮次号（对得上工步追踪）
    qint64              nTsMs = 0;                                     // 20261106 ZJH 现场简化 P4：中枢记下它的时刻（毫秒，自 1970；0 = 没有）——调机页「上次标定」与被拒的认先后
};

// 20261010 ZJH 运行口：中枢要的那一点运行器能力（生产里是 StationRunner，用例里是假的）
class IAsmRunPort {
public:
    virtual ~IAsmRunPort() = default;  // 20261031 ZJH 虚析构：经接口指针删除实现时能完整析构
    virtual bool requestRun(const vision::RunRequest& req, vision::RunReplyFn fn, QString* pErr) = 0;  // 20261031 ZJH 带临时参数请求跑一次工位，回复经 fn 在工位线程送回
    virtual void abortRequest(quint64 nReqId) = 0;  // 20261031 ZJH 中止指定请求号的那一次运行
};

// 20261031 ZJH 触发中枢：一个装配工位一个，统管发动作、借用、换品种与完成通知
class AsmTriggerHub {
public:
    // 20261010 ZJH pPort 借用（组合根保证活得比中枢久）
    AsmTriggerHub(std::shared_ptr<AsmRuntime> pRuntime, IAsmRunPort* pPort);

    // 20261010 ZJH 发一个动作：动作非法 → 未知命令；忙 → 忙；品种越界 → 品种号越界；运行器拒绝上膛 → 配置错。成功时 *pReqId 是请求号
    bool fire(const AsmRequest& req, quint64* pReqId, AsmErr* pErr, QString* pMsg);
    bool busy() const;                      // 有动作在跑
    // 20261012 ZJH Q6 精度体检（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §3、裁定 Q6-R2）：借用中枢——
    // 借出期间 fire 一律回忙并点名借用者（PLC 命令同样被拒），借用者在这期间直接用运行时的运动输出与位置端口走位、拍照；
    // 还了才恢复。动作在跑或已被别人借走时借不到（*pWhy 说原因）。不新增动作：新动作要改主干生成、PLC 命令字会被自动接受
    bool borrow(const QString& strWho, QString* pWhy);
    // 20261012 ZJH 评审 A-M2：借用者还回，认人——strWho 与借出时的名字（空 = 缺省「精度体检」）不一样就不放（不放掉别人的忙）；没借出时什么都不做
    void giveBack(const QString& strWho);
    QString borrower() const;               // 借用者（空 = 没借出）
    // 20261013 ZJH Q9c-T4 记抓取位（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3.5、裁定 Q9c-R5）：借中枢（动作在跑 / 已借出时拒）→
    // 读运动输出此刻的位姿 → 写进引擎变量当示教用的抓取位（落盘、记审计）→ 一定还。*pAxis 交回读到的位姿（可空）
    // 20261013 ZJH Q9c 评审 A-I2：*pCode（可空）给原因码——忙 Busy、没运动输出 / 非有限数 Config、读不到 CaptureFailed、没拾取段 SectionAbsent
    bool recordGrip(const QString& strWho, align::Axis3* pAxis, QString* pWhy, AsmErr* pCode = nullptr);
    // 20261013 ZJH Q9c 评审 A-I2：远程记抓取位（PLC 命令字 9、机器人请求 GRIP）——记下来、交回回复用的完成：
    // 成功时轴位 = 记下的位姿（转得到时带实轴，同动作 8 的回复口径），失败时错误码与原因；不跑工位、不进追踪
    AsmCompletion recordGripRemote(const QString& strWho);
    // 20261102 ZJH 第 2 刀 P2（U1）：换当前品种（selectProduct）去掉了——品种并进配方，换型走配方号
    void abort();                           // 中止在跑的动作（协作退出，回复「被中止」）
    // 20261029 ZJH 审核 A3-4：fire 抢到忙、还没交完工位的那一单也中止——交之前看见就不交（fire 回「被中止」），交的途中来的交完补一次

    // 20261106 ZJH 现场简化 P4（用户 11-06「全套流程执行应该是PLC触发控制」）：标定（动作 6）发下来时先核标定来源位置的 Mark 训没训——
    // 没训的当场拒、回错误码 20 并点名位置，平台不动（原来走到第一拍才拍照失败、回 4，PLC 看不出是模板的事）。
    // fn(位置工位, Mark 节点) 交回训过没有；**在 fire 的调用线程（PLC 轮询线程）上调**，实现只能读线程安全的缓存，不能碰方案。空 = 不核
    using MarkTrainedFn = std::function<bool(const QString& strPosStation, const QString& strNode)>;
    void setMarkTrainedFn(MarkTrainedFn fn);

    using CompletionFn = std::function<void(const AsmCompletion&)>;
    int addListener(CompletionFn fn);       // 返回登记号
    void removeListener(int nId);           // 20261031 ZJH 按登记号注销监听者
    AsmCompletion last() const;             // 最近一次完成
    // 20261106 ZJH 现场简化 P4：最近一次标定（动作 6）的结局——跑完的（同 last 那份）或 fire 当场拒掉的（请求号 0、结局 Rejected、带错误码与原因）。
    // 标定由 PLC 触发，调机页 ② 的状态行看它：PLC 发了 6 却没走位时说清为什么。nTsMs == 0 = 开机后还没发过标定
    AsmCompletion lastCalib() const;
    // 20261011 ZJH Q3-T1：最近成功的复检 / 全流程的残差（最旧在前，最多 kResidualHistory 个；A 面看板的贴合残差散点）
    static constexpr int kResidualHistory = 50;
    QVector<align::Pose> residualHistory() const;  // 20261031 ZJH 返回残差环的拷贝
    std::shared_ptr<AsmRuntime> runtime() const { return m_pRuntime; }  // 20261031 ZJH 运行时（共享）

private:
    void onReply(const vision::RunReply& reply);   // 工位线程：整理完成、放开忙、通知监听者

    std::shared_ptr<AsmRuntime>   m_pRuntime;          // 运行时
    IAsmRunPort*                  m_pPort;             // 运行口（借用）
    std::atomic<bool>             m_bBusy{false};      // 忙
    std::atomic<quint64>          m_nNextReq{0};       // 请求号计数
    mutable QMutex                m_mutex;             // 保护下面全部
    QString                       m_strBorrower;       // 20261012 ZJH Q6：借用者（空 = 没借出；借出时 m_bBusy 一直为真）
    AsmRequest                    m_reqRunning;        // 在跑的请求
    quint64                       m_nReqRunning = 0;   // 在跑的请求号（0 = 没有）
    quint64                       m_nFireSeq = 0;      // 20261029 ZJH 审核 A3-4：fire 抢到忙的次数（认「正在交出」的是哪一次）
    quint64                       m_nFiring = 0;       // 20261029 ZJH 审核 A3-4：抢到了忙、还没交完工位的那一次（0 = 没有）
    bool                          m_bAbortPending = false;   // 20261029 ZJH 审核 A3-4：那一次交完之前来了中止（待中止）
    AsmCompletion                 m_last;              // 最近一次完成
    AsmCompletion                 m_lastCalib;         // 20261106 ZJH 现场简化 P4：最近一次标定的结局（跑完或被拒）
    QVector<align::Pose>          m_vecResiduals;      // 20261011 ZJH Q3-T1：最近成功的复检 / 全流程的残差（最旧在前，至多 kResidualHistory）
    QHash<int, CompletionFn>      m_mapListeners;      // 监听者
    int                           m_nNextListener = 0;  // 登记号计数
    MarkTrainedFn                 m_fnMarkTrained;     // 20261106 ZJH 现场简化 P4：标定前核 Mark 训没训（空 = 不核）
};

// 20261010 ZJH 把一个 StationRunner 包成运行口
class AsmRunnerPort : public IAsmRunPort {
public:
    explicit AsmRunnerPort(vision::StationRunner* pRunner) : m_pRunner(pRunner) {}  // 20261031 ZJH pRunner 借用，由组合根保证寿命
    bool requestRun(const vision::RunRequest& req, vision::RunReplyFn fn, QString* pErr) override;  // 20261031 ZJH 转交运行器的 requestRun
    void abortRequest(quint64 nReqId) override;  // 20261031 ZJH 转交运行器的中止
private:
    vision::StationRunner* m_pRunner;   // 借用
};

}   // namespace quartz::assembly
