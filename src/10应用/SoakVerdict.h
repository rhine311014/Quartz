#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::app {

// 20260905 ZJH 每 10 秒一条采样（S2 设计 §10）。全部是累计量或瞬时量，判据函数自己做差分
struct SoakSample {
    qint64  nTsMs = 0;            // 自 soak 开始的毫秒
    quint64 nFrames = 0;          // 全部相机累计帧
    quint64 nLostPacket = 0;      // 20261031 ZJH 全部相机累计丢包数
    quint64 nPoolFailed = 0;      // 池借不到（累计）
    int     nPoolPeak = 0;        // 20261031 ZJH 各相机帧池占用峰值里最大的一个（不是求和）
    quint64 nQueueDropped = 0;    // 全部工位累计（nDropped + nExpired）
    // 20260905 ZJH S2-b 终审修复波（I5）：判据④原来只看 nMaxAgeUs 峰值，漏掉"帧龄一直压着上限、但队列早已经在
    // 成批甩过期帧"这种工况——被 DropOldest/超龄丢弃策略提前吞掉的帧从未在 nMaxAgeUs 里露过面。单独存一份
    // 「全部工位累计的 nExpired」（不含 nDropped，与上面 nQueueDropped 是两个数：nQueueDropped 仍是
    // dropped+expired 之和，判据③照旧不变），供判据④算过期帧占比
    quint64 nQueueExpired = 0;
    int     nQueuePeak = 0;       // 20261031 ZJH 各工位队列深度峰值里最大的一个（不是求和）
    qint64  nMaxAgeUs = 0;        // 本采样窗口内看到的最大帧龄
    quint64 nRssBytes = 0;        // 20261031 ZJH 进程工作集字节数，私有提交采不到时判据⑤退回用它
    int     nWatchdogAlarms = 0;  // 累计
    int     nCrashDirs = 0;       // logs/crash 目录数
    // 20261021 ZJH HC13-P4（设计 R4-1）：判据⑤改看**私有提交**（工作集会被系统回收，长跑时看着像「内存自己回落了」，其实一分没放；
    // RuntimeStats.h 早就写了「判泄漏看 nPrivateBytes」，判据却一直用工作集）。为 0（采不到）时退回工作集。尾部追加
    quint64 nPrivateBytes = 0;
    // 20261021 ZJH HC13-P4：全部相机累计的采集队列满丢帧（SPSC）。判据②原来只看池借不到，SPSC 满了丢的帧同样是「该给下游的帧没给到」。尾部追加
    quint64 nSpscDropped = 0;
};

// 20261031 ZJH 长跑结论：通过与否、失败原因、六行总表
struct SoakVerdict {
    bool        bPass = true;     // 20261031 ZJH 六条判据全过才为真
    QStringList lstFailures;      // 每条一句人话
    QString     strSummary;       // 总表文本
};

// 20260905 ZJH 纯函数：按 §10 六条判据出结论。nMaxAgeLimitUs = 帧龄上限（缺省 500 ms）
SoakVerdict soakVerdict(const QVector<SoakSample>& vecSamples, qint64 nMaxAgeLimitUs);

}
