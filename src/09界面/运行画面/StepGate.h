#pragma once
// 20260907 ZJH U1-c Task 1（简报 §Step 3，设计 §3.2）：逐帧步进状态机——实时模式全放行；单帧模式默认拦截，
// 按一次「下一帧」放行恰好一条记录后立即回到拦截；1 s 无帧到达则超时一次，调用方据此回退到最近一帧并提示，
// 之后停在未 armed。只依赖 <QtGlobal>（qint64），不引入 QtWidgets/QtCore 容器或事件循环，运行画面顶栏
// （Task 2）与 RunWindow 接线（Task 3）按此签名消费
#include <QtGlobal>

namespace quartz::ui {

class StepGate {
public:
    enum class Mode { Live, Step };   // 20260907 ZJH 实时/单帧两态，对应顶栏两段开关（设计 §3.2）

    // 20260907 ZJH 切模式：Step 一律置为「刚冻结」（armed=false）——刚切进单帧模式不该凭空放行一条，必须
    // 等用户主动按「下一帧」；Live 同样清 armed——若残留 true，下次再切回 Step 时会莫名其妙先放行一条，
    // 与「Step 进入即冻结」的语义矛盾，所以两个分支都清，不必按 mode 分叉处理
    void setMode(Mode mode);
    Mode mode() const;   // 20260907 ZJH 返回当前模式，供调用方决定是否显示「下一帧」按钮等 UI 状态

    // 20260907 ZJH 「下一帧」按钮点击时调用：armed 置 true 并记下此刻时间戳（毫秒，供 timedOut 计时）。
    // Live 下调用无效——按钮本就隐藏，正常操作路径不会在 Live 下调用到这里；程序化误调（例如残留的信号
    // 连接在切回实时后仍被触发）不该改变状态，直接忽略
    void arm(qint64 nNowMs);
    bool armed() const;   // 20260907 ZJH 是否已按下「下一帧」、正等待放行，供 UI 高亮按钮/画面冻结提示等状态

    // 20260907 ZJH 每有一条结果记录到达时调用一次，返回是否放行显示：Live 下无条件放行；Step 且已 armed
    // 则放行这一条并立即清 armed（恰好放行一条，不多不少）；Step 且未 armed 则拦截——这正是单帧模式默认
    // 停在当前帧、等用户点「下一帧」的核心行为
    bool admit();

    // 20260907 ZJH 超时检测，调用方每帧/每次心跳轮询：仅 Step&&armed 时才可能超时（Live 下不存在"等待"，
    // 未 armed 也没有起算点，两者恒假）；nNow-arm ≥ nTimeoutMs 才命中。命中后立即清 armed 并返回 true——
    // 调用方据此把画面回退到最近一帧并提示用户；timedOut 只返回一次真，命中后 armed 已清，下次再调会在
    // 第一个条件（!m_bArmed）就短路为 false，不会重复触发回退
    bool timedOut(qint64 nNowMs, int nTimeoutMs = 1000);

private:
    Mode m_mode = Mode::Live;   // 20260907 ZJH 当前模式，默认实时——进程/窗口刚起来时应全放行，不该一上来就拦
    bool m_bArmed = false;      // 20260907 ZJH 是否在等待放行下一条；Live 下恒为 false（setMode 与 arm 两处共同保证，不留漏洞）
    qint64 m_nArmMs = 0;        // 20260907 ZJH 最近一次 arm() 记下的时间戳（毫秒），timedOut 用它算已等待时长
};

}
