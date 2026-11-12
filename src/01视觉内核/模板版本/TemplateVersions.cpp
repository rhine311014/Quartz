// 20261011 ZJH Q2c-T4：模板版本库。清单格式与「线上版本」的定义见 TemplateVersions.h
#include "TemplateVersions.h"

#include "PathExpand.h"   // abi::expandEnv（路径里的 ${环境变量}）

#include <QCoreApplication>     // 文字翻译
#include <QCryptographicHash>   // MD5
#include <QDateTime>             // 20261111 ZJH S3 修：archiveEntry 的时刻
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
#ifdef Q_OS_WIN                  // 20261031 ZJH Windows 平台
    return strClean.toLower();   // 20261015 ZJH Windows：文件系统大小写不敏感，键也不敏感
#else  // 20261031 ZJH 其余平台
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
    QString s = strText;  // 20261031 ZJH 在副本上逐字替换
    for (QChar& c : s) {  // 20261031 ZJH 逐个字符看
        // 20261031 ZJH Windows 文件名不许的字符、空白与控制字符
        if (c == QLatin1Char('\\') || c == QLatin1Char('/') || c == QLatin1Char(':') || c == QLatin1Char('*') || c == QLatin1Char('?')
            || c == QLatin1Char('"') || c == QLatin1Char('<') || c == QLatin1Char('>') || c == QLatin1Char('|') || c.isSpace() || c.unicode() < 0x20) {
            c = QLatin1Char('_');  // 20261031 ZJH 换成下划线
        }
    }
    while (s.endsWith(QLatin1Char('.'))) s[s.size() - 1] = QLatin1Char('_');   // 20261011 ZJH 结尾的点 Windows 会吃掉
    return s.isEmpty() ? QStringLiteral("_") : s;  // 20261031 ZJH 全被净化成空时用一个下划线
}
// 20261011 ZJH 方案里的文件路径 → 绝对路径（展开 ${环境变量}；相对路径按 recipes 目录）
QString resolveIn(const QString& strRecipesDir, const QString& strPath) {
    const QString s = abi::expandEnv(strPath);  // 20261031 ZJH 先展开路径里的环境变量
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);  // 20261031 ZJH 绝对路径原样，相对路径接在 recipes 目录后
}
// 20261011 ZJH 数值类型
bool isNumberType(const QVariant& v) {
    switch (v.metaType().id()) {  // 20261031 ZJH 按值的元类型判断
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:  // 20261031 ZJH 各种整数类型
    case QMetaType::Double: case QMetaType::Float: case QMetaType::Short: case QMetaType::UShort:    // 20261031 ZJH 浮点与短整数
    case QMetaType::Long: case QMetaType::ULong:  // 20261031 ZJH 长整数
        return true;  // 20261031 ZJH 是数值
    default:          // 20261031 ZJH 其余类型
        return false;  // 20261031 ZJH 不是数值
    }
}
// 20261011 ZJH 两个值相同：都是数按值比；任一是对象 / 映射逐键递归；其余按文字比
bool sameValue(const QVariant& a, const QVariant& b) {
    // 20261031 ZJH a 是不是对象或映射
    const bool bMapA = a.metaType().id() == QMetaType::QVariantMap || a.metaType().id() == QMetaType::QJsonObject;
    // 20261031 ZJH b 是不是对象或映射
    const bool bMapB = b.metaType().id() == QMetaType::QVariantMap || b.metaType().id() == QMetaType::QJsonObject;
    if (bMapA || bMapB) {                      // 20261031 ZJH 任一边是对象
        if (!(bMapA && bMapB)) return false;   // 20261011 ZJH 一边是对象一边不是：不同
        return sameModelParams(a.toMap(), b.toMap());  // 20261031 ZJH 两边都是对象：逐键递归比
    }
    if (isNumberType(a) && isNumberType(b)) return a.toDouble() == b.toDouble();   // 20261011 ZJH JSON 往返的 double 逐位还原，不加容差
    return a.toString() == b.toString();               // 20261031 ZJH 其余按文字比
}

}   // namespace

QString versionStoreSegment(const QString& strText) { return safeSegment(strText); }   // 20261024 ZJH P2-a5：与清单路径同一套净化

// 20261031 ZJH 一个版本写成清单里的一项
QJsonObject TemplateVersion::toJson() const {
    QJsonObject o;  // 20261031 ZJH 结果对象
    o.insert(QStringLiteral("v"), nVersion);                       // 20261031 ZJH 版本号
    o.insert(QStringLiteral("t"), static_cast<double>(nTimeMs));   // 20261011 ZJH 毫秒时间戳（double 精确表示到 2^53）
    o.insert(QStringLiteral("user"), strUser);                     // 20261031 ZJH 谁建的版本
    o.insert(QStringLiteral("note"), strNote);                     // 20261031 ZJH 备注
    o.insert(QStringLiteral("kind"), strKind);                     // 20261031 ZJH 建版的方式
    o.insert(QStringLiteral("params"), QJsonObject::fromVariantMap(params));  // 20261031 ZJH 建模参数
    QJsonArray arr;  // 20261031 ZJH 用到的文件表
    // 20261031 ZJH 逐个文件写路径与 MD5
    for (const TemplateFileRef& f : files) arr.push_back(QJsonObject{{QStringLiteral("path"), f.strPath}, {QStringLiteral("md5"), f.strMd5}});
    o.insert(QStringLiteral("files"), arr);  // 20261031 ZJH 写入文件表
    if (!backtest.isEmpty()) o.insert(QStringLiteral("backtest"), backtest);   // 20261011 ZJH 没回测不写键
    if (!strEra.isEmpty()) o.insert(QStringLiteral("era"), strEra);            // 20261112 ZJH 走查 D：时期标记，空不写键（老清单逐字不变）
    return o;  // 20261031 ZJH 返回这一项
}

// 20261031 ZJH 从清单里的一项读出一个版本，没有版本号返回假
bool TemplateVersion::fromJson(const QJsonObject& o, TemplateVersion* pOut, QString* pErr) {
    TemplateVersion v;  // 20261031 ZJH 结果
    v.nVersion = o.value(QStringLiteral("v")).toInt();  // 20261031 ZJH 版本号，缺了读成 0
    if (v.nVersion <= 0) {  // 20261031 ZJH 版本号必须为正
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单里有一项没有版本号");  // 20261031 ZJH 报出原因
        return false;       // 20261031 ZJH 这一项无效
    }
    v.nTimeMs = static_cast<qint64>(o.value(QStringLiteral("t")).toDouble());                // 20261031 ZJH 毫秒时间戳
    v.strUser = o.value(QStringLiteral("user")).toString();  // 20261031 ZJH 谁建的版本
    v.strNote = o.value(QStringLiteral("note")).toString();  // 20261031 ZJH 备注
    v.strKind = o.value(QStringLiteral("kind")).toString();  // 20261031 ZJH 建版的方式
    v.params = o.value(QStringLiteral("params")).toObject().toVariantMap();  // 20261031 ZJH 建模参数
    for (const QJsonValue& f : o.value(QStringLiteral("files")).toArray()) {  // 20261031 ZJH 逐个文件读
        const QJsonObject fo = f.toObject();                 // 20261031 ZJH 文件项对象
        // 20261031 ZJH 收下路径与 MD5
        v.files.push_back(TemplateFileRef{fo.value(QStringLiteral("path")).toString(), fo.value(QStringLiteral("md5")).toString()});
    }
    v.backtest = o.value(QStringLiteral("backtest")).toObject();  // 20261031 ZJH 回测结果，没有时为空对象
    v.strEra = o.value(QStringLiteral("era")).toString();         // 20261112 ZJH 走查 D：时期标记，老清单没有这个键 = 空
    if (pOut) *pOut = v;  // 20261031 ZJH 调用方要才写出
    return true;          // 20261031 ZJH 成功
}

// 20261031 ZJH 记下 recipes 目录与资产前缀，清单路径由它们拼出
TemplateVersionStore::TemplateVersionStore(const QString& strRecipesDir, const QString& strAssetPrefix)
    : m_strRecipesDir(strRecipesDir), m_strAssetPrefix(strAssetPrefix) {}

// 20261031 ZJH 某工位某条目的清单文件路径，两个名字都先净化
QString TemplateVersionStore::manifestPath(const QString& strStation, const QString& strFileKey) const {
    // 20261011 ZJH <recipes>/<前缀>/<工位>/versions/<文件键>.json（前缀是相对 recipes 的路径，可以有多级）
    return QDir(m_strRecipesDir).filePath(m_strAssetPrefix + QLatin1Char('/') + safeSegment(strStation) + QStringLiteral("/versions/")
                                          + safeSegment(strFileKey) + QStringLiteral(".json"));
}

// 20261031 ZJH 读一份清单：在这份清单的锁里读
bool TemplateVersionStore::load(const QString& strStation, const QString& strFileKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest,
                                QString* pErr, const QString& strEntryKey) const {
    const QString strPath = manifestPath(strStation, strFileKey);   // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);   // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                     // 20261015 ZJH 读期间别人不许提交写
    return loadUnlocked(strPath, strEntryKey, pOut, pLastBacktest, pErr);   // 20261015 ZJH 锁内读（20261029 ZJH A1-6 带上要核的条目键）
}

// 20261031 ZJH 读清单本体（调用方已持锁），strEntryKey 非空时核清单记的条目键
bool TemplateVersionStore::loadUnlocked(const QString& strPath, const QString& strEntryKey, QVector<TemplateVersion>* pOut, QJsonObject* pLastBacktest,
                                        QString* pErr) const {
    if (pOut) pOut->clear();        // 20261031 ZJH 先清空输出
    if (pLastBacktest) *pLastBacktest = QJsonObject();  // 20261031 ZJH 先清空最近一次回测
    QFile f(strPath);               // 20261031 ZJH 清单文件
    if (!f.exists()) return true;   // 20261011 ZJH 没有清单 = 还没有版本
    if (!f.open(QIODevice::ReadOnly)) {                 // 20261031 ZJH 文件在却打不开
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单打不开：%1").arg(strPath);  // 20261031 ZJH 报出路径
        return false;               // 20261031 ZJH 读失败
    }
    QJsonParseError pe{};           // 20261031 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);  // 20261031 ZJH 解析整份清单
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {        // 20261031 ZJH 坏 JSON 或不是对象
        // 20261011 ZJH 坏了不当空表：当空的话下一次追加会把历史整份冲掉
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单坏了（%1）：%2").arg(pe.errorString(), strPath);
        return false;  // 20261031 ZJH 读失败
    }
    const QJsonObject root = doc.object();  // 20261031 ZJH 清单根对象
    // 20261029 ZJH 全仓审核 A1-6：核清单记的条目键。文件名净化（空白与 \/:*?"<>| 换下划线）后会撞名，Windows 又不分大小写——
    // 「形状匹配 2」与「形状匹配_2」落到同一份清单；不核的话两边版本号交错、撤回会拿到另一个节点的建模参数。
    // 条目键比较的大小写口径同文件名（Windows 不分）：只差大小写的改名落在同一份清单上，仍认作同一条目，历史不丢。
    // 清单没记条目键（更早的格式 / 手写）照读；调用方没给条目键（只看状态的读）不核
    const QString strOwner = root.value(QStringLiteral("entry")).toString();   // 20261029 ZJH 清单记的条目键
    // 20261029 ZJH 两边都有、对不上：不是自己的清单，拒绝（读 / 追加 / 记回测都不往下走）。20261112 ZJH S3d：大小写口径抽成 sameEntryKey（控制器的活条目判定共用）
    if (!strEntryKey.isEmpty() && !strOwner.isEmpty() && !sameEntryKey(strOwner, strEntryKey)) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 报出清单路径、它记的条目与要读的条目
            *pErr = QCoreApplication::translate("TemplateVersions", "版本清单 %1 属于模板「%2」，不是「%3」（两个名字换掉特殊字符后撞成了同一个文件名）；请给其中一个节点改名")
                        .arg(strPath, strOwner, strEntryKey);
        }
        return false;   // 20261029 ZJH 不读、不写
    }
    for (const QJsonValue& v : root.value(QStringLiteral("versions")).toArray()) {  // 20261031 ZJH 逐个版本项读
        TemplateVersion one;  // 20261031 ZJH 一个版本
        if (!TemplateVersion::fromJson(v.toObject(), &one, pErr)) return false;     // 20261031 ZJH 某一项坏了：整份算读失败
        if (pOut) pOut->push_back(one);  // 20261031 ZJH 收下
    }
    if (pLastBacktest) *pLastBacktest = root.value(QStringLiteral("lastBacktest")).toObject();  // 20261031 ZJH 最近一次回测
    return true;  // 20261031 ZJH 成功
}

// 20261031 ZJH 把版本表与最近一次回测原子写回清单文件，调用方已持锁
bool TemplateVersionStore::save(const QString& strPath, const QString& strEntryKey, const QVector<TemplateVersion>& vec, const QJsonObject& last,
                                QString* pErr) const {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261011 ZJH 建 versions 目录
    QJsonObject root;  // 20261031 ZJH 清单根对象
    root.insert(QStringLiteral("entry"), strEntryKey);  // 20261031 ZJH 记下条目键，供下次读时核对
    QJsonArray arr;    // 20261031 ZJH 版本数组
    for (const TemplateVersion& v : vec) arr.push_back(v.toJson());  // 20261031 ZJH 逐个版本写入
    root.insert(QStringLiteral("versions"), arr);                    // 20261031 ZJH 写入版本表
    if (!last.isEmpty()) root.insert(QStringLiteral("lastBacktest"), last);  // 20261031 ZJH 有回测才写
    QSaveFile f(strPath);   // 20261011 ZJH 原子写：写临时文件、commit 时改名
    if (!f.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开临时文件
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单写不了：%1").arg(strPath);  // 20261031 ZJH 报出路径
        return false;                     // 20261031 ZJH 写失败
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));  // 20261031 ZJH 写入缩进格式的 JSON
    if (!f.commit()) {                    // 20261031 ZJH 提交改名失败
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单落盘失败：%1").arg(strPath);  // 20261031 ZJH 报出路径
        return false;                     // 20261031 ZJH 写失败
    }
    return true;  // 20261031 ZJH 成功
}

// 20261031 ZJH 追加一版：在锁里读清单、算新号、写回，新号写进 pV
bool TemplateVersionStore::append(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, TemplateVersion* pV, QString* pErr) {
    if (!pV) return false;  // 20261031 ZJH 没给版本对象
    const QString strPath = manifestPath(strStation, strFileKey);         // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);  // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                   // 20261015 ZJH 读、改、写在同一把锁里（两个追加方也不会互相丢版）
    QVector<TemplateVersion> vec;  // 20261031 ZJH 已有版本
    QJsonObject last;              // 20261031 ZJH 最近一次回测，原样保留
    if (!loadUnlocked(strPath, strEntryKey, &vec, &last, pErr)) return false;   // 20261011 ZJH 清单坏了：拒绝追加（20261029 ZJH A1-6 清单不是本条目的同样拒绝）
    int nMax = 0;              // 20261031 ZJH 已有最大号
    for (const TemplateVersion& v : vec) nMax = std::max(nMax, v.nVersion);     // 20261031 ZJH 逐个找最大号
    pV->nVersion = nMax + 1;   // 20261011 ZJH 号 = 最大号 + 1
    vec.push_back(*pV);        // 20261031 ZJH 收下新版本
    const bool bSaved = save(strPath, strEntryKey, vec, last, pErr);   // 20261015 ZJH 提交写
    pSlot->nWrites.fetch_add(1);   // 20261015 ZJH Q12c-T3 写序号加一（成败都加：多读一次无害，漏读一次会让缓存一直旧）
    return bSaved;   // 20261015 ZJH 写成没有
}

// 20261031 ZJH 记下最近一次回测：在锁里读清单、换掉回测、写回
bool TemplateVersionStore::setLastBacktest(const QString& strStation, const QString& strFileKey, const QString& strEntryKey, const QJsonObject& o,
                                           QString* pErr) {
    const QString strPath = manifestPath(strStation, strFileKey);         // 20261015 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);  // 20261015 ZJH Q12c-T2 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                   // 20261015 ZJH 读、改、写在同一把锁里
    QVector<TemplateVersion> vec;  // 20261031 ZJH 已有版本，原样保留
    QJsonObject last;              // 20261031 ZJH 旧的回测，被新的替换
    if (!loadUnlocked(strPath, strEntryKey, &vec, &last, pErr)) return false;   // 20261029 ZJH A1-6：清单坏了或不是本条目的：拒绝
    const bool bSaved = save(strPath, strEntryKey, vec, o, pErr);   // 20261015 ZJH 提交写
    pSlot->nWrites.fetch_add(1);   // 20261015 ZJH Q12c-T3 写序号加一（同 append）
    return bSaved;   // 20261015 ZJH 写成没有
}

// 20261111 ZJH S3 修：改名迁移版本库（见头文件）
bool TemplateVersionStore::renameEntry(const QString& strStation, const QString& strOldFileKey, const QString& strNewFileKey, const QString& strNewEntryKey, QString* pErr) {
    const QString strOldPath = manifestPath(strStation, strOldFileKey);   // 20261111 ZJH 旧清单
    const QString strNewPath = manifestPath(strStation, strNewFileKey);   // 20261111 ZJH 新清单
    const bool bSameFile = manifestLockKey(strOldPath) == manifestLockKey(strNewPath);   // 20261111 ZJH 同一个文件（只差大小写）：原地改条目键
    const std::shared_ptr<ManifestSlot> pOld = manifestSlotFor(strOldPath);   // 20261111 ZJH 旧清单的登记项
    QVector<TemplateVersion> vecVersions;   // 20261111 ZJH 要搬的版本
    QJsonObject jsLastBacktest;               // 20261111 ZJH 最近一次回测
    {
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261111 ZJH 读旧清单（不核条目键：改名前的键调用方不一定记得）
        if (!QFile::exists(strOldPath)) return true;          // 20261111 ZJH 本来就没有版本：不用迁
        if (!loadUnlocked(strOldPath, QString(), &vecVersions, &jsLastBacktest, pErr)) return false;   // 20261111 ZJH 旧清单坏了：拒绝迁（不丢它）
    }
    if (!bSameFile) {   // 20261111 ZJH 不是同一个文件：搬到新名字下
        const std::shared_ptr<ManifestSlot> pNew = manifestSlotFor(strNewPath);   // 20261111 ZJH 新清单的登记项
        const std::lock_guard<std::mutex> guard(pNew->mtx);   // 20261111 ZJH 锁新清单
        if (QFile::exists(strNewPath)) {   // 20261111 ZJH 新名字下已经有清单（别人的版本）：不覆盖
            if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "新名字下已经有一份版本清单：%1").arg(strNewPath);   // 20261111 ZJH 写原因
            return false;   // 20261111 ZJH 拒绝 / 失败
        }
        if (!save(strNewPath, strNewEntryKey, vecVersions, jsLastBacktest, pErr)) return false;   // 20261111 ZJH 写到新名字下
        pNew->nWrites.fetch_add(1);   // 20261111 ZJH 新清单写过一次：缓存要重读
    } else {   // 20261111 ZJH 同一个文件：原地重写（条目键换成新写法）
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261111 ZJH 锁旧清单
        if (!save(strOldPath, strNewEntryKey, vecVersions, jsLastBacktest, pErr)) return false;   // 20261111 ZJH 原地改写条目键
        pOld->nWrites.fetch_add(1);   // 20261111 ZJH 这份清单写过一次：缓存要重读
        return true;   // 20261111 ZJH 完成
    }
    {
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261111 ZJH 新的写成了才删旧的（中途失败旧的还在）
        QFile::remove(strOldPath);   // 20261111 ZJH 删旧清单文件
        pOld->nWrites.fetch_add(1);   // 20261111 ZJH 旧清单没了：缓存要重读
    }
    return true;   // 20261111 ZJH 完成
}

// 20261112 ZJH 走查 D：迁移 + 改版本表（见头文件）
bool TemplateVersionStore::moveEntryEdited(const QString& strStation, const QString& strOldFileKey, const QString& strNewFileKey, const QString& strNewEntryKey,
                                           bool bCreateIfMissing, const VersionEditFn& fnEdit, QString* pErr, bool bKeepOld, bool bOverwriteNew) {
    const QString strOldPath = manifestPath(strStation, strOldFileKey);   // 20261112 ZJH 旧清单
    const QString strNewPath = manifestPath(strStation, strNewFileKey);   // 20261112 ZJH 新清单
    const bool bSameFile = manifestLockKey(strOldPath) == manifestLockKey(strNewPath);   // 20261112 ZJH 同一个文件（只差大小写）：原地改写
    const std::shared_ptr<ManifestSlot> pOld = manifestSlotFor(strOldPath);   // 20261112 ZJH 旧清单的登记项
    QVector<TemplateVersion> vecVersions;   // 20261112 ZJH 要搬的版本
    QJsonObject jsLastBacktest;             // 20261112 ZJH 最近一次回测
    bool bOldExists = false;                // 20261112 ZJH 旧清单在不在
    {
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261112 ZJH 读旧清单（不核条目键：转换前的键调用方不一定记得）
        bOldExists = QFile::exists(strOldPath);               // 20261112 ZJH 在不在
        if (bOldExists && !loadUnlocked(strOldPath, QString(), &vecVersions, &jsLastBacktest, pErr)) return false;   // 20261112 ZJH 旧清单坏了：拒绝（不丢它、什么都不动）
    }
    if (!bOldExists && !bCreateIfMissing) return true;   // 20261112 ZJH 本来就没有版本、也不要新造：什么都不做
    if (fnEdit && !fnEdit(&vecVersions, &jsLastBacktest, pErr)) return false;   // 20261112 ZJH 改版本表：改不了就整步不做（盘上还没动）
    if (!bOldExists && vecVersions.isEmpty() && jsLastBacktest.isEmpty()) return true;   // 20261112 ZJH 没有清单、改完也没有内容：不造空清单
    if (bSameFile) {   // 20261112 ZJH 同一个文件：原地改写
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261112 ZJH 锁这份清单
        const bool bSaved = save(strOldPath, strNewEntryKey, vecVersions, jsLastBacktest, pErr);   // 20261112 ZJH 原子写
        pOld->nWrites.fetch_add(1);   // 20261112 ZJH 这份清单写过一次：缓存要重读（成败都加）
        return bSaved;
    }
    const std::shared_ptr<ManifestSlot> pNew = manifestSlotFor(strNewPath);   // 20261112 ZJH 新清单的登记项
    QByteArray baNewBefore;        // 20261112 ZJH 遗留修 1：覆盖模式下被覆盖的原文（失败时写回）
    bool bNewExisted = false;      // 20261112 ZJH 遗留修 1：覆盖之前新位置有没有清单
    {
        const std::lock_guard<std::mutex> guard(pNew->mtx);   // 20261112 ZJH 锁新清单
        if (bOverwriteNew && QFile::exists(strNewPath)) {     // 20261112 ZJH 遗留修 1：要覆盖：先把原文读下来
            QFile fBefore(strNewPath);                         // 20261112 ZJH 被覆盖的那份
            if (!fBefore.open(QIODevice::ReadOnly)) {          // 20261112 ZJH 读不了就不敢覆盖
                if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单读不了（被占用？）：%1").arg(strNewPath);   // 20261112 ZJH 写原因
                return false;
            }
            baNewBefore = fBefore.readAll();   // 20261112 ZJH 原文
            bNewExisted = true;                // 20261112 ZJH 记下原来有
        } else if (QFile::exists(strNewPath)) {   // 20261112 ZJH 新位置上已经有清单（别人的版本）：不覆盖
            if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "新名字下已经有一份版本清单：%1").arg(strNewPath);   // 20261112 ZJH 写原因
            return false;
        }
        const bool bSaved = save(strNewPath, strNewEntryKey, vecVersions, jsLastBacktest, pErr);   // 20261112 ZJH 写到新位置
        pNew->nWrites.fetch_add(1);   // 20261112 ZJH 新清单写过一次：缓存要重读
        if (!bSaved) return false;    // 20261112 ZJH 写不成：旧清单还在，整步不生效
    }
    if (bOldExists && !bKeepOld) {   // 20261112 ZJH 新的写成了才删旧的（遗留修 1：bKeepOld 时旧的留给别的配方）
        const std::lock_guard<std::mutex> guard(pOld->mtx);   // 20261112 ZJH 锁旧清单
        const bool bRemoved = QFile::remove(strOldPath);      // 20261112 ZJH 删旧清单文件
        pOld->nWrites.fetch_add(1);   // 20261112 ZJH 旧清单变了：缓存要重读
        if (!bRemoved) {   // 20261112 ZJH 删不掉（只读 / 被占用）：新写的撤掉，整步不生效（不留两份）
            const std::lock_guard<std::mutex> guardNew(pNew->mtx);   // 20261112 ZJH 锁新清单（先旧后新：本函数里别处不会反过来拿）
            QFile::remove(strNewPath);       // 20261112 ZJH 撤掉刚写的新清单
            if (bNewExisted) {               // 20261112 ZJH 遗留修 1：覆盖模式：把被覆盖的原文写回去
                QFile fBack(strNewPath);     // 20261112 ZJH 原位置
                if (fBack.open(QIODevice::WriteOnly)) fBack.write(baNewBefore);   // 20261112 ZJH 写回原文
            }
            pNew->nWrites.fetch_add(1);      // 20261112 ZJH 新清单没了：缓存要重读
            if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "旧的版本清单删不掉（被占用？）：%1").arg(strOldPath);   // 20261112 ZJH 写原因
            return false;
        }
    }
    return true;   // 20261112 ZJH 完成
}

// 20261111 ZJH S3 修：把一份清单收成 .orphan（见头文件）
bool TemplateVersionStore::archiveEntry(const QString& strStation, const QString& strFileKey, QString* pErr, QString* pArchivedTo) {
    const QString strPath = manifestPath(strStation, strFileKey);   // 20261111 ZJH 清单
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);   // 20261111 ZJH 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);   // 20261111 ZJH 锁这份清单
    if (!QFile::exists(strPath)) return true;   // 20261111 ZJH 没有清单：不用收
    const QString strTo = strPath.left(strPath.size() - 5) + QStringLiteral(".orphan-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddTHHmmsszzz")) + QStringLiteral(".json");   // 20261111 ZJH 收走后的文件名：<文件键>.orphan-<时刻>.json
    if (!QFile::rename(strPath, strTo)) {   // 20261111 ZJH 改名收走
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单收不走（被占用？）：%1").arg(strPath);   // 20261111 ZJH 写原因
        return false;   // 20261111 ZJH 拒绝 / 失败
    }
    pSlot->nWrites.fetch_add(1);   // 20261111 ZJH 清单没了：缓存要重读
    if (pArchivedTo) *pArchivedTo = strTo;   // 20261111 ZJH 告诉调用方收到哪了
    return true;   // 20261111 ZJH 完成
}

// 20261111 ZJH S3c（评审 N1 / N2）：清单里记的条目键。清单不在 / 读不出 / 没记条目键交回假
bool TemplateVersionStore::entryKeyOf(const QString& strStation, const QString& strFileKey, QString* pEntryKey) const {
    const QString strPath = manifestPath(strStation, strFileKey);           // 20261111 ZJH 清单路径
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);   // 20261111 ZJH 这份清单的登记项（锁在里面）
    const std::lock_guard<std::mutex> guard(pSlot->mtx);                    // 20261111 ZJH 读期间别人不许提交写
    QFile fManifest(strPath);                                               // 20261111 ZJH 清单文件
    if (!fManifest.open(QIODevice::ReadOnly)) return false;                 // 20261111 ZJH 不在 / 打不开：没有条目键
    const QJsonObject oRoot = QJsonDocument::fromJson(fManifest.readAll()).object();   // 20261111 ZJH 解析
    const QString strKey = oRoot.value(QStringLiteral("entry")).toString();            // 20261111 ZJH 记的条目键
    if (strKey.isEmpty()) return false;                                     // 20261111 ZJH 老格式没记
    if (pEntryKey) *pEntryKey = strKey;                                     // 20261111 ZJH 交出去
    return true;                                                            // 20261111 ZJH 读到了
}

// 20261111 ZJH S3c（评审 N1）：两个文件键是不是同一个清单文件（Windows 上大小写不敏感，只差大小写 = 同一个）
bool TemplateVersionStore::sameManifest(const QString& strStation, const QString& strFileKeyA, const QString& strFileKeyB) const {
    return manifestLockKey(manifestPath(strStation, strFileKeyA)) == manifestLockKey(manifestPath(strStation, strFileKeyB));   // 20261111 ZJH 按锁键比（同一套规范化）
}

// 20261111 ZJH S3c（评审 N2）：把 archiveEntry 收走的文件搬回 strFileKey 的清单位置
bool TemplateVersionStore::restoreArchived(const QString& strArchivedPath, const QString& strStation, const QString& strFileKey, QString* pErr) {
    const QString strPath = manifestPath(strStation, strFileKey);           // 20261111 ZJH 要搬回的位置
    const std::shared_ptr<ManifestSlot> pSlot = manifestSlotFor(strPath);   // 20261111 ZJH 这份清单的登记项
    const std::lock_guard<std::mutex> guard(pSlot->mtx);   // 20261111 ZJH 锁这份清单
    if (!QFile::exists(strArchivedPath)) {   // 20261111 ZJH 收走的文件不在了
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "收走的版本清单不在了：%1").arg(strArchivedPath);   // 20261111 ZJH 写原因
        return false;   // 20261111 ZJH 拒绝 / 失败
    }
    if (QFile::exists(strPath)) {            // 20261111 ZJH 那里已经有清单：不覆盖（收走的那份原样留着）
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "新名字下已经有一份版本清单：%1").arg(strPath);   // 20261111 ZJH 写原因
        return false;   // 20261111 ZJH 拒绝 / 失败
    }
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261111 ZJH 目录先在
    if (!QFile::rename(strArchivedPath, strPath)) {     // 20261111 ZJH 搬回去
        if (pErr) *pErr = QCoreApplication::translate("TemplateVersions", "版本清单搬不回去（被占用？）：%1").arg(strPath);   // 20261111 ZJH 写原因
        return false;   // 20261111 ZJH 拒绝 / 失败
    }
    pSlot->nWrites.fetch_add(1);   // 20261111 ZJH 清单又在了：缓存要重读
    return true;   // 20261111 ZJH 完成
}

// 20261112 ZJH S3d（评审建议 4）：两个条目键是不是同一个。大小写口径同清单文件名（Windows 文件系统不分大小写，只差大小写的两个名字落在同一份清单上）
bool sameEntryKey(const QString& strKeyA, const QString& strKeyB) {
#ifdef Q_OS_WIN  // 20261112 ZJH Windows 平台
    return strKeyA.compare(strKeyB, Qt::CaseInsensitive) == 0;   // 20261112 ZJH Windows：不分大小写
#else            // 20261112 ZJH 其余平台
    return strKeyA == strKeyB;                                   // 20261112 ZJH 类 Unix：大小写敏感，原样比
#endif
}

// 20261031 ZJH 本进程对某份清单提交过几次写，供清单缓存判断要不要重读
quint64 manifestWriteSerial(const QString& strManifestPath) {
    return manifestSlotFor(strManifestPath)->nWrites.load();   // 20261015 ZJH Q12c-T3 本进程对这份清单提交过几次写（没写过 = 0）
}

// 20261031 ZJH 两份建模参数是否相同：键集相同且逐键值相同
bool sameModelParams(const QVariantMap& a, const QVariantMap& b) {
    if (a.size() != b.size()) return false;   // 20261011 ZJH 键集不同
    for (auto it = a.cbegin(); it != a.cend(); ++it) {  // 20261031 ZJH 逐键比
        const auto jt = b.constFind(it.key());          // 20261031 ZJH 在 b 里找同名键
        if (jt == b.cend()) return false;               // 20261031 ZJH b 里没有这个键
        if (!sameValue(it.value(), jt.value())) return false;  // 20261031 ZJH 值不同
    }
    return true;  // 20261031 ZJH 全部相同
}

// 20261031 ZJH 线上版本号：参数与当前建模参数相同的版本里号最大的，没有返回 0
int onlineVersion(const QVector<TemplateVersion>& vec, const QVariantMap& current) {
    int nBest = 0;   // 20261011 ZJH 相同的里面号最大的
    for (const TemplateVersion& v : vec) {  // 20261031 ZJH 逐个版本看
        if (v.nVersion > nBest && sameModelParams(v.params, current)) nBest = v.nVersion;  // 20261031 ZJH 号更大且参数相同就记下
    }
    return nBest;  // 20261031 ZJH 返回线上版本号，0 表示没有
}

// 20261031 ZJH 文件内容的 MD5（十六进制），读不到返回空串
QString fileMd5(const QString& strAbsPath) {
    QFile f(strAbsPath);  // 20261031 ZJH 要算指纹的文件
    if (!f.open(QIODevice::ReadOnly)) return QString();   // 20261011 ZJH 读不到：空串
    QCryptographicHash h(QCryptographicHash::Md5);        // 20261031 ZJH MD5 计算器
    if (!h.addData(&f)) return QString();                 // 20261031 ZJH 读文件失败
    return QString::fromLatin1(h.result().toHex());       // 20261031 ZJH 返回十六进制串
}

// 20261031 ZJH 把模板用到的文件路径表转成带 MD5 的引用表，pKnownMd5 里有的直接用
QVector<TemplateFileRef> templateFileRefs(const QStringList& lstRelPaths, const QString& strRecipesDir, const QHash<QString, QString>* pKnownMd5) {
    QVector<TemplateFileRef> out;  // 20261031 ZJH 结果
    QSet<QString> setSeen;   // 20261011 ZJH 同一路径只记一次
    for (const QString& p : lstRelPaths) {  // 20261031 ZJH 逐个路径
        if (p.isEmpty() || setSeen.contains(p)) continue;  // 20261031 ZJH 空路径与重复路径跳过
        setSeen.insert(p);                  // 20261031 ZJH 登记已见
        // 20261015 ZJH Q12c-T5：预先算好的直接用（候选文件从不覆盖、原有那份是点训练那一刻的内容），表里没有的现算
        const auto itKnown = pKnownMd5 ? pKnownMd5->constFind(p) : QHash<QString, QString>::const_iterator();   // 20261015 ZJH 在预算表里找（没给表 = 空迭代器，不用）
        const bool bKnown = pKnownMd5 && itKnown != pKnownMd5->cend();   // 20261015 ZJH 表里有这一份
        out.push_back(TemplateFileRef{p, bKnown ? itKnown.value() : fileMd5(resolveIn(strRecipesDir, p))});   // 20261015 ZJH 有就用、没有现算
    }
    return out;  // 20261031 ZJH 返回引用表
}

// 20261031 ZJH 预先算好一批文件的 MD5，供之后建版时直接用
QHash<QString, QString> templateFileMd5s(const QStringList& lstRelPaths, const QString& strRecipesDir) {
    QHash<QString, QString> hashMd5;   // 20261015 ZJH 相对路径 → 指纹
    for (const QString& p : lstRelPaths) {   // 20261015 ZJH 逐个路径
        if (p.isEmpty() || hashMd5.contains(p)) continue;   // 20261015 ZJH 空路径跳过、同一路径只算一次
        hashMd5.insert(p, fileMd5(resolveIn(strRecipesDir, p)));   // 20261015 ZJH 读不到 = 空串（与 templateFileRefs 同口径）
    }
    return hashMd5;   // 20261015 ZJH 交回
}

// 20261031 ZJH 核某个版本用到的文件是否都还在、内容是否与建版时一致，pWhy 输出原因
bool verifyVersionFiles(const TemplateVersion& v, const QString& strRecipesDir, QString* pWhy) {
    for (const TemplateFileRef& f : v.files) {  // 20261031 ZJH 逐个文件核
        const QString strAbs = resolveIn(strRecipesDir, f.strPath);  // 20261031 ZJH 文件的绝对路径
        if (!QFile::exists(strAbs)) {           // 20261031 ZJH 文件不在了
            // 20261031 ZJH 报出版本号与文件路径
            if (pWhy) *pWhy = QCoreApplication::translate("TemplateVersions", "v%1 用到的文件不在了：%2").arg(v.nVersion).arg(f.strPath);
            return false;                       // 20261031 ZJH 不一致
        }
        if (!f.strMd5.isEmpty() && fileMd5(strAbs) != f.strMd5) {  // 20261031 ZJH 记了 MD5 且对不上
            // 20261031 ZJH 报出版本号与文件路径
            if (pWhy) *pWhy = QCoreApplication::translate("TemplateVersions", "v%1 用到的文件被改过（内容和生效时不一样）：%2").arg(v.nVersion).arg(f.strPath);
            return false;  // 20261031 ZJH 不一致
        }
    }
    return true;           // 20261031 ZJH 全部一致
}

}   // namespace quartz::vision
