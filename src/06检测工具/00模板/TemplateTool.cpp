#include "TemplateTool.h"
#include "ToolHelpers.h"   // 20260929 ZJH halconErrorText（讲义精读 P3）
#include "CheckItem.h"
#include "Clock.h"
#include "Overlay.h"
#include <QMetaType>
#include <QThread>
#include <HalconCpp.h>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> TemplateTool::outputFields() const {
    abi::FieldDesc elapsed;
    elapsed.strName = QStringLiteral("elapsedUs");
    elapsed.strDisplay = QStringLiteral("耗时");
    elapsed.nType = QMetaType::LongLong;
    elapsed.strUnit = QStringLiteral("us");
    abi::FieldDesc width;
    width.strName = QStringLiteral("width");
    width.strDisplay = QStringLiteral("图宽");
    width.nType = QMetaType::LongLong;
    width.strUnit = QStringLiteral("px");
    abi::FieldDesc ok;
    ok.strName = QStringLiteral("ok");
    ok.strDisplay = QStringLiteral("通过");
    ok.nType = QMetaType::Bool;
    abi::FieldDesc items;
    items.strName = QStringLiteral("items");
    items.strDisplay = QStringLiteral("检查项");
    items.nType = QMetaType::QVariantList;
    items.bMultiRow = true;
    items.nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a（abi v3）：列表字段声明元素类型（检查项是结构）
    abi::FieldDesc overlay;
    overlay.strName = QStringLiteral("overlay");
    overlay.strDisplay = QStringLiteral("叠加");
    overlay.nType = QMetaType::QVariantList;
    overlay.bMultiRow = true;
    overlay.nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a：叠加也是结构
    return {elapsed, width, ok, items, overlay};
}

bool TemplateTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    return m_params.fromSet(params, pErr);
}

abi::ToolStatus TemplateTool::run(abi::ToolContext& ctx) {
    const qint64 nStart = foundation::nowUs();
    // 20260903 ZJH S1 约定（设计 §2.1）：每轮先清本节点的 ok/items/overlay，失败路径下游看到的是「没有」而不是上一轮的旧值
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    // 20260903 ZJH 模拟耗时分片睡：停止请求来了立刻退出，不让工位线程等满整段
    for (int nLeft = m_params.delayMs(); nLeft > 0; nLeft -= 10) {
        // 20260903 ZJH 协作停止返回 Aborted：引擎记「本轮被停止」，不是 NG（abi v2）
        if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }
        // 20260903 ZJH 节拍预算到了返回 Timeout（S1）：这是 S1 五个算子长循环的范例——过期就收手，别把工位拖过节拍
        if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }
        QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
    }
    // 20260914 ZJH M0-T2（U-07）：文案从裸的 "simulateFail" 改成中文。原来它只进日志，谁看日志谁就是开发者，
    // 参数名本身就是最好的说明；U-07 之后同一句话会直接出现在**操作员**眼前（节点卡 tooltip、检查项表的失败行、
    // 试跑提示行三处），一个英文驼峰词在现场是看不懂的。括号里保留参数名，开发者照样一眼知道是哪个开关
    if (m_params.simulateFail()) { ctx.strError = QCoreApplication::translate("TemplateTool", "模拟失败（simulateFail=true）"); return abi::ToolStatus::Failed; }
    // 20260903 ZJH 所有 HALCON 调用包在 try/catch 里转状态码（spec §2 原则 7）：有帧就报图宽，没帧不算错
    if (const abi::Frame* pFrame = ctx.frame()) {
        try {
            const qlonglong nWidth = static_cast<qlonglong>(pFrame->hoImage.Width());
            ctx.table().setScalar(ctx.strNode, QStringLiteral("width"), {nWidth});
        } catch (HalconCpp::HException& e) {
            ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
            return abi::ToolStatus::Failed;
        }
    }
    const qlonglong nElapsed = foundation::nowUs() - nStart;
    ctx.table().setScalar(ctx.strNode, QStringLiteral("elapsedUs"), {nElapsed});
    // 20260903 ZJH 范例：一条检查项（不限值，恒通过）+ 一条文字图元；S1 的五个算子照这个形状写
    abi::CheckItem item;
    item.strName = QStringLiteral("耗时"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("elapsedUs"));
    item.dValue = static_cast<double>(nElapsed); item.strUnit = QStringLiteral("us"); item.bOk = abi::CheckItem::inRange(item.dValue, item.dMin, item.dMax);
    abi::OverlayItem text;
    text.kind = abi::OverlayKind::Text; text.color = abi::OverlayColor::Info; text.pts = {QPointF(10, 10)}; text.strText = QStringLiteral("Template");
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList({text}));
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
}

}
