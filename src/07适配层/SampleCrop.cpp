// 20261027 ZJH A3 样本库取图（见头文件）
#include "SampleCrop.h"
#include "BaseTransform.h"   // homFromTuple / transformBasePoint：输入基准六元组 → 矩阵、框中心过基准
#include "DlCropMath.h"      // 与推理同一份裁剪数学（01视觉内核/abi）

#include <QCoreApplication>   // QCoreApplication::translate
#include <QVariantMap>

namespace quartz::ui {

// 20261031 ZJH 从 AI 工具的参数里读出取图要用的四个参数，缺键用缺省
SampleCropParams sampleCropParamsOf(const abi::ParamSet& params) {
    SampleCropParams p;   // 缺省值同 DlCommonParams
    // 20261027 ZJH 没写这个键 = 规格缺省（i18n: skip，是键不是文案）；写了就照原样（同 DlCommonParams::read：空串插件报没有输入图，这里也取不到）
    p.strImageFrom = params.contains(QStringLiteral("imageFrom")) ? params.value(QStringLiteral("imageFrom")).toString() : QStringLiteral("图像源.image");   // i18n: skip（是键不是文案）
    p.bWhole = params.value(QStringLiteral("region")).toString() != QLatin1String("rect");   // 20261027 ZJH 同 DlCommonParams::read：不是 rect 一律整图
    if (params.contains(QStringLiteral("roi"))) {   // 20261027 ZJH 没写框：留缺省框
        const QVariantMap m = params.value(QStringLiteral("roi")).toMap();                   // 20261031 ZJH 检测框参数
        p.dR1 = m.value(QStringLiteral("r1")).toDouble();  // 20261031 ZJH 左上行
        p.dC1 = m.value(QStringLiteral("c1")).toDouble();  // 20261031 ZJH 左上列
        p.dR2 = m.value(QStringLiteral("r2")).toDouble();  // 20261031 ZJH 右下行
        p.dC2 = m.value(QStringLiteral("c2")).toDouble();  // 20261031 ZJH 右下列
    }
    return p;   // 取图用的四个参数
}

// 20261031 ZJH 按工具参数与输入基准从试跑结果的输入图里裁出送进模型的那张，失败交回假并写原因
bool sampleCropOf(const SampleCropParams& p, const QHash<QString, HalconCpp::HImage>& images, const QVariantList& baseTuple,
                  HalconCpp::HImage* pOut, QString* pWhy) {
    namespace cm = quartz::tools::dl::cropmath;  // 20261031 ZJH 裁剪数学的命名空间简写
    const auto itImg = images.constFind(p.strImageFrom);  // 20261031 ZJH 按输入图键找这一轮的输入图
    if (itImg == images.constEnd()) {   // 20261027 ZJH 上游这一轮没出这张图（没跑到 / 失败了 / 接线指着别处）
        // 20261031 ZJH 调用方要原因才写，点名输入图键
        if (pWhy) *pWhy = QCoreApplication::translate("SampleCrop", "这一轮没有它的输入图（%1）").arg(p.strImageFrom);
        return false;   // 取不到
    }
    try {               // 20261031 ZJH HALCON 出错会抛异常
        HalconCpp::HObject hoCrop;   // 送进模型的那张（与推理同口径）
        if (p.bWhole) {              // 20261031 ZJH 检测区域是全图
            hoCrop = cm::wholeImageFull(itImg.value());   // 20261027 ZJH 整图：不裁不转（基准不用）
        } else {                     // 20261031 ZJH 检测区域是框：过输入基准再裁
            HalconCpp::HHomMat2D hoBase;   // 20261027 ZJH 缺省构造 = 单位阵
            if (baseTuple.size() == 6) hoBase = abi::homFromTuple(baseTuple);   // 20261027 ZJH 试跑记下的输入基准
            // 20261027 ZJH 同 dlRun 的出图预检：框的中心被推出图外（零件缺失 / 来料偏位）时推理也不跑，样本更不该收一张黑图
            const abi::BasePoint ptCenter = abi::transformBasePoint(hoBase, (p.dR1 + p.dR2) * 0.5, (p.dC1 + p.dC2) * 0.5);
            const double dW = static_cast<double>(itImg.value().Width().I());   // 20261031 ZJH 输入图宽
            const double dH = static_cast<double>(itImg.value().Height().I());  // 20261031 ZJH 输入图高
            // 20261031 ZJH 框中心落在图外
            if (ptCenter.dRow < 0.0 || ptCenter.dRow >= dH || ptCenter.dCol < 0.0 || ptCenter.dCol >= dW) {
                // 20261031 ZJH 调用方要原因才写
                if (pWhy) *pWhy = QCoreApplication::translate("SampleCrop", "检测框的中心被推出图外（零件缺失或偏位）");
                return false;   // 不收
            }
            // 20261031 ZJH 按输入基准把检测框（取整后）裁成送进模型的那张
            hoCrop = cm::cropRect1Image(itImg.value(), hoBase.ConvertToTuple(), cm::roundRect1(p.dR1, p.dC1, p.dR2, p.dC2), nullptr);
        }
        // 20261027 ZJH 整图分支与源共享像素（源可能是相机池块）：拷一份；裁剪分支 affine_trans_image_size 本来就是新分配的
        *pOut = p.bWhole ? HalconCpp::HImage(hoCrop).CopyImage() : HalconCpp::HImage(hoCrop);
        return true;   // 取到了
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH HALCON 抛了
        // 20261031 ZJH 调用方要原因才写，带 HALCON 的错误文字
        if (pWhy) *pWhy = QCoreApplication::translate("SampleCrop", "取图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;   // HALCON 抛了
    }
}

}   // namespace quartz::ui
