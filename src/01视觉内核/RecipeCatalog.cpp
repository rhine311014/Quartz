#include "RecipeCatalog.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>   // 20260922 ZJH 固化编号要原子写
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

bool readRecipeInfo(const QString& strPath, RecipeInfo* pOut, QString* pErr) {
    if (!pOut) return false;
    QFile file(strPath);
    if (!file.open(QIODevice::ReadOnly)) {
        // 20260914 ZJH 带上系统给的原因（权限不足 / 被占用 / 路径不存在）：只说"读不开"用户无从下手
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "打不开 %1：%2").arg(QFileInfo(strPath).fileName(), file.errorString());
        return false;
    }
    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError) {
        // 20260914 ZJH 把**偏移量**一起报出来：方案 JSON 常常是手改坏的，"第 N 个字符附近"能让人直接跳过去
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 不是合法 JSON：%2（位置 %3）")
                              .arg(QFileInfo(strPath).fileName(), parseErr.errorString())
                              .arg(parseErr.offset);
        return false;
    }
    if (!doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "%1 的顶层不是对象").arg(QFileInfo(strPath).fileName());
        return false;
    }
    const QJsonObject obj = doc.object();
    pOut->strPath = strPath;
    pOut->strName = obj.value(QStringLiteral("name")).toString();
    if (pOut->strName.isEmpty()) {
        // 20260914 ZJH 没写 name：退回文件名（不带扩展名）。空着不行——下拉菜单里会出现一条没有字的项，
        // 用户根本选不了它，也不知道那是什么
        pOut->strName = QFileInfo(strPath).completeBaseName();
    }
    // 20260914 ZJH recipeNo 是 D4 新增的键，老方案没有。toInt 缺省 0 = "没写"，由 assignRecipeNumbers 补。
    // 只认 >0 的整数：0 与负数都不是合法型号，当成没写处理（而不是原样留着让 PLC 去问一个负数）
    const int nNo = obj.value(QStringLiteral("recipeNo")).toInt(0);
    pOut->nRecipeNo = nNo > 0 ? nNo : 0;
    pOut->bExplicitNo = nNo > 0;
    pOut->bNoConflict = false;
    // 20260922 ZJH **配方层**（用户 09-22）：有 flow 键就说明这是一份 `.recipe.json`——它只装参数，
    // 装载时要先读 flows/<flow>.flow.json 再合成。老的整份方案没有这个键，strFlow 留空。
    // 这里只**认出**是哪一种，不去读那个流程文件：名片函数的约定是"只读 name 与 recipeNo、
    // 不解析工位与流程"（见头文件），扫目录时为每一份都去连读第二个文件会把打开下拉的开销翻倍
    pOut->strFlow = obj.value(QStringLiteral("flow")).toString();
    // 20260922 ZJH 名字兜底那一段在上面已经跑过了，但对 .recipe.json 要**再修一次**：
    // completeBaseName() 对 "φ8小件.recipe.json" 给出的是 "φ8小件.recipe"（它只去掉最后一个扩展名），
    // 下拉里会显示成「φ8小件.recipe」。只在没写 name 时才走到这里
    if (!pOut->strFlow.isEmpty() && obj.value(QStringLiteral("name")).toString().isEmpty()) {
        const QString strFile = QFileInfo(strPath).fileName();
        if (strFile.endsWith(QStringLiteral(".recipe.json"), Qt::CaseInsensitive)) {
            pOut->strName = strFile.left(strFile.size() - static_cast<int>(qstrlen(".recipe.json")));
        }
    }
    return true;
}

void assignRecipeNumbers(QVector<RecipeInfo>& vecRecipes) {
    // 20260914 ZJH 第一遍：显式号先占位，**先来的留住**。为什么不是"后来的覆盖"——用户在方案里手写
    // recipeNo 就是为了钉住"这份方案永远是 5 号"，PLC 那头的型号表照着它写。让后来的抢走，等于新增一份
    // 方案就悄悄改了产线的对应关系，而且改的是**别人**那一份，出事时根本想不到是这里
    QSet<int> setTaken;
    for (RecipeInfo& info : vecRecipes) {
        if (!info.bExplicitNo) continue;
        if (setTaken.contains(info.nRecipeNo)) {
            // 20260914 ZJH 撞号：本条降级成"没写号"，走下面的自动补。**标记出来让界面显示**——
            // 静默挑一个就是在赌：PLC 送来这个号时有两份方案都自称是它，赌错了就是拿错配方测错件
            info.bNoConflict = true;
            info.bExplicitNo = false;
            info.nRecipeNo = 0;
            continue;
        }
        setTaken.insert(info.nRecipeNo);
    }
    // 20260914 ZJH 第二遍：其余按本表顺序，从 1 起依次填还没被占用的最小号
    int nNext = 1;
    for (RecipeInfo& info : vecRecipes) {
        if (info.bExplicitNo) continue;
        while (setTaken.contains(nNext)) ++nNext;   // 跳过已被显式号占住的
        info.nRecipeNo = nNext;
        setTaken.insert(nNext);
        ++nNext;
    }
}

QVector<RecipeInfo> scanRecipes(const QString& strDir, QStringList* pErrors) {
    QVector<RecipeInfo> vec;
    QDir dir(strDir);
    if (!dir.exists()) {
        // 20260914 ZJH 目录不存在不是错误（第一次启动、或者用户把 recipes 整个搬走了）：返回空表。
        // 但要说一声——空表与"目录没了"在界面上长得一样，而后者用户该知道
        if (pErrors) *pErrors << QCoreApplication::translate("RecipeCatalog", "方案目录不存在：%1").arg(strDir);
        return vec;
    }
    // 20260914 ZJH 按**文件名**排序（QDir::Name），不是修改时间。编号要稳定：按时间排会让"今天改过
    // 哪份方案"影响到 PLC 的型号对应关系——改一下参数，型号号就变了，这是绝不能有的
    const QFileInfoList lstFiles = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo& fi : lstFiles) {
        // 20260922 ZJH **流程文档不是配方**，不进换型下拉（用户 09-22：「流程是流程配方是配方」）。
        // 流程本来住在 flows/ 目录，正常不会出现在这里；但现场手工拷文件是常事，
        // 一份 .flow.json 落进 recipes/ 就会在换型下拉里多出一个"切过去会把参数全变成基准值"的
        // 危险选项。静默跳过而不报错：它不是坏文件，只是放错了地方
        if (fi.fileName().endsWith(QStringLiteral(".flow.json"), Qt::CaseInsensitive)) continue;
        RecipeInfo info;
        QString strErr;
        if (!readRecipeInfo(fi.absoluteFilePath(), &info, &strErr)) {
            // 20260914 ZJH 一份坏方案不该让整个列表打不开：跳过它，把原因交给调用方。
            // 也**不能**静默跳过——用户会以为文件丢了去翻备份，而其实只是少了一个逗号
            if (pErrors) *pErrors << strErr;
            continue;
        }
        vec.push_back(info);
    }
    assignRecipeNumbers(vec);
    return vec;
}

bool pinRecipeNumbers(const QVector<RecipeInfo>& vecRecipes, QString* pErr) {
    QStringList lstFailed;   // 哪几份没写成，最后一起报——不能写成一份报一次，那样用户要点很多次
    for (const RecipeInfo& info : vecRecipes) {
        // 20260922 ZJH 已经有显式号的跳过：它本来就不漂移，重写一遍只会平白改动一个好好的文件
        if (info.bExplicitNo) continue;
        if (info.nRecipeNo <= 0) continue;   // 理论上 assignRecipeNumbers 之后不会有，防御

        QFile fin(info.strPath);
        if (!fin.open(QIODevice::ReadOnly)) { lstFailed << QCoreApplication::translate("RecipeCatalog", "%1（读不开）").arg(info.strName); continue; }
        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(fin.readAll(), &parseErr);
        fin.close();
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            lstFailed << QCoreApplication::translate("RecipeCatalog", "%1（不是合法 JSON）").arg(info.strName);
            continue;
        }
        QJsonObject obj = doc.object();
        obj.insert(QStringLiteral("recipeNo"), info.nRecipeNo);   // **只动这一个键**，其余原样

        // 20260922 ZJH QSaveFile：固化编号会连着改好几份文件，中途断电/断网盘的话，
        // 用 QFile 会留下一份截断的方案——那比编号漂移严重得多。原子改名，要么旧的完整要么新的完整
        QSaveFile fout(info.strPath);
        if (!fout.open(QIODevice::WriteOnly)) { lstFailed << QCoreApplication::translate("RecipeCatalog", "%1（写不了）").arg(info.strName); continue; }
        fout.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        if (!fout.commit()) lstFailed << QCoreApplication::translate("RecipeCatalog", "%1（保存失败）").arg(info.strName);
    }
    if (!lstFailed.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("RecipeCatalog", "这几份的编号没能固化：%1").arg(lstFailed.join(QCoreApplication::translate("RecipeCatalog", "、")));
        return false;
    }
    return true;
}

int indexOfRecipeNo(const QVector<RecipeInfo>& vecRecipes, int nRecipeNo) {
    for (int i = 0; i < vecRecipes.size(); ++i) {
        if (vecRecipes[i].nRecipeNo == nRecipeNo) return i;
    }
    return -1;   // 20260914 ZJH 找不到返回 -1，不是 0——0 是合法下标，返回它会让调用方拿到第一份方案
}

}
