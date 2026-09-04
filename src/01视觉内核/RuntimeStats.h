#pragma once
#include "ByteBlockPool.h"
#include "BoundedQueue.h"
#include "StationRunner.h"
#include "Watchdog.h"
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260905 ZJH 一台相机的上屏统计（S2 设计 §7）。strState 三选一："Connected" / "Reconnecting" / "Offline"，
// 由监视器写、collectStats 读；S2-a 只有 Connected
struct CameraStats {
    QString strName, strBrand, strModel, strSerial;
    QString strState = QStringLiteral("Connected");
    int     nReconnects = 0;              // 累计重连成功次数
    int     nAttempt    = 0;              // 当前重连第几次（Connected 时为 0）
    quint64 nFrames = 0, nLostPacket = 0, nPoolStarved = 0, nSpscDropped = 0;
    double  dFps = 0.0;                   // 最近 10 秒滑动窗口内的实测帧率
    foundation::BlockPoolStats pool;
};

struct RuntimeStats {
    QVector<CameraStats>                                   cameras;
    QVector<QPair<QString, foundation::QueueStats>>        queues;      // 工位名 → 队列
    QVector<QPair<QString, StationStats>>                  stations;
    QVector<foundation::Watchdog::WorkerStatus>            workers;
    QMap<QString, QStringList>                             cameraStations;   // 相机名 → 消费它的工位（界面标红用）
    qint64                                                 nCollectedUs = 0;
};

}
