#pragma once
// 20261015 ZJH Q13d-T5 产线控制块的结果区与迭代参数区（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R8）。
// 纯函数：按机器级配置里每种类型预留的个数算各段的偏移与跨度，把一条结果编成结果区的字、把迭代参数区的字解成迭代参数。
// 地址只随配置变、不随方案变（换型、改开放标记都不挪 PLC 地址；照 MERLIC 插件里预留个数）。
// 结果区（相对基址 B+30）：+0..1 结果号、+2..3 作业号、+4..5 配方号、+6 结果状态、+7 判定，+8 起 BOOL → INT → DINT → REAL → STRING 依次一段；
// 每段 = 使用位字（每 16 项一字，第 i 位 = 位号 i 的值有效）+ 值（BOOL 每 16 个一字按位；INT 1 字；DINT / REAL 2 字、低字在前、REAL 是 IEEE 754 单精度位型；
// STRING 16 字 = 32 字节 UTF-8、第一个字节在字的低 8 位、不足补 0）。无效的值写 0。迭代参数区紧跟结果区，同样分段（PLC 写）
#include "ExposeTypes.h"   // 20261015 ZJH 类型、开放项与值
#include "LineResults.h"   // 20261015 ZJH 一条结果
#include "LineTypes.h"     // 20261015 ZJH 迭代参数

#include <QStringList>
#include <QVector>

namespace quartz::vision {   // 20261015 ZJH 视觉内核命名空间

inline constexpr int kLcbMaxPerType = 256;   // 20261015 ZJH 每种类型最多预留几个（= 位号上限 + 1）

// 20261015 ZJH 每种类型预留几个
struct LineTypeCounts {
    int nBool = 0;     // 20261015 ZJH BOOL
    int nInt = 0;      // 20261015 ZJH INT
    int nDInt = 0;     // 20261015 ZJH DINT
    int nReal = 0;     // 20261015 ZJH REAL
    int nString = 0;   // 20261015 ZJH STRING
    int  of(ExposeType eType) const;            // 20261015 ZJH 某类型预留几个
    void set(ExposeType eType, int nCount);     // 20261015 ZJH 设某类型预留几个（钳到 [0, kLcbMaxPerType]）
    bool operator==(const LineTypeCounts& o) const = default;   // 20261015 ZJH 比较（用例）
};

// 20261015 ZJH 控制块布局：按两区的预留个数算偏移 / 跨度，并做结果编码、迭代参数解码（只存预留个数，可随意拷贝）
class LineControlLayout {
public:
    static constexpr int kResultArea = 30;   // 20261015 ZJH 结果区起点（相对基址；前面 30 个字是固定块）
    static constexpr int kHeaderWords = 8;   // 20261015 ZJH 结果记录头的字数

    LineControlLayout() = default;   // 20261015 ZJH 全 0：只有记录头、没有值段、没有迭代参数区
    LineControlLayout(const LineTypeCounts& results, const LineTypeCounts& iter) : m_results(results), m_iter(iter) {}   // 20261015 ZJH 按结果区 / 迭代参数区的预留个数构造

    // 20261015 ZJH 一段占几个字（使用位字 + 值）；没预留 = 0
    static int sectionWords(ExposeType eType, int nCount);
    static int useWords(int nCount) { return nCount > 0 ? (nCount + 15) / 16 : 0; }   // 20261015 ZJH 使用位字数

    int resultSpan() const;                            // 20261015 ZJH 结果区字数（记录头 + 各段）
    int iterBase() const { return kResultArea + resultSpan(); }   // 20261015 ZJH 迭代参数区起点（相对基址）
    int iterSpan() const;                              // 20261015 ZJH 迭代参数区字数（没预留 = 0）
    int span() const { return iterBase() + iterSpan(); }   // 20261015 ZJH 整个控制块占几个字（固定块 + 结果区 + 迭代参数区）
    int resultSectionOffset(ExposeType eType) const;   // 20261015 ZJH 某类型的段在结果区里的偏移（从记录头起算，含记录头）
    int iterSectionOffset(ExposeType eType) const;     // 20261015 ZJH 某类型的段在迭代参数区里的偏移
    const LineTypeCounts& results() const { return m_results; }   // 20261015 ZJH 结果区预留
    const LineTypeCounts& iter() const { return m_iter; }         // 20261015 ZJH 迭代参数区预留

    // 20261015 ZJH 一条结果编成结果区的字（resultSpan 个）：无效、位号超出预留的项不写（值为 0、使用位 0）
    QVector<quint16> encodeResult(const LineResultRecord& rec) const;
    // 20261015 ZJH 迭代参数区的字（iterSpan 个，少了按 0 补）解成迭代参数：只收使用位为 1 的，按类型、位号顺序
    QVector<LineIterParam> decodeIter(const QVector<quint16>& vecWords) const;
    // 20261015 ZJH 位号超出预留的项（「名字（类型#位号，预留 n 个）」，告警用）：bResults = 按结果区预留核，否则按迭代参数区
    QStringList overReserved(const QVector<ExposeItem>& vecItems, bool bResults) const;

private:
    LineTypeCounts m_results;   // 20261015 ZJH 结果区每类型预留
    LineTypeCounts m_iter;      // 20261015 ZJH 迭代参数区每类型预留
};

// 20261015 ZJH STRING 的 16 个字（32 字节 UTF-8，第一个字节在字的低 8 位，补 0）——编码 / 解码（解码到第一个 0 字节为止）
QVector<quint16> lcbStringWords(const QString& str);   // 20261015 ZJH 编码：字符串 → 16 个字
QString lcbStringFromWords(const QVector<quint16>& vecWords, int nOff);   // 20261015 ZJH 解码：从 nOff 起的 16 个字 → 字符串

}   // namespace quartz::vision
