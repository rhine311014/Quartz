#include "DlAnomalyTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260930 ZJH field / listField 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 报错与说明在产生处译（裁定 P6-e）
#include <QMetaType>
#include <limits>

namespace quartz::tools {

namespace {
// 20260930 ZJH 超线区域最多画几个连通块（轮廓只用于显示，画太多既看不清又拖节拍）
constexpr int kMaxHotOverlays = 50;
}   // namespace

QVector<abi::FieldDesc> DlAnomalyTool::outputFields() const {
    return {field("score", "异常分数", QMetaType::Double), field("threshold", "判定线", QMetaType::Double),
            field("area", "异常面积", QMetaType::Double, "px2"), field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus DlAnomalyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("threshold"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("area"), {dNaN});
    dl::DlRunOut out;
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Anomaly, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画
        return st;
    }
    // 20260930 ZJH 判定线：节点上填了（> 0）用节点的，否则用交付包里的；都没有 = 配置错误（裁定 P7-f：分数的量纲是模型自己的，不瞎定）
    const dl::DlManifest& m = m_session.manifest();
    const bool bFromNode = m_params.threshold() > 0.0;
    if (!bFromNode && !m.bHasAnomalyThreshold) {
        ctx.strError = QCoreApplication::translate("DlAnomalyTool", "这个交付包里没有异常阈值：请在「异常阈值」里填一个（分数大于它判 NG）");
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));
        return abi::ToolStatus::ConfigError;
    }
    const double dThr = bFromNode ? m_params.threshold() : m.dAnomalyThreshold;
    table.setScalar(ctx.strNode, QStringLiteral("threshold"), {dThr});
    double dScore = dNaN, dArea = dNaN;          // 框出图时 NaN = 没量
    QVector<abi::OverlayItem> ov = out.ovRegion;  // 检测框（矩形模式）
    if (!out.bOutside) {
        try {
            HalconCpp::HTuple htScore;
            HalconCpp::GetDictTuple(out.hvResult, "anomaly_score", &htScore);
            if (htScore.Length() > 0) dScore = htScore[0].D();
            // 超线的像素：分数就是异常图的最大值（09-30 实测），分数没过线时这片区域是空的；只画、只报面积，不参与判定
            HalconCpp::HObject hoAnomaly, hoHot;
            HalconCpp::GetDictObject(&hoAnomaly, out.hvResult, "anomaly_image");
            HalconCpp::Threshold(hoAnomaly, &hoHot, dThr, 1e30);
            const HalconCpp::HObject hoHotImg = dl::regionToImage(hoHot, m, out.crop);   // 模型坐标 → 原图坐标
            HalconCpp::HTuple htArea, htRow, htCol;
            HalconCpp::AreaCenter(hoHotImg, &htArea, &htRow, &htCol);
            dArea = htArea.Length() > 0 ? htArea[0].D() : 0.0;
            dl::appendRegionOverlays(hoHotImg, abi::OverlayColor::Ng, kMaxHotOverlays, &ov);
        } catch (const HalconCpp::HException& e) {
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
            return abi::ToolStatus::Failed;
        }
    }
    const bool bOk = abi::CheckItem::inRange(dScore, -1e9, dThr);   // 分数 ≤ 线合格（相等算合格）；NaN 恒不合格
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore});
    table.setScalar(ctx.strNode, QStringLiteral("area"), {dArea});

    abi::CheckItem itScore;   // 「异常分数」：上限就是判定线
    itScore.strName = QStringLiteral("异常分数");
    itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));
    itScore.dValue = dScore; itScore.dMin = -1e9; itScore.dMax = dThr; itScore.bOk = bOk;
    itScore.strNote = out.bOutside ? dl::outsideNote()
                    : bFromNode ? QCoreApplication::translate("DlAnomalyTool", "判定线 %1（节点上填的）").arg(dThr, 0, 'g', 6)
                                : QCoreApplication::translate("DlAnomalyTool", "判定线 %1（交付包里的）").arg(dThr, 0, 'g', 6);
    if (!out.bOutside) {   // 分数写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;
        text.kind = abi::OverlayKind::Text;
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        text.pts = {out.ptAnchor};
        text.strText = QStringLiteral("%1 / %2").arg(dScore, 0, 'f', 4).arg(dThr, 0, 'f', 4);   // 分数 / 线：只有数字，不用译
        ov.push_back(text);
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
