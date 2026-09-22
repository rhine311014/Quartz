#include "RecipeManager.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：换型记审计

#include <QFileInfo>

namespace quartz::vision {

// 20260922 ZJH 见头文件。判据只有一句话：**以「现在跑的是哪一份」为准**。
// 先按今天的错误行为（直接返回 strStartupPath）实现过一版并跑出红：
// 「换过型」与「启动自内建缺省、之后换到具名方案」两条断言失败，另外三条绿——
// 也就是说这条用例确实抓得住那个 bug，不是恒真式。这里才是正确版。
QString solutionSavePath(const QString& strCurrentRecipePath, const QString& strStartupPath) {
    // 换型成功那一刻 RecipeManager 就把 m_strCurrentPath 换成了新那份，所以它非空时一定是最新的实情。
    // 注意不能写成"两者取非空的那个"就完事：顺序是有讲究的——**当前优先于启动**，
    // 反过来写会退化成今天这个 bug（启动路径几乎总是非空，当前那份就永远轮不到）
    if (!strCurrentRecipePath.isEmpty()) return strCurrentRecipePath;
    // 没有换型能力（没接 RecipeManager），或者起来之后一次型都没换过：启动时读的那份就是现在跑的那份
    return strStartupPath;   // 两个都空 = 内建缺省方案，返回空串让调用方落到 Solution::defaultPath()
}


RecipeManager::RecipeManager(Solution& solution, const QString& strCurrentPath, QObject* pParent)
    : QObject(pParent), m_solution(solution), m_strCurrentPath(strCurrentPath) {}

void RecipeManager::setAssembler(StopAllFn fnStop, BuildFn fnBuild, StartAllFn fnStart) {
    // 20260914 ZJH std::move 而不是拷贝：三个都是捕获了装配器引用的闭包，拷贝没有意义（同 RunWindow::setRunControl）
    m_fnStop = std::move(fnStop);
    m_fnBuild = std::move(fnBuild);
    m_fnStart = std::move(fnStart);
}

void RecipeManager::rescan(const QString& strDir) {
    m_lstScanErrors.clear();
    m_vecRecipes = scanRecipes(strDir, &m_lstScanErrors);
}

int RecipeManager::currentRecipeNo() const {
    // 20260914 ZJH 按路径在表里反查。用 QFileInfo 规范化两边再比：一边可能是命令行给的相对路径，
    // 另一边是扫目录得到的绝对路径，直接比字符串会把同一份方案认成两份
    const QString strMine = QFileInfo(m_strCurrentPath).canonicalFilePath();
    if (strMine.isEmpty()) return 0;   // 内建缺省方案（没有文件），或者文件已经不在了
    for (const RecipeInfo& info : m_vecRecipes) {
        if (QFileInfo(info.strPath).canonicalFilePath() == strMine) return info.nRecipeNo;
    }
    return 0;
}

bool RecipeManager::switchTo(int nRecipeNo, QString* pErr) {
    const int nIdx = indexOfRecipeNo(m_vecRecipes, nRecipeNo);
    if (nIdx < 0) {
        // 20260914 ZJH 找不到这个号：**就地失败**，一个字都不动。这条是给 PLC 送来一个不存在的型号
        // 留的——那时候机器绝不能"猜一个最接近的"或者退到第一份配方开跑，那是会流出不良品的失败方式
        if (pErr) *pErr = QStringLiteral("没有 %1 号方案").arg(nRecipeNo);
        return false;
    }
    return switchToPath(m_vecRecipes[nIdx].strPath, pErr);
}

bool RecipeManager::openPath(const QString& strPath, QString* pErr) {
    return switchToPath(strPath, pErr);
}

bool RecipeManager::switchToPath(const QString& strPath, QString* pErr) {
    if (!m_fnStop || !m_fnBuild || !m_fnStart) {
        // 20260914 ZJH 三件事没注全就不许换：少任何一个都会让换型半途而废（比如停得下来却装配不了），
        // 而那种半成品状态比干脆不换危险得多
        if (pErr) *pErr = QStringLiteral("换型能力尚未就绪（装配器未注入）");
        return false;
    }

    const QString strWhat = QFileInfo(strPath).completeBaseName();
    emit switching(true, strWhat);
    // 20260914 ZJH 无论从哪条路径返回，忙态都要收尾。用 RAII 而不是在每个 return 前手写一句：
    // 下面有六七个失败出口，漏掉任何一个界面就会**永远灰着**——那比换型失败本身更糟，
    // 用户连重试按钮都点不了，只能杀进程
    struct BusyGuard {
        RecipeManager* pSelf;
        ~BusyGuard() { emit pSelf->switching(false, QString()); }
    } guard{this};

    // 20260914 ZJH 快照存的是**内存里这一份**的序列化结果，不是"等会儿重新读原文件"。
    // 两者有实质差别：用户可能已经在界面上改过参数还没存盘，重读文件会把那些改动一起丢掉——
    // 换型失败的代价就从"没换成"变成了"没换成，还把我刚调的参数弄没了"
    const QJsonObject snapshot = m_solution.toJson();
    const QString strPrevPath = m_strCurrentPath;

    QString strStopErr;
    if (!m_fnStop(&strStopErr)) {
        // 20260914 ZJH 停不下来就**绝不往下走**。旧流程还在跑，新方案的参数灌进去就是两不像：
        // 界面显示的是新方案，实际在测的是旧的。此时什么都没动过，不需要回滚
        if (pErr) *pErr = QStringLiteral("换型中止：停机失败（%1）").arg(strStopErr);
        return false;
    }

    // 20260914 ZJH 先读进一份**临时的**再赋值，不直接往 m_solution 上 load()：load 失败时 m_solution
    // 可能已经被改了一半（fromJson 是逐字段填的），那份半成品比原来那份还糟
    Solution loaded;
    QString strLoadErr;
    // 20260922 ZJH 装载走注入的装载器（配方层）。没注入时就是 Solution::load——也就是今天的行为，
    // 所以既有用例一条都不用改。注入之后 `.recipe.json` 会被合成成一份完整的 Solution，
    // 下面的编排（赋值 / 重装配 / 启动 / 回滚）对两种格式一视同仁，一个字都不用分岔
    const bool bLoaded = m_fnLoad ? m_fnLoad(strPath, &loaded, &strLoadErr)
                                  : loaded.load(strPath, &strLoadErr);
    if (!bLoaded) {
        if (pErr) *pErr = QStringLiteral("换型失败：读不了 %1（%2）").arg(strWhat, strLoadErr);
        QString strBackErr;
        // 20260914 ZJH 方案没动过，但已经停机了——必须把原来那份重新装配启动，否则产线停在那里，
        // 而界面上看起来只是"换型失败"这么一句话
        if (!rollback(snapshot, strPrevPath, &strBackErr) && pErr) {
            *pErr += QStringLiteral("；且回滚失败：%1").arg(strBackErr);
        }
        return false;
    }

    m_solution = std::move(loaded);
    m_strCurrentPath = strPath;
    m_solution.clearDirty();   // 20260914 ZJH 刚从盘上读进来的，没有未存改动
    foundation::Audit::record(QStringLiteral("切换方案"), strPrevPath, strPath);   // 20260915 ZJH M8-T1

    QString strBuildErr;
    if (!m_fnBuild(&strBuildErr)) {
        if (pErr) *pErr = QStringLiteral("换型失败：%1 装配不了（%2）").arg(strWhat, strBuildErr);
        QString strBackErr;
        if (!rollback(snapshot, strPrevPath, &strBackErr) && pErr) {
            *pErr += QStringLiteral("；且回滚失败：%1").arg(strBackErr);
        }
        return false;
    }

    QString strStartErr;
    if (!m_fnStart(&strStartErr)) {
        if (pErr) *pErr = QStringLiteral("换型失败：%1 启动不了（%2）").arg(strWhat, strStartErr);
        QString strBackErr;
        if (!rollback(snapshot, strPrevPath, &strBackErr) && pErr) {
            *pErr += QStringLiteral("；且回滚失败：%1").arg(strBackErr);
        }
        return false;
    }

    // 20260914 ZJH 换成了。名片从表里取（那里才有编号）；表里没有（比如用「打开」选了目录外的文件）
    // 就现造一张，名字用方案自己的 name——不能因为它不在方案库里就不发信号，界面还等着刷标题
    RecipeInfo info;
    const int nIdx = [&] {
        const QString strCanon = QFileInfo(strPath).canonicalFilePath();
        for (int i = 0; i < m_vecRecipes.size(); ++i) {
            if (QFileInfo(m_vecRecipes[i].strPath).canonicalFilePath() == strCanon) return i;
        }
        return -1;
    }();
    if (nIdx >= 0) {
        info = m_vecRecipes[nIdx];
    } else {
        info.strPath = strPath;
        info.strName = m_solution.strName.isEmpty() ? strWhat : m_solution.strName;
    }
    emit recipeChanged(info);
    return true;
}

bool RecipeManager::rollback(const QJsonObject& snapshot, const QString& strPath, QString* pErr) {
    // 20260914 ZJH 回滚**自己也可能失败**（快照装不回去、装配器这会儿也起不来）。那是需要人到现场的
    // 状况：产线停着、方案是半旧不新的。调用方会把这句话追加到主错误后面，让它不至于长得像一次普通失败
    QString strErr;
    Solution restored;
    if (!restored.fromJson(snapshot, &strErr)) {
        // 20260914 ZJH 快照是本进程自己 toJson() 出来的，理论上一定装得回去。仍然判一次——
        // 真走到这里说明 toJson/fromJson 这一对不对称，那是个必须暴露出来的缺陷，不能吞掉
        if (pErr) *pErr = QStringLiteral("恢复原方案内容失败：%1").arg(strErr);
        return false;
    }
    m_solution = std::move(restored);
    m_strCurrentPath = strPath;
    if (!m_fnBuild(&strErr)) {
        if (pErr) *pErr = QStringLiteral("按原方案重新装配失败：%1").arg(strErr);
        return false;
    }
    if (!m_fnStart(&strErr)) {
        if (pErr) *pErr = QStringLiteral("按原方案重新启动失败：%1").arg(strErr);
        return false;
    }
    return true;
}

}
