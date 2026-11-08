// 20261108 ZJH T3 内置板描述文件（见 CalibPlateFiles.h 头注）
#include "CalibPlateFiles.h"
#include "PathExpand.h"         // 20261108 ZJH abi::expandEnv / resolveRecipePath：${APPDIR}、${HALCONROOT}、相对 recipes/
#include <QCoreApplication>     // 20261108 ZJH 程序目录；说明文字的翻译
#include <QFile>                // 20261108 ZJH 读板描述文件的头几行
#include <QFileInfo>            // 20261108 ZJH 文件在不在、取文件名
#include <QRegularExpression>   // 20261108 ZJH 认写法、读文件头里的数

namespace quartz::vision {

namespace {
// 20261108 ZJH 写法里路径分隔符统一成正斜杠（Windows 上老参数可能是反斜杠）
QString slashed(const QString& s) {
    QString strOut = s.trimmed();                                  // 20261108 ZJH 去首尾空白
    strOut.replace(QLatin1Char('\\'), QLatin1Char('/'));           // 20261108 ZJH 反斜杠换正斜杠
    return strOut;                                                 // 20261108 ZJH 交回
}

// 20261108 ZJH 毫米数写成短串：4 位有效数字（12.5、0.6452、100）
QString mmText(double dMm) {
    return QString::number(dMm, 'g', 4);   // 20261108 ZJH 交回
}
}   // namespace

// 20261108 ZJH 内置的 22 个（与 resources/calib/ 一一对应）
const QStringList& calibBuiltinPlateNames() {
    static const QStringList s_lst = {
        QStringLiteral("caltab_100mm.descr"), QStringLiteral("caltab_10mm.descr"), QStringLiteral("caltab_200mm.descr"),
        QStringLiteral("caltab_2500um.descr"), QStringLiteral("caltab_30mm.descr"), QStringLiteral("caltab_650um.descr"),
        QStringLiteral("caltab_6mm.descr"), QStringLiteral("caltab_800mm.descr"), QStringLiteral("caltab_big.descr"),
        QStringLiteral("caltab_small.descr"),
        QStringLiteral("calplate_10mm.cpd"), QStringLiteral("calplate_1200mm.cpd"), QStringLiteral("calplate_160mm.cpd"),
        QStringLiteral("calplate_20mm.cpd"), QStringLiteral("calplate_20mm_dark_on_light.cpd"), QStringLiteral("calplate_320mm.cpd"),
        QStringLiteral("calplate_40mm.cpd"), QStringLiteral("calplate_40mm_dark_on_light.cpd"), QStringLiteral("calplate_5mm.cpd"),
        QStringLiteral("calplate_640mm.cpd"), QStringLiteral("calplate_80mm.cpd"), QStringLiteral("calplate_80mm_dark_on_light.cpd"),
    };   // 20261108 ZJH 只建一次
    return s_lst;   // 20261108 ZJH 交回
}

// 20261108 ZJH 内置目录：程序目录 / calib（没有 QCoreApplication 时拿不到程序目录，交回空）
QString calibBuiltinPlateDir() {
    if (!QCoreApplication::instance()) return QString();                     // 20261108 ZJH 没有应用对象：没有程序目录
    return QCoreApplication::applicationDirPath() + QStringLiteral("/calib");   // 20261108 ZJH 交回
}

// 20261108 ZJH 内置那一个的写法
QString calibBuiltinPlateRef(const QString& strName) {
    return QStringLiteral("${APPDIR}/calib/") + strName;   // 20261108 ZJH 交回
}

// 20261108 ZJH 缺省板（同原来的缺省 caltab_100mm）
QString calibDefaultPlateRef() {
    return calibBuiltinPlateRef(QStringLiteral("caltab_100mm.descr"));   // 20261108 ZJH 交回
}

// 20261108 ZJH 写法指的是不是内置的某一个
QString calibBuiltinPlateNameOf(const QString& strRef) {
    const QString s = slashed(strRef);   // 20261108 ZJH 规整斜杠
    // 20261108 ZJH 三种形式：${APPDIR}/calib/<名>、${HALCONROOT}/calib/<名>（老写法）、只有文件名
    static const QRegularExpression& s_re = *new QRegularExpression(QStringLiteral("^(?:\\$\\{(?:APPDIR|HALCONROOT)\\}/calib/)?([^/]+)$"),
                                                                    QRegularExpression::CaseInsensitiveOption);   // 20261108 ZJH 只建不毁（同 expandEnv 的理由）
    const QRegularExpressionMatch m = s_re.match(s);   // 20261108 ZJH 认形式
    if (!m.hasMatch()) return QString();               // 20261108 ZJH 别的路径：不是内置的
    const QString strName = m.captured(1);             // 20261108 ZJH 文件名
    for (const QString& n : calibBuiltinPlateNames()) {   // 20261108 ZJH 逐个内置名比（不分大小写）
        if (n.compare(strName, Qt::CaseInsensitive) == 0) return n;   // 20261108 ZJH 是：交回规范名
    }
    return QString();   // 20261108 ZJH 不是内置名
}

// 20261108 ZJH 写法规整
QString calibNormalizePlateRef(const QString& strRef) {
    const QString strName = calibBuiltinPlateNameOf(strRef);                  // 20261108 ZJH 是不是内置的
    return strName.isEmpty() ? strRef.trimmed() : calibBuiltinPlateRef(strName);   // 20261108 ZJH 内置的改成 ${APPDIR} 写法，别的原样
}

// 20261108 ZJH 找板 / 求解用的全路径
QString calibResolvePlateDescr(const QString& strRef) {
    const QString s = strRef.trimmed();   // 20261108 ZJH 去首尾空白
    if (s.isEmpty()) return QString();    // 20261108 ZJH 空：交回空（调用方报「没选板描述文件」）
    const QString strDir = calibBuiltinPlateDir();   // 20261108 ZJH 内置目录
    const QString strName = calibBuiltinPlateNameOf(s);   // 20261108 ZJH 写法指的内置名（不是为空）
    // 20261108 ZJH 只有文件名、recipes/ 里刚好有同名文件：那是现场自己放的，用它（相对 recipes/ 的老规矩优先）
    const bool bBare = !slashed(s).contains(QLatin1Char('/'));   // 20261108 ZJH 只有文件名
    if (bBare && QFileInfo::exists(abi::resolveRecipePath(s))) return abi::resolveRecipePath(s);
    if (!strName.isEmpty() && !strDir.isEmpty()) {               // 20261108 ZJH 指内置的：内置文件在就用它（HALCON 目录在不在都一样）
        const QString strBuiltin = strDir + QLatin1Char('/') + strName;   // 20261108 ZJH 内置全路径
        if (QFileInfo::exists(strBuiltin)) return strBuiltin;             // 20261108 ZJH 交回内置
    }
    const QString strPath = abi::resolveRecipePath(s);           // 20261108 ZJH 原规矩：展开 ${环境变量}、相对 recipes/
    if (!QFileInfo::exists(strPath) && !strDir.isEmpty()) {      // 20261108 ZJH 原路径不在：文件名是内置之一（别的机器上 HALCON 目录的绝对路径）也用内置的
        const QString strByName = calibBuiltinPlateNameOf(QFileInfo(strPath).fileName());   // 20261108 ZJH 文件名是不是内置的
        if (!strByName.isEmpty() && QFileInfo::exists(strDir + QLatin1Char('/') + strByName)) return strDir + QLatin1Char('/') + strByName;   // 20261108 ZJH 交回内置
    }
    return strPath;   // 20261108 ZJH 交回原路径（不在时调用方报「不存在：<展开后的路径>」）
}

// 20261108 ZJH 板描述文件的一句人话
QString calibPlateDescrSummary(const QString& strPath) {
    QFile f(strPath);                                             // 20261108 ZJH 板描述文件
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();   // 20261108 ZJH 打不开：读不出
    int nRows = 0, nCols = 0;                                     // 20261108 ZJH 标志点行数、列数（r / c 两行）
    double dPitchM = 0.0, dWidthM = 0.0, dHeightM = 0.0;          // 20261108 ZJH 圆心距、板宽、板高（米，文件头注释里）
    QString strPolarity;                                          // 20261108 ZJH .cpd 的标志点极性（p light / p dark）
    static const QRegularExpression& s_reNum = *new QRegularExpression(QStringLiteral("^([rcp])\\s+(\\S+)\\s*$"));   // 20261108 ZJH r 7 / c 7 / p light
    static const QRegularExpression& s_reDist = *new QRegularExpression(QStringLiteral("Distance between mark centers \\[meter\\]:\\s*([-+0-9.eE]+)"));   // 20261108 ZJH 圆心距
    static const QRegularExpression& s_reSize = *new QRegularExpression(QStringLiteral("Width, height of calibration plate \\[meter\\]:\\s*([-+0-9.eE]+)\\s*,\\s*([-+0-9.eE]+)"));   // 20261108 ZJH 板尺寸
    // 20261108 ZJH 只看头 60 行：头注释与 r / c / p 都在标志点表前面（.cpd 的标志点表有几千行，不必读完）
    for (int nLine = 0; nLine < 60 && !f.atEnd(); ++nLine) {
        const QString strLine = QString::fromUtf8(f.readLine()).trimmed();   // 20261108 ZJH 一行
        QRegularExpressionMatch m = s_reNum.match(strLine);                  // 20261108 ZJH r / c / p
        if (m.hasMatch()) {
            if (m.captured(1) == QLatin1String("r")) nRows = m.captured(2).toInt();          // 20261108 ZJH 行数
            else if (m.captured(1) == QLatin1String("c")) nCols = m.captured(2).toInt();     // 20261108 ZJH 列数
            else strPolarity = m.captured(2).toLower();                                       // 20261108 ZJH 极性
            continue;                                                                         // 20261108 ZJH 下一行
        }
        m = s_reDist.match(strLine);                                         // 20261108 ZJH 圆心距
        if (m.hasMatch()) { dPitchM = m.captured(1).toDouble(); continue; }  // 20261108 ZJH 记下
        m = s_reSize.match(strLine);                                         // 20261108 ZJH 板尺寸
        if (m.hasMatch()) { dWidthM = m.captured(1).toDouble(); dHeightM = m.captured(2).toDouble(); }   // 20261108 ZJH 记下
    }
    if (nRows <= 0 || nCols <= 0) return QString();   // 20261108 ZJH 行列都读不出：不像板描述文件
    const bool bCpd = strPath.endsWith(QStringLiteral(".cpd"), Qt::CaseInsensitive);   // 20261108 ZJH 六边形排布的板（.cpd）
    // 20261108 ZJH 排布与点数：「7×7 圆点」/「六边形排布 31×27 圆点」（列 × 行，同 AlignSim「列数 × 行数」口径）
    QString strOut = bCpd ? QCoreApplication::translate("CalibPlateFiles", "六边形排布 %1×%2 圆点").arg(nCols).arg(nRows)
                          : QCoreApplication::translate("CalibPlateFiles", "%1×%2 圆点").arg(nCols).arg(nRows);
    // 20261108 ZJH 圆心距（读得出才写）
    if (dPitchM > 0.0) strOut += QCoreApplication::translate("CalibPlateFiles", "、圆心距 %1 mm").arg(mmText(dPitchM * 1000.0));
    // 20261108 ZJH 板尺寸（读得出才写）
    if (dWidthM > 0.0 && dHeightM > 0.0) strOut += QCoreApplication::translate("CalibPlateFiles", "、板 %1×%2 mm").arg(mmText(dWidthM * 1000.0), mmText(dHeightM * 1000.0));
    // 20261108 ZJH 黑白：.descr 是 caltab（白底黑点、黑外框）；.cpd 按 p 行
    if (!bCpd) strOut += QCoreApplication::translate("CalibPlateFiles", "、黑点白底");
    else if (strPolarity == QLatin1String("dark")) strOut += QCoreApplication::translate("CalibPlateFiles", "、黑点白底（dark_on_light）");
    else if (strPolarity == QLatin1String("light")) strOut += QCoreApplication::translate("CalibPlateFiles", "、白点黑底（light_on_dark）");
    return strOut;   // 20261108 ZJH 交回
}

}   // namespace quartz::vision
