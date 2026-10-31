// 20261007 ZJH BetterVision 对位复刻 P2-5b：FCPI 切显示工位的纯逻辑（说明见 AlignDisplaySwitch.h）
#include "AlignDisplaySwitch.h"

#include <QJsonArray>   // workstations / positions 数组
#include <QMap>         // 位置号 → 工位（按位置号排序）

namespace quartz::ui {

// 20261031 ZJH 按 BV 工位序号（1 起）取它各位置映射到的 Quartz 工位与标题，越界返回假
bool alignDisplayStationsOf(const QJsonObject& alignSegment, int nIndex, QStringList* pStations, QString* pTitle) {
    const QJsonArray arrWs = alignSegment.value(QStringLiteral("workstations")).toArray();   // 20261007 ZJH BV 工位表（方案里的排列顺序）
    // 20261007 ZJH 越界（0 = 全部不走这里；负数、超过工位数）
    if (nIndex < 1 || nIndex > arrWs.size()) {
        return false;  // 20261031 ZJH 序号越界，不交任何东西
    }
    const QJsonObject oWs = arrWs.at(nIndex - 1).toObject();   // 20261007 ZJH 第 nIndex 个
    QMap<int, QString> mapByPos;                                // 20261007 ZJH 位置号 → 位置工位（QMap 按键升序）
    const QJsonArray arrPos = oWs.value(QStringLiteral("positions")).toArray();   // 20261007 ZJH 位置映射
    // 20261007 ZJH 逐个位置收它的工位（没映射的跳过）
    for (int i = 0; i < arrPos.size(); ++i) {
        const QJsonObject oPos = arrPos.at(i).toObject();                          // 20261007 ZJH 一个位置
        const QString strStation = oPos.value(QStringLiteral("station")).toString();   // 20261007 ZJH 它的工位
        if (strStation.isEmpty()) continue;                                        // 20261007 ZJH 没映射
        mapByPos.insert(oPos.value(QStringLiteral("index")).toInt(i), strStation);  // 20261007 ZJH 缺 index 按数组下标
    }
    QStringList lst;   // 20261007 ZJH 去重后的工位（共用一个工位的几个位置只列一次）
    // 20261031 ZJH 按位置号顺序去重收工位
    for (const QString& s : mapByPos) {
        if (!lst.contains(s)) lst << s;  // 20261031 ZJH 没收过才收
    }
    if (pStations) *pStations = lst;   // 20261007 ZJH 交出
    // 20261007 ZJH 标题：工位名 + 显示名
    if (pTitle) {
        const QString strName = oWs.value(QStringLiteral("name")).toString();          // 20261007 ZJH 工位名
        const QString strDisp = oWs.value(QStringLiteral("displayName")).toString();   // 20261007 ZJH 显示名
        *pTitle = strDisp.isEmpty() ? strName : QStringLiteral("%1 %2").arg(strName, strDisp);  // 20261031 ZJH 有显示名就接在工位名后面
    }
    return true;   // 20261007 ZJH 成功
}

// 20261031 ZJH 收到切显示工位的索引：同值不切，0 切到全部，其余按映射取工位，取不到不切
bool AlignDisplaySwitch::decide(const QJsonObject& alignSegment, int nIndex, QStringList* pStations, QString* pTitle) {
    // 20261007 ZJH 同值不重复切（BV 主窗口只在索引与上次不同时切，VisionASMDLG.cpp:4064-4075）
    if (nIndex == m_nLast) {
        return false;  // 20261031 ZJH 与上次相同，不切
    }
    // 20261007 ZJH 0 = 全部工位
    if (nIndex == 0) {
        if (pStations) pStations->clear();   // 20261007 ZJH 空 = 全部
        if (pTitle) pTitle->clear();         // 20261007 ZJH 没有标题
        m_nLast = 0;                         // 20261007 ZJH 记下
        return true;                         // 20261007 ZJH 切
    }
    QStringList lst;   // 20261007 ZJH 这个 BV 工位的位置工位
    QString strTitle;  // 20261007 ZJH 它的标题
    // 20261007 ZJH 越界（负数、超过方案里的工位数）：不切、索引不变（引擎已按实际工位数拒过一次，这里是防御）
    if (!alignDisplayStationsOf(alignSegment, nIndex, &lst, &strTitle)) {
        return false;  // 20261031 ZJH 序号越界，不切
    }
    // 20261007 ZJH 这个 BV 工位一个位置工位都没映射：切过去是一片空，不切
    if (lst.isEmpty()) {
        return false;                  // 20261031 ZJH 一个工位都没有，不切
    }
    if (pStations) *pStations = lst;   // 20261007 ZJH 交出
    if (pTitle) *pTitle = strTitle;    // 20261007 ZJH 交出
    m_nLast = nIndex;                  // 20261007 ZJH 记下
    return true;                       // 20261007 ZJH 切
}

}  // namespace quartz::ui
