#include "IoDevice.h"
#include "Clock.h"    // foundation::nowUs：输入沿的时刻按回调到达那一刻打主机单调时钟（同相机帧，裁定 M9-a）
#include "Logger.h"

#include <QByteArray>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {
constexpr int kErrBytes = 512;   // 插件错误文本缓冲
}

// 20261031 ZJH 构造：记下函数表与设备名，并建插件句柄
IoDevice::IoDevice(const QuartzIoVTable* pVt, const QString& strName) : m_pVt(pVt), m_strName(strName) {
    if (m_pVt && m_pVt->create) m_h = m_pVt->create();   // 句柄随对象生：open / close 可以反复，句柄只建一次
}

// 20261031 ZJH 析构：先关设备，再毁插件句柄
IoDevice::~IoDevice() {
    close();  // 20261031 ZJH 先关设备
    if (m_pVt && m_pVt->destroy && m_h) m_pVt->destroy(m_h);  // 20261031 ZJH 有句柄才毁
    m_h = nullptr;  // 20261031 ZJH 句柄作废
}

// 20261031 ZJH 插件自报的品牌名
QString IoDevice::brand() const {
    return (m_pVt && m_pVt->brand) ? QString::fromUtf8(m_pVt->brand()) : QString();  // 20261031 ZJH 函数表不全时为空串
}

// 20261031 ZJH 插件列出的设备名
QStringList IoDevice::enumerate() const {
    QStringList lst;   // 插件列出的设备名（'\n' 分隔）
    if (!m_pVt || !m_pVt->enumerate) return lst;  // 20261031 ZJH 函数表不全：交空表
    char szBuf[4096] = {};                        // 20261031 ZJH 接插件写出的设备名文本
    m_pVt->enumerate(szBuf, static_cast<int>(sizeof(szBuf)));  // 20261031 ZJH 插件按换行分隔写进缓冲
    // 20261031 ZJH 按换行拆开，跳过空行
    for (const QString& s : QString::fromUtf8(szBuf).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString strOne = s.trimmed();                    // 20261031 ZJH 去掉首尾空白
        if (!strOne.isEmpty()) lst << strOne;                  // 20261031 ZJH 非空才收
    }
    return lst;  // 20261031 ZJH 交出设备名列表
}

// 20261031 ZJH 打开设备：登记回调表后交给插件，失败时说清设备与原因
bool IoDevice::open(const QString& strDevice, QString* pErr) {
    if (!m_pVt || !m_h || !m_pVt->open) {  // 20261031 ZJH 函数表或句柄不全
        // 20261031 ZJH 说清哪台设备没有可用的插件
        if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 没有可用的插件（函数表或句柄为空）").arg(m_strName);
        return false;                  // 20261031 ZJH 打开失败
    }
    if (m_bOpen.load()) return true;   // 已经开着
    m_api.pUser = this;                // 回调表放成员：插件存的是指针，open 之后要一直有效
    m_api.onInputEdge = &IoDevice::onEdgeThunk;  // 20261031 ZJH 输入沿回调
    m_api.log = &IoDevice::onLogThunk;           // 20261031 ZJH 插件日志回调
    char szErr[kErrBytes] = {};                  // 20261031 ZJH 接插件给的错误文本
    const QByteArray baDevice = strDevice.toUtf8();  // 20261031 ZJH 设备名转 UTF-8
    if (m_pVt->open(m_h, baDevice.constData(), &m_api, szErr, kErrBytes) != 0) {  // 20261031 ZJH 插件打开失败
        // 20261031 ZJH 说清设备名与插件给的原因
        if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1（%2）打不开：%3").arg(m_strName, strDevice, QString::fromUtf8(szErr));
        return false;  // 20261031 ZJH 打开失败
    }
    m_bOpen.store(true);  // 20261031 ZJH 标记已打开
    return true;          // 20261031 ZJH 打开成功
}

// 20261031 ZJH 关闭设备（可重复调）
void IoDevice::close() {
    if (!m_bOpen.exchange(false)) return;   // 先置假：关的过程中再来的沿直接丢（回调里看这个标志）
    if (m_pVt && m_pVt->close && m_h) m_pVt->close(m_h);   // 插件 close 返回后不再回调（IoAbi.h 约定）
}

// 20261031 ZJH 连着没有：打开着且插件说连着
bool IoDevice::isConnected() const {
    return m_bOpen.load() && m_pVt && m_pVt->isConnected && m_h && m_pVt->isConnected(m_h) != 0;  // 20261031 ZJH 函数表不全按没连算
}

// 20261031 ZJH 输入线个数
int IoDevice::inputCount() const {
    return (m_pVt && m_pVt->inputCount && m_h) ? m_pVt->inputCount(m_h) : 0;  // 20261031 ZJH 插件不提供按 0 算
}

// 20261031 ZJH 输出线个数
int IoDevice::outputCount() const {
    return (m_pVt && m_pVt->outputCount && m_h) ? m_pVt->outputCount(m_h) : 0;  // 20261031 ZJH 插件不提供按 0 算
}

// 20261031 ZJH 光源通道个数
int IoDevice::lightCount() const {
    return (m_pVt && m_pVt->lightCount && m_h) ? m_pVt->lightCount(m_h) : 0;  // 20261031 ZJH 插件不提供按 0 算
}

// 20260929 ZJH 以下各函数同一个形状：没打开 / 插件没这个函数就说清；插件返回非 0 就把它的原因带上设备名翻成一句话
// 20260930 ZJH P6h：动作名（读输入 / 写输出…）在调用处用 QT_TRANSLATE_NOOP 登记，拼句时按界面语言译（szErr 是插件给的原文，照带）
namespace {
// 20261031 ZJH 没打开或插件没有这个函数：写好原因并返回真
bool notReady(bool bOpen, bool bHasFn, const QString& strName, const char* szWhat, QString* pErr) {
    // 20261031 ZJH 没打开
    if (!bOpen) { if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 没打开，不能%2").arg(strName, QCoreApplication::translate("IoDevice", szWhat)); return true; }
    // 20261031 ZJH 插件不支持这个动作
    if (!bHasFn) { if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 的插件不支持%2").arg(strName, QCoreApplication::translate("IoDevice", szWhat)); return true; }
    return false;  // 20261031 ZJH 可以调
}
// 20261031 ZJH 插件返回非 0：带上设备名与动作名写好原因并返回真
bool failed(int nRc, const char* szErr, const QString& strName, const char* szWhat, QString* pErr) {
    if (nRc == 0) return false;  // 20261031 ZJH 成功
    // 20261031 ZJH 说清设备、动作与插件给的原因
    if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 %2失败：%3").arg(strName, QCoreApplication::translate("IoDevice", szWhat), QString::fromUtf8(szErr));
    return true;                 // 20261031 ZJH 失败
}
}  // namespace

// 20261031 ZJH 读一条输入线的电平
bool IoDevice::readInput(int nLine, bool* pOn, QString* pErr) const {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->readInput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输入"), pErr)) return false;
    int nValue = 0;  // 20261031 ZJH 插件读回的电平
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 问插件，失败带原因
    if (failed(m_pVt->readInput(m_h, nLine, &nValue, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输入"), pErr)) return false;
    if (pOn) *pOn = nValue != 0;  // 20261031 ZJH 非 0 即高电平
    return true;                  // 20261031 ZJH 读到了
}

// 20261031 ZJH 写一条输出线的电平
bool IoDevice::writeOutput(int nLine, bool bOn, QString* pErr) {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->writeOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "写输出"), pErr)) return false;
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 交给插件写，插件返回 0 即成功
    return !failed(m_pVt->writeOutput(m_h, nLine, bOn ? 1 : 0, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "写输出"), pErr);
}

// 20261031 ZJH 读一条输出线当前的电平
bool IoDevice::readOutput(int nLine, bool* pOn, QString* pErr) const {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->readOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输出"), pErr)) return false;
    int nValue = 0;  // 20261031 ZJH 插件读回的电平
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 问插件，失败带原因
    if (failed(m_pVt->readOutput(m_h, nLine, &nValue, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输出"), pErr)) return false;
    if (pOn) *pOn = nValue != 0;  // 20261031 ZJH 非 0 即高电平
    return true;                  // 20261031 ZJH 读到了
}

// 20261031 ZJH 打一个输出脉冲：置位 nWidthMs 毫秒后复位，不阻塞
bool IoDevice::pulseOutput(int nLine, int nWidthMs, QString* pErr) {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->pulseOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "打脉冲"), pErr)) return false;
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 交给插件打脉冲，插件返回 0 即成功
    return !failed(m_pVt->pulseOutput(m_h, nLine, nWidthMs, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "打脉冲"), pErr);
}

// 20261031 ZJH 设一个光源通道的亮度（千分比）
bool IoDevice::setLight(int nChannel, int nLevel, QString* pErr) {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->setLight, m_strName, QT_TRANSLATE_NOOP("IoDevice", "设光源亮度"), pErr)) return false;
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 交给插件设亮度，插件返回 0 即成功
    return !failed(m_pVt->setLight(m_h, nChannel, nLevel, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "设光源亮度"), pErr);
}

// 20261031 ZJH 读一个光源通道的当前亮度（千分比）
bool IoDevice::getLight(int nChannel, int* pLevel, QString* pErr) const {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->getLight, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读光源亮度"), pErr)) return false;
    int nLevel = 0;  // 20261031 ZJH 插件读回的亮度
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 问插件，失败带原因
    if (failed(m_pVt->getLight(m_h, nChannel, &nLevel, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读光源亮度"), pErr)) return false;
    if (pLevel) *pLevel = nLevel;  // 20261031 ZJH 交出亮度
    return true;                   // 20261031 ZJH 读到了
}

// 20261031 ZJH 频闪一次：按当前亮度亮 nWidthUs 微秒
bool IoDevice::strobe(int nChannel, int nWidthUs, QString* pErr) {
    // 20261031 ZJH 没打开或插件不支持：失败
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->strobe, m_strName, QT_TRANSLATE_NOOP("IoDevice", "频闪"), pErr)) return false;
    char szErr[kErrBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    // 20261031 ZJH 交给插件频闪，插件返回 0 即成功
    return !failed(m_pVt->strobe(m_h, nChannel, nWidthUs, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "频闪"), pErr);
}

// 20261031 ZJH 换输入沿处理器（任意时候可换，空 = 不要沿）
void IoDevice::setEdgeHandler(EdgeHandler fn) {
    QMutexLocker lock(&m_handlerMutex);  // 20261031 ZJH 与回调里拷处理器互斥
    m_fnEdge = std::move(fn);            // 20261031 ZJH 换上新处理器
}

// 20261031 ZJH 插件线程上的输入沿回调：打时刻、计数，再交给处理器
void IoDevice::onEdgeThunk(void* pUser, int nLine, int bRising) {
    auto* pSelf = static_cast<IoDevice*>(pUser);    // 20261031 ZJH pUser 是 open 时登记的本对象
    if (!pSelf || !pSelf->m_bOpen.load()) return;   // 关的过程中来的沿不要
    const qint64 nTsUs = foundation::nowUs();       // 回调到达那一刻
    pSelf->m_nEdges.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 沿总数加一
    EdgeHandler fn;  // 20261031 ZJH 锁内拷出的处理器
    {
        QMutexLocker lock(&pSelf->m_handlerMutex);  // 锁内拷一份、锁外调：处理器里再换处理器也不会自死锁
        fn = pSelf->m_fnEdge;                       // 20261031 ZJH 拷一份当前处理器
    }
    if (fn) fn(nLine, bRising != 0, nTsUs);         // 20261031 ZJH 锁外调：线号、是否上升沿、时刻
}

// 20261031 ZJH 插件日志回调：带上设备名，按级别转进 Logger
void IoDevice::onLogThunk(void* pUser, int nLevel, const char* szText) {
    const auto* pSelf = static_cast<const IoDevice*>(pUser);  // 20261031 ZJH pUser 是 open 时登记的本对象
    // 20261031 ZJH 拼成方括号里的设备名加正文
    const QString strText = QStringLiteral("[%1] %2").arg(pSelf ? pSelf->m_strName : QString(), QString::fromUtf8(szText ? szText : ""));
    if (nLevel >= 3) QZ_LOGE("IoDevice", strText);            // 20261031 ZJH 3 及以上按错误
    else if (nLevel == 2) QZ_LOGW("IoDevice", strText);       // 20261031 ZJH 2 = 警告
    else if (nLevel == 1) QZ_LOGI("IoDevice", strText);       // 20261031 ZJH 1 = 信息
    else QZ_LOGD("IoDevice", strText);                        // 20261031 ZJH 其余按调试
}

}
