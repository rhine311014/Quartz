#pragma once
// ============================================================================
// 20261012 ZJH Q6-T7 精度体检页（调机态第 4 页；设计 §0.6、决策 D9「不弹窗」）。
//   顶：工位、对象（装配的拍照位置）、「一键测纯视觉项」「中止」「导出报告」、状态行；
//   左：九步清单（步、层、状态圆点、测值、阈值；不适用的灰着、提示里写原因）；
//   右：选中那一步的说明（测法、超差常见原因）、参数与阈值（改了就存）、「测这一步」，
//       第 1 步「设为金样」、第 9 步手工录入，最近一次结果（状态、测值、说明、原始数据）。
// 决策全在 PrecisionPageController；本类只摆、只转发。
// ============================================================================
#include "PrecisionPageController.h"

#include <QPointer>
#include <QWidget>

class QComboBox;  // 20261031 ZJH 前置声明：下拉框
class QLabel;     // 20261031 ZJH 前置声明：标签
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QScrollArea;  // 20261031 ZJH 前置声明：滚动区
class QTreeWidget;  // 20261031 ZJH 前置声明：树形列表
class QVBoxLayout;  // 20261031 ZJH 前置声明：竖排布局

namespace quartz::ui {

class ElidedChip;  // 20261031 ZJH 前置声明：会让路的状态行

// 20261031 ZJH 精度体检页：顶上工位、对象与按钮，左九步清单，右选中步的说明、参数阈值与结果，决策全交控制器
class PrecisionCheckPage : public QWidget {
    Q_OBJECT
public:
    explicit PrecisionCheckPage(PrecisionPageController* pCtl, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：摆界面，接控制器的变化、忙闲与提示信号
    ~PrecisionCheckPage() override;                   // 20261031 ZJH 析构：子控件随本页一起释放

    PrecisionPageController* controller() const { return m_pCtl; }  // 20261031 ZJH 控制器（宿主持有，可能已没了）
    void activate();                                  // 20261012 ZJH 页面露面：重列工位（保持选择）
    bool focusStation(const QString& strStation);     // 20261012 ZJH 选中这个工位（A 面「精度体检」跳过来用）

    // ---- 测试口（界面子进程用例读）----
    QTreeWidget* stepTree() const { return m_pTree; }
    QComboBox* stationCombo() const { return m_pStation; }  // 20261031 ZJH 工位下拉框
    QComboBox* targetCombo() const { return m_pTarget; }    // 20261031 ZJH 对象下拉框
    QPushButton* pureVisionButton() const { return m_pBtnPure; }  // 20261031 ZJH 「一键测纯视觉项」按钮
    QPushButton* exportButton() const { return m_pBtnExport; }    // 20261031 ZJH 「导出报告」按钮
    QPushButton* abortButton() const { return m_pBtnAbort; }      // 20261031 ZJH 「中止」按钮
    QPushButton* runStepButton() const { return m_pBtnRun; }      // 20261031 ZJH 右栏「测这一步」按钮（重建后换新，可能为空）
    QPushButton* goldenButton() const { return m_pBtnGolden; }    // 20261031 ZJH 右栏「设为金样」按钮（只第 1 步有，可能为空）
    QString statusShown() const;                      // 20261012 ZJH 状态行此刻的字
    QString sideText() const;                         // 20261012 ZJH 右栏全部文字（用例核说明与结果）
    vision::precision::PrecisionStep selectedStep() const;   // 20261012 ZJH 清单里选中的那一步
    void selectStep(vision::precision::PrecisionStep eStep);   // 20261031 ZJH 在清单里选中这一步，并排一次重刷
    QString lastExportDir() const { return m_strExportDir; }   // 20261012 ZJH 最近一次导出到哪
    QStringList lastExportFiles() const { return m_lstExported; }  // 20261031 ZJH 最近一次导出写出的文件
    bool exportTo(const QString& strDir);             // 20261012 ZJH 导出到指定目录（按钮走缺省目录；用例直接给目录）

signals:
    void pageMessage(const QString& strText, int nLevel);   // 20261012 ZJH 提示（宿主转到底栏）

private:
    void buildUi();          // 20261031 ZJH 建顶栏与左右两栏，接各控件信号
    void syncTop();          // 20261012 ZJH 工位 / 对象下拉与按钮可用性
    void syncTree();         // 20261012 ZJH 九步清单（状态、测值、阈值、灰）
    void rebuildSide();      // 20261012 ZJH 右栏（按选中步 + 结果签名，不变不重建）
    void refreshResultLine();   // 20261012 ZJH 评审 B-M8：右栏「结果」那一行原地刷（阈值改了，测值后面的阈值跟着变；不重建）
    void scheduleRefresh();  // 20261012 ZJH 合并多次 changed 推到下一轮（不在控件自己的信号里删控件）
    void onExportClicked();  // 20261031 ZJH 点「导出报告」：写到缺省报告目录

    QPointer<PrecisionPageController> m_pCtl;   // 20261012 ZJH 控制器（宿主持有）
    QComboBox* m_pStation = nullptr;             // 20261012 ZJH 工位
    QComboBox* m_pTarget = nullptr;              // 20261012 ZJH 对象
    QPushButton* m_pBtnPure = nullptr;           // 20261012 ZJH 一键测纯视觉项
    QPushButton* m_pBtnAbort = nullptr;          // 20261012 ZJH 中止
    QPushButton* m_pBtnExport = nullptr;         // 20261012 ZJH 导出报告
    ElidedChip* m_pStatus = nullptr;             // 20261012 ZJH 状态行（运行时文字，会让路）
    QTreeWidget* m_pTree = nullptr;              // 20261012 ZJH 九步清单
    QScrollArea* m_pSideScroll = nullptr;        // 20261012 ZJH 右栏滚动区
    QWidget* m_pSide = nullptr;                  // 20261012 ZJH 右栏内容（按签名重建）
    QPushButton* m_pBtnRun = nullptr;            // 20261012 ZJH 测这一步（右栏里，重建时换新）
    QPushButton* m_pBtnGolden = nullptr;         // 20261012 ZJH 设为金样（只第 1 步有）
    QString m_strSideSig;                        // 20261012 ZJH 右栏签名
    QLabel* m_pResultLine = nullptr;             // 20261012 ZJH 评审 B-M8：右栏「结果」那一行（原地刷；重建时换新）
    // 20261012 ZJH 评审 B-M7：第 9 步手工录入敲了一半的跳变与备注（右栏因别的原因重建时不丢；换对象清掉）
    bool m_bJumpDraft = false;                   // 20261012 ZJH 跳变填过（没填过「录入」灰着：缺省 0 不能一点就记一条 0 µm 的通过）
    double m_dJumpDraft = 0.0;                   // 20261012 ZJH 填的跳变（µm）
    QString m_strNoteDraft;                      // 20261012 ZJH 填的备注
    QString m_strDraftOwner;                     // 20261012 ZJH 草稿属于哪个对象（「工位 · 对象下标」）
    bool m_bSyncing = false;                     // 20261012 ZJH 程序化改控件时不回发
    bool m_bRefreshQueued = false;               // 20261012 ZJH 下一轮重刷已排上
    QString m_strExportDir;                      // 20261012 ZJH 最近一次导出目录
    QStringList m_lstExported;                   // 20261012 ZJH 最近一次导出的文件
};

}   // 20261012 ZJH namespace quartz::ui
