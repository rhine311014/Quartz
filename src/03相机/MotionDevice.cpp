// 20261014 ZJH Q11b-T1 运动控制器的 C++ 包装（照 IoDevice.cpp：没打开 / 插件不支持 / 插件报错都带设备名说成一句）
// 20261014 ZJH Q11b 评审：在途调用守卫与中毒（A-I3）、手动停止锁存（A-S2）、读位置预填 NaN（A-I6）、插件写回的串按缓冲上界取（A-M5）
#include "MotionDevice.h"
#include "Logger.h"

#include <QByteArray>
#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译（QCoreApplication::translate）
#include <QElapsedTimer>      // 20261014 ZJH 评审 A-I3 关闭时等在途调用的计时
#include <QThread>            // 20261014 ZJH 评审 A-I3 等的时候睡一小会
#include <limits>             // 20261014 ZJH 评审 A-I6 quiet_NaN

namespace quartz::vision {

namespace {
constexpr int kErrBytes = 512;    // 20261014 ZJH 插件错误文本缓冲
constexpr int kNameBytes = 128;   // 20261014 ZJH 轴名缓冲
constexpr int kListBytes = 4096;  // 20261014 ZJH 设备名列表缓冲

// 20261014 ZJH 评审 A-M5：插件写回的定长缓冲按上界取（插件写满了不补 '\0' 时不越界读，同海康定长字符数组的坑）
QString fromPluginBuf(const char* sz, int nCap) {
    const size_t nLen = qstrnlen(sz, static_cast<size_t>(nCap));   // 20261014 ZJH 扫到 '\0' 或上界即停
    return QString::fromUtf8(sz, static_cast<qsizetype>(nLen));    // 20261014 ZJH 按长度转，不靠结尾
}

// 20261014 ZJH 插件返回非 0：把它的原因带上设备名翻成一句话。动作名（下发 / 读位置…）在调用处用 QT_TRANSLATE_NOOP 登记，拼句时按界面语言译
bool failed(int nRc, const char* szErr, const QString& strName, const char* szWhat, QString* pErr) {
    if (nRc == 0) return false;   // 20261014 ZJH 插件说成了
    if (pErr) {                   // 20261031 ZJH 调用方要原因才拼
        // 20261014 ZJH 一次多参数替换（插件原话里可能带 %）
        *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 %2失败：%3")
                    .arg(strName, QCoreApplication::translate("MotionDevice", szWhat), fromPluginBuf(szErr, kErrBytes));
    }
    return true;   // 20261014 ZJH 失败
}
}  // namespace

// 20261031 ZJH 在途调用守卫的构造：先记在途，再看在不在关、中毒没有
MotionDevice::CallGuard::CallGuard(const MotionDevice* pDev) : m_pDev(pDev), m_bOk(false) {
    // 20261014 ZJH 先记在途、再看在不在关：与 quiesce「先挡、再等归零」配成一对（顺序一致的原子操作），两边总有一边看见对方
    m_pDev->m_nInFlight.fetch_add(1);
    // 20261014 ZJH 在关或中毒：不进（马上把计数还回去）
    if (m_pDev->m_bClosing.load() || m_pDev->m_bPoisoned.load()) {
        m_pDev->m_nInFlight.fetch_sub(1);  // 20261031 ZJH 把计数还回去
        return;     // 20261031 ZJH 没进来，m_bOk 保持假
    }
    m_bOk = true;   // 20261014 ZJH 进来了
}

// 20261031 ZJH 守卫的析构：进来过就减在途计数
MotionDevice::CallGuard::~CallGuard() {
    if (m_bOk) m_pDev->m_nInFlight.fetch_sub(1);   // 20261014 ZJH 出作用域减计数
}

// 20261031 ZJH 构造：记下函数表与设备名，并建插件句柄
MotionDevice::MotionDevice(const QuartzMotionVTable* pVt, const QString& strName) : m_pVt(pVt), m_strName(strName) {
    if (m_pVt && m_pVt->create) m_h = m_pVt->create();   // 20261014 ZJH 句柄随对象生：open / close 可以反复，句柄只建一次
}

// 20261031 ZJH 析构：等在途调用归零后关设备、毁句柄，中毒了两样都跳过
MotionDevice::~MotionDevice() {
    if (m_bPoisoned.load()) return;   // 20261014 ZJH 评审 A-I3 中毒了：不 close、不 destroy（插件里还有人卡着它的锁，调就挂死）
    if (!quiesce()) return;           // 20261014 ZJH 挡新调用、等在途归零；等不到 = 刚中毒，同上
    // 20261014 ZJH 开着就先关（插件中止本句柄下发过的轴）
    if (m_bOpen.exchange(false) && m_pVt && m_pVt->close && m_h) m_pVt->close(m_h);
    if (m_pVt && m_pVt->destroy && m_h) m_pVt->destroy(m_h);   // 20261014 ZJH 毁句柄
    m_h = nullptr;  // 20261031 ZJH 句柄作废
}

// 20261031 ZJH 挡新调用、等在途调用归零（有上限），等不到就中毒并返回假
bool MotionDevice::quiesce() {
    m_bClosing.store(true);   // 20261014 ZJH 先挡：之后进来的调用一律拒
    QElapsedTimer timer;      // 20261014 ZJH 等了多久
    timer.start();                     // 20261031 ZJH 开始计时
    while (m_nInFlight.load() > 0) {   // 20261014 ZJH 还有人在插件里
        // 20261014 ZJH 等到上限还没归零：有线程卡死在插件里（多半被强杀了、还拿着插件内部的锁）——中毒，记 Fatal
        if (timer.elapsed() >= m_nCloseWaitMs) {
            m_bPoisoned.store(true);   // 20261031 ZJH 标记中毒：之后不再调插件
            m_bOpen.store(false);      // 20261031 ZJH 当作已关
            // 20261031 ZJH 记致命日志：等了多久、还有几个调用没返回、要重启程序
            QZ_LOGF("MotionDevice", QStringLiteral("%1 关闭时等了 %2 ms 还有 %3 个插件调用没返回：设备已停用（不再调插件、不 close / destroy，漏一个句柄），需重启程序")
                                        .arg(m_strName, QString::number(m_nCloseWaitMs), QString::number(m_nInFlight.load())));
            return false;     // 20261031 ZJH 没等到
        }
        QThread::msleep(2);   // 20261014 ZJH 隔一小会再看
    }
    return true;   // 20261014 ZJH 都返回了
}

// 20261031 ZJH 调插件前的公共检查：不能调时写好原因并返回真
bool MotionDevice::blocked(const CallGuard& guard, bool bHasFn, const char* szWhat, QString* pErr) const {
    // 20261014 ZJH 评审 A-I3 中毒：不再调插件
    if (m_bPoisoned.load()) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才拼
            // 20261031 ZJH 说清设备已停用、要重启程序
            *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 已停用（关设备时有插件调用卡住没返回，要重启程序），不能%2")
                        .arg(m_strName, QCoreApplication::translate("MotionDevice", szWhat));
        }
        return true;  // 20261031 ZJH 不能调
    }
    // 20261014 ZJH 在关（守卫没进来）或没打开
    if (!guard.ok() || !m_bOpen.load()) {
        // 20261031 ZJH 说清设备没打开
        if (pErr) *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 没打开，不能%2").arg(m_strName, QCoreApplication::translate("MotionDevice", szWhat));
        return true;  // 20261031 ZJH 不能调
    }
    // 20261014 ZJH 插件没给这个函数
    if (!bHasFn) {
        // 20261031 ZJH 说清插件不支持这个动作
        if (pErr) *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 的插件不支持%2").arg(m_strName, QCoreApplication::translate("MotionDevice", szWhat));
        return true;  // 20261031 ZJH 不能调
    }
    return false;   // 20261014 ZJH 可以调
}

// 20261031 ZJH 插件自报的品牌名
QString MotionDevice::brand() const {
    return (m_pVt && m_pVt->brand) ? QString::fromUtf8(m_pVt->brand()) : QString();   // 20261014 ZJH 插件自报品牌（静态串）
}

// 20261031 ZJH 插件列出的设备名
QStringList MotionDevice::enumerate() const {
    QStringList lst;   // 20261014 ZJH 插件列出的设备名（'\n' 分隔）
    if (!m_pVt || !m_pVt->enumerate) return lst;   // 20261014 ZJH 插件不列：空
    char szBuf[kListBytes] = {};   // 20261014 ZJH 设备名缓冲
    m_pVt->enumerate(szBuf, kListBytes);   // 20261014 ZJH 列设备（不用句柄）
    // 20261014 ZJH 按行拆、去首尾空白、跳空行
    for (const QString& s : fromPluginBuf(szBuf, kListBytes).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString strOne = s.trimmed();   // 20261014 ZJH 去首尾空白
        if (!strOne.isEmpty()) lst << strOne;   // 20261014 ZJH 收下
    }
    return lst;   // 20261014 ZJH 交回
}

// 20261031 ZJH 打开设备：登记回调表后交给插件，失败时说清设备与原因
bool MotionDevice::open(const QString& strDevice, QString* pErr) {
    // 20261014 ZJH 评审 A-I3 中毒了：不再调插件
    if (m_bPoisoned.load()) {
        // 20261031 ZJH 说清设备已停用、要重启程序
        if (pErr) *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 已停用（关设备时有插件调用卡住没返回，要重启程序）").arg(m_strName);
        return false;  // 20261031 ZJH 打开失败
    }
    // 20261014 ZJH 没有可用的插件
    if (!m_pVt || !m_h || !m_pVt->open) {
        // 20261031 ZJH 说清哪台设备没有可用的插件
        if (pErr) *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 没有可用的插件（函数表或句柄为空）").arg(m_strName);
        return false;                  // 20261031 ZJH 打开失败
    }
    if (m_bOpen.load()) return true;   // 20261014 ZJH 已经开着
    m_api.pUser = this;                // 20261014 ZJH 回调表放成员：插件存的是指针，open 之后要一直有效
    m_api.log = &MotionDevice::onLogThunk;            // 20261031 ZJH 插件日志回调
    char szErr[kErrBytes] = {};        // 20261014 ZJH 插件给的原因
    const QByteArray baDevice = strDevice.toUtf8();   // 20261014 ZJH 设备名（插件收 UTF-8）
    // 20261014 ZJH 插件打不开：带设备名与插件原话
    if (m_pVt->open(m_h, baDevice.constData(), &m_api, szErr, kErrBytes) != 0) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才拼
            // 20261031 ZJH 说清设备名与插件给的原因
            *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1（%2）打不开：%3").arg(m_strName, strDevice, fromPluginBuf(szErr, kErrBytes));
        }
        return false;          // 20261031 ZJH 打开失败
    }
    m_bClosing.store(false);   // 20261014 ZJH 评审 A-I3 放开调用（上一次 close 挡过）
    m_bOpen.store(true);       // 20261014 ZJH 开了
    return true;               // 20261031 ZJH 打开成功
}

// 20261031 ZJH 关闭设备：挡新调用、等在途归零，再让插件关（可重复调）
void MotionDevice::close() {
    if (m_bPoisoned.load() || !m_bOpen.load()) return;   // 20261014 ZJH 中毒 / 没开着：不调插件
    if (!quiesce()) return;                              // 20261014 ZJH 评审 A-I3 挡新调用、等在途归零；等不到 = 中毒，不调插件 close
    m_bOpen.store(false);                                // 20261014 ZJH 关了
    if (m_pVt && m_pVt->close && m_h) m_pVt->close(m_h);   // 20261014 ZJH 插件中止本句柄下发过的轴（MotionAbi.h 约定）
    m_bClosing.store(false);                             // 20261014 ZJH 可以再 open
}

// 20261031 ZJH 连着没有：进得来、开着且插件说连着
bool MotionDevice::isConnected() const {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261014 ZJH 进得来、开着、插件说连着
    return guard.ok() && m_bOpen.load() && m_pVt && m_pVt->isConnected && m_h && m_pVt->isConnected(m_h) != 0;
}

// 20261031 ZJH 轴数（没打开为 0）
int MotionDevice::axisCount() const {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261014 ZJH 轴数打开之后才有效（在关 / 中毒 = 0）
    return (guard.ok() && m_bOpen.load() && m_pVt && m_pVt->axisCount && m_h) ? m_pVt->axisCount(m_h) : 0;
}

// 20261031 ZJH 轴名（插件不给或失败为空串）
QString MotionDevice::axisName(int nAxis) const {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    if (!guard.ok() || !m_bOpen.load() || !m_pVt || !m_pVt->axisName || !m_h) return QString();   // 20261014 ZJH 没打开 / 插件不给
    char szName[kNameBytes] = {};   // 20261014 ZJH 轴名缓冲
    if (m_pVt->axisName(m_h, nAxis, szName, kNameBytes) != 0) return QString();   // 20261014 ZJH 失败（越界等）= 空
    return fromPluginBuf(szName, kNameBytes);   // 20261014 ZJH 评审 A-M5 按缓冲上界取
}

bool MotionDevice::canHalt() const { return m_pVt && m_pVt->halt; }                 // 20261014 ZJH 插件有中止
bool MotionDevice::canResetFault() const { return m_pVt && m_pVt->resetFault; }     // 20261014 ZJH 插件有复位故障

// 20261031 ZJH 核轴号：非空且都在范围里，否则写好原因并返回假
bool MotionDevice::checkAxes(const QVector<int>& vecAxes, const char* szWhat, QString* pErr) const {
    // 20261014 ZJH 没给轴号
    if (vecAxes.isEmpty()) {
        // 20261031 ZJH 说清没给轴号
        if (pErr) *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 不能%2：没给轴号").arg(m_strName, QCoreApplication::translate("MotionDevice", szWhat));
        return false;                   // 20261031 ZJH 不通过
    }
    const int nCount = (m_pVt && m_pVt->axisCount && m_h) ? m_pVt->axisCount(m_h) : 0;   // 20261014 ZJH 设备的轴数（调用方已在守卫里）
    for (const int nAxis : vecAxes) {   // 20261014 ZJH 逐个核轴号
        // 20261014 ZJH 负数或超出轴数：点名轴号与轴数
        if (nAxis < 0 || nAxis >= nCount) {
            if (pErr) {                 // 20261031 ZJH 调用方要原因才拼
                // 20261031 ZJH 点名轴号与轴数
                *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 没有轴 %2（共 %3 根），不能%4")
                            .arg(m_strName, QString::number(nAxis), QString::number(nCount), QCoreApplication::translate("MotionDevice", szWhat));
            }
            return false;  // 20261031 ZJH 不通过
        }
    }
    return true;   // 20261014 ZJH 都在范围里
}

// 20261031 ZJH 下发绝对目标：守卫、公共检查、手动停止锁存、轴号核对都过了才交给插件
bool MotionDevice::moveAbs(const QVector<int>& vecAxes, const QVector<double>& vecTargets, QString* pErr) {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261031 ZJH 中毒、在关、没打开或插件不支持：失败
    if (blocked(guard, m_pVt && m_pVt->moveAbs, QT_TRANSLATE_NOOP("MotionDevice", "下发"), pErr)) return false;
    // 20261014 ZJH 评审 A-S2 手动停止锁着：一律不下发，说怎么解除
    if (m_bHeld.load()) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才拼
            // 20261031 ZJH 说清被谁锁住、怎么解除
            *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 被设备窗口的「停止」锁住了：到设备窗口「运动」页按「解除停止」才能再动").arg(m_strName);
        }
        return false;  // 20261031 ZJH 不下发
    }
    // 20261014 ZJH 轴号与目标要一一对应
    if (vecAxes.size() != vecTargets.size()) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才拼
            // 20261031 ZJH 说清轴号与目标各几个
            *pErr = QCoreApplication::translate("MotionDevice", "运动设备 %1 下发：%2 个轴号对 %3 个目标")
                        .arg(m_strName, QString::number(vecAxes.size()), QString::number(vecTargets.size()));
        }
        return false;             // 20261031 ZJH 不下发
    }
    if (!checkAxes(vecAxes, QT_TRANSLATE_NOOP("MotionDevice", "下发"), pErr)) return false;   // 20261014 ZJH 轴号核过
    char szErr[kErrBytes] = {};   // 20261014 ZJH 插件给的原因
    // 20261014 ZJH 下发（插件约定：返回 0 = 全收、非 0 = 一根都没送到）
    const int nRc = m_pVt->moveAbs(m_h, vecAxes.constData(), vecTargets.constData(), static_cast<int>(vecAxes.size()), szErr, kErrBytes);
    return !failed(nRc, szErr, m_strName, QT_TRANSLATE_NOOP("MotionDevice", "下发"), pErr);   // 20261014 ZJH 收下了才算成
}

// 20261031 ZJH 读实际位置：守卫、公共检查、轴号核对都过了才问插件
bool MotionDevice::readPos(const QVector<int>& vecAxes, QVector<double>* pOut, QString* pErr) const {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261031 ZJH 中毒、在关、没打开或插件不支持：失败
    if (blocked(guard, m_pVt && m_pVt->readPos, QT_TRANSLATE_NOOP("MotionDevice", "读位置"), pErr)) return false;
    if (!checkAxes(vecAxes, QT_TRANSLATE_NOOP("MotionDevice", "读位置"), pErr)) return false;   // 20261014 ZJH 轴号核过
    // 20261014 ZJH 评审 A-I6：预填 NaN——插件漏填的轴不会被当成 0（调用方核有限数时拒）
    QVector<double> vec(vecAxes.size(), std::numeric_limits<double>::quiet_NaN());
    char szErr[kErrBytes] = {};   // 20261014 ZJH 插件给的原因
    const int nRc = m_pVt->readPos(m_h, vecAxes.constData(), vec.data(), static_cast<int>(vecAxes.size()), szErr, kErrBytes);   // 20261014 ZJH 读
    if (failed(nRc, szErr, m_strName, QT_TRANSLATE_NOOP("MotionDevice", "读位置"), pErr)) return false;   // 20261014 ZJH 读不到
    if (pOut) *pOut = vec;   // 20261014 ZJH 交回
    return true;             // 20261031 ZJH 读到了
}

// 20261031 ZJH 读这几根轴合起来的状态位与故障码
bool MotionDevice::status(const QVector<int>& vecAxes, unsigned int* pFlags, int* pFaultCode, QString* pErr) const {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261031 ZJH 中毒、在关、没打开或插件不支持：失败
    if (blocked(guard, m_pVt && m_pVt->status, QT_TRANSLATE_NOOP("MotionDevice", "读状态"), pErr)) return false;
    if (!checkAxes(vecAxes, QT_TRANSLATE_NOOP("MotionDevice", "读状态"), pErr)) return false;   // 20261014 ZJH 轴号核过
    unsigned int nFlags = 0;      // 20261014 ZJH 状态位
    int nFault = 0;               // 20261014 ZJH 故障码
    char szErr[kErrBytes] = {};   // 20261014 ZJH 插件给的原因
    const int nRc = m_pVt->status(m_h, vecAxes.constData(), static_cast<int>(vecAxes.size()), &nFlags, &nFault, szErr, kErrBytes);   // 20261014 ZJH 读
    if (failed(nRc, szErr, m_strName, QT_TRANSLATE_NOOP("MotionDevice", "读状态"), pErr)) return false;   // 20261014 ZJH 读不到
    if (pFlags) *pFlags = nFlags;           // 20261014 ZJH 交回状态位
    if (pFaultCode) *pFaultCode = nFault;   // 20261014 ZJH 交回故障码
    return true;  // 20261031 ZJH 读到了
}

// 20261031 ZJH 中止这几根轴（减速停下、不续走）
bool MotionDevice::halt(const QVector<int>& vecAxes, QString* pErr) {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261031 ZJH 中毒、在关、没打开或插件不支持：失败
    if (blocked(guard, m_pVt && m_pVt->halt, QT_TRANSLATE_NOOP("MotionDevice", "中止"), pErr)) return false;
    if (!checkAxes(vecAxes, QT_TRANSLATE_NOOP("MotionDevice", "中止"), pErr)) return false;   // 20261014 ZJH 轴号核过
    char szErr[kErrBytes] = {};   // 20261014 ZJH 插件给的原因
    const int nRc = m_pVt->halt(m_h, vecAxes.constData(), static_cast<int>(vecAxes.size()), szErr, kErrBytes);   // 20261014 ZJH 中止
    return !failed(nRc, szErr, m_strName, QT_TRANSLATE_NOOP("MotionDevice", "中止"), pErr);   // 20261014 ZJH 插件说停了才算成
}

// 20261031 ZJH 复位这几根轴的故障
bool MotionDevice::resetFault(const QVector<int>& vecAxes, QString* pErr) {
    CallGuard guard(this);   // 20261014 ZJH 评审 A-I3 在途计数
    // 20261031 ZJH 中毒、在关、没打开或插件不支持：失败
    if (blocked(guard, m_pVt && m_pVt->resetFault, QT_TRANSLATE_NOOP("MotionDevice", "复位故障"), pErr)) return false;
    if (!checkAxes(vecAxes, QT_TRANSLATE_NOOP("MotionDevice", "复位故障"), pErr)) return false;   // 20261014 ZJH 轴号核过
    char szErr[kErrBytes] = {};   // 20261014 ZJH 插件给的原因
    const int nRc = m_pVt->resetFault(m_h, vecAxes.constData(), static_cast<int>(vecAxes.size()), szErr, kErrBytes);   // 20261014 ZJH 复位
    return !failed(nRc, szErr, m_strName, QT_TRANSLATE_NOOP("MotionDevice", "复位故障"), pErr);   // 20261014 ZJH 插件说成了才算成
}

// 20261031 ZJH 插件日志回调：带上设备名，按级别转进 Logger
void MotionDevice::onLogThunk(void* pUser, int nLevel, const char* szText) {
    const auto* pSelf = static_cast<const MotionDevice*>(pUser);   // 20261014 ZJH 哪台设备
    const QString strText = QStringLiteral("[%1] %2").arg(pSelf ? pSelf->m_strName : QString(), QString::fromUtf8(szText ? szText : ""));   // 20261014 ZJH 带设备名
    if (nLevel >= 3) QZ_LOGE("MotionDevice", strText);        // 20261014 ZJH 错误
    else if (nLevel == 2) QZ_LOGW("MotionDevice", strText);   // 20261014 ZJH 警告
    else if (nLevel == 1) QZ_LOGI("MotionDevice", strText);   // 20261014 ZJH 信息
    else QZ_LOGD("MotionDevice", strText);                    // 20261014 ZJH 调试
}

}
