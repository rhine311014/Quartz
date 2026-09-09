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
    // 20260909 ZJH U1-e A（设计 §3.4）：工位名 → 内部节拍器已出帧数。只有**文件/文件夹来源**的工位有这一条
    // （相机来源的工位不建节拍器，这张表里就没有它）。为什么非要单列一栏：这类工位一台相机都不建，cameras 那栏
    // 里查无此人，"这个工位到底在不在动"在统计页/日志里就再没有第二个地方能回答——只看 stations 里的 nRuns 分不清
    // 「节拍器没出帧」与「出了帧但流程每轮都被中止」，前者要查 fps/来源配置，后者要查算子，是两个方向
    QVector<QPair<QString, quint64>>                       clocks;
    qint64                                                 nCollectedUs = 0;
};

}
