#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T3：模板制作页条目的读写（设计 §4）。一条条目的「建模键」与「查找期键」从方案里读出来、写回去。
//
// 两种存法，各有一条不变式要守：
//   · 单份（形状匹配单模板、灰度、形变）：键就是节点参数。
//   · 多模板形状匹配：第 i 份住在 templates 那串 JSON 里；节点的平键（refImage / modelRoi / maskFile / clutterFile）是
//     **编辑缓冲**——写第 i 份时，平键此刻属于第 i 份（flatOwnerIndex）就同批跟上，否则一个字不碰。不跟上的话，
//     工作台下一次镜像就把旧缓冲写回第 i 份，刚生效的模板被悄悄改回去（09-25 那次事故的同一个机制）。
// 一次写 = 一批 Solution::setParams（审计合成一条由调用方给说法）。
// 20261102 ZJH U2 删 BV：BV 粗定位按品种那一种存法（经 BV 模板编辑器写品种槽）随 BV 一起删了。
// 读一律取「有效值」：写过的用写的，没写过的用规格缺省——版本快照与「线上是哪一版」都靠它比，缺键不能当成另一个值。
// ============================================================================
#include "TemplateEntries.h"   // TemplateEntry
#include "TemplateList.h"      // 20261112 ZJH 走查 D 回滚修：TemplateItem（commitTemplateList / templateItemModel）
#include "TemplateVersions.h"  // 20261112 ZJH 走查 D：versionRevertRefusal 的参数类型
#include "TrainKinds.h"        // TrainKeys

#include <QHash>      // 20261106 ZJH 现场简化 P4：trainedNodeMap
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <functional>   // 20261111 ZJH S3c：addTemplateItem 的取名回调

namespace quartz::vision {
class Solution;  // 20261031 ZJH 方案（工位、流程、节点参数），这里只用前置声明
class ToolRegistry;  // 20261031 ZJH 算子注册表（查参数规格与缺省值），只用前置声明
}

namespace quartz::ui {

// 20261011 ZJH 条目的建模键当前值（多模板 = 那一份的 name / refImage / modelRoi / maskFile / clutterFile / origin）。读不到（节点没了）交回空表
QVariantMap readEntryModel(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261011 ZJH Q3-T2：一份建模键训练过没有——参考图非空，或只给了模型文件且读得到（Q2c 评审 F9：复用别处训好的模型）。
// 模板制作页与 A 面模板状态共用这一个判法，两处不会一处说「v2」一处说「未训练」
bool isModelTrained(const QVariantMap& model, const QString& strRecipesDir);
// 20261023 ZJH P2-f1 某工位某节点的模板训过没有（装配向导第 3 步标定开始门问的；判法同上，只读方案、一般不碰盘）：
// 清单里这个节点的几份（多模板逐份）有一份训过就算；
// 清单里没有这个节点（不是要训练的节点 / 工位或节点不在）交回真——不拦，找不到由标定走位自己报
// 20261102 ZJH U2 删 BV：去掉按哪个品种认的参数（没有品种维度了）
bool isNodeTrained(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                   const QString& strRecipesDir);
// 20261106 ZJH 现场简化 P4：上面同一个判法一次算全方案——「工位|节点」→ 训过没有（只收清单里列着的节点；查不到的按 isNodeTrained 口径当训过）。
// PLC 发标定前在轮询线程上核 Mark 训没训，不能碰方案：组合根在界面线程用它算一份缓存（isNodeTrained 也走它，两处不会说法不一）
QHash<QString, bool> trainedNodeMap(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir);
// 20261106 ZJH trainedNodeMap 的键：「工位|节点」
QString trainedNodeKey(const QString& strStation, const QString& strNode);
// 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条「没训练也能开线」）：方案里还没训练的模板类工具（形状 / 灰度 / 形变匹配这一类，TrainKind::Template），
// 写成「工位/节点」、按清单顺序、同一节点只写一次；一个节点的几份有一份训过就不算；停用的节点不算（引擎跳过它，不会判 NG）。
QStringList untrainedTemplateNodes(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir);
// 20261112 ZJH P1b I4 / P1c S1：另一类——多模板节点里「启用着却没有参考图」的份（老方案 / 导入 / 手改清单；缺 on 键按启用；停用的份、停用的节点不算）。
// 产线装参数时整个节点失败（「模板「X」训练失败：refImage 为空」），线根本开不起来——不是上面那一类的「会一直判 NG」（能开线、一直 NG），所以单列：
// 即使同一节点另一份训过也要报，写成「工位/节点（模板「X」启用着，但没训练）」（几份用顿号连起来），开线 / 换型前就说清哪个工位、哪个节点、哪份模板，调用处不给「仍然」
QStringList enabledUntrainedTemplates(const vision::Solution& sol, const vision::ToolRegistry& registry);
// 20261112 ZJH P1c S1：同上，按路径读一份配方（不切过去、不报警、不记审计）；读不进交回空表、原因写进 pErr
QStringList enabledUntrainedTemplatesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir, QString* pErr = nullptr);
// 20261112 ZJH 遗留修 2：把方案里「启用着却没训练」的多模板份全部停用（与 enabledUntrainedTemplates 同一判法）；交回停用了几份，写不进交回 -1（原因进 pErr）
int disableEnabledUntrainedTemplates(vision::Solution* pSol, const vision::ToolRegistry& registry, QString* pErr = nullptr);
// 20261112 ZJH 遗留修 2：同上，按路径对一份配方做（读进临时方案 → 停用 → 存回原文件，不切过去）。换型被这些份拦住时的出路：停用后换过去，再训练、再启用。
// 交回停用了几份；读不进 / 写不进 / 存不下交回 -1（原因进 pErr）
int disableEnabledUntrainedTemplatesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir, QString* pErr = nullptr);
// 20261102 ZJH 第 1 刀 A10：按路径读一份配方（老的整份方案或配方都认；不切过去、不报警、不记审计），列出里面没训练的模板类工具——
// 换型确认窗之前用（同 untrainedTemplateNodes 的判法）。读不进交回空表，原因写进 pErr
QStringList untrainedTemplateNodesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir,
                                           QString* pErr = nullptr);
// 20261102 ZJH 条目的查找期键当前值（节点的；多模板的查找期键归整个节点）
QVariantMap readEntryLive(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261102 ZJH 判「找到」的门限：门限键当前值的最大者（形状匹配 = max(minScore, scoreMin)）
double passThreshold(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e);
// 20261011 ZJH 写建模键（只写 model 里给了的键）。strAuditTo 非空 = 整批记一条审计（「模板生效 v3 …」）。
// 失败时方案按已写的为准、*pErr 说原因（20261102 ZJH U2 删 BV：去掉 BV 模板编辑器参数）
bool writeEntryModel(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e,
                     const QVariantMap& model, const QString& strAuditTo, QString* pErr);
// 20261011 ZJH 写一个查找期键（改了就生效、逐键审计）
bool writeEntryLive(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e,
                    const QString& strKey, const QVariant& value, QString* pErr);
// 20261111 ZJH 用户 11-11：写节点的「逐个检测」（专家档开关）。模板页右栏只给「就地打开」的小按钮、不列这一行（整页右栏下面的参数面板有），
// 所以它不进查找期键表；只放行查找期键里有「查找个数」（三种匹配）且规格里有这个键的节点
bool writeEntryPerInstance(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, bool bOn, QString* pErr);
// 20261011 ZJH 多模板那一份在建模快照里用的键（与 TemplateItem 字段一一对应）
QStringList templateItemModelKeys();
// 20261011 ZJH Q2c 评审 F6：离线评估写模型的临时目录（按进程分开；控制器析构时删）
QString templateEvalTempDir();
// 20261011 ZJH Q2c-T8：评估用的节点参数覆盖——把 model（线上或候选的建模键）放到节点该放的位置，查找门限压到 dFloor（拿得到低分），
// 并让节点只用这一份：多模板 = 这一份启用、其余停用。交给 prepareEvalFlow 的 overrides
QVariantMap evalOverrides(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QVariantMap& model, double dFloor);
// 20261011 ZJH Q2c-T8：多模板删掉第 i 份（至少留一份；平键属于它时改认第一份）
bool removeTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, QString* pErr);
// 20261011 ZJH Q2c-T8：形状匹配新增一份停用的空模板（单份节点先把现有那份收成第一份），交回新那一份的下标；停用 = 产线不训它、不受影响
// 20261112 ZJH 走查 D 回滚修：pvecPlan 非空时把算好的新清单交出来；bPlanOnly 真 = 只算不写（方案一个字不动，返回值同样是新那一份的下标）——
// 单模板转清单要先迁版本清单、后写方案，写方案失败再把清单迁回，这样失败路径上方案从没被写过（不需要「回滚写」，撤销栈的基线不会被弄乱）
int addTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, QString* pErr,
                    const std::function<bool(const QString&)>& fnNameTaken = nullptr, QVector<TemplateItem>* pvecPlan = nullptr, bool bPlanOnly = false);
// 20261112 ZJH 把 addTemplateItem 算好的清单写进方案（一批 setParams，审计记「新增模板」，穴位指纹顺带换）。失败交回假、*pErr 说原因
bool commitTemplateList(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                        const QVector<TemplateItem>& vec, QString* pErr);
// 20261112 ZJH 一份模板的建模键快照（refImage / modelRoi / maskFile / clutterFile，设过原点才有 origin）——与 readEntryModel 读多模板那一份同一个结果
QVariantMap templateItemModel(const TemplateItem& item);
// 20261111 ZJH S3（节点设置窗口退役：多模板的改名 / 启停搬进模板页）：多模板里的这一份改名。名字非空、不与别的份重名、不是 HALCON 保留词（同 validateList 的既有规则，
// 提前到这里拦、不让坏名字写进方案）；只改名字：参考图 / 模型框 / 掩模 / 负区域 / 启用状态一概不碰；审计记一条。不是多模板的一份 / 节点没了 / 名字不合规交回假、*pErr 说原因
bool renameTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QString& strNewName, QString* pErr);
// 20261111 ZJH S3：多模板里的这一份启用 / 停用（停用 = 产线不训它、不查它；清单里照旧列着）。只改启用状态；审计记一条。失败条件同 renameTemplateItem
// 20261112 ZJH 用户走查现象 C：**没训练过（没有参考图）的一份不能启用**——启用它产线整个节点装参数就失败（「模板「X」训练失败：refImage 为空」）。
// 要启用且这一份没有参考图时拒绝（方案不变、不登记撤销、*pErr 写 untrainedEnableWhy）；训练通过时由 writeEntryModel 一并写启用，不走这里；停用任何一份都不拦
bool setTemplateEnabled(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, bool bOn, QString* pErr);
// 20261112 ZJH 上面拒绝的原因（页面灰掉启用勾时的悬停说明也用这一句，两处说法一致）
QString untrainedEnableWhy();
// 20261112 ZJH 走查 D：这一版能不能撤回到。空 = 能；非空 = 不能的原因。版本带着时期标记（单模板时期 / 多模板时期：转换前后建模键的写法不同、整套键 ↔ 一份 5 个键，
// 撤回不回去）的拒绝。撤回的访问层入口（控制器的 revertTo）先问它，页面灰掉「撤回到这一版」按钮、悬停写原因也读它，两处说法一致、不能只靠按钮灰掉
QString versionRevertRefusal(const vision::TemplateVersion& version);

}   // namespace quartz::ui
