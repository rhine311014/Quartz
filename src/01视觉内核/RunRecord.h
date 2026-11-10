#pragma once
#include "BoundedQueue.h"
#include "DisplayPack.h"
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：开放结果的值（轻头文件）
#include "FlowEngine.h"
#include "Frame.h"
#include <QMap>      // 20261109 ZJH CPK 统计 P2：mapVals
#include <QString>
#include <QVector>   // 20261015 ZJH Q13c-T2：vecExposed
#include <functional>
#include <memory>

namespace quartz::vision {

// 20260903 ZJH 一次运行的冻结结果（spec §5.5）。v1 只有引擎报告与队列统计；检查项列表、叠加图元、缩略图随判定算子在 S1 加。
// bHasFrame=false 是软触发超时的记录（§16 第 1 条的落点在 StationRunner.h）
struct RunRecord {
    QString                  strStation;  // 20261031 ZJH 工位名
    quint64                  nRunSeq = 0;  // 20261031 ZJH 本工位第几轮运行
    quint64                  nFrameId = 0;  // 20261031 ZJH 这一轮用的帧号
    quint64                  nPartNo = 0;   // 20261031 ZJH 件号，0 表示未知
    qint64                   nFrameTsUs = 0;  // 20261031 ZJH 帧的时间戳（单调时钟或相机时间戳，微秒）
    qint64                   nDoneTsUs = 0;   // 20261031 ZJH 流程跑完的时刻（单调时钟，微秒）
    abi::TriggerSource       source = abi::TriggerSource::Continuous;  // 20261031 ZJH 这一帧由什么触发而来
    bool                     bHasFrame = false;                        // 20261031 ZJH 有没有帧，假表示软触发超时等没取到图
    RunReport                report;          // 20261031 ZJH 引擎的逐节点报告
    foundation::QueueStats   queueStats;      // 20261031 ZJH 发布时工位输入队列的统计
    // 20260903 ZJH S1（设计 §5.1）：记录持帧——帧持池，界面持到下一帧替换为止；谁囤记录谁占池块（Collector 存之前放掉）。
    // bOk 是工位结果（判定算子或各节点 AND），与 report.bOk（引擎「全部节点 Ok」）分开：NG 件 report.bOk 为真而 bOk 为假
    bool                              bOk = false;
    abi::FramePtr                     pFrame;      // 20261031 ZJH 这一轮的帧，持着它所在的池块
    std::shared_ptr<const DisplayPack> pDisplay;   // 超时记录为空
    // 20260927 ZJH ① 结果落库（设计修订 v2 R5）：发布那一刻的**墙钟**（UTC 毫秒），工位线程上盖一次。
    // nFrameTsUs / nDoneTsUs 是单调时钟（或相机厂商时间戳），不能拿来标日期；存图的文件名、目录日期与库行共用这一个值，
    // 三处才对得上号。**尾部追加**，既有字段顺序一个不动
    qint64                            nWallMs = 0;
    // 20261015 ZJH Q13c-T2：开放结果这一轮的值（设计 2026-10-15-quartz-q13c-interface-design R7：名字、类型、位号、值、标志），
    // 按工位的开放结果清单逐项；清单为空时为空，超时记录带整份清单、标志全 0（本轮没算）。**尾部追加**
    QVector<ExposedValue>             vecExposed;
    // 20261021 ZJH HC13-P3（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R3-2）：漏检记录——硬触发工位的帧在队列里被挤掉 / 过期丢掉，
    // 一帧一件 = 这一件没检。bHasFrame 假、bOk 假（按 NG 出）、件号是被丢那一帧的。消费方：报警台账报「漏检」（不进连续 NG / 良率滑窗）、落库一行写明原因。**尾部追加**
    bool                              bMissed = false;
    // 20261021 ZJH HC13-P3（评审 B-I4）：漏检的原因——1 = 帧在队列里被挤掉 / 过期（硬触发）；2 = 触发来时上一件还没检完、这一下被拒（IO 触发）。尾部追加
    int                               nMissedKind = 0;
    // 20261109 ZJH CPK 统计 P2：这一件随件落盘的数（键 → 值；NaN = 结果表里有这个键但不是数）——对位工位的对位结果键 + 被选进统计项的工具字段。
    // 结果表里没有的键（节点没跑、门没开）不写；超时 / 漏检记录为空。PersistService 写进 runs.vals，桥原样转给 RecordView。**尾部追加**
    QMap<QString, double>             mapVals;
};

// 20260903 ZJH 发布走 std::function（spec §5.5）：在工位线程上调用，接收方必须线程安全且不阻塞；适配层转成 Qt 信号
using RecordPublisher = std::function<void(const RunRecord&)>;

}
