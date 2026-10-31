#pragma once
// 20260928 ZJH ⑤b 逐个检测（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R5 / R7）：
// 引擎逐个执行用到的三个纯函数——源的「第 i 个视图」、区内节点 N 条报告的合并、N 个结果按声明写回主表。
// 单独成文件：FlowEngine::run 只管流程（什么时候展开、每一个怎么隔离、停止 / 截止 / 单跑），数据怎么合并在这里一处说清、单独可测
#include "FieldDesc.h"
#include "FlowEngine.h"   // NodeReport
#include "ResultTable.h"

#include <QHash>
#include <QPointF>   // 20260928 ZJH ⑤b P3a：各个的件位置（x = 列、y = 行，与 OverlayItem 同口径）
#include <QString>
#include <QVariantList>
#include <QVector>

#include <HalconCpp.h>

namespace quartz::vision {

// 20260928 ZJH 区内一个节点在第 i 个里留下的东西（跑完那一个就从隔离表里快照出来）
struct InstanceSnap {
    QHash<QString, QVariantList> mapScalars;                   // 这一个里真写过的标量：字段名 → 值（开跑前区内节点的旧键已清掉，在的都是这一个写的）
    abi::ToolStatus              status = abi::ToolStatus::Ok;  // 这一个的状态
    QString                      strErr;                       // 这一个的原因（补 NaN 检查项时写进 note）
};

// 20260928 ZJH 源这一件找到几个：rows 的长度（R5：N 以 rows 为准，bases 等长）。没有 rows 键返回 -1（源没跑出结果）
int instanceCountOf(const abi::ResultTable& table, const QString& strSource);

// 20260928 ZJH 在第 i 个的隔离表 ti 上写源的「第 i 个视图」（instanceViewFields：row ← rows[i]…；坐标系 base ← bases[i]；形变的 hom 写空）。
// 区内节点按节点名读源的 row / col / angle（位置修正、几何运算、像素转物理）就拿到第 i 个。
// 返回假 = 第 i 个的位姿无效（六元组缺 / 含 NaN，形变透视档 w≈0 那种）：区内节点这一个记「位姿无效」、不跑；*pHom 只在返回真时写
bool writeInstanceView(abi::ResultTable& ti, const abi::ResultTable& t0, const QString& strSource, const QString& strType, int i,
                       HalconCpp::HHomMat2D* pHom);

// 20260928 ZJH N 条报告合并成一条（R7）：状态全序 Aborted > Failed > ConfigError > BadInput > NotFound > Timeout > Ok，
// 全部是跳过才记跳过（保留第一条的原因）；原因取**第一个出错的**「#k 原因；另有 m 个出错」（k 从 1 起），每一个都出同一个错的（与个无关）不加序号；
// 超时写中文、不露引擎截止分支的 "deadline passed"；耗时求和
// 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式，原因里的序号写「k 号穴」（instanceTagText）
NodeReport mergeInstanceReports(const QString& strNode, const QVector<NodeReport>& vecPer, bool bCavity = false);

// 20260928 ZJH ⑤b P5a（R9）：源这一件是不是固定穴位模式——表里有 <源>.cavityFilled 且非空。*pFilled = 各穴有没有料（无效值算空）
bool cavityModeOf(const abi::ResultTable& table, const QString& strSource, QVector<bool>* pFilled);

// 20260928 ZJH 区内节点 N 个的快照按声明写回主表（R7，调用方先 removeNode 清掉主表里它上一轮的键）：
//   · 声明单值的标量 → 长度 N 的列表（each 轴）；这一个没写 → 占位：声明数值写 NaN，Bool / 文本 / 其它写无效 QVariant；
//   · 有轴的列表 → 各个首尾相接；同一个里同轴的列表先补齐到等长（补元素占位）；另写 <节点>.seg_<轴> = 各个的段长；
//   · 无轴载荷（剖面、边候选、直方图…）与没声明的键 → 不拼，只留一个：第一个不合格且有载荷的个，否则第一个有载荷的；另写 <节点>.payloadInst；
//   · items → 首尾相接，逐条盖 inst；**没跑成且一项都没出**的个按同节点出过的（名, 来源）补 NaN 项（ok 假、note 写原因，Ruling ⑤b-w）；
//   · overlay → 首尾相接；skipped / branch / sourceText → 单值（取第一个写了的）；
//   · ok 单值口径（Ruling ⑤b-h）：所有个都没写 ok 且状态都是 Ok / 跳过 → ok、oks 都不写；否则 ok = 每一个「状态 Ok 且写了 ok 且为真」的与（缺了算假），
//     oks（each 轴）是逐个的同一判据。坐标系与图不在快照里，不写回
// 20260928 ZJH ⑤b P3a：vecAnchor = 各个的件位置（源给的 rows / cols；缺或 NaN = 不知道）。检查项盖上这一个的位置（r / c，事后对得回）；
// 节点画了东西时给每一个补一个序号标签「#k」——放在这一个图形外框的左上角，这一个没画东西就放在件位置；颜色按这一个的结论（R7 / R12）
// 20260928 ZJH ⑤b P4（Ruling ⑤b-ae）：跳过的个与跑了的混着（只跑第 k 个时其余个）——跳过的不进 ok 的与、oks 该位写无效占位、不补序号标签
// 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式——检查项另盖 cav（界面写「k 号穴」），序号标签写「k 号穴」
void writeBackInstances(abi::ResultTable& table, const QString& strNode, const QVector<abi::FieldDesc>& vecDecl,
                        const QVector<InstanceSnap>& vecSnap, const QVector<QPointF>& vecAnchor = {}, bool bCavity = false);

}   // namespace quartz::vision
