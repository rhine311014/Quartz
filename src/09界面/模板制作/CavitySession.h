#pragma once
// ============================================================================
// 20261111 ZJH S2（节点设置窗口整窗退役，第二段）：模板页的「穴位」会话——把原来 NodeSetupWindow 里穴位页的宿主逻辑搬到主界面。
//
// 分层与原窗口一致：判据全在 CavityTeach（纯函数，有用例）；穴位部件 CavityPage 只摆与转发、不认识方案也不跑执行器；
// 本类做「派工 + 写回」：
//   · 要跑一轮的动作（在参考图上示教 / 在当前图上示教 / 补新穴 / 按新模型重新归位 / 核对）交给自己的本地执行器（LocalFlowRunner）在
//     工位的**调机图**（钉住的那一张，等价于原窗口的工作图）上跑，回来按事处理；
//   · 要写方案的（示教、补、归位、表格增删改、重新编号、清空、容差）一律走模板页控制器的撤销登记（undoBegin / undoCommit）：
//     cavityWritePlan 一次写几个键（cavities / cavityFp / numMatches）记成**一步**撤销；
//   · 写完自动核对一遍（等价于原窗口写回后的「自动运行到此」）：核对结论摆在部件上，穴位圈 / 号码 / 空穴标记画在模板页大图上。
// 持有者是 TemplatePageController（建在它的构造里、随它销毁）；模板页的 CavityPage 的信号转进本类，本类的 changed 让页面重读。
// ============================================================================
#include "CavityPage.h"          // CavityView / CavityPt / CavityOrder / CavityCorner
#include "CavityTeach.h"         // 纯函数
#include "LocalFlowRunner.h"     // 本地执行器与它的结果
#include "Overlay.h"             // abi::OverlayItem（画在大图上的叠加）

#include <QObject>
#include <QString>
#include <QVector>

#include <memory>

namespace quartz::ui {

class TemplatePageController;

// 20261111 ZJH 模板页的穴位会话
class CavitySession : public QObject {
    Q_OBJECT
public:
    explicit CavitySession(TemplatePageController* pCtl);   // 20261111 ZJH 构造：pCtl 是持有者（也是父对象）
    ~CavitySession() override;                              // 20261111 ZJH 析构：执行器随它收尾（等工作线程）

    // ---- 页面读 ----
    bool capable() const;                 // 20261111 ZJH 选中的条目是三个匹配之一（规格里有 cavities 键）——穴位区只给它们露
    CavityView view() const;              // 20261111 ZJH 部件要显示的内容（穴位、容差、过期、有没有参考图、核对结论）
    QString message() const { return m_strMessage; }          // 20261111 ZJH 最近一次动作的结果文字
    bool messageIsError() const { return m_bMessageError; }   // 20261111 ZJH 那句是不是错误（用不合格色）
    bool busy() const;                    // 20261111 ZJH 有一轮在跑或排着（部件的按钮据此置灰）
    bool writeJobBusy() const;            // 20261111 ZJH 会写方案的一轮（示教 / 补 / 归位）在跑：撤销 / 重做要等它（回来的结果按撤之前的参数算）
    // 20261111 ZJH 最近一轮核对在大图上画的叠加（穴位圈、号码、空穴 / 穴位外标记；只含选中条目的节点，没有 = 空）
    QVector<abi::OverlayItem> overlays() const;

    // ---- 页面写（模板页把 CavityPage 的信号转进来）----
    void setNumbering(CavityOrder order, CavityCorner corner) { m_order = order; m_corner = corner; }   // 20261111 ZJH 示教回来按它编号（点按钮那一刻页上选的）
    void teach(bool bOnReference);        // 20261111 ZJH 示教：在参考图上 / 在调机图上
    void merge();                         // 20261111 ZJH 补上这次找到的新件
    void relocate();                      // 20261111 ZJH 按新模型重新归位
    void verify();                        // 20261111 ZJH 核对
    void edit(const QVector<CavityPt>& vec, const QString& strWhat);   // 20261111 ZJH 列表在页里改好了（删 / 加 / 编号 / 改坐标 / 清空）：写回
    void setTolerance(double dTol);       // 20261111 ZJH 容差改了

    // ---- 控制器通知 ----
    void onSelectionLoaded();             // 20261111 ZJH 控制器读完选中条目：换了条目就清旧的核对与提示，有穴位就自动核对一遍
    void onSolutionReset();               // 20261111 ZJH 换方案：在途结果作废、全清
    void onUndoRestored();                // 20261111 ZJH 撤销 / 重做把方案换回去了：在途结果作废、旧核对清掉、重新核对

signals:
    void changed();                       // 20261111 ZJH 页面内容 / 提示 / 叠加 / 忙态变了（页面据此重读）
    void jobFinished();                   // 20261111 ZJH 一轮跑完（成败都发；用例等它）

private:
    // 20261111 ZJH 派出去的事（与原窗口 CavityJob 一一对应，另加核对）
    enum class Job { None, TeachRef, TeachWork, Merge, Relocate, Verify };

    void runJob(Job job, bool bAuto);     // 20261111 ZJH 派一轮；bAuto = 写完自动核对（不出声：没图 / 忙都不说）
    void onRunFinished(const LocalRunResult& result);   // 20261111 ZJH 执行器回来
    void finishTeachLike(Job job, const LocalRunResult& result);   // 20261111 ZJH 示教 / 补 / 归位回来：取位置、换回参考系、按事写回
    void finishVerify(const LocalRunResult& result);               // 20261111 ZJH 核对回来：结论与叠加
    // 20261111 ZJH 写 cavityWritePlan（一步撤销）。strWhat = 给提示行的话；成了交回真
    bool writeCavities(const QVector<CavityPt>& vec, const QString& strWhat);
    void say(const QString& strText, bool bError);   // 20261111 ZJH 提示一句（部件上的结果行 + 控制器的提示行）
    void scheduleVerify();                // 20261111 ZJH 下一拍自动核对（写完 / 撤销后 / 选中带穴位的条目）
    abi::FramePtr pinnedFrame() const;    // 20261111 ZJH 工位的调机图（钉住的那张）打成的帧（深拷贝）；没有为空
    LocalFlowRunner* runner();            // 20261111 ZJH 本地执行器（第一次用才建）

    TemplatePageController*           m_pCtl = nullptr;   // 20261111 ZJH 持有者（读方案、条目、钩子，写撤销登记）
    std::unique_ptr<LocalFlowRunner>  m_pRunner;          // 20261111 ZJH 本地执行器（惰性建）
    Job      m_job = Job::None;          // 20261111 ZJH 在跑的那一轮（None = 空闲）
    QString  m_strJobKey;                // 20261111 ZJH 派工时选中的条目键（回来对不上就丢）
    int      m_nGeneration = 0;          // 20261111 ZJH 方案代号（换方案 / 撤销 / 重做加一，回来对不上就丢）
    int      m_nJobGeneration = 0;       // 20261111 ZJH 派工时的方案代号
    bool     m_bVerifyQueued = false;    // 20261111 ZJH 下一拍要自动核对（排着，期间部件也灰着）
    QString  m_strKey;                   // 20261111 ZJH 上一次见到的选中条目键（换了才清旧的）
    QString  m_strMessage;               // 20261111 ZJH 最近一次动作的结果
    bool     m_bMessageError = false;    // 20261111 ZJH 那句是不是错误
    QString  m_strVerify;                // 20261111 ZJH 最近一轮核对的结论（没有 = 空）
    QString  m_strOverlayKey;            // 20261111 ZJH 叠加属于哪个条目
    QVector<abi::OverlayItem> m_vecOverlays;   // 20261111 ZJH 最近一轮核对的叠加（只含那个条目的节点）
    CavityOrder  m_order  = CavityOrder::RowMajor;     // 20261111 ZJH 示教按它编号：先行后列
    CavityCorner m_corner = CavityCorner::TopLeft;     // 20261111 ZJH 起点角：左上
};

}   // namespace quartz::ui
