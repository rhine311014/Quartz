#pragma once
// ============================================================================
// 20261014 ZJH Q12a 延迟探针（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §1，裁定 Q12a-R1、R2）：
// 一只单调时钟（foundation::nowUs）在「相机出帧 → 一拍返回」链路的每一跳打点，按相机名记，给基准把尾巴拆成段。
// 每个点记两样：时刻与当时的逻辑处理器号（看落在大核还是小核、有没有换核）。
// 生产代码里恒关：关着时每个打点只是一次跨 DLL 函数调用加一次 relaxed 原子读，不加锁、不分配。
// 进程唯一状态（开关、键表）：源码编进 quartz_abi.dll（同 Logger / Watchdog，见 FoundationExport.h），头文件留在本目录。
// 线程：键表每次 begin 新建一份、用原子指针发布，旧表留到进程结束不释放——打点线程与开关 / 换表并发也不会读到撕裂的表；
// 每个点是原子量，clear 与打点并发只会让那一笔被清掉，不会坏。
// ============================================================================
#include "FoundationExport.h"   // 20261014 ZJH 导出宏（实现在 quartz_abi.dll）
#include <QString>              // 20261014 ZJH 键 = 方案里的相机名
#include <QStringList>          // 20261014 ZJH 键表
#include <QtGlobal>             // 20261014 ZJH qint64

namespace quartz::foundation {

class LatencyProbe {
public:
    // 20261014 ZJH 打点的段，按链路先后排；每一段都保证不早于前一段（同一线程顺序执行，或前一段发生在交接之前）。
    // 「敲完门铃」「推完工位队列」这类点不设：兜底那一片的排空可能先取走帧、工位可能在推完之前就醒，它们与下一段没有先后保证
    enum class Stage : int {
        Arrived = 0,   // 20261014 ZJH 插件回调盖帧时刻那一刻（插件线程）
        Drained,       // 20261014 ZJH 采集线程从 SPSC 取出这一帧（交接 1 = Arrived → Drained）
        Built,         // 20261014 ZJH 建帧之后、推工位队列之前（采集线程）
        Popped,        // 20261014 ZJH 工位从队列取出（工位线程；交接 2 = Built → Popped）
        Claimed,       // 20261014 ZJH 认领之后（工位线程）
        FlowStart,     // 20261014 ZJH 跑流程之前
        FlowEnd,       // 20261014 ZJH 跑流程之后
        PreReply,      // 20261014 ZJH 回复之前（显示包、统计、一轮结束钩子之后）
        Replied,       // 20261014 ZJH 端口的回复回调里、落表叫醒端口之前（工位线程；交接 3 = 最晚的 Replied → PortAllIn）
        PortAllIn,     // 20261014 ZJH 端口看到全部回复（端口线程，不分相机）
        PortMapped,    // 20261014 ZJH 端口映射完结果、返回之前（端口线程，不分相机）
        Count          // 20261014 ZJH 段数（不是一段）
    };

    // 20261014 ZJH 一个点：时刻（foundation::nowUs，0 = 没打）与当时的逻辑处理器号（-1 = 没打）
    struct Point {
        qint64 nUs  = 0;    // 20261014 ZJH 单调时钟微秒
        int    nCpu = -1;   // 20261014 ZJH 逻辑处理器号（GetCurrentProcessorNumber）
    };

    static constexpr int kMaxKeys = 64;   // 20261014 ZJH 键表上限（相机 1–16，留余量；超出的键 begin 时丢掉）

    // 20261014 ZJH 开着没有（一次 relaxed 原子读）
    QUARTZ_FOUNDATION_API static bool on();
    // 20261014 ZJH 换一份新键表（去重、按给的顺序、截到上限）、全部点清零、打开
    QUARTZ_FOUNDATION_API static void begin(const QStringList& lstKeys);
    // 20261014 ZJH 关（键表留着：关之后照样读得出最后一拍）
    QUARTZ_FOUNDATION_API static void end();
    // 20261014 ZJH 当前键表的全部点清零（基准每拍之前调；不改键表、不改开关）
    QUARTZ_FOUNDATION_API static void clear();
    // 20261014 ZJH 打点：关着、键不在表里、段越界都什么也不做；同一个点后打的覆盖先打的（工位先取到陈帧再取到这一帧时，记后一次）
    QUARTZ_FOUNDATION_API static void mark(const QString& strKey, Stage eStage);
    // 20261014 ZJH 同 mark，但时刻用调用方给的（插件回调里帧时刻已经取过一次钟：Arrived 与帧的 nTsUs 是同一个数，基准的尾巴口径对得上）
    QUARTZ_FOUNDATION_API static void markAt(const QString& strKey, Stage eStage, qint64 nUs);
    // 20261014 ZJH 不分相机的点（端口两段）；关着或段越界什么也不做
    QUARTZ_FOUNDATION_API static void markShot(Stage eStage);
    // 20261014 ZJH 当前键表（begin 给的、去重并截到上限；从没 begin 过为空）
    QUARTZ_FOUNDATION_API static QStringList keys();
    // 20261014 ZJH 读一个点（nKey 是 keys() 里的下标；越界、段越界、从没 begin 过 = 空点）
    QUARTZ_FOUNDATION_API static Point point(int nKey, Stage eStage);
    // 20261014 ZJH 读一个不分相机的点（段越界、从没 begin 过 = 空点）
    QUARTZ_FOUNDATION_API static Point shotPoint(Stage eStage);
};

}   // namespace quartz::foundation
