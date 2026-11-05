#include "LocalRunHint.h"

#include "ToolStatus.h"   // 20260909 ZJH abi::toolStatusName：算子没留错误文本时退回英文状态名
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260909 ZJH U1-d Task 3：一个节点算不算"异常"，判据与 NodeItem::setBrief 的配色逐条对齐——
// status 非 Ok（Failed/ConfigError/Timeout…）或 status Ok 但自判 bOk 为假（判定节点判 NG），都算。
// 提示区的"有 M 个节点异常"必须和画布上"有 M 张卡片不是绿的"是同一个数，否则用户会去数第二遍
// 20260925 ZJH A6：**Skipped 不算异常**。A5c 之后画布上 Skipped 的卡片是中性描边（「已停用」「未重跑」），
// 不是红的；而改参后 0.3 s 的自动运行只跑本节点、上游全记成 Skipped——原先这里把它们全算成异常，
// 提示行写「有 8 个节点异常（预处理：Skipped）」，用户会以为上游全坏了
bool isNodeAbnormal(const vision::NodeBrief& brief) {
    // 20260928 ZJH ④-r：跳过却被引擎判了不合格（J1 / J3）算异常——画布上它是红卡片，「M 个节点异常」要同数
    if (vision::skippedButNg(brief.status, brief.bOk, brief.skipReason)) return true;
    if (brief.status == abi::ToolStatus::Skipped) return false;   // 没跑，不是坏了
    return !(brief.status == abi::ToolStatus::Ok && brief.bOk);   // 20261031 ZJH 跑通且自判合格才算正常，否则异常
}

// 20260909 ZJH U1-d Task 3：第一个异常节点的「名字：原因」。原因优先取算子自己写的那句人话，
// 算子没写就退回状态名；status 是 Ok 只是自判 NG 的（判定节点），说"判定不通过"。找不到异常节点返回空串。
// 20260914 ZJH M0-T2（U-07）：原文这里要再拿一份 RunReport、按节点名在它的 nodes 里线性找同一个节点取
// strErr——因为当时 NodeBrief 只有 bOk 没有原因。U-07 之后 buildDisplayPack 已经把 nr.strErr 逐节点抄进
// NodeBrief::strError，那次联表查询的结果与 brief.strError 恒等，删掉不改变任何一个字符的输出；
// 换来的是这个函数不再要求调用方手里有 RunReport（产线路径上没有），以及"原因"只剩一个出处
QString firstAbnormalText(const QVector<vision::NodeBrief>& vecNodes) {
    // 20261031 ZJH 按节点顺序找第一个异常的
    for (const vision::NodeBrief& brief : vecNodes) {
        if (!isNodeAbnormal(brief)) continue;                 // 绿的跳过，只找第一张不绿的卡片
        QString strWhy = brief.strError;                      // 算子自己写的人话原因，打包时原样抄进来的
        if (strWhy.isEmpty()) {  // 20261031 ZJH 算子没写原因：按状态补一句
            // 20260909 ZJH 算子没留错误文本：Ok 状态说明它跑通了、只是判定不合格；其余状态直接报英文状态名
            // （NotFound/BadInput/ConfigError/Failed/Timeout/Aborted），那几个词日志里到处都是，运维认得
            strWhy = brief.status == abi::ToolStatus::Ok ? QCoreApplication::translate("quartz::ui::LocalRunHint", "判定不通过")
                                                         : QString::fromLatin1(abi::toolStatusName(brief.status));
        }
        // 20261031 ZJH 交回「节点名：原因」
        return QCoreApplication::translate("quartz::ui::LocalRunHint", "%1：%2").arg(brief.strNode, strWhy);
    }
    return QString();  // 20261031 ZJH 没有异常节点：空串
}

// 20260909 ZJH U1-d Task 3：一次成功的本地运行在提示区该说的那句话。两种措辞，分野在"跑没跑完整条"：
// ① 整条试跑（strLocalNode 空）才敢写 OK/NG——那是工位判定口径（DisplayPack::bOk 的三道闸门）；
// ② 「运行到此」截断了流程，判定节点很可能压根没跑到，此时 pDisplay->bOk 会退化成"合格"（三道闸门里
//    「有判定节点就看它」那一条因为列表为空而恒真）。拿这个值去写 OK 是对用户撒谎——他会以为这条流程
//    判合格了，其实只是判定还没轮到。所以截断的那一路一律只报事实：跑到哪、跑了几个、有没有异常节点
QString localRunHint(const quartz::ui::LocalRunResult& result, const QString& strLocalNode,
                     const QVector<vision::NodeBrief>& vecNodes) {
    int nAbnormal = 0;                                       // 非绿节点数，与画布配色同一个判据
    int nRan = 0;                                            // 20260925 ZJH A6：真跑了的节点数（不含 Skipped）
    // 20261031 ZJH 逐个节点数异常的与真跑了的
    for (const vision::NodeBrief& brief : vecNodes) {
        if (isNodeAbnormal(brief)) ++nAbnormal;              // 20261031 ZJH 异常的计数
        if (brief.status != abi::ToolStatus::Skipped) ++nRan;  // 20261031 ZJH 不是跳过的就算真跑了
    }
    const QString strMs = QStringLiteral("%1 ms").arg(result.nTotalUs / 1000.0, 0, 'f', 1);   // 与卡片体内第二行同格式
    const QString strBad = firstAbnormalText(vecNodes);        // 20261031 ZJH 第一个异常节点的「名字：原因」
    // 20260909 ZJH 数字先转成字符串，下面一律走 QString::arg 的**多参数**重载：单参数连调（.arg(a).arg(b)）是
    // 逐次替换，若前一个参数的内容里恰好含有 "%2" 这样的串（节点名是用户起的，做得到），后一次 arg 就会替换
    // 进那段内容里去。多参数重载一次性替换全部占位符，没有这个洞
    // 20260925 ZJH A6：「N 个节点」数真跑了的。停用节点与单跑时沿用上轮的上游都是 Skipped，
    // 算进去就是「已跑到 X：9 个节点」而其中 8 个根本没跑
    const QString strCount = QString::number(nRan);
    // 20260916 ZJH 「冻结」按钮已删，原来那句「点「冻结」取消可回到实时」不再有对象。
    // 20260927 ZJH ③ P3：尾句改放这一轮的通信小结（「拦下 2 条输出（未发送）」「已发出 1 条（真发）」）——
    // 画布卡片上拦下的节点是绿色 OK，不说一句用户分不清这一轮到底发没发；没有通信调用时为空
    const QString strComm = trialOutputsSummary(result.outputs);
    // 20261031 ZJH 有通信小结就在句末接上，没有就不接
    const QString strTail = strComm.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LocalRunHint", "；%1").arg(strComm);
    // 20261031 ZJH 运行到此：只报跑到哪、跑了几个、有没有异常，不写 OK、NG
    if (!strLocalNode.isEmpty()) {
        // 20261031 ZJH 全部正常与有异常两种说法
        QString strText = nAbnormal == 0
            ? QCoreApplication::translate("quartz::ui::LocalRunHint", "已跑到「%1」：%2 个节点，全部正常，%3").arg(strLocalNode, strCount, strMs)
            : QCoreApplication::translate("quartz::ui::LocalRunHint", "已跑到「%1」：%2 个节点，有 %3 个节点异常，%4").arg(strLocalNode, strCount, QString::number(nAbnormal), strMs);
        // 20261031 ZJH 有异常就在后面括上第一个异常节点
        if (!strBad.isEmpty()) strText += QCoreApplication::translate("quartz::ui::LocalRunHint", "（%1）").arg(strBad);
        return strText + strTail;  // 20261031 ZJH 接上通信小结后交回
    }
    const bool bPassed = result.view.pDisplay && result.view.pDisplay->bOk;   // 整条跑完才认这个工位判定口径
    // 20261031 ZJH 整条试跑：写工位判定 OK 或 NG、节点数与耗时
    QString strText = QCoreApplication::translate("quartz::ui::LocalRunHint", "试跑完成：%1，%2 个节点，%3")
                          .arg(bPassed ? QStringLiteral("OK") : QStringLiteral("NG"), strCount, strMs);
    // 20261031 ZJH 判 NG 且有异常节点时括上第一个
    if (!bPassed && !strBad.isEmpty()) strText += QCoreApplication::translate("quartz::ui::LocalRunHint", "（%1）").arg(strBad);
    return strText + strTail;  // 20261031 ZJH 接上通信小结后交回
}

}
