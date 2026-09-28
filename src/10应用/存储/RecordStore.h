#pragma once
// 20260927 ZJH ① 结果落库（设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §6 + 修订 v2）：运行记录写进 SQLite（Qt6::Sql + QSQLITE 驱动插件）。
//
// 一条写库线程（AsyncSink<RecordOp>）：工位线程只入队（微秒级、绝不阻塞），写库线程攒批事务——
//   · 连接在写库线程上建、在写库线程上关（QSqlDatabase 的连接绑定创建它的线程；AsyncSink 的起止钩子就是为此加的）；
//     连接与预编译语句放在工作线程独占的结构里，removeDatabase 之前先销毁（否则 Qt 报 still in use、连接直接失效）；
//   · 满 nBatchMax 条或事务开了 nBatchMs 就提交；**队列一空就提交**（空闲钩子）——停线几小时进程一崩也不丢最后一批；
//   · 过期行只在空闲、且不在停机排空时分片删（每次 nPruneChunk 行 + incremental_vacuum），大删除不堵队列。
// 图状态回报（ImageState）与清盘回报（Purge）走预留格（submitReserved），不因「满了拒最新」丢掉——
// 丢了的话库里就永远写着「已交写」，追溯时以为有图、打开却是空的。
// 本文件编进 quartz 与 quartz_tests，不进 quartz_host.dll（宿主不背 Qt6Sql：客户 C# 进程里 sqldrivers 插件的搜索路径是客户 exe 旁）
#include "AsyncSink.h"
#include "CheckItem.h"
#include "DisplayPack.h"
#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <memory>

namespace quartz::app {

// 20260927 ZJH 库里 runs.image_state 的取值。**数值写进库，只许在末尾追加**（旧库里的行按数值解读）
enum class ImageState : int {
    None     = 0,   // 策略说不存（或没有帧、或中止）
    Queued   = 1,   // 已交给写图线程；没有后续回报就是写成了
    Rejected = 2,   // 写图队列或本相机在途满，被拒
    Failed   = 3,   // 写图失败（含停机排空超时放弃），由回报更新
    Purged   = 4,   // 清盘删掉了，由回报更新
    Gated    = 5,   // 磁盘闸门关着（配额满 / 剩余不足 / 数据根不可用），没交写
};

// 20260927 ZJH 一行运行记录。工位线程上组好（items / nodes 是隐式共享向量的 O(1) 拷贝，DisplayPack 建好后只读，
// 跨线程只读安全），序列化与算日期都在写库线程上做——工位线程上多一微秒都是节拍
struct RunRow {
    qint64  nTsMs = 0;          // 墙钟时刻（UTC 毫秒，RunRecord::nWallMs），库里 day 列由它按本地日期算
    QString strStation;
    QString strRecipe;
    quint64 nRunSeq = 0;
    quint64 nFrameId = 0;
    quint64 nPartNo = 0;
    bool    bOk = false;
    bool    bAborted = false;
    bool    bHasFrame = false;
    QString strOrigin;          // camera / sim / file
    QString strTrigger;         // continuous / hardware / software / comm
    qint64  nTotalUs = 0;
    QString strImage;           // 相对数据根的图路径；空 = 没存（库里写 NULL，image 部分索引不收）
    ImageState imageState = ImageState::None;
    QVector<abi::CheckItem>    items;
    QVector<vision::NodeBrief> nodes;   // 只序列化没通过的节点（fails 列）
};

// 20260927 ZJH 写库队列里的一条：插一行 / 回报一张图的状态 / 清盘删掉的一批图。三种走**同一条 FIFO**——
// 出口先插行（带最终状态）再交写图，写图线程的回报在队列里必然排在该行之后，UPDATE 才找得到行
struct RecordOp {
    enum class Kind { Insert, ImageState, Purge };
    Kind        kind = Kind::Insert;
    RunRow      row;            // Insert
    QString     strImage;       // ImageState：图的相对路径
    ImageState  state = ImageState::None;
    QStringList lstImages;      // Purge：**实际删掉的**相对路径（删不掉的不在里面，库里就不标）
    static RecordOp insert(RunRow row);
    static RecordOp imageState(const QString& strImage, ImageState state);
    static RecordOp purge(QStringList lstImages);
};

class RecordStore {
public:
    struct Config {
        QString strDbPath;          // <数据根>/db/records.sqlite
        int     nCapacity = 4096;   // 插行的队列；行很小，4096 条够吸收十几秒的磁盘抖动
        int     nReserve = 1024;    // 预留给回报（ImageState / Purge）的额外格
        int     nDrainMs = 10000;
        int     nRecordDays = 30;   // 行留几天；0 = 不删
        int     nBatchMax = 500;
        int     nBatchMs = 200;
        int     nReopenMs = 10000;  // 打不开库时，隔多久再试
        int     nPruneChunk = 5000;
        // 20260927 ZJH 修剪用的「今天」。缺省 QDate::currentDate()；出口注入清盘线程核过的日期——
        // 时钟前跳被识破时返回无效日期，修剪整个暂停（评审 v2 R18：拨表拨过 30 天，库行一轮就删光）
        std::function<QDate()> fnToday;
    };
    struct Stats {
        foundation::AsyncSink<RecordOp>::Stats sink;
        quint64 nCommitLost = 0;    // 语句已执行、但事务没提交成的行（回滚了）——**数据没落库**
        quint64 nOpenFailures = 0;
        quint64 nPruned = 0;        // 按保留天数删掉的行
        bool    bOpen = false;
        QString strLastError;       // 最近一次失败的原因（打开 / 语句 / 提交）
        qint64  nDbBytes = 0;       // 库文件 + WAL 的字节数（状态面板显示；库不进图的配额）
    };

    explicit RecordStore(const Config& cfg);
    ~RecordStore();
    RecordStore(const RecordStore&) = delete;
    RecordStore& operator=(const RecordStore&) = delete;

    bool  start();
    void  stop();                   // 排空、提交、关连接；析构自动调用
    bool  submit(RecordOp op);      // 任意线程；**绝不阻塞**；false = 没收下。插行走普通格，回报走预留格
    Stats stats() const;
    void  setRecordDays(int nDays); // 任意线程；下一次修剪起生效

    static const int kSchemaVersion = 1;

private:
    class Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}
