#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::app {

// 20260905 ZJH 每 10 秒一条采样（S2 设计 §10）。全部是累计量或瞬时量，判据函数自己做差分
struct SoakSample {
    qint64  nTsMs = 0;            // 自 soak 开始的毫秒
    quint64 nFrames = 0;          // 全部相机累计帧
    quint64 nLostPacket = 0;
    quint64 nPoolFailed = 0;      // 池借不到（累计）
    int     nPoolPeak = 0;
    quint64 nQueueDropped = 0;    // 全部工位累计（nDropped + nExpired）
    // 20260905 ZJH S2-b 终审修复波（I5）：判据④原来只看 nMaxAgeUs 峰值，漏掉"帧龄一直压着上限、但队列早已经在
    // 成批甩过期帧"这种工况——被 DropOldest/超龄丢弃策略提前吞掉的帧从未在 nMaxAgeUs 里露过面。单独存一份
    // 「全部工位累计的 nExpired」（不含 nDropped，与上面 nQueueDropped 是两个数：nQueueDropped 仍是
    // dropped+expired 之和，判据③照旧不变），供判据④算过期帧占比
    quint64 nQueueExpired = 0;
    int     nQueuePeak = 0;
    qint64  nMaxAgeUs = 0;        // 本采样窗口内看到的最大帧龄
    quint64 nRssBytes = 0;
    int     nWatchdogAlarms = 0;  // 累计
    int     nCrashDirs = 0;       // logs/crash 目录数
};

struct SoakVerdict {
    bool        bPass = true;
    QStringList lstFailures;      // 每条一句人话
    QString     strSummary;       // 总表文本
};

// 20260905 ZJH 纯函数：按 §10 六条判据出结论。nMaxAgeLimitUs = 帧龄上限（缺省 500 ms）
SoakVerdict soakVerdict(const QVector<SoakSample>& vecSamples, qint64 nMaxAgeLimitUs);

}
