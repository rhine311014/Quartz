#pragma once
// 20260914 ZJH M1-T2（D4：方案编号制）：方案库的**纯逻辑层**——扫出目录里有哪些方案、各自叫什么、
// 编号是几。不含 Qt Widgets，也不做任何文件以外的副作用，因而可以在临时目录上完整单测。
//
// 为什么编号这件事值得单独成层：`recipeNo` 是**上位机换型号与方案的一一对应关系**（D4）。PLC 送来
// 「切到 3 号」，这里答错一个数，产线就会拿着错的配方去测错的件——那是会流出不良品的错，不是界面瑕疵。
// 判据留在扫目录那个函数里面只能靠"跑一遍看看"验，摘出来之后每一条规则都是一条断言。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §2
#include <QMap>   // 20261015 ZJH Q13b：号归属记录
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260914 ZJH 方案库里的一条。只带"选方案"这件事需要的信息，**不含方案内容本身**——
// 列表要显示几十条，为了画一行下拉菜单去把每份方案的工位与流程全读进内存是没有必要的
struct RecipeInfo {
    QString strPath;            // 绝对路径
    QString strName;            // 方案里的 name；为空则退回不带扩展名的文件名（见 readRecipeInfo）
    int     nRecipeNo = 0;      // 换型号。0 表示还没定（assignRecipeNumbers 之后不会再有 0）
    bool    bExplicitNo = false;   // 编号是方案 JSON 里写的，不是自动补的
    // 20260914 ZJH 这一条的显式编号与前面某一条撞了，已被改成自动补号。**界面必须把它显示出来**：
    // 重号意味着 PLC 送来那个号时有两份方案都自称是它，静默挑一个就是在赌——赌错了就是拿错配方测错件
    bool    bNoConflict = false;
    // 20260922 ZJH **配方层**（用户 09-22）。非空 = 这一份是 `.recipe.json`，它只装参数、
    // 引用的流程叫这个名字，装载时要先读 flows/<strFlow>.flow.json 再 composeSolution；
    // 空串 = 老的整份方案（工位+流程+参数都在里面），直接 Solution::load 就能跑。
    // 两种在下拉里长得一模一样、编号规则也一样，差别只在**怎么装**
    QString strFlow;
    // 20261015 ZJH Q13b-T1：这份 JSON 是不是配方——`.recipe.json`（有 flow 键）或带 stations 数组的整份方案。
    // 写在 recipes/ 顶层的 `<方案>.layout.json`、`<工位>.calib.json` 这类旁挂文件不是：原来也被编了号，选中会装成一个零工位的空方案
    bool    bIsRecipe = true;
    // 20261015 ZJH Q13b 评审 A-C1 / B-C1：撞号那一份文件里写的号（bNoConflict 时有效）。它此刻用的 nRecipeNo 是临时号：
    // 不写进文件、PLC 换不到，只为界面上能选中它（删掉或「重新分号」）
    int     nClaimedNo = 0;
};

// 20261015 ZJH Q13b-T4：缺省配方与上次用的配方（本机配置 config/recipes.json，不随配方走）。存**文件名**（相对方案目录）：
// 编号已写死在文件里，按文件名找最稳（改名走「重命名」只改显示名、不动文件名）
struct RecipeStartup {
    QString strDefaultFile;   // 20261015 ZJH 缺省配方（开机先装它；照 MERLIC：启动 RTE 自动准备缺省配方）；空 = 没设
    QString strLastFile;      // 20261015 ZJH 上次换型成功换到的那份（没设缺省时开机装它）；空 = 没有
    // 20261015 ZJH Q13b 评审 A-C1 / A-Q2：本机的号归属记录（号 → 文件名），每次扫描后更新。两个用处：
    // ① 两份文件写着同一个号时（资源管理器里拷一份就是），按它认原件——原件留住号，拷贝用临时号、不改写任何文件；
    // ② 删掉的配方的号留着不再分给新文件（PLC 型号表里那一行会回「号不在方案库里」，而不是换到一份不相干的新配方上）
    QMap<int, QString> mapOwners;
};
// 20261015 ZJH 读 / 写那份配置。文件不在 = 各项都空（返回真）；坏了返回假并写原因
bool readRecipeStartup(const QString& strPath, RecipeStartup* pOut, QString* pErr);
bool writeRecipeStartup(const QString& strPath, const RecipeStartup& st, QString* pErr);   // 20261015 ZJH 写：原子写、目录不在先建；写不下返回假并写原因
// 20261015 ZJH 开机该装哪一份：缺省配方（文件还在）→ 上次那份（文件还在）→ 空（调用方退回 recipes/default.json / 内建缺省）。
// Q13b 评审 A-M7：只认方案目录顶层、扫描认得的配方——带路径分隔符、点名旁挂文件、不是配方的跳过，原因进 pSkipped（调用方记日志）
QString resolveStartupRecipe(const QString& strRecipeDir, const RecipeStartup& st, QStringList* pSkipped = nullptr);

// 20260914 ZJH 读一份方案文件的"名片"（name 与 recipeNo），**不解析工位与流程**。
// 文件读不开、JSON 坏、不是对象，一律返回 false 并把原因写进 pErr——坏方案要让用户看见，
// 不能从列表里悄悄消失（那样他会以为文件丢了，去翻备份，而其实只是少了一个逗号）
bool readRecipeInfo(const QString& strPath, RecipeInfo* pOut, QString* pErr);

// 20260914 ZJH 给一批条目定编号。规则，按优先级：
//   ① 方案里显式写了 recipeNo（且 >0）的，**占住那个号**；
//   ② 同一个号被多条显式占用时（20261015 ZJH Q13b 评审 A-C1 / B-C1 改）：归属记录（mapOwners）里这个号的主人在其中 → 它留住，
//      其余标 bNoConflict、用临时号；记录里没有它的主人（第一次扫描、换了机器）→ **谁都不留**：这个号暂停用，几份都用临时号。
//      原来按文件名「先来的留住」——资源管理器拷出的「X - 副本.json」排在原件前面，拷贝抢走原件的号，固化编号又把新号写进原件，
//      PLC 按号换型就换到拷贝上；
//   ③ 其余（没写号的新文件、撞号的临时号）：没写号的文件若是记录里某个号的主人、且那个号空着 → 还给它（号键丢了也不漂）；
//      再按本表顺序从 1 起填**没被占用、也没在记录里出现过**的最小号（删掉的配方的号不再分给新文件）。
// 为什么不是简单地"按顺序 1..N 编号"：用户在方案里手写 recipeNo 就是为了钉住"这份方案永远是 5 号"
// ——PLC 那头的型号表是照着它写的。新增一份方案把别人的号挤走，就等于悄悄改了产线的对应关系。
// pConflicts 收撞号的说明（每次扫描都报，直到有人处理），可空
void assignRecipeNumbers(QVector<RecipeInfo>& vecRecipes, const QMap<int, QString>& mapOwners = {}, QStringList* pConflicts = nullptr);

// 20260914 ZJH 扫一个目录下的 *.json，读名片、按**文件名**排序、定编号。
// 排序用文件名而不是修改时间：编号要稳定，按时间排会让"今天改过哪份方案"影响到 PLC 的型号对应关系。
// 读失败的文件不进表，原因追加进 pErrors（调用方决定是提示还是只记日志）——一份坏方案不该让整个列表打不开。
// 20261015 ZJH Q13b：mapOwners 见 assignRecipeNumbers；撞号的说明也进 pErrors
QVector<RecipeInfo> scanRecipes(const QString& strDir, QStringList* pErrors = nullptr, const QMap<int, QString>& mapOwners = {});

// 20261015 ZJH Q13b 评审 A-C1：扫描之后的号归属记录——本次没撞号的条目按「号 → 文件名」写进去（这些文件原来记着的别的号作废），
// 不在方案库里的文件（删了的）留着（号不复用），撞号的文件原有的记录不动
QMap<int, QString> updatedRecipeOwners(const QMap<int, QString>& mapOld, const QVector<RecipeInfo>& vecRecipes);

// 20260922 ZJH **固化编号**（用户 09-22 就删除配方时的编号漂移做的裁定：「固化编号」）。
// 为什么非做不可：今天没有一份方案写了显式 recipeNo，编号是**按文件名顺序自动补**的。
// 删掉中间任意一份，其后所有方案的型号号当场前移一位——PLC 那张型号表立刻对不上，
// 而且没有任何报错，只会开始拿错配方测错件。
// 做法：把每一份**当前**的号写成它自己文件里的显式 recipeNo，从此增删不再影响别人。
// 代价（用户已知情）：会改写这些方案文件。只动 recipeNo 这一个键，其余内容原样读进原样写出；
// 但 JSON 会被重新排版（QJsonObject 按键有序），这一点与本程序平时保存方案的行为一致。
// 已经写了显式号的跳过（不重复写，也不改它）
// 20261015 ZJH Q13b-T1：pFailedPaths 收写不进的那几份的路径（调用方让它们不进方案库）；pPinned 收「名字 → 号」（审计用）。
// Q13b 评审 A-C1：撞号的那几份（bNoConflict）不写——它们文件里已经写着号，用的是临时号；B-Q5：更新版本的程序存的文件不改写（算写不进）
bool pinRecipeNumbers(const QVector<RecipeInfo>& vecRecipes, QString* pErr, QStringList* pFailedPaths = nullptr, QStringList* pPinned = nullptr);

// 20261015 ZJH Q13b 评审 A-C1：把一份配方文件里写的号去掉（只动 recipeNo 这一个键），下一次扫描给它分一个新号——给撞号的拷贝「重新分号」用
bool clearRecipeNumber(const QString& strPath, QString* pErr);



// 20260914 ZJH 按编号找。找不到返回 -1（不是抛异常也不是返回 0——0 是合法下标）
int indexOfRecipeNo(const QVector<RecipeInfo>& vecRecipes, int nRecipeNo);

}
