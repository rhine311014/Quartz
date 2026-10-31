#pragma once
// 20260927 ZJH ① 结果落库与按条件存图：落盘出口的状态快照（纯数据）。
// 出口本体（10应用/存储/PersistService）填，界面（底栏「存图」格、存储设置对话框）与报警轮询读——
// 放在视觉内核是因为界面库看不见 10应用 的头，而这里只有值，不带任何行为与依赖
#include <QString>
#include <QtGlobal>

namespace quartz::vision {

// 20261031 ZJH 落盘出口的一份状态快照：每次查询时现拼一份，界面与报警轮询只读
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
    int     nImageQueueDepth = 0;      // 20261031 ZJH 写图队列此刻排着的张数
    QString strLastImageError;         // 20261031 ZJH 最近一次写图失败的原因，没失败过为空
    // ---- 写库 ----
    bool    bRecords = true;
    bool    bDbOpen = false;           // 20261031 ZJH 记录库此刻是否打开
    quint64 nRowsSubmitted = 0;        // 20261031 ZJH 交给写库线程的行数
    quint64 nRowsRejected = 0;         // 写库队列满被拒
    quint64 nRowsFailed = 0;           // 写函数失败（库没开 / 语句失败）
    quint64 nRowsCommitLost = 0;       // 提交失败回滚掉的
    qint64  nDbBytes = 0;              // 20261031 ZJH 记录库文件连同 WAL 文件的字节数
    QString strDbError;                // 20261031 ZJH 最近一次写库出错的原因
    // ---- 磁盘与清盘 ----
    qint64  nUsedBytes = 0;            // 两棵图子树合计
    qint64  nReplayBytes = 0;          // 20261031 ZJH 回放子树占的字节数（已计入 nUsedBytes）
    qint64  nFreeBytes = -1;           // -1 = 未知
    qint64  nMaxBytes = 0;             // 0 = 不限
    bool    bOkGateOpen = true;        // 20261031 ZJH OK 图的闸门是否开着（关着就不交写）
    bool    bNgGateOpen = true;        // 20261031 ZJH NG 图的闸门是否开着
    QString strGateWhy;                // 20261031 ZJH 闸门关着的原因
    bool    bRetentionPaused = false;  // 20261031 ZJH 按天清理是否暂停（疑似系统时间被改时暂停）
    QString strRetentionPauseWhy;      // 20261031 ZJH 按天清理暂停的原因
    quint64 nDeletedFiles = 0;         // 20261031 ZJH 清盘累计删掉的文件数
    quint64 nNgDeletedForCapacity = 0;  // 20261031 ZJH 容量不够时被迫删掉的 NG 图张数
    quint64 nStuckFiles = 0;            // 20261031 ZJH 删不掉（被占用等）的文件数
    QString strLastCleanup;             // 20261031 ZJH 最近一次真删了文件的那次清理：原因、删了哪类、张数与大小
    // ---- 今天 ----
    QString strToday;
    quint64 nTodayRows = 0;             // 20261031 ZJH 今天交给写库的行数（不等于已落库）
    quint64 nTodayImages = 0;           // 20261031 ZJH 今天交写入队的图张数（不等于已写成）
};

}
