#pragma once
#include "PreprocessParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
#include <cstdint>
#include <vector>
namespace quartz::tools {

// 20260913 ZJH M6a 预处理（A-01）。六段定序流水，产出一张处理过的图供下游 imageFrom 引用。
// 各段的取舍与顺序理由见 PreprocessParams.h 的头注。
class PreprocessTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Preprocess"); }  // 20261031 ZJH 类型名（注册表与方案文件里的键），静态版给登记用
    QString typeName() const override { return staticTypeName(); }            // 20261031 ZJH 类型名，与静态版相同
    QString displayName() const override { return QStringLiteral("预处理"); }    // 20261031 ZJH 界面上显示的名字
    // 20260913 ZJH 类别取「采集」：它和图像源一样处在链条最前端、产出的是**图**而不是测量读数，
    // 工具箱里挨着放，用户找「拿到图之后先做什么」时一眼能看到
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PreprocessParams::specs(); }  // 20261031 ZJH 参数规格表（界面按它渲染属性）
    QVector<abi::FieldDesc> outputFields() const override;  // 20261031 ZJH 声明本节点输出的结果字段
    // 20260913 ZJH 参数变了就把帧平均的累加器作废：张数改了、上游换了图，攒到一半的那组就没有意义了，
    // 继续攒会把两套设定下的帧混进同一张平均图。参数只能经这两个口子改，所以在这里清是精确的
    bool applyParams(const abi::ParamSet& params, QString* pErr) override {
        if (!m_params.fromSet(params, pErr)) return false;  // 20261031 ZJH 校验不过就拒绝，累加器保持原样
        resetAccumulator();  // 20261031 ZJH 参数换了：攒到一半的那组作废
        return true;         // 20261031 ZJH 接受
    }
    abi::ToolStatus run(abi::ToolContext& ctx) override;  // 20261031 ZJH 跑一帧：六段流水依次处理，出图与灰度统计
    void save(QJsonObject& o) const override { m_params.toJson(o); }  // 20261031 ZJH 参数存进方案文件
    // 20261031 ZJH 从方案文件读回参数，并作废累加器
    void load(const QJsonObject& o) override { m_params.fromJson(o); resetAccumulator(); }
private:
    void resetAccumulator();  // 20261031 ZJH 清空帧平均的累加器与平均图
    // 20260913 ZJH 帧平均：攒够 N 帧算一张平均图，之后**一直输出这一张**直到下一组攒满（「保持」语义）。
    // 三种可选方案里选它的理由：
    //   · 「攒满就重置、组内输出当前部分平均」——每 N 帧画质从好跌回一帧的水平，现场看到的是周期性脉动；
    //   · 「滑动窗口平均」——要留 N 帧的环形缓冲，1.5 亿像素 × 16 帧就是 2.4 GB，不可行；
    //   · **保持**——内存是 O(1)（一个 uint32 累加器 + 一张输出图），每帧都有图出、画质恒定，
    //     代价只是输出比输入滞后最多 N 帧。工业上的帧平均就是这么做的。
    // 第一组还没攒满时原样输出当前帧（不能等——下游每帧都要图）。
    std::vector<std::uint32_t> m_vecAcc;    // 累加器，长度 = 宽×高
    std::vector<std::uint8_t>  m_vecAvg;    // 最近一组算好的平均图像素
    Hlong  m_nAccW = 0, m_nAccH = 0;        // 累加器对应的图幅；图幅一变必须重置
    int    m_nAccCount = 0;                 // 当前组已攒帧数
    bool   m_bHasAvg = false;               // 是否已经有一张算好的平均图
    PreprocessParams m_params;              // 20261031 ZJH 当前生效的参数
};

}   // namespace quartz::tools
