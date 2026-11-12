// 20261011 ZJH Q2c-T3：模板制作页条目读写。三种存法与各自的不变式见 TemplateAccess.h
#include "TemplateAccess.h"

#include "InstanceRegions.h"  // 20261112 ZJH 走查三：cavityFingerprintMatches / cavityModelFingerprint（改模板清单时顺带把存着的穴位指纹换成现行算法的值）
#include "PathExpand.h"       // 20261011 ZJH Q3-T2：abi::expandEnv（模型文件路径里的环境变量）
#include "RecipeDoc.h"        // 20261102 ZJH 第 1 刀 A10：loadSolutionFile / flowDirOf（按路径读目标配方）
#include "Solution.h"         // vision::Solution / StationDef / FlowNode
#include "TemplateConvert.h"  // 20261112 ZJH 走查 D：versionRevertRefusal 认时期标记
#include "TemplateList.h"     // parseTemplates / serializeTemplates / flatOwnerIndex / validateList
#include "ToolRegistry.h"     // 参数规格

#include <QCoreApplication>   // 界面文字翻译
#include <QCryptographicHash>   // 20261011 ZJH Q2c 评审 F6：临时模型文件按建模参数定名
#include <QDir>
#include <QFile>              // 20261011 ZJH Q3-T2：模型文件在不在
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>          // std::max

namespace quartz::ui {

namespace {

// 20261011 ZJH 统一的失败出口：写原因、交回假
bool failAccess(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
    return false;              // 20261031 ZJH 统一交回假
}
// 20261011 ZJH 找条目的节点（只读）
const vision::FlowNode* entryNodeOf(const vision::Solution& sol, const TemplateEntry& e) {
    const vision::StationDef* pSt = sol.station(e.strStation);  // 20261031 ZJH 条目所在工位
    return pSt ? pSt->flow.node(e.strNode) : nullptr;   // 20261011 ZJH 工位或节点不在：空
}
// 20261011 ZJH 规格缺省
QVariant specDefaultOf(const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    // 20261031 ZJH 逐条规格找这个键
    for (const abi::ParamSpec& s : specs) {
        if (s.strKey == strKey) return s.varDefault;  // 20261031 ZJH 找到就交回它的缺省值
    }
    return QVariant();   // 20261011 ZJH 规格里没有：空
}
// 20261011 ZJH 节点上一个键的有效值：写过用写的，没写过用规格缺省
QVariant nodeEffective(const vision::FlowNode& n, const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    return n.params.contains(strKey) ? n.params.value(strKey) : specDefaultOf(specs, strKey);  // 20261031 ZJH 节点参数里有就用，否则用规格缺省
}
// 20261011 ZJH 节点当前的平键（多模板的编辑缓冲）
TemplateItem flatItemOf(const vision::FlowNode& n, const QVector<abi::ParamSpec>& specs) {
    TemplateItem flat;  // 20261031 ZJH 交回的平键内容
    flat.strRefImage = nodeEffective(n, specs, QStringLiteral("refImage")).toString();  // 20261031 ZJH 参考图
    flat.roiModel = nodeEffective(n, specs, QStringLiteral("modelRoi")).toMap();        // 20261031 ZJH 模型框
    flat.strMaskFile = nodeEffective(n, specs, QStringLiteral("maskFile")).toString();  // 20261031 ZJH 掩模文件
    flat.strClutterFile = nodeEffective(n, specs, QStringLiteral("clutterFile")).toString();  // 20261031 ZJH 负区域文件
    return flat;  // 20261031 ZJH 交回平键
}
// 20261011 ZJH Q2c 评审 F6：离线评估时灰度 / 形变匹配把模型写到哪——进程临时目录下按「条目 + 这套建模参数」定名：
// 同一套参数同一个文件（一批样本只训一次），绝不指回 recipes（产线那份、旧版本那份都不碰；产线生效后照裁定就地重训）
QString evalModelFileOf(const TemplateEntry& e, const QVariantMap& model, const QString& strNow) {
    // 20261031 ZJH 摘要的原料：条目逻辑键加上建模参数的紧凑 JSON
    const QByteArray ba = e.key().toUtf8() + QJsonDocument(QJsonObject::fromVariantMap(model)).toJson(QJsonDocument::Compact);
    // 20261031 ZJH 取 MD5 前 16 位十六进制当文件名
    const QString strHash = QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Md5).toHex().left(16));
    QString strExt = QFileInfo(strNow).suffix();   // 20261011 ZJH 沿用原来的后缀（.ncm / .dfm）
    // 20261031 ZJH 原来没有后缀：灰度匹配用 ncm，形变匹配用 dfm
    if (strExt.isEmpty()) strExt = e.strToolType == QLatin1String("NccMatch") ? QStringLiteral("ncm") : QStringLiteral("dfm");
    const QString strDir = templateEvalTempDir();  // 20261031 ZJH 本进程的评估临时目录
    QDir().mkpath(strDir);  // 20261031 ZJH 目录不在就建出来
    return strDir + QLatin1Char('/') + strHash + QLatin1Char('.') + strExt;  // 20261031 ZJH 交回临时模型文件的完整路径
}
// 20261011 ZJH 一份模板 → 建模快照（与 templateItemModelKeys 一一对应；没设原点不写 origin 键）
QVariantMap itemModelOf(const TemplateItem& it) {
    QVariantMap m;  // 20261031 ZJH 交回的建模快照
    m.insert(QStringLiteral("refImage"), it.strRefImage);  // 20261031 ZJH 参考图
    m.insert(QStringLiteral("modelRoi"), it.roiModel);     // 20261031 ZJH 模型框
    m.insert(QStringLiteral("maskFile"), it.strMaskFile);  // 20261031 ZJH 掩模文件
    m.insert(QStringLiteral("clutterFile"), it.strClutterFile);  // 20261031 ZJH 负区域文件
    // 20261031 ZJH 设过原点才写 origin（含 row 与 col 的表）
    if (it.bHasOrigin) m.insert(QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), it.dOriginRow}, {QStringLiteral("col"), it.dOriginCol}});
    return m;  // 20261031 ZJH 交回快照
}
// 20261112 ZJH 走查三：写模板清单（新增 / 删除 / 改名 / 启停 / 训练某一份）的同一批里，顺带把节点存着的穴位指纹换成现行算法的值。
// 现行算法只算每份已训练模板的参考图 / 模型框 / 原点，名字、启停、单模板与清单写法都不算（见 InstanceRegions.h）；但老算法（整串 templates 进指纹）存下的指纹
// 在这些操作之后一定对不上，穴位页与开线前检查就报「模型改过」。条件三个同时成立才换，真改了模型的照旧留着让体检报：
//   ① 存了指纹，且改之前三代算法之一对得上（本来就过期的不碰）；② 改之后现行算法算出的值与改之前相同（改的不是决定件位置的内容）；③ 存的串与那个值不同（老算法存的）。
// 换的值进同一批 setParams，所以和这次操作同一个撤销步
void carryCavityFp(const vision::FlowNode& node, const vision::ToolRegistry& registry, QVariantMap* pBatch) {
    if (!vision::isInstanceSourceType(node.strType)) return;   // 20261112 ZJH 不是三个匹配：没有穴位指纹
    const QString strStored = node.params.value(QStringLiteral("cavityFp")).toString().trimmed();   // 20261112 ZJH 示教时存的指纹
    if (strStored.isEmpty()) return;   // 20261112 ZJH 没存（手填的穴位 / 没示教）：不碰
    if (!vision::cavityFingerprintMatches(strStored, node.strType, node.params, &registry)) return;   // 20261112 ZJH 改之前就对不上：真过期，不碰
    abi::ParamSet after = node.params;   // 20261112 ZJH 这一批写完之后的参数（先在副本上算）
    for (auto it = pBatch->cbegin(); it != pBatch->cend(); ++it) after.set(it.key(), it.value());   // 20261112 ZJH 套上这一批
    const QString strBefore = vision::cavityModelFingerprint(node.strType, node.params, &registry);   // 20261112 ZJH 改之前现行算法的值
    const QString strAfter = vision::cavityModelFingerprint(node.strType, after, &registry);         // 20261112 ZJH 改之后现行算法的值
    if (strBefore != strAfter) return;   // 20261112 ZJH 改到了决定件位置的内容：照旧留着，让体检报「模型改过」
    if (strStored == strAfter) return;   // 20261112 ZJH 存的就是现行算法的值：不用换
    pBatch->insert(QStringLiteral("cavityFp"), strAfter);   // 20261112 ZJH 老算法存的：换成现行算法的值
}

}   // namespace

// 20261031 ZJH 离线评估写模型的临时目录：系统临时目录下按进程号分开
QString templateEvalTempDir() {
    // 20261011 ZJH Q2c 评审 F6：按进程分开（并行跑的用例 / 两个实例互不踩），控制器析构时删
    return QDir::tempPath() + QStringLiteral("/quartz_tpleval/") + QString::number(QCoreApplication::applicationPid());
}

// 20261031 ZJH 多模板单份模板在建模快照里的键（与模板项字段一一对应）
QStringList templateItemModelKeys() {
    // 20261031 ZJH 参考图、模型框、掩模、负区域、原点
    return {QStringLiteral("refImage"), QStringLiteral("modelRoi"), QStringLiteral("maskFile"), QStringLiteral("clutterFile"), QStringLiteral("origin")};
}

// 20261102 ZJH 读条目的建模键当前值：多模板读那一份，其余读节点
QVariantMap readEntryModel(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);  // 20261031 ZJH 条目的节点
    if (!pNode) return QVariantMap();   // 20261011 ZJH 节点没了：空表
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格（缺省值从这里取）
    if (e.nTemplate >= 0) {   // 20261011 ZJH 多模板：那一份自己的字段
        // 20261031 ZJH 解析节点的多模板清单
        const QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString());
        if (e.nTemplate >= vec.size()) return QVariantMap();   // 20261011 ZJH 份号越界（清单刚被删短）：空表
        return itemModelOf(vec.at(e.nTemplate));               // 20261031 ZJH 交回那一份的建模快照
    }
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);  // 20261031 ZJH 这个工具的各类键
    QVariantMap out;   // 20261011 ZJH 建模键 → 有效值
    for (const QString& k : keys.lstModel) out.insert(k, nodeEffective(*pNode, specs, k));   // 20261102 ZJH 单份：每个建模键取节点的有效值
    return out;              // 20261031 ZJH 交回节点的值
}

// 20261031 ZJH 一份建模键训练过没有：有参考图，或只给了模型文件且文件读得到
bool isModelTrained(const QVariantMap& model, const QString& strRecipesDir) {
    if (!model.value(QStringLiteral("refImage")).toString().isEmpty()) return true;   // 20261011 ZJH 有参考图：训练过
    // 20261011 ZJH Q2c 评审 F9：只给模型文件（复用别处训好的模型，ShapeMatchTool 明确支持）也算训练过——文件读得到才算
    const QString strModel = abi::expandEnv(model.value(QStringLiteral("modelFile")).toString().trimmed());
    if (strModel.isEmpty()) return false;   // 20261011 ZJH 两样都没有：没训练
    return QFile::exists(QDir::isAbsolutePath(strModel) ? strModel : QDir(strRecipesDir).filePath(strModel));   // 20261011 ZJH 相对路径按 recipes 目录解析
}

// 20261031 ZJH 某工位某节点的模板训过没有（装配向导标定前要问）
bool isNodeTrained(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                   const QString& strRecipesDir) {
    // 20261106 ZJH 现场简化 P4：与 trainedNodeMap 同一个判法（它一次算全方案）；不在清单里 = 不拦（真）
    return trainedNodeMap(sol, registry, strRecipesDir).value(trainedNodeKey(strStation, strNode), true);
}

// 20261106 ZJH 现场简化 P4 「工位|节点」→ 训过没有（见头文件）
QHash<QString, bool> trainedNodeMap(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir) {
    QHash<QString, bool> map;                                        // 20261106 ZJH 交回
    const TemplateEntryList lst = templateEntries(sol, registry);   // 20261023 ZJH P2-f1 全方案模板清单
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261023 ZJH 逐条（多模板逐份一条）
        bool& bTrained = map[trainedNodeKey(e.strStation, e.strNode)];   // 20261106 ZJH 第一次见插入「没训」：列着就不再按「不拦」
        if (bTrained) continue;                                          // 20261106 ZJH 这个节点已有一份训过
        // 20261105 ZJH P6-2 几何定位不用训练（同不在清单里：不拦）；20261023 ZJH 其余有一份训过就算
        if (e.eKind == TrainKind::Locator || isModelTrained(readEntryModel(sol, registry, e), strRecipesDir)) bTrained = true;
    }
    return map;   // 20261106 ZJH 列着的节点各一条
}

// 20261106 ZJH trainedNodeMap 的键
QString trainedNodeKey(const QString& strStation, const QString& strNode) {
    return strStation + QLatin1Char('|') + strNode;   // 20261106 ZJH 「工位|节点」（同调机页 m_mapTrained 的拼法）
}

// 20261112 ZJH P1c S1：多模板节点里「启用着却没有参考图」的份（见头文件）
QStringList enabledUntrainedTemplates(const vision::Solution& sol, const vision::ToolRegistry& registry) {
    const TemplateEntryList lst = templateEntries(sol, registry);   // 20261112 ZJH 全方案模板清单（多模板逐份一条）
    QStringList lstOrder;                    // 20261112 ZJH 有问题的「工位/节点」（清单顺序、不重复）
    QHash<QString, QStringList> mapBad;      // 20261112 ZJH 「工位/节点」→ 启用着却没有参考图的模板名
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261112 ZJH 逐条
        if (e.eKind != TrainKind::Template || e.nTemplate < 0) continue;   // 20261112 ZJH 只看多模板里的某一份（单份没有「启用」这回事）
        const vision::FlowNode* pNode = entryNodeOf(sol, e);               // 20261112 ZJH 条目的节点
        if (!pNode || !pNode->bEnabled) continue;                          // 20261112 ZJH 节点没了 / 停用了：引擎跳过它，不会装参数
        if (!e.bTemplateOn) continue;                                      // 20261112 ZJH 这一份停用了：引擎不训它
        if (!readEntryModel(sol, registry, e).value(QStringLiteral("refImage")).toString().isEmpty()) continue;   // 20261112 ZJH 有参考图：训过了
        const QString strKey = e.strStation + QLatin1Char('/') + e.strNode;   // 20261112 ZJH 「工位/节点」
        if (!lstOrder.contains(strKey)) lstOrder << strKey;                   // 20261112 ZJH 第一次见：记下顺序
        mapBad[strKey] << e.strTemplate;                                      // 20261112 ZJH 记下是哪一份
    }
    QStringList lstOut;                            // 20261112 ZJH 交回的
    for (const QString& strKey : lstOrder) {       // 20261112 ZJH 按清单顺序
        // 20261112 ZJH 写成「工位/节点（模板「X」启用着，但没训练）」，几份用顿号连起来
        lstOut << QCoreApplication::translate("quartz::ui::TemplateAccess", "%1（模板「%2」启用着，但没训练）")
                      .arg(strKey, mapBad.value(strKey).join(QCoreApplication::translate("quartz::ui::TemplateAccess", "、")));
    }
    return lstOut;   // 20261112 ZJH 交回
}

// 20261112 ZJH P1c S1：按路径读目标配方、列启用着却没训练的模板（见头文件）
QStringList enabledUntrainedTemplatesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir, QString* pErr) {
    if (pErr) pErr->clear();   // 20261112 ZJH 调用方常复用同一个串：先清
    vision::Solution sol;      // 20261112 ZJH 目标配方读进这一份临时方案（不碰当前方案）
    // 20261112 ZJH 同 untrainedTemplateNodesInRecipe：直接用 loadSolutionFile（不走换型注入的装载器，免得记审计 / 报连线警告）
    if (!vision::loadSolutionFile(strRecipePath, vision::flowDirOf(strRecipesDir), registry, &sol, pErr, nullptr, nullptr, nullptr))
        return QStringList();   // 20261112 ZJH 读不进：空表（原因已写进 pErr）
    return enabledUntrainedTemplates(sol, registry);   // 20261112 ZJH 与开线前同一判法
}

// 20261112 ZJH 遗留修 2：把启用着却没训练的多模板份全部停用（见头文件）
int disableEnabledUntrainedTemplates(vision::Solution* pSol, const vision::ToolRegistry& registry, QString* pErr) {
    if (!pSol) return -1;   // 20261112 ZJH 没给方案
    const TemplateEntryList lst = templateEntries(*pSol, registry);   // 20261112 ZJH 全方案模板清单（停用不改变份数与次序，条目的序号一直有效）
    int nDone = 0;   // 20261112 ZJH 停用了几份
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261112 ZJH 逐条，判法同 enabledUntrainedTemplates
        if (e.eKind != TrainKind::Template || e.nTemplate < 0) continue;   // 20261112 ZJH 只看多模板里的某一份
        const vision::FlowNode* pNode = entryNodeOf(*pSol, e);            // 20261112 ZJH 条目的节点
        if (!pNode || !pNode->bEnabled || !e.bTemplateOn) continue;       // 20261112 ZJH 节点停用 / 这一份已停用：不用管
        if (!readEntryModel(*pSol, registry, e).value(QStringLiteral("refImage")).toString().isEmpty()) continue;   // 20261112 ZJH 有参考图：训过了
        if (!setTemplateEnabled(pSol, registry, e, false, pErr)) return -1;   // 20261112 ZJH 停用这一份；写不进：原因已写
        ++nDone;   // 20261112 ZJH 记一份
    }
    return nDone;   // 20261112 ZJH 交回份数
}

// 20261112 ZJH 遗留修 2：按路径对一份配方做（见头文件）
int disableEnabledUntrainedTemplatesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir, QString* pErr) {
    if (pErr) pErr->clear();   // 20261112 ZJH 调用方常复用同一个串：先清
    vision::Solution sol;      // 20261112 ZJH 目标配方读进这一份临时方案（不碰当前方案）
    const QString strFlowDir = vision::flowDirOf(strRecipesDir);   // 20261112 ZJH 流程目录（读与存同一个）
    if (!vision::loadSolutionFile(strRecipePath, strFlowDir, registry, &sol, pErr, nullptr, nullptr, nullptr)) return -1;   // 20261112 ZJH 读不进
    const int nDone = disableEnabledUntrainedTemplates(&sol, registry, pErr);   // 20261112 ZJH 停用
    if (nDone <= 0) return nDone;   // 20261112 ZJH 没有要停用的 / 写不进：不存
    if (!vision::saveSolutionFile(sol, strRecipePath, strFlowDir, pErr)) return -1;   // 20261112 ZJH 存回原文件（两种格式都认的存盘出口）
    return nDone;   // 20261112 ZJH 交回份数
}

// 20261102 ZJH P4-6：方案里还没训练的模板类工具（见头文件）
QStringList untrainedTemplateNodes(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir) {
    const TemplateEntryList lst = templateEntries(sol, registry);   // 20261102 ZJH 全方案模板清单（与模板制作页同一份；下面只看模板类）
    QStringList lstOrder;      // 20261102 ZJH 要训练的模板类节点「工位/节点」（清单顺序、不重复）
    QStringList lstTrained;    // 20261102 ZJH 其中训过的（一个节点的几份有一份训过就算）
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261102 ZJH 逐条
        if (e.eKind != TrainKind::Template) continue;              // 20261102 ZJH 只看模板类（形状 / 灰度 / 形变匹配）；训练集、交付包各有自己的闸
        const vision::FlowNode* pNode = entryNodeOf(sol, e);       // 20261102 ZJH 条目的节点
        if (!pNode || !pNode->bEnabled) continue;                  // 20261102 ZJH 节点没了 / 停用了：引擎跳过它，不会判 NG
        const QString strKey = e.strStation + QLatin1Char('/') + e.strNode;   // 20261102 ZJH 「工位/节点」
        if (!lstOrder.contains(strKey)) lstOrder << strKey;        // 20261102 ZJH 第一次见：记下（多模板逐份一条，只记一次）
        if (isModelTrained(readEntryModel(sol, registry, e), strRecipesDir)) lstTrained << strKey;   // 20261102 ZJH 这一份训过
    }
    QStringList lstOut;   // 20261102 ZJH 交回的：一份都没训过的
    for (const QString& strKey : lstOrder) {   // 20261102 ZJH 按清单顺序
        if (!lstTrained.contains(strKey)) lstOut << strKey;   // 20261102 ZJH 没训过：报
    }
    return lstOut;   // 20261102 ZJH 交回
}

// 20261102 ZJH 第 1 刀 A10：按路径读目标配方、列没训练的模板工具（见头文件）
QStringList untrainedTemplateNodesInRecipe(const QString& strRecipePath, const vision::ToolRegistry& registry, const QString& strRecipesDir,
                                           QString* pErr) {
    if (pErr) pErr->clear();   // 20261102 ZJH 调用方常复用同一个串：先清
    vision::Solution sol;      // 20261102 ZJH 目标配方读进这一份临时方案（不碰当前方案）
    // 20261102 ZJH 直接用 loadSolutionFile，不用换型注入的装载器——那一个装成了会报「配方连线」警告、记审计（副作用），这里只是看一眼
    if (!vision::loadSolutionFile(strRecipePath, vision::flowDirOf(strRecipesDir), registry, &sol, pErr, nullptr, nullptr, nullptr))
        return QStringList();   // 20261102 ZJH 读不进：空表（原因已写进 pErr）
    return untrainedTemplateNodes(sol, registry, strRecipesDir);   // 20261102 ZJH 与开线前同一判法
}

// 20261102 ZJH 读条目的查找期键当前值：读节点
QVariantMap readEntryLive(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);  // 20261031 ZJH 条目的节点
    if (!pNode) return QVariantMap();                     // 20261031 ZJH 节点没了：空表
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);                  // 20261031 ZJH 这个工具的各类键
    QVariantMap out;  // 20261031 ZJH 交回的查找期键值
    for (const QString& k : keys.lstLive) out.insert(k, nodeEffective(*pNode, specs, k));   // 20261011 ZJH 多模板的查找期键归整个节点
    return out;              // 20261031 ZJH 交回节点的值
}

// 20261031 ZJH 判「找到」的门限：各门限键当前值取最大
double passThreshold(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);  // 20261031 ZJH 条目的节点
    if (!pNode) return 0.0;  // 20261031 ZJH 节点没了：门限按 0
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);                  // 20261031 ZJH 这个工具的各类键
    double dMax = 0.0;   // 20261011 ZJH 门限键里最大的那个
    // 20261031 ZJH 逐个门限键看
    for (const QString& k : keys.lstThreshold) {
        dMax = std::max(dMax, nodeEffective(*pNode, specs, k).toDouble());  // 20261102 ZJH 取节点上的有效值，留下最大的
    }
    return dMax;  // 20261031 ZJH 交回门限
}

// 20261102 ZJH 写条目的建模键：多模板只换第 i 份，其余直接写节点键
bool writeEntryModel(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e,
                     const QVariantMap& model, const QString& strAuditTo, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;  // 20261031 ZJH 条目所在工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;     // 20261031 ZJH 条目的节点
    // 20261031 ZJH 节点没了：报工位与节点名
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    if (e.nTemplate >= 0) {  // 20261031 ZJH 多模板：只改清单里的第 i 份
        // 20261011 ZJH 多模板：只换第 i 份；平键属于第 i 份时同批跟上
        QString strParse;
        // 20261031 ZJH 解析多模板清单，解析错误写进 strParse
        QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
        if (!strParse.isEmpty()) return failAccess(pErr, strParse);  // 20261031 ZJH 清单坏了：照原因失败
        if (e.nTemplate >= vec.size()) {  // 20261031 ZJH 份号越界（清单刚被删短）
            // 20261031 ZJH 报节点没有第几份、清单只有几份
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "节点 %1 没有第 %2 份模板（清单只有 %3 份）")
                                        .arg(e.strNode).arg(e.nTemplate + 1).arg(vec.size()));
        }
        // 20261011 ZJH Q2c-T8：除建模键外还认「on」——新增的那份是停用的空模板，训练通过时连启用一起写
        const QStringList lstAllowed = templateItemModelKeys() + QStringList{QStringLiteral("on")};
        // 20261031 ZJH 逐个检查给的键
        for (auto it = model.cbegin(); it != model.cend(); ++it) {
            if (!lstAllowed.contains(it.key())) {  // 20261031 ZJH 不是单份模板的键：调用方写错了
                // 20261031 ZJH 报哪个键不对
                return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是多模板里单份模板的键").arg(it.key()));
            }
        }
        const int nOwner = flatOwnerIndex(vec, flatItemOf(*pNode, specs));   // 20261011 ZJH 平键此刻属于哪一份（写之前认）
        TemplateItem& item = vec[e.nTemplate];  // 20261031 ZJH 要改的那一份（引用，改它就是改清单）
        // 20261031 ZJH 给了参考图就换上
        if (model.contains(QStringLiteral("refImage"))) item.strRefImage = model.value(QStringLiteral("refImage")).toString();
        // 20261031 ZJH 给了模型框就换上
        if (model.contains(QStringLiteral("modelRoi"))) item.roiModel = model.value(QStringLiteral("modelRoi")).toMap();
        // 20261031 ZJH 给了掩模就换上
        if (model.contains(QStringLiteral("maskFile"))) item.strMaskFile = model.value(QStringLiteral("maskFile")).toString();
        // 20261031 ZJH 给了负区域就换上
        if (model.contains(QStringLiteral("clutterFile"))) item.strClutterFile = model.value(QStringLiteral("clutterFile")).toString();
        if (model.contains(QStringLiteral("origin"))) {  // 20261031 ZJH 给了原点就换上
            const QVariantMap g = model.value(QStringLiteral("origin")).toMap();   // 20261011 ZJH 空 = 撤掉原点（回到质心 + 节点级偏移）
            item.bHasOrigin = !g.isEmpty();              // 20261031 ZJH 表不空 = 设了原点
            item.dOriginRow = g.value(QStringLiteral("row")).toDouble();           // 20261031 ZJH 原点行
            item.dOriginCol = g.value(QStringLiteral("col")).toDouble();           // 20261031 ZJH 原点列
        }
        if (model.contains(QStringLiteral("on"))) item.bOn = model.value(QStringLiteral("on")).toBool();   // 20261011 ZJH 启用 / 停用
        QString strBad;  // 20261031 ZJH 校验不过的原因
        if (!validateList(vec, &strBad)) return failAccess(pErr, strBad);   // 20261011 ZJH 与算子同一套规则：参考图主干撞名之类当场拒
        QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};       // 20261011 ZJH 一批：清单 +（平键属于它时）平键
        if (nOwner == e.nTemplate) {  // 20261031 ZJH 平键此刻属于这一份：平键跟着一起写
            batch.insert(QStringLiteral("refImage"), item.strRefImage);     // 20261031 ZJH 参考图
            batch.insert(QStringLiteral("modelRoi"), item.roiModel);        // 20261031 ZJH 模型框
            batch.insert(QStringLiteral("maskFile"), item.strMaskFile);     // 20261031 ZJH 掩模文件
            batch.insert(QStringLiteral("clutterFile"), item.strClutterFile);  // 20261031 ZJH 负区域文件
        }
        carryCavityFp(*pNode, registry, &batch);   // 20261112 ZJH 走查三：没动到决定件位置的内容（比如只改了启停）时，存着的穴位指纹顺带换成现行算法的值
        // 20261031 ZJH 整批写进方案，审计说法非空时记一条
        return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(), strAuditTo);
    }
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);  // 20261031 ZJH 这个工具的各类键
    QVariantMap batch;   // 20261011 ZJH 只收建模键；混进别的键是调用方写错了，当场拒
    // 20261031 ZJH 逐个检查给的键
    for (auto it = model.cbegin(); it != model.cend(); ++it) {
        if (!keys.lstModel.contains(it.key())) {                // 20261031 ZJH 不是建模键：当场拒
            // 20261031 ZJH 报哪个键不是这个工具的建模参数
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是 %2 的建模参数").arg(it.key(), pNode->strType));
        }
        batch.insert(it.key(), it.value());                     // 20261031 ZJH 收进这一批
    }
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(), strAuditTo);   // 20261102 ZJH 单份：节点键一批
}

// 20261102 ZJH 写一个查找期键：直接写节点
bool writeEntryLive(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e,
                    const QString& strKey, const QVariant& value, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;  // 20261031 ZJH 条目所在工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;     // 20261031 ZJH 条目的节点
    // 20261031 ZJH 节点没了：报工位与节点名
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    const TrainKeys keys = trainKeysOf(pNode->strType, registry.paramSpecs(pNode->strType));  // 20261031 ZJH 这个工具的各类键
    // 20261106 ZJH 现场简化 P1c：搜索框的两个键也是查找期（改了就生效），只是不进右栏那几行
    const bool bSearchKey = keys.bSearchBox && (strKey == QLatin1String("searchMode") || strKey == QLatin1String("searchRoi"));
    if (!keys.lstLive.contains(strKey) && !bSearchKey) {  // 20261031 ZJH 不是查找期键：当场拒
        // 20261031 ZJH 报哪个键不是查找参数
        return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是改了就生效的查找参数").arg(strKey));
    }
    return pSol->setParam(e.strStation, e.strNode, strKey, value, registry, pErr);   // 20261011 ZJH 节点键：逐键审计、热更新
}

// 20261111 ZJH 用户 11-11：写节点的「逐个检测」（见头文件）
bool writeEntryPerInstance(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, bool bOn, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;  // 20261111 ZJH 条目所在工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;     // 20261111 ZJH 条目的节点
    // 20261111 ZJH 节点没了：报工位与节点名
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261111 ZJH 节点的参数规格
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);                  // 20261111 ZJH 这个工具的各类键
    bool bHasSpec = false;   // 20261111 ZJH 规格里有没有「逐个检测」
    for (const abi::ParamSpec& s : specs) {   // 20261111 ZJH 逐条规格找
        if (s.strKey == QLatin1String("perInstance") && s.type == abi::ParamType::Bool) bHasSpec = true;   // 20261111 ZJH 找到（开关型）
    }
    if (!bHasSpec || !keys.lstLive.contains(QStringLiteral("numMatches"))) {   // 20261111 ZJH 不是能找多个的匹配类、或没有这个开关：当场拒
        return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」没有「逐个检测」").arg(e.strNode));   // 20261111 ZJH 报哪个节点没有
    }
    return pSol->setParam(e.strStation, e.strNode, QStringLiteral("perInstance"), bOn, registry, pErr);   // 20261111 ZJH 节点键：校验、热更新、审计
}

// 20261031 ZJH 离线评估用的节点参数覆盖：放好候选建模键、压低查找门限、只让这一份参与
QVariantMap evalOverrides(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QVariantMap& model, double dFloor) {
    QVariantMap out;   // 20261011 ZJH 交给 prepareEvalFlow 的覆盖
    const vision::FlowNode* pNode = entryNodeOf(sol, e);  // 20261031 ZJH 条目的节点
    if (!pNode) return out;  // 20261031 ZJH 节点没了：空覆盖
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);                  // 20261031 ZJH 这个工具的各类键
    // 20261011 ZJH Q2c 评审 F6：灰度 / 形变匹配换了建模输入就当场重训、把模型写回 modelFile——离线评估时指到临时目录，产线那份与旧版本那份都不碰
    const bool bTempModel = e.eKind == TrainKind::Template && e.nTemplate < 0 && e.strToolType != QLatin1String("ShapeMatch") && !keys.strModelFileKey.isEmpty();
    // 20261102 ZJH 查找门限键（HALCON 的查找阈值；判定下限不影响分数，不动它）：minScore
    const QString strFindKey = QStringLiteral("minScore");
    if (e.nTemplate >= 0) {  // 20261031 ZJH 多模板
        // 20261011 ZJH 多模板：这一份换上 model 并启用，其余停用——节点只用这一份找，分数才是这一份的
        QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString());
        for (int i = 0; i < vec.size(); ++i) vec[i].bOn = (i == e.nTemplate);  // 20261031 ZJH 只启用这一份，其余停用
        if (e.nTemplate < vec.size()) {  // 20261031 ZJH 份号没越界才换内容
            TemplateItem& item = vec[e.nTemplate];  // 20261031 ZJH 这一份（引用）
            // 20261031 ZJH 给了参考图就换上
            if (model.contains(QStringLiteral("refImage"))) item.strRefImage = model.value(QStringLiteral("refImage")).toString();
            // 20261031 ZJH 给了模型框就换上
            if (model.contains(QStringLiteral("modelRoi"))) item.roiModel = model.value(QStringLiteral("modelRoi")).toMap();
            // 20261031 ZJH 给了掩模就换上
            if (model.contains(QStringLiteral("maskFile"))) item.strMaskFile = model.value(QStringLiteral("maskFile")).toString();
            // 20261031 ZJH 给了负区域就换上
            if (model.contains(QStringLiteral("clutterFile"))) item.strClutterFile = model.value(QStringLiteral("clutterFile")).toString();
            if (model.contains(QStringLiteral("origin"))) {  // 20261031 ZJH 给了原点就换上
                const QVariantMap g = model.value(QStringLiteral("origin")).toMap();  // 20261031 ZJH 空表 = 撤掉原点
                item.bHasOrigin = !g.isEmpty();              // 20261031 ZJH 表不空 = 设了原点
                item.dOriginRow = g.value(QStringLiteral("row")).toDouble();          // 20261031 ZJH 原点行
                item.dOriginCol = g.value(QStringLiteral("col")).toDouble();          // 20261031 ZJH 原点列
            }
        }
        out.insert(keyTemplates(), serializeTemplates(vec));  // 20261031 ZJH 整份清单写进覆盖
        out.insert(strFindKey, dFloor);                       // 20261031 ZJH 查找门限压到下限，拿得到低分
        return out;  // 20261031 ZJH 多模板的覆盖备好
    }
    for (auto it = model.cbegin(); it != model.cend(); ++it) out.insert(it.key(), it.value());   // 20261102 ZJH 单份：节点键
    if (bTempModel) out.insert(keys.strModelFileKey, evalModelFileOf(e, model, model.value(keys.strModelFileKey).toString()));   // 20261011 ZJH Q2c 评审 F6
    if (keys.lstThreshold.contains(strFindKey)) out.insert(strFindKey, dFloor);                  // 20261031 ZJH 门限键里有查找门限才压低
    return out;  // 20261031 ZJH 交回覆盖
}

// 20261031 ZJH 多模板删掉第 i 份：至少留一份，平键属于它时改认第一份
bool removeTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;  // 20261031 ZJH 条目所在工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;     // 20261031 ZJH 条目的节点
    // 20261031 ZJH 节点没了：报工位与节点名
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    QString strParse;  // 20261031 ZJH 解析错误
    // 20261031 ZJH 解析多模板清单
    QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
    if (!strParse.isEmpty()) return failAccess(pErr, strParse);  // 20261031 ZJH 清单坏了：照原因失败
    // 20261031 ZJH 只剩一份：不让删
    if (vec.size() <= 1) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "至少留一份模板"));
    if (e.nTemplate < 0 || e.nTemplate >= vec.size()) {          // 20261031 ZJH 份号越界
        // 20261031 ZJH 报节点没有第几份
        return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "节点 %1 没有第 %2 份模板").arg(e.strNode).arg(e.nTemplate + 1));
    }
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    const int nOwner = flatOwnerIndex(vec, flatItemOf(*pNode, specs));   // 20261011 ZJH 平键此刻属于哪一份
    vec.removeAt(e.nTemplate);     // 20261031 ZJH 删掉那一份
    QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};        // 20261031 ZJH 一批：新清单
    if (nOwner == e.nTemplate) {   // 20261011 ZJH 删掉的正是平键那份：平键改认第一份（缓冲不能指着一份已经不在的模板）
        batch.insert(QStringLiteral("refImage"), vec.first().strRefImage);  // 20261031 ZJH 参考图
        batch.insert(QStringLiteral("modelRoi"), vec.first().roiModel);     // 20261031 ZJH 模型框
        batch.insert(QStringLiteral("maskFile"), vec.first().strMaskFile);  // 20261031 ZJH 掩模文件
        batch.insert(QStringLiteral("clutterFile"), vec.first().strClutterFile);  // 20261031 ZJH 负区域文件
    }
    carryCavityFp(*pNode, registry, &batch);   // 20261112 ZJH 走查三：删的是没训练的空模板（决定件位置的内容没变）时，存着的穴位指纹顺带换成现行算法的值；删掉训练过的一份照旧报
    // 20261031 ZJH 整批写进方案，审计记「删掉模板」
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(),
                           QStringLiteral("删掉模板「%1」").arg(e.strTemplate));   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
}

// 20261031 ZJH 形状匹配新增一份停用的空模板，交回新那一份的下标（失败交回 -1）
int addTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, QString* pErr,
                    const std::function<bool(const QString&)>& fnNameTaken, QVector<TemplateItem>* pvecPlan, bool bPlanOnly) {
    vision::StationDef* pSt = pSol ? pSol->station(strStation) : nullptr;  // 20261031 ZJH 工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;     // 20261031 ZJH 节点
    if (!pNode) {  // 20261031 ZJH 节点没了
        // 20261031 ZJH 报工位与节点名
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(strStation, strNode));
        return -1;  // 20261031 ZJH 失败
    }
    if (pNode->strType != QLatin1String("ShapeMatch")) {  // 20261031 ZJH 不是形状匹配
        // 20261031 ZJH 报只有形状匹配能挂多份
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "只有形状匹配能挂多份模板"));
        return -1;  // 20261031 ZJH 失败
    }
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 节点的参数规格
    QString strParse;  // 20261031 ZJH 解析错误
    // 20261031 ZJH 解析现有的多模板清单（单份节点为空）
    const QVector<TemplateItem> vecOld = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
    if (!strParse.isEmpty()) {  // 20261031 ZJH 清单坏了
        failAccess(pErr, strParse);  // 20261031 ZJH 照原因报
        return -1;                   // 20261031 ZJH 失败
    }
    // 20261011 ZJH Q2c 评审 F9：单份节点指定了模型文件（复用别处训好的模型）——多份模板按各自的参考图建模、用不上它，
    // 收编后第一份没有参考图要停用，产线就一个启用的模板都没有（每帧报配置错）。拒，说清怎么办
    const QString strModelFile = nodeEffective(*pNode, specs, QStringLiteral("modelFile")).toString().trimmed();
    if (vecOld.isEmpty() && !strModelFile.isEmpty()) {  // 20261031 ZJH 单份节点且指定了模型文件：拒
        // 20261031 ZJH 说明怎么办：先清掉模型文件，训练出自己的参考图
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "这个节点指定了模型文件 %1（复用别处训好的模型），多份模板用不上它："
                                                                                  "要挂多份模板，先在属性里清掉「模型文件」、训练出自己的参考图")
                             .arg(strModelFile));
        return -1;  // 20261031 ZJH 失败
    }
    // 20261011 ZJH 用 TemplateList::addTemplate：单份时先把平键收成第一份；新的一份不带参考图。再把新的那份停用——产线不训它、不受影响
    const TemplateItem flat = flatItemOf(*pNode, specs);
    // 20261031 ZJH 新增一份（单份时先把平键收成第一份），模型框取规格缺省
    QVector<TemplateItem> vec = addTemplate(vecOld, flat, specDefaultOf(specs, QStringLiteral("modelRoi")).toMap(), fnNameTaken);
    vec.last().bOn = false;  // 20261031 ZJH 新的那份停用
    // 20261011 ZJH 单份节点本来就没训练（没有参考图）：收进来的第一份也停用——启用一份没有参考图的模板会让产线整个节点训练失败，
    // 停用则与「未训练」同一个结局（run 报未训练），不比原来更坏
    if (vecOld.isEmpty() && flat.strRefImage.isEmpty()) vec.first().bOn = false;
    if (pvecPlan) *pvecPlan = vec;   // 20261112 ZJH 把算好的清单交给调用方（转换前先迁版本清单要知道第 0 份叫什么）
    if (bPlanOnly) return static_cast<int>(vec.size()) - 1;   // 20261112 ZJH 只算不写：方案一个字不动
    if (!commitTemplateList(pSol, registry, strStation, strNode, vec, pErr)) return -1;   // 20261031 ZJH 写失败
    return static_cast<int>(vec.size()) - 1;   // 20261011 ZJH 新那一份的下标
}

// 20261112 ZJH 把 addTemplateItem 算好的清单写进方案（见头文件）
bool commitTemplateList(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                        const QVector<TemplateItem>& vec, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(strStation) : nullptr;  // 20261112 ZJH 工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;     // 20261112 ZJH 节点
    if (!pNode || vec.isEmpty()) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(strStation, strNode));
    // 20261112 ZJH 走查三：单模板收成第 0 份 + 加一份没训练的空模板，不改变决定件位置的内容——存着的穴位指纹（老算法存的）同一批换成现行算法的值，转换之后不误报「模型改过」
    QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};   // 20261112 ZJH 这一批：新清单
    carryCavityFp(*pNode, registry, &batch);
    // 20261031 ZJH 写进方案，审计记「新增模板」
    return pSol->setParams(strStation, strNode, batch, registry, pErr, QString(),
                           QStringLiteral("新增模板「%1」（停用，训练通过时启用）").arg(vec.last().strName));   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
}

// 20261112 ZJH 一份模板的建模键快照（见头文件）
QVariantMap templateItemModel(const TemplateItem& item) { return itemModelOf(item); }

// 20261111 ZJH S3：多模板的某一份在 templates 清单里的位置——节点在、清单解析得出、份号没越界、名字还对得上（对不上 = 清单刚变过，不往别的份上写）。
// 找不到交回空指针并把原因写进 *pErr；找到交回清单（*pvec）与份号
static vision::FlowNode* templateSlotOf(vision::Solution* pSol, const TemplateEntry& e, QVector<TemplateItem>* pvec, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;  // 20261111 ZJH 条目所在工位
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;     // 20261111 ZJH 条目的节点
    if (!pNode) {   // 20261111 ZJH 节点没了：报工位与节点名
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
        return nullptr;
    }
    if (e.nTemplate < 0) {   // 20261111 ZJH 单份条目：没有改名 / 启停可言
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "选中的不是多模板里的一份"));
        return nullptr;
    }
    QString strParse;   // 20261111 ZJH 清单解析错误
    *pvec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);   // 20261111 ZJH 解析多模板清单
    if (!strParse.isEmpty()) {   // 20261111 ZJH 清单坏了：照原因失败
        failAccess(pErr, strParse);
        return nullptr;
    }
    if (e.nTemplate >= pvec->size()) {   // 20261111 ZJH 份号越界
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "节点 %1 没有第 %2 份模板").arg(e.strNode).arg(e.nTemplate + 1));
        return nullptr;
    }
    if (pvec->at(e.nTemplate).strName != e.strTemplate) {   // 20261111 ZJH 这一份已经不叫这个名字了：条目是过期的
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "这一份已经不叫「%1」了（清单刚变过）：重新选一条再做").arg(e.strTemplate));
        return nullptr;
    }
    return pNode;   // 20261111 ZJH 找到了
}

// 20261111 ZJH S3：多模板里这一份改名（见头文件）
bool renameTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QString& strNewName, QString* pErr) {
    QVector<TemplateItem> vec;   // 20261111 ZJH 多模板清单
    vision::FlowNode* pNode = templateSlotOf(pSol, e, &vec, pErr);   // 20261112 ZJH 走查三：节点（顺带换穴位指纹要用）
    if (!pNode) return false;   // 20261111 ZJH 找不到这一份：原因已写
    const QString strName = strNewName.trimmed();   // 20261111 ZJH 去掉首尾空白
    if (strName.isEmpty()) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "模板名不能为空"));
    const QString strOld = vec.at(e.nTemplate).strName;   // 20261111 ZJH 改名前的名字（审计用）
    vec[e.nTemplate].strName = strName;                   // 20261111 ZJH 只改名字：参考图 / 模型框 / 掩模 / 负区域 / 启用状态一概不碰
    QString strInvalid;   // 20261111 ZJH 校验没过的原因
    // 20261111 ZJH 同 validateList 的既有规则：名字两两不同、不是 HALCON 保留词（all / best）、参考图主干名两两不同——坏名字不写进方案
    if (!validateList(vec, &strInvalid)) return failAccess(pErr, strInvalid);
    // 20261111 ZJH S3c（评审 N1）：版本文件按「净化后的文件键」命名、Windows 上不分大小写——「A B」与「A_B」、「Mark」与「mark」落在同一个版本文件，
    // 与别的份碰撞就拒绝（改自己的大小写不算碰撞：那是同一份）
    const QString strFileKeyNew = templateFileSafe(strName).toLower();   // 20261111 ZJH 新名字的文件键
    for (int i = 0; i < vec.size(); ++i) {   // 20261111 ZJH 逐份看别的份
        if (i == e.nTemplate) continue;      // 20261111 ZJH 自己不算
        if (templateFileSafe(vec.at(i).strName).toLower() == strFileKeyNew) {   // 20261112 ZJH 别的份的文件键与新名字的一样：落在同一个版本文件
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "名字与「%1」落在同一个版本文件（名字里的空格 / 符号按下划线算、大小写不分），换一个名字").arg(vec.at(i).strName));
        }
    }
    // 20261111 ZJH 整串写回，审计记「模板改名」。改名不触发重训（标识串不进建模摘要）
    QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};   // 20261112 ZJH 这一批：新清单
    carryCavityFp(*pNode, registry, &batch);   // 20261112 ZJH 走查三：改名不改变决定件位置的内容——存着的穴位指纹同一批换成现行算法的值（老算法存的名字在里面）
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(),
                           QStringLiteral("模板改名「%1」→「%2」").arg(strOld, strName));   // i18n: skip（审计照旧中文）
}

// 20261112 ZJH 没训练过的一份不能启用时说的原因（见头文件）
QString untrainedEnableWhy() {
    return QCoreApplication::translate("quartz::ui::TemplateAccess", "这一份还没训练：训练通过时自动启用");
}

// 20261112 ZJH 走查 D：这一版能不能撤回到（见头文件）
QString versionRevertRefusal(const vision::TemplateVersion& version) {
    if (version.strEra == eraSingleTag()) {   // 20261112 ZJH 单模板时期的版本：建模键是单模板整套，现在这一份是清单里的一份（只有 5 个键）
        return QCoreApplication::translate("quartz::ui::TemplateAccess", "这是单模板时期的版本（转成多模板之前）：现在的写法不同，撤回不回去。要回到它，请撤销「新增模板」那一步");
    }
    if (version.strEra == eraMultiTag()) {    // 20261112 ZJH 多模板时期的版本：转换被撤销、节点回到单模板之后留下的
        return QCoreApplication::translate("quartz::ui::TemplateAccess", "这是多模板时期的版本（转成多模板之后做的）：现在节点是单模板，撤回不回去。要回到它，请重做「新增模板」那一步");
    }
    return QString();   // 20261112 ZJH 同一时期：能撤回
}

// 20261111 ZJH S3：多模板里这一份启用 / 停用（见头文件）
bool setTemplateEnabled(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, bool bOn, QString* pErr) {
    QVector<TemplateItem> vec;   // 20261111 ZJH 多模板清单
    vision::FlowNode* pNode = templateSlotOf(pSol, e, &vec, pErr);   // 20261112 ZJH 走查三：节点（顺带换穴位指纹要用）
    if (!pNode) return false;   // 20261111 ZJH 找不到这一份：原因已写
    // 20261112 ZJH 现象 C：要启用、这一份却没有参考图（没训练过）：拒绝——方案一个字不动、不登记撤销（调用方据返回值不压撤销步）
    if (bOn && vec.at(e.nTemplate).strRefImage.isEmpty()) return failAccess(pErr, untrainedEnableWhy());
    vec[e.nTemplate].bOn = bOn;   // 20261111 ZJH 只改开关
    // 20261111 ZJH 整串写回，审计记「模板启用 / 停用」
    QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};   // 20261112 ZJH 这一批：新清单
    carryCavityFp(*pNode, registry, &batch);   // 20261112 ZJH 走查三：启停不改变决定件位置的内容——存着的穴位指纹同一批换成现行算法的值
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(),
                           QStringLiteral("模板「%1」%2").arg(e.strTemplate, bOn ? QStringLiteral("启用") : QStringLiteral("停用")));   // i18n: skip（审计照旧中文）
}

}   // namespace quartz::ui
