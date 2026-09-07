// 20260907 ZJH 逐帧步进状态机（设计 §3.2）：实时全放行；单帧未按键全拦；按一次放行一条；1 s 无帧超时回退一次；切实时清 armed
#include <doctest/doctest.h>
#include "StepGate.h"
using quartz::ui::StepGate;
TEST_CASE("StepGate: 实时全放行，单帧未 arm 全拦") {
    StepGate g;
    CHECK(g.mode() == StepGate::Mode::Live);
    CHECK(g.admit()); CHECK(g.admit());
    g.setMode(StepGate::Mode::Step);
    CHECK_FALSE(g.admit()); CHECK_FALSE(g.admit());
    CHECK_FALSE(g.armed());
}
TEST_CASE("StepGate: arm 后放行恰一条，随后再拦") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(1000);
    CHECK(g.armed());
    CHECK(g.admit());
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.admit());
}
TEST_CASE("StepGate: 超时只回退一次；Live 下 arm 无效且 timedOut 恒假") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(1000);
    CHECK_FALSE(g.timedOut(1500));
    CHECK(g.timedOut(2000));
    CHECK_FALSE(g.timedOut(2500));   // 已清 armed
    CHECK_FALSE(g.admit());
    g.setMode(StepGate::Mode::Live);
    g.arm(3000);
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.timedOut(9999));
    CHECK(g.admit());
}
// 20260907 ZJH 终审 M-7：连调两次 arm 的行为此前没有用例钉住。真实触发路径是"用户按了下一帧、帧还没来，
// 又按了一次"（顶栏按钮与 N/→ 两个快捷键都通向 onNextFrame，连点很容易发生）。约定是**后一次 arm 重置
// 计时起点**，不是被忽略、也不是累积成两次放行：① 计时起点跟着最后一次按键走，否则用户第二次按下的那一刻
// 起只等 200 ms 就被判超时，底栏弹一句他刚刚才取消掉的"工位无新帧"；② 放行仍然只有一条（admit 消费掉
// armed 之后立刻回到拦截），连按两次不该换来连跳两帧。末尾再单独钉一次自定义阈值分支（nTimeoutMs=500），
// 它此前只有缺省值 1000 被覆盖过
TEST_CASE("StepGate: 连调两次 arm 重置计时起点，仍只放行一条") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(1000);
    g.arm(1800);                       // 第二次按下：起点从 1000 移到 1800
    CHECK_FALSE(g.timedOut(2500));     // 距 1800 才 700 ms，未到 1 s——若起点还停在 1000 这里会误判超时
    CHECK(g.admit());                  // 帧到了，放行这一条
    CHECK_FALSE(g.admit());            // 连按两次也只放行一条，第二条照旧拦下
    g.arm(3000);
    CHECK(g.timedOut(3500, 500));      // 自定义阈值分支：恰好等于阈值即判超时（实现是 < nTimeoutMs 才继续等）
}
TEST_CASE("StepGate: 切回 Live 清 armed，再切 Step 从未 arm 开始") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(10);
    g.setMode(StepGate::Mode::Live);
    g.setMode(StepGate::Mode::Step);
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.admit());
}
