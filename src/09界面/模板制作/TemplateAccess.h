#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T3：模板制作页条目的读写（设计 §4）。一条条目的「建模键」与「查找期键」从方案里读出来、写回去。
//
// 三种存法，各有一条不变式要守：
//   · 单份（形状匹配单模板、灰度、形变）：键就是节点参数。
//   · 多模板形状匹配：第 i 份住在 templates 那串 JSON 里；节点的平键（refImage / modelRoi / maskFile / clutterFile）是
//     **编辑缓冲**——写第 i 份时，平键此刻属于第 i 份（flatOwnerIndex）就同批跟上，否则一个字不碰。不跟上的话，
//     工作台下一次镜像就把旧缓冲写回第 i 份，刚生效的模板被悄悄改回去（09-25 那次事故的同一个机制）。
//   · BV 粗定位：不分品种 = 节点顶层键；按品种 = products 里那一槽，经 BvTemplateEditor（selectTarget → 改缓冲 → mirror）
//     写，editSlot 记账与跨键校验都走它那一套，不绕过。
// 一次写 = 一批 Solution::setParams（BV 按品种由编辑器自己分批，审计合成一条由调用方给说法）。
// 读一律取「有效值」：写过的用写的，没写过的用规格缺省——版本快照与「线上是哪一版」都靠它比，缺键不能当成另一个值。
// ============================================================================
#include "TemplateEntries.h"   // TemplateEntry
#include "TrainKinds.h"        // TrainKeys

#include <QString>
#include <QVariant>
#include <QVariantMap>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 方案（工位、流程、节点参数），这里只用前置声明
class ToolRegistry;  // 20261031 ZJH 算子注册表（查参数规格与缺省值），只用前置声明
}

namespace quartz::ui {

class BvTemplateEditor;   // BV 按品种模板的编辑器（组合根配好钩子）

// 20261011 ZJH 条目的建模键当前值（多模板 = 那一份的 name / refImage / modelRoi / maskFile / clutterFile / origin）。读不到（节点没了）交回空表
QVariantMap readEntryModel(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261011 ZJH Q3-T2：一份建模键训练过没有——参考图非空，或只给了模型文件且读得到（Q2c 评审 F9：复用别处训好的模型）。
// 模板制作页与 A 面模板状态共用这一个判法，两处不会一处说「v2」一处说「未训练」
bool isModelTrained(const QVariantMap& model, const QString& strRecipesDir);
// 20261023 ZJH P2-f1 某工位某节点的模板训过没有（装配向导第 3 步标定开始门问的；判法同上，只读方案、一般不碰盘）：
// 清单里这个节点的几份（多模板、BV 按 nProduct 那个品种的槽；-1 = 按方案里第一个装配工位的当前品种）有一份训过就算，那个品种下没有那份的不算；
// 清单里没有这个节点（不是要训练的节点 / 工位或节点不在）交回真——不拦，找不到由标定走位自己报
bool isNodeTrained(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                   int nProduct, const QString& strRecipesDir);
// 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条「没训练也能开线」）：方案里还没训练的模板类工具（形状 / 灰度 / 形变匹配这一类，TrainKind::Template），
// 写成「工位/节点」、按清单顺序、同一节点只写一次；一个节点的几份有一份训过就不算；停用的节点不算（引擎跳过它，不会判 NG）
QStringList untrainedTemplateNodes(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir);
// 20261102 ZJH 第 1 刀 A10：按路径读一份配方（老的整份方案或配方都认；不切过去、不报警、不记审计），列出里面没训练的模板类工具——
// 换型确认窗之前用（同 untrainedTemplateNodes 的判法）。读不进交回空表，原因写进 pErr
QStringList untrainedTemplateNodesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir,
                                           QString* pErr = nullptr);
// 20261011 ZJH 条目的查找期键当前值（BV 按品种 = 那一槽的；其余 = 节点的）
QVariantMap readEntryLive(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261011 ZJH 判「找到」的门限：门限键当前值的最大者（形状匹配 = max(minScore, scoreMin)；BV = 那一槽的 acceptScore）
double passThreshold(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261011 ZJH 写建模键（只写 model 里给了的键）。strAuditTo 非空 = 整批记一条审计（「模板生效 v3 …」）。
// pBv 只在 BV 按品种时用到（空 = 做不了，返回假并说明）。失败时方案按已写的为准、*pErr 说原因
bool writeEntryModel(vision::Solution* pSol, const vision::ToolRegistry& registry, BvTemplateEditor* pBv, const TemplateEntry& e,
                     const QVariantMap& model, const QString& strAuditTo, QString* pErr);
// 20261011 ZJH 写一个查找期键（改了就生效、逐键审计）
bool writeEntryLive(vision::Solution* pSol, const vision::ToolRegistry& registry, BvTemplateEditor* pBv, const TemplateEntry& e,
                    const QString& strKey, const QVariant& value, QString* pErr);
// 20261011 ZJH 多模板那一份在建模快照里用的键（与 TemplateItem 字段一一对应）
QStringList templateItemModelKeys();
// 20261011 ZJH Q2c 评审 F6：离线评估写模型的临时目录（按进程分开；控制器析构时删）
QString templateEvalTempDir();
// 20261011 ZJH Q2c-T8：评估用的节点参数覆盖——把 model（线上或候选的建模键）放到节点该放的位置，查找门限压到 dFloor（拿得到低分），
// 并让节点只用这一份：多模板 = 这一份启用、其余停用；BV = 限定品种与槽（product / candStart / candEnd）。交给 prepareEvalFlow 的 overrides
QVariantMap evalOverrides(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QVariantMap& model, double dFloor);
// 20261011 ZJH Q2c-T8：多模板删掉第 i 份（至少留一份；平键属于它时改认第一份）
bool removeTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, QString* pErr);
// 20261011 ZJH Q2c-T8：形状匹配新增一份停用的空模板（单份节点先把现有那份收成第一份），交回新那一份的下标；停用 = 产线不训它、不受影响
int addTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, QString* pErr);

}   // namespace quartz::ui
