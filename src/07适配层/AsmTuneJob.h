#pragma once
// ============================================================================
// 20261012 ZJH Q5 评审 A-4 / A-5：装配向导「一键调优」的一次执行（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §4，
// 评审修正后的做法见 docs/superpowers/specs/2026-10-12-quartz-q5-rulings.md）。
// 装配工位名下各位置 / 记录工位按各自最近一帧在本地执行器的工作线程上试跑一轮（一个接一个；图像源一律改相机来源——喂的就是那一帧，
// 文件 / 文件夹来源会换成盘上别的图），收齐各工位写出的图与各节点看到的输入基准后，回界面线程调 asmAutoTune 写方案，经 fnDone 交回汇总。
// 执行器是专用的（不用编辑器那个：它跑完会把结果灌进编辑器的画面与结果页）；通信不注入（试跑里的写 / 发一律不出去）。
// 线程：构造、start、fnDone 都在界面线程；试跑在执行器自己的工作线程（界面不卡）
// ============================================================================
#include "AsmAutoTune.h"       // assembly::AsmAutoTuneReport / AsmTuneRun
#include "LocalFlowRunner.h"   // 本地执行器、LocalRunResult

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：方案
class ToolRegistry;  // 20261031 ZJH 前置声明：算子注册表
}   // namespace quartz::vision

namespace quartz::ui {

// 20261031 ZJH 装配向导一键调优的一次执行：逐个工位本地试跑，收齐后回界面线程写方案
class AsmTuneJob : public QObject {
    Q_OBJECT
public:
    using FrameFn = std::function<abi::FramePtr(const QString& strStation)>;         // 这个工位最近一帧（空 = 没拍过）
    using DoneFn = std::function<void(const assembly::AsmAutoTuneReport& report)>;   // 跑完交回汇总（界面线程）
    // 20261031 ZJH 构造（界面线程）：sol 是要读写的方案，registry 是算子注册表，fnFrame 取某工位最近一帧
    AsmTuneJob(vision::Solution& sol, const vision::ToolRegistry& registry, FrameFn fnFrame, QObject* pParent = nullptr);
    bool busy() const { return !m_strAsm.isEmpty(); }   // 有一次在跑
    // 发起一次：已在跑 / 名下没有能调的工具 → 假并说原因。真 = 已排上（fnDone 一定在之后的事件循环里调，不会在本函数里同步调）
    bool start(const QString& strAsm, DoneFn fnDone, QString* pErr);
    // 20261025 ZJH P2-b5a：写方案那一下包成撤销栈里的一步（宿主给：写之前取改前、写完登记；空 = 不登记）
    void setUndoStepFns(std::function<QByteArray()> fnBegin, std::function<void(const QString&, const QByteArray&)> fnEnd) {
        m_fnUndoBegin = std::move(fnBegin);   // 20261025 ZJH 宿主的取改前
        m_fnUndoEnd = std::move(fnEnd);       // 20261025 ZJH 宿主的登记
    }

private:
    void runNext();                                   // 跑下一个工位（没图的当场记下跳过）；都跑完就收尾
    void onRunFinished(const quartz::ui::LocalRunResult& result);   // 执行器交回一个工位的结果
    void finish();                                    // 按收齐的结果调、写方案、交回汇总

    vision::Solution&           m_sol;            // 方案（读工位流程、写参数）
    const vision::ToolRegistry& m_registry;       // 注册表（规格缺省、写参校验）
    FrameFn                     m_fnFrame;        // 取最近一帧
    LocalFlowRunner*            m_pRunner = nullptr;   // 专用执行器（子对象；按拓扑缓存实例，连调几次不重复实例化）
    QString                     m_strAsm;         // 正在调的装配工位（空 = 闲）
    DoneFn                      m_fnDone;         // 这一次跑完交给谁
    std::function<QByteArray()> m_fnUndoBegin;    // 20261025 ZJH P2-b5a：撤销步的改前（空 = 不登记）
    std::function<void(const QString&, const QByteArray&)> m_fnUndoEnd;   // 20261025 ZJH P2-b5a：登记一步
    QStringList                 m_lstStations;    // 要试跑的工位（按出现顺序）
    int                         m_nNext = 0;      // 下一个要跑的下标
    QString                     m_strRunning;     // 正在执行器上跑的工位（空 = 没在等）
    QHash<QString, assembly::AsmTuneRun> m_mapRuns;   // 工位 → 试跑结果
    QVector<abi::FramePtr>      m_vecKeep;        // 结果里的图可能就是相机池块：连帧一起留到调完（LocalRunResult::images 的寿命契约）
};

}   // namespace quartz::ui
