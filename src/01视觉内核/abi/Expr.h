#pragma once
// 20260929 ZJH P5a（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §2）：表达式引擎——
// 词法 → 递归下降 → 扁平节点表 → 求值。错误带行列（从 1 起，列按 UTF-16 下标，中文一个字一列）；
// 引用写成 {节点.字段}（花括号里去首尾空白后切在最后一个点，同全仓口径），带在原文里的位置，给改名跟随原地替换。
// 纯函数、无全局状态：同一份源文件编进计算节点插件、视觉内核（引用登记）与用例（裁定 P5-i）
// 20260930 ZJH 合 main（规范审查的依赖方向规则 TestSourceRules：内核、界面不许包含检测工具目录）：搬进 abi，只编进 quartz_abi.dll 一处——
// 计算规则的语法本来就是界面（规则表）、内核（引用登记与体检）、计算插件三方共用的契约。只导出公开成员函数与自由函数（同 AbiExport.h 约定）
#include "AbiExport.h"
#include <QString>
#include <QVariant>
#include <QVector>
#include <functional>
#include <memory>
#include <vector>

namespace quartz::expr {

// 20260929 ZJH 值的种类：数 / 布尔 / 文字 / 列表（列表只来自引用的多值）
enum class ValueKind { Number, Bool, Text, List };

// 20260929 ZJH 求值得到的值
struct Value {
    ValueKind          kind = ValueKind::Number;   // 种类
    double             dNum = 0.0;                 // 数（kind == Number）
    bool               bVal = false;               // 布尔（kind == Bool）
    QString            strText;                    // 文字（kind == Text）
    std::vector<Value> vecList;                    // 列表元素（kind == List；元素只会是数 / 布尔 / 文字）

    QUARTZ_ABI_API static Value number(double d);  // 20261031 ZJH 造一个数值
    QUARTZ_ABI_API static Value boolean(bool b);   // 20261031 ZJH 造一个布尔值
    QUARTZ_ABI_API static Value text(const QString& s);  // 20261031 ZJH 造一个文字值
    QUARTZ_ABI_API static Value list(std::vector<Value> v);  // 20261031 ZJH 造一个列表值
};

// 20260929 ZJH 出错的位置与原因
struct Error {
    int     nLine = 0;      // 行（1 起；0 = 没有位置，例如整体为空）
    int     nCol = 0;       // 列（1 起）
    QString strMessage;     // 原因（中文，给现场看）
    // 20260929 ZJH 配置错（语法、类型不对、多值进标量、下标写法、正则写错、值的类型转不了）还是数据问题（除以 0、负数开方、结果非有限、缺值、下标越界、空列表）：
    // 计算节点据此报「配置错」还是判 NG——前者要改规则，后者是这一件的数据
    bool    bConfig = false;
    QUARTZ_ABI_API QString toString() const;   // 「第 L 行第 C 列：原因」；没有位置时只给原因
};

// 20260929 ZJH 表达式里的一处引用
struct Reference {
    QString strNode;        // 节点名（最后一个点之前，已去首尾空白）
    QString strField;       // 字段名（最后一个点之后，已去首尾空白）
    QString strKey;         // 结果表的键 = 节点 + '.' + 字段（编译时算好，求值时不再拼）
    int     nStart = 0;     // 在原文里的起点（指向左花括号，0 起）
    int     nLength = 0;    // 长度（含两个花括号）
    // 20260929 ZJH P5c：这处引用在不在「列表处」——汇总函数（min max sum avg count）的直接参数、下标 [k] 的被取者：多值也行；
    // 别处是标量处，多值字段接进来运行时报错。体检据此只对标量处的多值字段报（编译时标好；referencesIn 不分析用法，恒为假）
    bool    bListOk = false;
};

// 20260929 ZJH 取引用的值：Found = 取到了（*pValues 是结果表里的那一串值）；Missing = 结果表里没有（*pErr 可给原因）；
// Skipped = 这个节点这一件不适用（分支没走到）——整条表达式随之不适用（被短路跳过的除外）
enum class Lookup { Found, Missing, Skipped };
using Resolver = std::function<Lookup(const Reference& ref, QVariantList* pValues, QString* pErr)>;  // 20261031 ZJH 取引用值的回调：按引用查结果表，三种结局见上

// 20260929 ZJH 求值结果：Ok = *pOut 有值；Skipped = 不适用；Error = *pErr 说明位置与原因
enum class EvalStatus { Ok, Skipped, Error };

struct Node;   // 内部节点（Expr.cpp 里定义）

// 20260929 ZJH 编译好的表达式：只读，可多线程同时求值
class Program {
public:
    QUARTZ_ABI_API Program();  // 20261031 ZJH 构造空程序，内容由解析器在编译时填入
    QUARTZ_ABI_API ~Program();  // 20261031 ZJH 析构（节点类型在 cpp 里才完整，故不内联）
    QUARTZ_ABI_API EvalStatus evaluate(const Resolver& fnResolve, Value* pOut, Error* pErr) const;  // 20261031 ZJH 求值：查引用靠回调，成功写结果，失败写位置与原因
    const QVector<Reference>& references() const { return m_vecRefs; }   // 按出现顺序，同一引用出现几次记几次
    const QString& text() const { return m_strText; }                    // 20261031 ZJH 编译时的原文

private:
    friend class Parser;             // 20261031 ZJH 只有解析器能往里填节点
    QString            m_strText;    // 原文
    std::vector<Node>  m_vecNodes;   // 扁平节点表（子节点用下标互指）
    int                m_nRoot = -1;  // 根节点下标
    QVector<Reference> m_vecRefs;    // 引用（Ref 节点按下标指这里）
};
using ProgramPtr = std::shared_ptr<const Program>;  // 20261031 ZJH 编译好的程序用只读共享指针传，多线程共用

// 20260929 ZJH 编译：语法错返回空，*pErr 说明第几行第几列
QUARTZ_ABI_API ProgramPtr compile(const QString& strText, Error* pErr);

// 20260929 ZJH 只抽引用：语法错也尽量抽（改名跟随不该因为别处写错就漏改）；字符串字面量里的花括号不算
QUARTZ_ABI_API QVector<Reference> referencesIn(const QString& strText);

// 20260929 ZJH 改名跟随：fnRename(旧节点名) 返回新名（不改就原样返回）；只替换引用里的节点名部分，别处一个字不动
QUARTZ_ABI_API QString renameReferences(const QString& strText, const std::function<QString(const QString& strNode)>& fnRename);

// 20260929 ZJH 把结果表里的一个值转成表达式的值：数值型 → 数、bool → 布尔、QString → 文字；别的返回假（*pErr 说是什么类型）
QUARTZ_ABI_API bool valueFromVariant(const QVariant& v, Value* pOut, QString* pErr);

}
