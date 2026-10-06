#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段）：BV 语义层访问 PLC 的唯一入口——按 16 位字读写，带失败分类。
//
// 为什么 01 模块要自己定义这个接口、而不直接用 04 通信的 ICommChannel：
//   分层规则（TestSourceRules 的 mapAllow）不许 01 包含 04 的头。BV 语义层（寄存器地图、握手、MMVA）只认这里的
//   「读写 16 位字」，把它接到 04 通道的适配器放在组合根（10应用，P1-4）与测试里（TestBvGolden）。
//   这样语义层也能用内存版实现（TestBvLink）做穷举：每一帧的地址、字数、先后都看得见，不依赖网络时序。
//
// 失败分类 BvIoError 与 04 的 CommErrorKind 一一对应（适配器逐值映射），上层**只按分类**处置、绝不解析文案——
// 文案已经翻译过，换语言就判错。
//
// 线程：接口本身不规定线程；BvLink 只在一条线程（对位引擎线程）上调用它，实现可以是阻塞的。
// 阻塞上界（评审 R3 改准）：**一次**读写最长阻塞「请求时限 + 250 ms」（04 通道调用方一侧的等待；BV 口径 800 ms → 1050 ms，
//       通道时限上限 2000 ms → 2250 ms）。BvLink 的一个操作可能串起**多笔**：轮询 = 读 + 清零写；MMVA 推进一次 = 读 + 结束时清零写；
//       回复 = 帧数笔。所以引擎宿主的停止时限要按「笔数 ×（请求时限 + 250）」算，见 BvLink.h 文件头。
// ============================================================================
#include <QString>   // 失败原文（只供显示与日志）
#include <QVector>   // 字数组
#include <QtGlobal>  // quint16

namespace quartz::align {

// 20261005 ZJH 一次读写的失败分类（取值与 04 的 CommErrorKind 同名同义；不持久化，以后加值不影响兼容）
enum class BvIoError {
    None,       // 20261005 ZJH 成功
    LinkDown,   // 20261005 ZJH 链路不通：没连上 / 对端断开 / 写不出去
    Timeout,    // 20261005 ZJH 发出去了但请求时限内没收全应答（BV 的 800 ms 接收超时）
    PlcNak,     // 20261005 ZJH PLC 明确拒绝（基恩士 E0/E1…、MC 结束码非 0）
    Encode,     // 20261005 ZJH 我方编不出请求（地址 / 字数越界；本层整数化越界也归这里）
    Decode      // 20261005 ZJH 收到了一帧但格式不对（点数不符、非法数字）
};

// 20261005 ZJH 分类名：日志与用例失败信息用（英文标识符，不进界面，不翻译）
inline const char* bvIoErrorName(BvIoError eError) {
    switch (eError) {                                  // 20261005 ZJH 枚举全覆盖、不写 default：漏值时 /w44062 报出来
        case BvIoError::None:     return "None";       // 20261005 ZJH 成功
        case BvIoError::LinkDown: return "LinkDown";   // 20261005 ZJH 链路不通
        case BvIoError::Timeout:  return "Timeout";    // 20261005 ZJH 应答超时
        case BvIoError::PlcNak:   return "PlcNak";     // 20261005 ZJH PLC 拒绝
        case BvIoError::Encode:   return "Encode";     // 20261005 ZJH 编码失败
        case BvIoError::Decode:   return "Decode";     // 20261005 ZJH 解码失败
    }
    return "None";   // 20261005 ZJH 兜底：上面已全覆盖，这行只为消掉「不是所有路径都返回值」
}

// 20261005 ZJH 字读写接口。地址一律是**绝对字地址**（B + 偏移已由调用方算好；T 等绝对区原样）。
// 约定：
//   · 一次调用 = 一笔「请求 → PLC 应答」事务，**绝不重发**（BV 寄存器协议读写都不重发，C-03）；
//   · 失败时写 *pError（可空）与 *pMsg（可空，已翻译的原文，只供显示），成功时写 None、不动 *pMsg；
//   · readWords 成功时 *pOut 恰好 nCount 个字（字数不符的应答由实现判为 Decode 失败）；
//   · writeWords 成功 = 收到 PLC 的写成功应答（基恩士 OK / MC 结束码 0）。
class IBvWordIo {
public:
    virtual ~IBvWordIo() = default;  // 20261005 ZJH 经接口指针销毁实现

    // 20261005 ZJH 读 nAddr 起 nCount 个 16 位字。被 PLC 拒绝（E 码）只算这一笔失败，**不**补发任何报文
    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, BvIoError* pError, QString* pMsg) = 0;
    // 20261005 ZJH 写 nAddr 起 vecWords.size() 个 16 位字（一帧）
    virtual bool writeWords(int nAddr, const QVector<quint16>& vecWords, BvIoError* pError, QString* pMsg) = 0;

    // 20261005 ZJH 评审 R3：读，且被 PLC 拒绝时允许通道按协议补发「开链路」（串口 62 收到 E1 → 发 CR、收 CC），本笔仍失败。
    // BV 只在**轮询读指令块**时这样做（VA.cpp:6856-6883 在 ReceiveCommPlcReg 里）；MMVA 等到位读收到 E1 只按「本轮没读到」继续等
    // （VA.cpp:40085-40107），读轴位收到 E1 只算失败。缺省实现等同 readWords（没有开链路这回事的实现，如内存版）
    virtual bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, BvIoError* pError, QString* pMsg) {
        return readWords(nAddr, nCount, pOut, pError, pMsg);   // 20261005 ZJH 缺省：与普通读相同
    }

    // 20261005 ZJH 评审 R1/R2：BV 心跳里的 ReOpenComm（BVA.cpp:30864-30866）——上一笔超时之后一直没恢复，就把链路关掉重开。
    // 由 BvLink::heartbeat 在到期时调用（只在两条指令之间，指令执行中与 MMVA 等待中从不调用）；实现应只投递、不阻塞。
    // 缺省什么都不做（内存版；或超时当场就断链重连的通道）
    virtual void reopenIfFaulted() {}
};

}  // namespace quartz::align
