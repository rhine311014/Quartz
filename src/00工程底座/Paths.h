#pragma once
#include "FoundationExport.h"   // 20260902 ZJH Paths 的实现随 quartz_abi.dll 迁走，公开方法需要导出宏跨边界可见
#include <QString>

namespace quartz::foundation {
// 20260902 ZJH 所有运行期目录从一个根派生，根默认是 exe 所在目录；测试改根隔离
// 20260902 ZJH setRoot() 只能在主线程、任何工作线程启动之前调用；之后 root() 及派生函数可跨线程读
// （只读 QString 副本安全，并发写读同一实例不安全）
// 20260902 ZJH root() 依赖 QCoreApplication 已构造，否则 applicationDirPath() 返回空串并打警告
// 20260902 ZJH 根目录是进程唯一状态：Paths.cpp 编进 quartz_abi.dll，方法经导出宏共享，否则 DLL 与 exe 各一份 s_strRoot，exe 里 setRoot 改不到 DLL 里 Logger/CrashGuard 读的那份
class Paths {
public:
    QUARTZ_FOUNDATION_API static void    setRoot(const QString& strRoot);   // 传空串恢复默认
    QUARTZ_FOUNDATION_API static QString root();            // 20261031 ZJH 运行期根目录，没设过时是 exe 所在目录
    QUARTZ_FOUNDATION_API static QString config();          // <root>/config
    QUARTZ_FOUNDATION_API static QString logs();            // <root>/logs
    QUARTZ_FOUNDATION_API static QString recipes();         // <root>/recipes
    QUARTZ_FOUNDATION_API static QString pluginsTools();    // <root>/plugins/tools
    QUARTZ_FOUNDATION_API static QString pluginsCameras();  // <root>/plugins/cameras
    QUARTZ_FOUNDATION_API static QString pluginsIo();       // <root>/plugins/io（20260929 ZJH M9 C6b：IO 卡与光源控制器插件）
    QUARTZ_FOUNDATION_API static QString pluginsMotion();   // <root>/plugins/motion（20261014 ZJH Q11b-T1：运动控制器插件）
    QUARTZ_FOUNDATION_API static QString pluginsComm();     // <root>/plugins/comm（20261020 ZJH Q15a：通讯插件）
    QUARTZ_FOUNDATION_API static bool    ensureDir(const QString& strDir, QString* pErr);  // 20261031 ZJH 建目录（含父目录），失败返回假并写 pErr
private:
    static QString s_strRoot;   // 空串表示未覆盖，用 applicationDirPath()
};
}
