#pragma once
#include "ByteBlockPool.h"
#include "BoundedQueue.h"
#include "ProcMemory.h"   // 20260913 ZJH HC1-T3：memory 字段的完整类型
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
    QString strName, strBrand, strModel, strSerial;  // 20261031 ZJH 相机名、品牌、型号、序列号
    QString strState = QStringLiteral("Connected");  // 20261031 ZJH 连接状态，三选一，见上方说明
    int     nReconnects = 0;              // 累计重连成功次数
    int     nAttempt    = 0;              // 当前重连第几次（Connected 时为 0）
    quint64 nFrames = 0, nLostPacket = 0, nPoolStarved = 0, nSpscDropped = 0;  // 20261031 ZJH 累计帧数、丢包、池块不够、单生产者队列丢帧
    double  dFps = 0.0;                   // 最近 10 秒滑动窗口内的实测帧率
    foundation::BlockPoolStats pool;      // 20261031 ZJH 这台相机帧池的块统计
};

// 20261031 ZJH 一次采集到的全部运行统计，统计页与日志读它
struct RuntimeStats {
    QVector<CameraStats>                                   cameras;     // 20261031 ZJH 每台相机一条
    QVector<QPair<QString, foundation::QueueStats>>        queues;      // 工位名 → 队列
    QVector<QPair<QString, StationStats>>                  stations;    // 20261031 ZJH 工位名与它的运行统计
    QVector<foundation::Watchdog::WorkerStatus>            workers;          // 20261031 ZJH 各工作线程的看门狗状态
    QMap<QString, QStringList>                             cameraStations;   // 相机名 → 消费它的工位（界面标红用）
    // 20260909 ZJH U1-e A（设计 §3.4）：工位名 → 内部节拍器已出帧数。只有**文件/文件夹来源**的工位有这一条
    // （相机来源的工位不建节拍器，这张表里就没有它）。为什么非要单列一栏：这类工位一台相机都不建，cameras 那栏
    // 里查无此人，"这个工位到底在不在动"在统计页/日志里就再没有第二个地方能回答——只看 stations 里的 nRuns 分不清
    // 「节拍器没出帧」与「出了帧但流程每轮都被中止」，前者要查 fps/来源配置，后者要查算子，是两个方向
    QVector<QPair<QString, quint64>>                       clocks;
    // 20260913 ZJH HC1-T3（HC1 设计 §3.2）：进程内存进统计。此前只有无头 soak 分支临时采一次，
    // 界面看不到、也没有峰值——「多相机高分辨率内存不溢出」这条要求必须有一个**所有消费者都看得到**的落点，
    // 否则现场只能等到进程被系统杀掉才知道内存出了问题。判泄漏看 nPrivateBytes，不看工作集
    foundation::ProcMemoryInfo                             memory;
    qint64                                                 nCollectedUs = 0;  // 20261031 ZJH 采集这份统计的时刻（单调时钟，微秒）
};

}
