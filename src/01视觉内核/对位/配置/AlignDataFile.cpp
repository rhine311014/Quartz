// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位运行数据文件的文件头与原子读写（约定见 AlignDataFile.h）
#include "AlignDataFile.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QCryptographicHash>  // 文件指纹的内容哈希
#include <QDateTime>          // 文件指纹的修改时间
#include <QDir>               // QDir::mkpath：建父目录；目录逐项删除
#include <QFile>              // 读文件
#include <QFileInfo>          // 父目录、是否存在、是否链接
#include <QJsonDocument>      // JSON 解析与序列化
#include <QJsonParseError>    // 解析错误
#include <QSaveFile>          // 原子写
#include <chrono>             // std::chrono::milliseconds：重试间隔
#include <thread>             // std::this_thread::sleep_for：重试间隔

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kWriteAttempts = 3;       // 20261005 ZJH 整次写入最多试几次（Windows 上目标被别的进程短暂占用时替换会失败）
constexpr int kWriteRetryGapMs = 20;    // 20261005 ZJH 两次尝试之间等多久（ms）

// 20261005 ZJH 一次 QSaveFile 写入提交；失败返回假并写原因（盘上原文件不动）
bool writeOnce(const QString& strPath, const QByteArray& bytes, QString* pErr) {
    QSaveFile file(strPath);                         // 20261005 ZJH 写到同目录临时文件，commit 时原子替换
    if (!file.open(QIODevice::WriteOnly)) {          // 20261005 ZJH 打不开（目录只读、路径是目录…）
        // 20261031 ZJH 报出路径与系统给的原因
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件写不了：%1（%2）").arg(strPath, file.errorString()));
    }
    if (file.write(bytes) != bytes.size()) {         // 20261005 ZJH 写不全（磁盘满）
        file.cancelWriting();                        // 20261005 ZJH 放弃：临时文件删掉，原文件不动
        // 20261031 ZJH 报出没写全的文件路径
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件写入不完整：%1").arg(strPath));
    }
    if (!file.commit()) {                            // 20261005 ZJH 刷盘或替换失败
        // 20261031 ZJH 报出路径与系统给的原因
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件提交失败：%1（%2）").arg(strPath, file.errorString()));
    }
    return true;   // 20261005 ZJH 成功
}

}  // namespace

// 20261031 ZJH 读并核对文件头：版本不能比本程序新，种类必须是 szKind，pnVersion 输出读到的版本
bool alignReadEnvelope(AlignJsonIn& in, const char* szKind, int* pnVersion, QString* pErr) {
    int nVersion = 1;                                                            // 20261005 ZJH 缺键按 1（有版本号之前的文件）
    if (!in.optInt("version", &nVersion, 1, 1000000, pErr)) return false;        // 20261005 ZJH 类型或范围不对
    if (nVersion > kAlignDataFormatVersion) {                                    // 20261005 ZJH 比本程序新：拒绝（新语义会被静默丢掉）
        // 20261031 ZJH 报出路径、文件版本与本程序认得的版本
        return fail(pErr, QCoreApplication::translate("AlignData", "%1 的格式版本 %2 比本程序认得的 %3 新，请用更新版本的程序打开")
                              .arg(in.basePath()).arg(nVersion).arg(kAlignDataFormatVersion));
    }
    QString strKind;                                                             // 20261005 ZJH 文件种类
    if (!in.optString("kind", &strKind, pErr)) return false;                     // 20261005 ZJH 类型不对
    if (strKind != QString::fromLatin1(szKind)) {                                // 20261005 ZJH 种类对不上：拷错文件比读失败更糟
        // 20261031 ZJH 报出路径、实际种类与应有种类
        return fail(pErr, QCoreApplication::translate("AlignData", "%1 的文件种类是「%2」，应为「%3」")
                              .arg(in.basePath(), strKind, QString::fromLatin1(szKind)));
    }
    if (pnVersion != nullptr) {   // 20261005 ZJH 调用方要版本
        *pnVersion = nVersion;    // 20261005 ZJH 输出
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 写文件头：本程序的格式版本与文件种类
void alignWriteEnvelope(QJsonObject* po, const char* szKind) {
    po->insert(QStringLiteral("version"), kAlignDataFormatVersion);    // 20261005 ZJH 写本程序的格式版本
    po->insert(QStringLiteral("kind"), QString::fromLatin1(szKind));   // 20261005 ZJH 文件种类
}

// 20261031 ZJH 不经完整解析，只取盘上文件头里的版本号，读不了返回 0
int alignFileVersionOf(const QString& strPath) {
    QFile file(strPath);                                   // 20261005 ZJH 盘上的文件
    if (!file.open(QIODevice::ReadOnly)) {                 // 20261005 ZJH 不在或读不了
        return 0;                                          // 20261005 ZJH 0 = 无从比较
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());   // 20261005 ZJH 解析
    if (!doc.isObject()) {                                 // 20261005 ZJH 不是 JSON 对象
        return 0;                                          // 20261005 ZJH 无从比较
    }
    return doc.object().value(QStringLiteral("version")).toInt(1);   // 20261005 ZJH 缺键按 1
}

// 20261031 ZJH 读一个对位数据文件成 JSON 对象，文件不在不算错，pbExists 输出在不在
bool alignReadJsonFile(const QString& strPath, QJsonObject* pOut, bool* pbExists, QString* pErr) {
    if (!QFileInfo::exists(strPath)) {   // 20261005 ZJH 文件不存在：不是错误，交调用方按缺省处理
        *pbExists = false;               // 20261005 ZJH 告诉调用方没有文件
        *pOut = QJsonObject();           // 20261005 ZJH 空对象
        return true;                     // 20261005 ZJH 成功
    }
    *pbExists = true;                    // 20261005 ZJH 文件在
    QFile file(strPath);                 // 20261005 ZJH 打开读
    if (!file.open(QIODevice::ReadOnly)) {   // 20261005 ZJH 存在却打不开（权限、被占用）
        // 20261031 ZJH 报出路径与系统给的原因
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件打不开：%1（%2）").arg(strPath, file.errorString()));
    }
    QJsonParseError parseErr{};                                                  // 20261005 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);   // 20261005 ZJH 解析
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {         // 20261005 ZJH 坏 JSON（写一半、手改坏）
        // 20261031 ZJH 报出路径、解析错误与出错位置
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件不是合法 JSON 对象：%1（%2 @%3）")
                              .arg(strPath, parseErr.errorString()).arg(parseErr.offset));
    }
    *pOut = doc.object();   // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261031 ZJH 原子写对位数据文件：先拦非有限数与更高版本的旧文件，再建目录、带重试写入
bool alignWriteJsonFile(const QString& strPath, const QJsonObject& o, QString* pErr) {
    const QString strBad = alignFirstNonFinite(o, QString());   // 20261005 ZJH 非有限数：Qt 会写成 null，读回来就变了
    if (!strBad.isEmpty()) {                                    // 20261005 ZJH 有就拒绝（宁可不写，也不写一份读不回来的文件）
        // 20261031 ZJH 报出文件与第一处非有限数的路径
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件 %1 里 %2 不是有限数，拒绝写入").arg(strPath, strBad));
    }
    const int nDiskVersion = alignFileVersionOf(strPath);       // 20261005 ZJH 盘上那份的版本
    if (nDiskVersion > kAlignDataFormatVersion) {               // 20261005 ZJH 更新版本的程序存的：不拿本程序的格式盖掉
        // 20261031 ZJH 报出文件、盘上版本与本程序版本
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它")
                              .arg(strPath).arg(nDiskVersion).arg(kAlignDataFormatVersion));
    }
    const QString strDir = QFileInfo(strPath).absolutePath();   // 20261005 ZJH 父目录
    if (!QDir().mkpath(strDir)) {                               // 20261005 ZJH 建不了（同名文件挡路、无权限）
        // 20261031 ZJH 报出建不了的目录
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录建不了：%1").arg(strDir));
    }
    const QByteArray bytes = QJsonDocument(o).toJson(QJsonDocument::Indented);   // 20261005 ZJH 缩进格式：现场能直接看、diff 友好
    QString strLastErr;                                          // 20261005 ZJH 最后一次失败的原因
    for (int nAttempt = 0; nAttempt < kWriteAttempts; ++nAttempt) {   // 20261005 ZJH 有限次重试，边界 = kWriteAttempts
        if (writeOnce(strPath, bytes, &strLastErr)) {            // 20261005 ZJH 这一次成功
            return true;                                         // 20261005 ZJH 返回成功
        }
        if (nAttempt + 1 < kWriteAttempts) {                     // 20261005 ZJH 还有下一次：稍等再试
            std::this_thread::sleep_for(std::chrono::milliseconds(kWriteRetryGapMs));   // 20261005 ZJH 让占用方放手
        }
    }
    return fail(pErr, strLastErr);   // 20261005 ZJH 全部失败：报最后一次的原因（原文件没动）
}

// 20261031 ZJH 品种文件名主干：品种号从 0 起，文件名从 001 起
QString alignProductFileStem(int nProductIndex) {
    return QStringLiteral("%1").arg(nProductIndex + 1, 3, 10, QLatin1Char('0'));   // 20261005 ZJH 返回 001、002…（超过 999 自然变 4 位）
}

// 20261031 ZJH 这一项本身是不是链接（符号链接或联接点），不解引用
bool alignIsLink(const QString& strPath) {
    const QFileInfo fi(strPath);                         // 20261005 ZJH 不解引用地看这一项本身
    return fi.isSymbolicLink() || fi.isJunction();       // 20261005 ZJH 符号链接或联接点（isSymLink / NoSymLinks 认不出联接点，必须另问 isJunction）
}

// 20261031 ZJH 删一个文件或整棵目录：遇到链接只删链接本身、不进去，删不掉时写原因
bool alignRemoveTree(const QString& strPath, QString* pErr) {
    const QFileInfo fi(strPath);                                              // 20261005 ZJH 要删的这一项
    const bool bLink = fi.isSymbolicLink() || fi.isJunction();               // 20261005 ZJH 是不是链接（悬空的链接 exists() 为假，要单独认）
    if (!fi.exists() && !bLink) {                                             // 20261005 ZJH 本来就没有
        return true;                                                          // 20261005 ZJH 算成功
    }
    if (bLink) {                                                              // 20261005 ZJH 链接：只删链接本身，绝不进去
        if (QDir().rmdir(strPath) || QFile::remove(strPath)) {               // 20261005 ZJH 目录型链接（联接点 / 目录符号链接）用 rmdir，文件型用 remove
            return true;                                                      // 20261005 ZJH 链接删掉了，目标原样
        }
        return fail(pErr, QCoreApplication::translate("AlignData", "删不掉链接：%1").arg(strPath));  // 20261031 ZJH 链接删不掉
    }
    if (!fi.isDir()) {                                                        // 20261005 ZJH 普通文件
        if (QFile::remove(strPath)) {                                         // 20261005 ZJH 直接删
            return true;                                                      // 20261005 ZJH 成功
        }
        QFile::setPermissions(strPath, QFile::ReadOwner | QFile::WriteOwner);  // 20261005 ZJH 只读文件先去掉只读再试一次
        if (QFile::remove(strPath)) {                                         // 20261005 ZJH 再删
            return true;                                                      // 20261005 ZJH 成功
        }
        return fail(pErr, QCoreApplication::translate("AlignData", "删不掉文件（是否被别的程序打开？）：%1").arg(strPath));  // 20261031 ZJH 去掉只读后仍删不掉
    }
    // 20261005 ZJH 目录：逐项删（含隐藏、系统项与悬空链接），子目录递归；每一项都先判链接
    // 20261031 ZJH 列出目录下全部项，含隐藏、系统项，不含点目录
    const QFileInfoList lstEntries = QDir(strPath).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : lstEntries) {                               // 20261005 ZJH 逐项，边界 = 目录项数
        if (!alignRemoveTree(entry.filePath(), pErr)) {                       // 20261005 ZJH 递归删（链接只删链接）
            return false;                                                     // 20261005 ZJH 有一项删不掉：停（原因已写）
        }
    }
    if (!QDir().rmdir(strPath)) {                                             // 20261005 ZJH 删空目录本身
        return fail(pErr, QCoreApplication::translate("AlignData", "删不掉目录（是否被别的程序占用？）：%1").arg(strPath));  // 20261031 ZJH 子项删完后空目录本身删不掉
    }
    return true;   // 20261005 ZJH 整棵删掉了
}

// 20261031 ZJH 递归找目录下版本最高的 JSON 数据文件，pstrFile 输出它的路径，目录不在返回 0
int alignNewestVersionIn(const QString& strDir, QString* pstrFile) {
    int nNewest = 0;                                                          // 20261005 ZJH 见过的最高版本
    const QFileInfo fiDir(strDir);                                            // 20261005 ZJH 目录本身
    if (!fiDir.isDir()) {                                                     // 20261005 ZJH 不在（或不是目录）
        return 0;                                                             // 20261005 ZJH 无从比较
    }
    // 20261031 ZJH 列出目录下全部项，含隐藏、系统项，不含点目录
    const QFileInfoList lstEntries = QDir(strDir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : lstEntries) {                               // 20261005 ZJH 逐项
        if (entry.isSymbolicLink() || entry.isJunction()) {                   // 20261005 ZJH 链接：不跟进去（那不是这套数据的一部分）
            continue;                                                         // 20261005 ZJH 下一项
        }
        QString strHere;                                                      // 20261005 ZJH 这一项里版本最高的文件
        int nHere = 0;                                                        // 20261005 ZJH 这一项的版本
        if (entry.isDir()) {                                                  // 20261005 ZJH 子目录：递归
            nHere = alignNewestVersionIn(entry.filePath(), &strHere);         // 20261031 ZJH 子目录里的最高版本与对应文件
        } else if (entry.suffix().compare(QStringLiteral("json"), Qt::CaseInsensitive) == 0) {   // 20261005 ZJH JSON 文件
            nHere = alignFileVersionOf(entry.filePath());                    // 20261005 ZJH 读文件头版本（读不了 = 0）
            strHere = entry.filePath();                                       // 20261005 ZJH 记路径
        }
        if (nHere > nNewest) {                                                // 20261005 ZJH 更高
            nNewest = nHere;                                                  // 20261005 ZJH 记下
            if (pstrFile != nullptr) {                                        // 20261005 ZJH 调用方要路径
                *pstrFile = strHere;                                          // 20261005 ZJH 点名到具体文件
            }
        }
    }
    return nNewest;   // 20261005 ZJH 返回最高版本
}

// 20261031 ZJH 文件指纹：大小、修改时间与内容哈希拼在一起，用来判断文件被别处换过没有
QByteArray alignFileFingerprint(const QString& strPath) {
    QFile file(strPath);                                     // 20261005 ZJH 要取指纹的文件
    if (!file.open(QIODevice::ReadOnly)) {                   // 20261005 ZJH 不在或读不了
        return QByteArray();                                 // 20261005 ZJH 空 = 没有文件
    }
    const QByteArray bytes = file.readAll();                 // 20261005 ZJH 全部内容（品种表几十 KB，读一遍代价可忽略）
    const QFileInfo fi(strPath);                             // 20261005 ZJH 修改时间：内容逐字相同的整套替换也认得出（新文件的时间不同）
    QByteArray baPrint = QByteArray::number(bytes.size());   // 20261005 ZJH 大小
    baPrint += '|';                                          // 20261005 ZJH 分隔
    baPrint += QByteArray::number(fi.lastModified().toMSecsSinceEpoch());   // 20261005 ZJH 修改时间（距纪元 ms，与时区无关）
    baPrint += '|';                                          // 20261005 ZJH 分隔
    baPrint += QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex();          // 20261005 ZJH 内容哈希
    return baPrint;                                          // 20261005 ZJH 返回指纹
}

}  // namespace quartz::align
