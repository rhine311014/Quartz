// 20261027 ZJH A3-a3a 样本库（见头文件）
#include "SampleLibrary.h"
#include "ImageSet.h"          // imageSetExtensions：认的图片扩展名
#include <QCoreApplication>    // QCoreApplication::translate
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

namespace quartz::ui {

namespace {

// 20261027 ZJH 子目录名
QString subDirOf(bool bOk) { return bOk ? QStringLiteral("OK") : QStringLiteral("NG"); }

// 20261027 ZJH A3 评审 I5：写一半的临时文件放在库目录下的 .tmp/（不在 OK/、NG/ 里，加载时不会被当成样本）
QString tmpDirOf(const QString& strDir) { return strDir + QStringLiteral("/.tmp"); }

}   // namespace

SampleKind sampleKindOf(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return SampleKind::Anomaly;
    if (strToolType == QLatin1String("DlClassify")) return SampleKind::Classify;
    if (strToolType == QLatin1String("DlSegment")) return SampleKind::Segment;
    return SampleKind::None;   // 20261027 ZJH 不是要样本的工具
}

SampleGate sampleGate(SampleKind eKind, int nOk, int nNg) {
    SampleGate g;   // 20261027 ZJH 交回
    switch (eKind) {
    case SampleKind::Anomaly:  g.nOkNeed = 20; break;                    // 20261027 ZJH 异常：只用良品训
    case SampleKind::Classify: g.nOkNeed = 10; g.nNgNeed = 10; break;    // 20261027 ZJH 分类：两档都要（类别在姊妹项目里标）
    case SampleKind::Segment:  g.nNgNeed = 10; break;                    // 20261027 ZJH 分割：要有缺陷的（标注在姊妹项目里做）
    case SampleKind::None:
        g.strText = QCoreApplication::translate("SampleLibrary", "这个工具不用样本");
        return g;
    }
    const int nOkShort = qMax(0, g.nOkNeed - nOk);   // 20261027 ZJH 还差几张
    const int nNgShort = qMax(0, g.nNgNeed - nNg);
    g.bReady = nOkShort == 0 && nNgShort == 0;
    if (g.bReady) {
        g.strText = QCoreApplication::translate("SampleLibrary", "样本够了，可以送去训练");
    } else if (g.nOkNeed > 0 && g.nNgNeed > 0) {
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 OK ≥ %1、NG ≥ %2（还差 OK %3 张、NG %4 张）").arg(g.nOkNeed).arg(g.nNgNeed).arg(nOkShort).arg(nNgShort);
    } else if (g.nOkNeed > 0) {
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 OK ≥ %1（还差 %2 张）").arg(g.nOkNeed).arg(nOkShort);
    } else {
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 NG ≥ %1（还差 %2 张）").arg(g.nNgNeed).arg(nNgShort);
    }
    return g;
}

QString sampleNodeSegment(const QString& strNode) {
    QString s = strNode;
    // 20261027 ZJH A3 评审二：节点名只校验非空，里面可能有 \ / : * ? " < > |——换成下划线；结尾的点与空格 Windows 会吞掉，也换掉
    for (QChar& ch : s) {
        if (QStringLiteral("\\/:*?\"<>|").contains(ch) || ch.unicode() < 0x20) ch = QLatin1Char('_');
    }
    while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))) s.chop(1);
    if (s.isEmpty() || s == QLatin1String("..") || s == QLatin1String(".")) s = QStringLiteral("_");
    return s;   // 20261027 ZJH 能当目录名
}

QString sampleDirOf(const QString& strRecipesDir, const QString& strAssetPrefix, const QString& strStation, const QString& strNode) {
    const QString strPrefix = strAssetPrefix.trimmed().isEmpty() ? QStringLiteral("assets") : strAssetPrefix;   // 20261027 ZJH 同 assetPrefixOf 的退路
    return QDir::cleanPath(strRecipesDir + QLatin1Char('/') + strPrefix + QLatin1Char('/') + strStation + QStringLiteral("/samples/") + sampleNodeSegment(strNode));
}

SampleLibrary::SampleLibrary(const QString& strDir) : m_strDir(QDir::cleanPath(strDir)) {}

QString SampleLibrary::indexPath() const { return m_strDir + QStringLiteral("/index.json"); }

bool SampleLibrary::load(QString* pErr) {
    m_vecItems.clear();
    bool bOk = true;          // 20261027 ZJH 索引读得好
    QSet<QString> setSeen;    // 20261027 ZJH 已收的相对名
    QFile f(indexPath());
    if (f.exists()) {
        if (!f.open(QIODevice::ReadOnly)) {
            bOk = false;
            if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引打不开：%1").arg(indexPath());
        } else {
            QJsonParseError perr{};
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
            if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
                bOk = false;
                if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引读坏了（%1）：按盘上的图重建").arg(perr.errorString());
            } else {
                for (const QJsonValue& v : doc.object().value(QStringLiteral("items")).toArray()) {
                    const QJsonObject o = v.toObject();
                    SampleItem it;
                    it.strFile = o.value(QStringLiteral("file")).toString();
                    it.bOk = o.value(QStringLiteral("ok")).toBool();
                    it.strSource = o.value(QStringLiteral("source")).toString();
                    it.nTsMs = static_cast<qint64>(o.value(QStringLiteral("ts")).toDouble());
                    // 20261027 ZJH 文件没了（人手删了）不收；名字重复的只收第一条
                    if (it.strFile.isEmpty() || setSeen.contains(it.strFile) || !QFileInfo::exists(m_strDir + QLatin1Char('/') + it.strFile)) continue;
                    setSeen.insert(it.strFile);
                    m_vecItems.push_back(it);
                }
            }
        }
    }
    // 20261027 ZJH 盘上 OK/、NG/ 里有、索引里没有的（人手拷进来的）补上（按名字排序，时刻 0、来源空）
    const QStringList lstExt = imageSetExtensions();
    for (const bool bSubOk : {true, false}) {
        QDir d(m_strDir + QLatin1Char('/') + subDirOf(bSubOk));
        if (!d.exists()) continue;
        QStringList lstFiles = d.entryList(QDir::Files, QDir::Name);
        for (const QString& strName : lstFiles) {
            if (!lstExt.contains(QFileInfo(strName).suffix().toLower())) continue;
            const QString strRel = subDirOf(bSubOk) + QLatin1Char('/') + strName;
            if (setSeen.contains(strRel)) continue;
            setSeen.insert(strRel);
            SampleItem it;
            it.strFile = strRel;
            it.bOk = bSubOk;
            m_vecItems.push_back(it);
        }
    }
    return bOk;
}

int SampleLibrary::count(bool bOk) const {
    int n = 0;   // 20261027 ZJH 这一档几张
    for (const SampleItem& it : m_vecItems) {
        if (it.bOk == bOk) ++n;
    }
    return n;
}

bool SampleLibrary::hasSource(const QString& strSource) const {
    if (strSource.isEmpty()) return false;   // 20261027 ZJH 没来源的不算重复
    const QString strClean = QDir::cleanPath(strSource);
    for (const SampleItem& it : m_vecItems) {
        if (!it.strSource.isEmpty() && QDir::cleanPath(it.strSource).compare(strClean, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

QString SampleLibrary::nextPath(bool bOk) const {
    const QString strSub = subDirOf(bOk);
    const QString strBase = strSub + QLatin1Char('_') + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    QSet<QString> setUsed;   // 20261027 ZJH 库里已有的名字（不带扩展名：PNG 与 TIFF 不能同名）
    for (const SampleItem& it : m_vecItems) setUsed.insert(QFileInfo(it.strFile).completeBaseName());
    for (int k = 1;; ++k) {
        const QString strStem = k == 1 ? strBase : strBase + QLatin1Char('_') + QString::number(k);
        const QString strPath = m_strDir + QLatin1Char('/') + strSub + QLatin1Char('/') + strStem + QStringLiteral(".png");
        if (setUsed.contains(strStem) || QFileInfo::exists(strPath) || QFileInfo::exists(m_strDir + QLatin1Char('/') + strSub + QLatin1Char('/') + strStem + QStringLiteral(".tif"))) continue;
        return strPath;   // 20261027 ZJH 不撞
    }
}

bool SampleLibrary::add(const HalconCpp::HImage& hoImage, bool bOk, const QString& strSource, QString* pPath, QString* pErr) {
    QString strPath = (pPath && !pPath->isEmpty()) ? *pPath : nextPath(bOk);
    const QFileInfo fi(strPath);
    const QString strTmpDir = tmpDirOf(m_strDir);   // 20261027 ZJH A3 评审 I5：临时文件不放 OK/、NG/
    if (!QDir().mkpath(fi.absolutePath()) || !QDir().mkpath(strTmpDir)) {
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "建不了样本目录：%1").arg(fi.absolutePath());
        return false;
    }
    // 20261027 ZJH A3 评审 I5：上次写到一半（断电、HALCON 抛异常）留下的临时文件清掉——只删文件，不递归（.tmp 是本类自己的目录）。
    // 评审二：放在写之前而不是 load 里（load 是读路径，页面每次刷新都调，不该带删除）
    {
        QDir dTmp(strTmpDir);
        for (const QString& strName : dTmp.entryList(QDir::Files | QDir::Hidden | QDir::System)) dTmp.remove(strName);
    }
    QString strTmp;   // 20261027 ZJH 临时文件（catch 里也要删，所以放在 try 外）
    try {
        const QString strType = QString::fromUtf8(hoImage.GetImageType().S().Text());
        const Hlong nChannels = hoImage.CountChannels().L();
        // 20261027 ZJH PNG 收 8 / 16 位的灰度与 RGB；别的位深、2 / 4 通道（HALCON 写 PNG 会抛）存 TIFF
        const bool bPng = (strType == QLatin1String("byte") || strType == QLatin1String("uint2")) && (nChannels == 1 || nChannels == 3);
        if (!bPng) strPath = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".tif");
        strTmp = strTmpDir + QLatin1Char('/') + QFileInfo(strPath).fileName();   // 20261027 ZJH 先写临时（扩展名照旧：HALCON 不会再补一个）
        QFile::remove(strTmp);
        hoImage.WriteImage(bPng ? "png" : "tiff", 0, strTmp.toUtf8().constData());
        QFile::remove(strPath);
        if (!QFile::rename(strTmp, strPath)) {
            QFile::remove(strTmp);
            if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本图写不进去：%1").arg(strPath);
            return false;
        }
    } catch (const HalconCpp::HException& e) {
        if (!strTmp.isEmpty()) QFile::remove(strTmp);   // 20261027 ZJH A3 评审 I5：写一半的不留
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本图写不进去（%1）：%2").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    SampleItem it;
    it.strFile = QDir(m_strDir).relativeFilePath(strPath);
    it.bOk = bOk;
    it.strSource = strSource;
    it.nTsMs = QDateTime::currentMSecsSinceEpoch();
    m_vecItems.push_back(it);
    if (pPath) *pPath = strPath;
    return true;
}

bool SampleLibrary::save(QString* pErr) const {
    if (!QDir().mkpath(m_strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "建不了样本目录：%1").arg(m_strDir);
        return false;
    }
    QJsonArray arr;   // 20261027 ZJH 图集同格式（file / ok）+ 来源与时刻
    for (const SampleItem& it : m_vecItems) {
        QJsonObject o;
        o.insert(QStringLiteral("file"), it.strFile);
        o.insert(QStringLiteral("ok"), it.bOk);
        if (!it.strSource.isEmpty()) o.insert(QStringLiteral("source"), it.strSource);
        if (it.nTsMs > 0) o.insert(QStringLiteral("ts"), static_cast<double>(it.nTsMs));
        arr.append(o);
    }
    QSaveFile f(indexPath());
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引写不进去：%1").arg(indexPath());
        return false;
    }
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("items"), arr}}).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引写不进去：%1").arg(indexPath());
        return false;
    }
    return true;
}

}   // namespace quartz::ui
