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
TEST_CASE("StepGate: 切回 Live 清 armed，再切 Step 从未 arm 开始") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(10);
    g.setMode(StepGate::Mode::Live);
    g.setMode(StepGate::Mode::Step);
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.admit());
}
