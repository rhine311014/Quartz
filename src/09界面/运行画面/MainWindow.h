#pragma once
#include "CheckItemPanel.h"
#include "HalconView.h"
#include "PluginHost.h"
#include "PropertyDrawer.h"
#include "RailBar.h"
#include "RecordView.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QMainWindow>
#include <QMap>
#include <QVector>

class QPushButton;

namespace quartz::ui {

// 20260904 ZJH 运行画面（设计 §6，布局 B2）：左窄栏切工位与节点，中间是 HALCON 图像视图，右侧属性抽屉悬浮，
// 底部检查项面板可折叠，状态栏显示记录数/丢帧/上轮耗时/方案脏标记。
// 界面只持 Solution& 与 ToolRegistry&（两者都比窗口活得久，见 main.cpp 的声明顺序），改参数一律走 PropertyDrawer →
// Solution::setParam → 装配器 → 工位（设计 §6.2），窗口不认识 StationRunner
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
               const QVector<vision::PluginRecord>& records, QWidget* pParent = nullptr);

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏计数、图像与叠加、检查项表、状态栏
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20260904 ZJH 关窗自动存（设计 §6.5）
    void resizeEvent(QResizeEvent* pEvent) override; // 抽屉与浮动按钮跟着挪

private slots:
    void onStationSelected(const QString& strStation);
    void onNodeSelected(const QString& strStation, const QString& strNode);
    void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    void onRoiEdited(const QVariantMap& roi);
    void onRoiEditCancelled();
    void onDrawerButton(const QString& strKey);      // 训练链
    void onViewClicked();                            // 点图像空白处收起抽屉
    void onToggleFreeze();

private:
    void layoutOverlayWidgets();   // 悬浮抽屉与浮动按钮按当前窗口尺寸摆位
    void updateStatusBar();
    bool trainCurrentNode(QString* pErr);   // 20260904 ZJH 把当前帧写成参考图并递增 trainRequest（设计 §6.4）

    vision::Solution&           m_solution;
    const vision::ToolRegistry& m_registry;
    HalconView*                 m_pView = nullptr;
    RailBar*                    m_pRail = nullptr;
    PropertyDrawer*             m_pDrawer = nullptr;
    CheckItemPanel*             m_pChecks = nullptr;
    QPushButton*                m_pBtnDrawer = nullptr;   // 20260904 ZJH 浮在图像右上角：开合抽屉
    QPushButton*                m_pBtnFreeze = nullptr;
    QPushButton*                m_pBtnRoiOk = nullptr;      // 20260904 ZJH Ruling 11 补：ROI 编辑期间浮出，贴图像底部居中——确定
    QPushButton*                m_pBtnRoiCancel = nullptr;  // 20260904 ZJH 同上——取消；两者平时隐藏，只在 m_pView->roiEditing() 为真时可见
    QMap<QString, StationCounters> m_mapCounter;
    QMap<QString, RecordView>      m_mapLatest;
    QString                     m_strRoiKey;              // 正在图上编辑的 Roi 参数键
    quint64                     m_nTotal = 0;
    QString                     m_strStatusBase;
};

}
