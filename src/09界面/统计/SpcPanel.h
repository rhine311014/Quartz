#pragma once
// 20260913 ZJH H2 P2：运行画面右栏「SPC」页签（设计 §8）。
// 一次只画一个检查项——右栏窄，而且 CV-X 的趋势监视也是"一次盯一个值"，那是操作员真正的用法。
// **拉不推**：每 100 ms 从 store 取一次当前选中项的数据重画，而不是每来一件就重绘。
// 30 件/秒时推模式纯属浪费（人眼看不到 30 Hz 的折线变化）。
// 20260913 ZJH 修复项 3：m_keyViolationScan/m_limitsViolationScan 两个成员要存 SpcKey/SpcLimits
// 的**值**（不是指针），需要完整类型，故这里从只前置声明 SpcStore 改成直接包含其头文件
// （SpcStore.h 本身已包含 SpcMath.h，SpcKey/SpcLimits 都在这条链路上拿到）
#include "SpcStore.h"
#include "SpcGroups.h"   // 20260928 ZJH ⑤b P7b：两级选择的分组与各穴对比行
#include <QPointer>    // 20260913 ZJH 修复项 2：m_pStore 改用 QPointer，见成员声明处注释
#include <QSet>
#include <QString>
#include <QTimer>
#include <QWidget>

class QComboBox;  // 20261031 ZJH 前置声明，成员只存指针
class QLabel;     // 20261031 ZJH 前置声明，成员只存指针
class QPushButton;  // 20261031 ZJH 前置声明，成员只存指针
class QTableWidget;  // 20261031 ZJH 前置声明，成员只存指针

namespace quartz::ui {

class SpcChart;  // 20261031 ZJH 前置声明，控制图控件

// 20261031 ZJH SPC 页签：一次看一个检查项的 I 图、MR 图、能力数字与各穴对比
class SpcPanel : public QWidget {
    Q_OBJECT
public:
    explicit SpcPanel(SpcStore* pStore, QWidget* pParent = nullptr);  // 20261031 ZJH pStore 是数据层，由运行画面持有
    void refresh();                  // 20260913 ZJH 立刻重画一次（定时器也调它）

signals:
    void popoutRequested();          // 「弹出」按钮：由 RunWindow 开独立窗口

private:
    void rebuildItemList();          // 检查项下拉：序列集合变了才重建，否则下拉会在用户选择时被重置
    // 20260928 ZJH ⑤b P7b（R13）：第二级「穴位」下拉按当前这一项重摆（不分穴的项整个藏起来）；按穴位号复选
    void rebuildCavityList();
    // 20260928 ZJH ⑤b P7b：当前选中的是哪条序列（第一级的组 + 第二级的穴位）；没得选返回假
    bool currentKey(SpcKey* pKey) const;
    // 20260928 ZJH ⑤b P7b：「各穴对比」小表（只穴位项露出）：穴位 | n | 均值 | σ | Cpk | 判异，最差的那一穴标红
    void refreshCompare();

    // 20260913 ZJH 修复项 2：原来是裸指针 SpcStore*，之前有论证"Qt 按子对象逆序销毁所以安全"，
    // 但 QObjectPrivate::deleteChildren() 实际按**创建顺序正序**删——m_pSpcStore 在 RunWindow 里
    // 先建就先死，本面板（尤其弹出窗实例）会带着一个已 delete 但非空的指针多活一瞬，
    // `if (!m_pStore) return;` 对"被 delete 但非空"的指针毫无防护（UB，不保证指针变 nullptr）。
    // 换成 QPointer：被指对象销毁时它自动置空，于是上面那句判空才真正生效——选它不是因为赌对了
    // 销毁顺序是正序还是逆序，而是 QPointer 在**两种顺序下都正确**，这才是应对"我不确定的底层
    // 行为"的正确做法，不必去猜 Qt 版本/实现细节
    QPointer<SpcStore> m_pStore;
    QComboBox*   m_pCombo = nullptr;         // 20261031 ZJH 第一级下拉：检查项
    QComboBox*   m_pCavityCombo = nullptr;   // 20260928 ZJH ⑤b P7b：第二级「穴位」（item data = 穴位号，-1 = 不分穴）
    QTableWidget* m_pCompare = nullptr;      // 20260928 ZJH ⑤b P7b：各穴对比
    QVector<SpcItemGroup> m_vecGroups;       // 20260928 ZJH ⑤b P7b：第一级下拉各项对应的组（与下拉同序）
    SpcChart*    m_pChartI = nullptr;        // 20261031 ZJH I 图
    SpcChart*    m_pChartMr = nullptr;     // 20261031 ZJH MR 图
    QLabel*      m_pLblCap = nullptr;      // 能力数字条
    QLabel*      m_pLblState = nullptr;    // 「基线中 32/50」「规格已变，基线重算中」
    QPushButton* m_pBtnRebase = nullptr;   // 20261031 ZJH 「重算基线」按钮
    QPushButton* m_pBtnPopout = nullptr;   // 20261031 ZJH 「弹出」按钮
    QTimer       m_timer;                  // 20261031 ZJH 100 ms 拉一次数据重画的定时器
    int          m_nKeyCount = -1;         // 上次重建下拉时的序列数，用来判断要不要重建

    // 20260913 ZJH Critical 修复：标红集合增量维护改用**全局序号**做缓存键，不再用件号（nPartNo）。
    // 根因：nPartNo 只有文件夹回放才有递增值，真相机恒为 0（见 src/03相机/ICamera.h 的 RawFrame::nPartNo,
    // PluginCamera::onFrame 里的 `raw.nPartNo = 0;`）——件号恒 0 时，上一轮按件号回溯的写法会在
    // `nPartNo(0) <= m_nLastScannedPartNo(0)` 这一比较上在尾元素就成立，nStart 永远落到 size，
    // 此后再不扫任何新点，标红永久停摆，而界面看上去一切正常（最危险的失效方式：数字合理、结论错）。
    // 下标也不能当跨 tick 的稳定键：环形缓冲满了之后新点入、旧点出，下标会跟着内容一起漂移。
    // 改用 SpcSeries::nTotalAppended——"历来追加过多少个点"的单调计数，与取图来源无关、永远唯一。
    // 以下三种情况必须整段清缓存重扫，缺一条都可能漏标或标出过期限线下的结果：
    // ① 切到了别的检查项（m_keyViolationScan 与当前 key 不同）；
    // ② 序列被重置（nTotalAppended 倒退，对应规格限变化把序列清空重来）；
    // ③ 限线变了（基线刚冻结，或用户点了「重算基线」）——哪些点算违规是相对限线判的，
    //    旧缓存是在老限线下算出来的，限线一变就必须重新判
    SpcKey        m_keyViolationScan;      // 上次扫描对应的检查项
    SpcLimits     m_limitsViolationScan;   // 上次扫描用的限线快照
    QSet<quint64> m_setViolationSeq;       // 命中判异的点的**全局序号**（稳定键，见 SpcSeries::nTotalAppended）
    quint64       m_nScannedSeq = 0;       // 已扫到的最大全局序号 + 1（即"下一个要扫的序号"）
    bool          m_bScanValid = false;    // 缓存是否可用；切检查项/限线变/序列重置时置假
};

}
