// 20260913 ZJH M4-P5 Task17：发送结果算子实现
#include "SendResultTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 声明本节点的输出字段：报文文本与发出的字节数
QVector<abi::FieldDesc> SendResultTool::outputFields() const {
    abi::FieldDesc fText;  // 20261031 ZJH 报文字段
    fText.strName = QStringLiteral("text");  // 20261031 ZJH 字段名：下游按「节点名.text」引用
    fText.strDisplay = QStringLiteral("报文");  // 20261031 ZJH 界面上显示的字段名
    fText.nType = QMetaType::QString;         // 20261031 ZJH 文本类型
    abi::FieldDesc fBytes;                    // 20261031 ZJH 字节数字段
    fBytes.strName = QStringLiteral("bytes");  // 20261031 ZJH 字段名：下游按「节点名.bytes」引用
    fBytes.strDisplay = QStringLiteral("字节数");  // 20261031 ZJH 界面上显示的字段名
    fBytes.nType = QMetaType::Int;              // 20261031 ZJH 整数类型
    return {fText, fBytes};                     // 20261031 ZJH 交回两个字段
}

// 20261031 ZJH 跑一帧：先查通信与参数，再展开模板、加结束符经通道发出，最后写回报文与字节数
abi::ToolStatus SendResultTool::run(abi::ToolContext& ctx) {
    // 20261031 ZJH 方案没配通信：发不了
    if (!ctx.pRun->pComm) {
        // 20261031 ZJH 原因照写
        ctx.strError = QCoreApplication::translate("SendResultTool", "本方案未配置通信（comm 段为空），无法使用发送结果节点");
        return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
    }
    // 20261031 ZJH 没填通道名：配置错
    if (m_params.channel().isEmpty()) {
        // 20261101 ZJH P2 追加（主控 11-01）：与 PLC 写同一口径说人话——在哪选；界面还不能新建文本 / ASCII 通道，说去方案文件的通信配置里加
        ctx.strError = QCoreApplication::translate("SendResultTool", "还没选通道：在工具面板「通道」下拉里选能发报文的通道（文本 / ASCII），没有就要在方案文件的通信配置里加");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 按配置错返回
    }
    // 20261031 ZJH 模板为空：配置错
    if (m_params.templateText().isEmpty()) {
        ctx.strError = QCoreApplication::translate("SendResultTool", "报文模板为空，没有内容可发");  // 20261031 ZJH 原因照写
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 按配置错返回
    }

    QString strPayload;                       // 20261031 ZJH 展开后的载荷
    QString strErr;  // 20261031 ZJH 展开或发送失败的原因
    // 20261031 ZJH 展开模板，失败（缺字段、多值）按失败返回
    if (!expandSendTemplate(m_params.templateText(), ctx, m_params.numberFormat(),
                            m_params.onMissing(), &strPayload, &strErr)) {
        ctx.strError = strErr;  // 20261031 ZJH 原因照写
        return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
    }

    // 20260913 ZJH 报文按 UTF-8 出。多数现场是纯 ASCII，中文件号那类场景 UTF-8 也是最通用的选择；
    // 真遇到要 GBK 的对端，属于换一种编码的需求，那时给协议段加一个 encoding 键，不在算子里分叉
    const QByteArray payload = strPayload.toUtf8() + m_params.terminatorBytes();
    // 20261031 ZJH 经通道发出，发不出按失败返回
    if (!ctx.pRun->pComm->sendBytes(m_params.channel(), payload, &strErr)) {
        ctx.strError = strErr;  // 20261031 ZJH 原因照写
        // 20261101 ZJH P2 追加：发失败之后再问通道在不在方案里（发本身照旧先走：试跑的通信记录不变）——不在就换成说清去哪儿选、去哪儿加的话
        if (!ctx.pRun->pComm->hasChannel(m_params.channel())) {
            // 20261101 ZJH 点名通道，指到工具面板的下拉与方案文件的通信配置
            ctx.strError = QCoreApplication::translate("SendResultTool", "通道「%1」不在方案里：在工具面板「通道」下拉里重选，没有就要在方案文件的通信配置里加").arg(m_params.channel());
        }
        return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
    }

    // 20260913 ZJH text 只记**载荷**，不含结束符与通道加的校验：它是给人看的，
    // 界面上显示一串看不见的控制符没有意义。真要看原始字节去通信监视窗
    ctx.table().setScalar(ctx.strNode, QStringLiteral("text"), {strPayload});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("bytes"), {payload.size()});  // 20261031 ZJH 写回发出的字节数（含结束符）
    return abi::ToolStatus::Ok;  // 20261031 ZJH 发送成功
}

}   // namespace quartz::tools
