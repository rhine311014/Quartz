#pragma once
// 20260927 ZJH ③ P2（对照猫头鹰「试跑时输出默认只预览」）：本地试跑用的「只校验、不发送」通道表。
//
// 试跑拦下写 / 发时要按**产线同口径**先校验一遍，否则会出现「试跑显示 OK、上了产线才失败」：从站映像越界、
// Modbus FC16 一次最多 123 个字、从站通道根本不发字节、ASCII 模板套壳后的真实字节……这些都只有通道层知道。
// 所以校验放在本层、**走产线那几行代码**，不在界面层重写一遍：
//   · 从站：直接持一个**不启动**的 SlaveChannel——构造只建映像，不起线程、不开端口；写 / 读 / 发字节走的就是产线那几行，
//     报错原文一字不差（映像越界、「从站通道 X 不发字节」）。
//   · 主站：持一个与通道池同一张映射表造出来的协议对象（makeProtocol）+ 地址前缀；写 / 读按协议编一次报文，编不出来就失败，
//     文案来自 MasterChannel 的同一个静态函数；发字节按协议套壳，得到真正会上线的字节。
//   · 通道名查不到：与 CommPool::lookup 同一句（lookupErrorText）。comm 段为空也建一个零通道的表——产线的装配器永远注入
//     一个（可能是空的）池，报的是「本方案的 comm 段没有定义任何通道」，不是「未配置通信」。
// 查不到的：连接断开、PLC 报错这类运行期才有的失败——那要真去连。
//
// 线程：一次试跑内只在试跑工作线程上用；每次试跑请求新建一份（从站的试跑映像会被写），不跨请求共享。
// 07适配层 的 ICommDryRun 由组合根（10应用/TrialCommAdapter）包一层转到这里——07 不认识 04，本层也不认识 07
#include "CommConfig.h"
#include "IProtocol.h"
#include "SlaveChannel.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <vector>

namespace quartz::comm {

// 20261031 ZJH 试跑用的只校验、不发送通道表：走产线同一套协议与映像代码校验写读发，报错原文与产线一致
class CommDryRun {
public:
    // 按 comm 段建全部通道的校验件。协议造不出来（CommConfig 与 makeProtocol 两张表没对齐）记成配置错
    void build(const CommConfig& cfg);
    // comm 段本身解析失败：之后每个调用都失败并报这句（与装配期同一个原因）
    void setConfigError(const QString& strErr);

    // 通道在不在；不在时 pErr 写产线原文
    bool hasChannel(const QString& strChannel, QString* pErr) const;
    // 试跑能不能真发：只有主动去连的主站（tcpClient / serial / udp）；从站、监听型主站（tcpServer）不开监听——会与产线抢端口
    // 20261005 ZJH BV 复刻 P1-2：udp（协议号 35 / 36）归「主动去连」一类
    bool liveCapable(const QString& strChannel, QString* pWhyNot) const;
    // 写字：空字表直接成功（产线同）；主站编不出报文 / 从站映像越界时失败并写产线原文
    bool checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr);
    // 发字节：pWire 回填协议套壳后的上线字节；主站空载荷直接成功、pWire 为空；从站恒失败（产线同）
    bool checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr);
    // 读字：数量不对 / 编不出读请求 / 映像越界时失败并写产线原文；不产出数据
    bool checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr);
    // 按配置先后的通道名
    QStringList channelNames() const;

private:
    // 20261031 ZJH 一条通道的校验件：配置、主站的协议对象、从站的不启动通道，以及是否文本通道
    struct Entry {
        ChannelConfig                 cfg;         // 这一条通道的配置（按值留一份）
        std::unique_ptr<IProtocol>    pProtocol;   // 主站：与通道池同一张映射表造的协议对象
        std::unique_ptr<SlaveChannel> pSlave;      // 从站：不启动的真通道（只用它的映像与文案）
        bool                          bText = false;   // 20261012 ZJH Q9a：文本通道（protocol.type = text；没有协议对象）
    };
    const Entry* find(const QString& strChannel) const;   // 按名字找；没有返回空
    Entry*       find(const QString& strChannel);         // 20261031 ZJH 按名字找（可写版，从站映像要被写）；没有返回空

    std::vector<Entry> m_vecEntries;     // 按配置先后
    QString            m_strConfigErr;   // 非空 = comm 段有误，所有调用都报它
};

}   // namespace quartz::comm
