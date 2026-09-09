#pragma once
#include "DataCodeParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 二维码（T1 设计 §5.6，第二个追溯类算子）：HDataCode2D 句柄建一次缓存在成员里（建模型比
// SetDataCode2dParam 贵得多，与一维码 HBarCode 同一手法）；但 create_data_code_2d_model 的符号类型是建模时定死的
// （与一维码不同——HBarCode 的码制在 FindBarCode 调用时临时传，运行时可切），codeType 参数变了必须重建句柄，
// 所以多缓存一个 m_strModelType 记住上次建模用的类型，不一致就重建。读不到码/解码超时是产线上的正常 NG
// （Ok+ok=false），不是设备故障——Failed 只留给 HALCON 抛异常
class DataCodeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DataCode"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("二维码"); }
    QString category() const override { return QStringLiteral("追溯"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DataCodeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    // 20260910 ZJH T2 P1 Task 7：applyParams 从「只解析参数」升级成「解析 + 在临时模型上试下发」，实现挪进 .cpp。
    // 原因：新增的七个模型参数是否合法**取决于码制**（contrast_min 对 DM ECC200 是未知参数、deformation_tolerance
    // 对 Micro QR/PDF417/Aztec 是未知参数、symbol_size_* 的合法区间每种码制都不同），只有真的下发给 HALCON 才知道。
    // 不在这里拦，错误会推迟到 run() 变成一次 Failed（故障色），现场看到的是「设备坏了」而不是「参数填错了」
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    DataCodeParams          m_params;
    HalconCpp::HDataCode2D  m_model;
    bool                    m_bModelReady = false;
    QString                 m_strModelType;      // 20260905 ZJH 建模时的类型：与当前参数不一致就得重建句柄
};
}
