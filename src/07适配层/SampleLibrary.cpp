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

// 20261031 ZJH 按工具类型名认是哪种 AI 工具，别的一律不要样本
SampleKind sampleKindOf(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return SampleKind::Anomaly;  // 20261031 ZJH 异常检测
    if (strToolType == QLatin1String("DlClassify")) return SampleKind::Classify;  // 20261031 ZJH 分类
    if (strToolType == QLatin1String("DlSegment")) return SampleKind::Segment;    // 20261031 ZJH 分割
    return SampleKind::None;   // 20261027 ZJH 不是要样本的工具
}

// 20261031 ZJH 按工具种类定训练门槛，并按现有张数写一句还差多少
SampleGate sampleGate(SampleKind eKind, int nOk, int nNg) {
    SampleGate g;   // 20261027 ZJH 交回
    // 20261031 ZJH 各种工具的门槛
    switch (eKind) {
    case SampleKind::Anomaly:  g.nOkNeed = 20; break;                    // 20261027 ZJH 异常：只用良品训
    case SampleKind::Classify: g.nOkNeed = 10; g.nNgNeed = 10; break;    // 20261027 ZJH 分类：两档都要（类别在姊妹项目里标）
    case SampleKind::Segment:  g.nNgNeed = 10; break;                    // 20261027 ZJH 分割：要有缺陷的（标注在姊妹项目里做）
    case SampleKind::None:  // 20261031 ZJH 不要样本的工具
        g.strText = QCoreApplication::translate("SampleLibrary", "这个工具不用样本");  // 20261031 ZJH 说明这个工具不用样本
        return g;           // 20261031 ZJH 不算差几张
    }
    const int nOkShort = qMax(0, g.nOkNeed - nOk);   // 20261027 ZJH 还差几张
    const int nNgShort = qMax(0, g.nNgNeed - nNg);   // 20261031 ZJH NG 还差几张
    g.bReady = nOkShort == 0 && nNgShort == 0;       // 20261031 ZJH 两档都不差才算够
    if (g.bReady) {  // 20261031 ZJH 够了
        g.strText = QCoreApplication::translate("SampleLibrary", "样本够了，可以送去训练");  // 20261031 ZJH 说样本够了
    } else if (g.nOkNeed > 0 && g.nNgNeed > 0) {     // 20261031 ZJH 两档都要
        // 20261031 ZJH 说两档的门槛与各差几张
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 OK ≥ %1、NG ≥ %2（还差 OK %3 张、NG %4 张）").arg(g.nOkNeed).arg(g.nNgNeed).arg(nOkShort).arg(nNgShort);
    } else if (g.nOkNeed > 0) {  // 20261031 ZJH 只要 OK
        // 20261031 ZJH 说 OK 的门槛与还差几张
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 OK ≥ %1（还差 %2 张）").arg(g.nOkNeed).arg(nOkShort);
    } else {  // 20261031 ZJH 只要 NG
        // 20261031 ZJH 说 NG 的门槛与还差几张
        g.strText = QCoreApplication::translate("SampleLibrary", "送去训练要 NG ≥ %1（还差 %2 张）").arg(g.nNgNeed).arg(nNgShort);
    }
    return g;  // 20261031 ZJH 交回门槛
}

// 20261031 ZJH 节点名换成能当目录名的一段：非法字符换下划线，去掉结尾的点与空格
QString sampleNodeSegment(const QString& strNode) {
    QString s = strNode;  // 20261031 ZJH 逐字改的拷贝
    // 20261027 ZJH A3 评审二：节点名只校验非空，里面可能有 \ / : * ? " < > |——换成下划线；结尾的点与空格 Windows 会吞掉，也换掉
    for (QChar& ch : s) {
        // 20261031 ZJH Windows 文件名不许的字符与控制字符换成下划线
        if (QStringLiteral("\\/:*?\"<>|").contains(ch) || ch.unicode() < 0x20) ch = QLatin1Char('_');
    }
    // 20261031 ZJH 去掉结尾的点与空格（Windows 会吞掉）
    while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))) s.chop(1);
    // 20261031 ZJH 改完为空或只剩点：换成一个下划线
    if (s.isEmpty() || s == QLatin1String("..") || s == QLatin1String(".")) s = QStringLiteral("_");
    return s;   // 20261027 ZJH 能当目录名
}

// 20261031 ZJH 样本目录的绝对路径：recipes 根目录、资产前缀、工位、samples、节点
QString sampleDirOf(const QString& strRecipesDir, const QString& strAssetPrefix, const QString& strStation, const QString& strNode) {
    const QString strPrefix = strAssetPrefix.trimmed().isEmpty() ? QStringLiteral("assets") : strAssetPrefix;   // 20261027 ZJH 同 assetPrefixOf 的退路
    // 20261031 ZJH 拼好后规整路径
    return QDir::cleanPath(strRecipesDir + QLatin1Char('/') + strPrefix + QLatin1Char('/') + strStation + QStringLiteral("/samples/") + sampleNodeSegment(strNode));
}

// 20261031 ZJH 构造：记下规整过的样本目录
SampleLibrary::SampleLibrary(const QString& strDir) : m_strDir(QDir::cleanPath(strDir)) {}

// 20261031 ZJH 索引文件的路径：样本目录下的 index.json
QString SampleLibrary::indexPath() const { return m_strDir + QStringLiteral("/index.json"); }

// 20261031 ZJH 读索引并与盘上对账：索引里文件没了的丢掉，盘上有、索引没有的补上，索引坏了交回假
bool SampleLibrary::load(QString* pErr) {
    m_vecItems.clear();       // 20261031 ZJH 先清空
    bool bOk = true;          // 20261027 ZJH 索引读得好
    QSet<QString> setSeen;    // 20261027 ZJH 已收的相对名
    QFile f(indexPath());     // 20261031 ZJH 索引文件
    if (f.exists()) {         // 20261031 ZJH 有索引才读
        if (!f.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
            bOk = false;                     // 20261031 ZJH 索引读得不好
            // 20261031 ZJH 调用方要原因才写
            if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引打不开：%1").arg(indexPath());
        } else {  // 20261031 ZJH 打开了
            QJsonParseError perr{};          // 20261031 ZJH 解析错误信息
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);  // 20261031 ZJH 读全文并解析
            // 20261031 ZJH 解析出错或不是对象
            if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
                bOk = false;                 // 20261031 ZJH 索引读得不好
                // 20261031 ZJH 调用方要原因才写，库照样按盘上的图重建
                if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引读坏了（%1）：按盘上的图重建").arg(perr.errorString());
            } else {  // 20261031 ZJH 解析好了
                // 20261031 ZJH 逐条读 items 数组
                for (const QJsonValue& v : doc.object().value(QStringLiteral("items")).toArray()) {
                    const QJsonObject o = v.toObject();  // 20261031 ZJH 一条索引
                    SampleItem it;                       // 20261031 ZJH 一张样本
                    it.strFile = o.value(QStringLiteral("file")).toString();  // 20261031 ZJH 相对样本目录的文件名
                    it.bOk = o.value(QStringLiteral("ok")).toBool();          // 20261031 ZJH OK 还是 NG
                    it.strSource = o.value(QStringLiteral("source")).toString();  // 20261031 ZJH 来源整图
                    it.nTsMs = static_cast<qint64>(o.value(QStringLiteral("ts")).toDouble());  // 20261031 ZJH 加进来的时刻
                    // 20261027 ZJH 文件没了（人手删了）不收；名字重复的只收第一条
                    if (it.strFile.isEmpty() || setSeen.contains(it.strFile) || !QFileInfo::exists(m_strDir + QLatin1Char('/') + it.strFile)) continue;
                    setSeen.insert(it.strFile);  // 20261031 ZJH 记下已收
                    m_vecItems.push_back(it);    // 20261031 ZJH 收进库
                }
            }
        }
    }
    // 20261027 ZJH 盘上 OK/、NG/ 里有、索引里没有的（人手拷进来的）补上（按名字排序，时刻 0、来源空）
    const QStringList lstExt = imageSetExtensions();
    // 20261031 ZJH OK 与 NG 两个子目录各扫一遍
    for (const bool bSubOk : {true, false}) {
        QDir d(m_strDir + QLatin1Char('/') + subDirOf(bSubOk));  // 20261031 ZJH 这一档的子目录
        if (!d.exists()) continue;  // 20261031 ZJH 子目录不在就跳过
        QStringList lstFiles = d.entryList(QDir::Files, QDir::Name);  // 20261031 ZJH 按名字顺序列出文件
        // 20261031 ZJH 逐个文件
        for (const QString& strName : lstFiles) {
            // 20261031 ZJH 扩展名不认的跳过
            if (!lstExt.contains(QFileInfo(strName).suffix().toLower())) continue;
            const QString strRel = subDirOf(bSubOk) + QLatin1Char('/') + strName;  // 20261031 ZJH 相对样本目录的名字
            if (setSeen.contains(strRel)) continue;  // 20261031 ZJH 索引里已有：跳过
            setSeen.insert(strRel);                  // 20261031 ZJH 记下已收
            SampleItem it;  // 20261031 ZJH 补一张
            it.strFile = strRel;                     // 20261031 ZJH 相对名
            it.bOk = bSubOk;  // 20261031 ZJH 档位按所在子目录
            m_vecItems.push_back(it);                // 20261031 ZJH 收进库（时刻 0、来源空）
        }
    }
    return bOk;  // 20261031 ZJH 交回索引读得好不好
}

// 20261031 ZJH 数某一档（OK 或 NG）的张数
int SampleLibrary::count(bool bOk) const {
    int n = 0;   // 20261027 ZJH 这一档几张
    // 20261031 ZJH 逐张数
    for (const SampleItem& it : m_vecItems) {
        if (it.bOk == bOk) ++n;  // 20261031 ZJH 是这一档就计一张
    }
    return n;                    // 20261031 ZJH 交回张数
}

// 20261031 ZJH 这张来源整图是不是已经在库里（规整路径后不分大小写比）
bool SampleLibrary::hasSource(const QString& strSource) const {
    if (strSource.isEmpty()) return false;   // 20261027 ZJH 没来源的不算重复
    const QString strClean = QDir::cleanPath(strSource);  // 20261031 ZJH 规整过的来源路径
    // 20261031 ZJH 逐张比来源
    for (const SampleItem& it : m_vecItems) {
        // 20261031 ZJH 有来源且规整后相同（不分大小写）
        if (!it.strSource.isEmpty() && QDir::cleanPath(it.strSource).compare(strClean, Qt::CaseInsensitive) == 0) return true;
    }
    return false;  // 20261031 ZJH 库里没有
}

// 20261031 ZJH 下一张的落盘路径：档位前缀加到毫秒的时刻，撞名就加序号
QString SampleLibrary::nextPath(bool bOk) const {
    const QString strSub = subDirOf(bOk);  // 20261031 ZJH OK 或 NG 子目录
    // 20261031 ZJH 基本名：档位加到毫秒的时刻
    const QString strBase = strSub + QLatin1Char('_') + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    QSet<QString> setUsed;   // 20261027 ZJH 库里已有的名字（不带扩展名：PNG 与 TIFF 不能同名）
    // 20261031 ZJH 收下库里已有的名字
    for (const SampleItem& it : m_vecItems) setUsed.insert(QFileInfo(it.strFile).completeBaseName());
    // 20261031 ZJH 从 1 起试，直到不撞名
    for (int k = 1;; ++k) {
        // 20261031 ZJH 第一次不加序号，之后加序号
        const QString strStem = k == 1 ? strBase : strBase + QLatin1Char('_') + QString::number(k);
        // 20261031 ZJH 按 PNG 拼出完整路径
        const QString strPath = m_strDir + QLatin1Char('/') + strSub + QLatin1Char('/') + strStem + QStringLiteral(".png");
        // 20261031 ZJH 名字已在库里、PNG 或 TIFF 文件已存在：换下一个序号
        if (setUsed.contains(strStem) || QFileInfo::exists(strPath) || QFileInfo::exists(m_strDir + QLatin1Char('/') + strSub + QLatin1Char('/') + strStem + QStringLiteral(".tif"))) continue;
        return strPath;   // 20261027 ZJH 不撞
    }
}

// 20261031 ZJH 加一张：选 PNG 或 TIFF，先写到临时目录再改名过去，记进库（不落索引）
bool SampleLibrary::add(const HalconCpp::HImage& hoImage, bool bOk, const QString& strSource, QString* pPath, QString* pErr) {
    QString strPath = (pPath && !pPath->isEmpty()) ? *pPath : nextPath(bOk);  // 20261031 ZJH 调用方给了路径就用，否则取下一张的路径
    const QFileInfo fi(strPath);                    // 20261031 ZJH 目标文件信息
    const QString strTmpDir = tmpDirOf(m_strDir);   // 20261027 ZJH A3 评审 I5：临时文件不放 OK/、NG/
    // 20261031 ZJH 建不了目标目录或临时目录
    if (!QDir().mkpath(fi.absolutePath()) || !QDir().mkpath(strTmpDir)) {
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "建不了样本目录：%1").arg(fi.absolutePath());
        return false;  // 20261031 ZJH 加不进去
    }
    // 20261027 ZJH A3 评审 I5：上次写到一半（断电、HALCON 抛异常）留下的临时文件清掉——只删文件，不递归（.tmp 是本类自己的目录）。
    // 评审二：放在写之前而不是 load 里（load 是读路径，页面每次刷新都调，不该带删除）
    {
        QDir dTmp(strTmpDir);  // 20261031 ZJH 临时目录
        // 20261031 ZJH 删掉临时目录里的全部文件（含隐藏与系统文件）
        for (const QString& strName : dTmp.entryList(QDir::Files | QDir::Hidden | QDir::System)) dTmp.remove(strName);
    }
    QString strTmp;   // 20261027 ZJH 临时文件（catch 里也要删，所以放在 try 外）
    try {             // 20261031 ZJH HALCON 写图出错会抛异常
        const QString strType = QString::fromUtf8(hoImage.GetImageType().S().Text());  // 20261031 ZJH 像素类型（byte、uint2 等）
        const Hlong nChannels = hoImage.CountChannels().L();  // 20261031 ZJH 通道数
        // 20261027 ZJH PNG 收 8 / 16 位的灰度与 RGB；别的位深、2 / 4 通道（HALCON 写 PNG 会抛）存 TIFF
        const bool bPng = (strType == QLatin1String("byte") || strType == QLatin1String("uint2")) && (nChannels == 1 || nChannels == 3);
        // 20261031 ZJH 不能存 PNG：扩展名改成 tif
        if (!bPng) strPath = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".tif");
        strTmp = strTmpDir + QLatin1Char('/') + QFileInfo(strPath).fileName();   // 20261027 ZJH 先写临时（扩展名照旧：HALCON 不会再补一个）
        QFile::remove(strTmp);  // 20261031 ZJH 删掉同名临时文件
        hoImage.WriteImage(bPng ? "png" : "tiff", 0, strTmp.toUtf8().constData());  // 20261031 ZJH 写到临时文件，按 PNG 或 TIFF
        QFile::remove(strPath);  // 20261031 ZJH 删掉目标处的旧文件，好让改名成功
        if (!QFile::rename(strTmp, strPath)) {  // 20261031 ZJH 改名过去失败
            QFile::remove(strTmp);              // 20261031 ZJH 删掉临时文件
            // 20261031 ZJH 调用方要原因才写
            if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本图写不进去：%1").arg(strPath);
            return false;                       // 20261031 ZJH 加不进去
        }
    } catch (const HalconCpp::HException& e) {          // 20261031 ZJH HALCON 写图出错
        if (!strTmp.isEmpty()) QFile::remove(strTmp);   // 20261027 ZJH A3 评审 I5：写一半的不留
        // 20261031 ZJH 调用方要原因才写，带 HALCON 的错误文字
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本图写不进去（%1）：%2").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 加不进去
    }
    SampleItem it;     // 20261031 ZJH 新的一张
    it.strFile = QDir(m_strDir).relativeFilePath(strPath);  // 20261031 ZJH 相对样本目录的路径
    it.bOk = bOk;      // 20261031 ZJH 档位
    it.strSource = strSource;  // 20261031 ZJH 来源整图
    it.nTsMs = QDateTime::currentMSecsSinceEpoch();         // 20261031 ZJH 加进来的时刻
    m_vecItems.push_back(it);  // 20261031 ZJH 记进库（索引等 save 再落）
    if (pPath) *pPath = strPath;  // 20261031 ZJH 交回实际路径（扩展名可能已改）
    return true;                  // 20261031 ZJH 加成了
}

// 20261031 ZJH 写索引：先建目录，用 QSaveFile 写完提交才替换，不留半截文件
bool SampleLibrary::save(QString* pErr) const {
    if (!QDir().mkpath(m_strDir)) {  // 20261031 ZJH 建不了样本目录
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "建不了样本目录：%1").arg(m_strDir);
        return false;                // 20261031 ZJH 写不了
    }
    QJsonArray arr;   // 20261027 ZJH 图集同格式（file / ok）+ 来源与时刻
    // 20261031 ZJH 逐张转成一条索引
    for (const SampleItem& it : m_vecItems) {
        QJsonObject o;  // 20261031 ZJH 一条索引
        o.insert(QStringLiteral("file"), it.strFile);  // 20261031 ZJH 相对文件名
        o.insert(QStringLiteral("ok"), it.bOk);        // 20261031 ZJH 档位
        if (!it.strSource.isEmpty()) o.insert(QStringLiteral("source"), it.strSource);  // 20261031 ZJH 有来源才写
        if (it.nTsMs > 0) o.insert(QStringLiteral("ts"), static_cast<double>(it.nTsMs));  // 20261031 ZJH 有时刻才写
        arr.append(o);  // 20261031 ZJH 追加进数组
    }
    QSaveFile f(indexPath());  // 20261031 ZJH 写完提交才替换原文件
    if (!f.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引写不进去：%1").arg(indexPath());
        return false;                     // 20261031 ZJH 写不了
    }
    // 20261031 ZJH 写成带缩进的 JSON，顶层只有 items 数组
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("items"), arr}}).toJson(QJsonDocument::Indented));
    if (!f.commit()) {                    // 20261031 ZJH 提交失败（原文件不动）
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("SampleLibrary", "样本索引写不进去：%1").arg(indexPath());
        return false;                     // 20261031 ZJH 写不了
    }
    return true;  // 20261031 ZJH 写成了
}

}   // namespace quartz::ui
