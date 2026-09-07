#include "StepGate.h"

namespace quartz::ui {

void StepGate::setMode(Mode mode) {
    m_mode = mode;    // 20260907 ZJH 记下新模式
    // 20260907 ZJH 无论切成哪个模式都清 armed：切进 Step 要从"未按键"的干净状态开始，不能带着上一次
    // 残留的 armed 直接放行一条；切回 Live 更要清干净，否则下次再切回 Step 时 armed 还留着旧值，
    // 行为就对不上「Step 一进入即冻结」这条约定
    m_bArmed = false;
}

StepGate::Mode StepGate::mode() const {
    return m_mode;   // 20260907 ZJH 单纯回读，不做加工
}

void StepGate::arm(qint64 nNowMs) {
    // 20260907 ZJH Live 下 arm 无效：按钮本就隐藏，程序化误调（例如残留的信号连接在切回实时后仍被触发）
    // 不该改变状态——直接 return，既不置 armed 也不记时刻
    if (m_mode != Mode::Step) return;
    m_bArmed = true;    // 20260907 ZJH 记下"已按下下一帧，正等待放行"
    m_nArmMs = nNowMs;  // 20260907 ZJH 记下按下的时刻，供 timedOut 计算已等待时长
}

bool StepGate::armed() const {
    return m_bArmed;   // 20260907 ZJH 单纯回读
}

bool StepGate::admit() {
    // 20260907 ZJH 实时模式：无条件放行，不消耗/改动任何状态——实时画面每一帧都该正常显示
    if (m_mode == Mode::Live) return true;
    // 20260907 ZJH 单帧模式且未 armed：默认拦截——这正是"暂停在当前帧、等用户点下一帧"的核心行为
    if (!m_bArmed) return false;
    // 20260907 ZJH 单帧模式且已 armed：放行这一条，同时立即清 armed——保证"按一次只放行一条"；
    // 不清的话后续记录会一路放行下去，等于悄悄退化成实时模式
    m_bArmed = false;
    return true;
}

bool StepGate::timedOut(qint64 nNowMs, int nTimeoutMs) {
    // 20260907 ZJH 只有 Step&&armed 才可能超时：Live 模式不存在"等待帧"这回事，未 armed 也没有起算点，
    // 两种情况都直接判假，不进入时间比较
    if (m_mode != Mode::Step || !m_bArmed) return false;
    // 20260907 ZJH 还没到超时时长：仍在正常等待中，不动状态，返回假
    if (nNowMs - m_nArmMs < nTimeoutMs) return false;
    // 20260907 ZJH 命中超时：清 armed 后返回 true——调用方据此把画面回退到最近一帧并提示用户；清掉 armed
    // 后下一次再调 timedOut 会在函数开头的 !m_bArmed 分支就短路返回 false，保证「只返回一次真」
    m_bArmed = false;
    return true;
}

}
