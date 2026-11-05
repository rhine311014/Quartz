#pragma once
// 20261027 ZJH P2-h1（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：配方管理页——调机态主窗口面板区里的一页，两栏：
// 左栏「当前在跑」一句 + 配方表 + 另存为 / 重命名 / 删除 / 设为缺省 / 重新分号 / 对比 / 保护；右栏 提示 | 对比表 | 写入其它配方 三选一。
// 原来是配方管理对话框里再开对比框、对比框里再开推送框、推送框里再弹结果框（5 级，D-a 不许）；现在都在这一页上，确认 / 改名 / 口令从页上弹（2 级）。
// 本类只摆部件、交出口子；做事（重扫、另存为、换型、撤销）在 RunWindow（认识配方管理器与撤销会话）
#include <QWidget>

class QLabel;  // 20261031 ZJH 前置声明：「当前在跑」与一行结果
class QListWidget;  // 20261031 ZJH 前置声明：配方表
class QPushButton;  // 20261031 ZJH 前置声明：左栏各操作按钮
class QStackedWidget;  // 20261031 ZJH 前置声明：右栏三选一的页栈

namespace quartz::vision {
class ToolRegistry;    // 20261031 ZJH 前置声明：算子注册表，转交给推送块用
}

namespace quartz::ui {

// 20261028 ZJH P3-b2 评审：配方列表行首状态图标（纯函数，用例直接调）——撞号 > 正在跑 > 缺省 > 普通（同一份既在跑又是缺省时显示播放，字里仍写「缺省」）
const char* recipeRowIconName(bool bNoConflict, bool bCurrent, bool bDefault);

class RecipeDiffPanel;  // 20261031 ZJH 前置声明：右栏的对比块
class EmptyState;   // 20261028 ZJH P3-g：右栏缺省页
class RecipePushPanel;  // 20261031 ZJH 前置声明：右栏的「写入其它配方」块

// 20261031 ZJH 配方管理页：只摆部件、交出按钮口子，做事在运行画面
class RecipeManagerPage : public QWidget {
    Q_OBJECT
public:
    RecipeManagerPage(const vision::ToolRegistry& registry, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建左栏配方表与按钮、右栏三块
    enum class Right { Hint, Diff, Push };   // 右栏摆哪一块
    void showRight(Right eWhich);            // 20261031 ZJH 右栏切到指定的一块
    Right right() const;                     // 20261031 ZJH 右栏此刻摆的是哪一块
    void setMessage(const QString& strText, bool bBad = false);   // 页上一行结果（原来的告警框改写在这里）
    QString message() const;                 // 20261031 ZJH 页上那一行结果的文字

    QLabel*         currentLabel() const { return m_pLblCur; }    // 20261031 ZJH 「当前在跑」标签，宿主写文字
    QListWidget*    list() const { return m_pList; }              // 20261031 ZJH 配方表，宿主填行并接选中
    QPushButton*    btnSaveAs() const { return m_pBtnSaveAs; }    // 20261031 ZJH 「另存为」按钮
    QPushButton*    btnRename() const { return m_pBtnRename; }    // 20261031 ZJH 「重命名」按钮
    QPushButton*    btnDelete() const { return m_pBtnDelete; }    // 20261031 ZJH 「删除」按钮
    QPushButton*    btnDefault() const { return m_pBtnDefault; }  // 20261031 ZJH 「设为缺省」按钮
    QPushButton*    btnRenumber() const { return m_pBtnRenumber; }  // 20261031 ZJH 「重新分号」按钮：给撞号的那份分新号
    QPushButton*    btnDiff() const { return m_pBtnDiff; }          // 20261031 ZJH 「对比」按钮
    QPushButton*    btnProtect() const { return m_pBtnProtect; }    // 20261031 ZJH 「保护…」按钮：加、改、去口令
    QPushButton*    btnBack() const { return m_pBtnBack; }          // 20261031 ZJH 「‹ 返回」按钮
    RecipeDiffPanel* diffPanel() const { return m_pDiff; }          // 20261031 ZJH 右栏的对比块
    RecipePushPanel* pushPanel() const { return m_pPush; }          // 20261031 ZJH 右栏的「写入其它配方」块

signals:
    void backRequested();   // 点了「‹ 返回」（回工作台）

private:
    QLabel*          m_pLblCur = nullptr;    // 当前在跑哪一份
    QListWidget*     m_pList = nullptr;      // 配方表
    QPushButton*     m_pBtnSaveAs = nullptr;  // 20261031 ZJH 另存为
    QPushButton*     m_pBtnRename = nullptr;  // 20261031 ZJH 重命名
    QPushButton*     m_pBtnDelete = nullptr;  // 20261031 ZJH 删除
    QPushButton*     m_pBtnDefault = nullptr;  // 20261031 ZJH 设为缺省
    QPushButton*     m_pBtnRenumber = nullptr;  // 20261031 ZJH 重新分号
    QPushButton*     m_pBtnDiff = nullptr;      // 20261031 ZJH 对比
    QPushButton*     m_pBtnProtect = nullptr;   // 20261031 ZJH 保护
    QPushButton*     m_pBtnBack = nullptr;   // 20261031 ZJH 返回工作台
    QLabel*          m_pMessage = nullptr;   // 一行结果
    QStackedWidget*  m_pRight = nullptr;     // 右栏
    EmptyState*      m_pHint = nullptr;      // 右栏缺省：怎么用（20261028 ZJH P3-g：改成空状态）
    RecipeDiffPanel* m_pDiff = nullptr;      // 20261031 ZJH 对比块
    RecipePushPanel* m_pPush = nullptr;      // 20261031 ZJH 「写入其它配方」块
};

}   // namespace quartz::ui
