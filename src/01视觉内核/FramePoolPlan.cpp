#include "FramePoolPlan.h"
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260913 ZJH 桥已投递未消费的上限。这里刻意**写死 4 并注明出处**，而不是去 include
// `07适配层/SignalBridge.h`——本文件属 vision 层，不该反向依赖适配层（分层约束）。
// SignalBridge::kMaxInFlight 若改了，这里跟着改，两处都有注释互指
constexpr int kBridgeInFlight = 4;   // = quartz::ui::SignalBridge::kMaxInFlight

void addHolder(FramePoolPlan* pPlan, const QString& strName, int nBlocks, bool bHard) {
    if (nBlocks <= 0) return;   // 0 块的项不进清单：报告里出现「XXX 0 块」只会干扰阅读
    pPlan->vecHolders.push_back(FrameHolder{strName, nBlocks, bHard});
    pPlan->nRequired += nBlocks;
    if (bHard) pPlan->nRequiredHard += nBlocks;
}

}

FramePoolPlan planFramePool(const FramePoolInputs& in, int nProvisioned) {
    FramePoolPlan plan;
    plan.nProvisioned = nProvisioned;
    const int nCap = in.nQueueCapacity > 0 ? in.nQueueCapacity : 1;
    const int nN = in.nConsumers > 0 ? in.nConsumers : 0;

    // ---- 每个消费工位各占一份 ----
    addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "工位帧队列"), nN * nCap, true);
    addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "工位正在跑的那一轮"), nN * 1, true);

    if (in.bGuiHolders) {
        // 20260913 ZJH 界面侧的四个持帧方（07适配层/README.md 的持帧账列全了来历）。
        // 按「三方都开着」的最坏情形算——不然一开设置窗口就可能开始丢帧
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示节流器每工位最新一条"), nN * 1, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "运行画面每工位缓存一条"), nN * 1, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "网格每工位一格"), nN * 1, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "桥已投递未消费"), kBridgeInFlight, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "编辑器预览条"), 1, false);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "节点设置窗口最近一帧"), 1, false);
    }

    if (in.bDisplayOutlet) {
        // 20260913 ZJH HC2 显示出口：每工位一个待办槽，外加正在降采样的那一条。
        // 降采样**产出小图之后就放掉帧**，所以只有这两处会持住，不会更多
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示出口每工位待办槽"), nN * 1, true);
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "显示出口正在降采样的那一条"), 1, true);
    }

    if (in.nPersistInFlight > 0) {
        // 20260913 ZJH HC3 落盘出口：队列里**每一条都持着 FramePtr**（写盘在另一条线程、
        // 另一个时刻，池块不能在这期间被回收），所以容量有多大就占多少块——
        // 这是本切片要堵的那个洞，29 MP + 容量 16 时是 440 MiB
        // 20260927 ZJH ① 结果落库：出口改成按相机限在途（令牌数含正在写的那一条），原来「队列 N + 正在写 1」两行合成一行 K
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "落盘出口在途（本相机上限）"), in.nPersistInFlight, true);
    }

    if (in.nCaptureHold > 0) {
        // 20260929 ZJH M9 C6c：多帧采集收齐一组之前，前 N−1 帧一直压在工位手里（第 N 帧算在「正在跑的那一轮」里）——硬需求：不够就一组都收不齐
        addHolder(&plan, QCoreApplication::translate("FramePoolPlan", "多帧采集收齐前在手"), in.nCaptureHold, true);
    }

    return plan;
}

QString FramePoolPlan::report() const {
    QStringList lst;
    for (const FrameHolder& h : vecHolders) lst << QStringLiteral("%1 %2").arg(h.strName).arg(h.nBlocks);
    QString strTail;
    if (!ok()) {
        strTail = QCoreApplication::translate("FramePoolPlan", "，**硬需求就差 %1 块**").arg(nRequiredHard - nProvisioned);
    } else if (!okWithGuiReserve()) {
        // 20260913 ZJH 硬需求够、软预留不够：能跑，但界面一开可能开始丢帧。说清楚是哪一种
        strTail = QCoreApplication::translate("FramePoolPlan", "，界面预留差 %1 块（能跑，但开界面可能丢帧）").arg(nRequired - nProvisioned);
    }
    return QCoreApplication::translate("FramePoolPlan", "%1 = 需求 %2 块（其中硬需求 %3）/ 实配 %4 块%5")
        .arg(lst.join(QStringLiteral(" + ")))
        .arg(nRequired)
        .arg(nRequiredHard)
        .arg(nProvisioned)
        .arg(strTail);
}

}
