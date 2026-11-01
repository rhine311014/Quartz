#pragma once
// ============================================================================
// 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」该列什么（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a4、§2 P2a-10）——纯逻辑，测试进程里直接跑。
// 方案 = 流程（RecipeInfo::strFlow）；老格式单文件方案（strFlow 空）归成一个「老格式方案」组，配方下拉照旧全列它们。
// 开着某个方案：配方下拉只列这个方案的配方；没打开方案（临时空方案、开着库外文件）：列全部（照旧，下拉里选一份就切过去）
// ============================================================================
#include "RecipeCatalog.h"   // vision::RecipeInfo

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261024 ZJH 一份配方属于哪个方案组：流程名；老格式单文件方案 = 空串（归成一组）
QString recipeGroupKey(const vision::RecipeInfo& info);

// 20261024 ZJH 两个下拉的内容
struct RecipeMenus {
    QStringList lstSolutionKeys;                 // 20261024 ZJH 方案组（按方案库里第一次出现的先后）
    int nCurrentSolution = -1;                   // 20261024 ZJH 开着的那个组（-1 = 没打开方案）
    QVector<vision::RecipeInfo> vecShownRecipes;  // 20261024 ZJH 配方下拉列的（开着的组的；没打开方案时全部）
    int nCurrentRecipe = -1;                     // 20261024 ZJH 开着的那份在 vecShownRecipes 里的下标（-1 = 不在）
};

// 20261024 ZJH vecAll = 方案库（RecipeManager::recipes()，按号排好的）；nCurrentNo = 开着的配方号（0 = 没有 / 不在库里）
RecipeMenus buildRecipeMenus(const QVector<vision::RecipeInfo>& vecAll, int nCurrentNo);

// 20261024 ZJH 某个方案组里号最小的那份在 vecAll 里的下标（选了方案就换到它）；组里没有交回 -1
int firstRecipeOfGroup(const QVector<vision::RecipeInfo>& vecAll, const QString& strKey);

// 20261102 ZJH P4-1（用户 11-01 现场走查第 1 条「（老格式方案）看不懂」）：方案下拉每一项的字，与 menus.lstSolutionKeys 一一对应。
// 流程方案写流程名；老格式单文件方案那一组写它的文件名（不带 .json）加「（单文件方案）」——一份写一个名字，两份写两个，多了写前两个加「等 N 个」
QStringList solutionMenuLabels(const RecipeMenus& menus, const QVector<vision::RecipeInfo>& vecAll);

}  // namespace quartz::ui
