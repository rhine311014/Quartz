// 20261015 ZJH Q13d-T5 产线控制块的结果区与迭代参数区（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R8）
#include "LineControlLayout.h"

#include "SolutionInterface.h"   // 20261015 ZJH exposeTypeName（告警文字）

#include <algorithm>
#include <cstring>

namespace quartz::vision {   // 20261015 ZJH 视觉内核命名空间

namespace {   // 20261015 ZJH 本文件私用的常量与辅助函数

constexpr ExposeType kOrder[] = {ExposeType::Bool, ExposeType::Int, ExposeType::DInt, ExposeType::Real, ExposeType::String};   // 20261015 ZJH 分段顺序
constexpr int kStringWords = 16;   // 20261015 ZJH STRING 占 16 个字（32 字节）

// 20261015 ZJH 32 位无符号写进两个字（低字在前）
void putU32(QVector<quint16>* pWords, int nOff, quint32 nValue) {
    if (nOff < 0 || nOff + 1 >= pWords->size()) return;      // 20261015 ZJH 越界什么都不做
    (*pWords)[nOff] = static_cast<quint16>(nValue & 0xFFFFu);  // 20261015 ZJH 低字
    (*pWords)[nOff + 1] = static_cast<quint16>(nValue >> 16);  // 20261015 ZJH 高字
}

// 20261015 ZJH 两个字读成 32 位无符号（低字在前）；越界 = 0
quint32 getU32(const QVector<quint16>& vecWords, int nOff) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return 0;   // 20261015 ZJH 两个字有一个越界：按 0 交回
    return static_cast<quint32>(vecWords.at(nOff)) | (static_cast<quint32>(vecWords.at(nOff + 1)) << 16);   // 20261015 ZJH 低字 | 高字左移 16 位拼成 32 位
}

// 20261015 ZJH 一段里使用位字之后、值从哪开始（相对段首）
int valuesAt(int nCount) { return LineControlLayout::useWords(nCount); }

}   // namespace

// 20261015 ZJH 按类型取预留个数
int LineTypeCounts::of(ExposeType eType) const {
    switch (eType) {   // 20261015 ZJH 按类型分派到对应字段
        case ExposeType::Bool:   return nBool;     // 20261015 ZJH BOOL
        case ExposeType::Int:    return nInt;      // 20261015 ZJH INT
        case ExposeType::DInt:   return nDInt;     // 20261015 ZJH DINT
        case ExposeType::Real:   return nReal;     // 20261015 ZJH REAL
        case ExposeType::String: return nString;   // 20261015 ZJH STRING
    }
    return 0;   // 20261015 ZJH 兜底
}

// 20261015 ZJH 按类型设预留个数（先钳范围再写）
void LineTypeCounts::set(ExposeType eType, int nCount) {
    const int n = std::clamp(nCount, 0, kLcbMaxPerType);   // 20261015 ZJH 钳到 [0, 256]
    switch (eType) {   // 20261015 ZJH 按类型写到对应字段
        case ExposeType::Bool:   nBool = n; return;     // 20261015 ZJH BOOL：写入后返回
        case ExposeType::Int:    nInt = n; return;      // 20261015 ZJH INT：写入后返回
        case ExposeType::DInt:   nDInt = n; return;     // 20261015 ZJH DINT：写入后返回
        case ExposeType::Real:   nReal = n; return;     // 20261015 ZJH REAL：写入后返回
        case ExposeType::String: nString = n; return;   // 20261015 ZJH STRING：写入后返回
    }
}

// 20261015 ZJH 一段占几个字 = 使用位字 + 值字
int LineControlLayout::sectionWords(ExposeType eType, int nCount) {
    if (nCount <= 0) return 0;   // 20261015 ZJH 没预留：这一段不存在
    int nValues = 0;             // 20261015 ZJH 值占几个字
    switch (eType) {   // 20261015 ZJH 按类型算值占的字数
        case ExposeType::Bool:   nValues = (nCount + 15) / 16; break;   // 20261015 ZJH 每 16 个一字按位
        case ExposeType::Int:    nValues = nCount; break;               // 20261015 ZJH 每个 1 字
        case ExposeType::DInt:   // 20261015 ZJH DINT 与 REAL 一样每个 2 字，落到下一条
        case ExposeType::Real:   nValues = nCount * 2; break;           // 20261015 ZJH 每个 2 字
        case ExposeType::String: nValues = nCount * kStringWords; break;   // 20261015 ZJH 每个 16 字
    }
    return useWords(nCount) + nValues;   // 20261015 ZJH 使用位字在前
}

// 20261015 ZJH 结果区总字数：记录头 + 按顺序各类型段
int LineControlLayout::resultSpan() const {
    int n = kHeaderWords;   // 20261015 ZJH 记录头
    for (const ExposeType e : kOrder) n += sectionWords(e, m_results.of(e));   // 20261015 ZJH 各段
    return n;               // 20261015 ZJH 交回
}

// 20261015 ZJH 迭代参数区总字数：只有各类型段
int LineControlLayout::iterSpan() const {
    int n = 0;   // 20261015 ZJH 没有记录头
    for (const ExposeType e : kOrder) n += sectionWords(e, m_iter.of(e));   // 20261015 ZJH 各段
    return n;    // 20261015 ZJH 交回
}

// 20261015 ZJH 某类型的段在结果区里的偏移
int LineControlLayout::resultSectionOffset(ExposeType eType) const {
    int n = kHeaderWords;   // 20261015 ZJH 记录头之后
    for (const ExposeType e : kOrder) {   // 20261015 ZJH 按顺序累加到这一段之前
        if (e == eType) return n;   // 20261015 ZJH 到了要找的类型：交回累加出的段首
        n += sectionWords(e, m_results.of(e));   // 20261015 ZJH 跳过前面这一段
    }
    return n;   // 20261015 ZJH 兜底
}

// 20261015 ZJH 某类型的段在迭代参数区里的偏移
int LineControlLayout::iterSectionOffset(ExposeType eType) const {
    int n = 0;   // 20261015 ZJH 区首
    for (const ExposeType e : kOrder) {   // 20261015 ZJH 按顺序累加到这一段之前
        if (e == eType) return n;   // 20261015 ZJH 到了要找的类型：交回累加出的段首
        n += sectionWords(e, m_iter.of(e));   // 20261015 ZJH 跳过前面这一段
    }
    return n;   // 20261015 ZJH 兜底
}

// 20261015 ZJH 字符串编成 16 个字
QVector<quint16> lcbStringWords(const QString& str) {
    QVector<quint16> vec(kStringWords, 0);    // 20261015 ZJH 32 字节、补 0
    QByteArray bytes = str.toUtf8();          // 20261015 ZJH UTF-8（抄值时已截到 32 字节以内、不劈字）
    if (bytes.size() > kStringWords * 2) bytes.truncate(kStringWords * 2);   // 20261015 ZJH 兜底截断
    for (int i = 0; i < bytes.size(); ++i) {  // 20261015 ZJH 第 i 个字节进第 i/2 个字：偶数在低 8 位、奇数在高 8 位
        const quint16 nByte = static_cast<quint8>(bytes.at(i));   // 20261015 ZJH 先转无符号 8 位，免得汉字字节符号扩展
        vec[i / 2] = static_cast<quint16>(vec[i / 2] | (i % 2 == 0 ? nByte : static_cast<quint16>(nByte << 8)));   // 20261015 ZJH 或进对应字的低 / 高 8 位
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 从 nOff 起的 16 个字解成字符串
QString lcbStringFromWords(const QVector<quint16>& vecWords, int nOff) {
    QByteArray bytes;   // 20261015 ZJH 读出的字节（到第一个 0 为止）
    for (int i = 0; i < kStringWords * 2; ++i) {   // 20261015 ZJH 最多 32 字节
        const int nWord = nOff + i / 2;             // 20261015 ZJH 第几个字
        if (nWord < 0 || nWord >= vecWords.size()) break;   // 20261015 ZJH 越界：到此为止
        const quint8 nByte = static_cast<quint8>(i % 2 == 0 ? (vecWords.at(nWord) & 0xFF) : (vecWords.at(nWord) >> 8));   // 20261015 ZJH 低 8 位在前
        if (nByte == 0) break;   // 20261015 ZJH 结尾
        bytes.append(static_cast<char>(nByte));   // 20261015 ZJH 收下这个字节
    }
    return QString::fromUtf8(bytes);   // 20261015 ZJH 坏字节按替换字符（PLC 写坏了也不崩）
}

// 20261015 ZJH 一条结果编成结果区的字：先写记录头，再按项写使用位与值
QVector<quint16> LineControlLayout::encodeResult(const LineResultRecord& rec) const {
    QVector<quint16> vec(resultSpan(), 0);   // 20261015 ZJH 全 0 起
    putU32(&vec, 0, rec.nResultId);          // 20261015 ZJH 结果号
    putU32(&vec, 2, rec.nJobId);             // 20261015 ZJH 作业号
    putU32(&vec, 4, static_cast<quint32>(rec.nRecipeNo));   // 20261015 ZJH 配方号（按位）
    vec[6] = static_cast<quint16>(rec.eState);   // 20261015 ZJH 结果状态
    vec[7] = rec.nJudge;                          // 20261015 ZJH 判定
    for (const ExposedValue& v : rec.vecValues) {   // 20261015 ZJH 逐项
        if ((v.nFlags & exposeflag::kValid) == 0) continue;   // 20261015 ZJH 无效：留 0、使用位 0
        const int nCount = m_results.of(v.eType);              // 20261015 ZJH 这一类型预留几个
        if (v.nSlot < 0 || v.nSlot >= nCount) continue;        // 20261015 ZJH 超出预留：不传（告警另报）
        const int nSec = resultSectionOffset(v.eType);         // 20261015 ZJH 段首
        vec[nSec + v.nSlot / 16] = static_cast<quint16>(vec[nSec + v.nSlot / 16] | (1u << (v.nSlot % 16)));   // 20261015 ZJH 使用位
        const int nVal = nSec + valuesAt(nCount);              // 20261015 ZJH 值从这里起
        switch (v.eType) {   // 20261015 ZJH 按类型写值
            case ExposeType::Bool:   // 20261015 ZJH 按位
                if (v.value.toBool()) vec[nVal + v.nSlot / 16] = static_cast<quint16>(vec[nVal + v.nSlot / 16] | (1u << (v.nSlot % 16)));   // 20261015 ZJH 真才置位，假留 0
                break;   // 20261015 ZJH BOOL 写完
            case ExposeType::Int:    // 20261015 ZJH 16 位（抄值时已钳到 INT 范围）
                vec[nVal + v.nSlot] = static_cast<quint16>(static_cast<qint16>(v.value.toInt()));   // 20261015 ZJH 先截成有符号 16 位再按位存
                break;   // 20261015 ZJH INT 写完
            case ExposeType::DInt:   // 20261015 ZJH 32 位，低字在前
                putU32(&vec, nVal + v.nSlot * 2, static_cast<quint32>(v.value.toInt()));   // 20261015 ZJH 有符号按补码位型写两个字
                break;   // 20261015 ZJH DINT 写完
            case ExposeType::Real: {   // 20261015 ZJH IEEE 754 单精度位型，低字在前
                const float f = v.value.toFloat();   // 20261015 ZJH 抄值时存的就是 float
                quint32 nBits = 0;                   // 20261015 ZJH 位型
                std::memcpy(&nBits, &f, sizeof(nBits));   // 20261015 ZJH 取 float 的位型（memcpy 不违反别名规则）
                putU32(&vec, nVal + v.nSlot * 2, nBits);   // 20261015 ZJH 写进两个字
                break;   // 20261015 ZJH REAL 写完
            }
            case ExposeType::String: {   // 20261015 ZJH 16 个字
                const QVector<quint16> vecStr = lcbStringWords(v.value.toString());   // 20261015 ZJH 先编成 16 个字
                for (int i = 0; i < kStringWords; ++i) vec[nVal + v.nSlot * kStringWords + i] = vecStr.at(i);   // 20261015 ZJH 逐字抄进本位号的 16 字槽
                break;   // 20261015 ZJH STRING 写完
            }
        }
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 迭代参数区的字解成迭代参数：按类型、位号顺序，只收使用位为 1 的
QVector<LineIterParam> LineControlLayout::decodeIter(const QVector<quint16>& vecWords) const {
    QVector<quint16> w = vecWords;          // 20261015 ZJH 拷一份
    if (w.size() < iterSpan()) w.resize(iterSpan());   // 20261015 ZJH 少了按 0 补（不越界）
    QVector<LineIterParam> vec;             // 20261015 ZJH 使用位为 1 的
    for (const ExposeType e : kOrder) {     // 20261015 ZJH 按类型
        const int nCount = m_iter.of(e);    // 20261015 ZJH 预留几个
        if (nCount <= 0) continue;          // 20261015 ZJH 这一类型没有
        const int nSec = iterSectionOffset(e);         // 20261015 ZJH 段首
        const int nVal = nSec + valuesAt(nCount);      // 20261015 ZJH 值从这里起
        for (int nSlot = 0; nSlot < nCount; ++nSlot) {   // 20261015 ZJH 按位号
            if ((w.at(nSec + nSlot / 16) & (1u << (nSlot % 16))) == 0) continue;   // 20261015 ZJH 使用位 0：不覆盖
            LineIterParam p;   // 20261015 ZJH 这一项
            p.eType = e;         // 20261015 ZJH 记下类型
            p.nSlot = nSlot;     // 20261015 ZJH 记下位号
            switch (e) {   // 20261015 ZJH 按类型解值
                case ExposeType::Bool:   p.value = (w.at(nVal + nSlot / 16) & (1u << (nSlot % 16))) != 0; break;   // 20261015 ZJH 按位
                case ExposeType::Int:    p.value = static_cast<int>(static_cast<qint16>(w.at(nVal + nSlot))); break;   // 20261015 ZJH 有符号 16 位
                case ExposeType::DInt:   p.value = static_cast<int>(static_cast<qint32>(getU32(w, nVal + nSlot * 2))); break;   // 20261015 ZJH 有符号 32 位
                case ExposeType::Real: {   // 20261015 ZJH 单精度位型
                    const quint32 nBits = getU32(w, nVal + nSlot * 2);   // 20261015 ZJH 两个字拼出位型
                    float f = 0.0f;                                      // 20261015 ZJH 解出的单精度值
                    std::memcpy(&f, &nBits, sizeof(f));                  // 20261015 ZJH 位型还原成 float
                    p.value = f;                                         // 20261015 ZJH 存进值
                    break;   // 20261015 ZJH REAL 解完
                }
                case ExposeType::String: {   // 20261015 ZJH 到第一个 0 字节
                    const QString str = lcbStringFromWords(w, nVal + nSlot * kStringWords);   // 20261015 ZJH 解出本位号的字符串
                    // 20261015 ZJH Q13d 评审 A-M9：不是合法 UTF-8（PLC 按 32 字节硬截在汉字中间、西门子侧忘了交换字节）——解码出替换字符，
                    // 值置无效，交给 lineSetIterParams 整组拒（设计 R10「要能无损转换」）。代价：PLC 真想写 U+FFFD 也会被拒
                    p.value = str.contains(QChar::ReplacementCharacter) ? QVariant() : QVariant(str);
                    break;   // 20261015 ZJH STRING 解完
                }
            }
            vec.push_back(p);   // 20261015 ZJH 收下
        }
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 列出位号超出预留的开放项（告警文字）
QStringList LineControlLayout::overReserved(const QVector<ExposeItem>& vecItems, bool bResults) const {
    const LineTypeCounts& counts = bResults ? m_results : m_iter;   // 20261015 ZJH 按哪一区核
    QStringList lst;   // 20261015 ZJH 超出的
    for (const ExposeItem& it : vecItems) {   // 20261015 ZJH 逐项
        const int nCount = counts.of(it.eType);   // 20261015 ZJH 预留几个
        if (it.nSlot < nCount) continue;          // 20261015 ZJH 在预留之内
        lst << QStringLiteral("%1（%2#%3，预留 %4 个）").arg(it.strName, exposeTypeName(it.eType)).arg(it.nSlot).arg(nCount);   // i18n: skip（拼名字与数）
    }
    return lst;   // 20261015 ZJH 交回
}

}   // namespace quartz::vision
