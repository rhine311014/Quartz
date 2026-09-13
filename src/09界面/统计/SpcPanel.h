#pragma once
// 20260913 ZJH H2 P2：运行画面右栏「SPC」页签（设计 §8）。
// 一次只画一个检查项——右栏窄，而且 CV-X 的趋势监视也是"一次盯一个值"，那是操作员真正的用法。
// **拉不推**：每 100 ms 从 store 取一次当前选中项的数据重画，而不是每来一件就重绘。
// 30 件/秒时推模式纯属浪费（人眼看不到 30 Hz 的折线变化）。
#include <QString>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace quartz::ui {

class SpcStore;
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

    SpcStore*    m_pStore = nullptr;
    QComboBox*   m_pCombo = nullptr;
    SpcChart*    m_pChartI = nullptr;
    SpcChart*    m_pChartMr = nullptr;
    QLabel*      m_pLblCap = nullptr;      // 能力数字条
    QLabel*      m_pLblState = nullptr;    // 「基线中 32/50」「规格已变，基线重算中」
    QPushButton* m_pBtnRebase = nullptr;
    QPushButton* m_pBtnPopout = nullptr;
    QTimer       m_timer;
    int          m_nKeyCount = -1;         // 上次重建下拉时的序列数，用来判断要不要重建
};

}
