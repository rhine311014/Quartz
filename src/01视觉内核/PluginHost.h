#pragma once
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include <QSet>
#include <QString>
#include <QVector>

namespace quartz::vision {

// 20260903 ZJH 面板要显示的每个 DLL 的结论：加载与否、原因（是哪个指纹字段不等）
struct PluginRecord {
    QString strFile;
    QString strName;
    QString strVersion;
    bool    bLoaded = false;
    QString strReason;
    int     nToolsRegistered = 0;
};

// 20260903 ZJH 插件宿主（spec §5.7 加载流程）：按文件名排序扫描、SEH 下 LoadLibrary、逐字段比指纹、调注册函数、
// 已加载的 DLL 进程内常驻绝不 FreeLibrary（HALCON 与 Qt 对象仍活在里面时卸载等于崩溃）
// 20260903 ZJH 线程契约（S0-b2 终审建议 5）：loadAll 只在主线程、启动时调一次，自身不加锁；v1 不做运行中热卸载
// （Windows 锁住已加载的 DLL，且 HALCON/Qt 对象仍活在里面时卸载等于崩溃）。改插件 → 重启主程序
class PluginHost {
public:
    static const abi::ToolPluginAbi& hostFingerprint();          // 20260903 ZJH 主程序自己的指纹，在本编译单元展开
    static QString checkFingerprint(const abi::ToolPluginAbi& theirs);   // 空串 = 合格
    int loadAll(const QString& strDir, ToolRegistry& registry);  // 20260903 ZJH 返回本次成功加载的个数；目录不存在返回 0
    QVector<PluginRecord> records() const { return m_vecRecords; }
private:
    QVector<PluginRecord> m_vecRecords;
    QSet<QString>         m_setSeen;   // 20260903 ZJH 同一文件绝不加载两次：LoadLibrary 会增引用计数，注册函数会再跑一遍
};

}
