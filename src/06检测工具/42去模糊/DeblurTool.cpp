// 20260923 ZJH 单图去模糊：见 DeblurParams.h 头注
#include "DeblurTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> DeblurTool::outputFields() const {
    return {field("image", "去模糊后的图", QMetaType::UnknownType),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus DeblurTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    // 20260923 ZJH 在场性：每轮开头预写，任何提前 return 之后面板上都不会挂着上一帧的结论
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});

    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("DeblurTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        HalconCpp::HImage img = table.image(m_params.imageFrom());
        // 20260923 ZJH 彩色先转灰：三种方式都是按灰度算的。与二值化/景深融合同一口径
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        // 20260923 ZJH **像素类型要归一到 byte**，这不是洁癖，是实测撞出来的：
        // `emphasize` 的文档只收 **byte / int2 / uint2**，喂 real 当场 HALCON error #9001
        // 「Image to process has wrong gray value type」。而 real 图在本项目里**真的会来**——
        // 光度立体那个节点的 `albedo` 输出就是 real，而「把反照率图再锐化一下」正是最自然的接法。
        // 转换前先 ScaleImageMax 把 min..max 拉满量程：real 图的取值范围可能是 0~1，
        // 直接 ConvertImageType 会被截成 0/1 两级、整张图报废
        const QString strType = QString::fromUtf8(img.GetImageType()[0].S().Text());
        if (strType != QLatin1String("byte") && strType != QLatin1String("uint2")
            && strType != QLatin1String("int2")) {
            img = img.ScaleImageMax().ConvertImageType("byte");
        }

        HalconCpp::HImage imgOut;
        if (m_params.method() == QLatin1String("emphasize")) {
            // 20260923 ZJH 锐化：**不恢复信息，只提高可见度**。头注里把这一点写死了，
            // 免得有人把它当反卷积用然后奇怪"为什么细节没回来"
            imgOut = img.Emphasize(static_cast<Hlong>(m_params.maskSize()),
                                   static_cast<Hlong>(m_params.maskSize()),
                                   m_params.factor());
        } else {
            // ---- 反卷积两档：先造 PSF，再维纳滤波 ----
            // 20260923 ZJH GenPsfDefocus / GenPsfMotion 是**写进调用对象**的
            //（HImage.h:122/128 返回 void，不是返回新图），所以要先拿一个空 HImage 当接收者
            HalconCpp::HImage imgPsf;
            // 20260923 ZJH **PSF 要生成成与图同尺寸**，不是一个小卷积核。
            // 这一条是实测撞出来的：第一版按"卷积核"理解、给了一个 31×31 的画布，
            // wiener_filter_ni 当场 HALCON error #3117「Images with different image size」。
            // 官方例程写得很明白——一张 256×256 的图配 `gen_psf_motion(&psf, 256, 256, …)`。
            // 这也解释了为什么原来那个「核尺寸」参数该整个删掉：它建立在错误的模型上
            Hlong nW = 0, nH = 0;
            img.GetImageSize(&nW, &nH);
            if (m_params.method() == QLatin1String("motion")) {
                // 20260923 ZJH 最后那个 Type 是**运动模型**，不是开关：
                // 1 = 反斜坡（粗略的加速模型）、**3 = 方波（匀速的精确模型，也是 HALCON 的缺省）**、
                // 5 = 前向斜坡（减速）。第一版我写了 1，那是"加速中拍的"；
                // 飞拍没停稳、传送带匀速走这两种最常见的情形都是 3
                imgPsf.GenPsfMotion(nW, nH, m_params.blurRadius(),
                                    static_cast<Hlong>(m_params.motionAngle()), 3);
            } else {
                imgPsf.GenPsfDefocus(nW, nH, m_params.blurRadius());
            }
            // 20260923 ZJH 噪声区域给**整幅图的定义域**：wiener_filter_ni 靠它估噪声强度。
            // 本可以让用户框一块纯背景来估得更准，但那要多一个 ROI 参数与一次在图编辑，
            // 而整图估在绝大多数工业图上够用（背景本来就占大头）。将来真有需要再加
            HalconCpp::HRegion rgnNoise = img.GetDomain();
            imgOut = img.WienerFilterNi(imgPsf, rgnNoise,
                                        static_cast<Hlong>(m_params.noiseMask()),
                                        static_cast<Hlong>(m_params.noiseMask()));
        }

        // 20260923 ZJH **出口也回 byte**：`wiener_filter_ni` 的输出类型是 **real**（文档明写），
        // 而下游那一大批算子（二值化、卡尺、匹配…）多数只吃 byte。
        // 本节点的存在意义就是"产出一张更清楚的图给下游用"，吐一个下游接不住的类型等于没做完。
        // 精度上确实有损（real → byte），但检测链路本来就工作在 8 bit 灰度上
        if (imgOut.IsInitialized()) {
            const QString strOutType = QString::fromUtf8(imgOut.GetImageType()[0].S().Text());
            if (strOutType != QLatin1String("byte")) imgOut = imgOut.ConvertImageType("byte");
        }
        if (!imgOut.IsInitialized()) {
            // 20260923 ZJH 理论上走不到（上面三条路都会给出图），但 HALCON 的空对象
            // 一碰就抛，宁可在这里明说也不要让下游取到一个"看起来有、一用就炸"的东西
            ctx.strError = QCoreApplication::translate("DeblurTool", "去模糊没有产出图像");
            return abi::ToolStatus::Failed;
        }
        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QCoreApplication::translate("DeblurTool", "去模糊失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return abi::ToolStatus::Failed;
    } catch (...) {
        // 20260923 ZJH 兜底：run() 的契约是**绝不抛异常**（ITool::run 声明处原话）
        ctx.strError = QCoreApplication::translate("DeblurTool", "去模糊失败：未知异常");
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
