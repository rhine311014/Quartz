// 20260913 ZJH M4-P5 Task15：PLC 读算子实现
#include "PlcReadTool.h"
#include "ICommAccess.h"
#include "RunContext.h"
#include <QMetaType>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 声明输出字段：全部读数的列表 values，加第 1 个读数的单值 value
QVector<abi::FieldDesc> PlcReadTool::outputFields() const {
    abi::FieldDesc f;  // 20261031 ZJH 读数列表的描述
    f.strName = QStringLiteral("values");  // 20261031 ZJH 字段名
    f.strDisplay = QStringLiteral("读数");   // 20261031 ZJH 显示名
    // 20260928 ZJH ⑤a（abi v3）：原先声明成 nType=Double 又标多行，拾取器把它当数值交给判定、判定只取第 1 个——
    // 声明与实际不一致。改成真列表（元素 Double，轴 reading：一次读出的几个值同序）
    f.nType = QMetaType::QVariantList;
    f.bMultiRow = true;   // 20260913 ZJH 一次可以读多个值，判定与清单要按多行处理
    f.nElemType = QMetaType::Double;  // 20261031 ZJH 列表元素是浮点数
    f.strAxis = QStringLiteral("reading");  // 20261031 ZJH 轴名：同一次读出的几个值同序
    // 20260928 ZJH ⑤a：只读 1 个值是最常见的用法（读一个设定值去比），给它一个单值字段——列表不接单值输入之后，
    // 判定 / PLC 写要读的是这一个。与「标量 = 第 1 个」同一约定：读多个时它就是第 1 个读数
    abi::FieldDesc v;
    v.strName = QStringLiteral("value");  // 20261031 ZJH 字段名
    v.strDisplay = QStringLiteral("第 1 个读数");  // 20261031 ZJH 显示名
    v.nType = QMetaType::Double;               // 20261031 ZJH 浮点单值
    return {f, v};                        // 20261031 ZJH 交出两个字段
}

// 20261031 ZJH 跑一帧 PLC 读：通信不可用记 Failed，没填通道记 ConfigError，读到的字按格式解码、除以缩放后写进结果表
abi::ToolStatus PlcReadTool::run(abi::ToolContext& ctx) {
    // 20260928 ZJH ⑤a：每轮开头先清自己的输出（约定：单跑沿用上一轮的表时不许读到旧值）。清成空列表、不写 NaN——
    // PLC 写遇到 NaN 会报「超出目标格式量程」，把「上游 PLC 读失败」这个真因盖掉；空列表下游按缺值 / 为空处理
    ctx.table().setScalar(ctx.strNode, QStringLiteral("values"), {});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("value"), {});  // 20261031 ZJH 单值读数清空
    // 20260913 ZJH 通信不可用是**运行期常态**（方案没配 comm 段、通道名写错），不是编程错误。
    // 一律转成 Failed 加 strError，绝不断言、绝不抛
    if (!ctx.pRun->pComm) {
        // 20261031 ZJH 报错写明方案没配通信
        ctx.strError = QCoreApplication::translate("PlcReadTool", "本方案未配置通信（comm 段为空），无法使用 PLC 读节点");
        return abi::ToolStatus::Failed;  // 20261031 ZJH 通信不可用按运行失败报，不按配置错
    }
    // 20261031 ZJH 没填通道名：配置错
    if (m_params.channel().isEmpty()) {
        // 20261101 ZJH P2-4（用户 11-01 现场走查：报「未指定通道名」没说去哪里配）：说清在哪选、没有怎么建
        ctx.strError = QCoreApplication::translate("PlcReadTool", "还没选 PLC 通道：在工具面板「通道」下拉里选，没有就选「新建 PLC 通道…」");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错
    }

    const int nPerValue = plcWordsPerValue(m_params.format());  // 20261031 ZJH 一个值占几个字
    const int nWords = m_params.count() * nPerValue;            // 20261031 ZJH 总共要读几个字

    QVector<quint16> words;  // 20261031 ZJH 读回来的寄存器字
    QString strErr;          // 20261031 ZJH 读失败时通道写回的原因
    // 20261031 ZJH 从通道的起始地址读 nWords 个字，失败就把通道的原因原样报出
    if (!ctx.pRun->pComm->readWords(m_params.channel(), m_params.address(), nWords, &words, &strErr)) {
        ctx.strError = strErr;  // 20261031 ZJH 原因原样交出
        // 20261101 ZJH P2-4：读失败之后再问通道在不在方案里（读本身照旧先走：试跑的通信记录不变）——不在就换成说清去哪儿选、没有怎么建的话
        if (!ctx.pRun->pComm->hasChannel(m_params.channel())) {
            // 20261101 ZJH 点名通道，指到工具面板的下拉与「新建 PLC 通道…」
            ctx.strError = QCoreApplication::translate("PlcReadTool", "通道「%1」不在方案里：在工具面板「通道」下拉里重选，没有就选「新建 PLC 通道…」").arg(m_params.channel());
        }
        return abi::ToolStatus::Failed;  // 20261031 ZJH 设备侧失败
    }
    // 20261031 ZJH 返回的字数与期望不符（防御）
    if (words.size() != nWords) {
        // 20260913 ZJH 防御：通道层已经校验过点数，这里再挡一次。少一个字就少一个读数，
        // 而下游按固定行数取值时会静默拿到旧值
        ctx.strError = QCoreApplication::translate("PlcReadTool", "通道 %1 返回 %2 个字，期望 %3")
                           .arg(m_params.channel()).arg(words.size()).arg(nWords);
        return abi::ToolStatus::Failed;  // 20261031 ZJH 设备侧失败
    }

    QVariantList values;                 // 20261031 ZJH 解出来的读数
    values.reserve(m_params.count());    // 20261031 ZJH 按读取个数预留，免得边加边扩容
    // 20261031 ZJH 逐个值：从它的起始字下标解码
    for (int i = 0; i < m_params.count(); ++i) {
        // 20261031 ZJH 按格式与字序把第 i 个值解出来（缩放前的原始数）
        const double dRaw = plcDecodeValue(words, i * nPerValue, m_params.format(), m_params.order());
        values.append(dRaw / m_params.scale());   // scale 已在参数层保证为正有限值
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("values"), values);  // 20261031 ZJH 全部读数写进结果表
    // 20260928 ZJH ⑤a：第 1 个读数单独出一份（count 范围 1..64，成功时 values 至少一个；仍先判空——
    // Debug 版 Qt 对空容器 first() 弹断言模态框，测试进程会静默挂住）
    if (!values.isEmpty()) ctx.table().setScalar(ctx.strNode, QStringLiteral("value"), {values.first()});
    return abi::ToolStatus::Ok;  // 20261031 ZJH 读成功
}

}   // namespace quartz::tools
