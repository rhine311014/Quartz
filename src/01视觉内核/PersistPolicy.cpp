#include "PersistPolicy.h"
#include <QDate>
#include <QDateTime>
#include "PeerImageName.h"   // 20261111 ZJH 评审 G1：同组帧文件名判据（与图像源算子共用）
#include <QRegularExpression>

namespace quartz::vision {

// 20261031 ZJH 按存图策略决定这条记录存不存、存成什么格式
ImageDecision decideImage(const ImagePolicy& policy, bool bOk, bool bHasFrame, bool bAborted, quint64* pSampleCounter) {
    ImageDecision d;            // 20261031 ZJH 缺省是不存，下面按情形改
    if (!bHasFrame) return d;   // 20260927 ZJH 超时记录没有帧，只写库
    if (bAborted) return d;     // 20260927 ZJH 评审 v2（R2）：中止只写库，不推抽样计数
    // 20261031 ZJH 按策略模式分支
    switch (policy.mode) {
    case ImageSaveMode::Off:    d.bSave = false; break;  // 20261031 ZJH 关掉存图
    case ImageSaveMode::All:    d.bSave = true;  break;  // 20261031 ZJH 每件都存
    case ImageSaveMode::NgOnly: d.bSave = !bOk;  break;  // 20261031 ZJH 只存 NG
    case ImageSaveMode::OkOnly: d.bSave = bOk;   break;  // 20261031 ZJH 只存 OK
    case ImageSaveMode::Sample:  // 20261031 ZJH 抽样：每 N 件存一件
        if (!bOk && policy.bSampleKeepNg) {              // 20261031 ZJH NG 且设了「NG 全存」
            d.bSave = true;   // 20260927 ZJH NG 全存，且不占抽样名额
        } else {              // 20261031 ZJH 其余受抽样约束的记录
            const quint64 nN = policy.nSampleEvery > 0 ? static_cast<quint64>(policy.nSampleEvery) : 1;  // 20261031 ZJH 抽样间隔，没配或配成非正数按 1（每件都存）
            const quint64 nIdx = pSampleCounter ? (*pSampleCounter)++ : 0;  // 20261031 ZJH 取本件的抽样序号并让计数器前进，没给计数器按第 0 个
            d.bSave = (nIdx % nN) == 0;   // 20260927 ZJH 第 0、N、2N… 个（即第 1、N+1… 件）
        }
        break;
    }
    // 20261031 ZJH 决定要存时才定格式与质量
    if (d.bSave) {
        d.strFormat = bOk ? policy.strFormatOk : policy.strFormatNg;  // 20261031 ZJH OK 与 NG 可以配不同的图片格式
        d.nJpegQuality = policy.nJpegQuality;  // 20261031 ZJH JPEG 质量照策略
    }
    return d;  // 20261031 ZJH 交回这条记录的存图决定
}

// 20261031 ZJH 工位名转成能当 Windows 目录名的串
QString stationDirName(const QString& strStation) {
    QString s;  // 20261031 ZJH 转换结果
    s.reserve(strStation.size());  // 20261031 ZJH 结果与原名差不多长，按原名长度预先分配
    for (const QChar ch : strStation) {  // 20261031 ZJH 逐字符检查
        const ushort u = ch.unicode();   // 20261031 ZJH 字符的编码值，判控制字符用
        const bool bBad = u < 0x20 || ch == QLatin1Char('\\') || ch == QLatin1Char('/') || ch == QLatin1Char(':')  // 20261031 ZJH 控制字符与 Windows 文件名不许有的字符算坏字符
                          || ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"')
                          || ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|');
        s += bBad ? QLatin1Char('_') : ch;  // 20261031 ZJH 坏字符换成下划线，其余照抄
    }
    // 20260927 ZJH 尾部的点与空格：Windows 建目录时会悄悄去掉，「工位1.」落盘成「工位1」，库里的路径就指空了
    while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))) s.chop(1);
    if (s.isEmpty()) return QStringLiteral("_");  // 20261031 ZJH 全被去光了就给一个下划线
    // 20260927 ZJH 保留设备名（不分大小写，带不带扩展名都算）：建不出目录，或者建成设备
    static const QRegularExpression s_reDevice(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\\..*)?$"),
                                               QRegularExpression::CaseInsensitiveOption);
    if (s_reDevice.match(s).hasMatch()) s.prepend(QLatin1Char('_'));  // 20261031 ZJH 撞上设备名时前面加下划线
    return s;  // 20261031 ZJH 交回可用的目录名
}

// 20261031 ZJH 毫秒时间戳转成本地日期串
QString dayString(qint64 nMsEpoch) {
    return QDateTime::fromMSecsSinceEpoch(nMsEpoch).toString(QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 本地时区的年月日
}

// 20261031 ZJH 拼出相对数据根的图路径（子树 / 日期 / 工位 / 判定 / 文件名）
QString imageRelPath(const QString& strTree, qint64 nMsEpoch, const QString& strStation, bool bOk, quint64 nPartNo, quint64 nRunSeq,
                     const QString& strExt, int nRoute) {
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(nMsEpoch);   // 20260927 ZJH 本地墙钟：现场按「几点几分」找图
    const QString strVerdict = bOk ? QStringLiteral("OK") : QStringLiteral("NG");  // 20261031 ZJH 判定段的文字，目录与文件名前缀共用
    // 20260927 ZJH 用拼接不用链式 .arg()：工位名是用户起的，里面若有「%1」，第二次 .arg() 会把它当占位符替换掉，路径就错了
    QString s = strTree + QLatin1Char('/') + dt.toString(QStringLiteral("yyyy-MM-dd")) + QLatin1Char('/') + stationDirName(strStation)
                + QLatin1Char('/') + strVerdict + QLatin1Char('/') + strVerdict + QLatin1Char('_') + dt.toString(QStringLiteral("HHmmss_zzz"));
    if (nPartNo != 0) s += QStringLiteral("_P") + QString::number(nPartNo);   // 20260927 ZJH 件号未知不写（评审 v2 R4）
    s += QStringLiteral("_S") + QString::number(nRunSeq);   // 20261031 ZJH 补上运行序号
    if (nRoute > 0) s += QStringLiteral("_C") + QString::number(nRoute + 1);   // 20261111 ZJH 多路存图：同组帧加 _C<序号+1>（第一条同组帧 _C2），主路（0）不加、文件名与老版一字不差
    return s + QLatin1Char('.') + strExt;  // 20261031 ZJH 补上扩展名，交回完整相对路径
}

// 20261111 ZJH 由主路相对路径推第 nRoute 路的相对路径：去掉主路径上已有的 _C<n> 后缀（没有就不去），按路序号重新加（0 不加）；目录与扩展名原样
QString peerImageRelPath(const QString& strMainRel, int nRoute) {
    // 20261111 ZJH 抓三段：「…_S<轮次>」「可选的 _C<n>」「.扩展名」，整串锚定；认不出这种形状（空串、别的文件）就交回空串
    static const QRegularExpression s_re(QStringLiteral("^(.*_S\\d+)(?:_C\\d+)?(\\.[A-Za-z0-9]+)$"));
    const QRegularExpressionMatch m = s_re.match(strMainRel);   // 20261111 ZJH 匹配结果
    if (!m.hasMatch()) return QString();   // 20261111 ZJH 不是本出口写的路径形状：不推
    QString strOut = m.captured(1);   // 20261111 ZJH 去掉后缀的主体
    if (nRoute > 0) strOut += QStringLiteral("_C") + QString::number(nRoute + 1);   // 20261111 ZJH 同组路加后缀，主路不加
    return strOut + m.captured(2);   // 20261111 ZJH 接回扩展名，交回
}

// 20261031 ZJH 文件名是否本出口写的（清盘只删认得的文件）
bool isPersistImageName(const QString& strFileName) {
    // 20260927 ZJH 评审 v2（R4）：判定前缀只认大写 OK / NG（出口只写大写），件号段可省；扩展名不分大小写。整串锚定——多一个字符都不认；20261111 ZJH 多路存图：_S 段后可带一段 _C<n>（同组帧）
    static const QRegularExpression s_re(QStringLiteral("^(OK|NG)_\\d{6}_\\d{3}(_P\\d+)?_S\\d+(_C\\d+)?\\.(?i:bmp|png|tif|tiff|jpg|jpeg)$"));
    return s_re.match(strFileName).hasMatch();  // 20261031 ZJH 整串匹配才算
}

// 20261111 ZJH 评审 G1：文件名是不是同组帧（_C<n>）：判据在 abi/PeerImageName.h（算子 DLL 与内核共用同一份）
bool isPersistPeerImageName(const QString& strFileName) {
    return abi::isPeerImageFileName(strFileName);   // 20261111 ZJH 直接转给共用判据
}

// 20261031 ZJH 目录名是否是合法的日期
bool isDayDirName(const QString& strName) {
    static const QRegularExpression s_re(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));  // 20261031 ZJH 先看形状是否为四位-两位-两位
    if (!s_re.match(strName).hasMatch()) return false;  // 20261031 ZJH 形状不对直接不认
    return QDate::fromString(strName, QStringLiteral("yyyy-MM-dd")).isValid();   // 20260927 ZJH 2026-13-40 这种不算
}

}
