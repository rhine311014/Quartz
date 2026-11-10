#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §3、§4）：能力计算与取值的**纯函数**层。
//   · 能力计算复用 SpcMath（computeLimits + computeCapability），不另写公式：时间段统计的中心一律取这段的均值——
//     computeLimits 交回的中心线就是这段数据自己的均值，于是 Cpk（组内 σ = MR̄/d₂）与 Ppk（整体 σ，n−1）只差 σ 的口径；
//     单侧规格照 SpcMath 的单边口径（只算有的那一侧）；
//   · 取值：记录库 runs.items 的 JSON（键 n 节点、i 名、v 值，v 为 null 跳过）与运行时的检查项（值不是有限数跳过）同一口径——
//     节点 + 检查项名都对上才算；同一项在一件里出现几次（分穴 / 逐个检测）全部按出现先后合并（设计 §3「P1 先合并全部穴位」）。
// 本文件不碰部件、不碰数据库；用例 TestCpk.cpp
// ============================================================================
#include "CheckItem.h"   // 20261109 ZJH 运行时的检查项（abi::CheckItem）
#include "CpkConfig.h"   // 20261109 ZJH 统计项与规格（vision::CpkItem / CpkSpec）

#include <QMap>      // 20261109 ZJH P2：随件落盘的数
#include <QString>
#include <QVector>
#include <atomic>
#include <functional>

namespace quartz::ui {

constexpr int kCpkMinSamples = 30;        // 20261109 ZJH 少于这么多个值：状态写「样本少」（数字照出、灰色、不标红）
constexpr int kCpkDefaultLastN = 125;     // 20261109 ZJH 页签范围「最近 N 件」的缺省 N
constexpr int kCpkMaxRows = 200000;       // 20261109 ZJH 一次最多读这么多件，超了截断并明说（设计 §4）

// 20261109 ZJH 一行的状态（先后即判定优先级：没数据 → 未填规格 → 规格无效 → 样本少 → 低于门槛 / 达标）
enum class CpkStatus { NoData, NoSpec, BadSpec, FewSamples, BelowTarget, Ok };

// 20261109 ZJH 一条统计项一段数据的能力数字（bHas* 为假的不显示）
struct CpkResult {
    int    n = 0;                    // 20261109 ZJH 参与计算的值的个数
    double dMean = 0.0;              // 20261109 ZJH 均值（也是 Cp/Cpk 与 Pp/Ppk 共用的中心）
    double dSigmaWithin = 0.0;       // 20261109 ZJH 组内 σ = MR̄/d₂（n < 2 时为 0）
    double dSigmaOverall = 0.0;      // 20261109 ZJH 整体 σ（样本标准差，n−1；n < 2 时为 0）
    bool   bHasCp = false;   double dCp = 0.0;    // 20261109 ZJH Cp：两侧规格都有、组内 σ > 0 才算
    bool   bHasCpk = false;  double dCpk = 0.0;   // 20261109 ZJH Cpk：组内 σ > 0、至少一侧规格
    bool   bHasPp = false;   double dPp = 0.0;    // 20261109 ZJH Pp：两侧规格都有、整体 σ > 0
    bool   bHasPpk = false;  double dPpk = 0.0;   // 20261109 ZJH Ppk：整体 σ > 0、至少一侧规格
    bool   bOneSided = false;        // 20261109 ZJH 只填了一侧规格（Cpk / Ppk 是单边值）
    double dMin = 0.0;               // 20261109 ZJH 最小值（n = 0 时为 0）
    double dMax = 0.0;               // 20261109 ZJH 最大值
    int    nOutOfSpec = 0;           // 20261109 ZJH 超规格的个数（等于限值不算超）
    CpkStatus eStatus = CpkStatus::NoData;   // 20261109 ZJH 状态
};

// 20261109 ZJH 一段值 + 规格 → 能力数字与状态。非有限值（NaN / 无穷）不参与。
// σ = 0（常数序列）时 Cpk / Ppk 不显示：全部在规格内算达标、有超规格的算低于门槛（σ → 0 时 Cpk 趋于 ±∞）
CpkResult computeCpk(const QVector<double>& vecValues, const vision::CpkSpec& spec);
QString cpkStatusText(CpkStatus eStatus);   // 20261109 ZJH 状态的界面文字（达标 / 低于门槛 / 样本少 / 未填规格 / 规格无效 / 没有数据）

// 20261109 ZJH 一个可加的取值（设置页「添加」下拉的候选）。P1 只有见过的检查项；P2 起加种类：工具字段（节点的数值输出）、对位结果键
struct CpkSeenItem {
    QString strNode;   // 20261109 ZJH 节点名（对位键为空）
    QString strItem;   // 20261109 ZJH 检查项名 / 工具字段名 / 对位键（asm.dx 之类）
    QString strUnit;   // 20261109 ZJH 单位（可空）
    vision::CpkKind eKind = vision::CpkKind::CheckItem;   // 20261109 ZJH P2：种类（缺省检查项：P1 的写法照旧）
    QString strDisplay;   // 20261109 ZJH P2：下拉里显示的字（空 = 按「节点 · 项」拼；工具字段带字段显示名、对位键带键的显示名）
    // 20261109 ZJH 种类 + 节点 + 名认同一项（工具字段与同名检查项不是一回事）
    bool operator==(const CpkSeenItem& o) const { return eKind == o.eKind && strNode == o.strNode && strItem == o.strItem; }
};
// 20261109 ZJH 把 vecFrom 里没有的并进 *pInto（保持先后）
void cpkMergeSeen(QVector<CpkSeenItem>* pInto, const QVector<CpkSeenItem>& vecFrom);

// 20261109 ZJH 一件的 runs.items JSON → 各统计项在这一件里的值：交回与 vecItems 平行（第 i 个 = 第 i 条统计项的值，按出现先后；没有 = 空）。
// 只有检查项类统计项会有值（工具字段 / 对位 P2 起）。pSeen 非空时顺带收这一件里出现的检查项（去重，按先后）。JSON 坏了交回全空
QVector<QVector<double>> cpkValuesOfItemsJson(const QString& strItemsJson, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen = nullptr);
// 20261109 ZJH 同上，来源换成运行时的检查项（来一件加一件那一路）；值不是有限数跳过（与库里 null 同口径）
QVector<QVector<double>> cpkValuesOfCheckItems(const QVector<abi::CheckItem>& vecChecks, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen = nullptr);

// ---- 20261109 ZJH CPK 统计 P2：三类统计项一起取值（检查项从 items、工具字段与对位结果从 vals）----
// 一件的 runs.vals JSON（{键: 值}，null 跳过）→ 工具字段（键 = 节点.字段）/ 对位结果（键 = asm.*）类统计项的值；检查项类不给值。JSON 坏了 / 空交回全空
QVector<QVector<double>> cpkValuesOfValsJson(const QString& strValsJson, const QVector<vision::CpkItem>& vecItems);
// 20261109 ZJH 同上，来源换成运行时的随件落盘的数（RecordView::mapVals）；值不是有限数跳过
QVector<QVector<double>> cpkValuesOfVals(const QMap<QString, double>& mapVals, const QVector<vision::CpkItem>& vecItems);
// 20261109 ZJH 一行库记录：items 与 vals 两路合起来（第 i 个 = 第 i 条统计项的值；种类各取各的）。pSeen 收 items 里见过的检查项
QVector<QVector<double>> cpkValuesOfRow(const QString& strItemsJson, const QString& strValsJson, const QVector<vision::CpkItem>& vecItems, QVector<CpkSeenItem>* pSeen = nullptr);
// 20261109 ZJH 运行时的一件：检查项 + 随件落盘的数合起来（同 cpkValuesOfRow 的口径）
QVector<QVector<double>> cpkValuesOfRecord(const QVector<abi::CheckItem>& vecChecks, const QMap<QString, double>& mapVals, const QVector<vision::CpkItem>& vecItems,
                                           QVector<CpkSeenItem>* pSeen = nullptr);

// 20261109 ZJH 一件：时刻 + 各统计项的值（与请求里的统计项平行）
struct CpkPart {
    qint64 nTsMs = 0;                    // 20261109 ZJH 墙钟毫秒（库里 ts_ms；运行时 = 记录发布那一刻 RecordView::nWallMs，没有时 = 收到那一刻）
    quint64 nRunSeq = 0;                 // 20261109 ZJH P2：运行序号（库里 run_seq；与时刻一起认件：回填与来件交界去重）
    QVector<QVector<double>> vecValues;  // 20261109 ZJH 第 i 个 = 第 i 条统计项在这一件里的值
    // 20261109 ZJH P3：库里这一行的件号、判定、配方（统计页的配方下拉按读回来的件收；P4 明细导出「时间、件号、工位、配方、值、OK」也要）。运行时的件不填
    quint64 nPartNo = 0;                 // 20261109 ZJH 件号（库里 part_no；真相机恒 0，回放才递增）
    bool bOk = false;                    // 20261109 ZJH 这一件的工位判定（库里 ok）
    QString strRecipe;                   // 20261109 ZJH 这一件装配时的配方名（库里 recipe）
};

// 20261109 ZJH 读记录库的请求（后台线程上用；按值拷进去）
struct CpkFetchRequest {
    QString strStation;                    // 20261109 ZJH 工位
    QVector<vision::CpkItem> vecItems;     // 20261109 ZJH 这个工位的统计项（交回的值与它平行）
    qint64 nFromMs = 0;                    // 20261109 ZJH 起（含，墙钟毫秒；0 = 不限）
    qint64 nToMs = 0;                      // 20261109 ZJH 止（含；0 = 不限）——回填时取「发出请求那一刻」，之后的件由运行时一路补
    int nLastN = 0;                        // 20261109 ZJH > 0 = 只要（时间范围里）最近 N 件
    int nMaxRows = kCpkMaxRows;            // 20261109 ZJH 最多读几件（超了截断：留最近的）
    // 20261109 ZJH P2：只要这个配方的件（runs.recipe 列 = 装配时的方案名 = 分层方案的配方名；空 = 不筛）。P3 统计页按配方筛用
    QString strRecipe;
};

// 20261109 ZJH 读记录库的结果
struct CpkFetchResult {
    bool bOk = false;                    // 20261109 ZJH 读成了（库不在 / 打不开 / 查询失败为假）
    QString strError;                    // 20261109 ZJH 读不成的原因
    QVector<CpkPart> vecParts;           // 20261109 ZJH 逐件，时间升序
    bool bTruncated = false;             // 20261109 ZJH 超了上限、只留了最近的那些
    QVector<CpkSeenItem> vecSeen;        // 20261109 ZJH 这些件里出现过的检查项（设置页的候选）
};

// 20261109 ZJH 读记录库的函数（组合根注入：界面层看不见 10应用 的存储；在后台线程上调，bCancel 置位要尽快交回）
using CpkFetchFn = std::function<CpkFetchResult(const CpkFetchRequest& req, const std::atomic_bool& bCancel)>;

}   // namespace quartz::ui
