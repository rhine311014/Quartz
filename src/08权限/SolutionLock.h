#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T11：方案保护（设计 docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md §9，ADR 0009）。
//
// 是**保护**不是加密（对标 MERLIC 的方案加密，但 Quartz 的方案是明文 JSON、产线要能不问口令就跑）：
// 方案上一把口令锁，进调机态、改 BV 模板、生产态开模板设置窗口、配方对比 / 推送之前要口令；生产装载、无头、C# 宿主、
// 从机、PLC 换型照常不问。挡的是「随手进调机态改模板」，挡不住会改文件的人——删掉保护段就没锁了（ADR 0009 写明）。
//
// 存法：Solution.extra["protection"] = {alg:"pbkdf2-sha256", iter:10000, salt:base64(16 字节), hash:base64(32 字节)}。
// 配方格式下 extra 随流程文件走（一个流程的全部配方同一把锁）。PBKDF2 复用 UserStore::pbkdf2，比较用常量时间。
// 本会话按盐认锁：解过一次就记住（SolutionUnlocks），换型、换人清掉；改了口令盐跟着换，旧的解锁不算数。
// 纯逻辑，不含 QWidget（TestSolutionLock.cpp）；口令框与配方管理「保护」按钮在 登录/ProtectionDialogs。
// ============================================================================
#include <QByteArray>
#include <QJsonObject>
#include <QSet>
#include <QString>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：本头只用它的引用与指针
}

namespace quartz::ui {

QString keyProtection();   // "protection"：方案 extra 里保护段的键

// 20261011 ZJH 用口令造一份保护段（新盐、10000 次迭代）
QJsonObject makeProtection(const QString& strPassword);
// 20261011 ZJH 口令对不对。算法名不认、迭代次数离谱（< 1000 或 > 1000 万）、盐 / 哈希长度不对、缺字段一律假（离谱的迭代次数不去算）
bool verifyProtection(const QJsonObject& prot, const QString& strPassword);
// 20261011 ZJH 常量时间比较：两段都比到较长那段的末尾（长度不同也不提前返回）；pnSteps 交回比了几个位置（用例看）
bool constantTimeEquals(const QByteArray& a, const QByteArray& b, int* pnSteps = nullptr);

// 20261011 ZJH 方案受不受保护：extra 里有保护段就算（形状坏了也算——宁可要口令也不当没上锁）
bool isProtected(const vision::Solution& sol);
// 20261011 ZJH 这把锁的号（盐）；没上锁 / 保护段坏了交回空串
QString protectionId(const vision::Solution& sol);
// 20261011 ZJH 新口令有什么问题（空串 = 可以用）：两次不一致 → 太短（至少 4 位，全是空白算没填）
QString protectionPasswordProblem(const QString& strPassword, const QString& strConfirm);
// 20261011 ZJH 上锁 / 换口令：口令过了规则才写，置脏（调用方立刻存盘、记审计——不记口令）
bool setProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr);
// 20261011 ZJH 去掉保护：口令对了才去，置脏
bool clearProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr);

// 20261011 ZJH 本会话解过的锁（按锁号）。换型、换人时宿主 clear()
class SolutionUnlocks {
public:
    // 20261031 ZJH 这把锁本会话解过没有，空锁号一律算没解
    bool unlocked(const QString& strId) const { return !strId.isEmpty() && m_set.contains(strId); }
    // 20261031 ZJH 记下这把锁已解：口令核对通过、刚设好口令、换型留锁时调
    void markUnlocked(const QString& strId) {
        if (!strId.isEmpty()) m_set.insert(strId);  // 20261031 ZJH 空锁号（没上锁或段坏了）不记
    }
    void clear() { m_set.clear(); }                 // 20261031 ZJH 全部忘掉，换型、换人时宿主调

private:
    QSet<QString> m_set;   // 解过的锁号
};

}   // namespace quartz::ui
