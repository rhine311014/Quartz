#pragma once
// 20260913 ZJH M4-P5 Task15：PLC 读参数。
//
// 【位宽与字序】u16/s16 一个值占一个字；u32/s32/f32 一个值占两个字。
// highFirst = 高位字在低地址。字序弄反在真机上是**天文数字级**的错值，所以它是显式参数，不猜。
// f32 按 IEEE 754 **位模式重解释**，不是「整数转浮点」——后者会把 0x3FC00000 读成 10 亿多。
// 20260929 ZJH 规范审查 P2-a：格式 / 字序两个枚举与编解码五个函数挪到 06检测工具/00公共/PlcWordCodec.h——
// 「PLC 写」原来为了复用它们直接编译本目录的源文件（插件之间互相依赖），现在两个算子都只依赖公共头
#include "ParamSet.h"
#include "ParamSpec.h"
#include "PlcWordCodec.h"   // 20260929 ZJH 规范审查 P2-a：PlcWordFormat / PlcWordOrder 与编解码函数
#include <QJsonObject>
#include <QVector>

namespace quartz::tools {

class PlcReadParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    const QString& channel() const { return m_strChannel; }
    int            address() const { return m_nAddress; }
    int            count() const { return m_nCount; }
    PlcWordFormat  format() const { return m_format; }
    PlcWordOrder   order() const { return m_order; }
    double         scale() const { return m_dScale; }

private:
    QString       m_strChannel;
    int           m_nAddress = 0;
    int           m_nCount = 1;
    PlcWordFormat m_format = PlcWordFormat::U16;
    PlcWordOrder  m_order = PlcWordOrder::HighFirst;
    double        m_dScale = 1.0;
};

}   // namespace quartz::tools
