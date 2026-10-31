#include "SetupSteps.h"
#include "CheckItemRows.h"   // 20260928 ZJH ⑤b P3d：groupCheckItems——逐个检测的同一项 N 条按一条数
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 数检查项：逐个检测的同一项按一条算，设了上下限的算已判
void countCheckItems(const QVector<abi::CheckItem>& vecItems, int* pnTotal, int* pnJudged) {
    int nTotal = 0, nJudged = 0;  // 20261031 ZJH 总条数与设了限值的条数
    for (const CheckItemGroup& g : groupCheckItems(vecItems, QString())) {  // 20261031 ZJH 按组数，一组一条
        ++nTotal;   // 一组一条
        const abi::CheckItem& ci = vecItems.at(g.vecIndex.first());   // 限值各个共用：看组里第一项
        if (!abi::CheckItem::unlimited(ci.dMin) || !abi::CheckItem::unlimited(ci.dMax)) ++nJudged;  // 20261031 ZJH 有一侧设了限值就算已判
    }
    if (pnTotal) *pnTotal = nTotal;  // 20261031 ZJH 调用方要总数才写
    if (pnJudged) *pnJudged = nJudged;  // 20261031 ZJH 调用方要已判数才写
}

// 20261031 ZJH 按枚举顺序列出全部步骤
QVector<SetupStep> allSetupSteps() {
    // 20260914 ZJH 按枚举的数字顺序铺开。用循环而不是手写五条字面量：改步数时只要动枚举，
    // 这里不必跟着改，也就不会出现"枚举加了一步、这张表忘了加"这种只在界面上看得见的漏
    QVector<SetupStep> vec;
    vec.reserve(kSetupStepCount);  // 20261031 ZJH 预留五个位置
    for (int i = 0; i < kSetupStepCount; ++i) vec.push_back(static_cast<SetupStep>(i));  // 20261031 ZJH 逐个数字值转成步骤
    return vec;                    // 20261031 ZJH 五步，按顺序
}

// 20261031 ZJH 每一步的标题文字
QString stepTitleOf(SetupStep step) {
    switch (step) {  // 20261031 ZJH 按步骤分派
    case SetupStep::Recipe: return QCoreApplication::translate("quartz::ui::SetupSteps", "① 方案");  // 20261031 ZJH 第一步
    case SetupStep::Image:  return QCoreApplication::translate("quartz::ui::SetupSteps", "② 取图");  // 20261031 ZJH 第二步
    case SetupStep::Flow:   return QCoreApplication::translate("quartz::ui::SetupSteps", "③ 流程");  // 20261031 ZJH 第三步
    case SetupStep::Judge:  return QCoreApplication::translate("quartz::ui::SetupSteps", "④ 判定");  // 20261031 ZJH 第四步
    case SetupStep::Output: return QCoreApplication::translate("quartz::ui::SetupSteps", "⑤ 输出");  // 20261031 ZJH 第五步
    case SetupStep::Count:  break;   // 哨兵不是一步，落到下面的兜底
    }
    // 20260914 ZJH 五个 case 已覆盖全部实义枚举值，这一支堵 /W4 C4715（不用 default，保留"新增枚举值
    // 忘了加 case 时编译器照样警告"这条安全网，同全项目既定写法）
    return QString();
}

// 20261031 ZJH 每一步此刻的状态：完成、待办或还轮不到
StepState stepStateOf(SetupStep step, const SetupFacts& facts) {
    // 20260914 ZJH 三条前置事实，下面各步按需引用。**按事实判，不按"前一步 chip 是不是 Done"**——
    // 后者会把五步连成一条僵硬的链，用户明明已经有图有工具，只因为某个可选项没填就被挡在别处
    const bool bRecipe = facts.bHasRecipe;                       // 有方案才谈得上配任何东西
    const bool bImage  = bRecipe && facts.bHasImageSource;       // 有图才有处摆工具
    const bool bTools  = bImage && facts.nNodes > 0;             // 有工具才可能产出检查项
    const bool bValues = bTools && facts.nCheckItems > 0;        // 有值才有得判、才有字段可送

    switch (step) {  // 20261031 ZJH 按步骤分派
    case SetupStep::Recipe:  // 20261031 ZJH 第一步：方案
        // 20260914 ZJH 第一步没有前置，永远可做
        return bRecipe ? StepState::Done : StepState::Todo;
    case SetupStep::Image:   // 20261031 ZJH 第二步：取图
        if (!bRecipe) return StepState::Blocked;  // 20261031 ZJH 没方案：还轮不到
        return facts.bHasImageSource ? StepState::Done : StepState::Todo;  // 20261031 ZJH 有图像来源就算完成
    case SetupStep::Flow:    // 20261031 ZJH 第三步：流程
        if (!bImage) return StepState::Blocked;   // 20261031 ZJH 没图：还轮不到
        return facts.nNodes > 0 ? StepState::Done : StepState::Todo;       // 20261031 ZJH 有工具就算完成
    case SetupStep::Judge:                        // 20261031 ZJH 第四步：判定
        // 20260914 ZJH 判据用 nCheckItems 不是 nNodes：**有工具 ≠ 有值**。三个工具摆着但一轮都没跑过
        // （或跑了全失败）时，判定页是一张空表，让用户点进去对着空表发愣不如告诉他"先跑一轮"
        if (!bValues) return StepState::Blocked;
        // 20260914 ZJH 设满了才算 Done，设了一部分仍是 Todo——"差三条没设"和"一条没设"对用户是同一件
        // 待办事项，都得点进去接着设；只有全设完才是真的不用再来了
        return facts.nJudgedItems >= facts.nCheckItems ? StepState::Done : StepState::Todo;
    case SetupStep::Output:  // 20261031 ZJH 第五步：输出
        if (!bValues) return StepState::Blocked;  // 20261031 ZJH 没值：还轮不到
        return facts.nOutputFields > 0 ? StepState::Done : StepState::Todo;  // 20261031 ZJH 勾了输出字段才算完成
    case SetupStep::Count:                        // 20261031 ZJH 哨兵不是一步
        break;
    }
    return StepState::Todo;   // 同 stepTitleOf：堵 C4715，保留新增枚举值的编译警告
}

// 20261031 ZJH 每一步的提示语，还轮不到时说清缺的是哪一件
QString stepHintOf(SetupStep step, const SetupFacts& facts) {
    // 20260914 ZJH 这句话是向导视图真正的价值：五个按钮谁都会摆，难的是让用户知道**为什么**
    // 现在点不动第 ④ 步。所以 Blocked 一律说"缺的是哪一件"，而不是一句泛泛的"未完成"
    const StepState state = stepStateOf(step, facts);
    switch (step) {  // 20261031 ZJH 按步骤分派
    case SetupStep::Recipe:  // 20261031 ZJH 第一步：方案
        // 20261031 ZJH 载入了说已载入，否则叫用户新建或打开
        return state == StepState::Done ? QCoreApplication::translate("quartz::ui::SetupSteps", "当前方案已载入")
                                        : QCoreApplication::translate("quartz::ui::SetupSteps", "先新建或打开一份方案");
    case SetupStep::Image:   // 20261031 ZJH 第二步：取图
        if (state == StepState::Blocked) return QCoreApplication::translate("quartz::ui::SetupSteps", "先在第 ① 步选好方案");  // 20261031 ZJH 没方案：先选方案
        // 20261031 ZJH 图来源已就绪，否则叫用户选相机或文件夹
        return state == StepState::Done ? QCoreApplication::translate("quartz::ui::SetupSteps", "图像来源已就绪")
                                        : QCoreApplication::translate("quartz::ui::SetupSteps", "选相机或文件夹作为图像来源");
    case SetupStep::Flow:  // 20261031 ZJH 第三步：流程
        if (state == StepState::Blocked) return QCoreApplication::translate("quartz::ui::SetupSteps", "先在第 ② 步把图配出来");  // 20261031 ZJH 没图：先配图
        // 20261031 ZJH 有工具说几个，否则叫用户加第一个
        return state == StepState::Done ? QCoreApplication::translate("quartz::ui::SetupSteps", "已有 %1 个工具").arg(facts.nNodes)
                                        : QCoreApplication::translate("quartz::ui::SetupSteps", "按目的添加第一个工具");
    case SetupStep::Judge:  // 20261031 ZJH 第四步：判定
        if (state == StepState::Blocked) {  // 20261031 ZJH 还轮不到：分没工具与没跑过两种
            // 20260914 ZJH 两种 Blocked 的原因完全不同，给的下一步动作也不同：没工具是"去加工具"，
            // 有工具没值是"去跑一轮"。合并成一句话会让后一种情况的用户跑去第 ③ 步白忙一趟
            if (facts.nNodes > 0) return QCoreApplication::translate("quartz::ui::SetupSteps", "先让流程跑一轮，才有实测值可判");
            return QCoreApplication::translate("quartz::ui::SetupSteps", "先在第 ③ 步添加工具");  // 20261031 ZJH 没工具：先加工具
        }
        if (state == StepState::Done) return QCoreApplication::translate("quartz::ui::SetupSteps", "%1 条检查项都已设公差").arg(facts.nCheckItems);  // 20261031 ZJH 都设了：说共几条
        // 20260914 ZJH 说清还剩几条。只说"未完成"等于没说，用户得点进去一条条数
        return QCoreApplication::translate("quartz::ui::SetupSteps", "还有 %1 条检查项没设上下限").arg(facts.nCheckItems - facts.nJudgedItems);
    case SetupStep::Output:  // 20261031 ZJH 第五步：输出
        if (state == StepState::Blocked) {  // 20261031 ZJH 还轮不到：分没工具与没跑过两种
            if (facts.nNodes > 0) return QCoreApplication::translate("quartz::ui::SetupSteps", "先让流程跑一轮，才有字段可选");  // 20261031 ZJH 有工具没跑过：先跑一轮
            return QCoreApplication::translate("quartz::ui::SetupSteps", "先在第 ③ 步添加工具");  // 20261031 ZJH 没工具：先加工具
        }
        if (state == StepState::Done) return QCoreApplication::translate("quartz::ui::SetupSteps", "已勾选 %1 个输出字段").arg(facts.nOutputFields);  // 20261031 ZJH 勾了：说勾了几个
        // 20260914 ZJH 明说"可以不勾"：不往外送、只在屏幕上看是完全正常的用法，不该让用户以为自己漏了一步
        return QCoreApplication::translate("quartz::ui::SetupSteps", "勾选要送给上位机的字段（可以不勾）");
    case SetupStep::Count:  // 20261031 ZJH 哨兵不是一步
        break;
    }
    return QString();       // 20261031 ZJH 兜底，堵编译警告
}

// 20261031 ZJH 调机结果能否开机：没有一步是还轮不到（判定与输出只因没跑出值的不算）
bool setupUsable(const SetupFacts& facts) {
    // 20260914 ZJH 判据是"没有一步是 Blocked"，**不是"全部 Done"**。
    // 输出一条都不勾也能跑（不往外送而已）；判定不设也能跑（只出测量值，现场做数据采集时很常见）。
    // 要求全 Done 会逼着用户为了开机胡乱填一对上下限，那比不判更危险——屏幕上会出现假的 OK。
    // 另外这条**不能**把"检查项还是 0"算成不可用：跑起来才会有检查项，挡住就成了死锁
    // （要跑才有值，要有值才让跑）
    for (SetupStep s : allSetupSteps()) {
        if (stepStateOf(s, facts) == StepState::Blocked) {  // 20261031 ZJH 这一步还轮不到
            // 20260914 ZJH 唯一的例外：判定/输出因为"还没跑出值"而 Blocked 不算拦路虎，见上面那段死锁分析
            if ((s == SetupStep::Judge || s == SetupStep::Output) && facts.nNodes > 0) continue;
            return false;  // 20261031 ZJH 真拦路：不能开机
        }
    }
    return true;           // 20261031 ZJH 没有拦路的步骤
}

}
