// 20260915 ZJH M8-T1：本地用户表（见 UserStore.h 头注）
#include "UserStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QByteArray UserStore::pbkdf2(const QByteArray& baPassword, const QByteArray& baSalt, int nIterations, int nLength) {
    // 20260915 ZJH RFC 8018 §5.2：T_i = U_1 xor U_2 xor … xor U_c，U_1 = HMAC(P, S || INT(i))，U_j = HMAC(P, U_{j-1})。
    // 32 字节 = SHA-256 一块，nLength ≤ 32 时只要一块；更长就多算几块（本项目用不到，但按标准写全）
    QByteArray baOut;
    const int nBlocks = (nLength + 31) / 32;
    for (int i = 1; i <= nBlocks; ++i) {
        QByteArray baInt(4, '\0');
        baInt[0] = static_cast<char>((i >> 24) & 0xff); baInt[1] = static_cast<char>((i >> 16) & 0xff);
        baInt[2] = static_cast<char>((i >> 8) & 0xff);  baInt[3] = static_cast<char>(i & 0xff);
        QByteArray baU = QMessageAuthenticationCode::hash(baSalt + baInt, baPassword, QCryptographicHash::Sha256);
        QByteArray baT = baU;
        for (int j = 1; j < nIterations; ++j) {
            baU = QMessageAuthenticationCode::hash(baU, baPassword, QCryptographicHash::Sha256);
            for (int k = 0; k < baT.size(); ++k) baT[k] = static_cast<char>(baT[k] ^ baU[k]);
        }
        baOut += baT;
    }
    return baOut.left(nLength);
}

void UserStore::setPasswordOn(UserRecord& rec, const QString& strPassword) {
    QByteArray baSalt(16, '\0');
    for (int i = 0; i < baSalt.size(); ++i) baSalt[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    rec.nIterations = 10000;
    rec.strSaltHex = QString::fromLatin1(baSalt.toHex());
    rec.strHashHex = QString::fromLatin1(pbkdf2(strPassword.toUtf8(), baSalt, rec.nIterations).toHex());
}

UserRecord* UserStore::find(const QString& strName) {
    for (UserRecord& r : m_vecUsers) if (r.strName == strName) return &r;
    return nullptr;
}
const UserRecord* UserStore::find(const QString& strName) const {
    for (const UserRecord& r : m_vecUsers) if (r.strName == strName) return &r;
    return nullptr;
}

bool UserStore::contains(const QString& strName) const { return find(strName) != nullptr; }

int UserStore::adminCount() const {
    int n = 0;
    for (const UserRecord& r : m_vecUsers) if (r.role == Role::Admin) ++n;
    return n;
}

void UserStore::ensureDefaults() {
    if (!m_vecUsers.isEmpty()) return;
    QString strErr;
    addUser(QStringLiteral("admin"), Role::Admin, QStringLiteral("admin"), &strErr);
    addUser(QStringLiteral("engineer"), Role::Engineer, QStringLiteral("engineer"), &strErr);
    addUser(QStringLiteral("operator"), Role::Operator, QStringLiteral("operator"), &strErr);
}

bool UserStore::verify(const QString& strName, const QString& strPassword, Role* pRole) const {
    const UserRecord* pRec = find(strName);
    if (!pRec) return false;
    const QByteArray baSalt = QByteArray::fromHex(pRec->strSaltHex.toLatin1());
    const QByteArray baHash = pbkdf2(strPassword.toUtf8(), baSalt, pRec->nIterations);
    if (QString::fromLatin1(baHash.toHex()) != pRec->strHashHex) return false;
    if (pRole) *pRole = pRec->role;
    return true;
}

bool UserStore::addUser(const QString& strName, Role role, const QString& strPassword, QString* pErr) {
    const QString strTrim = strName.trimmed();
    if (strTrim.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "用户名不能为空"); return false; }
    if (contains(strTrim)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "已有这个用户：%1").arg(strTrim); return false; }
    if (strPassword.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "口令不能为空"); return false; }
    UserRecord rec;
    rec.strName = strTrim;
    rec.role = role;
    setPasswordOn(rec, strPassword);
    m_vecUsers.push_back(rec);
    return true;
}

bool UserStore::removeUser(const QString& strName, QString* pErr) {
    for (int i = 0; i < m_vecUsers.size(); ++i) {
        if (m_vecUsers[i].strName != strName) continue;
        if (m_vecUsers[i].role == Role::Admin && adminCount() <= 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "不能删最后一个管理员"); return false; }
        m_vecUsers.remove(i);
        return true;
    }
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName);
    return false;
}

bool UserStore::setRole(const QString& strName, Role role, QString* pErr) {
    UserRecord* pRec = find(strName);
    if (!pRec) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName); return false; }
    if (pRec->role == Role::Admin && role != Role::Admin && adminCount() <= 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "不能把最后一个管理员降级"); return false; }
    pRec->role = role;
    return true;
}

bool UserStore::setPassword(const QString& strName, const QString& strPassword, QString* pErr) {
    UserRecord* pRec = find(strName);
    if (!pRec) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName); return false; }
    if (strPassword.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "口令不能为空"); return false; }
    setPasswordOn(*pRec, strPassword);
    return true;
}

QJsonObject UserStore::toJson() const {
    QJsonArray arr;
    for (const UserRecord& r : m_vecUsers) {
        arr.push_back(QJsonObject{{QStringLiteral("name"), r.strName}, {QStringLiteral("role"), roleKey(r.role)},
                                  {QStringLiteral("salt"), r.strSaltHex}, {QStringLiteral("hash"), r.strHashHex},
                                  {QStringLiteral("iterations"), r.nIterations}});
    }
    return QJsonObject{{QStringLiteral("users"), arr}};
}

bool UserStore::fromJson(const QJsonObject& o, QString* pErr) {
    QVector<UserRecord> vec;
    for (const QJsonValue& v : o.value(QStringLiteral("users")).toArray()) {
        const QJsonObject u = v.toObject();
        UserRecord r;
        r.strName = u.value(QStringLiteral("name")).toString();
        if (r.strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("用户表里有一条没有名字"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        if (!roleFromKey(u.value(QStringLiteral("role")).toString(), &r.role)) { if (pErr) *pErr = QStringLiteral("用户 %1 的角色不认识").arg(r.strName); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        r.strSaltHex = u.value(QStringLiteral("salt")).toString();
        r.strHashHex = u.value(QStringLiteral("hash")).toString();
        r.nIterations = u.value(QStringLiteral("iterations")).toInt(10000);
        if (r.strSaltHex.isEmpty() || r.strHashHex.isEmpty()) { if (pErr) *pErr = QStringLiteral("用户 %1 没有口令哈希").arg(r.strName); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        vec.push_back(r);
    }
    m_vecUsers = vec;
    return true;
}

bool UserStore::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);
    if (!f.exists()) { m_vecUsers.clear(); return true; }
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("用户表打不开：%1").arg(strPath); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QStringLiteral("用户表不是合法 JSON：%1").arg(err.errorString()); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return fromJson(doc.object(), pErr);
}

bool UserStore::save(const QString& strPath, QString* pErr) const {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "用户表写不了：%1").arg(strPath); return false; }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

}
