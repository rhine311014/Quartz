#include "StepGate.h"

namespace quartz::ui {

// 20261031 ZJH 切模式，并清掉等待放行的标志
void StepGate::setMode(Mode mode) {
    m_mode = mode;    // 20260907 ZJH 记下新模式
    // 20260907 ZJH 无论切成哪个模式都清 armed：切进 Step 要从"未按键"的干净状态开始，不能带着上一次
    // 残留的 armed 直接放行一条；切回 Live 更要清干净，否则下次再切回 Step 时 armed 还留着旧值，
    // 行为就对不上「Step 一进入即冻结」这条约定
    m_bArmed = false;
}

// 20261031 ZJH 当前模式
StepGate::Mode StepGate::mode() const {
    return m_mode;   // 20260907 ZJH 单纯回读，不做加工
}

// 20261031 ZJH 按一下模式按钮后的下一个模式
StepGate::Mode StepGate::nextMode(Mode mode) {
    // 20260914 ZJH Live → Step → Preview → Live。见头文件对这个顺序的说明（Preview 排最后，
    // 生产中手滑一下不会直接把相机抢走）
    switch (mode) {
    case Mode::Live:    return Mode::Step;  // 20261031 ZJH 实时之后是单帧
    case Mode::Step:    return Mode::Preview;  // 20261031 ZJH 单帧之后是预览
    case Mode::Preview: return Mode::Live;     // 20261031 ZJH 预览之后回到实时
    }
    return Mode::Live;   // 20260914 ZJH 堵 /W4 C4715，不用 default——新增枚举值时编译器照样警告
}

// 20261031 ZJH 按下「下一帧」：只在单帧模式下记为等待放行并记下时刻
void StepGate::arm(qint64 nNowMs) {
    // 20260907 ZJH Live 下 arm 无效：按钮本就隐藏，程序化误调（例如残留的信号连接在切回实时后仍被触发）
    // 不该改变状态——直接 return，既不置 armed 也不记时刻
    // 20260914 ZJH Live 与 Preview 下 arm 都无效：两者都没有"等下一帧"这回事（Live 全放行，
    // Preview 根本不走记录这条路）。按钮在这两态下本就隐藏，这里挡的是程序化误调
    if (m_mode != Mode::Step) return;
    m_bArmed = true;    // 20260907 ZJH 记下"已按下下一帧，正等待放行"
    m_nArmMs = nNowMs;  // 20260907 ZJH 记下按下的时刻，供 timedOut 计算已等待时长
}

// 20261031 ZJH 是否已按下「下一帧」、正等待放行
bool StepGate::armed() const {
    return m_bArmed;   // 20260907 ZJH 单纯回读
}

// 20261031 ZJH 一条记录到达时问：这一条要不要显示
bool StepGate::admit() {
    // 20260907 ZJH 实时模式：无条件放行，不消耗/改动任何状态——实时画面每一帧都该正常显示
    if (m_mode == Mode::Live) return true;
    // 20260914 ZJH 预览模式：**一律拦下**。预览期间相机已被抢去自由出图、检测是停的，本不该有记录到达；
    // 但切进预览的那一刻，管道里可能还压着切之前就已产出、正在路上的记录（节流器/桥都是异步的）。
    // 放行它就会在预览画面上闪一下旧的检测结果——用户正盯着画面调焦，那一闪会被当成"相机动了"
    if (m_mode == Mode::Preview) return false;
    // 20260907 ZJH 单帧模式且未 armed：默认拦截——这正是"暂停在当前帧、等用户点下一帧"的核心行为
    if (!m_bArmed) return false;
    // 20260907 ZJH 单帧模式且已 armed：放行这一条，同时立即清 armed——保证"按一次只放行一条"；
    // 不清的话后续记录会一路放行下去，等于悄悄退化成实时模式
    m_bArmed = false;
    return true;  // 20261031 ZJH 放行这一条
}

// 20261031 ZJH 等「下一帧」是否已超时，超时只报一次
bool StepGate::timedOut(qint64 nNowMs, int nTimeoutMs) {
    // 20260907 ZJH 只有 Step&&armed 才可能超时：Live 模式不存在"等待帧"这回事，未 armed 也没有起算点，
    // 两种情况都直接判假，不进入时间比较
    if (m_mode != Mode::Step || !m_bArmed) return false;
    // 20260907 ZJH 还没到超时时长：仍在正常等待中，不动状态，返回假
    if (nNowMs - m_nArmMs < nTimeoutMs) return false;
    // 20260907 ZJH 命中超时：清 armed 后返回 true——调用方据此把画面回退到最近一帧并提示用户；清掉 armed
    // 后下一次再调 timedOut 会在函数开头的 !m_bArmed 分支就短路返回 false，保证「只返回一次真」
    m_bArmed = false;
    return true;  // 20261031 ZJH 超时了，调用方回退到最近一帧并提示
}

}
