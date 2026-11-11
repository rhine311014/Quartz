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
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率
constexpr double kDegToRad = kPi / 180.0;       // 20261031 ZJH 度转弧度的系数：展开角参数按度填
}   // namespace

// 20261031 ZJH 声明本节点的输出字段：界面绑定、下游引用与字段体检都按这张表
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

// 20261031 ZJH 跑一轮：先把上一轮的输出清成缺省，再按模式（标定 / 摆正 / 圆环展开 / 裁剪）出一张图写进结果表
abi::ToolStatus RectifyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本轮结果表：输入图从这里取，输出写回这里
    // 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条）：输出图也是声明的输出，每轮开头要清成缺省（不在表里）。
    // 原先没清：裁剪框被基准推出图外时返回 Ok 但不写 image，单跑沿用上一轮的结果表时下游拿到上一帧的裁剪图还当是这一帧的。
    // ResultTable 没有单删一个图键的接口，只有 removeNode（删本节点的全部键：标量 / 坐标系 / 图 / 点云）——表里挂着上一轮的输出图时
    // 整个清掉，紧接着下面再把声明的标量写成缺省。只在有旧图时才清：产线每帧新表，这一句从不触发，不多花一次遍历
    if (table.hasImage(abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("image")))) table.removeNode(ctx.strNode);   // 20261029 ZJH 清掉上一轮的输出图
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先置不通过，跑通了再改真
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空：本节点只出图、不判任何项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空，跑通后再写本轮的
    table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {0});        // 20261031 ZJH 图宽缺省 0 表示本轮没出图
    table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {0});       // 20261031 ZJH 图高缺省 0，同上
    table.setScalar(ctx.strNode, QStringLiteral("pixelSize"), {std::numeric_limits<double>::quiet_NaN()});   // 20261021 ZJH Q16c
    table.setScalar(ctx.strNode, QStringLiteral("originRow"), {std::numeric_limits<double>::quiet_NaN()});   // 20261021 ZJH Q16c 评审 B-6
    // 20261031 ZJH 世界原点列缺省 NaN：只有标定档会写真值
    table.setScalar(ctx.strNode, QStringLiteral("originCol"), {std::numeric_limits<double>::quiet_NaN()});
    // 20261031 ZJH 上游没有这张输入图（节点名写错或上游没出图）：按输入错误返回
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 错误文案点名缺的是哪个上游图
        ctx.strError = QCoreApplication::translate("RectifyTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入缺失按接线错误报
    }
    try {  // 20261031 ZJH HALCON 调用全包在这里，异常转成失败
        const HalconCpp::HImage imgIn = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游输入图
        const std::string strInterp = m_params.interpolation().toStdString();  // 20261031 ZJH 插值方式名，转成 HALCON 算子要的窄字符串
        const QString strMode = m_params.mode();  // 20261031 ZJH 校正方式：calib / align / polar / crop
        HalconCpp::HImage imgOut;                 // 20261031 ZJH 本轮的输出图
        QVector<abi::OverlayItem> ov;             // 20261031 ZJH 叠加图元：画在原图上给现场核对

        // 20261031 ZJH 标定档：用工位的标定板标定去畸变、去倾斜，出正视的校正图
        if (strMode == QStringLiteral("calib")) {
            // 20261021 ZJH Q16c（设计 R3，取舍 C-d / C-e / C-f）：按工位标定（标定板模式）出校正图。映射由标定侧算并缓存，这里只 map_image；
            // 没标定 / 不是标定板标定 / 图幅与标定时不同 = 配置问题（ConfigError，同 05像素转物理，Q16c 评审 A-11 / B-2）；算子异常仍是 Failed（外层 catch）
            const abi::ICalibView* pCalib = ctx.pRun ? ctx.pRun->pCalib : nullptr;
            // 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：本节点输入来自哪台相机就用那台的标定；这一路没标定 / 输入跨相机 / 输入已经是校正图：ConfigError 说原因，不借用别的路
            if (ctx.pRun && ctx.pRun->pCalibs) {
                const abi::CalibBinding binding = ctx.pRun->pCalibs->bindingOf(ctx.strNode);   // 20261111 ZJH 本节点的绑定
                if (!binding.strWhy.isEmpty()) { ctx.strError = binding.strWhy; return abi::ToolStatus::ConfigError; }   // 20261111 ZJH 原因原样交出
                if (!binding.strRectifyNode.isEmpty()) {   // 20261111 ZJH 输入已经是别的几何校正的输出：再校正一次会二次去畸变
                    ctx.strError = QCoreApplication::translate("RectifyTool", "输入已经是几何校正「%1」的校正图：不能再按标定校正一次").arg(binding.strRectifyNode);
                    return abi::ToolStatus::ConfigError;
                }
                pCalib = binding.pCalib;   // 20261111 ZJH 那台相机的标定（单相机工位没标定为空，下面照旧说「这个工位没有标定」）
            }
            abi::RectifyMap map;  // 20261031 ZJH 标定侧算好的映射与校正图几何
            QString strWhy;       // 20261031 ZJH 出不了映射时标定侧给的原因
            // 20261031 ZJH 没有工位标定，或标定侧出不了映射（不是标定板标定、图幅与标定时不同等）
            if (!pCalib || !pCalib->rectifyMap(static_cast<int>(imgIn.Width()), static_cast<int>(imgIn.Height()), &map, &strWhy)) {
                // 20261031 ZJH 有标定就转述标定侧的原因，没有就直说这个工位没标定
                ctx.strError = pCalib ? strWhy : QCoreApplication::translate("RectifyTool", "这个工位没有标定");
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 按配置问题报，不记成设备故障
            }
            imgOut = imgIn.MapImage(map.hoMap);       // 20261031 ZJH 按映射图重采样，出正视的校正图
            table.setScalar(ctx.strNode, QStringLiteral("pixelSize"), {map.dPixelMm});     // 20261031 ZJH 校正图一个像素对应的 mm 数
            table.setScalar(ctx.strNode, QStringLiteral("originRow"), {map.dOriginRow});   // 20261021 ZJH 校正图上 X = (列 − originCol) × pixelSize、Y = (行 − originRow) × pixelSize
            table.setScalar(ctx.strNode, QStringLiteral("originCol"), {map.dOriginCol});   // 20261031 ZJH 世界原点在校正图里的列
            // 20261021 ZJH 叠加（原图坐标，与裁剪档的框同一口径）：世界原点与 X / Y 轴各 50 个校正像素长，看世界坐标系落在哪
            const double dAxisMm = 50.0 * map.dPixelMm;   // 20261021 ZJH 轴长（mm）
            double dR0 = 0.0, dC0 = 0.0, dRx = 0.0, dCx = 0.0, dRy = 0.0, dCy = 0.0;       // 20261031 ZJH 原点、X 轴端、Y 轴端在原图上的行列
            // 20261031 ZJH 三个世界点都映得回原图像素才画坐标轴，任一失败就不画
            if (pCalib->worldMmToPixel(0.0, 0.0, &dR0, &dC0) && pCalib->worldMmToPixel(dAxisMm, 0.0, &dRx, &dCx)
                && pCalib->worldMmToPixel(0.0, dAxisMm, &dRy, &dCy)) {
                // 20261031 ZJH X、Y 两根轴各画一条轴线、一个轴名
                for (const auto& axis : {std::make_pair(QPointF(dCx, dRx), QStringLiteral("X")), std::make_pair(QPointF(dCy, dRy), QStringLiteral("Y"))}) {
                    abi::OverlayItem line;   // 20261021 ZJH 轴线
                    line.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 折线图元，两点即一段轴线
                    line.color = abi::OverlayColor::Info;    // 20261031 ZJH 信息色：不表示合格与否
                    line.pts = {QPointF(dC0, dR0), axis.first};  // 20261031 ZJH 从世界原点画到轴端（点按列、行给）
                    ov.push_back(line);       // 20261031 ZJH 收进叠加
                    abi::OverlayItem label;   // 20261021 ZJH 轴名写在轴端
                    label.kind = abi::OverlayKind::Text;         // 20261031 ZJH 文字图元
                    label.color = abi::OverlayColor::Info;       // 20261031 ZJH 与轴线同为信息色
                    label.pts = {axis.first};                    // 20261031 ZJH 文字锚在轴端
                    label.strText = axis.second;                 // 20261031 ZJH 轴名 X 或 Y
                    ov.push_back(label);  // 20261031 ZJH 收进叠加
                }
            }
        } else if (strMode == QStringLiteral("align")) {  // 20261031 ZJH 摆正档：用基准的逆把零件搬回参考位姿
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
        } else if (strMode == QStringLiteral("polar")) {  // 20261031 ZJH 圆环展开档：把一段圆环拉成矩形
            // 圆心过基准系：接了位置修正或形状匹配之后，展开中心跟着零件走
            const abi::BasePoint ptC = abi::transformBasePoint(ctx.hoBase, m_params.centerRow(), m_params.centerCol());
            // 半径按基准系的尺度缩放（与八个带 ROI 的算子 A1-T4 同一条约定）：零件大了一圈，
            // 展开带也该跟着大一圈，否则罩不住
            const double dScale = abi::radiusScaleOfBase(ctx.hoBase);
            const double dR0 = m_params.radiusStart() * dScale;  // 20261031 ZJH 展开带内半径，随基准尺度缩放
            const double dR1 = m_params.radiusEnd() * dScale;    // 20261031 ZJH 展开带外半径，随基准尺度缩放
            // 角度加上基准系旋转：零件转了，展开的起始角要跟着转，展开图才不会整体平移
            const double dRot = abi::rotationOfBase(ctx.hoBase);
            const double dA0 = m_params.angleStartDeg() * kDegToRad + dRot;  // 20261031 ZJH 起始角换成弧度并叠上基准旋转
            const double dA1 = m_params.angleEndDeg() * kDegToRad + dRot;    // 20261031 ZJH 终止角换成弧度并叠上基准旋转
            // 20261031 ZJH 极坐标展开：角度成横轴、半径成纵轴，输出宽高取参数
            imgOut = imgIn.PolarTransImageExt(HalconCpp::HTuple(ptC.dRow), HalconCpp::HTuple(ptC.dCol),
                                              dA0, dA1, HalconCpp::HTuple(dR0), HalconCpp::HTuple(dR1),
                                              static_cast<Hlong>(m_params.outWidth()),
                                              static_cast<Hlong>(m_params.outHeight()),
                                              HalconCpp::HString(strInterp.c_str()));
            // 叠加画出展开带的内外两圈（Info 色）：这是本模式最容易配错的地方——半径给窄了会把目标
            // 切掉一半，而展开图上看起来只是「边上少了一条」，不回头看原图根本发现不了
            abi::OverlayItem cIn; cIn.kind = abi::OverlayKind::Circle; cIn.color = abi::OverlayColor::Info;
            cIn.dRow = ptC.dRow; cIn.dCol = ptC.dCol; cIn.dRadius = dR0;  // 20261031 ZJH 内圈：圆心取过基准后的中心、半径取内半径
            // 20261031 ZJH 外圈图元：同为信息色的圆
            abi::OverlayItem cOut; cOut.kind = abi::OverlayKind::Circle; cOut.color = abi::OverlayColor::Info;
            cOut.dRow = ptC.dRow; cOut.dCol = ptC.dCol; cOut.dRadius = dR1;  // 20261031 ZJH 外圈：同一圆心、半径取外半径
            ov.push_back(cIn);  // 20261031 ZJH 收进内圈
            ov.push_back(cOut);  // 20261031 ZJH 收进外圈
        } else {                 // 20261031 ZJH 其余即裁剪档（crop）
            // 20260913 ZJH crop：ROI 过基准系。轴对齐矩形在基准带旋转时会变成旋转矩形，而
            // crop_rectangle1 只能切轴对齐的——所以这里取变换后四角的**外接轴对齐包围盒**，
            // 保证目标不会被切掉。这是有意的近似，不是疏漏：真要跟着转，用「摆正」模式先把零件
            // 转正再裁，那条路径是精确的
            const double dCorners[4][2] = {{m_params.cropR1(), m_params.cropC1()}, {m_params.cropR1(), m_params.cropC2()},
                                           {m_params.cropR2(), m_params.cropC1()}, {m_params.cropR2(), m_params.cropC2()}};
            double dMinR = 1e18, dMaxR = -1e18, dMinC = 1e18, dMaxC = -1e18;  // 20261031 ZJH 四角外接框的行列范围，先置成反向极值
            // 20261031 ZJH 四个角逐个过基准，累出外接轴对齐包围盒
            for (const auto& c : dCorners) {
                const abi::BasePoint p = abi::transformBasePoint(ctx.hoBase, c[0], c[1]);  // 20261031 ZJH 参考坐标的角点变到当前图
                dMinR = std::min(dMinR, p.dRow); dMaxR = std::max(dMaxR, p.dRow);          // 20261031 ZJH 更新行范围
                dMinC = std::min(dMinC, p.dCol); dMaxC = std::max(dMaxC, p.dCol);          // 20261031 ZJH 更新列范围
            }
            // 钳进图内：crop_rectangle1 对越界坐标的行为依版本而异，自己先夹住更可控。
            // 夹完若退化成空矩形，说明裁剪框被基准整个推出了图外——那是业务情形（零件没来、定位跑飞），
            // 按 NG 处理而不是让 HALCON 抛异常记成设备故障
            const double dW = static_cast<double>(imgIn.Width()), dH = static_cast<double>(imgIn.Height());
            // 20261031 ZJH 行范围夹进图内 [0, 高 − 1]
            dMinR = std::max(0.0, std::min(dMinR, dH - 1.0)); dMaxR = std::max(0.0, std::min(dMaxR, dH - 1.0));
            // 20261031 ZJH 列范围夹进图内 [0, 宽 − 1]
            dMinC = std::max(0.0, std::min(dMinC, dW - 1.0)); dMaxC = std::max(0.0, std::min(dMaxC, dW - 1.0));
            // 20261031 ZJH 夹完不足一个像素高或宽：裁剪框整个被基准推出了图外
            if (dMaxR - dMinR < 1.0 || dMaxC - dMinC < 1.0) {
                // 20261031 ZJH 说明原因并带上图幅，方便现场核对
                ctx.strError = QCoreApplication::translate("RectifyTool", "裁剪区域被基准推出图像（图 %1×%2）：本帧不出图")
                                   .arg(dW, 0, 'f', 0).arg(dH, 0, 'f', 0);
                return abi::ToolStatus::Ok;  // 20261031 ZJH 按业务情形返回 Ok：ok 仍为假、不出图，不记设备故障
            }
            // 20261031 ZJH 按夹好的轴对齐框裁出子图：下游坐标以裁剪图左上为原点
            imgOut = imgIn.CropRectangle1(HalconCpp::HTuple(dMinR), HalconCpp::HTuple(dMinC),
                                          HalconCpp::HTuple(dMaxR), HalconCpp::HTuple(dMaxC));
            // 20261031 ZJH 宽高都给了才再缩放，任一为 0 就保持裁出来的原尺寸
            if (m_params.cropOutWidth() > 0 && m_params.cropOutHeight() > 0) {
                // 20261031 ZJH 缩放到指定宽高（不保持宽高比），插值档同参数
                imgOut = imgOut.ZoomImageSize(static_cast<Hlong>(m_params.cropOutWidth()),
                                              static_cast<Hlong>(m_params.cropOutHeight()),
                                              HalconCpp::HString(strInterp.c_str()));
            }
            // 叠加画出**实际裁到**的那个框（钳制之后的），不是参数里写的那个：两者在框压着图边时不同，
            // 现场要看的是前者
            abi::OverlayItem box; box.kind = abi::OverlayKind::Rect; box.color = abi::OverlayColor::Info;
            // 20261031 ZJH 四角按左上、右上、右下、左下排（点按列、行给）
            box.pts = {QPointF(dMinC, dMinR), QPointF(dMaxC, dMinR), QPointF(dMaxC, dMaxR), QPointF(dMinC, dMaxR)};
            ov.push_back(box);  // 20261031 ZJH 收进裁剪框
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);  // 20261031 ZJH 输出图写进结果表，下游 imageFrom 指到这里就用上了
        // 20261031 ZJH 回填实际输出图宽
        table.setScalar(ctx.strNode, QStringLiteral("outWidth"), {static_cast<qlonglong>(imgOut.Width())});
        // 20261031 ZJH 回填实际输出图高
        table.setScalar(ctx.strNode, QStringLiteral("outHeight"), {static_cast<qlonglong>(imgOut.Height())});
        // 20261031 ZJH 叠加图元转成结果表能存的列表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        // 20260913 ZJH 与图像源/预处理同一套语义：本节点不产出测量读数，ok 恒真表示「这一段跑通了」，
        // 判定留给下游真正量东西的算子
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;          // 20261031 ZJH 本轮跑通
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常：转成失败状态，不往外抛
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 算子异常按失败返回
    }
}

}   // namespace quartz::tools
