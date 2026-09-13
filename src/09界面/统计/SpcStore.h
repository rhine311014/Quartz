#pragma once
// 20260913 ZJH H2 P1：SPC 数据层（设计 §6）。住在主线程，接 SignalBridge::recordReady——
// **不是** DisplayThrottle::flushed：节流器每工位只留最新一条、100 ms 刷一次，线速高于 10 件/秒
// 会静默丢件，而 SPC 图漏件会少报违规，比没有图更糟（设计 D-1）。
// 本类不含任何 QWidget，单元用例进程（只有 QCoreApplication）能直接跑。
#include "RecordView.h"
#include "SpcMath.h"
#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260913 ZJH 一条序列的身份：工位 + 节点 + 检查项名（设计 D-8）。
// 同一个显示名（如「直径」）会在不同节点上重复出现，只用名字作键会把两个零件特征混进一张图
struct SpcKey {
    QString strStation;
    QString strNode;
    QString strItem;
    bool operator==(const SpcKey& o) const {
        return strStation == o.strStation && strNode == o.strNode && strItem == o.strItem;
    }
};
inline size_t qHash(const SpcKey& key, size_t seed = 0) noexcept {
    return ::qHash(key.strStation, seed) ^ (::qHash(key.strNode, seed) << 1) ^ (::qHash(key.strItem, seed) << 2);
}

struct SpcPoint {
    double  dValue = 0.0;
    qint64  nTsUs = 0;
    quint64 nPartNo = 0;
    bool    bOk = false;
};

struct SpcSeries {
    QVector<SpcPoint> vecPoints;          // 环形：满 nCapacity 后丢最旧
    double    dLsl = -1e9;                // 规格下限（哨兵 ±1e9 = 不限），来自检查项的 dMin
    double    dUsl = 1e9;
    QString   strUnit;
    SpcLimits limits;                     // 基线冻结后的限线
    bool      bFrozen = false;
    int       nInvalid = 0;               // NaN 点计数（不进缓冲，但要让人知道有多少件没量到）

    // 20260913 ZJH 本序列**历来**追加过的点总数（不是当前缓冲里的个数）。环形缓冲会丢最旧的点，
    // 下标随之漂移，而件号 nPartNo 只有文件夹回放才有递增值（真相机恒为 0，见 ICamera.h:19），
    // 两者都不能当稳定标识。用这个单调计数：缓冲里下标 i 的点，其全局序号 = nTotalAppended - vecPoints.size() + i，
    // 永远唯一、永远单调、与取图来源无关。序列被重置（规格限变化）时归零
    quint64 nTotalAppended = 0;
};

class SpcStore : public QObject {
    Q_OBJECT
public:
    // 20260913 ZJH 基线件数与缓冲深度是构造参数，本切片不做界面设置项（设计 D-9）
    explicit SpcStore(int nBaseline = 50, int nCapacity = 2000, QObject* pParent = nullptr);

    QVector<SpcKey> keys() const;                       // 当前有数据的全部序列，按加入顺序
    // 20260913 ZJH 返回的指针拿到即用、不得跨调用缓存。原因：onRecord 遇到新的「工位+节点+检查项」
    // 组合时会往 QHash 插入新序列，扩容会让先前发出的指针悬空。安全用法：每次要用时重新调 series() 取
    const SpcSeries* series(const SpcKey& key) const;   // 无该序列返回 nullptr
    void recomputeBaseline(const SpcKey& key);          // 「重算基线」按钮：拿缓冲里现有的点重算限线
    void clear();                                       // 换方案/停机时清空
    int baseline() const { return m_nBaseline; }
    void setRuleMask(quint32 nMask) { m_nRuleMask = nMask; }
    quint32 ruleMask() const { return m_nRuleMask; }

public slots:
    void onRecord(const quartz::ui::RecordView& view);

signals:
    // 20260913 ZJH 判异信号在「未命中 → 命中」的跳变时发一次，不是每点都发（设计 D-10）：
    // 同一条规则连续成立时只在第一次发，否则顶栏提示会被同一条违规刷屏
    void violation(const quartz::ui::SpcKey& key, int nRule, quint64 nPartNo);

private:
    void appendPoint(const SpcKey& key, SpcSeries& s, const abi::CheckItem& item, quint64 nPartNo);

    QHash<SpcKey, SpcSeries> m_mapSeries;
    QVector<SpcKey>          m_vecOrder;      // keys() 的稳定顺序（QHash 的遍历序不稳定，下拉框会乱跳）
    QHash<SpcKey, quint32>   m_mapActiveRules;// 每条序列当前已成立的规则位，用于 D-10 的跳变判定
    int      m_nBaseline = 50;
    int      m_nCapacity = 2000;
    quint32  m_nRuleMask = kSpcDefaultRuleMask;
};

}
Q_DECLARE_METATYPE(quartz::ui::SpcKey)
