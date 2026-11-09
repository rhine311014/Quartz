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

// 20261109 ZJH 全部重查：数据清空、按方案重建工位表、逐工位回填
void CpkStore::reload() {
    m_mapStations.clear();   // 20261109 ZJH 旧数据作废（换了方案 / 配方：统计项与工位都可能不同）
    m_lstOrder.clear();      // 20261109 ZJH 工位表也重建
    m_mapSeen.clear();       // 20261109 ZJH 见过的检查项随方案重收
    syncFromSolution();      // 20261109 ZJH 按方案建工位表（新工位逐个排回填）
    emit changed();          // 20261109 ZJH 先画成空表（回填回来再画）
}

// 20261109 ZJH 方案里的统计项 / 规格改了：统计项取值变了的工位重查；改名 / 删项不重查；规格变了当场重画
void CpkStore::syncFromSolution() {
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
        if (it->vecItems == vecItems) continue;               // 20261109 ZJH 没变
        // 20261109 ZJH 变了：有没有「取值的键」是新的（新加的项、改了节点 / 项名）——有才要库里的数；只改名 / 单位 / 删项 / 换先后不重查
        bool bNewKey = false;                                 // 20261109 ZJH 有新的取值键
        for (const vision::CpkItem& itNew : vecItems) {       // 20261109 ZJH 逐条新的
            const auto itOld = std::find_if(it->vecItems.cbegin(), it->vecItems.cend(), [&itNew](const vision::CpkItem& o) {
                return o.strId == itNew.strId && o.eKind == itNew.eKind && o.strNode == itNew.strNode && o.strKey == itNew.strKey;   // 20261109 ZJH 同 id 同取值
            });
            if (itOld == it->vecItems.cend()) bNewKey = true;  // 20261109 ZJH 原来没有这条取值
        }
        it->vecItems = vecItems;                              // 20261109 ZJH 换上新的统计项（被删的那条数据留在表里也不显示）
        if (bNewKey) issueFetch(st.strName);                  // 20261109 ZJH 有新取值：按范围重查这个工位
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
    return static_cast<int>(m_mapStations.value(strStation).vecPartTs.size());   // 20261109 ZJH 没有 = 0
}

// 20261109 ZJH 来一件
void CpkStore::onRecord(const RecordView& view) {
    // 20261109 ZJH 中止的、没帧的那一轮不算一件（读库同口径）；没有显示包（异常路径）也跳过
    if (!view.pDisplay || view.bAborted || !view.bHasFrame) return;
    auto it = m_mapStations.find(view.strStation);   // 20261109 ZJH 这个工位有没有统计项
    const QVector<vision::CpkItem> vecItems = it != m_mapStations.end() ? it->vecItems : QVector<vision::CpkItem>();   // 20261109 ZJH 没有 = 空（只记见过的）
    QVector<CpkSeenItem>& seen = m_mapSeen[view.strStation];   // 20261109 ZJH 这个工位见过的检查项
    const QVector<QVector<double>> vecValues = cpkValuesOfCheckItems(view.pDisplay->items, vecItems, &seen);   // 20261109 ZJH 抽值 + 记见过
    if (it == m_mapStations.end()) return;           // 20261109 ZJH 没有统计项：到此为止
    const LivePart part = toLive(vecItems, vecValues, nowMs());   // 20261109 ZJH 这一件（时刻 = 收到那一刻）
    if (it->bLoading) it->vecPending.push_back(part);   // 20261109 ZJH 正在回填：记下（回来后接在库里那一份后面）
    appendPart(it.value(), part, true);              // 20261109 ZJH 先加进此刻的窗口（回填途中表照样跟着来件动）
    scheduleChanged();                               // 20261109 ZJH 排一次重画
}

// 20261109 ZJH 给一个工位排一次回填
void CpkStore::issueFetch(const QString& strStation) {
    auto it = m_mapStations.find(strStation);   // 20261109 ZJH 这个工位
    if (it == m_mapStations.end()) return;       // 20261109 ZJH 不在表里：不排
    ++it->nGen;                                  // 20261109 ZJH 新一代（之前排的回来也作废）
    it->vecPending.clear();                      // 20261109 ZJH 之前记下的途中件由这一次的库数据覆盖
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
    if (m_range.eKind == CpkRange::Kind::Today) req.nFromMs = todayStartMs();   // 20261109 ZJH 今天：零点起
    else req.nLastN = m_range.nLastN;            // 20261109 ZJH 最近 N 件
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

// 20261109 ZJH 回填回来：换成库里那一份 + 途中来的件
void CpkStore::onFetched(const QString& strStation, quint64 nGen, const QVector<vision::CpkItem>& vecReqItems, const CpkFetchResult& res) {
    auto it = m_mapStations.find(strStation);              // 20261109 ZJH 这个工位
    if (it == m_mapStations.end() || it->nGen != nGen) return;   // 20261109 ZJH 工位没了 / 又排过更新的一代：作废
    StationData& d = it.value();                           // 20261109 ZJH 这个工位的数据
    d.bLoading = false;                                    // 20261109 ZJH 回填完了
    d.bTruncated = res.bOk && res.bTruncated;              // 20261109 ZJH 截断了没有
    d.strError = res.bOk ? QString() : res.strError;       // 20261109 ZJH 出错原因
    cpkMergeSeen(&m_mapSeen[strStation], res.vecSeen);     // 20261109 ZJH 库里见过的检查项并进候选
    d.mapSeries.clear();                                   // 20261109 ZJH 窗口从头建
    d.vecPartTs.clear();                                   // 20261109 ZJH 件的时刻也从头
    d.nFirstPart = 0;                                      // 20261109 ZJH 序号从 0
    for (const CpkPart& p : res.vecParts) appendPart(d, toLive(vecReqItems, p.vecValues, p.nTsMs), false);   // 20261109 ZJH 库里那一份（时间升序）
    for (const LivePart& p : d.vecPending) appendPart(d, p, false);   // 20261109 ZJH 途中来的接在后面
    d.vecPending.clear();                                  // 20261109 ZJH 用掉了
    trim(d);                                               // 20261109 ZJH 按范围删窗口外的
    emit changed();                                        // 20261109 ZJH 当场重画
}

// 20261109 ZJH 加一件
void CpkStore::appendPart(StationData& d, const LivePart& part, bool bTrim) {
    const quint64 nSeq = d.nFirstPart + static_cast<quint64>(d.vecPartTs.size());   // 20261109 ZJH 这一件的序号
    d.vecPartTs.push_back(part.nTsMs);                     // 20261109 ZJH 记下时刻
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
    const qsizetype nParts = d.vecPartTs.size();           // 20261109 ZJH 窗口里几件
    if (m_range.eKind == CpkRange::Kind::LastN) {          // 20261109 ZJH 最近 N 件：多出来的从最旧删
        if (nParts > m_range.nLastN) nDrop = nParts - m_range.nLastN;   // 20261109 ZJH 多几件删几件
    } else {                                               // 20261109 ZJH 今天：零点以前的删
        const qint64 nStart = todayStartMs();              // 20261109 ZJH 今天零点
        while (nDrop < nParts && d.vecPartTs.at(nDrop) < nStart) ++nDrop;   // 20261109 ZJH 从最旧数到第一件今天的
    }
    if (nDrop == 0) return;                                // 20261109 ZJH 没有要删的
    d.vecPartTs.remove(0, nDrop);                          // 20261109 ZJH 删时刻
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

// 20261109 ZJH 排一次 changed（没排着才排：合并）
void CpkStore::scheduleChanged() {
    if (!m_changedTimer.isActive()) m_changedTimer.start();   // 20261109 ZJH 200 ms 后发
}

}   // namespace quartz::ui
