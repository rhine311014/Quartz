#pragma once
#include "DisplayImage.h"   // 20260913 ZJH HC2-T2：pReduced 的完整类型
#include "DisplayPack.h"
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：vecExposed 的元素类型（轻头文件）
#include "Frame.h"
#include <QMap>            // 20261109 ZJH CPK 统计 P2：mapVals
#include <QMetaType>
#include <QString>
#include <QVector>         // 20261015 ZJH Q13c-T2：vecExposed
#include <memory>

namespace quartz::ui {

// 20260903 ZJH 桥递给界面的一条记录（S1 设计 §5.3）：标量拷一份，帧与显示包只拷指针。bOk 是工位结果（判定口径），
// bEngineOk 是引擎「全部节点 Ok」（S0-b3 的口径），两者都给，界面按 §2 原则 3 只显示 bOk
struct RecordView {
    QString strStation;  // 20261031 ZJH 工位名
    quint64 nRunSeq = 0;  // 20261031 ZJH 本工位这一轮的运行序号
    bool    bOk = false;  // 20261031 ZJH 工位结果（判定口径），界面显示用它
    bool    bEngineOk = false;  // 20261031 ZJH 引擎全部节点 Ok
    bool    bAborted = false;   // 20261031 ZJH 这一轮被停止标志打断
    bool    bHasFrame = false;  // 20261031 ZJH 这一轮本来有帧，软触发超时为假
    qint64  nTotalUs = 0;       // 20261031 ZJH 引擎跑这一轮的总耗时（微秒）
    // 20260907 ZJH T5 终审 m3（D10）：端到端时延 = nDoneTsUs - nFrameTsUs（取帧到出结果，spec §5 判定块字段定义
    // 原话），SignalBridge.cpp 里由 RunRecord 的两个时间戳相减填入；与上面 nTotalUs（节流器/引擎内部合帧耗时，
    // 底栏「节拍」用的就是它）是两个不同的量，不要混用——判定块显示的"耗时"该是这一个
    qint64  nLatencyUs = 0;
    quint64 nQueueDropped = 0;  // 20261031 ZJH 工位帧队列累计丢掉的帧数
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
    std::shared_ptr<const vision::DisplayPack> pDisplay;  // 20261031 ZJH 显示包，超时记录为空
    // 20261015 ZJH Q13c-T2：开放结果这一轮的值（RunRecord::vecExposed 原样转来，隐式共享）——编辑器「配方参数和结果」页的最近值
    QVector<vision::ExposedValue>              vecExposed;
    // 20261021 ZJH HC13-P3：漏检记录（RunRecord::bMissed 原样转来）——硬触发工位丢帧，这一件没检、按 NG。尾部追加
    bool                                       bMissed = false;
    int                                        nMissedKind = 0;   // 20261021 ZJH HC13-P3：漏检原因（RunRecord::nMissedKind 原样：1 队列丢、2 触发被拒）
    quint64                                    nPartNo = 0;       // 20261021 ZJH HC13-P3（评审 B-I3）：件号（RunRecord::nPartNo）——无帧记录（漏检 / 超时）没有 pFrame，判定块原来只能写「—」
    // 20261026 ZJH P2-e2（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）：多相机检测工位同组其它几台的显示图——显示出口缩主帧时逐台各缩一张、
    // 源帧按同一规矩放掉（不钉相机池块）；没经过出口时为空，界面从 pFrame->vecPeers 取。生产网格的副格画它们。尾部追加
    struct PeerImage {
        QString                             strCamera;   // 20261026 ZJH 哪台相机
        abi::FramePtr                       pFrame;      // 20261026 ZJH 源帧（出口放掉了就是空；缩失败时带着）
        std::shared_ptr<const DisplayImage> pReduced;    // 20261026 ZJH 缩图（缩失败为空）
    };
    QVector<PeerImage>                         vecPeers;  // 20261031 ZJH 同组其它相机的显示图
    // 20261109 ZJH CPK 统计 P2：发布那一刻的墙钟（RunRecord::nWallMs 原样；库里 ts_ms 就是它）——页签按「时刻 + 运行序号」认件，回填与来件交界去重。尾部追加
    qint64                                     nWallMs = 0;
    // 20261109 ZJH CPK 统计 P2：这一件随件落盘的数（RunRecord::mapVals 原样，隐式共享）——页签的工具字段 / 对位结果统计项按键取值。尾部追加
    QMap<QString, double>                      mapVals;
    // 20261111 ZJH 多图像源（文件 / 文件夹）工位：主帧是哪一路的（桥在放掉源帧、在途上限丢像素之前从 pFrame->strCamera 抄下，路的帧标签 routeFrameTag；
    // 空 = 普通记录，界面当第一路）。显示出口放掉源帧后界面靠它认主图是哪一路。尾部追加
    QString                                    strFrameCamera;
};

// 20260903 ZJH 节流器给界面的计数快照：nPass 判定口径，nNotOk = 有帧、未中止、判定不通过
// 20261021 ZJH HC13-P3：漏检记录（没有帧）也算进 nNotOk——PLC 那头按 NG 剔掉了它，底栏的 NG 数要与剔掉的件数对得上；另单独计 nMissed
struct StationCounters {
    quint64 nRuns = 0, nPass = 0, nNotOk = 0, nAborted = 0, nTimeouts = 0, nDropped = 0;  // 20261031 ZJH 累计轮数、合格、不合格、中止、超时、队列丢帧
    qint64  nLastUs = 0;   // 20261031 ZJH 最近一轮的引擎耗时（微秒）
    quint64 nMissed = 0;   // 20261021 ZJH HC13-P3：漏检件数（尾部追加）
};

}
Q_DECLARE_METATYPE(quartz::ui::RecordView)  // 20261031 ZJH 让 RecordView 能装进排队信号
Q_DECLARE_METATYPE(quartz::ui::StationCounters)
