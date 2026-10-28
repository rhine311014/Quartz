// 20261011 ZJH Q2c-T11：方案保护的界面层（见头文件）
#include "ProtectionDialogs.h"

#include "Audit.h"
#include "PasswordPolicy.h"   // kMinPasswordLength（提示里说几位）
#include "Solution.h"

#include <QCoreApplication>
#include <QInputDialog>
#include <QJsonValue>
#include <QLineEdit>

namespace quartz::ui {

std::optional<QString> askProtectionPassword(QWidget* pParent, const QString& strTitle, const QString& strPrompt) {
    bool bOk = false;   // 20261011 ZJH 按了「确定」
    const QString strPassword = QInputDialog::getText(pParent, strTitle, strPrompt, QLineEdit::Password, QString(), &bOk);
    if (!bOk) return std::nullopt;   // 20261011 ZJH 取消
    return strPassword;
}

SolutionGate::SolutionGate(const vision::Solution& solution, QObject* pParent) : QObject(pParent), m_solution(solution) {}

bool SolutionGate::locked() const {
    // 20261011 ZJH 受保护、且这把锁本会话没解过（保护段坏了时锁号为空，永远算锁着）
    return isProtected(m_solution) && !m_unlocks.unlocked(protectionId(m_solution));
}

bool SolutionGate::require(QWidget* pParent, const QString& strWhat) { return requireFor(pParent, m_solution, strWhat); }

bool SolutionGate::requireOther(QWidget* pParent, const vision::Solution& other, const QString& strWhat) {
    return requireFor(pParent, other, strWhat);   // 20261011 ZJH Q2c 评审 F20：配方对比时按被比的那份核（它可能是另一流程、另一把锁）
}

bool SolutionGate::requireFor(QWidget* pParent, const vision::Solution& sol, const QString& strWhat) {
    m_strLastError.clear();
    if (!isProtected(sol) || m_unlocks.unlocked(protectionId(sol))) return true;   // 20261011 ZJH 没保护 / 解过：放行
    const QString strTitle = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案受保护");
    const QString strPrompt =
        QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案「%1」受口令保护。%2要先输入方案口令：").arg(sol.strName, strWhat);
    const std::optional<QString> optPassword = m_fnPassword ? m_fnPassword(pParent, strTitle, strPrompt) : askProtectionPassword(pParent, strTitle, strPrompt);
    if (!optPassword) return false;   // 20261011 ZJH 取消：不算错，不记审计
    return checkPassword(sol, *optPassword, strWhat);
}

bool SolutionGate::unlockWith(const QString& strPassword, const QString& strWhat) {
    m_strLastError.clear();
    if (!isProtected(m_solution) || m_unlocks.unlocked(protectionId(m_solution))) return true;   // 20261027 ZJH 没保护 / 解过：放行
    return checkPassword(m_solution, strPassword, strWhat);
}

bool SolutionGate::verifyOnly(const QString& strPassword, const QString& strWhat) {
    m_strLastError.clear();
    if (!isProtected(m_solution)) return true;   // 20261027 ZJH 没保护：放行
    const QJsonValue v = m_solution.extra.value(keyProtection());
    if (v.isObject() && verifyProtection(v.toObject(), strPassword)) return true;   // 20261027 ZJH 对了：不记（解锁时记「解锁」）
    m_strLastError = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对");
    foundation::Audit::record(QStringLiteral("方案保护：口令错误"), m_solution.strName, strWhat);   // 20261011 ZJH 不记口令
    return false;
}

bool SolutionGate::checkPassword(const vision::Solution& sol, const QString& strPassword, const QString& strWhat) {
    const QJsonValue v = sol.extra.value(keyProtection());
    if (!v.isObject() || !verifyProtection(v.toObject(), strPassword)) {
        m_strLastError = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对");
        foundation::Audit::record(QStringLiteral("方案保护：口令错误"), sol.strName, strWhat);   // 20261011 ZJH 不记口令
        return false;
    }
    m_unlocks.markUnlocked(protectionId(sol));   // 20261011 ZJH 本会话记住这把锁
    foundation::Audit::record(QStringLiteral("方案保护：解锁"), sol.strName, strWhat);
    emit lockChanged();
    return true;
}

void SolutionGate::markUnlocked() {
    m_unlocks.markUnlocked(protectionId(m_solution));   // 20261011 ZJH 刚设 / 改口令的人
    emit lockChanged();
}

void SolutionGate::retainCurrent() {
    // 20261011 ZJH 换型：只留新方案这把锁（换到同一流程的配方 = 同一把锁、同一个口令，刚输过的人不必再输）；别的全作废
    const QString strId = protectionId(m_solution);
    const bool bKeep = m_unlocks.unlocked(strId);
    m_unlocks.clear();
    if (bKeep) m_unlocks.markUnlocked(strId);
    emit lockChanged();
}

void SolutionGate::clear() {
    m_unlocks.clear();   // 20261011 ZJH 换人：解过的锁全作废
    emit lockChanged();
}

bool applyProtectionAction(ProtectionAction eAction, vision::Solution* pSol, const ProtectionPasswordFn& fnPassword, QWidget* pParent,
                           const std::function<bool(QString* pErr)>& fnSave, SolutionGate* pGate, QString* pMsg) {
    if (pMsg) pMsg->clear();
    if (!pSol) return false;
    // 20261011 ZJH 口令从哪来：注入的，否则口令框
    const ProtectionPasswordFn fnAsk = fnPassword ? fnPassword : ProtectionPasswordFn(&askProtectionPassword);
    const QString strTitle = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案保护");
    const bool bHadOld = pSol->extra.contains(keyProtection());   // 20261011 ZJH 存不上时退回用
    const QJsonValue vOld = pSol->extra.value(keyProtection());
    const bool bWasDirty = pSol->isDirty();
    const auto fnFail = [pMsg](const QString& strWhy) {
        if (pMsg) *pMsg = strWhy;
        return false;
    };
    QString strAudit;   // 20261011 ZJH 审计的动作名
    QString strDone;    // 20261011 ZJH 成功时给人看的话
    switch (eAction) {
    case ProtectionAction::Set: {
        if (bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案已经有口令保护：要换口令点「改密码」"));
        const std::optional<QString> opt1 = fnAsk(pParent, strTitle,
                                                  QCoreApplication::translate("quartz::ui::ProtectionDialogs", "给方案「%1」设口令（至少 %2 位）：")
                                                      .arg(pSol->strName)
                                                      .arg(kMinPasswordLength));
        if (!opt1) return false;   // 20261011 ZJH 取消
        const std::optional<QString> opt2 = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "再输一次："));
        if (!opt2) return false;
        const QString strWhy = protectionPasswordProblem(*opt1, *opt2);
        if (!strWhy.isEmpty()) return fnFail(strWhy);
        QString strErr;
        if (!setProtection(pSol, *opt1, &strErr)) return fnFail(strErr);
        strAudit = QStringLiteral("方案保护：加口令");   // i18n: skip（审计动作名是数据，照旧中文）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案已加口令保护：进调机态、改模板、配方对比要先输口令");
        break;
    }
    case ProtectionAction::Change: {
        if (!bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案还没有口令保护：先点「加密码保护」"));
        const std::optional<QString> optOld = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "输入现在的方案口令："));
        if (!optOld) return false;
        if (!vOld.isObject() || !verifyProtection(vOld.toObject(), *optOld)) {
            return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对"));
        }
        const std::optional<QString> opt1 = fnAsk(pParent, strTitle,
                                                  QCoreApplication::translate("quartz::ui::ProtectionDialogs", "新口令（至少 %1 位）：").arg(kMinPasswordLength));
        if (!opt1) return false;
        const std::optional<QString> opt2 = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "再输一次新口令："));
        if (!opt2) return false;
        const QString strWhy = protectionPasswordProblem(*opt1, *opt2);
        if (!strWhy.isEmpty()) return fnFail(strWhy);
        QString strErr;
        if (!setProtection(pSol, *opt1, &strErr)) return fnFail(strErr);   // 20261011 ZJH 新盐：旧的本会话解锁随之作废
        strAudit = QStringLiteral("方案保护：改口令");   // i18n: skip（审计动作名）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令已改");
        break;
    }
    case ProtectionAction::Clear: {
        if (!bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案没有口令保护"));
        const std::optional<QString> optOld = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "输入方案口令以移除保护："));
        if (!optOld) return false;
        QString strErr;
        if (!clearProtection(pSol, *optOld, &strErr)) return fnFail(strErr);
        strAudit = QStringLiteral("方案保护：移除");   // i18n: skip（审计动作名）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案保护已移除");
        break;
    }
    }
    // 20261011 ZJH 立刻存盘；存不上就退回（不留一个只在内存里的锁 / 解锁）
    QString strSaveErr;
    if (fnSave && !fnSave(&strSaveErr)) {
        if (bHadOld) {
            pSol->extra.insert(keyProtection(), vOld);
        } else {
            pSol->extra.remove(keyProtection());
        }
        if (!bWasDirty) pSol->clearDirty();
        return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "存盘失败，保护没有改：%1").arg(strSaveErr));
    }
    foundation::Audit::record(strAudit, pSol->strName, QString());   // 20261011 ZJH 不记口令
    if (pGate) {
        if (eAction == ProtectionAction::Clear) {
            emit pGate->lockChanged();   // 20261011 ZJH 没锁了：标题后缀跟上
        } else {
            pGate->markUnlocked();       // 20261011 ZJH 刚设 / 改口令的人不必再解一次
        }
    }
    if (pMsg) *pMsg = strDone;
    return true;
}

}   // namespace quartz::ui
