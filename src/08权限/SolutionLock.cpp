// 20261011 ZJH Q2c-T11：方案保护（见头文件）
#include "SolutionLock.h"

#include "PasswordPolicy.h"   // kMinPasswordLength：与账户口令同一条下限
#include "Solution.h"
#include "UserStore.h"        // UserStore::pbkdf2：与账户口令同一个哈希

#include <QCoreApplication>
#include <QJsonValue>
#include <QRandomGenerator>
#include <algorithm>   // std::max
#include <cmath>       // std::floor

namespace quartz::ui {

namespace {
constexpr int  kIterations = 10000;      // 20261011 ZJH 迭代次数（同 UserStore）
constexpr int  kSaltBytes = 16;          // 20261011 ZJH 盐长
constexpr int  kHashBytes = 32;          // 20261011 ZJH 哈希长（SHA-256）
constexpr int  kMinIter = 1000;          // 20261011 ZJH 认的迭代次数下限（再少等于没哈希）
constexpr int  kMaxIter = 10000000;      // 20261011 ZJH 上限：一份改坏的文件不能把校验拖成几分钟
constexpr char kAlg[] = "pbkdf2-sha256"; // 20261011 ZJH 唯一认的算法名

// 20261011 ZJH 16 字节系统随机盐
QByteArray randomSalt() {
    QByteArray ba(kSaltBytes, '\0');
    for (int i = 0; i < ba.size(); ++i) ba[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return ba;
}
}   // namespace

QString keyProtection() { return QStringLiteral("protection"); }

QJsonObject makeProtection(const QString& strPassword) {
    const QByteArray baSalt = randomSalt();                                                         // 20261011 ZJH 新盐
    const QByteArray baHash = UserStore::pbkdf2(strPassword.toUtf8(), baSalt, kIterations, kHashBytes);
    QJsonObject o;
    o.insert(QStringLiteral("alg"), QLatin1String(kAlg));
    o.insert(QStringLiteral("iter"), kIterations);
    o.insert(QStringLiteral("salt"), QString::fromLatin1(baSalt.toBase64()));
    o.insert(QStringLiteral("hash"), QString::fromLatin1(baHash.toBase64()));
    return o;   // 20261011 ZJH 不含口令本身
}

bool verifyProtection(const QJsonObject& prot, const QString& strPassword) {
    if (prot.value(QStringLiteral("alg")).toString() != QLatin1String(kAlg)) return false;   // 20261011 ZJH 算法名不认
    const QJsonValue vIter = prot.value(QStringLiteral("iter"));
    if (!vIter.isDouble()) return false;                                                     // 20261011 ZJH 缺 / 不是数
    const double dIter = vIter.toDouble();
    if (dIter < kMinIter || dIter > kMaxIter || dIter != std::floor(dIter)) return false;    // 20261011 ZJH 离谱的不去算
    const QByteArray baSalt = QByteArray::fromBase64(prot.value(QStringLiteral("salt")).toString().toLatin1());
    const QByteArray baHash = QByteArray::fromBase64(prot.value(QStringLiteral("hash")).toString().toLatin1());
    if (baSalt.size() != kSaltBytes || baHash.size() != kHashBytes) return false;            // 20261011 ZJH 长度不对 = 改坏了
    const QByteArray baCalc = UserStore::pbkdf2(strPassword.toUtf8(), baSalt, static_cast<int>(dIter), kHashBytes);
    return constantTimeEquals(baCalc, baHash);                                               // 20261011 ZJH 常量时间比
}

bool constantTimeEquals(const QByteArray& a, const QByteArray& b, int* pnSteps) {
    const qsizetype n = std::max(a.size(), b.size());          // 20261011 ZJH 比到较长那段的末尾
    unsigned int nDiff = a.size() == b.size() ? 0u : 1u;       // 20261011 ZJH 长度不同先记一笔，但照样比完
    for (qsizetype i = 0; i < n; ++i) {
        const unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0u;
        const unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0u;
        nDiff |= static_cast<unsigned int>(ca ^ cb);           // 20261011 ZJH 只累计，不提前返回
    }
    if (pnSteps) *pnSteps = static_cast<int>(n);
    return nDiff == 0u;
}

bool isProtected(const vision::Solution& sol) {
    return sol.extra.contains(keyProtection());   // 20261011 ZJH 段在就算（形状坏了也算：宁可要口令）
}

QString protectionId(const vision::Solution& sol) {
    const QJsonValue v = sol.extra.value(keyProtection());
    if (!v.isObject()) return QString();                                     // 20261011 ZJH 没上锁 / 坏了
    return v.toObject().value(QStringLiteral("salt")).toString();           // 20261011 ZJH 按盐认锁
}

QString protectionPasswordProblem(const QString& strPassword, const QString& strConfirm) {
    if (strPassword != strConfirm) return QCoreApplication::translate("quartz::ui::SolutionLock", "两次输入的口令不一致");
    if (strPassword.trimmed().size() < kMinPasswordLength) {   // 20261011 ZJH 全是空白算没填
        return QCoreApplication::translate("quartz::ui::SolutionLock", "口令至少 %1 位").arg(kMinPasswordLength);
    }
    return QString();
}

bool setProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr) {
    if (!pSol) return false;
    const QString strWhy = protectionPasswordProblem(strPassword, strPassword);
    if (!strWhy.isEmpty()) {
        if (pErr) *pErr = strWhy;
        return false;
    }
    pSol->extra.insert(keyProtection(), makeProtection(strPassword));   // 20261011 ZJH 新盐新哈希（换口令也走这里：旧的解锁随盐作废）
    pSol->markDirty();
    return true;
}

bool clearProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr) {
    if (!pSol) return false;
    if (!isProtected(*pSol)) return true;   // 20261011 ZJH 本来就没锁
    const QJsonValue v = pSol->extra.value(keyProtection());
    if (!v.isObject() || !verifyProtection(v.toObject(), strPassword)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::SolutionLock", "口令不对");
        return false;
    }
    pSol->extra.remove(keyProtection());
    pSol->markDirty();
    return true;
}

}   // namespace quartz::ui
