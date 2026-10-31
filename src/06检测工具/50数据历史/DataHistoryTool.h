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
    static QString staticTypeName() { return QStringLiteral("DataHistory"); }  // 20261031 ZJH 类型名：注册表与配方存盘都按它认
    QString typeName() const override { return staticTypeName(); }             // 20261031 ZJH 实例上取类型名，与静态的同值
    QString displayName() const override { return QStringLiteral("数据历史"); }    // 20261031 ZJH 界面上显示的名字
    QString category() const override { return QStringLiteral("判定"); }         // 20261031 ZJH 分类串，左栏分组由工具目录另定
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DataHistoryParams::specs(); }  // 20261031 ZJH 参数规格表，界面按它生成编辑控件
    QVector<abi::FieldDesc> outputFields() const override;                     // 20261031 ZJH 声明输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;     // 20261031 ZJH 装参数，清空计数变大时清缓冲
    abi::ToolStatus run(abi::ToolContext& ctx) override;                       // 20261031 ZJH 每帧运行：入样、出滑窗统计并判定
    void save(QJsonObject& o) const override { m_params.toJson(o); }           // 20261031 ZJH 存盘：参数写成 JSON（缓冲不存）
    void load(const QJsonObject& o) override;  // 20261031 ZJH 读盘：恢复参数并记下清空计数
private:
    DataHistoryParams  m_params;         // 20261031 ZJH 本节点当前生效的参数
    std::deque<double> m_buf;            // 20261021 ZJH 样本（旧的在前），最多存规格上限 10 万个；统计只取最新的 bufferSize 个（评审 A-A2：临时改小不永久丢）
    int                m_nResetMax = 0;      // 20261021 ZJH 见过的最大清空计数：只有更大的才清（评审 A-A2：恢复 / 回落不误清，取舍 A-i）
    quint64            m_nLastFrameId = 0;   // 20261021 ZJH 上一个入样的帧（帧号 + 时刻）：同一帧重跑不重复入样（评审 A-A9）
    qint64             m_nLastFrameTs = 0;   // 20261031 ZJH 上一个入样帧的采集时刻（微秒）
    bool               m_bHasLastFrame = false;  // 20261031 ZJH 有没有记过上一个入样帧
};

}
