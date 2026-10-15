#pragma once
#include "Paths.h"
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
    QString strOut = strIn;
    qsizetype nOffset = 0;   // 20260929 ZJH 下一次匹配的起点；与 QString 下标同型，不做收窄
    QRegularExpressionMatch m = s_re.match(strOut, nOffset);
    while (m.hasMatch()) {
        const QByteArray baName = m.captured(1).toUtf8();
        if (qEnvironmentVariableIsSet(baName.constData())) {
            const QString strVal = qEnvironmentVariable(baName.constData());
            strOut.replace(m.capturedStart(0), m.capturedLength(0), strVal);
            nOffset = m.capturedStart(0) + strVal.size();
        } else {
            nOffset = m.capturedEnd(0);
        }
        m = s_re.match(strOut, nOffset);
    }
    return strOut;
}

// 20260903 ZJH 方案里的相对路径一律相对 recipes 目录（spec §5.6「模板/标定/模型只存相对路径」）：算子拿到 modelFile
// 这类参数先过这里；绝对路径与空串原样返回
inline QString resolveRecipePath(const QString& strIn) {
    const QString strExpanded = expandEnv(strIn);
    if (strExpanded.isEmpty() || !QDir::isRelativePath(strExpanded)) return strExpanded;
    return quartz::foundation::Paths::recipes() + QLatin1Char('/') + strExpanded;
}

}
