#pragma once
// 20260922 ZJH **配方层**（用户 09-22 的概念纠正）。用户原话：「你搞混了一个概念，流程是流程
// 配方是配方，不是一个流程就是一个配方。我的设想中工位包含流程，流程包含配方。首先一个项目
// 调试完工位肯定是不会动的，流程动的也很少，但是配方对应不同尺寸的产品会变化，所以保留旧配方
// 增加新配方才是正确的，切换成旧配方也能生产旧型号。」
//
// 在此之前，一个 `recipes/*.json` 就是一整份 Solution——工位、流程、参数全在里面。想做一个新
// 尺寸只能**整份复制**，流程就此分叉；以后改流程要改 N 份，改漏一份就是事故。
//
// 现在拆成两级：
//   flows/<流程名>.flow.json    ← 工位 + 流程拓扑。**文件格式与老的整份方案一模一样**
//   recipes/<配方名>.recipe.json ← 引用一个流程名 + 该流程下每个节点的全量参数 + 自己那份资产
//
// **三条设计决定，都有代价，写在这里免得以后有人"顺手优化"掉：**
//
// ① **流程文档直接复用 Solution，不另立类型。** 流程要装的东西（工位、相机、comm、link、
//    拓扑）与 Solution 逐项相同，再造一个只会造出两套要同步维护的 JSON 往返。
//    代价是名字上有点绕：一个 Solution 对象既可能是"老的整份方案"也可能是"流程骨架"。
//
// ② **配方存全量参数，不是增量。** 增量写法（只存"跟基准的差异"）看着更省，但它意味着
//    **改一次流程的缺省值会悄悄改变所有已验证配方的实际行为**——工业上不能接受：φ8 那份配方
//    是过了首件、签了字的，它的分数阈值不该因为别人动了流程模板而变。全量存则流程改拓扑
//    （加节点）时各配方按规格缺省补上、并标出来让人去设，而**已验证的值一个不动**。
//    代价是配方文件大一些，以及"这两份配方到底差在哪"要靠工具算而不是一眼看出来。
//
// ③ **合成产物就是今天的 Solution。** composeSolution(流程, 配方) → Solution，于是装配器、
//    StationRunner、FlowEngine、主从**一行都不用改**。这是整个配方层的成本控制点：
//    配方是"装载期"的概念，运行期根本不知道有这回事。
//
// 老格式零迁移：加载器仍然认整份 `.json`（仓库里那 10 份、以及用户现场那份照旧能开）。
#include "FileFormat.h"   // 20261024 ZJH P2-a5：nVersion 缺省 = 本程序的配方格式
#include "Solution.h"
#include "ToolRegistry.h"
#include "abi/ParamSet.h"
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20261026 ZJH P2-f2a（设计 2026-10-26-quartz-p2f2-calib-first-design.md 裁定 P2f2-2）：工位附加键——方案级工位（装配的标定点位置工位：标定与配方 / 品种无关）。
// 它的节点参数不进配方（extractRecipe 不收）、合成时保留流程里那份（composeSolution 不覆盖、不打「本配方尚未设定」、老配方里的同名键静默不用）
inline constexpr const char* kSolutionScopedKey = "solutionScoped";
// 20261109 ZJH 对位 Mark 工具链（评审重要 1）：节点附加键——这几个参数是流程结构（方案级），不随配方。值是 JSON 对象 {键: 值}，
// 合成配方时盖在节点参数上（配方给了这个节点也盖、没给按缺省补完再盖）；链上几何运算的算法与元素类型、二次匹配的「只在框里找」用它
inline constexpr const char* kSolutionParamsKey = "solutionParams";
// 20261026 ZJH 这个工位是不是方案级
bool isSolutionScopedStation(const StationDef& station);

// 20260922 ZJH 一份配方。它**不含**工位与拓扑——那些在它引用的那个流程里
struct RecipeDoc {
    int         nVersion = kRecipeFormatVersion;   // 文档版本，与 Solution::nVersion 同一口径（20260927 ZJH ②-V1：读进来时的格式版本；写出一律写 kRecipeFormatVersion）
                                                   // 20261024 ZJH P2-a5：内存里新建的 = 本程序的格式（不带连线）；比 kConnInFlowVersion 旧 = 老配方，合成按老数据认
    QString     strName;            // 显示名，例如「φ8 小件」。下拉里显示的就是它
    QString     strFlow;            // 引用的**流程名**（不是文件名，也不是路径）——见 flowFileName()
    int         nRecipeNo = 0;      // 型号编号。0 = 没固化过，由目录扫描按顺序自动补（RecipeCatalog 既有规则）
    QString     strAssetDir;        // 相对 recipes/ 的资产目录；**空串 = 用流程的共享资产**（老方案就是这条路）

    // 20260922 ZJH 键是 "<工位名>/<节点名>"。用扁平键而不是嵌套两层 map，是因为
    // ①JSON 里读起来就是一行一个节点，人能直接看懂；②合成时只要一次查找，不用两层循环
    QHash<QString, abi::ParamSet> mapParams;

    QJsonObject extra;              // 未知键原样往返，与 Solution::extra 同一约定

    bool        fromJson(const QJsonObject& o, QString* pErr);  // 20261031 ZJH 从 JSON 读一份配方，结构不对返回假并写原因
    QJsonObject toJson() const;     // 20261031 ZJH 写成 JSON（读进来的老配方原样写回时保留它的版本）

    bool        load(const QString& strPath, QString* pErr);    // 20261031 ZJH 从文件读配方
    bool        save(const QString& strPath, QString* pErr) const;  // 20261031 ZJH 写到文件，失败返回假并写原因

    // 20260922 ZJH 该去哪个文件找它引用的流程：<流程目录>/<strFlow>.flow.json
    static QString flowFileName(const QString& strFlowName);
    // 20260922 ZJH 参数表的键怎么拼。只此一处，免得两边拼法不一致（一个用 "/" 一个用 "|" 这种事）
    static QString paramKey(const QString& strStation, const QString& strNode);
};

// 20260922 ZJH **一份 Solution 的"流程身份"是什么**。
// 这个函数是被自己的用例逼出来的：合成时 out.strName 要换成**配方名**（界面上显示的、
// 用户认的是配方），于是合成产物就把流程名弄丢了——再也说不出"这份跑的是哪条流程"。
// 而 P3 的「另存为新配方」要知道往哪条流程上挂、P4 下发给从机也要报流程身份，都指着它。
// 所以合成时把流程名另存进 extra["flow"]，取的时候统一走这里：
//   · 流程文档本身：没有 extra["flow"]，身份就是它的 name
//   · 合成产物：name 已经是配方名了，身份在 extra["flow"] 里
// 这样合成产物也能**再次**当底稿合成（换配方就是这么走的），不会因为名字被换过就失败
QString flowNameOf(const Solution& sol);
// 20261024 ZJH P2-a5：这份方案是不是「流程 + 配方」合成的（extra 里有 flow）。老的单文件方案 = 假（一份文件就是全部，不分方案 / 配方两层）
bool isRecipeLayered(const Solution& sol);

// 20260922 ZJH **合成**：流程骨架 + 一份配方 → 一份可以直接跑的 Solution。
// 对齐规则（三条都要，缺一条就会在现场咬人）：
//   · 配方给了某节点的参数 → 用配方的。**配方是全量的，所以这是覆盖不是合并**
//   · 配方缺某节点（流程后来加的节点）→ 按 ParamSpec 缺省补齐，并在该节点的
//     extra 里标 "recipeUnset": true，界面据此提示「本配方尚未设定这个节点」。
//     **不是失败**：流程加节点是正常演进，不该让所有旧配方当场作废
//   · 配方有流程里没有的节点（流程后来删的节点）→ 丢弃，节点名写进 pWarn。
//     **也不是失败**：旧配方里留着已删节点的参数是无害的历史包袱
// 只有两种情况算失败：流程本身不合法，或者配方引用的流程压根不是这一份（名字对不上）。
// pWarn 收集"做了但你该知道"的事；返回 false 时 pErr 里是"没做成"的原因，两者不混用
// 20261024 ZJH P2-a5（设计 P2a-11，用户 10-24 选 A）：**连线归方案**——连线键（connectionKeysFor）一律取流程里的，配方里写着也不用。
// 老配方（版本 < kConnInFlowVersion）连线随配方存过：流程里那份靠不住（老程序把没设定的节点重置成缺省、
// 连「尚未设定」标记一起写进了流程文件；或者流程压根没写这个键）时沿用配方里的，pWarn 记一句。
// 流程那份靠得住、配方里的却不同 → 以流程为准，逐节点逐键写进 pConnConflicts（为空则进 pWarn）：
// 判定规则的左右字段归流程、上下限仍在配方，对不上会误判——调用方要报警 + 审计，不能只进日志
bool composeSolution(const Solution& flowDoc, const RecipeDoc& recipe, const ToolRegistry& registry,
                     Solution* pOut, QString* pErr, QStringList* pWarn = nullptr, QStringList* pConnConflicts = nullptr);

// 20261024 ZJH P2-a5：一份跑着的方案 → 要写进流程文件的那一份（名字换成流程名，摘掉配方独有的 flow / assetDir / recipeNo，
// 摘掉各节点的「本配方尚未设定」标记——那是配方层的事，留在流程文件里会被合成当成「流程这份连线是缺省重置的」）。
// 写流程文件的三处（存盘、另存为新配方、新建方案）都走它
Solution flowDocOf(const Solution& sol, const QString& strFlowName);

// 20260922 ZJH **这份方案的资产该写到哪个前缀下**（配方层 P2：资产分层）。
// 全项目算资产相对路径的**唯一出处**，八个站点（节点设置的训练/掩模/负区域、模板包的四件）都走它。
//
// 为什么非收口不可：在此之前每处各自拼 `assets/<工位>/<节点>`，于是**所有配方共用同一批模型文件**。
// 用户 09-22 要的是「保留旧配方增加新配方、切回旧配方也能生产旧型号」——共用文件的话，
// 在 φ12 上重训一次模板，φ8 那份当场被覆盖，切回去也生产不了了。
//
// 取值来自**配方自己**（`RecipeDoc::strAssetDir`，合成时进 `Solution::extra["assetDir"]`），
// 不靠注入、不靠全局状态：方案换成哪一份，前缀就跟着变，没有第二份状态要同步。
//   · 配方声明了资产目录 → 用它，例如 "assets/φ12_大件"
//   · 老的整份方案、或配方没声明 → 退回 "assets"，**与今天逐字相同**（老方案零改动）
QString assetPrefixOf(const Solution& sol);

// 20260922 ZJH **两种格式都认的装载入口**。换型走的就是它。
//   · `.recipe.json`（有 flow 键）→ 读配方 → 按 flow 名去 strFlowDir 里读流程 → 合成
//   · 其它 `.json`（老的整份方案）→ 直接 Solution::load
// 老格式零迁移这件事就落在这一个分支上：用户现场那份、仓库里那 10 份，一个字都不用改。
//
// **流程目录定在 `<recipes>/flows/` 而不是与 recipes 平级的 `<root>/flows/`**（与计划文档里
// 写的略有出入，这里是深思后的改动）：配方与它引用的流程是**一起部署**的——P4 要把它们拷到
// 从机上，一个目录拷过去比两个目录各拷一次少一次出错机会，也不会出现"配方拷了、流程忘了"的半套。
QString flowDirOf(const QString& strRecipeDir);
// 20260922 ZJH 配方名 → 能当文件名/目录名用的安全串：名字来自用户输入，'/'、':'、'*' 这些在 Windows 上要么开出子目录、要么根本建不出文件。
// 非字母数字与汉字一律换 '_'，长度也截断（路径总长有上限）。20261023 ZJH P2-a2：从 RecipeManager 挪出来，新建方案（app::writeNewSolution）同一口径
QString safeRecipeFileStem(const QString& strName);
// 20261024 ZJH 评审 A-3：流程名就是流程文件名（flows/<流程名>.flow.json），也是配方按名找流程的键——只能拒、不能替换（替换了文件名与配方里记的流程名就对不上）。
// 不许空、不许含 Windows 文件名里不许有的字符与控制字符（带 / \ 就能写出 flows 目录、带 : 写成 NTFS 备用数据流），不许是设备名。没问题交回空。
// 20261029 ZJH 全仓审核 A2-7：从 09界面 NewSolution.cpp 下沉到内核——新建方案、另存为配方、saveSolutionFile 写**新**流程文件之前都过这一道（一份，不复制）
QString flowNameProblem(const QString& strName);
// 20261029 ZJH 全仓审核 A2-6：两份方案的**流程拓扑**是否相同（老的整份方案另存为配方、盘上已有同名流程时，判它是不是「这份方案的那条流程」）。
// 比较口径：工位按名字认；每个工位比节点（名字 + 类型）、连线（起点 + 终点 + 分支）、群组（名字 + 成员）——各项的先后都不算差别。
// 不比参数、节点位置、启停、标定路径、触发、相机、通讯、link：参数归配方，其余是流程层设置，方案脏时写回本来就要把它们带过去；
// 拓扑不同才说明盘上那份是旧版或别的方案的（配方的「工位/节点」键对不上，合成时节点被丢或被补缺省）
bool sameFlowTopology(const Solution& a, const Solution& b);
// 20261021 ZJH HC13-P1（设计 R1-3 / R1-4）：pRecovered 非空 = 允许退备份——方案 / 配方文件读不了（打不开、JSON 坏、结构不认）时读 <路径>.bak，
// 流程文件读不了时读它自己的 .bak；退了就往 pRecovered 里记一句（界面语言，调用方报警 + 审计）并把结果置脏（下次存盘修好主文件）。
// 格式太新不退（不是损坏）。pRecovered 为空 = 与原来逐字相同（编辑器打开、比对盘上内容这类人在场的读不自动退）
// 20261024 ZJH P2-a5：pConnConflicts 同 composeSolution（配方里的连线与方案不同、以方案为准的逐条说明）
// 20261103 ZJH 用户 11-03「位置修正整个删掉」：装成的方案里退役算子的节点（位置修正）摘掉、前后接上、方案置脏（RetiredTools.h）。
// pRetired 非空 = 逐个节点的提醒交给调用方（报警一次 + 审计）；为空 = 并进 pWarn（只进日志）
// 20261103 ZJH pUpgraded：老存法换算说明（BV 粗定位换形状匹配、pcLinkBv 换 pcLink、对位配置段拿掉；界面语言，要人动手，调用方挂报警台账）。
// 给了就只进它、不进 pWarn；没给就照旧并进 pWarn（无头运行写日志）。pWarn 与它都没给 = 比对读：照换、置脏，不记审计
// 20261103 ZJH 合并两刀：先换算、后摘退役节点——摘位置修正时要点名下游跟谁（baseProducerOf），老 BV 粗定位得先换成形状匹配才认得出是基准提供者
bool loadSolutionFile(const QString& strPath, const QString& strFlowDir, const ToolRegistry& registry,
                      Solution* pOut, QString* pErr, QStringList* pWarn = nullptr, QStringList* pRecovered = nullptr,
                      QStringList* pConnConflicts = nullptr, QStringList* pRetired = nullptr, QStringList* pUpgraded = nullptr);

// 20260922 ZJH **两种格式都认的存盘出口**，与 loadSolutionFile 严格对称。
//
// 复审查出来的真缺陷，而且后果极重：合成出来的 Solution 的 extra 里带着 "flow"，
// 而 `Solution::toJson` 的第一句是 `QJsonObject o = extra;`——于是 "flow" 被摊成顶层键，
// 写出去的文件**有 flow、却没有 params**。下次装载时 loadSolutionFile 的探针看见顶层 flow
// 就当配方读，`params` 取不到 ⇒ 每一个节点按规格缺省重填并标 recipeUnset：
// **这份配方调了几天的分数阈值、ROI、模板路径全部归零**，界面上不拦不提示。
// 触发它只需要「换型到某配方 → 在编辑器里点保存」，或者关窗自动存。
//
// 这正是 P0 修过的那一类（存盘目标对了、写出去的内容错了），从另一扇门又进来一次。
// 所以这次把**存**这一侧也收口成一个函数，和**装**那一侧配成一对：
//   · 目标是配方（当前方案是合成产物，或路径以 .recipe.json 结尾）
//     → 参数写回 `.recipe.json`（保留原文件的 recipeNo / assetDir / 未知键），
//       拓扑写回 `flows/<流程>.flow.json`（流程改了就该所有配方一起跟着改，这是配方层的本意）
//   · 否则 → 原路 `Solution::save`，老方案一个字都不变
bool saveSolutionFile(Solution& sol, const QString& strPath, const QString& strFlowDir, QString* pErr);

// 20261015 ZJH Q13b 评审 A-C2 / B-I2：**开机配方装不上时退回的临时空方案**。它不是哪一份配方：存盘目标会落到 recipes/default.json，
// 而那里很可能就是一份好配方（或正是那份没装上的）——盖上去就是用空方案覆盖了它。带这个标记的方案 saveSolutionFile 一律拒存；
// 标记放在 extra 里，换型失败回滚（toJson / fromJson 往返）也带着。换到一份真配方之后自然没有了
void markBootFallback(Solution& sol);
bool isBootFallback(const Solution& sol);  // 20261031 ZJH 方案是否带开机退回标记（带则拒存）

// 20261015 ZJH Q13b 评审 A-M8：不装载、只看一眼方案文件里的 link 段（主从角色）。整份方案读顶层 link；配方读它引用的流程文件里的 link。
// 开机配方装不上时组合根靠它认「本机是不是从机」——退回的空方案没有 link 段，从机会被当成单机（给出换型入口、收 PLC 准备配方）。
// 读不出（文件坏了、流程不在）返回空对象
QJsonObject peekSolutionLink(const QString& strPath, const QString& strFlowDir);

// 20260922 ZJH **反向**：从一份跑着的 Solution 抽出配方（「另存为新配方」与 P5 的迁移按钮都要）。
// 抽的是全部节点的全量参数；流程名由调用方给（它知道这份 Solution 是照哪个流程装的）
RecipeDoc extractRecipe(const Solution& solution, const QString& strFlowName, const QString& strRecipeName);

// 20260925 ZJH A3c：当前方案里仍在用规格缺省参数跑的节点（「本配方尚未设定」），每项「工位 · 节点」。
// 界面据此在换型后提示、在画布卡片上挂角标——原先这个标记只写进日志，现场没人看得见
QStringList recipeUnsetNodes(const Solution& solution);

}   // namespace quartz::vision
