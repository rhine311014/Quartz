// 20260913 ZJH M4-P5 Task17：发送结果算子实现
#include "SendResultTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> SendResultTool::outputFields() const {
    abi::FieldDesc fText;
    fText.strName = QStringLiteral("text");
    fText.strDisplay = QStringLiteral("报文");
    fText.nType = QMetaType::QString;
    abi::FieldDesc fBytes;
    fBytes.strName = QStringLiteral("bytes");
    fBytes.strDisplay = QStringLiteral("字节数");
    fBytes.nType = QMetaType::Int;
    return {fText, fBytes};
}

abi::ToolStatus SendResultTool::run(abi::ToolContext& ctx) {
    if (!ctx.pRun->pComm) {
        ctx.strError = QCoreApplication::translate("SendResultTool", "本方案未配置通信（comm 段为空），无法使用发送结果节点");
        return abi::ToolStatus::Failed;
    }
    if (m_params.channel().isEmpty()) {
        ctx.strError = QCoreApplication::translate("SendResultTool", "未指定通道名");
        return abi::ToolStatus::ConfigError;
    }
    if (m_params.templateText().isEmpty()) {
        ctx.strError = QCoreApplication::translate("SendResultTool", "报文模板为空，没有内容可发");
        return abi::ToolStatus::ConfigError;
    }

    QString strPayload;
    QString strErr;
    if (!expandSendTemplate(m_params.templateText(), ctx, m_params.numberFormat(),
                            m_params.onMissing(), &strPayload, &strErr)) {
        ctx.strError = strErr;
        return abi::ToolStatus::Failed;
    }

    // 20260913 ZJH 报文按 UTF-8 出。多数现场是纯 ASCII，中文件号那类场景 UTF-8 也是最通用的选择；
    // 真遇到要 GBK 的对端，属于换一种编码的需求，那时给协议段加一个 encoding 键，不在算子里分叉
    const QByteArray payload = strPayload.toUtf8() + m_params.terminatorBytes();
    if (!ctx.pRun->pComm->sendBytes(m_params.channel(), payload, &strErr)) {
        ctx.strError = strErr;
        return abi::ToolStatus::Failed;
    }

    // 20260913 ZJH text 只记**载荷**，不含结束符与通道加的校验：它是给人看的，
    // 界面上显示一串看不见的控制符没有意义。真要看原始字节去通信监视窗
    ctx.table().setScalar(ctx.strNode, QStringLiteral("text"), {strPayload});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("bytes"), {payload.size()});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
