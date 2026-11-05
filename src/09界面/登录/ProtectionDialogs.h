#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T11：方案保护的界面层（逻辑在 08权限/SolutionLock，ADR 0009）。
//
//   · SolutionGate：界面闸。方案受保护、本会话又没解过这把锁 → 问口令；对了记下（按盐认锁）、记审计；错了 / 取消返回假。
//     进调机态、改 BV 模板、生产态开模板设置窗口、配方对比与推送之前调 require()；启动恢复调机态与换人后的兜底看 locked()。
//     换型、换人 clear()。口令从哪来可注入（缺省弹口令框；界面子进程用例注入固定口令，不弹模态框）。
//   · applyProtectionAction：配方管理「保护」按钮的三件事（加密码保护 / 改密码 / 移除保护）。口令按规则核（至少 4 位、两次一致），
//     改了置脏、交给宿主立刻存盘、记审计——审计不记口令。
// ============================================================================
#include "SolutionLock.h"

#include <QObject>
#include <QString>
#include <functional>
#include <optional>

class QWidget;  // 20261031 ZJH 前置声明：弹口令框时的父窗口

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：方案（闸门只读它的保护段）
}

namespace quartz::ui {

// 20261011 ZJH 问一次口令：strTitle 框标题、strPrompt 说要干什么；交回空 = 取消
using ProtectionPasswordFn = std::function<std::optional<QString>(QWidget* pParent, const QString& strTitle, const QString& strPrompt)>;

// 20261011 ZJH 缺省的问法：模态口令框（密文输入）
std::optional<QString> askProtectionPassword(QWidget* pParent, const QString& strTitle, const QString& strPrompt);

// 20261031 ZJH 方案保护的界面闸：锁着就问口令，本会话解过的锁记住不再问
class SolutionGate : public QObject {
    Q_OBJECT
public:
    explicit SolutionGate(const vision::Solution& solution, QObject* pParent = nullptr);  // 20261031 ZJH 构造：绑定组合根那份当前方案，闸门只引用不拷贝

    void setPasswordFn(ProtectionPasswordFn fn) { m_fnPassword = std::move(fn); }   // 用例注入；空 = 缺省口令框
    const ProtectionPasswordFn& passwordFn() const { return m_fnPassword; }         // 20261031 ZJH 取当前的口令来源（空表示用缺省口令框）
    bool locked() const;                                       // 受保护且本会话没解过
    bool require(QWidget* pParent, const QString& strWhat);    // 锁着就问口令：对了解锁放行；错了 / 取消返回假（strWhat：要干什么，进框也进审计）
    // 20261027 ZJH P2-h5：口令已经在别处问过（进调机的闸门框）——按它核：没锁 / 对了放行（对了解锁、记审计）；错了返回假、记审计、lastError 写原因
    bool unlockWith(const QString& strPassword, const QString& strWhat);
    // 20261027 ZJH P2-h5 评审：只核不解锁（闸门框里当场说对错；解锁等宿主换完人再 unlockWith）——没保护 / 对了返回真；错了记审计「方案保护：口令错误」、lastError 写原因
    bool verifyOnly(const QString& strPassword, const QString& strWhat);
    // 20261011 ZJH Q2c 评审 F20：按另一份方案核锁（配方对比时被比的那份；锁号按它自己的盐），解过的同样记在本会话
    bool requireOther(QWidget* pParent, const vision::Solution& other, const QString& strWhat);
    void markUnlocked();                                       // 刚用口令改过保护（加 / 改）的人不必再解一次
    // 20261011 ZJH 换型：只留新方案这把锁（换到同一流程的配方 = 同一把锁、同一个口令，刚输过的人不必再输），别的全作废
    void retainCurrent();
    void clear();                                              // 换人：解过的锁全作废
    QString lastError() const { return m_strLastError; }       // 上一次 require 没过的原因（给底栏）

signals:
    void lockChanged();   // 解了锁 / 清了 / 保护加去了（标题后缀跟上）

private:
    bool requireFor(QWidget* pParent, const vision::Solution& sol, const QString& strWhat);   // 20261011 ZJH Q2c 评审 F20：按指定那份方案核锁
    bool checkPassword(const vision::Solution& sol, const QString& strPassword, const QString& strWhat);   // 20261027 ZJH 核口令、解锁、审计（require / unlockWith 共用）
    const vision::Solution& m_solution;   // 当前方案（组合根那一份，换型时内容整体换掉）
    SolutionUnlocks         m_unlocks;    // 本会话解过的锁
    ProtectionPasswordFn    m_fnPassword;  // 口令从哪来
    QString                 m_strLastError;  // 20261031 ZJH 上一次核口令没过的原因
};

// 20261011 ZJH 配方管理「保护」按钮的三件事
enum class ProtectionAction { Set, Change, Clear };

// 20261011 ZJH 做一件保护的事：问口令（加：新口令两次；改：旧口令 + 新口令两次；去：旧口令）→ 改方案（置脏）→ fnSave 立刻存盘 → 审计；
// pGate 非空时：加 / 改之后算本会话已解锁、发 lockChanged。成功返回真；*pMsg 交回给人看的结果或原因（取消时为空）
bool applyProtectionAction(ProtectionAction eAction, vision::Solution* pSol, const ProtectionPasswordFn& fnPassword, QWidget* pParent,
                           const std::function<bool(QString* pErr)>& fnSave, SolutionGate* pGate, QString* pMsg);

}   // namespace quartz::ui
