// 20260913 ZJH H2 P1：SPC 数据层实现。见 SpcStore.h 头注说明为什么接的是 recordReady。
#include "SpcStore.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "Clock.h"
#include "DisplayPack.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P7：instanceTagText（「3 号穴」的写法全仓一处）
#include <algorithm>   // 20260913 ZJH std::max（取最近 N 点的起点）
#include <cmath>

namespace quartz::ui {

namespace {
// 20261029 ZJH 审核 A7-3（用户拍板）：把算出来的基线限线落到序列上。σ̂ > 0 才冻结；
// 全同值（点数够、σ̂ = 0）不冻结、限线不留（之后接着攒，攒满了滚动取最近 N 点），记「基线没有波动」给面板说；点数不足两样都不是。
// 参数: s - 要落的序列; lim - computeLimits 的结果
void applyBaseline(SpcSeries& s, const SpcLimits& lim) {
    const bool bFlat = lim.bValid && !(lim.dSigmaWithin > 0.0);   // 20261029 ZJH 点数够但没有波动（σ̂ = 0）
    s.bFlatBaseline = bFlat;                                         // 20261029 ZJH 面板据此写「基线没有波动，暂不判异」
    s.limits = bFlat ? SpcLimits() : lim;                            // 20261029 ZJH 没有波动不留限线（保持「没冻结 ⇒ 限线无效」，面板与判异都不用另判）
    s.bFrozen = s.limits.bValid;                                     // 20261029 ZJH 有波动的有效限线才冻结
}
}   // namespace

// 20261031 ZJH 构造：基线点数至少 2，缓冲容量至少 10
SpcStore::SpcStore(int nBaseline, int nCapacity, QObject* pParent)
    : QObject(pParent)
    , m_nBaseline(nBaseline < 2 ? 2 : nBaseline)      // 20260913 ZJH 少于 2 点算不出移动极差
    , m_nCapacity(nCapacity < 10 ? 10 : nCapacity) {
    qRegisterMetaType<quartz::ui::SpcKey>("quartz::ui::SpcKey");  // 20261031 ZJH 注册元类型，violation 信号要传 SpcKey
}

// 20261031 ZJH 全部序列键，按加入顺序
QVector<SpcKey> SpcStore::keys() const { return m_vecOrder; }

// 20261031 ZJH 序列在界面上的叫法：节点 · 项，分穴的再加穴位
QString spcKeyText(const SpcKey& key) {
    QString strText = QStringLiteral("%1 · %2").arg(key.strNode, trTool(key.strItem));   // 20260930 ZJH P6g：上屏译（键仍是原文）
    // 20261031 ZJH 分穴的序列补「 · 3 号穴」
    if (key.nCavity >= 0) strText += QStringLiteral(" · ") + abi::instanceTagText(key.nCavity, true);
    return strText;  // 20261031 ZJH 返回界面显示的字
}

// 20261031 ZJH 取一个检查项的全部序列键，按穴位号升序
QVector<SpcKey> SpcStore::keysOf(const QString& strStation, const QString& strNode, const QString& strItem) const {
    QVector<SpcKey> vec;  // 20261031 ZJH 匹配到的序列键
    // 20261031 ZJH 按加入顺序逐个看
    for (const SpcKey& k : m_vecOrder) {
        // 20261031 ZJH 工位、节点、项名都相同就收下
        if (k.strStation == strStation && k.strNode == strNode && k.strItem == strItem) vec.push_back(k);
    }
    // 20260928 ZJH 按穴位号排（加入顺序取决于哪个穴先有料：第一件 1 号穴空时 2 号穴先进来）
    std::stable_sort(vec.begin(), vec.end(), [](const SpcKey& a, const SpcKey& b) { return a.nCavity < b.nCavity; });
    return vec;  // 20261031 ZJH 返回该项全部序列键
}

// 20261031 ZJH 按键取序列，没有返回空指针
const SpcSeries* SpcStore::series(const SpcKey& key) const {
    auto it = m_mapSeries.constFind(key);  // 20261031 ZJH 查这条序列
    return it == m_mapSeries.constEnd() ? nullptr : &it.value();  // 20261031 ZJH 找不到返回空，找到返回它的地址
}

// 20261031 ZJH 把一个检查项全部序列的点并起来，供改限小窗与判定总表用
SpcMerged SpcStore::mergedOf(const QString& strStation, const QString& strNode, const QString& strItem) const {
    SpcMerged m;  // 20261031 ZJH 合并结果
    for (const SpcKey& key : keysOf(strStation, strNode, strItem)) {   // 穴位号升序
        const SpcSeries* pS = series(key);  // 20261031 ZJH 取这一穴的序列
        if (!pS) continue;                  // 20261031 ZJH 取不到就跳过
        if (key.nCavity >= 0) ++m.nCavities;  // 20261031 ZJH 分穴的序列计入穴数
        m.nInvalid += pS->nInvalid;           // 20261031 ZJH 累加没量到的点数
        // 20261031 ZJH 把这条序列缓冲里的点逐个接上
        for (const SpcPoint& p : pS->vecPoints) {
            m.vecValues.push_back(p.dValue);  // 20261031 ZJH 数值
            m.vecRecords.push_back(p.nRecord);  // 20261031 ZJH 记录号，数涉及几件用
            if (m.nFirstTsUs == 0 || p.nTsUs < m.nFirstTsUs) m.nFirstTsUs = p.nTsUs;   // 各穴缓冲的起点不一样，取最早的
        }
    }
    return m;  // 20261031 ZJH 返回合并结果
}

// 20261031 ZJH 清空全部序列、顺序和判异状态
void SpcStore::clear() {
    m_mapSeries.clear();  // 20261031 ZJH 清掉全部序列
    m_vecOrder.clear();   // 20261031 ZJH 清掉加入顺序
    m_mapActiveRules.clear();  // 20261031 ZJH 清掉各序列已成立的规则
}

// 20261031 ZJH 「重算基线」按钮：拿缓冲里最近的点重算这条序列的限线
void SpcStore::recomputeBaseline(const SpcKey& key) {
    auto it = m_mapSeries.find(key);  // 20261031 ZJH 找这条序列
    if (it == m_mapSeries.end()) return;  // 20261031 ZJH 没有这条序列就不做
    SpcSeries& s = it.value();            // 20261031 ZJH 要改的序列
    // 20260913 ZJH 拿缓冲里现有的点重算（最多取最近 m_nBaseline 个）。换型/换批之后用
    QVector<double> vecVals;
    const int nFrom = std::max(0, static_cast<int>(s.vecPoints.size()) - m_nBaseline);  // 20261031 ZJH 最近 m_nBaseline 个点的起点
    // 20261031 ZJH 取出这些点的数值
    for (int i = nFrom; i < s.vecPoints.size(); ++i) vecVals.push_back(s.vecPoints[i].dValue);
    // 20261029 ZJH 审核 A7-3：按钮语义不变（拿最近的点重算）；最近这些点全同值时同样不冻结——接着攒，出现波动再冻（见 applyBaseline）
    applyBaseline(s, computeLimits(vecVals));
    m_mapActiveRules[key] = 0;   // 20260913 ZJH 限线换了，旧的"已成立"状态作废，下次命中重新发信号
}

// 20261031 ZJH 收到一条检测记录：逐个检查项追加进对应序列
void SpcStore::onRecord(const RecordView& view) {
    // 20260913 ZJH pDisplay 为空（异常路径）：整条跳过。不计无效点——那是"没量到"，这是"没有记录"
    if (!view.pDisplay) return;
    const quint64 nPartNo = view.pFrame ? view.pFrame->nPartNo : view.nRunSeq;  // 20261031 ZJH 件号：有帧取帧上的件号，没有取运行序号
    const quint64 nRecord = ++m_nRecords;   // 20260928 ZJH ⑤b P7：这一条记录的号，这一件的所有点同号
    // 20261031 ZJH 逐个检查项处理
    for (const abi::CheckItem& item : view.pDisplay->items) {
        // 20260928 ZJH ⑤b P7（R13）：穴位模式的项按穴分序列；变长逐个（#k 会换号）与普通项不分
        const SpcKey key{view.strStation, item.strNode, item.strName, (item.bCavity && item.nInstance >= 0) ? item.nInstance : -1};
        auto it = m_mapSeries.find(key);  // 20261031 ZJH 找这条序列
        if (it == m_mapSeries.end()) {    // 20261031 ZJH 第一次见到这条序列：新建并记下顺序
            SpcSeries s;                  // 20261031 ZJH 新序列
            s.dLsl = item.dMin;           // 20261031 ZJH 规格下限取检查项的 dMin
            s.dUsl = item.dMax;           // 20261031 ZJH 规格上限取检查项的 dMax
            s.strUnit = item.strUnit;     // 20261031 ZJH 单位
            it = m_mapSeries.insert(key, s);  // 20261031 ZJH 插进序列表，迭代器指向新序列
            m_vecOrder.push_back(key);        // 20261031 ZJH 记下加入顺序
        }
        appendPoint(key, it.value(), item, nPartNo, nRecord);  // 20261031 ZJH 追加这个点并判异
    }
}

// 20261031 ZJH 追加一个点：规格变了先重置，再攒点、冻结基线、判异并在跳变时发信号
void SpcStore::appendPoint(const SpcKey& key, SpcSeries& s, const abi::CheckItem& item, quint64 nPartNo, quint64 nRecord) {
    // 20260913 ZJH 规格限变了 = 换了一把尺（设计 D-6）：旧数据算出来的限线与能力指标对新规格没有意义。
    // 这条判据自成闭环，不需要外部接线告诉 SPC「配方换了」
    if (!qFuzzyCompare(1.0 + s.dLsl, 1.0 + item.dMin) || !qFuzzyCompare(1.0 + s.dUsl, 1.0 + item.dMax)) {
        s.vecPoints.clear();  // 20261031 ZJH 旧点全部丢掉
        s.nInvalid = 0;       // 20261031 ZJH 没量到的计数归零
        s.limits = SpcLimits();    // 20261031 ZJH 限线作废
        s.bFrozen = false;         // 20261031 ZJH 回到未冻结，重新攒基线
        s.bFlatBaseline = false;   // 20261029 ZJH 审核 A7-3：换了尺，「基线没有波动」也跟着作废、从头攒
        s.dLsl = item.dMin;        // 20261031 ZJH 记下新的规格下限
        s.dUsl = item.dMax;        // 20261031 ZJH 记下新的规格上限
        m_mapActiveRules[key] = 0;  // 20261031 ZJH 已成立的规则清零
        // 20260913 ZJH 规格限变了=换了一把尺，旧序列的全局序号对新序列没有意义，
        // 与 vecPoints.clear() 同一处归零，否则下游（SpcPanel 的增量扫描）会把旧序号当成新序列的序号用
        s.nTotalAppended = 0;
    }
    s.strUnit = item.strUnit;  // 20261031 ZJH 单位随检查项更新

    // 20260913 ZJH 修复项 4：原来只拦 NaN，±inf 会混进缓冲——一旦某个 inf 落进基线窗口，
    // computeLimits 算出来的中心线/UCL/LCL 全是 NaN（有限值减无穷、或无穷参与求和），但 bValid
    // 仍然是真（nCount>=2 这一条件照样满足），此后 evaluateRules 用这组 NaN 限线去比较，每一次
    // 比较结果都是 false，于是所有判异规则**静默不报**、图上限线也画不出来，且不手动点一次
    // 「重算基线」永远恢复不了。改成 `!std::isfinite(...)`（一个词）同时拦 NaN 与 ±inf：
    // 量到的数值本该是有限的物理量，不是有限数就一律当"没量到"处理，逻辑上与 NaN 同一类
    if (!std::isfinite(item.dValue)) { ++s.nInvalid; return; }

    SpcPoint pt;  // 20261031 ZJH 新的数据点
    pt.dValue = item.dValue;  // 20261031 ZJH 实测值
    pt.nTsUs = foundation::nowUs();  // 20261031 ZJH 记下采点时刻
    pt.nPartNo = nPartNo;            // 20261031 ZJH 件号
    pt.bOk = item.bOk;      // 20261031 ZJH 这一项本件是否合格
    pt.nRecord = nRecord;   // 20260928 ZJH ⑤b P7：数「涉及几件」用
    s.vecPoints.push_back(pt);       // 20261031 ZJH 追加进缓冲
    // 20260913 ZJH 历来追加过的点总数：在环形裁剪之前计数，保证被裁掉的点也算在内——
    // 这统计的是"历来追加过多少"，不是"现在缓冲里还剩多少"（后者是 vecPoints.size()）
    ++s.nTotalAppended;
    // 20260913 ZJH 环形：满了丢最旧。removeFirst 是 O(n) 的 memmove（2000×32 字节 = 64 KB），
    // 30 件/秒下约 2 MB/s，可忽略；换来的是"图表拿到的永远是一段连续有序的数组"，不必解环
    while (s.vecPoints.size() > m_nCapacity) s.vecPoints.removeFirst();

    // 20260913 ZJH 基线：攒够 m_nBaseline 件算一次限线，此后**冻住**（设计 D-2）
    // 20261029 ZJH 审核 A7-3（用户拍板）：全同值（σ̂ = 0）不冻结、接着攒——攒满之后每来一点都按**最近** m_nBaseline 点重算（滚动窗口），
    // 直到窗口里出现波动才冻结。第一次攒满时最近 N 点就是最早的 N 点，与原来取前 N 点一致
    if (!s.bFrozen && s.vecPoints.size() >= m_nBaseline) {
        QVector<double> vecVals;  // 20261031 ZJH 最近 N 点的数值
        vecVals.reserve(m_nBaseline);               // 20261031 ZJH 预留空间
        const int nFrom = static_cast<int>(s.vecPoints.size()) - m_nBaseline;   // 20261029 ZJH 最近 N 点的起点
        for (int i = nFrom; i < s.vecPoints.size(); ++i) vecVals.push_back(s.vecPoints[i].dValue);   // 20261029 ZJH 取最近 N 点
        applyBaseline(s, computeLimits(vecVals));   // 20261029 ZJH 有波动才冻结；全同值记「基线没有波动」、接着攒
    }
    if (!s.bFrozen) return;   // 基线还没冻结就不判异——那是假警

    // 20260913 ZJH 判异只看最近 15 点（八条规则里窗口最长的是 ⑦ 的 15 点）
    QVector<double> vecRecent;
    const int nFrom = std::max(0, static_cast<int>(s.vecPoints.size()) - 15);  // 20261031 ZJH 最近 15 点的起点，不足 15 点从头取
    // 20261031 ZJH 取出这些点的数值
    for (int i = nFrom; i < s.vecPoints.size(); ++i) vecRecent.push_back(s.vecPoints[i].dValue);
    const QVector<SpcRule> vecHit = evaluateRules(vecRecent, s.limits, m_nRuleMask);  // 20261031 ZJH 按启用的规则判异

    quint32 nNow = 0;  // 20261031 ZJH 本次成立的规则位
    for (SpcRule r : vecHit) nNow |= spcRuleBit(r);  // 20261031 ZJH 并起本次命中的各规则位
    const quint32 nWas = m_mapActiveRules.value(key, 0);  // 20261031 ZJH 上次已成立的规则位
    // 20260913 ZJH 只在「未命中 → 命中」的跳变时发（设计 D-10）。图上的标红不受此限，每个越界点都标
    for (SpcRule r : vecHit) {
        const quint32 nBit = spcRuleBit(r);               // 20261031 ZJH 这条规则对应的位
        if ((nWas & nBit) == 0) emit violation(key, static_cast<int>(r), nPartNo);  // 20261031 ZJH 上次没成立、这次成立才发判异信号
    }
    m_mapActiveRules[key] = nNow;  // 20261031 ZJH 记下本次成立的规则，供下次判跳变
}

}
