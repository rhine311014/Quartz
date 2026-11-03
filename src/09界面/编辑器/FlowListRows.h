#pragma once
// 20260914 ZJH M1-T7c：向导视图（FlowListView）的纯逻辑层——把草稿流程按**拓扑序**摊成一张表，每行序号 / 名 / 类型 /
// 最近一轮的结果与耗时（来自 NodeBrief，按节点名合并；没跑到的节点"没有结果"）。
// 拓扑序用 Flow::topoOrder（同层按名字，稳定）；草稿成环（正常操作路径下 connect 已经挡住，防御外部塞进来的）时
// 退回 nodes 的存放顺序，列表不空着。不含任何 QWidget，TestFlowListRows.cpp 离屏钉住
#include "DisplayPack.h"
#include "Flow.h"
#include "ToolStatus.h"

#include <QString>
#include <QStringList>   // 20261104 ZJH S2：直接上游（lstParents）
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 流程清单的一行：一个节点的序号、名字、类型，加上最近一轮的结论
struct FlowListRow {
    int             nIndex = 0;        // 从 1 起的序号（拓扑序）
    QString         strName;           // 20261031 ZJH 节点名（流程内唯一）
    QString         strType;              // 20261031 ZJH 工具类型名，用来查中文名与类别色
    bool            bHasResult = false;   // 最近一轮有没有这个节点的结论（没跑到 = 没有）
    bool            bOk = false;          // 20261031 ZJH 最近一轮判合格与否，只在 bHasResult 为真时有意义
    abi::ToolStatus status = abi::ToolStatus::Ok;  // 20261031 ZJH 最近一轮的执行状态，区分 OK 与各种没量出来
    qint64          nUs = 0;                       // 20261031 ZJH 最近一轮的耗时，单位微秒
    QString         strError;                      // 20261031 ZJH 失败时引擎给的错误说明
    // 20260918 ZJH 用户 09-18 节点勾选：这个节点在流程里是不是启用的。状态为 Skipped 时靠它分清两种情形——
    // 勾掉了（「已停用」）还是这一轮只跑了别的节点（「未重跑」，它上一轮的结论仍然作数）
    bool            bEnabled = true;
    // 20260927 ZJH ④ 条件跳过：跳过原因（Skipped 时分三种说法，原样来自 NodeBrief）与条件节点的结论（放行 / 不放行 + 读到的值）
    vision::SkipReason skipReason = vision::SkipReason::None;
    int             nGate = 0;          // 0 不是条件或没跑；1 放行；2 不放行
    QString         strGateValue;       // 条件读到的值
    // 20260928 ZJH ⑤b P3e：逐个检测的个数与第一个不合格（原样来自 NodeBrief；-1 = 不是逐个的 / 没有）
    int             nInstances = -1;
    int             nFirstNg = -1;      // 20261031 ZJH 第一个不合格实例的下标，0 起
    bool            bCavity = false;    // 20260928 ZJH ⑤b P5a：固定穴位模式（「NG（3 号穴）」），原样来自 NodeBrief
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」，原型 flowList）：列表行要画的「类别」与分支——
    // 父节点不是上一行时缩进一级、标「并列」，上方一行写「和 X 并列，都接在 Y 后面」（行首的 ↳ 由清单画成子项图标）；合流（两个以上的父）回到父里浅的那一级，上方一行点名每个父
    QString         strCategory;        // 20261104 ZJH 类别名（ToolCatalog::categoryName，目录里没有的类型是「其它」）
    int             nIndent = 0;        // 20261104 ZJH 缩进级数：0 = 最外层；封顶 kFlowListMaxIndent
    bool            bBranch = false;    // 20261104 ZJH 并列分支：唯一的父节点不是上一行（缩进、标「并列」）
    bool            bMerge = false;     // 20261104 ZJH 合流：排在前面的父有两个以上
    QStringList     lstParents;         // 20261104 ZJH 直接上游（流程里有的、去重、不含自己；排在前面的按清单顺序在前）
    QString         strSibling;         // 20261104 ZJH 并列的那个：同一个父、排在它前面、离它最近的一行（没有 = 空）
    QString         strLink;            // 20261104 ZJH 上方那一行的字（空 = 不画；不带行首箭头，箭头是图标）
};

// 20261104 ZJH S2：列表行最多缩几级（左栏只有 3 列宽，再深名字就没地方了）
constexpr int kFlowListMaxIndent = 3;

// 20261031 ZJH 把草稿流程按拓扑序摊成行表，并按节点名合并最近一轮的简报
// 20261104 ZJH S2：同时填类别、缩进、并列 / 合流与上方那一行的字（只认排在前面的父：成环退回存放顺序时排在后面的父说不清，不说）
QVector<FlowListRow> flowListRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs);
// 20261104 ZJH S2：列表行的「一行结果」——结果词；要人管（红档）且算子写了原因时补「 · 原因第一行」（与整页右栏「最近一次」同一口径）
QString flowRowLineText(const FlowListRow& row);
// 20260914 ZJH 结果列文字：没结果「—」；跑完且 Ok 档按 bOk 给「OK/NG」；其它状态给中文（未找到/输入错/配置错/失败/超时/已停止）
// 20260927 ZJH ④：条件节点写「放行 · X」/「不放行 · X」/「落空」；跳过按原因写「已停用 / 沿用上次 / 不适用」
QString flowRowResultText(const FlowListRow& row);
// 20260925 ZJH A5c：**一个节点这一轮的状态该怎么说**——流程清单与画布卡片共用这一份。
// 原先卡片把 status 非 Ok 的一律画成红色「NG」，而同屏清单写的是「配置错 / 已停止」——
// 同一个节点两处说法不一样，而「NG」（量出来超差）与「配置错」（根本没量）是完全不同的两件事，处置也不同。
// bEnabled 只在 Skipped 时有用：勾掉的说「已停用」，这一轮没轮到的说「沿用上次」（④ 起，原「未重跑」）
QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled);
// 20260927 ZJH ④ 条件跳过：跳过按引擎给的原因固定三个词——已停用（用户勾掉）/ 沿用上次（单跑时跑的是别的节点）/
// 不适用（条件没放行，这一支本件不跑）。原因为 None（老简报、或卡片被勾掉而简报还是旧的）时退回按 bEnabled 分
QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled, vision::SkipReason reason);
// 20260927 ZJH ④：条件节点这一件的结论——放行 / 不放行（后缀「 · 读到的值」）；跑成了却被判了不合格（落空）写「落空」。
// 条件不写 ok，bOk 恒真——只看 bOk 会把关着的「是反面」画成绿色 OK，操作员读成「是反面」（产品评审）
QString gateStatusText(int nGate, bool bOk, const QString& strValue);
// 20260914 ZJH 耗时列文字：没结果「—」；否则「0.2 ms」（一位小数）
QString flowRowTimeText(const FlowListRow& row);

// 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：逐个检测在画布卡片 / 流程清单上的几句话，卡片与清单共用这一处（同 nodeStatusText 的理由）。
// 耗时带个数「6 个 · 72.0 ms」（nInstances < 0 = 不是逐个的，只写耗时，与原来一样）
QString nodeTimeText(qint64 nUs, int nInstances);
// 状态词带第一个不合格的序号「NG（#3）」（nFirstNg 0 起；< 0 原样返回）
// 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式，写「NG（3 号穴）」（写法见 abi::instanceTagText）
QString ngWithInstance(const QString& strWord, int nFirstNg, bool bCavity = false);
// 源卡片徽标「逐个 ×6」；还没跑、个数不知道写「逐个」
QString instanceSourceBadge(int nFound);
// 区外框标题「逐个检测：形状匹配（最多 6 个）」；查找个数 0 写「（找全部）」；区有错时补「——没生效，见节点体检」
QString instanceFrameTitle(const QString& strSource, int nMax, bool bValid);

// 20260925 ZJH P1 复查 R5：**结果列该用哪一档颜色**。原先是「Ok 且 bOk 绿，其余一律红」——
// 单跑一个节点，上游全写着「未重跑」却是红字；按停止键之后「已停止」也是红字。红色在这张表里的意思是
// 「这里要人管」，把没轮到的、被叫停的也染红，真正 NG 的那一行就淹在里面了。与画布卡片同一套语义：
//   Ok   —— 跑通且合格
//   Ng   —— 量出来超差（Ok 但 bOk 假）或根本没量出来（未找到/输入错/配置错/失败）：都要人管
//   Warn —— 超时：既不算过也不算废，琥珀
//   Dim  —— 没结果、已停用、未重跑、已停止：没有新结论，次要色
enum class ResultTone { Dim, Ok, Ng, Warn };
// 20261031 ZJH 按一行的结论挑结果列的颜色档
ResultTone flowRowResultTone(const FlowListRow& row);

}
