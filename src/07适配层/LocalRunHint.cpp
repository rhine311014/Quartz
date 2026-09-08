#include "LocalRunHint.h"

#include "ToolStatus.h"   // 20260909 ZJH abi::toolStatusName：算子没留错误文本时退回英文状态名

namespace quartz::ui {

// 20260909 ZJH U1-d Task 3：一个节点算不算"异常"，判据与 NodeItem::setBrief 的配色逐条对齐——
// status 非 Ok（Failed/ConfigError/Timeout…）或 status Ok 但自判 bOk 为假（判定节点判 NG），都算。
// 提示区的"有 M 个节点异常"必须和画布上"有 M 张卡片不是绿的"是同一个数，否则用户会去数第二遍
bool isNodeAbnormal(const vision::NodeBrief& brief) {
    return !(brief.status == abi::ToolStatus::Ok && brief.bOk);
}

// 20260909 ZJH U1-d Task 3：第一个异常节点的「名字：原因」。原因优先取引擎报告里的 strErr（那是算子自己写的
// 人话），算子没写就退回状态名；status 是 Ok 只是自判 NG 的（判定节点），说"判定不通过"。找不到异常节点返回空串。
// 为什么要两份数据对着找——bOk 只在 NodeBrief 里有，strErr 只在 RunReport 里有，两者按节点名对齐
QString firstAbnormalText(const vision::RunReport& report, const QVector<vision::NodeBrief>& vecNodes) {
    for (const vision::NodeBrief& brief : vecNodes) {
        if (!isNodeAbnormal(brief)) continue;                 // 绿的跳过，只找第一张不绿的卡片
        QString strWhy;
        for (const vision::NodeReport& node : report.nodes) {   // 按名字在报告里找同一个节点，取它的错误文本
            if (node.strName != brief.strNode) continue;
            strWhy = node.strErr;
            break;
        }
        if (strWhy.isEmpty()) {
            // 20260909 ZJH 算子没留错误文本：Ok 状态说明它跑通了、只是判定不合格；其余状态直接报英文状态名
            // （NotFound/BadInput/ConfigError/Failed/Timeout/Aborted），那几个词日志里到处都是，运维认得
            strWhy = brief.status == abi::ToolStatus::Ok ? QStringLiteral("判定不通过")
                                                         : QString::fromLatin1(abi::toolStatusName(brief.status));
        }
        return QStringLiteral("%1：%2").arg(brief.strNode, strWhy);
    }
    return QString();
}

// 20260909 ZJH U1-d Task 3：一次成功的本地运行在提示区该说的那句话。两种措辞，分野在"跑没跑完整条"：
// ① 整条试跑（strLocalNode 空）才敢写 OK/NG——那是工位判定口径（DisplayPack::bOk 的三道闸门）；
// ② 「运行到此」截断了流程，判定节点很可能压根没跑到，此时 pDisplay->bOk 会退化成"合格"（三道闸门里
//    「有判定节点就看它」那一条因为列表为空而恒真）。拿这个值去写 OK 是对用户撒谎——他会以为这条流程
//    判合格了，其实只是判定还没轮到。所以截断的那一路一律只报事实：跑到哪、跑了几个、有没有异常节点
// 20260909 ZJH 修复轮 1（C1 附带）：bOfferUnfreeze 决定要不要带上那句「点「冻结」取消可回到实时」。
// ROI 编辑 / 区域会话 / 检视期间冻结键已经被 enterRoiUi 经 setFreezeEnabled(false) **禁用**了，还去教用户
// "点冻结取消"是一句他照做不了的指令——那种情形下改由调用方补一句"编辑期预览不刷新，画布已上色"
QString localRunHint(const quartz::ui::LocalRunResult& result, const QString& strLocalNode,
                     const QVector<vision::NodeBrief>& vecNodes, bool bOfferUnfreeze) {
    int nAbnormal = 0;                                       // 非绿节点数，与画布配色同一个判据
    for (const vision::NodeBrief& brief : vecNodes) {
        if (isNodeAbnormal(brief)) ++nAbnormal;
    }
    const QString strMs = QStringLiteral("%1 ms").arg(result.nTotalUs / 1000.0, 0, 'f', 1);   // 与卡片体内第二行同格式
    const QString strBad = firstAbnormalText(result.report, vecNodes);
    // 20260909 ZJH 数字先转成字符串，下面一律走 QString::arg 的**多参数**重载：单参数连调（.arg(a).arg(b)）是
    // 逐次替换，若前一个参数的内容里恰好含有 "%2" 这样的串（节点名是用户起的，做得到），后一次 arg 就会替换
    // 进那段内容里去。多参数重载一次性替换全部占位符，没有这个洞
    const QString strCount = QString::number(vecNodes.size());
    // 20260909 ZJH 「点『冻结』取消可回到实时」两条措辞共用：本地结果态下冻结键的语义就是这个，
    // 不说的话用户会以为画面卡死了（连续模式下画面确实不再动）。冻结键此刻被禁用时（编辑态）不说这句
    const QString strTail = bOfferUnfreeze ? QStringLiteral("；点「冻结」取消可回到实时") : QString();
    if (!strLocalNode.isEmpty()) {
        QString strText = nAbnormal == 0
            ? QStringLiteral("已跑到「%1」：%2 个节点，全部正常，%3").arg(strLocalNode, strCount, strMs)
            : QStringLiteral("已跑到「%1」：%2 个节点，有 %3 个节点异常，%4").arg(strLocalNode, strCount, QString::number(nAbnormal), strMs);
        if (!strBad.isEmpty()) strText += QStringLiteral("（%1）").arg(strBad);
        return strText + strTail;
    }
    const bool bPassed = result.view.pDisplay && result.view.pDisplay->bOk;   // 整条跑完才认这个工位判定口径
    QString strText = QStringLiteral("试跑完成：%1，%2 个节点，%3")
                          .arg(bPassed ? QStringLiteral("OK") : QStringLiteral("NG"), strCount, strMs);
    if (!bPassed && !strBad.isEmpty()) strText += QStringLiteral("（%1）").arg(strBad);
    return strText + strTail;
}

}
