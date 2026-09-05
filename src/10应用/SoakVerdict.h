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
