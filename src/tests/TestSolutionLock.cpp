// 20261011 ZJH Q2c-T11：方案保护的用例（设计 §9，ADR 0009：是保护不是加密——挡住「随手进调机态改模板」，挡不住会改文件的人）。
// 钉：口令哈希往返、错口令 / 空口令拒、改了盐 / 迭代 / 算法名 / 哈希都拒、迭代次数离谱拒（不让一份改坏的文件把校验拖成几分钟）；
// 常量时间比较长度不同也比完最长那段；口令规则（至少 4 位、两次一致）；上锁置脏、解锁要对口令；本会话解锁表；
// 保护随方案 JSON 往返、另存为带着。
#include <doctest/doctest.h>
#include "Logger.h"
#include "ProtectionDialogs.h"
#include "Solution.h"
#include "SolutionLock.h"

#include <QDir>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <deque>
#include <memory>

using namespace quartz;
using namespace quartz::ui;

namespace {
// 20261011 ZJH 审计收集（同 TestTemplatePageController 的 CtlAuditCapture）：只看含「audit」的行
struct LockAuditCapture {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    QTemporaryDir tmp;
    std::shared_ptr<MemorySink> pMem = std::make_shared<MemorySink>();
    LockAuditCapture() {
        REQUIRE(tmp.isValid());
        foundation::Logger::instance().resetForTests();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = tmp.path() + QStringLiteral("/logs");
        QDir().mkpath(c.strDir);
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~LockAuditCapture() { foundation::Logger::instance().resetForTests(); }
    QStringList auditLines() {
        REQUIRE(foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit"))) lst << s;
        }
        return lst;
    }
};
}   // namespace

TEST_CASE("Q2c-T11 方案保护：哈希往返、错口令与空口令拒、改了盐 / 迭代 / 算法名 / 哈希都拒") {
    const QJsonObject prot = makeProtection(QStringLiteral("abcd"));
    CHECK(prot.value(QStringLiteral("alg")).toString() == QStringLiteral("pbkdf2-sha256"));
    CHECK(prot.value(QStringLiteral("iter")).toInt() == 10000);
    CHECK(QByteArray::fromBase64(prot.value(QStringLiteral("salt")).toString().toLatin1()).size() == 16);
    CHECK(QByteArray::fromBase64(prot.value(QStringLiteral("hash")).toString().toLatin1()).size() == 32);
    CHECK(verifyProtection(prot, QStringLiteral("abcd")));
    CHECK_FALSE(verifyProtection(prot, QStringLiteral("abce")));
    CHECK_FALSE(verifyProtection(prot, QString()));
    // 20261011 ZJH 同一口令两次上锁：盐不同、哈希不同（盐是随机的）
    const QJsonObject prot2 = makeProtection(QStringLiteral("abcd"));
    CHECK(prot2.value(QStringLiteral("salt")) != prot.value(QStringLiteral("salt")));
    CHECK(prot2.value(QStringLiteral("hash")) != prot.value(QStringLiteral("hash")));
    // 20261011 ZJH 改任一字段都拒
    auto fnAltered = [&prot](const QString& strKey, const QJsonValue& v) {
        QJsonObject o = prot;
        o.insert(strKey, v);
        return verifyProtection(o, QStringLiteral("abcd"));
    };
    CHECK_FALSE(fnAltered(QStringLiteral("salt"), QString::fromLatin1(QByteArray(16, 'x').toBase64())));
    CHECK_FALSE(fnAltered(QStringLiteral("iter"), 9999));
    CHECK_FALSE(fnAltered(QStringLiteral("alg"), QStringLiteral("pbkdf2-sha1")));
    CHECK_FALSE(fnAltered(QStringLiteral("hash"), QString::fromLatin1(QByteArray(32, 'y').toBase64())));
    CHECK_FALSE(fnAltered(QStringLiteral("hash"), QString::fromLatin1(QByteArray(31, 'y').toBase64())));   // 20261011 ZJH 长度不对
    // 20261011 ZJH 迭代次数离谱（0、负、上亿）：直接拒，不去算
    CHECK_FALSE(fnAltered(QStringLiteral("iter"), 0));
    CHECK_FALSE(fnAltered(QStringLiteral("iter"), -5));
    CHECK_FALSE(fnAltered(QStringLiteral("iter"), 200000000));
    // 20261011 ZJH 缺字段 / 空对象
    QJsonObject oMissing = prot;
    oMissing.remove(QStringLiteral("salt"));
    CHECK_FALSE(verifyProtection(oMissing, QStringLiteral("abcd")));
    CHECK_FALSE(verifyProtection(QJsonObject(), QStringLiteral("abcd")));
}

TEST_CASE("Q2c-T11 常量时间比较：内容相同才真；长度不同也比完最长那段，不提前返回") {
    int nSteps = -1;   // 20261011 ZJH 比了几个位置
    CHECK(constantTimeEquals(QByteArray("abc"), QByteArray("abc"), &nSteps));
    CHECK(nSteps == 3);
    CHECK_FALSE(constantTimeEquals(QByteArray("abc"), QByteArray("abd"), &nSteps));
    CHECK(nSteps == 3);
    CHECK_FALSE(constantTimeEquals(QByteArray("xbc"), QByteArray("abc"), &nSteps));   // 20261011 ZJH 第一位就不同也比完
    CHECK(nSteps == 3);
    CHECK_FALSE(constantTimeEquals(QByteArray("abc"), QByteArray("abcdef"), &nSteps));
    CHECK(nSteps == 6);
    CHECK_FALSE(constantTimeEquals(QByteArray(), QByteArray("x"), &nSteps));
    CHECK(nSteps == 1);
    CHECK(constantTimeEquals(QByteArray(), QByteArray(), &nSteps));
    CHECK(nSteps == 0);
}

TEST_CASE("Q2c-T11 口令规则、上锁置脏、解锁要对口令；本会话解锁表") {
    CHECK_FALSE(protectionPasswordProblem(QStringLiteral("abc"), QStringLiteral("abc")).isEmpty());     // 20261011 ZJH 太短
    CHECK_FALSE(protectionPasswordProblem(QStringLiteral("    "), QStringLiteral("    ")).isEmpty());   // 20261011 ZJH 全是空白
    CHECK_FALSE(protectionPasswordProblem(QStringLiteral("abcd"), QStringLiteral("abce")).isEmpty());   // 20261011 ZJH 两次不一致
    CHECK(protectionPasswordProblem(QStringLiteral("abcd"), QStringLiteral("abcd")).isEmpty());
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("保护"));
    CHECK_FALSE(isProtected(sol));
    CHECK(protectionId(sol).isEmpty());
    QString strErr;
    CHECK_FALSE(setProtection(&sol, QStringLiteral("abc"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(isProtected(sol));
    CHECK_FALSE(sol.isDirty());
    REQUIRE(setProtection(&sol, QStringLiteral("abcd"), &strErr));
    CHECK(isProtected(sol));
    CHECK(sol.isDirty());   // 20261011 ZJH 上锁 = 方案改了（调用方立刻存盘）
    const QString strId = protectionId(sol);
    CHECK_FALSE(strId.isEmpty());
    CHECK(strId == sol.extra.value(keyProtection()).toObject().value(QStringLiteral("salt")).toString());   // 20261011 ZJH 按盐认（换了口令就是另一把锁）
    // 20261011 ZJH 解锁：错口令拒、方案还锁着；对口令去掉保护
    CHECK_FALSE(clearProtection(&sol, QStringLiteral("wrong"), &strErr));
    CHECK(isProtected(sol));
    REQUIRE(clearProtection(&sol, QStringLiteral("abcd"), &strErr));
    CHECK_FALSE(isProtected(sol));
    CHECK_FALSE(sol.extra.contains(keyProtection()));
    // 20261011 ZJH 本会话解锁表
    SolutionUnlocks unlocks;
    CHECK_FALSE(unlocks.unlocked(strId));
    unlocks.markUnlocked(strId);
    CHECK(unlocks.unlocked(strId));
    CHECK_FALSE(unlocks.unlocked(QStringLiteral("另一把锁")));
    CHECK_FALSE(unlocks.unlocked(QString()));   // 20261011 ZJH 空号不算解过
    unlocks.clear();
    CHECK_FALSE(unlocks.unlocked(strId));
    // 20261011 ZJH 形状坏了的保护段（不是对象 / 缺字段）照样算「受保护」——宁可要口令也不能当没上锁
    vision::Solution solBad = vision::Solution::makeEmpty(QStringLiteral("坏保护"));
    solBad.extra.insert(keyProtection(), QStringLiteral("乱写的"));
    CHECK(isProtected(solBad));
}

TEST_CASE("Q2c-T11 保护随方案 JSON 往返、另存为带着") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("保护往返"));
    QString strErr;
    REQUIRE(setProtection(&sol, QStringLiteral("abcd"), &strErr));
    vision::Solution back;
    REQUIRE_MESSAGE(back.fromJson(sol.toJson(), &strErr), strErr.toStdString());
    CHECK(isProtected(back));
    CHECK(verifyProtection(back.extra.value(keyProtection()).toObject(), QStringLiteral("abcd")));
    CHECK(protectionId(back) == protectionId(sol));
    // 20261011 ZJH 存到另一个路径（另存为）再读回来：还锁着
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = tmp.path() + QStringLiteral("/另存.json");
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    vision::Solution loaded;
    REQUIRE_MESSAGE(loaded.load(strPath, &strErr), strErr.toStdString());
    CHECK(isProtected(loaded));
    CHECK(verifyProtection(loaded.extra.value(keyProtection()).toObject(), QStringLiteral("abcd")));
}

TEST_CASE("Q2c-T11 界面闸：没保护直接放行；受保护问口令——错了拒、对了放行并记住；取消不算错；清了 / 换了口令要重问；审计不记口令") {
    LockAuditCapture audit;
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("闸"));
    SolutionGate gate(sol);
    int nAsked = 0;                                             // 20261011 ZJH 问了几次口令
    std::optional<QString> optNext = QStringLiteral("wrong");   // 20261011 ZJH 下一次答什么
    gate.setPasswordFn([&](QWidget*, const QString&, const QString&) {
        ++nAsked;
        return optNext;
    });
    CHECK_FALSE(gate.locked());
    CHECK(gate.require(nullptr, QStringLiteral("进调机态")));   // 20261011 ZJH 没保护：不问
    CHECK(nAsked == 0);
    QString strErr;
    REQUIRE(setProtection(&sol, QStringLiteral("abcd"), &strErr));
    CHECK(gate.locked());
    CHECK_FALSE(gate.require(nullptr, QStringLiteral("进调机态")));   // 20261011 ZJH 错口令
    CHECK(nAsked == 1);
    CHECK(gate.locked());
    CHECK_FALSE(gate.lastError().isEmpty());
    optNext = QStringLiteral("abcd");
    CHECK(gate.require(nullptr, QStringLiteral("进调机态")));   // 20261011 ZJH 对了
    CHECK(nAsked == 2);
    CHECK_FALSE(gate.locked());
    CHECK(gate.require(nullptr, QStringLiteral("改 BV 模板")));   // 20261011 ZJH 记住了：不再问
    CHECK(nAsked == 2);
    gate.clear();   // 20261011 ZJH 换型 / 换人
    CHECK(gate.locked());
    optNext = std::nullopt;   // 20261011 ZJH 取消
    CHECK_FALSE(gate.require(nullptr, QStringLiteral("进调机态")));
    CHECK(gate.lastError().isEmpty());   // 20261011 ZJH 取消不是错
    // 20261011 ZJH 换了口令（盐换了）：旧的解锁作废
    optNext = QStringLiteral("abcd");
    REQUIRE(gate.require(nullptr, QStringLiteral("进调机态")));
    REQUIRE(setProtection(&sol, QStringLiteral("efgh"), &strErr));
    CHECK(gate.locked());
    // 20261011 ZJH 审计：解锁与口令错误都有记录，口令原文一个都没有
    const QStringList lstAudit = audit.auditLines();
    CHECK(lstAudit.filter(QStringLiteral("方案保护")).size() >= 3);
    CHECK(lstAudit.filter(QStringLiteral("abcd")).isEmpty());
    CHECK(lstAudit.filter(QStringLiteral("wrong")).isEmpty());
}

TEST_CASE("Q2c-T11 保护的三件事：加（两次一致、至少 4 位）、改（旧口令对了才改、换盐）、去（口令对了才去）；都立刻存盘、存不上退回；审计不记口令") {
    LockAuditCapture audit;
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("管理"));
    SolutionGate gate(sol);
    std::deque<std::optional<QString>> answers;   // 20261011 ZJH 依次答的口令
    const ProtectionPasswordFn fn = [&answers](QWidget*, const QString&, const QString&) {
        if (answers.empty()) return std::optional<QString>();   // 20261011 ZJH 没备答案 = 取消
        const std::optional<QString> a = answers.front();
        answers.pop_front();
        return a;
    };
    int nSaved = 0;   // 20261011 ZJH 存了几次盘
    std::function<bool(QString*)> fnSave = [&nSaved](QString*) {
        ++nSaved;
        return true;
    };
    QString strMsg;
    // 20261011 ZJH 加：两次不一致 → 拒、没改、没存
    answers = {QStringLiteral("abcd"), QStringLiteral("abce")};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(strMsg.contains(QStringLiteral("不一致")));
    CHECK_FALSE(isProtected(sol));
    CHECK(nSaved == 0);
    // 20261011 ZJH 加：太短
    answers = {QStringLiteral("abc"), QStringLiteral("abc")};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK_FALSE(isProtected(sol));
    // 20261011 ZJH 加：好 → 受保护、存了一次、刚设口令的人算已解锁
    answers = {QStringLiteral("abcd"), QStringLiteral("abcd")};
    REQUIRE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(isProtected(sol));
    CHECK(nSaved == 1);
    CHECK_FALSE(gate.locked());
    const QString strId1 = protectionId(sol);
    // 20261011 ZJH 已受保护再「加」：拒（走「改」）
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(protectionId(sol) == strId1);
    // 20261011 ZJH 改：旧口令错 → 拒
    answers = {QStringLiteral("wrong")};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Change, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(protectionId(sol) == strId1);
    // 20261011 ZJH 改：旧对、新两次一致 → 换盐、新口令认、存了
    answers = {QStringLiteral("abcd"), QStringLiteral("efgh"), QStringLiteral("efgh")};
    REQUIRE(applyProtectionAction(ProtectionAction::Change, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(protectionId(sol) != strId1);
    CHECK(verifyProtection(sol.extra.value(keyProtection()).toObject(), QStringLiteral("efgh")));
    CHECK(nSaved == 2);
    // 20261011 ZJH 去：口令错 → 拒；对 → 去掉、存了
    answers = {QStringLiteral("abcd")};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Clear, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(isProtected(sol));
    answers = {QStringLiteral("efgh")};
    REQUIRE(applyProtectionAction(ProtectionAction::Clear, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK_FALSE(isProtected(sol));
    CHECK(nSaved == 3);
    // 20261011 ZJH 取消：什么都不做、不说话
    answers = {std::nullopt};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK(strMsg.isEmpty());
    // 20261011 ZJH 存盘失败：改动退回（不留一个没存上的锁），说原因
    sol.clearDirty();
    fnSave = [](QString* pErr) {
        if (pErr) *pErr = QStringLiteral("磁盘满");
        return false;
    };
    answers = {QStringLiteral("abcd"), QStringLiteral("abcd")};
    CHECK_FALSE(applyProtectionAction(ProtectionAction::Set, &sol, fn, nullptr, fnSave, &gate, &strMsg));
    CHECK_FALSE(isProtected(sol));
    CHECK_FALSE(sol.isDirty());
    CHECK(strMsg.contains(QStringLiteral("磁盘满")));
    // 20261011 ZJH 审计：加 / 改 / 去各一条，口令原文一个都没有
    const QStringList lstAudit = audit.auditLines();
    CHECK(lstAudit.filter(QStringLiteral("方案保护")).size() >= 3);
    for (const char* sz : {"abcd", "efgh", "abce", "wrong"}) {
        INFO("口令 ", sz);
        CHECK(lstAudit.filter(QString::fromLatin1(sz)).isEmpty());
    }
}

TEST_CASE("Q2c-T11 界面闸换型：换到同一把锁（同一流程）解锁留着；换到另一把锁作废；换人全清") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("换型"));
    QString strErr;
    REQUIRE(setProtection(&sol, QStringLiteral("abcd"), &strErr));
    const QJsonObject protA = sol.extra.value(keyProtection()).toObject();   // 20261011 ZJH 流程 A 的锁
    SolutionGate gate(sol);
    gate.setPasswordFn([](QWidget*, const QString&, const QString&) { return std::optional<QString>(QStringLiteral("abcd")); });
    REQUIRE(gate.require(nullptr, QStringLiteral("进调机态")));
    // 20261011 ZJH 换到同一流程的另一份配方：保护段相同（锁在流程文件上）→ 还解着
    gate.retainCurrent();
    CHECK_FALSE(gate.locked());
    // 20261011 ZJH 换到另一个流程（另一把锁）→ 锁着
    REQUIRE(setProtection(&sol, QStringLiteral("efgh"), &strErr));
    gate.retainCurrent();
    CHECK(gate.locked());
    // 20261011 ZJH 再换回 A：A 的解锁已在上一次换型时作废（只留当前那把）→ 锁着
    sol.extra.insert(keyProtection(), protA);
    gate.retainCurrent();
    CHECK(gate.locked());
    // 20261011 ZJH 解了再换人：全清
    REQUIRE(gate.require(nullptr, QStringLiteral("进调机态")));
    gate.clear();
    CHECK(gate.locked());
}

TEST_CASE("Q2c 评审 F20 配方对比按被比的那份核锁：另一流程受保护的配方要它自己的口令；正在跑的没保护照样要") {
    vision::Solution solRunning = vision::Solution::makeEmpty(QStringLiteral("正在跑"));
    vision::Solution solOther = vision::Solution::makeEmpty(QStringLiteral("别的流程"));
    QString strErr;
    REQUIRE(setProtection(&solOther, QStringLiteral("other"), &strErr));
    SolutionGate gate(solRunning);
    int nAsked = 0;
    std::optional<QString> optNext = QStringLiteral("wrong");
    gate.setPasswordFn([&](QWidget*, const QString&, const QString&) {
        ++nAsked;
        return optNext;
    });
    CHECK(gate.require(nullptr, QStringLiteral("配方对比")));   // 20261011 ZJH 正在跑的没保护：不问
    CHECK(nAsked == 0);
    CHECK_FALSE(gate.requireOther(nullptr, solOther, QStringLiteral("配方对比")));   // 20261011 ZJH 被比的那份受保护：问它的口令，错了拒
    CHECK(nAsked == 1);
    optNext = QStringLiteral("other");
    CHECK(gate.requireOther(nullptr, solOther, QStringLiteral("配方对比")));
    CHECK(nAsked == 2);
    CHECK(gate.requireOther(nullptr, solOther, QStringLiteral("配方对比")));   // 20261011 ZJH 本会话记住了
    CHECK(nAsked == 2);
}
