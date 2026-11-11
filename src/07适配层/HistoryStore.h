#pragma once
// 20260915 ZJH M3-T4（历史与 NG 墙 U-11，内存版）：最近 N 件的记录台账。每件留：件号/时间/结果/时延/显示包（检查项与
// 节点简报，只拷指针）+ 一张缩略图；NG 件另留一张回看用的大图（最多 nNgPreviews 张，超过的把最旧的大图放掉）。
// **绝不持帧**：RecordView::pFrame 钉着相机池块，留 200 帧等于把池吃光——像素在入账那一刻就按 Thumbnail 拷成自有 QImage。
// 缩略图的代价在主线程：NG 一定做（要看的就是它）；OK 件按工位每 nOkThumbIntervalMs 最多做一张（线速高时不做每件，
// 列表里没缩略图的 OK 件回看时只有检查项）。计划里的 RecordStore（SQLite）落地后本类改成它的缓存，接口不变。
// 只在主线程用（接桥的 recordReady，已是主线程），不加锁；QCoreApplication 下可测
#include "RecordView.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>
#include <functional>
#include <memory>

namespace HalconCpp { class HImage; }  // 20261031 ZJH 前置声明：缩图函数的参数类型

namespace quartz::ui {

// 20261111 ZJH 多路：一件里某一路的缩略图与回看大图（只存与主路同规格的小图，不存原图）
struct HistoryRouteImage {
    QString  strLabel;    // 20261111 ZJH 路名：多图像源（文件 / 文件夹）标图像源节点名，真相机标相机名
    QImage   imgThumb;    // 20261111 ZJH ≤ 160 px 长边，规则同主路（OK 件按工位节流，可能为空）
    QImage   imgPreview;  // 20261111 ZJH NG 件的回看大图（≤ 640 px 长边），与主路一样只留最近 nNgPreviews 件的
};

// 20261111 ZJH 拆分函数返回的一路：路名 + 这一路的那份记录（像运行画面一格那样拆好，pFrame / pReduced 是这一路的图）
struct HistoryRouteSource {
    QString     strLabel;   // 20261111 ZJH 路名
    RecordView  view;       // 20261111 ZJH 这一路的记录视图（recordViewForTile 拆出来的）
};

// 20261031 ZJH 台账里的一件
struct HistoryEntry {
    QString  strStation;        // 20261031 ZJH 工位名
    quint64  nRunSeq = 0;       // 20261031 ZJH 运行序号
    quint64  nPartNo = 0;       // 0 = 未知（假相机没有件号）
    qint64   nTsMs = 0;         // 入账时刻（epoch ms）
    bool     bOk = false;       // 20261031 ZJH 工位结果
    bool     bAborted = false;  // 20261031 ZJH 是否被停止
    qint64   nLatencyUs = 0;    // 取帧到出结果
    std::shared_ptr<const vision::DisplayPack> pDisplay;  // 20261031 ZJH 显示包（检查项与节点简报），只拷指针
    QImage   imgThumb;          // ≤ 160 px 长边；可能为空（OK 件被节流、或这一条没带像素）
    QImage   imgPreview;        // NG 件的回看大图（≤ 640 px 长边）；只留最近 nNgPreviews 张
    // 20261111 ZJH 多路工位（多相机 / 多图像源）：各路的缩略图 / 回看大图，**含第一路**、按工位里路的顺序排；主路仍放上面两个原字段（列表与 NG 墙照旧用它）。
    // 单路工位为空（行为零变化）。点开一件时回看区按它分格并排看各路
    QVector<HistoryRouteImage> vecRoutes;
};

// 20261031 ZJH 最近 N 件的历史台账：只在主线程用，绝不持帧
class HistoryStore : public QObject {
    Q_OBJECT
public:
    using ThumbFn = std::function<QImage(const HalconCpp::HImage& hoImage, int nMaxSide)>;  // 20261031 ZJH 缩图函数：把 HALCON 图缩到长边不超过 nMaxSide
    using ClockFn = std::function<qint64()>;  // 20261031 ZJH 时钟函数：交回墙钟毫秒
    // 20261111 ZJH 多路拆分函数：给一条记录，交回各路的（路名 + 那一路的记录视图），顺序 = 工位里路的固定顺序。交回不足两路 = 单路工位，台账不留各路图。
    // 由组合处（运行画面）注入，内部走运行画面网格同一个拆法（recordViewForTile）——本类在适配层，不认识工位定义与网格
    using RouteSplitFn = std::function<QVector<HistoryRouteSource>(const RecordView& view)>;

    explicit HistoryStore(int nCapacity = 200, int nNgPreviews = 50, QObject* pParent = nullptr);  // 20261031 ZJH nCapacity 最多留几件，nNgPreviews 最多留几张回看大图

    void setThumbnailFn(ThumbFn fn) { m_fnThumb = std::move(fn); }      // 缺省 thumbnailOf；测试注入假的
    void setClock(ClockFn fn) { m_fnClock = std::move(fn); }             // 缺省系统时钟；测试注入
    void setOkThumbIntervalMs(int nMs) { m_nOkThumbIntervalMs = nMs; }   // 缺省 500
    void setRouteSplitter(RouteSplitFn fn) { m_fnSplit = std::move(fn); }   // 20261111 ZJH 多路拆分函数，缺省空（全部按单路）

    QVector<HistoryEntry> entries() const;    // 最新在前
    QVector<HistoryEntry> ngEntries() const;  // 最新在前，只含 NG（不含被停止的）
    const HistoryEntry*   find(const QString& strStation, quint64 nRunSeq) const;  // 20261031 ZJH 按工位名与运行序号找一件，找不到返回空指针
    int  size() const { return static_cast<int>(m_vecEntries.size()); }            // 20261031 ZJH 台账条数
    void clear();  // 20261031 ZJH 清空台账

public slots:
    void onRecord(const quartz::ui::RecordView& view);   // 接桥的 recordReady（全量，不是节流器）

signals:
    void changed();  // 20261031 ZJH 入账或清空之后发（界面据此重摆）

private:
    QVector<HistoryEntry>   m_vecEntries;   // 最旧在前
    int                     m_nCapacity;    // 20261031 ZJH 台账容量
    int                     m_nNgPreviews;  // 20261031 ZJH 回看大图最多留几张
    int                     m_nOkThumbIntervalMs = 500;  // 20261031 ZJH OK 缩略图的最小间隔（毫秒）
    ThumbFn                 m_fnThumb;                   // 20261031 ZJH 缩图函数
    ClockFn                 m_fnClock;            // 20261031 ZJH 时钟函数
    RouteSplitFn            m_fnSplit;            // 20261111 ZJH 多路拆分函数，空 = 不拆
    QHash<QString, qint64>  m_mapLastOkThumbMs;   // 工位 → 上一张 OK 缩略图的时刻
};

}
