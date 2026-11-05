#include "RecipeCatalog.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>   // 20260922 ZJH 固化编号要原子写
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include "FileFormat.h"       // 20261015 ZJH Q13b 评审 B-Q5：更新版本的程序存的文件不改写
#include "AtomicFile.h"       // 20261021 ZJH HC13-P1（评审 B-I5）：backupPathOf（主文件坏了按备份列出）

namespace quartz::vision {

namespace {   // 20261015 ZJH 本文件内部用
// 20261015 ZJH 文件名比较：Windows 上文件名不分大小写（同一个文件两种写法算同一个）
bool sameFileName(const QString& strA, const QString& strB) { return QString::compare(strA, strB, Qt::CaseInsensitive) == 0; }

// 20261015 ZJH 写在 recipes/ 顶层、却不是配方的旁挂文件：流程文档、界面布局、标定表
bool isSidecarFileName(const QString& strFile) {
    return strFile.endsWith(QStringLiteral(".flow.json"), Qt::CaseInsensitive)       // 20261015 ZJH 流程文档（本该住 flows/）
        || strFile.endsWith(QStringLiteral(".layout.json"), Qt::CaseInsensitive)     // 20261015 ZJH 界面布局（<方案>.layout.json）
        || strFile.endsWith(QStringLiteral(".calib.json"), Qt::CaseInsensitive);     // 20261015 ZJH 标定表（<工位>.calib.json）
}
}   // namespace

// 20261031 ZJH 读一份方案文件的名片（名字、编号、流程名、是不是配方），不解析工位
bool readRecipeInfo(const QString& strPath, RecipeInfo* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没有出参无处可写，直接算失败
    QFile file(strPath);      // 20261031 ZJH 方案文件
    if (!file.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
        // 20260914 ZJH 带上系统给的原因（权限不足 / 被占用 / 路径不存在）：只说"读不开"用户无从下手
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "打不开 %1：%2").arg(QFileInfo(strPath).fileName(), file.errorString());
        return false;                       // 20261031 ZJH 读不开
    }
    QJsonParseError parseErr{};             // 20261031 ZJH JSON 解析错误信息（含偏移）
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);  // 20261031 ZJH 整份读进来解析
    if (parseErr.error != QJsonParseError::NoError) {  // 20261031 ZJH 解析失败
        // 20260914 ZJH 把**偏移量**一起报出来：方案 JSON 常常是手改坏的，"第 N 个字符附近"能让人直接跳过去
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 不是合法 JSON：%2（位置 %3）")
                              .arg(QFileInfo(strPath).fileName(), parseErr.errorString())
                              .arg(parseErr.offset);
        return false;  // 20261031 ZJH 不是合法 JSON
    }
    if (!doc.isObject()) {  // 20261031 ZJH 顶层必须是对象
        // 20261031 ZJH 顶层是数组等其它类型：不是方案
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 的顶层不是对象").arg(QFileInfo(strPath).fileName());
        return false;       // 20261031 ZJH 结构不对
    }
    const QJsonObject obj = doc.object();  // 20261031 ZJH 顶层对象
    pOut->strPath = strPath;               // 20261031 ZJH 记下来源路径，换型按它装载
    pOut->strName = obj.value(QStringLiteral("name")).toString();  // 20261031 ZJH 显示名取 name 键
    if (pOut->strName.isEmpty()) {         // 20261031 ZJH 没写名字
        // 20260914 ZJH 没写 name：退回文件名（不带扩展名）。空着不行——下拉菜单里会出现一条没有字的项，
        // 用户根本选不了它，也不知道那是什么
        pOut->strName = QFileInfo(strPath).completeBaseName();
    }
    // 20260914 ZJH recipeNo 是 D4 新增的键，老方案没有。toInt 缺省 0 = "没写"，由 assignRecipeNumbers 补。
    // 只认 >0 的整数：0 与负数都不是合法型号，当成没写处理（而不是原样留着让 PLC 去问一个负数）
    const int nNo = obj.value(QStringLiteral("recipeNo")).toInt(0);
    pOut->nRecipeNo = nNo > 0 ? nNo : 0;  // 20261031 ZJH 只认正整数，其余记 0 表示没写
    pOut->bExplicitNo = nNo > 0;          // 20261031 ZJH 文件里是否写着显式编号
    pOut->bNoConflict = false;            // 20261031 ZJH 撞号标记留给 assignRecipeNumbers 分号时再定
    // 20260922 ZJH **配方层**（用户 09-22）：有 flow 键就说明这是一份 `.recipe.json`——它只装参数，
    // 装载时要先读 flows/<flow>.flow.json 再合成。老的整份方案没有这个键，strFlow 留空。
    // 这里只**认出**是哪一种，不去读那个流程文件：名片函数的约定是"只读 name 与 recipeNo、
    // 不解析工位与流程"（见头文件），扫目录时为每一份都去连读第二个文件会把打开下拉的开销翻倍
    pOut->strFlow = obj.value(QStringLiteral("flow")).toString();
    // 20261015 ZJH Q13b-T1：是不是配方——`.recipe.json` 有 flow 键；整份方案有 stations 数组。两样都没有的（界面布局、标定表这类旁挂文件）不是
    pOut->bIsRecipe = !pOut->strFlow.isEmpty() || obj.value(QStringLiteral("stations")).isArray();
    // 20260922 ZJH 名字兜底那一段在上面已经跑过了，但对 .recipe.json 要**再修一次**：
    // completeBaseName() 对 "φ8小件.recipe.json" 给出的是 "φ8小件.recipe"（它只去掉最后一个扩展名），
    // 下拉里会显示成「φ8小件.recipe」。只在没写 name 时才走到这里
    if (!pOut->strFlow.isEmpty() && obj.value(QStringLiteral("name")).toString().isEmpty()) {
        const QString strFile = QFileInfo(strPath).fileName();  // 20261031 ZJH 文件名（含扩展名）
        if (strFile.endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive)) {  // 20261031 ZJH 配方文件
            pOut->strName = strFile.left(strFile.size() - static_cast<int>(qstrlen(".recipe.json")));  // 20261031 ZJH 去掉整个双段扩展名作显示名
        }
    }
    return true;  // 20261031 ZJH 名片读成
}

void assignRecipeNumbers(QVector<RecipeInfo>& vecRecipes, const QMap<int, QString>& mapOwners, QStringList* pConflicts) {   // 20261015 ZJH 见头文件（规则 ①②③）
    // 20260914 ZJH 显式号先占位。为什么不是"后来的覆盖"——用户在方案里手写 recipeNo 就是为了钉住"这份方案永远是 5 号"，
    // PLC 那头的型号表照着它写。让后来的抢走，等于新增一份方案就悄悄改了产线的对应关系，而且改的是**别人**那一份，出事时根本想不到是这里
    // 20261015 ZJH Q13b 评审 A-C1 / B-C1：第一遍按号收齐写着这个号的各份（本表顺序 = 文件名顺序）
    QMap<int, QVector<int>> mapClaims;   // 20261015 ZJH 号 → 写着这个号的条目下标
    for (int i = 0; i < vecRecipes.size(); ++i) {   // 20261015 ZJH 逐条
        if (vecRecipes[i].bExplicitNo) mapClaims[vecRecipes[i].nRecipeNo].push_back(i);   // 20261015 ZJH 文件里写了号的才收
    }
    // 20261015 ZJH 撞号的号：谁留住（-1 = 谁都不留）——说明在最后拼（要用到临时号）
    struct Contest {
        int          nNo = 0;     // 20261015 ZJH 被几份同时写着的号
        QVector<int> vecIdx;      // 20261015 ZJH 写着它的条目下标
        int          nKeep = -1;  // 20261015 ZJH 留住它的那一条（-1 = 谁都不留）
    };
    QVector<Contest> vecContests;   // 20261015 ZJH 本次扫描里的全部撞号
    QSet<int> setTaken;             // 20261015 ZJH 已占住的号：留住的显式号 + 暂停用的撞号（都不再分给别人）
    for (auto it = mapClaims.constBegin(); it != mapClaims.constEnd(); ++it) {   // 20261015 ZJH 逐个号
        setTaken.insert(it.key());                       // 20261015 ZJH 不论谁留住，这个号都不再分给别的文件
        if (it.value().size() == 1) continue;            // 20261015 ZJH 只有一份写着它：它留住
        // 20260914 ZJH 撞号：**标记出来让界面显示**——静默挑一个就是在赌：PLC 送来这个号时有两份方案都自称是它，赌错了就是拿错配方测错件。
        // 20261015 ZJH 谁留住看本机的归属记录（认原件），不看文件名顺序：资源管理器拷出的「X - 副本.json」排在原件前面（空格在「.」前），
        // 原来先到先得就是拷贝抢走原件的号；记录里没有它的主人（第一次扫描、换了机器）就谁都不留，要人来处理
        Contest c;                                       // 20261015 ZJH 这一处撞号
        c.nNo = it.key();   // 20261015 ZJH 被几份同时写着的号
        c.vecIdx = it.value();   // 20261015 ZJH 写着它的各份
        const QString strOwner = mapOwners.value(c.nNo);   // 20261015 ZJH 记录里这个号的主人（文件名）
        for (int i : c.vecIdx) {                          // 20261015 ZJH 在写着它的各份里找主人
            if (!strOwner.isEmpty() && sameFileName(QFileInfo(vecRecipes[i].strPath).fileName(), strOwner)) c.nKeep = i;   // 20261015 ZJH 记录里的主人在其中：它留住
        }
        for (int i : c.vecIdx) {                          // 20261015 ZJH 不是主人的各份：降级、用临时号（下面分）
            if (i == c.nKeep) continue;   // 20261015 ZJH 留住号的那一份跳过
            RecipeInfo& info = vecRecipes[i];             // 20261015 ZJH 这一份
            info.bNoConflict = true;                      // 20261015 ZJH 界面上标出来
            info.bExplicitNo = false;                     // 20261015 ZJH 它此刻用的号不是文件里写的
            info.nClaimedNo = c.nNo;                      // 20261015 ZJH 文件里写的号（说明里点名）
            info.nRecipeNo = 0;                           // 20261015 ZJH 下面给临时号
        }
        vecContests.push_back(c);   // 20261015 ZJH 记下这一处撞号（最后拼说明）
    }
    // 20261015 ZJH 第二遍：没写号的文件若是记录里某个号的主人、且那个号空着——还给它（号键被别的程序弄丢了也不漂）
    for (RecipeInfo& info : vecRecipes) {                 // 20261015 ZJH 逐条
        if (info.nRecipeNo > 0 || info.bNoConflict) continue;   // 20261015 ZJH 已有号的、撞号的不在这里分
        const QString strFile = QFileInfo(info.strPath).fileName();   // 20261015 ZJH 它的文件名
        for (auto it = mapOwners.constBegin(); it != mapOwners.constEnd(); ++it) {   // 20261015 ZJH 记录里它占过哪个号
            if (setTaken.contains(it.key()) || !sameFileName(it.value(), strFile)) continue;   // 20261015 ZJH 号已被占 / 不是它
            info.nRecipeNo = it.key();                    // 20261015 ZJH 还给它
            setTaken.insert(it.key());   // 20261015 ZJH 这个号此后不再分给别人
            break;                                        // 20261015 ZJH 一份只还一个号
        }
    }
    // 20260914 ZJH 第三遍：其余按本表顺序，从 1 起依次填还没被占用的最小号。
    // 20261015 ZJH Q13b 评审 A-Q2：也跳过记录里出现过的号——删掉的配方的号不再分给新文件（PLC 表里那一行回「号不在方案库里」，不换到一份不相干的新配方上）
    QSet<int> setRetired;                                  // 20261015 ZJH 记录里出现过的号
    for (auto it = mapOwners.constBegin(); it != mapOwners.constEnd(); ++it) setRetired.insert(it.key());   // 20261015 ZJH 收齐记录里的号
    int nNext = 1;                                         // 20261015 ZJH 下一个候选号
    for (RecipeInfo& info : vecRecipes) {                  // 20261015 ZJH 逐条
        if (info.nRecipeNo > 0) continue;                  // 20261015 ZJH 已有号（显式留住的 / 按记录还回的）
        while (setTaken.contains(nNext) || setRetired.contains(nNext)) ++nNext;   // 跳过已被占住的、记录里出现过的
        info.nRecipeNo = nNext;                            // 20261015 ZJH 新号（撞号的那几份是临时号：不写进文件）
        setTaken.insert(nNext);  // 20261031 ZJH 这个号已分出去
        ++nNext;                 // 20261031 ZJH 下一个候选号
    }
    if (!pConflicts) return;   // 20261015 ZJH 调用方不要说明
    // 20261015 ZJH 撞号的说明：每次扫描都报，直到有人删掉多余的或给它「重新分号」
    for (const Contest& c : vecContests) {                 // 20261015 ZJH 逐处撞号
        const auto fileOf = [&vecRecipes](int i) { return QFileInfo(vecRecipes[i].strPath).fileName(); };   // 20261015 ZJH 条目的文件名
        if (c.nKeep >= 0) {                                // 20261015 ZJH 认得出原件：逐份点名拷贝
            for (int i : c.vecIdx) {   // 20261015 ZJH 逐份写着这个号的
                if (i == c.nKeep) continue;   // 20261015 ZJH 留住号的那一份跳过
                *pConflicts << QCoreApplication::translate("RecipeCatalog", "「%1」写的是 %2 号，这个号归「%3」：这一份暂用临时号 %4（PLC 换不到它）——删掉它，或在配方管理里选中它点「重新分号」")   // 20261015 ZJH 撞号说明
                                   .arg(fileOf(i)).arg(c.nNo).arg(fileOf(c.nKeep)).arg(vecRecipes[i].nRecipeNo);   // 20261015 ZJH 填进说明里的名字与号
            }
            continue;   // 20261015 ZJH 跳过这一条
        }
        QStringList lstNames;                              // 20261015 ZJH 认不出原件：几份一起点名
        for (int i : c.vecIdx) lstNames << QStringLiteral("「%1」").arg(fileOf(i));   // 20261015 ZJH 收齐几份的文件名
        *pConflicts << QCoreApplication::translate("RecipeCatalog", "%1 都写着 %2 号、认不出哪份是原件：%2 号暂停用（PLC 换不到），这几份暂用临时号——删掉多余的，或在配方管理里给不该用这个号的那份点「重新分号」")   // 20261015 ZJH 撞号说明
                           .arg(lstNames.join(QCoreApplication::translate("RecipeCatalog", "、"))).arg(c.nNo);   // 20261015 ZJH 填进说明里的名字与号
    }
}

QMap<int, QString> updatedRecipeOwners(const QMap<int, QString>& mapOld, const QVector<RecipeInfo>& vecRecipes) {   // 20261015 ZJH 见头文件
    QStringList lstLive;   // 20261015 ZJH 这次扫到、没撞号的文件（它们的记录按本次的号重写）
    for (const RecipeInfo& info : vecRecipes) {   // 20261015 ZJH 逐条
        if (!info.bNoConflict) lstLive << QFileInfo(info.strPath).fileName();   // 20261015 ZJH 没撞号的才算
    }
    const auto isLive = [&lstLive](const QString& strFile) {   // 20261015 ZJH 这个文件名这次在不在、没撞号
        for (const QString& s : lstLive) {   // 20261015 ZJH 逐个比文件名
            if (sameFileName(s, strFile)) return true;   // 20261015 ZJH 在：真
        }
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    };
    QMap<int, QString> mapNew;   // 20261015 ZJH 新的记录
    for (auto it = mapOld.constBegin(); it != mapOld.constEnd(); ++it) {   // 20261015 ZJH 逐条旧记录
        if (!isLive(it.value())) mapNew.insert(it.key(), it.value());   // 20261015 ZJH 删掉的配方的号留着（不复用）；撞号的文件原有的记录不动
    }
    for (const RecipeInfo& info : vecRecipes) {   // 20261015 ZJH 逐条
        if (info.bNoConflict || info.nRecipeNo <= 0) continue;            // 20261015 ZJH 临时号不记
        mapNew.insert(info.nRecipeNo, QFileInfo(info.strPath).fileName());   // 20261015 ZJH 本次的号 → 文件名
    }
    return mapNew;   // 20261015 ZJH 交回（调用方与旧的不同才写盘）
}

QVector<RecipeInfo> scanRecipes(const QString& strDir, QStringList* pErrors, const QMap<int, QString>& mapOwners) {   // 20261015 ZJH 见头文件
    // 20261031 ZJH 扫到的方案名片表
    QVector<RecipeInfo> vec;
    QDir dir(strDir);  // 20261031 ZJH 方案目录
    if (!dir.exists()) {  // 20261031 ZJH 目录不存在
        // 20260914 ZJH 目录不存在不是错误（第一次启动、或者用户把 recipes 整个搬走了）：返回空表。
        // 但要说一声——空表与"目录没了"在界面上长得一样，而后者用户该知道
        if (pErrors) *pErrors << QCoreApplication::translate("RecipeCatalog", "方案目录不存在：%1").arg(strDir);
        return vec;  // 20261031 ZJH 交回空表
    }
    // 20260914 ZJH 按**文件名**排序（QDir::Name），不是修改时间。编号要稳定：按时间排会让"今天改过
    // 哪份方案"影响到 PLC 的型号对应关系——改一下参数，型号号就变了，这是绝不能有的
    const QFileInfoList lstFiles = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo& fi : lstFiles) {  // 20261031 ZJH 逐个文件（已按文件名排好）
        // 20260922 ZJH **流程文档不是配方**，不进换型下拉（用户 09-22：「流程是流程配方是配方」）。
        // 流程本来住在 flows/ 目录，正常不会出现在这里；但现场手工拷文件是常事，
        // 一份 .flow.json 落进 recipes/ 就会在换型下拉里多出一个"切过去会把参数全变成基准值"的
        // 危险选项。静默跳过而不报错：它不是坏文件，只是放错了地方
        // 20261015 ZJH Q13b-T1：界面布局与标定表就写在 recipes/ 顶层（<方案>.layout.json、<工位>.calib.json）——不是配方，不编号。
        // 原来它们也被编了号：PLC 按号换型可能换到一个零工位的空方案上，号还会让真配方的自动号整体后移。
        // 按后缀先挡（不用读整份大标定表）；按内容的判据（下面 bIsRecipe）挡以后新加的旁挂 JSON
        if (isSidecarFileName(fi.fileName())) continue;
        RecipeInfo info;  // 20261031 ZJH 这一份的名片
        QString strErr;   // 20261031 ZJH 读不成的原因
        if (!readRecipeInfo(fi.absoluteFilePath(), &info, &strErr)) {  // 20261031 ZJH 主文件读不成
            // 20261021 ZJH HC13-P1（评审 B-I5）：主文件读不了、旁边的 .bak 读得了——按备份列进方案库（路径仍是主文件：换型 / PLC 按号准备时
            // 装载器读主文件，内容坏了就退 .bak 并报警）。原来坏的那一份从方案库里直接消失，按号换型根本走不到退备份那一步
            RecipeInfo infoBak;   // 20261021 ZJH 从备份读到的
            QString strBakErr;    // 20261021 ZJH 备份也读不了的原因（不报：报主文件的）
            // 20261031 ZJH 旁边有备份、备份读得成、且备份是配方：按备份列进方案库
            if (QFileInfo::exists(foundation::backupPathOf(fi.absoluteFilePath()))
                && readRecipeInfo(foundation::backupPathOf(fi.absoluteFilePath()), &infoBak, &strBakErr) && infoBak.bIsRecipe) {
                infoBak.strPath = fi.absoluteFilePath();   // 20261021 ZJH 路径指回主文件
                // 20261021 ZJH 文件里没写 name 时名字按「备份」的文件名兜底成了「x.json」/「x.recipe.json」——按主文件名重算（同 readRecipeInfo 的口径）
                if (infoBak.strName == QFileInfo(foundation::backupPathOf(fi.absoluteFilePath())).completeBaseName()) {
                    const QString strFile = fi.fileName();   // 20261021 ZJH 主文件名
                    // 20261031 ZJH 按主文件名重算显示名，规则同读名片
                    infoBak.strName = strFile.endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive)
                                          ? strFile.left(strFile.size() - static_cast<int>(qstrlen(".recipe.json")))
                                          : fi.completeBaseName();
                }
                // 20261031 ZJH 报一句「按备份列出」，原因写主文件的
                if (pErrors) *pErrors << QCoreApplication::translate("RecipeCatalog", "%1（按备份列出，换型时从备份载入）").arg(strErr);
                vec.push_back(infoBak);  // 20261031 ZJH 按备份读到的名片进表
                continue;
            }
            // 20260914 ZJH 一份坏方案不该让整个列表打不开：跳过它，把原因交给调用方。
            // 也**不能**静默跳过——用户会以为文件丢了去翻备份，而其实只是少了一个逗号
            if (pErrors) *pErrors << strErr;
            continue;
        }
        if (!info.bIsRecipe) {   // 20261015 ZJH 不是配方
            // 20261015 ZJH 别的旁挂 JSON（既没有 flow 也没有 stations）：静默跳过，它不是坏文件。
            // Q13b 评审 A-M9 / B-M12：但名字是 .recipe.json 的就是坏配方（缺 flow）——要报出来，不能从方案库里悄悄消失
            if (pErrors && fi.fileName().endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive)) {
                *pErrors << QCoreApplication::translate("RecipeCatalog", "%1 不是能用的配方：没写它用哪条流程（flow）").arg(fi.fileName());   // 20261015 ZJH 报出来（不悄悄消失）
            }
            continue;   // 20261015 ZJH 跳过这一条
        }
        vec.push_back(info);                        // 20261031 ZJH 读成且是配方：进表
    }
    assignRecipeNumbers(vec, mapOwners, pErrors);   // 20261015 ZJH Q13b：撞号的说明也进 pErrors
    return vec;  // 20261031 ZJH 交回编好号的方案清单
}

bool pinRecipeNumbers(const QVector<RecipeInfo>& vecRecipes, QString* pErr, QStringList* pFailedPaths, QStringList* pPinned) {   // 20261015 ZJH 见头文件
    QStringList lstFailed;   // 哪几份没写成，最后一起报——不能写成一份报一次，那样用户要点很多次
    // 20261015 ZJH Q13b-T1：没写成的那一份的路径另收一份（调用方据此让它不进方案库）；写成的记「名字 → 号」
    const auto failed = [pFailedPaths, &lstFailed](const RecipeInfo& info, const QString& strWhy) {
        lstFailed << strWhy;   // 20261015 ZJH 收进总说明
        if (pFailedPaths) *pFailedPaths << info.strPath;   // 20261015 ZJH 路径另收（调用方据此剔除）
    };
    for (const RecipeInfo& info : vecRecipes) {            // 20261031 ZJH 逐份把自动分到的号写进文件
        // 20260922 ZJH 已经有显式号的跳过：它本来就不漂移，重写一遍只会平白改动一个好好的文件
        if (info.bExplicitNo) continue;
        // 20261015 ZJH Q13b 评审 A-C1 / B-C1：撞号的那几份不写——文件里已经写着号，它此刻用的是临时号；写进去就是把原件（或拷贝）永久改了号
        if (info.bNoConflict) continue;
        if (info.nRecipeNo <= 0) continue;   // 理论上 assignRecipeNumbers 之后不会有，防御
        // 20261015 ZJH Q13b 评审 B-Q5：更新版本的程序存的文件不改写（同所有写方案的出口）——算写不进，这一份暂不进方案库
        QString strNewer;   // 20261015 ZJH 拒写的原因（不用，统一说法）
        if (refuseOverwriteNewer(info.strPath, &strNewer)) {   // 20261015 ZJH 更新版本的程序存的
            failed(info, QCoreApplication::translate("RecipeCatalog", "%1（更新版本的程序存的，不改写）").arg(info.strName));   // 20261015 ZJH 记下没写成的这一份
            continue;   // 20261015 ZJH 跳过这一条
        }

        QFile fin(info.strPath);  // 20261031 ZJH 先读原文
        if (!fin.open(QIODevice::ReadOnly)) { failed(info, QCoreApplication::translate("RecipeCatalog", "%1（读不开）").arg(info.strName)); continue; }   // 20261015 ZJH 读不开：算没写成
        QJsonParseError parseErr{};  // 20261031 ZJH 解析错误信息
        const QJsonDocument doc = QJsonDocument::fromJson(fin.readAll(), &parseErr);  // 20261031 ZJH 整份读进来解析
        fin.close();                 // 20261031 ZJH 读完就关，后面用原子写
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {          // 20261031 ZJH 读坏了或不是对象
            failed(info, QCoreApplication::translate("RecipeCatalog", "%1（不是合法 JSON）").arg(info.strName));   // 20261015 ZJH 记下没写成的这一份
            continue;
        }
        QJsonObject obj = doc.object();  // 20261031 ZJH 原文对象，只改编号键
        obj.insert(QStringLiteral("recipeNo"), info.nRecipeNo);   // **只动这一个键**，其余原样

        // 20260922 ZJH QSaveFile：固化编号会连着改好几份文件，中途断电/断网盘的话，
        // 用 QFile 会留下一份截断的方案——那比编号漂移严重得多。原子改名，要么旧的完整要么新的完整
        QSaveFile fout(info.strPath);
        if (!fout.open(QIODevice::WriteOnly)) { failed(info, QCoreApplication::translate("RecipeCatalog", "%1（写不了）").arg(info.strName)); continue; }   // 20261015 ZJH 写不了（只读、被占用）：算没写成
        fout.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));  // 20261031 ZJH 缩进写出（还在临时文件里，提交才替换）
        if (!fout.commit()) {   // 20261015 ZJH 改名失败
            failed(info, QCoreApplication::translate("RecipeCatalog", "%1（保存失败）").arg(info.strName));   // 20261015 ZJH 记下没写成的这一份
            continue;   // 20261015 ZJH 跳过这一条
        }
        if (pPinned) *pPinned << QStringLiteral("%1 → %2").arg(QFileInfo(info.strPath).fileName()).arg(info.nRecipeNo);   // 20261015 ZJH 审计用
    }
    if (!lstFailed.isEmpty()) {  // 20261031 ZJH 有写不成的
        // 20261031 ZJH 把写不成的几份一起报
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "这几份的编号没能固化：%1").arg(lstFailed.join(QCoreApplication::translate("RecipeCatalog", "、")));
        return false;            // 20261031 ZJH 有任一份没固化
    }
    return true;                 // 20261031 ZJH 全部写成
}

bool clearRecipeNumber(const QString& strPath, QString* pErr) {   // 20261015 ZJH 见头文件
    // 20261015 ZJH Q13b 评审 A-C1：给撞号的那一份「重新分号」——去掉文件里写的号，下一次扫描按新文件分号并写死
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20261015 ZJH 更新版本的程序存的：不改写（原因已写进 pErr）
    QFile fin(strPath);                                       // 20261015 ZJH 先读原文
    if (!fin.open(QIODevice::ReadOnly)) {                     // 20261015 ZJH 读不开
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "打不开 %1：%2").arg(QFileInfo(strPath).fileName(), fin.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    QJsonParseError parseErr{};                               // 20261015 ZJH 解析结果
    const QJsonDocument doc = QJsonDocument::fromJson(fin.readAll(), &parseErr);   // 20261015 ZJH 解析
    fin.close();   // 20261015 ZJH 读完即关
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {   // 20261015 ZJH 坏文件：不动
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 不是合法 JSON").arg(QFileInfo(strPath).fileName());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    QJsonObject obj = doc.object();                           // 20261015 ZJH 原文
    obj.remove(QStringLiteral("recipeNo"));                   // **只动这一个键**，其余原样
    QSaveFile fout(strPath);                                  // 20261015 ZJH 原子写：断电不留半截
    if (!fout.open(QIODevice::WriteOnly)) {                   // 20261015 ZJH 写不了（只读、被占用）
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "写不了 %1：%2").arg(QFileInfo(strPath).fileName(), fout.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    fout.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));   // 20261015 ZJH 写回
    if (!fout.commit()) {                                     // 20261015 ZJH 改名失败
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "保存 %1 失败：%2").arg(QFileInfo(strPath).fileName(), fout.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    return true;   // 20261015 ZJH 去掉了（调用方重扫）
}

bool readRecipeStartup(const QString& strPath, RecipeStartup* pOut, QString* pErr) {   // 20261015 ZJH 见头文件
    if (!pOut) return false;                                  // 20261015 ZJH 没地方放：调用方用错
    *pOut = RecipeStartup{};                                  // 20261015 ZJH 先清（失败时调用方拿到的是「都没设」）
    QFile f(strPath);                                         // 20261015 ZJH 配置文件
    if (!f.exists()) return true;   // 20261015 ZJH 没有这份配置 = 都没设（今天的行为）
    if (!f.open(QIODevice::ReadOnly)) {                       // 20261015 ZJH 在、但读不开（被占用、没权限）
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "打不开 %1：%2").arg(QFileInfo(strPath).fileName(), f.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    QJsonParseError je{};                                     // 20261015 ZJH 解析结果
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);   // 20261015 ZJH 解析
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {   // 20261015 ZJH 坏了
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 不是合法 JSON：%2").arg(QFileInfo(strPath).fileName(), je.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    const QJsonObject o = doc.object();                       // 20261015 ZJH 顶层
    pOut->strDefaultFile = o.value(QStringLiteral("default")).toString().trimmed();   // 20261015 ZJH 缺省配方的文件名
    pOut->strLastFile = o.value(QStringLiteral("last")).toString().trimmed();         // 20261015 ZJH 上次那份的文件名
    // 20261015 ZJH Q13b 评审 A-C1：号归属记录 {"3": "a.json", …}；键不是正整数、值不是文字的跳过
    const QJsonObject oOwners = o.value(QStringLiteral("owners")).toObject();
    for (auto it = oOwners.constBegin(); it != oOwners.constEnd(); ++it) {   // 20261015 ZJH 逐条
        bool bNum = false;                                    // 20261015 ZJH 键是不是整数
        const int nNo = it.key().toInt(&bNum);   // 20261015 ZJH 键转成号
        const QString strFile = it.value().toString().trimmed();   // 20261015 ZJH 文件名
        if (bNum && nNo > 0 && !strFile.isEmpty()) pOut->mapOwners.insert(nNo, strFile);   // 20261015 ZJH 合法的才收
    }
    return true;   // 20261015 ZJH 读成了
}

bool writeRecipeStartup(const QString& strPath, const RecipeStartup& st, QString* pErr) {   // 20261015 ZJH 见头文件
    QJsonObject o;                                            // 20261015 ZJH 要写的内容（空项不写）
    if (!st.strDefaultFile.isEmpty()) o.insert(QStringLiteral("default"), st.strDefaultFile);   // 20261015 ZJH 缺省配方的文件名
    if (!st.strLastFile.isEmpty()) o.insert(QStringLiteral("last"), st.strLastFile);   // 20261015 ZJH 上次那份的文件名
    if (!st.mapOwners.isEmpty()) {                            // 20261015 ZJH Q13b 评审 A-C1：号归属记录
        QJsonObject oOwners;                                  // 20261015 ZJH {"号": "文件名"}
        for (auto it = st.mapOwners.constBegin(); it != st.mapOwners.constEnd(); ++it) oOwners.insert(QString::number(it.key()), it.value());   // 20261015 ZJH 逐条：号 → 文件名
        o.insert(QStringLiteral("owners"), oOwners);   // 20261015 ZJH 写进去
    }
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261015 ZJH config 目录可能还没有（建不成时下面 open 报原因）
    QSaveFile f(strPath);   // 20261015 ZJH 原子写：断电不留半截
    if (!f.open(QIODevice::WriteOnly)) {                      // 20261015 ZJH 写不了
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "写不了 %1：%2").arg(QFileInfo(strPath).fileName(), f.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));   // 20261015 ZJH 写内容
    if (!f.commit()) {                                        // 20261015 ZJH 改名失败
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "保存 %1 失败：%2").arg(QFileInfo(strPath).fileName(), f.errorString());   // 20261015 ZJH 写原因（调用方要看）
        return false;   // 20261015 ZJH 失败（原因已写进出参）
    }
    return true;   // 20261015 ZJH 写成了
}

QString resolveStartupRecipe(const QString& strRecipeDir, const RecipeStartup& st, QStringList* pSkipped) {   // 20261015 ZJH 见头文件
    const QDir dir(strRecipeDir);   // 20261015 ZJH 方案目录
    // 20261015 ZJH 缺省配方优先（照 MERLIC：启动自动准备缺省配方），其次上次那份；文件不在了就往下退。
    // **文件在、但读不开或坏了不往下退**：交给装载那一步报出错（悄悄换成下一份就是跑错配方）
    for (const QString& strFile : {st.strDefaultFile, st.strLastFile}) {   // 20261015 ZJH 两个候选
        if (strFile.isEmpty()) continue;   // 20261015 ZJH 没设
        const auto skip = [pSkipped, &strFile](const QString& strWhy) {   // 20261015 ZJH 记下跳过的原因（调用方记日志）
            if (pSkipped) *pSkipped << QStringLiteral("%1：%2").arg(strFile, strWhy);   // 20261015 ZJH 文件名：原因
        };
        // 20261015 ZJH Q13b 评审 A-M7：只认方案目录顶层的文件名——带路径分隔符、「.」「..」（手改坏的配置）不认
        if (strFile.contains(QLatin1Char('/')) || strFile.contains(QLatin1Char('\\')) || strFile == QStringLiteral(".") || strFile == QStringLiteral("..")) {
            skip(QCoreApplication::translate("RecipeCatalog", "不是方案目录里的文件名"));   // 20261015 ZJH 记下不认的原因
            continue;   // 20261015 ZJH 跳过这一条
        }
        if (isSidecarFileName(strFile)) {   // 20261015 ZJH 点名了旁挂文件（流程 / 布局 / 标定表）：装出来是零工位的空方案，不认
            skip(QCoreApplication::translate("RecipeCatalog", "不是配方（流程、界面布局或标定表）"));   // 20261015 ZJH 记下不认的原因
            continue;   // 20261015 ZJH 跳过这一条
        }
        const QString strPath = dir.absoluteFilePath(strFile);   // 20261015 ZJH 绝对路径
        if (!QFileInfo(strPath).isFile()) {   // 20261015 ZJH 不在了（删了、改了文件名）或是个目录
            skip(QCoreApplication::translate("RecipeCatalog", "文件不在了"));   // 20261015 ZJH 记下不认的原因
            continue;   // 20261015 ZJH 跳过这一条
        }
        RecipeInfo info;     // 20261015 ZJH 名片
        QString strErr;      // 20261015 ZJH 读不了的原因（不用：交给装载那一步报）
        if (readRecipeInfo(strPath, &info, &strErr) && !info.bIsRecipe) {   // 20261015 ZJH 读得了、但不是配方（别的 JSON）
            skip(QCoreApplication::translate("RecipeCatalog", "不是配方（既没有流程也没有工位表）"));   // 20261015 ZJH 记下不认的原因
            continue;   // 20261015 ZJH 跳过这一条
        }
        return strPath;   // 20261015 ZJH 就是它（读不了、坏了的也交回：装载那一步报出错，不悄悄换成下一份）
    }
    return QString();   // 20261015 ZJH 都没有：调用方退回 recipes/default.json / 内建缺省
}

// 20261031 ZJH 按编号找方案清单里的下标
int indexOfRecipeNo(const QVector<RecipeInfo>& vecRecipes, int nRecipeNo) {
    for (int i = 0; i < vecRecipes.size(); ++i) {  // 20261031 ZJH 逐条比编号
        if (vecRecipes[i].nRecipeNo == nRecipeNo) return i;  // 20261031 ZJH 找到即返回下标
    }
    return -1;   // 20260914 ZJH 找不到返回 -1，不是 0——0 是合法下标，返回它会让调用方拿到第一份方案
}

}
