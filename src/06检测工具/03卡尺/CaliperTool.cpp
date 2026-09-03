#include "CaliperTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260903 ZJH HALCON 偏差（HHomMat2D.h 确认）：HomMat2dToAffinePar 实际只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    [[maybe_unused]] const double sx = mat.HomMat2dToAffinePar(&sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260903 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260904 ZJH 终审 I2：量测框被基准系推出图外时，是否该判「业务 NG」而不是交给 HALCON 抛异常。
// 终审实测（HALCON 26.05，200×200 图）：矩形中心在图内、哪怕框已经探出图边，measure_pairs 都正常返回 0 对边；
// 中心一旦落到图外（如 (100,400)、(-500,-500)）就抛 #3022 "Wrong size of filter for Gauss"。
// 所以判据是「四角包围盒与图像完全不相交」**或**「中心已经出图」——两条都是确定性的整数/浮点比较，不靠异常：
// 前者盖住「框整个飞走」，后者盖住「框还压着图边但中心出去了」这个 HALCON 真正会抛的形状。
// 二者都不成立时才交给 HALCON，外层 try/catch 仍留着当最后一道网（真出别的异常还是记 Failed）
bool rectOutsideImage(double dRow, double dCol, double dPhi, double dLen1, double dLen2, double dWidth, double dHeight) {
    if (dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth) return true;   // 中心出图：HALCON 必抛
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260904 ZJH 四角与 rectOverlay 同一套几何（长轴沿 phi、短轴垂直），保证「拦下来的框」与「画出来的框」是同一个
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    const double dR1 = dRow - std::abs(ay) - std::abs(by), dR2 = dRow + std::abs(ay) + std::abs(by);
    const double dC1 = dCol - std::abs(ax) - std::abs(bx), dC2 = dCol + std::abs(ax) + std::abs(bx);
    return dR2 < 0.0 || dR1 >= dHeight || dC2 < 0.0 || dC1 >= dWidth;   // 包围盒与 [0,H)×[0,W) 无交集
}
abi::OverlayItem edgeOverlay(double dRow, double dCol, double dPhi, double dLen2, abi::OverlayColor color) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;
    const double bx = dLen2 * std::sin(dPhi), by = dLen2 * std::cos(dPhi);
    it.pts = {QPointF(dCol - bx, dRow - by), QPointF(dCol + bx, dRow + by)};
    return it;
}
}
QVector<abi::FieldDesc> CaliperTool::outputFields() const {
    return {field("value", "宽度", QMetaType::Double, "px"), field("edge1Row", "边1行", QMetaType::Double, "px"), field("edge1Col", "边1列", QMetaType::Double, "px"),
            field("edge2Row", "边2行", QMetaType::Double, "px"), field("edge2Col", "边2列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus CaliperTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Rect2 roi = m_params.roi();
        // 20260903 ZJH ROI 定义在参考图坐标：中心经基准系变换，方向角加上基准系旋转
        double dRow = 0, dCol = 0;
        // 20260903 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载 AffineTransPoint2d(Px,Py,*Qy) 只带一个出参，
        // 变换后的第一个坐标（Qx）由返回值给出，不是 (Px,Py,*Qx,*Qy) 四参数形式；与 Task 7 base.AffineTransPoint2d 用法一致
        dRow = ctx.hoBase.AffineTransPoint2d(roi.dRow, roi.dCol, &dCol);
        const double dPhi = roi.dPhi + rotationOf(ctx.hoBase);
        // 20260904 ZJH 终审 I2：量测框先做出图预检。零件缺失、来料偏位、形状匹配定位到别处，都会让变换后的框飞出图外——
        // 这是**正常业务情形**，不是设备故障。原来这条路径直接撞进 HALCON 的 #3022，被下面的 catch 记成 Failed：
        // 现场看到的是一串英文错误码而不是「框超出图像」，S1-b 的 RailBar 会画成故障色而不是 NG 色，notOk 统计也串味。
        // 预检不成立时按业务 NG 走：value=NaN、ok=false、状态 Ok，并**照常画出量测框**——现场一眼看得见框飞哪去了
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const bool bOutside = rectOutsideImage(dRow, dCol, dPhi, roi.dLen1, roi.dLen2, dWidth, dHeight);
        QVector<abi::OverlayItem> ov{rectOverlay(dRow, dCol, dPhi, roi.dLen1, roi.dLen2)};
        HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter;
        double dValue = dNaN;
        Hlong nPick = -1;
        if (!bOutside) {
            HalconCpp::HMeasure measure(dRow, dCol, dPhi, roi.dLen1, roi.dLen2, img.Width(), img.Height(), "nearest_neighbor");
            const char* szSelect = m_params.pairSelect() == QStringLiteral("first") ? "first" : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
            measure.MeasurePairs(img, m_params.sigma(), m_params.threshold(), m_params.transition().toStdString().c_str(), szSelect, &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
            if (intra.Length() > 0) {
                nPick = 0;
                if (m_params.pairSelect() == QStringLiteral("widest")) { for (Hlong i = 1; i < intra.Length(); ++i) if (intra[i].D() > intra[nPick].D()) nPick = i; }   // 20260903 ZJH 「最宽」HALCON 没有，从 all 里挑
                dValue = intra[nPick].D();
            }
        }
        const bool bOk = abi::CheckItem::inRange(dValue, m_params.min(), m_params.max());
        if (nPick >= 0) {
            table.setScalar(ctx.strNode, QStringLiteral("edge1Row"), {r1[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge1Col"), {c1[nPick].D()});
            table.setScalar(ctx.strNode, QStringLiteral("edge2Row"), {r2[nPick].D()}); table.setScalar(ctx.strNode, QStringLiteral("edge2Col"), {c2[nPick].D()});
            const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            ov.push_back(edgeOverlay(r1[nPick].D(), c1[nPick].D(), dPhi, roi.dLen2, color));
            ov.push_back(edgeOverlay(r2[nPick].D(), c2[nPick].D(), dPhi, roi.dLen2, color));
        } else if (bOutside) {
            // 20260904 ZJH 报文点名中心坐标与图幅：现场据此判断是「零件没来」还是「定位跑飞了」，不用再去翻日志里的错误码
            ctx.strError = QStringLiteral("量测框超出图像（定位是否失败？）中心 (%1, %2)，图 %3×%4")
                               .arg(dRow, 0, 'f', 1).arg(dCol, 0, 'f', 1).arg(static_cast<qlonglong>(img.Width())).arg(static_cast<qlonglong>(img.Height()));
        } else {
            ctx.strError = QStringLiteral("量不到边对（threshold=%1）").arg(m_params.threshold());
        }
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
        abi::CheckItem item;
        item.strName = QStringLiteral("宽度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        item.dValue = dValue; item.dMin = m_params.min(); item.dMax = m_params.max(); item.strUnit = QStringLiteral("px"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;   // 20260903 ZJH 量不到是业务结果：ok=false、value=NaN、状态 Ok
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
