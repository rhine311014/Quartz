#include "RectifyTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "ICalibView.h"   // 20261021 ZJH Q16c：按标定校正（rectifyMap）
#include "RunContext.h"   // 20261021 ZJH Q16c：工位标定从运行上下文取
#include <limits>         // 20261021 ZJH Q16c：pixelSize 的 NaN
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
}   // namespace

QVector<abi::FieldDesc> RectifyTool::outputFields() const {
    // 20260913 ZJH outWidth/outHeight 不是摆设：三种模式的输出图幅各不相同（摆正保持原尺寸、
    // 圆环展开由参数定、裁剪由 ROI 定），下游配 ROI 时要知道自己面对的是多大一张图
    return {field("image", "图像", QMetaType::UnknownType),
            field("outWidth", "输出图宽", QMetaType::LongLong, "px"),
            field("outHeight", "输出图高", QMetaType::LongLong, "px"),
            field("pixelSize", "像素尺寸", QMetaType::Double, "mm/px"),   // 20261021 ZJH Q16c：按标定校正时校正图的 mm / px（别的模式 NaN）
            field("originRow", "世界原点行", QMetaType::Double, "px"),     // 20261021 ZJH Q16c 评审 B-6：世界原点在校正图里的位置（MERLIC X / Y 轴结果；别的模式 NaN）
            field("originCol", "世界原点列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus RectifyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条）：输出图也是声明的输出，每轮开头要清成缺省（不在表里）。
    // 原先没清：裁剪框被基准推出图外时返回 Ok 但不写 image，单跑沿用上一轮的结果表时下游拿到上一帧的裁剪图还当是这一帧的。
    // ResultTable 没有单删一个图键的接口，只有 removeNode（删本节点的全部键：标量 / 坐标系 / 图 / 点云）——表里挂着上一轮的输出图时
    // 整个清掉，紧接着下面再把声明的标量写成缺省。只在有旧图时才清：产线每帧新表，这一句从不触发，不多花一次遍历
    if (table.hasImage(abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("image")))) table.removeNode(ctx.strNode);   // 20261029 ZJH 清掉上一轮的输出图
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("pixelSize"), {std::numeric_limits<double>::quiet_NaN()});   // 20261021 ZJH Q16c
    table.setScalar(ctx.strNode, QStringLiteral("originRow"), {std::numeric_limits<double>::quiet_NaN()});   // 20261021 ZJH Q16c 评审 B-6
    table.setScalar(ctx.strNode, QStringLiteral("originCol"), {std::numeric_limits<double>::quiet_NaN()});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("RectifyTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage imgIn = table.image(m_params.imageFrom());
        const std::string strInterp = m_params.interpolation().toStdString();
        const QString strMode = m_params.mode();
        HalconCpp::HImage imgOut;
        QVector<abi::OverlayItem> ov;

        if (strMode == QStringLiteral("calib")) {
            // 20261021 ZJH Q16c（设计 R3，取舍 C-d / C-e / C-f）：按工位标定（标定板模式）出校正图。映射由标定侧算并缓存，这里只 map_image；
            // 没标定 / 不是标定板标定 / 图幅与标定时不同 = 配置问题（ConfigError，同 05像素转物理，Q16c 评审 A-11 / B-2）；算子异常仍是 Failed（外层 catch）
            const abi::ICalibView* pCalib = ctx.pRun ? ctx.pRun->pCalib : nullptr;
            abi::RectifyMap map;
            QString strWhy;
            if (!pCalib || !pCalib->rectifyMap(static_cast<int>(imgIn.Width()), static_cast<int>(imgIn.Height()), &map, &strWhy)) {
                ctx.strError = pCalib ? strWhy : QCoreApplication::translate("RectifyTool", "这个工位没有标定");
                return abi::ToolStatus::ConfigError;
            }
            imgOut = imgIn.MapImage(map.hoMap);
            table.setScalar(ctx.strNode, QStringLiteral("pixelSize"), {map.dPixelMm});
            table.setScalar(ctx.strNode, QStringLiteral("originRow"), {map.dOriginRow});   // 20261021 ZJH 校正图上 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize
            table.setScalar(ctx.strNode, QStringLiteral("originCol"), {map.dOriginCol});
            // 20261021 ZJH 叠加（原图坐标，与裁剪档的框同一口径）：世界原点与 X / Y 轴各 50 个校正像素长，看世界坐标系落在哪
            const double dAxisMm = 50.0 * map.dPixelMm;   // 20261021 ZJH 轴长（mm）
            double dR0 = 0.0, dC0 = 0.0, dRx = 0.0, dCx = 0.0, dRy = 0.0, dCy = 0.0;
            if (pCalib->worldMmToPixel(0.0, 0.0, &dR0, &dC0) && pCalib->worldMmToPixel(dAxisMm, 0.0, &dRx, &dCx)
                && pCalib->worldMmToPixel(0.0, dAxisMm, &dRy, &dCy)) {
                for (const auto& axis : {std::make_pair(QPointF(dCx, dRx), QStringLiteral("X")), std::make_pair(QPointF(dCy, dRy), QStringLiteral("Y"))}) {
                    abi::OverlayItem line;   // 20261021 ZJH 轴线
                    line.kind = abi::OverlayKind::Polyline;
                    line.color = abi::OverlayColor::Info;
                    line.pts = {QPointF(dC0, dR0), axis.first};
                    ov.push_back(line);
                    abi::OverlayItem label;   // 20261021 ZJH 轴名写在轴端
                    label.kind = abi::OverlayKind::Text;
                    label.color = abi::OverlayColor::Info;
                    label.pts = {axis.first};
                    label.strText = axis.second;
                    ov.push_back(label);
                }
            }
        } else if (strMode == QStringLiteral("align")) {
            // 20260913 ZJH 摆正：用基准的**逆**。基准把「参考图坐标」映到「当前图坐标」，所以它的逆
            // 把当前图搬回参考位姿——零件在输出图里永远停在示教时那个位置，下游 ROI 直接画在参考坐标里、
            // 不必再接基准。
            // AdaptImageSize 固定 false（输出图幅与输入相同），不做成参数：摆正的全部价值就是
            // 「输出图的坐标系 = 参考图的坐标系」，一旦让图幅跟着旋转外扩，原点就漂了，
            // 下游按参考坐标画的 ROI 会整体偏掉——那正好毁掉这个模式存在的理由。
            // 代价是转出画面的边角会被切掉：示教时把 ROI 留在中间区域即可。
            // affine_trans_image 与 transformBasePoint 同属**像素口径**，所以这里直接用矩阵，
            // 不需要像位置修正那样做 ±0.5 的换算（那是「从坐标构造矩阵」时才有的问题）
            imgOut = imgIn.AffineTransImage(ctx.hoBase.HomMat2dInvert(), HalconCpp::HString(strInterp.c_str()),
                                            HalconCpp::HString("false"));
        } else if (strMode == QStringLiteral("polar")) {
            // 圆心过基准系：接了位置修正或形状匹配之后，展开中心跟着零件走
            const abi::BasePoint ptC = abi::transformBasePoint(ctx.hoBase, m_params.centerRow(), m_params.centerCol());
            // 半径按基准系的尺度缩放（与八个带 ROI 的算子 A1-T4 同一条约定）：零件大了一圈，
            // 展开带也该跟着大一圈，否则罩不住
            const double dScale = abi::radiusScaleOfBase(ctx.hoBase);
            const double dR0 = m_params.radiusStart() * dScale;
            const double dR1 = m_params.radiusEnd() * dScale;
            // 角度加上基准系旋转：零件转了，展开的起始角要跟着转，展开图才不会整体平移
            const double dRot = abi::rotationOfBase(ctx.hoBase);
            const double dA0 = m_params.angleStartDeg() * kDegToRad + dRot;
            const double dA1 = m_params.angleEndDeg() * kDegToRad + dRot;
            imgOut = imgIn.PolarTransImageExt(HalconCpp::HTuple(ptC.dRow), HalconCpp::HTuple(ptC.dCol),
                                              dA0, dA1, HalconCpp::HTuple(dR0), HalconCpp::HTuple(dR1),
                                              static_cast<Hlong>(m_params.outWidth()),
                                              static_cast<Hlong>(m_params.outHeight()),
                                              HalconCpp::HString(strInterp.c_str()));
            // 叠加画出展开带的内外两圈（Info 色）：这是本模式最容易配错的地方——半径给窄了会把目标
            // 切掉一半，而展开图上看起来只是「边上少了一条」，不回头看原图根本发现不了
            abi::OverlayItem cIn; cIn.kind = abi::OverlayKind::Circle; cIn.color = abi::OverlayColor::Info;
            cIn.dRow = ptC.dRow; cIn.dCol = ptC.dCol; cIn.dRadius = dR0;
            abi::OverlayItem cOut; cOut.kind = abi::OverlayKind::Circle; cOut.color = abi::OverlayColor::Info;
            cOut.dRow = ptC.dRow; cOut.dCol = ptC.dCol; cOut.dRadius = dR1;
            ov.push_back(cIn);
            ov.push_back(cOut);
        } else {
            // 20260913 ZJH crop：ROI 过基准系。轴对齐矩形在基准带旋转时会变成旋转矩形，而
            // crop_rectangle1 只能切轴对齐的——所以这里取变换后四角的**外接轴对齐包围盒**，
            // 保证目标不会被切掉。这是有意的近似，不是疏漏：真要跟着转，用「摆正」模式先把零件
            // 转正再裁，那条路径是精确的
            const double dCorners[4][2] = {{m_params.cropR1(), m_params.cropC1()}, {m_params.cropR1(), m_params.cropC2()},
                                           {m_params.cropR2(), m_params.cropC1()}, {m_params.cropR2(), m_params.cropC2()}};
            double dMinR = 1e18, dMaxR = -1e18, dMinC = 1e18, dMaxC = -1e18;
            for (const auto& c : dCorners) {
                const abi::BasePoint p = abi::transformBasePoint(ctx.hoBase, c[0], c[1]);
                dMinR = std::min(dMinR, p.dRow); dMaxR = std::max(dMaxR, p.dRow);
                dMinC = std::min(dMinC, p.dCol); dMaxC = std::max(dMaxC, p.dCol);
            }
            // 钳进图内：crop_rectangle1 对越界坐标的行为依版本而异，自己先夹住更可控。
            // 夹完若退化成空矩形，说明裁剪框被基准整个推出了图外——那是业务情形（零件没来、定位跑飞），
            // 按 NG 处理而不是让 HALCON 抛异常记成设备故障
            const double dW = static_cast<double>(imgIn.Width()), dH = static_cast<double>(imgIn.Height());
            dMinR = std::max(0.0, std::min(dMinR, dH - 1.0)); dMaxR = std::max(0.0, std::min(dMaxR, dH - 1.0));
            dMinC = std::max(0.0, std::min(dMinC, dW - 1.0)); dMaxC = std::max(0.0, std::min(dMaxC, dW - 1.0));
            if (dMaxR - dMinR < 1.0 || dMaxC - dMinC < 1.0) {
                ctx.strError = QCoreApplication::translate("RectifyTool", "裁剪区域被基准推出图像（图 %1×%2）：本帧不出图")
                                   .arg(dW, 0, 'f', 0).arg(dH, 0, 'f', 0);
                return abi::ToolStatus::Ok;
            }
            imgOut = imgIn.CropRectangle1(HalconCpp::HTuple(dMinR), HalconCpp::HTuple(dMinC),
                                          HalconCpp::HTuple(dMaxR), HalconCpp::HTuple(dMaxC));
            if (m_params.cropOutWidth() > 0 && m_params.cropOutHeight() > 0) {
                imgOut = imgOut.ZoomImageSize(static_cast<Hlong>(m_params.cropOutWidth()),
                                              static_cast<Hlong>(m_params.cropOutHeight()),
                                              HalconCpp::HString(strInterp.c_str()));
            }
            // 叠加画出**实际裁到**的那个框（钳制之后的），不是参数里写的那个：两者在框压着图边时不同，
            // 现场要看的是前者
            abi::OverlayItem box; box.kind = abi::OverlayKind::Rect; box.color = abi::OverlayColor::Info;
            box.pts = {QPointF(dMinC, dMinR), QPointF(dMaxC, dMinR), QPointF(dMaxC, dMaxR), QPointF(dMinC, dMaxR)};
            ov.push_back(box);
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {static_cast<qlonglong>(imgOut.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {static_cast<qlonglong>(imgOut.Height())});
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        // 20260913 ZJH 与图像源/预处理同一套语义：本节点不产出测量读数，ok 恒真表示「这一段跑通了」，
        // 判定留给下游真正量东西的算子
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
