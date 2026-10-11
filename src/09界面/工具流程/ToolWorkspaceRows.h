#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T5 工具工作区的显示模型（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §4.1）：
// 选中工具四周的连接器页签（参数在上：图像 / 引用 / 常用数值；结果在下）、前序与后续卡片（数据、基准、触发 / 条件门）、「+」菜单还能加的。
// 纯函数（QCoreApplication 里测），部件（ToolWorkspace）只拿它去摆
// ============================================================================
#include "Flow.h"
#include "NodeRefs.h"           // NodeRefFormat
#include "ToolFlowGeometry.h"   // ToolEdgeKind
#include "ToolRegistry.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::ui {

inline constexpr int kWsBasicNumbers = 3;   // 20261011 ZJH 缺省露出的数值参数个数（其余用「+」加）
inline constexpr int kWsBasicResults = 4;   // 20261011 ZJH 缺省露出的结果个数（其余用「+」加）

// 20261011 ZJH 参数页签的种类
enum class WsTabKind {
    Image,    // 输入图（图标页签）
    Ref,      // 引用（整节点 / 点名 / 单字段）
    Number    // 数值（「↳ ‹ 值 ›」步进）
};

// 20261011 ZJH 一个参数页签
struct WsParamTab {
    QString strKey;                                                  // 参数键
    QString strLabel;                                                // 参数显示名（插件原文）
    WsTabKind eKind = WsTabKind::Ref;                                // 种类
    vision::NodeRefFormat format = vision::NodeRefFormat::FieldRef;  // 引用格式（图像 / 引用页签）
    QString strValue;                                                // 引用：此刻的值（空 = 没连）；数值：显示文字
    bool bUnset = false;                                             // 必填没连上 / 连的不在（标黄）
    double dValue = 0.0;                                             // 数值：此刻的值
    double dStep = 1.0;                                              // 数值：步长（整数 1；小数 10^-小数位）
    bool bHasRange = false;                                          // 数值：有没有上下限
    double dMin = 0.0;                                               // 数值：下限
    double dMax = 0.0;                                               // 数值：上限
    int nDecimals = 0;                                               // 数值：小数位
    bool bInt = false;                                               // 数值：整数
    bool bExtra = false;                                             // 「+」加出来的
};

// 20261011 ZJH 一个结果页签
struct WsResultTab {
    QString strField;      // 字段名
    QString strLabel;      // 显示名（插件原文）
    bool bImage = false;   // 图（图标页签）
    QString strValue;      // 上次的值（文字；没有 = 空）
    bool bExtra = false;   // 「+」加出来的
};

// 20261011 ZJH 一张卡片（前序 / 后续 / 触发）
struct WsCard {
    QString strNode;                           // 另一头的工具
    QString strType;                           // 它的类型名（部件按目录取显示名）
    QString strLabel;                          // 前序：结果名；后续：参数名；基准：「基准」；触发：「触发」/「条件」
    QString strTabKey;                         // 落到 / 出自本工具的哪个页签（参数键 / 结果字段；空 = 基准 / 触发）
    ToolEdgeKind eKind = ToolEdgeKind::Data;   // 连线种类
    QString strOtherKey;                       // 另一头的键：前序 = 源的字段（整节点 / 点名为空）；后续 = 读它的那个参数键（基准 / 触发为空）
};

// 20261011 ZJH 整个工作区
struct WsModel {
    bool bValid = false;              // 假 = 没选工具 / 工具不在
    QString strNode;                  // 选中的工具
    QString strType;                  // 它的类型名
    bool bCondition = false;          // 条件节点（输出写「条件」触发）
    bool bEnabled = true;             // 启用
    QVector<WsParamTab> vecParams;    // 参数页签（图像、引用、数值；按这个顺序）
    QVector<WsResultTab> vecResults;  // 结果页签
    QVector<WsCard> vecPred;          // 前序卡片（数据与基准）
    QVector<WsCard> vecSucc;          // 后续卡片（数据与基准）
    QVector<WsCard> vecTrigIn;        // 输入触发（触发 / 条件门连进来的）
    QVector<WsCard> vecTrigOut;       // 输出触发（它触发的 / 它门控的；条件节点 = 「条件」支）
    QVector<WsCard> vecElseOut;       // 20261011 ZJH Q2d：条件节点的「默认」支（不是条件 = 空）
    QStringList lstMoreParams;        // 「+」还能加的数值参数键
    QStringList lstMoreResults;       // 「+」还能加的结果字段
};

// 20261011 ZJH Q2b 评审 C2：逐字段相等（工作区拿它判「模型没变就不重建」）
inline bool operator==(const WsParamTab& a, const WsParamTab& b) {
    return a.strKey == b.strKey && a.strLabel == b.strLabel && a.eKind == b.eKind && a.format == b.format && a.strValue == b.strValue && a.bUnset == b.bUnset
        && a.dValue == b.dValue && a.dStep == b.dStep && a.bHasRange == b.bHasRange && a.dMin == b.dMin && a.dMax == b.dMax && a.nDecimals == b.nDecimals
        && a.bInt == b.bInt && a.bExtra == b.bExtra;
}
inline bool operator==(const WsResultTab& a, const WsResultTab& b) {
    return a.strField == b.strField && a.strLabel == b.strLabel && a.bImage == b.bImage && a.strValue == b.strValue && a.bExtra == b.bExtra;
}
inline bool operator==(const WsCard& a, const WsCard& b) {
    return a.strNode == b.strNode && a.strType == b.strType && a.strLabel == b.strLabel && a.strTabKey == b.strTabKey && a.eKind == b.eKind
        && a.strOtherKey == b.strOtherKey;
}
inline bool operator==(const WsModel& a, const WsModel& b) {
    return a.bValid == b.bValid && a.strNode == b.strNode && a.strType == b.strType && a.bCondition == b.bCondition && a.bEnabled == b.bEnabled
        && a.vecParams == b.vecParams && a.vecResults == b.vecResults && a.vecPred == b.vecPred && a.vecSucc == b.vecSucc && a.vecTrigIn == b.vecTrigIn
        && a.vecTrigOut == b.vecTrigOut && a.vecElseOut == b.vecElseOut && a.lstMoreParams == b.lstMoreParams && a.lstMoreResults == b.lstMoreResults;
}

// 20261011 ZJH 出工作区模型。flowEff = 草稿拓扑 + 方案参数；lstExtra* = 「+」加过的（会话内）；fnValue(「节点.字段」) 给上次的值文字（空 = 没有）
WsModel buildWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode,
                       const QStringList& lstExtraParams, const QStringList& lstExtraResults,
                       const std::function<QString(const QString& strKey)>& fnValue);

}  // namespace quartz::ui
