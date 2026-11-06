#pragma once
// 20261010 ZJH Q1-6 PLC 通用映射的地址表与数值编解码（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）。
// 长度 mm、角度度（D8），× 1000 成 32 位有符号整数、四舍五入远离零、低字在前。
// 20261102 ZJH 第 3 刀 P3：装配工位与 PLC 之间的数值编码只此一份，地址表与口径都以这里为准
#include "AlignTypes.h"   // align::Axis3、Pose
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::assembly {

// 20261010 ZJH 地址表（相对基址 B 的字偏移）
namespace plcmap {
inline constexpr int kCmd = 0;          // PLC 写：命令字（1 拍目标、2 拍对象、3 计算、4 复检、5 全流程）
inline constexpr int kProduct = 1;      // PLC 写：品种号（0 = 不换；20261102 ZJH 第 2 刀 D3：品种并进配方，只认 0 / 1 / 装配定义里记着的那个，别的回错误码 3）
inline constexpr int kPartNo = 2;       // PLC 写：件号（32 位，2 个字）
inline constexpr int kAxisCur = 4;      // PLC 写：当前轴位 X / Y / D（6 个字）
inline constexpr int kStatus = 10;      // 视觉写：状态字
inline constexpr int kErr = 11;         // 视觉写：错误码
inline constexpr int kEcho = 12;        // 视觉写：回显命令字
inline constexpr int kAxisOut = 20;     // 视觉写：目标轴位 A（6 个字）
inline constexpr int kDev = 26;         // 视觉写：偏差 / 残差（6 个字）
inline constexpr int kLoops = 32;       // 视觉写：闭环次数
inline constexpr int kMoveTarget = 40;  // 视觉写：运动下发目标（6 个字）
inline constexpr int kMoveReq = 46;     // 视觉写：运动请求
inline constexpr int kInPos = 47;       // PLC 写：到位
inline constexpr int kSpan = 48;        // 整个映射占的字数
// 20261011 ZJH Q4 第 4 根实轴的扩展字（只四轴 UVW X1X2Y1Y2 用；0..47 的老布局不动，裁定 Q4-R8）。前三根实轴照旧占 X / Y / D 的位置
inline constexpr int kAxisCur4 = 48;     // PLC 写：第 4 根实轴的当前值（2 个字）
inline constexpr int kAxisOut4 = 50;     // 视觉写：第 4 根实轴的目标（「计算 / 全流程」回复，2 个字）
inline constexpr int kMoveTarget4 = 52;  // 视觉写：第 4 根实轴的运动下发目标（2 个字）
inline constexpr int kSpan4 = 54;        // 四轴时映射占的字数
// 20261010 ZJH 状态字取值
inline constexpr int kStatusIdle = 0;   // 空闲
inline constexpr int kStatusBusy = 1;   // 忙
inline constexpr int kStatusOk = 2;     // OK
inline constexpr int kStatusNg = 3;     // NG（超限 / 没收敛 / 复检超差）
inline constexpr int kStatusError = 4;  // 出错（错误码在 B+11）
}   // namespace plcmap

// 20261106 ZJH 现场简化 P4（用户 11-06「前面固定是是后面填1，2，3，4软件内部换算，做好提示即可」）：PLC 整数倍率 ×10^n 的指数 n——
// 3 = ×1000（寄存器里的 1 = 0.001 mm / 0.001°，原来写死的口径），只收 1–4；越界按 3（读方案时校验已拒，这里兜底）
inline constexpr int kPlcIntExpDefault = 3;
inline constexpr int kPlcIntExpMin = 1;
inline constexpr int kPlcIntExpMax = 4;
// 20261106 ZJH 指数 → 倍率（10 / 100 / 1000 / 10000）
double plcIntScale(int nExp);
// 20261010 ZJH 值 → × 10^nExp（缺省 × 1000）的 32 位整数；非有限、超出 int32 返回 false（判范围在 double 上做：MSVC 的 llround 超范围返回 0）
bool scaleToInt(double dValue, qint32* pOut, int nExp = kPlcIntExpDefault);
// 20261010 ZJH 32 位整数 → 值（÷ 10^nExp，缺省 ÷ 1000）
double intToScale(qint32 nValue, int nExp = kPlcIntExpDefault);
// 20261010 ZJH 32 位整数写进两个字（低字在前）；nOff 越界时什么都不做
void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue);
// 20261010 ZJH 两个字读成 32 位整数（低字在前）；越界返回 0
qint32 getI32(const QVector<quint16>& vecWords, int nOff);
// 20261010 ZJH 轴位 ↔ 六个字（X / Y / D 各 32 位）；20261106 ZJH 现场简化 P4：nExp 整数倍率指数（同 scaleToInt）
bool encodeAxis(const align::Axis3& axis, QVector<quint16>* pOut, QString* pErr, int nExp = kPlcIntExpDefault);
bool decodeAxis(const QVector<quint16>& vecWords, int nOff, align::Axis3* pOut, int nExp = kPlcIntExpDefault);
// 20261010 ZJH 位姿（偏差 / 残差）→ 六个字（X / Y / 角度）
bool encodePose(const align::Pose& pose, QVector<quint16>* pOut, QString* pErr, int nExp = kPlcIntExpDefault);

// 20261014 ZJH Q11a-T3 周期交换的数值格式与字序（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3）
enum class AsmWordFormat : int {
    I32k = 0,   // 20261014 ZJH × 1000 的 32 位有符号整数（同 PLC 通用映射）
    F32 = 1,    // 20261014 ZJH IEEE 754 单精度浮点（现场总线 / 网关常见的 REAL）
};
// 20261014 ZJH Q11a-T3 一个值占两个字时哪个字在前
enum class AsmWordOrder : int {
    LowFirst = 0,    // 20261014 ZJH 低字在前（同 PLC 通用映射）
    HighFirst = 1,   // 20261014 ZJH 高字在前（不少网关 / Modbus 设备的口径）
};
// 20261014 ZJH 一个值写进 nOff、nOff+1 两个字（按格式与字序）；非有限、超出范围（× 1000 超 int32 / 超单精度）、越界返回 false 且不写
bool putValue(QVector<quint16>* pWords, int nOff, double dValue, AsmWordFormat eFormat, AsmWordOrder eOrder);
// 20261014 ZJH 两个字读成一个值；越界、读出非有限数（浮点 NaN / 无穷）或非规格化数（字序 / 格式配反的典型结果）返回 false
bool getValue(const QVector<quint16>& vecWords, int nOff, AsmWordFormat eFormat, AsmWordOrder eOrder, double* pOut);

}   // namespace quartz::assembly
