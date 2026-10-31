#pragma once
#include "CaliperParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 卡尺（S1 设计 §3.3）：gen_measure_rectangle2 + measure_pairs；ROI 相对基准系
// 20260912 ZJH A2-T2：量测句柄改为**缓存复用**，不再每帧重建。实测（HALCON 26.05，2048² 与 5120² 一致）：
//   插值档位      每帧 gen_measure_rectangle2    measure_pairs 本身    复用 + translate_measure
//   最近邻                  6.9 μs                    2.9 μs                 4.0 μs
//   双线性                 65.1 μs                    6.1 μs                 7.9 μs
//   双三次                104.4 μs                   10.6 μs                14.5 μs
// 也就是说：换到高精度插值后，**建句柄的开销是实际量测的 10 倍**。而 A2-T3 正要把缺省换成双线性
//（旋转 ROI 下最近邻的偏差是双线性的约 23 倍，见 TestSubpixelAccuracy.cpp），两件事必须一起做——
// 复用之后单个卡尺 7.9 μs，比原先最近邻那条路径（6.9 + 2.9 = 9.8 μs）**还快**，精度白拿。
class CaliperTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Caliper"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }         // 20261031 ZJH 本实例的类型名，同上
    QString displayName() const override { return QStringLiteral("卡尺"); }  // 20261031 ZJH 界面显示名
    QString category() const override { return QStringLiteral("测量"); }     // 20261031 ZJH 分类串（界面左栏分组另按工具目录定）
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;                 // 20261031 ZJH 声明本节点写进结果表的输出字段
    // 20261031 ZJH 应用一组参数：校验通过才写进成员，被拒时原因写进 pErr、成员不变
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;                   // 20261031 ZJH 跑一帧：量边、判上下限、写结果表与叠加
    void save(QJsonObject& o) const override { m_params.toJson(o); }       // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }     // 20261031 ZJH 从配方 JSON 读回参数
private:
    // 20260912 ZJH A2-T2：按「量测框几何 + 图幅 + 插值档」缓存 HMeasure。缓存键**不含中心坐标**——
    // 中心随基准系每帧都在动，正是 translate_measure 要解决的那一维；其余任何一项变了就必须重建，
    // 因为 gen_measure_rectangle2 把它们烘进了句柄（取样栅格按 phi/len/插值预生成，图幅决定边界裁剪）。
    // 比较用精确相等而不是带容差：这些值每帧由同一串运算算出，基准系没变时逐位相同；
    // 只要有一丝不同就重建，是偏保守的那一侧（最坏退回原先的每帧重建，不会算错）。
    // 线程性：HMeasure 是本实例私有的，而一个算子实例只归一个工位线程（本地执行器另建自己的实例），
    // 所以不需要锁——translate_measure 文档说「该算子会修改 MeasureHandle 的状态，跨线程共用需自行同步」，
    // 我们不跨线程共用。
    struct MeasureCache {
        bool    bReady = false;  // 20261031 ZJH 句柄是否已建好、可以复用
        double  dPhi = 0.0, dLen1 = 0.0, dLen2 = 0.0;   // 框的形状（不含中心）
        double  dRow = 0.0, dCol = 0.0;                 // 当前句柄的参考点，用来判断要不要 translate
        Hlong   nWidth = 0, nHeight = 0;                // 图幅：换了尺寸必须重建
        QString strInterp;                              // 插值档位
    };
    CaliperParams        m_params;                      // 20261031 ZJH 当前生效的参数
    HalconCpp::HMeasure  m_measure;                     // 20261031 ZJH 缓存的量测句柄，跨帧复用
    MeasureCache         m_cache;                       // 20261031 ZJH 句柄对应的框形状、参考点、图幅与插值档
};
}
