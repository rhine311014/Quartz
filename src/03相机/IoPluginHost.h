#pragma once
// 20260929 ZJH M9 C6a：IO 卡与光源控制器插件宿主——与 CameraPluginHost 同一套约束（加载手法共用 PluginDllLoader）：
// ① 只在主线程启动时调一次，自身不加锁；② 加载成功的 DLL 绝不 FreeLibrary（厂商驱动可能起后台线程，卸载后异步崩溃，海康相机踩过）；
// ③ 同一文件绝不加载两次；只比主版本号（次版本插件可 ≤ 宿主）与函数表大小（≥ 1.0 大小就认）；合格插件按品牌登记
#include "IoAbi.h"

#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260929 ZJH 每个 IO 插件 DLL 的结论：文件、自报品牌与版本、是否加载、未加载原因
struct IoPluginRecord {
    QString strFile;       // DLL 全路径
    QString strBrand;      // 插件自报品牌，加载失败时为空
    QString strVersion;    // "主.次"
    bool    bLoaded = false;  // 20261031 ZJH 是否已加载并按品牌登记
    QString strReason;     // 未加载的原因；加载成功为空
};

// 20261031 ZJH IO 与光源插件宿主：扫描目录、加载、核版本与函数表、按品牌登记
class IoPluginHost {
public:
    int  loadAll(const QString& strDir);                               // 返回本次成功加载的个数；目录不存在返回 0（只警告）
    QVector<IoPluginRecord> records() const { return m_vecRecords; }   // 20261031 ZJH 交出记录表的副本：扫到的每个 DLL 一条结论
    const QuartzIoVTable*   vtableOf(const QString& strBrand) const;   // 找不到返回 nullptr
    QStringList brands() const;  // 20261031 ZJH 已登记的品牌列表
    static bool vtableSizeOk(unsigned int nStructSize);                // ≥ 1.0 大小且不超过宿主这一版
private:
    QVector<IoPluginRecord>              m_vecRecords;                 // 20261031 ZJH 扫到的每个 DLL 一条结论（含没加载的），按扫描顺序
    QMap<QString, const QuartzIoVTable*> m_mapByBrand;                 // 20261031 ZJH 品牌名到函数表，只收加载成功的
    QSet<QString>                        m_setSeen;   // 绝对路径去重
};

}
