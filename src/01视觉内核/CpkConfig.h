#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §3、§4）：统计项与规格的数据层。
//   · 统计项（CpkItem）：一条要算能力的值，存在**方案**——工位 extra 的 cpkItems 数组（随流程文件存，全配方共用；
//     工位改名跟着走、删工位一起没；strStation 不存盘，读出来时按所在工位填）；
//   · 规格（CpkSpec）：USL / LSL / Cpk 门槛，存在**配方**——RecipeDoc::extra 的 cpkSpecs 对象（按统计项 id 索引）。
//     运行期的合成方案里放在 Solution::extra 同名键下（composeSolution 带进来、saveSolutionFile 写回配方、flowDocOf 不进流程文件）；
//     老的整份方案没有两层，就在它自己的顶层；
//   · 两个键都不算「结构」：撤 / 重做只换这两个键、不重装（Solution::applySnapshotStep 经 cpkStripForStructure / applyCpkStep）。
// 未知键原样保留：统计项 / 规格对象里不认识的键、读不出的统计项条目（例如新版本才有的 kind）写回时原样带回。
// 纯数据，不碰界面；用例 TestCpk.cpp
// ============================================================================
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

namespace quartz::vision {

struct StationDef;   // 20261109 ZJH 前向声明：工位定义（Station.h）
class Solution;      // 20261109 ZJH 前向声明：方案（Solution.h）

inline constexpr const char* kCpkItemsKey = "cpkItems";   // 20261109 ZJH 工位 extra 下：本工位的统计项（数组）
inline constexpr const char* kCpkSpecsKey = "cpkSpecs";   // 20261109 ZJH 合成方案 / 配方 extra 下：{统计项 id: 规格}
inline constexpr double kCpkDefaultTarget = 1.33;         // 20261109 ZJH Cpk 门槛缺省（设计 §3）
inline constexpr double kCpkUnlimited = 1e9;              // 20261109 ZJH 规格「不限」的哨兵（与 CheckItem、SpcMath 同一口径 ±1e9）

// 20261109 ZJH 统计项取值的三类（设计 §3）：检查项（P1）、工具字段与对位结果（P2 起）
enum class CpkKind { CheckItem, ToolField, Assembly };
QString cpkKindKey(CpkKind eKind);                          // 20261109 ZJH 存盘键：check / field / asm
bool cpkKindFromKey(const QString& strKey, CpkKind* pKind);  // 20261109 ZJH 认不出的键交回假（那一条原样保留、不参与统计）

// 20261109 ZJH 一条统计项
struct CpkItem {
    QString strId;                        // 20261109 ZJH 稳定 id（改名不丢规格；全方案不重复）
    QString strStation;                   // 20261109 ZJH 工位（不存盘：读出时按所在工位填）
    CpkKind eKind = CpkKind::CheckItem;   // 20261109 ZJH 取值的类
    QString strNode;                      // 20261109 ZJH 检查项 / 工具字段：节点名（记录 items 里的 n）
    QString strKey;                       // 20261109 ZJH 检查项：检查项名（items 里的 i）；工具字段：字段名；对位：固定键（asm.dx 之类）
    QString strName;                      // 20261109 ZJH 显示名（空 = 按来源拼「节点 · 项」）
    QString strUnit;                      // 20261109 ZJH 单位（可空）
    QJsonObject extra;                    // 20261109 ZJH 不认识的键原样保留

    QString displayName() const;                         // 20261109 ZJH 显示名：strName 空时拼「节点 · 项」
    QJsonObject toJson() const;                          // 20261109 ZJH 写成存盘对象（不写工位）
    static bool fromJson(const QJsonObject& o, CpkItem* pOut);   // 20261109 ZJH 读一条：id 空或 kind 认不出交回假
    bool operator==(const CpkItem& o) const;             // 20261109 ZJH 逐字段比（含工位与未知键）
};

// 20261109 ZJH 一条统计项在一份配方里的规格
struct CpkSpec {
    double dLsl = -kCpkUnlimited;           // 20261109 ZJH 规格下限（不限 = −1e9）
    double dUsl = kCpkUnlimited;            // 20261109 ZJH 规格上限（不限 = 1e9）
    double dTarget = kCpkDefaultTarget;     // 20261109 ZJH Cpk 门槛（低于它标红）
    QJsonObject extra;                      // 20261109 ZJH 不认识的键原样保留

    bool hasLsl() const;    // 20261109 ZJH 下限填了没有（不是哨兵）
    bool hasUsl() const;    // 20261109 ZJH 上限填了没有
    bool hasAny() const;    // 20261109 ZJH 至少填了一侧
    bool valid() const;     // 20261109 ZJH 两侧都填时下限要小于上限（只填一侧 / 都没填算有效）
    QJsonObject toJson() const;                  // 20261109 ZJH 写成存盘对象（不限的一侧不写，门槛照写）
    static CpkSpec fromJson(const QJsonObject& o);   // 20261109 ZJH 读一条：缺的一侧 = 不限，门槛不是正数 = 缺省
    bool operator==(const CpkSpec& o) const;     // 20261109 ZJH 逐字段比
};
using CpkSpecMap = QMap<QString, CpkSpec>;   // 20261109 ZJH 统计项 id → 规格（QMap：写出键序固定，字节可复现）

QVector<CpkItem> cpkItemsOf(const StationDef& st);   // 20261109 ZJH 一个工位的统计项（读不出的条目跳过）
QVector<CpkItem> cpkItemsOf(const Solution& sol);    // 20261109 ZJH 全方案的统计项（按工位先后，工位内按存的先后）
// 20261109 ZJH 整组换掉一个工位的统计项：工位不在、id 空 / 重复（含与别的工位撞）交回假且方案不动；读不出的老条目原样留在末尾；
// 组空且没有老条目时删键（老方案存一次逐字不变）；变了才置脏
bool setCpkItems(Solution& sol, const QString& strStation, const QVector<CpkItem>& vecItems, QString* pErr);
CpkSpecMap cpkSpecsFromJson(const QJsonObject& o);     // 20261109 ZJH 规格表：值不是对象的条目丢掉
QJsonObject cpkSpecsToJson(const CpkSpecMap& map);     // 20261109 ZJH 规格表写成对象
CpkSpecMap cpkSpecsOf(const Solution& sol);            // 20261109 ZJH 方案（合成方案 = 当前配方）的规格表
void setCpkSpecs(Solution& sol, const CpkSpecMap& map);   // 20261109 ZJH 整表换掉：空表删键；变了才置脏
QString newCpkItemId(const Solution& sol);             // 20261109 ZJH 新统计项的 id：c + 8 位十六进制随机串，与方案里的统计项、规格键都不撞

// ---- 撤销用（Solution::applySnapshotStep）----
void cpkStripForStructure(QJsonObject* pSolutionJson);   // 20261109 ZJH 方案 JSON 去掉两个 CPK 键（顶层 cpkSpecs、各工位 cpkItems）：比结构时不算
// 20261109 ZJH 只差参数（及 CPK）的一步：from → to 改过的 CPK 键套到 cur（顶层规格表、按名字认的工位统计项；cur 里已没有的工位跳过）
void applyCpkStep(Solution& cur, const Solution& from, const Solution& to);

}   // namespace quartz::vision
