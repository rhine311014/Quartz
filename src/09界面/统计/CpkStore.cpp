// 20261109 ZJH CPK 统计 P1：右栏页签「CPK」的数据层（见头文件）
#include "CpkStore.h"
#include "BackgroundIo.h"   // 20261109 ZJH 后台读库线程（读库不在界面线程跑）
#include "DisplayPack.h"    // 20261109 ZJH 记录里的检查项（vision::DisplayPack::items）
#include "Solution.h"       // 20261109 ZJH 方案的工位表

#include <QDateTime>
#include <algorithm>

namespace quartz::ui {

// 20261109 ZJH 构造：合并定时器单发 200 ms（线速几十件 / 秒时表不必每件重画）
CpkStore::CpkStore(const vision::Solution& sol, QObject* pParent) : QObject(pParent), m_sol(sol) {
    m_changedTimer.setSingleShot(true);   // 20261109 ZJH 单发：来件时没排着才排
    m_changedTimer.setInterval(200);      // 20261109 ZJH 200 ms 合并一次
    connect(&m_changedTimer, &QTimer::timeout, this, &CpkStore::changed);   // 20261109 ZJH 到点发 changed
    syncFromSolution();                   // 20261109 ZJH 按方案建一次工位表（还没有读库函数：不回填）
}

// 20261109 ZJH 析构：先停后台线程——收尾一律不再跑（它们会碰本对象的成员）
CpkStore::~CpkStore() {
    if (m_pIo) m_pIo->shutdown();   // 20261109 ZJH 限时停（读库函数看到取消标志会尽快交回）
}

// 20261109 ZJH 接上读库函数：接上即全部重查
void CpkStore::setFetchFn(CpkFetchFn fn) {
    m_fnFetch = std::move(fn);   // 20261109 ZJH 记下
    reload();                    // 20261109 ZJH 按范围从库里回填
}

// 20261109 ZJH 换范围：窗口外的当场删、按新范围重查（库里那一份按新范围换上来之前，先给缩小后的窗口）
void CpkStore::setRange(const CpkRange& range) {
    CpkRange r = range;                              // 20261109 ZJH 收拾一份
    r.nLastN = std::clamp(r.nLastN, 1, kCpkMaxRows);   // 20261109 ZJH N 在 1 到上限之间
    if (r == m_range) return;                        // 20261109 ZJH 没变：不动
    m_range = r;                                     // 20261109 ZJH 记下
    for (auto it = m_mapStations.begin(); it != m_mapStations.end(); ++it) {   // 20261109 ZJH 逐个工位
        trim(it.value());                            // 20261109 ZJH 窗口外的删掉（缩小时当场生效）
        issueFetch(it.key());                        // 20261109 ZJH 按新范围重查（放大时要库里的）
    }
    emit changed();   // 20261109 ZJH 当场重画
}

// 20261109 ZJH 全部重查：按方案重建工位表、逐工位回填
// 20261109 ZJH P2：窗口不清空——换方案 / 配方那一刻还在写库队列里的件（发布了、没落盘）清了就丢；回填回来按件合并（库里有的换成库里那份）
void CpkStore::reload() {
    m_mapSeen.clear();       // 20261109 ZJH 见过的检查项随方案重收
    syncStations(true);      // 20261109 ZJH 按方案建工位表，每个工位重查一次
    emit changed();          // 20261109 ZJH 先按此刻的窗口画（回填回来再画）
}

// 20261109 ZJH 方案里的统计项 / 规格改了：统计项取值变了的工位重查；改名 / 删项不重查；规格变了当场重画
void CpkStore::syncFromSolution() {
    syncStations(false);     // 20261109 ZJH P2：与 reload 共用一份，只是不全查
}

// 20261109 ZJH P2：按方案重建工位表（规则同 P1 的 syncFromSolution；bRefetchAll 时没变的工位也重查）
void CpkStore::syncStations(bool bRefetchAll) {
    bool bChanged = false;                                    // 20261109 ZJH 要不要当场重画
    const vision::CpkSpecMap specs = vision::cpkSpecsOf(m_sol);   // 20261109 ZJH 此刻的规格表
    if (specs != m_specs) {                                   // 20261109 ZJH 规格变了（设置页改了 / 撤销 / 换配方）
        m_specs = specs;                                      // 20261109 ZJH 记下
        bChanged = true;                                      // 20261109 ZJH 当场重算
    }
    QStringList lstNew;   // 20261109 ZJH 此刻有统计项的工位（方案先后）
    for (const vision::StationDef& st : m_sol.stations) {    // 20261109 ZJH 逐个工位
        const QVector<vision::CpkItem> vecItems = vision::cpkItemsOf(st);   // 20261109 ZJH 这个工位的统计项
        if (vecItems.isEmpty()) continue;                     // 20261109 ZJH 没有统计项：不收
        lstNew << st.strName;                                 // 20261109 ZJH 收下
        auto it = m_mapStations.find(st.strName);             // 20261109 ZJH 原来有没有
        if (it == m_mapStations.end()) {                      // 20261109 ZJH 新的工位
            StationData d;                                    // 20261109 ZJH 空数据
            d.vecItems = vecItems;                            // 20261109 ZJH 统计项
            m_mapStations.insert(st.strName, d);              // 20261109 ZJH 收下
            issueFetch(st.strName);                           // 20261109 ZJH 从库里回填
            bChanged = true;                                  // 20261109 ZJH 多了行
            continue;
        }
        if (it->vecItems == vecItems) {                       // 20261109 ZJH 没变
            if (bRefetchAll) issueFetch(st.strName);          // 20261109 ZJH P2：全查（换方案 / 配方）：照样重查
            continue;
        }
        // 20261109 ZJH 变了：有没有「取值的键」是新的（新加的项、改了节点 / 项名）——有才要库里的数；只改名 / 单位 / 删项 / 换先后不重查
        bool bNewKey = false;                                 // 20261109 ZJH 有新的取值键
        for (const vision::CpkItem& itNew : vecItems) {       // 20261109 ZJH 逐条新的
            const auto itOld = std::find_if(it->vecItems.cbegin(), it->vecItems.cend(), [&itNew](const vision::CpkItem& o) {
                return o.strId == itNew.strId && o.eKind == itNew.eKind && o.strNode == itNew.strNode && o.strKey == itNew.strKey;   // 20261109 ZJH 同 id 同取值
            });
            if (itOld == it->vecItems.cend()) bNewKey = true;  // 20261109 ZJH 原来没有这条取值
        }
        it->vecItems = vecItems;                              // 20261109 ZJH 换上新的统计项（被删的那条数据留在表里也不显示）
        if (bNewKey || bRefetchAll) issueFetch(st.strName);   // 20261109 ZJH 有新取值（或全查）：按范围重查这个工位
        bChanged = true;                                      // 20261109 ZJH 行变了
    }
    for (auto it = m_mapStations.begin(); it != m_mapStations.end();) {   // 20261109 ZJH 统计项全删了的工位
        if (lstNew.contains(it.key())) ++it;                  // 20261109 ZJH 还在
        else { it = m_mapStations.erase(it); bChanged = true; }   // 20261109 ZJH 不在了：丢掉
    }
    if (lstNew != m_lstOrder) bChanged = true;                // 20261109 ZJH 先后变了
    m_lstOrder = lstNew;                                      // 20261109 ZJH 记下
    if (bChanged) emit changed();                             // 20261109 ZJH 当场重画（改 USL 当场重算）
}

// 20261109 ZJH 现算的表
QVector<CpkRow> CpkStore::rows() const {
    QVector<CpkRow> vec;                                      // 20261109 ZJH 结果
    for (const QString& strSt : m_lstOrder) {                 // 20261109 ZJH 逐个工位（方案先后）
        const auto itSt = m_mapStations.constFind(strSt);     // 20261109 ZJH 这个工位的数据
        if (itSt == m_mapStations.constEnd()) continue;       // 20261109 ZJH 不会发生
        for (const vision::CpkItem& item : itSt->vecItems) {  // 20261109 ZJH 逐条统计项
            CpkRow row;                                       // 20261109 ZJH 这一行
            row.item = item;                                  // 20261109 ZJH 统计项
            row.spec = m_specs.value(item.strId);             // 20261109 ZJH 本配方的规格（没填 = 缺省：两侧不限）
            row.result = computeCpk(itSt->mapSeries.value(item.strId).vecValues, row.spec);   // 20261109 ZJH 现算
            vec.push_back(row);                               // 20261109 ZJH 收下
        }
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH 有工位在回填
bool CpkStore::loading() const {
    for (const StationData& d : m_mapStations) {   // 20261109 ZJH 逐个工位
        if (d.bLoading) return true;                // 20261109 ZJH 有一个在回填
    }
    return false;   // 20261109 ZJH 都没有
}

// 20261109 ZJH 有工位的回填被截断
bool CpkStore::truncated() const {
    for (const StationData& d : m_mapStations) {   // 20261109 ZJH 逐个工位
        if (d.bTruncated) return true;              // 20261109 ZJH 有一个被截断
    }
    return false;   // 20261109 ZJH 都没有
}

// 20261109 ZJH 第一个出错工位的原因
QString CpkStore::lastError() const {
    for (const QString& strSt : m_lstOrder) {                       // 20261109 ZJH 按工位先后
        const QString strErr = m_mapStations.value(strSt).strError;  // 20261109 ZJH 这个工位的
        if (!strErr.isEmpty()) return strErr;                       // 20261109 ZJH 有就交回
    }
    return QString();   // 20261109 ZJH 都没出错
}

// 20261109 ZJH 后台没有活、没有排着的 changed
bool CpkStore::idle() const {
    return (!m_pIo || m_pIo->idle()) && !loading() && !m_changedTimer.isActive();   // 20261109 ZJH 三样都空
}

// 20261109 ZJH 用例：某条统计项窗口里的值
QVector<double> CpkStore::valuesOf(const QString& strStation, const QString& strId) const {
    return m_mapStations.value(strStation).mapSeries.value(strId).vecValues;   // 20261109 ZJH 没有 = 空
}

// 20261109 ZJH 用例：窗口里有几件
int CpkStore::partCount(const QString& strStation) const {
    return static_cast<int>(m_mapStations.value(strStation).vecParts.size());   // 20261109 ZJH 没有 = 0
}

// 20261109 ZJH P2 用例：窗口里各件的运行序号（先后）
QVector<quint64> CpkStore::partRunSeqs(const QString& strStation) const {
    QVector<quint64> vec;   // 20261109 ZJH 结果
    for (const PartMeta& m : m_mapStations.value(strStation).vecParts) vec.push_back(m.nRunSeq);   // 20261109 ZJH 逐件
    return vec;             // 20261109 ZJH 交回
}

// 20261109 ZJH 来一件
void CpkStore::onRecord(const RecordView& view) {
    // 20261109 ZJH 中止的、没帧的那一轮不算一件（读库同口径）；没有显示包（异常路径）也跳过
    if (!view.pDisplay || view.bAborted || !view.bHasFrame) return;
    auto it = m_mapStations.find(view.strStation);   // 20261109 ZJH 这个工位有没有统计项
    const QVector<vision::CpkItem> vecItems = it != m_mapStations.end() ? it->vecItems : QVector<vision::CpkItem>();   // 20261109 ZJH 没有 = 空（只记见过的）
    QVector<CpkSeenItem>& seen = m_mapSeen[view.strStation];   // 20261109 ZJH 这个工位见过的检查项
    // 20261109 ZJH P2：三类一起抽——检查项从显示包、工具字段与对位结果从随件落盘的数（同库里 items + vals 的口径）
    const QVector<QVector<double>> vecValues = cpkValuesOfRecord(view.pDisplay->items, view.mapVals, vecItems, &seen);   // 20261109 ZJH 抽值 + 记见过
    if (it == m_mapStations.end()) return;           // 20261109 ZJH 没有统计项：到此为止
    // 20261109 ZJH P2：时刻用记录自己的墙钟（库里 ts_ms 就是它：回填合并、「今天」窗口都按同一个数）；没有墙钟时按收到那一刻（认不出是哪一件）
    const bool bKeyed = view.nWallMs != 0;           // 20261109 ZJH 带墙钟 = 认得出
    LivePart part = toLive(vecItems, vecValues, bKeyed ? view.nWallMs : nowMs());   // 20261109 ZJH 这一件
    part.nRunSeq = view.nRunSeq;                     // 20261109 ZJH 运行序号
    part.bKeyed = bKeyed;                            // 20261109 ZJH 认不认得出
    // 20261109 ZJH P2 交界不重：窗口里已有同一件（回填时库里先读到了它，来件这才到）——不再加
    if (bKeyed && it->setKeys.contains(PartKey(part.nTsMs, part.nRunSeq))) return;
    appendPart(it.value(), part, true);              // 20261109 ZJH 加进此刻的窗口（回填途中表照样跟着来件动；回来时按件合并）
    scheduleChanged();                               // 20261109 ZJH 排一次重画
}

// 20261109 ZJH 给一个工位排一次回填
void CpkStore::issueFetch(const QString& strStation) {
    auto it = m_mapStations.find(strStation);   // 20261109 ZJH 这个工位
    if (it == m_mapStations.end()) return;       // 20261109 ZJH 不在表里：不排
    ++it->nGen;                                  // 20261109 ZJH 新一代（之前排的回来也作废）
    if (!m_fnFetch) {                            // 20261109 ZJH 没有读库函数（库没开、用例）：只收运行时的件
        it->bLoading = false;                    // 20261109 ZJH 不在回填
        return;
    }
    it->bLoading = true;                         // 20261109 ZJH 在回填
    if (!m_pIo) m_pIo = std::make_unique<BackgroundIo>(QStringLiteral("CpkStore"));   // 20261109 ZJH 第一次要读库才起线程
    CpkFetchRequest req;                         // 20261109 ZJH 请求（按值带进后台线程）
    req.strStation = strStation;                 // 20261109 ZJH 工位
    req.vecItems = it->vecItems;                 // 20261109 ZJH 统计项（回来的值与它平行）
    req.nToMs = nowMs();                         // 20261109 ZJH 只读到此刻（之后的件运行时一路来）
    if (m_range.eKind == CpkRange::Kind::LastN) {   // 20261109 ZJH 最近 N 件
        req.nLastN = m_range.nLastN;             // 20261109 ZJH N
    } else {                                     // 20261109 ZJH 今天：零点起；P3 本班：班头起
        req.nFromMs = windowStartMs();           // 20261109 ZJH 窗口起点
        if (req.nFromMs > req.nToMs) {           // 20261109 ZJH 本班但此刻在空档里：没有可查的（窗口已按范围删空）
            it->bLoading = false;                // 20261109 ZJH 不在回填
            return;                              // 20261109 ZJH 不查
        }
    }
    req.nMaxRows = kCpkMaxRows;                  // 20261109 ZJH 上限
    const quint64 nGen = it->nGen;               // 20261109 ZJH 这一代
    const CpkFetchFn fn = m_fnFetch;             // 20261109 ZJH 读库函数（拷一份：活里不碰本对象）
    // 20261109 ZJH 活在后台线程跑（只碰按值抓进去的请求与函数），收尾回界面线程（本对象析构之后不跑：BackgroundIo 的约定）
    m_pIo->post([this, req, fn, nGen](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
        CpkFetchResult res = fn(req, bCancel);   // 20261109 ZJH 读库（后台线程）
        // 20261109 ZJH 收尾：界面线程上接回来
        return [this, strStation = req.strStation, vecItems = req.vecItems, nGen, res = std::move(res)] { onFetched(strStation, nGen, vecItems, res); };
    }, [this, strStation, nGen](const QString& strWhy) {   // 20261109 ZJH 读库函数抛了异常（不该发生）：当成读不成
        CpkFetchResult res;      // 20261109 ZJH 空结果
        res.strError = strWhy;   // 20261109 ZJH 原因
        onFetched(strStation, nGen, QVector<vision::CpkItem>(), res);   // 20261109 ZJH 照常收尾（清掉「在回填」）
    });
}

// 20261109 ZJH 回填回来：换成库里那一份 + 窗口里库里没有的件
// 20261109 ZJH P2 交界不丢不重：P1 是「清窗口 → 库里那一份 → 途中件」，发请求之前到的、还在写库队列里没落盘的件就丢了；途中件里库里已读到的又重了一次。
// 改成按件合并：窗口 = 库里那一份 ∪ 此刻窗口里库里没有的件（认不出的件一律留下），按（时刻, 运行序号）排好，再按范围删
void CpkStore::onFetched(const QString& strStation, quint64 nGen, const QVector<vision::CpkItem>& vecReqItems, const CpkFetchResult& res) {
    auto it = m_mapStations.find(strStation);              // 20261109 ZJH 这个工位
    if (it == m_mapStations.end() || it->nGen != nGen) return;   // 20261109 ZJH 工位没了 / 又排过更新的一代：作废
    StationData& d = it.value();                           // 20261109 ZJH 这个工位的数据
    d.bLoading = false;                                    // 20261109 ZJH 回填完了
    d.bTruncated = res.bOk && res.bTruncated;              // 20261109 ZJH 截断了没有
    d.strError = res.bOk ? QString() : res.strError;       // 20261109 ZJH 出错原因
    cpkMergeSeen(&m_mapSeen[strStation], res.vecSeen);     // 20261109 ZJH 库里见过的检查项并进候选
    QVector<LivePart> vecAll;                              // 20261109 ZJH 合并后的全部件
    vecAll.reserve(res.vecParts.size() + d.vecParts.size());   // 20261109 ZJH 预留
    QSet<PartKey> setDb;                                   // 20261109 ZJH 库里那一份的件
    for (const CpkPart& p : res.vecParts) {                // 20261109 ZJH 库里那一份（时间升序；读不成时是空的）
        LivePart lp = toLive(vecReqItems, p.vecValues, p.nTsMs);   // 20261109 ZJH 换成按 id 收
        lp.nRunSeq = p.nRunSeq;                            // 20261109 ZJH 运行序号
        lp.bKeyed = true;                                  // 20261109 ZJH 库里的件都认得出
        setDb.insert(PartKey(lp.nTsMs, lp.nRunSeq));       // 20261109 ZJH 记下
        vecAll.push_back(lp);                              // 20261109 ZJH 收下
    }
    for (const LivePart& p : partsOf(d)) {                 // 20261109 ZJH 此刻窗口里的件（含回填途中来的）
        if (p.bKeyed && setDb.contains(PartKey(p.nTsMs, p.nRunSeq))) continue;   // 20261109 ZJH 库里有：用库里那份（统计项是请求时的全套）
        vecAll.push_back(p);                               // 20261109 ZJH 库里没有（没落盘 / 没落库 / 认不出）：留下，不丢
    }
    // 20261109 ZJH 按（时刻, 运行序号）排：库里的与来件交错时移动极差按真实先后算；稳定排序，同刻同号的保持原先后
    std::stable_sort(vecAll.begin(), vecAll.end(), [](const LivePart& a, const LivePart& b) {
        return a.nTsMs != b.nTsMs ? a.nTsMs < b.nTsMs : a.nRunSeq < b.nRunSeq;   // 20261109 ZJH 先比时刻再比序号
    });
    d.mapSeries.clear();                                   // 20261109 ZJH 窗口从头建
    d.vecParts.clear();                                    // 20261109 ZJH 件的身份也从头
    d.setKeys.clear();                                     // 20261109 ZJH 认得出的件也从头
    d.nFirstPart = 0;                                      // 20261109 ZJH 序号从 0
    for (const LivePart& p : vecAll) appendPart(d, p, false);   // 20261109 ZJH 逐件加回
    trim(d);                                               // 20261109 ZJH 按范围删窗口外的
    emit changed();                                        // 20261109 ZJH 当场重画
}

// 20261109 ZJH P2：把窗口拆回逐件（值按件号分回各件；没有值的件照样一件）
QVector<CpkStore::LivePart> CpkStore::partsOf(const StationData& d) {
    QVector<LivePart> vec(d.vecParts.size());              // 20261109 ZJH 与窗口里的件平行
    for (qsizetype k = 0; k < d.vecParts.size(); ++k) {    // 20261109 ZJH 逐件填身份
        vec[k].nTsMs = d.vecParts.at(k).nTsMs;             // 20261109 ZJH 时刻
        vec[k].nRunSeq = d.vecParts.at(k).nRunSeq;         // 20261109 ZJH 运行序号
        vec[k].bKeyed = d.vecParts.at(k).bKeyed;           // 20261109 ZJH 认不认得出
    }
    for (auto it = d.mapSeries.cbegin(); it != d.mapSeries.cend(); ++it) {   // 20261109 ZJH 逐条统计项的值
        const Series& s = it.value();                      // 20261109 ZJH 这一条
        for (qsizetype j = 0; j < s.vecValues.size(); ++j) {   // 20261109 ZJH 逐个值
            const qint64 nIdx = static_cast<qint64>(s.vecPart.at(j) - d.nFirstPart);   // 20261109 ZJH 属于窗口里第几件
            if (nIdx < 0 || nIdx >= vec.size()) continue;  // 20261109 ZJH 不会发生（trim 同时删值与件）
            vec[nIdx].mapValues[it.key()].push_back(s.vecValues.at(j));   // 20261109 ZJH 分回那一件
        }
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH 加一件
void CpkStore::appendPart(StationData& d, const LivePart& part, bool bTrim) {
    const quint64 nSeq = d.nFirstPart + static_cast<quint64>(d.vecParts.size());   // 20261109 ZJH 这一件的序号
    d.vecParts.push_back(PartMeta{part.nTsMs, part.nRunSeq, part.bKeyed});   // 20261109 ZJH 记下身份
    if (part.bKeyed) d.setKeys.insert(PartKey(part.nTsMs, part.nRunSeq));    // 20261109 ZJH P2：认得出的记进去重表
    for (auto it = part.mapValues.cbegin(); it != part.mapValues.cend(); ++it) {   // 20261109 ZJH 逐条统计项
        Series& s = d.mapSeries[it.key()];                 // 20261109 ZJH 这条的窗口
        for (double dV : it.value()) {                     // 20261109 ZJH 这一件里的每个值（分穴合并）
            s.vecValues.push_back(dV);                     // 20261109 ZJH 值
            s.vecPart.push_back(nSeq);                     // 20261109 ZJH 属于这一件
        }
    }
    if (bTrim) trim(d);   // 20261109 ZJH 按范围删窗口外的
}

// 20261109 ZJH 按范围删窗口外的件
void CpkStore::trim(StationData& d) const {
    qsizetype nDrop = 0;                                   // 20261109 ZJH 要从头删几件
    const qsizetype nParts = d.vecParts.size();            // 20261109 ZJH 窗口里几件
    if (m_range.eKind == CpkRange::Kind::LastN) {          // 20261109 ZJH 最近 N 件：多出来的从最旧删
        if (nParts > m_range.nLastN) nDrop = nParts - m_range.nLastN;   // 20261109 ZJH 多几件删几件
    } else {                                               // 20261109 ZJH 今天：零点以前的删；P3 本班：班头以前的删
        const qint64 nStart = windowStartMs();             // 20261109 ZJH 窗口起点（今天零点 / 本班的班头）
        while (nDrop < nParts && d.vecParts.at(nDrop).nTsMs < nStart) ++nDrop;   // 20261109 ZJH 从最旧数到第一件今天的
    }
    if (nDrop == 0) return;                                // 20261109 ZJH 没有要删的
    for (qsizetype k = 0; k < nDrop; ++k) {                // 20261109 ZJH P2：删掉的件出去重表（之后同一件再来——不会发生——也按新件收）
        const PartMeta& m = d.vecParts.at(k);              // 20261109 ZJH 这一件
        if (m.bKeyed) d.setKeys.remove(PartKey(m.nTsMs, m.nRunSeq));   // 20261109 ZJH 认得出的才在表里
    }
    d.vecParts.remove(0, nDrop);                           // 20261109 ZJH 删身份
    d.nFirstPart += static_cast<quint64>(nDrop);           // 20261109 ZJH 窗口起点后移
    for (Series& s : d.mapSeries) {                        // 20261109 ZJH 逐条统计项
        qsizetype nCut = 0;                                // 20261109 ZJH 这一条要从头删几个值
        while (nCut < s.vecPart.size() && s.vecPart.at(nCut) < d.nFirstPart) ++nCut;   // 20261109 ZJH 属于被删的件的值
        if (nCut == 0) continue;                           // 20261109 ZJH 没有
        s.vecValues.remove(0, nCut);                       // 20261109 ZJH 删值
        s.vecPart.remove(0, nCut);                         // 20261109 ZJH 删件号
    }
}

// 20261109 ZJH 平行表换成按 id 收
CpkStore::LivePart CpkStore::toLive(const QVector<vision::CpkItem>& vecItems, const QVector<QVector<double>>& vecValues, qint64 nTsMs) {
    LivePart p;          // 20261109 ZJH 结果
    p.nTsMs = nTsMs;     // 20261109 ZJH 时刻
    const qsizetype n = std::min(vecItems.size(), vecValues.size());   // 20261109 ZJH 两表对得上的部分（读库失败时值表是空的）
    for (qsizetype i = 0; i < n; ++i) {   // 20261109 ZJH 逐条
        if (!vecValues.at(i).isEmpty()) p.mapValues.insert(vecItems.at(i).strId, vecValues.at(i));   // 20261109 ZJH 有值才收
    }
    return p;   // 20261109 ZJH 交回
}

// 20261109 ZJH 墙钟毫秒
qint64 CpkStore::nowMs() const {
    return m_fnClock ? m_fnClock() : QDateTime::currentMSecsSinceEpoch();   // 20261109 ZJH 假钟优先
}

// 20261109 ZJH 今天本地零点
qint64 CpkStore::todayStartMs() const {
    return QDateTime::fromMSecsSinceEpoch(nowMs()).date().startOfDay().toMSecsSinceEpoch();   // 20261109 ZJH 本地日期的零点
}

// 20261109 ZJH P3：换班次表——范围是「本班」才动窗口：按新表的班头删窗口外的、重查（别的范围与班次无关）
void CpkStore::setShifts(const CpkShiftTable& shifts) {
    if (shifts == m_shifts) return;                       // 20261109 ZJH 没变：不动
    m_shifts = shifts;                                    // 20261109 ZJH 记下
    if (m_range.eKind != CpkRange::Kind::Shift) return;   // 20261109 ZJH 不是本班：窗口不受影响
    for (auto it = m_mapStations.begin(); it != m_mapStations.end(); ++it) {   // 20261109 ZJH 逐个工位
        trim(it.value());                            // 20261109 ZJH 新的班头以前的删掉
        issueFetch(it.key());                        // 20261109 ZJH 按新表的班头重查
    }
    emit changed();   // 20261109 ZJH 当场重画
}

// 20261109 ZJH P3：此刻（数据层的钟）属于哪一班
int CpkStore::currentShift() const {
    int nShift = -1;                                  // 20261109 ZJH 不在任何一班
    cpkCurrentShift(m_shifts, nowMs(), &nShift);      // 20261109 ZJH 算
    return nShift;                                    // 20261109 ZJH 交回
}

// 20261109 ZJH P3：按时刻的范围窗口从哪一刻起——今天 = 本地零点；本班 = 此刻这一班的班头（空档里 = 此刻之后：窗口空）
qint64 CpkStore::windowStartMs() const {
    if (m_range.eKind == CpkRange::Kind::Shift) {     // 20261109 ZJH 本班
        int n = -1;                                   // 20261109 ZJH 此刻那一班
        const CpkSpan sp = cpkCurrentShift(m_shifts, nowMs(), &n);   // 20261109 ZJH 这一班的段
        return n >= 0 ? sp.nFromMs : nowMs() + 1;   // 20261109 ZJH 在班内：班头；空档：此刻之后（窗口空）
    }
    return todayStartMs();                            // 20261109 ZJH 今天：零点
}

// 20261109 ZJH 排一次 changed（没排着才排：合并）
void CpkStore::scheduleChanged() {
    if (!m_changedTimer.isActive()) m_changedTimer.start();   // 20261109 ZJH 200 ms 后发
}

}   // namespace quartz::ui
