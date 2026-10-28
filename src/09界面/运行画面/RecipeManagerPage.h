#pragma once
// 20261027 ZJH P2-h1（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：配方管理页——调机态主窗口面板区里的一页，两栏：
// 左栏「当前在跑」一句 + 配方表 + 另存为 / 重命名 / 删除 / 设为缺省 / 重新分号 / 对比 / 保护；右栏 提示 | 对比表 | 写入其它配方 三选一。
// 原来是配方管理对话框里再开对比框、对比框里再开推送框、推送框里再弹结果框（5 级，D-a 不许）；现在都在这一页上，确认 / 改名 / 口令从页上弹（2 级）。
// 本类只摆部件、交出口子；做事（重扫、另存为、换型、撤销）在 RunWindow（认识配方管理器与撤销会话）
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace quartz::vision {
class ToolRegistry;
}

namespace quartz::ui {

// 20261028 ZJH P3-b2 评审：配方列表行首状态图标（纯函数，用例直接调）——撞号 > 正在跑 > 缺省 > 普通（同一份既在跑又是缺省时显示播放，字里仍写「缺省」）
const char* recipeRowIconName(bool bNoConflict, bool bCurrent, bool bDefault);

class RecipeDiffPanel;
class EmptyState;   // 20261028 ZJH P3-g：右栏缺省页
class RecipePushPanel;

class RecipeManagerPage : public QWidget {
    Q_OBJECT
public:
    RecipeManagerPage(const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    enum class Right { Hint, Diff, Push };   // 右栏摆哪一块
    void showRight(Right eWhich);
    Right right() const;
    void setMessage(const QString& strText, bool bBad = false);   // 页上一行结果（原来的告警框改写在这里）
    QString message() const;

    QLabel*         currentLabel() const { return m_pLblCur; }
    QListWidget*    list() const { return m_pList; }
    QPushButton*    btnSaveAs() const { return m_pBtnSaveAs; }
    QPushButton*    btnRename() const { return m_pBtnRename; }
    QPushButton*    btnDelete() const { return m_pBtnDelete; }
    QPushButton*    btnDefault() const { return m_pBtnDefault; }
    QPushButton*    btnRenumber() const { return m_pBtnRenumber; }
    QPushButton*    btnDiff() const { return m_pBtnDiff; }
    QPushButton*    btnProtect() const { return m_pBtnProtect; }
    QPushButton*    btnBack() const { return m_pBtnBack; }
    RecipeDiffPanel* diffPanel() const { return m_pDiff; }
    RecipePushPanel* pushPanel() const { return m_pPush; }

signals:
    void backRequested();   // 点了「‹ 返回」（回工作台）

private:
    QLabel*          m_pLblCur = nullptr;    // 当前在跑哪一份
    QListWidget*     m_pList = nullptr;      // 配方表
    QPushButton*     m_pBtnSaveAs = nullptr;
    QPushButton*     m_pBtnRename = nullptr;
    QPushButton*     m_pBtnDelete = nullptr;
    QPushButton*     m_pBtnDefault = nullptr;
    QPushButton*     m_pBtnRenumber = nullptr;
    QPushButton*     m_pBtnDiff = nullptr;
    QPushButton*     m_pBtnProtect = nullptr;
    QPushButton*     m_pBtnBack = nullptr;
    QLabel*          m_pMessage = nullptr;   // 一行结果
    QStackedWidget*  m_pRight = nullptr;     // 右栏
    EmptyState*      m_pHint = nullptr;      // 右栏缺省：怎么用（20261028 ZJH P3-g：改成空状态）
    RecipeDiffPanel* m_pDiff = nullptr;
    RecipePushPanel* m_pPush = nullptr;
};

}   // namespace quartz::ui
