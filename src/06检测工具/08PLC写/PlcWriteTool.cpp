// 20260913 ZJH M4-P5 Task16：PLC 写算子实现
#include "PlcWriteTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>

namespace quartz::tools {

QVector<abi::FieldDesc> PlcWriteTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("wordCount");
    f.strDisplay = QStringLiteral("写入字数");
    f.nType = QMetaType::Int;
    return {f};
}

abi::ToolStatus PlcWriteTool::run(abi::ToolContext& ctx) {
    if (!ctx.pRun->pComm) {
        ctx.strError = QStringLiteral("本方案未配置通信（comm 段为空），无法使用 PLC 写节点");
        return abi::ToolStatus::Failed;
    }
    if (m_params.channel().isEmpty()) {
        ctx.strError = QStringLiteral("未指定通道名");
        return abi::ToolStatus::ConfigError;
    }

    QVector<PlcWriteRow> rows;
    QString strErr;
    if (!PlcWriteParams::parseRows(m_params.rowsText(), &rows, &strErr)) {
        ctx.strError = strErr;
        return abi::ToolStatus::ConfigError;   // 20260913 ZJH 表本身写错了是配置问题，不是运行故障
    }
    if (rows.isEmpty()) {
        // 20260913 ZJH 空表合法：允许先放好节点、以后再填映射
        ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {0});
        return abi::ToolStatus::Ok;
    }

    // 20260913 ZJH **先把全部行打包成一个数组，全部成功之后才发一次 writeWords**。
    // 绝不逐行边算边写：中途某行失败时，前面几行已经落进 PLC，那是「写了一半」——
    // PLC 侧拿到的是新旧混合的一组数，比整条失败危险得多
    QVector<quint16> words;
    words.reserve(rows.size() * 2);
    for (int i = 0; i < rows.size(); ++i) {
        const PlcWriteRow& row = rows[i];
        double dValue = 0.0;
        if (ctx.table().hasScalar(row.strKey)) {
            const QVariantList vals = ctx.table().scalar(row.strKey);
            if (!vals.isEmpty()) {
                bool bOk = false;
                dValue = vals.first().toDouble(&bOk);
                if (!bOk) {
                    ctx.strError = QStringLiteral("映射表第 %1 行：字段 %2 的值不是数值")
                                       .arg(i + 1).arg(row.strKey);
                    return abi::ToolStatus::Failed;
                }
            } else if (m_params.onMissing() == PlcOnMissing::Fail) {
                ctx.strError = QStringLiteral("映射表第 %1 行：字段 %2 为空").arg(i + 1).arg(row.strKey);
                return abi::ToolStatus::Failed;
            }
        } else if (m_params.onMissing() == PlcOnMissing::Fail) {
            // 20260913 ZJH 缺省整条失败而不是补零：上游节点失败时结果表里没有该字段，
            // 补零会让 PLC 收到一个**看着正常的 0**，产线据此判良品
            ctx.strError = QStringLiteral("映射表第 %1 行：结果表里没有字段 %2（上游节点是否失败？）")
                               .arg(i + 1).arg(row.strKey);
            return abi::ToolStatus::Failed;
        }

        if (!plcEncodeValue(dValue * row.dScale, row.format, row.order, &words)) {
            ctx.strError = QStringLiteral("映射表第 %1 行：字段 %2 的值 %3 乘 %4 后超出目标格式量程")
                               .arg(i + 1).arg(row.strKey).arg(dValue).arg(row.dScale);
            return abi::ToolStatus::Failed;
        }
    }

    if (!ctx.pRun->pComm->writeWords(m_params.channel(), m_params.address(), words, &strErr)) {
        ctx.strError = strErr;
        return abi::ToolStatus::Failed;
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {words.size()});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
