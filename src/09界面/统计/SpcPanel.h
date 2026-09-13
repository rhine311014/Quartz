#pragma once
// 20260913 ZJH H2 P2：运行画面右栏「SPC」页签（设计 §8）。
// 一次只画一个检查项——右栏窄，而且 CV-X 的趋势监视也是"一次盯一个值"，那是操作员真正的用法。
// **拉不推**：每 100 ms 从 store 取一次当前选中项的数据重画，而不是每来一件就重绘。
// 30 件/秒时推模式纯属浪费（人眼看不到 30 Hz 的折线变化）。
// 20260913 ZJH 修复项 3：m_keyViolationScan/m_limitsViolationScan 两个成员要存 SpcKey/SpcLimits
// 的**值**（不是指针），需要完整类型，故这里从只前置声明 SpcStore 改成直接包含其头文件
// （SpcStore.h 本身已包含 SpcMath.h，SpcKey/SpcLimits 都在这条链路上拿到）
#include "SpcStore.h"
#include <QPointer>    // 20260913 ZJH 修复项 2：m_pStore 改用 QPointer，见成员声明处注释
#include <QSet>
#include <QString>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace quartz::ui {

class SpcChart;

class SpcPanel : public QWidget {
    Q_OBJECT
public:
    explicit SpcPanel(SpcStore* pStore, QWidget* pParent = nullptr);
    void refresh();                  // 20260913 ZJH 立刻重画一次（定时器也调它）

signals:
    void popoutRequested();          // 「弹出」按钮：由 RunWindow 开独立窗口

private:
    void rebuildItemList();          // 检查项下拉：序列集合变了才重建，否则下拉会在用户选择时被重置

    // 20260913 ZJH 修复项 2：原来是裸指针 SpcStore*，之前有论证"Qt 按子对象逆序销毁所以安全"，
    // 但 QObjectPrivate::deleteChildren() 实际按**创建顺序正序**删——m_pSpcStore 在 RunWindow 里
    // 先建就先死，本面板（尤其弹出窗实例）会带着一个已 delete 但非空的指针多活一瞬，
    // `if (!m_pStore) return;` 对"被 delete 但非空"的指针毫无防护（UB，不保证指针变 nullptr）。
    // 换成 QPointer：被指对象销毁时它自动置空，于是上面那句判空才真正生效——选它不是因为赌对了
    // 销毁顺序是正序还是逆序，而是 QPointer 在**两种顺序下都正确**，这才是应对"我不确定的底层
    // 行为"的正确做法，不必去猜 Qt 版本/实现细节
    QPointer<SpcStore> m_pStore;
    QComboBox*   m_pCombo = nullptr;
    SpcChart*    m_pChartI = nullptr;
    SpcChart*    m_pChartMr = nullptr;
    QLabel*      m_pLblCap = nullptr;      // 能力数字条
    QLabel*      m_pLblState = nullptr;    // 「基线中 32/50」「规格已变，基线重算中」
    QPushButton* m_pBtnRebase = nullptr;
    QPushButton* m_pBtnPopout = nullptr;
    QTimer       m_timer;
    int          m_nKeyCount = -1;         // 上次重建下拉时的序列数，用来判断要不要重建

    // 20260913 ZJH 修复项 3：标红集合增量维护，避免每 100 ms 对整条序列（满 2000 点）重扫一遍。
    // 用件号（nPartNo）而不是下标做缓存键：环形缓冲满了之后，新点入、旧点出，**下标会跟着内容
    // 一起漂移**，同一个下标在两次 tick 之间可能对应完全不同的点，只有件号是稳定不变的。
    // m_nLastScannedPartNo 记录"已经扫到的最大件号"，下次只需要从它之后的新点继续扫；
    // 以下三种情况必须整段清缓存重扫，缺一条都可能漏标或标出过期限线下的结果：
    // ① 切到了别的检查项（m_keyViolationScan 与当前 key 不同）；
    // ② 序列变短了（规格一变整条序列被清空重来），旧缓存的件号可能已不再可信；
    // ③ 限线变了（基线刚冻结，或用户点了「重算基线」）——哪些点算违规是相对限线判的，
    //    旧缓存是在老限线下算出来的，限线一变就必须重新判
    SpcKey        m_keyViolationScan;
    QSet<quint64> m_setViolationCache;
    quint64       m_nLastScannedPartNo = 0;
    int           m_nLastScannedCount = 0;
    SpcLimits     m_limitsViolationScan;
};

}
