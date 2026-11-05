#pragma once
#include "FieldDesc.h"   // 20260918 ZJH P1：outputFields 的返回类型
#include "IToolRegistry.h"
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260903 ZJH IToolRegistry 的唯一实现，只存在于主程序（注册反转，spec §5.7）。加锁：插件加载在主线程，
// 但 create 会在工位线程被调，两边都可能同时来
class ToolRegistry : public abi::IToolRegistry {
public:
    bool registerTool(const QString& strTypeName, Factory factory, QString* pErr) override;  // 20261031 ZJH 登记一个类型名与它的工厂，重名或空拒绝
    // 20260903 ZJH 回滚用（终审 I1）：注册函数登记到一半抛异常时，宿主要把这一轮已进表的类型逐个撤掉，
    // 否则注册表里留着半个插件的工厂，而面板写的是「已跳过」，两边对不上账。不存在返回 false
    bool unregisterTool(const QString& strTypeName);
    std::unique_ptr<abi::ITool> create(const QString& strTypeName) const;   // 20260903 ZJH 未知类型返回空，不抛
    QStringList typeNames() const;  // 20261031 ZJH 已登记的全部类型名
    int count() const;              // 20261031 ZJH 已登记的类型数
    void clear();                   // 20261031 ZJH 清空全部登记（缓存不动）
    // 20260903 ZJH 静态参数声明按类型缓存：Solution::setParam 校验时不必为了问 ParamSpec 造一个算子；
    // 首次查询构造一次实例取 paramSpecs() 后释放。未知类型返回空表
    QVector<abi::ParamSpec> paramSpecs(const QString& strTypeName) const;
    // 20260918 ZJH P1「连线即数据」：算子的**输出字段**按类型缓存，口径与 paramSpecs 完全一致
    // （首次查询造一次实例取 outputFields() 后释放，未知类型返回空表）。加这个访问器的理由：
    // 画布连线时要问"上游出不出图"，而每画一根线造一次算子实例不便宜（形状匹配的构造函数不轻），
    // 且同一个类型会被反复问到（一条链上每个下游节点都要溯源一次）
    QVector<abi::FieldDesc> outputFields(const QString& strTypeName) const;
    bool has(const QString& strTypeName) const;  // 20261031 ZJH 这个类型登记过没有
private:
    mutable QMutex                                  m_mutex;          // 20261031 ZJH 保护登记表与两份缓存的锁，const 方法也要加锁
    QMap<QString, Factory>                          m_mapFactories;   // 20261031 ZJH 类型名 → 工厂
    mutable QHash<QString, QVector<abi::ParamSpec>> m_mapSpecCache;   // 20260903 ZJH 同一把 m_mutex 保护
    mutable QHash<QString, QVector<abi::FieldDesc>> m_mapFieldCache;  // 20260918 ZJH P1：outputFields 的缓存，同一把锁
};

}
