#pragma once
// 20260927 ZJH ① 结果落库与按条件存图：落盘出口的状态快照（纯数据）。
// 出口本体（10应用/存储/PersistService）填，界面（底栏「存图」格、存储设置对话框）与报警轮询读——
// 放在视觉内核是因为界面库看不见 10应用 的头，而这里只有值，不带任何行为与依赖
#include <QString>
#include <QtGlobal>

namespace quartz::vision {

struct PersistStatus {
    // ---- 整体 ----
    bool    bActive = false;           // 出口在不在工作（数据根可用、拿到了独占锁）
    QString strInactiveWhy;            // 不工作的原因（一句人话）
    bool    bEnabled = true;           // 配置里的总开关
    QString strDataRoot;               // 实际生效的数据根（改了配置要重启才换）
    bool    bRootChangePending = false;   // 配置里的数据根与生效的不同（等重启）
    bool    bConfigTrusted = true;     // 配置读坏或有警告时为假：清盘只关闸、不删
    QString strImageMode;              // 缺省存图策略的一句话（例如「只存 NG，NG bmp / OK jpeg 90」）
    // ---- 存图 ----
    quint64 nImagesQueued = 0;         // 交写成功的
    quint64 nImagesWritten = 0;        // 写成的
    quint64 nImagesFailed = 0;         // 写失败（含停机放弃）
    quint64 nImagesRejected = 0;       // 被拒：写图队列满或本相机在途满
    quint64 nImagesGated = 0;          // 闸门关着没交写（配额满 / 剩余不足）
    int     nImageQueueDepth = 0;
    QString strLastImageError;
    // ---- 写库 ----
    bool    bRecords = true;
    bool    bDbOpen = false;
    quint64 nRowsSubmitted = 0;
    quint64 nRowsRejected = 0;         // 写库队列满被拒
    quint64 nRowsFailed = 0;           // 写函数失败（库没开 / 语句失败）
    quint64 nRowsCommitLost = 0;       // 提交失败回滚掉的
    qint64  nDbBytes = 0;
    QString strDbError;
    // ---- 磁盘与清盘 ----
    qint64  nUsedBytes = 0;            // 两棵图子树合计
    qint64  nReplayBytes = 0;
    qint64  nFreeBytes = -1;           // -1 = 未知
    qint64  nMaxBytes = 0;             // 0 = 不限
    bool    bOkGateOpen = true;
    bool    bNgGateOpen = true;
    QString strGateWhy;
    bool    bRetentionPaused = false;
    QString strRetentionPauseWhy;
    quint64 nDeletedFiles = 0;
    quint64 nNgDeletedForCapacity = 0;
    quint64 nStuckFiles = 0;
    QString strLastCleanup;
    // ---- 今天 ----
    QString strToday;
    quint64 nTodayRows = 0;
    quint64 nTodayImages = 0;
};

}
