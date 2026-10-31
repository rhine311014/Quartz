#pragma once
// ============================================================================
// 20261012 ZJH Q9a-T4 机器人请求（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.6）：
// 机械手经文本通道请求视觉动作并收回结果——触发来源 Robot。照 AsmPlcPoller 的状态机与起停顺序：
//   自己一条线程取对端来的行；请求行「REQ <动作> [品种] [件号]」→ 中枢 fire（来源 Robot）→ 完成后在**自己线程上**回一行
//   （中枢回调在工位线程上，只记下，不写通道）：成功按 OK 模板、判 NG / 出错按 NG 模板（错误码数字）。
//   · 动作在跑时新来的请求当场回 NG（错误码「忙」），手上这一单照等；
//   · 起监听之前队列里已有的请求是启动期间到的（那时视觉还没就绪，不知道机械手还等不等）：不执行，逐条回 NG（错误码「被中止」），机械手重发即可；
//   · 拆工位先 quiesce（新请求回「被中止」）→ 中止中枢、等收尾 → stop（动作在跑：中枢已回完成照常回，没回就回「被中止」）；
//   · 不是请求关键字开头的行记日志、不回（对端的心跳、杂行）；关键字对、动作认不出回 NG（「未知命令」）。
// 线程：start / quiesce / stop 在控制线程上调；pollOnce 在监听线程上（用例可在停着时同步调）
// ============================================================================
#include "AsmLineIo.h"
#include "AsmRobotProtocol.h"
#include "AsmTriggerHub.h"

#include <QDateTime>
#include <QMutex>
#include <QString>
#include <atomic>
#include <functional>   // 20261029 ZJH 审核 A3-4：用例钩子
#include <thread>

namespace quartz::assembly {

// 20261012 ZJH 请求行的解析结果：是请求 / 不是请求关键字开头（对端的心跳、杂行）/ 关键字对但动作、数认不出
enum class AsmRobotReqParse { Ok, NotRequest, Bad, RecordGrip };
// 20261012 ZJH 解析「REQ <动作> [品种] [件号]」（分隔：空白、逗号、分号）。*pstrCmd 回显动作字段原样（认不出也照样回显，没有为空）；
// Bad 时 *pErr 说原因。动作：命令号 1–8 或名字（不分大小写；20261013 ZJH Q9c 加 PICKTEACH / TEACH = 7、PICK = 8）；品种 1 起、0 = 不换；件号无符号整数。
// 20261013 ZJH Q9c 评审 A-I2：GRIP 或 9 = 记抓取位（不是主干动作）——返回 RecordGrip（品种不换，件号照样回显）
AsmRobotReqParse asmRobotParseRequest(const AsmRobotReqDef& def, const QByteArray& line, AsmRequest* pOut, QString* pstrCmd, QString* pErr);
// 20261012 ZJH 成功回复：{x} {y} {rz} = 实轴目标（机械手平台 = 控制器坐标；没有实轴取虚拟轴位；都没有写 0）、{dx} {dy} {dd} = 偏差 / 残差、{loops}、{part}。
// 20261012 ZJH Q9a 评审 A-I4：偏差 / 残差按 devSign 换到与 x / y / rz 同一个坐标系（机械手平台 = 控制器轴向，见 asmControllerSign；别的平台 +1 照平台坐标）
QByteArray asmRobotFormatOk(const AsmRobotReqDef& def, const QString& strCmd, const AsmCompletion& c, const align::AxisSign& devSign = align::AxisSign{1, 1, 1});
// 20261012 ZJH NG 回复：{err} = 错误码数字（同 PLC）、{part} = 件号
QByteArray asmRobotFormatNg(const AsmRobotReqDef& def, const QString& strCmd, AsmErr eErr, quint64 nPartNo);

// 20261031 ZJH 机器人请求监听器：自己一条线程取请求行、交中枢、在本线程回结果
class AsmRobotListener {
public:
    // 20261012 ZJH pHub / pIo 借用（组合根保证活得比监听器久）
    // 20261012 ZJH Q9a 评审 A-I4：devSign = 回复里偏差 / 残差的轴向（机械手平台传控制器轴向，见 asmControllerSign）
    AsmRobotListener(AsmTriggerHub* pHub, IAsmLineIo* pIo, AsmRobotReqDef def, align::AxisSign devSign = align::AxisSign{1, 1, 1});
    ~AsmRobotListener();  // 20261031 ZJH 析构时停监听线程并等它退出，再摘掉中枢监听
    AsmRobotListener(const AsmRobotListener&) = delete;  // 20261031 ZJH 禁止拷贝：持有线程与中枢登记号
    AsmRobotListener& operator=(const AsmRobotListener&) = delete;  // 20261031 ZJH 禁止拷贝赋值

    bool start(QString* pErr);   // 起监听线程（已起返回 false）；起线程之前先把队列里启动期间到的请求回「被中止」（同步做完）
    void stop();                 // 停并等线程退出（幂等）；动作在跑时不一走了之（同 AsmPlcPoller::stop）
    void quiesce();              // 拆工位第一步：不再接新请求（新来的当场回「被中止」）
    void pollOnce(int nWaitMs = 0);   // 走一拍：手上那一单完成了就回；再取一行（最多等 nWaitMs）处理

    QString lastRequestText() const;   // 最近一次请求与回复（阶段板悬停用；没有 = 空）
    bool busy() const;                 // 手上有一单在等完成
    // 20261029 ZJH 审核 A3-4：只给用例——过了「拆工位中」检查、交中枢之前调一下（在这个窗口里造拆工位的时序；同 AsmIoListener）。生产不接
    void setBeforeFireForTest(std::function<void()> fn) { m_fnBeforeFire = std::move(fn); }

private:
    enum class Phase { Init, Idle, Busy };   // 20261012 ZJH 起监听第一拍 / 空闲 / 动作在跑
    void handleLine(const QByteArray& line);                              // 20261012 ZJH 一行对端来的
    void reply(const QByteArray& line, const QString& strWhat);          // 20261012 ZJH 回一行（记日志与最近一次）
    void replyNg(const QString& strCmd, AsmErr eErr, quint64 nPartNo, const QString& strWhat);   // 20261012 ZJH 回 NG（错误码）
    void replyCompletion(const AsmCompletion& c);                         // 20261012 ZJH 按完成回 OK / NG

    AsmTriggerHub*     m_pHub;                 // 20261012 ZJH 中枢（借用）
    IAsmLineIo*        m_pIo;                  // 20261012 ZJH 文本行读写（借用）
    AsmRobotReqDef     m_def;                  // 20261012 ZJH 请求关键字与回复模板
    align::AxisSign    m_devSign;              // 20261012 ZJH Q9a 评审 A-I4：回复里偏差 / 残差的轴向
    int                m_nListener = -1;       // 20261012 ZJH 中枢监听登记号
    Phase              m_phase = Phase::Init;  // 20261012 ZJH 状态机（只在监听线程上改；线程停了以后 stop 独占）
    quint64            m_nReqId = 0;           // 20261012 ZJH 在等的请求号
    QString            m_strCmd;               // 20261012 ZJH 在回复的那一单的动作（回显）
    QString            m_strReqText;           // 20261012 ZJH 那一单的请求原文（「最近一次」里写它）
    quint64            m_nPart = 0;            // 20261012 ZJH 那一单的件号（停机时回被中止要带上）
    int                m_nNotRequest = 0;      // 20261012 ZJH Q9a 评审 B-A6：收到不是请求的行累计几行（日志限频；只在监听线程上改）
    mutable QMutex     m_mutex;                // 20261012 ZJH 护下面四个
    bool               m_bHaveDone = false;    // 20261012 ZJH 中枢已完成、还没回
    AsmCompletion      m_done;                 // 20261012 ZJH 那一次完成
    QString            m_strLast;              // 20261012 ZJH 最近一次请求与回复
    std::atomic<bool>  m_bBusy{false};         // 20261012 ZJH 手上有一单
    std::thread        m_thread;               // 20261012 ZJH 监听线程
    std::atomic<bool>  m_bStop{false};         // 20261012 ZJH 停止旗
    std::atomic<bool>  m_bQuiesce{false};      // 20261012 ZJH 拆工位中，不接新请求
    std::function<void()> m_fnBeforeFire;      // 20261029 ZJH 审核 A3-4：用例钩子（空 = 不调；见 setBeforeFireForTest）
};

}   // namespace quartz::assembly
