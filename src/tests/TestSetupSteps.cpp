// 20260914 ZJH M1-T1：设置态五步导航的状态判据。
//
// 这一层为什么值得测：`SetupNavigator` 那条 chip 条画成什么样，完全由这里算出来的状态决定。
// 判据留在部件里就只能靠截图验，而"第 ④ 步在流程还没有节点时应该是灰的"这种话，靠眼睛看截图
// 是验不住的——它有五步 × 三态 × 若干前置组合。摘成纯函数之后它们就是一条条断言。
//
// 本文件不依赖任何部件，测试进程只有 QCoreApplication 也能跑（见 TestMain.cpp）。
#include <doctest/doctest.h>

#include "SetupSteps.h"

#include <QSet>   // 20260914 ZJH 「五个标题两两不同」那条用例要 QSet 去重；SetupSteps.h 自己用不到它，不该为了测试去加

using namespace quartz::ui;

namespace {

// 20260914 ZJH 造一份"什么都配好了"的事实，各用例再按需往回退一项——比每条用例从零填五个字段清楚，
// 也让"只差这一项"这个意图在代码上一眼可见
SetupFacts full() {
    SetupFacts f;
    f.bHasRecipe = true;
    f.bHasImageSource = true;
    f.nNodes = 3;
    f.nCheckItems = 4;
    f.nJudgedItems = 4;
    f.nOutputFields = 2;
    return f;
}

}   // namespace

TEST_CASE("SetupSteps: 五步的次序与标题") {
    const auto steps = allSetupSteps();
    REQUIRE(steps.size() == 5);
    CHECK(steps[0] == SetupStep::Recipe);
    CHECK(steps[1] == SetupStep::Image);
    CHECK(steps[2] == SetupStep::Flow);
    CHECK(steps[3] == SetupStep::Judge);
    CHECK(steps[4] == SetupStep::Output);
    CHECK(kSetupStepCount == 5);

    // 20260914 ZJH 圈号必须在标题里。它不是装饰——操作员和电话那头的工程师靠它对齐"你现在点第几个"，
    // 比"点那个写着判定的"可靠得多（现场经常同时开着几个写着相近字样的东西）
    CHECK(stepTitleOf(SetupStep::Recipe).startsWith(QStringLiteral("①")));
    CHECK(stepTitleOf(SetupStep::Output).startsWith(QStringLiteral("⑤")));
    // 20260914 ZJH 五个标题两两不同：复制粘贴写串了的话，chip 条上会出现两个一样的名字而不报任何错
    QSet<QString> setTitles;
    for (SetupStep s : steps) setTitles.insert(stepTitleOf(s));
    CHECK(setTitles.size() == 5);
}

TEST_CASE("SetupSteps: 全配好时五步皆 Done") {
    const SetupFacts f = full();
    for (SetupStep s : allSetupSteps()) {
        CAPTURE(static_cast<int>(s));
        CHECK(stepStateOf(s, f) == StepState::Done);
    }
    CHECK(setupUsable(f));
}

TEST_CASE("SetupSteps: 没方案时，第 ① 步 Todo、其余全 Blocked") {
    SetupFacts f;   // 全零：刚装好、第一次打开的样子
    CHECK(stepStateOf(SetupStep::Recipe, f) == StepState::Todo);
    CHECK(stepStateOf(SetupStep::Image,  f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Flow,   f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Judge,  f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Output, f) == StepState::Blocked);
    CHECK_FALSE(setupUsable(f));
    // 20260914 ZJH 提示语要说清"还差什么"，不是一句泛泛的"未完成"。这是向导视图真正的价值：
    // 五个按钮谁都会摆，难的是让用户知道**为什么**现在点不动第 ④ 步
    CHECK(stepHintOf(SetupStep::Image, f).contains(QStringLiteral("方案")));
}

TEST_CASE("SetupSteps: Blocked 按「依赖的事实不成立」判，不按「前一步 chip 不是 Done」") {
    // 20260914 ZJH 这是本文件最要紧的一条。把五步连成僵硬的链（前一步不 Done 后面全 Blocked）会让
    // 用户卡在毫无道理的地方：他明明已经有图、有三个工具、判定也设好了，只因为输出字段一条都没勾
    // （而那本来就是可选的），就被挡在别处。按**事实**判，链子只在真的断的地方断。
    SetupFacts f = full();
    f.nOutputFields = 0;          // 第 ⑤ 步没做
    CHECK(stepStateOf(SetupStep::Output, f) == StepState::Todo);      // 它自己是"还没做"
    CHECK(stepStateOf(SetupStep::Judge,  f) == StepState::Done);      // 但不该反过来影响第 ④ 步
    CHECK(stepStateOf(SetupStep::Flow,   f) == StepState::Done);
    // 20260914 ZJH 而且"输出一条都不勾"是完全正常的配置（不往外送、只在屏幕上看），不该挡住切运行态
    CHECK(setupUsable(f));
}

TEST_CASE("SetupSteps: 判定一条都没设时第 ④ 步 Todo，但不影响能不能跑") {
    SetupFacts f = full();
    f.nJudgedItems = 0;
    CHECK(stepStateOf(SetupStep::Judge, f) == StepState::Todo);
    // 20260914 ZJH 不设判定也能跑——那是"只出测量值、不判合格与否"的用法，现场做数据采集时很常见。
    // 把它当成 Blocked 会逼着用户为了开机而胡乱填一对上下限，那比不判更危险（屏幕上会出现假的 OK）
    CHECK(setupUsable(f));
}

TEST_CASE("SetupSteps: 有方案没图源——第 ② 步 Todo，第 ③④⑤ 步 Blocked") {
    SetupFacts f;
    f.bHasRecipe = true;
    CHECK(stepStateOf(SetupStep::Recipe, f) == StepState::Done);
    CHECK(stepStateOf(SetupStep::Image,  f) == StepState::Todo);
    // 20260914 ZJH 没有图就没处摆工具：第 ③ 步此刻做不了，是真的做不了，不是界面故意拦着
    CHECK(stepStateOf(SetupStep::Flow,   f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Judge,  f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Output, f) == StepState::Blocked);
    CHECK_FALSE(setupUsable(f));
    CHECK(stepHintOf(SetupStep::Flow, f).contains(QStringLiteral("图")));
}

TEST_CASE("SetupSteps: 有图源没工具——第 ③ 步 Todo，判定与输出 Blocked") {
    SetupFacts f;
    f.bHasRecipe = true;
    f.bHasImageSource = true;
    CHECK(stepStateOf(SetupStep::Image, f) == StepState::Done);
    CHECK(stepStateOf(SetupStep::Flow,  f) == StepState::Todo);
    // 20260914 ZJH 一个工具都没有 ⇒ 一条检查项都产不出来 ⇒ 没有值可判、没有字段可送
    CHECK(stepStateOf(SetupStep::Judge,  f) == StepState::Blocked);
    CHECK(stepStateOf(SetupStep::Output, f) == StepState::Blocked);
    CHECK_FALSE(setupUsable(f));
}

TEST_CASE("SetupSteps: 有工具但这一轮一条检查项都没产出——判定仍 Blocked") {
    // 20260914 ZJH 这一条分得很细，但它对应一个真实局面：流程里摆了三个工具，可它们都还没跑过
    // （或者跑了但全失败），nCheckItems 是 0。此时判定页会是一张空表，让用户点进去对着空表发愣
    // 不如直接告诉他"先让流程跑出一轮"。注意判据用的是 nCheckItems 不是 nNodes——有工具 ≠ 有值
    SetupFacts f;
    f.bHasRecipe = true;
    f.bHasImageSource = true;
    f.nNodes = 3;
    f.nCheckItems = 0;
    CHECK(stepStateOf(SetupStep::Flow,  f) == StepState::Done);
    CHECK(stepStateOf(SetupStep::Judge, f) == StepState::Blocked);
    CHECK(stepHintOf(SetupStep::Judge, f).contains(QStringLiteral("跑")));
    // 20260914 ZJH 但这不该挡住开机：跑起来才会有检查项，挡住就成了死锁（要跑才有值，要有值才让跑）
    CHECK(setupUsable(f));
}

TEST_CASE("SetupSteps: 判定设了一部分——算 Todo 不算 Done，提示要说清还剩几条") {
    SetupFacts f = full();
    f.nCheckItems = 5;
    f.nJudgedItems = 2;
    CHECK(stepStateOf(SetupStep::Judge, f) == StepState::Todo);
    const QString strHint = stepHintOf(SetupStep::Judge, f);
    // 20260914 ZJH 提示里要出现"还剩 3 条"这个数。只说"未完成"等于没说——用户得点进去一条条数
    CHECK(strHint.contains(QStringLiteral("3")));
}

TEST_CASE("⑤b P3d 导航计数：逐个检测的同一项 N 条按一条算；设没设限按组算") {
    QVector<quartz::abi::CheckItem> vec;
    for (int k = 0; k < 3; ++k) {   // 卡尺.宽度 ×3（逐个），设了限
        quartz::abi::CheckItem ci;
        ci.strNode = QStringLiteral("卡尺"); ci.strName = QStringLiteral("宽度"); ci.strSource = QStringLiteral("卡尺.value");
        ci.dMin = 11.0; ci.dMax = 13.0; ci.nInstance = k;
        vec << ci;
    }
    quartz::abi::CheckItem plain;   // 找圆.外径（不是逐个的），没设限
    plain.strNode = QStringLiteral("找圆"); plain.strName = QStringLiteral("外径"); plain.strSource = QStringLiteral("找圆.diameter");
    vec << plain;
    quartz::abi::CheckItem oneSide;   // 找圆.圆度：只设了上限，也算设了
    oneSide.strNode = QStringLiteral("找圆"); oneSide.strName = QStringLiteral("圆度"); oneSide.strSource = QStringLiteral("找圆.roundness");
    oneSide.dMax = 0.5;
    vec << oneSide;
    int nTotal = -1, nJudged = -1;
    countCheckItems(vec, &nTotal, &nJudged);
    CHECK(nTotal == 3);
    CHECK(nJudged == 2);
}
