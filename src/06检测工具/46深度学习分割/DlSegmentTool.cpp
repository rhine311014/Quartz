#include "DlSegmentTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260930 ZJH field / listField 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 报错与说明在产生处译（裁定 P6-e）
#include <QMetaType>
#include <algorithm>
#include <limits>

namespace quartz::tools {

namespace {
// 20260930 ZJH 每个缺陷类最多画几个连通块（轮廓只用于显示，画太多既看不清又拖节拍）
constexpr int kMaxClassOverlays = 50;
}   // namespace

QVector<abi::FieldDesc> DlSegmentTool::outputFields() const {
    // 20260930 ZJH 两个平行列表（轴 class：同序等长）——第 i 个缺陷类的名字与面积；背景不在里面
    return {listField("classNames", "缺陷类", QMetaType::QString, "", "class"),
            listField("classAreas", "各类面积", QMetaType::Double, "px2", "class"),
            field("defectArea", "缺陷总面积", QMetaType::Double, "px2"), field("defectCount", "缺陷块数", QMetaType::Double, "个"),
            field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus DlSegmentTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("classNames"), {});
    table.setScalar(ctx.strNode, QStringLiteral("classAreas"), {});
    table.setScalar(ctx.strNode, QStringLiteral("defectArea"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {dNaN});
    dl::DlRunOut out;
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Segment, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画
        return st;
    }
    const dl::DlManifest& m = m_session.manifest();
    QVariantList lstNames, lstAreas;                 // 缺陷类名与面积（轴 class）
    QVector<abi::CheckItem> items;                   // 每个缺陷类一条「<类名>面积」
    QVector<abi::OverlayItem> ov = out.ovRegion;     // 检测框（矩形模式）+ 各类轮廓
    double dTotal = out.bOutside ? dNaN : 0.0;       // 缺陷总面积（框出图时 NaN = 没量）
    double dCount = out.bOutside ? dNaN : 0.0;       // 缺陷块数
    bool bOk = !out.bOutside;                        // 框出图 = 业务 NG
    const double dMinArea = std::max(1.0, m_params.minRegion());   // 至少 1 px²：空区域做连通域会留一个面积 0 的对象，不能数成一块
    try {
        HalconCpp::HObject hoSeg;   // 逐像素类别号（real 图，09-30 实测）
        if (!out.bOutside) HalconCpp::GetDictObject(&hoSeg, out.hvResult, "segmentation_image");
        for (int i = 1; i < m.lstClassNames.size(); ++i) {   // 第 0 类是背景（姊妹项目约定），不计
            const QString strName = m.lstClassNames[i];
            double dArea = dNaN;
            HalconCpp::HObject hoKept;   // 这一类留下来的连通块（原图坐标）
            if (!out.bOutside) {
                const double dId = static_cast<double>(m_session.classIdAt(i));
                HalconCpp::HObject hoCls, hoConn;
                HalconCpp::Threshold(hoSeg, &hoCls, dId - 0.5, dId + 0.5);   // 类别图是 real：按号 ± 0.5 取，不按等号比浮点
                HalconCpp::Connection(dl::regionToImage(hoCls, m, out.crop), &hoConn);   // 先回原图再分块：面积按原图像素算
                HalconCpp::SelectShape(hoConn, &hoKept, "area", "and", dMinArea, 1e30);  // 碎点不计
                HalconCpp::HTuple htArea, htRow, htCol;
                HalconCpp::AreaCenter(hoKept, &htArea, &htRow, &htCol);
                dArea = 0.0;
                for (Hlong k = 0; k < htArea.Length(); ++k) dArea += htArea[k].D();
                dTotal += dArea;
                dCount += static_cast<double>(htArea.Length());
            }
            const bool bClassOk = abi::CheckItem::inRange(dArea, -1e9, m_params.areaMax());   // NaN 恒不合格
            bOk = bOk && bClassOk;
            if (!out.bOutside) dl::appendRegionOverlays(hoKept, bClassOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng, kMaxClassOverlays, &ov);
            abi::CheckItem it;   // 名字 = 包里的类名 + 「面积」：类名是数据，照原样（裁定 P7-f）
            it.strName = QStringLiteral("%1面积").arg(strName);
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("classAreas"));
            it.dValue = dArea; it.dMin = -1e9; it.dMax = m_params.areaMax(); it.bOk = bClassOk;
            it.strUnit = QStringLiteral("px2");
            if (out.bOutside) it.strNote = dl::outsideNote();
            items.push_back(it);
            lstNames << strName;
            lstAreas << dArea;
        }
    } catch (const HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
    if (!out.bOutside) {   // 汇总写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;
        text.kind = abi::OverlayKind::Text;
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        text.pts = {out.ptAnchor};
        text.strText = QCoreApplication::translate("DlSegmentTool", "缺陷 %1 块，%2 px2").arg(dCount, 0, 'f', 0).arg(dTotal, 0, 'f', 0);
        ov.push_back(text);
    }
    table.setScalar(ctx.strNode, QStringLiteral("classNames"), lstNames);
    table.setScalar(ctx.strNode, QStringLiteral("classAreas"), lstAreas);
    table.setScalar(ctx.strNode, QStringLiteral("defectArea"), {dTotal});
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {dCount});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
