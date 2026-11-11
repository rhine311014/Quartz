// 20260919 ZJH 模板存/装载：见 TemplateBundle.h 头注
#include "TemplateBundle.h"

#include "RecipeDoc.h"   // 20260922 ZJH 配方层 P2：资产前缀的唯一出处

#include "Paths.h"
#include "PathExpand.h"
#include "TemplateArtifacts.h"   // nodeParamOf：读方案里某节点的一个参数（唯一实现，不复制）
#include "TemplateCandidate.h"   // 20261111 ZJH S3 修：originOffset（多模板那一份存包时原点换成偏移）
#include "TemplateEntries.h"     // 20261111 ZJH S3 修：templateFileSafe
#include "TemplateList.h"        // 20261111 ZJH S3 修：多模板清单（存包取那一份）

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>   // 20261111 ZJH S3 修：读包时认的键集
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
const QLatin1String kJsonName("template.json");  // 20261031 ZJH 包里的参数与元信息文件名
const QLatin1String kRefName("ref.png");         // 20261031 ZJH 包里的参考图文件名
const QLatin1String kMaskName("mask.hobj");      // 20261031 ZJH 包里的掩模文件名（有才写）
const QLatin1String kClutterName("clutter.hobj");  // 20261031 ZJH 包里的负区域文件名（有才写）
// 20260919 ZJH 包的版本。将来改了包的形状（比如多模板要存一串）靠它拒绝旧包，
// 而不是让旧包被"读成一半"——那种错会在产线上表现为"模板装上了但结果不对"
constexpr int kBundleVersion = 1;

// 20260919 ZJH 拷一个文件，目标已存在先删。QFile::copy 在目标存在时直接返回 false，
// 而"装载模板"这个动作的语义就是覆盖——不先删会让第二次装载静默失败
bool copyOver(const QString& strFrom, const QString& strTo, QString* pErr) {
    if (strFrom.isEmpty()) return true;   // 没有这一份（比如没设掩模）：不是错
    if (!QFile::exists(strFrom)) {        // 20261031 ZJH 源文件不在
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "文件不在：%1").arg(strFrom);  // 20261031 ZJH 写明缺的是哪个文件
        return false;                     // 20261031 ZJH 拷不成
    }
    if (QFile::exists(strTo) && !QFile::remove(strTo)) {  // 20261031 ZJH 目标已在且删不掉
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "旧文件删不掉（可能被占用）：%1").arg(strTo);  // 20261031 ZJH 写明删不掉的文件
        return false;  // 20261031 ZJH 拷不成
    }
    if (!QFile::copy(strFrom, strTo)) {  // 20261031 ZJH 拷贝本身失败
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "拷贝失败：%1 → %2").arg(strFrom, strTo);  // 20261031 ZJH 写明从哪拷到哪
        return false;                    // 20261031 ZJH 拷不成
    }
    return true;  // 20261031 ZJH 拷好了
}

// 20261031 ZJH 按工位名与节点名在方案里找节点，找不到交回空指针
const vision::FlowNode* nodeOf(const vision::Solution& solution, const QString& strStation, const QString& strNode) {
    const vision::StationDef* pDef = solution.station(strStation);  // 20261031 ZJH 先找工位
    return pDef ? pDef->flow.node(strNode) : nullptr;               // 20261031 ZJH 工位在才找节点
}

// 20261111 ZJH S3 修（评审 I4c）：参考图 / 掩模的相对路径 → 绝对路径。strRecipesDir 非空按它解析，空按全局 recipes（abi::resolveRecipePath）
QString resolveUnder(const QString& strRecipesDir, const QString& strRel) {
    if (strRecipesDir.isEmpty()) return abi::resolveRecipePath(strRel);   // 20261111 ZJH 老用法：全局 recipes
    const QString strExpanded = abi::expandEnv(strRel);                   // 20261111 ZJH 先展开环境变量
    if (strExpanded.isEmpty() || !QDir::isRelativePath(strExpanded)) return strExpanded;   // 20261111 ZJH 空串 / 绝对路径原样
    return QDir(strRecipesDir).filePath(strExpanded);                    // 20261111 ZJH 相对路径接在给定的 recipes 目录下
}

// 20261111 ZJH S3 修：这个键是不是「跟着模板走」的参数：参数组在模板参数组里、不是路径键、不是按钮（读包 / 存包共用的筛法）
bool carriedParamSpec(const abi::ParamSpec& sp) {
    if (!templateParamGroups().contains(sp.strGroup)) return false;   // 20261111 ZJH 不在模板参数组里
    if (sp.strKey == QLatin1String("refImage") || sp.strKey == QLatin1String("maskFile") || sp.strKey == QLatin1String("clutterFile")
        || sp.strKey == QLatin1String("modelFile")) return false;     // 20261111 ZJH 四个路径键不进 JSON（资产另外拷）
    return sp.type != abi::ParamType::Button;                         // 20261111 ZJH 按钮键不是值
}

// 20261111 ZJH S3 修：把一个包写进 strDir（目录不在就建）：template.json + ref.png（必须）+ mask.hobj / clutter.hobj（路径非空且文件在才写）。
// oParams = 要写进 template.json 的参数对象；strRefAbs / strMaskAbs / strClutterAbs = 三个资产的绝对路径。成功交回真
bool writeBundleDir(const QString& strDir, const QString& strToolType, const QString& strFromStation, const QString& strFromNode, const QJsonObject& oParams,
                    const QString& strRefAbs, const QString& strMaskAbs, const QString& strClutterAbs, QString* pErr) {
    if (!QDir().mkpath(strDir)) {   // 20261111 ZJH 目标目录建不出来（不可写 / 被文件占着）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "建不了目录：%1").arg(strDir);
        return false;
    }
    QJsonObject oRoot;   // 20261111 ZJH template.json 的根对象
    oRoot.insert(QStringLiteral("version"), kBundleVersion);
    oRoot.insert(QStringLiteral("toolType"), strToolType);
    oRoot.insert(QStringLiteral("fromStation"), strFromStation);
    oRoot.insert(QStringLiteral("fromNode"), strFromNode);
    oRoot.insert(QStringLiteral("params"), oParams);
    if (!copyOver(strRefAbs, strDir + QLatin1Char('/') + kRefName, pErr)) return false;   // 20261111 ZJH 参考图必须有
    if (!strMaskAbs.isEmpty() && QFile::exists(strMaskAbs)) {   // 20261111 ZJH 有掩模
        if (!copyOver(strMaskAbs, strDir + QLatin1Char('/') + kMaskName, pErr)) return false;
        oRoot.insert(QStringLiteral("hasMask"), true);
    }
    if (!strClutterAbs.isEmpty() && QFile::exists(strClutterAbs)) {   // 20261111 ZJH 有负区域
        if (!copyOver(strClutterAbs, strDir + QLatin1Char('/') + kClutterName, pErr)) return false;
        oRoot.insert(QStringLiteral("hasClutter"), true);
    }
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);   // 20261111 ZJH template.json
    if (!fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "写不了 %1").arg(fJson.fileName());
        return false;
    }
    fJson.write(QJsonDocument(oRoot).toJson(QJsonDocument::Indented));
    fJson.close();
    return true;
}
}   // namespace

// 20261031 ZJH 跟着模板走的参数组名（与插件规格里的组名逐字比对）
QStringList templateParamGroups() {
    return {QStringLiteral("模型"), QStringLiteral("建模"), QStringLiteral("负区域"), QStringLiteral("原点")};   // 20260930 ZJH P6c：与插件 ParamSpec::strGroup 原文逐字比对，不随界面语言变（i18n: skip）
}

// 20261031 ZJH 这个节点能不能导出模板：要节点在、算子规格里有参考图参数、参考图文件真的在
bool canExportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                       const QString& strStation, const QString& strNode, QString* pWhyNot, const QString& strRecipesDir) {
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);  // 20261031 ZJH 在方案里找这个节点
    if (!pNode) {  // 20261031 ZJH 节点不在
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "节点不在方案里");  // 20261031 ZJH 写明原因
        return false;  // 20261031 ZJH 不能导出
    }
    bool bHasRef = false;  // 20261031 ZJH 算子规格里有没有参考图参数（模板类算子才有）
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {  // 20261031 ZJH 逐条看这个算子的参数规格
        if (sp.strKey == QLatin1String("refImage")) { bHasRef = true; break; }  // 20261031 ZJH 找到参考图参数就停
    }
    if (!bHasRef) {  // 20261031 ZJH 不是模板类算子
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "这个算子没有模板可存");  // 20261031 ZJH 写明原因
        return false;  // 20261031 ZJH 不能导出
    }
    const QString strRef = resolveUnder(strRecipesDir, nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));  // 20261031 ZJH 参考图的绝对路径
    if (!strRef.isEmpty() && !QFile::exists(strRef)) {   // 20261111 ZJH S3 修（评审 S7②）：路径填着而文件不在（换了机器、assets 没拷过来）——不是「还没建过模」，说对
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "参考图文件不在：%1（换了机器、assets 没拷过来？重新框一次并训练即可重建）").arg(strRef);
        return false;
    }
    if (strRef.isEmpty()) {  // 20261031 ZJH 参考图没设
        // 20260922 ZJH 措辞要看清是哪一种"没有"。配了模板清单的节点，参考图与资产都在清单的每一条里、
        // **节点级那几个键本来就是空的**——对这种节点说「还没建过模」是假话：它明明有 N 份模型。
        // 本文件从头到尾只认节点级参数（版本号那条注释早写着"将来多模板要存一串"），
        // 所以这里仍然是拒绝，只是把**为什么**说对。
        // 注意只改措辞、不改判据：节点级 refImage 非空时照旧可以导出（多模板节点也一样），
        // 那是 09-20 用例「装模板包不会动目的地节点的多模板清单」钉住的既有行为
        if (pWhyNot) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 有多模板清单时说是多模板、暂不支持，没有时说还没建过模
            *pWhyNot = nodeParamOf(solution, strStation, strNode, QStringLiteral("templates")).trimmed().isEmpty()
                           ? QCoreApplication::translate("quartz::ui::TemplateBundle", "还没建过模，没有可存的模板")
                           : QCoreApplication::translate("quartz::ui::TemplateBundle", "这个节点用的是多模板清单，参考图在清单的每一条里，"
                                            "而模板包只存节点级的那一份——暂不支持多模板");
        }
        return false;  // 20261031 ZJH 不能导出
    }
    return true;       // 20261031 ZJH 可以导出
}

// 20261031 ZJH 把节点的模板导出到目录：挑出模板参数组写进 template.json，参考图 / 掩模 / 负区域拷成固定文件名
bool exportTemplate(const vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr, const QString& strRecipesDir) {
    QString strWhyNot;  // 20261031 ZJH 不能导出时的原因
    if (!canExportTemplate(solution, registry, strStation, strNode, &strWhyNot, strRecipesDir)) {  // 20261031 ZJH 先查能不能导出
        if (pErr) *pErr = strWhyNot;  // 20261031 ZJH 原因原样交给调用方
        return false;                 // 20261031 ZJH 导出失败
    }
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);  // 20261031 ZJH 前面已查过，节点一定在
    if (!QDir().mkpath(strDir)) {     // 20261031 ZJH 目标目录建不出来
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "建不了目录：%1").arg(strDir);  // 20261031 ZJH 写明是哪个目录
        return false;                 // 20261031 ZJH 导出失败
    }

    // ---- 参数：按组挑 ----
    QJsonObject oParams;  // 20261031 ZJH 挑出来的参数
    const QStringList lstGroups = templateParamGroups();  // 20261031 ZJH 跟着模板走的参数组
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {  // 20261031 ZJH 逐条看这个算子的参数规格
        if (!lstGroups.contains(sp.strGroup)) continue;                     // 20261031 ZJH 不在模板参数组里的不带
        // 20260919 ZJH 三个**路径**参数不进 JSON：它们指向磁盘上的具体位置，跟着包走只会在目的地
        // 指向一个不存在的路径。资产本身另外拷成 ref.png / mask.hobj / clutter.hobj，
        // 装载时按目的地的 assets 目录重新指
        // 20261031 ZJH 四个路径参数不进 JSON，资产另外拷
        if (sp.strKey == QLatin1String("refImage") || sp.strKey == QLatin1String("maskFile")
            || sp.strKey == QLatin1String("clutterFile") || sp.strKey == QLatin1String("modelFile")) continue;
        // 20260919 ZJH 按钮型参数（训练/检视）不是值，存了也没意义
        if (sp.type == abi::ParamType::Button) continue;  // 20261031 ZJH 按钮型参数跳过
        const QVariant var = pNode->params.contains(sp.strKey) ? pNode->params.value(sp.strKey) : sp.varDefault;  // 20261031 ZJH 节点上有值取节点的，没有取规格缺省
        oParams.insert(sp.strKey, QJsonValue::fromVariant(var));  // 20261031 ZJH 写进参数对象
    }

    QJsonObject oRoot;  // 20261031 ZJH template.json 的根对象
    oRoot.insert(QStringLiteral("version"), kBundleVersion);  // 20261031 ZJH 包的版本，装载时据此拒绝不认识的包
    oRoot.insert(QStringLiteral("toolType"), pNode->strType);  // 20261031 ZJH 算子类型，装载时核对
    oRoot.insert(QStringLiteral("fromStation"), strStation);   // 20261031 ZJH 来源工位（只作记录）
    oRoot.insert(QStringLiteral("fromNode"), strNode);         // 20261031 ZJH 来源节点（只作记录）
    oRoot.insert(QStringLiteral("params"), oParams);           // 20261031 ZJH 挑出来的参数

    // ---- 资产 ----
    // 20261031 ZJH 参考图的绝对路径
    const QString strRef = resolveUnder(strRecipesDir, nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));
    if (!copyOver(strRef, strDir + QLatin1Char('/') + kRefName, pErr)) return false;  // 20261031 ZJH 参考图必须有，拷成 ref.png
    // 20261031 ZJH 掩模的绝对路径
    const QString strMask = resolveUnder(strRecipesDir, nodeParamOf(solution, strStation, strNode, QStringLiteral("maskFile")));
    if (!strMask.isEmpty() && QFile::exists(strMask)) {  // 20261031 ZJH 设了掩模且文件在
        if (!copyOver(strMask, strDir + QLatin1Char('/') + kMaskName, pErr)) return false;  // 20261031 ZJH 拷成 mask.hobj
        oRoot.insert(QStringLiteral("hasMask"), true);   // 20261031 ZJH 记下包里有掩模
    }
    // 20261031 ZJH 负区域的绝对路径
    const QString strClutter = resolveUnder(strRecipesDir, nodeParamOf(solution, strStation, strNode, QStringLiteral("clutterFile")));
    if (!strClutter.isEmpty() && QFile::exists(strClutter)) {  // 20261031 ZJH 设了负区域且文件在
        if (!copyOver(strClutter, strDir + QLatin1Char('/') + kClutterName, pErr)) return false;  // 20261031 ZJH 拷成 clutter.hobj
        oRoot.insert(QStringLiteral("hasClutter"), true);      // 20261031 ZJH 记下包里有负区域
    }

    // 20260919 ZJH **不拷 .gshm 训练产物**：模型是参考图 + 参数训出来的，装载之后立刻会重训一次。
    // 拷过去反而危险——HALCON 的模型文件与版本相关，跨版本装上一份旧模型是"读得进但行为不同"的坑
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);
    if (!fJson.open(QIODevice::WriteOnly | QIODevice::Truncate)) {  // 20261031 ZJH 打开 template.json，清空重写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "写不了 %1").arg(fJson.fileName());  // 20261031 ZJH 写明写不了的文件
        return false;  // 20261031 ZJH 导出失败
    }
    fJson.write(QJsonDocument(oRoot).toJson(QJsonDocument::Indented));  // 20261031 ZJH 根对象按缩进格式写出，方便人看
    fJson.close();     // 20261031 ZJH 写完关掉
    return true;       // 20261031 ZJH 导出成功
}

// 20261031 ZJH 从目录装回模板：核版本与算子类型，资产拷进本配方的资产目录，参数经 setParam 一条一条落
bool importTemplate(vision::Solution& solution, const vision::ToolRegistry& registry,
                    const QString& strStation, const QString& strNode,
                    const QString& strDir, QString* pErr) {
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);  // 20261031 ZJH 在方案里找目的地节点
    if (!pNode) {  // 20261031 ZJH 节点不在
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "节点不在方案里");  // 20261031 ZJH 写明原因
        return false;  // 20261031 ZJH 装载失败
    }
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);  // 20261031 ZJH 包里的 template.json
    if (!fJson.open(QIODevice::ReadOnly)) {              // 20261031 ZJH 打不开：不像模板包
        // 20261031 ZJH 写明缺的是哪个文件
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这个目录里没有 %1，不像是一个模板包").arg(QString(kJsonName));
        return false;  // 20261031 ZJH 装载失败
    }
    const QJsonObject oRoot = QJsonDocument::fromJson(fJson.readAll()).object();  // 20261031 ZJH 一次读完并解析成对象
    fJson.close();   // 20260919 ZJH 读完立刻关：与 TemplateArtifacts 的既有纪律同款（Windows 共享语义）

    const int nVer = oRoot.value(QStringLiteral("version")).toInt();              // 20261031 ZJH 包的版本号
    if (nVer != kBundleVersion) {  // 20261031 ZJH 版本不认识
        // 20261031 ZJH 写明包的版本与本软件认的版本
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包版本是 %1，本软件认的是 %2").arg(nVer).arg(kBundleVersion);
        return false;              // 20261031 ZJH 装载失败
    }
    const QString strType = oRoot.value(QStringLiteral("toolType")).toString();  // 20261031 ZJH 包记的算子类型
    if (strType != pNode->strType) {  // 20261031 ZJH 与目的地节点的算子类型不同
        // 20260919 ZJH 类型对不上当场拒绝：形状匹配与灰度匹配的建模参数根本不是一回事，
        // 硬装上去的表现是一半参数被拒、另一半生效，得到一个谁也说不清的状态
        // 20261031 ZJH 写明包是给哪种算子的、当前节点是哪种
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这份模板是给「%1」用的，当前节点是「%2」").arg(strType, pNode->strType);
        return false;  // 20261031 ZJH 装载失败
    }
    const QString strRefSrc = strDir + QLatin1Char('/') + kRefName;  // 20261031 ZJH 包里参考图的路径
    if (!QFile::exists(strRefSrc)) {  // 20261031 ZJH 包里没有参考图
        // 20261031 ZJH 写明缺参考图
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包里没有参考图（%1）").arg(QString(kRefName));
        return false;                 // 20261031 ZJH 装载失败
    }

    // ---- 资产拷进本方案的 assets，按**目的地节点**命名 ----
    // 20260919 ZJH 与训练链写出来的那一份同名（assets/<工位>/<节点>.ref.png）：
    // 下一次重训会原地覆盖，不会在目录里留下两份对不上的资产
    // 20260922 ZJH 配方层 P2：装模板包进来时，资产也要落到**当前配方**自己的目录下。
    // 不然在 φ12 上装一个模板包会把 φ8 的同名资产覆盖掉（两份配方的工位名与节点名往往一样）
    const QString strAssetPrefix = vision::assetPrefixOf(solution);  // 20261031 ZJH 本配方的资产前缀
    // 20261031 ZJH 资产目录：配方根目录下的资产前缀再加工位名
    const QString strAssetDir = foundation::Paths::recipes() + QLatin1Char('/') + strAssetPrefix + QLatin1Char('/') + strStation;
    if (!QDir().mkpath(strAssetDir)) {  // 20261031 ZJH 资产目录建不出来
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "建不了资产目录：%1").arg(strAssetDir);  // 20261031 ZJH 写明是哪个目录
        return false;                   // 20261031 ZJH 装载失败
    }
    const QString strRefRel = QStringLiteral("%1/%2/%3.ref.png").arg(strAssetPrefix, strStation, strNode);           // 20261031 ZJH 参考图的相对路径，按目的地节点命名
    if (!copyOver(strRefSrc, foundation::Paths::recipes() + QLatin1Char('/') + strRefRel, pErr)) return false;       // 20261031 ZJH 参考图拷进资产目录

    QString strMaskRel, strClutterRel;  // 20261031 ZJH 掩模、负区域的相对路径，包里没有就留空
    if (QFile::exists(strDir + QLatin1Char('/') + kMaskName)) {  // 20261031 ZJH 包里有掩模
        strMaskRel = QStringLiteral("%1/%2/%3.mask.hobj").arg(strAssetPrefix, strStation, strNode);  // 20261031 ZJH 掩模的相对路径，按目的地节点命名
        // 20261031 ZJH 拷进资产目录
        if (!copyOver(strDir + QLatin1Char('/') + kMaskName,
                      foundation::Paths::recipes() + QLatin1Char('/') + strMaskRel, pErr)) return false;
    }
    if (QFile::exists(strDir + QLatin1Char('/') + kClutterName)) {  // 20261031 ZJH 包里有负区域
        strClutterRel = QStringLiteral("%1/%2/%3.clutter.hobj").arg(strAssetPrefix, strStation, strNode);  // 20261031 ZJH 负区域的相对路径，按目的地节点命名
        // 20261031 ZJH 拷进资产目录
        if (!copyOver(strDir + QLatin1Char('/') + kClutterName,
                      foundation::Paths::recipes() + QLatin1Char('/') + strClutterRel, pErr)) return false;
    }

    // ---- 参数：一条一条经 setParam 落，让校验与钳位照常生效 ----
    // 20260919 ZJH 不直接写 node.params：那会绕过 Solution::setParam 里的校验/钳位/热更新/审计，
    // 一份手改坏的包就能把方案改成算子拒绝加载的样子（设计 §6.2「提交只有一条路」）
    const QJsonObject oParams = oRoot.value(QStringLiteral("params")).toObject();  // 20261031 ZJH 包里的参数
    const QStringList lstGroups = templateParamGroups();  // 20261031 ZJH 跟着模板走的参数组
    QStringList lstFailed;  // 20261031 ZJH 被拒的参数（键名加原因）
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {         // 20261031 ZJH 逐条看目的地算子的参数规格
        if (!lstGroups.contains(sp.strGroup)) continue;   // 20261031 ZJH 不在模板参数组里的不动
        if (!oParams.contains(sp.strKey)) continue;       // 20261031 ZJH 包里没带这个键的不动
        QString strOne;  // 20261031 ZJH 这一条被拒的原因
        QStringList lstFixes;  // 20261031 ZJH 被钳位修正的说明（这里不用）
        // 20261031 ZJH 经方案的 setParam 写入，走校验、钳位、热更新与审计
        if (!solution.setParam(strStation, strNode, sp.strKey, oParams.value(sp.strKey).toVariant(),
                               registry, &strOne, &lstFixes)) {
            lstFailed << QCoreApplication::translate("quartz::ui::TemplateBundle", "%1（%2）").arg(sp.strKey, strOne);  // 20261031 ZJH 记下被拒的键与原因
        }
    }
    // 路径三件最后落：它们指向刚拷过去的那几份
    QString strOne;  // 20261031 ZJH 被拒的原因
    QStringList lstFixes;  // 20261031 ZJH 被钳位修正的说明（这里不用）
    if (!solution.setParam(strStation, strNode, QStringLiteral("refImage"), strRefRel, registry, &strOne, &lstFixes)) {  // 20261031 ZJH 参考图指向刚拷过去的那份
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "参考图指不过去：%1").arg(strOne);           // 20261031 ZJH 写明参考图为什么指不过去
        return false;      // 20261031 ZJH 参考图落不下：装载失败
    }
    solution.setParam(strStation, strNode, QStringLiteral("maskFile"), strMaskRel, registry, &strOne, &lstFixes);        // 20261031 ZJH 掩模指向刚拷的那份，包里没有时清空
    solution.setParam(strStation, strNode, QStringLiteral("clutterFile"), strClutterRel, registry, &strOne, &lstFixes);  // 20261031 ZJH 负区域指向刚拷的那份，包里没有时清空
    // 20260919 ZJH modelFile 清空：它是训练产物的落脚点，指着**来源节点**那一份没有意义。
    // 清空之后算子按 refImage 算 stem（与 TemplateArtifacts 的 stem 规则一致），重训会写到本节点名下
    solution.setParam(strStation, strNode, QStringLiteral("modelFile"), QString(), registry, &strOne, &lstFixes);

    if (!lstFailed.isEmpty()) {  // 20261031 ZJH 有参数被拒
        // 20260919 ZJH 部分参数被拒**不算失败**：资产与其余参数都已经落好，模板是能用的。
        // 但必须把被拒的那几条点名报出来——静默吞掉会让用户以为整份都装上了
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "已装载，但这几个参数被拒：%1").arg(lstFailed.join(QCoreApplication::translate("quartz::ui::TemplateBundle", "；")));
    }
    return true;  // 20261031 ZJH 装载成功（被拒的参数已写进 pErr）
}

// 20261111 ZJH S3 修：把一个模板包读成内存里的内容（见头文件）
bool readTemplateBundle(const vision::ToolRegistry& registry, const QString& strToolType, const QString& strDir, BundleContent* pOut, QString* pErr) {
    QFile fJson(strDir + QLatin1Char('/') + kJsonName);   // 20261111 ZJH 包里的 template.json
    if (!fJson.open(QIODevice::ReadOnly)) {   // 20261111 ZJH 打不开：不像模板包
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这个目录里没有 %1，不像是一个模板包").arg(QString(kJsonName));
        return false;
    }
    const QJsonObject oRoot = QJsonDocument::fromJson(fJson.readAll()).object();   // 20261111 ZJH 读完并解析
    fJson.close();
    const int nVer = oRoot.value(QStringLiteral("version")).toInt();   // 20261111 ZJH 包的版本号
    if (nVer != kBundleVersion) {   // 20261111 ZJH 版本不认识：当场拒绝
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包版本是 %1，本软件认的是 %2").arg(nVer).arg(kBundleVersion);
        return false;
    }
    const QString strType = oRoot.value(QStringLiteral("toolType")).toString();   // 20261111 ZJH 包记的算子类型
    if (strType != strToolType) {   // 20261111 ZJH 与目的地算子类型不同：建模参数根本不是一回事，当场拒绝
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "这份模板是给「%1」用的，当前节点是「%2」").arg(strType, strToolType);
        return false;
    }
    const QString strRefPath = strDir + QLatin1Char('/') + kRefName;   // 20261111 ZJH 包里参考图
    if (!QFile::exists(strRefPath)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包里没有参考图（%1）").arg(QString(kRefName));
        return false;
    }
    BundleContent content;   // 20261111 ZJH 读出的内容（全读成了才交出去）
    content.strToolType = strType;
    try {   // 20261111 ZJH 读图 / 读区域的 HALCON 调用都可能抛异常
        content.hoRef.ReadImage(strRefPath.toStdString().c_str());   // 20261111 ZJH 参考图读成内存图
        if (QFile::exists(strDir + QLatin1Char('/') + kMaskName)) {   // 20261111 ZJH 有掩模
            content.hoMask.ReadRegion((strDir + QLatin1Char('/') + kMaskName).toStdString().c_str());
            content.bHasMask = true;
        }
        if (QFile::exists(strDir + QLatin1Char('/') + kClutterName)) {   // 20261111 ZJH 有负区域
            content.hoClutter.ReadRegion((strDir + QLatin1Char('/') + kClutterName).toStdString().c_str());
            content.bHasClutter = true;
        }
    } catch (HalconCpp::HException& ex) {   // 20261111 ZJH 读坏了
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateBundle", "模板包里的文件读不出来：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text()));
        return false;
    }
    // 20261111 ZJH 参数按目的地算子的规格过滤：规格里有、在模板参数组里、不是路径 / 按钮的才收；其余（包里多的）记进 lstSkipped
    const QJsonObject oParams = oRoot.value(QStringLiteral("params")).toObject();
    QSet<QString> setCarried;   // 20261111 ZJH 这个算子认的键
    for (const abi::ParamSpec& sp : registry.paramSpecs(strToolType)) {
        if (carriedParamSpec(sp)) setCarried.insert(sp.strKey);
    }
    for (auto it = oParams.constBegin(); it != oParams.constEnd(); ++it) {   // 20261111 ZJH 逐个包里的键
        if (!setCarried.contains(it.key())) { content.lstSkipped << it.key(); continue; }   // 20261111 ZJH 不认：跳过并记下
        if (it.key() == QLatin1String("modelRoi")) content.roiModel = it.value().toVariant().toMap();   // 20261111 ZJH 模型框单放
        else content.mapParams.insert(it.key(), it.value().toVariant());                                   // 20261111 ZJH 其余建模参数
    }
    content.lstSkipped.sort();   // 20261111 ZJH 顺序固定（提示稳定）
    if (pOut) *pOut = content;   // 20261111 ZJH 全读成了才交出去
    return true;
}

// 20261111 ZJH S3 修：多模板里第 nTemplate 份能不能存包
bool canExportTemplateItem(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                           int nTemplate, QString* pWhyNot, const QString& strRecipesDir) {
    (void)registry;   // 20261111 ZJH 规格这里用不上（模板项的字段是固定的），留着与单份那个签名对齐
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);   // 20261111 ZJH 节点
    if (!pNode) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "节点不在方案里");
        return false;
    }
    QString strParse;   // 20261111 ZJH 清单解析错误
    const QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString(), &strParse);
    if (!strParse.isEmpty() || nTemplate < 0 || nTemplate >= vec.size()) {   // 20261111 ZJH 清单坏了 / 份号越界
        if (pWhyNot) *pWhyNot = strParse.isEmpty() ? QCoreApplication::translate("quartz::ui::TemplateBundle", "节点没有这一份模板") : strParse;
        return false;
    }
    const QString strRef = resolveUnder(strRecipesDir, vec.at(nTemplate).strRefImage);   // 20261111 ZJH 这一份的参考图
    if (strRef.isEmpty()) {   // 20261111 ZJH 这一份还没建过模（新增的空模板）
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "还没建过模，没有可存的模板");
        return false;
    }
    if (!QFile::exists(strRef)) {   // 20261111 ZJH 路径填着而文件不在
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::TemplateBundle", "参考图文件不在：%1（换了机器、assets 没拷过来？重新框一次并训练即可重建）").arg(strRef);
        return false;
    }
    return true;
}

// 20261111 ZJH S3 修：把多模板里第 nTemplate 份存成包（见头文件）
bool exportTemplateItem(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode,
                        int nTemplate, const QString& strDir, QString* pErr, const QString& strRecipesDir) {
    QString strWhyNot;   // 20261111 ZJH 不能存的原因
    if (!canExportTemplateItem(solution, registry, strStation, strNode, nTemplate, &strWhyNot, strRecipesDir)) {
        if (pErr) *pErr = strWhyNot;
        return false;
    }
    const vision::FlowNode* pNode = nodeOf(solution, strStation, strNode);   // 20261111 ZJH 节点（上面查过一定在）
    const QVector<TemplateItem> vec = parseTemplates(pNode->params.value(keyTemplates()).toString());
    const TemplateItem& item = vec.at(nTemplate);   // 20261111 ZJH 这一份
    // 20261111 ZJH 参数：节点级的模板参数组（建模 / 负区域 / 原点偏移……取节点有效值），模型框换成这一份的；原点偏移按这一份的原点现算
    QJsonObject oParams;
    for (const abi::ParamSpec& sp : registry.paramSpecs(pNode->strType)) {
        if (!carriedParamSpec(sp)) continue;
        const QVariant var = pNode->params.contains(sp.strKey) ? pNode->params.value(sp.strKey) : sp.varDefault;
        oParams.insert(sp.strKey, QJsonValue::fromVariant(var));
    }
    oParams.insert(QStringLiteral("modelRoi"), QJsonValue::fromVariant(item.roiModel));   // 20261111 ZJH 这一份的模型框
    const QString strMaskAbs = resolveUnder(strRecipesDir, item.strMaskFile);   // 20261111 ZJH 这一份的掩模
    double dOffRow = 0.0, dOffCol = 0.0;   // 20261111 ZJH 原点偏移（没设原点 = 0 = 训练域重心）
    if (item.bHasOrigin) {   // 20261111 ZJH 这一份设过原点：参考图坐标 → 相对训练域重心的偏移（单份包里 originRow / originCol 的口径）
        HalconCpp::HRegion hoMask;   // 20261111 ZJH 掩模（有才读）
        bool bMask = false;
        try {
            if (!strMaskAbs.isEmpty() && QFile::exists(strMaskAbs)) { hoMask.ReadRegion(strMaskAbs.toStdString().c_str()); bMask = true; }
        } catch (HalconCpp::HException&) { bMask = false; }
        if (!originOffset(item.roiModel, bMask ? &hoMask : nullptr, item.dOriginRow, item.dOriginCol, &dOffRow, &dOffCol)) { dOffRow = dOffCol = 0.0; }
    }
    oParams.insert(QStringLiteral("originRow"), dOffRow);
    oParams.insert(QStringLiteral("originCol"), dOffCol);
    const QString strClutterAbs = resolveUnder(strRecipesDir, item.strClutterFile);   // 20261111 ZJH 这一份的负区域
    return writeBundleDir(strDir, pNode->strType, strStation, strNode, oParams, resolveUnder(strRecipesDir, item.strRefImage), strMaskAbs, strClutterAbs, pErr);
}

}   // namespace quartz::ui
