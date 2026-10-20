// 20261021 ZJH Q16a-P4（设计 R4，取舍 A-f / A-g / A-i / A-j）：数据历史——对一个上游数值做滑窗统计（MERLIC Determine Data History）
#pragma once
#include "ITool.h"
#include "DataHistoryParams.h"
#include <QtGlobal>
#include <deque>

namespace quartz::tools {

// 20261021 ZJH 有状态的算子：缓冲只在内存（装配新建实例就清空，取舍 A-f）。applyParams 与 run 由引擎串行调用（同其它算子）
class DataHistoryTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DataHistory"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("数据历史"); }
    QString category() const override { return QStringLiteral("判定"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DataHistoryParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override;
private:
    DataHistoryParams  m_params;
    std::deque<double> m_buf;            // 20261021 ZJH 样本（旧的在前），最多存规格上限 10 万个；统计只取最新的 bufferSize 个（评审 A-A2：临时改小不永久丢）
    bool               m_bEverSet = false;   // 20261021 ZJH 设过参数（第一次设参数 / 读盘只记计数、不清）
    int                m_nResetMax = 0;      // 20261021 ZJH 见过的最大清空计数：只有更大的才清（评审 A-A2：恢复 / 回落不误清，取舍 A-i）
    quint64            m_nLastFrameId = 0;   // 20261021 ZJH 上一个入样的帧（帧号 + 时刻）：同一帧重跑不重复入样（评审 A-A9）
    qint64             m_nLastFrameTs = 0;
    bool               m_bHasLastFrame = false;
};

}
