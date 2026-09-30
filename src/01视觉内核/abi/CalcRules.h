#pragma once
// 20260929 ZJH P5e-1（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §1 P5e、裁定 P5-r）：计算节点规则的解析——
// 从计算节点插件搬到公共目录：计算节点应用参数、编辑期体检、规则表编辑器逐行检查都调这一份，「哪条写错了」的口径只有一个。
// 公共目录不是目标：插件与视觉内核各把源文件编进去（同表达式引擎，裁定 P5-i）；纯函数、无全局状态
// 20260930 ZJH 合 main：随表达式引擎搬进 abi、编进 quartz_abi.dll（内核、界面不许包含检测工具目录，见 Expr.h 头注）
#include "AbiExport.h"
#include "Expr.h"
#include <QString>
#include <QVector>

namespace quartz::calc {

// 20260929 ZJH 一条规则的毛病出在哪一栏（规则表据此把那一格标红）；Whole = 整条（这一条不是 { … } 对象）
enum class RuleField { Whole, Name, Level, Min, Max, Expr };

// 20260929 ZJH 一条规则的一处毛病
struct RuleIssue {
    RuleField field = RuleField::Whole;   // 出在哪一栏
    QString   strText;                    // 说什么：「缺名字（name）」「下限（min）要是数」「表达式第 1 行第 4 列：……」
    int       nLine = 0;                  // 表达式语法错的行（1 起）；别的毛病是 0
    int       nCol = 0;                   // 表达式语法错的列（1 起，UTF-16 下标，中文一个字一列）
};

// 20260929 ZJH 计算节点的一条规则（P5b 起，原在插件的 CalcParams.h）
struct CalcRule {
    QString            strName;           // 规则名（检查项名；非空、节点内不重复）
    QString            strExpr;           // 表达式原文
    expr::ProgramPtr   pProg;             // 编译好的表达式（解析时编译，运行时只求值；这条有毛病时为空——写错的这条不跑）
    double             dMin = -1e9;       // 下限（缺省不限，同 CheckItem 口径）
    double             dMax = 1e9;        // 上限
    bool               bWarn = false;     // 级别：true = Warn（越限只提示、不进 ok）；false = NG（缺省）
    QString            strUnit;           // 单位（显示用）
    QString            strError;          // 这条写错了的原因（各处毛病连成一句，前面带「第 k 条规则「名」」）；空 = 这条能跑
    QVector<RuleIssue> vecIssues;         // 20260929 ZJH P5e-1：同一批毛病的结构化版本（规则表标栏、放光标用）；空 = 这条能跑
};

// 20260929 ZJH 解析规则 JSON：每条都进 *pRules（写错的那条带 strError / vecIssues、不编译）；整段不是 JSON 数组时返回假、*pErr 说明。
// 空串 = 没有规则（返回真）
QUARTZ_ABI_API bool parseRules(const QString& strJson, QVector<CalcRule>* pRules, QString* pErr);

}
