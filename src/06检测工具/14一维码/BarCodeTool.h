#pragma once
#include "BarCodeParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 一维码（T1 设计 §5.5，首个追溯类算子）：HBarCode 句柄建一次缓存在成员里（建模型比 SetBarCodeParam 贵得多），
// 参数每轮热改下发；读不到码/解码超时是产线上的正常 NG（Ok+ok=false），不是设备故障——Failed 只留给 HALCON 抛异常
class BarCodeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("BarCode"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("一维码"); }
    QString category() const override { return QStringLiteral("追溯"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return BarCodeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    // 20260912 ZJH A3-T2：参数变了就把「已下发」标记清掉，下一轮 run() 重新下发一遍。
    // 参数只能经 applyParams / load 这两个口子改，所以在这里清标记是**精确**的，不需要另算什么摘要
    bool applyParams(const abi::ParamSet& params, QString* pErr) override {
        if (!m_params.fromSet(params, pErr)) return false;
        m_bParamsSent = false;
        return true;
    }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); m_bParamsSent = false; }
private:
    BarCodeParams       m_params;
    HalconCpp::HBarCode m_model;
    bool                m_bModelReady = false;
    // 20260912 ZJH A3-T2：解码参数是否已经下发到当前这个模型句柄上。原实现**每帧无条件**下发七个
    // SetBarCodeParam（element_size_min/max、timeout、orientation、orientation_tol、meas_thresh、
    // stop_after_result_num），每一个都要跨 C++/C 边界并在 HALCON 侧重新校验一遍，而参数在两帧之间
    // 几乎从不变化。改成「变了才发」：置 false 的时机只有三处——applyParams、load、以及重建模型句柄
    //（新句柄上什么都没设过）。这三处覆盖了参数或句柄发生变化的全部路径
    bool                m_bParamsSent = false;
};
}
