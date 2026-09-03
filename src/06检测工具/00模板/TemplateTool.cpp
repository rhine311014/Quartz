#include "TemplateTool.h"
#include "Clock.h"
#include <QMetaType>
#include <QThread>
#include <HalconCpp.h>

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
    return {elapsed, width};
}

bool TemplateTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    return m_params.fromSet(params, pErr);
}

abi::ToolStatus TemplateTool::run(abi::ToolContext& ctx) {
    const qint64 nStart = foundation::nowUs();
    // 20260903 ZJH 模拟耗时分片睡：停止请求来了立刻退出，不让工位线程等满整段
    for (int nLeft = m_params.delayMs(); nLeft > 0; nLeft -= 10) {
        // 20260903 ZJH 协作停止返回 Aborted：引擎记「本轮被停止」，不是 NG（abi v2）
        if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }
        // 20260903 ZJH 节拍预算到了返回 Timeout（S1）：这是 S1 五个算子长循环的范例——过期就收手，别把工位拖过节拍
        if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }
        QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
    }
    if (m_params.simulateFail()) { ctx.strError = QStringLiteral("simulateFail"); return abi::ToolStatus::Failed; }
    // 20260903 ZJH 所有 HALCON 调用包在 try/catch 里转状态码（spec §2 原则 7）：有帧就报图宽，没帧不算错
    if (const abi::Frame* pFrame = ctx.frame()) {
        try {
            const qlonglong nWidth = static_cast<qlonglong>(pFrame->hoImage.Width());
            ctx.table().setScalar(ctx.strNode, QStringLiteral("width"), {nWidth});
        } catch (HalconCpp::HException& e) {
            ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
            return abi::ToolStatus::Failed;
        }
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("elapsedUs"), {static_cast<qlonglong>(foundation::nowUs() - nStart)});
    return abi::ToolStatus::Ok;
}

}
