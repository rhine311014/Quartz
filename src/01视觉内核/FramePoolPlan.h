#pragma once
// 20260913 ZJH HC4-T1：帧持有者账（HC4 设计 §2）。
//
// 把「一台相机要配多少块池」从一个越改越长的表达式，变成一张**逐项列名、可打印、可断言**的清单。
//
// 为什么非改不可：HC1-T4 修完公式之后，HC2 的显示出口与 HC3 的落盘出口**各自又带进来新的持帧方**，
// 而那个表达式一个字都没动。最要紧的一项是 `ImageWriter` 的队列——里面每条都持着 `FramePtr`，
// 缺省容量 16，29 MP 下就是 440 MiB，**恰好等于一台 29 MP 相机整个池的大小**。
// M3-T1 把存图节点接上去，出口就能把池吃干净，相机借不到块直接丢帧。
//
// 更要紧的是这个洞**会反复出现**：每加一条出口、每加一个界面持帧方，就有人要记得去改那个表达式，
// 而忘了改不会报错，只会在某天现场丢帧。做成清单之后，「忘记登记」这件事本身才能被用例照出来。
//
// **加持帧方的规矩**（写在这里，因为这是唯一一处该看的地方）：新增任何一个会长期持住 `FramePtr`
// 的地方，必须同时 ① 在 `planFramePool` 里加一行、② 在 `TestFramePoolPlan` 里加一条判据。
// 完备性用例只能保证「合计 = 各项之和」，保证不了「项齐全」——那一半靠这条规矩。
#include <QString>
#include <QVector>

namespace quartz::vision {

// 20260913 ZJH 谁、占几块。名字是给现场看的，报告里会原样打印——"未命名的 3 块"毫无用处
struct FrameHolder {
    QString strName;  // 20261031 ZJH 持帧方名字，报告里原样打印
    int     nBlocks = 0;  // 20261031 ZJH 这一方占几块池
    // 20260913 ZJH 硬需求 vs 软预留，这个区分是本结构最要紧的一点：
    //   **硬需求**（工位队列、正在跑的那一轮、已启用的出口队列）——不够就一定会饿死采集侧，装配期必须拒绝；
    //   **软预留**（界面的那几个持帧方）——它们只在界面真的开着时才存在，无头跑一个都没有。
    // HC1 定的口径是「按三方都开着的最坏情形预留」，那是**预留**不是需求：
    // 用户显式把 poolBlocks 配小（现场刻意压内存）是他有权做的决定，不该被装配期一票否决，
    // 但要警告他「界面一开可能开始丢帧」
    bool    bHard = true;
};

// 20261031 ZJH 算池块账的输入：队列容量、消费工位数与各出口是否启用
struct FramePoolInputs {
    int  nQueueCapacity   = 4;      // 每工位帧队列容量
    int  nConsumers       = 1;      // 真正消费这台相机的工位数（文件/文件夹来源的工位不算）
    // 20260913 ZJH 界面在跑。无头进程里根本没有节流器/运行画面/网格/编辑器预览条/判定页，（20261111 ZJH S5：原来写的「设置窗口」已撤、换成判定页）
    // 把它们算进去等于白占内存——HC1 的四档压测就是这个场景，池峰值只有 1 块
    bool bGuiHolders      = true;
    bool bDisplayOutlet   = false;  // HC2 显示出口是否启用
    // 20260913 ZJH HC3 落盘出口队列容量，0 = 未启用
    // 20260927 ZJH ① 结果落库（设计修订 v2 R6/R8）：改成**本相机在途上限 K**——出口按相机限在途（排队的 + 正在写的，
    // 令牌在池块归还之后才放），所以这台相机被出口扣住的块数恰好是 K，不再是「队列 + 正在写 1」。0 = 未启用
    int  nPersistInFlight = 0;
    // 20260929 ZJH M9 C6c：多帧采集的工位收齐一组之前手里压着前 N−1 帧（第 N 帧算在「正在跑的那一轮」里）；装配层按相机把各采集工位的 N−1 加起来
    int  nCaptureHold     = 0;
};

// 20261031 ZJH 算出来的帧持有者账：逐项、合计与实配
struct FramePoolPlan {
    QVector<FrameHolder> vecHolders;    // 逐项，顺序即报告顺序
    int  nRequired     = 0;             // 各项之和（含软预留）
    int  nRequiredHard = 0;             // 只含硬需求——不够就一定饿死采集侧
    int  nProvisioned  = 0;             // 实际配了多少块
    // 20260913 ZJH 装配期拒绝的判据只有这一条：硬需求都分不出来
    bool ok() const { return nProvisioned >= nRequiredHard; }
    // 20260913 ZJH 软预留也够 = 界面随便开都不会丢帧。不满足只警告，不拒绝
    bool okWithGuiReserve() const { return nProvisioned >= nRequired; }
    // 20260913 ZJH 一行文本，逐项 + 合计 + 实配。现场对不上账时直接看它，不必去翻公式反推
    QString report() const;
};

// 20260913 ZJH 纯函数，不碰任何全局状态——因此能脱开装配器单测
FramePoolPlan planFramePool(const FramePoolInputs& in, int nProvisioned);

}
