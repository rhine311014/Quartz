#pragma once
#include "ITool.h"

namespace quartz::tests {

// 20260903 ZJH 测试用假算子：一个 Expert 层整型参数 answer，运行时把它写进结果表
class FakeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FakeTool"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("假算子"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override;
    void load(const QJsonObject& o) override;
private:
    int m_nAnswer = 42;
};

}
