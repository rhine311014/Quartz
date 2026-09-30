#include "StorageConfig.h"
#include "ImageWriter.h"   // 20260927 ZJH 格式名校验与 ImageWriter 同一张表（formatSpec），不另写一份
#include "Paths.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>   // 20260927 ZJH 评审 v2（R22）：GetDriveTypeW 认映射的网络盘
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#endif

namespace quartz::vision {

namespace {

// 20260927 ZJH 已知顶层键：其余原样进 extra
const QStringList& knownTopKeys() {
    static const QStringList s_lst = {QStringLiteral("version"), QStringLiteral("enabled"), QStringLiteral("dataRoot"),
                                      QStringLiteral("records"), QStringLiteral("recordDays"), QStringLiteral("includeSimulated"),
                                      QStringLiteral("inFlightPerCamera"), QStringLiteral("images"), QStringLiteral("stations"),
                                      QStringLiteral("disk")};
    return s_lst;
}

// 20260927 ZJH 整数键：缺 → 保留原值；不是数 → 警告保留原值；越界 → 钳位并警告
void readInt(const QJsonObject& o, const QString& strKey, int nMin, int nMax, int* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;
    const QJsonValue v = o.value(strKey);
    if (!v.isDouble()) {
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是数，用 %3").arg(strWhere, strKey).arg(*pVal);
        return;
    }
    const double d = v.toDouble();
    const int n = static_cast<int>(std::clamp(d, static_cast<double>(nMin), static_cast<double>(nMax)));
    if (d < nMin || d > nMax) {
        if (pWarn) *pWarn << QStringLiteral("%1.%2 = %3 越界，钳到 %4（范围 %5–%6）").arg(strWhere, strKey).arg(d).arg(n).arg(nMin).arg(nMax);
    }
    *pVal = n;
}

void readDouble(const QJsonObject& o, const QString& strKey, double dMin, double dMax, double* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;
    const QJsonValue v = o.value(strKey);
    if (!v.isDouble()) {
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是数，用 %3").arg(strWhere, strKey).arg(*pVal);
        return;
    }
    const double d = v.toDouble();
    const double c = std::clamp(d, dMin, dMax);
    if (c != d && pWarn) *pWarn << QStringLiteral("%1.%2 = %3 越界，钳到 %4").arg(strWhere, strKey).arg(d).arg(c);
    *pVal = c;
}

void readBool(const QJsonObject& o, const QString& strKey, bool* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;
    const QJsonValue v = o.value(strKey);
    if (!v.isBool()) {
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是真假值，用 %3").arg(strWhere, strKey, *pVal ? QStringLiteral("true") : QStringLiteral("false"));
        return;
    }
    *pVal = v.toBool();
}

// 20260927 ZJH 格式名：必须是 ImageWriter 认得的；认不出退回原值并警告——绝不留一个写盘时才炸的格式名
void readFormat(const QJsonObject& o, const QString& strKey, QString* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;
    const QString s = o.value(strKey).toString().trimmed().toLower();
    QString strHalcon, strExt;
    if (!ImageWriter::formatSpec(s, 0, &strHalcon, &strExt) || s.isEmpty()) {
        if (pWarn) *pWarn << QStringLiteral("%1.%2 = 「%3」不是支持的图像格式（bmp / png / tiff / tiff lzw / jpeg），用 %4")
                                 .arg(strWhere, strKey, o.value(strKey).toString(), *pVal);
        return;
    }
    *pVal = s;
}

// 20260927 ZJH images 段（缺省段与覆盖段同一个读法）：只动写了的键
void readImagePolicy(const QJsonObject& o, ImagePolicy* p, const QString& strWhere, QStringList* pWarn) {
    if (o.contains(QStringLiteral("mode"))) {
        ImageSaveMode m;
        if (imageSaveModeFromName(o.value(QStringLiteral("mode")).toString(), &m)) p->mode = m;
        else if (pWarn) *pWarn << QStringLiteral("%1.mode = 「%2」认不出（off / all / ng / ok / sample），用 %3")
                                      .arg(strWhere, o.value(QStringLiteral("mode")).toString(), QString::fromLatin1(imageSaveModeName(p->mode)));
    }
    readInt(o, QStringLiteral("sampleEvery"), 1, 1000000, &p->nSampleEvery, strWhere, pWarn);
    readBool(o, QStringLiteral("sampleKeepNg"), &p->bSampleKeepNg, strWhere, pWarn);
    readFormat(o, QStringLiteral("formatNg"), &p->strFormatNg, strWhere, pWarn);
    readFormat(o, QStringLiteral("formatOk"), &p->strFormatOk, strWhere, pWarn);
    readInt(o, QStringLiteral("jpegQuality"), 1, 100, &p->nJpegQuality, strWhere, pWarn);
}

QJsonObject imagePolicyJson(const ImagePolicy& p) {
    QJsonObject o;
    o.insert(QStringLiteral("mode"), QString::fromLatin1(imageSaveModeName(p.mode)));
    o.insert(QStringLiteral("sampleEvery"), p.nSampleEvery);
    o.insert(QStringLiteral("sampleKeepNg"), p.bSampleKeepNg);
    o.insert(QStringLiteral("formatNg"), p.strFormatNg);
    o.insert(QStringLiteral("formatOk"), p.strFormatOk);
    o.insert(QStringLiteral("jpegQuality"), p.nJpegQuality);
    return o;
}

// 20260927 ZJH 摘要里的格式写法：jpeg 带质量
QString formatLabel(const QString& strFormat, int nQuality) {
    if (strFormat == QStringLiteral("jpeg") || strFormat == QStringLiteral("jpg")) return QStringLiteral("jpeg %1").arg(nQuality);
    return strFormat;
}

QString policySummary(const ImagePolicy& p) {
    QString s = imageSaveModeLabel(p.mode);
    if (p.mode == ImageSaveMode::Sample) {
        s += QStringLiteral("（每 %1 件存 1 件%2）").arg(p.nSampleEvery).arg(p.bSampleKeepNg ? QStringLiteral("，NG 全存") : QString());
    }
    if (p.mode != ImageSaveMode::Off) {
        s += QStringLiteral("，NG %1 / OK %2").arg(formatLabel(p.strFormatNg, p.nJpegQuality), formatLabel(p.strFormatOk, p.nJpegQuality));
    }
    return s;
}

}

const char* imageSaveModeName(ImageSaveMode mode) {
    switch (mode) {
    case ImageSaveMode::Off:    return "off";
    case ImageSaveMode::All:    return "all";
    case ImageSaveMode::NgOnly: return "ng";
    case ImageSaveMode::OkOnly: return "ok";
    case ImageSaveMode::Sample: return "sample";
    }
    return "ng";   // 20260927 ZJH 走不到；编译器要求有返回
}

bool imageSaveModeFromName(const QString& strName, ImageSaveMode* pOut) {
    const QString s = strName.trimmed().toLower();
    if (s == QStringLiteral("off"))    { *pOut = ImageSaveMode::Off;    return true; }
    if (s == QStringLiteral("all"))    { *pOut = ImageSaveMode::All;    return true; }
    if (s == QStringLiteral("ng"))     { *pOut = ImageSaveMode::NgOnly; return true; }
    if (s == QStringLiteral("ok"))     { *pOut = ImageSaveMode::OkOnly; return true; }
    if (s == QStringLiteral("sample")) { *pOut = ImageSaveMode::Sample; return true; }
    return false;
}

QString imageSaveModeLabel(ImageSaveMode mode) {
    switch (mode) {
    case ImageSaveMode::Off:    return QStringLiteral("不存图");
    case ImageSaveMode::All:    return QStringLiteral("全部存");
    case ImageSaveMode::NgOnly: return QStringLiteral("只存 NG");
    case ImageSaveMode::OkOnly: return QStringLiteral("只存 OK");
    case ImageSaveMode::Sample: return QStringLiteral("抽样");
    }
    return QString();
}

StorageConfig StorageConfig::fromJson(const QJsonObject& o, QStringList* pWarnings) {
    StorageConfig c;
    const QString strTop = QStringLiteral("storage");
    readBool(o, QStringLiteral("enabled"), &c.bEnabled, strTop, pWarnings);
    if (o.contains(QStringLiteral("dataRoot"))) c.strDataRoot = o.value(QStringLiteral("dataRoot")).toString().trimmed();
    readBool(o, QStringLiteral("records"), &c.bRecords, strTop, pWarnings);
    readInt(o, QStringLiteral("recordDays"), 0, 3650, &c.nRecordDays, strTop, pWarnings);
    readBool(o, QStringLiteral("includeSimulated"), &c.bIncludeSimulated, strTop, pWarnings);
    readInt(o, QStringLiteral("inFlightPerCamera"), 1, 16, &c.nInFlightPerCamera, strTop, pWarnings);
    readImagePolicy(o.value(QStringLiteral("images")).toObject(), &c.images, QStringLiteral("images"), pWarnings);
    // 20260927 ZJH 覆盖段原样存「写了的键」——policyFor 时才叠到缺省段上；这里只校验，校验不过的键丢掉并警告，
    // 否则一个写错的格式名会一直躺在文件里、每次启动警告一次
    const QJsonObject oSt = o.value(QStringLiteral("stations")).toObject();
    static const QStringList s_lstPolicyKeys = {QStringLiteral("mode"), QStringLiteral("sampleEvery"), QStringLiteral("sampleKeepNg"),
                                                QStringLiteral("formatNg"), QStringLiteral("formatOk"), QStringLiteral("jpegQuality")};
    static const QStringList s_lstNumericKeys = {QStringLiteral("sampleEvery"), QStringLiteral("jpegQuality")};
    for (auto it = oSt.constBegin(); it != oSt.constEnd(); ++it) {
        const QString strStation = it.key();
        const QJsonObject oOv = it.value().toObject();
        QJsonObject oClean;
        const QString strWhere = QStringLiteral("stations.%1").arg(strStation);
        for (auto k = oOv.constBegin(); k != oOv.constEnd(); ++k) {
            if (!s_lstPolicyKeys.contains(k.key())) {
                if (pWarnings) *pWarnings << QStringLiteral("%1.%2 不是存图策略的键，忽略").arg(strWhere, k.key());
                continue;
            }
            ImagePolicy probe;   // 20260927 ZJH 单键试读：读得进来才留
            QStringList lstKeyWarn;
            QJsonObject oOne;
            oOne.insert(k.key(), k.value());
            readImagePolicy(oOne, &probe, strWhere, &lstKeyWarn);
            if (pWarnings) *pWarnings << lstKeyWarn;
            // 20260927 ZJH 数值键：是数就按钳后的值留（与缺省段同一口径）；不是数整键丢掉——若把试读用的缺省值写进覆盖，
            // 就成了「一个写坏的键悄悄变成缺省值、还被当成用户覆盖」。非数值键（枚举 / 格式 / 真假）有警告即丢
            const bool bNumeric = s_lstNumericKeys.contains(k.key());
            const bool bUsable = bNumeric ? k.value().isDouble() : lstKeyWarn.isEmpty();
            if (bUsable) oClean.insert(k.key(), imagePolicyJson(probe).value(k.key()));
        }
        if (!oClean.isEmpty()) c.stationOverrides.insert(strStation, oClean);
    }
    const QJsonObject oDisk = o.value(QStringLiteral("disk")).toObject();
    readDouble(oDisk, QStringLiteral("maxGB"), 0.0, 1.0e6, &c.disk.dMaxGB, QStringLiteral("disk"), pWarnings);
    readDouble(oDisk, QStringLiteral("minFreeGB"), 0.0, 1.0e5, &c.disk.dMinFreeGB, QStringLiteral("disk"), pWarnings);
    readInt(oDisk, QStringLiteral("okDays"), 0, 3650, &c.disk.nOkDays, QStringLiteral("disk"), pWarnings);
    readInt(oDisk, QStringLiteral("ngDays"), 0, 3650, &c.disk.nNgDays, QStringLiteral("disk"), pWarnings);
    readInt(oDisk, QStringLiteral("ngKeepMinDays"), 0, 3650, &c.disk.nNgKeepMinDays, QStringLiteral("disk"), pWarnings);
    if (oDisk.contains(QStringLiteral("whenFull"))) {
        const QString s = oDisk.value(QStringLiteral("whenFull")).toString().trimmed().toLower();
        if (s == QStringLiteral("roll")) c.disk.whenFull = DiskFullAction::Roll;
        else if (s == QStringLiteral("stop")) c.disk.whenFull = DiskFullAction::Stop;
        else if (pWarnings) *pWarnings << QStringLiteral("disk.whenFull = 「%1」认不出（roll / stop），用 roll").arg(s);
    }
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!knownTopKeys().contains(it.key())) c.extra.insert(it.key(), it.value());
    }
    return c;
}

QJsonObject StorageConfig::toJson() const {
    QJsonObject o = extra;   // 20260927 ZJH 先铺不认识的键，已知键后写、同名以已知的为准
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("enabled"), bEnabled);
    o.insert(QStringLiteral("dataRoot"), strDataRoot);
    o.insert(QStringLiteral("records"), bRecords);
    o.insert(QStringLiteral("recordDays"), nRecordDays);
    o.insert(QStringLiteral("includeSimulated"), bIncludeSimulated);
    o.insert(QStringLiteral("inFlightPerCamera"), nInFlightPerCamera);
    o.insert(QStringLiteral("images"), imagePolicyJson(images));
    QJsonObject oSt;
    for (auto it = stationOverrides.constBegin(); it != stationOverrides.constEnd(); ++it) {
        if (!it.value().isEmpty()) oSt.insert(it.key(), it.value());
    }
    o.insert(QStringLiteral("stations"), oSt);
    QJsonObject oDisk;
    oDisk.insert(QStringLiteral("maxGB"), disk.dMaxGB);
    oDisk.insert(QStringLiteral("minFreeGB"), disk.dMinFreeGB);
    oDisk.insert(QStringLiteral("okDays"), disk.nOkDays);
    oDisk.insert(QStringLiteral("ngDays"), disk.nNgDays);
    oDisk.insert(QStringLiteral("ngKeepMinDays"), disk.nNgKeepMinDays);
    oDisk.insert(QStringLiteral("whenFull"), disk.whenFull == DiskFullAction::Stop ? QStringLiteral("stop") : QStringLiteral("roll"));
    o.insert(QStringLiteral("disk"), oDisk);
    return o;
}

ImagePolicy StorageConfig::policyFor(const QString& strStation) const {
    ImagePolicy p = images;
    const auto it = stationOverrides.constFind(strStation);
    if (it != stationOverrides.constEnd()) readImagePolicy(it.value(), &p, QString(), nullptr);   // 20260927 ZJH 覆盖段 fromJson 时已校验过
    return p;
}

QString StorageConfig::resolvedDataRoot(const QString& strAppRoot) const {
    const QString strRoot = strDataRoot.trimmed();
    if (strRoot.isEmpty()) return QDir::cleanPath(QDir(strAppRoot).absoluteFilePath(QStringLiteral("data")));
    return QDir::cleanPath(QDir(strAppRoot).absoluteFilePath(QDir::fromNativeSeparators(strRoot)));
}

bool StorageConfig::validateDataRoot(const QString& strResolved, QString* pErr) {
    if (strResolved.trimmed().isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录为空");
        return false;
    }
    if (QDir(strResolved).isRoot()) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录不能是盘根（%1），请建一个子目录，例如 %2QuartzData").arg(strResolved, strResolved);
        return false;
    }
    // 20260927 ZJH 评审 v2（R22）：网络路径拒绝——SQLite 的 WAL 不支持网络文件系统（自带 sqlite3.c 写明），
    // 多台机器指向同一个共享目录还会互相按自己的账删对方的图。UNC（//server/share）Qt 不当盘根，要单独认
    if (strResolved.startsWith(QStringLiteral("//")) || strResolved.startsWith(QStringLiteral("\\\\"))) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录不能是网络路径（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录").arg(strResolved);
        return false;
    }
#ifdef Q_OS_WIN
    const QString strDrive = QDir::toNativeSeparators(strResolved.left(3));   // 「D:\」
    if (strDrive.size() == 3 && strDrive.at(1) == QLatin1Char(':')
        && GetDriveTypeW(reinterpret_cast<LPCWSTR>(strDrive.utf16())) == DRIVE_REMOTE) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录在映射的网络盘上（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录").arg(strResolved);
        return false;
    }
#endif
    return true;
}

QString StorageConfig::defaultFilePath() {
    return foundation::Paths::config() + QStringLiteral("/storage.json");
}

bool StorageConfig::load(const QString& strPath, StorageConfig* pOut, QString* pErr, QStringList* pWarnings) {
    *pOut = StorageConfig{};
    if (!QFileInfo::exists(strPath)) return true;   // 20260927 ZJH 没有文件 = 用缺省，不是错
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QStringLiteral("读不了 %1：%2").arg(strPath, f.errorString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    QJsonParseError je;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QStringLiteral("%1 不是合法的 JSON 对象：%2（偏移 %3）").arg(strPath, je.errorString()).arg(je.offset);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    *pOut = fromJson(doc.object(), pWarnings);
    return true;
}

bool StorageConfig::save(const QString& strPath, QString* pErr) const {
    const QFileInfo fi(strPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "建不出目录 %1").arg(fi.absolutePath());
        return false;
    }
    // 20260927 ZJH 原子写：写到一半断电也不会留下半份 JSON（下次启动读坏文件会退回缺省——比半份配置更可预期，但仍然别让它发生）
    QSaveFile f(strPath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "写不了 %1：%2").arg(strPath, f.errorString());
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "写 %1 失败：%2").arg(strPath, f.errorString());
        return false;
    }
    return true;
}

QStringList StorageConfig::moreAggressiveChanges(const StorageConfig& from, const StorageConfig& to) {
    QStringList lst;
    // 20260927 ZJH 天数：0 = 不按天删。从「不删」改成「删」、或天数变短，都是更激进
    const auto shorter = [](int nFrom, int nTo) { return nTo > 0 && (nFrom <= 0 || nTo < nFrom); };
    const auto dayText = [](int n) { return n <= 0 ? QCoreApplication::translate("StorageConfig", "不按天删") : QCoreApplication::translate("StorageConfig", "%1 天").arg(n); };
    if (shorter(from.disk.nOkDays, to.disk.nOkDays))
        lst << QCoreApplication::translate("StorageConfig", "OK 图保留：%1 → %2").arg(dayText(from.disk.nOkDays), dayText(to.disk.nOkDays));
    if (shorter(from.disk.nNgDays, to.disk.nNgDays))
        lst << QCoreApplication::translate("StorageConfig", "NG 图保留：%1 → %2").arg(dayText(from.disk.nNgDays), dayText(to.disk.nNgDays));
    if (to.disk.nNgKeepMinDays < from.disk.nNgKeepMinDays)
        lst << QCoreApplication::translate("StorageConfig", "NG 至少留：%1 → %2 天").arg(from.disk.nNgKeepMinDays).arg(to.disk.nNgKeepMinDays);
    // 20260927 ZJH 容量：0 = 不限。从不限改成有限、或上限调小
    if (to.disk.dMaxGB > 0 && (from.disk.dMaxGB <= 0 || to.disk.dMaxGB < from.disk.dMaxGB)) {
        lst << QCoreApplication::translate("StorageConfig", "图占用上限：%1 → %2 GB")
                   .arg(from.disk.dMaxGB > 0 ? QString::number(from.disk.dMaxGB) : QCoreApplication::translate("StorageConfig", "不限"))
                   .arg(to.disk.dMaxGB);
    }
    if (to.disk.dMinFreeGB > from.disk.dMinFreeGB)
        lst << QCoreApplication::translate("StorageConfig", "数据盘至少留：%1 → %2 GB").arg(from.disk.dMinFreeGB).arg(to.disk.dMinFreeGB);
    if (from.disk.whenFull == DiskFullAction::Stop && to.disk.whenFull == DiskFullAction::Roll)
        lst << QCoreApplication::translate("StorageConfig", "到上限时：停止存图 → 滚动删最旧的");
    if (shorter(from.nRecordDays, to.nRecordDays))
        lst << QCoreApplication::translate("StorageConfig", "记录保留：%1 → %2").arg(dayText(from.nRecordDays), dayText(to.nRecordDays));
    return lst;
}

QString StorageConfig::summary() const {
    if (!bEnabled) return QStringLiteral("落盘总开关关");
    QStringList lst;
    lst << QStringLiteral("存图 %1").arg(policySummary(images));
    lst << (bRecords ? QStringLiteral("写库 开（留 %1 天）").arg(nRecordDays) : QStringLiteral("写库 关"));
    lst << QStringLiteral("磁盘 %1 / 剩余 ≥ %2 GB / OK 留 %3 天 / NG 留 %4 天（按容量删时至少留 %5 天）/ 满了%6")
               .arg(disk.dMaxGB > 0 ? QStringLiteral("≤ %1 GB").arg(disk.dMaxGB) : QStringLiteral("不限容量"))
               .arg(disk.dMinFreeGB)
               .arg(disk.nOkDays)
               .arg(disk.nNgDays)
               .arg(disk.nNgKeepMinDays)
               .arg(disk.whenFull == DiskFullAction::Stop ? QStringLiteral("停止存图") : QStringLiteral("滚动删旧"));
    lst << (bIncludeSimulated ? QStringLiteral("模拟 / 回放来源也落盘（图进 images_replay）") : QStringLiteral("模拟 / 回放来源不落盘"));
    lst << QStringLiteral("每相机在途 %1 张").arg(nInFlightPerCamera);
    lst << QStringLiteral("数据根 %1").arg(strDataRoot.isEmpty() ? QStringLiteral("<程序目录>/data") : strDataRoot);
    for (auto it = stationOverrides.constBegin(); it != stationOverrides.constEnd(); ++it) {
        lst << QStringLiteral("工位 %1：%2").arg(it.key(), policySummary(policyFor(it.key())));
    }
    return lst.join(QStringLiteral("；"));
}

}
