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
class ConditionParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    ConditionOp    op() const { return m_op; }
    const QString& source() const { return m_strSource; }   // 「节点.字段」，已去首尾空白
    int            index() const { return m_nIndex; }        // 第几个值（1 起）
    const QString& value() const { return m_strValue; }      // 比较值（等于 / 不等于用），已去首尾空白
    bool           allowNone() const { return m_bAllowNone; }   // 落空也算合格（引擎读，算子自己不用）
    static QString opKey(ConditionOp op);                    // 枚举 → 存盘键（always / isTrue …）
private:
    ConditionOp m_op = ConditionOp::Always;
    QString     m_strSource;
    int         m_nIndex = 1;
    QString     m_strValue;
    bool        m_bAllowNone = false;
};
}
