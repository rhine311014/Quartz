// 20260913 ZJH M4-P5 Task15：PLC 读算子实现
#include "PlcReadTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>

namespace quartz::tools {

QVector<abi::FieldDesc> PlcReadTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("values");
    f.strDisplay = QStringLiteral("读数");
    f.nType = QMetaType::Double;
    f.bMultiRow = true;   // 20260913 ZJH 一次可以读多个值，判定与清单要按多行处理
    return {f};
}

abi::ToolStatus PlcReadTool::run(abi::ToolContext& ctx) {
    // 20260913 ZJH 通信不可用是**运行期常态**（方案没配 comm 段、通道名写错），不是编程错误。
    // 一律转成 Failed 加 strError，绝不断言、绝不抛
    if (!ctx.pRun->pComm) {
        ctx.strError = QStringLiteral("本方案未配置通信（comm 段为空），无法使用 PLC 读节点");
        return abi::ToolStatus::Failed;
    }
    if (m_params.channel().isEmpty()) {
        ctx.strError = QStringLiteral("未指定通道名");
        return abi::ToolStatus::ConfigError;
    }

    const int nPerValue = plcWordsPerValue(m_params.format());
    const int nWords = m_params.count() * nPerValue;

    QVector<quint16> words;
    QString strErr;
    if (!ctx.pRun->pComm->readWords(m_params.channel(), m_params.address(), nWords, &words, &strErr)) {
        ctx.strError = strErr;
        return abi::ToolStatus::Failed;
    }
    if (words.size() != nWords) {
        // 20260913 ZJH 防御：通道层已经校验过点数，这里再挡一次。少一个字就少一个读数，
        // 而下游按固定行数取值时会静默拿到旧值
        ctx.strError = QStringLiteral("通道 %1 返回 %2 个字，期望 %3")
                           .arg(m_params.channel()).arg(words.size()).arg(nWords);
        return abi::ToolStatus::Failed;
    }

    QVariantList values;
    values.reserve(m_params.count());
    for (int i = 0; i < m_params.count(); ++i) {
        const double dRaw = plcDecodeValue(words, i * nPerValue, m_params.format(), m_params.order());
        values.append(dRaw / m_params.scale());   // scale 已在参数层保证为正有限值
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("values"), values);
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
