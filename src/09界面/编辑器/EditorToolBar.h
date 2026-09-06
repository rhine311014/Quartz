#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 3）：流程编辑器顶栏——与运行画面 TopBar 同高（44px）、同 chip 风格，
// 但按钮集不同（试跑一帧/应用到运行/保存/主题，没有 TopBar 的启停/冻结/编辑流程）。同 TopBar 的既有分层
// 原则：本类不认识 Solution/FlowCanvasModel 这些内核/模型类型，只认字符串、布尔值和信号——EditorWindow
// （Task 5）从各自的数据源摘出标量喂给 setXxx，四个按钮点击只转发信号，本类不判断"该不该真的应用/是否有
// 未保存改动"这类业务逻辑，那是 EditorWindow 的事
#include <QString>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QTimer;

namespace quartz::ui {

class EditorToolBar : public QWidget {
    Q_OBJECT
public:
    explicit EditorToolBar(QWidget* pParent = nullptr);

    // 20260907 ZJH 工位下拉；单工位时禁用（简报原话——只有一个选项的下拉点了也换不出别的工位，禁用比留着
    // 一个"看起来能点、点了却什么都不会发生"的控件更诚实，同 TopBar::setRunControlAvailable 的既有取舍思路）。
    // 清空重建期间信号阻塞，重建完成后若非空显式补发一次 stationChanged（首项）——做法与 RailBar::setStations
    // 对首项的处理一致：调用方须先连好 stationChanged 再调本方法，否则这一次补发会被错过
    void setStations(const QStringList& lstStations);
    QString currentStation() const;
    // 20260907 ZJH 「应用到运行」高亮：bPending 真时置成主色底 + colorOnAccent 字（Theme.cpp buildStyleSheet
    // 新增的 QPushButton[primary="true"] 规则），假时退回普通按钮外观
    void setApplyPending(bool bPending);
    // 20260907 ZJH 右侧提示区；bError 真时用 colorNg 显示，5 秒后自动清空（QTimer 单次触发，每次调用本方法重置计时）
    void setHint(const QString& strText, bool bError);

signals:
    void stationChanged(const QString& strStation);
    void trialRunClicked();
    void applyClicked();
    void saveClicked();
    void themeClicked();

private:
    void refreshTitleColor();     // 产品名用 colorAccent，主题切换要跟着换（同 TopBar::refreshTitleColor）
    void refreshHintColor();      // 提示文字色：bError 时 colorNg，否则回退默认次文字色
    void refreshThemeGlyph();     // 「主题」按钮的 ☾/☀ 字样，依赖当前令牌的 kind（同 TopBar::refreshThemeGlyph）

    QLabel*      m_pTitle        = nullptr;   // 产品名「Quartz 编辑器」
    // 20260907 ZJH 方案名 chip：简报 Step 3 版面元素之一，但本任务 Produces 接口没有列出对应 setter，
    // Task 5 的消费清单（task-5-brief.md 七步）里也没有任何一步调用它——窗口标题本身已经会显示
    // 「Quartz 编辑器 · <方案名>」（Task 5 Step 1）。先把这个 chip 的版面位置摆出来，占位文案固定，
    // 等以后哪个任务确实需要在工具栏里动态显示方案名，再补一个 setSolutionName 之类的公开方法
    QLabel*      m_pSolutionChip = nullptr;
    QComboBox*   m_pStations     = nullptr;
    QPushButton* m_pBtnTrial     = nullptr;
    QPushButton* m_pBtnApply     = nullptr;
    QPushButton* m_pBtnSave      = nullptr;
    QPushButton* m_pBtnTheme     = nullptr;
    QLabel*      m_pHint         = nullptr;
    QTimer*      m_pHintTimer    = nullptr;   // 提示区 5 秒自清（单次触发）
    bool         m_bHintError    = false;
};

}
