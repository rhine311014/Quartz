#pragma once
// 20260913 ZJH M4-P4 Task13：通道池。**挂在 Solution 上，不是全局单例**（架构设计 §7.2 明文）——
// 换方案就换一套通道，全局单例会让两个方案的通道互相打架。
//
// 它实现 abi::ICommAccess 并被注入 RunContext::pComm。算子按通道名寻址，
// 看不见通道是主站还是从站，也看不见 socket。
#include "CommConfig.h"
#include "ICommChannel.h"
#include "ICommAccess.h"
#include "IProtocol.h"      // 20260927 ZJH ③ P2：makeProtocol 的返回类型
#include "SlaveChannel.h"   // 20260927 ZJH ③ P2：slaveOptionsOf 的返回类型
#include "TextChannel.h"    // 20261012 ZJH Q9a：textOptionsOf 的返回类型、textChannel 的返回类型
#include <QHash>
#include <QStringList>
#include <memory>
#include <vector>

namespace quartz::comm {

// 20260927 ZJH ③ P2：按一条通道的配置造协议对象 / 从站选项，以及通道名查不到时的原文——
// 通道池与试跑校验件（CommDryRun）共用，两边永远同一张映射表、同一句话（原先是 CommPool.cpp 的匿名函数）。
// makeProtocol：CommConfig 认的协议名这里造不出来时返回空（两张表没对齐），调用方报配置错
std::unique_ptr<IProtocol> makeProtocol(const ChannelConfig& c);
SlaveChannelOptions        slaveOptionsOf(const ChannelConfig& c);
// 20261012 ZJH Q9a：文本通道的选项（结束符、tcpServer 即服务端、连接时限、重连间隔）
TextChannelOptions         textOptionsOf(const ChannelConfig& c);
// 查不到通道：列出本方案全部通道；一条都没有时说「本方案的 comm 段没有定义任何通道」
QString lookupErrorText(const QString& strName, const QStringList& lstChannelNames);

class CommPool final : public abi::ICommAccess {
public:
    CommPool();
    ~CommPool() override;

    CommPool(const CommPool&) = delete;
    CommPool& operator=(const CommPool&) = delete;

    // 20260913 ZJH 按配置建全部通道。**只有「建不出来」才返回 false**（配置本身错）；
    // 建出来但连不上 PLC 不算失败——PLC 后上电是产线常态，不该让整个方案起不来。
    // 从站的监听失败是例外，那是我方配置问题，见 SlaveChannel::start
    bool build(const CommConfig& cfg, QString* pErr);
    bool startAll(QString* pErr);
    void stopAll();
    // 20260913 ZJH 停掉并**清空**。与 stopAll 的区别是它让池回到「从未 build 过」：
    // 装配失败回滚要用这个——只 stop 不清的话，通道名还列在池里，
    // 而装配器已经回到「从未 build 过」的状态，那几条通道从此无人管理却仍被 channelNames() 报出来
    void clear();

    ICommChannel*       channel(const QString& strName);
    const ICommChannel* channel(const QString& strName) const;
    QStringList         channelNames() const;
    bool                isEmpty() const { return m_channels.empty(); }
    // 20261012 ZJH Q9a：按名字取文本通道（机械手运动输出 / 机器人请求用）；没有这条或不是文本通道返回空并写 pErr
    TextChannel*        textChannel(const QString& strName, QString* pErr);

    // ---- abi::ICommAccess ----
    bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) override;
    bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) override;
    bool sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) override;

private:
    ICommChannel* lookup(const QString& strName, QString* pErr);

    // 20260913 ZJH 顺序容器 + 名字索引：启停要按建的顺序来（日志可读），寻址要快。
    // 通道数量是个位数，QHash 其实不必要，但寻址在每帧的算子路径上，省一次线性扫是白给的
    std::vector<std::unique_ptr<ICommChannel>> m_channels;
    QHash<QString, ICommChannel*>              m_index;
    bool                                       m_bStarted = false;
};

}   // namespace quartz::comm
