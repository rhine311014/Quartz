#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位结构配置（方案 align 段）与运行数据文件（品种表 / 标定 / SearchData）
// 共用的 JSON 读写助手。
//
// 为什么单独一层：五个数据类（AlignConfig、AlignProductTable、AlignCalibRecord、AlignSearchData 及其子结构）都要做同三件事——
//   ① 类型与范围不对时**点名**报错（带完整路径，如 align.workstations[1](WS1).comm.regAddress），照 05主从/LinkConfig 的规矩：
//      坏配置在装配期就炸出来，不静默回落成缺省值；
//   ② 认识的键逐个取，**没读过的键原样收进 extra**，写出时先铺 extra 再写已知键（与 Solution / CommConfig 同一做法），
//      旧程序打开新文件不丢字段（10 章 §1.3：P2 才用的字段原样保留）；
//   ③ 数值必须是有限数——JSON 写不出 NaN / Inf（Qt 会写成 null，读回来就变了），所以读的时候一律拒绝。
// 「没读过的键」由 AlignJsonIn 自己记账：每个 opt* 调用都把键登记为已读，不另维护一份已知键表，免得两份表漂移。
//
// 几何小值（Vec2 / Axis3 / OffsetEntry / H 矩阵）一律写成定长数字数组 [x, y] / [x, y, d] / [h0..h8]：
// 没有键名就没有「未知键」问题，25 组补偿表也紧凑。数组长度不对点名报错。
// ============================================================================
#include "AlignTypes.h"   // Vec2、Axis3、OffsetEntry、CoordPos 等几何类型
#include <QJsonArray>     // 定长数字数组
#include <QJsonObject>    // 对象读写
#include <QJsonValue>     // 单值
#include <QSet>           // 已读键集合
#include <QString>        // 路径与报错
#include <array>          // std::array：定长数组读写

namespace quartz::align {

// 20261005 ZJH 带路径的严格读取器：包住一个 JSON 对象，按键取值并点名报错；记下读过的键，extra() 返回其余键。
// 约定（所有 opt* 一致）：键缺失或值为 null → 不动输出、返回真（「缺键取缺省」，与 BV 启动路径一致）；
// 类型不对 / 越界 / 非有限 → 写 *pErr（可空）返回假，输出不动
class AlignJsonIn {
public:
    // 20261005 ZJH o - 要读的对象；strPath - 这个对象在整份数据里的路径（报错前缀，如 "align.system"）
    AlignJsonIn(const QJsonObject& o, const QString& strPath);

    // 20261005 ZJH 某个键的完整路径：basePath + "." + 键
    QString pathOf(const QString& strKey) const;
    // 20261005 ZJH 这个对象自己的路径
    const QString& basePath() const { return m_strPath; }
    // 20261005 ZJH 有这个键且不为 null（同时登记为已读）
    bool has(const char* szKey);
    // 20261005 ZJH 原样取值并登记为已读（缺失返回 Undefined）：给需要区分「缺键」与「null」的少数字段用（如标定评价里算不出的比值）
    QJsonValue value(const char* szKey) { return take(szKey); }

    // 20261005 ZJH 整数：必须是整值数字且落在 [nMin, nMax]
    bool optInt(const char* szKey, int* pnOut, int nMin, int nMax, QString* pErr);
    // 20261005 ZJH 浮点：必须是有限数
    bool optDouble(const char* szKey, double* pdOut, QString* pErr);
    // 20261005 ZJH 浮点：有限且落在 [dMin, dMax]
    bool optDoubleRange(const char* szKey, double* pdOut, double dMin, double dMax, QString* pErr);
    // 20261005 ZJH 布尔：只认 true / false（不把 0 / 1 当布尔，免得手改文件时写错类型被悄悄接受）
    bool optBool(const char* szKey, bool* pbOut, QString* pErr);
    // 20261005 ZJH 字符串
    bool optString(const char* szKey, QString* pstrOut, QString* pErr);
    // 20261005 ZJH 子对象：缺失时 *poOut 置空对象
    bool optObject(const char* szKey, QJsonObject* poOut, QString* pErr);
    // 20261005 ZJH 数组：缺失时 *paOut 置空数组、*pbPresent（可空）置假
    bool optArray(const char* szKey, QJsonArray* paOut, bool* pbPresent, QString* pErr);
    // 20261005 ZJH 定长数字数组（如 H 矩阵 9 个、畸变 15 个）
    bool optDoubles(const char* szKey, double* pdOut, int nCount, QString* pErr);
    // 20261005 ZJH [x, y]
    bool optVec2(const char* szKey, Vec2* pOut, QString* pErr);
    // 20261005 ZJH [x, y, d]
    bool optAxis3(const char* szKey, Axis3* pOut, QString* pErr);
    // 20261005 ZJH [x, y, d]（补偿组）
    bool optOffset(const char* szKey, OffsetEntry* pOut, QString* pErr);

    // 20261005 ZJH 枚举：按整数读、落在 [nMin, nMax] 再 static_cast（各枚举的整数值 = BV 原值）
    template <typename E>
    bool optEnum(const char* szKey, E* peOut, int nMin, int nMax, QString* pErr) {
        int nValue = static_cast<int>(*peOut);                  // 20261005 ZJH 缺键时保留原值
        if (!optInt(szKey, &nValue, nMin, nMax, pErr)) {        // 20261005 ZJH 类型或范围不对
            return false;                                        // 20261005 ZJH 返回假，报错已写好
        }
        *peOut = static_cast<E>(nValue);                         // 20261005 ZJH 范围已核，转成枚举
        return true;                                             // 20261005 ZJH 成功
    }

    // 20261005 ZJH 没读过的键（写出时原样铺回，未知键往返）
    QJsonObject extra() const;

private:
    // 20261005 ZJH 取值并登记为已读；缺失返回 Undefined
    QJsonValue take(const char* szKey);

    QJsonObject m_obj;          // 20261005 ZJH 被读的对象
    QString m_strPath;          // 20261005 ZJH 对象路径（报错前缀）
    QSet<QString> m_setRead;    // 20261005 ZJH 已读过的键
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 单值读取（数组元素没有键，用这一组）
// ---------------------------------------------------------------------------

// 20261005 ZJH 数组下标路径：base[i]
QString alignIndexPath(const QString& strBase, int nIndex);
// 20261005 ZJH 定长数字数组：v 必须是长度 nCount 的数组、元素全是有限数
bool alignDoublesFrom(const QJsonValue& v, const QString& strPath, double* pdOut, int nCount, QString* pErr);
// 20261005 ZJH [x, y] → Vec2
bool alignVec2From(const QJsonValue& v, const QString& strPath, Vec2* pOut, QString* pErr);
// 20261005 ZJH [x, y, d] → OffsetEntry
bool alignOffsetFrom(const QJsonValue& v, const QString& strPath, OffsetEntry* pOut, QString* pErr);
// 20261005 ZJH 对象数组里的一个元素：必须是对象
bool alignObjectFrom(const QJsonValue& v, const QString& strPath, QJsonObject* pOut, QString* pErr);

// ---------------------------------------------------------------------------
// 20261005 ZJH 写出
// ---------------------------------------------------------------------------

// 20261005 ZJH 定长数字数组
QJsonArray alignDoublesJson(const double* pdValues, int nCount);
// 20261005 ZJH Vec2 → [x, y]
QJsonArray alignVec2Json(const Vec2& v);
// 20261005 ZJH Axis3 → [x, y, d]
QJsonArray alignAxis3Json(const Axis3& a);
// 20261005 ZJH OffsetEntry → [x, y, d]
QJsonArray alignOffsetJson(const OffsetEntry& e);

// 20261005 ZJH JSON 树里第一个非有限数（NaN / Inf）的路径；没有返回空串。
// 写盘前用：Qt 把非有限数写成 null，读回来类型就变了——宁可写之前拒绝，也不写出一份读不回来的文件
QString alignFirstNonFinite(const QJsonValue& v, const QString& strPath);

}  // namespace quartz::align
