#include "Paths.h"
#include <QCoreApplication>
#include <QDir>

namespace quartz::foundation {
QString Paths::s_strRoot;

void Paths::setRoot(const QString& strRoot) { s_strRoot = strRoot; }

QString Paths::root() {
    // 20260902 ZJH 没覆盖就取 exe 目录；用 QDir::cleanPath 统一成正斜杠、去掉尾部斜杠
    return s_strRoot.isEmpty() ? QDir::cleanPath(QCoreApplication::applicationDirPath())
                               : QDir::cleanPath(s_strRoot);
}
QString Paths::config()         { return root() + "/config"; }
QString Paths::logs()           { return root() + "/logs"; }
QString Paths::recipes()        { return root() + "/recipes"; }
QString Paths::pluginsTools()   { return root() + "/plugins/tools"; }
QString Paths::pluginsCameras() { return root() + "/plugins/cameras"; }
QString Paths::pluginsIo()      { return root() + "/plugins/io"; }   // 20260929 ZJH M9 C6b
QString Paths::pluginsMotion()  { return root() + "/plugins/motion"; }   // 20261014 ZJH Q11b-T1
QString Paths::pluginsComm()    { return root() + "/plugins/comm"; }     // 20261020 ZJH Q15a：通讯插件

bool Paths::ensureDir(const QString& strDir, QString* pErr) {
    // 20260902 ZJH mkpath 已存在返回 true，失败时把路径写进错误文本，调用方直接能看
    if (QDir().mkpath(strDir)) return true;
    if (pErr) *pErr = QStringLiteral("cannot create directory: %1").arg(strDir);
    return false;
}
}
