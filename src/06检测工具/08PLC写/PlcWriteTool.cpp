// 20260913 ZJH M4-P5 Task16：PLC 写算子实现
#include "PlcWriteTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> PlcWriteTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("wordCount");
    f.strDisplay = QStringLiteral("写入字数");
    f.nType = QMetaType::Int;
    return {f};
}

abi::ToolStatus PlcWriteTool::run(abi::ToolContext& ctx) {
    // 20261029 ZJH 审核 A5（06检测工具 README 检查清单第 12 条）：每轮开头先把声明的输出 wordCount 清成缺省（空列表）。
    // 单跑沿用上一轮的结果表，下面每条失败路径都提前返回——不清的话表里挂着上一轮的字数，下游读到的是一次没发生的写。
    // 清成空列表、不写 0：0 是「空表合法、写了零个字」的成功结果，失败时不该与它混在一起（与 PLC 读清 values 同一口径）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {});   // 20261029 ZJH 先清成空列表，成功路径再覆盖
    if (!ctx.pRun->pComm) {
        ctx.strError = QCoreApplication::translate("PlcWriteTool", "本方案未配置通信（comm 段为空），无法使用 PLC 写节点");
        return abi::ToolStatus::Failed;
    }
    if (m_params.channel().isEmpty()) {
        ctx.strError = QCoreApplication::translate("PlcWriteTool", "未指定通道名");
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
        // 20260927 ZJH ④ 条件跳过（Ruling ④-f）：字段所在节点这一件**不适用**（条件没放行，引擎写了 branch 标记）→ 这一行写 0，
        // 不走 onMissing——汇合之后写两支的结果时每件必有一支没走，按「缺字段整条失败」就是每件都不写，PLC 握手丢。
        // 只认 branch 标记：上游失败 / 停用照旧走 onMissing（缺省整条失败），真故障不会被一个 0 盖过去
        const qsizetype nDot = row.strKey.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
        const bool bBranchSkipped = nDot > 0 && abi::isBranchSkipped(ctx.table(), row.strKey.left(nDot));
        if (bBranchSkipped) {
            dValue = 0.0;   // 中性值；PLC 端按判定位分辨 0 是真 0 还是这一支没测
        } else if (ctx.table().hasScalar(row.strKey)) {
            const QVariantList vals = ctx.table().scalar(row.strKey);
            // 20260928 ZJH ⑤a：多值字段（一图多件的 rows / scores……）**不取第一个**——原先静默写第 1 个值，PLC 以为这就是这一件的数。
            // 整表不写（守「全部成功才发一次」的原子性），报配置错并点名本件几个值；一个值的列表照常写（单值即 N=1）
            if (vals.size() > 1) {
                ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 这一件有 %3 个值，PLC 一行只写一个——改填单值字段（只是排第 1 的）；逐个写出暂不支持")
                                   .arg(i + 1).arg(row.strKey).arg(vals.size());
                return abi::ToolStatus::ConfigError;
            }
            if (!vals.isEmpty()) {
                bool bOk = false;
                dValue = vals.first().toDouble(&bOk);
                if (!bOk) {
                    ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 的值不是数值")
                                       .arg(i + 1).arg(row.strKey);
                    return abi::ToolStatus::Failed;
                }
            } else if (m_params.onMissing() == PlcOnMissing::Fail) {
                ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 为空").arg(i + 1).arg(row.strKey);
                return abi::ToolStatus::Failed;
            }
        } else if (m_params.onMissing() == PlcOnMissing::Fail) {
            // 20260913 ZJH 缺省整条失败而不是补零：上游节点失败时结果表里没有该字段，
            // 补零会让 PLC 收到一个**看着正常的 0**，产线据此判良品
            ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：结果表里没有字段 %2（上游节点是否失败？）")
                               .arg(i + 1).arg(row.strKey);
            return abi::ToolStatus::Failed;
        }

        if (!plcEncodeValue(dValue * row.dScale, row.format, row.order, &words)) {
            ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 的值 %3 乘 %4 后超出目标格式量程")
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
