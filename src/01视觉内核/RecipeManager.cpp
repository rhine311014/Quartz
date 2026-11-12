#include "RecipeManager.h"
#include <functional>
#include <QJsonArray>
#include <QFile>
#include "Paths.h"
#include "RecipeDoc.h"
#include "FileFormat.h"   // 20260927 ZJH ②-V1：读不了的配方分清「版本太新」与「坏文件」
#include "NodeRefs.h"   // 20260925 ZJH P3 复查 R7：别的节点的参数里有没有引用它
#include "RecipeCatalog.h"
#include <QJsonParseError>
#include <QJsonObject>
#include <QJsonDocument>
#include <QSaveFile>
#include "Audit.h"   // 20260915 ZJH M8-T1：换型记审计
#include "Logger.h"  // 20261015 ZJH Q13b-T4：「上次配方」写不下只记日志
#include "AtomicFile.h"   // 20261029 ZJH 全仓审核 A2-14：backupPathOf（删配方一并删 .bak、另存为清残留 .bak）
#include <QDateTime>      // 20261029 ZJH 全仓审核 A2-14：挪开残留资产的目录名带时间
#include <QDir>           // 20261029 ZJH 全仓审核 A2-14：列配方 / 流程文件、挪开残留资产目录
#include <QHash>          // 20261029 ZJH 审核 P3c：另存为时同一个资产源只搬一次

#include <algorithm>   // 20261015 ZJH std::remove_if

#include <QFileInfo>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20260922 ZJH 见头文件。判据只有一句话：**以「现在跑的是哪一份」为准**。
// 先按今天的错误行为（直接返回 strStartupPath）实现过一版并跑出红：
// 「换过型」与「启动自内建缺省、之后换到具名方案」两条断言失败，另外三条绿——
// 也就是说这条用例确实抓得住那个 bug，不是恒真式。这里才是正确版。
// 20261112 ZJH 遗留修 1：谁和当前这份共用同一份模板版本清单（见头文件）
QStringList RecipeManager::otherRecipesSharingTemplateHistory(const QString& strStation, const QString& strNode) const {
    const QString strFlow = flowNameOf(m_solution);                   // 20261112 ZJH 当前方案引用的流程名
    const QString strPrefix = assetPrefixOf(m_solution);              // 20261112 ZJH 当前这份的资产前缀
    const QString strKey = RecipeDoc::paramKey(strStation, strNode);  // 20261112 ZJH 配方里参数表的键
    QStringList lst;   // 20261112 ZJH 共用的配方名
    for (const RecipeInfo& info : m_vecRecipes) {   // 20261112 ZJH 逐份看上一次扫描到的
        if (info.strFlow.isEmpty() || info.strFlow != strFlow) continue;        // 20261112 ZJH 老整份方案 / 别的流程：不相干
        if (QFileInfo(info.strPath) == QFileInfo(m_strCurrentPath)) continue;   // 20261112 ZJH 当前这份自己
        RecipeDoc doc;     // 20261112 ZJH 那一份配方
        QString strErr;    // 20261112 ZJH 读不成的原因
        if (!doc.load(info.strPath, &strErr)) continue;   // 20261112 ZJH 读不了：跳过
        const QString strTheirPrefix = doc.strAssetDir.isEmpty() ? QStringLiteral("assets") : doc.strAssetDir;   // 20261112 ZJH 它的资产前缀（同 assetPrefixOf 的退回规则）
        if (QDir::cleanPath(strTheirPrefix).compare(QDir::cleanPath(strPrefix), Qt::CaseInsensitive) != 0) continue;   // 20261112 ZJH 资产目录不同：各有各的清单
        const auto it = doc.mapParams.constFind(strKey);   // 20261112 ZJH 它存的这个节点的参数
        if (it != doc.mapParams.constEnd()) {              // 20261112 ZJH 存了：看是不是已经多模板
            const QJsonDocument jd = QJsonDocument::fromJson(it.value().value(QStringLiteral("templates")).toString().toUtf8());   // 20261112 ZJH templates 清单原文
            if (jd.isArray() && !jd.array().isEmpty()) continue;   // 20261112 ZJH 它那里已经是多模板：看的是各份自己的清单，不看原名字那份
        }
        lst << info.strName;   // 20261112 ZJH 单模板写法（或没存参数 = 缺省单模板）：和当前这份看同一份清单
    }
    return lst;   // 20261112 ZJH 交回
}

QStringList RecipeManager::otherRecipesHoldingNode(const QString& strStation, const QString& strNode, const ToolRegistry* pRegistry) const {
    const QString strFlow = flowNameOf(m_solution);                   // 当前方案引用的流程名
    const QString strKey  = RecipeDoc::paramKey(strStation, strNode);  // 配方里参数表的键
    QStringList lst;  // 20261031 ZJH 存着或引用着这个节点的配方名
    for (const RecipeInfo& info : m_vecRecipes) {                      // 20261031 ZJH 逐份看上一次扫描到的方案
        if (info.strFlow.isEmpty() || info.strFlow != strFlow) continue;           // 老整份方案 / 别的流程：不相干
        if (QFileInfo(info.strPath) == QFileInfo(m_strCurrentPath)) continue;      // 当前这份：改名后按新名存
        RecipeDoc doc;  // 20261031 ZJH 那一份配方
        QString strErr;  // 20261031 ZJH 读不成的原因
        if (!doc.load(info.strPath, &strErr)) {  // 20261031 ZJH 读不成
            // 20260927 ZJH ②-V1：更新版本的程序存的配方读不了，但它**很可能**存着这个节点——静默跳过会让它从警告名单里消失。
            // 列出来并说明没法检查；真正的坏文件照旧跳过，不为它拦住改名
            if (fileFormatVersionOf(info.strPath) > kFileFormatVersion) lst << tr("%1（文件是更新版本存的，未能检查）").arg(info.strName);
            continue;
        }
        if (doc.mapParams.contains(strKey)) { lst << info.strName; continue; }  // 20261031 ZJH 存着这个节点的参数：点名，看下一份
        // 20260925 ZJH P3 复查 R7：没存它的参数，但**别的节点引用了它**（判定 useNodes、规则字段、发送模板……）。
        // 改名之后切到这份配方，那些引用找不到它，判定每件 NG。节点类型取当前方案的流程（同一条流程，节点一样）；
        // 判据用 rewriteNodeRefs 试改一份拷贝——与改名时真正改写引用是同一套整词解析，「卡尺尺」不算引用「卡尺」
        const StationDef* pSt = m_solution.station(strStation);
        if (!pSt) continue;  // 20261031 ZJH 当前方案里没有这个工位：没法按节点类型探引用
        bool bReferenced = false;  // 20261031 ZJH 这份配方里是否有别的节点引用了它
        for (const FlowNode& n : pSt->flow.nodes) {  // 20261031 ZJH 逐个同工位的节点
            if (n.strName == strNode) continue;      // 20261031 ZJH 跳过要改名的节点本身
            // 20261031 ZJH 这个节点在那份配方里的参数
            const auto it = doc.mapParams.constFind(RecipeDoc::paramKey(strStation, n.strName));
            if (it == doc.mapParams.constEnd()) continue;  // 20261031 ZJH 那份配方没存它：不看
            abi::ParamSet probe = it.value();              // 20261031 ZJH 拷一份试改，不动原参数
            // 20261024 ZJH P2-a5（评审次要 1）：连线归方案——改名时方案里的连线一起改好了、所有配方共用；配方里写着的连线（老配方）合成时也不用。
            // 只看非连线的引用（发送模板、PLC 表、计算规则）：原先连线也算，配方里没写 imageFrom 的节点按规格缺省「图像源.image」被当成引用，改「图像源」名就误报
            QStringList lstHit = rewriteNodeRefs(n.strType, probe, NodeNameMap{{strNode, QStringLiteral("__probe__")}}, pRegistry);
            // 20261031 ZJH 连线键归方案，命中的连线键不算
            for (const QString& strConn : connectionKeysFor(n.strType)) lstHit.removeAll(strConn);
            if (!lstHit.isEmpty()) { bReferenced = true; break; }  // 20261031 ZJH 有非连线的引用命中：算引用了
        }
        if (bReferenced) lst << info.strName;                      // 20261031 ZJH 有引用：点名
    }
    return lst;  // 20261031 ZJH 交回要提醒的配方名
}

// 20261031 ZJH 存盘该落到哪个文件：当前方案路径优先，没有再用启动路径
QString solutionSavePath(const QString& strCurrentRecipePath, const QString& strStartupPath) {
    // 换型成功那一刻 RecipeManager 就把 m_strCurrentPath 换成了新那份，所以它非空时一定是最新的实情。
    // 注意不能写成"两者取非空的那个"就完事：顺序是有讲究的——**当前优先于启动**，
    // 反过来写会退化成今天这个 bug（启动路径几乎总是非空，当前那份就永远轮不到）
    if (!strCurrentRecipePath.isEmpty()) return strCurrentRecipePath;
    // 没有换型能力（没接 RecipeManager），或者起来之后一次型都没换过：启动时读的那份就是现在跑的那份
    return strStartupPath;   // 两个都空 = 内建缺省方案，返回空串让调用方落到 Solution::defaultPath()
}


// 20261031 ZJH 构造：记下方案引用与启动时的来源路径
RecipeManager::RecipeManager(Solution& solution, const QString& strCurrentPath, QObject* pParent)
    : QObject(pParent), m_solution(solution), m_strCurrentPath(strCurrentPath) {}

// 20261031 ZJH 注入换型要用的停机、装配、启动三件事
void RecipeManager::setAssembler(StopAllFn fnStop, BuildFn fnBuild, StartAllFn fnStart) {
    // 20260914 ZJH std::move 而不是拷贝：三个都是捕获了装配器引用的闭包，拷贝没有意义（同 RunWindow::setRunControl）
    m_fnStop = std::move(fnStop);
    m_fnBuild = std::move(fnBuild);  // 20261031 ZJH 按当前方案重建装配
    m_fnStart = std::move(fnStart);  // 20261031 ZJH 启动全部工位
}

// 20261031 ZJH 重扫方案目录：定号、写死号、更新号归属记录，最后发方案库变化信号
void RecipeManager::rescan(const QString& strDir) {
    m_lstScanErrors.clear();   // 20261031 ZJH 上一次的扫描问题清掉
    m_strRecipeDir = strDir;   // 20260922 ZJH 记下来：删除/另存要用它拼路径，免得调用方再传一遍
    // 20261015 ZJH Q13b 评审 A-C1 / B-C1：读本机的号归属记录（撞号时认原件、删掉的号不复用）。读不了就当没有记录（撞号的谁都不留），
    // 也不回写（不拿一份空的盖掉缺省 / 上次配方，A-M4）
    RecipeStartup st;              // 20261015 ZJH 本机配方配置（含号归属记录）
    bool bStoreOk = false;         // 20261015 ZJH 读成了才回写
    if (!m_strStartupStore.isEmpty()) {   // 20261015 ZJH 有配置文件的位置才读写
        QString strStErr;          // 20261015 ZJH 读不了的原因
        bStoreOk = readRecipeStartup(m_strStartupStore, &st, &strStErr);   // 20261015 ZJH 读配置（含号归属记录）
        if (!bStoreOk) QZ_LOGW("配方", QStringLiteral("配方配置读不了，按没有号归属记录处理、这次不回写：%1").arg(strStErr));   // 20261015 ZJH 读不了：留痕
    }
    m_vecRecipes = scanRecipes(strDir, &m_lstScanErrors, st.mapOwners);   // 20261015 ZJH 扫目录、按归属记录定号（撞号说明进扫描错误）
    // 20261015 ZJH Q13b-T1：自动分到的号当场写死进文件——号跟着文件走，增删改名都不再漂（PLC 按号换型，漂一个号就是换错配方）。
    // 写不进的那几份不进方案库：它的自动号下次可能变，宁可这一份暂时换不到，也不能让 PLC 按旧号换到别的文件上。撞号的那几份不写（临时号）
    QStringList lstFailedPaths;   // 20261015 ZJH 写不进的
    QStringList lstPinned;        // 20261015 ZJH 写成的（审计）
    QString strPinErr;            // 20261015 ZJH 写不进的说明
    if (!pinRecipeNumbers(m_vecRecipes, &strPinErr, &lstFailedPaths, &lstPinned)) {   // 20261015 ZJH 有写不进的
        m_lstScanErrors << tr("%1——这几份暂不进方案库（号没写死，PLC 按号换型会换错）").arg(strPinErr);   // 20261015 ZJH 点名
        m_vecRecipes.erase(std::remove_if(m_vecRecipes.begin(), m_vecRecipes.end(),   // 20261015 ZJH 剔除写不进的那几份
                                          [&lstFailedPaths](const RecipeInfo& info) { return lstFailedPaths.contains(info.strPath); }),   // 20261015 ZJH 按路径认
                           m_vecRecipes.end());   // 20261015 ZJH （续上一行）
    }
    for (RecipeInfo& info : m_vecRecipes) {   // 20261015 ZJH 逐条
        if (!info.bNoConflict) info.bExplicitNo = true;   // 20261015 ZJH 写死了的（留下来的）；撞号的仍是临时号
    }
    // 20261015 ZJH Q13b 评审 A-M10 / B-M7：固化编号是系统自己做的——记在「系统」头上（原来记在开机时的「未登录」或刚好在界面上的操作员名下）
    if (!lstPinned.isEmpty()) foundation::Audit::recordAs(QStringLiteral("系统"), QStringLiteral("配方编号固化"), QString(), lstPinned.join(QStringLiteral("、")));   // i18n: skip（审计）
    // 20261015 ZJH Q13b 评审 A-C1：更新号归属记录（变了才写；读不了的不写）
    if (bStoreOk) {
        const QMap<int, QString> mapOwners = updatedRecipeOwners(st.mapOwners, m_vecRecipes);   // 20261015 ZJH 本次扫描后的归属
        if (mapOwners != st.mapOwners) {   // 20261015 ZJH 变了才写
            st.mapOwners = mapOwners;   // 20261015 ZJH 换成新记录
            QString strWErr;   // 20261015 ZJH 写不下的原因（只记日志：下次扫描再写）
            if (!writeRecipeStartup(m_strStartupStore, st, &strWErr)) QZ_LOGW("配方", QStringLiteral("号归属记录没写下：%1").arg(strWErr));   // 20261015 ZJH 写不下：留痕
        }
    }
    // 20261015 ZJH Q13b：正在用的那一份刚被写了号，内存里的方案也要带上——老式整份方案存盘是整份重写（Solution::save 从 extra 起头），
    // 而开机那一份是在扫描写号**之前**读进内存的、extra 里没有 recipeNo：不补的话一存盘就把刚写死的号抹掉，下次扫描重新分号可能分到别的号。
    // 配方（.recipe.json）存盘先读原文件、保住原文件里的号，用不着补
    const bool bComposed = !m_solution.extra.value(QStringLiteral("flow")).toString().isEmpty();   // 20261015 ZJH 当前方案是不是配方合成的
    if (!bComposed && !m_strCurrentPath.isEmpty()) {                                                  // 20261015 ZJH 老式整份方案、且知道是哪个文件
        const QString strCur = QFileInfo(m_strCurrentPath).canonicalFilePath();                       // 20261015 ZJH 规范化路径（同一文件有多种写法）
        for (const RecipeInfo& info : m_vecRecipes) {                                                 // 20261015 ZJH 在方案库里找它
            if (strCur.isEmpty() || QFileInfo(info.strPath).canonicalFilePath() != strCur) continue;  // 20261015 ZJH 不是它（或当前文件已不在）
            if (info.bNoConflict) break;                                                              // 20261015 ZJH 撞号的临时号不写进内存（存盘会把它写进文件）
            if (m_solution.extra.value(QStringLiteral("recipeNo")).toInt(0) != info.nRecipeNo) {      // 20261015 ZJH 内存里的号与盘上不同（多半是没有）
                m_solution.extra.insert(QStringLiteral("recipeNo"), info.nRecipeNo);                  // 20261015 ZJH 补上（不算改动：盘上已经是这个号）
            }
            break;                                                                                    // 20261015 ZJH 找到就停
        }
    }
    emit catalogChanged();   // 20261015 ZJH 方案库变了（配方数推给控制块、界面重填）
}

QString RecipeManager::defaultRecipeFile() const {   // 20261015 ZJH 见头文件
    if (m_strStartupStore.isEmpty()) return QString();   // 20261015 ZJH 没给配置位置：没设
    RecipeStartup st;   // 20261015 ZJH 本机配方配置
    QString strErr;   // 20261015 ZJH 原因
    if (!readRecipeStartup(m_strStartupStore, &st, &strErr)) return QString();   // 20261015 ZJH 读不了当没设（开机那条路另报）
    return st.strDefaultFile;   // 20261015 ZJH 缺省配方的文件名（没设 = 空）
}

bool RecipeManager::setDefaultRecipe(const QString& strPath, QString* pErr) {   // 20261015 ZJH 见头文件
    if (m_strStartupStore.isEmpty()) {   // 20261015 ZJH 没给配置位置
        if (pErr) *pErr = tr("本机没有配方启动配置的位置，缺省配方记不下");   // 20261015 ZJH 组合根没给（用例 / 无头）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    RecipeStartup st;   // 20261015 ZJH 现有配置（改缺省这一项，别的原样写回）
    QString strErr;     // 20261015 ZJH 读不了的原因
    if (!readRecipeStartup(m_strStartupStore, &st, &strErr)) {   // 20261015 ZJH 读不了
        // 20261015 ZJH Q13b 评审 A-M4：读不了（坏了、被占用）不改——原来当成没设、只带缺省一项写回，上次配方与号归属记录一起被抹掉
        if (pErr) *pErr = tr("配方启动配置读不了，没改：%1").arg(strErr);
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    const QString strBefore = st.strDefaultFile;   // 20261015 ZJH 原来的缺省（审计的「从」）
    st.strDefaultFile = strPath.isEmpty() ? QString() : QFileInfo(strPath).fileName();   // 20261015 ZJH 空 = 取消缺省
    if (!writeRecipeStartup(m_strStartupStore, st, pErr)) return false;   // 20261015 ZJH 写不下：原因已在 pErr
    foundation::Audit::record(QStringLiteral("设缺省配方"), strBefore, st.strDefaultFile);   // i18n: skip（审计）
    return true;   // 20261015 ZJH 改成了
}

int RecipeManager::recipeCount() const {   // 20261015 ZJH 见头文件
    int nCount = 0;   // 20261015 ZJH PLC 换得到的条数
    for (const RecipeInfo& info : m_vecRecipes) {   // 20261015 ZJH 逐条
        if (!info.bNoConflict) ++nCount;   // 20261015 ZJH Q13b 评审 A-C1：撞号的临时号不算
    }
    return nCount;   // 20261015 ZJH 报给 PLC 的 NumberOfRecipes
}

// 20261031 ZJH 当前方案在方案库里的编号，查不到返回 0
int RecipeManager::currentRecipeNo() const {
    // 20260914 ZJH 按路径在表里反查。用 QFileInfo 规范化两边再比：一边可能是命令行给的相对路径，
    // 另一边是扫目录得到的绝对路径，直接比字符串会把同一份方案认成两份
    const QString strMine = QFileInfo(m_strCurrentPath).canonicalFilePath();
    if (strMine.isEmpty()) return 0;   // 内建缺省方案（没有文件），或者文件已经不在了
    for (const RecipeInfo& info : m_vecRecipes) {  // 20261031 ZJH 逐条比规范化路径
        if (QFileInfo(info.strPath).canonicalFilePath() == strMine) return info.nRecipeNo;  // 20261031 ZJH 找到当前那份：交回它的编号
    }
    return 0;  // 20261031 ZJH 不在方案库里
}

int RecipeManager::currentPlcRecipeNo() const {   // 20261015 ZJH 见头文件
    const int nNo = currentRecipeNo();                     // 20261015 ZJH 界面用的号（撞号的是临时号）
    return plcRecipeNoUsable(nNo) ? nNo : 0;               // 20261015 ZJH Q13b 评审 A-C1：临时号不报给 PLC
}

bool RecipeManager::plcRecipeNoUsable(int nRecipeNo) const {   // 20261015 ZJH 见头文件
    const int nIdx = indexOfRecipeNo(m_vecRecipes, nRecipeNo);   // 20261015 ZJH 在方案库里找
    return nIdx >= 0 && !m_vecRecipes[nIdx].bNoConflict;         // 20261015 ZJH 在、且不是撞号的临时号
}

bool RecipeManager::renumberRecipe(const QString& strPath, QString* pErr) {   // 20261015 ZJH 见头文件
    // 20261015 ZJH 只收撞号的那几份：别的配方改号会让 PLC 型号表对不上
    const QString strTarget = QFileInfo(strPath).canonicalFilePath();   // 20261015 ZJH 规范化路径
    const RecipeInfo* pInfo = nullptr;                                  // 20261015 ZJH 方案库里的那一条
    for (const RecipeInfo& info : m_vecRecipes) {   // 20261015 ZJH 逐条
        if (!strTarget.isEmpty() && QFileInfo(info.strPath).canonicalFilePath() == strTarget) pInfo = &info;   // 20261015 ZJH 找到那一条
    }
    if (!pInfo || !pInfo->bNoConflict) {   // 20261015 ZJH 不在方案库里、或者没撞号
        if (pErr) *pErr = tr("只给编号冲突的配方重新分号（别的配方改号会让 PLC 的型号表对不上）");   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    const int nClaimed = pInfo->nClaimedNo;   // 20261015 ZJH 它文件里原来写的号（审计的「从」）
    if (!clearRecipeNumber(strPath, pErr)) return false;   // 20261015 ZJH 去掉文件里的号（失败原因已在 pErr）
    rescan(m_strRecipeDir);                                 // 20261015 ZJH 重扫：按新文件分号并写死
    const QString strFile = QFileInfo(strPath).fileName();  // 20261015 ZJH 文件名
    int nNew = 0;                                           // 20261015 ZJH 分到的新号（写不进就不在方案库里：0）
    for (const RecipeInfo& info : m_vecRecipes) {   // 20261015 ZJH 逐条
        if (QString::compare(QFileInfo(info.strPath).fileName(), strFile, Qt::CaseInsensitive) == 0) nNew = info.nRecipeNo;   // 20261015 ZJH 按文件名认（不分大小写）
    }
    foundation::Audit::record(QStringLiteral("配方重新分号"), QStringLiteral("%1 号 %2").arg(nClaimed).arg(strFile),   // i18n: skip（审计）
                              nNew > 0 ? QStringLiteral("%1 号").arg(nNew) : QStringLiteral("（没写进，暂不进方案库）"));   // i18n: skip（审计）
    return true;   // 20261015 ZJH 改了（写不进的那种已在扫描错误里点名）
}

// 20261031 ZJH 按型号换型：查号找路径，再走公共编排
bool RecipeManager::switchTo(int nRecipeNo, QString* pErr, UnsavedPolicy policy) {
    m_eLastFailure = SwitchFailure::None;   // 20261015 ZJH Q13b-T2：这一次的结论从头算
    m_bLastRollbackOk = true;   // 20261015 ZJH 没回滚 = 真
    const int nIdx = indexOfRecipeNo(m_vecRecipes, nRecipeNo);  // 20261031 ZJH 按号找方案库下标
    if (nIdx < 0) {             // 20261031 ZJH 没有这个号
        m_eLastFailure = SwitchFailure::Unknown;   // 20261015 ZJH 号不在方案库里
        // 20260914 ZJH 找不到这个号：**就地失败**，一个字都不动。这条是给 PLC 送来一个不存在的型号
        // 留的——那时候机器绝不能"猜一个最接近的"或者退到第一份配方开跑，那是会流出不良品的失败方式
        if (pErr) *pErr = tr("没有 %1 号配方").arg(nRecipeNo);   // 20261102 ZJH 第 1 刀 P1d：换型按号换的是配方（原写「方案」）
        return false;  // 20261031 ZJH 没换
    }
    return switchToPath(m_vecRecipes[nIdx].strPath, pErr, policy);  // 20261031 ZJH 找到路径，走公共编排
}

// 20261031 ZJH 按路径换型（「打开」入口），编排同按号换
bool RecipeManager::openPath(const QString& strPath, QString* pErr, UnsavedPolicy policy) {
    return switchToPath(strPath, pErr, policy);  // 20261031 ZJH 直接走公共编排
}

// 20261031 ZJH 换型确认窗的正文：从哪到哪、流程、会不会停线、是否先存
QString recipeSwitchPrompt(const QString& strFromLabel, const QString& strToLabel,
                           const QString& strToFlow, bool bUnsaved, bool bRunning, const QStringList& lstUntrained) {
    // 20260925 ZJH 第一行说"从哪到哪"：换错配方的代价是拿错参数测一整批件，这一行必须一眼能核对
    QString strText = QCoreApplication::translate("RecipeManager", "从「%1」切换到「%2」").arg(strFromLabel, strToLabel);
    // 流程名只在有的时候写：老的整份方案没有流程这一层，写一个空的「流程「」」只会让人疑惑
    if (!strToFlow.isEmpty()) strText += QCoreApplication::translate("RecipeManager", "（流程「%1」）").arg(strToFlow);
    // 20261015 ZJH Q13a-T3：换型保持原运行态——在跑的停线换、换完重新启动；停着的换完仍停着（原来停着换也会被拉起来）
    strText += bRunning ? QCoreApplication::translate("RecipeManager", "。\n\n切换期间会停线，切完自动重新启动。")
                        : QCoreApplication::translate("RecipeManager", "。\n\n产线停着：切完仍停着，要生产时再点「启动」。");
    // 20260925 ZJH 有未存改动时明说"先存进当前这份"——点名是**当前**这份，
    // 用户才知道改动不会跟着带进新配方、也不会丢
    if (bUnsaved) {
        // 20261031 ZJH 有未存改动：说明会先存进当前这份
        strText += QCoreApplication::translate("RecipeManager", "\n\n当前配方有未存的改动，会先保存到「%1」再切换。").arg(strFromLabel);
    }
    // 20261102 ZJH 第 1 刀 A10（docs/界面与原型操作对照-2026-11-02.md）：目标配方里有没训练的模板工具——切完要么自动重启（在跑），
    // 要么等人点启动（停着），这两种都会一开线就一直判 NG；顶栏「启动」那道 P4-6 确认拦不到「切完自动重启」，所以在这里先说
    if (!lstUntrained.isEmpty()) {
        constexpr int kShowMax = 6;   // 20261102 ZJH 点名最多几个（多了框被撑高；同开线前那个框）
        QString strList = QStringList(lstUntrained.mid(0, kShowMax)).join(QCoreApplication::translate("RecipeManager", "、"));   // 20261102 ZJH 点名的几个
        // 20261102 ZJH 多了说一共几个
        if (lstUntrained.size() > kShowMax) strList = QCoreApplication::translate("RecipeManager", "%1 等 %2 个").arg(strList).arg(lstUntrained.size());
        // 20261102 ZJH 在跑：说切完自动重启后会一直判 NG；停着：说启动前先训练
        strText += bRunning ? QCoreApplication::translate("RecipeManager", "\n\n目标配方里这些工具还没训练：%1。切完自动重新启动后会一直判 NG——要么先去训练，要么仍然切换。").arg(strList)
                            : QCoreApplication::translate("RecipeManager", "\n\n目标配方里这些工具还没训练：%1。启动前先去训练，不然会一直判 NG。").arg(strList);
    }
    return strText;  // 20261031 ZJH 交回正文
}

namespace {   // 20261029 ZJH 全仓审核 A2-14：查资产目录还有没有人引用（只在本文件用）

// 20261029 ZJH 一个 JSON 值里有没有引用 strRel（"assets/<名>"）本身或它下面的路径。值是一串 JSON（多模板清单）时解开再看（同另存为改写路径的口径）；
// 反斜杠当斜杠、不分大小写（Windows 文件名不分）
bool jsonRefersToAsset(const QJsonValue& v, const QString& strRel) {   // 20261029 ZJH 见上
    if (v.isString()) {   // 20261029 ZJH 字符串：本身是路径，或是一串 JSON
        const QString s = QString(v.toString()).replace(QLatin1Char('\\'), QLatin1Char('/'));   // 20261029 ZJH 统一成斜杠
        if (s.compare(strRel, Qt::CaseInsensitive) == 0 || s.startsWith(strRel + QLatin1Char('/'), Qt::CaseInsensitive)) return true;   // 20261029 ZJH 目录本身或其下
        const QByteArray raw = s.trimmed().toUtf8();   // 20261029 ZJH 看看是不是一串 JSON
        if (raw.isEmpty() || (raw.front() != '[' && raw.front() != '{')) return false;   // 20261029 ZJH 普通文本：没引用
        QJsonParseError perr{};   // 20261029 ZJH 解析结果
        const QJsonDocument jd = QJsonDocument::fromJson(raw, &perr);   // 20261029 ZJH 解开
        if (perr.error != QJsonParseError::NoError) return false;       // 20261029 ZJH 解不开：普通文本
        return jsonRefersToAsset(jd.isArray() ? QJsonValue(jd.array()) : QJsonValue(jd.object()), strRel);   // 20261029 ZJH 递归看里面
    }
    if (v.isArray()) {   // 20261029 ZJH 数组：逐项
        for (const QJsonValue& x : v.toArray()) {   // 20261029 ZJH 逐项
            if (jsonRefersToAsset(x, strRel)) return true;   // 20261029 ZJH 有一项引用就算
        }
        return false;   // 20261029 ZJH 都没有
    }
    if (v.isObject()) {   // 20261029 ZJH 对象：逐个值
        const QJsonObject o = v.toObject();   // 20261029 ZJH 取出对象
        for (auto it = o.constBegin(); it != o.constEnd(); ++it) {   // 20261029 ZJH 逐个键
            if (jsonRefersToAsset(it.value(), strRel)) return true;   // 20261029 ZJH 有一个值引用就算
        }
        return false;   // 20261029 ZJH 都没有
    }
    return false;   // 20261029 ZJH 数、布尔、空：不是路径
}

// 20261029 ZJH 一个文件里有没有引用 strRel。读不开当作在用（宁可多拦一次另存为，也不能把别人在用的挪走）；
// 解析不了的按原文找（JSON 里的斜杠可能写成 \/）
bool fileRefersToAsset(const QString& strPath, const QString& strRel) {   // 20261029 ZJH 见上
    QFile f(strPath);                                    // 20261029 ZJH 要查的文件
    if (!f.open(QIODevice::ReadOnly)) return true;       // 20261029 ZJH 读不开：当作在用
    const QByteArray ba = f.readAll();                   // 20261029 ZJH 全部内容
    QJsonParseError perr{};                              // 20261029 ZJH 解析结果
    const QJsonDocument doc = QJsonDocument::fromJson(ba, &perr);   // 20261029 ZJH 按 JSON 解
    if (perr.error == QJsonParseError::NoError) {        // 20261029 ZJH 解得开：逐个值看
        return jsonRefersToAsset(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), strRel);   // 20261029 ZJH 交回有没有引用
    }
    const QString strText = QString::fromUtf8(ba).replace(QStringLiteral("\\/"), QStringLiteral("/"));   // 20261029 ZJH 解不开：按原文
    return strText.contains(strRel + QLatin1Char('/'), Qt::CaseInsensitive) || strText.contains(strRel + QLatin1Char('"'), Qt::CaseInsensitive)   // 20261029 ZJH 原文里找
        || strText.contains(strRel + QStringLiteral("\\\""), Qt::CaseInsensitive);   // 20261029 ZJH 目录下的路径，或目录本身（后面跟引号 / 转义引号）
}

}   // namespace

QStringList RecipeManager::assetDirUsers(const QString& strAssetRel) const {   // 20261029 ZJH 见头文件
    QStringList lstUsers;   // 20261029 ZJH 引用它的（文件名，去重）
    // 20261029 ZJH 内存里的当前方案先看：可能有还没存盘的引用（刚训练过）
    if (jsonRefersToAsset(QJsonValue(m_solution.toJson()), strAssetRel)) {   // 20261029 ZJH 当前方案引用了
        lstUsers << (m_strCurrentPath.isEmpty() ? m_solution.strName : QFileInfo(m_strCurrentPath).fileName());   // 20261029 ZJH 有文件写文件名，没有写方案名
    }
    // 20261029 ZJH 方案目录里的 *.json（配方与老格式方案；.bak 不算）与 flows 下的流程文件（方案级工位的参数存在流程里，也可能指着它）
    QFileInfoList lstFiles = QDir(m_strRecipeDir).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);   // 20261029 ZJH 方案目录里的
    lstFiles << QDir(flowDirOf(m_strRecipeDir)).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);   // 20261029 ZJH 流程文件
    for (const QFileInfo& fi : lstFiles) {   // 20261029 ZJH 逐个文件
        if (lstUsers.contains(fi.fileName())) continue;   // 20261029 ZJH 已经点过名（当前方案的文件）
        if (fileRefersToAsset(fi.absoluteFilePath(), strAssetRel)) lstUsers << fi.fileName();   // 20261029 ZJH 引用了：点名
    }
    return lstUsers;   // 20261029 ZJH 交回（空 = 没人用）
}

// 20261031 ZJH 另存为新配方：写流程、抽参数、拷资产、写配方文件，资产拷不过去时整次退回
bool RecipeManager::saveAsRecipe(const QString& strNewName, QString* pErr, RecipeStart eStart, QString* pNewPath) {
    const QString strName = strNewName.trimmed();  // 20261031 ZJH 去掉首尾空白的配方名
    // 20261031 ZJH 名字空：拒
    if (strName.isEmpty()) { if (pErr) *pErr = tr("配方名不能是空的"); return false; }
    // 20261031 ZJH 没扫过方案目录：不知道写到哪
    if (m_strRecipeDir.isEmpty()) { if (pErr) *pErr = tr("还不知道方案目录在哪（没扫过）"); return false; }
    // 20261015 ZJH Q13b 评审 A-C2：开机配方装不上时退回的临时空方案不另存（它不是哪一份配方；写进流程文件会把「临时」标记带进去）
    // 20261024 ZJH P2-a2 评审 A-2：开机一份方案都没有时也是这块临时空方案，说法两种情形都对
    if (isBootFallback(m_solution)) { if (pErr) *pErr = tr("当前是临时空方案（开机配方没装上，或还没有打开方案）：先换到一份配方或新建方案再另存"); return false; }

    // 20260922 ZJH 配方名 → 能当文件名 / 目录名用的安全串（20261024 ZJH P2-a2：改用 RecipeDoc 的 safeRecipeFileStem，新建方案同一口径）
    const QString strStem = safeRecipeFileStem(strName);
    // 20261031 ZJH 新配方文件的完整路径
    const QString strTargetPath = m_strRecipeDir + QLatin1Char('/') + strStem + QStringLiteral(".recipe.json");
    // 20261031 ZJH 同名配方文件已在
    if (QFileInfo::exists(strTargetPath)) {
        // 20261031 ZJH 点名已有的那一份，请换名或先删
        if (pErr) *pErr = tr("已经有一份叫「%1」的配方了（%2）。换个名字，或者先把那一份删掉")
                              .arg(strName, QFileInfo(strTargetPath).fileName());
        return false;   // 20260922 ZJH **绝不覆盖**：另存为把别人覆盖掉是最坏的一种"顺手"
    }

    // 20260922 ZJH ① 先把流程落盘。当前跑的可能是一份**老的整份方案**（还没拆过），
    // 那就把它当流程写进 flows/ —— 这同时也是 P5「把当前方案拆成流程 + 配方」的实际做法。
    // 已经有同名流程文件时不覆盖：那份流程可能已经被别的配方依赖着，改它等于改所有配方
    const QString strFlowName = flowNameOf(m_solution);
    const QString strFlowDir = flowDirOf(m_strRecipeDir);      // 20261031 ZJH 配方目录下的流程目录
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(strFlowName);   // 20261029 ZJH 挪到建目录之前：下面两道检查都在写任何东西之前
    const bool bFlowExists = QFileInfo::exists(strFlowPath);   // 20261029 ZJH 盘上已有同名流程没有
    // 20261029 ZJH 全仓审核 A2-7：要写出**新**流程文件时先过流程名——自带的 t1_demo.json 名字里有 6 个「/」，mkpath 会在 flows 下开出嵌套子目录
    //（改工位名时 otherFlowsHaveStation 只扫顶层，看不见它，资产被「搬」走）；带「:」在 Windows 上写成 NTFS 备用数据流。
    // 已经在盘上的（升级前写出来的那份）不拦：只拦写出新文件
    if (!bFlowExists) {   // 20261029 ZJH 要写的是新流程文件：过流程名
        if (const QString strWhy = flowNameProblem(strFlowName); !strWhy.isEmpty()) {   // 20261029 ZJH 当不了文件名
            if (pErr) *pErr = tr("没有另存为配方：%1。先给当前方案改个名再另存").arg(strWhy);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
    }
    // 20261029 ZJH 全仓审核 A2-6（重要）：当前是**老的整份方案**（不是合成产物）而盘上已有同名流程——原来不问来历：不脏就沿用、脏了就覆盖。
    // 那份流程可能是这份方案以前的拓扑（之后加的节点合成时被当成「流程里已不存在」丢掉，新配方少一步检测），
    // 也可能是另一份同名方案写的（资源管理器里拷一份就同名；覆盖了，挂在它上面的配方全换成这份的拓扑）。
    // 先比两边的拓扑（口径见 sameFlowTopology：工位、节点名与类型、连线、群组）：一致才算「这份方案的那条流程」，照原规则沿用 / 脏则写回；
    // 不一致、或读不出来没法比，都拒绝并请用户改名（新建方案遇同名流程也是拒，NewSolution writeNewSolutionWith）。
    // 合成产物引用的流程就是它自己的那条，不比
    if (bFlowExists && !isRecipeLayered(m_solution)) {   // 20261029 ZJH 老的整份方案 + 盘上已有同名流程：先比拓扑
        Solution flowOnDisk;   // 20261029 ZJH 盘上那份流程
        QString strLoadErr;    // 20261029 ZJH 读不出的原因
        if (!flowOnDisk.load(strFlowPath, &strLoadErr)) {   // 20261029 ZJH 读不出（坏了、更新版本存的）：没法确认是不是自己的
            if (pErr) *pErr = tr("盘上已有同名流程文件 %1，但读不了（%2），没法确认它是不是这份方案的，没有另存：先给当前方案改个名再另存").arg(strFlowPath, strLoadErr);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
        if (!sameFlowTopology(flowOnDisk, m_solution)) {   // 20261029 ZJH 拓扑对不上：旧版的或别的方案的
            // 20261031 ZJH 拓扑对不上：说清原因与出路
            if (pErr) *pErr = tr("盘上已有同名流程「%1」，但它的结构（工位、节点、连线、群组）与当前方案不同——可能是这份方案以前的拓扑，或是另一份同名方案的。"
                                 "沿用会让新配方少节点、覆盖会改掉挂在它上面的配方，所以没有另存：先给当前方案改个名再另存").arg(strFlowName);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
    }
    // 20261029 ZJH 全仓审核 A2-14（主控复核改法：不删）：新配方的资产目录 assets/<名>。删配方不碰 assets（见头文件），删掉的同名配方会留下它——
    // 原来 relocate 遇「源不在、目标已在」直接指过去，新配方静默用上旧产品的模型。现在写任何东西之前：
    //   ① 扫方案目录里的其它配方 / 老格式方案、flows 下的流程文件与内存里的当前方案：谁还引用 assets/<名> 或其下的文件，就拒绝另存为、一个文件都不动
    //     （资源管理器里拷的那份配方 assetDir 还是 assets/<名>；删它的残留就是删别人在用的模型）；
    //   ② 没人引用也不删：整个挪成 assets/<名>.残留-<时间>（同盘改名），挪不动就拒绝另存为；记日志与审计写明挪到哪了
    const QString strAssetRel = QStringLiteral("assets/") + strStem;   // 20261029 ZJH 挪到这里：引用检查与挪开都要用（原来在下面抽参数时才定）
    const QStringList lstAssetUsers = assetDirUsers(strAssetRel);       // 20261029 ZJH 还引用它的配方 / 流程（文件名）
    if (!lstAssetUsers.isEmpty()) {   // 20261029 ZJH 有人在用：拒绝
        if (pErr) *pErr = tr("没有另存为配方：%1 还被 %2 用着，请换个配方名").arg(strAssetRel, lstAssetUsers.join(tr("、")));   // 20261029 ZJH 点名谁在用、给出路
        return false;   // 20261029 ZJH 一个字节都没写
    }
    const QString strAssetAbs = m_strRecipeDir + QLatin1Char('/') + strAssetRel;   // 20261029 ZJH 资产目录的绝对路径
    const QFileInfo fiStale(strAssetAbs);                                          // 20261029 ZJH 那个位置上现在有没有东西
    if (fiStale.exists() || fiStale.isSymLink() || fiStale.isJunction()) {   // 20261029 ZJH 有残留（悬空的链接 / 联接点也算）：整个挪开
        const QString strMovedRel = strAssetRel + QStringLiteral(".残留-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss"));   // i18n: skip（目录名是数据）
        // 20261029 ZJH 同盘改名：目录连同里面的联接点原样挪走，不进去删任何东西
        if (!QDir().rename(strAssetAbs, m_strRecipeDir + QLatin1Char('/') + strMovedRel)) {   // 20261029 ZJH 挪不动（被占用、同名已在）
            if (pErr) *pErr = tr("没有另存为配方：%1 里有删掉的同名配方留下的旧文件，挪不到 %2（可能被别的程序占用）。请换个配方名，或关掉占用的程序再试").arg(strAssetRel, strMovedRel);   // 20261029 ZJH 说清原因与出路
            return false;   // 20261029 ZJH 一个字节都没写
        }
        QZ_LOGW("配方", QStringLiteral("另存为配方「%1」：%2 是删掉的同名配方留下的、没有配方引用，已挪到 %3").arg(strName, strAssetRel, strMovedRel));   // 20261029 ZJH 留痕
        foundation::Audit::record(QStringLiteral("挪走残留资产"), strAssetRel, strMovedRel);   // i18n: skip（审计照旧中文）
    }
    QString strDirErr;  // 20261031 ZJH 建流程目录失败的原因
    if (!foundation::Paths::ensureDir(strFlowDir, &strDirErr)) {  // 20261031 ZJH 流程目录不在就建
        if (pErr) *pErr = tr("建不了流程目录 %1：%2").arg(strFlowDir, strDirErr);  // 20261031 ZJH 说清建不了的目录与原因
        return false;   // 20261031 ZJH 一个字节都没写
    }
    // 20260925 ZJH P1 复查 R2：**方案有未存改动时，已存在的流程文件也要写回**。
    // 原先流程文件在就不写，于是「应用到运行」过的拓扑、标定路径、节点的输出配置这些**流程层**改动，
    // 在另存为之后既不在新配方里（它只收参数）、也不在流程文件里；接着「切过去」又刻意跳过存盘
    //（AlreadyForked，免得把参数写回旧配方）——三处都没有，静默丢失。
    // 写回流程文件正是正常存盘（saveSolutionFile）一直在做的事：流程改了，所有配方就该一起跟着改，这是配方层的本意。
    // 旧配方的**参数文件**照旧不碰——那才是「保留旧配方」要护住的东西
    if (!bFlowExists || m_solution.isDirty()) {   // 20261029 ZJH 全仓审核 A2-6：走到这里，已在的那份一定是这份方案的（老方案比过拓扑；合成产物引用的就是它）
        Solution flow = flowDocOf(m_solution, strFlowName);   // 20261024 ZJH P2-a5：写流程文件同一出口（摘配方独有的键与「尚未设定」标记）
        QString strSaveErr;                       // 20261031 ZJH 流程写不成的原因
        if (!flow.save(strFlowPath, &strSaveErr)) {           // 20261031 ZJH 写流程文件
            if (pErr) *pErr = tr("流程存不下来（%1）：%2").arg(strFlowPath, strSaveErr);  // 20261031 ZJH 说清流程为什么存不下来
            return false;  // 20261031 ZJH 没另存成
        }
    }

    // 20260922 ZJH ② 抽出全量参数
    RecipeDoc doc = extractRecipe(m_solution, strFlowName, strName);
    // 20261024 ZJH P2-a4：全部用缺省——一个参数都不写（合成时按规格缺省、标「本配方尚未设定」）；下面拷资产那段也就没东西可拷
    if (eStart == RecipeStart::AllDefaults) doc.mapParams.clear();
    doc.strAssetDir = strAssetRel;   // 20261029 ZJH 全仓审核 A2-14：strAssetRel 挪到上面定（引用检查与挪开残留要先用）

    // 20260922 ZJH ③ **资产拷一份并改写路径**。这一步不能省：不拷的话新旧两份配方指着同一批
    // 模型文件，在新配方上重训模板会把旧配方弄坏——而「切回旧配方也能生产旧型号」正是用户提这件事的初衷。
    //
    // 判据用「字符串值以 assets/ 开头」而不是「参数类型是 File」：本类拿不到 ToolRegistry
    // （它刻意不认识那些东西，见类头注释），而 `assets/...` 这个前缀就是全项目存资产路径的约定——
    // abi::resolveRecipePath 消费的正是它。漏判的代价只是少拷一个文件（新配方仍指着老文件），
    // 误判的代价是多拷一个文件，两边都不致命；而拖进整个注册表会让这一层没法单测
    QStringList lstCopyFailed;
    // 20261029 ZJH 审核 P3c（P2a2 报）：「源在、目标已在」挪开残留之后照样走得到——同一份资产被引用两次（多模板节点的平键 refImage / maskFile 就是它所属那份模板的镜像，
    // 20261029 ZJH 清单串里还有一份；两个节点共用一张掩模也是）：第一次拷了过去，第二次 QFile::copy 见目标已在就失败，那一处照旧指着旧配方的文件、只给一句提醒
    // 20261029 ZJH （参数键按名字排：平键先改写对，清单里那份指回旧文件——正是下面「最阴」那条缺陷换了个样子）。现在：
    // 20261029 ZJH   ① 同一个源（规范化、不分大小写：Windows 文件名不分）只搬一次，再遇到给第一次的结果；
    // 20261029 ZJH   ② 真拷不成（源被别的程序独占、磁盘满）= 整次另存为失败并退回：删这次拷出来的文件与建出来的目录、这次新写的流程文件，配方文件不写；
    // 20261029 ZJH   ③ 源是目录：本函数只拷文件——照旧不拷、指着原目录，结尾提醒（参数面板「浏览…」写的是绝对路径，assets 下的相对目录只有手敲才会出现）
    QHash<QString, QString> mapRelocated;   // 20261029 ZJH 这一次已经搬过的源（规范化小写）→ 交回过的路径
    QStringList lstMadeFiles;               // 20261029 ZJH 这一次（可能）写出来的资产文件：退回时删
    QStringList lstMadeDirs;                // 20261029 ZJH 这一次给资产建过的目录：退回时空了就删
    QStringList lstDirsNotCopied;           // 20261029 ZJH 源是目录、没拷的（只提醒）

    // 20260922 ZJH 把一条 `assets/...` 相对路径搬到新配方目录下，并返回新路径。
    // 搬不动时返回**原路径**并记进 lstCopyFailed——宁可让新配方继续指着老文件（还能跑），
    // 也不能改成一个不存在的新路径（那一跑就报文件缺失）
    // 20261029 ZJH 审核 P3c：搬不动的现在整次另存为失败（见上 ②），返回原路径只是让这一轮走完、好一次报全
    auto relocateOnce = [&](const QString& strOldRel) -> QString {
        const QString strTail = strOldRel.mid(static_cast<int>(qstrlen("assets/")));  // 20261031 ZJH 去掉前缀后的相对路径
        const QString strNewRel = strAssetRel + QLatin1Char('/') + strTail;           // 20261031 ZJH 新配方资产目录下的对应路径
        const QString strSrc = m_strRecipeDir + QLatin1Char('/') + strOldRel;         // 20261031 ZJH 源文件的绝对路径
        const QString strDst = m_strRecipeDir + QLatin1Char('/') + strNewRel;         // 20261031 ZJH 目标的绝对路径
        // 20261029 ZJH 审核 P3c ③：源是目录——本函数只会拷文件：照旧不拷、指着原目录，结尾提醒
        if (QFileInfo(strSrc).isDir()) {
            lstDirsNotCopied << strTail;   // 20261029 ZJH 记下（结尾提醒）
            return strOldRel;              // 20261029 ZJH 照旧指着原目录
        }
        // 源文件不在就只改路径不拷（还没训练过的节点很正常，参数里先写着路径而已）。
        // 这时新配方指向一个同样不存在的新路径，训练时会自己建出来——比指回老路径安全
        if (QFileInfo::exists(strSrc)) {
            QString strMkErr;           // 20261031 ZJH 建目录失败的原因
            const QString strDstDir = QFileInfo(strDst).absolutePath();   // 20261029 ZJH 目标所在目录
            lstMadeDirs << strDstDir;   // 20261029 ZJH 审核 P3c：先记（建了一半失败也要收；不在的 rmdir 什么都不做）
            if (!foundation::Paths::ensureDir(strDstDir, &strMkErr)) {   // 20261029 ZJH 建不了目标目录：算拷不成
                lstCopyFailed << strTail;  // 20261031 ZJH 记下拷不成的
                return strOldRel;          // 20261031 ZJH 交回原路径，让这一轮走完好一次报全
            }
            lstMadeFiles << strDst;     // 20261029 ZJH 审核 P3c：拷之前就记（拷了一半失败也要删；它此前一定不在：资产目录是这次新建的、同一个源只搬一次）
            if (!QFile::copy(strSrc, strDst)) { lstCopyFailed << strTail; return strOldRel; }  // 20261031 ZJH 拷不成也记下、交回原路径
        }
        // 20261029 ZJH 全仓审核 A2-14：「源不在、目标已在」不会再出现——新配方的资产目录里原有的残留，上面写流程之前已整个挪开（或因被引用拒绝了另存为）
        return strNewRel;
    };
    // 20261029 ZJH 审核 P3c ①：同一个源只搬一次——再遇到直接给第一次的结果（第二次拷必撞「目标已在」）
    auto relocate = [&](const QString& strOldRel) -> QString {
        const QString strKey = QDir::cleanPath(strOldRel).toCaseFolded();   // 20261029 ZJH 同一个源的认法（规范化、不分大小写）
        const auto it = mapRelocated.constFind(strKey);                      // 20261029 ZJH 搬过没有
        if (it != mapRelocated.constEnd()) return it.value();                // 20261029 ZJH 搬过：给同一个结果
        const QString strRet = relocateOnce(strOldRel);                      // 20261029 ZJH 第一次：真搬
        mapRelocated.insert(strKey, strRet);                                 // 20261029 ZJH 记下
        return strRet;                                                       // 20261029 ZJH 交回
    };

    // 20260922 ZJH **递归走进 JSON 里去找资产路径**（复审查出来的真缺陷）。
    // 只看顶层字符串是不够的：多模板的 `templates` 参数值是一串 **JSON 数组**
    // （形如 [{"name":"A","refImage":"assets/工位1/定位.A.ref.png","maskFile":...},...]），
    // 它以 '[' 开头，startsWith("assets/") 一判就是假，于是**整串被跳过**——
    // 新配方的模板清单仍指着旧配方的文件，而平键 refImage 却被正确改写了。
    // 后果最阴的地方在这里：属性表上看路径是新的、像是拷好了，实际跑的清单全指着老目录，
    // **用户唯一能察觉的线索反而在骗他**。在旧配方上重训一次模板，新配方跟着一起变。
    std::function<QJsonValue(const QJsonValue&, bool*)> walk =
        [&](const QJsonValue& v, bool* pChanged) -> QJsonValue {
        if (v.isString()) {  // 20261031 ZJH 字符串：可能是资产路径
            const QString s = v.toString();  // 20261031 ZJH 字符串值
            if (!s.startsWith(QStringLiteral("assets/"))) {
                // 20261105 ZJH P6 评审：嵌套里「值是一串 JSON」的（定位暂存里形状匹配的多模板清单）也解开改写——同下面 ③ 那条；解不出 = 普通文本原样
                const QByteArray rawIn = s.trimmed().toUtf8();
                if (rawIn.isEmpty() || (rawIn.front() != '[' && rawIn.front() != '{')) return v;
                QJsonParseError perrIn{};
                const QJsonDocument jdIn = QJsonDocument::fromJson(rawIn, &perrIn);
                if (perrIn.error != QJsonParseError::NoError) return v;
                bool bInner = false;   // 20261105 ZJH 里面有没有路径被改写
                const QJsonValue outIn = walk(jdIn.isArray() ? QJsonValue(jdIn.array()) : QJsonValue(jdIn.object()), &bInner);
                if (!bInner) return v;
                *pChanged = true;
                return QJsonValue(QString::fromUtf8((outIn.isArray() ? QJsonDocument(outIn.toArray()) : QJsonDocument(outIn.toObject())).toJson(QJsonDocument::Compact)));
            }
            const QString strNew = relocate(s);                      // 20261031 ZJH 搬过去，拿到新路径
            if (strNew != s) *pChanged = true;                       // 20261031 ZJH 路径变了：告诉调用方要写回
            return QJsonValue(strNew);  // 20261031 ZJH 交回新路径
        }
        if (v.isArray()) {              // 20261031 ZJH 数组：逐个元素递归
            QJsonArray arr = v.toArray();  // 20261031 ZJH 拷一份来改
            // 20261031 ZJH 每个元素递归改写
            for (int i = 0; i < arr.size(); ++i) arr.replace(i, walk(arr.at(i), pChanged));
            return arr;                    // 20261031 ZJH 交回改写后的数组
        }
        if (v.isObject()) {                // 20261031 ZJH 对象：逐个值递归
            QJsonObject o = v.toObject();  // 20261031 ZJH 拷一份来改
            // 20261031 ZJH 每个键的值递归改写
            for (const QString& k : o.keys()) o.insert(k, walk(o.value(k), pChanged));
            return o;                      // 20261031 ZJH 交回改写后的对象
        }
        return v;  // 20261031 ZJH 数字、布尔等：原样
    };

    for (auto it = doc.mapParams.begin(); it != doc.mapParams.end(); ++it) {  // 20261031 ZJH 逐个节点的参数集
        abi::ParamSet& params = it.value();  // 20261031 ZJH 直接改这份参数集
        for (const QString& strKey : params.keys()) {  // 20261031 ZJH 逐个参数键
            // 20261027 ZJH A3（计划 §3 Q8、设计 2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-7）：AI 工具的交付包目录（modelDir 键）不照抄——
            // 模型按配方训（不同尺寸的样本混训会互相污染），新配方的 AI 工具显示「本配方还没有模型」；区域与阈值照抄。样本目录不被参数引用，本来就不拷。
            // 同下面「assets/ 前缀」那条：按键名的约定判，本类不认识工具类型
            if (strKey == QLatin1String("modelDir") || strKey == QLatin1String("prevModelDir")) {   // 20261027 ZJH A4-5：上一版也不照抄
                params.set(strKey, QString());  // 20261031 ZJH 清空：新配方的 AI 工具没有模型
                continue;
            }
            const QVariant var = params.value(strKey);  // 20261031 ZJH 这个键的值

            // ① Roi 之类的结构化参数：值是 QVariantMap，里面也可能藏着路径
            if (var.typeId() == QMetaType::QVariantMap) {
                bool bChanged = false;  // 20261031 ZJH 有没有路径被改写
                // 20261031 ZJH 转成 JSON 递归改写
                const QJsonValue out = walk(QJsonObject::fromVariantMap(var.toMap()), &bChanged);
                if (bChanged) params.set(strKey, out.toObject().toVariantMap());  // 20261031 ZJH 改过才写回
                continue;
            }
            if (var.typeId() != QMetaType::QString) continue;                     // 20261031 ZJH 不是字符串：没有路径可改

            const QString strOld = var.toString();  // 20261031 ZJH 字符串值
            // ② 最常见的一种：整个值就是一条路径
            if (strOld.startsWith(QStringLiteral("assets/"))) {
                params.set(strKey, relocate(strOld));  // 20261031 ZJH 整串就是资产路径：搬过去
                continue;
            }
            // ③ 值本身是一串 JSON（多模板清单就是这种）：解出来递归走一遍再写回去。
            // 解不出来就是一条普通文本，原样留着——不是所有以 '[' 开头的串都是 JSON
            const QByteArray raw = strOld.trimmed().toUtf8();
            // 20261031 ZJH 不以方括号或花括号开头：不是 JSON，不看
            if (raw.isEmpty() || (raw.front() != '[' && raw.front() != '{')) continue;
            QJsonParseError perr{};  // 20261031 ZJH 解析错误信息
            const QJsonDocument jd = QJsonDocument::fromJson(raw, &perr);  // 20261031 ZJH 试着当 JSON 解
            if (perr.error != QJsonParseError::NoError) continue;          // 20261031 ZJH 解不出：普通文本，原样
            bool bChanged = false;   // 20261031 ZJH 有没有路径被改写
            // 20261031 ZJH 数组与对象分别递归改写
            const QJsonValue out = walk(jd.isArray() ? QJsonValue(jd.array()) : QJsonValue(jd.object()), &bChanged);
            if (!bChanged) continue;  // 20261031 ZJH 没改动：原样
            // 20260922 ZJH 用 Compact 写回：这串本来就是 serializeTemplates 用 Compact 生成的，
            // 换成 Indented 会让方案文件里凭空多出一大段换行，diff 全是噪声
            params.set(strKey, QString::fromUtf8(
                (out.isArray() ? QJsonDocument(out.toArray()) : QJsonDocument(out.toObject()))
                    .toJson(QJsonDocument::Compact)));
        }
    }

    // 20261029 ZJH 审核 P3c ②：有资产真拷不成——整次另存为失败、退回（不留半个新配方）。新配方的资产目录在拷之前一定不在（残留上面已挪开），
    // 20261029 ZJH 它与它下面的都是这一次建的：文件逐个删、目录由深到浅 rmdir（只删空的，不进链接）；流程文件是这一次新写的也删（原来就在、因有未存改动写回的那份
    // 20261029 ZJH 是正常存盘，留着）；配方文件还没写
    // 20261031 ZJH 审核 P3e（P3c 报）：这套退回收成一个 lambda——下面「配方文件本身写不下」也走它（原来那条只返回失败，拷过去的资产与新写的流程文件全留在盘上）
    auto rollBackSaveAs = [&]() {
        // 20261029 ZJH 这一次写出来的资产文件（拷了一半的也在里面）
        for (const QString& strFile : lstMadeFiles) QFile::remove(strFile);
        const QString strRootDir = QDir::cleanPath(QFileInfo(strAssetAbs).absoluteFilePath());   // 20261029 ZJH 新配方的资产目录（同 absolutePath 的口径：绝对、规范化）
        QStringList lstDirs;   // 20261029 ZJH 要收的目录：建过的各个目录，连同它们到资产目录为止的各级上级
        // 20261029 ZJH 逐个往上走，走到资产目录本身为止（只收它下面的：别处的目录一个都不碰）
        for (const QString& strMade : lstMadeDirs) {
            // 20261029 ZJH 从建过的那一级起，每次上一级
            for (QString strAt = QDir::cleanPath(strMade); strAt.compare(strRootDir, Qt::CaseInsensitive) == 0 || strAt.startsWith(strRootDir + QLatin1Char('/'), Qt::CaseInsensitive);
                 strAt = QFileInfo(strAt).absolutePath()) {                       // 20261031 ZJH 每次上一级
                lstDirs << strAt;   // 20261029 ZJH 记下这一级
                if (strAt.compare(strRootDir, Qt::CaseInsensitive) == 0) break;   // 20261029 ZJH 到资产目录本身：停
            }
        }
        lstDirs.removeDuplicates();   // 20261029 ZJH 去重（同一个工位目录被记过几次）
        std::sort(lstDirs.begin(), lstDirs.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });   // 20261029 ZJH 深的先删（路径长的在下面）
        // 20261029 ZJH 由深到浅删空目录
        for (const QString& strDirPath : lstDirs) QDir().rmdir(strDirPath);
        if (!bFlowExists) QFile::remove(strFlowPath);   // 20261029 ZJH 流程文件是这一次新写的：一并删
    };
    if (!lstCopyFailed.isEmpty()) {   // 20261031 ZJH 有资产真拷不成：整次退回
        rollBackSaveAs();             // 20261031 ZJH 审核 P3e：删这次拷出的文件与目录、这次新写的流程文件（原来就写在这里，挪进 lambda 原样不变）
        // 20261031 ZJH 点名拷不动的那几份，并说明已退回
        if (pErr) *pErr = tr("没有另存为配方：这几份资产拷不过去：%1（可能正被别的程序占用，或磁盘满了）。已退回，新配方的文件一个都没留下")
                              .arg(lstCopyFailed.join(tr("、")));   // 20261029 ZJH 点名拷不动的那几份、给原因与结果
        return false;   // 20261029 ZJH 整次另存为失败
    }

    // 20261029 ZJH 全仓审核 A2-14：目标配方文件不在、它的 .bak 却在——删掉的同名配方留下的（本版删配方一并删 .bak，这里清升级前 / 资源管理器里删留下的）。
    // 留着的话新文件第一次写盘不刷新 .bak（目标原来不在），这期间主文件一坏，装载就退到被删配方的备份上
    const QString strStaleBak = foundation::backupPathOf(strTargetPath);   // 20261029 ZJH 目标的备份位置
    if (QFileInfo::exists(strStaleBak) && !QFile::remove(strStaleBak)) {   // 20261029 ZJH 有残留且删不掉：只记日志（不挡另存为）
        QZ_LOGW("配方", QStringLiteral("删掉的同名配方留下的备份删不掉：%1").arg(strStaleBak));   // 20261029 ZJH 留痕
    }
    QString strSaveErr;  // 20261031 ZJH 配方写不成的原因
    if (!doc.save(strTargetPath, &strSaveErr)) {  // 20261031 ZJH 写新配方文件
        // 20261031 ZJH 审核 P3e（P3c 报）：配方文件本身写不下（方案目录没有建文件的权限、磁盘满）——同资产拷不成，整次退回：
        // 20261031 ZJH 拷过去的资产与目录、这次新写的流程文件都删掉（不留半个新配方占着 assets/<名>）；目标配方文件由原子写保证没写出来
        rollBackSaveAs();   // 20261031 ZJH 审核 P3e：与资产拷不成同一套退回
        if (pErr) *pErr = tr("配方存不下来：%1").arg(strSaveErr);  // 20261031 ZJH 说清配方为什么存不下来
        return false;    // 20261031 ZJH 没另存成
    }
    // 20261102 ZJH 第 2 刀 P3（U1 / D2）：配方文件写成了——资产目录里本类不认识的那部分交给组合根带过去（装配引擎变量：照抄基准、补偿、拾取示教，清 EWMA）。
    // 带不过去不算失败（新配方能跑：引擎变量从空起，没设基准会被拦在试跑前），结尾一起提醒
    QStringList lstForkWarn;   // 20261102 ZJH 带不过去的说明
    if (m_fnAssetFork) m_fnAssetFork(assetPrefixOf(m_solution), strAssetRel, eStart, &lstForkWarn);   // 20261102 ZJH 当前配方的前缀 → 新配方的
    // 20261024 ZJH P2-a4：全缺省的那种另记一句（审计里分得出「照抄」与「从缺省起」）
    foundation::Audit::record(eStart == RecipeStart::AllDefaults ? QStringLiteral("新建配方（全部用缺省）") : QStringLiteral("另存为配方"),   // i18n: skip（审计照旧中文）
                              flowNameOf(m_solution), strName);
    if (pNewPath) *pNewPath = strTargetPath;   // 20261024 ZJH 交回新配方文件
    rescan(m_strRecipeDir);                    // 20261031 ZJH 重扫：新配方进方案库并写死号

    // 20260922 ZJH 拷贝失败**不算整体失败**（配方本身已经存好了、也能跑），但必须说出来：
    // 用户以为新配方是独立的，而某几个模板其实还指着老文件，在新配方上重训就会弄坏旧配方
    // 20261029 ZJH 审核 P3c：文件拷不成的现在上面整次失败了；走到这里还要提醒的只剩引用目录的那几处（本函数不拷目录，见上 ③）
    if (!lstDirsNotCopied.isEmpty() && pErr) {
        // 20261031 ZJH 只剩引用目录的几处没拷：提醒与旧配方共用文件
        *pErr = tr("配方已存好，但这几份资产没拷过去：%1。在新配方上重新训练这些节点之前，"
                               "它们与旧配方共用同一批文件")
                    .arg(lstDirsNotCopied.join(tr("、")));
    }
    if (!lstForkWarn.isEmpty() && pErr) {   // 20261102 ZJH 第 2 刀 P3：引擎变量带不过去的也说出来（接在上面那句后面）
        const QString strFork = tr("配方已存好，但：%1").arg(lstForkWarn.join(tr("；")));   // 20261102 ZJH 点名哪个工位、为什么
        *pErr = pErr->isEmpty() ? strFork : *pErr + tr("；") + strFork;   // 20261102 ZJH 两句都在
    }
    return true;  // 20261031 ZJH 另存成
}

// 20261031 ZJH 删一份配方：当前跑着的不删，只删这个文件与它的备份，资产不碰
bool RecipeManager::removeRecipe(const QString& strPath, QString* pErr) {
    // 20260922 ZJH ① 当前那份不给删。比的是**规范化后的绝对路径**而不是字符串本身：
    // 同一个文件可以有好几种写法（相对/绝对、正反斜杠、大小写、软链），只比字符串会漏
    const QString strTarget = QFileInfo(strPath).canonicalFilePath();
    // 20261031 ZJH 当前方案的规范化路径，没有文件为空
    const QString strCurrent = m_strCurrentPath.isEmpty() ? QString() : QFileInfo(m_strCurrentPath).canonicalFilePath();
    if (!strTarget.isEmpty() && strTarget == strCurrent) {  // 20261031 ZJH 要删的就是正在跑的那份
        if (pErr) *pErr = tr("正在跑的配方不能删。先切到别的配方，再回来删这一份");  // 20261031 ZJH 说清为什么不能删、怎么办
        return false;  // 20261031 ZJH 不删
    }
    if (!QFileInfo::exists(strPath)) {                      // 20261031 ZJH 文件已不在
        if (pErr) *pErr = tr("配方文件已经不在了：%1").arg(strPath);  // 20261031 ZJH 点名不在的文件
        return false;  // 20261031 ZJH 没删成
    }

    // 20260922 ZJH ② 先固化编号**再**删（删完再固化的话，固化用的已经是重排过的号）。
    // 20261015 ZJH Q13b 评审 B-M5：扫描时就把号写死了（rescan），方案库里的每一份都已写着自己的号——删一份不会让别人的号移动，这里不再固化；
    // 删掉的号留在本机号归属记录里、不再分给新配方（A-Q2）

    QFile f(strPath);
    if (!f.remove()) {  // 20261031 ZJH 删主文件
        // 20261031 ZJH 说清删不掉的文件与原因
        if (pErr) *pErr = tr("删不掉 %1：%2").arg(QFileInfo(strPath).fileName(), f.errorString());
        return false;   // 20261031 ZJH 没删成
    }
    // 20261029 ZJH 全仓审核 A2-14：它的 .bak 一起删——留着的话之后同名另存为的新文件第一次写盘不刷新 .bak，这期间主文件一坏，装载就退到被删配方的备份上。
    // 删不掉只记日志：主文件已经删了，另存为同名配方时还会再清一次
    const QString strBak = foundation::backupPathOf(strPath);   // 20261029 ZJH 备份位置（<文件>.bak）
    if (QFileInfo::exists(strBak) && !QFile::remove(strBak)) {   // 20261029 ZJH 有且删不掉
        QZ_LOGW("配方", QStringLiteral("删配方时备份删不掉：%1").arg(strBak));   // 20261029 ZJH 留痕
    }
    // 20260922 ZJH ③ 只删这一个 .json（20261029 ZJH 加上它的 .bak）。resource 目录一个字不碰——见头文件（残留的资产由同名另存为时查引用、没人用才挪开）
    foundation::Audit::record(QStringLiteral("删除配方"), QFileInfo(strPath).fileName(), QString());
    rescan(m_strRecipeDir);   // 立刻刷新：既有毛病是新增/删除的文件不重启看不见
    return true;              // 20261031 ZJH 删成
}

// 20261031 ZJH 改配方显示名：只改文件里的 name，不改文件名与编号
bool RecipeManager::renameRecipe(const QString& strPath, const QString& strNewName, QString* pErr) {
    if (strNewName.trimmed().isEmpty()) {  // 20261031 ZJH 新名空
        if (pErr) *pErr = tr("配方名不能是空的");  // 20261031 ZJH 说清名字不能为空
        return false;                      // 20261031 ZJH 不改
    }
    QFile fin(strPath);                    // 20261031 ZJH 配方文件
    if (!fin.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 说清打不开的文件与原因
        if (pErr) *pErr = tr("打不开 %1：%2").arg(QFileInfo(strPath).fileName(), fin.errorString());
        return false;                      // 20261031 ZJH 不改
    }
    QJsonParseError parseErr{};            // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(fin.readAll(), &parseErr);  // 20261031 ZJH 整份读进来解析
    fin.close();  // 20261031 ZJH 读完就关，后面原子写
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {          // 20261031 ZJH 不是合法的 JSON 对象
        if (pErr) *pErr = tr("%1 不是合法 JSON，改不了名").arg(QFileInfo(strPath).fileName());  // 20261031 ZJH 说清改不了的原因
        return false;  // 20261031 ZJH 不改
    }
    QJsonObject obj = doc.object();  // 20261031 ZJH 原文对象
    const QString strOld = obj.value(QStringLiteral("name")).toString();  // 20261031 ZJH 旧名（审计的「从」）
    obj.insert(QStringLiteral("name"), strNewName.trimmed());             // 20261031 ZJH 只改 name 键
    // 20260922 ZJH **只改文件里的 name，不改文件名**。改文件名会让编号重排（编号按文件名排序补），
    // 等于一次重命名顺带动了 PLC 型号表——用户要的只是换个显示名而已
    QSaveFile fout(strPath);
    if (!fout.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开写
        // 20261031 ZJH 说清写不了的文件与原因
        if (pErr) *pErr = tr("写不了 %1：%2").arg(QFileInfo(strPath).fileName(), fout.errorString());
        return false;                        // 20261031 ZJH 不改
    }
    fout.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));  // 20261031 ZJH 缩进写出（还在临时文件里）
    if (!fout.commit()) {                    // 20261031 ZJH 替换原文件
        if (pErr) *pErr = tr("保存失败：%1").arg(fout.errorString());     // 20261031 ZJH 说清保存失败的原因
        return false;                        // 20261031 ZJH 没改成
    }
    foundation::Audit::record(QStringLiteral("配方改名"), strOld, strNewName.trimmed());  // 20261031 ZJH 审计：旧名到新名
    // 20261029 ZJH 全仓审核 A2-12：改的就是正在跑的那一份——内存里的名字一起改。老格式方案存盘按 strName 整份写出（Solution::save），
    // 原来不改内存，下次存盘名字就回到旧的；配方格式那支存盘取原文件里的 name，内存跟着改只是让界面与另存为用上新名。
    // 不置脏：盘上已经是这个名字了（同 rescan 补 recipeNo 的口径）
    const QString strTargetCanon = QFileInfo(strPath).canonicalFilePath();   // 20261029 ZJH 改名的那份（规范化：同一文件有多种写法）
    const QString strCurrentCanon = m_strCurrentPath.isEmpty() ? QString() : QFileInfo(m_strCurrentPath).canonicalFilePath();   // 20261029 ZJH 正在跑的那份
    if (!strTargetCanon.isEmpty() && strTargetCanon == strCurrentCanon) {   // 20261029 ZJH 是同一份
        m_solution.strName = strNewName.trimmed();   // 20261029 ZJH 内存跟着改
    }
    rescan(m_strRecipeDir);  // 20261031 ZJH 重扫：下拉里的名字跟着变
    return true;             // 20261031 ZJH 改成
}

// 20261031 ZJH 换型公共编排：先存、读、预检、停、换、装配、启动，失败回滚
bool RecipeManager::switchToPath(const QString& strPath, QString* pErr, UnsavedPolicy policy) {
    m_eLastFailure = SwitchFailure::None;   // 20261015 ZJH Q13b-T2：这一次的结论从头算（按路径换的入口也走这里）
    m_bLastRollbackOk = true;   // 20261015 ZJH 没回滚 = 真
    if (!m_fnStop || !m_fnBuild || !m_fnStart) {    // 20261031 ZJH 三件事没注全
        m_eLastFailure = SwitchFailure::NotReady;   // 20261015 ZJH Q13b 评审 A-M11：能力没注全（不是「号不在方案库里」）
        // 20260914 ZJH 三件事没注全就不许换：少任何一个都会让换型半途而废（比如停得下来却装配不了），
        // 而那种半成品状态比干脆不换危险得多
        if (pErr) *pErr = tr("换型能力尚未就绪（装配器未注入）");
        return false;  // 20261031 ZJH 不换
    }

    const QString strWhat = QFileInfo(strPath).completeBaseName();  // 20261031 ZJH 目标的文件名（去掉最后一个扩展名），提示与说明里用
    emit switching(true, strWhat);  // 20261031 ZJH 通知界面：换型开始
    // 20260914 ZJH 无论从哪条路径返回，忙态都要收尾。用 RAII 而不是在每个 return 前手写一句：
    // 下面有六七个失败出口，漏掉任何一个界面就会**永远灰着**——那比换型失败本身更糟，
    // 用户连重试按钮都点不了，只能杀进程
    struct BusyGuard {
        RecipeManager* pSelf;  // 20261031 ZJH 发信号的对象
        ~BusyGuard() { emit pSelf->switching(false, QString()); }  // 20261031 ZJH 析构时发「换型结束」
    } guard{this};             // 20261031 ZJH 本函数返回时自动收尾

    // 20260925 ZJH A1：**脏则先存，而且在停机之前存**。
    // 顺序是刻意的：存盘失败时产线还在跑、m_solution 一个字节都没动，直接返回就行，什么都不用回滚；
    // 要是先停再存，存失败就得"停了又起"，多一次无谓的停线。
    // 存不下来就不换：宁可不换型，也不能让用户以为改动保住了——关窗时还会再试一次（仍是脏的）
    if (policy == UnsavedPolicy::SaveFirst && m_fnSave && m_solution.isDirty()) {
        QString strSaveErr;  // 20261031 ZJH 存盘失败的原因
        if (!m_fnSave(&strSaveErr)) {               // 20261031 ZJH 存回当前这一份
            m_eLastFailure = SwitchFailure::Save;   // 20261015 ZJH Q13b-T2
            // 20261031 ZJH 存不下就不换，线还在跑
            if (pErr) *pErr = tr("换型中止：当前配方有未存的改动，保存失败（%1）。产线未停").arg(strSaveErr);
            return false;  // 20261031 ZJH 不换
        }
        // 20260925 ZJH 留痕：事后查「那几个上下限是什么时候落盘的」时，这一条能说清楚
        foundation::Audit::record(QStringLiteral("换型前保存"), m_strCurrentPath, strPath);
    }

    // 20260914 ZJH 快照存的是**内存里这一份**的序列化结果，不是"等会儿重新读原文件"。
    // 两者有实质差别：用户可能已经在界面上改过参数还没存盘，重读文件会把那些改动一起丢掉——
    // 换型失败的代价就从"没换成"变成了"没换成，还把我刚调的参数弄没了"
    // 20260914 ZJH 先读进一份**临时的**再赋值，不直接往 m_solution 上 load()：load 失败时 m_solution
    // 可能已经被改了一半（fromJson 是逐字段填的），那份半成品比原来那份还糟
    // 20261015 ZJH Q13b-T2（预备配方）：读与合成挪到**停线之前**——它们是纯读，读不进时线照常跑、什么都没动。
    // 原来先停线再读，读不进也要白停一次线、再回滚起来。顺序仍在「先存」之后：先存会改写共用的流程文件，同一流程的目标配方要在存完之后再合成
    Solution loaded;
    QString strLoadErr;  // 20261031 ZJH 读不进的原因
    // 20260922 ZJH 装载走注入的装载器（配方层）。没注入时就是 Solution::load——也就是今天的行为，
    // 所以既有用例一条都不用改。注入之后 `.recipe.json` 会被合成成一份完整的 Solution，
    // 下面的编排（赋值 / 重装配 / 启动 / 回滚）对两种格式一视同仁，一个字都不用分岔
    const bool bLoaded = m_fnLoad ? m_fnLoad(strPath, &loaded, &strLoadErr)
                                  : loaded.load(strPath, &strLoadErr);
    if (!bLoaded) {     // 20261031 ZJH 读不进或合成不了
        m_eLastFailure = SwitchFailure::Load;   // 20261015 ZJH 读不进 / 合成不了
        if (pErr) *pErr = tr("换型失败：读不了 %1（%2）。产线没停").arg(strWhat, strLoadErr);   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    // 20261015 ZJH Q13b-T2：预检（纯检查）也在停线之前——不过就不停、不换
    QString strPreErr;
    if (m_fnPrecheck && !m_fnPrecheck(loaded, &strPreErr)) {   // 20261015 ZJH 预检不过（没注入就不查）
        m_eLastFailure = SwitchFailure::Precheck;   // 20261015 ZJH 败在预检
        if (pErr) *pErr = tr("换型失败：%1 装不了（%2）。产线没停").arg(strWhat, strPreErr);   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }

    const QJsonObject snapshot = m_solution.toJson();   // 20261015 ZJH 回滚用的快照（内存里这一份）
    const bool bWasDirty = m_solution.isDirty();   // 20260925 ZJH P1 复查 R2：回滚时要恢复它
    const QString strPrevPath = m_strCurrentPath;   // 20261015 ZJH 换型前是哪一份（回滚目标、审计的「从」）

    QString strStopErr;   // 20261015 ZJH 停不下来的原因
    if (!m_fnStop(&strStopErr)) {   // 20261015 ZJH 停线
        // 20260914 ZJH 停不下来就**绝不往下走**。旧流程还在跑，新方案的参数灌进去就是两不像：
        // 界面显示的是新方案，实际在测的是旧的。此时什么都没动过，不需要回滚
        m_eLastFailure = SwitchFailure::Stop;
        if (pErr) *pErr = tr("换型中止：停机失败（%1）").arg(strStopErr);   // 20261015 ZJH 写原因（调用方要看）
        return false;  // 20261031 ZJH 不换
    }

    m_solution.replaceContent(std::move(loaded));   // 20261025 ZJH P2-b2b：换内容、保留回调（原来 move 赋值把回调一起换成空的）
    m_strCurrentPath = strPath;                     // 20261031 ZJH 当前路径换成新那份
    // 20260914 ZJH 刚从盘上读进来的，没有未存改动（原来这里 clearDirty()）
    // 20261029 ZJH 全仓审核 A2-2（严重）：不再清脏——replaceContent 已把装载结果的脏标记原样带过来，而它只在装载器明确要求存盘时才是脏的：
    // 老配方沿用的连线只在内存里（RecipeDoc composeSolution「评审第二轮严重 1」）、流程 / 方案从 .bak 载入要把主文件修好（HC13 R1-3）。
    // 这里一清，「照抄当前新建配方 / 另存为」就不写流程（RecipeManager::saveAsRecipe 判「流程文件已在且不脏」），新配方拿到重置出来的缺省连线；
    // .bak 那份也永远不会被写回。正常装载（Solution::load / 合成）本来就不脏，换型后照旧不脏
    // 20261015 ZJH Q13b-T2：「切换方案」挪到换型真正成功（装上、该起的起了）之后才记——原来这里就记了，之后失败回滚也不补，审计里留一条假的「切换方案」

    // 20261015 ZJH Q13b-T2：失败回滚之后记一条「换型失败」，写明回滚成没成（原来回滚不留痕）
    const auto failAndRollBack = [&](SwitchFailure eWhere, const QString& strMsg) {
        m_eLastFailure = eWhere;   // 20261015 ZJH 败在哪一步
        if (pErr) *pErr = strMsg;   // 20261015 ZJH 写原因（调用方要看）
        QString strBackErr;         // 20261031 ZJH 回滚失败的原因
        m_bLastRollbackOk = rollback(snapshot, strPrevPath, &strBackErr, bWasDirty);   // 20261015 ZJH 回滚：内容换回、重新装配启动
        if (!m_bLastRollbackOk && pErr) *pErr += tr("；且回滚失败：%1").arg(strBackErr);   // 20261015 ZJH 回滚也失败：同时点明
        foundation::Audit::record(QStringLiteral("换型失败"), QFileInfo(strPath).fileName(),   // 20261015 ZJH 审计：换到哪份没成、回滚成没成
                                  m_bLastRollbackOk ? QStringLiteral("已回滚到 %1").arg(QFileInfo(strPrevPath).fileName())    // i18n: skip（审计）
                                                    : QStringLiteral("未能回滚"));                                              // i18n: skip（审计）
        return false;      // 20261031 ZJH 换型失败
    };
    QString strBuildErr;   // 20261015 ZJH 装配不了的原因
    if (!m_fnBuild(&strBuildErr)) return failAndRollBack(SwitchFailure::Build, tr("换型失败：%1 装配不了（%2）").arg(strWhat, strBuildErr));   // 20261015 ZJH 装配失败：回滚
    QString strStartErr;   // 20261031 ZJH 启动不了的原因
    if (!m_fnStart(&strStartErr)) return failAndRollBack(SwitchFailure::Start, tr("换型失败：%1 启动不了（%2）").arg(strWhat, strStartErr));   // 20261015 ZJH 起不来：回滚
    foundation::Audit::record(QStringLiteral("切换方案"), strPrevPath, strPath);   // 20260915 ZJH M8-T1；20261015 ZJH Q13b-T2 挪到成功之后
    // 20261015 ZJH Q13b-T4：记下「上次用的配方」（没设缺省时开机装它）；写不下只记日志——换型本身已经成了
    if (!m_strStartupStore.isEmpty()) {
        RecipeStartup st;    // 20261015 ZJH 现有配置（改「上次」这一项，别的原样写回）
        QString strStErr;    // 20261015 ZJH 读 / 写不了的原因
        if (!readRecipeStartup(m_strStartupStore, &st, &strStErr)) {   // 20261015 ZJH 读不了
            // 20261015 ZJH Q13b 评审 A-M4 / B-M13：读不了（坏了、被占用）不回写——原来当成没设、只带「上次」写回，缺省配方与号归属记录被悄悄抹掉
            QZ_LOGW("配方", QStringLiteral("配方配置读不了，上次用的配方这次不记：%1").arg(strStErr));
        } else {  // 20261031 ZJH 读得成：改「上次」这一项
            st.strLastFile = QFileInfo(strPath).fileName();   // 20261015 ZJH 上次 = 这一份
            if (!writeRecipeStartup(m_strStartupStore, st, &strStErr)) QZ_LOGW("配方", QStringLiteral("上次用的配方没记下：%1").arg(strStErr));   // 20261015 ZJH 写不下：只记日志（换型本身已经成了）
        }
    }

    // 20260914 ZJH 换成了。名片从表里取（那里才有编号）；表里没有（比如用「打开」选了目录外的文件）
    // 就现造一张，名字用方案自己的 name——不能因为它不在方案库里就不发信号，界面还等着刷标题
    RecipeInfo info;
    const int nIdx = [&] {  // 20261031 ZJH 在方案库里按规范化路径找新那份
        const QString strCanon = QFileInfo(strPath).canonicalFilePath();  // 20261031 ZJH 新那份的规范化路径
        for (int i = 0; i < m_vecRecipes.size(); ++i) {                   // 20261031 ZJH 逐条比
            // 20261031 ZJH 找到：交回下标
            if (QFileInfo(m_vecRecipes[i].strPath).canonicalFilePath() == strCanon) return i;
        }
        return -1;  // 20261031 ZJH 不在方案库里
    }();
    if (nIdx >= 0) {  // 20261031 ZJH 在方案库里：用表里的名片（带编号）
        info = m_vecRecipes[nIdx];  // 20261031 ZJH 整张名片照抄
    } else {                        // 20261031 ZJH 不在：现造一张
        info.strPath = strPath;     // 20261031 ZJH 路径
        info.strName = m_solution.strName.isEmpty() ? strWhat : m_solution.strName;  // 20261031 ZJH 名字取方案自己的，没有就用文件名
    }
    emit recipeChanged(info);       // 20261031 ZJH 通知界面：换成了
    return true;                    // 20261031 ZJH 换成
}

// 20261031 ZJH 回滚：把快照装回、恢复脏标记、重新装配并启动
bool RecipeManager::rollback(const QJsonObject& snapshot, const QString& strPath, QString* pErr, bool bWasDirty) {
    // 20260914 ZJH 回滚**自己也可能失败**（快照装不回去、装配器这会儿也起不来）。那是需要人到现场的
    // 状况：产线停着、方案是半旧不新的。调用方会把这句话追加到主错误后面，让它不至于长得像一次普通失败
    QString strErr;
    Solution restored;  // 20261031 ZJH 从快照恢复出来的方案
    if (!restored.fromJson(snapshot, &strErr)) {  // 20261031 ZJH 快照装不回去
        // 20260914 ZJH 快照是本进程自己 toJson() 出来的，理论上一定装得回去。仍然判一次——
        // 真走到这里说明 toJson/fromJson 这一对不对称，那是个必须暴露出来的缺陷，不能吞掉
        if (pErr) *pErr = tr("恢复原方案内容失败：%1").arg(strErr);
        return false;  // 20261031 ZJH 回滚失败
    }
    m_solution.replaceContent(std::move(restored));   // 20261025 ZJH P2-b2b：同上，回滚也保留回调
    m_strCurrentPath = strPath;                       // 20261031 ZJH 当前路径退回换型前那份
    // 20260925 ZJH P1 复查 R2：fromJson 把脏标记清零了。换型前若有未存的改动（另存为后切过去、没注入存盘器），
    // 它们此刻还在内存里——必须仍算脏，否则关窗与之后的换型都不会存它们
    if (bWasDirty) m_solution.markDirty();
    if (!m_fnBuild(&strErr)) {  // 20261031 ZJH 按原方案重新装配
        if (pErr) *pErr = tr("按原方案重新装配失败：%1").arg(strErr);  // 20261031 ZJH 说清装配失败
        return false;           // 20261031 ZJH 回滚失败
    }
    if (!m_fnStart(&strErr)) {  // 20261031 ZJH 按原方案重新启动
        if (pErr) *pErr = tr("按原方案重新启动失败：%1").arg(strErr);  // 20261031 ZJH 说清启动失败
        return false;           // 20261031 ZJH 回滚失败
    }
    return true;                // 20261031 ZJH 回滚成功
}

}
