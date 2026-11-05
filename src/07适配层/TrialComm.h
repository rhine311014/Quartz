#pragma once
// 20260927 ZJH ③（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：本地试跑的通信替身。
//
// 【为什么在通信这一层拦】本地试跑（编辑器试跑 / 运行到此 / 只跑本节点、节点设置窗口、图集批跑）原先从不给
// RunContext::pComm 赋值，PLC 写 / 发送结果 / PLC 读判空返回 Failed、报「本方案未配置通信」——方案明明配了通信也这么报，
// 整条试跑判 NG、报文看不到。现在由本地执行器每一轮在栈上放一个 TrialCommAccess 注入 rc.pComm：
//   · 写、发一律**拦下**：先按产线同口径校验（通道不存在、从站不发字节、映像越界、协议编不出报文——文案来自通信层同一段代码，
//     见 ICommDryRun），通过就返回成功、把「本来要发什么」记下来带回界面；不通过照产线原文返回失败。
//   · 读在拦截模式下一律**失败**（先过同一道校验，通道名写错照产线原文报）：任何「占位读」都会经单跑复用旧表、
//     图集统计定限、真发写出变成真数（设计评审阻断项）——宁可这一节点判失败、原因写对。
//   · 真发（编辑器会话级开关打开、用户手点、产线停着）：能主动去连的主站通道（tcpClient / serial）走试跑自有的真通道池；
//     从站与监听型主站仍只拦截（开监听会与产线抢端口，PLC 读的也是产线进程的映像）。
// 一个出口拦住所有经 ICommAccess 的算子（含将来的第三方插件），算子与插件 ABI 零改动。
//
// 【拦不住的】不走 ICommAccess 的副作用：形状匹配训练写资产（试跑今天就会写）、将来的存图节点（第 ① 项另立出口约定）。
// 「只预览」的定义是：拦**经通信出口的对外输出**。
//
// 分层：本文件只依赖 QtCore + abi（07适配层 的规矩）；校验的实现在 04通信（CommDryRun），由组合根（10应用）包成 ICommDryRun 注入。
#include "ICommAccess.h"

#include <QByteArray>
#include <QSet>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <atomic>
#include <functional>
#include <memory>

namespace quartz::ui {

// 20260927 ZJH 一条经通信出口的调用：拦下的、真发的、没读的，都记一条（空写 / 空发产线不发字节，不记）
struct TrialOutput {
    enum class Kind { WriteWords, SendBytes, ReadWords, TriggerStation };   // 20261011 ZJH Q2d：TriggerStation = 触发工位（试跑只记录、不触发）
    Kind             kind = Kind::WriteWords;   // 哪种调用
    QString          strNode;                   // 哪个节点调的（引擎的「节点开始」回调给）
    QString          strChannel;                // 通道名（算子参数里写的原样）
    int              nAddress = 0;              // 写 / 读的起始地址（发字节没有地址，留 0）
    int              nCount = 0;                // 读：请求的字数（写的字数就是 words.size()）
    QVector<quint16> words;                     // 写：要写的字；真读成功时：读回的字
    QByteArray       bytes;                     // 发：会上线的字节（协议套壳之后的，ASCII 模板的起止符与校验都在里面）
    bool             bLive = false;             // 真的走了通道（真发模式下的主站）；假 = 拦下 / 没读
    bool             bOk = true;                // 给算子的返回值：拦下且校验通过、真发成功为真；校验不过、没读、真发失败为假
    QString          strNote;                   // 为什么只拦截（「从站通道：试跑不开监听」「真发已关闭」…）；普通拦截为空
    QString          strError;                  // bOk 为假时交给算子的原因（算子原样写进节点报错）
    quint64          nPartNo = 0;               // 20261011 ZJH Q2d：触发工位——本来要按哪个件号触发（strChannel 装目标工位名）
};

// 20260927 ZJH 给人看的文字（结果页、提示、审计共用一套说法）：
// 字表列前 nMax 个（十进制、逗号分隔，超出报总数）；字节里可打印 ASCII 原样、控制符转义成 \r \n \xNN（起止符与校验要看得见）
// 20260930 ZJH P6f：bForAudit 真 = 超长后缀用中文原文（进审计）；假 = 当前界面语言（上屏）
QString trialWordsText(const QVector<quint16>& words, int nMax, bool bForAudit = false);
QString trialBytesText(const QByteArray& bytes, int nMax, bool bForAudit = false);  // 20261031 ZJH 字节列前 nMax 个，控制符转义（规则见上）
// 一条记录一行，如「通道 plc1 写地址 100 共 2 字：1,2（拦下，未发送）」
QString describeTrialOutput(const TrialOutput& out);
// 一轮试跑的通信小结（提示区尾句、清单底部、节点设置窗口共用）：「拦下 2 条输出（未发送）」「已发出 1 条（真发）」，
// 两样都有用「、」连起来；只数写与发（读失败已经是节点报错，不在这里重复）。什么都没有返回空串
QString trialOutputsSummary(const QVector<TrialOutput>& vecOutputs);
// 20260929 ZJH ③ 修复（TRIAL-PA-3）：一轮里上了真通道的写 / 发（读不算：不改 PLC 的状态），给作废提示用——
// 全成功「已真发 N 条」；有失败的「真发尝试 N 条（成功 S 条，其余未确认）」（失败的也可能已上线，见 describeTrialOutput）；一条都没有返回空串
QString trialLiveSentText(const QVector<TrialOutput>& vecOutputs);

// 20260927 ZJH 只校验、不发送。实现（04通信::CommDryRun）按通道类型走**产线那几行代码**，报错文案一字不差。
// 线程：一次试跑内只在试跑工作线程上用；每次请求新建一份（从站的试跑映像会被写），不跨请求共享
class ICommDryRun {
public:
    virtual ~ICommDryRun() = default;  // 20261031 ZJH 虚析构：经基类智能指针删具体校验件
    // 通道在不在。不在时 pErr 写产线原文（列出本方案全部通道；comm 段为空时说「没有定义任何通道」）
    virtual bool hasChannel(const QString& strChannel, QString* pErr) const = 0;
    // 这条通道试跑能不能真发：只有主动去连的主站（tcpClient / serial）。不能时 pWhyNot 写给人看的原因
    virtual bool liveCapable(const QString& strChannel, QString* pWhyNot) const = 0;
    // 写字：空字表与产线一样直接成功；编不出报文 / 越界时返回假并写产线原文
    virtual bool checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) = 0;
    // 发字节：pWire 回填真正会上线的字节（协议套壳后）；从站通道与产线一样恒失败；主站空载荷直接成功、pWire 为空
    virtual bool checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) = 0;
    // 读字：只校验这次读产线上能不能发得出去（数量、地址、编码），不产出数据
    virtual bool checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr) = 0;
};

// 20260927 ZJH 真发的撤销令牌。编辑器与每个真发请求各持一份 shared_ptr：复位（产线启动、换型、换人、切工位、关开关、超时撤防）
// 时**先**置 bRevoked 再丢池引用——在途的那一轮之后的通信调用全部改走拦截，不再碰真通道；nInFlight 是此刻正在真通道上的调用数，
// 程序退出前等它归零（审计要在日志停掉之前写出去）
struct TrialLiveGate {
    std::atomic_bool bRevoked{false};   // 已撤销：之后的调用一律拦截
    std::atomic_int  nInFlight{0};      // 正在真通道上的调用数
};

// 20260927 ZJH 真发审计的出口：(操作人, 做了什么, 从, 到)。缺省写 Logger 的审计流；用例注入一个收集器
using TrialAuditFn = std::function<void(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo)>;

// 20260927 ZJH 一次试跑的通信安排：由请求方（编辑器 / 节点设置窗口 / 批跑）按组合根注入的提供者组好，随请求交给执行器
struct TrialCommPlan {
    std::shared_ptr<ICommDryRun>      pDryRun;    // 空 = 没注入提供者（单测 / 旧路径）→ rc.pComm 留空，行为与改动前一致
    std::shared_ptr<abi::ICommAccess> pLive;      // 非空 = 这一轮允许真发（只交给能主动去连的主站）；拦截模式为空
    std::shared_ptr<TrialLiveGate>    pGate;      // 与 pLive 成对：复位时置 bRevoked；pLive 为空时可空
    QString                           strActor;   // 派工那一刻的操作人（审计记在他头上——中途换人也不记错）
    TrialAuditFn                      fnAudit;    // 真发审计出口；空 = 写 Logger::instance().audit
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：这一轮可以真发的节点——只运行本节点 = 它自己，运行到此 = 它与它的上游；
    // 空 = 不限（试跑一帧整条）。范围外的写 / 发只拦截并注明（同一轮顺带跑到的并行支路、执行器退化后多跑的节点）；读不改 PLC 状态，不受限。
    // 执行器按**请求**（退化之前）算好填进来，请求方不用管
    QSet<QString>                     setLiveNodes;
};

// 20260927 ZJH 这一轮是谁发起的：只有用户手点（试跑一帧 / 运行到此 / 只跑本节点）才可能真发；改参自动重跑、节点设置窗口、
// 图集批跑一律是 Auto。缺省 Auto——漏传参数时站在安全一侧
enum class TrialOrigin { Auto, User };
enum class TrialCommMode { Intercept, Live };  // 20261031 ZJH 这一轮的模式：只拦截，或真发

// 20260927 ZJH 这一轮用哪种模式（纯函数，有真值表用例）：手点 + 开关开着 + 产线没在跑 + 不是从机进程，四个同时成立才真发
TrialCommMode decideTrialComm(TrialOrigin origin, bool bLiveSwitchOn, bool bProductionRunning, bool bSlaveProcess);

// 20260927 ZJH ③ P3：请求方（编辑器 / 节点设置窗口 / 图集批跑）向组合根要校验件的取法——每次试跑请求调一次，新建一份
using TrialDryRunFn = std::function<std::shared_ptr<ICommDryRun>()>;
// 20260927 ZJH ③ P3：打开「试跑真发」时组合根交回来的：试跑自有的真通道池，以及它的状态一句话
struct TrialLiveHandle {
    std::shared_ptr<abi::ICommAccess>            pAccess;    // 空 = 没打开（原因写在 pErr）
    std::function<QString(bool* pbAllConnected)> fnStatus;   // 「主站 N 条 / 已连 M 条（未连：…）」（当前界面语言，上屏）
    std::function<QString()>                     fnStatusAudit;   // 20260930 ZJH P6f：同一句的中文原文，进审计（裁定 P6-g）；空 = 用 fnStatus
};
using TrialLiveOpenFn = std::function<TrialLiveHandle(QString* pErr)>;  // 20261031 ZJH 打开「试跑真发」的取法，打不开时原因写进 pErr

// 20260927 ZJH ③ P3：组一次试跑的通信安排（纯函数，有用例）。fnDryRun 空 = 没注入（单测 / 旧路径）→ 整个安排为空，
// 执行器照旧不注入；pLive 只在 decideTrialComm 判真发时才放进去（开关开着 = pLive 非空），连同撤销令牌与操作人
TrialCommPlan makeTrialPlan(TrialOrigin origin, const TrialDryRunFn& fnDryRun, const std::shared_ptr<abi::ICommAccess>& pLive,
                            const std::shared_ptr<TrialLiveGate>& pGate, bool bProductionRunning, bool bSlaveProcess, const QString& strActor);

// 20260927 ZJH 注入 rc.pComm 的替身。执行器每一轮在栈上建一个：记录只属于这一轮
class TrialCommAccess final : public abi::ICommAccess {
public:
    TrialCommAccess(TrialCommPlan plan, QString strStation);  // 20261031 ZJH 接过这一轮的通信安排与工位名

    // 引擎的「节点开始」回调调它：之后的通信调用都记在这个节点名下
    void setNode(const QString& strNode) { m_strNode = strNode; }
    // 这一轮记下的全部调用（按发生先后）
    const QVector<TrialOutput>& outputs() const { return m_vecOutputs; }

    // 20261031 ZJH 读字：先过同一道校验，能真读才读，否则判失败、不给占位值
    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) override;
    // 20261031 ZJH 写字：先按产线口径校验，过了拦下记一条，能真发时走真通道并当场记审计
    bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override;
    // 20261031 ZJH 发字节：校验后记下上线字节，能真发时走真通道并当场记审计
    bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) override;
    // 20261011 ZJH Q2d：触发工位——试跑**绝不**真触发（真发开关也不放行：触发别的工位不在「试跑真发」的范围里），只记「本来要触发谁」
    bool triggerStation(const QString& strStation, quint64 nPartNo, QString* pErr) override;
    // 20261101 ZJH P2-4：方案的通道表里有没有这条——问校验件（与产线同一张表）；没有校验件答「在」（不知道，算子保留原话）
    bool hasChannel(const QString& strChannel) override;

private:
    // 这一条通道这一刻能不能走真通道；不能时 pNote 写原因（从站 / 监听型主站 / 真发已关闭 / 不在这次点的范围里），纯拦截模式下为空。
    // bOutput 真 = 写 / 发（受真发范围限制）；读不改 PLC 状态，不受范围限制
    bool liveFor(const QString& strChannel, QString* pNote, bool bOutput) const;
    // 记一条并按记录的结论回填算子的错误文案，返回给算子的值
    bool record(TrialOutput out, QString* pErr);
    // 真发之后当场写一条审计（在试跑工作线程上；不依赖结果送回界面线程——程序退出、结果作废时字已经发出去了）
    void auditLive(const TrialOutput& out) const;

    TrialCommPlan        m_plan;         // 这一轮的通信安排
    QString              m_strStation;   // 工位名（审计与记录用）
    QString              m_strNode;      // 当前正在跑的节点
    QVector<TrialOutput> m_vecOutputs;   // 这一轮的记录
};

}   // namespace quartz::ui
