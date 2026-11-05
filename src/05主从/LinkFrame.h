#pragma once
// 20260913 ZJH HC6-T2：主从链路的帧格式（架构文档 §8.4）。
//
//   magic "QZLK"(4) | ver u16 | type u16 | seq u32 | len u32 | payload(len) | crc32(4)
//   全部多字节字段用**大端**（网络字节序）；CRC 覆盖 ver 起到 payload 末尾，不含 magic 本身。
//
// 格式是文档定死的，本文件真正在做的是**健壮性**——一条 7×24 的链路上，网线抖一下、
// 对端半路重启、有人往端口上灌垃圾，都是迟早会发生的事。四条决定写在这里：
//
// **① 损坏后向前扫 magic 重新对齐**，不是把链路判死。重连的代价远大于丢一帧。
// **② 长度字段是从线上来的不可信数据**：超过 kMaxPayload 时**在分配之前**就拒掉。
//    先按它分配再校验的话，一个坏字节就能把进程打爆。
// **③ 版本不认识的帧精确跳过**而不是扫 magic：前 16 字节的布局跨版本稳定，所以长度可信，
//    跳得准、后面那帧一个字节不丢。这是将来主从两端版本不一致时不至于整条链路瘫痪的前提。
// **④ CRC-32 用公开的 IEEE 多项式并用标准向量钉住**（"123456789" → 0xCBF43926）。
//    自创一份校验算法的话，跟任何别的实现都不通，而且要到联机那天才发现。
#include <QByteArray>
#include <QtGlobal>

namespace quartz::link {

// 20260913 ZJH 消息集（架构文档 §8.5）。值一旦发布就不能改——线上的对端可能是老版本
enum class LinkMsgType : quint16 {
    Hello        = 1,    // 主 → 从：协议/软件/HALCON 版本 + 口令
    HelloAck     = 2,    // 从 → 主：同上，外加本机工具插件清单
    PushFlow     = 3,    // 主 → 从：工位名 + Flow JSON + 版本戳
    SetParam     = 4,    // 主 → 从：工位 + 节点 + 键 + 值
    Trigger      = 5,    // 主 → 从：工位 + 件号 + 主机时间戳
    Control      = 6,    // 主 → 从：Start / Stop / SwitchProduct
    RequestImage = 7,    // 主 → 从：工位 + 帧号 + 压缩质量
    TimeSync     = 8,    // 主 → 从：t1
    TimeSyncAck  = 9,    // 从 → 主：t2、t3
    Heartbeat    = 10,   // 从 → 主：队列统计、帧率、相机在线、方案版本、触发计数
    RunRecord    = 11,   // 从 → 主：一次运行的结果
    Alarm        = 12,   // 从 → 主：级别、模块、文本
    ImageChunk   = 13,   // 从 → 主：帧号、分片序号、总片数、字节
    Ack          = 14,   // 双向：seq、结果、错误文本
    // 20260914 ZJH HC9：追加在末尾，既有值一个不动（老版本收到不认识的类型会原样拒绝，
    // 不会误当成别的消息）。硬触发从机的件号对齐靠它：主机说「你下一次触发是第 N 件」
    PartBase     = 15,   // 主 → 从：工位 + 下一件的件号
};

// 20261031 ZJH 一帧解出来或要编出去的内容，头部的长度与 CRC 由编解码负责
struct LinkFrame {
    static constexpr quint16 kProtocolVersion = 1;                 // 20261031 ZJH 当前协议版本，解析器只认这个版本
    static constexpr int     kHeaderBytes     = 16;                // magic4 + ver2 + type2 + seq4 + len4
    static constexpr int     kCrcBytes        = 4;                 // 20261031 ZJH 帧尾 CRC-32 占的字节数
    // 20260913 ZJH 单帧载荷上限 64 MiB。图像走 ImageChunk 分片，不靠单帧装整图——
    // 上限存在的意义是让「长度字段被污染」这件事只造成一次拒收，而不是一次大分配
    static constexpr int     kMaxPayload      = 64 * 1024 * 1024;

    quint16     nVersion = kProtocolVersion;  // 20261031 ZJH 版本号，缺省填本端协议版本
    LinkMsgType type     = LinkMsgType::Ack;  // 20261031 ZJH 消息类型，缺省值没有业务含义
    quint32     nSeq     = 0;                 // 20261031 ZJH 发送端给的序号，应答靠它对上请求
    QByteArray  payload;                      // 20261031 ZJH 消息体，各类型自己编解码
};

// 20260913 ZJH CRC-32/IEEE。公开出来是为了能用标准向量单测它——互通性全押在这一个函数上
quint32 crc32Of(const QByteArray& data);

// 20261031 ZJH 把一帧编成线上字节：magic、头部、载荷、CRC
QByteArray encodeFrame(const LinkFrame& frame);

// 20260913 ZJH 只给用例用：改过头部字段之后按新内容重算 CRC，
// 好让「版本不认识」那条用例测的是版本路径而不是坏 CRC 路径
void rewriteCrcForTest(QByteArray* pWire);

// 20260913 ZJH 增量解析器：喂进任意切分的字节，吐出完整帧。TCP 不保证边界，
// 半包与粘包是常态而不是异常，所以解析必须是增量的、且自带重同步
class FrameParser {
public:
    // 20261031 ZJH 解析器的累计计数，排查链路质量用
    struct Stats {
        quint64 nFrames         = 0;   // 成功取出的帧
        quint64 nResyncs        = 0;   // 因为对不上 magic 而向前扫的次数
        quint64 nBadCrc         = 0;   // CRC 不符被丢的帧
        quint64 nBadVersion     = 0;   // 版本不认识被跳过的帧
        quint64 nOversized      = 0;   // 长度超上限被拒的帧
        quint64 nDiscardedBytes = 0;   // 重同步时扔掉的字节数
    };

    void  append(const QByteArray& chunk);  // 20261031 ZJH 追加从线上收到的一段字节，切分任意
    // 20260913 ZJH 取下一帧。没有完整帧返回 false；**坏帧在这里就地消化掉**
    // （计数 + 跳过），调用方只会看到好帧
    bool  next(LinkFrame* pOut);
    Stats stats() const { return m_stats; }  // 20261031 ZJH 返回计数的拷贝
    int   buffered() const { return static_cast<int>(m_buf.size()); }  // 20261031 ZJH 缓冲里还没消化的字节数

private:
    // 20260913 ZJH 向前扫下一个 magic；找不到就把缓冲里「不可能再含 magic 起点」的部分扔掉，
    // 只留最后 3 个字节（magic 可能被切在边界上）。返回是否找到
    bool resync();

    QByteArray m_buf;  // 20261031 ZJH 收到但还没拼成完整帧的字节
    Stats      m_stats;  // 20261031 ZJH 各类坏帧与重同步的累计计数
};

}
