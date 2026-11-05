// 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」该列什么（见头文件）
#include "RecipeMenus.h"

#include <QCoreApplication>   // 20261102 ZJH P4-1：老格式那一组的说法要译
#include <QFileInfo>          // 20261102 ZJH P4-1：取文件名（不带扩展名）

namespace quartz::ui {

// 20261031 ZJH 一份配方归哪个方案组：按流程名分
QString recipeGroupKey(const vision::RecipeInfo& info) {
    return info.strFlow;   // 20261024 ZJH 流程名；老格式单文件方案没有流程 = 空串（归成一组）
}

// 20261031 ZJH 算顶栏「方案 ▾ / 配方 ▾」两个下拉各列什么、当前选中哪一项
RecipeMenus buildRecipeMenus(const QVector<vision::RecipeInfo>& vecAll, int nCurrentNo) {
    RecipeMenus menus;          // 20261024 ZJH 结果
    QString strCurrentKey;      // 20261024 ZJH 开着的那份所在的组
    bool bHasCurrent = false;   // 20261024 ZJH 开着的那份在不在方案库里
    for (const vision::RecipeInfo& info : vecAll) {   // 20261024 ZJH 逐份（方案库的先后）
        const QString strKey = recipeGroupKey(info);   // 20261024 ZJH 它的组
        if (!menus.lstSolutionKeys.contains(strKey)) menus.lstSolutionKeys << strKey;   // 20261024 ZJH 第一次见：记一个方案
        if (nCurrentNo > 0 && info.nRecipeNo == nCurrentNo) {   // 20261024 ZJH 开着的那份
            strCurrentKey = strKey;                    // 20261031 ZJH 记下开着那份的组
            bHasCurrent = true;                        // 20261031 ZJH 开着的那份在方案库里
        }
    }
    if (bHasCurrent) menus.nCurrentSolution = static_cast<int>(menus.lstSolutionKeys.indexOf(strCurrentKey));   // 20261024 ZJH 开着的组
    for (const vision::RecipeInfo& info : vecAll) {   // 20261024 ZJH 配方下拉：开着的组的；没打开方案时全部
        if (bHasCurrent && recipeGroupKey(info) != strCurrentKey) continue;   // 20261024 ZJH 别的方案的：不列
        if (bHasCurrent && info.nRecipeNo == nCurrentNo) menus.nCurrentRecipe = static_cast<int>(menus.vecShownRecipes.size());   // 20261024 ZJH 开着的那份的下标
        menus.vecShownRecipes << info;                // 20261031 ZJH 列进配方下拉
    }
    return menus;   // 20261024 ZJH 交回
}

// 20261031 ZJH 组里配方号最小的那份在 vecAll 里的下标
int firstRecipeOfGroup(const QVector<vision::RecipeInfo>& vecAll, const QString& strKey) {
    int nBest = -1;   // 20261024 ZJH 号最小的那份的下标
    for (int i = 0; i < vecAll.size(); ++i) {   // 20261024 ZJH 逐份
        if (recipeGroupKey(vecAll.at(i)) != strKey) continue;   // 20261024 ZJH 别的组
        if (nBest < 0 || vecAll.at(i).nRecipeNo < vecAll.at(nBest).nRecipeNo) nBest = i;   // 20261024 ZJH 号更小：换它
    }
    return nBest;   // 20261024 ZJH 交回（-1 = 组里没有）
}

// 20261102 ZJH P4-1：方案下拉每一项的字（见头文件）
QStringList solutionMenuLabels(const RecipeMenus& menus, const QVector<vision::RecipeInfo>& vecAll) {
    QStringList lstOld;   // 20261102 ZJH 老格式单文件方案的文件名（不带 .json，按方案库先后）
    for (const vision::RecipeInfo& info : vecAll) {   // 20261102 ZJH 逐份
        if (recipeGroupKey(info).isEmpty()) lstOld << QFileInfo(info.strPath).completeBaseName();   // 20261102 ZJH 老格式那一组的：记文件名
    }
    QString strOld;   // 20261102 ZJH 那一组写的名字
    if (lstOld.size() <= 2) {   // 20261102 ZJH 一两份：都写
        strOld = lstOld.join(QCoreApplication::translate("RecipeMenus", "、"));   // 20261102 ZJH 分隔符也译（英文用逗号）
    } else {                    // 20261102 ZJH 多了：前两个加「等 N 个」（下拉不被撑宽，全部在配方下拉里列着）
        strOld = QCoreApplication::translate("RecipeMenus", "%1、%2 等 %3 个").arg(lstOld.at(0), lstOld.at(1)).arg(lstOld.size());
    }
    QStringList lst;   // 20261102 ZJH 结果（与 lstSolutionKeys 一一对应）
    for (const QString& strKey : menus.lstSolutionKeys) {   // 20261102 ZJH 逐个方案组
        // 20261102 ZJH 流程方案写流程名；老格式那一组写文件名加「（单文件方案）」
        lst << (strKey.isEmpty() ? QCoreApplication::translate("RecipeMenus", "%1（单文件方案）").arg(strOld) : strKey);
    }
    return lst;   // 20261102 ZJH 交回
}

}  // namespace quartz::ui
