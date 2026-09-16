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

namespace HalconCpp { class HImage; }

namespace quartz::ui {

struct HistoryEntry {
    QString  strStation;
    quint64  nRunSeq = 0;
    quint64  nPartNo = 0;       // 0 = 未知（假相机没有件号）
    qint64   nTsMs = 0;         // 入账时刻（epoch ms）
    bool     bOk = false;
    bool     bAborted = false;
    qint64   nLatencyUs = 0;    // 取帧到出结果
    std::shared_ptr<const vision::DisplayPack> pDisplay;
    QImage   imgThumb;          // ≤ 160 px 长边；可能为空（OK 件被节流、或这一条没带像素）
    QImage   imgPreview;        // NG 件的回看大图（≤ 640 px 长边）；只留最近 nNgPreviews 张
};

class HistoryStore : public QObject {
    Q_OBJECT
public:
    using ThumbFn = std::function<QImage(const HalconCpp::HImage& hoImage, int nMaxSide)>;
    using ClockFn = std::function<qint64()>;

    explicit HistoryStore(int nCapacity = 200, int nNgPreviews = 50, QObject* pParent = nullptr);

    void setThumbnailFn(ThumbFn fn) { m_fnThumb = std::move(fn); }      // 缺省 thumbnailOf；测试注入假的
    void setClock(ClockFn fn) { m_fnClock = std::move(fn); }             // 缺省系统时钟；测试注入
    void setOkThumbIntervalMs(int nMs) { m_nOkThumbIntervalMs = nMs; }   // 缺省 500

    QVector<HistoryEntry> entries() const;    // 最新在前
    QVector<HistoryEntry> ngEntries() const;  // 最新在前，只含 NG（不含被停止的）
    const HistoryEntry*   find(const QString& strStation, quint64 nRunSeq) const;
    int  size() const { return static_cast<int>(m_vecEntries.size()); }
    void clear();

public slots:
    void onRecord(const quartz::ui::RecordView& view);   // 接桥的 recordReady（全量，不是节流器）

signals:
    void changed();

private:
    QVector<HistoryEntry>   m_vecEntries;   // 最旧在前
    int                     m_nCapacity;
    int                     m_nNgPreviews;
    int                     m_nOkThumbIntervalMs = 500;
    ThumbFn                 m_fnThumb;
    ClockFn                 m_fnClock;
    QHash<QString, qint64>  m_mapLastOkThumbMs;   // 工位 → 上一张 OK 缩略图的时刻
};

}
