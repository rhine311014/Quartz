#include "IoDevice.h"
#include "Clock.h"    // foundation::nowUs：输入沿的时刻按回调到达那一刻打主机单调时钟（同相机帧，裁定 M9-a）
#include "Logger.h"

#include <QByteArray>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {
constexpr int kErrBytes = 512;   // 插件错误文本缓冲
}

IoDevice::IoDevice(const QuartzIoVTable* pVt, const QString& strName) : m_pVt(pVt), m_strName(strName) {
    if (m_pVt && m_pVt->create) m_h = m_pVt->create();   // 句柄随对象生：open / close 可以反复，句柄只建一次
}

IoDevice::~IoDevice() {
    close();
    if (m_pVt && m_pVt->destroy && m_h) m_pVt->destroy(m_h);
    m_h = nullptr;
}

QString IoDevice::brand() const {
    return (m_pVt && m_pVt->brand) ? QString::fromUtf8(m_pVt->brand()) : QString();
}

QStringList IoDevice::enumerate() const {
    QStringList lst;   // 插件列出的设备名（'\n' 分隔）
    if (!m_pVt || !m_pVt->enumerate) return lst;
    char szBuf[4096] = {};
    m_pVt->enumerate(szBuf, static_cast<int>(sizeof(szBuf)));
    for (const QString& s : QString::fromUtf8(szBuf).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString strOne = s.trimmed();
        if (!strOne.isEmpty()) lst << strOne;
    }
    return lst;
}

bool IoDevice::open(const QString& strDevice, QString* pErr) {
    if (!m_pVt || !m_h || !m_pVt->open) {
        if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 没有可用的插件（函数表或句柄为空）").arg(m_strName);
        return false;
    }
    if (m_bOpen.load()) return true;   // 已经开着
    m_api.pUser = this;                // 回调表放成员：插件存的是指针，open 之后要一直有效
    m_api.onInputEdge = &IoDevice::onEdgeThunk;
    m_api.log = &IoDevice::onLogThunk;
    char szErr[kErrBytes] = {};
    const QByteArray baDevice = strDevice.toUtf8();
    if (m_pVt->open(m_h, baDevice.constData(), &m_api, szErr, kErrBytes) != 0) {
        if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1（%2）打不开：%3").arg(m_strName, strDevice, QString::fromUtf8(szErr));
        return false;
    }
    m_bOpen.store(true);
    return true;
}

void IoDevice::close() {
    if (!m_bOpen.exchange(false)) return;   // 先置假：关的过程中再来的沿直接丢（回调里看这个标志）
    if (m_pVt && m_pVt->close && m_h) m_pVt->close(m_h);   // 插件 close 返回后不再回调（IoAbi.h 约定）
}

bool IoDevice::isConnected() const {
    return m_bOpen.load() && m_pVt && m_pVt->isConnected && m_h && m_pVt->isConnected(m_h) != 0;
}

int IoDevice::inputCount() const {
    return (m_pVt && m_pVt->inputCount && m_h) ? m_pVt->inputCount(m_h) : 0;
}

int IoDevice::outputCount() const {
    return (m_pVt && m_pVt->outputCount && m_h) ? m_pVt->outputCount(m_h) : 0;
}

int IoDevice::lightCount() const {
    return (m_pVt && m_pVt->lightCount && m_h) ? m_pVt->lightCount(m_h) : 0;
}

// 20260929 ZJH 以下各函数同一个形状：没打开 / 插件没这个函数就说清；插件返回非 0 就把它的原因带上设备名翻成一句话
// 20260930 ZJH P6h：动作名（读输入 / 写输出…）在调用处用 QT_TRANSLATE_NOOP 登记，拼句时按界面语言译（szErr 是插件给的原文，照带）
namespace {
bool notReady(bool bOpen, bool bHasFn, const QString& strName, const char* szWhat, QString* pErr) {
    if (!bOpen) { if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 没打开，不能%2").arg(strName, QCoreApplication::translate("IoDevice", szWhat)); return true; }
    if (!bHasFn) { if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 的插件不支持%2").arg(strName, QCoreApplication::translate("IoDevice", szWhat)); return true; }
    return false;
}
bool failed(int nRc, const char* szErr, const QString& strName, const char* szWhat, QString* pErr) {
    if (nRc == 0) return false;
    if (pErr) *pErr = QCoreApplication::translate("IoDevice", "IO 设备 %1 %2失败：%3").arg(strName, QCoreApplication::translate("IoDevice", szWhat), QString::fromUtf8(szErr));
    return true;
}
}  // namespace

bool IoDevice::readInput(int nLine, bool* pOn, QString* pErr) const {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->readInput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输入"), pErr)) return false;
    int nValue = 0;
    char szErr[kErrBytes] = {};
    if (failed(m_pVt->readInput(m_h, nLine, &nValue, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输入"), pErr)) return false;
    if (pOn) *pOn = nValue != 0;
    return true;
}

bool IoDevice::writeOutput(int nLine, bool bOn, QString* pErr) {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->writeOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "写输出"), pErr)) return false;
    char szErr[kErrBytes] = {};
    return !failed(m_pVt->writeOutput(m_h, nLine, bOn ? 1 : 0, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "写输出"), pErr);
}

bool IoDevice::readOutput(int nLine, bool* pOn, QString* pErr) const {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->readOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输出"), pErr)) return false;
    int nValue = 0;
    char szErr[kErrBytes] = {};
    if (failed(m_pVt->readOutput(m_h, nLine, &nValue, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读输出"), pErr)) return false;
    if (pOn) *pOn = nValue != 0;
    return true;
}

bool IoDevice::pulseOutput(int nLine, int nWidthMs, QString* pErr) {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->pulseOutput, m_strName, QT_TRANSLATE_NOOP("IoDevice", "打脉冲"), pErr)) return false;
    char szErr[kErrBytes] = {};
    return !failed(m_pVt->pulseOutput(m_h, nLine, nWidthMs, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "打脉冲"), pErr);
}

bool IoDevice::setLight(int nChannel, int nLevel, QString* pErr) {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->setLight, m_strName, QT_TRANSLATE_NOOP("IoDevice", "设光源亮度"), pErr)) return false;
    char szErr[kErrBytes] = {};
    return !failed(m_pVt->setLight(m_h, nChannel, nLevel, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "设光源亮度"), pErr);
}

bool IoDevice::getLight(int nChannel, int* pLevel, QString* pErr) const {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->getLight, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读光源亮度"), pErr)) return false;
    int nLevel = 0;
    char szErr[kErrBytes] = {};
    if (failed(m_pVt->getLight(m_h, nChannel, &nLevel, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "读光源亮度"), pErr)) return false;
    if (pLevel) *pLevel = nLevel;
    return true;
}

bool IoDevice::strobe(int nChannel, int nWidthUs, QString* pErr) {
    if (notReady(m_bOpen.load(), m_pVt && m_pVt->strobe, m_strName, QT_TRANSLATE_NOOP("IoDevice", "频闪"), pErr)) return false;
    char szErr[kErrBytes] = {};
    return !failed(m_pVt->strobe(m_h, nChannel, nWidthUs, szErr, kErrBytes), szErr, m_strName, QT_TRANSLATE_NOOP("IoDevice", "频闪"), pErr);
}

void IoDevice::setEdgeHandler(EdgeHandler fn) {
    QMutexLocker lock(&m_handlerMutex);
    m_fnEdge = std::move(fn);
}

void IoDevice::onEdgeThunk(void* pUser, int nLine, int bRising) {
    auto* pSelf = static_cast<IoDevice*>(pUser);
    if (!pSelf || !pSelf->m_bOpen.load()) return;   // 关的过程中来的沿不要
    const qint64 nTsUs = foundation::nowUs();       // 回调到达那一刻
    pSelf->m_nEdges.fetch_add(1, std::memory_order_relaxed);
    EdgeHandler fn;
    {
        QMutexLocker lock(&pSelf->m_handlerMutex);  // 锁内拷一份、锁外调：处理器里再换处理器也不会自死锁
        fn = pSelf->m_fnEdge;
    }
    if (fn) fn(nLine, bRising != 0, nTsUs);
}

void IoDevice::onLogThunk(void* pUser, int nLevel, const char* szText) {
    const auto* pSelf = static_cast<const IoDevice*>(pUser);
    const QString strText = QStringLiteral("[%1] %2").arg(pSelf ? pSelf->m_strName : QString(), QString::fromUtf8(szText ? szText : ""));
    if (nLevel >= 3) QZ_LOGE("IoDevice", strText);
    else if (nLevel == 2) QZ_LOGW("IoDevice", strText);
    else if (nLevel == 1) QZ_LOGI("IoDevice", strText);
    else QZ_LOGD("IoDevice", strText);
}

}
