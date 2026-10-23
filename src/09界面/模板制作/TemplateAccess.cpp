// 20261011 ZJH Q2c-T3：模板制作页条目读写。三种存法与各自的不变式见 TemplateAccess.h
#include "TemplateAccess.h"

#include "BvTemplateEdit.h"   // BvTemplateEditor、bvParseProducts、bvSlotTemplate、bvKeyProducts
#include "PathExpand.h"       // 20261011 ZJH Q3-T2：abi::expandEnv（模型文件路径里的环境变量）
#include "Solution.h"         // vision::Solution / StationDef / FlowNode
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
    if (pErr) *pErr = strWhy;
    return false;
}
// 20261011 ZJH 找条目的节点（只读）
const vision::FlowNode* entryNodeOf(const vision::Solution& sol, const TemplateEntry& e) {
    const vision::StationDef* pSt = sol.station(e.strStation);
    return pSt ? pSt->flow.node(e.strNode) : nullptr;   // 20261011 ZJH 工位或节点不在：空
}
// 20261011 ZJH 规格缺省
QVariant specDefaultOf(const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    for (const abi::ParamSpec& s : specs) {
        if (s.strKey == strKey) return s.varDefault;
    }
    return QVariant();   // 20261011 ZJH 规格里没有：空
}
// 20261011 ZJH 节点上一个键的有效值：写过用写的，没写过用规格缺省
QVariant nodeEffective(const vision::FlowNode& n, const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    return n.params.contains(strKey) ? n.params.value(strKey) : specDefaultOf(specs, strKey);
}
// 20261011 ZJH 按品种的 BV 条目：那一槽的模板级键（解析失败 / 没配置给空对象）
QJsonObject slotTemplateOf(const vision::FlowNode& n, const TemplateEntry& e) {
    BvProductSets sets;
    QString strErr;
    if (!bvParseProducts(n.params.value(bvKeyProducts()).toString(), &sets, &strErr)) return QJsonObject();
    return bvSlotTemplate(sets, BvSlotRef{e.nProduct, e.nSlot});
}
// 20261011 ZJH 那一槽上一个键的有效值：槽里写了用槽里的，没写用规格缺省
QVariant slotEffective(const QJsonObject& tpl, const QVector<abi::ParamSpec>& specs, const QString& strKey) {
    return tpl.contains(strKey) ? tpl.value(strKey).toVariant() : specDefaultOf(specs, strKey);
}
// 20261011 ZJH 这条条目是不是「按品种的 BV 那一槽」
bool isBvSlotEntry(const TemplateEntry& e) { return e.eKind == TrainKind::BvSlot && e.nProduct >= 0; }
// 20261011 ZJH 节点当前的平键（多模板的编辑缓冲）
TemplateItem flatItemOf(const vision::FlowNode& n, const QVector<abi::ParamSpec>& specs) {
    TemplateItem flat;
    flat.strRefImage = nodeEffective(n, specs, QStringLiteral("refImage")).toString();
    flat.roiModel = nodeEffective(n, specs, QStringLiteral("modelRoi")).toMap();
    flat.strMaskFile = nodeEffective(n, specs, QStringLiteral("maskFile")).toString();
    flat.strClutterFile = nodeEffective(n, specs, QStringLiteral("clutterFile")).toString();
    return flat;
}
// 20261011 ZJH Q2c 评审 F6：离线评估时灰度 / 形变匹配把模型写到哪——进程临时目录下按「条目 + 这套建模参数」定名：
// 同一套参数同一个文件（一批样本只训一次），绝不指回 recipes（产线那份、旧版本那份都不碰；产线生效后照裁定就地重训）
QString evalModelFileOf(const TemplateEntry& e, const QVariantMap& model, const QString& strNow) {
    const QByteArray ba = e.key().toUtf8() + QJsonDocument(QJsonObject::fromVariantMap(model)).toJson(QJsonDocument::Compact);
    const QString strHash = QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Md5).toHex().left(16));
    QString strExt = QFileInfo(strNow).suffix();   // 20261011 ZJH 沿用原来的后缀（.ncm / .dfm）
    if (strExt.isEmpty()) strExt = e.strToolType == QLatin1String("NccMatch") ? QStringLiteral("ncm") : QStringLiteral("dfm");
    const QString strDir = templateEvalTempDir();
    QDir().mkpath(strDir);
    return strDir + QLatin1Char('/') + strHash + QLatin1Char('.') + strExt;
}
// 20261011 ZJH 一份模板 → 建模快照（与 templateItemModelKeys 一一对应；没设原点不写 origin 键）
QVariantMap itemModelOf(const TemplateItem& it) {
    QVariantMap m;
    m.insert(QStringLiteral("refImage"), it.strRefImage);
    m.insert(QStringLiteral("modelRoi"), it.roiModel);
    m.insert(QStringLiteral("maskFile"), it.strMaskFile);
    m.insert(QStringLiteral("clutterFile"), it.strClutterFile);
    if (it.bHasOrigin) m.insert(QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), it.dOriginRow}, {QStringLiteral("col"), it.dOriginCol}});
    return m;
}

}   // namespace

QString templateEvalTempDir() {
    // 20261011 ZJH Q2c 评审 F6：按进程分开（并行跑的用例 / 两个实例互不踩），控制器析构时删
    return QDir::tempPath() + QStringLiteral("/quartz_tpleval/") + QString::number(QCoreApplication::applicationPid());
}

QStringList templateItemModelKeys() {
    return {QStringLiteral("refImage"), QStringLiteral("modelRoi"), QStringLiteral("maskFile"), QStringLiteral("clutterFile"), QStringLiteral("origin")};
}

QVariantMap readEntryModel(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);
    if (!pNode) return QVariantMap();   // 20261011 ZJH 节点没了：空表
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    if (e.nTemplate >= 0) {   // 20261011 ZJH 多模板：那一份自己的字段
        const QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString());
        if (e.nTemplate >= vec.size()) return QVariantMap();   // 20261011 ZJH 份号越界（清单刚被删短）：空表
        return itemModelOf(vec.at(e.nTemplate));
    }
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);
    QVariantMap out;   // 20261011 ZJH 建模键 → 有效值
    if (isBvSlotEntry(e)) {
        const QJsonObject tpl = slotTemplateOf(*pNode, e);   // 20261011 ZJH 那一槽
        for (const QString& k : keys.lstModel) out.insert(k, slotEffective(tpl, specs, k));
        return out;
    }
    for (const QString& k : keys.lstModel) out.insert(k, nodeEffective(*pNode, specs, k));
    return out;
}

bool isModelTrained(const QVariantMap& model, const QString& strRecipesDir) {
    if (!model.value(QStringLiteral("refImage")).toString().isEmpty()) return true;   // 20261011 ZJH 有参考图：训练过
    // 20261011 ZJH Q2c 评审 F9：只给模型文件（复用别处训好的模型，ShapeMatchTool 明确支持）也算训练过——文件读得到才算
    const QString strModel = abi::expandEnv(model.value(QStringLiteral("modelFile")).toString().trimmed());
    if (strModel.isEmpty()) return false;   // 20261011 ZJH 两样都没有：没训练
    return QFile::exists(QDir::isAbsolutePath(strModel) ? strModel : QDir(strRecipesDir).filePath(strModel));   // 20261011 ZJH 相对路径按 recipes 目录解析
}

bool isNodeTrained(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                   int nProduct, const QString& strRecipesDir) {
    // 20261023 ZJH P2-f1 全方案模板清单；BV 按问的那个品种列（评审 A-1：-1 取的是第一个装配工位的品种，多个装配工位时会认错）
    const TemplateEntryList lst = templateEntries(sol, registry, nProduct);
    bool bListed = false;   // 20261023 ZJH 这个节点在清单里
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261023 ZJH 逐条找这个节点的几份
        if (e.strStation != strStation || e.strNode != strNode) continue;   // 20261023 ZJH 别的节点
        bListed = true;   // 20261023 ZJH 列着：不再按「不拦」交回
        if (e.bMissing) continue;   // 20261023 ZJH 当前品种下没有这份：不算训过
        if (isModelTrained(readEntryModel(sol, registry, e), strRecipesDir)) return true;   // 20261023 ZJH 有一份训过
    }
    return !bListed;   // 20261023 ZJH 列着却一份没训 = 没训；不在清单里 = 不拦
}

QVariantMap readEntryLive(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);
    if (!pNode) return QVariantMap();
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);
    QVariantMap out;
    if (isBvSlotEntry(e)) {
        const QJsonObject tpl = slotTemplateOf(*pNode, e);
        for (const QString& k : keys.lstLive) out.insert(k, slotEffective(tpl, specs, k));
        return out;
    }
    for (const QString& k : keys.lstLive) out.insert(k, nodeEffective(*pNode, specs, k));   // 20261011 ZJH 多模板的查找期键归整个节点
    return out;
}

double passThreshold(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e) {
    const vision::FlowNode* pNode = entryNodeOf(sol, e);
    if (!pNode) return 0.0;
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);
    const QJsonObject tpl = isBvSlotEntry(e) ? slotTemplateOf(*pNode, e) : QJsonObject();
    double dMax = 0.0;   // 20261011 ZJH 门限键里最大的那个
    for (const QString& k : keys.lstThreshold) {
        const QVariant v = isBvSlotEntry(e) ? slotEffective(tpl, specs, k) : nodeEffective(*pNode, specs, k);
        dMax = std::max(dMax, v.toDouble());
    }
    return dMax;
}

bool writeEntryModel(vision::Solution* pSol, const vision::ToolRegistry& registry, BvTemplateEditor* pBv, const TemplateEntry& e,
                     const QVariantMap& model, const QString& strAuditTo, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    if (e.nTemplate >= 0) {
        // 20261011 ZJH 多模板：只换第 i 份；平键属于第 i 份时同批跟上
        QString strParse;
        QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
        if (!strParse.isEmpty()) return failAccess(pErr, strParse);
        if (e.nTemplate >= vec.size()) {
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "节点 %1 没有第 %2 份模板（清单只有 %3 份）")
                                        .arg(e.strNode).arg(e.nTemplate + 1).arg(vec.size()));
        }
        // 20261011 ZJH Q2c-T8：除建模键外还认「on」——新增的那份是停用的空模板，训练通过时连启用一起写
        const QStringList lstAllowed = templateItemModelKeys() + QStringList{QStringLiteral("on")};
        for (auto it = model.cbegin(); it != model.cend(); ++it) {
            if (!lstAllowed.contains(it.key())) {
                return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是多模板里单份模板的键").arg(it.key()));
            }
        }
        const int nOwner = flatOwnerIndex(vec, flatItemOf(*pNode, specs));   // 20261011 ZJH 平键此刻属于哪一份（写之前认）
        TemplateItem& item = vec[e.nTemplate];
        if (model.contains(QStringLiteral("refImage"))) item.strRefImage = model.value(QStringLiteral("refImage")).toString();
        if (model.contains(QStringLiteral("modelRoi"))) item.roiModel = model.value(QStringLiteral("modelRoi")).toMap();
        if (model.contains(QStringLiteral("maskFile"))) item.strMaskFile = model.value(QStringLiteral("maskFile")).toString();
        if (model.contains(QStringLiteral("clutterFile"))) item.strClutterFile = model.value(QStringLiteral("clutterFile")).toString();
        if (model.contains(QStringLiteral("origin"))) {
            const QVariantMap g = model.value(QStringLiteral("origin")).toMap();   // 20261011 ZJH 空 = 撤掉原点（回到质心 + 节点级偏移）
            item.bHasOrigin = !g.isEmpty();
            item.dOriginRow = g.value(QStringLiteral("row")).toDouble();
            item.dOriginCol = g.value(QStringLiteral("col")).toDouble();
        }
        if (model.contains(QStringLiteral("on"))) item.bOn = model.value(QStringLiteral("on")).toBool();   // 20261011 ZJH 启用 / 停用
        QString strBad;
        if (!validateList(vec, &strBad)) return failAccess(pErr, strBad);   // 20261011 ZJH 与算子同一套规则：参考图主干撞名之类当场拒
        QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};       // 20261011 ZJH 一批：清单 +（平键属于它时）平键
        if (nOwner == e.nTemplate) {
            batch.insert(QStringLiteral("refImage"), item.strRefImage);
            batch.insert(QStringLiteral("modelRoi"), item.roiModel);
            batch.insert(QStringLiteral("maskFile"), item.strMaskFile);
            batch.insert(QStringLiteral("clutterFile"), item.strClutterFile);
        }
        return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(), strAuditTo);
    }
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);
    QVariantMap batch;   // 20261011 ZJH 只收建模键；混进别的键是调用方写错了，当场拒
    for (auto it = model.cbegin(); it != model.cend(); ++it) {
        if (!keys.lstModel.contains(it.key())) {
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是 %2 的建模参数").arg(it.key(), pNode->strType));
        }
        batch.insert(it.key(), it.value());
    }
    if (isBvSlotEntry(e)) {
        // 20261011 ZJH BV 按品种：经编辑器——载入那一槽（记 editSlot）→ 改缓冲 → 写回那一槽
        if (!pBv) {
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "按品种的 BV 模板要经 BV 模板编辑器写，这里没有接上编辑器"));
        }
        if (!pBv->selectTarget(e.strStation, e.strNode, BvSlotRef{e.nProduct, e.nSlot}, pErr)) return false;
        if (!pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(), strAuditTo)) return false;
        bool bWrote = false;   // 20261011 ZJH 写回那一槽（没变不写）
        return pBv->mirror(e.strStation, e.strNode, &bWrote, pErr);
    }
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(), strAuditTo);   // 20261011 ZJH 单份 / 不分品种：节点键一批
}

bool writeEntryLive(vision::Solution* pSol, const vision::ToolRegistry& registry, BvTemplateEditor* pBv, const TemplateEntry& e,
                    const QString& strKey, const QVariant& value, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    const TrainKeys keys = trainKeysOf(pNode->strType, registry.paramSpecs(pNode->strType));
    if (!keys.lstLive.contains(strKey)) {
        return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "「%1」不是改了就生效的查找参数").arg(strKey));
    }
    if (isBvSlotEntry(e)) {
        if (!pBv) {
            return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "按品种的 BV 模板要经 BV 模板编辑器写，这里没有接上编辑器"));
        }
        if (!pBv->selectTarget(e.strStation, e.strNode, BvSlotRef{e.nProduct, e.nSlot}, pErr)) return false;
        if (!pSol->setParam(e.strStation, e.strNode, strKey, value, registry, pErr)) return false;
        bool bWrote = false;
        return pBv->mirror(e.strStation, e.strNode, &bWrote, pErr);
    }
    return pSol->setParam(e.strStation, e.strNode, strKey, value, registry, pErr);   // 20261011 ZJH 节点键：逐键审计、热更新
}

QVariantMap evalOverrides(const vision::Solution& sol, const vision::ToolRegistry& registry, const TemplateEntry& e, const QVariantMap& model, double dFloor) {
    QVariantMap out;   // 20261011 ZJH 交给 prepareEvalFlow 的覆盖
    const vision::FlowNode* pNode = entryNodeOf(sol, e);
    if (!pNode) return out;
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    const TrainKeys keys = trainKeysOf(pNode->strType, specs);
    // 20261011 ZJH Q2c 评审 F6：灰度 / 形变匹配换了建模输入就当场重训、把模型写回 modelFile——离线评估时指到临时目录，产线那份与旧版本那份都不碰
    const bool bTempModel = e.eKind == TrainKind::Template && e.nTemplate < 0 && e.strToolType != QLatin1String("ShapeMatch") && !keys.strModelFileKey.isEmpty();
    // 20261011 ZJH 查找门限键（HALCON 的查找阈值；判定下限不影响分数，不动它）：BV = acceptScore，其余 = minScore
    const QString strFindKey = e.eKind == TrainKind::BvSlot ? QStringLiteral("acceptScore") : QStringLiteral("minScore");
    if (e.nTemplate >= 0) {
        // 20261011 ZJH 多模板：这一份换上 model 并启用，其余停用——节点只用这一份找，分数才是这一份的
        QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString());
        for (int i = 0; i < vec.size(); ++i) vec[i].bOn = (i == e.nTemplate);
        if (e.nTemplate < vec.size()) {
            TemplateItem& item = vec[e.nTemplate];
            if (model.contains(QStringLiteral("refImage"))) item.strRefImage = model.value(QStringLiteral("refImage")).toString();
            if (model.contains(QStringLiteral("modelRoi"))) item.roiModel = model.value(QStringLiteral("modelRoi")).toMap();
            if (model.contains(QStringLiteral("maskFile"))) item.strMaskFile = model.value(QStringLiteral("maskFile")).toString();
            if (model.contains(QStringLiteral("clutterFile"))) item.strClutterFile = model.value(QStringLiteral("clutterFile")).toString();
            if (model.contains(QStringLiteral("origin"))) {
                const QVariantMap g = model.value(QStringLiteral("origin")).toMap();
                item.bHasOrigin = !g.isEmpty();
                item.dOriginRow = g.value(QStringLiteral("row")).toDouble();
                item.dOriginCol = g.value(QStringLiteral("col")).toDouble();
            }
        }
        out.insert(keyTemplates(), serializeTemplates(vec));
        out.insert(strFindKey, dFloor);
        return out;
    }
    if (isBvSlotEntry(e)) {
        // 20261011 ZJH BV 按品种：products 里那一槽换上 model、门限压在槽里；限定这一品种、只试这一槽
        BvProductSets sets;
        QString strErr;
        bvParseProducts(pNode->params.value(bvKeyProducts()).toString(), &sets, &strErr);
        QJsonObject tpl = bvSlotTemplate(sets, BvSlotRef{e.nProduct, e.nSlot});
        for (auto it = model.cbegin(); it != model.cend(); ++it) tpl.insert(it.key(), QJsonValue::fromVariant(it.value()));
        tpl.insert(strFindKey, dFloor);
        bvSetSlotTemplate(&sets, BvSlotRef{e.nProduct, e.nSlot}, tpl, &strErr);
        out.insert(bvKeyProducts(), bvProductsText(sets));
        out.insert(QStringLiteral("product"), e.nProduct);
        out.insert(QStringLiteral("candStart"), e.nSlot);
        out.insert(QStringLiteral("candEnd"), e.nSlot);
        out.insert(QStringLiteral("candMask"), 31);   // 20261011 ZJH 五槽全启用（只试区间里的这一槽）
        return out;
    }
    for (auto it = model.cbegin(); it != model.cend(); ++it) out.insert(it.key(), it.value());   // 20261011 ZJH 单份 / BV 不分品种：节点键
    if (bTempModel) out.insert(keys.strModelFileKey, evalModelFileOf(e, model, model.value(keys.strModelFileKey).toString()));   // 20261011 ZJH Q2c 评审 F6
    if (keys.lstThreshold.contains(strFindKey)) out.insert(strFindKey, dFloor);
    if (e.eKind == TrainKind::BvSlot) {   // 20261011 ZJH BV 不分品种：顶层模板、只试模板 0
        out.insert(QStringLiteral("product"), -1);
        out.insert(QStringLiteral("candStart"), 0);
        out.insert(QStringLiteral("candEnd"), 0);
    }
    return out;
}

bool removeTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const TemplateEntry& e, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(e.strStation) : nullptr;
    vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;
    if (!pNode) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(e.strStation, e.strNode));
    QString strParse;
    QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
    if (!strParse.isEmpty()) return failAccess(pErr, strParse);
    if (vec.size() <= 1) return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "至少留一份模板"));
    if (e.nTemplate < 0 || e.nTemplate >= vec.size()) {
        return failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "节点 %1 没有第 %2 份模板").arg(e.strNode).arg(e.nTemplate + 1));
    }
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    const int nOwner = flatOwnerIndex(vec, flatItemOf(*pNode, specs));   // 20261011 ZJH 平键此刻属于哪一份
    vec.removeAt(e.nTemplate);
    QVariantMap batch{{keyTemplates(), serializeTemplates(vec)}};
    if (nOwner == e.nTemplate) {   // 20261011 ZJH 删掉的正是平键那份：平键改认第一份（缓冲不能指着一份已经不在的模板）
        batch.insert(QStringLiteral("refImage"), vec.first().strRefImage);
        batch.insert(QStringLiteral("modelRoi"), vec.first().roiModel);
        batch.insert(QStringLiteral("maskFile"), vec.first().strMaskFile);
        batch.insert(QStringLiteral("clutterFile"), vec.first().strClutterFile);
    }
    return pSol->setParams(e.strStation, e.strNode, batch, registry, pErr, QString(),
                           QStringLiteral("删掉模板「%1」").arg(e.strTemplate));   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
}

int addTemplateItem(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode, QString* pErr) {
    vision::StationDef* pSt = pSol ? pSol->station(strStation) : nullptr;
    vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;
    if (!pNode) {
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "工位 %1 没有节点 %2").arg(strStation, strNode));
        return -1;
    }
    if (pNode->strType != QLatin1String("ShapeMatch")) {
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "只有形状匹配能挂多份模板"));
        return -1;
    }
    const QVector<abi::ParamSpec> specs = registry.paramSpecs(pNode->strType);
    QString strParse;
    const QVector<TemplateItem> vecOld = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
    if (!strParse.isEmpty()) {
        failAccess(pErr, strParse);
        return -1;
    }
    // 20261011 ZJH Q2c 评审 F9：单份节点指定了模型文件（复用别处训好的模型）——多份模板按各自的参考图建模、用不上它，
    // 收编后第一份没有参考图要停用，产线就一个启用的模板都没有（每帧报配置错）。拒，说清怎么办
    const QString strModelFile = nodeEffective(*pNode, specs, QStringLiteral("modelFile")).toString().trimmed();
    if (vecOld.isEmpty() && !strModelFile.isEmpty()) {
        failAccess(pErr, QCoreApplication::translate("quartz::ui::TemplateAccess", "这个节点指定了模型文件 %1（复用别处训好的模型），多份模板用不上它："
                                                                                  "要挂多份模板，先在属性里清掉「模型文件」、训练出自己的参考图")
                             .arg(strModelFile));
        return -1;
    }
    // 20261011 ZJH 用 TemplateList::addTemplate：单份时先把平键收成第一份；新的一份不带参考图。再把新的那份停用——产线不训它、不受影响
    const TemplateItem flat = flatItemOf(*pNode, specs);
    QVector<TemplateItem> vec = addTemplate(vecOld, flat, specDefaultOf(specs, QStringLiteral("modelRoi")).toMap());
    vec.last().bOn = false;
    // 20261011 ZJH 单份节点本来就没训练（没有参考图）：收进来的第一份也停用——启用一份没有参考图的模板会让产线整个节点训练失败，
    // 停用则与「未训练」同一个结局（run 报未训练），不比原来更坏
    if (vecOld.isEmpty() && flat.strRefImage.isEmpty()) vec.first().bOn = false;
    if (!pSol->setParams(strStation, strNode, QVariantMap{{keyTemplates(), serializeTemplates(vec)}}, registry, pErr, QString(),
                         QStringLiteral("新增模板「%1」（停用，训练通过时启用）").arg(vec.last().strName))) {   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
        return -1;
    }
    return static_cast<int>(vec.size()) - 1;   // 20261011 ZJH 新那一份的下标
}

}   // namespace quartz::ui
