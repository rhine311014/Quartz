#include "DlClassifyTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260930 ZJH field / listField 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 报错与说明在产生处译（裁定 P6-e）
#include <QMetaType>
#include <limits>

namespace quartz::tools {

// 20261031 ZJH 本节点输出的字段：类别、类别号、置信度、设备，以及判定、检查项、叠加
QVector<abi::FieldDesc> DlClassifyTool::outputFields() const {
    // 20261031 ZJH 类别号声明成浮点：没判出时写 NaN
    return {field("className", "类别", QMetaType::QString), field("classId", "类别号", QMetaType::Double),
            field("confidence", "置信度", QMetaType::Double), field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧运行：经共用骨架推理，取置信度最高的类别，判类别与置信度两条检查项
abi::ToolStatus DlClassifyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("className"), {QString()});  // 20261031 ZJH 类别名清空
    table.setScalar(ctx.strNode, QStringLiteral("classId"), {dNaN});         // 20261031 ZJH 类别号置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dNaN});      // 20261031 ZJH 置信度置 NaN
    dl::DlRunOut out;  // 20261031 ZJH 骨架交回的推理结果、检测框叠加与文字锚点
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Classify, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    // 20261031 ZJH 骨架没跑成（没图、包不对、出错、被停、超时），原样返回它的状态
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画：看得出框在哪
        return st;  // 20261031 ZJH 原因骨架已写好
    }
    // 20260930 ZJH 合格类别：留空 = 包里的第一个类别（裁定 P7-f）；写了包里没有的名字 = 配置错误，点名包里有哪些
    const dl::DlManifest& m = m_session.manifest();
    QStringList lstOk = m_params.okClasses();  // 20261031 ZJH 参数里的合格类别
    if (lstOk.isEmpty()) lstOk << m.lstClassNames.value(0);  // 20261031 ZJH 留空就用包里的第一个类别
    // 20261031 ZJH 逐个核合格类别都在包的类别表里
    for (const QString& strName : lstOk) {
        // 20261031 ZJH 写了包里没有的名字
        if (!m.lstClassNames.contains(strName)) {
            // 20261031 ZJH 报这个名字不在包里，并列出包里有哪些
            ctx.strError = QCoreApplication::translate("DlClassifyTool", "合格类别「%1」不在这个包的类别里（包里有：%2）")
                               .arg(strName, m.lstClassNames.join(QCoreApplication::translate("DlClassifyTool", "、")));
            return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错误
        }
    }
    QString strClass;                          // 判出来的类别名（框出图时为空）
    double dClassId = dNaN, dConf = dNaN;      // 类别号、置信度（框出图时 NaN = 没量）
    // 20261031 ZJH 框在图内、真推理过，才从结果字典取结论
    if (!out.bOutside) {
        try {  // 20261031 ZJH 取字典值可能抛 HALCON 异常
            HalconCpp::HTuple htIds, htConf;   // 20261031 ZJH 类别号与置信度，按置信度从高到低
            HalconCpp::GetDictTuple(out.hvResult, "classification_class_ids", &htIds);  // 20261031 ZJH 取类别号序列
            HalconCpp::GetDictTuple(out.hvResult, "classification_confidences", &htConf);  // 20261031 ZJH 取对应的置信度序列
            if (htIds.Length() > 0) {   // 按置信度从高到低排：第一个就是结论
                const Hlong nId = htIds[0].L();  // 20261031 ZJH 置信度最高的类别号
                strClass = m_session.className(nId);  // 20261031 ZJH 号转成包里的类别名
                dClassId = static_cast<double>(nId);  // 20261031 ZJH 类别号转浮点写出
                dConf = htConf.Length() > 0 ? htConf[0].D() : dNaN;  // 20261031 ZJH 对应的置信度，没有就 NaN
            }
        } catch (const HalconCpp::HException& e) {                   // 20261031 ZJH 取结果出错
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交出 HALCON 的错误原文
            return abi::ToolStatus::Failed;  // 20261031 ZJH 运行出错
        }
    }
    const bool bClassOk = !strClass.isEmpty() && lstOk.contains(strClass);            // 类别在合格类别里
    const bool bConfOk = abi::CheckItem::inRange(dConf, m_params.confidenceMin(), 1e9);  // NaN 恒不合格
    const bool bOk = bClassOk && bConfOk;  // 20261031 ZJH 两条都过才合格
    table.setScalar(ctx.strNode, QStringLiteral("className"), {strClass});               // 20261031 ZJH 写出类别名
    table.setScalar(ctx.strNode, QStringLiteral("classId"), {dClassId});                 // 20261031 ZJH 写出类别号
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dConf});                 // 20261031 ZJH 写出置信度

    QVector<abi::CheckItem> items;  // 20261031 ZJH 本节点的检查项
    abi::CheckItem itClass;   // 「类别」：1 = 在合格类别里、0 = 不在（与读码的「内容比对」同一种 0/1 标记）
    itClass.strName = QStringLiteral("类别");  // 20261031 ZJH 检查项显示名
    itClass.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("className"));  // 20261031 ZJH 来源字段：本节点的 className
    itClass.dValue = out.bOutside ? dNaN : (bClassOk ? 1.0 : 0.0);  // 20261031 ZJH 框出图时 NaN，否则在合格类别里为 1、不在为 0
    itClass.dMin = 1.0; itClass.dMax = 1e9; itClass.bOk = bClassOk;  // 20261031 ZJH 下限 1、上不限
    // 20261031 ZJH 说明：框出图写没推理，否则写判成什么、合格的有哪些
    itClass.strNote = out.bOutside ? dl::outsideNote()
                                   : QCoreApplication::translate("DlClassifyTool", "判为「%1」（合格：%2）").arg(strClass, lstOk.join(QCoreApplication::translate("DlClassifyTool", "、")));
    items.push_back(itClass);  // 20261031 ZJH 类别项入表
    abi::CheckItem itConf;    // 「置信度」：模型对判出来的那一类的把握
    itConf.strName = QStringLiteral("置信度");  // 20261031 ZJH 检查项显示名
    itConf.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("confidence"));  // 20261031 ZJH 来源字段：本节点的 confidence
    // 20261031 ZJH 实测置信度对下限，上不限
    itConf.dValue = dConf; itConf.dMin = m_params.confidenceMin(); itConf.dMax = 1e9; itConf.bOk = bConfOk;
    items.push_back(itConf);                       // 20261031 ZJH 置信度项入表

    QVector<abi::OverlayItem> ov = out.ovRegion;   // 检测框（矩形模式）
    if (!strClass.isEmpty()) {                      // 结论写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;                      // 20261031 ZJH 结论文字叠加
        text.kind = abi::OverlayKind::Text;         // 20261031 ZJH 文字类
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;             // 20261031 ZJH 合格按 OK 配色，否则按 NG 配色
        text.pts = {out.ptAnchor};                  // 20261031 ZJH 放在锚点处
        text.strText = QStringLiteral("%1 %2").arg(strClass).arg(dConf, 0, 'f', 2);   // 类别名是包里的数据，照原样
        ov.push_back(text);  // 20261031 ZJH 追加到叠加
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 写出检查项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));     // 20261031 ZJH 写出叠加
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写出判定
    return abi::ToolStatus::Ok;  // 20261031 ZJH 正常结束（NG 也返回 Ok）
}

}   // namespace quartz::tools
