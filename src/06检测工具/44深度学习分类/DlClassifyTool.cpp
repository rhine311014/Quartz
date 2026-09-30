#include "DlClassifyTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260930 ZJH field / listField 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 报错与说明在产生处译（裁定 P6-e）
#include <QMetaType>
#include <limits>

namespace quartz::tools {

QVector<abi::FieldDesc> DlClassifyTool::outputFields() const {
    return {field("className", "类别", QMetaType::QString), field("classId", "类别号", QMetaType::Double),
            field("confidence", "置信度", QMetaType::Double), field("device", "推理设备", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus DlClassifyTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260930 ZJH 每轮先清：失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("className"), {QString()});
    table.setScalar(ctx.strNode, QStringLiteral("classId"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dNaN});
    dl::DlRunOut out;
    // 矩形模式下框跟着 ctx.hoBase 摆正后裁（跟随基准登记：region = rect，NodeRefs.cpp）
    const abi::ToolStatus st = dl::dlRun(ctx, m_params.common(), ctx.hoBase, dl::DlKind::Classify, m_session, &out);
    table.setScalar(ctx.strNode, QStringLiteral("device"), {m_session.deviceText()});   // 实际用的设备（没载成为空）
    if (st != abi::ToolStatus::Ok) {
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(out.ovRegion));   // 框照画：看得出框在哪
        return st;
    }
    // 20260930 ZJH 合格类别：留空 = 包里的第一个类别（裁定 P7-f）；写了包里没有的名字 = 配置错误，点名包里有哪些
    const dl::DlManifest& m = m_session.manifest();
    QStringList lstOk = m_params.okClasses();
    if (lstOk.isEmpty()) lstOk << m.lstClassNames.value(0);
    for (const QString& strName : lstOk) {
        if (!m.lstClassNames.contains(strName)) {
            ctx.strError = QCoreApplication::translate("DlClassifyTool", "合格类别「%1」不在这个包的类别里（包里有：%2）")
                               .arg(strName, m.lstClassNames.join(QCoreApplication::translate("DlClassifyTool", "、")));
            return abi::ToolStatus::ConfigError;
        }
    }
    QString strClass;                          // 判出来的类别名（框出图时为空）
    double dClassId = dNaN, dConf = dNaN;      // 类别号、置信度（框出图时 NaN = 没量）
    if (!out.bOutside) {
        try {
            HalconCpp::HTuple htIds, htConf;
            HalconCpp::GetDictTuple(out.hvResult, "classification_class_ids", &htIds);
            HalconCpp::GetDictTuple(out.hvResult, "classification_confidences", &htConf);
            if (htIds.Length() > 0) {   // 按置信度从高到低排：第一个就是结论
                const Hlong nId = htIds[0].L();
                strClass = m_session.className(nId);
                dClassId = static_cast<double>(nId);
                dConf = htConf.Length() > 0 ? htConf[0].D() : dNaN;
            }
        } catch (const HalconCpp::HException& e) {
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
            return abi::ToolStatus::Failed;
        }
    }
    const bool bClassOk = !strClass.isEmpty() && lstOk.contains(strClass);            // 类别在合格类别里
    const bool bConfOk = abi::CheckItem::inRange(dConf, m_params.confidenceMin(), 1e9);  // NaN 恒不合格
    const bool bOk = bClassOk && bConfOk;
    table.setScalar(ctx.strNode, QStringLiteral("className"), {strClass});
    table.setScalar(ctx.strNode, QStringLiteral("classId"), {dClassId});
    table.setScalar(ctx.strNode, QStringLiteral("confidence"), {dConf});

    QVector<abi::CheckItem> items;
    abi::CheckItem itClass;   // 「类别」：1 = 在合格类别里、0 = 不在（与读码的「内容比对」同一种 0/1 标记）
    itClass.strName = QStringLiteral("类别");
    itClass.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("className"));
    itClass.dValue = out.bOutside ? dNaN : (bClassOk ? 1.0 : 0.0);
    itClass.dMin = 1.0; itClass.dMax = 1e9; itClass.bOk = bClassOk;
    itClass.strNote = out.bOutside ? dl::outsideNote()
                                   : QCoreApplication::translate("DlClassifyTool", "判为「%1」（合格：%2）").arg(strClass, lstOk.join(QCoreApplication::translate("DlClassifyTool", "、")));
    items.push_back(itClass);
    abi::CheckItem itConf;    // 「置信度」：模型对判出来的那一类的把握
    itConf.strName = QStringLiteral("置信度");
    itConf.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("confidence"));
    itConf.dValue = dConf; itConf.dMin = m_params.confidenceMin(); itConf.dMax = 1e9; itConf.bOk = bConfOk;
    items.push_back(itConf);

    QVector<abi::OverlayItem> ov = out.ovRegion;   // 检测框（矩形模式）
    if (!strClass.isEmpty()) {                      // 结论写在框的第一个角（全图时在左上角）
        abi::OverlayItem text;
        text.kind = abi::OverlayKind::Text;
        text.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        text.pts = {out.ptAnchor};
        text.strText = QStringLiteral("%1 %2").arg(strClass).arg(dConf, 0, 'f', 2);   // 类别名是包里的数据，照原样
        ov.push_back(text);
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
