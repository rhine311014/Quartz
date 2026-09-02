#pragma once
#include <QString>

namespace quartz::foundation {
// 20260902 ZJH 所有运行期目录从一个根派生，根默认是 exe 所在目录；测试改根隔离
// 20260902 ZJH setRoot() 只能在主线程、任何工作线程启动之前调用；之后 root() 及派生函数可跨线程读
// （只读 QString 副本安全，并发写读同一实例不安全）
// 20260902 ZJH root() 依赖 QCoreApplication 已构造，否则 applicationDirPath() 返回空串并打警告
class Paths {
public:
    static void    setRoot(const QString& strRoot);   // 传空串恢复默认
    static QString root();
    static QString config();          // <root>/config
    static QString logs();            // <root>/logs
    static QString recipes();         // <root>/recipes
    static QString pluginsTools();    // <root>/plugins/tools
    static QString pluginsCameras();  // <root>/plugins/cameras
    static bool    ensureDir(const QString& strDir, QString* pErr);
private:
    static QString s_strRoot;   // 空串表示未覆盖，用 applicationDirPath()
};
}
