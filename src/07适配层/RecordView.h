#pragma once
#include "DisplayImage.h"   // 20260913 ZJH HC2-T2：pReduced 的完整类型
#include "DisplayPack.h"
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：vecExposed 的元素类型（轻头文件）
#include "Frame.h"
#include <QMetaType>
#include <QString>
#include <QVector>         // 20261015 ZJH Q13c-T2：vecExposed
#include <memory>

namespace quartz::ui {

// 20260903 ZJH 桥递给界面的一条记录（S1 设计 §5.3）：标量拷一份，帧与显示包只拷指针。bOk 是工位结果（判定口径），
// bEngineOk 是引擎「全部节点 Ok」（S0-b3 的口径），两者都给，界面按 §2 原则 3 只显示 bOk
struct RecordView {
    QString strStation;
    quint64 nRunSeq = 0;
    bool    bOk = false;
    bool    bEngineOk = false;
    bool    bAborted = false;
    bool    bHasFrame = false;
    qint64  nTotalUs = 0;
    // 20260907 ZJH T5 终审 m3（D10）：端到端时延 = nDoneTsUs - nFrameTsUs（取帧到出结果，spec §5 判定块字段定义
    // 原话），SignalBridge.cpp 里由 RunRecord 的两个时间戳相减填入；与上面 nTotalUs（节流器/引擎内部合帧耗时，
    // 底栏「节拍」用的就是它）是两个不同的量，不要混用——判定块显示的"耗时"该是这一个
    qint64  nLatencyUs = 0;
    quint64 nQueueDropped = 0;
    // 20260904 ZJH 帧持池；节流器每工位只留最新一条，旧的随之释放。
    // 终审 I4：**bHasFrame 为真也可能 pFrame 为空**——桥的在途事件超过 kMaxInFlight 时，这一条只带计数与显示包
    // 不带像素（主线程正堵着，画了也看不见），界面此时只更新计数不画图。见 07适配层/README.md 的持帧账
    abi::FramePtr                              pFrame;
    // 20260913 ZJH HC2-T2：显示专用的缩小图，由 DisplayWorker 在**工作线程**上产出（HC2 设计 §3）。
    // 与 pFrame 并存而不是取代它：适口预览用这一张（小、便宜、**不钉相机池块**），
    // 要放大到 1:1 查细节时界面再按需要取全分辨率。为空表示这一条没经过显示出口
    // （出口没开、上游没给帧、或降采样失败——三种情况界面都按"照旧用 pFrame"处理）。
    // 出口默认在产出它之后**清掉 pFrame**，那正是这条出口的收益所在：池块当场归还
    std::shared_ptr<const DisplayImage>        pReduced;
    std::shared_ptr<const vision::DisplayPack> pDisplay;
    // 20261015 ZJH Q13c-T2：开放结果这一轮的值（RunRecord::vecExposed 原样转来，隐式共享）——编辑器「配方参数和结果」页的最近值
    QVector<vision::ExposedValue>              vecExposed;
};

// 20260903 ZJH 节流器给界面的计数快照：nPass 判定口径，nNotOk = 有帧、未中止、判定不通过
struct StationCounters {
    quint64 nRuns = 0, nPass = 0, nNotOk = 0, nAborted = 0, nTimeouts = 0, nDropped = 0;
    qint64  nLastUs = 0;
};

}
Q_DECLARE_METATYPE(quartz::ui::RecordView)
Q_DECLARE_METATYPE(quartz::ui::StationCounters)
