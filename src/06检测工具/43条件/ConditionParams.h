#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260927 ZJH ④ 条件跳过：「条件」节点的参数。全部走 ParamSpec（界面零手写），不引入表达式（架构原则「不做脚本」）。
// 五种结构化写法：总是执行 / 为真时 / 为假时 / 等于…时 / 不等于…时。
// **缺省「总是执行」是硬要求**：配方分层下，流程新加的节点在旧配方里按规格缺省补齐（RecipeDoc composeSolution）——
// 缺省若是「为真时执行」，流程加一个条件节点，所有旧配方都会悄悄关掉那一支
enum class ConditionOp { Always, IsTrue, IsFalse, Equals, NotEquals };
// 20261031 ZJH 条件节点的参数：规格表、校验装载与存读盘
class ConditionParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并装入参数，校验不过返回假
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON，键与规格表一致
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走 fromSet 同一条校验
    ConditionOp    op() const { return m_op; }              // 20261031 ZJH 五种写法之一
    const QString& source() const { return m_strSource; }   // 「节点.字段」，已去首尾空白
    int            index() const { return m_nIndex; }        // 第几个值（1 起）
    const QString& value() const { return m_strValue; }      // 比较值（等于 / 不等于用），已去首尾空白
    bool           allowNone() const { return m_bAllowNone; }   // 落空也算合格（引擎读，算子自己不用）
    static QString opKey(ConditionOp op);                    // 枚举 → 存盘键（always / isTrue …）
private:
    ConditionOp m_op = ConditionOp::Always;                  // 20261031 ZJH 什么时候执行，缺省总是执行
    QString     m_strSource;  // 20261031 ZJH 条件源「节点.字段」
    int         m_nIndex = 1;  // 20261031 ZJH 取第几个值，从 1 起
    QString     m_strValue;    // 20261031 ZJH 等于 / 不等于用的比较值
    bool        m_bAllowNone = false;  // 20261031 ZJH 落空也算合格，缺省不勾
};
}
