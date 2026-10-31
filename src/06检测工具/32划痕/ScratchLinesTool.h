#pragma once
#include "ScratchLinesParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P2 划痕：lines_gauss 提亚像素脊线 → 按长度筛 → 条数/最长/总长/最宽四条判定。设计理由见 Params.h 头注
class ScratchLinesTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ScratchLines"); }  // 20261031 ZJH 注册表里的类型名，配方按它找回本算子
    QString typeName() const override { return staticTypeName(); }              // 20261031 ZJH 实例的类型名，与静态名一致
    QString displayName() const override { return QStringLiteral("划痕"); }       // 20261031 ZJH 界面上显示的中文名
    QString category() const override { return QStringLiteral("检测"); }          // 20261031 ZJH 算子分类：检测
    // 20261031 ZJH 参数声明表（静态），不跑也能问
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ScratchLinesParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                      // 20261031 ZJH 输出字段声明
    // 20261031 ZJH 宿主改参数时调：校验后写进成员，失败原因写回「pErr」
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                        // 20261031 ZJH 每帧执行：提线、筛长度、四条判定，绝不抛异常
    void save(QJsonObject& o) const override { m_params.toJson(o); }            // 20261031 ZJH 存盘：把当前参数写进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }          // 20261031 ZJH 读盘：从配方 JSON 恢复参数
private:
    ScratchLinesParams m_params;  // 20261031 ZJH 当前生效的参数
};
}   // namespace quartz::tools
