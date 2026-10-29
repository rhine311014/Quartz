#pragma once
// 20260929 ZJH 规范审查 P2-a：PLC 字格式编解码，「PLC 读」「PLC 写」两个算子共用。
// 原在 07PLC读/PlcReadParams.h/.cpp 里，08PLC写 为了复用它直接把 07 的源文件编进自己——插件之间互相依赖
//（src/tests/TestSourceRules.cpp 曾把它记为分层例外）。挪到 06/00公共，与 ToolHelpers.h 同样的定位：
// header-only、全部 inline，每个算子 DLL 各自内联一份，不进任何导出表、不改 ABI；两个算子仍是同一份口径。
//
// 【位宽与字序】u16/s16 一个值占一个字；u32/s32/f32 一个值占两个字。
// highFirst = 高位字在低地址。字序弄反在真机上是**天文数字级**的错值，所以它是显式参数，不猜。
// f32 按 IEEE 754 **位模式重解释**，不是「整数转浮点」——后者会把 0x3FC00000 读成 10 亿多。
#include "PlcWordNames.h"   // 20261029 ZJH 全仓审核：format / wordOrder 白名单与 scale 规则（abi，体检同一份）
#include <QLatin1String>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include <cmath>     // std::isfinite / std::round / std::fabs
#include <cstring>   // std::memcpy（f32 的位模式重解释）
#include <limits>    // std::numeric_limits<float>::max（f32 的量程）

namespace quartz::tools {

enum class PlcWordFormat { U16, S16, U32, S32, F32 };   // 一个值在 PLC 里的存放格式
enum class PlcWordOrder  { HighFirst, LowFirst };      // 两个字的先后（只对 32 位格式有意义）

// 20260913 ZJH 两个枚举的字符串↔值转换，读写两个算子共用同一套口径。
// 各写一份的话，「读出来是 s32、写回去按 u32」这种错会静默发生
inline PlcWordFormat plcFormatFromText(const QString& s) {
    if (s == QLatin1String("s16")) return PlcWordFormat::S16;
    if (s == QLatin1String("u32")) return PlcWordFormat::U32;
    if (s == QLatin1String("s32")) return PlcWordFormat::S32;
    if (s == QLatin1String("f32")) return PlcWordFormat::F32;
    return PlcWordFormat::U16;   // 20260913 ZJH 认不出按最保守的档：单字无符号，不会越界读
}

// 20260929 ZJH 字序：只认 "lowFirst"，其余一律按高位字在前（缺省）
inline PlcWordOrder plcOrderFromText(const QString& s) {
    return s == QLatin1String("lowFirst") ? PlcWordOrder::LowFirst : PlcWordOrder::HighFirst;
}

// 20261029 ZJH 审核 S7：上面两个转换「认不出就回落缺省档」只对**读**成立（PLC 读的 format / 字序是枚举参数，宿主已校验过）。
// PLC 写的分配表是手敲的自由文本，回落等于悄悄改了寄存器布局（32 位的一行只占 1 个字，后面每行前移一个寄存器）。
// 写侧先用下面两个白名单判「认不认识」，不认识就拒绝；回落语义本身不动
// 20261029 ZJH 全仓审核相邻问题：白名单本体下沉到 abi/PlcWordNames.h（编辑期体检在视觉内核里，不许包含本目录），这里转过去，调用处不动
// 参数：s - format 原文；返回：是不是 u16 / s16 / u32 / s32 / f32 之一（区分大小写，与 plcFormatFromText 同口径）
inline bool plcFormatKnown(const QString& s) {
    return abi::plcFormatKnown(s);   // 20261029 ZJH 与体检同一份白名单
}

// 20261029 ZJH 审核 S7：字序白名单。参数：s - wordOrder 原文；返回：是不是 highFirst / lowFirst 之一（区分大小写）
inline bool plcOrderKnown(const QString& s) {
    return abi::plcOrderKnown(s);   // 20261029 ZJH 与体检同一份白名单
}

// 20260929 ZJH 一个值占几个字：16 位格式 1 个，32 位格式 2 个
inline int plcWordsPerValue(PlcWordFormat fmt) {
    return (fmt == PlcWordFormat::U16 || fmt == PlcWordFormat::S16) ? 1 : 2;
}

// 20260913 ZJH 从字数组解一个值（nAt 是起始下标），与打包互为逆运算
inline double plcDecodeValue(const QVector<quint16>& words, int nAt, PlcWordFormat fmt, PlcWordOrder order) {
    if (nAt < 0 || nAt >= words.size()) return 0.0;
    if (fmt == PlcWordFormat::U16) return static_cast<double>(words[nAt]);
    if (fmt == PlcWordFormat::S16) return static_cast<double>(static_cast<qint16>(words[nAt]));
    if (nAt + 1 >= words.size()) return 0.0;

    // 20260913 ZJH highFirst = 高位字在低地址。拼成 32 位之后再按目标类型解释
    const quint16 nHi = (order == PlcWordOrder::HighFirst) ? words[nAt] : words[nAt + 1];
    const quint16 nLo = (order == PlcWordOrder::HighFirst) ? words[nAt + 1] : words[nAt];
    const quint32 nRaw = (static_cast<quint32>(nHi) << 16) | static_cast<quint32>(nLo);

    if (fmt == PlcWordFormat::U32) return static_cast<double>(nRaw);
    if (fmt == PlcWordFormat::S32) return static_cast<double>(static_cast<qint32>(nRaw));
    // 20260913 ZJH f32：**位模式重解释**，不是整数转浮点。用 memcpy 而不是指针强转——
    // 后者是严格别名违例，MSVC 现在不报但优化级别一变就可能出错
    float f = 0.0f;
    std::memcpy(&f, &nRaw, sizeof(f));
    return static_cast<double>(f);
}

// 20260913 ZJH 把工程值打包成字，追加到 pOut 尾部。超出目标类型量程时返回 false
inline bool plcEncodeValue(double dValue, PlcWordFormat fmt, PlcWordOrder order, QVector<quint16>* pOut) {
    if (!pOut) return false;
    // 20260913 ZJH 非有限值（上游算子失败时可能给出 NaN）一律拒绝：写进 PLC 会变成一个
    // 看着正常的整数，比报错危险得多
    if (!std::isfinite(dValue)) return false;

    // 20260929 ZJH 规范审查 P1-1：四档整数格式一律「先 std::round 取整、再按 double 判范围、最后才转整数」。
    // 原来用 std::llround 取整——它超出 long long 范围时结果未定义，MSVC 实测一律返回 0（1e19 / -1e19 / 3e38 都是 0），
    // 0 落在每一档量程之内，于是一个有限的超大值被当成 0 写进 PLC，正是上面那条注释说要防的「看着正常的整数」。
    // std::round 的舍入规则与 llround 相同（半数远离零），结果仍是 double、超大值原样保留，范围检查因此对任何有限输入都成立
    switch (fmt) {
        case PlcWordFormat::U16: {
            const double d = std::round(dValue);   // 取整后仍是 double，量程外的值原样保留给下一行判
            if (d < 0.0 || d > 65535.0) return false;   // 超出无符号 16 位量程：拒绝，调用方报「超出目标格式量程」
            pOut->append(static_cast<quint16>(d));
            return true;
        }
        case PlcWordFormat::S16: {
            const double d = std::round(dValue);   // 同上：先取整再判范围
            if (d < -32768.0 || d > 32767.0) return false;
            pOut->append(static_cast<quint16>(static_cast<qint16>(d)));
            return true;
        }
        case PlcWordFormat::U32:
        case PlcWordFormat::S32:
        case PlcWordFormat::F32: {
            quint32 nRaw = 0;
            if (fmt == PlcWordFormat::F32) {
                // 20260929 ZJH 规范审查 P1-1：超出 float 范围的 double 转 float 是未定义行为（MSVC 给 ±inf），
                // 写进 PLC 就是一个无穷大；与整数档同一口径，按超量程拒绝
                if (std::fabs(dValue) > static_cast<double>(std::numeric_limits<float>::max())) return false;
                const float f = static_cast<float>(dValue);
                std::memcpy(&nRaw, &f, sizeof(nRaw));
            } else if (fmt == PlcWordFormat::U32) {
                const double d = std::round(dValue);   // 先取整再判范围（理由见 switch 前那段）
                if (d < 0.0 || d > 4294967295.0) return false;
                nRaw = static_cast<quint32>(d);
            } else {
                const double d = std::round(dValue);   // 先取整再判范围（理由见 switch 前那段）
                if (d < -2147483648.0 || d > 2147483647.0) return false;
                nRaw = static_cast<quint32>(static_cast<qint32>(d));
            }
            const quint16 nHi = static_cast<quint16>((nRaw >> 16) & 0xFFFF);
            const quint16 nLo = static_cast<quint16>(nRaw & 0xFFFF);
            if (order == PlcWordOrder::HighFirst) { pOut->append(nHi); pOut->append(nLo); }
            else                                  { pOut->append(nLo); pOut->append(nHi); }
            return true;
        }
    }
    return false;
}

}   // namespace quartz::tools
