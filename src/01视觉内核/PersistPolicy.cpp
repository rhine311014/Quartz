#include "PersistPolicy.h"
#include <QDate>
#include <QDateTime>
#include <QRegularExpression>

namespace quartz::vision {

ImageDecision decideImage(const ImagePolicy& policy, bool bOk, bool bHasFrame, bool bAborted, quint64* pSampleCounter) {
    ImageDecision d;
    if (!bHasFrame) return d;   // 20260927 ZJH 超时记录没有帧，只写库
    if (bAborted) return d;     // 20260927 ZJH 评审 v2（R2）：中止只写库，不推抽样计数
    switch (policy.mode) {
    case ImageSaveMode::Off:    d.bSave = false; break;
    case ImageSaveMode::All:    d.bSave = true;  break;
    case ImageSaveMode::NgOnly: d.bSave = !bOk;  break;
    case ImageSaveMode::OkOnly: d.bSave = bOk;   break;
    case ImageSaveMode::Sample:
        if (!bOk && policy.bSampleKeepNg) {
            d.bSave = true;   // 20260927 ZJH NG 全存，且不占抽样名额
        } else {
            const quint64 nN = policy.nSampleEvery > 0 ? static_cast<quint64>(policy.nSampleEvery) : 1;
            const quint64 nIdx = pSampleCounter ? (*pSampleCounter)++ : 0;
            d.bSave = (nIdx % nN) == 0;   // 20260927 ZJH 第 0、N、2N… 个（即第 1、N+1… 件）
        }
        break;
    }
    if (d.bSave) {
        d.strFormat = bOk ? policy.strFormatOk : policy.strFormatNg;
        d.nJpegQuality = policy.nJpegQuality;
    }
    return d;
}

QString stationDirName(const QString& strStation) {
    QString s;
    s.reserve(strStation.size());
    for (const QChar ch : strStation) {
        const ushort u = ch.unicode();
        const bool bBad = u < 0x20 || ch == QLatin1Char('\\') || ch == QLatin1Char('/') || ch == QLatin1Char(':')
                          || ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"')
                          || ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|');
        s += bBad ? QLatin1Char('_') : ch;
    }
    // 20260927 ZJH 尾部的点与空格：Windows 建目录时会悄悄去掉，「工位1.」落盘成「工位1」，库里的路径就指空了
    while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))) s.chop(1);
    if (s.isEmpty()) return QStringLiteral("_");
    // 20260927 ZJH 保留设备名（不分大小写，带不带扩展名都算）：建不出目录，或者建成设备
    static const QRegularExpression s_reDevice(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\\..*)?$"),
                                               QRegularExpression::CaseInsensitiveOption);
    if (s_reDevice.match(s).hasMatch()) s.prepend(QLatin1Char('_'));
    return s;
}

QString dayString(qint64 nMsEpoch) {
    return QDateTime::fromMSecsSinceEpoch(nMsEpoch).toString(QStringLiteral("yyyy-MM-dd"));
}

QString imageRelPath(const QString& strTree, qint64 nMsEpoch, const QString& strStation, bool bOk, quint64 nPartNo, quint64 nRunSeq,
                     const QString& strExt) {
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(nMsEpoch);   // 20260927 ZJH 本地墙钟：现场按「几点几分」找图
    const QString strVerdict = bOk ? QStringLiteral("OK") : QStringLiteral("NG");
    // 20260927 ZJH 用拼接不用链式 .arg()：工位名是用户起的，里面若有「%1」，第二次 .arg() 会把它当占位符替换掉，路径就错了
    QString s = strTree + QLatin1Char('/') + dt.toString(QStringLiteral("yyyy-MM-dd")) + QLatin1Char('/') + stationDirName(strStation)
                + QLatin1Char('/') + strVerdict + QLatin1Char('/') + strVerdict + QLatin1Char('_') + dt.toString(QStringLiteral("HHmmss_zzz"));
    if (nPartNo != 0) s += QStringLiteral("_P") + QString::number(nPartNo);   // 20260927 ZJH 件号未知不写（评审 v2 R4）
    return s + QStringLiteral("_S") + QString::number(nRunSeq) + QLatin1Char('.') + strExt;
}

bool isPersistImageName(const QString& strFileName) {
    // 20260927 ZJH 评审 v2（R4）：判定前缀只认大写 OK / NG（出口只写大写），件号段可省；扩展名不分大小写。整串锚定——多一个字符都不认
    static const QRegularExpression s_re(QStringLiteral("^(OK|NG)_\\d{6}_\\d{3}(_P\\d+)?_S\\d+\\.(?i:bmp|png|tif|tiff|jpg|jpeg)$"));
    return s_re.match(strFileName).hasMatch();
}

bool isDayDirName(const QString& strName) {
    static const QRegularExpression s_re(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
    if (!s_re.match(strName).hasMatch()) return false;
    return QDate::fromString(strName, QStringLiteral("yyyy-MM-dd")).isValid();   // 20260927 ZJH 2026-13-40 这种不算
}

}
