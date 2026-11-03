#pragma once
// ============================================================================
// 20261005 ZJH 内核访问 PLC 的唯一入口——按 16 位字读写，带失败分类。
// 20261102 ZJH 决定 U2 删 BV（用户决定 D3：名字去掉「Bv」）：原为 对位/协议/IBvWordIo.h 的 align::IBvWordIo / BvIoError，
// BV 协议层删除后搬到运行时库、改名 vision::IWordIo / WordIoError；只给 BV 协议层用的「被拒补发开链路的读」与「心跳重开链路」两个入口随之删除。
// 使用方：装配工位的 PLC 运动输出（AsmPlcMotion / AsmCyclicMotion）与 PLC 命令字轮询（AsmPlcPoller）、产线控制块（LineControlBlock）。
//
// 为什么 01 模块要自己定义这个接口、而不直接用 04 通信的 ICommChannel：
//   分层规则（TestSourceRules 的 mapAllow）不许 01 包含 04 的头。内核只认这里的「读写 16 位字」，
//   把它接到 04 通道的适配器放在组合根（10应用 ChannelWordIo）；用例用内存版实现，每一帧的地址、字数、先后都看得见。
//
// 失败分类 WordIoError 与 04 的 CommErrorKind 一一对应（适配器逐值映射），上层**只按分类**处置、绝不解析文案——
// 文案已经翻译过，换语言就判错。
//
// 线程：接口本身不规定线程；实现可以是阻塞的。
// 阻塞上界：**一次**读写最长阻塞「请求时限 + 250 ms」（04 通道调用方一侧的等待；通道时限上限 2000 ms → 2250 ms）。
// ============================================================================
#include <QString>   // 失败原文（只供显示与日志）
#include <QVector>   // 字数组
#include <QtGlobal>  // quint16

namespace quartz::vision {

// 20261005 ZJH 一次读写的失败分类（取值与 04 的 CommErrorKind 同名同义；不持久化，以后加值不影响兼容）
enum class WordIoError {
    None,       // 20261005 ZJH 成功
    LinkDown,   // 20261005 ZJH 链路不通：没连上 / 对端断开 / 写不出去
    Timeout,    // 20261005 ZJH 发出去了但请求时限内没收全应答
    PlcNak,     // 20261005 ZJH PLC 明确拒绝（基恩士 E0/E1…、MC 结束码非 0）
    Encode,     // 20261005 ZJH 我方编不出请求（地址 / 字数越界；整数化越界也归这里）
    Decode      // 20261005 ZJH 收到了一帧但格式不对（点数不符、非法数字）
};

// 20261005 ZJH 字读写接口。地址一律是**绝对字地址**（基址 + 偏移已由调用方算好）。
// 约定：
//   · 一次调用 = 一笔「请求 → PLC 应答」事务，**绝不重发**；
//   · 失败时写 *pError（可空）与 *pMsg（可空，已翻译的原文，只供显示），成功时写 None、不动 *pMsg；
//   · readWords 成功时 *pOut 恰好 nCount 个字（字数不符的应答由实现判为 Decode 失败）；
//   · writeWords 成功 = 收到 PLC 的写成功应答（基恩士 OK / MC 结束码 0）。
class IWordIo {
public:
    virtual ~IWordIo() = default;  // 20261005 ZJH 经接口指针销毁实现

    // 20261005 ZJH 读 nAddr 起 nCount 个 16 位字。被 PLC 拒绝（E 码）只算这一笔失败，**不**补发任何报文
    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, WordIoError* pError, QString* pMsg) = 0;
    // 20261005 ZJH 写 nAddr 起 vecWords.size() 个 16 位字（一帧）
    virtual bool writeWords(int nAddr, const QVector<quint16>& vecWords, WordIoError* pError, QString* pMsg) = 0;
};

}  // namespace quartz::vision
