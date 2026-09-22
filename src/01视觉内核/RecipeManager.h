#pragma once
// 20260914 ZJH M1-T2（D4）：方案管理与换型。方案库的扫描/编号在 RecipeCatalog（纯函数，另有用例），
// 本类管的是**换型这件事本身**：停机 → 换方案 → 重装配 → 启动，任何一步失败都要回到换型前的样子。
//
// **本类不认识 SolutionAssembler**：停机/装配/启动三件事由组合根（main.cpp）以回调注入，同
// `RunWindow::setRunControl` 的既有做法。这样换型的编排与回滚逻辑可以用假回调完整单测——而那正是
// 最该测的部分：回滚只在出错时才走，靠手工操作几乎撞不到。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §2
#include "RecipeCatalog.h"
#include "Solution.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::vision {

class RecipeManager : public QObject {
    Q_OBJECT
public:
    // 20260914 ZJH 三件事都返回"成不成"并把原因写进出参。为什么停机也要能失败：工位可能卡在一条
    // 长算子里停不下来，那时候**绝不能**接着往下换方案——旧流程还在跑，新方案的参数灌进去就是两不像
    using StopAllFn  = std::function<bool(QString* pErr)>;
    using BuildFn    = std::function<bool(QString* pErr)>;    // 按 m_solution 当前内容重建装配
    using StartAllFn = std::function<bool(QString* pErr)>;

    // 20260914 ZJH strCurrentPath 是启动时那份方案的来源路径（main.cpp 已经知道它）。
    // 空串 = 内建缺省方案，此时换型仍可用，只是"回滚目标"退化成内存里那份快照
    RecipeManager(Solution& solution, const QString& strCurrentPath, QObject* pParent = nullptr);

    void setAssembler(StopAllFn fnStop, BuildFn fnBuild, StartAllFn fnStart);

    // 20260922 ZJH **装载器**（配方层，用户 09-22）。缺省是 Solution::load，也就是今天的行为；
    // 组合根注入一个认得 `.recipe.json` 的版本（loadSolutionFile）之后，换型就能切到配方上。
    // 为什么走注入而不是让本类直接认配方：本类**刻意不认识** SolutionAssembler，
    // 为的是回滚那条几乎撞不到的路径可以被完整单测（见类头注释）；认配方要拖进 ToolRegistry
    // 与流程目录两样东西，那条测试上的好处就没了。装载器同理——注进来的是"怎么装"，不是装配器
    using LoadFn = std::function<bool(const QString& strPath, Solution* pOut, QString* pErr)>;
    void setLoader(LoadFn fnLoad) { m_fnLoad = std::move(fnLoad); }

    // 20260914 ZJH 重扫方案目录。换型前不自动扫——扫盘是几十毫秒的事，摆在换型路径上会让节拍里
    // 多一段与换型本身无关的等待；界面在打开下拉菜单时调它就够了
    void rescan(const QString& strDir);
    const QVector<RecipeInfo>& recipes() const { return m_vecRecipes; }
    const QStringList& scanErrors() const { return m_lstScanErrors; }

    QString currentPath() const { return m_strCurrentPath; }
    // 20260914 ZJH 当前方案的型号。扫过表才知道（要拿路径去表里查），没扫过或不在表里返回 0
    int currentRecipeNo() const;

    // 20260914 ZJH 按型号换型。**整个过程要么换成，要么回到换型前的样子**，不留中间态。
    // 失败时 pErr 里是"为什么没换成"；若连回滚也失败，pErr 里会**同时**点明这一点——那是需要人到现场的状况，
    // 不能让它长得像一次普通的失败
    bool switchTo(int nRecipeNo, QString* pErr);
    // 20260914 ZJH 按路径换（「打开」入口用）。与 switchTo 同一套编排与回滚
    bool openPath(const QString& strPath, QString* pErr);

signals:
    // 20260914 ZJH 换成了。带上新方案的名片，界面据此刷标题/下拉选中项
    void recipeChanged(const RecipeInfo& info);
    // 20260914 ZJH 换型开始/结束。界面接它去灰化并显示「换型中：X」。**结束一定会发**（成败都发），
    // 否则失败时界面会永远灰着——那比换型失败本身更糟，用户连重试按钮都点不了
    void switching(bool bBusy, const QString& strWhat);

private:
    // 20260914 ZJH 换型的公共编排。两个公开入口（按号/按路径）只是找路径的方式不同，编排完全一样，
    // 抄两遍必然分叉——而分叉的那一半多半是回滚，正是最不常走、最难发现走错了的那一半
    bool switchToPath(const QString& strPath, QString* pErr);
    // 20260914 ZJH 把 m_solution 恢复成快照并重新装配启动。返回回滚本身成不成
    bool rollback(const QJsonObject& snapshot, const QString& strPath, QString* pErr);

    Solution&           m_solution;
    QString             m_strCurrentPath;
    QVector<RecipeInfo> m_vecRecipes;
    QStringList         m_lstScanErrors;
    LoadFn      m_fnLoad;   // 20260922 ZJH 空 = 用 Solution::load（今天的行为）
    StopAllFn           m_fnStop;
    BuildFn             m_fnBuild;
    StartAllFn          m_fnStart;
};


// 20260922 ZJH **存盘目标该落到哪一份方案文件上**（用户 09-22 要做配方层时挖出来的真缺陷）。
// 症状：换型到 B、在编辑器里点「保存」，**B 的内容写进了 A 的文件**——一次点击损坏两份方案。
// 根因是状态被抄了一份又没人同步：RunWindow / EditorWindow 的 m_strSolutionPath 都只在**构造时**
// 赋值（RunWindow.cpp:57、EditorWindow.cpp:365 处的构造），而换型（09-15 才加）压根不更新它们。
// 这个故障 09-04 修过一次（见 RunWindow::closeEvent 的注释原文「一次操作两处静默损坏」），
// 当时修的是 --solution 那条路；换型功能后来把同一个口子重新打开了。
// 所以这次不补 setter、也不接信号——**抄一份就一定会有忘记同步的那一天**。
// 改成存盘时现问：当前方案路径以 RecipeManager 为准，它是唯一知道"现在跑的是哪一份"的人。
// 抽成自由函数是为了能被单元用例直接钉住：两个窗口都是 QWidget，测试进程只有 QCoreApplication，
// 建部件会当场中止，而这条判据是纯字符串逻辑，可以真跑。
//   strCurrentRecipePath —— RecipeManager::currentPath()，换过型就是新那份（可能为空）
//   strStartupPath       —— 启动时 main.cpp 算出来的那个路径（可能为空 = 内建缺省方案）
// 返回空串表示"用 Solution::defaultPath()"，由调用方兜底（保持与既有 closeEvent 一致的口径）
QString solutionSavePath(const QString& strCurrentRecipePath, const QString& strStartupPath);

}
