#pragma once
// 20260929 ZJH P5e-2（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §1 P5e、裁定 P5-p … P5-s）：
// 计算节点「规则」页的纯逻辑（不含部件，用例直接钉）——JSON ↔ 表格行（没认得的键原样带回）、逐行检查指到栏与表达式里的位置
// （与计算节点同一份解析）、插入引用、试算栏（读上一轮本节点的检查项）、按规则名改上下限（判定页 / 运行画面改限用）
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH 规则页表格的栏（列的顺序）；检查结果据此标红哪一格
enum RuleColumn {
    kRuleColName = 0,   // 名称
    kRuleColExpr,       // 表达式
    kRuleColMin,        // 下限
    kRuleColMax,        // 上限
    kRuleColLevel,      // 级别（NG / 提示）
    kRuleColUnit,       // 单位
    kRuleColValue,      // 试算值
    kRuleColVerdict,    // 试算判定
    kRuleColCount       // 栏数
};

// 20260929 ZJH 一行规则（界面上的文字；上下限空 = 不限）
struct RuleRow {
    QString     strName;         // 名称
    QString     strExpr;         // 表达式原文
    QString     strMin;          // 下限（空 = 不限）
    QString     strMax;          // 上限（空 = 不限）
    bool        bWarn = false;   // 级别：真 = 提示（Warn），假 = NG
    QString     strUnit;         // 单位
    QJsonObject objRest;         // 这一条里没认得的键（原样带回，裁定 P5-s）
};

// 20260929 ZJH JSON → 行。空串 = 没有规则。整段不是 JSON 数组、某条不是 { … }、名字 / 表达式 / 单位不是文字、级别不是 NG / Warn 的，
// 表格装不下而不丢东西——返回假、*pErr 说明，规则页只给原文编辑（裁定 P5-s）
bool rowsFromJson(const QString& strJson, QVector<RuleRow>* pRows, QString* pErr);
// 20260929 ZJH 行 → JSON（缩进排版，原文编辑时好读）。上下限空不写、级别 NG 不写（缺省）、单位空不写；上下限不是数原样写成文字（解析那头报「要是数」）
QString rowsToJson(const QVector<RuleRow>& vecRows);

// 20260929 ZJH 一行的检查结果
struct RowCheck {
    QVector<int> vecColumns;     // 有毛病的栏（第一个是主要的那一栏）；空 = 这一行没毛病
    QString      strText;        // 与计算节点运行时报的同一句（「第 2 条规则「偏移」：表达式第 1 行第 5 列：……」）
    int          nExprPos = -1;  // 表达式语法错时出错处在表达式里的位置（UTF-16 下标，放光标用）；-1 = 没有
    bool ok() const { return vecColumns.isEmpty(); }
};
// 20260929 ZJH 逐行检查（与计算节点同一份解析，裁定 P5-r）：整张表转成 JSON 再解析，每条的毛病映射回栏
QVector<RowCheck> checkRows(const QVector<RuleRow>& vecRows);
// 20260929 ZJH 整张表都写对了没有（规则页据此决定写不写回，裁定 P5-p）
bool allRowsOk(const QVector<RowCheck>& vecChecks);

// 20260929 ZJH 表达式第 L 行第 C 列（1 起，列按 UTF-16 下标）→ 下标；越界夹到末尾
int exprOffset(const QString& strExpr, int nLine, int nCol);
// 20260929 ZJH 在光标处插入「{节点.字段}」；*pNewCursor 指到插入之后（光标越界先夹到两端）
QString insertReference(const QString& strExpr, int nCursor, const QString& strNode, const QString& strField, int* pNewCursor);

// 20260929 ZJH 试算栏的一格（裁定 P5-q：试算 = 写回后自动运行到此，这里只读那一轮本节点的检查项）
struct RuleTrialCell {
    QString strValue;      // 这一条的值（带单位；算不出 / 没跑写「—」）
    QString strVerdict;    // OK / NG / 提示 / 不适用；没跑写「—」
    int     nTone = 0;     // 0 = 灰（没跑 / 不适用）、1 = OK、2 = NG、3 = 提示
    QString strTip;        // 算不出的原因（检查项的说明）
};
// 20260929 ZJH 按上一轮本节点（strNode）的检查项给每一行一格：按规则名对（没名字的对「规则k」，与计算节点起的名同一写法）；
// 上一轮没有本节点的结果 = 没跑；有结果但没这一条的检查项 = 不适用（引用的节点这一件没走到）
QVector<RuleTrialCell> trialCells(const QVector<RuleRow>& vecRows, const QString& strNode, const QHash<QString, QVariantList>& mapScalars);
// 20260929 ZJH 这一行出的检查项叫什么（没名字的叫「规则k」，k 从 1 起，与计算节点起的名同一写法）
QString ruleItemName(const RuleRow& row, int nIndex);

// 20260929 ZJH 按检查项名改那条规则的上下限（P5e-4：判定页「±」、运行画面双击改限对计算节点的项走这里）。
// ±1e9 哨兵 = 不限（删掉那个键）。原文坏了 / 没有这一条返回假、*pErr 说明
bool setRuleLimits(const QString& strJson, const QString& strItemName, double dMin, double dMax, QString* pOutJson, QString* pErr);

}
