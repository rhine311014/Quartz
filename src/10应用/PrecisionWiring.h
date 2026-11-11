#pragma once
// ============================================================================
// 20261012 ZJH Q6-T7 精度体检的组合根接线（设计 docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md §4）。
// 把体检页 / 体检作业的钩子接到：装配器（工位运行器、相机触发）、装配组合根（中枢、运行时、位置端口、运动、标定）、方案（工位清单、
// 适用性、残差键、资产目录）与标定文件上。
//
// 20261012 ZJH 两类钩子、两条线程：
//   · 读方案的（工位清单、资产目录、适用性、残差键、金样目录）只在界面线程调——方案归界面线程所有；
//   · 动设备的（取帧、诊断运行、拍 Mark、借 / 还中枢、读轴位、走平台、标定残差、板标定）在作业线程调，只读 prepare() 在界面线程
//     拍下的快照（工位运行器、触发相机、中枢、运行时、装配定义、标定路径）——运行器与中枢的查找本身不加锁、只许在控制线程做。
// 重建 / 停机：在装配器上挂拆工位钩子（键「0-precision」，按键排序排在装配组合根「assembly」之前）——先停体检、等作业线程收尾
//（走位步走回起点、还中枢），装配工位才拆；拆完快照作废，下一次 prepare() 重拍。
// ============================================================================
#include "PrecisionPageController.h"   // 20261012 ZJH ui::PrecisionPageHooks / PrecisionStationEntry

#include <QMutex>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 方案（前置声明，本头只存引用）
class CalibTable; struct CalibResidual;   // 20261111 ZJH 评审 I2：precisionResidualOf 的签名
}
namespace quartz::app {

class AssemblyAssembler;  // 20261031 ZJH 装配组合根（前置声明，本头只存指针）
class SolutionAssembler;  // 20261031 ZJH 装配器（前置声明，本头只存引用）

// 20261031 ZJH 精度体检的组合根接线：给页面钩子与作业钩子，拆工位前先停体检
// 20261111 ZJH 评审 I2：检测工位标定里「精度体检第 6 步要的残差」——有内参层取内参层的重投影残差（来源写 plate），否则取主层的（来源写模式名）。
// 页面适用性判断与作业线程取数共用这一个口径（两处原来各取各的，两层都有时页面说有、作业说没存）
const vision::CalibResidual& precisionResidualOf(const vision::CalibTable& tab, QString* pSource);

class PrecisionWiring {
public:
    // 20261012 ZJH 参数: sa - 装配器（活得比本对象久）；pAsm - 装配组合根（可空：没有装配工位的程序）；sol - 方案（界面线程读）；
    //       strRecipesRoot - 配方根（资产目录在它下面）；strReportsDir - 报告缺省目录
    PrecisionWiring(SolutionAssembler& sa, AssemblyAssembler* pAsm, const vision::Solution& sol, QString strRecipesRoot, QString strReportsDir);
    ~PrecisionWiring();   // 20261012 ZJH 摘拆工位钩子

    // 20261012 ZJH 拆工位前怎么停体检（组合根接到页面控制器的「中止并等收尾」）
    void setStopper(std::function<void()> fn) { m_fnStopAndWait = std::move(fn); }

    // 20261012 ZJH 页面钩子（操作人、审计由组合根给）
    ui::PrecisionPageHooks pageHooks(std::function<QString()> fnOperator, std::function<void(const QString&, const QString&, const QString&)> fnAudit);

    // 20261012 ZJH 界面线程：开跑前拍快照（页面控制器在每次开跑前经 fnBeforeRun 调）
    void prepare();

    // ---- 以下给钩子与用例用 ----
    QVector<ui::PrecisionStationEntry> stations() const;                                   // 20261012 ZJH 界面线程
    vision::precision::PrecisionContext contextOf(const ui::PrecisionTarget& t) const;     // 20261012 ZJH 界面线程
    QStringList residualKeysOf(const QString& strStation) const;                           // 20261012 ZJH 界面线程
    QString assetsDirOf(const QString& strStation) const;                                  // 20261012 ZJH 界面线程
    ui::PrecisionHooks jobHooks();                                                         // 20261012 ZJH 作业钩子（设备类在作业线程调）

private:
    struct Snapshot;                                       // 20261012 ZJH 快照（定义在 .cpp）
    struct RequestOut;                                     // 20261012 ZJH 一次请求的回传（定义在 .cpp）
    std::shared_ptr<const Snapshot> snapshot() const;      // 20261012 ZJH 取当前快照（作业线程）
    void beforeTeardown();                                 // 20261012 ZJH 拆工位钩子
    // 20261012 ZJH 对一个工位发一次请求（只取帧 / 诊断运行）并等回复（作业线程）
    bool request(const QString& strStation, bool bGrabOnly, const QStringList& lstNodes, RequestOut* pOut, QString* pErr);

    SolutionAssembler& m_sa;                               // 20261012 ZJH 装配器
    AssemblyAssembler* m_pAsm = nullptr;                   // 20261012 ZJH 装配组合根（可空）
    const vision::Solution& m_sol;                         // 20261012 ZJH 方案（界面线程读）
    QString m_strRecipesRoot;                              // 20261012 ZJH 配方根
    QString m_strReportsDir;                               // 20261012 ZJH 报告缺省目录
    std::function<void()> m_fnStopAndWait;                 // 20261012 ZJH 停体检并等收尾
    mutable QMutex m_mutexSnap;                            // 20261012 ZJH 护快照指针
    std::shared_ptr<const Snapshot> m_pSnap;               // 20261012 ZJH 快照（prepare 换、拆工位清）
    std::atomic_bool m_bClosing{false};                    // 20261012 ZJH 正在拆工位：作业线程上的等待每片都看，看到就收场
    std::atomic_bool m_bNeverStop{false};                  // 20261012 ZJH 回起点那一下用的停止旗：恒假（拆工位时也要走完回起点）
    std::atomic<quint64> m_nNextReqId{(quint64(1) << 48)};  // 20261012 ZJH 请求号（高位起，日志里一眼认出是体检发的）
};

}   // 20261012 ZJH namespace quartz::app
