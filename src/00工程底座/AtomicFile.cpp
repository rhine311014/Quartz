// 20261021 ZJH HC13-P1：原子写（见 AtomicFile.h 头注）
#include "AtomicFile.h"

#include "Logger.h"   // 20261021 ZJH 备份失败只记一条警告

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>   // 20261021 ZJH 评审 A-I4：looksLikeJsonObject
#include <QSaveFile>

namespace quartz::foundation {

// 20261031 ZJH 由目标路径算出它的备份文件路径
QString backupPathOf(const QString& strPath) {
    return strPath + QStringLiteral(".bak");   // 20261021 ZJH 同目录、同名加 .bak
}

// 20261031 ZJH JSON 文件「像样」的判据：能解析成 JSON 对象
bool looksLikeJsonObject(const QByteArray& bytes) {
    return QJsonDocument::fromJson(bytes).isObject();   // 20261021 ZJH 解析不了 / 不是对象 = 不像样
}

// 20261031 ZJH 原子写：先写同目录临时文件，commit 时整份替换目标，任何一步失败目标一字不动
bool writeFileAtomic(const QString& strPath, const QByteArray& bytes, bool bKeepBak, QString* pErr,
                     const std::function<bool(const QByteArray&)>& fnTargetOk) {
    const QFileInfo info(strPath);   // 20261021 ZJH 目标的路径信息
    // 20261021 ZJH 目录不在先建（新方案存到新目录是常见路径）；建不了就失败——QSaveFile 的临时文件也要落在这个目录里
    if (!QDir().mkpath(info.absolutePath())) {
        // 20261031 ZJH 调用方要错误文本时，写上建不了的那个目录
        if (pErr) *pErr = QCoreApplication::translate("quartz::foundation::AtomicFile", "建不了目录：%1").arg(info.absolutePath());
        return false;   // 20261021 ZJH 目标没碰
    }
    QSaveFile file(strPath);   // 20261021 ZJH 写同目录的临时文件，commit 才替换目标
    // 20261021 ZJH 不许退化成直接写目标（缺省就是关的，这里写明：目录只读、临时文件建不了时宁可失败，也不要非原子地覆盖）
    file.setDirectWriteFallback(false);
    // 20261031 ZJH 打开临时文件失败（目录只读、没权限等）
    if (!file.open(QIODevice::WriteOnly)) {
        // 20261031 ZJH 写原因：目标路径加系统给的错误文本
        if (pErr) *pErr = QCoreApplication::translate("quartz::foundation::AtomicFile", "写不了文件：%1（%2）").arg(strPath, file.errorString());
        return false;   // 20261021 ZJH 目标没碰
    }
    // 20261021 ZJH 写满全部字节：write 返回值不等于长度 = 磁盘满 / 设备断开
    if (file.write(bytes) != bytes.size()) {
        const QString strWhy = file.errorString();   // 20261021 ZJH 先取原因（cancelWriting 之后就没了）
        file.cancelWriting();                        // 20261021 ZJH 放弃：临时文件丢掉，目标不动
        // 20261031 ZJH 写原因：目标路径加写入时的错误文本
        if (pErr) *pErr = QCoreApplication::translate("quartz::foundation::AtomicFile", "文件写入不完整：%1（%2）").arg(strPath, strWhy);
        return false;  // 20261031 ZJH 目标没碰
    }
    // 20261021 ZJH 替换之前留一份上一版：读坏了（断电在 commit 之后、系统没刷盘）还有退路
    if (bKeepBak && info.exists()) {
        bool bRefresh = true;   // 20261021 ZJH 这一次刷不刷新 bak
        if (fnTargetOk) {       // 20261021 ZJH 评审 A-I4：目标现在的内容不像样（修复性存盘）——不刷新，旧 bak 是唯一的好版本
            QFile fCur(strPath);  // 20261031 ZJH 打开目标现在的内容来检查
            bRefresh = fCur.open(QIODevice::ReadOnly) && fnTargetOk(fCur.readAll());  // 20261031 ZJH 读得出来且判据认可，才刷新 bak
            // 20261031 ZJH 读不出或不像样：记一条警告，留着上一份好的 bak
            if (!bRefresh) QZ_LOGW("AtomicFile", QStringLiteral("%1 现在的内容读不成，本次保存不刷新备份（留着上一份好的）").arg(strPath));
        }
        // 20261031 ZJH 需要刷新 bak：先复制到临时名，成功了再换名盖掉旧 bak
        if (bRefresh) {
            const QString strBak = backupPathOf(strPath);                  // 20261021 ZJH 备份路径
            const QString strBakTmp = strBak + QStringLiteral(".tmp");     // 20261021 ZJH 先复制到临时名：复制失败不碰旧 bak
            QFile::remove(strBakTmp);                                      // 20261021 ZJH 上一次残留的临时名（QFile::copy 不覆盖已有文件）
            // 20261031 ZJH 复制目标到临时名失败（只读、被占用）
            if (!QFile::copy(strPath, strBakTmp)) {
                QZ_LOGW("AtomicFile", QStringLiteral("备份 %1 失败，本次保存不刷新备份").arg(strPath));   // 20261021 ZJH 只读、被占用：旧 bak 不动
            } else {  // 20261031 ZJH 复制成功：换名成正式 bak
                QFile::remove(strBak);                                     // 20261021 ZJH Windows 上 rename 不覆盖：先删旧 bak（一瞬间只有临时名在）
                // 20261031 ZJH 换名失败只记警告，备份留在临时名上
                if (!QFile::rename(strBakTmp, strBak)) QZ_LOGW("AtomicFile", QStringLiteral("备份 %1 换名失败，备份留在 %2").arg(strPath, strBakTmp));
            }
        }
    }
    // 20261021 ZJH commit：刷盘 + 原子替换（失败时目标保持原样）
    if (!file.commit()) {
        // 20261031 ZJH 写原因：commit 时的错误文本
        if (pErr) *pErr = QCoreApplication::translate("quartz::foundation::AtomicFile", "文件落盘失败：%1（%2）").arg(strPath, file.errorString());
        return false;  // 20261031 ZJH 目标保持原样
    }
    return true;   // 20261021 ZJH 新内容已整份落盘
}

}
