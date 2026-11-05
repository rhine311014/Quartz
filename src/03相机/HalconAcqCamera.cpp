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
    // 20261031 ZJH 拼成「HALCON 错误号：错误文本」
    return QCoreApplication::translate("HalconAcqCamera", "HALCON #%1：%2").arg(static_cast<int>(e.ErrorCode())).arg(QString::fromUtf8(e.ErrorMessage().Text()));
}

// 20260929 ZJH 参数值 → HALCON 元组。方案里的值都存成字符串（CameraSpec::mapFeatures），像整数就给整数、像浮点就给浮点，
// 其余照字符串给；GenICam 的浮点节点收到整数报类型错时，setFeature 再换成浮点重试一次
HalconCpp::HTuple toTuple(const QVariant& v) {
    switch (v.typeId()) {  // 20261031 ZJH 先看值本身的类型
        // 20261031 ZJH 各种整数类型
        case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
            return HalconCpp::HTuple(static_cast<Hlong>(v.toLongLong()));   // 整数节点
        case QMetaType::Double: case QMetaType::Float:                       // 20261031 ZJH 浮点类型
            return HalconCpp::HTuple(v.toDouble());                          // 浮点节点
        case QMetaType::Bool:  // 20261031 ZJH 布尔
            return HalconCpp::HTuple(v.toBool() ? "true" : "false");         // 布尔节点：HALCON 用字符串表示
        default: break;        // 20261031 ZJH 其余（多半是字符串）往下按文本猜
    }
    const QString s = v.toString().trimmed();                   // 20261031 ZJH 去掉首尾空白的文本
    bool bOk = false;          // 20261031 ZJH 转换是否成功
    const qlonglong n = s.toLongLong(&bOk);                     // 20261031 ZJH 先试整数
    if (bOk) return HalconCpp::HTuple(static_cast<Hlong>(n));   // "8000" → 整数
    const double d = s.toDouble(&bOk);  // 20261031 ZJH 再试浮点
    if (bOk) return HalconCpp::HTuple(d);                       // "2.5" → 浮点
    return HalconCpp::HTuple(s.toUtf8().constData());           // 枚举项 / 文本
}

// 20260929 ZJH 元组第 idx 个元素 → QVariant（整数 / 浮点 / 字符串；别的类型转成空）
QVariant elemToVariant(const HalconCpp::HTuple& t, Hlong idx) {
    if (idx >= t.Length()) return QVariant();  // 20261031 ZJH 越界给空
    const HalconCpp::HTupleElement e = t[idx];  // 20261031 ZJH 第 idx 个元素
    switch (e.Type()) {                        // 20261031 ZJH 按元素类型转换
        case HalconCpp::eElementTypeLong:   return QVariant(static_cast<qlonglong>(e.L()));  // 20261031 ZJH 整数
        case HalconCpp::eElementTypeDouble: return QVariant(e.D());  // 20261031 ZJH 浮点
        case HalconCpp::eElementTypeString: return QVariant(QString::fromUtf8(e.S().Text()));  // 20261031 ZJH 字符串（UTF-8）
        default: return QVariant();  // 20261031 ZJH 其余类型给空
    }
}

// 20260929 ZJH 元组元素 → 浮点（整数元素也收）；拿不到数返回 false
bool elemToDouble(const HalconCpp::HTuple& t, Hlong idx, double* pOut) {
    const QVariant v = elemToVariant(t, idx);  // 20261031 ZJH 先转成 QVariant
    bool bOk = false;  // 20261031 ZJH 能否转成数
    const double d = v.toDouble(&bOk);         // 20261031 ZJH 整数或数字串都能转
    if (bOk && pOut) *pOut = d;                // 20261031 ZJH 转成了才写出
    return bOk;        // 20261031 ZJH 拿到数返回真
}

// 20260929 ZJH 布尔 / 开关写法归一：On / true / 1 → On，Off / false / 0 → Off；别的返回空串
QString onOff(const QVariant& v) {
    // 20261031 ZJH 布尔直接映射成 On / Off
    if (v.typeId() == QMetaType::Bool) return v.toBool() ? QStringLiteral("On") : QStringLiteral("Off");
    const QString s = v.toString().trimmed();  // 20261031 ZJH 去掉首尾空白的文本
    // 20261031 ZJH On、1、true（忽略大小写）都算开
    if (s.compare(QStringLiteral("On"), Qt::CaseInsensitive) == 0 || s == QStringLiteral("1") || s.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) return QStringLiteral("On");
    // 20261031 ZJH Off、0、false（忽略大小写）都算关
    if (s.compare(QStringLiteral("Off"), Qt::CaseInsensitive) == 0 || s == QStringLiteral("0") || s.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0) return QStringLiteral("Off");
    return QString();  // 20261031 ZJH 认不出：空串
}

// 20260929 ZJH 触发四键归装配层按工位下发（同 PluginCamera::open 的跳过口径），打开时不重放
bool isTriggerKey(const QString& strName) {
    // 20261031 ZJH 触发模式、触发源、触发边沿、触发延时四个键之一即是
    return strName == QStringLiteral("TriggerMode") || strName == QStringLiteral("TriggerSource") ||
           strName == QStringLiteral("TriggerActivation") || strName == QStringLiteral("TriggerDelay");
}
}  // namespace

// 20260929 ZJH 控制线程拿句柄锁：先举手（取图线程看到就让，QMutex 不公平，不举手就可能一直抢不到），
// 非文件接口再 do_abort_grab 打断挂着的取图（不然要等到取图超时），然后上锁；析构放锁
class HalconAcqCamera::CtlLock {
public:
    // 20261031 ZJH 构造：举手、打断挂着的取图、上锁
    explicit CtlLock(const HalconAcqCamera* pCam) : m_pCam(pCam) {
        m_pCam->m_nCtlWaiting.fetch_add(1);   // 举手
        m_pCam->abortPendingGrab();           // 文件接口里是空操作
        m_pCam->m_fgMutex.lock();             // 20261031 ZJH 等取图线程让出句柄锁
        m_pCam->m_nCtlWaiting.fetch_sub(1);   // 拿到了，放下手
    }
    ~CtlLock() { m_pCam->m_fgMutex.unlock(); }  // 20261031 ZJH 析构：放句柄锁
    CtlLock(const CtlLock&) = delete;           // 20261031 ZJH 禁止拷贝：拷出来会多放一次锁
    CtlLock& operator=(const CtlLock&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上
private:
    const HalconAcqCamera* m_pCam;                // 20261031 ZJH 所属相机
};

// 20261031 ZJH 构造：存配置副本，定文件接口连续模式的节拍
HalconAcqCamera::HalconAcqCamera(const CameraSpec& spec) : m_spec(spec) {
    m_dFps.store(spec.dFps > 0.0 ? spec.dFps : 10.0);   // 文件接口连续模式的节拍；方案没给正数就按 10
}

// 20261031 ZJH 析构：先关相机
HalconAcqCamera::~HalconAcqCamera() {
    close();   // 先停取图线程再关句柄：线程还在用句柄
}

// 20261031 ZJH 是否文件接口（忽略大小写）
bool HalconAcqCamera::isFileInterface() const {
    return m_spec.strInterface.compare(QStringLiteral("File"), Qt::CaseInsensitive) == 0;  // 20261031 ZJH 接口名等于 File
}

// 20261031 ZJH 采集接口的 DLL 在不在：找到返回真，pWhere 说在哪或找过哪
bool HalconAcqCamera::interfaceInstalled(const QString& strInterface, QString* pWhere) {
    // 20260929 ZJH 找的地方：HALCON 的 bin 目录、程序目录、PATH 上的每一个目录（HALCON 本身也是按系统 DLL 搜索路径加载接口的）
    QStringList lstDirs;
    const QString strRoot = qEnvironmentVariable("HALCONROOT");  // 20261031 ZJH HALCON 安装目录
    if (!strRoot.isEmpty()) lstDirs << QDir(strRoot).filePath(QStringLiteral("bin/x64-win64"));  // 20261031 ZJH 设了才找它的 bin 目录
    lstDirs << QCoreApplication::applicationDirPath();           // 20261031 ZJH 再找程序目录
    // 20261031 ZJH 最后按顺序找 PATH 上的每一个目录
    for (const QString& strDir : qEnvironmentVariable("PATH").split(QLatin1Char(';'), Qt::SkipEmptyParts)) lstDirs << strDir;
    // 20261031 ZJH 两种文件名：普通版与 xl 版
    const QStringList lstNames{QStringLiteral("hAcq%1.dll").arg(strInterface), QStringLiteral("hAcq%1xl.dll").arg(strInterface)};
    if (!strInterface.trimmed().isEmpty()) {                     // 20261031 ZJH 接口名为空就不找
        for (const QString& strDir : lstDirs) {                  // 20261031 ZJH 逐个目录
            for (const QString& strName : lstNames) {            // 20261031 ZJH 逐个文件名
                const QString strPath = QDir(strDir).filePath(strName);        // 20261031 ZJH 候选全路径
                if (QFileInfo::exists(strPath)) {                // 20261031 ZJH 文件在
                    if (pWhere) *pWhere = QDir::toNativeSeparators(strPath);   // 找到：说在哪
                    return true;  // 20261031 ZJH 接口已装
                }
            }
        }
    }
    // 没找到：说清找的是哪个文件、在哪几处找过（PATH 太长，只列前两处，其余说「PATH 上各目录」）
    if (pWhere) {
        QStringList lstShow;  // 20261031 ZJH 报文里列出的目录
        // 20261031 ZJH 只列前两处
        for (int i = 0; i < std::min<int>(2, static_cast<int>(lstDirs.size())); ++i) lstShow << QDir::toNativeSeparators(lstDirs[i]);
        // 20261031 ZJH 说清找的文件名与找过的地方
        *pWhere = QCoreApplication::translate("HalconAcqCamera", "%1（找过 %2 与 PATH 上各目录）").arg(lstNames.join(QStringLiteral(" / ")), lstShow.join(QCoreApplication::translate("HalconAcqCamera", "、")));
    }
    return false;  // 20261031 ZJH 接口没装
}

// 20261031 ZJH 列出这个采集接口能看到的设备
QVector<CameraInfo> HalconAcqCamera::enumerate() {
    QVector<CameraInfo> vec;   // 接口列出的设备
    // 文件接口没有设备可列；接口没装不碰 HALCON（缺依赖时系统会弹错误框）
    if (isFileInterface() || !interfaceInstalled(m_spec.strInterface)) return vec;
    try {                      // 20261031 ZJH HALCON 调用失败会抛异常
        HalconCpp::HTuple htList;  // 20261031 ZJH 设备串列表
        // 20261031 ZJH 问接口的设备列表
        HalconCpp::HInfo::InfoFramegrabber(m_spec.strInterface.toUtf8().constData(), "device", &htList);
        for (Hlong i = 0; i < htList.Length(); ++i) {  // 20261031 ZJH 逐个设备串
            const QString strEntry = elemToVariant(htList, i).toString();  // 20261031 ZJH 第 i 个设备串
            if (strEntry.isEmpty()) continue;          // 20261031 ZJH 空串跳过
            // 20260929 ZJH 设备串常是「键:值 | 键:值」的样子（device / unique_name / model ……）；有 device 就取它当打开用的设备名，
            // 其余原样。真机接口装好后按 hAcqGenICamTL.html 核一遍写法
            QString strDevice = strEntry, strModel = strEntry;
            for (const QString& strPart : strEntry.split(QLatin1Char('|'))) {  // 20261031 ZJH 按竖线拆成各段键值
                const qsizetype nColon = strPart.indexOf(QLatin1Char(':'));   // 20260930 ZJH 合 main：与 QString 下标同型
                if (nColon <= 0) continue;  // 20261031 ZJH 不是「键:值」就跳过
                const QString strKey = strPart.left(nColon).trimmed();        // 20261031 ZJH 冒号前是键
                const QString strVal = strPart.mid(nColon + 1).trimmed();     // 20261031 ZJH 冒号后是值
                if (strKey == QStringLiteral("device")) strDevice = strVal;   // 20261031 ZJH 设备名
                else if (strKey == QStringLiteral("model")) strModel = strVal;  // 20261031 ZJH 型号
            }
            CameraInfo ci;              // 20261031 ZJH 这一台的信息
            ci.strBrand = brand();      // 20261031 ZJH 品牌恒为 GenICam
            ci.strSerial = strDevice;   // 打开时当设备名用
            ci.strModel = strModel;     // 20261031 ZJH 型号
            vec << ci;                  // 20261031 ZJH 收进结果
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 枚举失败：记警告，交已列出的部分
        // 20261031 ZJH 记警告：哪个接口枚举失败及原因
        QZ_LOGW("HalconAcqCamera", QStringLiteral("枚举 %1 接口的设备失败：%2").arg(m_spec.strInterface, hText(e)));
    }
    return vec;  // 20261031 ZJH 交出设备列表
}

// 20261031 ZJH 开采集句柄（不建池、不重放参数），失败原因写进 pErr
bool HalconAcqCamera::openHandle(QString* pErr) {
    // 设备名：方案写了 device 用它；没写用 open() 收到的序列号；都没有给接口缺省
    const QString strDevice = !m_spec.strDevice.isEmpty() ? m_spec.strDevice
                            : (!m_strOpenArg.isEmpty() ? m_strOpenArg : QStringLiteral("default"));
    try {  // 20261031 ZJH 打开失败会抛异常
        auto pFg = std::make_unique<HalconCpp::HFramegrabber>();  // 20261031 ZJH 新句柄先放在局部
        // 参数照 open_framegrabber 的缺省：全分辨率（1, 1）、图像区域取整幅（0…）、位深与色彩按接口缺省（-1 / default），不外触发
        pFg->OpenFramegrabber(m_spec.strInterface.toUtf8().constData(), 1, 1, 0, 0, 0, 0, "default", -1, "default", -1.0, "false",
                              m_spec.strCameraType.toUtf8().constData(), strDevice.toUtf8().constData(), 0, -1);
        QMutexLocker lock(&m_fgMutex);  // 20261031 ZJH 持句柄锁换上新句柄
        m_pFg = std::move(pFg);         // 20261031 ZJH 打开成功才交给成员
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 说清接口、相机类型、设备名与 HALCON 原因
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "采集接口 %1 打不开（相机类型 %2，设备 %3）：%4").arg(m_spec.strInterface, m_spec.strCameraType, strDevice, hText(e));
        return false;                   // 20261031 ZJH 打开失败
    }
    return true;                        // 20261031 ZJH 句柄已开
}

// 20261031 ZJH 关采集句柄（不动池）
void HalconAcqCamera::closeHandle() {
    QMutexLocker lock(&m_fgMutex);  // 20261031 ZJH 持句柄锁关
    if (!m_pFg) return;             // 20261031 ZJH 没开着就不用关
    try {  // 20261031 ZJH 关句柄出错只记警告
        m_pFg->CloseFramegrabber();  // 20261031 ZJH 关闭采集句柄
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 关的时候出错
        // 20261031 ZJH 记警告后照常往下
        QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 关采集句柄出错（忽略）：%2").arg(m_spec.strName, hText(e)));
    }
    m_pFg.reset();  // 20261031 ZJH 句柄对象释放
}

// 20261031 ZJH 打开时按顺序重放配置副本里的参数，失败只记警告
void HalconAcqCamera::replayFeatures() {
    for (const QPair<QString, QString>& kv : m_spec.orderedFeatures()) {  // 20261031 ZJH 按固定下发顺序逐条
        if (isTriggerKey(kv.first)) continue;   // 触发四键归装配层按工位下发（同插件相机）
        QString strErr;  // 20261031 ZJH 下发失败的原因
        if (!setFeature(kv.first, kv.second, &strErr))                    // 20261031 ZJH 下发失败只记警告
            QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 打开时下发参数 %2=%3 失败：%4").arg(m_spec.strName, kv.first, kv.second, strErr));
    }
}

// 20261031 ZJH 定一帧要多少字节写进 pBytes，失败原因写进 pErr
bool HalconAcqCamera::probeGeometry(qint64* pBytes, QString* pErr) {
    if (isFileInterface()) {  // 20261031 ZJH 文件接口：探一帧
        // 20260929 ZJH 文件接口开句柄后报不准图幅（文档：image_width 缺省 0），而且一个序列里每张图可以不一样大——
        // 探一帧拿第一张的尺寸与类型，再关了重开：文件接口按序放图，探掉的那张要还回来
        HalconCpp::HImage hoProbe;
        try {  // 20261031 ZJH 读不出图会抛异常
            QMutexLocker lock(&m_fgMutex);  // 20261031 ZJH 持句柄锁取图
            hoProbe = m_pFg->GrabImage();   // 20261031 ZJH 取第一张图
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读不出第一张
            // 20261031 ZJH 说清相机类型（图或目录路径）与 HALCON 原因
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "文件接口读不出第一张图（%1）：%2").arg(m_spec.strCameraType, hText(e));
            return false;                   // 20261031 ZJH 探不出帧大小
        }
        qint64 nBytes = 0;                  // 20261031 ZJH 一帧的字节数
        try {  // 20261031 ZJH 读尺寸失败会抛异常
            Hlong nW = 0, nH = 0;           // 20261031 ZJH 图宽、图高
            hoProbe.GetImageSize(&nW, &nH);  // 20261031 ZJH 读图幅
            const Hlong nCh = hoProbe.CountChannels().L();                    // 20261031 ZJH 通道数
            const QString strType = QString::fromUtf8(hoProbe.GetImageType().S().Text());   // GetImageType 出的是元组
            const qint64 nBpp = strType == QStringLiteral("uint2") ? 2 : 1;   // 其余类型取图时会被拒，这里按 1 字节建池不要紧
            nBytes = static_cast<qint64>(nW) * nH * nCh * nBpp;               // 20261031 ZJH 宽乘高乘通道数乘每像素字节数
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读不出尺寸
            // 20261031 ZJH 说清 HALCON 原因
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "第一张图读不出尺寸：%1").arg(hText(e));
            return false;  // 20261031 ZJH 探不出帧大小
        }
        closeHandle();     // 20261031 ZJH 关掉句柄
        if (!openHandle(pErr)) return false;  // 20261031 ZJH 重开：探掉的那张回到序列开头
        *pBytes = nBytes;                     // 20261031 ZJH 交出帧字节数
        return true;       // 20261031 ZJH 探到了
    }
    // 20260929 ZJH 其余接口：问 image_width / image_height（描述的就是 grab 出来的图），通道看 color_space，位深看 bits_per_channel
    try {
        QMutexLocker lock(&m_fgMutex);  // 20261031 ZJH 持句柄锁问参数
        const Hlong nW = m_pFg->GetFramegrabberParam("image_width").L();  // 20261031 ZJH 图宽
        const Hlong nH = m_pFg->GetFramegrabberParam("image_height").L();  // 20261031 ZJH 图高
        int nCh = 1;   // 通道数
        try {          // 20261031 ZJH 读不出色彩空间就按单通道
            // 20261031 ZJH 接口的色彩空间
            const QString strCs = QString::fromUtf8(m_pFg->GetFramegrabberParam("color_space").S().Text());
            // 20261031 ZJH 彩色类（rgb、yuv、多通道）按 3 通道
            if (strCs == QStringLiteral("rgb") || strCs == QStringLiteral("yuv") || strCs == QStringLiteral("multichannel")) nCh = 3;
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出：保留单通道
        }
        int nBits = 8;   // 位深
        try {            // 20261031 ZJH 读不出位深就按 8 位
            nBits = static_cast<int>(m_pFg->GetFramegrabberParam("bits_per_channel").L());  // 20261031 ZJH 每通道位数
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出：保留 8 位
        }
        if (nBits > 8 && nBits <= 16) m_nValidBits16 = nBits;  // 20261031 ZJH 9 到 16 位：记作 16 位帧的有效位
        if (nW <= 0 || nH <= 0) {  // 20261031 ZJH 报不出有效图幅
            // 20261031 ZJH 说清接口与报出的宽高
            if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "接口 %1 报不出图幅（image_width=%2，image_height=%3）").arg(m_spec.strInterface).arg(nW).arg(nH);
            return false;          // 20261031 ZJH 定不出帧大小
        }
        *pBytes = static_cast<qint64>(nW) * nH * nCh * (nBits > 8 ? 2 : 1);  // 20261031 ZJH 超过 8 位按每通道 2 字节算
        return true;               // 20261031 ZJH 定出了帧大小
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 宽或高问不出
        // 20261031 ZJH 说清接口与 HALCON 原因
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "接口 %1 报不出图幅：%2").arg(m_spec.strInterface, hText(e));
        return false;              // 20261031 ZJH 定不出帧大小
    }
}

// 20261031 ZJH 打开相机：核接口已装、开句柄、复位模拟状态、重放参数、定帧大小、建池
bool HalconAcqCamera::open(const QString& strSerial, QString* pErr) {
    if (m_bOpen.load()) return true;   // 已经开着
    QString strWhere;                  // 20261031 ZJH 接口 DLL 在哪或找过哪
    if (!interfaceInstalled(m_spec.strInterface, &strWhere)) {  // 20261031 ZJH 接口没装：不碰 HALCON
        // 20261031 ZJH 说清缺哪个接口、找过哪里
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "采集接口 %1 没装：%2。通用 GenICam 相机要先装 HALCON 的 GenICamTL 采集接口").arg(m_spec.strInterface, strWhere);
        return false;                  // 20261031 ZJH 打开失败
    }
    m_strOpenArg = strSerial;          // 20261031 ZJH 记下序列号，方案没写 device 时当设备名
    if (!openHandle(pErr)) return false;  // 20261031 ZJH 开句柄，失败原因已写进 pErr
    resetEmulated();    // 文件接口：模拟状态回到缺省，再由下面的重放把方案值与在线改过的值写回（副本是唯一来源）
    replayFeatures();   // 先下发参数：像素格式 / 宽高决定下面的图幅
    qint64 nBytes = 0;  // 20261031 ZJH 一帧的字节数
    if (!probeGeometry(&nBytes, pErr)) {  // 20261031 ZJH 定不出帧大小
        closeHandle();                    // 20261031 ZJH 关掉句柄，不留半开
        return false;                     // 20261031 ZJH 打开失败
    }
    if (!m_pPool) {                       // 20261031 ZJH 还没有池
        // 第一次成功打开才建池；之后 close → open 复用（帧可能还持着池）
        auto pNewPool = std::make_shared<foundation::ByteBlockPool>();
        if (!pNewPool->init(static_cast<size_t>(nBytes), m_spec.nPoolBlocks, pErr)) {  // 20261031 ZJH 按帧大小与块数分配，失败原因写进 pErr
            closeHandle();  // 20261031 ZJH 关掉句柄，不留半开
            return false;   // 20261031 ZJH 打开失败
        }
        m_pPool = std::move(pNewPool);     // 20261031 ZJH 建成才交给成员
        BlockPoolRegistry::add(m_pPool);   // 登记：HALCON 的释放回调要靠它反查回收
    } else if (static_cast<size_t>(nBytes) > m_pPool->stats().nBlockBytes) {  // 20261031 ZJH 已有池但块装不下新图幅
        // 新图幅比已有块大：旧块装不下（越界写）。换图幅要重建相机对象（同插件相机的口径）
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "图幅变大了（每帧 %1 字节，池块 %2 字节）：要重建相机").arg(nBytes).arg(static_cast<qulonglong>(m_pPool->stats().nBlockBytes));
        closeHandle();  // 20261031 ZJH 关掉句柄，不留半开
        return false;   // 20261031 ZJH 打开失败
    }
    m_bDeviceLost.store(false);  // 20261031 ZJH 清掉上一回的设备丢失标记
    m_bOpen.store(true);         // 20261031 ZJH 标记已打开
    return true;                 // 20261031 ZJH 打开成功
}

// 20261031 ZJH 关闭相机：停取图线程、关句柄（池保留）
void HalconAcqCamera::close() {
    stopGrab();       // 先停取图线程：它还在用句柄
    closeHandle();    // 20261031 ZJH 再关句柄
    m_bOpen.store(false);  // 20261031 ZJH 标记已关闭
}

// 20261031 ZJH 文件接口模拟的键：记下了返回 1，值不对返回 -1，不是模拟键返回 0
int HalconAcqCamera::setEmulated(const QString& strName, const QVariant& v, QString* pErr) {
    if (!isFileInterface()) return 0;   // 只有文件接口要模拟
    if (strName == QStringLiteral("TriggerMode")) {  // 20261031 ZJH 触发模式
        const QString s = onOff(v);                  // 20261031 ZJH 归一成 On / Off
        // 20261031 ZJH 认不出就报值不对
        if (s.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "TriggerMode 只认 On / Off：%1").arg(v.toString()); return -1; }
        m_bTriggerMode.store(s == QStringLiteral("On"));  // 20261031 ZJH 记下模拟的触发模式
        { std::lock_guard<std::mutex> lk(m_waitMutex); m_nPendingTriggers = 0; }   // 换模式清掉没用完的触发
        m_cvWake.notify_all();  // 20261031 ZJH 叫醒取图线程按新模式等
        return 1;               // 20261031 ZJH 记下了
    }
    if (strName == QStringLiteral("TriggerSource")) { m_strTriggerSource = v.toString(); return 1; }  // 20261031 ZJH 触发源：只记下，供回读
    // 20261031 ZJH 触发边沿：只记下，供回读
    if (strName == QStringLiteral("TriggerActivation")) { m_strTriggerActivation = v.toString(); return 1; }
    if (strName == QStringLiteral("TriggerDelay")) { m_strTriggerDelay = v.toString(); return 1; }    // 20261031 ZJH 触发延时：只记下，供回读
    if (strName == QStringLiteral("AcquisitionFrameRate")) {  // 20261031 ZJH 帧率：定连续模式的节拍
        bool bOk = false;  // 20261031 ZJH 是否转成了数
        const double d = v.toString().toDouble(&bOk);         // 20261031 ZJH 文本转浮点
        // 20261031 ZJH 不是正数就报值不对
        if (!bOk || d <= 0.0) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "AcquisitionFrameRate 要正数：%1").arg(v.toString()); return -1; }
        m_dFps.store(d);         // 20261031 ZJH 记下新帧率
        m_cvWake.notify_all();   // 取图线程按新节拍重算
        return 1;                // 20261031 ZJH 记下了
    }
    return 0;                    // 20261031 ZJH 不是模拟键：交给接口
}

// 20260929 ZJH 重开按「新接上一台设备」处理：真相机断电重连后回到出厂状态、靠重放补回方案值与在线改过的值；
// 文件接口的模拟状态同理——不复位的话关了再开还留着上一回的值，副本（rememberFeature）就不再是唯一来源（C5a 变异「重开不照副本」照出来的）
void HalconAcqCamera::resetEmulated() {
    m_bTriggerMode.store(false);  // 20261031 ZJH 回到连续模式
    m_dFps.store(m_spec.dFps > 0.0 ? m_spec.dFps : 10.0);  // 20261031 ZJH 帧率回到方案值，没给正数按 10
    m_strTriggerSource = QStringLiteral("Software");       // 20261031 ZJH 触发源回到缺省 Software
    m_strTriggerActivation = QStringLiteral("RisingEdge");  // 20261031 ZJH 触发边沿回到缺省上升沿
    m_strTriggerDelay = QStringLiteral("0");                // 20261031 ZJH 触发延时回到 0
    std::lock_guard<std::mutex> lk(m_waitMutex);            // 20261031 ZJH 持等待锁清触发计数
    m_nPendingTriggers = 0;  // 20261031 ZJH 清掉没用完的软触发
}

// 20261031 ZJH 读文件接口模拟的键：是模拟键就写进 pOut 并返回真
bool HalconAcqCamera::getEmulated(const QString& strName, QVariant* pOut) const {
    if (!isFileInterface()) return false;  // 20261031 ZJH 只有文件接口有模拟键
    // 20261031 ZJH 触发模式
    if (strName == QStringLiteral("TriggerMode")) { *pOut = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off"); return true; }
    if (strName == QStringLiteral("TriggerSource")) { *pOut = m_strTriggerSource; return true; }  // 20261031 ZJH 触发源
    // 20261031 ZJH 触发边沿
    if (strName == QStringLiteral("TriggerActivation")) { *pOut = m_strTriggerActivation; return true; }
    if (strName == QStringLiteral("TriggerDelay")) { *pOut = m_strTriggerDelay; return true; }    // 20261031 ZJH 触发延时
    if (strName == QStringLiteral("AcquisitionFrameRate")) { *pOut = m_dFps.load(); return true; }  // 20261031 ZJH 帧率
    if (strName == QStringLiteral("Model")) { *pOut = m_spec.strInterface; return true; }   // 文件接口没有型号：报接口名
    return false;  // 20261031 ZJH 不是模拟键
}

// 20261031 ZJH 写一个参数：文件接口的模拟键本类记下，其余透传给采集接口
bool HalconAcqCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    const int nEm = setEmulated(strName, v, pErr);  // 20261031 ZJH 先看是不是模拟键
    if (nEm != 0) return nEm > 0;   // 文件接口模拟的键：记下了 / 值不对
    // 20261031 ZJH 没开句柄：写不了
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    CtlLock lock(this);             // 20261031 ZJH 拿句柄锁（先打断挂着的取图）
    const HalconCpp::HTuple htValue = toTuple(v);  // 20261031 ZJH 值转成元组
    try {  // 20261031 ZJH 写不进会抛异常
        m_pFg->SetFramegrabberParam(HalconCpp::HTuple(strName.toUtf8().constData()), htValue);  // 20261031 ZJH 透传给采集接口
        return true;  // 20261031 ZJH 写进了
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 写不进
        // 整数写进浮点节点报类型错：换成浮点再试一次（方案里 "8000" 这种值分不出是整数还是浮点节点）
        if (static_cast<int>(e.ErrorCode()) == kErrFgParType && htValue.Type() == HalconCpp::eTupleTypeLong) {
            try {  // 20261031 ZJH 换成浮点重试
                // 20261031 ZJH 同一个整数按浮点再写一次
                m_pFg->SetFramegrabberParam(HalconCpp::HTuple(strName.toUtf8().constData()), HalconCpp::HTuple(static_cast<double>(htValue.L())));
                return true;  // 20261031 ZJH 重试写进了
            } catch (HalconCpp::HException& e2) {  // 20261031 ZJH 重试也写不进
                // 20261031 ZJH 报重试时的原因
                if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 写不进：%2").arg(strName, hText(e2));
                return false;  // 20261031 ZJH 写失败
            }
        }
        // 20261031 ZJH 报原因
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 写不进：%2").arg(strName, hText(e));
        return false;  // 20261031 ZJH 写失败
    }
}

// 20261031 ZJH 读一个参数：模拟键本类答，其余透传给采集接口
bool HalconAcqCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    QVariant v;  // 20261031 ZJH 模拟键的值
    if (getEmulated(strName, &v)) { if (pOut) *pOut = v; return true; }  // 20261031 ZJH 是模拟键：直接交出
    // 20261031 ZJH 没开句柄：读不了
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    // 型号：GenICam 标准名是 DeviceModelName；读不出就报接口名（型号只是展示用，不该让装配失败）
    const QString strKey = strName == QStringLiteral("Model") ? QStringLiteral("DeviceModelName") : strName;
    CtlLock lock(this);  // 20261031 ZJH 拿句柄锁（先打断挂着的取图）
    try {                // 20261031 ZJH 读不出会抛异常
        const HalconCpp::HTuple ht = m_pFg->GetFramegrabberParam(strKey.toUtf8().constData());  // 20261031 ZJH 透传给采集接口
        if (pOut) *pOut = elemToVariant(ht, 0);  // 20261031 ZJH 只取第一个元素
        return true;     // 20261031 ZJH 读到了
    } catch (HalconCpp::HException& e) {         // 20261031 ZJH 读不出
        // 20261031 ZJH 型号读不出就报接口名，不算失败
        if (strName == QStringLiteral("Model")) { if (pOut) *pOut = m_spec.strInterface; return true; }
        // 20261031 ZJH 报原因
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 读不出：%2").arg(strName, hText(e));
        return false;  // 20261031 ZJH 读失败
    }
}

// 20261031 ZJH 参数描述：读当前值，再问接口的范围、可选值与读写权限
bool HalconAcqCamera::featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置
    if (isFileInterface()) {  // 20261031 ZJH 文件接口：只答本类模拟的两个键
        // 文件接口：只有本类模拟的两个键有描述（设备窗口里能改帧率、看触发模式），其余接口本身没有
        if (strName == QStringLiteral("TriggerMode")) {
            FeatureInfo fi;   // 20261031 ZJH 触发模式的描述
            fi.strType = QStringLiteral("enum");  // 20261031 ZJH 枚举
            fi.lstEntries = {QStringLiteral("Off"), QStringLiteral("On")};  // 20261031 ZJH 两项：关、开
            fi.strValue = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off");  // 20261031 ZJH 当前模拟值
            fi.strAccess = QStringLiteral("rw");  // 20261031 ZJH 可读可写
            *pOut = fi;  // 20261031 ZJH 交出描述
            return true;  // 20261031 ZJH 有描述
        }
        if (strName == QStringLiteral("AcquisitionFrameRate")) {  // 20261031 ZJH 帧率
            FeatureInfo fi;  // 20261031 ZJH 帧率的描述
            fi.strType = QStringLiteral("float");                 // 20261031 ZJH 浮点
            fi.bHasRange = true;  // 20261031 ZJH 有范围
            fi.dMin = 0.1;        // 20261031 ZJH 下限 0.1 帧每秒
            fi.dMax = 1000.0;     // 20261031 ZJH 上限 1000 帧每秒
            fi.strValue = QString::number(m_dFps.load(), 'g', 10);  // 20261031 ZJH 当前模拟帧率
            fi.strAccess = QStringLiteral("rw");                    // 20261031 ZJH 可读可写
            *pOut = fi;           // 20261031 ZJH 交出描述
            return true;          // 20261031 ZJH 有描述
        }
        // 20261031 ZJH 其余键文件接口没有
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "文件接口没有参数 %1").arg(strName);
        return false;             // 20261031 ZJH 没有描述
    }
    // 20261031 ZJH 没开句柄：读不了
    if (!m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    CtlLock lock(this);           // 20261031 ZJH 拿句柄锁（先打断挂着的取图）
    FeatureInfo fi;               // 20261031 ZJH 拼出来的描述
    try {  // 20261031 ZJH 当前值读不出就整体失败
        // 20261031 ZJH 读当前值
        const HalconCpp::HTuple htVal = m_pFg->GetFramegrabberParam(strName.toUtf8().constData());
        const QVariant v = elemToVariant(htVal, 0);  // 20261031 ZJH 第一个元素
        fi.strValue = v.toString();                  // 20261031 ZJH 当前值的文本
        // 20261031 ZJH 按值的类型定参数类型：整数、浮点，其余当字符串
        fi.strType = v.typeId() == QMetaType::LongLong ? QStringLiteral("int")
                   : v.typeId() == QMetaType::Double ? QStringLiteral("float") : QStringLiteral("string");
    } catch (HalconCpp::HException& e) {             // 20261031 ZJH 当前值读不出
        // 20261031 ZJH 报原因
        if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "参数 %1 读不出：%2").arg(strName, hText(e));
        return false;  // 20261031 ZJH 没有描述
    }
    // 20260929 ZJH 附加描述（HALCON 采集接口约定的后缀参数）：_range = [最小, 最大, 步长, 缺省]、_values = 可选值、_access = 读写
    try {
        // 20261031 ZJH 问范围：最小、最大、步长、缺省
        const HalconCpp::HTuple htRange = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_range")).toUtf8().constData());
        double d0 = 0, d1 = 0, d2 = 0;  // 20261031 ZJH 最小、最大、步长
        // 20261031 ZJH 前两个都是数才算有范围
        if (htRange.Length() >= 2 && elemToDouble(htRange, 0, &d0) && elemToDouble(htRange, 1, &d1)) {
            fi.bHasRange = true;        // 20261031 ZJH 有范围
            fi.dMin = d0;               // 20261031 ZJH 最小值
            fi.dMax = d1;               // 20261031 ZJH 最大值
            if (elemToDouble(htRange, 2, &d2) && d2 > 0.0) fi.dInc = d2;  // 20261031 ZJH 给了正的步长才记
        }
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 接口不报范围：留空
    }
    try {  // 20261031 ZJH 再问可选值
        // 20261031 ZJH 问可选值列表
        const HalconCpp::HTuple htValues = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_values")).toUtf8().constData());
        // 20261031 ZJH 逐个收进枚举项
        for (Hlong i = 0; i < htValues.Length(); ++i) fi.lstEntries << elemToVariant(htValues, i).toString();
        // 20261031 ZJH 有可选值的字符串参数按枚举处理
        if (!fi.lstEntries.isEmpty() && fi.strType == QStringLiteral("string")) fi.strType = QStringLiteral("enum");
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 接口不报可选值：留空
    }
    try {  // 20261031 ZJH 再问读写权限
        // 20261031 ZJH 问读写权限
        const HalconCpp::HTuple htAccess = m_pFg->GetFramegrabberParam((strName + QStringLiteral("_access")).toUtf8().constData());
        fi.strAccess = elemToVariant(htAccess, 0).toString();  // 20261031 ZJH 如 rw、ro
    } catch (HalconCpp::HException&) {         // 20261031 ZJH 接口不报读写
        fi.strAccess = QStringLiteral("rw");   // 接口不报读写：当可写，写不进 setFeature 自己会报
    }
    *pOut = fi;  // 20261031 ZJH 交出描述
    return true;  // 20261031 ZJH 有描述
}

// 20261031 ZJH 在线改参成功后记进配置副本
void HalconAcqCamera::rememberFeature(const QString& strName, const QString& strValue) {
    m_spec.mapFeatures.insert(strName, strValue);   // 重开照副本重放（控制线程，与 setFeature 同一条线程契约）
}

// 20261031 ZJH 运行计数（原子量，任意线程可读）
bool HalconAcqCamera::runCounters(CameraRunCounters* pOut) const {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置
    pOut->nFrames = m_nFrames.load(std::memory_order_relaxed);    // 20261031 ZJH 交出的帧数
    pOut->nLostPacket = 0;                                        // 采集接口不报丢包
    pOut->nPoolStarved = m_nPoolStarved.load(std::memory_order_relaxed);  // 20261031 ZJH 取不到池块而丢的帧
    pOut->nSpscDropped = 0;                                       // 没有宿主队列：取图线程直接交给处理器
    pOut->nLastFrameUs = m_nLastFrameUs.load(std::memory_order_relaxed);  // 20261031 ZJH 最近一帧的主机时刻
    return true;  // 20261031 ZJH 本相机提供运行计数
}

// 20261031 ZJH 连着没有：打开着且取图没报设备丢失
bool HalconAcqCamera::isConnected() const {
    return m_bOpen.load() && !m_bDeviceLost.load();  // 20261031 ZJH 两条都满足才算连着
}

// 20261031 ZJH 打断挂着的取图（非文件接口、正在取流时）
void HalconAcqCamera::abortPendingGrab() const {
    if (isFileInterface() || !m_pFg || !m_bGrabbing.load()) return;   // 文件接口取图是读盘，很快，不用打断
    try {  // 20261031 ZJH 接口不支持打断会抛异常
        m_pFg->SetFramegrabberParam("do_abort_grab", "true");   // HALCON 文档：这一个参数可从别的线程调
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 不支持：忽略
        // 接口不支持打断：那就等这次取图超时（startGrab 把超时设成了 1 s）
    }
}

// 20261031 ZJH 开始取流：设好处理器与取图超时，起取图线程
bool HalconAcqCamera::startGrab(FrameHandler handler, QString* pErr) {
    // 20261031 ZJH 没打开：不能取流
    if (!m_bOpen.load() || !m_pFg) { if (pErr) *pErr = QCoreApplication::translate("HalconAcqCamera", "相机没打开"); return false; }
    if (m_thread.joinable()) stopGrab();   // 已在取：换处理器重起
    m_handler = std::move(handler);        // 20261031 ZJH 处理器交给取图线程，线程里只读
    m_bStop.store(false);                  // 20261031 ZJH 清掉上一回的停止请求
    { std::lock_guard<std::mutex> lk(m_waitMutex); m_nPendingTriggers = 0; }  // 20261031 ZJH 清掉上一回没用完的软触发
    m_nNextDueUs = 0;                      // 20261031 ZJH 节拍从第一帧重新起算
    if (!isFileInterface()) {              // 20261031 ZJH 真相机：缩短取图超时
        // 取图超时设成 1 s（HALCON 缺省 5 s）：停流、改参最坏等这么久；设不进不要紧
        try {
            QMutexLocker lock(&m_fgMutex);  // 20261031 ZJH 持句柄锁改参数
            // 20261031 ZJH 取图超时设成 1000 毫秒
            m_pFg->SetFramegrabberParam(HalconCpp::HTuple("grab_timeout"), HalconCpp::HTuple(static_cast<Hlong>(1000)));
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 设不进：沿用接口缺省
        }
    }
    m_bGrabbing.store(true);  // 20261031 ZJH 标记正在取流（软触发据此放行）
    // 20261021 ZJH HC13-P4（设计 R4-2）：取图线程是裸 std::thread——原来既没装崩溃守卫、也没有顶层兜底：逃出 grabLoop 的异常（处理器里的 bad_alloc、
    // HALCON 之外的意外）到线程顶层就是 __fastfail，没有 dump 也没有遗言（CrashGuard.h 说的那种）。现在入口第一句装守卫（MSVC 的 set_terminate 按线程生效），
    // 循环外包一层：逃出来的记 Fatal、把连接转成断开（交监视器重连），线程正常退出
    m_thread = std::thread([this] {
        foundation::CrashGuard::installForCurrentThread();   // 20261021 ZJH 本线程的崩溃守卫
        try {  // 20261031 ZJH 兜住逃出取图循环的异常
            grabLoop();  // 20261031 ZJH 取图循环，有停止请求或句柄已关才返回
        } catch (...) {  // 20261031 ZJH 任何异常：记致命日志、转断开
            // 20261031 ZJH 记致命日志：哪台相机、异常说明
            QZ_LOGF("HalconAcqCamera", QStringLiteral("相机 %1 取图线程异常退出：%2（转断开、交监视器重连）")
                                           .arg(m_spec.strName, foundation::CrashGuard::describeException(std::current_exception())));
            m_bDeviceLost.store(true);   // 20261021 ZJH isConnected 转假：监视器按掉线重连
        }
    });
    return true;  // 20261031 ZJH 取图线程已起
}

// 20261031 ZJH 停止取流：置停止标志、叫醒并打断取图，等取图线程退出
void HalconAcqCamera::stopGrab() {
    if (!m_thread.joinable()) { m_bGrabbing.store(false); return; }  // 20261031 ZJH 没有取图线程：只清标志
    m_bStop.store(true);  // 20261031 ZJH 请取图线程退出
    { std::lock_guard<std::mutex> lk(m_waitMutex); }   // 与 waitForTurn 的判断同步，再叫醒
    m_cvWake.notify_all();  // 20261031 ZJH 叫醒在等节拍或等软触发的取图线程
    abortPendingGrab();   // 非文件接口：把挂着的取图打断
    m_thread.join();      // 20261031 ZJH 等取图线程退出
    m_bGrabbing.store(false);  // 20261031 ZJH 标记不在取流
    m_handler = nullptr;       // 20261031 ZJH 线程已退，放掉处理器
}

// 20261031 ZJH 软触发：文件接口放一帧，真相机执行 TriggerSoftware 命令
bool HalconAcqCamera::softTrigger() {
    if (!m_bGrabbing.load()) return false;   // 没在取流：不是错误，返回假（ICamera 约定）
    if (isFileInterface()) {                        // 20261031 ZJH 文件接口：模拟
        if (!m_bTriggerMode.load()) return false;   // 连续模式下软触发没有意义
        { std::lock_guard<std::mutex> lk(m_waitMutex); ++m_nPendingTriggers; }  // 20261031 ZJH 记一次待用的软触发
        m_cvWake.notify_all();                      // 20261031 ZJH 叫醒取图线程放这一帧
        return true;  // 20261031 ZJH 触发成功
    }
    // 真相机：执行 GenICam 命令节点 TriggerSoftware（写任意值即执行）。接口装好后按 hAcqGenICamTL.html 核写法
    CtlLock lock(this);
    try {  // 20261031 ZJH 执行失败会抛异常
        // 20261031 ZJH 写 1 即执行命令节点
        m_pFg->SetFramegrabberParam(HalconCpp::HTuple("TriggerSoftware"), HalconCpp::HTuple(static_cast<Hlong>(1)));
        return true;  // 20261031 ZJH 触发成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 执行失败
        // 20261031 ZJH 记警告：哪台相机、原因
        QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 软触发失败：%2").arg(m_spec.strName, hText(e)));
        return false;  // 20261031 ZJH 触发失败
    }
}

// 20261031 ZJH 文件接口：连续模式按帧率等，触发模式等软触发，返回假表示该退出了
bool HalconAcqCamera::waitForTurn() {
    std::unique_lock<std::mutex> lk(m_waitMutex);  // 20261031 ZJH 整段持等待锁（等待时自动放开）
    while (!m_bStop.load()) {                      // 20261031 ZJH 没有停止请求就一直等
        if (m_bTriggerMode.load()) {               // 20261031 ZJH 触发模式：等软触发
            if (m_nPendingTriggers > 0) { --m_nPendingTriggers; return true; }   // 用掉一次软触发
            m_cvWake.wait_for(lk, std::chrono::milliseconds(50));               // 醒来重看：模式可能切回连续
            continue;
        }
        // 连续模式：按帧率定节拍。落后超过一个周期就从现在重新起算（不补发积压的帧）
        const qint64 nPeriodUs = static_cast<qint64>(1'000'000.0 / std::max(0.1, m_dFps.load()));
        const qint64 nNow = foundation::nowUs();  // 20261031 ZJH 当前主机时刻
        if (nNow >= m_nNextDueUs) {               // 20261031 ZJH 到点了
            // 20261031 ZJH 首帧或落后超过一个周期就从现在起算，否则沿原节拍顺延一个周期
            m_nNextDueUs = (m_nNextDueUs == 0 || nNow - m_nNextDueUs > nPeriodUs) ? nNow + nPeriodUs : m_nNextDueUs + nPeriodUs;
            return true;  // 20261031 ZJH 该取一帧了
        }
        const qint64 nWaitUs = std::min<qint64>(m_nNextDueUs - nNow, 50'000);   // 最多睡 50 ms 就醒来重看（停流 / 换模式要快响应）
        m_cvWake.wait_for(lk, std::chrono::microseconds(nWaitUs));              // 20261031 ZJH 睡到点或被叫醒
    }
    return false;  // 20261031 ZJH 有停止请求：该退出了
}

// 20261031 ZJH 丢一帧：计数，同一原因只警告一次
void HalconAcqCamera::reject(const QString& strKey, const QString& strText) {
    m_nRejected.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 丢帧数加一
    if (m_setWarned.contains(strKey)) return;   // 同一原因只警告一次
    m_setWarned.insert(strKey);                 // 20261031 ZJH 记下这个原因已警告过
    // 20261031 ZJH 记警告：哪台相机、丢帧原因
    QZ_LOGW("HalconAcqCamera", QStringLiteral("相机 %1 丢帧：%2（同一原因只提示这一次）").arg(m_spec.strName, strText));
}

// 20261031 ZJH 把取到的图拷进池块，组 RawFrame 交给处理器，丢帧返回假
bool HalconAcqCamera::deliver(const HalconCpp::HImage& hoImage) {
    Hlong nW = 0, nH = 0;  // 20261031 ZJH 图宽、图高
    Hlong nCh = 0;         // 20261031 ZJH 通道数
    HalconCpp::HString hsType;  // 20261031 ZJH 像素类型（如 byte、uint2）
    void* pPlanes[3] = {nullptr, nullptr, nullptr};  // 20261031 ZJH 各通道的像素指针（最多 3 个）
    try {                       // 20261031 ZJH 取像素指针失败会抛异常
        nCh = hoImage.CountChannels().L();           // 20261031 ZJH 通道数
        if (nCh == 1) {         // 20261031 ZJH 单通道
            pPlanes[0] = hoImage.GetImagePointer1(&hsType, &nW, &nH);  // 20261031 ZJH 取唯一平面的指针、类型与图幅
        } else if (nCh == 3) {  // 20261031 ZJH 三通道
            hoImage.GetImagePointer3(&pPlanes[0], &pPlanes[1], &pPlanes[2], &hsType, &nW, &nH);          // 20261031 ZJH 取三个平面的指针、类型与图幅
        } else {  // 20261031 ZJH 其余通道数不支持
            reject(QStringLiteral("ch%1").arg(nCh), QStringLiteral("%1 通道的图不支持（只收单通道与三通道）").arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            return false;  // 20261031 ZJH 丢这一帧
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 取不到像素指针
        reject(QStringLiteral("ptr"), QStringLiteral("取不到像素指针：%1").arg(hText(e)));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 丢这一帧
    }
    const QString strType = QString::fromUtf8(hsType.Text());                        // 20261031 ZJH 像素类型转成 QString
    PixelFormat ePixel = PixelFormat::Mono8;   // 宿主像素格式
    int nBpp = 1;                              // 每通道字节数
    int nBits = 8;                             // 有效位
    if (strType == QStringLiteral("byte")) {   // 20261031 ZJH 8 位
        ePixel = nCh == 3 ? PixelFormat::Rgb8Planar : PixelFormat::Mono8;  // 20261031 ZJH 三通道为 RGB 平面，单通道为 Mono8
    } else if (strType == QStringLiteral("uint2") && nCh == 1) {           // 20261031 ZJH 16 位单通道
        ePixel = PixelFormat::Mono16;          // 20261031 ZJH Mono16
        nBpp = 2;  // 20261031 ZJH 每像素 2 字节
        nBits = m_nValidBits16;                // 20261031 ZJH 有效位按接口报的位深
    } else {       // 20261031 ZJH 其余类型不支持
        reject(QStringLiteral("type:%1:%2").arg(strType).arg(nCh), QStringLiteral("图像类型 %1（%2 通道）不支持").arg(strType).arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 丢这一帧
    }
    const size_t nPlane = static_cast<size_t>(nW) * static_cast<size_t>(nH) * static_cast<size_t>(nBpp);   // 一个平面的字节数
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->acquire() : nullptr;  // 20261031 ZJH 借一块池内存
    if (!pBlock) {  // 20261031 ZJH 池空
        m_nPoolStarved.fetch_add(1, std::memory_order_relaxed);   // 池空：下游还拿着帧，丢这一帧
        return false;  // 20261031 ZJH 丢这一帧
    }
    if (nPlane * static_cast<size_t>(nCh) > pBlock->nBytes) {     // 20261031 ZJH 块装不下这一帧
        m_pPool->release(pBlock);  // 20261031 ZJH 先把块还回去
        // 20261031 ZJH 按图幅记一个丢帧原因
        reject(QStringLiteral("size:%1x%2x%3").arg(nW).arg(nH).arg(nCh),
               QStringLiteral("%1×%2（%3 通道）比池块大（池按打开时第一帧建）；换图幅要重建相机").arg(nW).arg(nH).arg(nCh));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;              // 20261031 ZJH 丢这一帧
    }
    for (Hlong c = 0; c < nCh; ++c) std::memcpy(pBlock->pData + static_cast<size_t>(c) * nPlane, pPlanes[c], nPlane);   // R、G、B 平面依次紧排
    RawFrame raw;                  // 20261031 ZJH 交给处理器的一帧
    raw.pBlock = pBlock;           // 20261031 ZJH 装像素的池块
    raw.nWidth = static_cast<int>(nW);            // 20261031 ZJH 图宽
    raw.nHeight = static_cast<int>(nH);           // 20261031 ZJH 图高
    raw.nChannels = static_cast<int>(nCh);        // 20261031 ZJH 通道数
    raw.nFrameId = m_nFrameId.fetch_add(1) + 1;   // 1 起
    const qint64 nNow = foundation::nowUs();       // 20261031 ZJH 取到这一帧的主机时刻
    raw.nTsUs = nNow;                              // 主机单调时钟（取到这一帧的时刻）
    raw.ePixel = ePixel;  // 20261031 ZJH 宿主像素格式
    raw.nValidBits = nBits;                        // 20261031 ZJH 有效位
    m_nFrames.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 交出的帧数加一
    m_nLastFrameUs.store(nNow, std::memory_order_relaxed);  // 20261031 ZJH 记最近一帧的时刻（掉线判据用）
    if (m_handler) m_handler(raw);   // 处理器接手这一块（交出去或归还）
    else m_pPool->release(pBlock);   // 没人要：直接归还
    return true;                     // 20261031 ZJH 这一帧已处理：交给了处理器或已归还
}

// 20261031 ZJH 取图循环（取图线程上）：取到就交出，按错误号分正常、设备丢失与其它错误
void HalconAcqCamera::grabLoop() {
    const bool bFile = isFileInterface();     // 20261031 ZJH 是否文件接口（循环里不变）
    while (!m_bStop.load()) {                 // 20261031 ZJH 没有停止请求就一直取
        if (bFile && !waitForTurn()) break;   // 文件接口：等节拍 / 等软触发
        // 控制线程在等句柄锁就先让（QMutex 不公平：刚放的锁又被取图线程抢回去，控制线程就要等一整次取图）
        while (m_nCtlWaiting.load() > 0 && !m_bStop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (m_bStop.load()) break;            // 20261031 ZJH 让完锁发现要停了
        HalconCpp::HImage hoImage;            // 20261031 ZJH 这一次取到的图
        bool bGot = false;                    // 20261031 ZJH 取到没有
        int nErr = 0;  // 20261031 ZJH 取图失败时的错误号
        QString strErr;                       // 20261031 ZJH 取图失败时的说明
        {
            QMutexLocker lock(&m_fgMutex);    // 20261031 ZJH 取图期间持句柄锁
            if (!m_pFg) break;                // 20261031 ZJH 句柄已关：退出循环
            try {  // 20261031 ZJH 取图失败会抛异常
                hoImage = m_pFg->GrabImageAsync(-1.0);   // 不限图龄：触发模式下帧可能在触发后才来
                bGot = true;                  // 20261031 ZJH 取到了
            } catch (HalconCpp::HException& e) {         // 20261031 ZJH 取图失败：记下错误号与说明，锁外再处理
                nErr = static_cast<int>(e.ErrorCode());  // 20261031 ZJH 错误号
                strErr = hText(e);                       // 20261031 ZJH 说明
            }
        }
        if (bGot) { deliver(hoImage); continue; }                       // 20261031 ZJH 取到就交出，接着取下一张
        if (nErr == kErrFgTimeout || nErr == kErrFgAborted) continue;   // 没来图 / 被控制线程打断：正常
        if (nErr == kErrFgDevLost) {     // 20261031 ZJH 设备丢失
            m_bDeviceLost.store(true);   // 交给监视器重连（isConnected 转假）
            reject(QStringLiteral("devlost"), QStringLiteral("设备丢失：%1").arg(strErr));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            std::this_thread::sleep_for(std::chrono::milliseconds(100));                // 20261031 ZJH 稍等再试，免得空转
            continue;
        }
        // 其它错误（文件接口：这张读不出，下一次读下一张）：计数、同一错误号只警告一次，稍等再取免得空转
        reject(QStringLiteral("err%1").arg(nErr), QStringLiteral("取图出错：%1").arg(strErr));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        std::this_thread::sleep_for(std::chrono::milliseconds(20));  // 20261031 ZJH 稍等再取，免得空转
    }
}

}
