#pragma once
// 20261021 ZJH HC13-P2（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R2-4 / R2-5）：界面线程上的「慢等待」不冻界面。
// 停线 / 重装要等工位线程收尾（最长 3 s / 个）、等相机监视器收尾（重连中最长 10 s）、等 GigE 相机打开（0.5–2 s / 台）——原来都在界面线程上死等，
// 窗口变「未响应」、PLC 发来的命令排着队、顶栏的「停止中」芯片也画不出来。
// 做法：把那段纯等待放到一条临时线程上跑，界面线程进一个**排除用户输入**的局部事件循环等它跑完——窗口照常重画、定时器照常走、
// 排队进来的生命周期命令照旧按「忙」拒（LineRuntime 的 BusyScope），真实的点击与按键推迟到等完再处理（留在系统消息队列里），
// 自动化脚本的合成输入吞掉、关窗推迟到等完再补。
//
// 只在组合根打开（界面模式 app.exec 之前开、exec 返回之后关）、在主线程、且不在另一个等待里时才这么做；否则就地同步调用——
// 无头、用例、工作线程上的行为与原来逐字相同。fn 抛出的异常在调用线程上原样重抛。
// 进程唯一状态（开关、深度）都在主线程上读写（开关是原子）；本类只被 exe 里的代码调用，留在静态库里没有两份状态对不上的问题
#include <functional>

namespace quartz::foundation {

class ResponsiveWait {
public:
    // 20261021 ZJH 开 / 关（组合根）。缺省关
    static void setEnabled(bool bOn);
    static bool enabled();
    // 20261021 ZJH 此刻主线程正在一个局部等待里（关窗、统计等据此避让）
    static bool active();
    // 20261021 ZJH 跑一段会阻塞的纯等待。条件满足时放临时线程、主线程局部循环里等；否则就地调。
    // fn 里**不许**碰只能在主线程用的对象（Qt 界面对象、有定时器的 QObject），也不许改别人会在局部循环里读的容器结构
    static void run(const std::function<void()>& fn);
};

}
