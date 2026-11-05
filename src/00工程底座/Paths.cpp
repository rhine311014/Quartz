#include "Paths.h"
#include <QCoreApplication>
#include <QDir>

namespace quartz::foundation {
QString Paths::s_strRoot;  // 20261031 ZJH 根目录的覆盖值，空串表示用 exe 所在目录

void Paths::setRoot(const QString& strRoot) { s_strRoot = strRoot; }  // 20261031 ZJH 改根目录（启动参数指定根目录、测试隔离到临时目录都走这里），传空串恢复默认

// 20261031 ZJH 取运行期根目录：设过就用设的值，否则用 exe 所在目录
QString Paths::root() {
    // 20260902 ZJH 没覆盖就取 exe 目录；用 QDir::cleanPath 统一成正斜杠、去掉尾部斜杠
    return s_strRoot.isEmpty() ? QDir::cleanPath(QCoreApplication::applicationDirPath())
                               : QDir::cleanPath(s_strRoot);
}
QString Paths::config()         { return root() + "/config"; }  // 20261031 ZJH 配置目录
QString Paths::logs()           { return root() + "/logs"; }    // 20261031 ZJH 日志目录
QString Paths::recipes()        { return root() + "/recipes"; }      // 20261031 ZJH 方案文件与它引用的模板、标定等资产的根目录
QString Paths::pluginsTools()   { return root() + "/plugins/tools"; }    // 20261031 ZJH 检测工具插件目录
QString Paths::pluginsCameras() { return root() + "/plugins/cameras"; }  // 20261031 ZJH 相机插件目录
QString Paths::pluginsIo()      { return root() + "/plugins/io"; }   // 20260929 ZJH M9 C6b
QString Paths::pluginsMotion()  { return root() + "/plugins/motion"; }   // 20261014 ZJH Q11b-T1
QString Paths::pluginsComm()    { return root() + "/plugins/comm"; }     // 20261020 ZJH Q15a：通讯插件

// 20261031 ZJH 确保目录存在（多级父目录一并建），失败时把原因写进 pErr
bool Paths::ensureDir(const QString& strDir, QString* pErr) {
    // 20260902 ZJH mkpath 已存在返回 true，失败时把路径写进错误文本，调用方直接能看
    if (QDir().mkpath(strDir)) return true;
    if (pErr) *pErr = QStringLiteral("cannot create directory: %1").arg(strDir);  // 20261031 ZJH pErr 可以为空：调用方不要错误文本就不写
    return false;  // 20261031 ZJH 建目录失败
}
}
