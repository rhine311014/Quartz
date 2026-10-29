// 20260918 ZJH P3 图像变换：见 ImageTransformParams.h 头注
#include "ImageTransformTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <QPointF>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
}   // namespace

QVector<abi::FieldDesc> ImageTransformTool::outputFields() const {
    // 20260918 ZJH 与几何校正同一套：四种模式的输出图幅各不相同（旋转可保可扩、缩放与透视由参数定），
    // 下游配 ROI 时要知道自己面对的是多大一张图
    return {field("image", "图像", QMetaType::UnknownType),
            field("outWidth", "输出图宽", QMetaType::LongLong, "px"),
            field("outHeight", "输出图高", QMetaType::LongLong, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ImageTransformTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {0});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ImageTransformTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage imgIn = table.image(m_params.imageFrom());
        const std::string strInterp = m_params.interpolation().toStdString();
        const QString strMode = m_params.mode();
        HalconCpp::HImage imgOut;
        QVector<abi::OverlayItem> ov;

        if (strMode == QLatin1String("tile")) {
            // 20261021 ZJH Q16c-P4（设计 R4）：两图拼接——第二张接在右边 / 下边，高 / 宽不一致时另一边补黑（tile_images_offset 没铺到的是 0）
            if (m_params.imageFromB().isEmpty() || !table.hasImage(m_params.imageFromB())) {
                ctx.strError = QCoreApplication::translate("ImageTransformTool", "没有第二张图：%1").arg(m_params.imageFromB());
                return abi::ToolStatus::BadInput;
            }
            const HalconCpp::HImage imgB = table.image(m_params.imageFromB());
            if (imgB.CountChannels().L() != imgIn.CountChannels().L()) {   // 20261021 ZJH 通道数不一样拼不了（彩图 + 灰度图）
                ctx.strError = QCoreApplication::translate("ImageTransformTool", "两张图的通道数不一样（%1 / %2）：先都转成灰度或都用彩图")
                                   .arg(imgIn.CountChannels().L()).arg(imgB.CountChannels().L());
                return abi::ToolStatus::BadInput;
            }
            const QString strTypeA = QString::fromUtf8(imgIn.GetImageType().S().Text());   // 20261021 ZJH 像素类型（Q16c 评审 A-8：不同类型拼不了，算子会抛）
            const QString strTypeB = QString::fromUtf8(imgB.GetImageType().S().Text());
            if (strTypeA != strTypeB) {
                ctx.strError = QCoreApplication::translate("ImageTransformTool", "两张图的像素类型不一样（%1 / %2）：先用预处理第⑥段转成同一种").arg(strTypeA, strTypeB);
                return abi::ToolStatus::BadInput;
            }
            const Hlong nW1 = imgIn.Width().L(), nH1 = imgIn.Height().L(), nW2 = imgB.Width().L(), nH2 = imgB.Height().L();
            const bool bV = m_params.tileVertical();
            const Hlong nOutW = bV ? std::max(nW1, nW2) : nW1 + nW2;   // 20261021 ZJH 拼出来的图幅
            const Hlong nOutH = bV ? nH1 + nH2 : std::max(nH1, nH2);
            // 20261021 ZJH 先铺一张全零底图（第 0 张、满 domain），再把两张盖上去：tile_images_offset 的输出 domain 只拷输入各自的 domain、
            //   没铺到的地方文档不保证是 0（Q16c 评审 A-8）；底图让补边确定是黑、而且在 domain 里（下游按整幅处理）
            HalconCpp::HImage hoCanvas;
            hoCanvas.GenImageConst(strTypeA.toUtf8().constData(), nOutW, nOutH);   // 20261021 ZJH gen_image_const 置 0
            HalconCpp::HImage hoBlack = hoCanvas;
            for (Hlong k = 1; k < imgIn.CountChannels().L(); ++k) hoBlack = hoBlack.AppendChannel(hoCanvas);   // 20261021 ZJH 通道数对上
            HalconCpp::HTuple htOffR, htOffC, htM1;   // 20261021 ZJH 底图与两张各自的左上角位置
            htOffR.Append(0);
            htOffR.Append(0);
            htOffR.Append(bV ? nH1 : 0);
            htOffC.Append(0);
            htOffC.Append(0);
            htOffC.Append(bV ? 0 : nW1);
            for (int k = 0; k < 3; ++k) htM1.Append(-1);   // 20261021 ZJH -1 = 整张都用（不裁）
            imgOut = hoBlack.ConcatObj(imgIn).ConcatObj(imgB).TileImagesOffset(htOffR, htOffC, htM1, htM1, htM1, htM1, nOutW, nOutH);
        } else if (strMode == QLatin1String("rotate")) {
            // 20260918 ZJH 绕**图像中心**转。不用 rotate_image 而是自己搭矩阵，因为前者不给
            // 「画布是否跟着外扩」这个选择，而那正是现场最容易踩的一脚（转完发现四角没了）。
            // HALCON 偏差：hom_mat2d_* 这一族里 x 对应**行**、y 对应**列**（见 hom_mat2d_translate
            // 的文档「Tx: translation along the x (row) axis」），所以定点参数传的是 (行, 列)
            const double dCenterRow = 0.5 * static_cast<double>(imgIn.Height().L() - 1);
            const double dCenterCol = 0.5 * static_cast<double>(imgIn.Width().L() - 1);
            HalconCpp::HHomMat2D hom;
            hom.HomMat2dIdentity();
            hom = hom.HomMat2dRotate(m_params.angleDeg() * kDegToRad, dCenterRow, dCenterCol);
            imgOut = imgIn.AffineTransImage(hom, HalconCpp::HString(strInterp.c_str()),
                                            HalconCpp::HString(m_params.keepSize() ? "false" : "true"));
        } else if (strMode == QLatin1String("mirror")) {
            // 镜像是**重排像素**不是重采样：不经插值，灰度逐字节保持原值
            const std::string strMirror = m_params.mirrorMode().toStdString();
            imgOut = imgIn.MirrorImage(HalconCpp::HString(strMirror.c_str()));
        } else if (strMode == QLatin1String("resize")) {
            imgOut = imgIn.ZoomImageSize(static_cast<Hlong>(m_params.outWidth()),
                                         static_cast<Hlong>(m_params.outHeight()),
                                         HalconCpp::HString(strInterp.c_str()));
        } else {
            // 20260918 ZJH 四点透视：把用户点的那个四边形映到输出图的四个角。
            // 方向很关键——hom_vector_to_proj_hom_mat2d 求的是「P → Q」的矩阵，而
            // projective_trans_image 用这个矩阵把**输入图**映到输出图，所以 P 必须是**源四边形**、
            // Q 是输出矩形的四角。写反了图会被拉到画面外，只剩一片黑，而且不报任何错
            const double dW = static_cast<double>(m_params.outWidth());
            const double dH = static_cast<double>(m_params.outHeight());
            HalconCpp::HTuple htPx, htPy, htQx, htQy, htW;
            for (int i = 0; i < 4; ++i) {
                htPx.Append(m_params.srcRow(i));    // x ↔ 行（与 hom_mat2d 一族同一套约定）
                htPy.Append(m_params.srcCol(i));    // y ↔ 列
                htW.Append(1.0);                    // 齐次坐标的第三分量，四个点都取 1
            }
            // 输出矩形的四角，顺序与源点一一对应：左上 → 右上 → 右下 → 左下
            const double arrQRow[4] = {0.0, 0.0, dH - 1.0, dH - 1.0};
            const double arrQCol[4] = {0.0, dW - 1.0, dW - 1.0, 0.0};
            for (int i = 0; i < 4; ++i) { htQx.Append(arrQRow[i]); htQy.Append(arrQCol[i]); }
            HalconCpp::HHomMat2D hom;
            hom.HomVectorToProjHomMat2d(htPx, htPy, htW, htQx, htQy, htW, HalconCpp::HString("normalized_dlt"));
            imgOut = imgIn.ProjectiveTransImageSize(hom, HalconCpp::HString(strInterp.c_str()),
                                                    static_cast<Hlong>(m_params.outWidth()),
                                                    static_cast<Hlong>(m_params.outHeight()),
                                                    HalconCpp::HString("false"));
            // 20260918 ZJH 叠加画在**输入图**上的那个源四边形：现场调这个节点时要看的就是
            // 「我点的四个角是不是罩住了要拉正的那块」，光看输出图看不出点错没点错
            abi::OverlayItem quad;
            quad.kind = abi::OverlayKind::Rect;   // Rect 就是四个点连成的闭合多边形
            quad.color = abi::OverlayColor::Info;
            for (int i = 0; i < 4; ++i) quad.pts.push_back(QPointF(m_params.srcCol(i), m_params.srcRow(i)));
            ov.push_back(quad);
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {static_cast<qlonglong>(imgOut.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {static_cast<qlonglong>(imgOut.Height())});
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        // 与图像源/预处理/几何校正同一套语义：本节点不产出测量读数，ok 恒真表示「这一段跑通了」
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
