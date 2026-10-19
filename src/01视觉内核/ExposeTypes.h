#pragma once
// 20261015 ZJH Q13c-T2：开放参数 / 结果的类型、一项开放与一轮的值（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R1–R7）。
// 轻头文件：只用 Qt 基础类型——RunRecord、StationRunner、Solution 都要它，不拖方案层与结果表的头；读写 / 核对 / 抄值的函数在 SolutionInterface.h
#include <QJsonObject>   // 20261015 ZJH Q13c 评审 A-M1：一项的原文（写回时本版本不认识的键原样保留）
#include <QString>
#include <QVariant>
#include <QtGlobal>

namespace quartz::vision {  // 20261015 ZJH 视觉内核命名空间

// 20261015 ZJH 开放项的种类：参数（外部可写，配方给值）/ 结果（外部可读，每轮算出来）
enum class ExposeKind { Param, Result };

// 20261015 ZJH 对外的类型（PLC 字段按种类 × 类型分区，区内按位号排）：BOOL、INT（16 位）、DINT（32 位）、REAL（32 位浮点）、STRING（32 字节）
enum class ExposeType { Bool, Int, DInt, Real, String };

inline constexpr const char* kExposeKey = "expose";   // 20261015 ZJH 节点附加键
inline constexpr int kExposeStringBytes = 32;          // 20261015 ZJH STRING 的字节数（UTF-8，截断不劈字）
inline constexpr int kExposeMaxValues = 256;           // 20261019 ZJH Q14e（设计 R4）：多值最多抄几个（界面的表格 / 函数图用）
// 20261015 ZJH Q13c 评审 A-Q5：位号上限（每个种类 × 类型 0–255）——PLC 结果区按「类型 + 位号」排，打错一个 10000 会把地址区撑得很大
inline constexpr int kExposeMaxSlot = 255;

// 20261015 ZJH 一项开放。读节点时只填前五项（与原文）；收齐全方案时带上工位与节点
struct ExposeItem {
    ExposeKind eKind = ExposeKind::Result;   // 20261015 ZJH 种类
    QString    strRef;                       // 20261015 ZJH 引用：参数键 / 输出字段名
    QString    strName;                      // 20261015 ZJH 名字（全方案唯一，不分大小写）
    ExposeType eType = ExposeType::Real;     // 20261015 ZJH 类型
    int        nSlot = 0;                    // 20261015 ZJH 类型内位号（从 0 起）
    QString    strStation;                   // 20261015 ZJH 收齐时填：哪个工位
    QString    strNode;                      // 20261015 ZJH 收齐时填：哪个节点
    // 20261015 ZJH Q13c 评审 A-M1：读进来时这一项的 JSON 原文——写回时以它为底、再盖上五个认得的键：以后版本在一项里加的字段原样留着
    // （方案层「未知键原样保留」的约定）。新建的项为空
    QJsonObject objRaw;
};

// 20261015 ZJH 值的标志（照 MERLIC / Hilscher 的 DataIntegrity：有效、本轮算出、多值、转不了、越界、截断）
namespace exposeflag {
inline constexpr quint8 kValid          = 0x01;   // 20261015 ZJH 值有效（能交给 PLC）
inline constexpr quint8 kComputed       = 0x02;   // 20261015 ZJH 本轮算出来的（没跑到的节点、条件分支没走为 0）
inline constexpr quint8 kNodeFailed     = 0x04;   // 20261015 ZJH Q13c 评审 A-Q3：节点这一轮没跑成（失败、配置错、超时、中止）：写出的值不可信，不置有效
inline constexpr quint8 kEmpty          = 0x08;   // 20261015 ZJH Q13c 评审 A-M2：节点跑了、这个字段写的是空列表（什么都没找到）：算出来了但没有值
inline constexpr quint8 kMulti          = 0x10;   // 20261015 ZJH 多个值，只取了第一个
inline constexpr quint8 kNotConvertible = 0x20;   // 20261015 ZJH 转不成这个类型
inline constexpr quint8 kOutOfRange     = 0x40;   // 20261015 ZJH 超出这个类型的范围（已钳到边上）
inline constexpr quint8 kTruncated      = 0x80;   // 20261015 ZJH 文字超长（已截断，不劈字）
}   // namespace exposeflag

// 20261015 ZJH 一项开放结果这一轮的值（工位线程抄进记录；PLC 结果区、面板的最近值用它）
struct ExposedValue {
    QString    strName;                    // 20261015 ZJH 名字
    QString    strNode;                    // 20261015 ZJH Q13c 评审 B-Q4：哪个节点（与引用一起认项：改名之后这一轮的值照样对得上，不用等下一轮）
    QString    strRef;                     // 20261015 ZJH Q13c 评审 B-Q4：输出字段名
    ExposeType eType = ExposeType::Real;   // 20261015 ZJH 类型
    int        nSlot = 0;                  // 20261015 ZJH 位号
    QVariant   value;                      // 20261015 ZJH 转换之后的值：bool / qint32 / float / QString；无效时为空
    quint8     nFlags = 0;                 // 20261015 ZJH exposeflag 的位
    // 20261019 ZJH Q14e（设计 R4）：多值——连的输出这一轮写了多个值时，前 kExposeMaxValues 个按同一类型转好放这里（转不了的那个是空 QVariant）；
    // 只有一个值时留空（看 value）。只给界面的表格 / 函数图用：PLC 结果区、结果汇集器、审计不看它
    QVariantList lstValues;
};

}   // namespace quartz::vision
