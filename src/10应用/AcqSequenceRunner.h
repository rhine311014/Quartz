#pragma once
// ============================================================================
// 20261014 ZJH Q10c-T2 采集序列执行器（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §3–§4，裁定 Q10c-R2 / R3 / R4 / R8）。
//
// 一次执行：序列的每条通道一个任务（专用线程池，不与 Q10a 的触发线程池混用——通道会在延时 / 屏障上阻塞），通道内按序：
//   参数集（通道开头逐项写入，先记回滚值）→ SetParameter / SetLight（先记回滚值再写，ExcludeFromRollback 的不记）/ Delay（条件变量等，看停止）/
//   Barrier（同名会合：第 k 次配第 k 次）/ AcquireImage（回调调用方上膛 → 戳 → 等这台相机「帧时刻 ≥ 戳前时刻」的一帧）。
// 有通道失败 / 被停 / 整次截止：放开全部等待（屏障、延时），别的通道在下一个动作前收手，整次失败（裁定 Q10c-R4）。
// 收尾（成败都走）：全部通道都收手之后，逐条通道按逆序回滚它记下的参数与光源（MERLIC「每次执行序列后」——不是每条通道走完就回滚：
// 光源通道先走完就关灯，会在相机拍之前把灯灭掉）。
// 设备经 IAcqDevices 访问（用例换假设备；产线用 AssemblerAcqDevices 接装配器）。本类不碰工位、不复制帧。
// ============================================================================
#include "AcqSequence.h"   // 序列模型

#include <QMap>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QVector>
#include <atomic>
#include <functional>
#include <mutex>

namespace quartz::app {   // 20261014 ZJH 应用层

class SolutionAssembler;   // 20261014 ZJH 前置声明：产线设备访问只存指针

// 20261014 ZJH Q10c-T3 从方案取一条序列的执行模板：序列本身 + 各相机的参数集与方案参数值（CameraSpec 口径）。
// 序列没有 / 读不出 / 有问题（acqSequenceProblemsIn 非空）/ 相机段读不出时返回假并写 *pErr（点名）。不填调用方每拍才知道的项（基本相机、超时、回调）
struct AcqRunInput;
// 20261014 ZJH 评审 B-I4：mapIoLights = 装配好的 IO 设备的光源路数（给了才核光源通道上限）
bool acqRunInputOf(const vision::Solution& sol, const QString& strName, AcqRunInput* pOut, QString* pErr, const QMap<QString, int>& mapIoLights = {});

// 20261014 ZJH 执行器要的设备操作（全部可在任意线程调、同一台设备同一时刻只有一条通道在调）。bStop 为真时尽快返回假
class IAcqDevices {
public:
    virtual ~IAcqDevices() = default;   // 20261014 ZJH 接口：经基类指针析构
    // 20261014 ZJH 读相机参数当前值（记回滚值用）
    virtual bool readParam(const QString& strCamera, const QString& strKey, QString* pValue, const std::atomic<bool>& bStop, QString* pErr) = 0;
    // 20261014 ZJH 写相机参数（即时、不进重连回放副本）
    virtual bool writeParam(const QString& strCamera, const QString& strKey, const QString& strValue, const std::atomic<bool>& bStop, QString* pErr) = 0;
    // 20261014 ZJH 软触发一次；成功写 *pnTrigUs = 戳之前那一刻（主机单调时钟）
    virtual bool trigger(const QString& strCamera, const std::atomic<bool>& bStop, qint64* pnTrigUs, QString* pErr) = 0;
    // 20261014 ZJH 等这台相机一帧「帧时刻 ≥ nSinceUs」到主机（陈帧不算，裁定 Q10c-R8）；到了写 *pnFrameUs
    virtual bool waitFrame(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>& bStop, qint64* pnFrameUs, QString* pErr) = 0;
    // 20261014 ZJH 读 / 写一路光源亮度
    virtual bool readLight(const QString& strDevice, int nChannel, int* pLevel, QString* pErr) = 0;
    virtual bool writeLight(const QString& strDevice, int nChannel, int nLevel, QString* pErr) = 0;   // 20261014 ZJH 设一路光源亮度
};

// 20261014 ZJH 每张图戳之前回调调用方（端口给这张图的位置工位上膛）；返回假 = 这张失败（*pErr 说原因）
using AcqBeforeAcquireFn = std::function<bool(const QString& strCamera, const QString& strImage, QString* pErr)>;
// 20261014 ZJH 外部收场条件（端口正在关门等）：执行中每片问一次，真 = 同被停
using AcqHaltFn = std::function<bool()>;

// 20261014 ZJH 一次执行的输入
struct AcqRunInput {
    vision::AcqSequence seq;                                         // 序列（调用方已校验可用）
    QStringList lstBasicCameras;                                     // 本拍要拍、序列里没有通道的相机：各补一条「采一张、图像名空」的通道（= 基本序列）
    QMap<QString, QMap<QString, QMap<QString, QString>>> mapParamSets;   // 相机 → 参数集名 → {参数 → 值}（CameraSpec::mapParamSets）
    QMap<QString, QMap<QString, QString>> mapSolutionFeatures;       // 相机 → 方案 features（回滚值读不出时用）
    int nImageTimeoutMs = 1000;                                      // 单张：戳之后等帧的上限
    int nTotalTimeoutMs = 10000;                                     // 整次截止（含延时、屏障等待；≤0 = 不设）
    AcqBeforeAcquireFn fnBeforeAcquire;                              // 每张戳之前的回调（空 = 不回调）
    AcqHaltFn          fnHalt;                                       // 外部收场条件（空 = 只看停止标志）
};

// 20261014 ZJH 一张图的结果
struct AcqImageResult {
    QString strCamera;       // 相机
    QString strImage;        // 图像名（基本通道为空）
    bool    bOk = false;     // 帧到了
    qint64  nTrigUs = 0;     // 戳之前那一刻（没戳 = 0）
    qint64  nFrameUs = 0;    // 帧到主机的时刻（没到 = 0）
    QString strErr;          // 没成的原因
    // 20261014 ZJH 评审 A-M3：没成是因为整次已被放开（别的通道失败 / 被停 / 截止连带的）——调用方报原因时用整次的原因、不用这张自己的
    bool    bReleased = false;
};

// 20261014 ZJH 评审 A-M4 / B-m3：一项回滚（参数或光源的原值，与序列写进去的值）。回滚没回成的留到下一次开跑前补写：
// 那时设备还停在序列写的值上才补（被人改过就不动，以人为准）
struct AcqUndoItem {
    bool    bLight = false;   // 真 = 光源，假 = 相机参数
    QString strDevice;        // 相机名 / IO 设备名
    QString strKey;           // 参数名（光源不用）
    QString strOld;           // 参数原值（光源不用）
    QString strSet;           // 序列写进去的参数值（光源不用）
    int     nChannel = 0;     // 光源通道
    int     nOldLevel = 0;    // 光源原亮度
    int     nSetLevel = 0;    // 序列设的亮度
};

// 20261014 ZJH 一次执行的结果
struct AcqRunResult {
    bool                    bOk = false;      // 全部通道走完、全部图到了
    QString                 strErr;           // 失败原因（第一个让整次停下的原因，点名通道与动作）
    QVector<AcqImageResult> vecImages;        // 每张图（序列通道按通道、动作顺序，基本通道排在后面；没走到的图不在里面）
    qint64                  nElapsedUs = 0;   // 整次耗时（含回滚）
    QStringList             lstRollbackErrs;  // 回滚失败的（不改成败，单独报）
};

// 20261014 ZJH 采集序列执行器
class AcqSequenceRunner {
public:
    explicit AcqSequenceRunner(IAcqDevices* pDevices = nullptr);   // 缺省设备访问（不拥有，须活得比本对象久；可空，用按次传设备的 run）
    ~AcqSequenceRunner();                                // 等线程池里的任务全部收尾
    AcqSequenceRunner(const AcqSequenceRunner&) = delete;   // 20261014 ZJH 持线程池与补写表：不拷贝
    AcqSequenceRunner& operator=(const AcqSequenceRunner&) = delete;   // 20261014 ZJH 同上

    // 20261014 ZJH 执行一次：阻塞到全部通道收尾（含回滚）。bStop 在执行中被置真 → 放开全部等待、整次失败（被停）
    AcqRunResult run(const AcqRunInput& in, const std::atomic<bool>& bStop);
    // 20261014 ZJH 同上，这一次用 pDevices（位置端口每拍按此刻的装配器造一个）
    AcqRunResult run(IAcqDevices* pDevices, const AcqRunInput& in, const std::atomic<bool>& bStop);
    // 20261014 ZJH 评审 A-M4：等着下一次开跑前补写的回滚项有几条（用例与诊断）
    int pendingUndoCount() const;
    // 20261014 ZJH 评审 A-I2：回滚的总预算（毫秒）。超了、或被停 / 外部收场时，剩下的每项只试一片（锁忙不等），没回成的进回滚失败表与补写表
    static constexpr int kRollbackBudgetMs = 2000;

private:
    IAcqDevices* m_pDevices = nullptr;   // 设备访问
    QThreadPool  m_pool;                 // 通道线程池（专用、线程常驻）
    std::mutex   m_poolMutex;            // 护「按在途通道数加线程上限 + 启动任务」（评审 A-I3：两者在同一把锁里，并发的两次执行不会有通道排队）
    std::atomic<int> m_nLanesInFlight{0};   // 20261014 ZJH 评审 A-I3：在途通道数（启动时加、通道收尾时减）
    mutable std::mutex m_undoMutex;      // 20261014 ZJH 评审 A-M4：护 m_vecPendingUndo
    QVector<AcqUndoItem> m_vecPendingUndo;   // 20261014 ZJH 评审 A-M4：上一次没回成、等下一次开跑前补写的回滚项
};

// 20261014 ZJH 产线的设备访问：接装配器（控制锁 ≤50 ms 一片地试、片间看停止；触发走 triggerCameras 单台；等帧走帧到达通知；光源走 IO 设备）
class AssemblerAcqDevices : public IAcqDevices {
public:
    AssemblerAcqDevices(SolutionAssembler* pAssembler, int nLockWaitMs);   // 装配器（不拥有）、控制锁总等待
    bool readParam(const QString& strCamera, const QString& strKey, QString* pValue, const std::atomic<bool>& bStop, QString* pErr) override;   // 20261014 ZJH 经控制锁读（锁忙按片再试）
    bool writeParam(const QString& strCamera, const QString& strKey, const QString& strValue, const std::atomic<bool>& bStop, QString* pErr) override;   // 20261014 ZJH 经控制锁在线写（不进回放副本）
    bool trigger(const QString& strCamera, const std::atomic<bool>& bStop, qint64* pnTrigUs, QString* pErr) override;   // 20261014 ZJH 单台软触发、交回戳前时刻
    bool waitFrame(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>& bStop, qint64* pnFrameUs, QString* pErr) override;   // 20261014 ZJH 等帧到达看板
    bool readLight(const QString& strDevice, int nChannel, int* pLevel, QString* pErr) override;   // 20261014 ZJH IO 插件直调
    bool writeLight(const QString& strDevice, int nChannel, int nLevel, QString* pErr) override;   // 20261014 ZJH IO 插件直调

private:
    SolutionAssembler* m_pAsm = nullptr;   // 装配器
    int                m_nLockWaitMs = 1000;   // 控制锁总等待
};

}   // namespace quartz::app
