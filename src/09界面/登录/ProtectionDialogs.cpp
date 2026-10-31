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

// 20261031 ZJH 缺省问口令：弹模态密文输入框，取消返回空
std::optional<QString> askProtectionPassword(QWidget* pParent, const QString& strTitle, const QString& strPrompt) {
    bool bOk = false;   // 20261011 ZJH 按了「确定」
    const QString strPassword = QInputDialog::getText(pParent, strTitle, strPrompt, QLineEdit::Password, QString(), &bOk);  // 20261031 ZJH 弹框取口令，密文显示，初值为空
    if (!bOk) return std::nullopt;   // 20261011 ZJH 取消
    return strPassword;              // 20261031 ZJH 交回输入的口令（可能是空串）
}

SolutionGate::SolutionGate(const vision::Solution& solution, QObject* pParent) : QObject(pParent), m_solution(solution) {}  // 20261031 ZJH 构造：只记下方案引用，解锁表与口令来源都从空开始

// 20261031 ZJH 当前方案是否还锁着
bool SolutionGate::locked() const {
    // 20261011 ZJH 受保护、且这把锁本会话没解过（保护段坏了时锁号为空，永远算锁着）
    return isProtected(m_solution) && !m_unlocks.unlocked(protectionId(m_solution));
}

// 20261031 ZJH 当前方案锁着就问口令，对了放行
bool SolutionGate::require(QWidget* pParent, const QString& strWhat) { return requireFor(pParent, m_solution, strWhat); }

// 20261031 ZJH 按另一份方案核锁，用于配方对比时被比的那份
bool SolutionGate::requireOther(QWidget* pParent, const vision::Solution& other, const QString& strWhat) {
    return requireFor(pParent, other, strWhat);   // 20261011 ZJH Q2c 评审 F20：配方对比时按被比的那份核（它可能是另一流程、另一把锁）
}

// 20261031 ZJH 按指定方案核锁：没保护或解过直接放行，否则问口令再核
bool SolutionGate::requireFor(QWidget* pParent, const vision::Solution& sol, const QString& strWhat) {
    m_strLastError.clear();  // 20261031 ZJH 清掉上次的原因，这次重新算
    if (!isProtected(sol) || m_unlocks.unlocked(protectionId(sol))) return true;   // 20261011 ZJH 没保护 / 解过：放行
    const QString strTitle = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案受保护");  // 20261031 ZJH 口令框标题
    const QString strPrompt =         // 20261031 ZJH 口令框提示：说明是哪个方案、要做什么
        QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案「%1」受口令保护。%2要先输入方案口令：").arg(sol.strName, strWhat);
    const std::optional<QString> optPassword = m_fnPassword ? m_fnPassword(pParent, strTitle, strPrompt) : askProtectionPassword(pParent, strTitle, strPrompt);  // 20261031 ZJH 有注入的口令来源就用它，否则弹缺省口令框
    if (!optPassword) return false;   // 20261011 ZJH 取消：不算错，不记审计
    return checkPassword(sol, *optPassword, strWhat);  // 20261031 ZJH 核口令：对了解锁记审计，错了写原因
}

// 20261031 ZJH 用别处已问到的口令解当前方案的锁
bool SolutionGate::unlockWith(const QString& strPassword, const QString& strWhat) {
    m_strLastError.clear();  // 20261031 ZJH 清掉上次的原因
    if (!isProtected(m_solution) || m_unlocks.unlocked(protectionId(m_solution))) return true;   // 20261027 ZJH 没保护 / 解过：放行
    return checkPassword(m_solution, strPassword, strWhat);  // 20261031 ZJH 核口令：对了解锁记审计，错了写原因
}

// 20261031 ZJH 只核口令对不对，不解锁
bool SolutionGate::verifyOnly(const QString& strPassword, const QString& strWhat) {
    m_strLastError.clear();                      // 20261031 ZJH 清掉上次的原因
    if (!isProtected(m_solution)) return true;   // 20261027 ZJH 没保护：放行
    const QJsonValue v = m_solution.extra.value(keyProtection());                   // 20261031 ZJH 取方案里存的保护段
    if (v.isObject() && verifyProtection(v.toObject(), strPassword)) return true;   // 20261027 ZJH 对了：不记（解锁时记「解锁」）
    m_strLastError = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对");  // 20261031 ZJH 口令不对：写原因供界面显示
    foundation::Audit::record(QStringLiteral("方案保护：口令错误"), m_solution.strName, strWhat);   // 20261011 ZJH 不记口令
    return false;  // 20261031 ZJH 核不过
}

// 20261031 ZJH 核口令：对了把这把锁记为已解、记审计并发锁变化，错了写原因记审计
bool SolutionGate::checkPassword(const vision::Solution& sol, const QString& strPassword, const QString& strWhat) {
    const QJsonValue v = sol.extra.value(keyProtection());  // 20261031 ZJH 取该方案的保护段
    if (!v.isObject() || !verifyProtection(v.toObject(), strPassword)) {                // 20261031 ZJH 保护段坏了或口令不对
        m_strLastError = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对");  // 20261031 ZJH 写原因供底栏显示
        foundation::Audit::record(QStringLiteral("方案保护：口令错误"), sol.strName, strWhat);   // 20261011 ZJH 不记口令
        return false;  // 20261031 ZJH 核不过
    }
    m_unlocks.markUnlocked(protectionId(sol));   // 20261011 ZJH 本会话记住这把锁
    foundation::Audit::record(QStringLiteral("方案保护：解锁"), sol.strName, strWhat);  // 20261031 ZJH 审计记解锁，附带要做的事，不记口令
    emit lockChanged();  // 20261031 ZJH 通知界面锁状态变了，标题后缀跟上
    return true;         // 20261031 ZJH 核过并已解锁
}

// 20261031 ZJH 把当前方案记为已解锁，刚设或改口令的人用
void SolutionGate::markUnlocked() {
    m_unlocks.markUnlocked(protectionId(m_solution));   // 20261011 ZJH 刚设 / 改口令的人
    emit lockChanged();  // 20261031 ZJH 通知界面锁状态变了
}

// 20261031 ZJH 换型后只保留当前方案那把锁的解锁记录
void SolutionGate::retainCurrent() {
    // 20261011 ZJH 换型：只留新方案这把锁（换到同一流程的配方 = 同一把锁、同一个口令，刚输过的人不必再输）；别的全作废
    const QString strId = protectionId(m_solution);
    const bool bKeep = m_unlocks.unlocked(strId);  // 20261031 ZJH 先记下当前这把锁是否已解
    m_unlocks.clear();  // 20261031 ZJH 清空全部解锁记录
    if (bKeep) m_unlocks.markUnlocked(strId);      // 20261031 ZJH 原来解过就重新记上
    emit lockChanged();  // 20261031 ZJH 通知界面锁状态变了
}

// 20261031 ZJH 换人：清空全部解锁记录
void SolutionGate::clear() {
    m_unlocks.clear();   // 20261011 ZJH 换人：解过的锁全作废
    emit lockChanged();  // 20261031 ZJH 通知界面锁状态变了
}

// 20261031 ZJH 配方管理「保护」按钮：按动作问口令、改保护段、立刻存盘、记审计，存不上就退回
bool applyProtectionAction(ProtectionAction eAction, vision::Solution* pSol, const ProtectionPasswordFn& fnPassword, QWidget* pParent,
                           const std::function<bool(QString* pErr)>& fnSave, SolutionGate* pGate, QString* pMsg) {
    if (pMsg) pMsg->clear();  // 20261031 ZJH 先清空交回的消息，取消时保持为空
    if (!pSol) return false;  // 20261031 ZJH 没给方案：什么都不做
    // 20261011 ZJH 口令从哪来：注入的，否则口令框
    const ProtectionPasswordFn fnAsk = fnPassword ? fnPassword : ProtectionPasswordFn(&askProtectionPassword);
    const QString strTitle = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案保护");  // 20261031 ZJH 口令框标题
    const bool bHadOld = pSol->extra.contains(keyProtection());   // 20261011 ZJH 存不上时退回用
    const QJsonValue vOld = pSol->extra.value(keyProtection());   // 20261031 ZJH 改之前的保护段，存盘失败时还原用
    const bool bWasDirty = pSol->isDirty();                       // 20261031 ZJH 改之前是否已脏，存盘失败时还原脏标记用
    const auto fnFail = [pMsg](const QString& strWhy) {           // 20261031 ZJH 失败的统一出口：写原因并返回假
        if (pMsg) *pMsg = strWhy;  // 20261031 ZJH 调用方要消息才写
        return false;              // 20261031 ZJH 返回失败
    };
    QString strAudit;   // 20261011 ZJH 审计的动作名
    QString strDone;    // 20261011 ZJH 成功时给人看的话
    switch (eAction) {  // 20261031 ZJH 按三种动作分别问口令并改保护段
    case ProtectionAction::Set: {  // 20261031 ZJH 加密码保护
        if (bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案已经有口令保护：要换口令点「改密码」"));  // 20261031 ZJH 已有保护不许再加，换口令要走「改密码」
        const std::optional<QString> opt1 = fnAsk(pParent, strTitle,  // 20261031 ZJH 问新口令，提示里带方案名与最少位数
                                                  QCoreApplication::translate("quartz::ui::ProtectionDialogs", "给方案「%1」设口令（至少 %2 位）：")
                                                      .arg(pSol->strName)
                                                      .arg(kMinPasswordLength));
        if (!opt1) return false;   // 20261011 ZJH 取消
        const std::optional<QString> opt2 = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "再输一次："));  // 20261031 ZJH 再输一次确认
        if (!opt2) return false;   // 20261031 ZJH 取消
        const QString strWhy = protectionPasswordProblem(*opt1, *opt2);  // 20261031 ZJH 按规则核两次输入：位数够、两次一致
        if (!strWhy.isEmpty()) return fnFail(strWhy);                    // 20261031 ZJH 不合规矩：把原因交回
        QString strErr;            // 20261031 ZJH 写保护段失败的原因
        if (!setProtection(pSol, *opt1, &strErr)) return fnFail(strErr);  // 20261031 ZJH 写入新口令的保护段，失败交回原因
        strAudit = QStringLiteral("方案保护：加口令");   // i18n: skip（审计动作名是数据，照旧中文）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案已加口令保护：进调机态、改模板、配方对比要先输口令");  // 20261031 ZJH 成功后给人看的话
        break;
    }
    case ProtectionAction::Change: {  // 20261031 ZJH 改密码
        if (!bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案还没有口令保护：先点「加密码保护」"));  // 20261031 ZJH 没有保护无从改，先要加
        const std::optional<QString> optOld = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "输入现在的方案口令："));  // 20261031 ZJH 先问现在的口令
        if (!optOld) return false;    // 20261031 ZJH 取消
        if (!vOld.isObject() || !verifyProtection(vOld.toObject(), *optOld)) {  // 20261031 ZJH 旧口令核不过：不许改
            return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令不对"));  // 20261031 ZJH 交回原因
        }
        const std::optional<QString> opt1 = fnAsk(pParent, strTitle,            // 20261031 ZJH 问新口令，提示里带最少位数
                                                  QCoreApplication::translate("quartz::ui::ProtectionDialogs", "新口令（至少 %1 位）：").arg(kMinPasswordLength));
        if (!opt1) return false;  // 20261031 ZJH 取消
        const std::optional<QString> opt2 = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "再输一次新口令："));  // 20261031 ZJH 再输一次新口令
        if (!opt2) return false;  // 20261031 ZJH 取消
        const QString strWhy = protectionPasswordProblem(*opt1, *opt2);    // 20261031 ZJH 按规则核两次输入
        if (!strWhy.isEmpty()) return fnFail(strWhy);                      // 20261031 ZJH 不合规矩：把原因交回
        QString strErr;           // 20261031 ZJH 写保护段失败的原因
        if (!setProtection(pSol, *opt1, &strErr)) return fnFail(strErr);   // 20261011 ZJH 新盐：旧的本会话解锁随之作废
        strAudit = QStringLiteral("方案保护：改口令");   // i18n: skip（审计动作名）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案口令已改");  // 20261031 ZJH 成功后给人看的话
        break;
    }
    case ProtectionAction::Clear: {  // 20261031 ZJH 移除保护
        if (!bHadOld) return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案没有口令保护"));  // 20261031 ZJH 本来就没有保护
        const std::optional<QString> optOld = fnAsk(pParent, strTitle, QCoreApplication::translate("quartz::ui::ProtectionDialogs", "输入方案口令以移除保护："));  // 20261031 ZJH 问现在的口令才许移除
        if (!optOld) return false;              // 20261031 ZJH 取消
        QString strErr;  // 20261031 ZJH 移除失败的原因
        if (!clearProtection(pSol, *optOld, &strErr)) return fnFail(strErr);  // 20261031 ZJH 核口令并删掉保护段，失败交回原因
        strAudit = QStringLiteral("方案保护：移除");   // i18n: skip（审计动作名）
        strDone = QCoreApplication::translate("quartz::ui::ProtectionDialogs", "方案保护已移除");  // 20261031 ZJH 成功后给人看的话
        break;
    }
    }
    // 20261011 ZJH 立刻存盘；存不上就退回（不留一个只在内存里的锁 / 解锁）
    QString strSaveErr;  // 20261031 ZJH 存盘失败的原因
    if (fnSave && !fnSave(&strSaveErr)) {  // 20261031 ZJH 宿主给了存盘回调且存不上：退回改动
        if (bHadOld) {                     // 20261031 ZJH 原来有保护：把旧保护段放回去
            pSol->extra.insert(keyProtection(), vOld);  // 20261031 ZJH 写回旧保护段
        } else {  // 20261031 ZJH 原来没有保护：删掉刚加的
            pSol->extra.remove(keyProtection());        // 20261031 ZJH 删掉保护段
        }
        if (!bWasDirty) pSol->clearDirty();             // 20261031 ZJH 原来不脏就把脏标记清掉，恢复原样
        return fnFail(QCoreApplication::translate("quartz::ui::ProtectionDialogs", "存盘失败，保护没有改：%1").arg(strSaveErr));  // 20261031 ZJH 交回存盘失败的原因，说明保护没改
    }
    foundation::Audit::record(strAudit, pSol->strName, QString());   // 20261011 ZJH 不记口令
    if (pGate) {  // 20261031 ZJH 给了闸门：同步本会话的解锁状态
        if (eAction == ProtectionAction::Clear) {                    // 20261031 ZJH 移除保护：只需通知锁变化
            emit pGate->lockChanged();   // 20261011 ZJH 没锁了：标题后缀跟上
        } else {  // 20261031 ZJH 加或改口令：记为已解锁
            pGate->markUnlocked();       // 20261011 ZJH 刚设 / 改口令的人不必再解一次
        }
    }
    if (pMsg) *pMsg = strDone;           // 20261031 ZJH 交回成功时给人看的话
    return true;  // 20261031 ZJH 保护已改并存盘
}

}   // namespace quartz::ui
