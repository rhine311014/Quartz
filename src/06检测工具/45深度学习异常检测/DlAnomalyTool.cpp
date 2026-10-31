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

// 20261031 ZJH 本节点输出的字段：异常分数、判定线、异常面积、设备，以及判定、检查项、叠加
QVector<abi::FieldDesc> DlAnomalyTool::outputFields() const {
    // 20261031 ZJH 异常面积的单位是平方像素
    return {field("score", "异常分数", QMetaType::Double), field("threshold", "判定线", QMetaType::Double),
            field("area", "异常面积", QMetaType::Double, "px2"), field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧运行：经共用骨架推理取异常分数，对判定线判。超线区域圈出来只画、不参与判定
abi::ToolStatus DlAnomalyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dNaN});        // 20261031 ZJH 异常分数置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("threshold"), {dNaN});    // 20261031 ZJH 判定线置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("area"), {dNaN});         // 20261031 ZJH 异常面积置 NaN
    dl::DlRunOut out;  // 20261031 ZJH 骨架交回的推理结果、检测框叠加与文字锚点
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Anomaly, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    // 20261031 ZJH 骨架没跑成（没图、包不对、出错、被停、超时），原样返回它的状态
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画
        return st;  // 20261031 ZJH 原因骨架已写好
    }
    // 20260930 ZJH 判定线：节点上填了（> 0）用节点的，否则用交付包里的；都没有 = 配置错误（裁定 P7-f：分数的量纲是模型自己的，不瞎定）
    const dl::DlManifest& m = m_session.manifest();
    const bool bFromNode = m_params.threshold() > 0.0;  // 20261031 ZJH 节点上填了阈值就用节点的
    // 20261031 ZJH 节点没填、包里也没有阈值
    if (!bFromNode && !m.bHasAnomalyThreshold) {
        // 20261031 ZJH 报包里没有阈值，请在节点上填一个
        ctx.strError = QCoreApplication::translate("DlAnomalyTool", "这个交付包里没有异常阈值：请在「异常阈值」里填一个（分数大于它判 NG）");
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));  // 20261031 ZJH 框照画
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
    }
    const double dThr = bFromNode ? m_params.threshold() : m.dAnomalyThreshold;  // 20261031 ZJH 这一帧实际用的判定线
    table.setScalar(ctx.strNode, QStringLiteral("threshold"), {dThr});           // 20261031 ZJH 写出判定线
    double dScore = dNaN, dArea = dNaN;          // 框出图时 NaN = 没量
    QVector<abi::OverlayItem> ov = out.ovRegion;  // 检测框（矩形模式）
    // 20261031 ZJH 框在图内、真推理过，才取分数与异常图
    if (!out.bOutside) {
        try {  // 20261031 ZJH 取字典与区域运算可能抛 HALCON 异常
            HalconCpp::HTuple htScore;            // 20261031 ZJH 异常分数
            HalconCpp::GetDictTuple(out.hvResult, "anomaly_score", &htScore);  // 20261031 ZJH 从结果字典取分数
            if (htScore.Length() > 0) dScore = htScore[0].D();                 // 20261031 ZJH 有就取第一个
            // 超线的像素：分数就是异常图的最大值（09-30 实测），分数没过线时这片区域是空的；只画、只报面积，不参与判定
            HalconCpp::HObject hoAnomaly, hoHot;
            HalconCpp::GetDictObject(&hoAnomaly, out.hvResult, "anomaly_image");         // 20261031 ZJH 取逐像素的异常图
            HalconCpp::Threshold(hoAnomaly, &hoHot, dThr, 1e30);  // 20261031 ZJH 不低于判定线的像素圈成区域
            const HalconCpp::HObject hoHotImg = dl::regionToImage(hoHot, m, out.crop);   // 模型坐标 → 原图坐标
            HalconCpp::HTuple htArea, htRow, htCol;               // 20261031 ZJH 面积与重心（重心不用）
            HalconCpp::AreaCenter(hoHotImg, &htArea, &htRow, &htCol);                    // 20261031 ZJH 量超线区域的面积
            dArea = htArea.Length() > 0 ? htArea[0].D() : 0.0;    // 20261031 ZJH 没有区域就记 0
            dl::appendRegionOverlays(hoHotImg, abi::OverlayColor::Ng, kMaxHotOverlays, &ov);  // 20261031 ZJH 按连通块画轮廓，最多 50 块
        } catch (const HalconCpp::HException& e) {                // 20261031 ZJH 取结果出错
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());                        // 20261031 ZJH 交出 HALCON 的错误原文
            return abi::ToolStatus::Failed;  // 20261031 ZJH 运行出错
        }
    }
    const bool bOk = abi::CheckItem::inRange(dScore, -1e9, dThr);   // 分数 ≤ 线合格（相等算合格）；NaN 恒不合格
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dScore});  // 20261031 ZJH 写出异常分数
    table.setScalar(ctx.strNode, QStringLiteral("area"), {dArea});    // 20261031 ZJH 写出异常面积

    abi::CheckItem itScore;   // 「异常分数」：上限就是判定线
    itScore.strName = QStringLiteral("异常分数");  // 20261031 ZJH 检查项显示名
    itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("score"));  // 20261031 ZJH 来源字段：本节点的 score
    itScore.dValue = dScore; itScore.dMin = -1e9; itScore.dMax = dThr; itScore.bOk = bOk;  // 20261031 ZJH 下限不限，上限就是判定线
    // 20261031 ZJH 说明：框出图写没推理，否则写判定线与它的来处
    itScore.strNote = out.bOutside ? dl::outsideNote()
                    : bFromNode ? QCoreApplication::translate("DlAnomalyTool", "判定线 %1（节点上填的）").arg(dThr, 0, 'g', 6)
                                : QCoreApplication::translate("DlAnomalyTool", "判定线 %1（交付包里的）").arg(dThr, 0, 'g', 6);
    if (!out.bOutside) {   // 分数写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;  // 20261031 ZJH 结论文字叠加
        text.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字类
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;                       // 20261031 ZJH 合格按 OK 配色，否则按 NG 配色
        text.pts = {out.ptAnchor};           // 20261031 ZJH 放在锚点处
        text.strText = QStringLiteral("%1 / %2").arg(dScore, 0, 'f', 4).arg(dThr, 0, 'f', 4);   // 分数 / 线：只有数字，不用译
        ov.push_back(text);                  // 20261031 ZJH 追加到叠加
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore}));  // 20261031 ZJH 写出唯一的检查项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));         // 20261031 ZJH 写出叠加
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写出判定
    return abi::ToolStatus::Ok;  // 20261031 ZJH 正常结束（NG 也返回 Ok）
}

}   // namespace quartz::tools
