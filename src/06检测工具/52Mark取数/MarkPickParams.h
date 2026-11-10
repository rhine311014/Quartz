#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
namespace quartz::tools {
// 20261109 ZJH 对位 Mark 取数的参数（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md §3.2）：
// 五个键全是引用（节点名 / 「节点.字段」），登记在 NodeRefs 的连线键里——配方合成取方案那份、改名自动跟（工具组合跟方案，用户 11-09 拍板）。
// 用哪种取法不另存模式键：哪组引用填了就是哪种（模式在配方、引用在方案会对不上）。
//   点：xFrom + yFrom 都填 = 按坐标（各取一个字段）；否则 pointFrom = 按点（读那个工具的点）
//   角度：lineFrom（两个节点名，分号隔开）= 两点连线；否则 angleFrom（「节点.字段」）；都空 = 不出角度（0）
// 本工具不吃图、不碰 HALCON，没有 imageFrom、没有 ROI
class MarkPickParams {
public:
    static const QVector<abi::ParamSpec>& specs();             // 20261109 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261109 ZJH 校验参数集后写进成员，校验不过返回假
    void toJson(QJsonObject& o) const;                         // 20261109 ZJH 全部参数写进配方 JSON
    void fromJson(const QJsonObject& o);                       // 20261109 ZJH 从配方 JSON 恢复，走同一条校验
    QString pointFrom() const { return m_strPointFrom; }       // 20261109 ZJH 按点：点取哪个工具（节点名）
    QString xFrom() const { return m_strXFrom; }               // 20261109 ZJH 按坐标：X 取哪个「节点.字段」
    QString yFrom() const { return m_strYFrom; }               // 20261109 ZJH 按坐标：Y 取哪个「节点.字段」
    QString angleFrom() const { return m_strAngleFrom; }       // 20261109 ZJH 角度取哪个「节点.字段」
    QString lineFrom() const { return m_strLineFrom; }         // 20261109 ZJH 两点连线：「A;B」
private:
    QString m_strPointFrom;   // 20261109 ZJH 缺省空：没选（跑时报配置错，说清要选）
    QString m_strXFrom;       // 20261109 ZJH 缺省空：不按坐标
    QString m_strYFrom;       // 20261109 ZJH 缺省空：不按坐标
    QString m_strAngleFrom;   // 20261109 ZJH 缺省空：不取工具的角度
    QString m_strLineFrom;    // 20261109 ZJH 缺省空：不用两点连线
};
}
