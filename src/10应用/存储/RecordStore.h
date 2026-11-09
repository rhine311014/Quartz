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
#include <QMap>      // 20261109 ZJH CPK 统计 P2：RunRow::mapVals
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
    QString strStation;         // 20261031 ZJH 工位名，写进 station 列
    QString strRecipe;          // 20261031 ZJH 当时的配方名，空串写 NULL
    quint64 nRunSeq = 0;        // 20261031 ZJH 本工位第几次运行（运行序号）
    quint64 nFrameId = 0;       // 20261031 ZJH 这一次用的帧号
    quint64 nPartNo = 0;        // 20261031 ZJH 件号（料号），追溯按它查
    bool    bOk = false;        // 20261031 ZJH 整体判定：真 = OK
    bool    bAborted = false;   // 20261031 ZJH 真 = 这次运行被中止
    bool    bHasFrame = false;  // 20261031 ZJH 真 = 这次运行拿到了图像帧
    QString strOrigin;          // camera / sim / file
    QString strTrigger;         // continuous / hardware / software / comm
    qint64  nTotalUs = 0;       // 20261031 ZJH 整次运行的总耗时（微秒）
    QString strImage;           // 相对数据根的图路径；空 = 没存（库里写 NULL，image 部分索引不收）
    ImageState imageState = ImageState::None;  // 20261031 ZJH 图的落盘状态，回报到来后由 UPDATE 改写
    QVector<abi::CheckItem>    items;   // 20261031 ZJH 检查项列表，序列化成 items 列的 JSON
    QVector<vision::NodeBrief> nodes;   // 只序列化没通过的节点（fails 列）
    // 20261109 ZJH CPK 统计 P2：随件落盘的数（RunRecord::mapVals 原样，隐式共享）——序列化成 vals 列的 JSON 对象 {键: 值}，NaN 写 null，空写 NULL
    QMap<QString, double>      mapVals;
};

// 20260927 ZJH 写库队列里的一条：插一行 / 回报一张图的状态 / 清盘删掉的一批图。三种走**同一条 FIFO**——
// 出口先插行（带最终状态）再交写图，写图线程的回报在队列里必然排在该行之后，UPDATE 才找得到行
struct RecordOp {
    enum class Kind { Insert, ImageState, Purge };  // 20261031 ZJH 三种操作：插一行、回报图状态、清盘回报
    Kind        kind = Kind::Insert;                // 20261031 ZJH 本条是哪一种操作，决定下面哪些字段有效
    RunRow      row;            // Insert
    QString     strImage;       // ImageState：图的相对路径
    ImageState  state = ImageState::None;           // 20261031 ZJH ImageState：回报的新状态
    QStringList lstImages;      // Purge：**实际删掉的**相对路径（删不掉的不在里面，库里就不标）
    static RecordOp insert(RunRow row);             // 20261031 ZJH 造一条插行操作
    static RecordOp imageState(const QString& strImage, ImageState state);  // 20261031 ZJH 造一条图状态回报
    static RecordOp purge(QStringList lstImages);   // 20261031 ZJH 造一条清盘回报（实际删掉的那批图）
};

// 20261031 ZJH 结果落库：运行记录攒批写进 SQLite，写库在自己的线程上做
class RecordStore {
public:
    // 20261031 ZJH 落库配置：库路径、队列容量、攒批与修剪参数
    struct Config {
        QString strDbPath;          // <数据根>/db/records.sqlite
        int     nCapacity = 4096;   // 插行的队列；行很小，4096 条够吸收十几秒的磁盘抖动
        int     nReserve = 1024;    // 预留给回报（ImageState / Purge）的额外格
        int     nDrainMs = 10000;   // 20261031 ZJH 停机排空的最长等待（毫秒）
        int     nRecordDays = 30;   // 行留几天；0 = 不删
        int     nBatchMax = 500;    // 20261031 ZJH 一个事务最多攒几条就提交
        int     nBatchMs = 200;     // 20261031 ZJH 一个事务最多开多久（毫秒）就提交
        int     nReopenMs = 10000;  // 打不开库时，隔多久再试
        int     nPruneChunk = 5000;  // 20261031 ZJH 修剪过期行时每片最多删几行
        // 20260927 ZJH 修剪用的「今天」。缺省 QDate::currentDate()；出口注入清盘线程核过的日期——
        // 时钟前跳被识破时返回无效日期，修剪整个暂停（评审 v2 R18：拨表拨过 30 天，库行一轮就删光）
        std::function<QDate()> fnToday;
    };
    // 20261031 ZJH 落库统计快照，给状态面板显示
    struct Stats {
        foundation::AsyncSink<RecordOp>::Stats sink;  // 20261031 ZJH 底层写库队列自己的统计（收下 / 拒收 / 已写等）
        quint64 nCommitLost = 0;    // 语句已执行、但事务没提交成的行（回滚了）——**数据没落库**
        quint64 nOpenFailures = 0;  // 20261031 ZJH 打开库失败的累计次数
        quint64 nPruned = 0;        // 按保留天数删掉的行
        bool    bOpen = false;      // 20261031 ZJH 库当前是否处于打开状态
        QString strLastError;       // 最近一次失败的原因（打开 / 语句 / 提交）
        qint64  nDbBytes = 0;       // 库文件 + WAL 的字节数（状态面板显示；库不进图的配额）
    };

    explicit RecordStore(const Config& cfg);  // 20261031 ZJH 只保存配置并建好写库队列，不开库、不起线程
    ~RecordStore();  // 20261031 ZJH 析构时停写库线程（排空后关库）
    RecordStore(const RecordStore&) = delete;  // 20261031 ZJH 禁止拷贝：内部持有线程与数据库连接
    RecordStore& operator=(const RecordStore&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上

    bool  start();                  // 20261031 ZJH 起写库线程，库在线程上打开，返回是否启动成功
    void  stop();                   // 排空、提交、关连接；析构自动调用
    bool  submit(RecordOp op);      // 任意线程；**绝不阻塞**；false = 没收下。插行走普通格，回报走预留格
    Stats stats() const;            // 20261031 ZJH 任意线程取一份统计快照
    void  setRecordDays(int nDays);  // 任意线程；下一次修剪起生效

    // 20261031 ZJH 库结构版本号，写进 meta 表，旧版遇到更新的版本就不写。
    // 20261109 ZJH CPK 统计 P2：1 → 2（runs 加 vals 列：随件落盘的数）。老库开库时自动 ALTER（老行 vals 为空）、版本号改写成 2——
    // 代价：升过的库，回滚到 schema 1 的旧程序就不写了（旧程序见到更新的版本一行不写）；要回滚得换数据根
    static const int kSchemaVersion = 2;

private:
    class Impl;  // 20261031 ZJH 实现细节藏在 cpp 里（连接、事务、修剪）
    std::unique_ptr<Impl> m_pImpl;  // 20261031 ZJH 实现对象，随本对象一起销毁
};

}
