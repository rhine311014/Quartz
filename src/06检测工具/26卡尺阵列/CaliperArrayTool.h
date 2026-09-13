#pragma once
#include "CaliperArrayParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
#include <vector>
namespace quartz::tools {

// 20260913 ZJH M6b 卡尺阵列（A-15）。沿一条线或一段圆弧均匀布 N 个卡尺，每个垂直于路径量一次，
// 再把 N 个读数做统计。与单卡尺的分工见 CaliperArrayParams.h 的头注。
class CaliperArrayTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("CaliperArray"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("卡尺阵列"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperArrayParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    CaliperArrayParams m_params;
    // 20260913 ZJH 量测句柄缓存，动机与单卡尺 A2-T2 完全相同、但收益放大 N 倍：实测双线性下建一个
    // gen_measure_rectangle2 要 65 μs 而量测本身只要 6 μs；500 个卡尺每帧全重建就是 32 ms，
    // 光这一个节点就把 30 fps 的节拍吃掉了。缓存之后只在**框的形状变了**时重建，
    // 中心随基准平移那一维交给 translate_measure（官方文档确认它在越界时会自己退化成重建，无异常风险）。
    //
    // 缓存键分两半，与 A2-T2 同一条思路：
    //   · 「形状」——每个卡尺的方向角 + 公共的半长/半宽/图幅/插值档。任何一项变了就全部重建
    //     （方向角随基准旋转，所以基准一转就是全部重建，这无法避免也不该避免）；
    //   · 「中心」——随基准平移每帧都在动，逐个比、只给动了的那些 translate。
    // 逐位比较而不是带容差：这些值每帧由同一串运算算出，基准没变时必然逐位相同；有一丝不同就重建，
    // 是偏保守的那一侧（最坏退回每帧重建，不会算错）。
    // 线程性：句柄是本实例私有的，而一个算子实例只归一个工位线程（本地执行器另建自己的实例），不需要锁
    struct MeasureCache {
        bool    bReady = false;
        std::vector<HalconCpp::HMeasure> vecMeasure;
        std::vector<double> vecRow, vecCol, vecPhi;
        double  dLen1 = 0.0, dLen2 = 0.0;
        Hlong   nWidth = 0, nHeight = 0;
        QString strInterp;
    };
    MeasureCache m_cache;
};

}   // namespace quartz::tools
