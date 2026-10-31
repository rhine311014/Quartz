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

// 20261031 ZJH 声明本算子写进结果表的字段：耗时、图宽、通过、检查项、叠加
QVector<abi::FieldDesc> TemplateTool::outputFields() const {
    abi::FieldDesc elapsed;  // 20261031 ZJH 耗时字段
    elapsed.strName = QStringLiteral("elapsedUs");  // 20261031 ZJH 字段名
    elapsed.strDisplay = QStringLiteral("耗时");      // 20261031 ZJH 显示名
    elapsed.nType = QMetaType::LongLong;            // 20261031 ZJH 64 位整数
    elapsed.strUnit = QStringLiteral("us");         // 20261031 ZJH 单位：微秒
    abi::FieldDesc width;  // 20261031 ZJH 图宽字段
    width.strName = QStringLiteral("width");        // 20261031 ZJH 字段名
    width.strDisplay = QStringLiteral("图宽");        // 20261031 ZJH 显示名
    width.nType = QMetaType::LongLong;              // 20261031 ZJH 64 位整数
    width.strUnit = QStringLiteral("px");           // 20261031 ZJH 单位：像素
    abi::FieldDesc ok;  // 20261031 ZJH 通过字段（保留字段）
    ok.strName = QStringLiteral("ok");              // 20261031 ZJH 字段名
    ok.strDisplay = QStringLiteral("通过");           // 20261031 ZJH 显示名
    ok.nType = QMetaType::Bool;                     // 20261031 ZJH 布尔
    abi::FieldDesc items;  // 20261031 ZJH 检查项字段
    items.strName = QStringLiteral("items");        // 20261031 ZJH 字段名
    items.strDisplay = QStringLiteral("检查项");       // 20261031 ZJH 显示名
    items.nType = QMetaType::QVariantList;          // 20261031 ZJH 列表
    items.bMultiRow = true;                     // 20261031 ZJH 多值
    items.nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a（abi v3）：列表字段声明元素类型（检查项是结构）
    abi::FieldDesc overlay;                     // 20261031 ZJH 叠加字段
    overlay.strName = QStringLiteral("overlay");  // 20261031 ZJH 字段名
    overlay.strDisplay = QStringLiteral("叠加");    // 20261031 ZJH 显示名
    overlay.nType = QMetaType::QVariantList;      // 20261031 ZJH 列表
    overlay.bMultiRow = true;                     // 20261031 ZJH 多值
    overlay.nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a：叠加也是结构
    return {elapsed, width, ok, items, overlay};  // 20261031 ZJH 五个字段按显示顺序交回
}

// 20261031 ZJH 应用参数：交给参数类校验并读入
bool TemplateTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    return m_params.fromSet(params, pErr);  // 20261031 ZJH 校验通过才生效，失败原因写进错误
}

// 20261031 ZJH 跑一帧：清旧输出、模拟耗时与失败、报图宽、写检查项与叠加
abi::ToolStatus TemplateTool::run(abi::ToolContext& ctx) {
    const qint64 nStart = foundation::nowUs();  // 20261031 ZJH 开跑时刻（微秒），算耗时用
    // 20260903 ZJH S1 约定（设计 §2.1）：每轮先清本节点的 ok/items/overlay，失败路径下游看到的是「没有」而不是上一轮的旧值
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20260903 ZJH 模拟耗时分片睡：停止请求来了立刻退出，不让工位线程等满整段
    for (int nLeft = m_params.delayMs(); nLeft > 0; nLeft -= 10) {
        // 20260903 ZJH 协作停止返回 Aborted：引擎记「本轮被停止」，不是 NG（abi v2）
        if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }
        // 20260903 ZJH 节拍预算到了返回 Timeout（S1）：这是 S1 五个算子长循环的范例——过期就收手，别把工位拖过节拍
        if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }
        QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));  // 20261031 ZJH 每片最多睡 10 ms
    }
    // 20260914 ZJH M0-T2（U-07）：文案从裸的 "simulateFail" 改成中文。原来它只进日志，谁看日志谁就是开发者，
    // 参数名本身就是最好的说明；U-07 之后同一句话会直接出现在**操作员**眼前（节点卡 tooltip、检查项表的失败行、
    // 试跑提示行三处），一个英文驼峰词在现场是看不懂的。括号里保留参数名，开发者照样一眼知道是哪个开关
    if (m_params.simulateFail()) { ctx.strError = QCoreApplication::translate("TemplateTool", "模拟失败（simulateFail=true）"); return abi::ToolStatus::Failed; }
    // 20260903 ZJH 所有 HALCON 调用包在 try/catch 里转状态码（spec §2 原则 7）：有帧就报图宽，没帧不算错
    if (const abi::Frame* pFrame = ctx.frame()) {
        try {  // 20261031 ZJH 读图宽可能抛 HALCON 异常
            const qlonglong nWidth = static_cast<qlonglong>(pFrame->hoImage.Width());  // 20261031 ZJH 当前帧的图宽
            ctx.table().setScalar(ctx.strNode, QStringLiteral("width"), {nWidth});     // 20261031 ZJH 写进结果表
        } catch (HalconCpp::HException& e) {     // 20261031 ZJH 读图宽抛了异常
            ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
            return abi::ToolStatus::Failed;      // 20261031 ZJH 按执行失败报
        }
    }
    const qlonglong nElapsed = foundation::nowUs() - nStart;  // 20261031 ZJH 本轮耗时（微秒）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("elapsedUs"), {nElapsed});  // 20261031 ZJH 写进结果表
    // 20260903 ZJH 范例：一条检查项（不限值，恒通过）+ 一条文字图元；S1 的五个算子照这个形状写
    abi::CheckItem item;
    // 20261031 ZJH 检查项名「耗时」，来源指向本节点的耗时字段
    item.strName = QStringLiteral("耗时"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("elapsedUs"));
    // 20261031 ZJH 值与单位，上下限取缺省（不限），所以恒通过
    item.dValue = static_cast<double>(nElapsed); item.strUnit = QStringLiteral("us"); item.bOk = abi::CheckItem::inRange(item.dValue, item.dMin, item.dMax);
    abi::OverlayItem text;  // 20261031 ZJH 文字图元
    // 20261031 ZJH 在左上角 (10, 10) 写一行「Template」，信息色
    text.kind = abi::OverlayKind::Text; text.color = abi::OverlayColor::Info; text.pts = {QPointF(10, 10)}; text.strText = QStringLiteral("Template");
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));  // 20261031 ZJH 写入检查项
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList({text}));  // 20261031 ZJH 写入叠加
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});  // 20261031 ZJH 本轮通过
    return abi::ToolStatus::Ok;  // 20261031 ZJH 正常完成
}

}
