// 20261007 ZJH BetterVision 对位复刻 P2-5b：PLC 品种动作 → 定位模板跟着清 / 拷（说明见 AlignProductOps.h）
#include "AlignProductOps.h"

#include "BvTemplateEdit.h"   // ui::BvTemplateEditor / bvTemplateEntries：按品种模板的读写（先写回缓冲、改完按需重载）

#include <QCoreApplication>   // QCoreApplication::translate：说明在产生处翻译
#include <QSet>               // 节点去重

namespace quartz::app {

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
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1 不是 BV 粗定位节点，模板不分品种，没动").arg(strName);
            continue;
        }
        // 20261007 ZJH 不分品种（products 空）：各品种共用顶层那一套，清 / 拷都不适用
        if (!editor.perProduct(e.strStation, e.strNode)) {
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1 不分品种（各品种共用一套模板），没动").arg(strName);
            continue;
        }
        const ui::BvProductSets sets = editor.productSets(e.strStation, e.strNode);   // 20261007 ZJH 现在的品种模板
        QString strErr;   // 20261007 ZJH 写失败的原因
        // 20261007 ZJH 复制且源品种有模板：目的品种整套换成源的
        if (bCopy && sets.contains(nSrc)) {
            if (nSrc == nDst) continue;                                              // 20261007 ZJH 拷给自己：什么都不用做
            if (!editor.copyProduct(e.strStation, e.strNode, nSrc, nDst, &strErr)) {
                bAllOk = false;                                                      // 20261007 ZJH 记失败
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
            if (!editor.resetProductUntrained(e.strStation, e.strNode, nDst, &strErr)) {
                bAllOk = false;                                                      // 20261007 ZJH 记失败
                out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 的模板没清成：%3").arg(strName).arg(nDst + 1).arg(strErr);
                continue;
            }
            ++out.nNodesChanged;                                                     // 20261007 ZJH 改了一个
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 是这个节点唯一的品种模板，换成了一份没有训练图的占位"
                                                                                       "（节点仍按品种；这个品种之后报未训练，同 BV 删模板）").arg(strName).arg(nDst + 1);
            continue;
        }
        if (!editor.removeProduct(e.strStation, e.strNode, nDst, &strErr)) {
            bAllOk = false;                                                          // 20261007 ZJH 记失败
            out.lstNotes << QCoreApplication::translate("quartz::app::AlignProductOps", "%1：品种 %2 的模板没删成：%3").arg(strName).arg(nDst + 1).arg(strErr);
            continue;
        }
        ++out.nNodesChanged;                                                         // 20261007 ZJH 改了一个
    }
    if (pOut != nullptr) *pOut = out;   // 20261007 ZJH 交出
    return bAllOk;                      // 20261007 ZJH 全部写成没有
}

}  // namespace quartz::app
