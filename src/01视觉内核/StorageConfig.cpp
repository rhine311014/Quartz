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
#ifdef Q_OS_WIN        // 20261031 ZJH 仅 Windows：要用系统接口认网络盘
#include <windows.h>   // 20260927 ZJH 评审 v2（R22）：GetDriveTypeW 认映射的网络盘
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#endif

namespace quartz::vision {

namespace {

// 20260927 ZJH 已知顶层键：其余原样进 extra
const QStringList& knownTopKeys() {
    static const QStringList s_lst = {QStringLiteral("version"), QStringLiteral("enabled"), QStringLiteral("dataRoot"),  // 20261031 ZJH 函数内静态，只建一次
                                      QStringLiteral("records"), QStringLiteral("recordDays"), QStringLiteral("includeSimulated"),
                                      QStringLiteral("inFlightPerCamera"), QStringLiteral("images"), QStringLiteral("stations"),
                                      QStringLiteral("disk")};
    return s_lst;  // 20261031 ZJH 返回已知顶层键表
}

// 20260927 ZJH 整数键：缺 → 保留原值；不是数 → 警告保留原值；越界 → 钳位并警告
void readInt(const QJsonObject& o, const QString& strKey, int nMin, int nMax, int* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;  // 20261031 ZJH 没写这个键：保留原值
    const QJsonValue v = o.value(strKey);  // 20261031 ZJH 取这个键的值
    if (!v.isDouble()) {                   // 20261031 ZJH 不是数：警告并保留原值
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是数，用 %3").arg(strWhere, strKey).arg(*pVal);  // 20261031 ZJH 说明哪个键不是数、沿用什么值
        return;  // 20261031 ZJH 不改原值
    }
    const double d = v.toDouble();  // 20261031 ZJH 原始数值
    const int n = static_cast<int>(std::clamp(d, static_cast<double>(nMin), static_cast<double>(nMax)));  // 20261031 ZJH 钳到范围内再转整数
    if (d < nMin || d > nMax) {     // 20261031 ZJH 越界才警告
        if (pWarn) *pWarn << QStringLiteral("%1.%2 = %3 越界，钳到 %4（范围 %5–%6）").arg(strWhere, strKey).arg(d).arg(n).arg(nMin).arg(nMax);  // 20261031 ZJH 说明原值、钳后的值与合法范围
    }
    *pVal = n;                      // 20261031 ZJH 写回钳后的值
}

// 20261031 ZJH 浮点键：缺 → 保留原值，不是数 → 警告保留，越界 → 钳位并警告
void readDouble(const QJsonObject& o, const QString& strKey, double dMin, double dMax, double* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;  // 20261031 ZJH 没写这个键：保留原值
    const QJsonValue v = o.value(strKey);  // 20261031 ZJH 取这个键的值
    if (!v.isDouble()) {                   // 20261031 ZJH 不是数：警告并保留原值
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是数，用 %3").arg(strWhere, strKey).arg(*pVal);  // 20261031 ZJH 说明哪个键不是数、沿用什么值
        return;  // 20261031 ZJH 不改原值
    }
    const double d = v.toDouble();  // 20261031 ZJH 原始数值
    const double c = std::clamp(d, dMin, dMax);  // 20261031 ZJH 钳到范围内
    if (c != d && pWarn) *pWarn << QStringLiteral("%1.%2 = %3 越界，钳到 %4").arg(strWhere, strKey).arg(d).arg(c);  // 20261031 ZJH 钳过才警告
    *pVal = c;                      // 20261031 ZJH 写回钳后的值
}

// 20261031 ZJH 真假键：缺 → 保留原值，不是真假值 → 警告保留
void readBool(const QJsonObject& o, const QString& strKey, bool* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;  // 20261031 ZJH 没写这个键：保留原值
    const QJsonValue v = o.value(strKey);  // 20261031 ZJH 取这个键的值
    if (!v.isBool()) {                     // 20261031 ZJH 不是真假值：警告并保留原值
        if (pWarn) *pWarn << QStringLiteral("%1.%2 不是真假值，用 %3").arg(strWhere, strKey, *pVal ? QStringLiteral("true") : QStringLiteral("false"));  // 20261031 ZJH 说明哪个键写错、沿用什么值
        return;  // 20261031 ZJH 不改原值
    }
    *pVal = v.toBool();  // 20261031 ZJH 写回读到的真假值
}

// 20260927 ZJH 格式名：必须是 ImageWriter 认得的；认不出退回原值并警告——绝不留一个写盘时才炸的格式名
void readFormat(const QJsonObject& o, const QString& strKey, QString* pVal, const QString& strWhere, QStringList* pWarn) {
    if (!o.contains(strKey)) return;  // 20261031 ZJH 没写这个键：保留原值
    const QString s = o.value(strKey).toString().trimmed().toLower();  // 20261031 ZJH 格式名去空白、转小写
    QString strHalcon, strExt;        // 20261031 ZJH HALCON 格式名与扩展名，只为校验用
    if (!ImageWriter::formatSpec(s, 0, &strHalcon, &strExt) || s.isEmpty()) {  // 20261031 ZJH ImageWriter 不认识或为空：不收
        // 20261031 ZJH 说明写的是什么、支持哪些、沿用什么
        if (pWarn) *pWarn << QStringLiteral("%1.%2 = 「%3」不是支持的图像格式（bmp / png / tiff / tiff lzw / jpeg），用 %4")
                                 .arg(strWhere, strKey, o.value(strKey).toString(), *pVal);
        return;  // 20261031 ZJH 不改原值
    }
    *pVal = s;   // 20261031 ZJH 写回规范化后的格式名
}

// 20260927 ZJH images 段（缺省段与覆盖段同一个读法）：只动写了的键
void readImagePolicy(const QJsonObject& o, ImagePolicy* p, const QString& strWhere, QStringList* pWarn) {
    if (o.contains(QStringLiteral("mode"))) {  // 20261031 ZJH 写了存图模式才读
        ImageSaveMode m;                       // 20261031 ZJH 解析出的模式
        if (imageSaveModeFromName(o.value(QStringLiteral("mode")).toString(), &m)) p->mode = m;  // 20261031 ZJH 认得就收下
        // 20261031 ZJH 认不出：警告并沿用原模式
        else if (pWarn) *pWarn << QStringLiteral("%1.mode = 「%2」认不出（off / all / ng / ok / sample），用 %3")
                                      .arg(strWhere, o.value(QStringLiteral("mode")).toString(), QString::fromLatin1(imageSaveModeName(p->mode)));
    }
    readInt(o, QStringLiteral("sampleEvery"), 1, 1000000, &p->nSampleEvery, strWhere, pWarn);  // 20261031 ZJH 抽样间隔：每 N 件存 1 件，N 取 1–1000000
    readBool(o, QStringLiteral("sampleKeepNg"), &p->bSampleKeepNg, strWhere, pWarn);           // 20261031 ZJH 抽样时 NG 是否全存
    readFormat(o, QStringLiteral("formatNg"), &p->strFormatNg, strWhere, pWarn);               // 20261031 ZJH NG 图格式
    readFormat(o, QStringLiteral("formatOk"), &p->strFormatOk, strWhere, pWarn);               // 20261031 ZJH OK 图格式
    readInt(o, QStringLiteral("jpegQuality"), 1, 100, &p->nJpegQuality, strWhere, pWarn);      // 20261031 ZJH JPEG 质量 1–100
}

// 20261031 ZJH 存图策略写成 JSON，缺省段与覆盖段同一个形状
QJsonObject imagePolicyJson(const ImagePolicy& p) {
    QJsonObject o;  // 20261031 ZJH 输出的 JSON 对象
    o.insert(QStringLiteral("mode"), QString::fromLatin1(imageSaveModeName(p.mode)));  // 20261031 ZJH 存图模式名
    o.insert(QStringLiteral("sampleEvery"), p.nSampleEvery);  // 20261031 ZJH 抽样间隔
    o.insert(QStringLiteral("sampleKeepNg"), p.bSampleKeepNg);  // 20261031 ZJH 抽样时 NG 是否全存
    o.insert(QStringLiteral("formatNg"), p.strFormatNg);        // 20261031 ZJH NG 图格式
    o.insert(QStringLiteral("formatOk"), p.strFormatOk);        // 20261031 ZJH OK 图格式
    o.insert(QStringLiteral("jpegQuality"), p.nJpegQuality);    // 20261031 ZJH JPEG 质量
    return o;  // 20261031 ZJH 返回策略 JSON
}

// 20260927 ZJH 摘要里的格式写法：jpeg 带质量
QString formatLabel(const QString& strFormat, int nQuality) {
    if (strFormat == QStringLiteral("jpeg") || strFormat == QStringLiteral("jpg")) return QStringLiteral("jpeg %1").arg(nQuality);  // 20261031 ZJH jpeg 后面带上质量
    return strFormat;  // 20261031 ZJH 别的格式只写名字
}

// 20261031 ZJH 一条存图策略的人话摘要（模式、抽样、格式）
QString policySummary(const ImagePolicy& p) {
    QString s = imageSaveModeLabel(p.mode);  // 20261031 ZJH 先写模式的中文名
    if (p.mode == ImageSaveMode::Sample) {   // 20261031 ZJH 抽样模式：补上间隔与 NG 是否全存
        s += QStringLiteral("（每 %1 件存 1 件%2）").arg(p.nSampleEvery).arg(p.bSampleKeepNg ? QStringLiteral("，NG 全存") : QString());  // 20261031 ZJH 如「每 10 件存 1 件，NG 全存」
    }
    if (p.mode != ImageSaveMode::Off) {      // 20261031 ZJH 存图时再补上两种格式
        s += QStringLiteral("，NG %1 / OK %2").arg(formatLabel(p.strFormatNg, p.nJpegQuality), formatLabel(p.strFormatOk, p.nJpegQuality));  // 20261031 ZJH 如「NG bmp / OK jpeg 90」
    }
    return s;  // 20261031 ZJH 返回摘要
}

}

// 20261031 ZJH 存图模式 → JSON 里的名字
const char* imageSaveModeName(ImageSaveMode mode) {
    switch (mode) {  // 20261031 ZJH 逐个枚举值给固定名字
    case ImageSaveMode::Off:    return "off";  // 20261031 ZJH 不存图
    case ImageSaveMode::All:    return "all";  // 20261031 ZJH 全部存
    case ImageSaveMode::NgOnly: return "ng";   // 20261031 ZJH 只存 NG
    case ImageSaveMode::OkOnly: return "ok";   // 20261031 ZJH 只存 OK
    case ImageSaveMode::Sample: return "sample";  // 20261031 ZJH 抽样
    }
    return "ng";   // 20260927 ZJH 走不到；编译器要求有返回
}

// 20261031 ZJH JSON 里的名字 → 存图模式，不区分大小写
bool imageSaveModeFromName(const QString& strName, ImageSaveMode* pOut) {
    const QString s = strName.trimmed().toLower();  // 20261031 ZJH 去空白、转小写再比
    if (s == QStringLiteral("off"))    { *pOut = ImageSaveMode::Off;    return true; }  // 20261031 ZJH 不存图
    if (s == QStringLiteral("all"))    { *pOut = ImageSaveMode::All;    return true; }  // 20261031 ZJH 全部存
    if (s == QStringLiteral("ng"))     { *pOut = ImageSaveMode::NgOnly; return true; }  // 20261031 ZJH 只存 NG
    if (s == QStringLiteral("ok"))     { *pOut = ImageSaveMode::OkOnly; return true; }  // 20261031 ZJH 只存 OK
    if (s == QStringLiteral("sample")) { *pOut = ImageSaveMode::Sample; return true; }  // 20261031 ZJH 抽样
    return false;  // 20261031 ZJH 认不出
}

// 20261031 ZJH 存图模式的中文名，界面与审计摘要用
QString imageSaveModeLabel(ImageSaveMode mode) {
    switch (mode) {  // 20261031 ZJH 逐个枚举值给中文名
    case ImageSaveMode::Off:    return QStringLiteral("不存图");  // 20261031 ZJH 不存图
    case ImageSaveMode::All:    return QStringLiteral("全部存");  // 20261031 ZJH 全部存
    case ImageSaveMode::NgOnly: return QStringLiteral("只存 NG");  // 20261031 ZJH 只存 NG
    case ImageSaveMode::OkOnly: return QStringLiteral("只存 OK");  // 20261031 ZJH 只存 OK
    case ImageSaveMode::Sample: return QStringLiteral("抽样");     // 20261031 ZJH 抽样
    }
    return QString();  // 20261031 ZJH 走不到，编译器要求有返回
}

// 20261031 ZJH 从 JSON 读落盘配置：缺键用缺省，坏值钳位或退回并警告，不拒收整份
StorageConfig StorageConfig::fromJson(const QJsonObject& o, QStringList* pWarnings) {
    StorageConfig c;  // 20261031 ZJH 从缺省值起步
    const QString strTop = QStringLiteral("storage");  // 20261031 ZJH 警告里的位置前缀
    readBool(o, QStringLiteral("enabled"), &c.bEnabled, strTop, pWarnings);  // 20261031 ZJH 总开关
    if (o.contains(QStringLiteral("dataRoot"))) c.strDataRoot = o.value(QStringLiteral("dataRoot")).toString().trimmed();  // 20261031 ZJH 数据根目录，写了才读
    readBool(o, QStringLiteral("records"), &c.bRecords, strTop, pWarnings);  // 20261031 ZJH 写库开关
    readInt(o, QStringLiteral("recordDays"), 0, 3650, &c.nRecordDays, strTop, pWarnings);  // 20261031 ZJH 记录保留天数 0–3650
    readBool(o, QStringLiteral("includeSimulated"), &c.bIncludeSimulated, strTop, pWarnings);  // 20261031 ZJH 模拟与回放来源是否落盘
    readInt(o, QStringLiteral("inFlightPerCamera"), 1, 16, &c.nInFlightPerCamera, strTop, pWarnings);  // 20261031 ZJH 每台相机在途图数 1–16
    readImagePolicy(o.value(QStringLiteral("images")).toObject(), &c.images, QStringLiteral("images"), pWarnings);  // 20261031 ZJH 缺省存图策略段
    // 20260927 ZJH 覆盖段原样存「写了的键」——policyFor 时才叠到缺省段上；这里只校验，校验不过的键丢掉并警告，
    // 否则一个写错的格式名会一直躺在文件里、每次启动警告一次
    const QJsonObject oSt = o.value(QStringLiteral("stations")).toObject();
    static const QStringList s_lstPolicyKeys = {QStringLiteral("mode"), QStringLiteral("sampleEvery"), QStringLiteral("sampleKeepNg"),  // 20261031 ZJH 覆盖段里认的键
                                                QStringLiteral("formatNg"), QStringLiteral("formatOk"), QStringLiteral("jpegQuality")};
    static const QStringList s_lstNumericKeys = {QStringLiteral("sampleEvery"), QStringLiteral("jpegQuality")};  // 20261031 ZJH 其中的数值键
    // 20261031 ZJH 逐个工位的覆盖段校验，只留读得进来的键
    for (auto it = oSt.constBegin(); it != oSt.constEnd(); ++it) {
        const QString strStation = it.key();  // 20261031 ZJH 工位名
        const QJsonObject oOv = it.value().toObject();  // 20261031 ZJH 这个工位的覆盖段
        QJsonObject oClean;                   // 20261031 ZJH 校验后留下的键
        const QString strWhere = QStringLiteral("stations.%1").arg(strStation);  // 20261031 ZJH 警告里的位置前缀
        // 20261031 ZJH 逐个键试读
        for (auto k = oOv.constBegin(); k != oOv.constEnd(); ++k) {
            if (!s_lstPolicyKeys.contains(k.key())) {  // 20261031 ZJH 不是存图策略的键：警告并丢掉
                if (pWarnings) *pWarnings << QStringLiteral("%1.%2 不是存图策略的键，忽略").arg(strWhere, k.key());  // 20261031 ZJH 说明哪个键被忽略
                continue;
            }
            ImagePolicy probe;   // 20260927 ZJH 单键试读：读得进来才留
            QStringList lstKeyWarn;  // 20261031 ZJH 这个键试读时的警告
            QJsonObject oOne;        // 20261031 ZJH 只含这一个键的段
            oOne.insert(k.key(), k.value());  // 20261031 ZJH 放进这一个键
            readImagePolicy(oOne, &probe, strWhere, &lstKeyWarn);  // 20261031 ZJH 用缺省段的读法试读
            if (pWarnings) *pWarnings << lstKeyWarn;               // 20261031 ZJH 试读的警告转给调用方
            // 20260927 ZJH 数值键：是数就按钳后的值留（与缺省段同一口径）；不是数整键丢掉——若把试读用的缺省值写进覆盖，
            // 就成了「一个写坏的键悄悄变成缺省值、还被当成用户覆盖」。非数值键（枚举 / 格式 / 真假）有警告即丢
            const bool bNumeric = s_lstNumericKeys.contains(k.key());
            const bool bUsable = bNumeric ? k.value().isDouble() : lstKeyWarn.isEmpty();  // 20261031 ZJH 数值键看是不是数，其余看有没有警告
            if (bUsable) oClean.insert(k.key(), imagePolicyJson(probe).value(k.key()));   // 20261031 ZJH 能用就按规范化后的值留下
        }
        if (!oClean.isEmpty()) c.stationOverrides.insert(strStation, oClean);             // 20261031 ZJH 有留下的键才记这个工位的覆盖
    }
    const QJsonObject oDisk = o.value(QStringLiteral("disk")).toObject();                 // 20261031 ZJH 磁盘策略段
    readDouble(oDisk, QStringLiteral("maxGB"), 0.0, 1.0e6, &c.disk.dMaxGB, QStringLiteral("disk"), pWarnings);  // 20261031 ZJH 图目录容量上限 GB，0 = 不限
    readDouble(oDisk, QStringLiteral("minFreeGB"), 0.0, 1.0e5, &c.disk.dMinFreeGB, QStringLiteral("disk"), pWarnings);  // 20261031 ZJH 数据盘最低剩余 GB，0 = 不查
    readInt(oDisk, QStringLiteral("okDays"), 0, 3650, &c.disk.nOkDays, QStringLiteral("disk"), pWarnings);              // 20261031 ZJH OK 图保留天数
    readInt(oDisk, QStringLiteral("ngDays"), 0, 3650, &c.disk.nNgDays, QStringLiteral("disk"), pWarnings);              // 20261031 ZJH NG 图保留天数
    readInt(oDisk, QStringLiteral("ngKeepMinDays"), 0, 3650, &c.disk.nNgKeepMinDays, QStringLiteral("disk"), pWarnings);  // 20261031 ZJH 按容量删时 NG 最少保留天数
    if (oDisk.contains(QStringLiteral("whenFull"))) {  // 20261031 ZJH 写了满盘动作才读
        const QString s = oDisk.value(QStringLiteral("whenFull")).toString().trimmed().toLower();                       // 20261031 ZJH 去空白、转小写
        if (s == QStringLiteral("roll")) c.disk.whenFull = DiskFullAction::Roll;  // 20261031 ZJH 滚动删最旧
        else if (s == QStringLiteral("stop")) c.disk.whenFull = DiskFullAction::Stop;  // 20261031 ZJH 停止存图
        else if (pWarnings) *pWarnings << QStringLiteral("disk.whenFull = 「%1」认不出（roll / stop），用 roll").arg(s);         // 20261031 ZJH 认不出：警告并沿用滚动
    }
    // 20261031 ZJH 不认识的顶层键原样进 extra
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!knownTopKeys().contains(it.key())) c.extra.insert(it.key(), it.value());  // 20261031 ZJH 不在已知键表里才收
    }
    return c;  // 20261031 ZJH 返回读好的配置
}

// 20261031 ZJH 落盘配置写成 JSON，全部键都写出
QJsonObject StorageConfig::toJson() const {
    QJsonObject o = extra;   // 20260927 ZJH 先铺不认识的键，已知键后写、同名以已知的为准
    o.insert(QStringLiteral("version"), 1);  // 20261031 ZJH 文件格式版本
    o.insert(QStringLiteral("enabled"), bEnabled);  // 20261031 ZJH 总开关
    o.insert(QStringLiteral("dataRoot"), strDataRoot);  // 20261031 ZJH 数据根目录
    o.insert(QStringLiteral("records"), bRecords);      // 20261031 ZJH 写库开关
    o.insert(QStringLiteral("recordDays"), nRecordDays);  // 20261031 ZJH 记录保留天数
    o.insert(QStringLiteral("includeSimulated"), bIncludeSimulated);  // 20261031 ZJH 模拟与回放来源是否落盘
    o.insert(QStringLiteral("inFlightPerCamera"), nInFlightPerCamera);  // 20261031 ZJH 每台相机在途图数
    o.insert(QStringLiteral("images"), imagePolicyJson(images));        // 20261031 ZJH 缺省存图策略
    QJsonObject oSt;  // 20261031 ZJH 按工位覆盖段
    // 20261031 ZJH 逐个工位写覆盖
    for (auto it = stationOverrides.constBegin(); it != stationOverrides.constEnd(); ++it) {
        if (!it.value().isEmpty()) oSt.insert(it.key(), it.value());    // 20261031 ZJH 空覆盖不写
    }
    o.insert(QStringLiteral("stations"), oSt);  // 20261031 ZJH 写覆盖段
    QJsonObject oDisk;  // 20261031 ZJH 磁盘策略段
    oDisk.insert(QStringLiteral("maxGB"), disk.dMaxGB);  // 20261031 ZJH 容量上限
    oDisk.insert(QStringLiteral("minFreeGB"), disk.dMinFreeGB);  // 20261031 ZJH 最低剩余
    oDisk.insert(QStringLiteral("okDays"), disk.nOkDays);        // 20261031 ZJH OK 保留天数
    oDisk.insert(QStringLiteral("ngDays"), disk.nNgDays);        // 20261031 ZJH NG 保留天数
    oDisk.insert(QStringLiteral("ngKeepMinDays"), disk.nNgKeepMinDays);  // 20261031 ZJH NG 最少保留天数
    oDisk.insert(QStringLiteral("whenFull"), disk.whenFull == DiskFullAction::Stop ? QStringLiteral("stop") : QStringLiteral("roll"));  // 20261031 ZJH 满盘动作
    o.insert(QStringLiteral("disk"), oDisk);                     // 20261031 ZJH 写磁盘策略段
    return o;  // 20261031 ZJH 返回整份 JSON
}

// 20261031 ZJH 某工位实际生效的存图策略：缺省段叠上覆盖里写了的键
ImagePolicy StorageConfig::policyFor(const QString& strStation) const {
    ImagePolicy p = images;  // 20261031 ZJH 从缺省段起步
    const auto it = stationOverrides.constFind(strStation);  // 20261031 ZJH 找这个工位的覆盖
    if (it != stationOverrides.constEnd()) readImagePolicy(it.value(), &p, QString(), nullptr);   // 20260927 ZJH 覆盖段 fromJson 时已校验过
    return p;                // 20261031 ZJH 返回叠好的策略
}

// 20261031 ZJH 解析数据根目录：空用程序目录下的 data，相对按程序目录
QString StorageConfig::resolvedDataRoot(const QString& strAppRoot) const {
    const QString strRoot = strDataRoot.trimmed();  // 20261031 ZJH 去首尾空白
    if (strRoot.isEmpty()) return QDir::cleanPath(QDir(strAppRoot).absoluteFilePath(QStringLiteral("data")));  // 20261031 ZJH 空：程序目录下的 data
    return QDir::cleanPath(QDir(strAppRoot).absoluteFilePath(QDir::fromNativeSeparators(strRoot)));            // 20261031 ZJH 相对路径按程序目录解析，绝对路径原样，统一正斜杠
}

// 20261031 ZJH 校验数据根目录：不能为空、不能是盘根、不能在网络上
bool StorageConfig::validateDataRoot(const QString& strResolved, QString* pErr) {
    if (strResolved.trimmed().isEmpty()) {  // 20261031 ZJH 空路径
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录为空");  // 20261031 ZJH 写原因
        return false;                       // 20261031 ZJH 拒绝
    }
    if (QDir(strResolved).isRoot()) {       // 20261031 ZJH 是盘根
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录不能是盘根（%1），请建一个子目录，例如 %2QuartzData").arg(strResolved, strResolved);  // 20261031 ZJH 写原因并建议建子目录
        return false;                       // 20261031 ZJH 拒绝
    }
    // 20260927 ZJH 评审 v2（R22）：网络路径拒绝——SQLite 的 WAL 不支持网络文件系统（自带 sqlite3.c 写明），
    // 多台机器指向同一个共享目录还会互相按自己的账删对方的图。UNC（//server/share）Qt 不当盘根，要单独认
    if (strResolved.startsWith(QStringLiteral("//")) || strResolved.startsWith(QStringLiteral("\\\\"))) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录不能是网络路径（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录").arg(strResolved);  // 20261031 ZJH 写原因：WAL 不支持网络盘
        return false;  // 20261031 ZJH 拒绝
    }
#ifdef Q_OS_WIN        // 20261031 ZJH 仅 Windows：再查盘符是不是映射的网络盘
    const QString strDrive = QDir::toNativeSeparators(strResolved.left(3));   // 「D:\」
    if (strDrive.size() == 3 && strDrive.at(1) == QLatin1Char(':')            // 20261031 ZJH 形如「D:\」且系统报远程盘
        && GetDriveTypeW(reinterpret_cast<LPCWSTR>(strDrive.utf16())) == DRIVE_REMOTE) {
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "数据根目录在映射的网络盘上（%1）：库用的 WAL 不支持网络盘，请配本机磁盘上的目录").arg(strResolved);  // 20261031 ZJH 写原因：WAL 不支持网络盘
        return false;  // 20261031 ZJH 拒绝
    }
#endif
    return true;       // 20261031 ZJH 合法
}

// 20261031 ZJH 缺省配置文件位置
QString StorageConfig::defaultFilePath() {
    return foundation::Paths::config() + QStringLiteral("/storage.json");  // 20261031 ZJH config 目录下的 storage.json
}

// 20261031 ZJH 从文件读落盘配置：没文件用缺省，文件坏用缺省并返回假
bool StorageConfig::load(const QString& strPath, StorageConfig* pOut, QString* pErr, QStringList* pWarnings) {
    *pOut = StorageConfig{};                        // 20261031 ZJH 先置缺省，失败时调用方拿到的也是缺省
    if (!QFileInfo::exists(strPath)) return true;   // 20260927 ZJH 没有文件 = 用缺省，不是错
    QFile f(strPath);  // 20261031 ZJH 配置文件
    if (!f.open(QIODevice::ReadOnly)) {             // 20261031 ZJH 打不开
        if (pErr) *pErr = QStringLiteral("读不了 %1：%2").arg(strPath, f.errorString());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 读失败
    }
    QJsonParseError je;  // 20261031 ZJH JSON 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);  // 20261031 ZJH 读全文解析
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {        // 20261031 ZJH 不是合法 JSON 或不是对象
        if (pErr) *pErr = QStringLiteral("%1 不是合法的 JSON 对象：%2（偏移 %3）").arg(strPath, je.errorString()).arg(je.offset);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 读失败
    }
    *pOut = fromJson(doc.object(), pWarnings);  // 20261031 ZJH 按 fromJson 的规则读入
    return true;       // 20261031 ZJH 读成功
}

// 20261031 ZJH 把配置原子写到文件，必要时先建目录
bool StorageConfig::save(const QString& strPath, QString* pErr) const {
    const QFileInfo fi(strPath);  // 20261031 ZJH 目标文件信息
    if (!QDir().mkpath(fi.absolutePath())) {  // 20261031 ZJH 建父目录，失败就不写
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "建不出目录 %1").arg(fi.absolutePath());  // 20261031 ZJH 写原因
        return false;             // 20261031 ZJH 写失败
    }
    // 20260927 ZJH 原子写：写到一半断电也不会留下半份 JSON（下次启动读坏文件会退回缺省——比半份配置更可预期，但仍然别让它发生）
    QSaveFile f(strPath);
    if (!f.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开临时文件
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "写不了 %1：%2").arg(strPath, f.errorString());  // 20261031 ZJH 写原因
        return false;                     // 20261031 ZJH 写失败
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));  // 20261031 ZJH 写缩进格式的 JSON
    if (!f.commit()) {                    // 20261031 ZJH 提交失败（改名替换没成）
        if (pErr) *pErr = QCoreApplication::translate("StorageConfig", "写 %1 失败：%2").arg(strPath, f.errorString());  // 20261031 ZJH 写原因
        return false;                     // 20261031 ZJH 写失败
    }
    return true;  // 20261031 ZJH 写成功
}

// 20261031 ZJH 列出从 from 改到 to 会让清理删得更多的项
QStringList StorageConfig::moreAggressiveChanges(const StorageConfig& from, const StorageConfig& to) {
    QStringList lst;  // 20261031 ZJH 人话清单
    // 20260927 ZJH 天数：0 = 不按天删。从「不删」改成「删」、或天数变短，都是更激进
    const auto shorter = [](int nFrom, int nTo) { return nTo > 0 && (nFrom <= 0 || nTo < nFrom); };
    const auto dayText = [](int n) { return n <= 0 ? QCoreApplication::translate("StorageConfig", "不按天删") : QCoreApplication::translate("StorageConfig", "%1 天").arg(n); };  // 20261031 ZJH 天数的人话写法，0 写「不按天删」
    if (shorter(from.disk.nOkDays, to.disk.nOkDays))  // 20261031 ZJH OK 图保留变短
        lst << QCoreApplication::translate("StorageConfig", "OK 图保留：%1 → %2").arg(dayText(from.disk.nOkDays), dayText(to.disk.nOkDays));
    if (shorter(from.disk.nNgDays, to.disk.nNgDays))  // 20261031 ZJH NG 图保留变短
        lst << QCoreApplication::translate("StorageConfig", "NG 图保留：%1 → %2").arg(dayText(from.disk.nNgDays), dayText(to.disk.nNgDays));
    if (to.disk.nNgKeepMinDays < from.disk.nNgKeepMinDays)  // 20261031 ZJH NG 最少保留天数调小
        lst << QCoreApplication::translate("StorageConfig", "NG 至少留：%1 → %2 天").arg(from.disk.nNgKeepMinDays).arg(to.disk.nNgKeepMinDays);
    // 20260927 ZJH 容量：0 = 不限。从不限改成有限、或上限调小
    if (to.disk.dMaxGB > 0 && (from.disk.dMaxGB <= 0 || to.disk.dMaxGB < from.disk.dMaxGB)) {
        lst << QCoreApplication::translate("StorageConfig", "图占用上限：%1 → %2 GB")  // 20261031 ZJH 写上限的前后值
                   .arg(from.disk.dMaxGB > 0 ? QString::number(from.disk.dMaxGB) : QCoreApplication::translate("StorageConfig", "不限"))
                   .arg(to.disk.dMaxGB);
    }
    if (to.disk.dMinFreeGB > from.disk.dMinFreeGB)  // 20261031 ZJH 最低剩余调大，删得更早
        lst << QCoreApplication::translate("StorageConfig", "数据盘至少留：%1 → %2 GB").arg(from.disk.dMinFreeGB).arg(to.disk.dMinFreeGB);
    if (from.disk.whenFull == DiskFullAction::Stop && to.disk.whenFull == DiskFullAction::Roll)  // 20261031 ZJH 停止存图改成滚动删
        lst << QCoreApplication::translate("StorageConfig", "到上限时：停止存图 → 滚动删最旧的");
    if (shorter(from.nRecordDays, to.nRecordDays))  // 20261031 ZJH 记录保留变短
        lst << QCoreApplication::translate("StorageConfig", "记录保留：%1 → %2").arg(dayText(from.nRecordDays), dayText(to.nRecordDays));
    return lst;  // 20261031 ZJH 空 = 没有更激进的改动
}

// 20261031 ZJH 一行人话摘要，审计与状态面板用
QString StorageConfig::summary() const {
    if (!bEnabled) return QStringLiteral("落盘总开关关");  // 20261031 ZJH 总开关关了就只说这一句
    QStringList lst;  // 20261031 ZJH 摘要各段
    lst << QStringLiteral("存图 %1").arg(policySummary(images));  // 20261031 ZJH 缺省存图策略
    lst << (bRecords ? QStringLiteral("写库 开（留 %1 天）").arg(nRecordDays) : QStringLiteral("写库 关"));  // 20261031 ZJH 写库开关与保留天数
    // 20261031 ZJH 磁盘策略各项
    lst << QStringLiteral("磁盘 %1 / 剩余 ≥ %2 GB / OK 留 %3 天 / NG 留 %4 天（按容量删时至少留 %5 天）/ 满了%6")
               .arg(disk.dMaxGB > 0 ? QStringLiteral("≤ %1 GB").arg(disk.dMaxGB) : QStringLiteral("不限容量"))
               .arg(disk.dMinFreeGB)
               .arg(disk.nOkDays)
               .arg(disk.nNgDays)
               .arg(disk.nNgKeepMinDays)
               .arg(disk.whenFull == DiskFullAction::Stop ? QStringLiteral("停止存图") : QStringLiteral("滚动删旧"));
    lst << (bIncludeSimulated ? QStringLiteral("模拟 / 回放来源也落盘（图进 images_replay）") : QStringLiteral("模拟 / 回放来源不落盘"));  // 20261031 ZJH 模拟与回放来源是否落盘
    lst << QStringLiteral("每相机在途 %1 张").arg(nInFlightPerCamera);  // 20261031 ZJH 每相机在途图数
    lst << QStringLiteral("数据根 %1").arg(strDataRoot.isEmpty() ? QStringLiteral("<程序目录>/data") : strDataRoot);        // 20261031 ZJH 数据根，空时写缺省位置
    // 20261031 ZJH 每个工位的覆盖各写一段
    for (auto it = stationOverrides.constBegin(); it != stationOverrides.constEnd(); ++it) {
        lst << QStringLiteral("工位 %1：%2").arg(it.key(), policySummary(policyFor(it.key())));  // 20261031 ZJH 工位名与它生效的策略
    }
    return lst.join(QStringLiteral("；"));  // 20261031 ZJH 各段用中文分号连起来
}

}
