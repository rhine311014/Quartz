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
        // 20261031 ZJH 交回原因：路径按系统分隔符写，附上系统给的错误说明
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "写不了 %1：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        return false;   // 目标没被碰过
    }
    // 20260929 ZJH 没写全：磁盘满之类。放弃临时文件，目标不动
    if (f.write(baData) != baData.size()) {
        // 20261031 ZJH 交回没写全的原因
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "写 %1 没写全：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        f.cancelWriting();  // 20261031 ZJH 取消写入：临时文件不会被提交
        return false;       // 20261031 ZJH 写失败，目标文件原样不动
    }
    // 20260929 ZJH 替换失败：目标只读、被别的进程占着
    if (!f.commit()) {
        // 20261031 ZJH 交回替换失败的原因
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "替换 %1 失败：%2").arg(QDir::toNativeSeparators(strPath), f.errorString());
        return false;  // 20261031 ZJH 替换没成，目标还是旧内容
    }
    return true;   // 目标已是新内容
}

// 20260929 ZJH 把读不出的主文件改名留证：<主文件>.corrupt-<时间>，同一秒撞名就加序号。
// 返回改成的完整路径；改名失败返回空串（调用方据此决定不去覆盖它）
QString setAsideCorrupt(const QString& strPath) {
    // 20261031 ZJH 基本名：主文件完整路径后加 .corrupt- 与到秒的时间
    const QString strBase = strPath + QStringLiteral(".corrupt-")
                            + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));   // 带时间，便于对日志
    QString strAside = strBase;   // 候选名字
    // 20260929 ZJH 最多试 100 个序号：同一秒恢复上百次不是正常现场，再撞就按改名失败处理
    for (int i = 2; QFile::exists(strAside) && i < 100; ++i) strAside = strBase + QStringLiteral("-%1").arg(i);
    if (QFile::exists(strAside)) return QString();                // 序号都占满了
    return QFile::rename(strPath, strAside) ? strAside : QString();   // 被占用时改名会失败
}

}   // namespace

// 20261031 ZJH PBKDF2-HMAC-SHA256：口令加盐迭代 nIterations 次，交回 nLength 字节
QByteArray UserStore::pbkdf2(const QByteArray& baPassword, const QByteArray& baSalt, int nIterations, int nLength) {
    // 20260915 ZJH RFC 8018 §5.2：T_i = U_1 xor U_2 xor … xor U_c，U_1 = HMAC(P, S || INT(i))，U_j = HMAC(P, U_{j-1})。
    // 32 字节 = SHA-256 一块，nLength ≤ 32 时只要一块；更长就多算几块（本项目用不到，但按标准写全）
    QByteArray baOut;
    const int nBlocks = (nLength + 31) / 32;  // 20261031 ZJH 要算几块：每块 32 字节，向上取整
    // 20261031 ZJH 逐块算，块号从 1 起
    for (int i = 1; i <= nBlocks; ++i) {
        QByteArray baInt(4, '\0');            // 20261031 ZJH 块号的 4 字节大端编码，即公式里的 INT(i)
        // 20261031 ZJH 大端写入块号：高字节在前
        baInt[0] = static_cast<char>((i >> 24) & 0xff); baInt[1] = static_cast<char>((i >> 16) & 0xff);
        baInt[2] = static_cast<char>((i >> 8) & 0xff);  baInt[3] = static_cast<char>(i & 0xff);  // 20261031 ZJH 再写低两字节
        // 20261031 ZJH U_1 = HMAC(口令, 盐拼块号)，口令作 HMAC 的密钥
        QByteArray baU = QMessageAuthenticationCode::hash(baSalt + baInt, baPassword, QCryptographicHash::Sha256);
        QByteArray baT = baU;  // 20261031 ZJH T 从 U_1 起，后面逐次异或进来
        // 20261031 ZJH 再做 nIterations 减 1 轮，连同 U_1 共 nIterations 个 U
        for (int j = 1; j < nIterations; ++j) {
            baU = QMessageAuthenticationCode::hash(baU, baPassword, QCryptographicHash::Sha256);  // 20261031 ZJH 上一个 U 再做一次 HMAC
            for (int k = 0; k < baT.size(); ++k) baT[k] = static_cast<char>(baT[k] ^ baU[k]);     // 20261031 ZJH 逐字节异或进 T
        }
        baOut += baT;  // 20261031 ZJH 这一块接到输出后面
    }
    return baOut.left(nLength);  // 20261031 ZJH 多算的尾巴截掉，正好 nLength 字节
}

// 20261031 ZJH 给一条记录换口令：新随机盐、10000 次迭代，盐与哈希按十六进制存，不存明文
void UserStore::setPasswordOn(UserRecord& rec, const QString& strPassword) {
    QByteArray baSalt(16, '\0');  // 20261031 ZJH 16 字节盐，先全零
    // 20261031 ZJH 逐字节填系统安全随机数，每次换口令都换盐
    for (int i = 0; i < baSalt.size(); ++i) baSalt[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    rec.nIterations = 10000;      // 20261031 ZJH 新口令一律按 10000 次算
    rec.strSaltHex = QString::fromLatin1(baSalt.toHex());  // 20261031 ZJH 盐转十六进制存
    // 20261031 ZJH 口令按 UTF-8 编码做 PBKDF2，哈希转十六进制存，明文不落地
    rec.strHashHex = QString::fromLatin1(pbkdf2(strPassword.toUtf8(), baSalt, rec.nIterations).toHex());
}

// 20261031 ZJH 按用户名找记录（精确比，区分大小写），没有给空指针
UserRecord* UserStore::find(const QString& strName) {
    for (UserRecord& r : m_vecUsers) if (r.strName == strName) return &r;  // 20261031 ZJH 线性找第一个同名的
    return nullptr;  // 20261031 ZJH 没这个用户
}
// 20261031 ZJH 只读版本，同上
const UserRecord* UserStore::find(const QString& strName) const {
    for (const UserRecord& r : m_vecUsers) if (r.strName == strName) return &r;  // 20261031 ZJH 同上，线性找
    return nullptr;  // 20261031 ZJH 没这个用户
}

bool UserStore::contains(const QString& strName) const { return find(strName) != nullptr; }  // 20261031 ZJH 有没有这个用户名（精确比）

// 20261031 ZJH 管理员个数：删人、降级前用它守住最后一个管理员
int UserStore::adminCount() const {
    int n = 0;  // 20261031 ZJH 已数到的管理员个数
    for (const UserRecord& r : m_vecUsers) if (r.role == Role::Admin) ++n;  // 20261031 ZJH 只数管理员
    return n;   // 20261031 ZJH 交回个数
}

// 20261031 ZJH 表空时建三个出厂账户，口令与用户名相同，登录后会催着改（可选稍后）
void UserStore::ensureDefaults() {
    if (!m_vecUsers.isEmpty()) return;  // 20261031 ZJH 已有用户：什么都不建
    QString strErr;                     // 20261031 ZJH 空表里加这三个不会失败，说明不看
    addUser(QStringLiteral("admin"), Role::Admin, QStringLiteral("admin"), &strErr);  // 20261031 ZJH 管理员，口令同名
    addUser(QStringLiteral("engineer"), Role::Engineer, QStringLiteral("engineer"), &strErr);  // 20261031 ZJH 工程师，口令同名
    addUser(QStringLiteral("operator"), Role::Operator, QStringLiteral("operator"), &strErr);  // 20261031 ZJH 操作员，口令同名
}

// 20261031 ZJH 核口令：有这个用户且哈希对得上才返回真，并交回他的角色
bool UserStore::verify(const QString& strName, const QString& strPassword, Role* pRole) const {
    const UserRecord* pRec = find(strName);  // 20261031 ZJH 按名找（精确比）
    if (!pRec) return false;                 // 20261031 ZJH 没这个用户
    const QByteArray baSalt = QByteArray::fromHex(pRec->strSaltHex.toLatin1());  // 20261031 ZJH 解回他的盐
    const QByteArray baHash = pbkdf2(strPassword.toUtf8(), baSalt, pRec->nIterations);  // 20261031 ZJH 按他存的迭代次数算输入口令的哈希
    // 20261029 ZJH 全仓审核 A4-8：常量时间比较（同方案口令 verifyProtection）——按字节比到较长那段末尾、不在第一个不同处提前返回；
    // 原来 QString != 比十六进制串，耗时随相同前缀的长度变
    if (!constantTimeEquals(baHash, QByteArray::fromHex(pRec->strHashHex.toLatin1()))) return false;
    if (pRole) *pRole = pRec->role;  // 20261031 ZJH 调用方要角色才写
    return true;                     // 20261031 ZJH 口令对
}

// 20261031 ZJH 加用户：名字去首尾空白后不能空、不能重名，口令不能空。只改内存，存盘由调用方做
bool UserStore::addUser(const QString& strName, Role role, const QString& strPassword, QString* pErr) {
    const QString strTrim = strName.trimmed();  // 20261031 ZJH 名字去首尾空白再用
    // 20261031 ZJH 名字为空：拒
    if (strTrim.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "用户名不能为空"); return false; }
    // 20261031 ZJH 重名：拒
    if (contains(strTrim)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "已有这个用户：%1").arg(strTrim); return false; }
    // 20261031 ZJH 口令为空：拒
    if (strPassword.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "口令不能为空"); return false; }
    UserRecord rec;  // 20261031 ZJH 新记录
    rec.strName = strTrim;  // 20261031 ZJH 存去空白后的名字
    rec.role = role;        // 20261031 ZJH 调用方选的角色
    setPasswordOn(rec, strPassword);  // 20261031 ZJH 生成盐与哈希
    m_vecUsers.push_back(rec);        // 20261031 ZJH 追加到表尾
    return true;                      // 20261031 ZJH 加好了
}

// 20261031 ZJH 删用户：最后一个管理员不许删，没这个人也报错
bool UserStore::removeUser(const QString& strName, QString* pErr) {
    // 20261031 ZJH 按下标找这个人，找到就在循环里处理并返回
    for (int i = 0; i < m_vecUsers.size(); ++i) {
        if (m_vecUsers[i].strName != strName) continue;  // 20261031 ZJH 不是他，看下一条
        // 20261031 ZJH 他是唯一的管理员：拒删
        if (m_vecUsers[i].role == Role::Admin && adminCount() <= 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "不能删最后一个管理员"); return false; }
        m_vecUsers.remove(i);  // 20261031 ZJH 从表里删掉
        return true;           // 20261031 ZJH 删好了
    }
    // 20261031 ZJH 找遍了也没有这个人
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName);
    return false;              // 20261031 ZJH 没删
}

// 20261031 ZJH 改角色：最后一个管理员不许降级。只改内存，存盘由调用方做
bool UserStore::setRole(const QString& strName, Role role, QString* pErr) {
    UserRecord* pRec = find(strName);  // 20261031 ZJH 找这个人
    // 20261031 ZJH 没这个人：拒
    if (!pRec) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName); return false; }
    // 20261031 ZJH 唯一的管理员要改成别的角色：拒
    if (pRec->role == Role::Admin && role != Role::Admin && adminCount() <= 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "不能把最后一个管理员降级"); return false; }
    pRec->role = role;                 // 20261031 ZJH 换角色
    return true;                       // 20261031 ZJH 改好了
}

// 20261031 ZJH 改口令：换新盐重算哈希，口令不能空。只改内存，存盘由调用方做
bool UserStore::setPassword(const QString& strName, const QString& strPassword, QString* pErr) {
    UserRecord* pRec = find(strName);  // 20261031 ZJH 找这个人
    // 20261031 ZJH 没这个人：拒
    if (!pRec) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "没有这个用户：%1").arg(strName); return false; }
    // 20261031 ZJH 口令为空：拒
    if (strPassword.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "口令不能为空"); return false; }
    setPasswordOn(*pRec, strPassword);  // 20261031 ZJH 新盐新哈希
    return true;                        // 20261031 ZJH 改好了
}

// 20261031 ZJH 整张表转 JSON：每个用户写名字、角色键、盐、哈希、迭代次数
QJsonObject UserStore::toJson() const {
    QJsonArray arr;  // 20261031 ZJH 用户数组
    // 20261031 ZJH 每个用户一个对象
    for (const UserRecord& r : m_vecUsers) {
        // 20261031 ZJH 键名与 fromJson 读的一一对应
        arr.push_back(QJsonObject{{QStringLiteral("name"), r.strName}, {QStringLiteral("role"), roleKey(r.role)},
                                  {QStringLiteral("salt"), r.strSaltHex}, {QStringLiteral("hash"), r.strHashHex},
                                  {QStringLiteral("iterations"), r.nIterations}});
    }
    return QJsonObject{{QStringLiteral("users"), arr}};  // 20261031 ZJH 顶层只有 users 一个键
}

// 20261031 ZJH 从 JSON 读整张表：先读进临时表，有一条坏的整张不收、原表不动
bool UserStore::fromJson(const QJsonObject& o, QString* pErr) {
    QVector<UserRecord> vec;  // 20261031 ZJH 临时表，全读好才换上
    // 20261031 ZJH 逐条读 users 数组，没这个键时读成空表
    for (const QJsonValue& v : o.value(QStringLiteral("users")).toArray()) {
        const QJsonObject u = v.toObject();  // 20261031 ZJH 这一条，不是对象时读成空对象
        UserRecord r;                        // 20261031 ZJH 这一条的记录
        r.strName = u.value(QStringLiteral("name")).toString();  // 20261031 ZJH 名字，缺了是空串，下一行拒
        if (r.strName.isEmpty()) { if (pErr) *pErr = QStringLiteral("用户表里有一条没有名字"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        if (!roleFromKey(u.value(QStringLiteral("role")).toString(), &r.role)) { if (pErr) *pErr = QStringLiteral("用户 %1 的角色不认识").arg(r.strName); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        r.strSaltHex = u.value(QStringLiteral("salt")).toString();  // 20261031 ZJH 盐（十六进制）
        r.strHashHex = u.value(QStringLiteral("hash")).toString();  // 20261031 ZJH 哈希（十六进制）
        // 20261029 ZJH 全仓审核 A4-8：原来只做 toInt(10000)——写成 20 亿登录一按就在界面线程算二十亿次 HMAC，写成 0 / 负数退化成单次。
        // 缺这个键照旧按 10000（toJson 一直写它，缺了不算坏）；写了却不是 1000–1000 万的整数（含字符串、小数），按坏表处理——
        // 交给 bootstrap 既有的「主文件读坏 → 退到备份、坏文件改名留证」那条路
        const QJsonValue vIter = u.value(QStringLiteral("iterations"));   // 20261029 ZJH 写的迭代次数
        // 20261031 ZJH 键不存在才算没写，写成 null 照样按坏表处理
        if (vIter.isUndefined()) {
            r.nIterations = 10000;   // 20261029 ZJH 缺键：同原缺省
        } else {                     // 20261031 ZJH 写了：必须是范围内的整数
            const double dIter = vIter.toDouble(-1.0);   // 20261029 ZJH 不是数时得 -1，落进下面的越界
            // 20261029 ZJH 不是数 / 越界 / 不是整数：坏表
            if (!vIter.isDouble() || dIter < kMinIterations || dIter > kMaxIterations || dIter != std::floor(dIter)) {
                if (pErr) *pErr = QStringLiteral("用户 %1 的迭代次数不合法（要 %2–%3 的整数）").arg(r.strName).arg(kMinIterations).arg(kMaxIterations);   // 20261029 ZJH 只进日志（i18n: skip）
                return false;   // 20261029 ZJH 整张表不收
            }
            r.nIterations = static_cast<int>(dIter);   // 20261029 ZJH 合法：收下
        }
        if (r.strSaltHex.isEmpty() || r.strHashHex.isEmpty()) { if (pErr) *pErr = QStringLiteral("用户 %1 没有口令哈希").arg(r.strName); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
        vec.push_back(r);  // 20261031 ZJH 这一条收下
    }
    m_vecUsers = vec;      // 20261031 ZJH 全读好了，整张换上
    return true;           // 20261031 ZJH 读好了
}

// 20261031 ZJH 从文件读表：文件不存在时清空并返回真，打不开、不是合法 JSON 或有坏记录返回假
bool UserStore::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);  // 20261031 ZJH 用户表文件
    if (!f.exists()) { m_vecUsers.clear(); return true; }  // 20261031 ZJH 不存在：空表，不算错
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("用户表打不开：%1").arg(strPath); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    QJsonParseError err;  // 20261031 ZJH 接解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);  // 20261031 ZJH 整份读进来解析
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QStringLiteral("用户表不是合法 JSON：%1").arg(err.errorString()); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return fromJson(doc.object(), pErr);  // 20261031 ZJH 逐条读，坏一条整张不收
}

// 20261031 ZJH 存盘：建目录、原子写主文件，成功后再刷新备份。只要主文件写成就返回真
bool UserStore::save(const QString& strPath, QString* pErr) const {
    // 20260929 ZJH 规范审查 P0-1：原写法 mkpath 与 write 的结果都不看、先截断再写、打开成功就一律返回 true——
    // 写到一半断电或磁盘满，盘上就是一份空的或半截的用户表，调用方还以为存好了。现在每一步都查，主文件原子替换
    const QString strDir = QFileInfo(strPath).absolutePath();   // 用户表所在目录
    // 20260929 ZJH 目录建不出（盘符不存在、没权限）：直接失败
    if (!QDir().mkpath(strDir)) {
        // 20261031 ZJH 交回原因，路径按系统分隔符写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::UserStore", "用户表目录建不了：%1").arg(QDir::toNativeSeparators(strDir));
        return false;  // 20261031 ZJH 目录都没有，存不了
    }
    const QByteArray baJson = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);   // 要落盘的整份内容
    if (!writeFileAtomically(strPath, baJson, pErr)) return false;   // 主文件没写成：旧表原样不动
    // 20260929 ZJH 主文件已是新内容，再刷新备份（bootstrap 读坏主文件时退到它）。备份写不成不算失败——
    // 主文件是好的，下次存成功时会再刷新；只记一条警告，现场翻日志看得到
    QString strBakErr;   // 备份写失败的原因
    // 20261031 ZJH 备份同样原子写，用同一份内容
    if (!writeFileAtomically(backupPathOf(strPath), baJson, &strBakErr)) {
        QZ_LOGW("UserStore", QStringLiteral("用户表备份没刷新：%1").arg(strBakErr));  // 20261031 ZJH 带上原因记一条警告
    }
    return true;   // 主文件已落盘
}

// 20261031 ZJH 备份路径：主文件路径后加 .bak
QString UserStore::backupPathOf(const QString& strPath) {
    return strPath + QStringLiteral(".bak");   // 与主文件同目录，改名 / 删除时一眼看得出是一对
}

// 20261031 ZJH 启动读用户表：主文件好就用，坏了退到备份，两份都没有才建出厂账户，两份都不能用则保持空表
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
        store.ensureDefaults();  // 20261031 ZJH 表刚清空，三个账户必定建上
        QString strErr;   // 落盘失败的原因
        if (!store.save(strPath, &strErr) && pDetail) *pDetail = QStringLiteral("缺省用户表没能落盘：%1").arg(strErr);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        return BootResult::CreatedDefaults;  // 20261031 ZJH 首次上线（落盘失败时 pDetail 里有说明）
    }

    // 20260929 ZJH 先读主文件：读得出且至少有一个用户才算好——界面上删不到零个管理员，空表只能是被改坏的
    QString strMainWhy;   // 主文件为什么不能用
    // 20261031 ZJH 主文件存在才去读，不在就记下原因
    if (bHasMain) {
        UserStore mainTable;   // 先读进临时表，读好了再交出去；读一半失败不会留下半张表
        // 20261031 ZJH 读主文件，分读不出、读出空表、读好三种
        if (!mainTable.load(strPath, &strMainWhy)) {
            // 20260929 ZJH 读不出：原因已由 load 写进 strMainWhy
        } else if (mainTable.m_vecUsers.isEmpty()) {
            strMainWhy = QStringLiteral("用户表里一个用户都没有");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        } else {  // 20261031 ZJH 读好且至少有一个用户
            store.m_vecUsers = mainTable.m_vecUsers;      // 20261031 ZJH 整张交出去
            return BootResult::Loaded;   // 正常路径
        }
    } else {  // 20261031 ZJH 主文件不在
        strMainWhy = QStringLiteral("主文件不存在");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    }

    // 20260929 ZJH 主文件不能用，退到备份（上一次存成功时写的那份）
    QString strBakWhy;   // 备份为什么不能用
    // 20261031 ZJH 备份存在才去读，不在就记下原因
    if (bHasBak) {
        UserStore bakTable;   // 备份同样先读进临时表
        // 20261031 ZJH 读备份，同样分读不出、读出空表、读好三种
        if (!bakTable.load(strBak, &strBakWhy)) {
            // 20260929 ZJH 读不出：原因已由 load 写进 strBakWhy
        } else if (bakTable.m_vecUsers.isEmpty()) {
            strBakWhy = QStringLiteral("备份里一个用户都没有");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
        } else {               // 20261031 ZJH 备份读好且至少有一个用户
            store.m_vecUsers = bakTable.m_vecUsers;     // 20261031 ZJH 按备份恢复内存里的表
            QString strNote;   // 交给组合根的说明
            // 20261031 ZJH 主文件是不见了还是坏了，分开处理
            if (!bHasMain) {
                // 20260929 ZJH 主文件不见了：按备份重写一份
                QString strErr;   // 重写失败的原因
                strNote = store.save(strPath, &strErr)               // 20261031 ZJH 重写主文件，备份也一并刷新
                              ? QStringLiteral("主文件不存在，已按备份恢复并重写")   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                              : QStringLiteral("主文件不存在，已按备份恢复，但重写失败：%1").arg(strErr);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
            } else {  // 20261031 ZJH 主文件在，但读不出或是空表
                // 20260929 ZJH 主文件坏了：先改名留证再重写。改名失败（被占用）就不重写——宁可下次启动再从备份恢复，
                // 也不拿好表把唯一的证据盖掉
                const QString strAside = setAsideCorrupt(strPath);   // 坏文件改成的名字
                // 20261031 ZJH 改名失败：坏文件原样留着，主文件不重写
                if (strAside.isEmpty()) {
                    strNote = QStringLiteral("主文件读不出（%1），已按备份恢复；坏文件改名失败，原样留着、主文件没重写").arg(strMainWhy);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                } else {              // 20261031 ZJH 改名成功：重写主文件
                    QString strErr;   // 重写失败的原因
                    const bool bSaved = store.save(strPath, &strErr);   // 主文件与备份一起刷新
                    strNote = QStringLiteral("主文件读不出（%1），已按备份恢复；坏文件已改名为 %2%3")   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                                  .arg(strMainWhy, QDir::toNativeSeparators(strAside),
                                       bSaved ? QString() : QStringLiteral("；但重写主文件失败：%1").arg(strErr));   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
                }
            }
            if (pDetail) *pDetail = strNote;  // 20261031 ZJH 说明交给组合根
            return BootResult::RecoveredFromBackup;  // 20261031 ZJH 按备份恢复了
        }
    } else {  // 20261031 ZJH 备份不在
        strBakWhy = QStringLiteral("备份不存在");   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    }

    // 20260929 ZJH 两份都不能用：表保持为空，文件一个不动（留给管理员查），由组合根报警
    if (pDetail) *pDetail = QStringLiteral("主文件：%1；备份：%2").arg(strMainWhy, strBakWhy);   // 20260930 ZJH 合并 main：bootstrap 的说明只进日志（i18n: skip）
    return BootResult::Corrupt;  // 20261031 ZJH 交回损坏，组合根据此报警
}

}
