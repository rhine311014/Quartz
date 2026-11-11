#include "SignalBridge.h"
#include <QMetaObject>

namespace quartz::ui {

// 20261031 ZJH 返回给工位线程的发布回调：每跑完一轮调一次，把记录打成视图后投递到主线程
vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {  // 20261031 ZJH 回调裸捕获 this，桥要比所有工位线程活得久
        // 20260903 ZJH 标量拷出来、帧与显示包只加引用；回调返回后 rec 就没了，但 shared_ptr 把帧与显示包留住了
        RecordView v;
        v.strStation = rec.strStation;             // 20261031 ZJH 工位名
        v.nRunSeq = rec.nRunSeq;                   // 20261031 ZJH 本工位这一轮的运行序号
        v.bOk = rec.bOk;  // 20261031 ZJH 工位结果是否合格（判定算子或各节点合起来）
        v.bEngineOk = rec.report.bOk;              // 20261031 ZJH 引擎是否全部节点跑通，NG 件这里也可能为真
        v.bAborted = rec.report.bAborted;          // 20261031 ZJH 这一轮是否被停止标志打断
        v.bHasFrame = rec.bHasFrame;               // 20261031 ZJH 这一轮有没有帧，软触发超时的记录为假
        v.nTotalUs = rec.report.nTotalUs;          // 20261031 ZJH 引擎跑这一轮的总耗时（微秒）
        // 20260907 ZJH T5 终审 m3（D10）：判定块耗时改用端到端时延（spec §5 定义 = nDoneTsUs - nFrameTsUs），
        // 与上面 nTotalUs 拆成两个数，不再共用一个。超时记录（bHasFrame=false）没有帧，StationRunner::
        // publishTimeout() 里 nFrameTsUs 保持默认值 0（该函数注释："这一轮根本没有帧，没有采集时刻可写"）——
        // 若不加判断，nDoneTsUs-0 会算出一个"当前时间戳"量级的巨大无意义数字（约 10^15 us，显示成"耗时
        // 一万亿多毫秒"），比原先 nTotalUs 默认值 0 的占位更误导人。超时这一条没有端到端时延可言，与 nTotalUs
        // 的既有占位约定看齐，同样落到 0——这是本次改动对简报字面公式的唯一一处防御性收紧，理由见报告
        // 20260907 ZJH 终审修复波轮 2（D10 阻塞项，唯一必修）：上面那版只堵了"超时无帧"这一个洞，插件相机
        // 正常出帧时同样会踩坑——nDoneTsUs 是 foundation::nowUs()（steady_clock 单调时钟），但 nFrameTsUs 在
        // 插件相机链路上是厂商时间戳（HikCamera.cpp → PluginCamera::onFrame → buildFrame（FrameBuilder.cpp）→
        // StationRunner::runOne 一路原样传下来的 pFrame->nTsUs），PluginCamera::onFrame 末尾那段注释已经就这同一个字段
        // 裁定过"两者不是同一个时钟纪元，差值可正可负"——那次是为了 S2-b 掉线判据改存 nowUs 到另一个字段，
        // 但帧本身携带的 nFrameTsUs 依旧是厂商纪元，不受那次修复影响，判定块这里读的正是这个未被修正的字段。
        // 差值算出来一旦纪元不一致，可能是负数（厂商纪元领先/落后 nowUs）也可能是正到离谱的巨大数（两个纪元
        // 的零点相差很远），两种情况都不是真实时延，不能直接显示给操作员。改成算出差值后加双重闸门：
        // 负数、或 >= 60 秒（真实产线端到端时延不可能到这个量级，60s 只是一个远超正常值又便于记忆的上限，
        // 不是精确推导出的边界）都判定"纪元不可比"，同上面 D10 的超时分支一样落到既有的 0 占位，不新增哨兵
        // 语义。彻底解法是 FrameBuilder 另存一份与 nDoneTsUs 同源的 foundation::nowUs() 采集时刻，写入
        // abi::Frame/RunRecord 需要改结构体，超出本轮"仅收口"范围，留 U1-b/S2 一并做
        // 20260929 ZJH M9 C2：上面说的「彻底解法」已做——插件相机帧的 nTsUs 改成主机单调时钟（PluginCamera::onFrame），与 nDoneTsUs 同源；
        // 60 s 闸门保留作防御（外部注入的帧、宿主接口的帧仍可能带别的钟），不再是常态分支
        const qint64 nDelta = rec.nDoneTsUs - rec.nFrameTsUs;
        v.nLatencyUs = (rec.bHasFrame && nDelta >= 0 && nDelta < 60'000'000) ? nDelta : 0;   // 60 s 以外视为纪元不一致
        v.nQueueDropped = rec.queueStats.nDropped;  // 20261031 ZJH 工位帧队列累计丢掉的帧数
        v.pDisplay = rec.pDisplay;       // 20261031 ZJH 显示包只加引用，不拷贝
        v.vecExposed = rec.vecExposed;   // 20261015 ZJH Q13c-T2：开放结果的值（隐式共享，拷贝便宜）
        v.bMissed = rec.bMissed;         // 20261021 ZJH HC13-P3：漏检记录
        v.nMissedKind = rec.nMissedKind;  // 20261021 ZJH 漏检原因
        v.nPartNo = rec.nPartNo;         // 20261021 ZJH 件号（无帧记录也有）
        v.nWallMs = rec.nWallMs;         // 20261109 ZJH CPK 统计 P2：墙钟（库里 ts_ms 同一个数：页签认件去重）
        v.mapVals = rec.mapVals;         // 20261109 ZJH CPK 统计 P2：随件落盘的数（隐式共享，拷贝便宜）
        // 20261111 ZJH 多图像源（文件 / 文件夹）工位：主帧是哪一路的（pFrame->strCamera 的路标签）趁帧还在先抄下来——下面在途上限会丢掉像素、显示出口也会放掉源帧，
        // 界面之后就只能靠它认主图是哪一路；没有帧的记录（超时 / 漏检）为空
        v.strFrameCamera = rec.pFrame ? rec.pFrame->strCamera : QString();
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
