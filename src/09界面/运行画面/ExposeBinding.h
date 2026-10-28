#pragma once
// ============================================================================
// 20261019 ZJH Q14c-T1：操作员画面上的控件连开放项（设计 docs/superpowers/specs/2026-10-19-quartz-q14c-expose-widgets-design.md R1–R12）。
// 纯逻辑：按名字找开放项、取参数此刻的值、结构上的只读原因、显示文字、组合框的值清单、灯、设计页下拉的过滤、参数控件要画的状态。
// 不碰部件——运行画面算好交给控件（同 Q14b 的分工），用例在 QCoreApplication 里钉
// ============================================================================
#include "ExposeTypes.h"
#include "abi/ParamSpec.h"

#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

namespace quartz::vision {  // 20261019 ZJH 前置声明所在的命名空间
class Solution;      // 20261019 ZJH 前置声明：只用引用
class ToolRegistry;  // 20261019 ZJH 前置声明：只用引用
}

namespace quartz::ui {  // 20261019 ZJH 界面层命名空间

// 20261019 ZJH 设计页「开放项」下拉的一项（组合根按方案给，属性面板按控件种类过滤）
struct UiExposeEntry {
    QString            strName;                                // 20261019 ZJH 名字（全方案唯一，不分大小写）
    vision::ExposeKind eKind = vision::ExposeKind::Result;     // 20261019 ZJH 种类：参数 / 结果
    vision::ExposeType eType = vision::ExposeType::Real;       // 20261019 ZJH 对外类型
    QString            strStation;                             // 20261019 ZJH 工位
    QString            strNode;                                // 20261019 ZJH 节点
    bool               bNumberSpec = false;                    // 20261019 ZJH 参数的规格是整数 / 小数（调整框只列这种；选项型参数用组合框）
    bool               bChoiceSpec = false;                    // 20261019 ZJH Q14f 评审 A-M1：参数的规格是选项型（含值是文字的选项：对外是 STRING，文本框打不出选项）
};

// 20261019 ZJH 全方案的开放项（工位顺序 × 节点 × 项），带参数规格是不是数字；从机工位的不列（参数改了不下发、结果到不了本机）
QVector<UiExposeEntry> uiExposeEntriesOf(const vision::Solution& sol, const vision::ToolRegistry& registry);
// 20261019 ZJH 这个种类的控件能不能连这一项（R1：调整框 / 滑动条 = 数字参数；复选框 = BOOL 参数；组合框 / 单选组 = BOOL 以外的参数；
// 文本框 = 文字或数字参数（选项型不连）；标签 / 表格 = 全部；灯 = STRING 以外；函数图 = 数值结果）
bool exposeFitsKind(const QString& strKind, const UiExposeEntry& e);
// 20261019 ZJH 下拉里一项的显示：「名字 — 工位 · 参数 DINT」
QString uiExposeEntryText(const UiExposeEntry& e);

// 20261019 ZJH 一个名字连到的开放项（找不到时 bFound 为假）
struct ExposeBinding {
    QString            strName;           // 20261019 ZJH 控件里填的名字（原样，找不到时悬停用）
    bool               bFound = false;    // 20261019 ZJH 找到了
    vision::ExposeItem item;              // 20261019 ZJH 那一项（工位 / 节点 / 键 / 类型）
    bool               bHasSpec = false;  // 20261019 ZJH 参数：找到了规格（节点在、类型认得、键在规格表里）
    abi::ParamSpec     spec;              // 20261019 ZJH 参数的规格（范围、小数、选项、单位）
    QString            strBlock;          // 20261019 ZJH 结构上改不了的原因（空 = 结构上能改；结果项不填——结果本来就只读）
};

// 20261019 ZJH 按名字找（不分大小写，去掉首尾空白）；参数项顺带取规格、核从机 / 锁定
ExposeBinding exposeBindingOf(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strName);
// 20261019 ZJH 由连接反推下拉项（运行时核「这个控件能不能连」与设计页同一个判据）
UiExposeEntry exposeEntryOf(const ExposeBinding& b);
// 20261019 ZJH 参数此刻在方案里的值（节点没写过取规格缺省；找不到 / 不是参数返回无效）
QVariant exposeParamValue(const vision::Solution& sol, const ExposeBinding& b);

// 20261019 ZJH 值的显示文字：无效 →「—」；BOOL「是 / 否」；REAL 按小数位数；整数原样；文字原样；有单位时空一格接单位（单位按界面语言译）
QString exposeDisplayText(const QVariant& value, vision::ExposeType eType, int nDecimals, const QString& strSuffix);
// 20261019 ZJH 参数值的显示文字：选项型参数显示选项文字，其余同 exposeDisplayText（小数位数 < 0 时用规格的小数位数）
QString exposeParamText(const ExposeBinding& b, const QVariant& value, int nDecimals);

// 20261019 ZJH 组合框的一项
struct ExposeChoice {
    QVariant value;     // 20261019 ZJH 写进参数的值（已按参数规格换成对应类型）
    QString  strText;   // 20261019 ZJH 显示文字
    bool operator==(const ExposeChoice&) const = default;   // 20261019 ZJH 逐项比（状态没变不重设）
};
// 20261019 ZJH 把文字换成参数规格的类型（整数 / 小数 / 选项表里的那个值 / 文字）；换不了返回无效
QVariant exposeCoerce(const QString& strRaw, const abi::ParamSpec& spec);
// 20261019 ZJH 组合框的值清单：自定义（「值=显示;值=显示」，只写值时显示 = 值；分号、全角分号、换行都算分隔）优先；空就用参数的选项表
QVector<ExposeChoice> exposeComboItems(const QString& strCustom, const ExposeBinding& b);

// 20261019 ZJH 正常 / 异常灯：没有有效值灰；真 / 非 0 绿；假 / 0 红
enum class ExposeLight { None, Ok, Ng };
// 20261019 ZJH 真 / 非 0 绿、假 / 0 红、没有值灰
ExposeLight exposeLightOf(const QVariant& value);
// 20261019 ZJH 一轮结果里的那一项是不是有效值（有「有效」标志且值不空）
bool exposedValueUsable(const vision::ExposedValue& v);
// 20261019 ZJH 在一轮的值里找连着的那一项（按节点 + 键认，同配方参数和结果页：改名之后这一轮的值照样对得上）；没有返回空指针
const vision::ExposedValue* exposedValueOf(const QVector<vision::ExposedValue>& vecValues, const ExposeBinding& b);

// 20261019 ZJH 参数控件（调整框 / 复选框 / 组合框；Q14f 滑动条 / 单选组 / 文本框）要画的一切
struct ExposeWidgetState {
    bool    bBound = false;      // 20261019 ZJH 连上了能改的那种项（假 = 找不到 / 种类不合：画「—」）
    bool    bEditable = false;   // 20261019 ZJH 此刻能改
    QVariant value;              // 20261019 ZJH 方案里此刻的值（无效 = 没有值）
    double  dMin = 0.0;          // 20261019 ZJH 调整框下限
    double  dMax = 0.0;          // 20261019 ZJH 调整框上限
    int     nDecimals = 0;       // 20261019 ZJH 调整框小数位（整数参数 0）；Q14f 文本框：小数参数的小数位，整数 / 文字是 -1（原样显示，评审 A-M3）
    double  dStep = 1.0;         // 20261019 ZJH 调整框箭头一步（评审 A-10：小数参数 0.01，小数位少于 2 时按小数位）
    QString strSuffix;           // 20261019 ZJH 单位（已译）
    QVector<ExposeChoice> vecItems;   // 20261019 ZJH 组合框的值清单
    QString strText;             // 20261019 ZJH 复选框的文字（空属性 = 开放项名）
    QString strTip;              // 20261019 ZJH 悬停：能改时说改什么、改不了时说为什么
    bool operator==(const ExposeWidgetState&) const = default;   // 20261019 ZJH 逐项比（状态没变不重设，同 Q14b T3-j）
};

// 20261019 ZJH 算参数控件的状态。strKind = paramSpin / paramCheck / paramCombo / paramSlider / paramRadio / paramText；
// bMayControl / strControlWhy = 产线此刻能不能由界面改（受控没接管为假）
ExposeWidgetState exposeParamStateOf(const QString& strKind, const QVariantMap& mapProps, const ExposeBinding& b, const QVariant& value,
                                     bool bMayControl, const QString& strControlWhy);   // 20261019 ZJH 续行：产线此刻能不能由界面改、为什么
// 20261019 ZJH 设计页预览的示意状态（R9）：连上了、可改的样子；调整框 0、复选框关、组合框一项「〈开放项名〉」；
// Q14f：滑动条 0–100 的中间、单选组按自定义值清单（没填一项「〈开放项名〉」，评审 B-D5）、文本框「〈开放项名〉」
ExposeWidgetState exposePreviewState(const QString& strKind, const QVariantMap& mapProps);
// 20261019 ZJH 控件交上来的值换成写进参数的值：整数参数四舍五入成 int、小数 double、布尔 bool、其余原样；换不了返回无效
QVariant exposeWriteValue(const ExposeBinding& b, const QVariant& value);
// 20261019 ZJH Q14f（设计 R6，评审 A-I1 / B-D1 / D2）：文本框打的字 → 写进参数的值。数字参数：去空白后转数，转不成 / 不是有限数（nan、inf）拒，
// 整数参数打了小数拒、超出类型范围（16 位 INT ±32767、DINT、小数 ±10 亿：同调整框）拒——规格范围之内由写参数时钳并说改正；
// 文字参数原样；别的（选项、布尔：文本框不连）拒。拒时返回无效、*pWhy 说原因（「「x」不是数」等）
QVariant exposeValueFromText(const ExposeBinding& b, const QString& strText, QString* pWhy);
// 20261019 ZJH 两个参数值算不算一样（数按数比、其余按文字比）：一样就不写（不记空审计）
bool exposeSameValue(const QVariant& a, const QVariant& b);

}  // namespace quartz::ui
