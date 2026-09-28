#pragma once
#include "SurfaceTextureParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260916 ZJH M6e P1 表面纹理：六档背景抑制出增强图 + 共生矩阵四特征各判一条。设计理由见 Params.h 头注。
// 归在「采集」类（与预处理、几何校正同列）：它的主产物是**一张图**，下游斑点/浓淡把 imageFrom 指过来即可。
class SurfaceTextureTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("SurfaceTexture"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("表面纹理"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return SurfaceTextureParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    // 20260928 ZJH HALCON 优化段 5：频域滤波器缓存。滤波器只由「档位 + 三个频域参数 + 图幅」决定，此前每帧重新生成——
    // 20 MP 上 gen_gauss_filter 16.9 ms、DoG（两次生成 + 相减）44.8 ms、gen_sin_bandpass 10.4 ms（会话基准 B3），
    // 占整条增强链路的 10～30%。代价：rft 滤波图是 (W/2+1)×H 的 real 图，20 MP 约 38 MB 常驻（基准 B7 实测 2737×3648）。
    // 键不含 applyParams 的调用次数：只要参数与图幅没变就复用，改了自动重建，不必在 applyParams 里手动作废
    struct FftFilterKey {
        QString strMode;                                   // fftLowpass / fftDoG / fftSin
        double  dSigma = 0.0, dSigmaHigh = 0.0, dSinFreq = 0.0;   // 三个频域参数（全放进键：改了无关的那个只多重建一次，胜在简单不漏）
        Hlong   nW = 0, nH = 0;                            // 偶数化之后的图幅（奇数宽度裁掉最右一列，见 .cpp fftFilter）
        bool operator==(const FftFilterKey&) const = default;
    };
    const HalconCpp::HImage& fftFilterFor(Hlong nW, Hlong nH);   // 取（必要时重建）当前键对应的滤波器；生成失败抛 HException、缓存保持原状
    SurfaceTextureParams m_params;
    FftFilterKey         m_fftKey;                          // 缓存里那张滤波器的键
    HalconCpp::HImage    m_hoFftFilter;                     // 缓存的滤波器（rft 布局）
    bool                 m_bFftFilterValid = false;         // 缓存是否已有内容（首帧前为假）
};
}   // namespace quartz::tools
