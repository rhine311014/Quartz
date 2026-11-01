// 20260913 ZJH M4-P5 Task16：PLC 写算子实现
#include "PlcWriteTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 声明本节点唯一的输出字段：这一帧写进 PLC 的字数
QVector<abi::FieldDesc> PlcWriteTool::outputFields() const {
    abi::FieldDesc f;  // 20261031 ZJH 输出字段的描述
    f.strName = QStringLiteral("wordCount");  // 20261031 ZJH 结果表里的键名
    f.strDisplay = QStringLiteral("写入字数");    // 20261031 ZJH 界面上显示的名字
    f.nType = QMetaType::Int;                 // 20261031 ZJH 值是整数：本帧写了几个寄存器字
    return {f};  // 20261031 ZJH 只有这一个字段
}

// 20261031 ZJH 每帧执行：按分配表逐行取值编码，全部成功后才一次写进 PLC
abi::ToolStatus PlcWriteTool::run(abi::ToolContext& ctx) {
    // 20261029 ZJH 审核 A5（06检测工具 README 检查清单第 12 条）：每轮开头先把声明的输出 wordCount 清成缺省（空列表）。
    // 单跑沿用上一轮的结果表，下面每条失败路径都提前返回——不清的话表里挂着上一轮的字数，下游读到的是一次没发生的写。
    // 清成空列表、不写 0：0 是「空表合法、写了零个字」的成功结果，失败时不该与它混在一起（与 PLC 读清 values 同一口径）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {});   // 20261029 ZJH 先清成空列表，成功路径再覆盖
    if (!ctx.pRun->pComm) {  // 20261031 ZJH 方案没配通信段，拿不到通信接口
        // 20261031 ZJH 文案点名缺的是方案的 comm 段
        ctx.strError = QCoreApplication::translate("PlcWriteTool", "本方案未配置通信（comm 段为空），无法使用 PLC 写节点");
        return abi::ToolStatus::Failed;  // 20261031 ZJH 按运行失败返回
    }
    if (m_params.channel().isEmpty()) {  // 20261031 ZJH 没填通道名，不知道往哪条通道写
        // 20261101 ZJH P2-4（用户 11-01 现场走查：试跑报「未指定通道名」、整站 NG，没说去哪里配）：说清在哪选、没有怎么建
        ctx.strError = QCoreApplication::translate("PlcWriteTool", "还没选 PLC 通道：在工具面板「通道」下拉里选，没有就选「新建 PLC 通道…」");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 参数没填全，算配置错误
    }

    QVector<PlcWriteRow> rows;                // 20261031 ZJH 解析出来的分配表各行
    QString strErr;  // 20261031 ZJH 解析或写入失败时的原因
    // 20261031 ZJH 分配表是手敲的 JSON 文本，每帧现解析，写错时点名出错的行或字符位置
    if (!PlcWriteParams::parseRows(m_params.rowsText(), &rows, &strErr)) {
        ctx.strError = strErr;                 // 20261031 ZJH 解析器给的原因原样上报
        return abi::ToolStatus::ConfigError;   // 20260913 ZJH 表本身写错了是配置问题，不是运行故障
    }
    if (rows.isEmpty()) {                      // 20261031 ZJH 表里一行都没有
        // 20260913 ZJH 空表合法：允许先放好节点、以后再填映射
        ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {0});
        return abi::ToolStatus::Ok;            // 20261031 ZJH 不写 PLC，按成功返回
    }

    // 20260913 ZJH **先把全部行打包成一个数组，全部成功之后才发一次 writeWords**。
    // 绝不逐行边算边写：中途某行失败时，前面几行已经落进 PLC，那是「写了一半」——
    // PLC 侧拿到的是新旧混合的一组数，比整条失败危险得多
    QVector<quint16> words;
    words.reserve(rows.size() * 2);  // 20261031 ZJH 按每行最多两个字预留
    // 20261031 ZJH 逐行取值、乘系数、编码追加进 words，任何一行出错都整表不写
    for (int i = 0; i < rows.size(); ++i) {
        const PlcWriteRow& row = rows[i];  // 20261031 ZJH 当前这一行的映射
        double dValue = 0.0;               // 20261031 ZJH 这一行要写的工程值，补零或跳过时就是 0
        // 20260927 ZJH ④ 条件跳过（Ruling ④-f）：字段所在节点这一件**不适用**（条件没放行，引擎写了 branch 标记）→ 这一行写 0，
        // 不走 onMissing——汇合之后写两支的结果时每件必有一支没走，按「缺字段整条失败」就是每件都不写，PLC 握手丢。
        // 只认 branch 标记：上游失败 / 停用照旧走 onMissing（缺省整条失败），真故障不会被一个 0 盖过去
        const qsizetype nDot = row.strKey.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
        // 20261031 ZJH 取「节点.字段」里的节点名，查这一件它是否被条件跳过
        const bool bBranchSkipped = nDot > 0 && abi::isBranchSkipped(ctx.table(), row.strKey.left(nDot));
        if (bBranchSkipped) {  // 20261031 ZJH 字段所属节点这一件没走
            dValue = 0.0;   // 中性值；PLC 端按判定位分辨 0 是真 0 还是这一支没测
        } else if (ctx.table().hasScalar(row.strKey)) {  // 20261031 ZJH 结果表里有这个字段
            const QVariantList vals = ctx.table().scalar(row.strKey);  // 20261031 ZJH 这个字段的全部值，单值字段就只有一个
            // 20260928 ZJH ⑤a：多值字段（一图多件的 rows / scores……）**不取第一个**——原先静默写第 1 个值，PLC 以为这就是这一件的数。
            // 整表不写（守「全部成功才发一次」的原子性），报配置错并点名本件几个值；一个值的列表照常写（单值即 N=1）
            if (vals.size() > 1) {
                // 20261031 ZJH 文案点名第几行、哪个字段、有几个值，并给出改法
                ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 这一件有 %3 个值，PLC 一行只写一个——改填单值字段（只是排第 1 的）；逐个写出暂不支持")
                                   .arg(i + 1).arg(row.strKey).arg(vals.size());
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 映射填了多值字段，是配置问题
            }
            if (!vals.isEmpty()) {                    // 20261031 ZJH 恰好一个值：取出来转成数
                bool bOk = false;                     // 20261031 ZJH 转数值是否成功
                dValue = vals.first().toDouble(&bOk);  // 20261031 ZJH 唯一那个值转成浮点
                if (!bOk) {  // 20261031 ZJH 不是数值（如字符串字段）
                    // 20261031 ZJH 点名第几行、哪个字段
                    ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 的值不是数值")
                                       .arg(i + 1).arg(row.strKey);
                    return abi::ToolStatus::Failed;  // 20261031 ZJH 整表不写
                }
            } else if (m_params.onMissing() == PlcOnMissing::Fail) {  // 20261031 ZJH 字段在但值为空，且策略是整条失败
                // 20261031 ZJH 点名第几行、哪个字段为空
                ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 为空").arg(i + 1).arg(row.strKey);
                return abi::ToolStatus::Failed;  // 20261031 ZJH 整表不写
            }
        } else if (m_params.onMissing() == PlcOnMissing::Fail) {  // 20261031 ZJH 结果表里没有这个字段，且策略是整条失败
            // 20260913 ZJH 缺省整条失败而不是补零：上游节点失败时结果表里没有该字段，
            // 补零会让 PLC 收到一个**看着正常的 0**，产线据此判良品
            ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：结果表里没有字段 %2（上游节点是否失败？）")
                               .arg(i + 1).arg(row.strKey);
            return abi::ToolStatus::Failed;  // 20261031 ZJH 整表不写
        }

        // 20261031 ZJH 工程值乘系数后按格式与字序编码，追加到 words 尾部，超量程返回假
        if (!plcEncodeValue(dValue * row.dScale, row.format, row.order, &words)) {
            // 20261031 ZJH 点名行号、字段、原值与乘数
            ctx.strError = QCoreApplication::translate("PlcWriteTool", "映射表第 %1 行：字段 %2 的值 %3 乘 %4 后超出目标格式量程")
                               .arg(i + 1).arg(row.strKey).arg(dValue).arg(row.dScale);
            return abi::ToolStatus::Failed;  // 20261031 ZJH 整表不写
        }
    }

    // 20261031 ZJH 全部行编码成功，才一次性写到通道的起始地址
    if (!ctx.pRun->pComm->writeWords(m_params.channel(), m_params.address(), words, &strErr)) {
        ctx.strError = strErr;  // 20261031 ZJH 通信层给的原因原样上报
        // 20261101 ZJH P2-4：写失败之后再问通道在不在方案里（写本身照旧先走：试跑的通信记录、产线的报错口径不变）——不在就换成说清去哪儿选、没有怎么建的话
        if (!ctx.pRun->pComm->hasChannel(m_params.channel())) {
            // 20261101 ZJH 点名通道，指到工具面板的下拉与「新建 PLC 通道…」
            ctx.strError = QCoreApplication::translate("PlcWriteTool", "通道「%1」不在方案里：在工具面板「通道」下拉里重选，没有就选「新建 PLC 通道…」").arg(m_params.channel());
        }
        return abi::ToolStatus::Failed;  // 20261031 ZJH 写失败算运行失败
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("wordCount"), {words.size()});  // 20261031 ZJH 写成功才发布写入字数
    return abi::ToolStatus::Ok;          // 20261031 ZJH 本帧写入完成
}

}   // namespace quartz::tools
