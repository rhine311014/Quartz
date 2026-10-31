#pragma once
// 20260915 ZJH M3-T3（图集 / 模拟运行 / 工具调整导航 O-05，学基恩士 K9）：调机态第 ② 步「取图」的面板。
// 选一个图集目录 → 「模拟运行」对每张图跑当前工位的方案 → 对比表（文件 / 原判定 / 现判定 / 耗时 / 变化）+ 一句汇总
// （跑了多少、几张误判）；双击一行 = 「工具调整导航」：宿主拿那张图打开节点设置窗口。
// 本类只摆与转发：扫目录在 ImageSet（纯函数），批跑在 BatchRunner（适配层），当前方案与工位由宿主注入
#include "BatchRunner.h"
#include "ImageSet.h"

#include <QWidget>
#include <functional>

class QLabel;  // 20261031 ZJH 前置声明：进度与汇总标签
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

signals:
    void openRequested(const QString& strStation, const QString& strImagePath);   // 双击一行：宿主拿这张图开设置窗口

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

}
