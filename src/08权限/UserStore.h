#pragma once
// 20260915 ZJH M8-T1：本地用户表。总体计划写的是 SQLite + PBKDF2；本机 Qt 只配了 Core/Gui/Widgets/OpenGL（没有 Sql），
// 先落 JSON 文件（config/users.json），口令用 PBKDF2-HMAC-SHA256（QMessageAuthenticationCode 自己迭代，不引 Network）。
// 文件里只有盐与哈希，没有明文。三条不许破的规则：不能删最后一个管理员、不能把最后一个管理员降级、用户名唯一。
// 缺省账户（文件不存在时建）：admin / engineer / operator，口令与用户名相同——**首次上线必须改**，用户管理里有入口
#include "Role.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

struct UserRecord {
    QString strName;
    Role    role = Role::Operator;
    QString strSaltHex;
    QString strHashHex;
    int     nIterations = 10000;
};

class UserStore {
public:
    bool load(const QString& strPath, QString* pErr);         // 文件不存在 → 空表、返回 true；坏文件 → false
    bool save(const QString& strPath, QString* pErr) const;   // 目录不存在会建
    void ensureDefaults();                                    // 空表时建三个缺省账户（口令 = 用户名）

    bool verify(const QString& strName, const QString& strPassword, Role* pRole) const;
    bool addUser(const QString& strName, Role role, const QString& strPassword, QString* pErr);
    bool removeUser(const QString& strName, QString* pErr);
    bool setRole(const QString& strName, Role role, QString* pErr);
    bool setPassword(const QString& strName, const QString& strPassword, QString* pErr);
    bool contains(const QString& strName) const;
    int  adminCount() const;
    const QVector<UserRecord>& users() const { return m_vecUsers; }

    QJsonObject toJson() const;
    bool        fromJson(const QJsonObject& o, QString* pErr);

    // 20260915 ZJH PBKDF2-HMAC-SHA256：口令 + 盐 迭代 nIterations 次，取 32 字节。公开出来是为了让用例钉住"同口令同盐同结果、
    // 不同盐不同结果"这两条——口令存储最怕的就是有人把它改成一次哈希
    static QByteArray pbkdf2(const QByteArray& baPassword, const QByteArray& baSalt, int nIterations, int nLength = 32);

private:
    UserRecord* find(const QString& strName);
    const UserRecord* find(const QString& strName) const;
    static void setPasswordOn(UserRecord& rec, const QString& strPassword);

    QVector<UserRecord> m_vecUsers;
};

}
