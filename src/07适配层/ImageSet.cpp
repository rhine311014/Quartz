// 20260915 ZJH M3-T3：图集扫描与原判定（见 ImageSet.h 头注）
#include "ImageSet.h"
#include "PeerImageName.h"   // 20261111 ZJH 评审 G1：同组帧（_C<n>）文件名判据，扫图集时跳过它们

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 图集认的图片扩展名（小写，不带点）
QStringList imageSetExtensions() {
    // 20261031 ZJH png、bmp、jpg、jpeg、tif、tiff
    return {QStringLiteral("png"), QStringLiteral("bmp"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("tif"), QStringLiteral("tiff")};
}

// 20261031 ZJH 只按路径判原判定：1 是 OK，0 是 NG，-1 是不知道
int verdictHintOf(const QString& strRelativeName) {
    // 20260915 ZJH 先看子目录名（"NG/b.png" 的 "NG"），再看文件名前缀（"OK_a.png"）；都不认就 -1
    const qsizetype nSlash = strRelativeName.lastIndexOf(QLatin1Char('/'));   // 20260929 ZJH 最后一个 '/'，左边是子目录
    if (nSlash > 0) {  // 20261031 ZJH 带子目录：先看子目录名
        // 20261031 ZJH 取斜杠左边的最末一段目录名，转大写
        const QString strDir = strRelativeName.left(nSlash).section(QLatin1Char('/'), -1).toUpper();
        if (strDir == QLatin1String("OK")) return 1;  // 20261031 ZJH 子目录叫 OK
        if (strDir == QLatin1String("NG")) return 0;  // 20261031 ZJH 子目录叫 NG
    }
    const QString strFile = strRelativeName.mid(nSlash + 1).toUpper();  // 20261031 ZJH 文件名部分，转大写比较
    // 20261031 ZJH 文件名以 OK 加下划线或连字符开头
    if (strFile.startsWith(QLatin1String("OK_")) || strFile.startsWith(QLatin1String("OK-"))) return 1;
    // 20261031 ZJH 文件名以 NG 加下划线或连字符开头
    if (strFile.startsWith(QLatin1String("NG_")) || strFile.startsWith(QLatin1String("NG-"))) return 0;
    return -1;  // 20261031 ZJH 都不认：不知道
}

namespace {
// 20261031 ZJH 收一个目录里认得的图片，名字加上前缀（子目录名加斜杠）
void collect(const QDir& root, const QDir& dir, const QString& strPrefix, QVector<ImageSetEntry>* pOut, int* pSkippedPeers) {
    const QStringList lstExt = imageSetExtensions();  // 20261031 ZJH 认的扩展名
    // 20261031 ZJH 按名字顺序列出可读的文件
    for (const QFileInfo& fi : dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Name)) {
        if (!lstExt.contains(fi.suffix().toLower())) continue;  // 20261031 ZJH 扩展名不认的跳过
        // 20261111 ZJH 评审 G1：同组帧（…_S12_C2.bmp）不收：否则每件的图数翻 N 倍、「原判定 / 误判」统计失真；只计数，汇总里告诉用户
        if (abi::isPeerImageFileName(fi.fileName())) { if (pSkippedPeers) ++*pSkippedPeers; continue; }
        ImageSetEntry e;  // 20261031 ZJH 一张图的条目
        e.strPath = fi.absoluteFilePath();                      // 20261031 ZJH 绝对路径
        e.strName = strPrefix + fi.fileName();                  // 20261031 ZJH 相对图集目录的名字
        e.nHint = verdictHintOf(e.strName);                     // 20261031 ZJH 按路径判原判定
        pOut->push_back(e);  // 20261031 ZJH 收进结果
    }
    Q_UNUSED(root);          // 20261031 ZJH 根目录参数没用上
}
}   // namespace

// 20261031 ZJH 扫图集目录：本层加一层子目录，按相对名字排序，目录不存在交回假
bool scanImageSet(const QString& strDir, ImageSet* pSet, QString* pErr) {
    QDir dir(strDir);  // 20261031 ZJH 图集目录
    // 20261031 ZJH 目录不存在：写原因并交回假
    if (!dir.exists()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "目录不存在：%1").arg(strDir); return false; }
    ImageSet set;      // 20261031 ZJH 扫出来的图集
    set.strDir = dir.absolutePath();  // 20261031 ZJH 记绝对路径
    collect(dir, dir, QString(), &set.vecEntries, &set.nSkippedPeers);  // 20261031 ZJH 收本层的图（名字不带前缀）
    // 20260915 ZJH 一层子目录：OK/ NG/ 这种按判定分箱的图集很常见；不再往下递归——图集就是"一个目录"，深了就不是图集了
    for (const QFileInfo& sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        // 20261031 ZJH 子目录里的图，名字前缀是子目录名加斜杠
        collect(dir, QDir(sub.absoluteFilePath()), sub.fileName() + QLatin1Char('/'), &set.vecEntries, &set.nSkippedPeers);
    }
    // 20261031 ZJH 按相对名字排序
    std::sort(set.vecEntries.begin(), set.vecEntries.end(), [](const ImageSetEntry& a, const ImageSetEntry& b) { return a.strName < b.strName; });
    if (pSet) *pSet = set;  // 20261031 ZJH 调用方给了出参才写
    return true;            // 20261031 ZJH 扫成了（空目录也算）
}

// 20261031 ZJH 用目录下的 index.json 覆盖原判定与件号：没有文件不动，坏 JSON 交回假
bool applyIndexJson(ImageSet* pSet, QString* pErr) {
    if (!pSet) return false;        // 20261031 ZJH 没有图集：失败
    QFile f(QDir(pSet->strDir).filePath(QStringLiteral("index.json")));  // 20261031 ZJH 图集目录下的索引文件
    if (!f.exists()) return true;   // 没有索引不算错
    // 20261031 ZJH 打不开：写原因并交回假
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "index.json 打不开"); return false; }
    QJsonParseError err;            // 20261031 ZJH 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);  // 20261031 ZJH 读全文并解析
    // 20261031 ZJH 不是合法 JSON 对象：写原因并交回假
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "index.json 不是合法 JSON：%1").arg(err.errorString()); return false; }
    // 20261031 ZJH 逐条看 items 数组
    for (const QJsonValue& v : doc.object().value(QStringLiteral("items")).toArray()) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 一条索引
        const QString strFile = o.value(QStringLiteral("file")).toString();  // 20261031 ZJH 它记的相对名字
        // 20261031 ZJH 在图集里找同名的那张
        for (ImageSetEntry& e : pSet->vecEntries) {
            if (e.strName != strFile) continue;  // 20261031 ZJH 名字不同：看下一张
            // 20261031 ZJH 有 ok 键就用它覆盖原判定
            if (o.contains(QStringLiteral("ok"))) e.nHint = o.value(QStringLiteral("ok")).toBool() ? 1 : 0;
            // 20261031 ZJH 有 partNo 键就用它覆盖件号
            if (o.contains(QStringLiteral("partNo"))) e.nPartNo = static_cast<quint64>(o.value(QStringLiteral("partNo")).toDouble());
        }
    }
    return true;  // 20261031 ZJH 覆盖完成
}

}
