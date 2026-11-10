#include "RecipeDoc.h"

#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本比本程序新就拒绝；覆盖之前先看一眼
#include "Paths.h"
#include "AtomicFile.h"   // 20261021 ZJH HC13-P1：配方原子写与备份
#include "Logger.h"       // 20261021 ZJH HC13-P1：退回备份时记日志
#include "NodeRefs.h"     // 20261024 ZJH P2-a5：连线键（connectionKeysFor）——连线归方案
#include "FlowGroups.h"   // 20261029 ZJH 全仓审核 A2-6：拓扑比较也比群组
#include "InstanceRegions.h"   // 20261029 ZJH 全仓审核 A2-8：装载时把老算法的穴位指纹换成新算法的
#include "RetiredTools.h"     // 20261103 ZJH 装载时摘掉退役的位置修正
#include "LegacyLocate.h"     // 20261102 ZJH 第 3 刀 P1：装载时把 BV 粗定位节点换成形状匹配
#include "LegacyComm.h"       // 20261102 ZJH 第 3 刀 P3（D2）：装载时把基恩士上位链路的 BV 口径通道换成普通上位链路
#include "LegacyAlign.h"      // 20261102 ZJH 第 3 刀：装载时拿掉 BV 对位配置段（align）
#include "LocatorParams.h"    // 20261105 ZJH P6 评审 3：配方里的定位节点参数认主与节点类型对不上时换位
#include "CpkConfig.h"        // 20261109 ZJH CPK P1：规格的键（合成带进来、存盘写回配方、流程文件不带）

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>   // 20261029 ZJH 全仓审核 A2-7：flowNameProblem 认设备名（CON、NUL、COM1……）
#include <QSaveFile>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {
// 20260922 ZJH 已知键。与 Solution::fromJson 的 kKnown 同一套做法：认识的逐个取出，
// 其余一律塞进 extra 原样往返——将来别人（或别的线）往配方里加字段时不会被我们悄悄吃掉
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("flow"),
                            QStringLiteral("recipeNo"), QStringLiteral("assetDir"), QStringLiteral("params")};

// 20261024 ZJH P2-a5（设计 P2a-11）：参数集去掉连线键（ParamSet 没有删键：照抄其余的）
abi::ParamSet withoutConnections(const abi::ParamSet& ps, const QStringList& lstConnKeys) {
    abi::ParamSet out;   // 20261024 ZJH 结果
    for (const QString& strKey : ps.keys()) {   // 20261024 ZJH 逐个键
        if (!lstConnKeys.contains(strKey)) out.set(strKey, ps.value(strKey));   // 20261024 ZJH 不是连线：留下
    }
    return out;   // 20261024 ZJH 交回
}
}   // namespace

// 20261031 ZJH 流程名对应的流程文件名（不含目录）
QString RecipeDoc::flowFileName(const QString& strFlowName) {
    return strFlowName + QStringLiteral(".flow.json");  // 20261031 ZJH 流程名加固定后缀
}

// 20261031 ZJH 拼配方参数表的键：工位名与节点名用斜杠连起来
QString RecipeDoc::paramKey(const QString& strStation, const QString& strNode) {
    // 20260922 ZJH 只此一处拼键。工位名与节点名都可能含中文与空格，但**不会含 "/"**
    // （Solution::fromJson 拒绝重名工位，Flow 的节点名同理由界面把关），所以斜杠可以当分隔符
    return strStation + QLatin1Char('/') + strNode;
}

// 20261031 ZJH 从 JSON 读配方，已知键逐个取，其余进 extra
bool RecipeDoc::fromJson(const QJsonObject& o, QString* pErr) {
    // 20260927 ZJH ②-V1：更新版本的程序存的配方不打开（见 FileFormat.h）
    if (formatTooNew(o, QCoreApplication::translate("RecipeDoc", "配方文件"), pErr)) return false;
    nVersion = o.value(QStringLiteral("version")).toInt(1);  // 20261031 ZJH 读进来时的格式版本，没写按 1
    strName = o.value(QStringLiteral("name")).toString();    // 20261031 ZJH 显示名
    strFlow = o.value(QStringLiteral("flow")).toString();    // 20261031 ZJH 引用的流程名
    // 20260922 ZJH 引用的流程名是**必填**：没有它这份配方不知道该挂到哪条流程上，
    // 与其装载出一个空壳让人在现场纳闷，不如在这里就说清楚
    if (strFlow.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方没有写 flow（它引用的流程名）");  // 20261031 ZJH 说清缺的是哪个键
        return false;  // 20261031 ZJH 没有流程名的配方不收
    }
    nRecipeNo = o.value(QStringLiteral("recipeNo")).toInt(0);   // 0 = 没固化，交给目录扫描自动补
    strAssetDir = o.value(QStringLiteral("assetDir")).toString();  // 20261031 ZJH 资产目录，空串表示用流程的共享资产
    mapParams.clear();  // 20261031 ZJH 先清空，避免对象复用时残留上一份的参数
    const QJsonObject oParams = o.value(QStringLiteral("params")).toObject();  // 20261031 ZJH 参数段：键是工位与节点，值是整份参数集
    for (auto it = oParams.constBegin(); it != oParams.constEnd(); ++it) {     // 20261031 ZJH 逐个节点的参数集
        // 20260922 ZJH 键就是 "<工位>/<节点>"；值是那个节点的整份参数集。
        // 不在这里校验"这个工位/节点存不存在"——那要等合成时对着具体流程才知道
        mapParams.insert(it.key(), abi::ParamSet::fromJson(it.value().toObject()));
    }
    extra = QJsonObject();  // 20261031 ZJH 未知键表先清空
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {  // 20261031 ZJH 遍历全部顶层键
        if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());  // 20261031 ZJH 不认识的键原样存进 extra
    }
    return true;  // 20261031 ZJH 读成
}

// 20261031 ZJH 写成 JSON：未知键垫底，已知键覆盖，参数按键排序写
QJsonObject RecipeDoc::toJson() const {
    QJsonObject o = extra;   // 先铺未知键，再用已知键覆盖——顺序与 Solution::toJson 一致
    // 20260927 ZJH ②-V1：写出的就是本程序的格式（20261024 ZJH P2-a5：不带连线，写 3）。
    // 20261024 ZJH 评审第二轮重要 3：**读进来的老配方原样写回时保留它的版本**——删工位清孤儿键、推参数这类「读-改-存」不动连线，
    // 盖成 3 的话它带着老连线却被当成新格式，合成不再沿用（流程那份靠不住时连线就丢了）。新建 / 抽出来的配方是本程序的格式
    o.insert(QStringLiteral("version"), qBound(1, nVersion, kRecipeFormatVersion));
    o.insert(QStringLiteral("name"), strName);  // 20261031 ZJH 显示名
    o.insert(QStringLiteral("flow"), strFlow);  // 20261031 ZJH 引用的流程名
    // 20260922 ZJH recipeNo 只在**固化过**（非 0）时写出。没固化的不写，免得每份配方文件里
    // 都凭空多一行 "recipeNo": 0——那既没有含义，又会让人以为 0 是个真的型号
    if (nRecipeNo > 0) o.insert(QStringLiteral("recipeNo"), nRecipeNo);
    if (!strAssetDir.isEmpty()) o.insert(QStringLiteral("assetDir"), strAssetDir);   // 空 = 用共享资产，不写
    QJsonObject oParams;  // 20261031 ZJH 参数段
    // 20260922 ZJH 按键排序遍历。**说清楚一件事：字节可复现不是靠这行 sort 保证的**——
    // QJsonObject 自己就按键有序存放，插入顺序再乱写出来也是升序。这行只是把意图写在明面上
    // （"配方文件的字节要能复现"是 P4 拿哈希比主从两台机是不是同一份配方的前提），
    // 顺便让调试时单步遍历的顺序与文件里看到的一致。
    // 试着为它写过用例，两版都是恒真式（键序由 QJsonObject 决定，删掉 sort 照样绿），
    // 与其留一条永远不会红的用例，不如把这句话写在这里
    QStringList lstKeys = mapParams.keys();
    lstKeys.sort();  // 20261031 ZJH 键排好序（意图见上方说明）
    for (const QString& strKey : lstKeys) oParams.insert(strKey, mapParams.value(strKey).toJson());  // 20261031 ZJH 每个节点的参数集各写成一个子对象
    o.insert(QStringLiteral("params"), oParams);  // 20261031 ZJH 参数段挂到顶层
    return o;        // 20261031 ZJH 交回整份 JSON
}

// 20261031 ZJH 从文件读配方，名字空时按文件名兜底
bool RecipeDoc::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);  // 20261031 ZJH 配方文件
    if (!f.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 带上系统给的原因
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "打不开配方文件：%1（%2）").arg(strPath, f.errorString());
        return false;                    // 20261031 ZJH 读不开
    }
    QJsonParseError parseErr{};          // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);  // 20261031 ZJH 整份读进来解析
    if (parseErr.error != QJsonParseError::NoError) {  // 20261031 ZJH JSON 坏了
        // 20261031 ZJH 带上错误说明与偏移
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方文件格式错：%1（偏移 %2）").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;  // 20261031 ZJH 格式错
    }
    if (!doc.isObject()) {  // 20261031 ZJH 顶层不是对象
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "配方文件的顶层不是对象：%1").arg(strPath);  // 20261031 ZJH 说明结构不对
        return false;       // 20261031 ZJH 结构错
    }
    // 20260922 ZJH 名字没写就用文件名兜底（去掉 .recipe.json 后缀）——现场手工拷一份文件
    // 改个名当新配方是很自然的操作，不该因为忘了改里面的 name 就在下拉里显示成空白
    if (!fromJson(doc.object(), pErr)) return false;
    if (strName.isEmpty()) {  // 20261031 ZJH 文件里没写名字
        const QString strBase = QFileInfo(strPath).fileName();  // 20261031 ZJH 文件名（含扩展名）
        // 20261031 ZJH 配方文件去掉整个双段扩展名，其余去最后一个扩展名
        strName = strBase.endsWith(QStringLiteral(".recipe.json"))
                      ? strBase.left(strBase.size() - static_cast<int>(qstrlen(".recipe.json")))
                      : QFileInfo(strPath).completeBaseName();
    }
    return true;  // 20261031 ZJH 读成
}

// 20261031 ZJH 原子写配方文件，替换前留一份备份
bool RecipeDoc::save(const QString& strPath, QString* pErr) const {
    // 20260922 ZJH 用 QSaveFile 而不是 QFile：配方是产线数据，写一半断电/断网盘会留下一个
    // 解析不了的半截文件，那时下拉里这一项直接消失、现场以为配方丢了。
    // QSaveFile 是写临时文件再原子改名，要么旧的完整、要么新的完整
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：同 Solution::save
    // 20261021 ZJH HC13-P1（设计 R1-1）：改走底座的原子写，替换前把上一版留成 .bak（同 Solution::save；读坏了 loadSolutionFile 退它）。
    // 原来的 QSaveFile 没查 write 的返回值，磁盘满时可能 commit 一份半截内容；writeFileAtomic 查了
    // 20261021 ZJH 评审 A-I4：目标现在解析不了（修复性存盘）就不刷新 bak
    return foundation::writeFileAtomic(strPath, QJsonDocument(toJson()).toJson(QJsonDocument::Indented), /*bKeepBak*/true, pErr, &foundation::looksLikeJsonObject);
}

// 20261031 ZJH 工位是否是方案级（参数不进配方）
bool isSolutionScopedStation(const StationDef& station) {
    return station.extra.value(QLatin1String(kSolutionScopedKey)).toBool();   // 20261026 ZJH 附加键为真
}

// 20261031 ZJH 方案的流程身份：合成产物取 extra 里的流程名，流程文档取自己的名字
QString flowNameOf(const Solution& sol) {
    const QString strFromExtra = sol.extra.value(QStringLiteral("flow")).toString();  // 20261031 ZJH 合成时钉进 extra 的流程名
    return strFromExtra.isEmpty() ? sol.strName : strFromExtra;   // 见头文件：合成产物的身份在 extra 里
}

// 20261031 ZJH 方案是否由流程与配方合成而来
bool isRecipeLayered(const Solution& sol) {
    return !sol.extra.value(QStringLiteral("flow")).toString().isEmpty();   // 20261024 ZJH 合成产物把流程身份钉在 extra 里（见 composeSolution ②）
}

// 20261031 ZJH 合成：以流程为底稿，逐节点套用配方参数（规则见头文件）
// 20261109 ZJH 对位 Mark 工具链（评审重要 1）：节点 extra 里记的方案级参数盖到参数上（见头文件 kSolutionParamsKey）
static void applySolutionParams(FlowNode* pNode) {
    const QJsonObject o = pNode->extra.value(QLatin1String(kSolutionParamsKey)).toObject();   // 20261109 ZJH {键: 值}
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) pNode->params.set(it.key(), it.value().toVariant());   // 20261109 ZJH 逐键盖
}

bool composeSolution(const Solution& flowDoc, const RecipeDoc& recipe, const ToolRegistry& registry,
                     Solution* pOut, QString* pErr, QStringList* pWarn, QStringList* pConnConflicts) {
    // 20261031 ZJH 没有输出位置：算调用方用错
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "composeSolution: 输出指针为空"); return false; }

    // 20260922 ZJH ① 先确认这份配方引用的确实是这份流程。名字对不上就是调用方拿错了文件，
    // 这时候绝不能"凑合装上"——参数会落到同名但语义完全不同的节点上，比装载失败危险得多。
    // 流程名取 Solution::strName（流程文档就是一份 Solution，它的 name 就是流程名）
    const QString strFlowName = flowNameOf(flowDoc);   // 合成产物也能当底稿，见 flowNameOf
    if (!recipe.strFlow.isEmpty() && !strFlowName.isEmpty() && recipe.strFlow != strFlowName) {  // 20261031 ZJH 配方说的流程不是给进来的这一份
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 点名配方、它引用的流程与实际给的流程
            *pErr = QCoreApplication::translate("RecipeDoc", "配方「%1」引用的流程是「%2」，但给进来的流程是「%3」")
                        .arg(recipe.strName, recipe.strFlow, strFlowName);
        }
        return false;  // 20261031 ZJH 名字对不上，拒绝合成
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
    else out.extra.insert(QStringLiteral("assetDir"), recipe.strAssetDir);   // 20261031 ZJH 配方声明了自己的资产目录：记进 extra
    // 20261109 ZJH CPK P1（设计 §3）：规格存在配方——合成方案里放在 extra 同名键下（运行期的读写、撤销都对它）。
    // 同 assetDir：**配方没有时要删掉旧值**——同一个方案对象会被反复合成，从填过规格的配方换到没填的，残留的规格会冒充新配方的
    if (recipe.extra.contains(QLatin1String(kCpkSpecsKey))) out.extra.insert(QLatin1String(kCpkSpecsKey), recipe.extra.value(QLatin1String(kCpkSpecsKey)));
    else out.extra.remove(QLatin1String(kCpkSpecsKey));   // 20261109 ZJH 配方没填：不带（流程文件里的老残留也去掉）
    out.strName = recipe.strName.isEmpty() ? strFlowName : recipe.strName;   // 界面上显示的是配方名

    // 20260922 ZJH 记下配方里哪些键被用掉了，剩下的就是"流程里已经没有这个节点"的那些
    QStringList lstUsed;
    // 20261024 ZJH P2-a5（评审重要 1）：老程序存的配方，连线随配方存过——流程那份靠不住时沿用配方的，见头文件
    const bool bLegacyRecipe = recipe.nVersion < kConnInFlowVersion;
    QStringList lstConflict;   // 20261024 ZJH 配方里的连线与方案不同、以方案为准的（逐节点一句）
    bool bAdopted = false;     // 20261024 ZJH 沿用过老配方的连线（评审第二轮严重 1：结果要置脏，存盘才把它写进流程）
    for (StationDef& station : out.stations) {                   // 20261031 ZJH 逐个工位
        const bool bScoped = isSolutionScopedStation(station);   // 20261026 ZJH P2-f2a：方案级工位——参数取流程里的（配方不管它）
        for (FlowNode& node : station.flow.nodes) {              // 20261031 ZJH 逐个节点
            const QString strKey = RecipeDoc::paramKey(station.strName, node.strName);  // 20261031 ZJH 这个节点在配方参数表里的键
            if (bScoped) {  // 20261031 ZJH 方案级工位：参数保留流程那份
                lstUsed << strKey;                          // 20261026 ZJH 老配方里存过这个节点：静默不用（不报「流程里已经不存在」）
                node.extra.remove(QStringLiteral("recipeUnset"));   // 20261026 ZJH 不是配方的事：不打「尚未设定」
                continue;                                   // 20261026 ZJH 参数保留流程那份（含训练好的标定模板）
            }
            const auto it = recipe.mapParams.constFind(strKey);            // 20261031 ZJH 在配方里找这个节点的参数
            // 20261024 ZJH P2-a5（设计 P2a-11，用户 10-24 选 A）：连线归方案——一律取流程里的（流程没写 = 缺省，配方写了也不用）
            const QStringList lstConn = connectionKeysFor(node.strType);   // 20261024 ZJH 这个节点的连线键
            const abi::ParamSet psFlow = node.params;                      // 20261024 ZJH 流程里的参数（只取连线）
            // 20261024 ZJH 老程序把配方没设定的节点按缺省重置，连「尚未设定」标记一起写进了流程文件：这份连线是缺省，不是谁定的
            //（本程序写流程时摘掉这个标记，节点仍靠不住时改记 kConnResetKey，见 flowDocOf）
            const bool bFlowReset = node.extra.value(QStringLiteral("recipeUnset")).toBool() || node.extra.value(QLatin1String(kConnResetKey)).toBool();
            if (it != recipe.mapParams.constEnd()) {                     // 20261031 ZJH 配方给了这个节点
                // 配方给了这个节点：**整份覆盖**（配方存的是全量，不是增量）——20261024 ZJH 连线除外
                node.params = withoutConnections(it.value(), lstConn);   // 20261024 ZJH 值随配方
                // 20261105 ZJH P6 评审 3：定位方式（节点类型）在方案里、参数在配方里——这个配方存的是换类型之前那种的参数时，
                // 它进暂存、按现在的类型还原（下面的连线键照旧随流程补上）
                reconcileLocatorParams(&node);
                QStringList lstAdopted;   // 20261024 ZJH 沿用了老配方的连线键
                QStringList lstDiffer;    // 20261024 ZJH 与方案不同、以方案为准的「键（配方 → 方案）」
                for (const QString& strConn : lstConn) {                 // 20261031 ZJH 逐个连线键决定取哪一份
                    const bool bRecipeHas = it.value().contains(strConn);              // 20261024 ZJH 配方里写着
                    const bool bFlowTrusted = psFlow.contains(strConn) && !bFlowReset;  // 20261024 ZJH 流程这份靠得住
                    const QVariant varRecipe = it.value().value(strConn);              // 20261024 ZJH 配方里的值
                    if (bLegacyRecipe && bRecipeHas && !bFlowTrusted) {                // 20261031 ZJH 老配方且流程那份靠不住
                        // 20261024 ZJH 老配方、流程没有可靠的：沿用配方的（不丢），存盘时随流程写出、归入方案
                        node.params.set(strConn, varRecipe);
                        // 20261031 ZJH 和流程不同（或流程没写）才算真沿用，记下来报给人
                        if (!psFlow.contains(strConn) || psFlow.value(strConn) != varRecipe) lstAdopted << strConn;
                        continue;
                    }
                    if (psFlow.contains(strConn)) node.params.set(strConn, psFlow.value(strConn));   // 20261024 ZJH 连线随流程
                    if (bRecipeHas && (!psFlow.contains(strConn) || varRecipe != psFlow.value(strConn))) {  // 20261031 ZJH 配方写着且与方案不同：以方案为准，记下差异
                        // 20261024 ZJH 进报警栏给现场看：走翻译（同退备份的说明）
                        lstDiffer << QCoreApplication::translate("RecipeDoc", "%1（配方「%2」→ 方案「%3」）").arg(strConn, varRecipe.toString(), psFlow.value(strConn).toString());
                    }
                }
                if (pWarn && !lstAdopted.isEmpty()) {  // 20261031 ZJH 沿用过老配方的连线：告诉调用方
                    // 20261031 ZJH 点名配方、工位、节点与沿用的连线键
                    *pWarn << QStringLiteral("配方「%1」的「%2/%3」：方案里没有可靠的连线（旧版程序存的流程把它重置成了缺省、或没写），已沿用这份配方里的 %4（存盘后归入方案）")
                                  .arg(recipe.strName, station.strName, node.strName, lstAdopted.join(QStringLiteral("、")));
                }
                // 20261024 ZJH 评审第二轮重要 2：老配方设定过它——连线就是老程序真跑的那一份（沿用的 + 配方没写的键老程序也按缺省），
                // 流程那份从此靠得住；新配方设定过它却没人接过线：仍靠不住，标记留着（写流程时带出去，老配方还能沿用）
                if (bLegacyRecipe) node.extra.remove(QLatin1String(kConnResetKey));
                else if (bFlowReset) node.extra.insert(QLatin1String(kConnResetKey), true);  // 20261031 ZJH 新配方设定过、流程那份是重置出来的：标记留着
                if (!lstAdopted.isEmpty()) bAdopted = true;  // 20261031 ZJH 有沿用就要置脏
                applySolutionParams(&node);   // 20261109 ZJH 对位 Mark 工具链：方案级参数盖上（配方里存的旧值不算）
                if (!lstDiffer.isEmpty()) {                  // 20261031 ZJH 有以方案为准的差异
                    // 20261031 ZJH 逐节点一句：配方与方案不同的连线，以方案为准
                    lstConflict << QCoreApplication::translate("RecipeDoc", "配方「%1」的「%2/%3」连线与方案不同，以方案为准：%4。连线属于方案、所有配方共用，请核对这份配方的判定与输入")
                                       .arg(recipe.strName, station.strName, node.strName, lstDiffer.join(QCoreApplication::translate("RecipeDoc", "；")));
                }
                lstUsed << strKey;  // 20261031 ZJH 这个配方键已用掉
                // 20260922 ZJH 装载过的节点要把 recipeUnset 标记清掉——同一份 Solution 对象
                // 可能被反复合成（换配方），上一次留下的"尚未设定"不清会一直挂着
                node.extra.remove(QStringLiteral("recipeUnset"));
            } else {  // 20261031 ZJH 配方里没有这个节点
                // 20260922 ZJH 配方里没有这个节点 —— 多半是流程后来加的。**不是失败**：
                // 流程加节点是正常演进，不该让所有旧配方当场作废。按规格缺省补齐，
                // 并标 recipeUnset 让界面提示「本配方尚未设定这个节点」，由人去补
                const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(node.strType);
                abi::ParamSet defaults;  // 20261031 ZJH 按规格缺省拼出的整份参数
                for (const abi::ParamSpec& spec : vecSpecs) defaults.set(spec.strKey, spec.varDefault);  // 20261031 ZJH 每个参数键取规格缺省值
                // 20261024 ZJH P2-a5：没设定的节点连线照样取流程的（原来清成缺省：「全部用缺省」新建的配方工具全没连上）
                for (const QString& strConn : lstConn) {
                    if (psFlow.contains(strConn)) defaults.set(strConn, psFlow.value(strConn));          // 20261031 ZJH 流程里有就用流程的连线
                }
                node.params = defaults;  // 20261031 ZJH 整份换成缺省
                applySolutionParams(&node);   // 20261109 ZJH 对位 Mark 工具链：方案级参数盖上（缺省补完再盖：别的配方里交点照样是交点）
                node.extra.insert(QStringLiteral("recipeUnset"), true);                  // 20261031 ZJH 打上「本配方尚未设定」标记，界面据此提示
                if (bFlowReset) node.extra.insert(QLatin1String(kConnResetKey), true);   // 20261024 ZJH 连线仍是重置出来的缺省：标记留着（评审第二轮重要 2）
                if (pWarn) {             // 20261031 ZJH 调用方要告警才写
                    // 20261031 ZJH 点名缺参数的节点，请人确认
                    *pWarn << QStringLiteral("配方「%1」没有节点「%2/%3」的参数，已按缺省填入，请确认")
                                  .arg(recipe.strName, station.strName, node.strName);
                }
            }
        }
    }

    // 20261024 ZJH 评审第二轮严重 1：沿用来的连线只在内存里——置脏，下次存盘（换型前脏则存、关窗、另存为新配方）把它写进流程；
    // 不置脏的话「照抄当前新建配方」不写流程，新配方（不带连线）下次装载拿到的是重置缺省，规则左字段空、判定偏松，还没有告警
    if (bAdopted) out.markDirty();
    // 20261024 ZJH P2-a5：配方里与方案不同的连线以方案为准——逐条交出去（调用方报警 + 审计；没给就进告警）
    if (pConnConflicts) *pConnConflicts << lstConflict;
    else if (pWarn) *pWarn << lstConflict;  // 20261031 ZJH 没给冲突出参：并进告警
    // 20260922 ZJH ③ 配方里多出来的键 = 流程后来删掉的节点。丢弃并告知，**不是失败**：
    // 旧配方里留着已删节点的参数是无害的历史包袱，为它拒绝装载反而会让老配方切不回去，
    // 而"切回旧配方也能生产旧型号"正是用户提这件事的初衷
    if (pWarn) {
        QStringList lstOrphan = recipe.mapParams.keys();  // 20261031 ZJH 配方里全部的参数键
        lstOrphan.sort();   // 排序：告警文本要可复现，不能跟着 QHash 的遍历序变
        for (const QString& strKey : lstOrphan) {         // 20261031 ZJH 逐个键
            if (!lstUsed.contains(strKey)) {              // 20261031 ZJH 合成时没被用掉：流程里已没有这个节点
                // 20261031 ZJH 点名被忽略的键与流程
                *pWarn << QStringLiteral("配方「%1」里的「%2」在流程「%3」里已经不存在，本次忽略")
                              .arg(recipe.strName, strKey, strFlowName);
            }
        }
    }
    *pOut = std::move(out);  // 20261031 ZJH 合成结果交给调用方
    return true;             // 20261031 ZJH 合成成功
}

// 20261031 ZJH 方案的资产目录前缀：配方声明了就用它，否则退回共享目录
QString assetPrefixOf(const Solution& sol) {
    const QString strDir = sol.extra.value(QStringLiteral("assetDir")).toString();  // 20261031 ZJH 合成时记进 extra 的资产目录
    // 20260922 ZJH 空 = 老的整份方案，或配方没声明自己的资产目录。退回 "assets"——
    // 这正是今天的行为，所以现场那些方案一个字都不用改
    return strDir.isEmpty() ? QStringLiteral("assets") : strDir;
}

// 20261031 ZJH 配方名转成能当文件名的安全串
QString safeRecipeFileStem(const QString& strName) {
    QString strSafe;   // 20260922 ZJH 结果
    for (const QChar& ch : strName) {   // 20260922 ZJH 逐字：字母数字（含汉字）、'-'、'_' 原样，别的换 '_'
        // 20261031 ZJH 字母数字（含汉字）与减号下划线保留，其余换下划线
        strSafe += (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_')) ? ch : QLatin1Char('_');
    }
    return strSafe.left(48);   // 20260922 ZJH 截到 48 个字（路径总长有上限）
}

// 20261031 ZJH 配方目录下的流程目录
QString flowDirOf(const QString& strRecipeDir) {
    return strRecipeDir + QStringLiteral("/flows");   // 见头文件：与配方一起部署，一个目录拷过去
}

// 20261024 ZJH 评审 A-3：方案名就是流程文件名（flows/<方案名>.flow.json），也是配方按名找流程的键——只能拒、不能替换
// （替换了文件名与配方里记的流程名就对不上）。不许空、不许含 Windows 文件名里不许有的字符与控制字符（带 / \ 就能写出 flows 目录），
// 不许是设备名（老 Windows 把「CON.xxx」也当设备，所以看第一个点之前）。没问题交回空
// 20261029 ZJH 全仓审核 A2-7：从 09界面 NewSolution.cpp 原样挪来（另存为配方、saveSolutionFile 也要调，内核调不到界面层）。
// 翻译上下文仍用 "NewSolution"：两句文字原样不变，已有的译文照用
QString flowNameProblem(const QString& strName) {   // 20261029 ZJH 见头文件
    if (strName.trimmed().isEmpty()) return QCoreApplication::translate("NewSolution", "方案名不能为空");   // 20261024 ZJH 空名：拒
    static const QString s_strBad = QStringLiteral("\\/:*?\"<>|");   // i18n: skip（Windows 文件名里不许有的字符）
    bool bBad = false;                                               // 20261024 ZJH 有没有不许的字符
    for (const QChar ch : strName) {                                 // 20261024 ZJH 逐字看
        if (ch.unicode() < 0x20 || s_strBad.contains(ch)) {          // 20261024 ZJH 控制字符或保留字符
            bBad = true;                                             // 20261024 ZJH 记下
            break;                                                   // 20261024 ZJH 一处就够
        }
    }
    static const QRegularExpression s_reDevice(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$"));   // i18n: skip（Windows 设备名）
    const QString strBase = strName.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();                 // 20261024 ZJH 第一个点之前、不分大小写
    if (!bBad && !s_reDevice.match(strBase).hasMatch()) return QString();                                // 20261024 ZJH 都没有：能当文件名
    // 20261031 ZJH 点名这个名字，说清不能含哪些字符
    return QCoreApplication::translate("NewSolution", "方案名「%1」当不了文件名：不能含斜杠、冒号、星号、问号、引号、尖括号、竖线与控制字符，也不能是 CON、NUL、COM1 这类设备名")
        .arg(strName);   // 20261024 ZJH 点名哪个名字
}

namespace {   // 20261029 ZJH 全仓审核 A2-6：拓扑签名（只在本文件用）
// 20261029 ZJH 一份方案的拓扑签名：每个工位 / 节点 / 连线 / 群组各一行，排好序（各项的先后不算差别），两份相等 = 拓扑相同。
// 分隔符用 0x1f：控制字符不会出现在工位名（stationNameProblem 拒）与节点名里（gateExitPoint 同理用它）
QStringList topologySignature(const Solution& sol) {   // 20261029 ZJH 签名（见上）
    const QChar chSep(0x1f);   // 20261029 ZJH 字段分隔符
    QStringList lst;           // 20261029 ZJH 签名的各行
    for (const StationDef& st : sol.stations) {   // 20261029 ZJH 逐个工位
        const QString strSt = st.strName + chSep;   // 20261029 ZJH 行首：工位名（工位按名字认）
        lst << strSt + QStringLiteral("S");          // 20261029 ZJH 工位本身（没有节点的工位也占一行）
        for (const FlowNode& n : st.flow.nodes) {    // 20261029 ZJH 节点：名字 + 类型（参数、位置、启停不算）
            lst << strSt + QStringLiteral("N") + chSep + n.strName + chSep + n.strType;   // 20261029 ZJH 一行一个节点
        }
        for (const FlowEdge& e : st.flow.edges) {    // 20261029 ZJH 连线：起点 + 终点 + 分支
            lst << strSt + QStringLiteral("E") + chSep + e.strFrom + chSep + e.strTo + chSep + e.strBranch;   // 20261029 ZJH 一行一条边
        }
        for (const FlowGroup& g : flowGroups(st.flow)) {   // 20261029 ZJH 群组：名字 + 成员（成员先后不算）
            QStringList lstMembers = g.lstMembers;          // 20261029 ZJH 拷一份排序
            lstMembers.sort();                              // 20261029 ZJH 成员按名字排（组合时的先后不算）
            lst << strSt + QStringLiteral("G") + chSep + g.strName + chSep + lstMembers.join(chSep);   // 20261029 ZJH 一行一个群组
        }
    }
    lst.sort();   // 20261029 ZJH 工位、节点、连线、群组的先后都不算差别
    return lst;   // 20261029 ZJH 交回签名
}
}   // namespace

bool sameFlowTopology(const Solution& a, const Solution& b) {   // 20261029 ZJH 见头文件
    return topologySignature(a) == topologySignature(b);   // 20261029 ZJH 签名逐行相等 = 拓扑相同（口径见头文件）
}

namespace {   // 20261021 ZJH HC13-P1：装载的一次尝试（主文件或它的备份）

// 20261021 ZJH 一次尝试的结局：只有「文件内容坏了」才值得退备份（格式太新、流程缺了、合成不了都不是这份文件的损坏）。
// 评审 A-I3：不存在 / 打不开（DocMissing）也不退——被占用、权限不对时退回去就是悄悄跑旧参数
enum class LoadOutcome { Ok, DocBad, DocMissing, DocTooNew, FlowBad, ComposeBad };

// 20261021 ZJH 读一次。strReadPath = 实际读的文件（主文件或 .bak）；bFromBak = 读的是备份（配方名兜底按原文件名）；
// pRecovered 非空 = 允许流程文件也退它自己的备份，退了就往里记一句（界面语言）
LoadOutcome loadSolutionFileOnce(const QString& strReadPath, bool bFromBak, const QString& strFlowDir, const ToolRegistry& registry,
                                 Solution* pOut, QString* pErr, QStringList* pWarn, QStringList* pRecovered, QStringList* pConnConflicts) {
    // 20260922 ZJH 先看它是不是配方。判据用**文件内容里有没有 flow 键**而不是文件名后缀：
    // 现场重命名文件是常事，而"里面写着它挂在哪条流程上"是这份文件的本质属性，改名改不掉。
    // 读不开 / 不是 JSON 这类错交给下面的 Solution::load 统一报（免得同一个错报两遍、措辞还不一样）
    QFile probe(strReadPath);
    bool bIsRecipe = false;              // 20261031 ZJH 文件内容是不是配方（有流程名）
    // 20261021 ZJH 评审 A-I3：打不开 / 不存在——照原样借 load 报原因，但算 DocMissing（不退备份）
    if (!probe.open(QIODevice::ReadOnly)) {
        pOut->load(strReadPath, pErr);   // 20261021 ZJH 写「打不开方案文件」那句（不改 *pOut：打开就失败了）
        return LoadOutcome::DocMissing;  // 20261031 ZJH 打不开不算损坏，不退备份
    }
    // 20261031 ZJH 局部块：探针读出的文档用完即放
    {
        const QJsonDocument doc = QJsonDocument::fromJson(probe.readAll());  // 20261031 ZJH 整份读进来解析（坏了得到空文档）
        // 20261031 ZJH 顶层是对象且写着流程名才是配方
        bIsRecipe = doc.isObject() && !doc.object().value(QStringLiteral("flow")).toString().isEmpty();
        // 20261021 ZJH HC13-P1：更新版本的程序存的文件不算损坏（退回旧备份会静默丢掉新内容）：照原样报，调用方不退 bak
        if (doc.isObject() && formatTooNew(doc.object(), QString(), nullptr)) {
            if (bIsRecipe) { RecipeDoc tooNew; tooNew.load(strReadPath, pErr); }   // 20261021 ZJH 借 load 写出那句「更新版本」的原因
            else pOut->load(strReadPath, pErr);                                   // 20261021 ZJH 同上
            return LoadOutcome::DocTooNew;  // 20261031 ZJH 格式太新不算损坏，不退备份
        }
    }
    if (!bIsRecipe) return pOut->load(strReadPath, pErr) ? LoadOutcome::Ok : LoadOutcome::DocBad;   // 老的整份方案，原路不动

    RecipeDoc recipe;  // 20261031 ZJH 配方本体
    if (!recipe.load(strReadPath, pErr)) return LoadOutcome::DocBad;  // 20261031 ZJH 配方读不成：算文件坏了
    // 20261021 ZJH 读的是 x.recipe.json.bak 且文件里没写名字：名字按文件名兜底成了「x.recipe.json」——按原文件名改回「x」
    if (bFromBak && recipe.strName.endsWith(QStringLiteral(".recipe.json"))) recipe.strName.chop(static_cast<int>(qstrlen(".recipe.json")));

    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(recipe.strFlow);  // 20261031 ZJH 它引用的流程文件的完整路径
    Solution flow;               // 20261031 ZJH 流程文档（就是一份方案）
    QString strFlowErr;          // 20261031 ZJH 流程读不成的原因
    bool bFlowFromBak = false;   // 20261021 ZJH 流程用了它自己的备份
    // 20261021 ZJH HC13-P1：允许退备份时流程也按 loadWithBackup 读（流程文件被所有配方共用，它坏了就是全线开不了机）
    const bool bFlowOk = pRecovered ? flow.loadWithBackup(strFlowPath, &bFlowFromBak, &strFlowErr) : flow.load(strFlowPath, &strFlowErr);
    if (!bFlowOk) {              // 20261031 ZJH 流程读不成
        // 20260922 ZJH 这条错要说得非常具体：现场最容易撞上的就是"配方拷过来了、流程没拷"。
        // 只说"装载失败"的话，人会去翻配方文件，而问题根本不在那儿
        if (pErr) {              // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 点名配方、流程名、原因与找的路径
            *pErr = QCoreApplication::translate("RecipeDoc", "配方「%1」要的流程「%2」读不了：%3（找的是 %4）")
                        .arg(recipe.strName, recipe.strFlow, strFlowErr, strFlowPath);
        }
        return LoadOutcome::FlowBad;  // 20261031 ZJH 流程坏不算配方坏，不退配方的备份
    }
    if (!composeSolution(flow, recipe, registry, pOut, pErr, pWarn, pConnConflicts)) return LoadOutcome::ComposeBad;  // 20261031 ZJH 合成不了
    // 20261021 ZJH 流程是从备份读的：记一句、合成结果置脏（下次存盘把流程文件修好）
    if (bFlowFromBak) {
        // 20261031 ZJH 记一句流程是从备份载入的
        if (pRecovered) *pRecovered << QCoreApplication::translate("RecipeDoc", "流程文件「%1」读不了（%2），已从备份载入").arg(QFileInfo(strFlowPath).fileName(), strFlowErr);
        pOut->markDirty();  // 20261031 ZJH 置脏：下次存盘把流程文件修好
    }
    return LoadOutcome::Ok;  // 20261031 ZJH 装成
}

// 20261029 ZJH 全仓审核 A2-8：装成的方案里，按老算法存的穴位指纹换成新算法的（见 upgradeLegacyCavityFingerprints）。
// 不置脏：只是同一份判定换个写法，盘上不改也照样认（cavityFingerprintMatches 认老指纹）；之后因别的改动存盘时一并写下去。
// 两种格式、主文件与备份都从这里过：编辑器打开、比对盘上内容读到的与运行中的那份是同一种写法，不会多出一处「差异」
void upgradeCavityFingerprints(Solution* pSol, const ToolRegistry& registry) {
    // 20261029 ZJH 逐个工位的流程
    for (StationDef& st : pSol->stations) upgradeLegacyCavityFingerprints(st.flow, &registry);
}

// 20261103 ZJH 第 3 刀删 BV 留下的三份老存法换算一起做（主文件与备份两条路同一份）：BV 粗定位换形状匹配、pcLinkBv 换 pcLink、对位配置段拿掉。
// 各自置脏、审计、往 pNotes 里写一句；pNotes 为空 = 比对读：照换、置脏，不记审计
void upgradeLegacyStorage(Solution* pSol, QStringList* pNotes) {
    upgradeLegacyLocateNodes(pSol, pNotes);    // 20261102 ZJH 第 3 刀 P1（D1）：BV 粗定位节点换成形状匹配
    upgradeLegacyPcLinkBv(pSol, pNotes);       // 20261102 ZJH 第 3 刀 P3（D2）：pcLinkBv 通道换成 pcLink
    upgradeLegacyAlignSection(pSol, pNotes);   // 20261102 ZJH 第 3 刀：BV 对位配置段拿掉、点名它生成的位置工位
}

}   // namespace

// 20261031 ZJH 装载方案文件（老的整份方案或配方都认），允许时主文件坏了退备份
bool loadSolutionFile(const QString& strPath, const QString& strFlowDir, const ToolRegistry& registry,
                      Solution* pOut, QString* pErr, QStringList* pWarn, QStringList* pRecovered, QStringList* pConnConflicts,
                      QStringList* pRetired, QStringList* pUpgraded) {
    // 20261103 ZJH 装成之后摘退役节点（主文件与备份两条路同一句）：提醒给 pRetired，调用方没要就并进告警
    const auto fnRetire = [&registry, pOut, pWarn, pRetired] {
        const QStringList lstNotes = retireToolNodes(pOut, &registry);   // 20261103 ZJH 摘掉、接上、置脏
        if (pRetired) *pRetired << lstNotes;        // 20261103 ZJH 交给调用方报警 + 审计
        else if (pWarn) *pWarn << lstNotes;         // 20261103 ZJH 调用方没要：进告警（日志）
    };
    // 20261031 ZJH 没有输出位置：算调用方用错
    if (!pOut) { if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "loadSolutionFile: 输出指针为空"); return false; }
    QString strMainErr;   // 20261021 ZJH 主文件那一次的原因
    QStringList lstConn;  // 20261024 ZJH P2-a5：连线与方案不同的说明（装成了才交出去）
    QStringList* pConn = pConnConflicts ? &lstConn : nullptr;   // 20261024 ZJH 调用方没要：合成并进告警
    // 20261031 ZJH 先读主文件
    const LoadOutcome eMain = loadSolutionFileOnce(strPath, false, strFlowDir, registry, pOut, &strMainErr, pWarn, pRecovered, pConn);
    if (eMain == LoadOutcome::Ok) {   // 20261021 ZJH 主文件好好的（或只有流程退了备份）
        if (pConnConflicts) *pConnConflicts << lstConn;   // 20261024 ZJH 交出连线说明
        upgradeCavityFingerprints(pOut, registry);   // 20261029 ZJH 全仓审核 A2-8：老算法的穴位指纹换成新算法的
        // 20261103 ZJH 老存法换算：调用方要换算说明就只进它（挂报警台账），否则并进一般告警（无头写日志）；两张都没给 = 比对读、不记审计
        upgradeLegacyStorage(pOut, pUpgraded ? pUpgraded : pWarn);
        fnRetire();                   // 20261103 ZJH 摘退役的位置修正（排在换算后：老 BV 粗定位先换成形状匹配，提醒才点得出下游跟谁）
        return true;                  // 20261031 ZJH 装成
    }
    // 20261021 ZJH HC13-P1（设计 R1-3）：不允许退备份（调用方没给 pRecovered：编辑器打开、比对盘上内容这类人在场的读）、
    // 或者坏的不是这份文件本身（格式太新、流程缺、合成不了）——照原样报
    const QString strBak = foundation::backupPathOf(strPath);   // 20261021 ZJH 备份路径
    if (!pRecovered || eMain != LoadOutcome::DocBad || !QFileInfo::exists(strBak)) {  // 20261031 ZJH 不许退、不是文件坏、或没有备份：照原样报
        if (pErr) *pErr = strMainErr;  // 20261031 ZJH 报主文件的原因
        return false;                  // 20261031 ZJH 没装成
    }
    QString strBakErr;      // 20261021 ZJH 备份那一次的原因（只进日志）
    QStringList lstBakWarn;  // 20261021 ZJH 备份合成的告警（成功才交出去）
    Solution fromBak;       // 20261021 ZJH 先读进临时的：备份也读不了时 *pOut 不留半成品
    lstConn.clear();        // 20261024 ZJH 主文件那次（没装成）的不算
    // 20261031 ZJH 再读备份，读不成就两份都坏
    if (loadSolutionFileOnce(strBak, true, strFlowDir, registry, &fromBak, &strBakErr, &lstBakWarn, pRecovered, pConn) != LoadOutcome::Ok) {
        QZ_LOGE("RecipeDoc", QStringLiteral("方案 %1 读不了（%2），备份也读不了（%3）").arg(strPath, strMainErr, strBakErr));   // 20261021 ZJH 两份都坏
        if (pErr) *pErr = strMainErr;   // 20261021 ZJH 报主文件的原因
        return false;                   // 20261031 ZJH 没装成
    }
    *pOut = fromBak;      // 20261021 ZJH 交出备份读到的方案
    pOut->markDirty();    // 20261021 ZJH 置脏：下次存盘把主文件修好
    upgradeCavityFingerprints(pOut, registry);   // 20261029 ZJH 全仓审核 A2-8：老算法的穴位指纹换成新算法的（同主文件那条路）
    // 20261103 ZJH 老存法换算同主文件那条路；退备份一定是真装载（给了 pRecovered），没要换算说明时并进备份告警、照记审计
    upgradeLegacyStorage(pOut, pUpgraded ? pUpgraded : &lstBakWarn);
    fnRetire();   // 20261103 ZJH 摘退役的位置修正（同主文件那条路，排在换算后）
    if (pWarn) *pWarn << lstBakWarn;   // 20261021 ZJH 合成告警照常交出去
    if (pConnConflicts) *pConnConflicts << lstConn;   // 20261024 ZJH 连线说明也交出去
    *pRecovered << QCoreApplication::translate("RecipeDoc", "方案文件「%1」读不了（%2），已从备份载入").arg(QFileInfo(strPath).fileName(), strMainErr);   // 20261021 ZJH 调用方报警 / 审计用
    QZ_LOGW("RecipeDoc", QStringLiteral("方案 %1 读不了（%2），已从备份 %3 载入").arg(strPath, strMainErr, strBak));   // 20261021 ZJH 现场追查
    return true;  // 20261031 ZJH 从备份装成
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

// 20261031 ZJH 存盘出口：老方案原路存，配方分别写流程文件与配方文件
bool saveSolutionFile(Solution& sol, const QString& strPath, const QString& strFlowDir, QString* pErr) {
    // 20261015 ZJH Q13b 评审 A-C2 / B-I2：开机配方装不上时退回的临时空方案一律不存——存盘目标会落到 recipes/default.json，
    // 那里很可能是一份好配方（或正是那份没装上的）：编辑器「保存」、配方保护、关窗脏则存都走这里，一处拦住
    if (isBootFallback(sol)) {
        // 20261024 ZJH P2-a2 评审 A-2：开机一份方案都没有时也是这块临时空方案（不再装示例线），说法两种情形都对
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "当前是临时空方案（开机配方没装上，或还没有打开方案），不存盘（存下去会盖掉 %1）：先换到一份配方或新建方案再改").arg(QFileInfo(strPath).fileName());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    // 20260922 ZJH 判「这是不是一份配方」用两条，任一条成立即是：
    //   ① 当前方案是**合成产物**（extra 里有 flow）——这是运行期最可靠的依据
    //   ② 目标路径以 .recipe.json 结尾——挡住"方案是老的、但用户另存到了一个配方文件名上"
    // 只要有一条成立就绝不能走 Solution::save，见头文件
    const bool bComposed = !sol.extra.value(QStringLiteral("flow")).toString().isEmpty();
    // 20261031 ZJH 目标路径是不是配方文件名
    const bool bRecipeName = strPath.endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive);
    // 20260927 ZJH ②-V1：要覆盖的文件是更新版本的程序存的（本程序打开之后它被新版本改写过，或者本来就是另存到它头上）——
    // 拒绝，不拿本程序的格式把新版本的内容盖掉。**写任何东西之前**先查全部目标，免得流程写了一半、配方被拒
    // 20260927 ZJH ② 复查 C15：判断与文案收进 refuseOverwriteNewer（Solution::save / RecipeDoc::save 也用它）；这里仍先查全部目标
    const auto fnRefuseNewer = [pErr](const QString& strTarget) { return refuseOverwriteNewer(strTarget, pErr); };
    if (!bComposed && !bRecipeName) {     // 20261031 ZJH 老的整份方案且目标不是配方文件名
        if (fnRefuseNewer(strPath)) return false;  // 20261031 ZJH 目标是更新版本存的：拒
        return sol.save(strPath, pErr);   // 老的整份方案，原路不动
    }

    const QString strFlowName = flowNameOf(sol);  // 20261031 ZJH 这份方案的流程身份
    if (strFlowName.isEmpty()) {                  // 20261031 ZJH 说不出流程身份就没法按配方存
        // 20261031 ZJH 点名存盘目标
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "这份方案说不出自己属于哪条流程，不能按配方存盘（%1）").arg(strPath);
        return false;  // 20261031 ZJH 不存
    }
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(strFlowName);   // 20261029 ZJH 流程文件（下面几处共用）
    const bool bFlowExisted = QFileInfo::exists(strFlowPath);   // 20261029 ZJH 写之前盘上有没有这份流程
    // 20261029 ZJH 全仓审核 A2-7：要写出**新**流程文件时先过流程名——带「/」会在 flows 下开出子目录、带「:」在 Windows 上写成 NTFS 备用数据流。
    // 盘上已经在的那份（升级前写出来的嵌套流程）照样写回：拦了它，挂在上面的配方就再也存不了盘
    if (!bFlowExisted) {   // 20261029 ZJH 要写的是新文件：过流程名
        if (const QString strWhy = flowNameProblem(strFlowName); !strWhy.isEmpty()) {   // 20261029 ZJH 当不了文件名
            if (pErr) *pErr = strWhy;   // 20261029 ZJH 原因原样交出（点名了哪个名字、哪些字符不行）
            return false;               // 20261029 ZJH 一个字节都没写
        }
    }
    if (fnRefuseNewer(strFlowPath) || fnRefuseNewer(strPath)) return false;   // 20261029 ZJH 任一目标是更新版本存的：拒（原有判断，流程路径改用上面算好的）
    // 20261029 ZJH 全仓审核相邻问题（与 A2-6 同类）：**老的整份方案**（不是合成产物）存到 .recipe.json 路径上会走到这里，原来盘上已有同名流程就直接覆盖——
    // 那份流程可能是这份方案以前的拓扑，也可能是另一份同名方案写的（资源管理器里拷一份就同名），挂在它上面的配方全被换成这份的拓扑。
    // 同 RecipeManager 另存为配方的口径（sameFlowTopology：工位、节点名与类型、连线、群组）：一致才写；不一致、或读不出没法比，都拒绝并说明，一个字节都不写。
    // 合成产物引用的流程就是它自己的那条（流程改了就该所有配方一起跟着改），不比。
    // 目标配方文件本来就挂在这条流程上的也不比：内容是老格式的 .recipe.json（手改过名）第一次存盘就写出了这条流程、把文件写成了配方，
    // 而内存里的方案仍是老格式——之后改了拓扑再存，比的是它自己上一次写的流程，拒绝就成了误拦（与合成产物存盘同一种「自己的流程」）
    bool bTargetOnThisFlow = false;   // 20261029 ZJH 目标配方文件是不是已经挂在这条流程上
    if (!bComposed && bFlowExisted) {   // 20261029 ZJH 只有要比的时候才读目标文件
        RecipeDoc docTarget;          // 20261029 ZJH 目标配方文件（读不出 / 是老格式内容 = 不算）
        QString strTargetErr;         // 20261029 ZJH 读不出的原因（不用：读不出就照常比拓扑）
        bTargetOnThisFlow = docTarget.load(strPath, &strTargetErr) && docTarget.strFlow == strFlowName;   // 20261029 ZJH 读得出且引用的就是这条流程
    }
    if (!bComposed && bFlowExisted && !bTargetOnThisFlow) {   // 20261029 ZJH 老的整份方案 + 盘上已有同名流程（且不是目标自己的）：先比拓扑
        Solution flowOnDisk;   // 20261029 ZJH 盘上那份流程
        QString strLoadErr;    // 20261029 ZJH 读不出的原因
        if (!flowOnDisk.load(strFlowPath, &strLoadErr)) {   // 20261029 ZJH 读不出（坏了）：没法确认它是不是这份方案的
            if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "盘上已有同名流程文件 %1，但读不了（%2），没法确认它是不是这份方案的，没有存盘：先给当前方案改个名再存").arg(strFlowPath, strLoadErr);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
        if (!sameFlowTopology(flowOnDisk, sol)) {   // 20261029 ZJH 拓扑对不上：旧版的或别的方案的
            // 20261031 ZJH 拓扑对不上：说清原因与出路（先给方案改名）
            if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "盘上已有同名流程「%1」，但它的结构（工位、节点、连线、群组）与当前方案不同——可能是这份方案以前的拓扑，或是另一份同名方案的。"
                                                                       "覆盖会改掉挂在它上面的配方，所以没有存盘：先给当前方案改个名再存").arg(strFlowName);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
    }

    // 20260922 ZJH ① 拓扑写回流程文件。**流程改了就该所有配方一起跟着改**——这正是配方层的本意
    //（用户原话：「流程动的也很少，但配方对应不同尺寸的产品会变化」）。
    // 写出去之前把配方独有的两个键摘掉：流程自己不属于任何流程，也没有型号
    QString strDirErr;
    // 20261031 ZJH 流程目录不在就建
    if (!foundation::Paths::ensureDir(strFlowDir, &strDirErr)) {
        // 20261031 ZJH 说清建不了的目录与原因
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "建不了流程目录 %1：%2").arg(strFlowDir, strDirErr);
        return false;  // 20261031 ZJH 不存
    }
    // 20261029 ZJH 全仓审核 A2-13：流程、配方两个文件没有事务——先把盘上流程的原字节读下来，下面配方写不进时拿它把流程退回去
    //（原来留着新流程：改了节点名的流程配旧键的配方，重试之前崩溃 / 断电，旧键被当孤儿丢掉、节点按缺省跑）
    QByteArray baFlowBefore;                     // 20261029 ZJH 写之前的流程字节
    bool bFlowBeforeRead = !bFlowExisted;        // 20261029 ZJH 能不能退回：原来不在 = 能（删掉刚写的就是退回）
    QString strFlowReadErr;                      // 20261029 ZJH 原来在却读不出时的原因（退不回时报给人）
    if (bFlowExisted) {   // 20261029 ZJH 原来在：读下原字节
        QFile fBefore(strFlowPath);              // 20261029 ZJH 盘上那份
        if (fBefore.open(QIODevice::ReadOnly)) {  // 20261029 ZJH 读得出：记下原字节
            baFlowBefore = fBefore.readAll();   // 20261029 ZJH 原字节
            bFlowBeforeRead = true;             // 20261029 ZJH 退得回
        } else {   // 20261029 ZJH 读不出：退不回，记下原因
            strFlowReadErr = fBefore.errorString();   // 20261029 ZJH 读不出（多半被占用：下面写也会失败）
        }
    }
    Solution flow = flowDocOf(sol, strFlowName);   // 20261024 ZJH P2-a5：写流程文件的三处同一出口
    QString strFlowErr;  // 20261031 ZJH 流程写不成的原因
    if (!flow.save(strFlowPath, &strFlowErr)) {   // 20261029 ZJH 流程写不成：什么都没变（原子写），直接报
        // 20261031 ZJH 说清流程为什么没存下来
        if (pErr) *pErr = QCoreApplication::translate("RecipeDoc", "流程存不下来：%1").arg(strFlowErr);
        return false;    // 20261031 ZJH 不存
    }

    // 20260922 ZJH ② 参数写回配方文件。**先把原文件读进来**，好保住 recipeNo、assetDir
    // 与别的线可能加过的未知键——直接用 extractRecipe 的产物覆盖会把这些一起抹掉，
    // 而 recipeNo 没了就等于这份配方的型号号被删了，PLC 那边当场对不上
    RecipeDoc doc = extractRecipe(sol, strFlowName, sol.strName);
    RecipeDoc existing;  // 20261031 ZJH 盘上原来那份配方
    QString strIgnore;   // 20261031 ZJH 读不出的原因（不用：读不出走下面的分支）
    if (existing.load(strPath, &strIgnore)) {  // 20261031 ZJH 原配方读得出：保住它的编号、资产目录与未知键
        doc.nRecipeNo = existing.nRecipeNo;    // 20261031 ZJH 型号编号照旧
        doc.strAssetDir = existing.strAssetDir;  // 20261031 ZJH 资产目录照旧
        doc.extra = existing.extra;              // 20261031 ZJH 未知键照旧
        if (!existing.strName.isEmpty()) doc.strName = existing.strName;   // 改名走 renameRecipe，存盘不动它
    } else {  // 20261031 ZJH 读不出
        // 原文件读不出来（第一次写、或被手工改坏）：资产目录仍要从当前方案继承，
        // 否则下次装载会退回共享的 assets/，把别的配方的模板当成自己的
        doc.strAssetDir = sol.extra.value(QStringLiteral("assetDir")).toString();
    }
    // 20261109 ZJH CPK P1：规格以内存里这一份为准（上面照旧的未知键里有盘上那份旧的）——有就写、清空了就删
    if (sol.extra.contains(QLatin1String(kCpkSpecsKey))) doc.extra.insert(QLatin1String(kCpkSpecsKey), sol.extra.value(QLatin1String(kCpkSpecsKey)));
    else doc.extra.remove(QLatin1String(kCpkSpecsKey));   // 20261109 ZJH 内存里没有（全删了）：盘上也不留
    // 20260925 ZJH P1 复查 R2：**存成功要清脏**，与 Solution::save 成功后清脏对称。
    // 原先配方分支只调 doc.save（上面 flow.save 作用在副本上），sol 的脏标记从不清——
    // 换型确认窗于是谎称「有未存的改动，会先保存」，换型前还要再完整存一遍；
    // 那次本不必要的写一旦失败（磁盘满、文件被独占），换型就被拒，而实际上没有任何改动会丢
    QString strRecipeErr;   // 20261029 ZJH 配方写不进的原因
    if (!doc.save(strPath, &strRecipeErr)) {   // 20261029 ZJH 配方写不进
        // 20261029 ZJH 全仓审核 A2-13：配方写不进——把刚写的流程退回写之前的样子，两份文件仍是同一代（方案仍是脏的，下次存盘两份一起重写）。
        // 剩下的崩溃窗口只有「流程写完 → 配方写完 / 流程退回写完」这几毫秒；原来从流程写完一直敞到下一次存盘成功
        QString strBackErr = strFlowReadErr;   // 20261029 ZJH 退不回的原因（缺省：写之前就读不出原内容）
        bool bBack = false;                    // 20261029 ZJH 退回成没成
        if (!bFlowExisted) {                   // 20261029 ZJH 原来不在：删掉刚写的
            QFile fNew(strFlowPath);           // 20261029 ZJH 刚写出的流程文件（新文件没有上一版，原子写不会留 .bak）
            bBack = fNew.remove();             // 20261029 ZJH 删成了 = 退回了
            if (!bBack) strBackErr = fNew.errorString();   // 20261029 ZJH 删不掉的原因
        } else if (bFlowBeforeRead) {          // 20261029 ZJH 原来在、原字节读到了：原样写回
            // 20261029 ZJH 不刷新 .bak：刚才那次写已把写之前的内容留成 .bak（原内容解析不了时 .bak 没动），再刷一次只会拿同样的内容盖它
            bBack = foundation::writeFileAtomic(strFlowPath, baFlowBefore, /*bKeepBak*/false, &strBackErr);   // 20261029 ZJH 原子写回原字节
        }
        if (!bBack) {   // 20261029 ZJH 退不回：两份文件可能对不上——说清楚，留痕
            QZ_LOGE("RecipeDoc", QStringLiteral("配方 %1 没写进（%2），刚写的流程 %3 也没能退回（%4）").arg(strPath, strRecipeErr, strFlowPath, strBackErr));   // 20261029 ZJH 留痕：现场追查
            strRecipeErr = QCoreApplication::translate("RecipeDoc", "%1；刚写好的流程文件没能退回（%2），流程与配方可能对不上，排除原因后请再存一次").arg(strRecipeErr, strBackErr);   // 20261029 ZJH 告诉用户两份可能对不上
        }
        if (pErr) *pErr = strRecipeErr;   // 20261029 ZJH 交出原因
        return false;                     // 20261029 ZJH 没存成（脏标记不清：改动还在内存里）
    }
    sol.clearDirty();                     // 20261031 ZJH 两份都写成：清脏
    return true;  // 20261031 ZJH 存成
}

// 20261031 ZJH 跑着的方案转成要写进流程文件的那一份
Solution flowDocOf(const Solution& sol, const QString& strFlowName) {
    Solution flow = sol;                                // 20261024 ZJH 拷一份（方案本身不动）
    flow.strName = strFlowName;                         // 流程文件里的 name 就是流程名
    flow.extra.remove(QStringLiteral("flow"));          // 流程自己不属于任何流程
    flow.extra.remove(QStringLiteral("assetDir"));      // 资产目录是配方的
    flow.extra.remove(QStringLiteral("recipeNo"));      // 型号是配方的
    flow.extra.remove(QLatin1String(kCpkSpecsKey));     // 20261109 ZJH CPK P1：规格是配方的（统计项在工位 extra 里，随流程走）
    // 20261024 ZJH P2-a5（评审重要 1）：「本配方尚未设定」是配方层的标记，不进流程文件——留着的话下次合成会把流程里这份连线
    // 当成老程序重置的缺省（老配方沿用自己的、把方案里真接好的线顶掉）
    // 20261024 ZJH 评审第二轮重要 2：kConnResetKey（流程层的「连线是重置出来的缺省」）照留，见 NodeRefs.h
    for (StationDef& station : flow.stations) {
        for (FlowNode& node : station.flow.nodes) node.extra.remove(QStringLiteral("recipeUnset"));  // 20261031 ZJH 每个节点摘掉配方层的标记
    }
    flow.nMinWriteVersion = kConnInFlowVersion;   // 20261024 ZJH 评审第二轮重要 4：流程至少写 3——认到 2 的旧程序拒开、拒写（见 FileFormat.h）
    return flow;   // 20261024 ZJH 交回
}

// 20261031 ZJH 从跑着的方案抽出一份配方（全量参数，不带连线）
RecipeDoc extractRecipe(const Solution& solution, const QString& strFlowName, const QString& strRecipeName) {
    RecipeDoc doc;  // 20261031 ZJH 抽出的配方
    doc.strName = strRecipeName;  // 20261031 ZJH 配方名由调用方给
    doc.strFlow = strFlowName;    // 20261031 ZJH 它挂的流程名由调用方给
    // 20261109 ZJH CPK P1：规格随配方抽出（另存为新配方 = 照这一份的规格起步）
    if (solution.extra.contains(QLatin1String(kCpkSpecsKey))) doc.extra.insert(QLatin1String(kCpkSpecsKey), solution.extra.value(QLatin1String(kCpkSpecsKey)));
    // 20260922 ZJH 抽全量：每个工位每个节点的整份参数集都收进去。
    // 不做"跟缺省一样的就省略"这种优化——那就退化成增量了，见头文件决定②
    for (const StationDef& station : solution.stations) {
        if (isSolutionScopedStation(station)) continue;   // 20261026 ZJH P2-f2a：方案级工位的参数随流程存，不进配方
        for (const FlowNode& node : station.flow.nodes) {  // 20261031 ZJH 逐个节点
            // 20260925 ZJH A3c（阿丘对照时挖出）：**仍带「本配方尚未设定」标记的节点不写回**。
            // 原先照写不误：它的参数是换型合成时补的规格缺省，第一次存盘就被当成"这份配方的设定"写进文件，
            // 标记随之永久消失——之后谁也看不出这个节点在这份配方里其实从没人调过。
            // 不写回，下次装载它仍会被补缺省并重新打上标记；用户改过它的任何一个参数，标记才撤（Solution::setParam）
            if (node.extra.value(QStringLiteral("recipeUnset")).toBool()) continue;
            // 20261024 ZJH P2-a5（设计 P2a-11）：连线归方案——配方里不写（合成时取流程的）
            doc.mapParams.insert(RecipeDoc::paramKey(station.strName, node.strName), withoutConnections(node.params, connectionKeysFor(node.strType)));
        }
    }
    return doc;  // 20261031 ZJH 交回配方
}

// 20261031 ZJH 列出仍按规格缺省跑的节点（工位 · 节点）
QStringList recipeUnsetNodes(const Solution& solution) {
    QStringList lst;  // 20261031 ZJH 结果清单
    for (const StationDef& station : solution.stations) {  // 20261031 ZJH 逐个工位
        for (const FlowNode& node : station.flow.nodes) {  // 20261031 ZJH 逐个节点
            // 20261031 ZJH 带「本配方尚未设定」标记的进清单
            if (node.extra.value(QStringLiteral("recipeUnset")).toBool()) lst << QStringLiteral("%1 · %2").arg(station.strName, node.strName);
        }
    }
    return lst;  // 20261031 ZJH 交回清单
}

}   // namespace quartz::vision
