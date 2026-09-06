#pragma once
#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;

namespace quartz::ui {

// 20260907 ZJH 顶栏（U1 设计 §6.1 五区布局之一，Task 4 里固定高 44）：产品名/方案名/工位/运行态/相机链路这些
// 状态展示 + 启停/冻结/编辑流程/主题四个动作按钮。本类不认识 Solution/RecordView 这些内核类型，只认字符串
// 和布尔值——外层（RunWindow）从各自的数据源摘出标量喂给 setXxx，四个动作只转发信号，不自己执行任何业务逻辑
// （连"主题"按钮点了都不直接调 Theme::toggle()，交给外层接线，本类只负责喊一声"有人点了"）
class TopBar : public QWidget {
    Q_OBJECT
public:
    explicit TopBar(QWidget* pParent = nullptr);
    // 20260907 ZJH U1-a Task 4：strTooltip 缺省空串——旧版状态栏基串里的"插件 已加载 N 跳过 M"在五区布局里
    // 没有单独的地方摆一整张插件表，改挂在这颗方案 chip 的 tooltip 上（决议原文）。放进 setSolutionName 而不是
    // 另开一个 setSolutionTooltip：名字和提示是同一次"这是哪份方案"更新一起发生的，没有必要拆成两次调用
    void setSolutionName(const QString& strName, const QString& strTooltip = QString());
    void setStation(const QString& strStation, const QString& strTriggerMode);
    void setRunning(bool bRunning);                              // 同步「启动/停止」按钮文字与运行态 chip
    void setCameraLink(const QString& strText, bool bOk);        // 不 ok 时文字变 colorNg
    void setRunControlAvailable(bool);                            // false 隐藏启动/停止按钮
    // 20260907 ZJH 评审修复轮 1 I3：外部（RunWindow）用它把「冻结」按钮的按下态掰回去，不经过用户点击也不
    // 回发 freezeToggled——窗口驱动按钮、按钮驱动视图（S1-b Ruling 14 语义），本类内部用 QSignalBlocker 挡住
    // setChecked 触发的 toggled(bool) 转发，见 .cpp 实现
    void setFrozen(bool bFrozen);

signals:
    void runToggleClicked();
    void freezeToggled(bool bFrozen);
    void editFlowClicked();
    void themeToggleClicked();

private:
    void refreshTitleColor();     // 产品名用 colorAccent，主题切换要跟着换
    void refreshRunChip();        // 运行态 chip 的圆点颜色 + 「启动/停止」按钮文字，依赖 m_bRunning 与当前令牌
    void refreshCameraChip();     // 相机 chip 文字色（不 ok 时 colorNg），依赖 m_bCameraOk 与当前令牌
    void refreshThemeGlyph();     // 「主题」按钮的 ☾/☀ 文字，依赖当前令牌的 kind

    QLabel*      m_pTitle       = nullptr;   // 产品名「Quartz」
    QLabel*      m_pSolutionChip = nullptr;  // 方案名
    QLabel*      m_pStationChip  = nullptr;  // 工位 · 触发模式
    QLabel*      m_pRunChip      = nullptr;  // 运行态：●/○ + 运行中/已停止
    QLabel*      m_pCameraChip   = nullptr;  // 相机链路
    QPushButton* m_pBtnRun       = nullptr;
    QPushButton* m_pBtnFreeze    = nullptr;
    QPushButton* m_pBtnEditFlow  = nullptr;
    QPushButton* m_pBtnTheme     = nullptr;

    bool    m_bRunning   = false;   // 20260907 ZJH 缺省已停止：与「进程刚起来、还没调 setRunning 之前」这个真实状态一致，不编造"运行中"
    bool    m_bCameraOk  = true;    // 20260907 ZJH 缺省 ok：还没收到过相机链路事件时不该显红，"未知"比"假装正常"更接近事实，但显红更容易被误读成"已确认故障"，两权取其轻选缺省不报警
    QString m_strCameraText;
};

}
