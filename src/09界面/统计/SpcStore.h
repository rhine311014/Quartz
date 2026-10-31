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
// 20260928 ZJH ⑤b P7（R13）：再加穴位号——固定穴位模式每穴一条序列（各穴的工艺各不相同，并在一张图上看不出是哪个穴在漂）；
// 变长逐个（#k 按分数排，同一位置每件可能换号）与普通项照旧不分，nCavity = -1。三段花括号初始化的老写法取的就是不分穴那条
struct SpcKey {
    QString strStation;     // 20261031 ZJH 工位名
    QString strNode;        // 20261031 ZJH 节点名
    QString strItem;        // 20261031 ZJH 检查项名，原文
    int     nCavity = -1;   // 20260928 ZJH ⑤b P7：穴位号（0 起）；-1 = 不分穴
    // 20261031 ZJH 四段全相等才是同一条序列，QHash 查找要用
    bool operator==(const SpcKey& o) const {
        // 20261031 ZJH 工位、节点、项名与穴位号逐一比较
        return strStation == o.strStation && strNode == o.strNode && strItem == o.strItem && nCavity == o.nCavity;
    }
};
// 20261031 ZJH SpcKey 的哈希，供 QHash 当键
inline size_t qHash(const SpcKey& key, size_t seed = 0) noexcept {
    // 20261031 ZJH 四段各自哈希后错位异或，减少碰撞
    return ::qHash(key.strStation, seed) ^ (::qHash(key.strNode, seed) << 1) ^ (::qHash(key.strItem, seed) << 2) ^ (::qHash(key.nCavity, seed) << 3);
}
// 20260928 ZJH ⑤b P7：序列在界面上的叫法「节点 · 项」，分穴的再加「 · 3 号穴」（顶栏判异提示与面板同一个写法）
QString spcKeyText(const SpcKey& key);

// 20261031 ZJH 序列里的一个点
struct SpcPoint {
    double  dValue = 0.0;  // 20261031 ZJH 实测值
    qint64  nTsUs = 0;     // 20261031 ZJH 采到的时刻，微秒，稳态时钟
    quint64 nPartNo = 0;   // 20261031 ZJH 件号，只有文件夹回放才递增
    bool    bOk = false;   // 20261031 ZJH 这一项本件判定是否合格
    // 20260928 ZJH ⑤b P7（Ruling ⑤b-aa）：这个点来自 store 收到的第几条记录（1 起）。同一件的 N 个样本同号——
    // 「最近 300 次（50 件）」「涉及 3 件」按它去重数件。不用 RecordView::nRunSeq：工位重装后从头数，缓冲里新旧会撞号
    quint64 nRecord = 0;
};

// 20261031 ZJH 一条 SPC 序列：环形缓冲、规格限、基线限线与状态
struct SpcSeries {
    QVector<SpcPoint> vecPoints;          // 环形：满 nCapacity 后丢最旧
    double    dLsl = -1e9;                // 规格下限（哨兵 ±1e9 = 不限），来自检查项的 dMin
    double    dUsl = 1e9;                 // 20261031 ZJH 规格上限，哨兵 1e9 表示不限，来自检查项的 dMax
    QString   strUnit;                    // 20261031 ZJH 单位，图上和表里显示
    SpcLimits limits;                     // 基线冻结后的限线
    bool      bFrozen = false;            // 20261031 ZJH 基线是否已冻结，冻结后才判异
    // 20261029 ZJH 审核 A7-3（用户拍板）：基线点数够了但全同值（σ̂ = 0）——不冻结（冻住之后任何偏离都算 0σ，八条规则永不报），
    // 限线不留、接着攒（攒满之后滚动取最近 N 点），等基线里出现波动再算；面板据此写「基线没有波动，暂不判异」
    bool      bFlatBaseline = false;
    int       nInvalid = 0;               // NaN 点计数（不进缓冲，但要让人知道有多少件没量到）

    // 20260913 ZJH 本序列**历来**追加过的点总数（不是当前缓冲里的个数）。环形缓冲会丢最旧的点，
    // 下标随之漂移，而件号 nPartNo 只有文件夹回放才有递增值（真相机恒为 0，见 ICamera.h 的 RawFrame::nPartNo），
    // 两者都不能当稳定标识。用这个单调计数：缓冲里下标 i 的点，其全局序号 = nTotalAppended - vecPoints.size() + i，
    // 永远唯一、永远单调、与取图来源无关。序列被重置（规格限变化）时归零
    quint64 nTotalAppended = 0;
};

// 20260928 ZJH ⑤b P7c（R13）：一个检查项全部序列的点并起来——改限小窗与判定总表按「全部穴位合并」取（限值是全部穴共用的）
struct SpcMerged {
    QVector<double>  vecValues;    // 各序列缓冲里的点，按穴位号升序一条条接起来
    QVector<quint64> vecRecords;   // 与 vecValues 平行：每个点来自第几条记录（数「涉及几件」用）
    int     nInvalid = 0;          // 各序列没量到的点数之和
    qint64  nFirstTsUs = 0;        // 最早那一点的时刻（steady clock，与 SpcPoint::nTsUs 同一钟）；没有点为 0
    int     nCavities = 0;         // 分穴的序列有几条（0 = 这一项不分穴）
};

// 20261031 ZJH SPC 数据层：按序列攒点、冻结基线、判异并发信号
class SpcStore : public QObject {
    Q_OBJECT
public:
    // 20260913 ZJH 基线件数与缓冲深度是构造参数，本切片不做界面设置项（设计 D-9）
    explicit SpcStore(int nBaseline = 50, int nCapacity = 2000, QObject* pParent = nullptr);

    QVector<SpcKey> keys() const;                       // 当前有数据的全部序列，按加入顺序
    // 20260928 ZJH ⑤b P7：一个检查项（工位 + 节点 + 项名）的全部序列——穴位模式每穴一条（按穴位号升序），其余就一条
    QVector<SpcKey> keysOf(const QString& strStation, const QString& strNode, const QString& strItem) const;
    // 20260928 ZJH ⑤b P7：这条序列眼下成立着的判异规则（spcRuleBit 的并，0 = 没有）——各穴对比表的「判异」列
    quint32 activeRules(const SpcKey& key) const { return m_mapActiveRules.value(key, 0); }
    // 20260928 ZJH ⑤b P7c：一个检查项全部序列的点并起来（见 SpcMerged）；这一项没有数据时返回空
    SpcMerged mergedOf(const QString& strStation, const QString& strNode, const QString& strItem) const;
    // 20260913 ZJH 返回的指针拿到即用、不得跨调用缓存。原因：onRecord 遇到新的「工位+节点+检查项」
    // 组合时会往 QHash 插入新序列，扩容会让先前发出的指针悬空。安全用法：每次要用时重新调 series() 取
    const SpcSeries* series(const SpcKey& key) const;   // 无该序列返回 nullptr
    void recomputeBaseline(const SpcKey& key);          // 「重算基线」按钮：拿缓冲里现有的点重算限线
    void clear();                                       // 换方案/停机时清空
    int baseline() const { return m_nBaseline; }        // 20261031 ZJH 基线点数：每条序列攒够这么多点才冻结
    void setRuleMask(quint32 nMask) { m_nRuleMask = nMask; }  // 20261031 ZJH 设启用的判异规则掩码
    quint32 ruleMask() const { return m_nRuleMask; }          // 20261031 ZJH 当前启用的判异规则掩码

public slots:
    void onRecord(const quartz::ui::RecordView& view);        // 20261031 ZJH 收到一条检测记录时调，把各检查项追加进对应序列

signals:
    // 20260913 ZJH 判异信号在「未命中 → 命中」的跳变时发一次，不是每点都发（设计 D-10）：
    // 同一条规则连续成立时只在第一次发，否则顶栏提示会被同一条违规刷屏
    void violation(const quartz::ui::SpcKey& key, int nRule, quint64 nPartNo);

private:
    // 20261031 ZJH 把一个检查项的值追加进序列，必要时冻结基线并判异
    void appendPoint(const SpcKey& key, SpcSeries& s, const abi::CheckItem& item, quint64 nPartNo, quint64 nRecord);

    QHash<SpcKey, SpcSeries> m_mapSeries;     // 20261031 ZJH 全部序列，按 SpcKey 查
    QVector<SpcKey>          m_vecOrder;      // keys() 的稳定顺序（QHash 的遍历序不稳定，下拉框会乱跳）
    QHash<SpcKey, quint32>   m_mapActiveRules;  // 每条序列当前已成立的规则位，用于 D-10 的跳变判定
    int      m_nBaseline = 50;                // 20261031 ZJH 攒够多少点冻结基线
    int      m_nCapacity = 2000;              // 20261031 ZJH 每条序列环形缓冲的容量
    quint32  m_nRuleMask = kSpcDefaultRuleMask;  // 20261031 ZJH 启用的判异规则，缺省四条
    quint64  m_nRecords = 0;   // 20260928 ZJH ⑤b P7：收到过几条记录（给点编记录号；只增不减，clear 也不归零——号只用来去重）
};

}
Q_DECLARE_METATYPE(quartz::ui::SpcKey)  // 20261031 ZJH 注册给元类型系统，SpcKey 能跨信号槽传
