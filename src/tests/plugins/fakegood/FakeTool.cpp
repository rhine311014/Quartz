#include "FakeTool.h"
#include <QMetaType>

namespace quartz::tests {

const QVector<abi::ParamSpec>& FakeTool::paramSpecs() const {
    // 20260903 ZJH 静态声明：不跑也能问，函数内静态只构造一次
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec spec;
        spec.strKey = QStringLiteral("answer");
        spec.strLabel = QStringLiteral("答案");
        spec.tier = abi::ParamTier::Expert;
        spec.strGroup = QStringLiteral("测试");
        spec.type = abi::ParamType::Int;
        spec.varDefault = 42;
        spec.varMin = 0;
        spec.varMax = 100;
        return QVector<abi::ParamSpec>{spec};
    }();
    return s_vecSpecs;
}

QVector<abi::FieldDesc> FakeTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("answer");
    f.strDisplay = QStringLiteral("答案");
    f.nType = QMetaType::Int;
    return {f};
}

bool FakeTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_nAnswer = checked.value(QStringLiteral("answer")).toInt();
    return true;
}

abi::ToolStatus FakeTool::run(abi::ToolContext& ctx) {
    ctx.table().setScalar(ctx.strNode, QStringLiteral("answer"), {m_nAnswer});
    return abi::ToolStatus::Ok;
}

void FakeTool::save(QJsonObject& o) const { o.insert(QStringLiteral("answer"), m_nAnswer); }
void FakeTool::load(const QJsonObject& o) { m_nAnswer = o.value(QStringLiteral("answer")).toInt(42); }

}
