#pragma once
// 20260915 ZJH M3-T3（图集 / 模拟运行 / 工具调整导航 O-05，学基恩士 K9）：调机态第 ② 步「取图」的面板。
// 选一个图集目录 → 「模拟运行」对每张图跑当前工位的方案 → 对比表（文件 / 原判定 / 现判定 / 耗时 / 变化）+ 一句汇总
// （跑了多少、几张误判）；双击一行 = 「工具调整导航」：宿主拿那张图打开节点设置窗口。
// 本类只摆与转发：扫目录在 ImageSet（纯函数），批跑在 BatchRunner（适配层），当前方案与工位由宿主注入
#include "BatchRunner.h"
#include "ImageSet.h"

#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

class ImageSetPanel : public QWidget {
    Q_OBJECT
public:
    using FlowFn = std::function<vision::Flow()>;        // 当前工位的方案流程（宿主从 Solution 取）
    using StationFn = std::function<QString()>;          // 当前工位名
    explicit ImageSetPanel(QWidget* pParent = nullptr);

    void setSupport(BatchRunner* pRunner, FlowFn fnFlow, StationFn fnStation);   // 不拥有 pRunner
    bool loadDirectory(const QString& strDir);   // 扫目录 + index.json，填表；失败在提示行说明并返回假
    QString directory() const { return m_set.strDir; }

signals:
    void openRequested(const QString& strStation, const QString& strImagePath);   // 双击一行：宿主拿这张图开设置窗口

private:
    void onPickDir();
    void onRunClicked();
    void onItemDone(int nIndex, const BatchItemResult& result);
    void onFinished(const QVector<BatchItemResult>& vecResults, bool bCancelled);
    void fillRows();
    void setBusyUi(bool bBusy);

    BatchRunner*   m_pRunner = nullptr;
    FlowFn         m_fnFlow;
    StationFn      m_fnStation;
    ImageSet       m_set;
    QVector<BatchItemResult> m_vecResults;

    QLineEdit*     m_pDir = nullptr;
    QPushButton*   m_pPick = nullptr;
    QPushButton*   m_pRun = nullptr;
    QLabel*        m_pProgress = nullptr;
    QTableWidget*  m_pTable = nullptr;
    EmptyState*    m_pEmpty = nullptr;   // 20261028 ZJH P3-g：还没选图集（或目录里没有图）时代替表格
    QLabel*        m_pSummary = nullptr;
};

}
