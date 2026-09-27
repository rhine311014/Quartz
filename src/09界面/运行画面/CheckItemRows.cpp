#include "CheckItemRows.h"
#include <cmath>

namespace quartz::ui {

// 20260906 ZJH 数值统一按 'g' 格式、6 位有效数字：跟 checkItemRows 的取值口径一致，同一个数在「值」列和
// 「范围」列里显示成同一种写法（如 402.1 而不是一边 402.100000 一边 402.1）
QString formatRange(double dMin, double dMax, const QString& strUnit) {
    const bool bMinUnlimited = abi::CheckItem::unlimited(dMin);   // 下限是否为哨兵（<=-1e9），是则视为「不限下限」
    const bool bMaxUnlimited = abi::CheckItem::unlimited(dMax);   // 上限是否为哨兵（>=1e9），是则视为「不限上限」
    QString strCore;
    if (bMinUnlimited && bMaxUnlimited) {
        // 20260906 ZJH 两边都不限：没有任何数值可显示，直接是破折号，不追加单位（单位是挂在数值后面的，没有数值就没处挂）
        return QStringLiteral("—");
    } else if (bMinUnlimited) {
        // 20260906 ZJH 只有上限：显示「≤ max」
        strCore = QStringLiteral("≤ %1").arg(QString::number(dMax, 'g', 6));
    } else if (bMaxUnlimited) {
        // 20260906 ZJH 只有下限：显示「≥ min」
        strCore = QStringLiteral("≥ %1").arg(QString::number(dMin, 'g', 6));
    } else {
        // 20260906 ZJH 两边都有限值：显示「min ~ max」
        strCore = QStringLiteral("%1 ~ %2").arg(QString::number(dMin, 'g', 6), QString::number(dMax, 'g', 6));
    }
    // 20260906 ZJH 只有落到这三个「有数值」的分支才追加单位；单位为空则不追加多余空格
    if (strUnit.isEmpty()) return strCore;
    return strCore + QStringLiteral(" ") + strUnit;
}

QVector<CheckItemRow> checkItemRows(const QVector<abi::CheckItem>& vecItems, const QString& strNodeFilter) {
    QVector<CheckItemRow> rows;         // 20260906 ZJH 过滤+格式化后的结果行，序号在这里重新连续编号
    int nIndex = 1;                     // 20260906 ZJH 显示序号从 1 起，按「输出到 rows 里的顺序」编号，不是原始下标
    for (int i = 0; i < vecItems.size(); ++i) {
        const abi::CheckItem& ci = vecItems[i];   // 20260915 ZJH M8-T2：带下标遍历，行要记住自己来自第几项
        // 20260906 ZJH 节点过滤：strNodeFilter 空串 = 不过滤（全部保留）；非空则只保留 strNode 精确匹配的项
        if (!strNodeFilter.isEmpty() && ci.strNode != strNodeFilter) continue;
        CheckItemRow row;
        row.nItemIndex = i;   // 20260915 ZJH M8-T2：原始下标，与显示序号无关
        row.strIndex = QString::number(nIndex++);   // 20260906 ZJH 先用当前值赋序号，再自增，保证从 "1" 开始连续
        row.strName = ci.strName;                    // 20260906 ZJH 名称原样透传，不做加工
        const bool bMissing = std::isnan(ci.dValue);  // 20260906 ZJH 量不到/拟合失败等场景算子把 dValue 写成 NaN 表示缺值
        if (bMissing) {
            // 20260906 ZJH 缺值：数值列显示破折号，不接单位（没有数值可言，接了单位反而误导）
            row.strValue = QStringLiteral("—");
            row.state = CheckRowState::Missing;
        } else {
            row.strValue = QString::number(ci.dValue, 'g', 6);
            if (!ci.strUnit.isEmpty()) row.strValue += QStringLiteral(" ") + ci.strUnit;   // 单位非空才接空格+单位
            row.state = ci.bOk ? CheckRowState::Ok : CheckRowState::Ng;   // 非缺值时行状态照抄算子给的判定
        }
        row.strRange = formatRange(ci.dMin, ci.dMax, ci.strUnit);
        // 20260906 ZJH 判定文本：缺值一律 NG（哪怕算子误把 bOk 置 true，也不能显示 OK——NaN 永远不算合格）
        row.strVerdict = (ci.bOk && !bMissing) ? QStringLiteral("OK") : QStringLiteral("NG");
        rows.push_back(row);
    }
    return rows;   // 20260906 ZJH 过滤后剩几条就是几条，序号已在循环里连续重排
}

QVector<CheckItemRow> nodeErrorRows(const QVector<NodeError>& vecErrors, const QString& strNodeFilter, int nFirstIndex) {
    QVector<CheckItemRow> rows;
    int nIndex = nFirstIndex;
    for (const NodeError& err : vecErrors) {
        // 20260914 ZJH 原因为空 = 这个节点这一轮没出事，不占行（正常跑完的节点摆一行会把表撑满）
        if (err.strError.isEmpty()) continue;
        // 20260914 ZJH 过滤口径与 checkItemRows 一致：空串 = 全部，否则只留这个节点
        if (!strNodeFilter.isEmpty() && err.strNode != strNodeFilter) continue;
        CheckItemRow row;
        row.strIndex = QString::number(nIndex++);
        // 20260914 ZJH 节点名与原因合并进第 1 列：那是表里唯一 Stretch 的一列，放不下会自己省略号收尾。
        // 摆进 ResizeToContents 的列会把列宽撑到上千像素，把「判定」挤出可视区（横向滚动条是永久关的）
        row.strName = err.strNode + QStringLiteral("：") + err.strError;
        row.strValue = QStringLiteral("—");             // 没量出来，实测列无值可填
        row.strRange = QStringLiteral("—");             // 失败没有"合格范围"可言，与缺值行同样的破折号
        row.strVerdict = QStringLiteral("失败");         // 与 NG 分开：NG 是量出来超差，失败是根本没量出来
        if (err.bNotJudged) row.strVerdict = QStringLiteral("未判");   // 20260927 ZJH ④：判定停用 / 没有判定参与——没判，不是失败
        row.state = CheckRowState::Ng;                  // 底色走 NG 那一档，现场一眼看到是红的
        rows.push_back(row);
    }
    return rows;
}

}
