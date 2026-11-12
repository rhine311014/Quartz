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

class ToolRegistry;   // 20260927 ZJH ②：改名点名按有效值探引用（只用指针）

// 20261031 ZJH 换型编排者：按号或路径切方案，停机、装配、启动，失败整体回滚，并管方案库的增删改名
class RecipeManager : public QObject {
    Q_OBJECT
public:
    // 20260914 ZJH 三件事都返回"成不成"并把原因写进出参。为什么停机也要能失败：工位可能卡在一条
    // 长算子里停不下来，那时候**绝不能**接着往下换方案——旧流程还在跑，新方案的参数灌进去就是两不像
    using StopAllFn  = std::function<bool(QString* pErr)>;
    using BuildFn    = std::function<bool(QString* pErr)>;    // 按 m_solution 当前内容重建装配
    using StartAllFn = std::function<bool(QString* pErr)>;    // 20261031 ZJH 按装配好的内容启动全部工位

    // 20260914 ZJH strCurrentPath 是启动时那份方案的来源路径（main.cpp 已经知道它）。
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 空串 = 内建缺省方案，此时换型仍可用，只是"回滚目标"退化成内存里那份快照
    RecipeManager(Solution& solution, const QString& strCurrentPath, QObject* pParent = nullptr);

    void setAssembler(StopAllFn fnStop, BuildFn fnBuild, StartAllFn fnStart);  // 20261031 ZJH 注入停机 / 重建装配 / 启动三件事，换型按这个顺序调

    // 20260922 ZJH **装载器**（配方层，用户 09-22）。缺省是 Solution::load，也就是今天的行为；
    // 组合根注入一个认得 `.recipe.json` 的版本（loadSolutionFile）之后，换型就能切到配方上。
    // 为什么走注入而不是让本类直接认配方：本类**刻意不认识** SolutionAssembler，
    // 为的是回滚那条几乎撞不到的路径可以被完整单测（见类头注释）；认配方要拖进 ToolRegistry
    // 与流程目录两样东西，那条测试上的好处就没了。装载器同理——注进来的是"怎么装"，不是装配器
    using LoadFn = std::function<bool(const QString& strPath, Solution* pOut, QString* pErr)>;
    void setLoader(LoadFn fnLoad) { m_fnLoad = std::move(fnLoad); }  // 20261031 ZJH 注入装载器

    // 20260925 ZJH **存盘器**（A1，阿丘 AQVision 对照时挖出的真缺陷）。
    // 换型前若当前方案有未存改动，先经它把改动存回**当前这一份**文件，再停机换型——与关窗「脏则存」同一口径。
    // 没有它的时候：生产态双击写入的上下限、调机态「应用到运行」的改动都只在内存里，
    // 而换型直接 m_solution = loaded，**换一次型号这些改动就静默没了**，切回原配方时已经不在。
    // 为什么放这里而不是界面层：以后 PLC 按编号远程换型也走 switchTo，放界面层就只护住了手动那一条路。
    // 为什么是注入：本类刻意不认识配方文件格式与路径规则（见 setLoader 的理由），怎么存、存到哪由组合根定。
    // 不注入 = 今天的行为（不存直接换），既有用例与无头路径不受影响
    using SaveFn = std::function<bool(QString* pErr)>;
    void setSaver(SaveFn fnSave) { m_fnSave = std::move(fnSave); }  // 20261031 ZJH 注入存盘器

    // 20260925 ZJH 换型时未存改动怎么处理。
    //   SaveFirst     —— 缺省：脏则先存回当前那份，存不下就不换（还没停机，什么都不用回滚）
    //   AlreadyForked —— 「另存为之后切过去」专用：改动已随另存为写进了新配方，
    //                    再存一次会把同一份改动**写回旧配方**，违背「保留旧配方、切回去能生产旧型号」
    enum class UnsavedPolicy { SaveFirst, AlreadyForked };

    // 20261015 ZJH Q13b-T2：上一次换型失败在哪一步（PLC 准备配方按它回错误码：读不进 0x2202、存不下 0x2203、装配 0x2111）
    enum class SwitchFailure {
        None,       // 20261015 ZJH 成了（或还没换过）
        Unknown,    // 20261015 ZJH 号不在方案库里
        NotReady,   // 20261015 ZJH Q13b 评审 A-M11：换型能力没注全（装配器回调没给），与「号不在方案库里」分开报
        Save,       // 20261015 ZJH 换型前存当前那份没存下（没停线）
        Load,       // 20261015 ZJH 读不进 / 合成不了（没停线）
        Precheck,   // 20261015 ZJH 预检不过（触发成环、通道冲突……；没停线）
        Stop,       // 20261015 ZJH 停不下来（没换）
        Build,      // 20261015 ZJH 装配失败（已回滚，见 lastRollbackOk）
        Start,      // 20261015 ZJH 启动失败（已回滚，见 lastRollbackOk）
    };
    SwitchFailure lastSwitchFailure() const { return m_eLastFailure; }   // 20261015 ZJH 上一次换型败在哪
    bool          lastRollbackOk() const { return m_bLastRollbackOk; }   // 20261015 ZJH 上一次回滚成没成（没回滚 = 真）

    // 20261015 ZJH Q13b-T2：换型的预检（读进合成之后、停线之前）：纯检查、没有副作用——触发工位成环、方案通道与产线控制块冲突这类。
    // 不过就不停线、不换。可空
    using PrecheckFn = std::function<bool(const Solution& next, QString* pErr)>;
    void setPrecheck(PrecheckFn fn) { m_fnPrecheck = std::move(fn); }   // 20261015 ZJH 记下预检（可空）

    // 20261015 ZJH Q13b-T4：缺省 / 上次配方的配置文件（config/recipes.json；空 = 不记）。换型成功记「上次」；扫描后记号归属
    void    setStartupStore(const QString& strPath) { m_strStartupStore = strPath; }
    QString defaultRecipeFile() const;                                     // 20261015 ZJH 缺省配方的文件名（没设 = 空）
    // 20261015 ZJH 设缺省配方（strPath 空 = 取消缺省）；记审计「设缺省配方」。Q13b 评审 A-M4：配置读不了时不改（不拿一份空的盖掉别的项）
    bool    setDefaultRecipe(const QString& strPath, QString* pErr);

    // 20260914 ZJH 重扫方案目录。换型前不自动扫——扫盘是几十毫秒的事，摆在换型路径上会让节拍里
    // 多一段与换型本身无关的等待；界面在打开下拉菜单时调它就够了
    // 20261015 ZJH Q13b-T1：扫完把自动分到的号写死进文件（写不进的点名、那一份不进方案库——宁可少一份，也不让号漂到别的文件上），
    // 写了就记审计「配方编号固化」（记在「系统」头上）；最后发 catalogChanged（控制块报的配方数跟着变）。
    // Q13b 评审 A-C1 / B-C1：撞号的按本机号归属记录认原件、拷贝用临时号、不改写任何文件，说明每次扫描都进 scanErrors；扫完更新归属记录
    void rescan(const QString& strDir);
    const QVector<RecipeInfo>& recipes() const { return m_vecRecipes; }  // 20261031 ZJH 上一次扫描得到的方案清单
    // 20261015 ZJH Q13b-T1：方案库里 PLC 换得到的配方数（PLC 的 NumberOfRecipes）——撞号的那几份用的是临时号，不算
    int recipeCount() const;
    const QStringList& scanErrors() const { return m_lstScanErrors; }    // 20261031 ZJH 上一次扫描的问题说明（撞号、写不进号等）

    QString currentPath() const { return m_strCurrentPath; }             // 20261031 ZJH 当前方案的来源路径，空串表示没有文件
    // 20260914 ZJH 当前方案的型号。扫过表才知道（要拿路径去表里查），没扫过或不在表里返回 0（界面按它选中下拉，撞号的临时号也算）
    int currentRecipeNo() const;
    // 20261015 ZJH Q13b 评审 A-C1：PLC 认的当前配方号——当前那份撞了号（用的是临时号）报 0：临时号不写进文件、下次扫描可能变，不能报给 PLC
    int currentPlcRecipeNo() const;
    // 20261015 ZJH Q13b 评审 A-C1：这个号 PLC 换不换得到（在方案库里且不是撞号的临时号）
    bool plcRecipeNoUsable(int nRecipeNo) const;
    // 20261015 ZJH Q13b 评审 A-C1：给撞号的那一份「重新分号」——去掉它文件里写的号、重扫分一个新号写死；记审计「配方重新分号」。
    // 只收撞号的那几份（别的配方改号会让 PLC 型号表对不上）
    bool renumberRecipe(const QString& strPath, QString* pErr);

    // 20260914 ZJH 按型号换型。**整个过程要么换成，要么回到换型前的样子**，不留中间态。
    // 失败时 pErr 里是"为什么没换成"；若连回滚也失败，pErr 里会**同时**点明这一点——那是需要人到现场的状况，
    // 不能让它长得像一次普通的失败
    // 20261012 ZJH Q6 评审 B-Q2：只许在界面线程调——换型里的停机会跑拆工位钩子，精度体检那个要 join 作业线程、回调排到界面线程。
    // 以后 PLC 按编号远程换型，必须先投回界面线程再调本函数，不能在通信线程上直接调
    bool switchTo(int nRecipeNo, QString* pErr, UnsavedPolicy policy = UnsavedPolicy::SaveFirst);
    // 20260914 ZJH 按路径换（「打开」入口用）。与 switchTo 同一套编排与回滚
    bool openPath(const QString& strPath, QString* pErr, UnsavedPolicy policy = UnsavedPolicy::SaveFirst);

    // 20260922 ZJH **删除一份配方**（用户 09-22：「主界面加载的流程没办法删除」）。
    // 三道闸，每一道都挡着一个会在现场咬人的局面：
    //   ① **当前跑着的那份不给删**。删了之后关窗会把内存里那份原样写回去，用户看到的是
    //      「删了又自己长回来」；而且删除到重启之间产线还在按它跑，语义上也说不通
    //   ② **固化编号**（用户裁定）：删之前把剩余各份当前的号写成显式 recipeNo。
    //      不做的话删掉中间一份会让其后所有型号号前移，PLC 型号表当场对不上、且毫无报错
    //   ③ **只删那一个文件，绝不碰 recipes/assets/**。资产按工位名存放，多份配方只要工位同名
    //      就共用同一批参考图与模板——跟着删会把别的配方一起弄坏。宁可留孤儿文件
    //      （20261029 ZJH 全仓审核 A2-14：它的 <文件>.bak 一起删；留下的 assets/<名> 不删，之后同名另存为时没人引用才整个挪开，见 saveAsRecipe）
    // 删完自动 rescan（修掉「新增/删除的文件不重启看不见」这个既有毛病）
    bool removeRecipe(const QString& strPath, QString* pErr);

    // 20260922 ZJH **把当前跑着的方案另存为一份新配方**（用户 09-22：「保留旧配方增加新配方」）。
    // 这是"增加"那一半——在此之前只有"切过去"，增只能到文件夹里手工拷文件。
    // 干三件事：①抽出当前方案的全量参数写成 <新名>.recipe.json；②**把它引用的流程写进
    // flows/ 下**（没有的话；20260925 起方案有未存改动时也写回——见实现里 P1 复查 R2 的说明）；
    // ③**把资产拷一份**给新配方独用。
    // 第③件是必须的：不拷的话两份配方指着同一批模型文件，在新配方上重训模板会把旧配方弄坏——
    // 而"切回旧配方也能生产旧型号"正是用户提这件事的初衷
    // 20261024 ZJH P2-a4「＋ 新建配方…」两种起点：照抄当前（就是另存为，上面三件事全做）/ 全部用缺省（流程照样落盘，配方里一个参数都不写——
    // 合成时各节点按规格缺省、标「本配方尚未设定」；不拷资产，没有参数引用它们）。*pNewPath 交回新配方文件
    // 20261029 ZJH 全仓审核 A2-6 / A2-7 / A2-14：写任何东西之前先拒两种：要写新流程文件而流程名当不了文件名（flowNameProblem）；
    // 当前是老的整份方案、盘上已有同名流程而拓扑不同或读不出（sameFlowTopology）——都请用户先给方案改名。
    // 新配方的资产目录 assets/<名>：还有别的配方 / 流程 / 当前方案引用它就拒绝另存为（请换名）；没人引用而目录已在（删掉的同名配方留下的）
    // 不删，整个挪成 assets/<名>.残留-<时间>，挪不动也拒绝，挪了记日志与审计。目标配方文件的残留 .bak 清掉
    // 20261029 ZJH 审核 P3c：同一份资产被引用多次（多模板的平键与清单、共用的掩模）只拷一次、都指新拷的；资产文件真拷不成 = 整次另存为失败并退回
    // 20261029 ZJH （删这一次拷出的文件与建的目录、这一次新写的流程文件，配方文件不写）；引用的是目录的照旧不拷、指着原目录，*pErr 写提醒
    enum class RecipeStart { CopyCurrent, AllDefaults };
    // 20261031 ZJH 另存为新配方：按起点抄参数或全用缺省，成功时把新文件路径交回 pNewPath
    bool saveAsRecipe(const QString& strNewName, QString* pErr, RecipeStart eStart = RecipeStart::CopyCurrent, QString* pNewPath = nullptr);
    // 20261102 ZJH 第 2 刀 P3（U1 / D2）：配方资产目录里本类不认识的那部分（装配引擎变量：基准、补偿、拾取示教……）另存为时怎么带——组合根注入
    //（同 setLoader / setSaver：本类刻意不认识装配）。strFromPrefix = 当前配方的资产前缀（assetPrefixOf），strToPrefix = 新配方的（assets/<名>）；
    // eStart 照传（全部缺省 = 什么都不带）。新配方文件写成之后才调；带不过去的写进 *pWarn（另存为照样算成，结尾提醒）。空 = 不带
    using AssetForkFn = std::function<void(const QString& strFromPrefix, const QString& strToPrefix, RecipeStart eStart, QStringList* pWarn)>;
    void setAssetForker(AssetForkFn fn) { m_fnAssetFork = std::move(fn); }   // 20261102 ZJH 注入资产分叉

    // 20260925 ZJH B2：**同一流程的其它配方里，谁存着「工位/节点」的参数**（改节点名之前点名用）。
    // 20260925 ZJH P3 复查 R7：也算上「没存它的参数、但别的节点引用了它」的配方（改名后那些引用失效，切过去判 NG）。
    // 只看配方格式（.recipe.json）且引用同一条流程的——老的整份方案有自己的流程副本，改这条流程的节点名碍不着它；
    // 当前这份跳过（改名后存盘会按新名写）。按上一次 rescan 的清单查，调用方需要最新的就先 rescan。读不了的文件跳过
    // 20260927 ZJH ②：pRegistry 非空时按有效值探引用（没写 imageFrom 的节点按缺省「图像源.image」也算引用了「图像源」）；
    // 本类刻意不认识注册表（见 setLoader 注释），由组合根传进来
    QStringList otherRecipesHoldingNode(const QString& strStation, const QString& strNode, const ToolRegistry* pRegistry = nullptr) const;
    // 20261112 ZJH 遗留修 1：同一流程的其它配方里，谁和当前这份**共用资产目录**、而且「工位/节点」在它那里还是单模板写法（templates 清单为空）——
    // 模板版本清单按「资产目录 + 节点名」定文件，这些配方看的是同一份；当前这份把节点转成多模板时不能把清单搬走。按上一次 rescan 的清单查，读不了的跳过
    QStringList otherRecipesSharingTemplateHistory(const QString& strStation, const QString& strNode) const;

    // 20260922 ZJH 重命名。只改显示名（文件里的 name 与文件名），不动编号、不动参数
    // 20261029 ZJH 全仓审核 A2-12：改的就是正在跑的那一份时，内存里方案的名字一起改（老格式方案存盘按内存名整份写出）
    bool renameRecipe(const QString& strPath, const QString& strNewName, QString* pErr);

    // 20260922 ZJH 方案目录。删除/另存都要用它拼路径；rescan 已经收过一次，这里对外暴露
    QString recipeDir() const { return m_strRecipeDir; }
    void    setRecipeDir(const QString& strDir) { m_strRecipeDir = strDir; }  // 20261031 ZJH 改方案目录（不重扫）

signals:
    // 20260914 ZJH 换成了。带上新方案的名片，界面据此刷标题/下拉选中项
    void recipeChanged(const RecipeInfo& info);
    // 20260914 ZJH 换型开始/结束。界面接它去灰化并显示「换型中：X」。**结束一定会发**（成败都发），
    // 否则失败时界面会永远灰着——那比换型失败本身更糟，用户连重试按钮都点不了
    void switching(bool bBusy, const QString& strWhat);
    // 20261015 ZJH Q13b-T1：方案库重扫过（条数、编号可能变了）——控制块报的配方数跟着推
    void catalogChanged();

private:
    // 20260914 ZJH 换型的公共编排。两个公开入口（按号/按路径）只是找路径的方式不同，编排完全一样，
    // 抄两遍必然分叉——而分叉的那一半多半是回滚，正是最不常走、最难发现走错了的那一半
    bool switchToPath(const QString& strPath, QString* pErr, UnsavedPolicy policy);
    // 20260914 ZJH 把 m_solution 恢复成快照并重新装配启动。返回回滚本身成不成
    // 20260925 ZJH P1 复查 R2：bWasDirty = 换型前方案是不是脏的，回滚后按它恢复（fromJson 会清零）
    bool rollback(const QJsonObject& snapshot, const QString& strPath, QString* pErr, bool bWasDirty);
    // 20261029 ZJH 全仓审核 A2-14：还有谁引用 strAssetRel（"assets/<名>"）本身或其下的路径——方案目录里的 *.json（配方与老格式方案）、
    // flows 下的流程文件、内存里的当前方案（可能有未存的引用）。交回它们的文件名（当前方案没文件时是方案名），去重；读不开的文件当作在用（宁可多拦）
    QStringList assetDirUsers(const QString& strAssetRel) const;

    Solution&           m_solution;  // 20261031 ZJH 正在跑的方案（组合根持有，本类只引用）
    QString             m_strCurrentPath;  // 20261031 ZJH 当前方案的来源路径，换型成功后跟着变
    QVector<RecipeInfo> m_vecRecipes;      // 20261031 ZJH 上一次扫描的方案清单
    QStringList         m_lstScanErrors;   // 20261031 ZJH 上一次扫描的问题说明
    QString     m_strRecipeDir;   // 20260922 ZJH 方案目录，rescan 时记下，删除/另存要用
    LoadFn      m_fnLoad;   // 20260922 ZJH 空 = 用 Solution::load（今天的行为）
    SaveFn      m_fnSave;   // 20260925 ZJH 空 = 换型前不存（今天的行为）
    AssetForkFn m_fnAssetFork;   // 20261102 ZJH 第 2 刀 P3：另存为时带资产目录里本类不认识的那部分（空 = 不带）
    StopAllFn           m_fnStop;  // 20261031 ZJH 停全部工位
    BuildFn             m_fnBuild;  // 20261031 ZJH 按当前方案重建装配
    StartAllFn          m_fnStart;  // 20261031 ZJH 启动全部工位
    PrecheckFn          m_fnPrecheck;                              // 20261015 ZJH Q13b-T2：预检（可空）
    SwitchFailure       m_eLastFailure = SwitchFailure::None;      // 20261015 ZJH 上一次换型败在哪
    bool                m_bLastRollbackOk = true;                  // 20261015 ZJH 上一次回滚成没成
    QString             m_strStartupStore;                         // 20261015 ZJH Q13b-T4：config/recipes.json（空 = 不记）
};


// 20260922 ZJH **存盘目标该落到哪一份方案文件上**（用户 09-22 要做配方层时挖出来的真缺陷）。
// 症状：换型到 B、在编辑器里点「保存」，**B 的内容写进了 A 的文件**——一次点击损坏两份方案。
// 根因是状态被抄了一份又没人同步：RunWindow / FlowEditController 的 m_strSolutionPath 都只在**构造时**
// 赋值（RunWindow 与 FlowEditController 两个构造函数的初始化列表），而换型（09-15 才加）压根不更新它们。
// 这个故障 09-04 修过一次（见 RunWindow::closeEvent 的注释原文「一次操作两处静默损坏」），
// 当时修的是 --solution 那条路；换型功能后来把同一个口子重新打开了。
// 所以这次不补 setter、也不接信号——**抄一份就一定会有忘记同步的那一天**。
// 改成存盘时现问：当前方案路径以 RecipeManager 为准，它是唯一知道"现在跑的是哪一份"的人。
// 抽成自由函数是为了能被单元用例直接钉住：两个窗口都是 QWidget，测试进程只有 QCoreApplication，
// 建部件会当场中止，而这条判据是纯字符串逻辑，可以真跑。
//   strCurrentRecipePath —— RecipeManager::currentPath()，换过型就是新那份（可能为空）
// 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
//   strStartupPath       —— 启动时 main.cpp 算出来的那个路径（可能为空 = 内建缺省方案）
// 返回空串表示"用 Solution::defaultPath()"，由调用方兜底（保持与既有 closeEvent 一致的口径）
QString solutionSavePath(const QString& strCurrentRecipePath, const QString& strStartupPath);

// 20260925 ZJH **换型确认窗的正文**（A1）。
// 背景：顶栏配方下拉原先一选就停线换型，而 Qt 的下拉在**未展开**时，滚轮滚一格、方向键按一下
// 都会发 activated——鼠标从顶栏划过去就可能让产线停下、换成另一份配方去测件。
// 界面层现在两道闸：下拉挡掉滚轮与键盘；选中后再弹这个确认窗。
// 正文只写现成拿得到的东西（不为了显示去预读目标配方）：从哪到哪、目标用哪条流程、会停线、
// 以及当前有未存改动时会**先存进当前这份**。抽成自由函数是为了能在测试进程里钉住
//   strFromLabel / strToLabel —— 与顶栏下拉同一格式「编号 · 名称」，操作员对 PLC 型号表认的就是它
//   strToFlow                 —— 目标配方引用的流程名；老的整份方案没有这一层，传空串
//   bUnsaved                  —— 当前方案 isDirty()
// 20261015 ZJH Q13a-T3：bRunning = 产线此刻在不在跑——换型保持原运行态之后，停着时不能再说「切完自动重新启动」
// 20261102 ZJH 第 1 刀 A10：lstUntrained = 目标配方里还没训练的模板类工具「工位/节点」（调用方先读目标配方查好）；
//   非空时点名它们（多于 6 个只点前 6 个加「等 N 个」），在跑时说切完重启会一直判 NG，停着时说启动前先训练
QString recipeSwitchPrompt(const QString& strFromLabel, const QString& strToLabel,
                           const QString& strToFlow, bool bUnsaved, bool bRunning = true,
                           const QStringList& lstUntrained = QStringList());

}
