#pragma once
// 20260914 ZJH M1-T2（D4：方案编号制）：方案库的**纯逻辑层**——扫出目录里有哪些方案、各自叫什么、
// 编号是几。不含 Qt Widgets，也不做任何文件以外的副作用，因而可以在临时目录上完整单测。
//
// 为什么编号这件事值得单独成层：`recipeNo` 是**上位机换型号与方案的一一对应关系**（D4）。PLC 送来
// 「切到 3 号」，这里答错一个数，产线就会拿着错的配方去测错的件——那是会流出不良品的错，不是界面瑕疵。
// 判据留在扫目录那个函数里面只能靠"跑一遍看看"验，摘出来之后每一条规则都是一条断言。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §2
#include <QString>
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
};

// 20260914 ZJH 读一份方案文件的"名片"（name 与 recipeNo），**不解析工位与流程**。
// 文件读不开、JSON 坏、不是对象，一律返回 false 并把原因写进 pErr——坏方案要让用户看见，
// 不能从列表里悄悄消失（那样他会以为文件丢了，去翻备份，而其实只是少了一个逗号）
bool readRecipeInfo(const QString& strPath, RecipeInfo* pOut, QString* pErr);

// 20260914 ZJH 给一批条目定编号。规则，按优先级：
//   ① 方案里显式写了 recipeNo（且 >0）的，**占住那个号**；
//   ② 同一个号被多条显式占用时，**先来的留住**（先来 = 本表当前顺序，调用方已按文件名排好），
//      后来的标记 bNoConflict 并降级成"没写号"，走 ③；
//   ③ 其余按本表顺序，从 1 起依次填**还没被占用的**最小号。
// 为什么不是简单地"按顺序 1..N 编号"：用户在方案里手写 recipeNo 就是为了钉住"这份方案永远是 5 号"
// ——PLC 那头的型号表是照着它写的。新增一份方案把别人的号挤走，就等于悄悄改了产线的对应关系
void assignRecipeNumbers(QVector<RecipeInfo>& vecRecipes);

// 20260914 ZJH 扫一个目录下的 *.json，读名片、按**文件名**排序、定编号。
// 排序用文件名而不是修改时间：编号要稳定，按时间排会让"今天改过哪份方案"影响到 PLC 的型号对应关系。
// 读失败的文件不进表，原因追加进 pErrors（调用方决定是提示还是只记日志）——一份坏方案不该让整个列表打不开
QVector<RecipeInfo> scanRecipes(const QString& strDir, QStringList* pErrors = nullptr);

// 20260922 ZJH **固化编号**（用户 09-22 就删除配方时的编号漂移做的裁定：「固化编号」）。
// 为什么非做不可：今天没有一份方案写了显式 recipeNo，编号是**按文件名顺序自动补**的。
// 删掉中间任意一份，其后所有方案的型号号当场前移一位——PLC 那张型号表立刻对不上，
// 而且没有任何报错，只会开始拿错配方测错件。
// 做法：把每一份**当前**的号写成它自己文件里的显式 recipeNo，从此增删不再影响别人。
// 代价（用户已知情）：会改写这些方案文件。只动 recipeNo 这一个键，其余内容原样读进原样写出；
// 但 JSON 会被重新排版（QJsonObject 按键有序），这一点与本程序平时保存方案的行为一致。
// 已经写了显式号的跳过（不重复写，也不改它）
bool pinRecipeNumbers(const QVector<RecipeInfo>& vecRecipes, QString* pErr);



// 20260914 ZJH 按编号找。找不到返回 -1（不是抛异常也不是返回 0——0 是合法下标）
int indexOfRecipeNo(const QVector<RecipeInfo>& vecRecipes, int nRecipeNo);

}
