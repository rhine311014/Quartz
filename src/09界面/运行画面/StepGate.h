#pragma once
// 20260907 ZJH U1-c Task 1（简报 §Step 3，设计 §3.2）：逐帧步进状态机——实时模式全放行；单帧模式默认拦截，
// 按一次「下一帧」放行恰好一条记录后立即回到拦截；1 s 无帧到达则超时一次，调用方据此回退到最近一帧并提示，
// 之后停在未 armed。只依赖 <QtGlobal>（qint64），不引入 QtWidgets/QtCore 容器或事件循环，运行画面顶栏
// （Task 2）与 RunWindow 接线（Task 3）按此签名消费
#include <QtGlobal>

namespace quartz::ui {

class StepGate {
public:
    // 20260914 ZJH 用户 09-14 反馈：原来的「实时/单帧」两段开关语义不清、且占两个按钮位。改成**三态轮换**
    // （顶栏一个按钮循环切），三者回答的是同一个问题的三种答案——"此刻画面上该显示什么"：
    //   Live    实时：每条**被检测过**的记录都刷新画面。生产时的常态
    //   Step    单帧：停在当前这一帧不动，按「下一帧」才前进一条。核对用
    //   Preview 预览：相机**脱离触发自由出图**，连续刷新，且**不做检测**。对焦/对位用
    // Live 与 Preview 的分别是现场最要紧的那一条：触发工位不触发时 Live 没有新画面（因为没有新记录），
    // 而 Preview 有——它看的是"相机此刻看到什么"，不是"上一次检测看到什么"。
    // **代价必须让用户知道**：Preview 期间相机被从检测链上抢走，产线不出结果（顶栏与底栏都要说这句话）
    enum class Mode { Live, Step, Preview };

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

    // 20260914 ZJH 轮换顺序：Live → Step → Preview → Live。摆成自由函数而不是成员，是为了让"按一下变成谁"
    // 这件事可以脱离状态单独测；顺序本身也是有讲究的——Live 与 Step 是生产中会来回切的一对（核对一帧再放回去），
    // 让它们相邻，Preview 排在最后，多按一下才到得了，免得生产中手一滑就把相机抢走停了产
    static Mode nextMode(Mode mode);

private:
    Mode m_mode = Mode::Live;   // 20260907 ZJH 当前模式，默认实时——进程/窗口刚起来时应全放行，不该一上来就拦
    bool m_bArmed = false;      // 20260907 ZJH 是否在等待放行下一条；Live 下恒为 false（setMode 与 arm 两处共同保证，不留漏洞）
    qint64 m_nArmMs = 0;        // 20260907 ZJH 最近一次 arm() 记下的时间戳（毫秒），timedOut 用它算已等待时长
};

}
