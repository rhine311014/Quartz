#pragma once
// 20260913 ZJH M4-P5 Task16：PLC 写参数。这里的 rows 就是**输出分配表**（基恩士 K10）——
// 一张表把结果字段映射到 PLC 地址，不写代码。
//
// 【一处对总体计划的偏离，理由写在设计文档 §8.4】计划原文是「方案级 OutputMap」，
// 本实现把映射行放在**节点参数**上。三条理由：只有一处真相（方案级表加节点参数是两份配置，
// 迟早对不上）；多工位天然分表；界面照样能遍历全部 PLC 写节点聚合出那张总表。
//
// 行的形状（JSON 数组文本）：
//   [{"key":"找圆1.diameter","format":"s32","wordOrder":"highFirst","scale":100}, ...]
// 按行顺序依次占用寄存器。u16/s16 占一个字，u32/s32/f32 占两个。
// scale 是**乘数**（与读算子的除数相反）：工程值乘 scale 再取整成寄存器值。
// 20260913 ZJH 复用格式/字序枚举与编解码，两个算子必须同一套口径
// 20260929 ZJH 规范审查 P2-a：改包含 06检测工具/00公共 的公共头，不再伸手去拿「PLC 读」目录里的参数类（插件之间不互相依赖）
#include "PlcWordCodec.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::tools {

struct PlcWriteRow {
    QString       strKey;                                  // 结果表键：「节点.字段」
    PlcWordFormat format = PlcWordFormat::U16;
    PlcWordOrder  order = PlcWordOrder::HighFirst;
    double        dScale = 1.0;                            // 乘数
};

enum class PlcOnMissing { Fail, Zero };

class PlcWriteParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    const QString&              channel() const { return m_strChannel; }
    int                         address() const { return m_nAddress; }
    const QString&              rowsText() const { return m_strRows; }
    PlcOnMissing                onMissing() const { return m_onMissing; }

    // 20260913 ZJH 解析 rows 文本。**解析与运行分开**：解析失败要在算子里转成 Failed 并给出
    // 行号与原因，而不是在 applyParams 里默默吞掉——参数是文本，用户随时可能敲错
    static bool parseRows(const QString& strJson, QVector<PlcWriteRow>* pOut, QString* pErr);

private:
    QString      m_strChannel;
    int          m_nAddress = 0;
    QString      m_strRows = QStringLiteral("[]");
    PlcOnMissing m_onMissing = PlcOnMissing::Fail;
};

}   // namespace quartz::tools
