#pragma once
// ============================================================================
// 20261111 ZJH S2（节点设置窗口整窗退役，第二段）：模板页的「穴位」会话——把原来 NodeSetupWindow 里穴位页的宿主逻辑搬到主界面。
//
// 分层与原窗口一致：判据全在 CavityTeach（纯函数，有用例）；穴位部件 CavityPage 只摆与转发、不认识方案也不跑执行器；
// 本类做「派工 + 写回」：
//   · 要找全部件的三样写类作业（在参考图上示教 / 在眼前的调机图上示教 / 补新穴 / 按新模型重新归位）交给自己的本地执行器（LocalFlowRunner）跑，
//     回来取位置、换回参考系、写回方案；
//   · 所有写方案的动作（示教、补、归位、表格增删改、重新编号、清空、容差）走控制器的窄口 writeNodeParams：一次写几个键、记成一步撤销、发信号、重评当前图；
//   · 「核对」与大图上的穴位圈 / 号码 / 空穴 / 穴位外标记不在这里另跑一遍：写回 / 撤销 / 换图 / 换条目时模板页自己的评估本来就按真实参数在眼前这张图上重跑，
//     圈由评估画，结论由评估结果带出（EvalOutcome::mapCavity → cavityVerifyOf，文案仍出自 cavityVerifyText）；「核对」按钮 = 触发一次评估。
// 持有者是 TemplatePageController（建在它的构造里、随它销毁）；模板页把 CavityPage 的信号转进本类，本类的 changed 让页面重读。
// ============================================================================
#include "CavityPage.h"          // CavityView / CavityPt / CavityOrder / CavityCorner
#include "CavityTeach.h"         // 纯函数
#include "LocalFlowRunner.h"     // 本地执行器与它的结果

#include <QObject>
#include <QString>
#include <QVector>

#include <memory>

namespace quartz::ui {

class TemplatePageController;
struct TemplateEntry;

// 20261111 ZJH 模板页的穴位会话
class CavitySession : public QObject {
    Q_OBJECT
public:
    explicit CavitySession(TemplatePageController* pCtl);   // 20261111 ZJH 构造：pCtl 是持有者
    ~CavitySession() override;                              // 20261111 ZJH 析构：执行器随它收尾（等工作线程）

    // ---- 页面读 ----
    bool capable() const;                 // 20261111 ZJH 选中的条目是三个匹配之一（规格里有 cavities 键）——穴位区只给它们露
    bool hasCavities() const;             // 20261111 ZJH 选中条目的节点示教过穴位
    CavityView view() const;              // 20261111 ZJH 部件要显示的内容（穴位、容差、过期、有没有参考图、核对结论）
    QString message() const { return m_strMessage; }          // 20261111 ZJH 最近一次动作的结果文字
    bool messageIsError() const { return m_bMessageError; }   // 20261111 ZJH 那句是不是错误（用不合格色）
    // 20261111 ZJH 写类作业（示教 / 补 / 归位）在跑：部件的按钮与表格据此置灰、撤销 / 重做要等它（回来的结果按撤之前的参数算）。评估在途不算——写完重排评估即可
    bool busy() const { return m_eJob != Job::None; }
    bool writeJobBusy() const { return busy(); }   // 20261111 ZJH 同 busy()（控制器拦撤销读它）
    void setSuspended(bool bOn);          // 20261111 ZJH 生产精简态：会话不起任何试跑、也不写；在途的结果作废

    // ---- 页面写（模板页把 CavityPage 的信号转进来）----
    void setNumbering(CavityOrder eOrder, CavityCorner eCorner) { m_eOrder = eOrder; m_eCorner = eCorner; }   // 20261111 ZJH 示教回来按它编号（点按钮那一刻页上选的）
    void teach(bool bOnReference);        // 20261111 ZJH 示教：在参考图上 / 在眼前这张调机图上
    void merge();                         // 20261111 ZJH 补上这次找到的新件
    void relocate();                      // 20261111 ZJH 按新模型重新归位
    void verify();                        // 20261111 ZJH 核对：在眼前这张图上重评一次，结论由评估带出
    void edit(const QVector<CavityPt>& vec, const QString& strWhat);   // 20261111 ZJH 列表在页里改好了（删 / 加 / 编号 / 改坐标 / 清空）：写回
    void setTolerance(double dTol);       // 20261111 ZJH 容差改了

    // ---- 控制器通知 ----
    void onSelectionLoaded();             // 20261111 ZJH 控制器读完选中条目：换了节点就清旧的提示
    void onSolutionReset();               // 20261111 ZJH 换方案：在途结果作废、全清
    void onUndoRestored();                // 20261111 ZJH 撤销 / 重做把方案换回去了：在途结果作废、旧提示清掉（评估随控制器重跑，结论 / 圈跟上）

signals:
    void changed();                       // 20261111 ZJH 页面内容 / 提示 / 忙态变了（页面据此重读）
    void editRejected();                  // 20261111 ZJH 页里改的格子 / 容差没写进去（没权限、在忙、写失败）：页面把格子退回方案里的值
    void jobFinished();                   // 20261111 ZJH 一轮写类作业跑完（成败都发；用例等它）

private:
    // 20261111 ZJH 派出去的事（与原窗口 CavityJob 一一对应）
    enum class Job { None, TeachRef, TeachWork, Merge, Relocate };

    void runJob(Job eJob);                // 20261111 ZJH 派一轮写类作业
    void onRunFinished(const LocalRunResult& result);   // 20261111 ZJH 执行器回来
    void finishTeachLike(Job eJob, const LocalRunResult& result);   // 20261111 ZJH 示教 / 补 / 归位回来：取位置、换回参考系、按事写回
    // 20261111 ZJH 写 cavityWritePlan（一步撤销）。strWhat = 给提示行的话；成了交回真。失败路径都 say 一句
    bool writeCavities(const QVector<CavityPt>& vec, const QString& strWhat);
    void say(const QString& strText, bool bError);   // 20261111 ZJH 提示一句（部件上的结果行 + 控制器的提示行）
    QString verifyText() const;           // 20261111 ZJH 核对结论（由评估结果带出；没结果时说为什么）
    QString nodeKeyOf(const TemplateEntry& e) const;   // 20261111 ZJH 「工位/节点」：穴位是节点级的，同节点的不同模板共用一份提示
    LocalFlowRunner* runner();            // 20261111 ZJH 本地执行器（第一次用才建）

    TemplatePageController*           m_pCtl = nullptr;   // 20261111 ZJH 持有者（读方案、条目、钩子，写撤销登记）
    std::unique_ptr<LocalFlowRunner>  m_pRunner;          // 20261111 ZJH 本地执行器（惰性建；只给写类作业用）
    Job      m_eJob = Job::None;         // 20261111 ZJH 在跑的那一轮写类作业（None = 空闲）
    QString  m_strJobKey;                // 20261111 ZJH 派工时选中的节点键（回来对不上就丢）
    QString  m_strJobFp;                 // 20261111 ZJH 派工时的模型指纹（回来比：示教期间模型改过就不写）
    int      m_nGeneration = 0;          // 20261111 ZJH 方案代号（换方案 / 撤销 / 重做 / 进生产态加一，回来对不上就丢）
    int      m_nJobGeneration = 0;       // 20261111 ZJH 派工时的方案代号
    bool     m_bSuspended = false;       // 20261111 ZJH 生产精简态：不起试跑、不写
    QString  m_strKey;                   // 20261111 ZJH 上一次见到的节点键（换了才清旧的提示）
    QString  m_strMessage;               // 20261111 ZJH 最近一次动作的结果
    bool     m_bMessageError = false;    // 20261111 ZJH 那句是不是错误
    CavityOrder  m_eOrder  = CavityOrder::RowMajor;     // 20261111 ZJH 示教按它编号：先行后列
    CavityCorner m_eCorner = CavityCorner::TopLeft;     // 20261111 ZJH 起点角：左上
};

}   // namespace quartz::ui
