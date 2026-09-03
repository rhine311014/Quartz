#include "SignalBridge.h"
#include <QMetaObject>

namespace quartz::ui {

vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {
        // 20260903 ZJH 标量拷出来、帧与显示包只加引用；回调返回后 rec 就没了，但 shared_ptr 把帧与显示包留住了
        RecordView v;
        v.strStation = rec.strStation;
        v.nRunSeq = rec.nRunSeq;
        v.bOk = rec.bOk;
        v.bEngineOk = rec.report.bOk;
        v.bAborted = rec.report.bAborted;
        v.bHasFrame = rec.bHasFrame;
        v.nTotalUs = rec.report.nTotalUs;
        v.nQueueDropped = rec.queueStats.nDropped;
        v.pDisplay = rec.pDisplay;
        // 20260904 ZJH 终审 I4：在途上限。先占位再决定带不带帧——fetch_add 的返回值是**占位前**的值，
        // 所以「占位后的在途数」= 它 + 1；超过 kMaxInFlight 就不把 pFrame 挂上去，这一条只带计数与显示包。
        // bHasFrame 照留 true：它说的是「这一轮本来有帧」（节流器据此区分超时记录），不是「这条视图带着像素」。
        // 界面侧的契约因此是「bHasFrame 为真也可能 pFrame 为空，此时无像素可画，只更新计数」，见 07适配层/README.md
        if (m_nInFlight.fetch_add(1) + 1 <= SignalBridge::kMaxInFlight) v.pFrame = rec.pFrame;
        // 20260904 ZJH 减 1 放在 lambda 体的最前面：先松掉占位再发信号，槽里再喂记录进来时看到的才是真实在途数；
        // 事件被投递就一定会跑（除非桥先析构，而桥按类注释必须活得比所有发布方久），所以计数不会泄漏
        QMetaObject::invokeMethod(this, [this, v = std::move(v)] { m_nInFlight.fetch_sub(1); emit recordReady(v); }, Qt::QueuedConnection);
    };
}

}
