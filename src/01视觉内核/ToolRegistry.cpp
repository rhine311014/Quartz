#include "ToolRegistry.h"
#include "Logger.h"

namespace quartz::vision {

bool ToolRegistry::registerTool(const QString& strTypeName, Factory factory, QString* pErr) {
    if (strTypeName.isEmpty() || !factory) {
        if (pErr) *pErr = QStringLiteral("类型名或工厂为空");
        return false;
    }
    QMutexLocker locker(&m_mutex);
    // 20260903 ZJH 重名一律拒绝：两个 DLL 抢同一个类型名时，方案文件里的 type 就指不清是谁
    if (m_mapFactories.contains(strTypeName)) {
        if (pErr) *pErr = QStringLiteral("重名：类型 %1 已登记").arg(strTypeName);
        return false;
    }
    m_mapFactories.insert(strTypeName, std::move(factory));
    return true;
}

bool ToolRegistry::unregisterTool(const QString& strTypeName) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 与 registerTool 同一把锁：回滚发生在加载线程，create 可能同时在工位线程查表
    // 20260903 ZJH remove 返回删掉的个数：没这个类型返回 0，调用方据此知道「本来就不在表里」而不是删成功了
    return m_mapFactories.remove(strTypeName) > 0;
}

std::unique_ptr<abi::ITool> ToolRegistry::create(const QString& strTypeName) const {
    Factory factory;
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_mapFactories.constFind(strTypeName);
        if (it == m_mapFactories.constEnd()) return nullptr;
        factory = it.value();
    }
    return factory();   // 20260903 ZJH 锁外构造：算子构造可能很慢（建模型、开设备），不能锁着注册表
}

QStringList ToolRegistry::typeNames() const { QMutexLocker locker(&m_mutex); return m_mapFactories.keys(); }
int ToolRegistry::count() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_mapFactories.size()); }
void ToolRegistry::clear() { QMutexLocker locker(&m_mutex); m_mapFactories.clear(); }

}
