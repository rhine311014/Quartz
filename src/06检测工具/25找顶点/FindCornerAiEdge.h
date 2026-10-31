#pragma once
// 20261027 ZJH A2-a2a（设计 docs/superpowers/specs/2026-10-27-quartz-a2-ai-corner-design.md 裁定 A2-4 / A2-5）：找顶点的 AI 边缘来源——
// HALCON 26.05 装机自带的 pretrained_dl_edge_extractor.hdl（免训练）在两个搜索框的外接区域上出边缘图，
// 每个框里取置信的边像素、细化、按框的方向排序成轮廓、Tukey 拟直线，交回线段两端点（整图坐标）。拟合之后的求交 / 夹角照原来的
#include <HalconCpp.h>
#include <QString>

namespace quartz::tools {

// 20261027 ZJH 一个过了基准的搜索框（rect2，整图坐标）
struct AiEdgeBox {
    double dRow = 0.0;    // 中心行
    double dCol = 0.0;    // 中心列
    double dPhi = 0.0;    // 方向角（弧度，HALCON 口径）
    double dLen1 = 0.0;   // 沿边半长
    double dLen2 = 0.0;   // 垂直搜索半宽
};

// 20261027 ZJH 拟合出的一条边（整图坐标线段两端；bOk 假 = 这个框里没拟合出来）
struct AiEdgeLine {
    bool   bOk = false;   // 20261031 ZJH 拟合成功与否
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;  // 20261031 ZJH 线段起点行列、终点行列
    int    nPoints = 0;   // 参与拟合的边像素数
};

// 20261027 ZJH 推理区域：两个框外接矩形外扩 nPad 像素、宽高补到 16 的倍数（先在图内扩，扩不动贴着图边）。
// 交回区域左上角与宽高；图比 16 还小 / 区域超过 nMaxSide 交回假并写原因
bool aiEdgeCropRect(const AiEdgeBox& a, const AiEdgeBox& b, int nImageW, int nImageH, int nPad, int nMaxSide, int* pRow0, int* pCol0, int* pW, int* pH, QString* pWhy);

// 20261027 ZJH 在一个置信边区域里、一个框内拟直线：边像素 ∩ 框 → 细化 → 只留大段（≥ 最大一段的 1/4）→ 按框方向投影排序 → 轮廓 → Tukey 拟合，
// 线段两端取框内投影的最小 / 最大（落在拟合直线上）。少于 nMinPoints 个点交回 bOk 假
AiEdgeLine aiEdgeFitLine(const HalconCpp::HRegion& hoEdges, const AiEdgeBox& box, int nMinPoints);

// 20261027 ZJH A2 评审重要 5 亚像素精修：沿粗线等距取 nSamples 个剖面（垂直于线、半长 dBand、半宽 dWidth），每个剖面取最强的灰度跳变
//（measure_pos，不分极性——粗线已经选定了是哪条边），再 Tukey 拟直线。剖面少于 nMinPoints 个有边交回 bOk 假（调用方用粗线）
AiEdgeLine aiEdgeRefineLine(const HalconCpp::HImage& hoGray, const AiEdgeLine& coarse, double dBand, double dWidth, double dSigma, int nSamples,
                            int nMinPoints, const QString& strInterpolation);

// 20261027 ZJH 边缘模型（每个节点实例一份）：按设备与推理尺寸缓存，变了才重设
class AiEdgeExtractor {
public:
    // 20261027 ZJH strDevice：auto / cpu / gpu。模型路径缺省 ${HALCONROOT}/dl/pretrained_dl_edge_extractor.hdl
    // 交回整图坐标里的置信边区域（边 = 1 且置信度 ≥ dMinConfidence），平移到 (nRow0, nCol0)；失败交回假并写原因
    bool extract(const HalconCpp::HImage& hoImage, int nRow0, int nCol0, int nW, int nH, double dMinConfidence, const QString& strDevice,
                 HalconCpp::HRegion* pEdges, QString* pWhy);
    QString deviceText() const { return m_strDeviceText; }   // 20261027 ZJH 用的哪个设备（节点说明看）

private:
    bool ensure(const QString& strDevice, int nW, int nH, QString* pWhy);  // 20261031 ZJH 按设备与推理尺寸备好模型，都没变就直接用缓存

    HalconCpp::HTuple m_hvModel;        // 模型句柄（空 = 没读）
    QString           m_strDevice;      // 缓存时的设备选项
    int               m_nW = 0;         // 缓存时的推理宽
    int               m_nH = 0;         // 缓存时的推理高
    double            m_dRangeMin = 0.0;    // 模型要的灰度下限（image_range_min）
    double            m_dRangeMax = 255.0;  // 模型要的灰度上限（image_range_max）
    QString           m_strDeviceText;  // 设备说明
};

}   // namespace quartz::tools
