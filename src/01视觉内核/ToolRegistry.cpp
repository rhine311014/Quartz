#include "ToolRegistry.h"
#include "Logger.h"

namespace quartz::vision {

bool ToolRegistry::registerTool(const QString& strTypeName, Factory factory, QString* pErr) {
    if (strTypeName.isEmpty() || !factory) {
        if (pErr) *pErr = QStringLiteral("类型名或工厂为空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    QMutexLocker locker(&m_mutex);
    // 20260903 ZJH 重名一律拒绝：两个 DLL 抢同一个类型名时，方案文件里的 type 就指不清是谁
    if (m_mapFactories.contains(strTypeName)) {
        if (pErr) *pErr = QStringLiteral("重名：类型 %1 已登记").arg(strTypeName);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    m_mapFactories.insert(strTypeName, std::move(factory));
    return true;
}

bool ToolRegistry::unregisterTool(const QString& strTypeName) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 与 registerTool 同一把锁：回滚发生在加载线程，create 可能同时在工位线程查表
    m_mapSpecCache.remove(strTypeName);   // 20260903 ZJH 回滚也要清缓存，否则撤销后的类型还能查到一份过期的 ParamSpec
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

QVector<abi::ParamSpec> ToolRegistry::paramSpecs(const QString& strTypeName) const {
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_mapSpecCache.constFind(strTypeName);
        if (it != m_mapSpecCache.constEnd()) return it.value();
    }
    std::unique_ptr<abi::ITool> pTool = create(strTypeName);   // 20260903 ZJH 锁外构造
    if (!pTool) return {};
    const QVector<abi::ParamSpec> vecSpecs = pTool->paramSpecs();
    QMutexLocker locker(&m_mutex);
    m_mapSpecCache.insert(strTypeName, vecSpecs);
    return vecSpecs;
}

QVector<abi::FieldDesc> ToolRegistry::outputFields(const QString& strTypeName) const {
    // 20260918 ZJH P1「连线即数据」：与上面的 paramSpecs 逐句同款——先在锁内查缓存，未命中**在锁外**造实例
    // （造算子可能很慢，占着锁会把工位线程的 create 一起堵住），拿到表再回锁写缓存。
    // 不把两者抽成公共模板：缓存的是不同类型的表，抽出来反而更难读，而这一段一共十行
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_mapFieldCache.constFind(strTypeName);
        if (it != m_mapFieldCache.constEnd()) return it.value();
    }
    std::unique_ptr<abi::ITool> pTool = create(strTypeName);   // 锁外构造
    if (!pTool) return {};                                     // 未知类型：空表，不抛（同 paramSpecs）
    const QVector<abi::FieldDesc> vecFields = pTool->outputFields();
    QMutexLocker locker(&m_mutex);
    m_mapFieldCache.insert(strTypeName, vecFields);
    return vecFields;
}

bool ToolRegistry::has(const QString& strTypeName) const {
    QMutexLocker locker(&m_mutex);
    return m_mapFactories.contains(strTypeName);
}

}
