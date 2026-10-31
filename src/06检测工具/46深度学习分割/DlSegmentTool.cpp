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

// 20261031 ZJH 本节点输出的字段：各缺陷类名与面积、总面积、块数、设备，以及判定、检查项、叠加
QVector<abi::FieldDesc> DlSegmentTool::outputFields() const {
    // 20260930 ZJH 两个平行列表（轴 class：同序等长）——第 i 个缺陷类的名字与面积；背景不在里面
    return {listField("classNames", "缺陷类", QMetaType::QString, "", "class"),
            listField("classAreas", "各类面积", QMetaType::Double, "px2", "class"),
            field("defectArea", "缺陷总面积", QMetaType::Double, "px2"), field("defectCount", "缺陷块数", QMetaType::Double, "个"),
            field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧运行：经共用骨架推理出逐像素类别图，每个缺陷类量面积、画轮廓，各类面积都不超上限才合格
abi::ToolStatus DlSegmentTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("classNames"), {});       // 20261031 ZJH 缺陷类名清空
    table.setScalar(ctx.strNode, QStringLiteral("classAreas"), {});       // 20261031 ZJH 各类面积清空
    table.setScalar(ctx.strNode, QStringLiteral("defectArea"), {dNaN});   // 20261031 ZJH 总面积置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {dNaN});  // 20261031 ZJH 块数置 NaN
    dl::DlRunOut out;  // 20261031 ZJH 骨架交回的推理结果、检测框叠加与文字锚点
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Segment, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    // 20261031 ZJH 骨架没跑成（没图、包不对、出错、被停、超时），原样返回它的状态
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画
        return st;  // 20261031 ZJH 原因骨架已写好
    }
    const dl::DlManifest& m = m_session.manifest();  // 20261031 ZJH 当前交付包清单：类别名与输入尺寸等
    QVariantList lstNames, lstAreas;                 // 缺陷类名与面积（轴 class）
    QVector<abi::CheckItem> items;                   // 每个缺陷类一条「<类名>面积」
    QVector<abi::OverlayItem> ov = out.ovRegion;     // 检测框（矩形模式）+ 各类轮廓
    double dTotal = out.bOutside ? dNaN : 0.0;       // 缺陷总面积（框出图时 NaN = 没量）
    double dCount = out.bOutside ? dNaN : 0.0;       // 缺陷块数
    bool bOk = !out.bOutside;                        // 框出图 = 业务 NG
    const double dMinArea = std::max(1.0, m_params.minRegion());   // 至少 1 px²：空区域做连通域会留一个面积 0 的对象，不能数成一块
    try {  // 20261031 ZJH 取字典与区域运算可能抛 HALCON 异常
        HalconCpp::HObject hoSeg;   // 逐像素类别号（real 图，09-30 实测）
        if (!out.bOutside) HalconCpp::GetDictObject(&hoSeg, out.hvResult, "segmentation_image");  // 20261031 ZJH 框在图内才取类别图
        for (int i = 1; i < m.lstClassNames.size(); ++i) {   // 第 0 类是背景（姊妹项目约定），不计
            const QString strName = m.lstClassNames[i];      // 20261031 ZJH 这一类的名字（照包里写）
            double dArea = dNaN;         // 20261031 ZJH 这一类的面积，框出图时保持 NaN
            HalconCpp::HObject hoKept;   // 这一类留下来的连通块（原图坐标）
            // 20261031 ZJH 框在图内才量这一类
            if (!out.bOutside) {
                const double dId = static_cast<double>(m_session.classIdAt(i));          // 20261031 ZJH 清单第 i 类在模型里的类别号
                HalconCpp::HObject hoCls, hoConn;  // 20261031 ZJH 这一类的区域与分块结果
                HalconCpp::Threshold(hoSeg, &hoCls, dId - 0.5, dId + 0.5);   // 类别图是 real：按号 ± 0.5 取，不按等号比浮点
                HalconCpp::Connection(dl::regionToImage(hoCls, m, out.crop), &hoConn);   // 先回原图再分块：面积按原图像素算
                HalconCpp::SelectShape(hoConn, &hoKept, "area", "and", dMinArea, 1e30);  // 碎点不计
                HalconCpp::HTuple htArea, htRow, htCol;                      // 20261031 ZJH 各块面积与重心（重心不用）
                HalconCpp::AreaCenter(hoKept, &htArea, &htRow, &htCol);      // 20261031 ZJH 量留下的每一块
                dArea = 0.0;  // 20261031 ZJH 量过了，从 0 累加
                for (Hlong k = 0; k < htArea.Length(); ++k) dArea += htArea[k].D();  // 20261031 ZJH 各块面积相加
                dTotal += dArea;  // 20261031 ZJH 计入总面积
                dCount += static_cast<double>(htArea.Length());                      // 20261031 ZJH 计入总块数
            }
            const bool bClassOk = abi::CheckItem::inRange(dArea, -1e9, m_params.areaMax());   // NaN 恒不合格
            bOk = bOk && bClassOk;  // 20261031 ZJH 有一类不合格整件就不合格
            // 20261031 ZJH 框在图内时画这一类的轮廓：合格按 OK 配色，超限按 NG 配色
            if (!out.bOutside) dl::appendRegionOverlays(hoKept, bClassOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng, kMaxClassOverlays, &ov);
            abi::CheckItem it;   // 名字 = 包里的类名 + 「面积」：类名是数据，照原样（裁定 P7-f）
            it.strName = QStringLiteral("%1面积").arg(strName);  // 20261031 ZJH 检查项名「类名面积」
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("classAreas"));  // 20261031 ZJH 来源字段：本节点的 classAreas
            it.dValue = dArea; it.dMin = -1e9; it.dMax = m_params.areaMax(); it.bOk = bClassOk;  // 20261031 ZJH 下限不限，上限是缺陷面积上限
            it.strUnit = QStringLiteral("px2");                // 20261031 ZJH 单位平方像素
            if (out.bOutside) it.strNote = dl::outsideNote();  // 20261031 ZJH 框出图时说明没推理
            items.push_back(it);  // 20261031 ZJH 这一类的检查项入表
            lstNames << strName;  // 20261031 ZJH 类名入列表
            lstAreas << dArea;    // 20261031 ZJH 面积入列表（与类名同序）
        }
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH 取结果或区域运算出错
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交出 HALCON 的错误原文
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行出错
    }
    if (!out.bOutside) {   // 汇总写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;           // 20261031 ZJH 汇总文字叠加
        text.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字类
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 合格按 OK 配色，否则按 NG 配色
        text.pts = {out.ptAnchor};           // 20261031 ZJH 放在锚点处
        // 20261031 ZJH 写「缺陷几块、共多少平方像素」
        text.strText = QCoreApplication::translate("DlSegmentTool", "缺陷 %1 块，%2 px2").arg(dCount, 0, 'f', 0).arg(dTotal, 0, 'f', 0);
        ov.push_back(text);                  // 20261031 ZJH 追加到叠加
    }
    table.setScalar(ctx.strNode, QStringLiteral("classNames"), lstNames);  // 20261031 ZJH 写出缺陷类名列表
    table.setScalar(ctx.strNode, QStringLiteral("classAreas"), lstAreas);  // 20261031 ZJH 写出各类面积列表
    table.setScalar(ctx.strNode, QStringLiteral("defectArea"), {dTotal});  // 20261031 ZJH 写出缺陷总面积
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {dCount});  // 20261031 ZJH 写出缺陷块数
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 写出检查项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 写出叠加
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});      // 20261031 ZJH 写出判定
    return abi::ToolStatus::Ok;  // 20261031 ZJH 正常结束（NG 也返回 Ok）
}

}   // namespace quartz::tools
