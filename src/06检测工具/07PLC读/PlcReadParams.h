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

// 20261031 ZJH PLC 读的参数：通道、起始地址、读几个值，以及怎么把寄存器字解成数
class PlcReadParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表：属性表的行、量程与缺省，全进程一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 取值写进成员（宿主已按规格校验过），恒返回真
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数按键名写进 JSON，存配方用
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 直接读回，缺键取缺省

    const QString& channel() const { return m_strChannel; }  // 20261031 ZJH 方案 comm 段里的通道名
    int            address() const { return m_nAddress; }    // 20261031 ZJH 起始寄存器地址
    int            count() const { return m_nCount; }        // 20261031 ZJH 读几个值（不是几个字）
    PlcWordFormat  format() const { return m_format; }       // 20261031 ZJH 一个值的存放格式
    PlcWordOrder   order() const { return m_order; }         // 20261031 ZJH 32 位值的两个字谁在前
    double         scale() const { return m_dScale; }        // 20261031 ZJH 读到的数除以它得工程值

private:
    QString       m_strChannel;  // 20261031 ZJH 通道名，缺省空（必须填）
    int           m_nAddress = 0;  // 20261031 ZJH 起始地址，缺省 0
    int           m_nCount = 1;    // 20261031 ZJH 读取个数，缺省 1
    PlcWordFormat m_format = PlcWordFormat::U16;  // 20261031 ZJH 缺省无符号 16 位
    PlcWordOrder  m_order = PlcWordOrder::HighFirst;  // 20261031 ZJH 缺省高位字在前
    double        m_dScale = 1.0;                     // 20261031 ZJH 缺省不缩放
};

}   // namespace quartz::tools
