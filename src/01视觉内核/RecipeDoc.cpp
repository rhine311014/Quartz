#include "RecipeDoc.h"

#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本比本程序新就拒绝；覆盖之前先看一眼
#include "Paths.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {
// 20260922 ZJH 已知键。与 Solution::fromJson 的 kKnown 同一套做法：认识的逐个取出，
// 其余一律塞进 extra 原样往返——将来别人（或别的线）往配方里加字段时不会被我们悄悄吃掉
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("flow"),
                            QStringLiteral("recipeNo"), QStringLiteral("assetDir"), QStringLiteral("params")};
}   // namespace

QString RecipeDoc::flowFileName(const QString& strFlowName) {
    return strFlowName + QStringLiteral(".flow.json");
}

QString RecipeDoc::paramKey(const QString& strStation, const QString& strNode) {
    // 20260922 ZJH 只此一处拼键。工位名与节点名都可能含中文与空格，但**不会含 "/"**
    // （Solution::fromJson 拒绝重名工位，Flow 的节点名同理由界面把关），所以斜杠可以当分隔符
    return strStation + QLatin1Char('/') + strNode;
}

bool RecipeDoc::fromJson(const QJsonObject& o, QString* pErr) {
    // 20260927 ZJH ②-V1：更新版本的程序存的配方不打开（见 FileFormat.h）
    if (formatTooNew(o, QCoreApplication::translate("RecipeDoc", "配方文件"), pErr)) return false;
    nVersion = o.value(QStringLiteral("version")).toInt(1);
    strName = o.value(QStringLiteral("name")).toString();
    strFlow = o.value(QStringLiteral("flow")).toString();
    // 20260922 ZJH 引用的流程名是**必填**：没有它这份配方不知道该挂到哪条流程上，
    // 与其装载出一个空壳让人在现场纳闷，不如在这里就说清楚
    if (strFlow.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方没有写 flow（它引用的流程名）");
        return false;
    }
    nRecipeNo = o.value(QStringLiteral("recipeNo")).toInt(0);   // 0 = 没固化，交给目录扫描自动补
    strAssetDir = o.value(QStringLiteral("assetDir")).toString();
    mapParams.clear();
    const QJsonObject oParams = o.value(QStringLiteral("params")).toObject();
    for (auto it = oParams.constBegin(); it != oParams.constEnd(); ++it) {
        // 20260922 ZJH 键就是 "<工位>/<节点>"；值是那个节点的整份参数集。
        // 不在这里校验"这个工位/节点存不存在"——那要等合成时对着具体流程才知道
        mapParams.insert(it.key(), abi::ParamSet::fromJson(it.value().toObject()));
    }
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());
    }
    return true;
}

QJsonObject RecipeDoc::toJson() const {
    QJsonObject o = extra;   // 先铺未知键，再用已知键覆盖——顺序与 Solution::toJson 一致
    o.insert(QStringLiteral("version"), kRecipeFormatVersion);   // 20260927 ZJH ②-V1：写出的就是本程序的格式（20261011 ZJH Q2d：配方格式没变过，写 1）
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("flow"), strFlow);
    // 20260922 ZJH recipeNo 只在**固化过**（非 0）时写出。没固化的不写，免得每份配方文件里
    // 都凭空多一行 "recipeNo": 0——那既没有含义，又会让人以为 0 是个真的型号
    if (nRecipeNo > 0) o.insert(QStringLiteral("recipeNo"), nRecipeNo);
    if (!strAssetDir.isEmpty()) o.insert(QStringLiteral("assetDir"), strAssetDir);   // 空 = 用共享资产，不写
    QJsonObject oParams;
    // 20260922 ZJH 按键排序遍历。**说清楚一件事：字节可复现不是靠这行 sort 保证的**——
    // QJsonObject 自己就按键有序存放，插入顺序再乱写出来也是升序。这行只是把意图写在明面上
    // （"配方文件的字节要能复现"是 P4 拿哈希比主从两台机是不是同一份配方的前提），
    // 顺便让调试时单步遍历的顺序与文件里看到的一致。
    // 试着为它写过用例，两版都是恒真式（键序由 QJsonObject 决定，删掉 sort 照样绿），
    // 与其留一条永远不会红的用例，不如把这句话写在这里
    QStringList lstKeys = mapParams.keys();
    lstKeys.sort();
    for (const QString& strKey : lstKeys) oParams.insert(strKey, mapParams.value(strKey).toJson());
    o.insert(QStringLiteral("params"), oParams);
    return o;
}

bool RecipeDoc::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "打不开配方文件：%1（%2）").arg(strPath, f.errorString());
        return false;
    }
    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方文件格式错：%1（偏移 %2）").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;
    }
    if (!doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方文件的顶层不是对象：%1").arg(strPath);
        return false;
    }
    // 20260922 ZJH 名字没写就用文件名兜底（去掉 .recipe.json 后缀）——现场手工拷一份文件
    // 改个名当新配方是很自然的操作，不该因为忘了改里面的 name 就在下拉里显示成空白
    if (!fromJson(doc.object(), pErr)) return false;
    if (strName.isEmpty()) {
        const QString strBase = QFileInfo(strPath).fileName();
        strName = strBase.endsWith(QStringLiteral(".recipe.json"))
                      ? strBase.left(strBase.size() - static_cast<int>(qstrlen(".recipe.json")))
                      : QFileInfo(strPath).completeBaseName();
    }
    return true;
}

bool RecipeDoc::save(const QString& strPath, QString* pErr) const {
    // 20260922 ZJH 用 QSaveFile 而不是 QFile：配方是产线数据，写一半断电/断网盘会留下一个
    // 解析不了的半截文件，那时下拉里这一项直接消失、现场以为配方丢了。
    // QSaveFile 是写临时文件再原子改名，要么旧的完整、要么新的完整
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：同 Solution::save
    QSaveFile f(strPath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "写不了配方文件：%1（%2）").arg(strPath, f.errorString());
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方保存失败：%1（%2）").arg(strPath, f.errorString());
        return false;
    }
    return true;
}

QString flowNameOf(const Solution& sol) {
    const QString strFromExtra = sol.extra.value(QStringLiteral("flow")).toString();
    return strFromExtra.isEmpty() ? sol.strName : strFromExtra;   // 见头文件：合成产物的身份在 extra 里
}

bool composeSolution(const Solution& flowDoc, const RecipeDoc& recipe, const ToolRegistry& registry,
                     Solution* pOut, QString* pErr, QStringList* pWarn) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "composeSolution: 输出指针为空"); return false; }

    // 20260922 ZJH ① 先确认这份配方引用的确实是这份流程。名字对不上就是调用方拿错了文件，
    // 这时候绝不能"凑合装上"——参数会落到同名但语义完全不同的节点上，比装载失败危险得多。
    // 流程名取 Solution::strName（流程文档就是一份 Solution，它的 name 就是流程名）
    const QString strFlowName = flowNameOf(flowDoc);   // 合成产物也能当底稿，见 flowNameOf
    if (!recipe.strFlow.isEmpty() && !strFlowName.isEmpty() && recipe.strFlow != strFlowName) {
        if (pErr) {
            *pErr = QCoreApplication::translate("RecipeDoc", "配方「%1」引用的流程是「%2」，但给进来的流程是「%3」")
                        .arg(recipe.strName, recipe.strFlow, strFlowName);
        }
        return false;
    }

    // 20260922 ZJH ② 以流程为底稿整份拷过来：工位、相机、comm、link、资产段全都跟流程走，
    // 配方只管参数。之后逐节点覆盖参数
    Solution out = flowDoc;
    // 20260922 ZJH 先把**流程身份**钉进 extra，再把 name 换成配方名。顺序不能反：
    // 换完名字就取不到流程名了。这一条是被用例逼出来的（见 flowNameOf 的注释）
    out.extra.insert(QStringLiteral("flow"), strFlowName);
    // 20260922 ZJH 配方的资产目录也跟着进 extra（P2 资产分层）：节点设置与模板包据此决定
    // 训练出来的模板写到哪儿去，见 assetPrefixOf。
    // **没声明时要把旧值删掉**而不是留着——同一个 Solution 对象会被反复合成（换配方就是再合成一次），
    // 从"有自己资产目录的配方"切到"没有的"时，残留的前缀会让训练写进上一份配方的目录里
    if (recipe.strAssetDir.isEmpty()) out.extra.remove(QStringLiteral("assetDir"));
    else out.extra.insert(QStringLiteral("assetDir"), recipe.strAssetDir);
    out.strName = recipe.strName.isEmpty() ? strFlowName : recipe.strName;   // 界面上显示的是配方名

    // 20260922 ZJH 记下配方里哪些键被用掉了，剩下的就是"流程里已经没有这个节点"的那些
    QStringList lstUsed;
    for (StationDef& station : out.stations) {
        for (FlowNode& node : station.flow.nodes) {
            const QString strKey = RecipeDoc::paramKey(station.strName, node.strName);
            const auto it = recipe.mapParams.constFind(strKey);
            if (it != recipe.mapParams.constEnd()) {
                // 配方给了这个节点：**整份覆盖**（配方存的是全量，不是增量）
                node.params = it.value();
                lstUsed << strKey;
                // 20260922 ZJH 装载过的节点要把 recipeUnset 标记清掉——同一份 Solution 对象
                // 可能被反复合成（换配方），上一次留下的"尚未设定"不清会一直挂着
                node.extra.remove(QStringLiteral("recipeUnset"));
            } else {
                // 20260922 ZJH 配方里没有这个节点 —— 多半是流程后来加的。**不是失败**：
                // 流程加节点是正常演进，不该让所有旧配方当场作废。按规格缺省补齐，
                // 并标 recipeUnset 让界面提示「本配方尚未设定这个节点」，由人去补
                const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(node.strType);
                abi::ParamSet defaults;
                for (const abi::ParamSpec& spec : vecSpecs) defaults.set(spec.strKey, spec.varDefault);
                node.params = defaults;
                node.extra.insert(QStringLiteral("recipeUnset"), true);
                if (pWarn) {
                    *pWarn << QStringLiteral("配方「%1」没有节点「%2/%3」的参数，已按缺省填入，请确认")
                                  .arg(recipe.strName, station.strName, node.strName);
                }
            }
        }
    }

    // 20260922 ZJH ③ 配方里多出来的键 = 流程后来删掉的节点。丢弃并告知，**不是失败**：
    // 旧配方里留着已删节点的参数是无害的历史包袱，为它拒绝装载反而会让老配方切不回去，
    // 而"切回旧配方也能生产旧型号"正是用户提这件事的初衷
    if (pWarn) {
        QStringList lstOrphan = recipe.mapParams.keys();
        lstOrphan.sort();   // 排序：告警文本要可复现，不能跟着 QHash 的遍历序变
        for (const QString& strKey : lstOrphan) {
            if (!lstUsed.contains(strKey)) {
                *pWarn << QStringLiteral("配方「%1」里的「%2」在流程「%3」里已经不存在，本次忽略")
                              .arg(recipe.strName, strKey, strFlowName);
            }
        }
    }
    *pOut = std::move(out);
    return true;
}

QString assetPrefixOf(const Solution& sol) {
    const QString strDir = sol.extra.value(QStringLiteral("assetDir")).toString();
    // 20260922 ZJH 空 = 老的整份方案，或配方没声明自己的资产目录。退回 "assets"——
    // 这正是今天的行为，所以现场那些方案一个字都不用改
    return strDir.isEmpty() ? QStringLiteral("assets") : strDir;
}

QString flowDirOf(const QString& strRecipeDir) {
    return strRecipeDir + QStringLiteral("/flows");   // 见头文件：与配方一起部署，一个目录拷过去
}

bool loadSolutionFile(const QString& strPath, const QString& strFlowDir, const ToolRegistry& registry,
                      Solution* pOut, QString* pErr, QStringList* pWarn) {
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "loadSolutionFile: 输出指针为空"); return false; }

    // 20260922 ZJH 先看它是不是配方。判据用**文件内容里有没有 flow 键**而不是文件名后缀：
    // 现场重命名文件是常事，而"里面写着它挂在哪条流程上"是这份文件的本质属性，改名改不掉。
    // 读不开 / 不是 JSON 这类错交给下面的 Solution::load 统一报（免得同一个错报两遍、措辞还不一样）
    QFile probe(strPath);
    bool bIsRecipe = false;
    if (probe.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(probe.readAll());
        bIsRecipe = doc.isObject() && !doc.object().value(QStringLiteral("flow")).toString().isEmpty();
    }
    if (!bIsRecipe) return pOut->load(strPath, pErr);   // 老的整份方案，原路不动

    RecipeDoc recipe;
    if (!recipe.load(strPath, pErr)) return false;

    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(recipe.strFlow);
    Solution flow;
    QString strFlowErr;
    if (!flow.load(strFlowPath, &strFlowErr)) {
        // 20260922 ZJH 这条错要说得非常具体：现场最容易撞上的就是"配方拷过来了、流程没拷"。
        // 只说"装载失败"的话，人会去翻配方文件，而问题根本不在那儿
        if (pErr) {
            *pErr = QCoreApplication::translate("RecipeDoc", "配方「%1」要的流程「%2」读不了：%3（找的是 %4）")
                        .arg(recipe.strName, recipe.strFlow, strFlowErr, strFlowPath);
        }
        return false;
    }
    return composeSolution(flow, recipe, registry, pOut, pErr, pWarn);
}

namespace {   // 20261015 ZJH 本文件内部用
// 20261015 ZJH Q13b 评审 A-C2：「开机退回的临时空方案」标记的键（放在 Solution::extra 里：回滚的 toJson / fromJson 往返也带着）
const QString& bootFallbackKey() { static const QString s_strKey = QStringLiteral("bootFallback"); return s_strKey; }
}   // namespace

void markBootFallback(Solution& sol) { sol.extra.insert(bootFallbackKey(), true); }   // 20261015 ZJH 打标记（组合根退回空方案时调）

bool isBootFallback(const Solution& sol) { return sol.extra.value(bootFallbackKey()).toBool(); }   // 20261015 ZJH 有标记 = 临时空方案

QJsonObject peekSolutionLink(const QString& strPath, const QString& strFlowDir) {   // 20261015 ZJH 见头文件
    // 20261015 ZJH 读一份 JSON 文件的顶层对象（读不开 / 坏了 = 空对象）
    const auto readObject = [](const QString& strFile) {
        QFile f(strFile);                                        // 20261015 ZJH 文件
        if (!f.open(QIODevice::ReadOnly)) return QJsonObject();  // 20261015 ZJH 读不开
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());   // 20261015 ZJH 解析（坏了 = 空文档）
        return doc.isObject() ? doc.object() : QJsonObject();    // 20261015 ZJH 只认对象
    };
    const QJsonObject o = readObject(strPath);                   // 20261015 ZJH 方案 / 配方本身
    const QString strFlow = o.value(QStringLiteral("flow")).toString();   // 20261015 ZJH 配方引用的流程名（整份方案没有）
    if (strFlow.isEmpty()) return o.value(QStringLiteral("link")).toObject();   // 20261015 ZJH 整份方案：顶层 link
    // 20261015 ZJH 配方只装参数：link 在它引用的流程文件里
    return readObject(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(strFlow)).value(QStringLiteral("link")).toObject();
}

bool saveSolutionFile(Solution& sol, const QString& strPath, const QString& strFlowDir, QString* pErr) {
    // 20261015 ZJH Q13b 评审 A-C2 / B-I2：开机配方装不上时退回的临时空方案一律不存——存盘目标会落到 recipes/default.json，
    // 那里很可能是一份好配方（或正是那份没装上的）：编辑器「保存」、配方保护、关窗脏则存都走这里，一处拦住
    if (isBootFallback(sol)) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "当前是开机配方没装上时退回的临时空方案，不存盘（存下去会盖掉 %1）：先换到一份配方再改").arg(QFileInfo(strPath).fileName());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    // 20260922 ZJH 判「这是不是一份配方」用两条，任一条成立即是：
    //   ① 当前方案是**合成产物**（extra 里有 flow）——这是运行期最可靠的依据
    //   ② 目标路径以 .recipe.json 结尾——挡住"方案是老的、但用户另存到了一个配方文件名上"
    // 只要有一条成立就绝不能走 Solution::save，见头文件
    const bool bComposed = !sol.extra.value(QStringLiteral("flow")).toString().isEmpty();
    const bool bRecipeName = strPath.endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive);
    // 20260927 ZJH ②-V1：要覆盖的文件是更新版本的程序存的（本程序打开之后它被新版本改写过，或者本来就是另存到它头上）——
    // 拒绝，不拿本程序的格式把新版本的内容盖掉。**写任何东西之前**先查全部目标，免得流程写了一半、配方被拒
    // 20260927 ZJH ② 复查 C15：判断与文案收进 refuseOverwriteNewer（Solution::save / RecipeDoc::save 也用它）；这里仍先查全部目标
    const auto fnRefuseNewer = [pErr](const QString& strTarget) { return refuseOverwriteNewer(strTarget, pErr); };
    if (!bComposed && !bRecipeName) {
        if (fnRefuseNewer(strPath)) return false;
        return sol.save(strPath, pErr);   // 老的整份方案，原路不动
    }

    const QString strFlowName = flowNameOf(sol);
    if (strFlowName.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "这份方案说不出自己属于哪条流程，不能按配方存盘（%1）").arg(strPath);
        return false;
    }
    if (fnRefuseNewer(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(strFlowName)) || fnRefuseNewer(strPath)) return false;

    // 20260922 ZJH ① 拓扑写回流程文件。**流程改了就该所有配方一起跟着改**——这正是配方层的本意
    //（用户原话：「流程动的也很少，但配方对应不同尺寸的产品会变化」）。
    // 写出去之前把配方独有的两个键摘掉：流程自己不属于任何流程，也没有型号
    QString strDirErr;
    if (!foundation::Paths::ensureDir(strFlowDir, &strDirErr)) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "建不了流程目录 %1：%2").arg(strFlowDir, strDirErr);
        return false;
    }
    Solution flow = sol;
    flow.strName = strFlowName;
    flow.extra.remove(QStringLiteral("flow"));
    flow.extra.remove(QStringLiteral("assetDir"));
    flow.extra.remove(QStringLiteral("recipeNo"));
    QString strFlowErr;
    if (!flow.save(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(strFlowName), &strFlowErr)) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "流程存不下来：%1").arg(strFlowErr);
        return false;
    }

    // 20260922 ZJH ② 参数写回配方文件。**先把原文件读进来**，好保住 recipeNo、assetDir
    // 与别的线可能加过的未知键——直接用 extractRecipe 的产物覆盖会把这些一起抹掉，
    // 而 recipeNo 没了就等于这份配方的型号号被删了，PLC 那边当场对不上
    RecipeDoc doc = extractRecipe(sol, strFlowName, sol.strName);
    RecipeDoc existing;
    QString strIgnore;
    if (existing.load(strPath, &strIgnore)) {
        doc.nRecipeNo = existing.nRecipeNo;
        doc.strAssetDir = existing.strAssetDir;
        doc.extra = existing.extra;
        if (!existing.strName.isEmpty()) doc.strName = existing.strName;   // 改名走 renameRecipe，存盘不动它
    } else {
        // 原文件读不出来（第一次写、或被手工改坏）：资产目录仍要从当前方案继承，
        // 否则下次装载会退回共享的 assets/，把别的配方的模板当成自己的
        doc.strAssetDir = sol.extra.value(QStringLiteral("assetDir")).toString();
    }
    // 20260925 ZJH P1 复查 R2：**存成功要清脏**，与 Solution::save 成功后清脏对称。
    // 原先配方分支只调 doc.save（上面 flow.save 作用在副本上），sol 的脏标记从不清——
    // 换型确认窗于是谎称「有未存的改动，会先保存」，换型前还要再完整存一遍；
    // 那次本不必要的写一旦失败（磁盘满、文件被独占），换型就被拒，而实际上没有任何改动会丢
    if (!doc.save(strPath, pErr)) return false;
    sol.clearDirty();
    return true;
}

RecipeDoc extractRecipe(const Solution& solution, const QString& strFlowName, const QString& strRecipeName) {
    RecipeDoc doc;
    doc.strName = strRecipeName;
    doc.strFlow = strFlowName;
    // 20260922 ZJH 抽全量：每个工位每个节点的整份参数集都收进去。
    // 不做"跟缺省一样的就省略"这种优化——那就退化成增量了，见头文件决定②
    for (const StationDef& station : solution.stations) {
        for (const FlowNode& node : station.flow.nodes) {
            // 20260925 ZJH A3c（阿丘对照时挖出）：**仍带「本配方尚未设定」标记的节点不写回**。
            // 原先照写不误：它的参数是换型合成时补的规格缺省，第一次存盘就被当成"这份配方的设定"写进文件，
            // 标记随之永久消失——之后谁也看不出这个节点在这份配方里其实从没人调过。
            // 不写回，下次装载它仍会被补缺省并重新打上标记；用户改过它的任何一个参数，标记才撤（Solution::setParam）
            if (node.extra.value(QStringLiteral("recipeUnset")).toBool()) continue;
            doc.mapParams.insert(RecipeDoc::paramKey(station.strName, node.strName), node.params);
        }
    }
    return doc;
}

QStringList recipeUnsetNodes(const Solution& solution) {
    QStringList lst;
    for (const StationDef& station : solution.stations) {
        for (const FlowNode& node : station.flow.nodes) {
            if (node.extra.value(QStringLiteral("recipeUnset")).toBool()) lst << QStringLiteral("%1 · %2").arg(station.strName, node.strName);
        }
    }
    return lst;
}

}   // namespace quartz::vision
