#pragma once
// ============================================================================
// 20261015 ZJH Q13c-T4「配方参数和结果」页的显示模型（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8，
// 照 MERLIC「MVApp 参数和结果」面板）：两张表（参数、结果），按类型分组（BOOL → INT → DINT → REAL → STRING）、组内按位号排；
// 每行 = 类型、位号、名字、引用（工位 · 节点 · 显示名）、值（参数 = 方案里此刻的值；结果 = 最近一轮的值）、说明（核对出的问题优先，
// 其次是结果值的标志）。另给「添加」的候选（本工位每个节点还能开放的参数 / 结果）。纯逻辑：不碰部件，可在临时方案上单测
// ============================================================================
#include "ExposeTypes.h"

#include <QHash>
#include <QString>
#include <QVariantList>   // 20261015 ZJH 试跑标量表的值
#include <QVector>

#include <functional>   // 20261015 ZJH 方案名 → 草稿名

namespace quartz::vision {  // 20261015 ZJH 前置声明所在的命名空间
class Solution;  // 20261015 ZJH 前置声明：只用引用，不拖方案层头文件
class ToolRegistry;  // 20261015 ZJH 前置声明：只用指针
}

namespace quartz::ui {  // 20261015 ZJH 界面层命名空间

// 20261015 ZJH 一行
struct ExposeRow {
    vision::ExposeKind eKind = vision::ExposeKind::Result;   // 种类
    vision::ExposeType eType = vision::ExposeType::Real;     // 类型
    int     nSlot = 0;          // 位号（类型内从 0 起）
    QString strName;            // 名字
    QString strStation;         // 工位（方案名）
    QString strNode;            // 节点（方案名）
    QString strRef;             // 引用键（参数键 / 字段名）
    QString strRefText;         // 「工位 · 节点 · 显示名」
    QString strValue;           // 值文字（参数 = 方案里此刻的值；结果 = 最近一轮的；没有 = 空）
    QString strNote;            // 结果值的标志说明（本轮没算 / 转不了 / 多值 / 越界 / 截断；参数为空）
    QString strProblem;         // 核对出的问题（空 = 没问题；多条用「；」连）
    bool    bEditable = false;  // 本工位的才能在本页改（别的工位只读：撤销栈跟着编辑器开着的工位走）
    int     nItem = -1;         // 20261015 ZJH Q13c 评审 A-M5：在节点开放项里的序号（同一节点同一引用开放了两次时也认得出是哪一项）
    QStringList lstTypes;       // 20261015 ZJH Q13c 评审 B-I2：能改成的类型（第一个是缺省；只有一种时类型格不可改）
};

// 20261015 ZJH 「添加」的一个候选（本工位某节点还能开放的一个参数 / 结果）
struct ExposeCand {
    vision::ExposeKind eKind = vision::ExposeKind::Result;   // 种类
    QString strNode;    // 节点（方案名）
    QString strRef;     // 参数键 / 字段名
    QString strLabel;   // 显示名（界面语言）
};

// 20261015 ZJH 整页
struct ExposePageModel {
    QVector<ExposeRow> vecParams;    // 参数表
    QVector<ExposeRow> vecResults;   // 结果表
    QVector<ExposeCand> vecCands;    // 「添加」的候选（按节点顺序；参数在前、结果在后）
    int nProblems = 0;               // 有问题的行数
    int nUnreadable = 0;             // 20261015 ZJH Q13c 评审 A-M1：读不了的开放项（以后版本写的、手改坏的）——说明行提示，写回时原样保留
};

// 20261015 ZJH 逐字段相等（页面拿它判「模型没变就不重建」：开着的单元格编辑不被打断）
inline bool operator==(const ExposeRow& a, const ExposeRow& b) {
    return a.eKind == b.eKind && a.eType == b.eType && a.nSlot == b.nSlot && a.strName == b.strName && a.strStation == b.strStation  // 20261015 ZJH 种类、类型、位号、名字、工位
        && a.strNode == b.strNode && a.strRef == b.strRef && a.strRefText == b.strRefText && a.strValue == b.strValue && a.strNote == b.strNote  // 20261015 ZJH 节点、引用、引用文字、值、说明
        && a.strProblem == b.strProblem && a.bEditable == b.bEditable && a.nItem == b.nItem && a.lstTypes == b.lstTypes;  // 20261015 ZJH 问题、可改、序号、可选类型——全部字段都比，漏一个就会该重建时不重建
}
// 20261015 ZJH 候选逐字段相等（模型比较的一部分）
inline bool operator==(const ExposeCand& a, const ExposeCand& b) {
    return a.eKind == b.eKind && a.strNode == b.strNode && a.strRef == b.strRef && a.strLabel == b.strLabel;  // 20261015 ZJH 四个字段都相同才算同一个候选
}
// 20261015 ZJH 整页相等：两张表、候选、问题数都相同
inline bool operator==(const ExposePageModel& a, const ExposePageModel& b) {
    return a.vecParams == b.vecParams && a.vecResults == b.vecResults && a.vecCands == b.vecCands && a.nProblems == b.nProblems  // 20261015 ZJH 向量比较逐元素调上面两个 ==
        && a.nUnreadable == b.nUnreadable;  // 20261015 ZJH 读不了的项数
}

// 20261015 ZJH 出页面模型。strStation = 编辑器此刻开着的工位（只有它的行可改、只给它的候选）；
// mapLast = 工位 → 最近一轮的开放结果值（RunRecord::vecExposed，按节点 + 引用对：改名之后这一轮的值照样对得上）；
// 某工位有过记录、记录里却没有这一项 = 「本轮没算」（与页面就地改值同口径）；pRegistry 为空时不核引用与类型、不出候选、不给可选类型
ExposePageModel buildExposePage(const vision::Solution& sol, const QString& strStation, const vision::ToolRegistry* pRegistry,
                                const QHash<QString, QVector<vision::ExposedValue>>& mapLast);  // 20261015 ZJH 续行：各工位最近一轮的值

// 20261015 ZJH 一个开放结果值的文字（无效 = 空；BOOL 写「是 / 否」；REAL 最多 6 位有效数字）
QString exposedValueText(const vision::ExposedValue& v);
// 20261015 ZJH 一个开放结果值的标志说明（有效且没有别的标志 = 空；没算 = 「本轮没算」）
QString exposedValueNote(quint8 nFlags);
// 20261015 ZJH Q13c 评审 B-Q4：某一项在一组值里的那一个（按节点 + 引用认；没有 = 空指针）
const vision::ExposedValue* findExposedValue(const QVector<vision::ExposedValue>& vecValues, const QString& strNode, const QString& strRef);
// 20261015 ZJH Q13c 变异 C16：本地试跑的开放结果值——试跑标量表按草稿名记（「节点.字段」→ 值列表），清单是方案名：按草稿名抄（fnDraftName 把方案名换成草稿名），
// 交回时节点名换回方案名（页面的行按方案名认项）；抄法与工位线程同一个（captureExposedValues）
QVector<vision::ExposedValue> localExposedValuesOf(const QVector<vision::ExposeItem>& vecLive, const QHash<QString, QVariantList>& mapScalars,
                                                   const std::function<QString(const QString&)>& fnDraftName);  // 20261015 ZJH 续行：方案名 → 草稿名

}  // namespace quartz::ui
