#pragma once
#include "IToolRegistry.h"
#include <QMap>
#include <QMutex>
#include <QStringList>

namespace quartz::vision {

// 20260903 ZJH IToolRegistry 的唯一实现，只存在于主程序（注册反转，spec §5.7）。加锁：插件加载在主线程，
// 但 create 会在工位线程被调，两边都可能同时来
class ToolRegistry : public abi::IToolRegistry {
public:
    bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) override;
    // 20260903 ZJH 回滚用（终审 I1）：注册函数登记到一半抛异常时，宿主要把这一轮已进表的类型逐个撤掉，
    // 否则注册表里留着半个插件的工厂，而面板写的是「已跳过」，两边对不上账。不存在返回 false
    bool unregisterTool(const QString& strTypeName);
    std::unique_ptr<abi::ITool> create(const QString& strTypeName) const;   // 20260903 ZJH 未知类型返回空，不抛
    QStringList typeNames() const;
    int count() const;
    void clear();
private:
    mutable QMutex           m_mutex;
    QMap<QString, Factory>   m_mapFactories;
};

}
