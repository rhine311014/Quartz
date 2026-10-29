// 20260915 ZJH M8-T1：本地用户表（见 UserStore.h 头注）
#include "UserStore.h"

#include "Logger.h"   // 20260929 ZJH 规范审查 P0-1：备份没刷新时记警告
#include "SolutionLock.h"   // 20261029 ZJH 全仓审核 A4-8：constantTimeEquals（方案口令那份，同一个常量时间比较，不另抄一份）

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <QSaveFile>
#include <cmath>   // 20261029 ZJH 全仓审核 A4-8：std::floor（迭代次数必须是整数）

namespace quartz::ui {

namespace {

// 20261029 ZJH 全仓审核 A4-8：用户表认的迭代次数范围，与方案口令（SolutionLock.cpp 的 kMinIter / kMaxIter）同一口径。
// 下限：再少等于没哈希；上限：一份改坏的文件不能把登录拖成几分钟（登录在界面线程上算，卡住时停止按钮也按不下）
constexpr int kMinIterations = 1000;       // 20261029 ZJH 下限
constexpr int kMaxIterations = 10000000;   // 20261029 ZJH 上限（1000 万）

// 20260929 ZJH 规范审查 P0-1：原子写一份文件。QSaveFile 先写同目录的临时文件，commit 时才原子替换目标——
// 任何一步失败，目标文件原样不动。原写法 QFile + Truncate 是先把旧表截成 0 字节再写，写到一半断电就只剩半截
bool writeFileAtomically(const QString& strPath, const QByteArray& baData, QString* pErr) {
    QSaveFile f(strPath);   // 目标路径；临时文件由 QSaveFile 自己在同目录建
    // 20260929 ZJH 打不开：目录不可写、临时文件建不出
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "写不了 %1：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        return false;   // 目标没被碰过
    }
    // 20260929 ZJH 没写全：磁盘满之类。放弃临时文件，目标不动
    if (f.write(baData) != baData.size()) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "写 %1 没写全：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        f.cancelWriting();
        return false;
    }
    // 20260929 ZJH 替换失败：目标只读、被别的进程占着
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "替换 %1 失败：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        return false;
    }
    return true;   // 目标已是新内容
}

// 20260929 ZJH 把读不出的主文件改名留证：<主文件>.corrupt-<时间>，同一秒撞名就加序号。
// 返回改成的完整路径；改名失败返回空串（调用方据此决定不去覆盖它）
QString setAsideCorrupt(const QString& strPath) {
    const QString strBase = strPath + QStringLiteral(".corrupt-")
                            + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));   // 带时间，便于对日志
    QString strAside = strBase;   // 候选名字
    // 20260929 ZJH 最多试 100 个序号：同一秒恢复上百次不是正常现场，再撞就按改名失败处理
    for (int i = 2; QFile::exists(strAside) && i < 100; ++i) strAside = strBase + QStringLiteral("-%1").arg(i);
    if (QFile::exists(strAside)) return QString();                // 序号都占满了
    return QFile::rename(strPath, strAside) ? strAside : QString();   // 被占用时改名会失败
}

}   // namespace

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
    // 20261029 ZJH 全仓审核 A4-8：常量时间比较（同方案口令 verifyProtection）——按字节比到较长那段末尾、不在第一个不同处提前返回；
    // 原来 QString != 比十六进制串，耗时随相同前缀的长度变
    if (!constantTimeEquals(baHash, QByteArray::fromHex(pRec->strHashHex.toLatin1()))) return false;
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
        // 20261029 ZJH 全仓审核 A4-8：原来只做 toInt(10000)——写成 20 亿登录一按就在界面线程算二十亿次 HMAC，写成 0 / 负数退化成单次。
        // 缺这个键照旧按 10000（toJson 一直写它，缺了不算坏）；写了却不是 1000–1000 万的整数（含字符串、小数），按坏表处理——
        // 交给 bootstrap 既有的「主文件读坏 → 退到备份、坏文件改名留证」那条路
        const QJsonValue vIter = u.value(QStringLiteral("iterations"));   // 20261029 ZJH 写的迭代次数
        if (vIter.isUndefined()) {
            r.nIterations = 10000;   // 20261029 ZJH 缺键：同原缺省
        } else {
            const double dIter = vIter.toDouble(-1.0);   // 20261029 ZJH 不是数时得 -1，落进下面的越界
            // 20261029 ZJH 不是数 / 越界 / 不是整数：坏表
            if (!vIter.isDouble() || dIter < kMinIterations || dIter > kMaxIterations || dIter != std::floor(dIter)) {
                if (pErr) *pErr = QStringLiteral("用户 %1 的迭代次数不合法（要 %2–%3 的整数）").arg(r.strName).arg(kMinIterations).arg(kMaxIterations);   // 20261029 ZJH 只进日志（i18n: skip）
                return false;   // 20261029 ZJH 整张表不收
            }
            r.nIterations = static_cast<int>(dIter);   // 20261029 ZJH 合法：收下
        }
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
    // 20260929 ZJH 规范审查 P0-1：原写法 mkpath 与 write 的结果都不看、先截断再写、打开成功就一律返回 true——
    // 写到一半断电或磁盘满，盘上就是一份空的或半截的用户表，调用方还以为存好了。现在每一步都查，主文件原子替换
    const QString strDir = QFileInfo(strPath).absolutePath();   // 用户表所在目录
    // 20260929 ZJH 目录建不出（盘符不存在、没权限）：直接失败
    if (!QDir().mkpath(strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "用户表目录建不了：%1").arg(QDir::toNativeSeparators(strDir));
        return false;
    }
    const QByteArray baJson = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);   // 要落盘的整份内容
    if (!writeFileAtomically(strPath, baJson, pErr)) return false;   // 主文件没写成：旧表原样不动
    // 20260929 ZJH 主文件已是新内容，再刷新备份（bootstrap 读坏主文件时退到它）。备份写不成不算失败——
    // 主文件是好的，下次存成功时会再刷新；只记一条警告，现场翻日志看得到
    QString strBakErr;   // 备份写失败的原因
    if (!writeFileAtomically(backupPathOf(strPath), baJson, &strBakErr)) {
        QZ_LOGW("UserStore", QStringLiteral("用户表备份没刷新：%1").arg(strBakErr));
    }
    return true;   // 主文件已落盘
}

QString UserStore::backupPathOf(const QString& strPath) {
    return strPath + QStringLiteral(".bak");   // 与主文件同目录，改名 / 删除时一眼看得出是一对
}

UserStore::BootResult UserStore::bootstrap(UserStore& store, const QString& strPath, QString* pDetail) {
    // 20260929 ZJH 规范审查 P0-1（安全）：原来组合根是「读失败 → 表空 → 建 admin/admin 并写回」——断电截断、磁盘坏块、
    // 杀毒软件隔离都会让下次启动把全部账户重置成公开口令，还顺手把坏文件这个证据盖掉。用户 09-29 裁定：
    //   · 主文件与备份都不存在（首次上线）才建缺省账户；
    //   · 主文件读不出或不见了 → 退到备份；坏的主文件改名留证，再按备份重写主文件；
    //   · 两份都读不出 → 表保持为空（谁也登不上，产线照常以操作员运行）、不动任何文件，由组合根报警。
    //     要重置只能由管理员手工删掉两份文件（src/08权限/README.md「用户表损坏」）
    const QString strBak = backupPathOf(strPath);   // 备份路径
    const bool bHasMain = QFile::exists(strPath);   // 主文件在不在
    const bool bHasBak = QFile::exists(strBak);     // 备份在不在
    store.m_vecUsers.clear();                        // 从空表起步：读不出就保持为空

    // 20260929 ZJH 两份都不存在：首次上线，建三个缺省账户（口令同名，登录后 PasswordPolicy 会催着改）
    if (!bHasMain && !bHasBak) {
        store.ensureDefaults();
        QString strErr;   // 落盘失败的原因
        if (!store.save(strPath, &strErr) && pDetail) *pDetail = QStringLiteral("缺省用户表没能落盘：%1").arg(strErr);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        return BootResult::CreatedDefaults;
    }

    // 20260929 ZJH 先读主文件：读得出且至少有一个用户才算好——界面上删不到零个管理员，空表只能是被改坏的
    QString strMainWhy;   // 主文件为什么不能用
    if (bHasMain) {
        UserStore mainTable;   // 先读进临时表，读好了再交出去；读一半失败不会留下半张表
        if (!mainTable.load(strPath, &strMainWhy)) {
            // 20260929 ZJH 读不出：原因已由 load 写进 strMainWhy
        } else if (mainTable.m_vecUsers.isEmpty()) {
            strMainWhy = QStringLiteral("用户表里一个用户都没有");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        } else {
            store.m_vecUsers = mainTable.m_vecUsers;
            return BootResult::Loaded;   // 正常路径
        }
    } else {
        strMainWhy = QStringLiteral("主文件不存在");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    }

    // 20260929 ZJH 主文件不能用，退到备份（上一次存成功时写的那份）
    QString strBakWhy;   // 备份为什么不能用
    if (bHasBak) {
        UserStore bakTable;   // 备份同样先读进临时表
        if (!bakTable.load(strBak, &strBakWhy)) {
            // 20260929 ZJH 读不出：原因已由 load 写进 strBakWhy
        } else if (bakTable.m_vecUsers.isEmpty()) {
            strBakWhy = QStringLiteral("备份里一个用户都没有");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        } else {
            store.m_vecUsers = bakTable.m_vecUsers;
            QString strNote;   // 交给组合根的说明
            if (!bHasMain) {
                // 20260929 ZJH 主文件不见了：按备份重写一份
                QString strErr;   // 重写失败的原因
                strNote = store.save(strPath, &strErr)
                              ? QStringLiteral("主文件不存在，已按备份恢复并重写")   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                              : QStringLiteral("主文件不存在，已按备份恢复，但重写失败：%1").arg(strErr);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
            } else {
                // 20260929 ZJH 主文件坏了：先改名留证再重写。改名失败（被占用）就不重写——宁可下次启动再从备份恢复，
                // 也不拿好表把唯一的证据盖掉
                const QString strAside = setAsideCorrupt(strPath);   // 坏文件改成的名字
                if (strAside.isEmpty()) {
                    strNote = QStringLiteral("主文件读不出（%1），已按备份恢复；坏文件改名失败，原样留着、主文件没重写").arg(strMainWhy);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                } else {
                    QString strErr;   // 重写失败的原因
                    const bool bSaved = store.save(strPath, &strErr);   // 主文件与备份一起刷新
                    strNote = QStringLiteral("主文件读不出（%1），已按备份恢复；坏文件已改名为 %2%3")   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                                  .arg(strMainWhy, QDir::toNativeSeparators(strAside),
                                       bSaved ? QString() : QStringLiteral("；但重写主文件失败：%1").arg(strErr));   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                }
            }
            if (pDetail) *pDetail = strNote;
            return BootResult::RecoveredFromBackup;
        }
    } else {
        strBakWhy = QStringLiteral("备份不存在");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    }

    // 20260929 ZJH 两份都不能用：表保持为空，文件一个不动（留给管理员查），由组合根报警
    if (pDetail) *pDetail = QStringLiteral("主文件：%1；备份：%2").arg(strMainWhy, strBakWhy);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    return BootResult::Corrupt;
}

}
