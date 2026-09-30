// 20260913 ZJH M4-P5 Task15：PLC 读算子实现
#include "PlcReadTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> PlcReadTool::outputFields() const {
    abi::FieldDesc f;
    f.strName = QStringLiteral("values");
    f.strDisplay = QStringLiteral("读数");
    // 20260928 ZJH ⑤a（abi v3）：原先声明成 nType=Double 又标多行，拾取器把它当数值交给判定、判定只取第 1 个——
    // 声明与实际不一致。改成真列表（元素 Double，轴 reading：一次读出的几个值同序）
    f.nType = QMetaType::QVariantList;
    f.bMultiRow = true;   // 20260913 ZJH 一次可以读多个值，判定与清单要按多行处理
    f.nElemType = QMetaType::Double;
    f.strAxis = QStringLiteral("reading");
    // 20260928 ZJH ⑤a：只读 1 个值是最常见的用法（读一个设定值去比），给它一个单值字段——列表不接单值输入之后，
    // 判定 / PLC 写要读的是这一个。与「标量 = 第 1 个」同一约定：读多个时它就是第 1 个读数
    abi::FieldDesc v;
    v.strName = QStringLiteral("value");
    v.strDisplay = QStringLiteral("第 1 个读数");
    v.nType = QMetaType::Double;
    return {f, v};
}

abi::ToolStatus PlcReadTool::run(abi::ToolContext& ctx) {
    // 20260928 ZJH ⑤a：每轮开头先清自己的输出（约定：单跑沿用上一轮的表时不许读到旧值）。清成空列表、不写 NaN——
    // PLC 写遇到 NaN 会报「超出目标格式量程」，把「上游 PLC 读失败」这个真因盖掉；空列表下游按缺值 / 为空处理
    ctx.table().setScalar(ctx.strNode, QStringLiteral("values"), {});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("value"), {});
    // 20260913 ZJH 通信不可用是**运行期常态**（方案没配 comm 段、通道名写错），不是编程错误。
    // 一律转成 Failed 加 strError，绝不断言、绝不抛
    if (!ctx.pRun->pComm) {
        ctx.strError = QCoreApplication::translate("PlcReadTool", "本方案未配置通信（comm 段为空），无法使用 PLC 读节点");
        return abi::ToolStatus::Failed;
    }
    if (m_params.channel().isEmpty()) {
        ctx.strError = QCoreApplication::translate("PlcReadTool", "未指定通道名");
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
        ctx.strError = QCoreApplication::translate("PlcReadTool", "通道 %1 返回 %2 个字，期望 %3")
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
    // 20260928 ZJH ⑤a：第 1 个读数单独出一份（count 范围 1..64，成功时 values 至少一个；仍先判空——
    // Debug 版 Qt 对空容器 first() 弹断言模态框，测试进程会静默挂住）
    if (!values.isEmpty()) ctx.table().setScalar(ctx.strNode, QStringLiteral("value"), {values.first()});
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
