// 20260915 ZJH M3-T3：图集扫描与原判定（见 ImageSet.h 头注）
#include "ImageSet.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QStringList imageSetExtensions() {
    return {QStringLiteral("png"), QStringLiteral("bmp"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("tif"), QStringLiteral("tiff")};
}

int verdictHintOf(const QString& strRelativeName) {
    // 20260915 ZJH 先看子目录名（"NG/b.png" 的 "NG"），再看文件名前缀（"OK_a.png"）；都不认就 -1
    const qsizetype nSlash = strRelativeName.lastIndexOf(QLatin1Char('/'));   // 20260929 ZJH 最后一个 '/'，左边是子目录
    if (nSlash > 0) {
        const QString strDir = strRelativeName.left(nSlash).section(QLatin1Char('/'), -1).toUpper();
        if (strDir == QLatin1String("OK")) return 1;
        if (strDir == QLatin1String("NG")) return 0;
    }
    const QString strFile = strRelativeName.mid(nSlash + 1).toUpper();
    if (strFile.startsWith(QLatin1String("OK_")) || strFile.startsWith(QLatin1String("OK-"))) return 1;
    if (strFile.startsWith(QLatin1String("NG_")) || strFile.startsWith(QLatin1String("NG-"))) return 0;
    return -1;
}

namespace {
void collect(const QDir& root, const QDir& dir, const QString& strPrefix, QVector<ImageSetEntry>* pOut) {
    const QStringList lstExt = imageSetExtensions();
    for (const QFileInfo& fi : dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Name)) {
        if (!lstExt.contains(fi.suffix().toLower())) continue;
        ImageSetEntry e;
        e.strPath = fi.absoluteFilePath();
        e.strName = strPrefix + fi.fileName();
        e.nHint = verdictHintOf(e.strName);
        pOut->push_back(e);
    }
    Q_UNUSED(root);
}
}   // namespace

bool scanImageSet(const QString& strDir, ImageSet* pSet, QString* pErr) {
    QDir dir(strDir);
    if (!dir.exists()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "目录不存在：%1").arg(strDir); return false; }
    ImageSet set;
    set.strDir = dir.absolutePath();
    collect(dir, dir, QString(), &set.vecEntries);
    // 20260915 ZJH 一层子目录：OK/ NG/ 这种按判定分箱的图集很常见；不再往下递归——图集就是"一个目录"，深了就不是图集了
    for (const QFileInfo& sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        collect(dir, QDir(sub.absoluteFilePath()), sub.fileName() + QLatin1Char('/'), &set.vecEntries);
    }
    std::sort(set.vecEntries.begin(), set.vecEntries.end(), [](const ImageSetEntry& a, const ImageSetEntry& b) { return a.strName < b.strName; });
    if (pSet) *pSet = set;
    return true;
}

bool applyIndexJson(ImageSet* pSet, QString* pErr) {
    if (!pSet) return false;
    QFile f(QDir(pSet->strDir).filePath(QStringLiteral("index.json")));
    if (!f.exists()) return true;   // 没有索引不算错
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "index.json 打不开"); return false; }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ImageSet", "index.json 不是合法 JSON：%1").arg(err.errorString()); return false; }
    for (const QJsonValue& v : doc.object().value(QStringLiteral("items")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString strFile = o.value(QStringLiteral("file")).toString();
        for (ImageSetEntry& e : pSet->vecEntries) {
            if (e.strName != strFile) continue;
            if (o.contains(QStringLiteral("ok"))) e.nHint = o.value(QStringLiteral("ok")).toBool() ? 1 : 0;
            if (o.contains(QStringLiteral("partNo"))) e.nPartNo = static_cast<quint64>(o.value(QStringLiteral("partNo")).toDouble());
        }
    }
    return true;
}

}
