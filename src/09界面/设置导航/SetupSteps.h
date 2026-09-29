#pragma once
// 20260914 ZJH M1-T1：设置态五步导航的**纯逻辑层**——有哪五步、每一步此刻是什么状态、还差什么。
//
// 为什么单独成层：`SetupNavigator` 是一条 chip 条，它该画成什么样完全由这里算出来的状态决定。
// 把判据留在部件里就只能靠截图验；摘出来之后，"第 ④ 步在流程还没有节点时应该是灰的"这种话
// 变成一条断言（见 src/tests/TestSetupSteps.cpp）。本文件不碰 QWidget，也**不认识 Solution**——
// 调用方把它需要的那几个数摘成 SetupFacts 递进来，理由见该结构注释。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §3
#include "CheckItem.h"   // 20260928 ZJH ⑤b P3d：countCheckItems 按组数检查项
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260914 ZJH 五步的次序就是操作员该走的次序，与基恩士那类产品一致：先有方案 → 才有图 →
// 才谈得上在图上摆工具 → 才有值可判 → 才有结果可送出去。**枚举值的数字顺序即显示顺序**，
// 中间不留空档，界面直接拿它当下标用
enum class SetupStep {
    Recipe = 0,   // ① 方案：新建 / 打开 / 另存
    Image,        // ② 取图：相机或文件夹来源、触发方式
    Flow,         // ③ 流程：加工具、连线（工程师视图的画布并在这一步）
    Judge,        // ④ 判定：公差与上下限
    Output,       // ⑤ 输出：结果字段勾选
    Count         // 哨兵，不是一步；用来写循环边界与数组长度，改步数时只改这里上面的
};

constexpr int kSetupStepCount = static_cast<int>(SetupStep::Count);

// 20260914 ZJH 一步在 chip 条上的三种样子。
// Todo   = 轮到你了，但还没做完（可点，高亮）
// Done   = 这一步该给的都给了（可点，打勾）
// Blocked= 前面的步没做完，现在做这一步没有意义（可点但灰着——**不禁用**，理由见 stepStateOf）
enum class StepState { Todo, Done, Blocked };

// 20260914 ZJH 判据要的全部输入。**刻意不收 vision::Solution&**：那会让本层跟着内核头文件一起变动，
// 也没法在测试里三行造出一个"流程有 3 个节点但一个判定都没设"的局面——而那正是最该测的局面。
// 调用方（主窗口）从 Solution 摘这几个数，摘的过程本身没有分支，不值得再测一遍
struct SetupFacts {
    bool bHasRecipe = false;       // 当前是否载入了一份方案
    bool bHasImageSource = false;  // 流程里有图像源节点，且它的来源是可用的（相机在线 / 文件夹存在）
    int  nNodes = 0;               // 流程里**除图像源之外**的节点数：图像源是第 ② 步的事，不该替第 ③ 步充数
    int  nCheckItems = 0;          // 算子这一轮产出的检查项总数
    int  nJudgedItems = 0;         // 其中设了上下限（不是 ±1e9 哨兵）的条数
    int  nOutputFields = 0;        // 输出页勾选的字段数
};

// 20260914 ZJH 这一步此刻是什么状态。Blocked 的判据一律是"**它依赖的前置事实还不成立**"，
// 不是"前一步的 chip 不是 Done"——后者会让五步连成一条僵硬的链：用户明明已经有图有工具了，
// 只因为第 ① 步的方案名还是缺省的就被挡在第 ④ 步外面。按事实判，链子就只在真的断的地方断
StepState stepStateOf(SetupStep step, const SetupFacts& facts);

// 20260914 ZJH chip 下面那行小字：Todo/Blocked 时说"还差什么"，Done 时说"已经有什么"。
// 这句话是向导视图真正的价值所在——五个按钮谁都会摆，难的是让用户知道**为什么**现在点不动第 ④ 步
QString stepHintOf(SetupStep step, const SetupFacts& facts);

// 20260914 ZJH chip 上的标题，含前面那个圈号。圈号不是装饰：它是操作员和电话那头的工程师
// 对齐"你现在点第几个"的唯一凭据，比"点那个写着判定的"可靠得多
QString stepTitleOf(SetupStep step);

// 20260914 ZJH 按顺序列出全部五步，界面直接遍历它建 chip，不必自己写 for (int i=0;i<5;++i) 再强转
QVector<SetupStep> allSetupSteps();

// 20260914 ZJH 整条流程算不算"配得能跑了"：五步里**没有一步是 Blocked**。
// 注意不是"全部 Done"——输出字段一条都不勾也能跑（不往外送而已），判定不设也能跑（只出测量值）。
// 这条用来决定顶栏那个「切到运行」按钮亮不亮
bool setupUsable(const SetupFacts& facts);

// 20260928 ZJH ⑤b P3d（设计修订 v2 R12）：从一轮的检查项摘出导航要的两个数——检查项条数、其中设了上下限的条数。
// 逐个检测的同一项 N 条按**一条**算（同节点、同来源、同名，与检查项表同一种分组）；原先按条数数，一件 6 个就把
// 「还有 3 条没设公差」说成「还有 18 条」。「设了上下限」= 至少一边不是 ±1e9 那个不限哨兵
void countCheckItems(const QVector<quartz::abi::CheckItem>& vecItems, int* pnTotal, int* pnJudged);

}
