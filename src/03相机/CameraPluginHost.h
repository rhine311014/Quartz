#pragma once
// 20260904 ZJH 相机插件宿主（S2 设计 §5.1、S2-a Task 2）：扫描目录里的相机插件 DLL，读同名清单展开运行时目录后
// LoadLibrary，只比主版本号与函数表大小（相机插件是 C 边界，严格程度刻意低于工具插件的逐字段指纹比对，
// 见 CameraAbi.h 顶部注释），合格插件按品牌登记进表，供装配层按方案里写的品牌名取函数表
#include "CameraAbi.h"
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260904 ZJH 面板/装配层要看到的每个相机插件 DLL 的结论：文件、自报品牌与版本、是否加载、未加载原因
struct CameraPluginRecord {
    QString strFile;       // DLL 全路径
    QString strBrand;      // 插件自报品牌，加载失败时为空
    QString strVersion;    // "主.次"
    bool    bLoaded = false;  // 20261031 ZJH 是否已加载并按品牌登记
    QString strReason;     // 未加载的原因；加载成功为空
};

// 20260904 ZJH 相机插件宿主：按文件名排序扫描目录、按同名清单展开运行时搜索目录、LoadLibrary、核版本与函数表、
// 按品牌登记。三条约束：
// ① 只在主线程启动时调一次，自身不加锁：与工具插件宿主 PluginHost 同样的线程契约，v1 不支持运行中热插拔，
//    改插件要重启主程序。
// ② 绝不 FreeLibrary：海康 MV_CC_EnumDevices 会起一个后台设备发现线程，FreeLibrary 卸载 DLL 后该线程继续
//    访问已经失效的代码页，造成与卸载那一行本身无关的异步 0xC0000005（CLAUDE.md 海康陷阱 #1）。已成功
//    LoadLibrary 的模块从那一刻起在进程内常驻到退出——哪怕随后版本号或函数表核验不通过也不卸载，原因同上。
// ③ 同一文件绝不加载两次：LoadLibraryW 对同一路径只会增加系统引用计数，不会重新执行任何注册逻辑；重复处理
//    只会让品牌表第二次尝试指向同一张函数表，白白多扫一遍磁盘
class CameraPluginHost {
public:
    int  loadAll(const QString& strDir);                                   // 20260904 ZJH 返回本次成功加载的个数；目录不存在返回 0
    QVector<CameraPluginRecord> records() const { return m_vecRecords; }   // 20261031 ZJH 交出记录表的副本：扫到的每个 DLL 一条结论
    const QuartzCameraVTable*   vtableOf(const QString& strBrand) const;   // 找不到返回 nullptr
    QStringList brands() const;                                           // 20260904 ZJH 已登记的品牌列表
    // 20260929 ZJH M9 C3（裁定 M9-b）：函数表大小认不认——≥ 1.0 大小且不超过宿主这一版
    static bool vtableSizeOk(unsigned int nStructSize);
private:
    QVector<CameraPluginRecord>              m_vecRecords;  // 20261031 ZJH 扫到的每个 DLL 一条结论（含没加载的），按扫描顺序
    QMap<QString, const QuartzCameraVTable*> m_mapByBrand;  // 20261031 ZJH 品牌名到函数表，只收加载成功的
    QSet<QString>                            m_setSeen;   // 20260904 ZJH 绝对路径去重，语义见类注释③
};

}
