#include "FramePoolPlan.h"
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260913 ZJH 桥已投递未消费的上限。这里刻意**写死 4 并注明出处**，而不是去 include
// `07适配层/SignalBridge.h`——本文件属 vision 层，不该反向依赖适配层（分层约束）。
// SignalBridge::kMaxInFlight 若改了，这里跟着改，两处都有注释互指
constexpr int kBridgeInFlight = 4;   // = quartz::ui::SignalBridge::kMaxInFlight

// 20261031 ZJH 往清单里加一项持帧方，同时累加合计与硬需求
void addHolder(FramePoolPlan* pPlan, const QString& strName, int nBlocks, bool bHard) {
    if (nBlocks <= 0) return;   // 0 块的项不进清单：报告里出现「XXX 0 块」只会干扰阅读
    pPlan->vecHolders.push_back(FrameHolder{strName, nBlocks, bHard});  // 20261031 ZJH 逐项登记，顺序即报告顺序
    pPlan->nRequired += nBlocks;  // 20261031 ZJH 合计含软预留
    if (bHard) pPlan->nRequiredHard += nBlocks;  // 20261031 ZJH 硬需求另记一份
}

}

// 20261031 ZJH 按输入列出这台相机每一个持帧方占几块，并与实配块数对账
FramePoolPlan planFramePool(const FramePoolInputs& in, int nProvisioned) {
    FramePoolPlan plan;  // 20261031 ZJH 要返回的帧持有者账
    plan.nProvisioned = nProvisioned;  // 20261031 ZJH 记下实际配了多少块
    const int nCap = in.nQueueCapacity > 0 ? in.nQueueCapacity : 1;  // 20261031 ZJH 队列容量至少按 1 算
    const int nN = in.nConsumers > 0 ? in.nConsumers : 0;            // 20261031 ZJH 消费工位数，非正按 0 算

    // ---- 每个消费工位各占一份 ----
    addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "工位帧队列"), nN * nCap, true);
    addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "工位正在跑的那一轮"), nN * 1, true);  // 20261031 ZJH 每个工位正在跑的一轮各持一帧

    if (in.bGuiHolders) {  // 20261031 ZJH 有界面时才算界面侧的持帧方
        // 20260913 ZJH 界面侧的四个持帧方（07适配层/README.md 的持帧账列全了来历）。
        // 按「都开着」的最坏情形算——不然一开界面就可能开始丢帧
        // 20261111 ZJH S5：节点设置窗口撤了（原来记在它名下的「最近一帧」那 1 块），但这 1 块没有空出来——判定步骤页还攥着一帧，见下面「判定页的图」
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示节流器每工位最新一条"), nN * 1, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "运行画面每工位缓存一条"), nN * 1, false);  // 20261031 ZJH 运行画面每工位缓存一帧
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "网格每工位一格"), nN * 1, false);      // 20261031 ZJH 网格每工位一格
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "桥已投递未消费"), kBridgeInFlight, false);  // 20261031 ZJH 信号桥已投递还没被界面取走的帧
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "编辑器预览条"), 1, false);                 // 20261031 ZJH 编辑器底部的预览条
        // 20261111 ZJH S5 评审 I1：判定步骤页的图。RunWindow::refreshJudgeView 把 m_mapLatest 里带相机帧的记录交给判定页，JudgeStepPage::showRecord 用
        // m_pLastFrame 与它的视图各攥住这一帧；调机态开过一次「④ 判定」、产线在跑，离开判定页后它不再刷新却一直攥着，运行画面缓存换下一条后这帧
        // 就成了独立占住的一块（P3d 11-04 起就有，之前没记账，是节点设置窗口那 1 块的余量在兜底）。与工位数无关（一次只有一页）
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "判定页的图"), 1, false);
    }

    if (in.bDisplayOutlet) {  // 20261031 ZJH 启用了显示出口
        // 20260913 ZJH HC2 显示出口：每工位一个待办槽，外加正在降采样的那一条。
        // 降采样**产出小图之后就放掉帧**，所以只有这两处会持住，不会更多
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示出口每工位待办槽"), nN * 1, true);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示出口正在降采样的那一条"), 1, true);  // 20261031 ZJH 正在降采样的那一帧
    }

    if (in.nPersistInFlight > 0) {  // 20261031 ZJH 启用了落盘出口
        // 20260913 ZJH HC3 落盘出口：队列里**每一条都持着 FramePtr**（写盘在另一条线程、
        // 另一个时刻，池块不能在这期间被回收），所以容量有多大就占多少块——
        // 这是本切片要堵的那个洞，29 MP + 容量 16 时是 440 MiB
        // 20260927 ZJH ① 结果落库：出口改成按相机限在途（令牌数含正在写的那一条），原来「队列 N + 正在写 1」两行合成一行 K
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "落盘出口在途（本相机上限）"), in.nPersistInFlight, true);
    }

    if (in.nCaptureHold > 0) {  // 20261031 ZJH 有多帧采集的工位
        // 20260929 ZJH M9 C6c：多帧采集收齐一组之前，前 N−1 帧一直压在工位手里（第 N 帧算在「正在跑的那一轮」里）——硬需求：不够就一组都收不齐
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "多帧采集收齐前在手"), in.nCaptureHold, true);
    }

    return plan;  // 20261031 ZJH 返回逐项清单与合计
}

// 20261031 ZJH 生成一行对账文本：逐项、合计、实配，不够时说明差多少
QString FramePoolPlan::report() const {
    QStringList lst;  // 20261031 ZJH 逐项「名字 块数」
    for (const FrameHolder& h : vecHolders) lst << QStringLiteral("%1 %2").arg(h.strName).arg(h.nBlocks);  // 20261031 ZJH 每一项拼成「名字 块数」
    QString strTail;  // 20261031 ZJH 末尾的不足说明，够用时为空
    if (!ok()) {      // 20261031 ZJH 硬需求都不够：注明差几块
        strTail = QCoreApplication::translate("FramePoolPlan", "，**硬需求就差 %1 块**").arg(nRequiredHard - nProvisioned);  // 20261031 ZJH 注明硬需求还差几块
    } else if (!okWithGuiReserve()) {  // 20261031 ZJH 硬需求够、界面预留不够
        // 20260913 ZJH 硬需求够、软预留不够：能跑，但界面一开可能开始丢帧。说清楚是哪一种
        strTail = QCoreApplication::translate("FramePoolPlan", "，界面预留差 %1 块（能跑，但开界面可能丢帧）").arg(nRequired - nProvisioned);
    }
    return QCoreApplication::translate("FramePoolPlan", "%1 = 需求 %2 块（其中硬需求 %3）/ 实配 %4 块%5")  // 20261031 ZJH 拼出整行：各项相加、合计、硬需求、实配与不足说明
        .arg(lst.join(QStringLiteral(" + ")))
        .arg(nRequired)
        .arg(nRequiredHard)
        .arg(nProvisioned)
        .arg(strTail);
}

}
