// 20260927 ZJH ②-V1：见 FileFormat.h 头注
#include "FileFormat.h"
#include "Flow.h"   // 20261011 ZJH Q2d：按边判要的格式版本

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20261031 ZJH 判一个文件的 JSON 根对象是否比本程序认得的格式版本更新，更新就给出拒绝原因
bool formatTooNew(const QJsonObject& o, const QString& strWhat, QString* pErr) {
    const int nVersion = o.value(QStringLiteral("version")).toInt(1);   // 缺键 = 1：有版本号之前存的文件
    if (nVersion <= kFileFormatVersion) return false;                  // 同版或更旧：照常打开
    // 报错要说清三件事：是哪种文件、差在哪、为什么不「尽量打开」——打开再存盘会把新版本的内容丢掉
    if (pErr) {
        *pErr = QCoreApplication::translate("FileFormat", "%1的格式版本是 %2，本程序只认到 %3——它是更新版本的 Quartz 存的。请升级程序后再打开"  // 20261031 ZJH 拼出拒绝原因：文件种类、文件里的版本、本程序最高能认的版本
                               "（用本程序打开再存盘会丢掉新版本的内容，所以直接拒绝）")
                    .arg(strWhat)
                    .arg(nVersion)
                    .arg(kFileFormatVersion);
    }
    return true;   // 比本程序新：拒绝
}

// 20261031 ZJH 读出磁盘上 JSON 文件的格式版本，文件不在或读不了、解析失败都返回 0
int fileFormatVersionOf(const QString& strPath) {
    QFile file(strPath);  // 20261031 ZJH 要读的文件
    if (!file.open(QIODevice::ReadOnly)) return 0;   // 不在 / 读不了：没有可被覆盖的新版本内容
    QJsonParseError err;  // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);  // 20261031 ZJH 整个文件读进来按 JSON 解析
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return 0;   // 坏文件：不算「更新版本」，由调用方按原规则处理
    return doc.object().value(QStringLiteral("version")).toInt(1);           // 没写 = 1
}

// 20261031 ZJH 存盘前检查：磁盘上已有的文件若是更新版本的程序存的，就拒绝覆盖
bool refuseOverwriteNewer(const QString& strPath, QString* pErr) {
    const int nOnDisk = fileFormatVersionOf(strPath);  // 20261031 ZJH 磁盘上那份文件的格式版本
    if (nOnDisk <= kFileFormatVersion) return false;   // 不在 / 同版 / 更旧 / 坏文件：照原规则写
    if (pErr) {  // 20261031 ZJH 调用方要原因才拼
        // 不再说「或另存为别的文件」：界面上的另存为（另存为新配方）写的仍是同一个流程文件
        *pErr = QCoreApplication::translate("FileFormat", "%1 是更新版本的 Quartz 存的（格式版本 %2，本程序只认到 %3），本程序存会丢掉它认不得的内容——请升级程序后再保存")
                    .arg(strPath)
                    .arg(nOnDisk)
                    .arg(kFileFormatVersion);
    }
    return true;   // 拒绝
}

// 20261031 ZJH 按流程内容算出存盘需要的最低格式版本
int requiredFormatVersion(const Flow& flow) {
    for (const FlowEdge& e : flow.edges) {  // 20261031 ZJH 逐条看连线，有默认支（else 边）就要用新格式
        if (e.isElse()) return 2;   // 20261011 ZJH 有默认支：旧程序（只认到 1）必须拒开
    }
    return 1;   // 20261011 ZJH 没有默认支：格式与 1 逐字相同，写 1 让旧程序照旧能开
}

}   // namespace quartz::vision
