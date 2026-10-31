// 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」该列什么（见头文件）
#include "RecipeMenus.h"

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

}  // namespace quartz::ui
