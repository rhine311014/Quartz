#pragma once
// 20261014 ZJH Q11b-T1 运动控制器插件宿主（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §2，裁定 Q11b-R2）——
// 与 IoPluginHost / CameraPluginHost 同一套约束（加载手法共用 PluginDllLoader）：
// ① 只在主线程启动时调一次，自身不加锁；② 加载成功的 DLL 绝不 FreeLibrary（厂商驱动可能起后台线程，卸载后异步崩溃，海康相机踩过）；
// ③ 同一文件绝不加载两次；只比主版本号（次版本插件可 ≤ 宿主）与函数表大小（≥ 1.0 大小就认）；合格插件按品牌登记
#include "MotionAbi.h"

#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20261014 ZJH 每个运动插件 DLL 的结论：文件、自报品牌与版本、是否加载、未加载原因
struct MotionPluginRecord {
    QString strFile;       // 20261014 ZJH DLL 全路径
    QString strBrand;      // 20261014 ZJH 插件自报品牌，加载失败时为空
    QString strVersion;    // 20261014 ZJH "主.次"
    bool    bLoaded = false;   // 20261014 ZJH 加载并登记了
    QString strReason;     // 20261014 ZJH 未加载的原因；加载成功为空
};

class MotionPluginHost {
public:
    int  loadAll(const QString& strDir);                                   // 20261014 ZJH 返回本次成功加载的个数；目录不存在返回 0（只警告）
    QVector<MotionPluginRecord> records() const { return m_vecRecords; }   // 20261014 ZJH 每个 DLL 的结论
    const QuartzMotionVTable*   vtableOf(const QString& strBrand) const;   // 20261014 ZJH 找不到返回 nullptr
    QStringList brands() const;                                            // 20261014 ZJH 已登记的品牌
    static bool vtableSizeOk(unsigned int nStructSize);                    // 20261014 ZJH ≥ 1.0 大小且不超过宿主这一版
private:
    QVector<MotionPluginRecord>              m_vecRecords;   // 20261014 ZJH 加载结论（成功与失败都记）
    QMap<QString, const QuartzMotionVTable*> m_mapByBrand;   // 20261014 ZJH 品牌 → 函数表
    QSet<QString>                            m_setSeen;      // 20261014 ZJH 绝对路径去重
};

}
