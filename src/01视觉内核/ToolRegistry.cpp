#include "ToolRegistry.h"
#include "Logger.h"

namespace quartz::vision {

// 20261031 ZJH 登记一个算子类型，重名或空一律拒绝
bool ToolRegistry::registerTool(const QString& strTypeName, Factory factory, QString* pErr) {
    if (strTypeName.isEmpty() || !factory) {            // 20261031 ZJH 类型名为空或工厂为空：拒绝
        if (pErr) *pErr = QStringLiteral("类型名或工厂为空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 不登记
    }
    QMutexLocker locker(&m_mutex);                      // 20261031 ZJH 加锁：插件加载与工位线程可能同时访问
    // 20260903 ZJH 重名一律拒绝：两个 DLL 抢同一个类型名时，方案文件里的 type 就指不清是谁
    if (m_mapFactories.contains(strTypeName)) {
        if (pErr) *pErr = QStringLiteral("重名：类型 %1 已登记").arg(strTypeName);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 已有同名类型，拒绝
    }
    m_mapFactories.insert(strTypeName, std::move(factory));                  // 20261031 ZJH 登记工厂
    return true;       // 20261031 ZJH 登记成功
}

// 20261031 ZJH 撤掉一个类型（插件注册到一半失败时回滚用）
bool ToolRegistry::unregisterTool(const QString& strTypeName) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 与 registerTool 同一把锁：回滚发生在加载线程，create 可能同时在工位线程查表
    m_mapSpecCache.remove(strTypeName);   // 20260903 ZJH 回滚也要清缓存，否则撤销后的类型还能查到一份过期的 ParamSpec
    // 20260903 ZJH remove 返回删掉的个数：没这个类型返回 0，调用方据此知道「本来就不在表里」而不是删成功了
    return m_mapFactories.remove(strTypeName) > 0;
}

// 20261031 ZJH 按类型名造一个新算子，未知类型返回空
std::unique_ptr<abi::ITool> ToolRegistry::create(const QString& strTypeName) const {
    Factory factory;  // 20261031 ZJH 先在锁内把工厂拷出来
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在查表期间持锁
        const auto it = m_mapFactories.constFind(strTypeName);  // 20261031 ZJH 按类型名查工厂
        if (it == m_mapFactories.constEnd()) return nullptr;    // 20261031 ZJH 未知类型：返回空，不抛
        factory = it.value();           // 20261031 ZJH 拷一份工厂，出了作用域就放锁
    }
    return factory();   // 20260903 ZJH 锁外构造：算子构造可能很慢（建模型、开设备），不能锁着注册表
}

QStringList ToolRegistry::typeNames() const { QMutexLocker locker(&m_mutex); return m_mapFactories.keys(); }  // 20261031 ZJH 加锁取全部类型名
int ToolRegistry::count() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_mapFactories.size()); }  // 20261031 ZJH 加锁取登记数
void ToolRegistry::clear() { QMutexLocker locker(&m_mutex); m_mapFactories.clear(); }  // 20261031 ZJH 加锁清空登记表

// 20261031 ZJH 查一个类型的参数声明，首次造实例取来后缓存
QVector<abi::ParamSpec> ToolRegistry::paramSpecs(const QString& strTypeName) const {
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在查缓存期间持锁
        const auto it = m_mapSpecCache.constFind(strTypeName);  // 20261031 ZJH 查缓存
        if (it != m_mapSpecCache.constEnd()) return it.value();  // 20261031 ZJH 命中直接返回
    }
    std::unique_ptr<abi::ITool> pTool = create(strTypeName);   // 20260903 ZJH 锁外构造
    if (!pTool) return {};  // 20261031 ZJH 未知类型：空表
    const QVector<abi::ParamSpec> vecSpecs = pTool->paramSpecs();  // 20261031 ZJH 取参数声明表
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 回锁写缓存
    m_mapSpecCache.insert(strTypeName, vecSpecs);                  // 20261031 ZJH 存进缓存，下次直接命中
    return vecSpecs;                // 20261031 ZJH 返回参数声明
}

// 20261031 ZJH 查一个类型的输出字段，首次造实例取来后缓存
QVector<abi::FieldDesc> ToolRegistry::outputFields(const QString& strTypeName) const {
    // 20260918 ZJH P1「连线即数据」：与上面的 paramSpecs 逐句同款——先在锁内查缓存，未命中**在锁外**造实例
    // （造算子可能很慢，占着锁会把工位线程的 create 一起堵住），拿到表再回锁写缓存。
    // 不把两者抽成公共模板：缓存的是不同类型的表，抽出来反而更难读，而这一段一共十行
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在查缓存期间持锁
        const auto it = m_mapFieldCache.constFind(strTypeName);  // 20261031 ZJH 查缓存
        if (it != m_mapFieldCache.constEnd()) return it.value();  // 20261031 ZJH 命中直接返回
    }
    std::unique_ptr<abi::ITool> pTool = create(strTypeName);   // 锁外构造
    if (!pTool) return {};                                     // 未知类型：空表，不抛（同 paramSpecs）
    const QVector<abi::FieldDesc> vecFields = pTool->outputFields();  // 20261031 ZJH 取输出字段表
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 回锁写缓存
    m_mapFieldCache.insert(strTypeName, vecFields);                   // 20261031 ZJH 存进缓存，下次直接命中
    return vecFields;               // 20261031 ZJH 返回输出字段
}

// 20261031 ZJH 这个类型登记过没有
bool ToolRegistry::has(const QString& strTypeName) const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 加锁查表
    return m_mapFactories.contains(strTypeName);  // 20261031 ZJH 有登记就是真
}

}
