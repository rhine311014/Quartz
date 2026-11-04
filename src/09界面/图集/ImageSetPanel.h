#pragma once
// 20260915 ZJH M3-T3（图集 / 模拟运行 / 工具调整导航 O-05，学基恩士 K9）：调机态第 ② 步「取图」的面板。
// 选一个图集目录 → 「模拟运行」对每张图跑当前工位的方案 → 对比表（文件 / 原判定 / 现判定 / 耗时 / 变化）+ 一句汇总
// （跑了多少、几张误判）；双击一行 = 「工具调整导航」：宿主拿那张图打开节点设置窗口。
// 本类只摆与转发：扫目录在 ImageSet（纯函数），批跑在 BatchRunner（适配层），当前方案与工位由宿主注入
#include "BatchRunner.h"
#include "ImageSet.h"

#include <QFrame>     // 20261104 ZJH P3a：图集带的底
#include <QPointer>   // 20261104 ZJH P3a：图集带守着面板指针
#include <QWidget>
#include <functional>

class QLabel;  // 20261031 ZJH 前置声明：进度与汇总标签
class QResizeEvent;  // 20261104 ZJH P3a 前置声明：图集带宽度变了重新省略
class QToolButton;   // 20261104 ZJH P3a 前置声明：图集带的展开 / 收起钮
class QLineEdit;  // 20261031 ZJH 前置声明：只读的目录框
class QPushButton;  // 20261031 ZJH 前置声明：选目录与模拟运行按钮
class QTableWidget;  // 20261031 ZJH 前置声明：对比表

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

// 20261031 ZJH 调机第 ② 步「取图」的图集面板：选目录、模拟运行、对比表与汇总，双击一行转交宿主
class ImageSetPanel : public QWidget {
    Q_OBJECT
public:
    using FlowFn = std::function<vision::Flow()>;        // 当前工位的方案流程（宿主从 Solution 取）
    using StationFn = std::function<QString()>;          // 当前工位名
    explicit ImageSetPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：摆好控件，有上次的目录就直接列出来

    void setSupport(BatchRunner* pRunner, FlowFn fnFlow, StationFn fnStation);   // 不拥有 pRunner
    bool loadDirectory(const QString& strDir);   // 扫目录 + index.json，填表；失败在提示行说明并返回假
    QString directory() const { return m_set.strDir; }  // 20261031 ZJH 当前图集目录
    int imageCount() const { return static_cast<int>(m_set.vecEntries.size()); }   // 20261104 ZJH P3a：图集里几张图（图集带那一行写）
    int hintedCount() const;                     // 20261104 ZJH P3a：其中几张带原判定

signals:
    void openRequested(const QString& strStation, const QString& strImagePath);   // 双击一行：宿主拿这张图开设置窗口
    void loaded();   // 20261104 ZJH P3a：载入了一个图集（张数、目录变了；图集带跟着换字）

private:
    void onPickDir();  // 20261031 ZJH 点「选目录…」：弹目录框，载入成功就记住
    void onRunClicked();  // 20261031 ZJH 点「模拟运行」：空闲时开跑，在跑时请求停止
    void onItemDone(int nIndex, const BatchItemResult& result);  // 20261031 ZJH 批跑每完成一张：填这一行的现判定、耗时与变化
    void onFinished(const QVector<BatchItemResult>& vecResults, bool bCancelled);  // 20261031 ZJH 批跑结束或被停：写汇总，重新量列宽
    void fillRows();      // 20261031 ZJH 按当前图集重建表格各行，结果列先填占位
    void setBusyUi(bool bBusy);  // 20261031 ZJH 在跑与空闲两态切换按钮文字与可用性

    BatchRunner*   m_pRunner = nullptr;  // 20261031 ZJH 批跑执行器，由宿主注入，不持有
    FlowFn         m_fnFlow;             // 20261031 ZJH 取当前工位流程的回调
    StationFn      m_fnStation;          // 20261031 ZJH 取当前工位名的回调
    ImageSet       m_set;                // 20261031 ZJH 当前载入的图集
    QVector<BatchItemResult> m_vecResults;  // 20261031 ZJH 各张图的批跑结果，按行号对应

    QLineEdit*     m_pDir = nullptr;        // 20261031 ZJH 显示图集目录的只读框
    QPushButton*   m_pPick = nullptr;       // 20261031 ZJH 「选目录…」按钮
    QPushButton*   m_pRun = nullptr;        // 20261031 ZJH 「模拟运行」按钮，在跑时变「停止」
    QLabel*        m_pProgress = nullptr;   // 20261031 ZJH 进度标签，显示已完成几张
    QTableWidget*  m_pTable = nullptr;   // 20261031 ZJH 对比表：文件、原判定、现判定、耗时、变化
    EmptyState*    m_pEmpty = nullptr;   // 20261028 ZJH P3-g：还没选图集（或目录里没有图）时代替表格
    QLabel*        m_pSummary = nullptr;    // 20261031 ZJH 表格下方的一句汇总
};

// ============================================================================
// 20261104 ZJH P3a（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「图集收成图下一条可展开的带」，原型 imgSetStrip）：
// 图像源工具页图下的一行——「图集」、张数（几张带原判定）· 目录（放不下中间省略、全文悬停）、展开 / 收起钮。
// 宿主（运行画面）把它交给工具工作区摆在图下（普通部件），收起时工作区占满中间那一格；展开时宿主把整块图集面板（选目录、模拟运行、对比表）摆在工作区下面。
// 展开 / 收起是界面状态：不进撤销栈、不写注册表。本部件只摆字、发 toggleRequested，网格怎么分归宿主
// ============================================================================
class ImageSetStrip : public QFrame {
    Q_OBJECT
public:
    ImageSetStrip(ImageSetPanel* pPanel, QWidget* pParent = nullptr);   // 20261104 ZJH 跟着这块面板的图集换字（不拥有面板）
    void setExpanded(bool bOpen);                   // 20261104 ZJH 宿主摆完网格后告诉它：按钮换「收起」/「展开对比表」
    bool expanded() const { return m_bOpen; }       // 20261104 ZJH 此刻是不是展开着（用例看）
    QString infoText() const { return m_strFull; }  // 20261104 ZJH 张数 · 目录那一句的全文（用例看）
    void clickToggle();                             // 20261104 ZJH 用例口：点展开 / 收起钮（与人点同一颗）
    void refresh();                                 // 20261104 ZJH 按面板此刻的图集重写那一句

signals:
    void toggleRequested();   // 20261104 ZJH 点了展开 / 收起（宿主改网格）

protected:
    void resizeEvent(QResizeEvent* pEvent) override;   // 20261104 ZJH 宽度变了按新宽重新省略

private:
    QPointer<ImageSetPanel> m_pPanel;    // 20261104 ZJH 跟着的面板（不拥有）
    QLabel* m_pInfo = nullptr;           // 20261104 ZJH 张数 · 目录
    QToolButton* m_pToggle = nullptr;    // 20261104 ZJH 展开 / 收起
    QString m_strFull;                   // 20261104 ZJH 那一句的全文（省略按宽度现算）
    bool m_bOpen = false;                // 20261104 ZJH 展开着
};

}
