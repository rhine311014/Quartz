#pragma once
// 20261010 ZJH Q1-6 PLC 通用映射的地址表与数值编解码（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）。
// 长度 mm、角度度（D8），× 1000 成 32 位有符号整数、四舍五入远离零、低字在前。不复用 BV 的 PlcWordCodec：BV 兼容模式有自己的口径
#include "AlignTypes.h"   // align::Axis3、Pose
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::assembly {

// 20261010 ZJH 地址表（相对基址 B 的字偏移）
namespace plcmap {
inline constexpr int kCmd = 0;          // PLC 写：命令字（1 拍目标、2 拍对象、3 计算、4 复检、5 全流程）
inline constexpr int kProduct = 1;      // PLC 写：品种号（0 = 不换）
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

// 20261010 ZJH 值 → × 1000 的 32 位整数；非有限、超出 int32 返回 false（判范围在 double 上做：MSVC 的 llround 超范围返回 0）
bool scaleToInt(double dValue, qint32* pOut);
// 20261010 ZJH 32 位整数 → 值（÷ 1000）
double intToScale(qint32 nValue);
// 20261010 ZJH 32 位整数写进两个字（低字在前）；nOff 越界时什么都不做
void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue);
// 20261010 ZJH 两个字读成 32 位整数（低字在前）；越界返回 0
qint32 getI32(const QVector<quint16>& vecWords, int nOff);
// 20261010 ZJH 轴位 ↔ 六个字（X / Y / D 各 32 位）
bool encodeAxis(const align::Axis3& axis, QVector<quint16>* pOut, QString* pErr);
bool decodeAxis(const QVector<quint16>& vecWords, int nOff, align::Axis3* pOut);
// 20261010 ZJH 位姿（偏差 / 残差）→ 六个字（X / Y / 角度）
bool encodePose(const align::Pose& pose, QVector<quint16>* pOut, QString* pErr);

}   // namespace quartz::assembly
