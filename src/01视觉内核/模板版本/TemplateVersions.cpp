// 20261011 ZJH Q2c-T4：模板版本库。清单格式与「线上版本」的定义见 TemplateVersions.h
#include "TemplateVersions.h"

#include "PathExpand.h"   // abi::expandEnv（路径里的 ${环境变量}）

#include <QCoreApplication>     // 文字翻译
#include <QCryptographicHash>   // MD5
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>   // 原子写
#include <QSet>
#include <algorithm>   // std::max
#include <atomic>      // 20261015 ZJH Q12c-T3 本进程写序号
#include <map>         // 20261015 ZJH Q12c-T2 清单路径 → 互斥量的登记表
#include <memory>      // 20261015 ZJH Q12c-T2 登记表存 shared_ptr（取出后锁对象一定还活着）
#include <mutex>       // 20261015 ZJH Q12c-T2 同一份清单的读写互斥

namespace quartz::vision {

namespace {

// 20261015 ZJH Q12c-T2（裁定 Q12c-R3）：清单路径的规范形式——同一份清单的不同写法压成同一个键（同 06检测工具 AssetLock 的做法：
// cleanPath 归一 `.` / `..` / 重复分隔符并统一成 '/'，Windows 上大小写不敏感）。只做字符串归一，不解析符号链接、不认 UNC 与映射盘为同一个
QString manifestLockKey(const QString& strPath) {
    const QString strClean = QDir::cleanPath(strPath);   // 20261015 ZJH 归一分隔符与 . / ..
#ifdef Q_OS_WIN
    return strClean.toLower();   // 20261015 ZJH Windows：文件系统大小写不敏感，键也不敏感
#else
    return strClean;             // 20261015 ZJH 类 Unix：大小写敏感，原样
#endif
}

// 20261015 ZJH Q12c-T3：一份清单在本进程里的登记项——读写互斥的锁 + 本进程写过几次（写序号）。
// 写序号给模板状态的清单缓存用：缓存原来只认「修改时间 + 大小」，同一个时钟跳内（NTFS 约 1–16 ms）写两次、大小又碰巧相同就认不出来；
// 本进程的每次写都让序号加一，缓存连序号一起比，本进程的写一次都漏不掉（别的进程 / 别的机器写的仍靠修改时间与大小）
struct ManifestSlot {
    std::mutex mtx;                      // 20261015 ZJH Q12c-T2 同一份清单的读写互斥
    std::atomic<quint64> nWrites{0};     // 20261015 ZJH Q12c-T3 本进程对它提交过几次写（锁内加，锁外也可读）
};

// 20261015 ZJH Q12c-T2：取一份清单的登记项（进程级登记表，只增不删：表项数 = 进程里出现过的清单数，有界）。
// 实测（用例 Q12c-T2）：一条线程反复读、另一条连追加 200 版，不加锁时 220 次写失败 191 次、读失败 6 次、最后只剩 28 版
// 20261015 ZJH Q12c 评审 A-M1：登记表与它的锁只建不毁（new 出来、不析构）——界面层的后台读写线程在退出时可能被放手（网络盘卡住），
// 它从卡住的读里回来时程序可能已在跑静态析构；函数内静态析构之后再用就是访问违例。进程退出时由系统收回内存
std::shared_ptr<ManifestSlot> manifestSlotFor(const QString& strPath) {
    static std::mutex& s_mtxRegistry = *new std::mutex;   // 20261015 ZJH 只保护登记表的查找 / 插入（只建不毁）
    static auto& s_mapSlots = *new std::map<QString, std::shared_ptr<ManifestSlot>>;   // 20261015 ZJH 规范化路径 → 它的登记项（只建不毁）
    const QString strKey = manifestLockKey(strPath);                    // 20261015 ZJH 规范化
    const std::lock_guard<std::mutex> guard(s_mtxRegistry);             // 20261015 ZJH 登记表互斥
    std::shared_ptr<ManifestSlot>& pSlot = s_mapSlots[strKey];          // 20261015 ZJH 没有就默认构造一个空 shared_ptr
    if (!pSlot) pSlot = std::make_shared<ManifestSlot>();               // 20261015 ZJH 第一次见到这份清单：建它的登记项
    return pSlot;   // 20261015 ZJH 调用方拿去锁 / 读写序号（shared_ptr：取出后登记项一定还活着）
}

// 20261011 ZJH 文件名片段净化（与界面层 templateFileSafe 同一套：Windows 不许的字符、空白、控制字符换下划线）
QString safeSegment(const QString& strText) {
    QString s = strText;
    for (QChar& c : s) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('/') || c == QLatin1Char(':') || c == QLatin1Char('*') || c == QLatin1Char('?')
            || c == QLatin1Char('"') || c == QLatin1Char('<') || c == QLatin1Char('>') || c == QLatin1Char('|') || c.isSpace() || c.unicode() < 0x20) {
            c = QLatin1Char('_');
        }
    }
    while (s.endsWith(QLatin1Char('.'))) s[s.size() - 1] = QLatin1Char('_');   // 20261011 ZJH 结尾的点 Windows 会吃掉
    return s.isEmpty() ? QStringLiteral("_") : s;
}
// 20261011 ZJH 方案里的文件路径 → 绝对路径（展开 ${环境变量}；相对路径按 recipes 目录）
QString resolveIn(const QString& strRecipesDir, const QString& strPath) {
    const QString s = abi::expandEnv(strPath);
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);
}
// 20261011 ZJH 数值类型
bool isNumberType(const QVariant& v) {
    switch (v.metaType().id()) {
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Double: case QMetaType::Float: case QMetaType::Short: case QMetaType::UShort:
    case QMetaType::Long: case QMetaType::ULong:
        return true;
    default:
        return false;
    }
}
// 20261011 ZJH 两个值相同：都是数按值比；任一是对象 / 映射逐键递归；其余按文字比
bool sameValue(const QVariant& a, const QVariant& b) {
    const bool bMapA = a.metaType().id() == QMetaType::QVariantMap || a.metaType().id() == QMetaType::QJsonObject;
    const bool bMapB = b.metaType().id() == QMetaType::QVariantMap || b.metaType().id() == QMetaType::QJsonObject;
    if (bMapA || bMapB) {
        if (!(bMapA && bMapB)) return false;   // 20261011 ZJH 一边是对象一边不是：不同
        return sameModelParams(a.toMap(), b.toMap());
    }
    if (isNumberType(a) && isNumberType(b)) return a.toDouble() == b.toDouble();   // 20261011 ZJH JSON 往返的 double 逐位还原，不加容差
    return a.toString() == b.toString();
}

}   // namespace

QString versionStoreSegment(const QString& strText) { return safeSegment(strText); }   // 20261024 ZJH P2-a5：与清单路径同一套净化

QJsonObject TemplateVersion::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("v"), nVersion);
    o.insert(QStringLiteral("t"), static_cast<double>(nTimeMs));   // 20261011 ZJH 毫秒时间戳（double 精确表示到 2^53）
    o.insert(QStringLiteral("user"), strUser);
    o.insert(QStringLiteral("note"), strNote);
    o.insert(QStringLiteral("kind"), strKind);
    o.insert(QStringLiteral("params"), QJsonObject::fromVariantMap(params));
    QJsonArray arr;
    for (const TemplateFileRef& f : files) arr.push_back(QJsonObject{{QStringLiteral("path"), f.strPath}, {QStringLiteral("md5"), f.strMd5}});
    o.insert(QStringLiteral("files"), arr);
    if (!backtest.isEmpty()) o.insert(QStringLiteral("backtest"), backtest);   // 20261011 ZJH 没回测不写键
    return o;
}

bool TemplateVersion::fromJson(const QJsonObject& o, TemplateVersion* pOut, QString* pErr) {
    TemplateVersion v;
    v.nVersion = o.value(QStringLiteral("v")).toInt();
    if (v.nVersion <= 0) {
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单里有一项没有版本号");
        return false;
    }
    v.nTimeMs = static_cast<qint64>(o.value(QStringLiteral("t")).toDouble());
    v.strUser = o.value(QStringLiteral("user")).toString();
    v.strNote = o.value(QStringLiteral("note")).toString();
    v.strKind = o.value(QStringLiteral("kind")).toString();
    v.params = o.value(QStringLiteral("params")).toObject().toVariantMap();
    for (const QJsonValue& f : o.value(QStringLiteral("files")).toArray()) {
        const QJsonObject fo = f.toObject();
        v.files.push_back(TemplateFileRef{fo.value(QStringLiteral("path")).toString(), fo.value(QStringLiteral("md5")).toString()});
    }
    v.backtest = o.value(QStringLiteral("backtest")).toObject();
    if (pOut) *pOut = v;
    return true;
}

TemplateVersionStore::TemplateVersionStore(const QString& strRecipesDir, const QString& strAssetPrefix)
    : m_strRecipesDir(strRecipesDir), m_strAssetPrefix(strAssetPrefix) {}

QString TemplateVersionStore::manifestPath(const QString& strStation, const QString& strFileKey) const {
    // 20261011 ZJH <recipes>/<前缀>/<工位>/versions/<文件键>.json（前缀是相对 recipes 的路径，可以有多级）
    return QDir(m_strRecipesDir).filePath(m_strAssetPrefix + QLatin1Char('/') + safeSegment(strStation) + QStringLiteral("/versions/")
                                          + safeSegment(strFileKey) + QStringLiteral(".json"));
}

bool TemplateVersionStore::load(const QString& strStation, const QString& strFileKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest,
                                QString* pErr, const QString& strEntryKey) const {
    const QString strPath = manifestPath(strStation, strFileKey);   // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);   // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                     // 20261015 ZJH 读期间别人不许提交写
    return loadUnlocked(strPath, strEntryKey, pOut, pLastBacktest, pErr);   // 20261015 ZJH 锁内读（20261029 ZJH A1-6 带上要核的条目键）
}

bool TemplateVersionStore::loadUnlocked(const QString& strPath, const QString& strEntryKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest,
                                        QString* pErr) const {
    if (pOut) pOut->clear();
    if (pLastBacktest) *pLastBacktest = QJsonObject();
    QFile f(strPath);
    if (!f.exists()) return true;   // 20261011 ZJH 没有清单 = 还没有版本
    if (!f.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单打不开：%1").arg(strPath);
        return false;
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        // 20261011 ZJH 坏了不当空表：当空的话下一次追加会把历史整份冲掉
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单坏了（%1）：%2").arg(pe.errorString(), strPath);
        return false;
    }
    const QJsonObject root = doc.object();
    // 20261029 ZJH 全仓审核 A1-6：核清单记的条目键。文件名净化（空白与 \/:*?"<>| 换下划线）后会撞名，Windows 又不分大小写——
    // 「形状匹配 2」与「形状匹配_2」落到同一份清单；不核的话两边版本号交错、撤回会拿到另一个节点的建模参数。
    // 条目键比较的大小写口径同文件名（Windows 不分）：只差大小写的改名落在同一份清单上，仍认作同一条目，历史不丢。
    // 清单没记条目键（更早的格式 / 手写）照读；调用方没给条目键（只看状态的读）不核
    const QString strOwner = root.value(QStringLiteral("entry")).toString();   // 20261029 ZJH 清单记的条目键
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity eCase = Qt::CaseInsensitive;   // 20261029 ZJH Windows：同文件名口径，大小写不敏感
#else
    const Qt::CaseSensitivity eCase = Qt::CaseSensitive;     // 20261029 ZJH 类 Unix：大小写敏感
#endif
    // 20261029 ZJH 两边都有、对不上：不是自己的清单，拒绝（读 / 追加 / 记回测都不往下走）
    if (!strEntryKey.isEmpty() && !strOwner.isEmpty() && strOwner.compare(strEntryKey, eCase) != 0) {
        if (pErr) {
            *pErr = QCoreApplication::translate("TemplateVersions", "版本清单 %1 属于模板「%2」，不是「%3」（两个名字换掉特殊字符后撞成了同一个文件名）；请给其中一个节点改名")
                        .arg(strPath, strOwner, strEntryKey);
        }
        return false;   // 20261029 ZJH 不读、不写
    }
    for (const QJsonValue& v : root.value(QStringLiteral("versions")).toArray()) {
        TemplateVersion one;
        if (!TemplateVersion::fromJson(v.toObject(), &one, pErr)) return false;
        if (pOut) pOut->push_back(one);
    }
    if (pLastBacktest) *pLastBacktest = root.value(QStringLiteral("lastBacktest")).toObject();
    return true;
}

bool TemplateVersionStore::save(const QString& strPath, const QString& strEntryKey, const QVector<TemplateVersion>& vec, const QJsonObject& last,
                                QString* pErr) const {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261011 ZJH 建 versions 目录
    QJsonObject root;
    root.insert(QStringLiteral("entry"), strEntryKey);
    QJsonArray arr;
    for (const TemplateVersion& v : vec) arr.push_back(v.toJson());
    root.insert(QStringLiteral("versions"), arr);
    if (!last.isEmpty()) root.insert(QStringLiteral("lastBacktest"), last);
    QSaveFile f(strPath);   // 20261011 ZJH 原子写：写临时文件、commit 时改名
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单写不了：%1").arg(strPath);
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单落盘失败：%1").arg(strPath);
        return false;
    }
    return true;
}

bool TemplateVersionStore::append(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, TemplateVersion* pV, QString* pErr) {
    if (!pV) return false;
    const QString strPath = manifestPath(strStation, strFileKey);         // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath); // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                   // 20261015 ZJH 读、改、写在同一把锁里（两个追加方也不会互相丢版）
    QVector<TemplateVersion> vec;
    QJsonObject last;
    if (!loadUnlocked(strPath, strEntryKey, &vec, &last, pErr)) return false;   // 20261011 ZJH 清单坏了：拒绝追加（20261029 ZJH A1-6 清单不是本条目的同样拒绝）
    int nMax = 0;
    for (const TemplateVersion& v : vec) nMax = std::max(nMax, v.nVersion);
    pV->nVersion = nMax + 1;   // 20261011 ZJH 号 = 最大号 + 1
    vec.push_back(*pV);
    const bool bSaved = save(strPath, strEntryKey, vec, last, pErr);   // 20261015 ZJH 提交写
    pSlot->nWrites.fetch_add(1);   // 20261015 ZJH Q12c-T3 写序号加一（成败都加：多读一次无害，漏读一次会让缓存一直旧）
    return bSaved;   // 20261015 ZJH 写成没有
}

bool TemplateVersionStore::setLastBacktest(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, const QJsonObject& o,
                                           QString* pErr) {
    const QString strPath = manifestPath(strStation, strFileKey);         // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath); // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                   // 20261015 ZJH 读、改、写在同一把锁里
    QVector<TemplateVersion> vec;
    QJsonObject last;
    if (!loadUnlocked(strPath, strEntryKey, &vec, &last, pErr)) return false;   // 20261029 ZJH A1-6：清单坏了或不是本条目的：拒绝
    const bool bSaved = save(strPath, strEntryKey, vec, o, pErr);   // 20261015 ZJH 提交写
    pSlot->nWrites.fetch_add(1);   // 20261015 ZJH Q12c-T3 写序号加一（同 append）
    return bSaved;   // 20261015 ZJH 写成没有
}

quint64 manifestWriteSerial(const QString& strManifestPath) {
    return manifestSlotFor(strManifestPath)->nWrites.load();   // 20261015 ZJH Q12c-T3 本进程对这份清单提交过几次写（没写过 = 0）
}

bool sameModelParams(const QVariantMap& a, const QVariantMap& b) {
    if (a.size() != b.size()) return false;   // 20261011 ZJH 键集不同
    for (auto it = a.cbegin(); it != a.cend(); ++it) {
        const auto jt = b.constFind(it.key());
        if (jt == b.cend()) return false;
        if (!sameValue(it.value(), jt.value())) return false;
    }
    return true;
}

int onlineVersion(const QVector<TemplateVersion>& vec, const QVariantMap& current) {
    int nBest = 0;   // 20261011 ZJH 相同的里面号最大的
    for (const TemplateVersion& v : vec) {
        if (v.nVersion > nBest && sameModelParams(v.params, current)) nBest = v.nVersion;
    }
    return nBest;
}

QString fileMd5(const QString& strAbsPath) {
    QFile f(strAbsPath);
    if (!f.open(QIODevice::ReadOnly)) return QString();   // 20261011 ZJH 读不到：空串
    QCryptographicHash h(QCryptographicHash::Md5);
    if (!h.addData(&f)) return QString();
    return QString::fromLatin1(h.result().toHex());
}

QVector<TemplateFileRef> templateFileRefs(const QStringList& lstRelPaths, const QString& strRecipesDir, const QHash<QString, QString>* pKnownMd5) {
    QVector<TemplateFileRef> out;
    QSet<QString> setSeen;   // 20261011 ZJH 同一路径只记一次
    for (const QString& p : lstRelPaths) {
        if (p.isEmpty() || setSeen.contains(p)) continue;
        setSeen.insert(p);
        // 20261015 ZJH Q12c-T5：预先算好的直接用（候选文件从不覆盖、原有那份是点训练那一刻的内容），表里没有的现算
        const auto itKnown = pKnownMd5 ? pKnownMd5->constFind(p) : QHash<QString, QString>::const_iterator();   // 20261015 ZJH 在预算表里找（没给表 = 空迭代器，不用）
        const bool bKnown = pKnownMd5 && itKnown != pKnownMd5->cend();   // 20261015 ZJH 表里有这一份
        out.push_back(TemplateFileRef{p, bKnown ? itKnown.value() : fileMd5(resolveIn(strRecipesDir, p))});   // 20261015 ZJH 有就用、没有现算
    }
    return out;
}

QHash<QString, QString> templateFileMd5s(const QStringList& lstRelPaths, const QString& strRecipesDir) {
    QHash<QString, QString> hashMd5;   // 20261015 ZJH 相对路径 → 指纹
    for (const QString& p : lstRelPaths) {   // 20261015 ZJH 逐个路径
        if (p.isEmpty() || hashMd5.contains(p)) continue;   // 20261015 ZJH 空路径跳过、同一路径只算一次
        hashMd5.insert(p, fileMd5(resolveIn(strRecipesDir, p)));   // 20261015 ZJH 读不到 = 空串（与 templateFileRefs 同口径）
    }
    return hashMd5;   // 20261015 ZJH 交回
}

bool verifyVersionFiles(const TemplateVersion& v, const QString& strRecipesDir, QString* pWhy) {
    for (const TemplateFileRef& f : v.files) {
        const QString strAbs = resolveIn(strRecipesDir, f.strPath);
        if (!QFile::exists(strAbs)) {
            if (pWhy) *pWhy = QCoreApplication::translate("TemplateVersions", "v%1 用到的文件不在了：%2").arg(v.nVersion).arg(f.strPath);
            return false;
        }
        if (!f.strMd5.isEmpty() && fileMd5(strAbs) != f.strMd5) {
            if (pWhy) *pWhy = QCoreApplication::translate("TemplateVersions", "v%1 用到的文件被改过（内容和生效时不一样）：%2").arg(v.nVersion).arg(f.strPath);
            return false;
        }
    }
    return true;
}

}   // namespace quartz::vision
