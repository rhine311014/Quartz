#pragma once
// 20261027 ZJH A3（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-3，评审 S1）：样本库取「送进模型的那张图」。
// 不靠 AI 工具自己交出裁图（那要先过「准备会话」，没模型——新配方、第一次用——就一张都取不到），而是照它的参数（输入图键、检测区域、检测框）
// 与这一轮它看到的输入基准，从试跑结果表里的输入图裁：与推理同一份裁剪数学（01视觉内核/abi/DlCropMath.h），逐像素同口径
#include "ParamSet.h"   // abi::ParamSet

#include <HalconCpp.h>
#include <QHash>
#include <QString>
#include <QVariantList>

namespace quartz::ui {

// 20261027 ZJH AI 工具里跟取图有关的四个参数（键同 06检测工具/00公共/DlNode.h 的 DlCommonParams）
struct SampleCropParams {
    QString strImageFrom;          // 输入图键（节点.字段）；参数里没有这个键 = 缺省「图像源.image」（有但为空照原样，同插件）
    bool    bWhole = true;         // 检测区域 = 全图
    double  dR1 = 0.0, dC1 = 0.0;  // 检测框左上（标准件坐标）
    double  dR2 = 479.0, dC2 = 639.0;   // 检测框右下（含两端；缺省罩住 640×480，同 DlRect1）
};
SampleCropParams sampleCropParamsOf(const abi::ParamSet& params);   // 纯函数

// 20261027 ZJH 裁一张：images = 这一轮各节点写出的图（键 = 节点.字段，LocalRunResult::images）；baseTuple = 这个节点看到的输入基准
// （homToTuple 六元组；空 = 单位阵，只在整图或上游没有发基准的节点时可以空）。交回自有内存的图（拷过像素：源可能是相机池块，
// 样本要比那一轮活得久）。没有输入图、框的中心被推出图外、HALCON 抛异常：交回假并写 *pWhy（给人看）
bool sampleCropOf(const SampleCropParams& p, const QHash<QString, HalconCpp::HImage>& images, const QVariantList& baseTuple,
                  HalconCpp::HImage* pOut, QString* pWhy);

}   // namespace quartz::ui
