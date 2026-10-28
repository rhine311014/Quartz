#include "HalconAcqCamera.h"

#include "Clock.h"          // foundation::nowUs：帧时刻统一用主机单调时钟（裁定 M9-a）
#include "CrashGuard.h"     // 20261021 ZJH HC13-P4：取图线程装崩溃守卫、异常说成人话
#include "FrameBuilder.h"   // BlockPoolRegistry：HALCON 的释放回调要靠它反查池
#include "Logger.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QVariant>
#include <algorithm>
#include <chrono>
#include <cstring>

namespace quartz::vision {

namespace {
// 20260929 ZJH HALCON 采集接口的几个错误号（HErrorDef.h 的 H_ERR_FG*；这里只用这几个，本地定名免得依赖那个大头文件的包含链）
constexpr int kErrFgTimeout = 5322;   // 取图超时：触发模式下没来触发、或相机没出图——正常
constexpr int kErrFgParType = 5325;   // 参数类型不对：整数写进浮点节点时换成浮点再试一次
constexpr int kErrFgDevLost = 5335;   // 设备丢失：标记断开，交给监视器重连
constexpr int kErrFgAborted = 5336;   // 取图被 do_abort_grab 打断（控制线程要改参 / 软触发）——正常

// 20260929 ZJH HALCON 异常 → 一行说明（带错误号，现场照号查手册）
QString hText(const HalconCpp::HException& e) {
    return QCoreApplication::translate("HalconAcqCamera", "HALCON #%1：%2").arg(static_cast<int>(e.ErrorCode())).arg(QString::fromUtf8(e.ErrorMessage().Text()));
}

// 20260929 ZJH 参数值 → HALCON 元组。方案里的值都存成字符串（CameraSpec::mapFeatures），像整数就给整数、像浮点就给浮点，
// 其余照字符串给；GenICam 的浮点节点收到整数报类型错时，setFeature 再换成浮点重试一次
HalconCpp::HTuple toTuple(const QVariant& v) {
    switch (v.typeId()) {
        case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
            return HalconCpp::HTuple(static_cast<Hlong>(v.toLongLong()));   // 整数节点
        case QMetaType::Double: case QMetaType::Float:
            return HalconCpp::HTuple(v.toDouble());                          // 浮点节点
        case QMetaType::Bool:
            return HalconCpp::HTuple(v.toBool() ? "true" : "false");         // 布尔节点：HALCON 用字符串表示
        default: break;
    }
    const QString s = v.toString().trimmed();
    bool bOk = false;
    const qlonglong n = s.toLongLong(&bOk);
    if (bOk) return HalconCpp::HTuple(static_cast<Hlong>(n));   // "8000" → 整数
    const double d = s.toDouble(&bOk);
    if (bOk) return HalconCpp::HTuple(d);                       // "2.5" → 浮点
    return HalconCpp::HTuple(s.toUtf8().constData());           // 枚举项 / 文本
}

// 20260929 ZJH 元组第 idx 个元素 → QVariant（整数 / 浮点 / 字符串；别的类型转成空）
QVariant elemToVariant(const HalconCpp::HTuple& t, Hlong idx) {
    if (idx >= t.Length()) return QVariant();
    const HalconCpp::HTupleElement e = t[idx];
    switch (e.Type()) {
        case HalconCpp::eElementTypeLong:   return QVariant(static_cast<qlonglong>(e.L()));
        case HalconCpp::eElementTypeDouble: return QVariant(e.D());
        case HalconCpp::eElementTypeString: return QVariant(QString::fromUtf8(e.S().Text()));
        default: return QVariant();
    }
}

// 20260929 ZJH 元组元素 → 浮点（整数元素也收）；拿不到数返回 false
bool elemToDouble(const HalconCpp::HTuple& t, Hlong idx, double* pOut) {
    const QVariant v = elemToVariant(t, idx);
    bool bOk = false;
    const double d = v.toDouble(&bOk);
    if (bOk && pOut) *pOut = d;
    return bOk;
}

// 20260929 ZJH 布尔 / 开关写法归一：On / true / 1 → On，Off / false / 0 → Off；别的返回空串
QString onOff(const QVariant& v) {
    if (v.typeId() == QMetaType::Bool) return v.toBool() ? QStringLiteral("On") : QStringLiteral("Off");
    const QString s = v.toString().trimmed();
    if (s.compare(QStringLiteral("On"), Qt::CaseInsensitive) == 0 || s == QStringLiteral("1") || s.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) return QStringLiteral("On");
    if (s.compare(QStringLiteral("Off"), Qt::CaseInsensitive) == 0 || s == QStringLiteral("0") || s.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0) return QStringLiteral("Off");
    return QString();
}

// 20260929 ZJH 触发四键归装配层按工位下发（同 PluginCamera::open 的跳过口径），打开时不重放
bool isTriggerKey(const QString& strName) {
    return strName == QStringLiteral("TriggerMode") || strName == QStringLiteral("TriggerSource") ||
           strName == QStringLiteral("TriggerActivation") || strName == QStringLiteral("TriggerDelay");
}
}  // namespace

// 20260929 ZJH 控制线程拿句柄锁：先举手（取图线程看到就让，QMutex 不公平，不举手就可能一直抢不到），
// 非文件接口再 do_abort_grab 打断挂着的取图（不然要等到取图超时），然后上锁；析构放锁
class HalconAcqCamera::CtlLock {
public:
    explicit CtlLock(const HalconAcqCamera* pCam) : m_pCam(pCam) {
        m_pCam->m_nCtlWaiting.fetch_add(1);   // 举手
        m_pCam->abortPendingGrab();           // 文件接口里是空操作
        m_pCam->m_fgMutex.lock();
        m_pCam->m_nCtlWaiting.fetch_sub(1);   // 拿到了，放下手
    }
    ~CtlLock() { m_pCam->m_fgMutex.unlock(); }
    CtlLock(const CtlLock&) = delete;
    CtlLock& operator=(const CtlLock&) = delete;
private:
    const HalconAcqCamera* m_pCam;
};

HalconAcqCamera::HalconAcqCamera(const CameraSpec& spec) : m_spec(spec) {
    m_dFps.store(spec.dFps > 0.0 ? spec.dFps : 10.0);   // 文件接口连续模式的节拍；方案没给正数就按 10
}

HalconAcqCamera::~HalconAcqCamera() {
    close();   // 先停取图线程再关句柄：线程还在用句柄
}

bool HalconAcqCamera::isFileInterface() const {
    return m_spec.strInterface.compare(QStringLiteral("File"), Qt::CaseInsensitive) == 0;
}

bool HalconAcqCamera::interfaceInstalled(const QString& strInterface, QString* pWhere) {
    // 20260929 ZJH 找的地方：HALCON 的 bin 目录、程序目录、PATH 上的每一个目录（HALCON 本身也是按系统 DLL 搜索路径加载接口的）
    QStringList lstDirs;
    const QString strRoot = qEnvironmentVariable("HALCONROOT");
    if (!strRoot.isEmpty()) lstDirs << QDir(strRoot).filePath(QStringLiteral("bin/x64-win64"));
    lstDirs << QCoreApplication::applicationDirPath();
    for (const QString& strDir : qEnvironmentVariable("PATH").split(QLatin1Char(';'), Qt::SkipEmptyParts)) lstDirs << strDir;
    const QStringList lstNames{QStringLiteral("hAcq%1.dll").arg(strInterface), QStringLiteral("hAcq%1xl.dll").arg(strInterface)};
    if (!strInterface.trimmed().isEmpty()) {
        for (const QString& strDir : lstDirs) {
            for (const QString& strName : lstNames) {
                const QString strPath = QDir(strDir).filePath(strName);
                if (QFileInfo::exists(strPath)) {
                    if (pWhere) *pWhere = QDir::toNativeSeparators(strPath);   // 找到：说在哪
                    return true;
                }
            }
        }
    }
    // 没找到：说清找的是哪个文件、在哪几处找过（PATH 太长，只列前两处，其余说「PATH 上各目录」）
    if (pWhere) {
        QStringList lstShow;
        for (int i = 0; i < std::min<int>(2, static_cast<int>(lstDirs.size())); ++i) lstShow << QDir::toNativeSeparators(lstDirs[i]);
        *pWhere = QCoreApplication::translate("HalconAcqCamera", "%1（找过 %2 与 PATH 上各目录）").arg(lstNames.join(QStringLiteral(" / ")), lstShow.join(QCoreApplication::translate("HalconAcqCamera", "、")));
    }
    return false;
}

QVector<CameraInfo> HalconAcqCamera::enumerate() {
    QVector<CameraInfo> vec;   // 接口列出的设备
    // 文件接口没有设备可列；接口没装不碰 HALCON（缺依赖时系统会弹错误框）
    if (isFileInterface() || !interfaceInstalled(m_spec.strInterface)) return vec;
    try {
        HalconCpp::HTuple htList;
        HalconCpp::HInfo::InfoFramegrabber(m_spec.strInterface.toUtf8().constData(), "device", &htList);
        for (Hlong i = 0; i < htList.Length(); ++i) {
            const QString strEntry = elemToVariant(htList, i).toString();
            if (strEntry.isEmpty()) continue;
            // 20260929 ZJH 设备串常是「键:值 | 键:值」的样子（device / unique_name / model ……）；有 device 就取它当打开用的设备名，
            // 其余原样。真机接口装好后按 hAcqGenICamTL.html 核一遍写法
            QString strDevice = strEntry, strModel = strEntry;
            for (const QString& strPart : strEntry.split(QLatin1Char('|'))) {
                const qsizetype nColon = strPart.indexOf(QLatin1Char(':'));   // 20260930 ZJH 合 main：与 QString 下标同型
                if (nColon <= 0) continue;
                const QString strKey = strPart.left(nColon).trimmed();
                const QString strVal = strPart.mid(nColon + 1).trimmed();
                if (strKey == QStringLiteral("device")) strDevice = strVal;
                else if (strKey == QStringLiteral("model")) strModel = strVal;
            }
            CameraInfo ci;
            ci.strBrand = brand();
            ci.strSerial = strDevice;   // 打开时当设备名用
            ci.strModel = strModel;
            vec << ci;
        }
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("HalconAcqCamera", QStringLiteral("枚举 %1 接口的设备失败：%2").arg(m_spec.strInterface, hText(e)));
    }
    return vec;
}

bool HalconAcqCamera::openHandle(QString* pErr) {
    // 设备名：方案写了 device 用它；没写用 open() 收到的序列号；都没有给接口缺省
    const QString strDevice = !m_spec.strDevice.isEmpty() ? m_spec.strDevice
                            : (!m_strOpenArg.isEmpty() ? m_strOpenArg : QStringLiteral("default"));
    try {
        auto pFg = std::make_unique<HalconCpp::HFramegrabber>();
        // 参数照 open_framegrabber 的缺省：全分辨率（1, 1）、图像区域取整幅（0…）、位深与色彩按接口缺省（-1 / default），不外触发
        pFg->OpenFramegrabber(m_spec.strInterface.toUtf8().constData(), 1, 1, 0, 0, 0, 0, "default", -1, "default", -1.0, "false",
                              m_spec.strCameraType.toUtf8().constData(), strDevice.toUtf8().constData(), 0, -1);
        QMutexLocker lock(&m_fgMutex);
        m_pFg = std::move(pFg);
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "采集接口 %1 打不开（相机类型 %2，设备 %3）：%4").arg(m_spec.strInterface, m_spec.strCameraType, strDevice, hText(e));
        return false;
    }
    return true;
}

void HalconAcqCamera::closeHandle() {
    QMutexLocker lock(&m_fgMutex);
    if (!m_pFg) return;
    try {
        m_pFg->CloseFramegrabber();
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 关采集句柄出错（忽略）：%2").arg(m_spec.strName, hText(e)));
    }
    m_pFg.reset();
}

void HalconAcqCamera::replayFeatures() {
    for (const QPair<QString, QString>& kv : m_spec.orderedFeatures()) {
        if (isTriggerKey(kv.first)) continue;   // 触发四键归装配层按工位下发（同插件相机）
        QString strErr;
        if (!setFeature(kv.first, kv.second, &strErr))
            QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 打开时下发参数 %2=%3 失败：%4").arg(m_spec.strName, kv.first, kv.second, strErr));
    }
}

bool HalconAcqCamera::probeGeometry(qint64* pBytes, QString* pErr) {
    if (isFileInterface()) {
        // 20260929 ZJH 文件接口开句柄后报不准图幅（文档：image_width 缺省 0），而且一个序列里每张图可以不一样大——
        // 探一帧拿第一张的尺寸与类型，再关了重开：文件接口按序放图，探掉的那张要还回来
        HalconCpp::HImage hoProbe;
        try {
            QMutexLocker lock(&m_fgMutex);
            hoProbe = m_pFg->GrabImage();
        } catch (HalconCpp::HException& e) {
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "文件接口读不出第一张图（%1）：%2").arg(m_spec.strCameraType, hText(e));
            return false;
        }
        qint64 nBytes = 0;
        try {
            Hlong nW = 0, nH = 0;
            hoProbe.GetImageSize(&nW, &nH);
            const Hlong nCh = hoProbe.CountChannels().L();
            const QString strType = QString::fromUtf8(hoProbe.GetImageType().S().Text());   // GetImageType 出的是元组
            const qint64 nBpp = strType == QStringLiteral("uint2") ? 2 : 1;   // 其余类型取图时会被拒，这里按 1 字节建池不要紧
            nBytes = static_cast<qint64>(nW) * nH * nCh * nBpp;
        } catch (HalconCpp::HException& e) {
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "第一张图读不出尺寸：%1").arg(hText(e));
            return false;
        }
        closeHandle();
        if (!openHandle(pErr)) return false;
        *pBytes = nBytes;
        return true;
    }
    // 20260929 ZJH 其余接口：问 image_width / image_height（描述的就是 grab 出来的图），通道看 color_space，位深看 bits_per_channel
    try {
        QMutexLocker lock(&m_fgMutex);
        const Hlong nW = m_pFg->GetFramegrabberParam("image_width").L();
        const Hlong nH = m_pFg->GetFramegrabberParam("image_height").L();
        int nCh = 1;   // 通道数
        try {
            const QString strCs = QString::fromUtf8(m_pFg->GetFramegrabberParam("color_space").S().Text());
            if (strCs == QStringLiteral("rgb") || strCs == QStringLiteral("yuv") || strCs == QStringLiteral("multichannel")) nCh = 3;
        } catch (HalconCpp::HException&) {
        }
        int nBits = 8;   // 位深
        try {
            nBits = static_cast<int>(m_pFg->GetFramegrabberParam("bits_per_channel").L());
        } catch (HalconCpp::HException&) {
        }
        if (nBits > 8 && nBits <= 16) m_nValidBits16 = nBits;
        if (nW <= 0 || nH <= 0) {
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "接口 %1 报不出图幅（image_width=%2，image_height=%3）").arg(m_spec.strInterface).arg(nW).arg(nH);
            return false;
        }
        *pBytes = static_cast<qint64>(nW) * nH * nCh * (nBits > 8 ? 2 : 1);
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "接口 %1 报不出图幅：%2").arg(m_spec.strInterface, hText(e));
        return false;
    }
}

bool HalconAcqCamera::open(const QString& strSerial, QString* pErr) {
    if (m_bOpen.load()) return true;   // 已经开着
    QString strWhere;
    if (!interfaceInstalled(m_spec.strInterface, &strWhere)) {
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "采集接口 %1 没装：%2。通用 GenICam 相机要先装 HALCON 的 GenICamTL 采集接口").arg(m_spec.strInterface, strWhere);
        return false;
    }
    m_strOpenArg = strSerial;
    if (!openHandle(pErr)) return false;
    resetEmulated();    // 文件接口：模拟状态回到缺省，再由下面的重放把方案值与在线改过的值写回（副本是唯一来源）
    replayFeatures();   // 先下发参数：像素格式 / 宽高决定下面的图幅
    qint64 nBytes = 0;
    if (!probeGeometry(&nBytes, pErr)) {
        closeHandle();
        return false;
    }
    if (!m_pPool) {
        // 第一次成功打开才建池；之后 close → open 复用（帧可能还持着池）
        auto pNewPool = std::make_shared<foundation::ByteBlockPool>();
        if (!pNewPool->init(static_cast<size_t>(nBytes), m_spec.nPoolBlocks, pErr)) {
            closeHandle();
            return false;
        }
        m_pPool = std::move(pNewPool);
        BlockPoolRegistry::add(m_pPool);   // 登记：HALCON 的释放回调要靠它反查回收
    } else if (static_cast<size_t>(nBytes) > m_pPool->stats().nBlockBytes) {
        // 新图幅比已有块大：旧块装不下（越界写）。换图幅要重建相机对象（同插件相机的口径）
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "图幅变大了（每帧 %1 字节，池块 %2 字节）：要重建相机").arg(nBytes).arg(static_cast<qulonglong>(m_pPool->stats().nBlockBytes));
        closeHandle();
        return false;
    }
    m_bDeviceLost.store(false);
    m_bOpen.store(true);
    return true;
}

void HalconAcqCamera::close() {
    stopGrab();       // 先停取图线程：它还在用句柄
    closeHandle();
    m_bOpen.store(false);
}

int HalconAcqCamera::setEmulated(const QString& strName, const QVariant& v, QString* pErr) {
    if (!isFileInterface()) return 0;   // 只有文件接口要模拟
    if (strName == QStringLiteral("TriggerMode")) {
        const QString s = onOff(v);
        if (s.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "TriggerMode 只认 On / Off：%1").arg(v.toString()); return -1; }
        m_bTriggerMode.store(s == QStringLiteral("On"));
        { std::lock_guard<std::mutex> lk(m_waitMutex); m_nPendingTriggers = 0; }   // 换模式清掉没用完的触发
        m_cvWake.notify_all();
        return 1;
    }
    if (strName == QStringLiteral("TriggerSource")) { m_strTriggerSource = v.toString(); return 1; }
    if (strName == QStringLiteral("TriggerActivation")) { m_strTriggerActivation = v.toString(); return 1; }
    if (strName == QStringLiteral("TriggerDelay")) { m_strTriggerDelay = v.toString(); return 1; }
    if (strName == QStringLiteral("AcquisitionFrameRate")) {
        bool bOk = false;
        const double d = v.toString().toDouble(&bOk);
        if (!bOk || d <= 0.0) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "AcquisitionFrameRate 要正数：%1").arg(v.toString()); return -1; }
        m_dFps.store(d);
        m_cvWake.notify_all();   // 取图线程按新节拍重算
        return 1;
    }
    return 0;
}

// 20260929 ZJH 重开按「新接上一台设备」处理：真相机断电重连后回到出厂状态、靠重放补回方案值与在线改过的值；
// 文件接口的模拟状态同理——不复位的话关了再开还留着上一回的值，副本（rememberFeature）就不再是唯一来源（C5a 变异「重开不照副本」照出来的）
void HalconAcqCamera::resetEmulated() {
    m_bTriggerMode.store(false);
    m_dFps.store(m_spec.dFps > 0.0 ? m_spec.dFps : 10.0);
    m_strTriggerSource = QStringLiteral("Software");
    m_strTriggerActivation = QStringLiteral("RisingEdge");
    m_strTriggerDelay = QStringLiteral("0");
    std::lock_guard<std::mutex> lk(m_waitMutex);
    m_nPendingTriggers = 0;
}

bool HalconAcqCamera::getEmulated(const QString& strName, QVariant* pOut) const {
    if (!isFileInterface()) return false;
    if (strName == QStringLiteral("TriggerMode")) { *pOut = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off"); return true; }
    if (strName == QStringLiteral("TriggerSource")) { *pOut = m_strTriggerSource; return true; }
    if (strName == QStringLiteral("TriggerActivation")) { *pOut = m_strTriggerActivation; return true; }
    if (strName == QStringLiteral("TriggerDelay")) { *pOut = m_strTriggerDelay; return true; }
    if (strName == QStringLiteral("AcquisitionFrameRate")) { *pOut = m_dFps.load(); return true; }
    if (strName == QStringLiteral("Model")) { *pOut = m_spec.strInterface; return true; }   // 文件接口没有型号：报接口名
    return false;
}

bool HalconAcqCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    const int nEm = setEmulated(strName, v, pErr);
    if (nEm != 0) return nEm > 0;   // 文件接口模拟的键：记下了 / 值不对
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    CtlLock lock(this);
    const HalconCpp::HTuple htValue = toTuple(v);
    try {
        m_pFg->SetFramegrabberParam(HalconCpp::HTuple(strName.toUtf8().constData()), htValue);
        return true;
    } catch (HalconCpp::HException& e) {
        // 整数写进浮点节点报类型错：换成浮点再试一次（方案里 "8000" 这种值分不出是整数还是浮点节点）
        if (static_cast<int>(e.ErrorCode()) == kErrFgParType && htValue.Type() == HalconCpp::eTupleTypeLong) {
            try {
                m_pFg->SetFramegrabberParam(HalconCpp::HTuple(strName.toUtf8().constData()), HalconCpp::HTuple(static_cast<double>(htValue.L())));
                return true;
            } catch (HalconCpp::HException& e2) {
                if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 写不进：%2").arg(strName, hText(e2));
                return false;
            }
        }
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 写不进：%2").arg(strName, hText(e));
        return false;
    }
}

bool HalconAcqCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    QVariant v;
    if (getEmulated(strName, &v)) { if (pOut) *pOut = v; return true; }
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    // 型号：GenICam 标准名是 DeviceModelName；读不出就报接口名（型号只是展示用，不该让装配失败）
    const QString strKey = strName == QStringLiteral("Model") ? QStringLiteral("DeviceModelName") : strName;
    CtlLock lock(this);
    try {
        const HalconCpp::HTuple ht = m_pFg->GetFramegrabberParam(strKey.toUtf8().constData());
        if (pOut) *pOut = elemToVariant(ht, 0);
        return true;
    } catch (HalconCpp::HException& e) {
        if (strName == QStringLiteral("Model")) { if (pOut) *pOut = m_spec.strInterface; return true; }
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 读不出：%2").arg(strName, hText(e));
        return false;
    }
}

bool HalconAcqCamera::featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const {
    if (!pOut) return false;
    if (isFileInterface()) {
        // 文件接口：只有本类模拟的两个键有描述（设备窗口里能改帧率、看触发模式），其余接口本身没有
        if (strName == QStringLiteral("TriggerMode")) {
            FeatureInfo fi;
            fi.strType = QStringLiteral("enum");
            fi.lstEntries = {QStringLiteral("Off"), QStringLiteral("On")};
            fi.strValue = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off");
            fi.strAccess = QStringLiteral("rw");
            *pOut = fi;
            return true;
        }
        if (strName == QStringLiteral("AcquisitionFrameRate")) {
            FeatureInfo fi;
            fi.strType = QStringLiteral("float");
            fi.bHasRange = true;
            fi.dMin = 0.1;
            fi.dMax = 1000.0;
            fi.strValue = QString::number(m_dFps.load(), 'g', 10);
            fi.strAccess = QStringLiteral("rw");
            *pOut = fi;
            return true;
        }
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "文件接口没有参数 %1").arg(strName);
        return false;
    }
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    CtlLock lock(this);
    FeatureInfo fi;
    try {
        const HalconCpp::HTuple htVal = m_pFg->GetFramegrabberParam(strName.toUtf8().constData());
        const QVariant v = elemToVariant(htVal, 0);
        fi.strValue = v.toString();
        fi.strType = v.typeId() == QMetaType::LongLong ? QStringLiteral("int")
                   : v.typeId() == QMetaType::Double ? QStringLiteral("float") : QStringLiteral("string");
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 读不出：%2").arg(strName, hText(e));
        return false;
    }
    // 20260929 ZJH 附加描述（HALCON 采集接口约定的后缀参数）：_range = [最小, 最大, 步长, 缺省]、_values = 可选值、_access = 读写
    try {
        const HalconCpp::HTuple htRange = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_range")).toUtf8().constData());
        double d0 = 0, d1 = 0, d2 = 0;
        if (htRange.Length() >= 2 && elemToDouble(htRange, 0, &d0) && elemToDouble(htRange, 1, &d1)) {
            fi.bHasRange = true;
            fi.dMin = d0;
            fi.dMax = d1;
            if (elemToDouble(htRange, 2, &d2) && d2 > 0.0) fi.dInc = d2;
        }
    } catch (HalconCpp::HException&) {
    }
    try {
        const HalconCpp::HTuple htValues = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_values")).toUtf8().constData());
        for (Hlong i = 0; i < htValues.Length(); ++i) fi.lstEntries << elemToVariant(htValues, i).toString();
        if (!fi.lstEntries.isEmpty() && fi.strType == QStringLiteral("string")) fi.strType = QStringLiteral("enum");
    } catch (HalconCpp::HException&) {
    }
    try {
        const HalconCpp::HTuple htAccess = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_access")).toUtf8().constData());
        fi.strAccess = elemToVariant(htAccess, 0).toString();
    } catch (HalconCpp::HException&) {
        fi.strAccess = QStringLiteral("rw");   // 接口不报读写：当可写，写不进 setFeature 自己会报
    }
    *pOut = fi;
    return true;
}

void HalconAcqCamera::rememberFeature(const QString& strName, const QString& strValue) {
    m_spec.mapFeatures.insert(strName, strValue);   // 重开照副本重放（控制线程，与 setFeature 同一条线程契约）
}

bool HalconAcqCamera::runCounters(CameraRunCounters* pOut) const {
    if (!pOut) return false;
    pOut->nFrames = m_nFrames.load(std::memory_order_relaxed);
    pOut->nLostPacket = 0;                                        // 采集接口不报丢包
    pOut->nPoolStarved = m_nPoolStarved.load(std::memory_order_relaxed);
    pOut->nSpscDropped = 0;                                       // 没有宿主队列：取图线程直接交给处理器
    pOut->nLastFrameUs = m_nLastFrameUs.load(std::memory_order_relaxed);
    return true;
}

bool HalconAcqCamera::isConnected() const {
    return m_bOpen.load() && !m_bDeviceLost.load();
}

void HalconAcqCamera::abortPendingGrab() const {
    if (isFileInterface() || !m_pFg || !m_bGrabbing.load()) return;   // 文件接口取图是读盘，很快，不用打断
    try {
        m_pFg->SetFramegrabberParam("do_abort_grab", "true");   // HALCON 文档：这一个参数可从别的线程调
    } catch (HalconCpp::HException&) {
        // 接口不支持打断：那就等这次取图超时（startGrab 把超时设成了 1 s）
    }
}

bool HalconAcqCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load() || !m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    if (m_thread.joinable()) stopGrab();   // 已在取：换处理器重起
    m_handler = std::move(handler);
    m_bStop.store(false);
    { std::lock_guard<std::mutex> lk(m_waitMutex); m_nPendingTriggers = 0; }
    m_nNextDueUs = 0;
    if (!isFileInterface()) {
        // 取图超时设成 1 s（HALCON 缺省 5 s）：停流、改参最坏等这么久；设不进不要紧
        try {
            QMutexLocker lock(&m_fgMutex);
            m_pFg->SetFramegrabberParam(HalconCpp::HTuple("grab_timeout"), HalconCpp::HTuple(static_cast<Hlong>(1000)));
        } catch (HalconCpp::HException&) {
        }
    }
    m_bGrabbing.store(true);
    // 20261021 ZJH HC13-P4（设计 R4-2）：取图线程是裸 std::thread——原来既没装崩溃守卫、也没有顶层兜底：逃出 grabLoop 的异常（处理器里的 bad_alloc、
    // HALCON 之外的意外）到线程顶层就是 __fastfail，没有 dump 也没有遗言（CrashGuard.h 说的那种）。现在入口第一句装守卫（MSVC 的 set_terminate 按线程生效），
    // 循环外包一层：逃出来的记 Fatal、把连接转成断开（交监视器重连），线程正常退出
    m_thread = std::thread([this] {
        foundation::CrashGuard::installForCurrentThread();   // 20261021 ZJH 本线程的崩溃守卫
        try {
            grabLoop();
        } catch (...) {
            QZ_LOGF("HalconAcqCamera", QStringLiteral("相机 %1 取图线程异常退出：%2（转断开、交监视器重连）")
                                           .arg(m_spec.strName, foundation::CrashGuard::describeException(std::current_exception())));
            m_bDeviceLost.store(true);   // 20261021 ZJH isConnected 转假：监视器按掉线重连
        }
    });
    return true;
}

void HalconAcqCamera::stopGrab() {
    if (!m_thread.joinable()) { m_bGrabbing.store(false); return; }
    m_bStop.store(true);
    { std::lock_guard<std::mutex> lk(m_waitMutex); }   // 与 waitForTurn 的判断同步，再叫醒
    m_cvWake.notify_all();
    abortPendingGrab();   // 非文件接口：把挂着的取图打断
    m_thread.join();
    m_bGrabbing.store(false);
    m_handler = nullptr;
}

bool HalconAcqCamera::softTrigger() {
    if (!m_bGrabbing.load()) return false;   // 没在取流：不是错误，返回假（ICamera 约定）
    if (isFileInterface()) {
        if (!m_bTriggerMode.load()) return false;   // 连续模式下软触发没有意义
        { std::lock_guard<std::mutex> lk(m_waitMutex); ++m_nPendingTriggers; }
        m_cvWake.notify_all();
        return true;
    }
    // 真相机：执行 GenICam 命令节点 TriggerSoftware（写任意值即执行）。接口装好后按 hAcqGenICamTL.html 核写法
    CtlLock lock(this);
    try {
        m_pFg->SetFramegrabberParam(HalconCpp::HTuple("TriggerSoftware"), HalconCpp::HTuple(static_cast<Hlong>(1)));
        return true;
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 软触发失败：%2").arg(m_spec.strName, hText(e)));
        return false;
    }
}

bool HalconAcqCamera::waitForTurn() {
    std::unique_lock<std::mutex> lk(m_waitMutex);
    while (!m_bStop.load()) {
        if (m_bTriggerMode.load()) {
            if (m_nPendingTriggers > 0) { --m_nPendingTriggers; return true; }   // 用掉一次软触发
            m_cvWake.wait_for(lk, std::chrono::milliseconds(50));               // 醒来重看：模式可能切回连续
            continue;
        }
        // 连续模式：按帧率定节拍。落后超过一个周期就从现在重新起算（不补发积压的帧）
        const qint64 nPeriodUs = static_cast<qint64>(1'000'000.0 / std::max(0.1, m_dFps.load()));
        const qint64 nNow = foundation::nowUs();
        if (nNow >= m_nNextDueUs) {
            m_nNextDueUs = (m_nNextDueUs == 0 || nNow - m_nNextDueUs > nPeriodUs) ? nNow + nPeriodUs : m_nNextDueUs + nPeriodUs;
            return true;
        }
        const qint64 nWaitUs = std::min<qint64>(m_nNextDueUs - nNow, 50'000);   // 最多睡 50 ms 就醒来重看（停流 / 换模式要快响应）
        m_cvWake.wait_for(lk, std::chrono::microseconds(nWaitUs));
    }
    return false;
}

void HalconAcqCamera::reject(const QString& strKey, const QString& strText) {
    m_nRejected.fetch_add(1, std::memory_order_relaxed);
    if (m_setWarned.contains(strKey)) return;   // 同一原因只警告一次
    m_setWarned.insert(strKey);
    QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 丢帧：%2（同一原因只提示这一次）").arg(m_spec.strName, strText));
}

bool HalconAcqCamera::deliver(const HalconCpp::HImage& hoImage) {
    Hlong nW = 0, nH = 0;
    Hlong nCh = 0;
    HalconCpp::HString hsType;
    void* pPlanes[3] = {nullptr, nullptr, nullptr};
    try {
        nCh = hoImage.CountChannels().L();
        if (nCh == 1) {
            pPlanes[0] = hoImage.GetImagePointer1(&hsType, &nW, &nH);
        } else if (nCh == 3) {
            hoImage.GetImagePointer3(&pPlanes[0], &pPlanes[1], &pPlanes[2], &hsType, &nW, &nH);
        } else {
            reject(QStringLiteral("ch%1").arg(nCh), QStringLiteral("%1 通道的图不支持（只收单通道与三通道）").arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            return false;
        }
    } catch (HalconCpp::HException& e) {
        reject(QStringLiteral("ptr"), QStringLiteral("取不到像素指针：%1").arg(hText(e)));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    const QString strType = QString::fromUtf8(hsType.Text());
    PixelFormat ePixel = PixelFormat::Mono8;   // 宿主像素格式
    int nBpp = 1;                              // 每通道字节数
    int nBits = 8;                             // 有效位
    if (strType == QStringLiteral("byte")) {
        ePixel = nCh == 3 ? PixelFormat::Rgb8Planar : PixelFormat::Mono8;
    } else if (strType == QStringLiteral("uint2") && nCh == 1) {
        ePixel = PixelFormat::Mono16;
        nBpp = 2;
        nBits = m_nValidBits16;
    } else {
        reject(QStringLiteral("type:%1:%2").arg(strType).arg(nCh), QStringLiteral("图像类型 %1（%2 通道）不支持").arg(strType).arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    const size_t nPlane = static_cast<size_t>(nW) * static_cast<size_t>(nH) * static_cast<size_t>(nBpp);   // 一个平面的字节数
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->acquire() : nullptr;
    if (!pBlock) {
        m_nPoolStarved.fetch_add(1, std::memory_order_relaxed);   // 池空：下游还拿着帧，丢这一帧
        return false;
    }
    if (nPlane * static_cast<size_t>(nCh) > pBlock->nBytes) {
        m_pPool->release(pBlock);
        reject(QStringLiteral("size:%1x%2x%3").arg(nW).arg(nH).arg(nCh),
               QStringLiteral("%1×%2（%3 通道）比池块大（池按打开时第一帧建）；换图幅要重建相机").arg(nW).arg(nH).arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    for (Hlong c = 0; c < nCh; ++c) std::memcpy(pBlock->pData + static_cast<size_t>(c) * nPlane, pPlanes[c], nPlane);   // R、G、B 平面依次紧排
    RawFrame raw;
    raw.pBlock = pBlock;
    raw.nWidth = static_cast<int>(nW);
    raw.nHeight = static_cast<int>(nH);
    raw.nChannels = static_cast<int>(nCh);
    raw.nFrameId = m_nFrameId.fetch_add(1) + 1;   // 1 起
    const qint64 nNow = foundation::nowUs();
    raw.nTsUs = nNow;                              // 主机单调时钟（取到这一帧的时刻）
    raw.ePixel = ePixel;
    raw.nValidBits = nBits;
    m_nFrames.fetch_add(1, std::memory_order_relaxed);
    m_nLastFrameUs.store(nNow, std::memory_order_relaxed);
    if (m_handler) m_handler(raw);   // 处理器接手这一块（交出去或归还）
    else m_pPool->release(pBlock);   // 没人要：直接归还
    return true;
}

void HalconAcqCamera::grabLoop() {
    const bool bFile = isFileInterface();
    while (!m_bStop.load()) {
        if (bFile && !waitForTurn()) break;   // 文件接口：等节拍 / 等软触发
        // 控制线程在等句柄锁就先让（QMutex 不公平：刚放的锁又被取图线程抢回去，控制线程就要等一整次取图）
        while (m_nCtlWaiting.load() > 0 && !m_bStop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (m_bStop.load()) break;
        HalconCpp::HImage hoImage;
        bool bGot = false;
        int nErr = 0;
        QString strErr;
        {
            QMutexLocker lock(&m_fgMutex);
            if (!m_pFg) break;
            try {
                hoImage = m_pFg->GrabImageAsync(-1.0);   // 不限图龄：触发模式下帧可能在触发后才来
                bGot = true;
            } catch (HalconCpp::HException& e) {
                nErr = static_cast<int>(e.ErrorCode());
                strErr = hText(e);
            }
        }
        if (bGot) { deliver(hoImage); continue; }
        if (nErr == kErrFgTimeout || nErr == kErrFgAborted) continue;   // 没来图 / 被控制线程打断：正常
        if (nErr == kErrFgDevLost) {
            m_bDeviceLost.store(true);   // 交给监视器重连（isConnected 转假）
            reject(QStringLiteral("devlost"), QStringLiteral("设备丢失：%1").arg(strErr));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        // 其它错误（文件接口：这张读不出，下一次读下一张）：计数、同一错误号只警告一次，稍等再取免得空转
        reject(QStringLiteral("err%1").arg(nErr), QStringLiteral("取图出错：%1").arg(strErr));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

}
