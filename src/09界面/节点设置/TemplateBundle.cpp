// 20260919 ZJH 模板存/装载：见 TemplateBundle.h 头注
#include "TemplateBundle.h"

#include "RecipeDoc.h"   // 20260922 ZJH 配方层 P2：资产前缀的唯一出处

#include "Paths.h"
#include "PathExpand.h"
#include "TemplateArtifacts.h"   // nodeParamOf：读方案里某节点的一个参数（唯一实现，不复制）

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
const QLatin1String kJsonName("template.json");
const QLatin1String kRefName("ref.png");
const QLatin1String kMaskName("mask.hobj");
const QLatin1String kClutterName("clutter.hobj");
// 20260919 ZJH 包的版本。将来改了包的形状（比如多模板要存一串）靠它拒绝旧包，
// 而不是让旧包被"读成一半"——那种错会在产线上表现为"模板装上了但结果不对"
constexpr int kBundleVersion = 1;

// 20260919 ZJH 拷一个文件，目标已存在先删。QFile::copy 在目标存在时直接返回 false，
// 而"装载模板"这个动作的语义就是覆盖——不先删会让第二次装载静默失败
bool copyOver(const QString& strFrom, const QString& strTo, QString* pErr) {
    if (strFrom.isEmpty()) return true;   // 没有这一份（比如没设掩模）：不是错
    if (!QFile::exists(strFrom)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "文件不在：%1").arg(strFrom);
        return false;
    }
    if (QFile::exists(strTo) && !QFile::remove(strTo)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "旧文件删不掉（可能被占用）：%1").arg(strTo);
        return false;
    }
    if (!QFile::copy(strFrom, strTo)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "拷贝失败：%1 → %2").arg(strFrom, strTo);
        return false;
    }
    return true;
}

const vision::FlowNode* nodeOf(const vision::Solution& solution, const QString& strStation, const QString& strNode) {
    const vision::StationDef* pDef = solution.station(strStation);
    return pDef ? pDef->flow.node(strNode) : nullptr;
}
}   // namespace

QStringList templateParamGroups() {
    return {QStringLiteral("模型"), QStringLiteral("建模"), QStringLiteral("负区域"), QStringLiteral("原点")};   // 20260930 ZJH P6c：与插件 ParamSpec::strGroup 原文逐字比对，不随界面语言变（i18n: skip）
}

bool canExportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                       const QString& strStation, const QString& strNode, QString* pWhyNot) {
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);
    if (!pNode) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "节点不在方案里");
        return false;
    }
    bool bHasRef = false;
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {
        if (sp.strKey == QLatin1String("refImage")) { bHasRef = true; break; }
    }
    if (!bHasRef) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "这个算子没有模板可存");
        return false;
    }
    const QString strRef = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));
    if (strRef.isEmpty() || !QFile::exists(strRef)) {
        // 20260922 ZJH 措辞要看清是哪一种"没有"。配了模板清单的节点，参考图与资产都在清单的每一条里、
        // **节点级那几个键本来就是空的**——对这种节点说「还没建过模」是假话：它明明有 N 份模型。
        // 本文件从头到尾只认节点级参数（版本号那条注释早写着"将来多模板要存一串"），
        // 所以这里仍然是拒绝，只是把**为什么**说对。
        // 注意只改措辞、不改判据：节点级 refImage 非空时照旧可以导出（多模板节点也一样），
        // 那是 09-20 用例「装模板包不会动目的地节点的多模板清单」钉住的既有行为
        if (pWhyNot) {
            *pWhyNot = nodeParamOf(solution, strStation, strNode, QStringLiteral("templates")).trimmed().isEmpty()
                           ? QCoreApplication::translate("quartz::ui::TemplateBundle", "还没建过模，没有可存的模板")
                           : QCoreApplication::translate("quartz::ui::TemplateBundle", "这个节点用的是多模板清单，参考图在清单的每一条里，"
                                            "而模板包只存节点级的那一份——暂不支持多模板");
        }
        return false;
    }
    return true;
}

bool exportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr) {
    QString strWhyNot;
    if (!canExportTemplate(solution, registry, strStation, strNode, &strWhyNot)) {
        if (pErr) *pErr = strWhyNot;
        return false;
    }
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);
    if (!QDir().mkpath(strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "建不了目录：%1").arg(strDir);
        return false;
    }

    // ---- 参数：按组挑 ----
    QJsonObject oParams;
    const QStringList lstGroups = templateParamGroups();
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {
        if (!lstGroups.contains(sp.strGroup)) continue;
        // 20260919 ZJH 三个**路径**参数不进 JSON：它们指向磁盘上的具体位置，跟着包走只会在目的地
        // 指向一个不存在的路径。资产本身另外拷成 ref.png / mask.hobj / clutter.hobj，
        // 装载时按目的地的 assets 目录重新指
        if (sp.strKey == QLatin1String("refImage") || sp.strKey == QLatin1String("maskFile")
            || sp.strKey == QLatin1String("clutterFile") || sp.strKey == QLatin1String("modelFile")) continue;
        // 20260919 ZJH 按钮型参数（训练/检视）不是值，存了也没意义
        if (sp.type == abi::ParamType::Button) continue;
        const QVariant var = pNode->params.contains(sp.strKey) ? pNode->params.value(sp.strKey) : sp.varDefault;
        oParams.insert(sp.strKey, QJsonValue::fromVariant(var));
    }

    QJsonObject oRoot;
    oRoot.insert(QStringLiteral("version"), kBundleVersion);
    oRoot.insert(QStringLiteral("toolType"), pNode->strType);
    oRoot.insert(QStringLiteral("fromStation"), strStation);
    oRoot.insert(QStringLiteral("fromNode"), strNode);
    oRoot.insert(QStringLiteral("params"), oParams);

    // ---- 资产 ----
    const QString strRef = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));
    if (!copyOver(strRef, strDir + QLatin1Char('/') + kRefName, pErr)) return false;
    const QString strMask = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("maskFile")));
    if (!strMask.isEmpty() && QFile::exists(strMask)) {
        if (!copyOver(strMask, strDir + QLatin1Char('/') + kMaskName, pErr)) return false;
        oRoot.insert(QStringLiteral("hasMask"), true);
    }
    const QString strClutter = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("clutterFile")));
    if (!strClutter.isEmpty() && QFile::exists(strClutter)) {
        if (!copyOver(strClutter, strDir + QLatin1Char('/') + kClutterName, pErr)) return false;
        oRoot.insert(QStringLiteral("hasClutter"), true);
    }

    // 20260919 ZJH **不拷 .gshm 训练产物**：模型是参考图 + 参数训出来的，装载之后立刻会重训一次。
    // 拷过去反而危险——HALCON 的模型文件与版本相关，跨版本装上一份旧模型是"读得进但行为不同"的坑
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);
    if (!fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "写不了 %1").arg(fJson.fileName());
        return false;
    }
    fJson.write(QJsonDocument(oRoot).toJson(QJsonDocument::Indented));
    fJson.close();
    return true;
}

bool importTemplate(vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr) {
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);
    if (!pNode) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "节点不在方案里");
        return false;
    }
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);
    if (!fJson.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这个目录里没有 %1，不像是一个模板包").arg(QString(kJsonName));
        return false;
    }
    const QJsonObject oRoot = QJsonDocument::fromJson(fJson.readAll()).object();
    fJson.close();   // 20260919 ZJH 读完立刻关：与 TemplateArtifacts 的既有纪律同款（Windows 共享语义）

    const int nVer = oRoot.value(QStringLiteral("version")).toInt();
    if (nVer != kBundleVersion) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包版本是 %1，本软件认的是 %2").arg(nVer).arg(kBundleVersion);
        return false;
    }
    const QString strType = oRoot.value(QStringLiteral("toolType")).toString();
    if (strType != pNode->strType) {
        // 20260919 ZJH 类型对不上当场拒绝：形状匹配与灰度匹配的建模参数根本不是一回事，
        // 硬装上去的表现是一半参数被拒、另一半生效，得到一个谁也说不清的状态
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这份模板是给「%1」用的，当前节点是「%2」").arg(strType, pNode->strType);
        return false;
    }
    const QString strRefSrc = strDir + QLatin1Char('/') + kRefName;
    if (!QFile::exists(strRefSrc)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包里没有参考图（%1）").arg(QString(kRefName));
        return false;
    }

    // ---- 资产拷进本方案的 assets，按**目的地节点**命名 ----
    // 20260919 ZJH 与训练链写出来的那一份同名（assets/<工位>/<节点>.ref.png）：
    // 下一次重训会原地覆盖，不会在目录里留下两份对不上的资产
    // 20260922 ZJH 配方层 P2：装模板包进来时，资产也要落到**当前配方**自己的目录下。
    // 不然在 φ12 上装一个模板包会把 φ8 的同名资产覆盖掉（两份配方的工位名与节点名往往一样）
    const QString strAssetPrefix = vision::assetPrefixOf(solution);
    const QString strAssetDir = foundation::Paths::recipes() + QLatin1Char('/') + strAssetPrefix + QLatin1Char('/') + strStation;
    if (!QDir().mkpath(strAssetDir)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "建不了资产目录：%1").arg(strAssetDir);
        return false;
    }
    const QString strRefRel = QStringLiteral("%1/%2/%3.ref.png").arg(strAssetPrefix, strStation, strNode);
    if (!copyOver(strRefSrc, foundation::Paths::recipes() + QLatin1Char('/') + strRefRel, pErr)) return false;

    QString strMaskRel, strClutterRel;
    if (QFile::exists(strDir + QLatin1Char('/') + kMaskName)) {
        strMaskRel = QStringLiteral("%1/%2/%3.mask.hobj").arg(strAssetPrefix, strStation, strNode);
        if (!copyOver(strDir + QLatin1Char('/') + kMaskName,
                      foundation::Paths::recipes() + QLatin1Char('/') + strMaskRel, pErr)) return false;
    }
    if (QFile::exists(strDir + QLatin1Char('/') + kClutterName)) {
        strClutterRel = QStringLiteral("%1/%2/%3.clutter.hobj").arg(strAssetPrefix, strStation, strNode);
        if (!copyOver(strDir + QLatin1Char('/') + kClutterName,
                      foundation::Paths::recipes() + QLatin1Char('/') + strClutterRel, pErr)) return false;
    }

    // ---- 参数：一条一条经 setParam 落，让校验与钳位照常生效 ----
    // 20260919 ZJH 不直接写 node.params：那会绕过 Solution::setParam 里的校验/钳位/热更新/审计，
    // 一份手改坏的包就能把方案改成算子拒绝加载的样子（设计 §6.2「提交只有一条路」）
    const QJsonObject oParams = oRoot.value(QStringLiteral("params")).toObject();
    const QStringList lstGroups = templateParamGroups();
    QStringList lstFailed;
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {
        if (!lstGroups.contains(sp.strGroup)) continue;
        if (!oParams.contains(sp.strKey)) continue;
        QString strOne;
        QStringList lstFixes;
        if (!solution.setParam(strStation, strNode, sp.strKey, oParams.value(sp.strKey).toVariant(),
                               registry, &strOne, &lstFixes)) {
            lstFailed << QCoreApplication::translate("quartz::ui::TemplateBundle", "%1（%2）").arg(sp.strKey, strOne);
        }
    }
    // 路径三件最后落：它们指向刚拷过去的那几份
    QString strOne;
    QStringList lstFixes;
    if (!solution.setParam(strStation, strNode, QStringLiteral("refImage"), strRefRel, registry, &strOne, &lstFixes)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "参考图指不过去：%1").arg(strOne);
        return false;
    }
    solution.setParam(strStation, strNode, QStringLiteral("maskFile"), strMaskRel, registry, &strOne, &lstFixes);
    solution.setParam(strStation, strNode, QStringLiteral("clutterFile"), strClutterRel, registry, &strOne, &lstFixes);
    // 20260919 ZJH modelFile 清空：它是训练产物的落脚点，指着**来源节点**那一份没有意义。
    // 清空之后算子按 refImage 算 stem（与 TemplateArtifacts 的 stem 规则一致），重训会写到本节点名下
    solution.setParam(strStation, strNode, QStringLiteral("modelFile"), QString(), registry, &strOne, &lstFixes);

    if (!lstFailed.isEmpty()) {
        // 20260919 ZJH 部分参数被拒**不算失败**：资产与其余参数都已经落好，模板是能用的。
        // 但必须把被拒的那几条点名报出来——静默吞掉会让用户以为整份都装上了
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "已装载，但这几个参数被拒：%1").arg(lstFailed.join(QCoreApplication::translate("quartz::ui::TemplateBundle", "；")));
    }
    return true;
}

}   // namespace quartz::ui
