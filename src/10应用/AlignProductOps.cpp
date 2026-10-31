// 20261007 ZJH BetterVision 对位复刻 P2-5b：PLC 品种动作 → 定位模板跟着清 / 拷（说明见 AlignProductOps.h）
#include "AlignProductOps.h"

#include "BvTemplateEdit.h"   // ui::BvTemplateEditor / bvTemplateEntries：按品种模板的读写（先写回缓冲、改完按需重载）
#include "BvTemplateWiring.h"  // 20261007 ZJH P2 收口 M2：makeBvTemplateHooks（同步器的编辑器钩子）
#include "Logger.h"           // 20261007 ZJH QZ_LOGI / QZ_LOGW：同步留痕
#include "SolutionAssembler.h"   // 20261007 ZJH 按工位名找运行实例
#include "StationRunner.h"    // 20261007 ZJH 参数入队水位

#include <QCoreApplication>   // QCoreApplication::translate：说明在产生处翻译
#include <QSet>               // 节点去重
#include <utility>            // 20261007 ZJH std::pair

namespace quartz::app {

// 20261031 ZJH PLC 品种动作落到各定位节点：复制就把源品种模板拷给目的品种，清空就删目的品种模板，全部写成才返回真
bool applyAlignProductOp(ui::BvTemplateEditor& editor, const QJsonObject& alignSegment, const QString& strWorkstation,
                         int nOp, int nSrc, int nDst, AlignProductOpOutcome* pOut) {
    AlignProductOpOutcome out;   // 20261007 ZJH 结果
    bool bAllOk = true;          // 20261007 ZJH 有没有节点写失败
    const bool bCopy = (nOp == 1);   // 20261007 ZJH 1 = 复制（align::AlignProductOp::Copied）；0 = 清空
    QSet<QString> setDone;       // 20261007 ZJH 处理过的（工位 / 节点）：同一节点映射成几类 Mark 也只动一次
    // 20261007 ZJH 逐个入口（这个 BV 工位每个位置映射的目标 / 对象 / 标定 / 虚拟对象节点）
    for (const ui::BvTemplateEntry& e : ui::bvTemplateEntries(alignSegment, strWorkstation)) {
        const QString strKey = e.strStation + QLatin1Char('/') + e.strNode;   // 20261007 ZJH 去重键
        if (setDone.contains(strKey)) continue;                              // 20261007 ZJH 已经处理过
        setDone.insert(strKey);                                              // 20261007 ZJH 记下
        const QString strName = QCoreApplication::translate("quartz::app::AlignProductOps", "%1 / %2").arg(e.strStation, e.strNode);   // 20261007 ZJH 说明里的点名
        // 20261007 ZJH 不是 BV 粗定位节点：模板不在 products 里，没有可动的（别的定位工具不分品种）
        if (!editor.isBvNode(e.strStation, e.strNode)) {
            // 20261031 ZJH 记一条说明，不算失败
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1 不是 BV 粗定位节点，模板不分品种，没动").arg(strName);
            continue;
        }
        // 20261007 ZJH 不分品种（products 空）：各品种共用顶层那一套，清 / 拷都不适用
        if (!editor.perProduct(e.strStation, e.strNode)) {
            // 20261031 ZJH 记一条说明，不算失败
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1 不分品种（各品种共用一套模板），没动").arg(strName);
            continue;
        }
        const ui::BvProductSets sets = editor.productSets(e.strStation, e.strNode);   // 20261007 ZJH 现在的品种模板
        QString strErr;   // 20261007 ZJH 写失败的原因
        // 20261007 ZJH 复制且源品种有模板：目的品种整套换成源的
        if (bCopy && sets.contains(nSrc)) {
            if (nSrc == nDst) continue;                                              // 20261007 ZJH 拷给自己：什么都不用做
            // 20261031 ZJH 把源品种的整套模板拷成目的品种的，没拷成就记失败
            if (!editor.copyProduct(e.strStation, e.strNode, nSrc, nDst, &strErr)) {
                bAllOk = false;                                                      // 20261007 ZJH 记失败
                // 20261031 ZJH 点名节点与品种，交出失败原因
                out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 → %3 的模板没拷成：%4").arg(strName).arg(nSrc + 1).arg(nDst + 1).arg(strErr);
                continue;
            }
            ++out.nNodesChanged;                                                     // 20261007 ZJH 改了一个
            continue;
        }
        // 20261007 ZJH 清空（或复制一个没有模板的品种 = BV 拷空目录）：目的品种的模板删掉
        if (!sets.contains(nDst)) continue;                                          // 20261007 ZJH 本来就没有：不用动
        // 20261007 ZJH 它是唯一的品种模板：删光会让节点退回「不分品种」、所有品种共用顶层那一套——被清的品种反而找得到 Mark。
        // 20261007 ZJH P2-5b 评审 m6：改成写一份没训练的占位（节点仍按品种，这个品种报未训练，与 BV 删模板后搜索失败一致）
        if (sets.size() == 1) {
            // 20261031 ZJH 写一份没训练的占位，没写成就记失败
            if (!editor.resetProductUntrained(e.strStation, e.strNode, nDst, &strErr)) {
                bAllOk = false;                                                      // 20261007 ZJH 记失败
                // 20261031 ZJH 点名节点与品种，交出失败原因
                out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 的模板没清成：%3").arg(strName).arg(nDst + 1).arg(strErr);
                continue;
            }
            ++out.nNodesChanged;                                                     // 20261007 ZJH 改了一个
            // 20261031 ZJH 记一条说明：唯一模板被换成未训练的占位
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 是这个节点唯一的品种模板，换成了一份没有训练图的占位"
                                                                                       "（节点仍按品种；这个品种之后报未训练，同 BV 删模板）").arg(strName).arg(nDst + 1);
            continue;
        }
        // 20261031 ZJH 不是唯一模板：直接删掉目的品种那一份，没删成就记失败
        if (!editor.removeProduct(e.strStation, e.strNode, nDst, &strErr)) {
            bAllOk = false;                                                          // 20261007 ZJH 记失败
            // 20261031 ZJH 点名节点与品种，交出失败原因
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 的模板没删成：%3").arg(strName).arg(nDst + 1).arg(strErr);
            continue;
        }
        ++out.nNodesChanged;                                                         // 20261007 ZJH 改了一个
    }
    if (pOut != nullptr) *pOut = out;   // 20261007 ZJH 交出
    return bAllOk;                      // 20261007 ZJH 全部写成没有
}

// 20261031 ZJH 同步之前记下这个 BV 工位所用各位置工位的参数入队水位
AlignRunnerMarks markAlignRunners(SolutionAssembler& assembler, const QJsonObject& alignSegment, const QString& strWorkstation) {
    AlignRunnerMarks marks;   // 20261007 ZJH 输出
    QSet<QString> setSeen;    // 20261007 ZJH 已记的工位（几类 Mark 在同一工位只记一次）
    // 20261007 ZJH 逐个入口（这个 BV 工位各位置映射的节点）的工位
    for (const ui::BvTemplateEntry& e : ui::bvTemplateEntries(alignSegment, strWorkstation)) {
        if (setSeen.contains(e.strStation)) continue;                       // 20261007 ZJH 记过了
        setSeen.insert(e.strStation);                                       // 20261007 ZJH 记下
        vision::StationRunner* pRunner = assembler.runner(e.strStation);    // 20261007 ZJH 本机运行实例
        if (pRunner == nullptr) continue;                                   // 20261007 ZJH 本机不跑它（没有可等的）
        marks.vecItems.push_back({pRunner, e.strStation, pRunner->paramsQueuedSeq()});   // 20261007 ZJH 同步之前的水位
    }
    return marks;   // 20261007 ZJH 交回
}

// 20261031 ZJH 根据同步前后的水位做一个应用探针，交给引擎轮询
std::function<int(QString*)> alignAppliedProbe(const AlignRunnerMarks& marks) {
    // 20261007 ZJH 每个工位同步之后的水位（这一刻之前入队的都要应用）
    QVector<std::pair<AlignRunnerMarks::Item, quint64>> vecWait;   // 20261007 ZJH （同步前, 同步后）
    // 20261031 ZJH 逐个位置工位比较同步前后的水位
    for (const AlignRunnerMarks::Item& it : marks.vecItems) {
        const quint64 nAfter = it.pRunner->paramsQueuedSeq();         // 20261007 ZJH 同步之后的水位
        if (nAfter > it.nBefore) vecWait.push_back({it, nAfter});     // 20261007 ZJH 同步期间真入过队才要等
    }
    // 20261007 ZJH 探针：逐个工位问（引擎线程上调）
    return [vecWait](QString* pWhy) -> int {
        bool bAll = true;   // 20261007 ZJH 全都应用了
        // 20261031 ZJH 逐个要等的工位问它这一段入队的参数应用了没有
        for (const auto& [it, nAfter] : vecWait) {
            QString strWhy;                                                          // 20261007 ZJH 原因
            const int n = it.pRunner->paramsAppliedState(it.nBefore, nAfter, &strWhy);   // 20261007 ZJH 这一段应用了没有
            // 20261007 ZJH 有应用失败的：点名工位交回失败
            if (n < 0) {
                // 20261031 ZJH 把失败原因交给调用方
                if (pWhy != nullptr) *pWhy = QCoreApplication::translate("quartz::app::AlignProductOps", "工位 %1 没应用上：%2").arg(it.strStation, strWhy);
                return -1;  // 20261031 ZJH 有应用失败，探针回 −1
            }
            if (n == 0) bAll = false;                                                // 20261007 ZJH 还在队里
        }
        return bAll ? 1 : 0;   // 20261007 ZJH 交回
    };
}

// 20261031 ZJH 构造同步器：只记下借用的对象与运行数据来源
AlignProductOpSyncer::AlignProductOpSyncer(vision::Solution& solution, const vision::ToolRegistry& registry, SolutionAssembler& assembler, StoreFn fnStore)
    : m_solution(solution), m_registry(registry), m_assembler(assembler), m_fnStore(std::move(fnStore)) {}   // 20261007 ZJH 全部借用

// 20261031 ZJH 处理一个品种动作事件：改节点模板、留痕、在回执上 complete
void AlignProductOpSyncer::apply(const QString& strWorkstation, const align::AlignProductOpEvent& ev, AlignProductOpOutcome* pOut) {
    std::lock_guard<std::mutex> lock(m_mutex);                                             // 20261007 ZJH 几个引擎的事件串行
    const AlignRunnerMarks marks = markAlignRunners(m_assembler, m_solution.align, strWorkstation);   // 20261007 ZJH 同步之前的水位
    ui::BvTemplateEditor ed(m_solution, m_registry);                                       // 20261007 ZJH 无状态的编辑器（状态在节点参数里）
    ed.setHooks(makeBvTemplateHooks(m_fnStore));                                           // 20261007 ZJH 钩子
    AlignProductOpOutcome out;                                                             // 20261007 ZJH 结果
    const bool bOk = applyAlignProductOp(ed, m_solution.align, strWorkstation, static_cast<int>(ev.eOp), ev.nSrc, ev.nDst, &out);   // 20261007 ZJH 清 / 拷
    for (const QString& strNote : out.lstNotes) QZ_LOGI("AlignProductOps", QStringLiteral("品种动作 %1：%2").arg(strWorkstation, strNote));   // 20261007 ZJH 逐条留痕
    // 20261007 ZJH 回执：成功带应用探针；有节点没改成按失败（原因拼上说明）
    if (ev.pReceipt) {
        if (bOk) ev.pReceipt->complete(true, QString(), alignAppliedProbe(marks));   // 20261007 ZJH 成功：带应用探针
        else ev.pReceipt->complete(false, out.lstNotes.join(QStringLiteral("；")));   // 20261007 ZJH 全角分号是分隔符（i18n: skip）
    }
    if (!bOk) QZ_LOGW("AlignProductOps", QStringLiteral("品种动作 %1 有节点没同步成").arg(strWorkstation));   // 20261007 ZJH 留痕
    if (pOut != nullptr) *pOut = out;   // 20261007 ZJH 交出
}

}  // namespace quartz::app
