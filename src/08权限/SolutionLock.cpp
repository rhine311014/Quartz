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
constexpr char kAlg[] = "pbkdf2-sha256";  // 20261011 ZJH 唯一认的算法名

// 20261011 ZJH 16 字节系统随机盐
QByteArray randomSalt() {
    QByteArray ba(kSaltBytes, '\0');  // 20261031 ZJH 按盐长开好缓冲，先全零
    // 20261031 ZJH 逐字节取系统安全随机数（0 到 255）
    for (int i = 0; i < ba.size(); ++i) ba[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return ba;                        // 20261031 ZJH 交回新盐
}
}   // namespace

QString keyProtection() { return QStringLiteral("protection"); }  // 20261031 ZJH 读写保护段都用这个键

// 20261031 ZJH 用口令造一份新保护段：新盐、固定迭代次数，存算法名、迭代次数、盐与哈希，不存口令
QJsonObject makeProtection(const QString& strPassword) {
    const QByteArray baSalt = randomSalt();                                                         // 20261011 ZJH 新盐
    // 20261031 ZJH 口令按 UTF-8 编码做 PBKDF2，与账户口令同一个函数
    const QByteArray baHash = UserStore::pbkdf2(strPassword.toUtf8(), baSalt, kIterations, kHashBytes);
    QJsonObject o;  // 20261031 ZJH 要写进 extra 的保护段
    o.insert(QStringLiteral("alg"), QLatin1String(kAlg));  // 20261031 ZJH 算法名，校验时只认这一个
    o.insert(QStringLiteral("iter"), kIterations);         // 20261031 ZJH 迭代次数随段存，校验按段里的算
    o.insert(QStringLiteral("salt"), QString::fromLatin1(baSalt.toBase64()));  // 20261031 ZJH 盐转 base64 文本
    o.insert(QStringLiteral("hash"), QString::fromLatin1(baHash.toBase64()));  // 20261031 ZJH 哈希转 base64 文本
    return o;   // 20261011 ZJH 不含口令本身
}

// 20261031 ZJH 按保护段校验口令：形状不对一律判假，不去算哈希
bool verifyProtection(const QJsonObject& prot, const QString& strPassword) {
    if (prot.value(QStringLiteral("alg")).toString() != QLatin1String(kAlg)) return false;   // 20261011 ZJH 算法名不认
    const QJsonValue vIter = prot.value(QStringLiteral("iter"));  // 20261031 ZJH 迭代次数，Qt 里 JSON 的数一律报 Double 类型
    if (!vIter.isDouble()) return false;                                                     // 20261011 ZJH 缺 / 不是数
    const double dIter = vIter.toDouble();                        // 20261031 ZJH 先按 double 取，下一行核范围与整数
    if (dIter < kMinIter || dIter > kMaxIter || dIter != std::floor(dIter)) return false;    // 20261011 ZJH 离谱的不去算
    // 20261031 ZJH 从 base64 解回盐的字节
    const QByteArray baSalt = QByteArray::fromBase64(prot.value(QStringLiteral("salt")).toString().toLatin1());
    // 20261031 ZJH 解回存着的哈希字节
    const QByteArray baHash = QByteArray::fromBase64(prot.value(QStringLiteral("hash")).toString().toLatin1());
    if (baSalt.size() != kSaltBytes || baHash.size() != kHashBytes) return false;            // 20261011 ZJH 长度不对 = 改坏了
    // 20261031 ZJH 按段里的盐与迭代次数，重算输入口令的哈希
    const QByteArray baCalc = UserStore::pbkdf2(strPassword.toUtf8(), baSalt, static_cast<int>(dIter), kHashBytes);
    return constantTimeEquals(baCalc, baHash);                                               // 20261011 ZJH 常量时间比
}

// 20261031 ZJH 常量时间比较：不在第一个不同字节处提前返回，耗时不泄露相同前缀有多长
bool constantTimeEquals(const QByteArray& a, const QByteArray& b, int* pnSteps) {
    const qsizetype n = std::max(a.size(), b.size());          // 20261011 ZJH 比到较长那段的末尾
    unsigned int nDiff = a.size() == b.size() ? 0u : 1u;       // 20261011 ZJH 长度不同先记一笔，但照样比完
    // 20261031 ZJH 循环次数只由较长一段的长度决定，与内容无关
    for (qsizetype i = 0; i < n; ++i) {
        const unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0u;  // 20261031 ZJH a 已到头时按 0 补
        const unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0u;  // 20261031 ZJH b 已到头时按 0 补
        nDiff |= static_cast<unsigned int>(ca ^ cb);           // 20261011 ZJH 只累计，不提前返回
    }
    if (pnSteps) *pnSteps = static_cast<int>(n);               // 20261031 ZJH 交回比了几个位置，用例核没有提前退出
    return nDiff == 0u;  // 20261031 ZJH 长度相同且每个字节都相同才算相等
}

// 20261031 ZJH 方案受不受保护，进调机态等要口令的入口先问它
bool isProtected(const vision::Solution& sol) {
    return sol.extra.contains(keyProtection());   // 20261011 ZJH 段在就算（形状坏了也算：宁可要口令）
}

// 20261031 ZJH 锁号：本会话按它记哪把锁解过，改口令换盐后旧号作废
QString protectionId(const vision::Solution& sol) {
    const QJsonValue v = sol.extra.value(keyProtection());                   // 20261031 ZJH 取保护段，没上锁时不是对象
    if (!v.isObject()) return QString();                                     // 20261011 ZJH 没上锁 / 坏了
    return v.toObject().value(QStringLiteral("salt")).toString();           // 20261011 ZJH 按盐认锁
}

// 20261031 ZJH 方案保护口令的问题说明，空串表示可用：先比两次输入，再查长度
QString protectionPasswordProblem(const QString& strPassword, const QString& strConfirm) {
    // 20261031 ZJH 两次输入不一致
    if (strPassword != strConfirm) return QCoreApplication::translate("quartz::ui::SolutionLock", "两次输入的口令不一致");
    if (strPassword.trimmed().size() < kMinPasswordLength) {   // 20261011 ZJH 全是空白算没填
        // 20261031 ZJH 太短：提示带上最小位数（与账户口令同一条下限）
        return QCoreApplication::translate("quartz::ui::SolutionLock", "口令至少 %1 位").arg(kMinPasswordLength);
    }
    return QString();  // 20261031 ZJH 空串表示可以用
}

// 20261031 ZJH 上锁或换口令：口令过了长度规则才写入新保护段并置脏，存盘与审计由调用方做
bool setProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr) {
    if (!pSol) return false;  // 20261031 ZJH 没给方案
    const QString strWhy = protectionPasswordProblem(strPassword, strPassword);  // 20261031 ZJH 两次一致已由调用方比过，这里只再查长度
    // 20261031 ZJH 口令不过规则：交回原因，方案不动
    if (!strWhy.isEmpty()) {
        if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
        return false;              // 20261031 ZJH 没上锁
    }
    pSol->extra.insert(keyProtection(), makeProtection(strPassword));   // 20261011 ZJH 新盐新哈希（换口令也走这里：旧的解锁随盐作废）
    pSol->markDirty();             // 20261031 ZJH 置脏：方案有了未存的改动
    return true;                   // 20261031 ZJH 已上锁
}

// 20261031 ZJH 去掉保护：口令对了才删保护段并置脏
bool clearProtection(vision::Solution* pSol, const QString& strPassword, QString* pErr) {
    if (!pSol) return false;                // 20261031 ZJH 没给方案
    if (!isProtected(*pSol)) return true;   // 20261011 ZJH 本来就没锁
    const QJsonValue v = pSol->extra.value(keyProtection());  // 20261031 ZJH 取保护段
    // 20261031 ZJH 保护段不是对象（坏了）或口令不对：不去锁
    if (!v.isObject() || !verifyProtection(v.toObject(), strPassword)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::SolutionLock", "口令不对");  // 20261031 ZJH 坏段也报口令不对
        return false;  // 20261031 ZJH 锁还在
    }
    pSol->extra.remove(keyProtection());  // 20261031 ZJH 删掉保护段，此后不再要口令
    pSol->markDirty();                    // 20261031 ZJH 置脏：方案有了未存的改动
    return true;  // 20261031 ZJH 已去锁
}

}   // namespace quartz::ui
