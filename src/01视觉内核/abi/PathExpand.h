#pragma once
#include "Paths.h"
#include <QCoreApplication>   // 20261108 ZJH T3：${APPDIR} 取程序所在目录
#include <QDir>
#include <QRegularExpression>
#include <QString>

namespace quartz::abi {

// 20260903 ZJH 路径里的 ${NAME} 换成环境变量（S1 设计 §4.1）：缺省方案用 ${HALCONEXAMPLES}/images/brake_disk 指向 HALCON
// 自带的图，不把别人机器上的绝对路径写进仓库。未设置的变量**保留原样**而不是换成空串——换成空串会得到一个看似合法、
// 实际指向别处的路径，错误被藏起来；保留 ${…} 让后面的「目录不存在」报错里直接看见是哪个变量没设
inline QString expandEnv(const QString& strIn) {
    // 20261015 ZJH Q12c 评审 A-M1：只建不毁（new 出来、不析构）——界面层后台读写线程退出时可能被放手（网络盘卡住），
    // 它回来接着展开路径时程序可能已在跑静态析构；用一个已析构的正则就是访问违例。进程退出时由系统收回
    static const QRegularExpression& s_re = *new QRegularExpression(QStringLiteral("\\$\\{([A-Za-z_][A-Za-z0-9_]*)\\}"));
    QString strOut = strIn;  // 20261031 ZJH 在副本上逐个替换
    qsizetype nOffset = 0;   // 20260929 ZJH 下一次匹配的起点；与 QString 下标同型，不做收窄
    QRegularExpressionMatch m = s_re.match(strOut, nOffset);  // 20261031 ZJH 从头找第一个变量占位
    // 20261031 ZJH 逐个占位处理，直到再找不到
    while (m.hasMatch()) {
        const QByteArray baName = m.captured(1).toUtf8();     // 20261031 ZJH 变量名，转成 UTF-8 字节串查环境
        // 20261108 ZJH T3：${APPDIR} = 程序（exe）所在目录——随软件发的文件（内置板描述文件 ${APPDIR}/calib/…）不依赖装机目录。
        // 不查同名环境变量（它可能是别的软件设的任何东西）；没有 QCoreApplication 时拿不到程序目录，按「没设」原样保留
        if (baName == QByteArrayLiteral("APPDIR")) {
            const QString strApp = QCoreApplication::instance() ? QCoreApplication::applicationDirPath() : QString();   // 20261108 ZJH 程序目录
            if (!strApp.isEmpty()) {                                              // 20261108 ZJH 拿得到：替换
                strOut.replace(m.capturedStart(0), m.capturedLength(0), strApp);  // 20261108 ZJH 整个占位换成程序目录
                nOffset = m.capturedStart(0) + strApp.size();                     // 20261108 ZJH 接着往后找（不再展开值里的东西）
            } else {
                nOffset = m.capturedEnd(0);                                       // 20261108 ZJH 拿不到：原样保留、跳过
            }
        } else if (qEnvironmentVariableIsSet(baName.constData())) {  // 20261031 ZJH 环境里设了这个变量才替换
            const QString strVal = qEnvironmentVariable(baName.constData());  // 20261031 ZJH 变量的值
            strOut.replace(m.capturedStart(0), m.capturedLength(0), strVal);  // 20261031 ZJH 把整个占位换成变量值
            nOffset = m.capturedStart(0) + strVal.size();                     // 20261031 ZJH 下次从替换后的文字后面接着找，防止值里的占位被再展开
        } else {  // 20261031 ZJH 变量没设：占位原样保留
            nOffset = m.capturedEnd(0);  // 20261031 ZJH 跳过这个占位接着找
        }
        m = s_re.match(strOut, nOffset);  // 20261031 ZJH 找下一个占位
    }
    return strOut;                        // 20261031 ZJH 返回展开后的路径
}

// 20260903 ZJH 方案里的相对路径一律相对 recipes 目录（spec §5.6「模板/标定/模型只存相对路径」）：算子拿到 modelFile
// 这类参数先过这里；绝对路径与空串原样返回
inline QString resolveRecipePath(const QString& strIn) {
    const QString strExpanded = expandEnv(strIn);  // 20261031 ZJH 先展开环境变量
    if (strExpanded.isEmpty() || !QDir::isRelativePath(strExpanded)) return strExpanded;  // 20261031 ZJH 空串或绝对路径原样返回
    return quartz::foundation::Paths::recipes() + QLatin1Char('/') + strExpanded;         // 20261031 ZJH 相对路径一律接在 recipes 目录下
}

}
