// 20261011 ZJH Q3-T2 模板状态（见头文件）
#include "TemplateStatus.h"

#include "RecipeDoc.h"          // vision::assetPrefixOf（版本库按资产前缀分目录）
#include "Solution.h"
#include "TemplateAccess.h"     // readEntryModel / isModelTrained
#include "TemplateEntries.h"    // templateEntries（清单列法同模板制作页）
#include "TemplateVersions.h"   // TemplateVersionStore / onlineVersion
#include "ToolRegistry.h"

#include <QCoreApplication>   // 界面文字翻译（lupdate 只认直接写在 translate 里的字面量；Qt 6 里线程安全，读盘线程上也可调）
#include <QDateTime>
#include <QFileInfo>          // 20261015 ZJH Q12c-T3 清单缓存看文件戳
#include <QJsonObject>
#include <QStringList>
#include <QTimeZone>          // 20261015 ZJH Q12c-T3 修改时间按 UTC 取

namespace quartz::ui {

namespace {

// 20261011 ZJH 最近一次回测一句：「回测通过 · 10-11 16:40 · 摘要」「回测未过 · 时刻 · 原因」「回测已停止 · 时刻」。
// 停止不算没过（同模板制作页 Q2c 评审 F23）；没过时优先说原因（判据写的），没有原因再用摘要
QString backtestText(const QJsonObject& last, bool* pFailed) {
    *pFailed = false;                       // 20261011 ZJH 缺省：没有没过的回测
    if (last.isEmpty()) return QString();   // 20261011 ZJH 没回测过：空串
    QStringList lstParts;                   // 20261011 ZJH 用「 · 」连起来的几段
    if (last.value(QStringLiteral("stopped")).toBool()) {   // 20261011 ZJH 人点了停止：不算没过
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测已停止");  // 20261031 ZJH 写「回测已停止」
    } else if (last.value(QStringLiteral("pass")).toBool() && last.value(QStringLiteral("worse")).toBool()) {  // 20261031 ZJH 通过了但比调之前差（调机态照用的一版）
        // 20261026 ZJH P2-t3 评审 I4：调机态变差也照用的一版——生效了，但要说差在哪（不说「回测通过」）
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "已生效但比调之前差：%1").arg(last.value(QStringLiteral("worseText")).toString());
        const double dTw = last.value(QStringLiteral("t")).toDouble();   // 20261026 ZJH 回测结束时刻
        if (dTw > 0) lstParts << QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(dTw)).toString(QStringLiteral("MM-dd HH:mm"));  // 20261031 ZJH 有结束时刻就接上
        return lstParts.join(QStringLiteral(" · "));   // 20261026 ZJH 摘要是退步原因句，不再接
    } else if (last.value(QStringLiteral("pass")).toBool()) {   // 20261011 ZJH 通过（线上就是这一版）
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测通过");  // 20261031 ZJH 写「回测通过」
    } else {   // 20261011 ZJH 没过：线上仍是旧版本
        *pFailed = true;  // 20261031 ZJH 告诉调用方这次回测没过
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测未过");  // 20261031 ZJH 写「回测未过」
    }
    const double dT = last.value(QStringLiteral("t")).toDouble();   // 20261011 ZJH 回测结束时刻（毫秒；控制器写的）
    if (dT > 0) lstParts << QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(dT)).toString(QStringLiteral("MM-dd HH:mm"));  // 20261031 ZJH 有结束时刻就接上
    const QString strReason = last.value(QStringLiteral("reason")).toString();    // 20261011 ZJH 没生效的原因（只在没过时写）
    const QString strSummary = last.value(QStringLiteral("summary")).toString();  // 20261011 ZJH 判据摘要
    const QString strDetail = (*pFailed && !strReason.isEmpty()) ? strReason : strSummary;  // 20261031 ZJH 没过且有原因就说原因，否则说判据摘要
    if (!strDetail.isEmpty()) lstParts << strDetail;  // 20261031 ZJH 有内容才接上
    return lstParts.join(QStringLiteral(" · "));   // 20261011 ZJH 一句话
}

}   // namespace

// 20261031 ZJH 一步算全方案的模板状态行：先拍快照，再在本线程读盘，不带缓存
QVector<TemplateStatusRow> templateStatusRows(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct) {
    // 20261015 ZJH Q12c-T3：两段连着调——先拍快照（不碰盘），再在本线程照快照读盘（不带缓存，与拆开之前逐字同一套判法）
    return templateStatusRead(templateStatusSnapshot(sol, registry, strRecipesDir, nProduct), nullptr);
}

// 20261031 ZJH 在界面线程拍快照：逐条抄下不读盘就定得了的，要读版本库的抄下建模键与文件键
TemplateStatusSnapshot templateStatusSnapshot(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct) {
    TemplateStatusSnapshot snap;                           // 20261015 ZJH 交回的快照
    snap.strRecipesDir = strRecipesDir;                    // 20261015 ZJH recipes 目录（调用方在界面线程算好）
    snap.strAssetPrefix = vision::assetPrefixOf(sol);      // 20261015 ZJH 资产前缀（方案字段，不碰盘）
    const TemplateEntryList lst = templateEntries(sol, registry, nProduct);   // 20261011 ZJH 清单与模板制作页同一种列法
    snap.vecItems.reserve(lst.vecEntries.size());          // 20261015 ZJH 一条条目一项
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261011 ZJH 逐条：不读盘就定得了的先定，要读版本库的抄下建模键与文件键
        TemplateStatusItem item;                      // 20261015 ZJH 这一条
        item.row.strStation = e.strStation;           // 20261015 ZJH 下面五样原样抄进行里
        item.row.strNode = e.strNode;                 // 20261015 ZJH 节点名
        item.row.strGroupKey = e.strGroupKey;         // 20261015 ZJH 分组键
        item.row.strGroup = e.strGroup;               // 20261015 ZJH 分组标题
        item.row.strLabel = e.strLabel;               // 20261015 ZJH 显示文字
        if (e.eKind == TrainKind::Counter) {   // 20261011 ZJH 训练集：没有版本
            item.row.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "训练集");  // 20261031 ZJH 训练集类的版本列固定写「训练集」
        } else if (e.eKind == TrainKind::Package) {   // 20261011 ZJH 交付包：外部训练，没有版本
            item.row.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "交付包");  // 20261031 ZJH 交付包类的版本列固定写「交付包」
        } else if (e.bMissing) {   // 20261011 ZJH 按品种的节点在这个品种下没有模板：这个品种一上线就找不到
            item.row.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "没有模板");  // 20261031 ZJH 这个品种下没有模板
            item.row.bProblem = true;   // 20261015 ZJH 要人看一眼
        } else {   // 20261011 ZJH 模板类 / BV 槽：读版本库，与当前建模键比出线上版本（读盘那一段做）
            item.bReadStore = true;                           // 20261015 ZJH 要读版本库
            item.model = readEntryModel(sol, registry, e);    // 20261011 ZJH 方案此刻的建模键（只读方案）
            item.strFileKey = e.fileKey();                    // 20261015 ZJH 版本清单文件键
            item.strEntryKey = e.key();                       // 20261029 ZJH 全仓审核：条目逻辑键（读清单时核，撞名的清单不当自己的）
        }
        snap.vecItems.push_back(item);   // 20261015 ZJH 收进快照
    }
    return snap;   // 20261015 ZJH 全方案的快照
}

// 20261031 ZJH 照快照读版本库出状态行，可在任意线程跑，pCache 为空就不缓存，pCancel 置位就中途收手
QVector<TemplateStatusRow> templateStatusRead(const TemplateStatusSnapshot& snap, TemplateManifestCache* pCache, const std::atomic_bool* pCancel) {
    QVector<TemplateStatusRow> vecRows;   // 20261011 ZJH 交回的行（顺序同清单）
    vecRows.reserve(snap.vecItems.size());  // 20261031 ZJH 预留与条目数相同的容量
    const vision::TemplateVersionStore store(snap.strRecipesDir, snap.strAssetPrefix);   // 20261015 ZJH 版本库（只读）
    QSet<QString> setSeen;   // 20261015 ZJH Q12c-T3 本轮读到的清单路径（读完让缓存丢掉方案里已经没有的）
    // 20261015 ZJH 收手标志：读盘前后各看一次——网络盘卡住一次回来之后不再往下读、不再翻译文字（宿主可能正在退出）
    const auto cancelled = [pCancel] { return pCancel && pCancel->load(); };
    for (const TemplateStatusItem& item : snap.vecItems) {   // 20261011 ZJH 逐条：版本、最近回测、要不要人看
        if (cancelled()) return vecRows;   // 20261015 ZJH 收手：交回不完整的行（调用方丢掉）
        TemplateStatusRow r = item.row;    // 20261015 ZJH 快照里已定的部分
        if (item.bReadStore) {   // 20261011 ZJH 模板类 / BV 槽：读版本库，与当前建模键比出线上版本
            QVector<vision::TemplateVersion> vecVersions;   // 20261015 ZJH 读出的版本表
            QJsonObject last;                               // 20261015 ZJH 读出的最近一次回测
            QString strErr;                                 // 20261015 ZJH 读不出的原因
            bool bLoaded = false;   // 20261015 ZJH 版本库读成没有（坏文件交回假，不当空表）
            if (pCache) {   // 20261015 ZJH Q12c-T3 带缓存：戳没变就用记下的
                setSeen.insert(store.manifestPath(r.strStation, item.strFileKey));   // 20261015 ZJH 本轮见过（读完丢掉没见过的）
                // 20261029 ZJH 全仓审核相邻问题（A1-6）：带条目键——撞名的清单读成「版本库读不出」，不把别人的版本当线上
                bLoaded = pCache->load(store, r.strStation, item.strFileKey, &vecVersions, &last, &strErr, item.strEntryKey);
            } else {        // 20261015 ZJH 不带缓存：照旧整份读
                bLoaded = store.load(r.strStation, item.strFileKey, &vecVersions, &last, &strErr, item.strEntryKey);   // 20261029 ZJH 同上，带条目键
            }
            const bool bTrained = isModelTrained(item.model, snap.strRecipesDir);   // 20261015 ZJH 只给模型文件的要看文件在不在（读盘）
            if (cancelled()) return vecRows;   // 20261015 ZJH 读盘回来先看收没收手
            if (bLoaded) r.strBacktest = backtestText(last, &r.bBacktestFailed);   // 20261011 ZJH 没训练的也说：最近那次重训为什么没生效
            if (!bTrained) {   // 20261011 ZJH 没训练：产线找不到东西，最要紧
                r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "未训练");  // 20261031 ZJH 版本列写「未训练」
                r.bProblem = true;  // 20261031 ZJH 标成要人看一眼
            } else if (!bLoaded) {   // 20261011 ZJH 版本库读不出：写明，不当「未登记」（那会让人以为没事）
                r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "版本库读不出：%1").arg(strErr);  // 20261031 ZJH 版本列写读不出的原因
                r.bProblem = true;  // 20261031 ZJH 标成要人看一眼
            } else {   // 20261011 ZJH 线上版本：与当前建模键相同的最新一版；没有 = 训练过但没登记（启用版本前的那份）
                r.nOnline = vision::onlineVersion(vecVersions, item.model);  // 20261031 ZJH 按当前建模键在版本表里找线上那一版
                r.strVersion = r.nOnline > 0 ? QStringLiteral("v%1").arg(r.nOnline) : QCoreApplication::translate("quartz::ui::TemplateStatus", "未登记");  // 20261031 ZJH 找到写 vN，找不到写「未登记」
            }
        }
        vecRows.push_back(r);                  // 20261031 ZJH 收进交回的行
    }
    if (pCache) pCache->retainOnly(setSeen);   // 20261015 ZJH Q12c-T3 一轮读完：方案里已经没有的条目不再记着
    return vecRows;   // 20261011 ZJH 全方案的模板状态行
}

// 20261031 ZJH 读一份版本清单：文件戳与写序号都没变就用记下的，否则真读并记下，返回是否读成
bool TemplateManifestCache::load(const vision::TemplateVersionStore& store, const QString& strStation, const QString& strFileKey,
                                 QVector<vision::TemplateVersion>* pOut, QJsonObject* pLast, QString* pErr, const QString& strEntryKey) {
    const QString strPath = store.manifestPath(strStation, strFileKey);   // 20261015 ZJH 缓存键 = 清单绝对路径
    // 20261015 ZJH 次序要紧：先取写序号、再看文件戳、最后读——中间被写了，记下的序号或戳一定比文件旧，下一轮一定重读（只会多读一次，不会一直旧）
    const quint64 nSerial = vision::manifestWriteSerial(strPath);   // 20261015 ZJH 本进程对它写过几次
    const QFileInfo fi(strPath);                                    // 20261015 ZJH 新建一个：QFileInfo 自带缓存，复用会拿到旧的戳
    const bool bExists = fi.exists();                               // 20261015 ZJH 在不在（一次取属性，下面两样用缓存）
    const qint64 nSize = bExists ? fi.size() : -1;                  // 20261015 ZJH 大小
    const qint64 nMtimeMs = bExists ? fi.lastModified(QTimeZone::UTC).toMSecsSinceEpoch() : 0;   // 20261015 ZJH 修改时间（UTC，省掉本地时区换算）
    const auto itHit = m_hash.find(strPath);                        // 20261015 ZJH 记过没有（命中要数次数：非常量迭代器）
    // 20261015 ZJH 命中 = 四样都没变、记下时不「太近」、上次读成了（读失败不信：B-I1）、还没连续命中满 kMaxHits 次（A-M5）
    // 20261029 ZJH 全仓审核：另要求条目键相同——撞名的两个条目共用这个路径，A 读成的结果不能交给 B（两条交替读时各自重读，撞名少见，不另开缓存位）
    if (itHit != m_hash.end() && !itHit->bRacy && itHit->bOk && itHit->nHits < kMaxHits && itHit->nSerial == nSerial && itHit->bExists == bExists
        && itHit->nSize == nSize && itHit->nMtimeMs == nMtimeMs && itHit->strEntryKey == strEntryKey) {
        ++itHit->nHits;   // 20261015 ZJH 又命中一次
        if (pOut) *pOut = itHit->vecVersions;   // 20261015 ZJH 用记下的（不读、不解析）
        if (pLast) *pLast = itHit->last;        // 20261031 ZJH 最近一次回测也用记下的
        return true;   // 20261015 ZJH 只有读成的才会命中
    }
    Item item;   // 20261015 ZJH 新记一份
    item.nSerial = nSerial;  // 20261031 ZJH 记下读之前取的写序号
    item.bExists = bExists;  // 20261031 ZJH 记下文件在不在
    item.nSize = nSize;      // 20261031 ZJH 记下文件大小
    item.nMtimeMs = nMtimeMs;         // 20261031 ZJH 记下修改时间
    // 20261015 ZJH 修改时间离现在不到 kRacyMs（含时钟往回的负数）：同一个时钟跳内可能还会再写一次而戳不变，不信，下一轮照读
    item.bRacy = bExists && (QDateTime::currentMSecsSinceEpoch() - nMtimeMs) < kRacyMs;
    item.strEntryKey = strEntryKey;   // 20261029 ZJH 全仓审核：记下这次核的条目键（命中要求相同）
    item.bOk = store.load(strStation, strFileKey, &item.vecVersions, &item.last, &item.strErr, strEntryKey);   // 20261015 ZJH 真读（取那份清单的锁）；20261029 ZJH 带条目键
    ++m_nParses;   // 20261015 ZJH 记一次解析（用例数命中用）
    if (pOut) *pOut = item.vecVersions;   // 20261031 ZJH 交回读出的版本表
    if (pLast) *pLast = item.last;        // 20261031 ZJH 交回读出的最近一次回测
    if (!item.bOk && pErr) *pErr = item.strErr;  // 20261031 ZJH 读失败且调用方要原因就交回
    const bool bOk = item.bOk;            // 20261015 ZJH 先抄出结论（下面 item 被移走）
    m_hash.insert(strPath, std::move(item));   // 20261015 ZJH 记下（同路径覆盖）
    return bOk;   // 20261015 ZJH 读成没有
}

// 20261031 ZJH 一轮读完后只保留这一轮见过的清单路径
void TemplateManifestCache::retainOnly(const QSet<QString>& setPaths) {
    for (auto it = m_hash.begin(); it != m_hash.end();) {   // 20261015 ZJH 逐份：不在这一轮里的丢掉
        if (setPaths.contains(it.key())) {                  // 20261031 ZJH 这一轮见过：留着
            ++it;  // 20261031 ZJH 看下一份
        } else {   // 20261031 ZJH 这一轮没见过：方案里已经没有这条
            it = m_hash.erase(it);  // 20261031 ZJH 从缓存里删掉，迭代器移到下一份
        }
    }
}

// 20261031 ZJH 连续失败计数的键：工位/节点
QString TemplateFailTracker::keyOf(const QString& strStation, const QString& strNode) {
    return strStation + QLatin1Char('/') + strNode;   // 20261011 ZJH 同模板条目逻辑键的前半（工位/节点）
}

// 20261031 ZJH 换关注集：新集合里没有的节点计数一并丢掉
void TemplateFailTracker::setWatched(const QSet<QString>& setKeys) {
    m_setWatched = setKeys;   // 20261011 ZJH 新的关注集
    for (auto it = m_mapStreak.begin(); it != m_mapStreak.end();) {   // 20261011 ZJH 不再关注的计数丢掉（节点删了 / 换了方案）
        if (m_setWatched.contains(it.key())) {                        // 20261031 ZJH 仍在关注：留着
            ++it;             // 20261031 ZJH 看下一个
        } else {              // 20261031 ZJH 不再关注
            it = m_mapStreak.erase(it);  // 20261031 ZJH 丢掉它的计数，迭代器移到下一个
        }
    }
}

// 20261031 ZJH 记一件记录的节点简报：关注节点没找到加一、找到清零，返回计数是否变了
bool TemplateFailTracker::onNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes) {
    bool bChanged = false;   // 20261011 ZJH Q3-T5 关注节点的计数有没有变
    for (const vision::NodeBrief& b : vecNodes) {   // 20261011 ZJH 一件记录里的每个节点
        const QString strKey = keyOf(strStation, b.strNode);  // 20261031 ZJH 这个节点的计数键
        if (!m_setWatched.contains(strKey)) continue;   // 20261011 ZJH 不是模板节点：判定 / 测量的 NG 不数
        if (b.status == abi::ToolStatus::Skipped || b.status == abi::ToolStatus::Aborted) continue;   // 20261011 ZJH 跳过 / 被停止：不算失败也不算成功
        if (b.bOk) {                      // 20261031 ZJH 找到了
            bChanged = m_mapStreak.remove(strKey) || bChanged;   // 20261011 ZJH 找到了：清零（Qt 6 的 remove 交回删没删；原来就是 0 不算变）
        } else {  // 20261031 ZJH 没找到或出错
            m_mapStreak[strKey] += 1;     // 20261011 ZJH 没找到（或出错）：连续件数 +1
            bChanged = true;              // 20261031 ZJH 计数变了
        }
    }
    return bChanged;   // 20261011 ZJH 交回
}

// 20261031 ZJH 取某节点的连续失败件数
int TemplateFailTracker::streak(const QString& strStation, const QString& strNode) const {
    return m_mapStreak.value(keyOf(strStation, strNode), 0);   // 20261011 ZJH 没记过 = 0
}

// 20261031 ZJH 全清连续失败计数
void TemplateFailTracker::clear() {
    m_mapStreak.clear();   // 20261011 ZJH 换型：全清（关注集由调用方随新方案重设）
}

}  // namespace quartz::ui
