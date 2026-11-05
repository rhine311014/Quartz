#pragma once
// 20260915 ZJH M8-T1：本地用户表。总体计划写的是 SQLite + PBKDF2；本机 Qt 只配了 Core/Gui/Widgets/OpenGL（没有 Sql），
// 先落 JSON 文件（config/users.json），口令用 PBKDF2-HMAC-SHA256（QMessageAuthenticationCode 自己迭代，不引 Network）。
// 文件里只有盐与哈希，没有明文。三条不许破的规则：不能删最后一个管理员、不能把最后一个管理员降级、用户名唯一。
// 缺省账户（主文件与备份 users.json.bak **都不存在**时才建，见 bootstrap）：admin / engineer / operator，
// 口令与用户名相同——**首次上线必须改**，用户管理里有入口
#include "Role.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 用户表里的一条：用户名、角色与口令哈希，不存明文
struct UserRecord {
    QString strName;  // 20261031 ZJH 用户名（区分大小写）
    Role    role = Role::Operator;  // 20261031 ZJH 角色，缺省操作员
    QString strSaltHex;             // 20261031 ZJH 盐的十六进制串
    QString strHashHex;             // 20261031 ZJH PBKDF2 哈希的十六进制串
    int     nIterations = 10000;    // 20261031 ZJH 迭代次数，缺省 10000，文件里只认 1000 到 1000 万
};

// 20261031 ZJH 本地用户表：读写用户表文件、核口令、增删改用户，守住最后一个管理员
class UserStore {
public:
    bool load(const QString& strPath, QString* pErr);         // 文件不存在 → 空表、返回 true；坏文件 → false
    bool save(const QString& strPath, QString* pErr) const;   // 目录不存在会建；原子替换，失败时旧表原样不动；成功后刷新备份
    void ensureDefaults();                                    // 空表时建三个缺省账户（口令 = 用户名）

    // 20260929 ZJH 规范审查 P0-1：启动时读用户表的四种结局，组合根据此决定记什么日志、报不报警（见 bootstrap）
    enum class BootResult {
        Loaded,                // 主文件读好了
        CreatedDefaults,       // 主文件与备份都不存在（首次上线）：建了三个缺省账户并落盘
        RecoveredFromBackup,   // 主文件读不出或不见了，备份是好的：按备份恢复，坏的主文件改名留证
        Corrupt,               // 主文件与备份都读不出：不建缺省账户、不动文件，表保持为空（谁也登不上，只剩操作员）
    };
    // 20260929 ZJH 启动读表。pDetail 交回给人看的说明（哪一份、为什么读不出，坏文件改名成了什么），可为空
    static BootResult bootstrap(UserStore& store, const QString& strPath, QString* pDetail);
    // 20260929 ZJH 备份文件路径 = 主文件路径 + ".bak"。save 成功后刷新它，bootstrap 读坏主文件时退到它
    static QString backupPathOf(const QString& strPath);

    bool verify(const QString& strName, const QString& strPassword, Role* pRole) const;  // 20261031 ZJH 核口令，对了交回角色（pRole 可为空）
    bool addUser(const QString& strName, Role role, const QString& strPassword, QString* pErr);  // 20261031 ZJH 加用户：名字去空白后不空、不重名，口令不空
    bool removeUser(const QString& strName, QString* pErr);  // 20261031 ZJH 删用户，最后一个管理员不许删
    bool setRole(const QString& strName, Role role, QString* pErr);                      // 20261031 ZJH 改角色，最后一个管理员不许降级
    bool setPassword(const QString& strName, const QString& strPassword, QString* pErr);         // 20261031 ZJH 换口令（新盐重算），口令不能空
    bool contains(const QString& strName) const;             // 20261031 ZJH 有没有这个用户名（精确比）
    int  adminCount() const;  // 20261031 ZJH 管理员个数
    const QVector<UserRecord>& users() const { return m_vecUsers; }  // 20261031 ZJH 全部用户（只读），登录框与用户管理列出来用

    QJsonObject toJson() const;  // 20261031 ZJH 整表转 JSON，即存盘格式
    bool        fromJson(const QJsonObject& o, QString* pErr);       // 20261031 ZJH 从 JSON 读整表，坏一条整张不收

    // 20260915 ZJH PBKDF2-HMAC-SHA256：口令 + 盐 迭代 nIterations 次，取 32 字节。公开出来是为了让用例钉住"同口令同盐同结果、
    // 不同盐不同结果"这两条——口令存储最怕的就是有人把它改成一次哈希
    static QByteArray pbkdf2(const QByteArray& baPassword, const QByteArray& baSalt, int nIterations, int nLength = 32);

private:
    UserRecord* find(const QString& strName);  // 20261031 ZJH 按名找记录，没有给空指针
    const UserRecord* find(const QString& strName) const;  // 20261031 ZJH 只读版本
    static void setPasswordOn(UserRecord& rec, const QString& strPassword);  // 20261031 ZJH 给一条记录换新盐并重算哈希

    QVector<UserRecord> m_vecUsers;                        // 20261031 ZJH 全部用户记录
};

}
