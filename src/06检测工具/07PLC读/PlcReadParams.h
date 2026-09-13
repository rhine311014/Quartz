#pragma once
// 20260913 ZJH M4-P5 Task15：PLC 读参数。
//
// 【位宽与字序】u16/s16 一个值占一个字；u32/s32/f32 一个值占两个字。
// highFirst = 高位字在低地址。字序弄反在真机上是**天文数字级**的错值，所以它是显式参数，不猜。
// f32 按 IEEE 754 **位模式重解释**，不是「整数转浮点」——后者会把 0x3FC00000 读成 10 亿多。
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVector>

namespace quartz::tools {

enum class PlcWordFormat { U16, S16, U32, S32, F32 };
enum class PlcWordOrder  { HighFirst, LowFirst };

// 20260913 ZJH 两个枚举的字符串↔值转换，读写两个算子共用同一套口径。
// 各写一份的话，「读出来是 s32、写回去按 u32」这种错会静默发生
PlcWordFormat plcFormatFromText(const QString& s);
PlcWordOrder  plcOrderFromText(const QString& s);
int           plcWordsPerValue(PlcWordFormat fmt);
// 20260913 ZJH 从字数组解一个值（nAt 是起始下标），与打包互为逆运算
double        plcDecodeValue(const QVector<quint16>& words, int nAt, PlcWordFormat fmt, PlcWordOrder order);
// 20260913 ZJH 把工程值打包成字，追加到 pOut 尾部。超出目标类型量程时返回 false
bool          plcEncodeValue(double dValue, PlcWordFormat fmt, PlcWordOrder order, QVector<quint16>* pOut);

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
