#include "FrameBuilder.h"
#include <QMutex>
#include <algorithm>
#include <unordered_map>   // 20260929 ZJH M9 C3：块引用计数
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }
std::vector<std::weak_ptr<foundation::ByteBlockPool>>& registryPools() {
    static auto* s_pPools = new std::vector<std::weak_ptr<foundation::ByteBlockPool>>;
    return *s_pPools;
}

// 20260929 ZJH M9 C3：多通道共用的块的剩余引用数（键 = 块首地址 ByteBlock::pData）；与池表同一把锁
std::unordered_map<const void*, int>& registryRefs() {
    static auto* s_pRefs = new std::unordered_map<const void*, int>;
    return *s_pRefs;
}

// 20260903 ZJH 锁内调用：剔除已经析构的池
void pruneLocked() {
    auto& pools = registryPools();
    pools.erase(std::remove_if(pools.begin(), pools.end(), [](const std::weak_ptr<foundation::ByteBlockPool>& w) { return w.expired(); }), pools.end());
}

// 20260903 ZJH HALCON 在图像最后一个引用消失时调它，可能在任何线程；只做归还，不碰 Qt 对象
void clearProc(void* pData) { BlockPoolRegistry::release(pData); }

}

void BlockPoolRegistry::add(const std::shared_ptr<foundation::ByteBlockPool>& pPool) {
    if (!pPool) return;
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    registryPools().push_back(pPool);
}

bool BlockPoolRegistry::release(void* pData) {
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    for (const auto& w : registryPools()) {
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) {
            foundation::ByteBlock* pBlock = p->fromData(pData);
            // 20260929 ZJH M9 C3：登记过引用数的块（RGB 平面，三个通道指针各指块内一处）数到 0 才归还
            if (pBlock) {
                auto& refs = registryRefs();
                const auto it = refs.find(pBlock->pData);
                if (it != refs.end()) {
                    if (--it->second > 0) return true;   // 还有通道在用：这一次只减计数
                    refs.erase(it);
                }
            }
            return p->release(pBlock);
        }
    }
    return false;
}

void BlockPoolRegistry::retain(void* pData, int nRefs) {
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    for (const auto& w : registryPools()) {
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) {
            if (foundation::ByteBlock* pBlock = p->fromData(pData)) {
                if (nRefs > 1) registryRefs()[pBlock->pData] = nRefs;   // 引用数按块首地址记
                else registryRefs().erase(pBlock->pData);                // 1 = 普通块：不留记录
            }
            return;
        }
    }
}

int BlockPoolRegistry::liveCount() {
    QMutexLocker locker(&registryMutex());
    pruneLocked();
    return static_cast<int>(registryPools().size());
}

abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr,
                         quint64 nPartNo) {
    if (!raw.pBlock || raw.nWidth <= 0 || raw.nHeight <= 0 || !pPool) {
        if (pErr) *pErr = QStringLiteral("bad raw frame");
        if (raw.pBlock) BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    // 20260929 ZJH M9 C3（裁定 M9-c / M9-d）：按像素格式定每像素字节数、平面数与 HALCON 图像类型。
    // 原来只收 8 位单通道且不看格式——插件交来 16 位数据会被静默建成 byte 图（像素值全错、不报错）
    size_t      nBpp    = 1;        // 每通道每像素字节数
    int         nPlanes = 1;        // 平面数（= 通道数）
    const char* szType  = "byte";   // HALCON 图像类型
    switch (raw.ePixel) {
    case PixelFormat::Mono8:      break;
    case PixelFormat::Mono16:     nBpp = 2; szType = "uint2"; break;   // 16 位容器、低位对齐（Mono10 / 12 / 16）
    case PixelFormat::Rgb8Planar: nPlanes = 3; break;                  // R、G、B 三个平面依次紧排
    default:
        if (pErr) *pErr = QStringLiteral("unsupported pixel format");
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    if (raw.nChannels != nPlanes) {   // 20260903 ZJH 原「S0 只做 8 位单通道」；C3 起按格式核对：单通道格式只收 1、RGB 平面只收 3
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    const size_t nPlaneBytes = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight) * nBpp;   // 一个平面的字节数
    const size_t nNeed = nPlaneBytes * static_cast<size_t>(nPlanes);
    if (nNeed > raw.pBlock->nBytes) {   // 20260903 ZJH 块比图小：越界读会走 __fastfail 连 dump 都没有，这里先拦
        if (pErr) *pErr = QStringLiteral("block too small: need %1, have %2").arg(nNeed).arg(raw.pBlock->nBytes);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    auto pFrame = std::make_shared<abi::Frame>();
    try {
        if (nPlanes == 1) {
            pFrame->hoImage.GenImage1Extern(szType, static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                            raw.pBlock->pData, reinterpret_cast<void*>(&clearProc));
        } else {
            // 20260929 ZJH M9 C3：三个平面在同一块里——HALCON 每个通道各调一次释放回调，先登记 3 个引用，数到 0 才真归还
            BlockPoolRegistry::retain(raw.pBlock->pData, nPlanes);
            quint8* pBase = raw.pBlock->pData;
            pFrame->hoImage.GenImage3Extern(szType, static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                            pBase, pBase + nPlaneBytes, pBase + 2 * nPlaneBytes, reinterpret_cast<void*>(&clearProc));
        }
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        if (nPlanes > 1) BlockPoolRegistry::retain(raw.pBlock->pData, 1);   // 没建成：引用数退回 1，下面这一次就真归还
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    pFrame->nFrameId   = raw.nFrameId;
    pFrame->nPartNo    = raw.nPartNo;   // 20260903 ZJH S1 文件夹回放：件号随 RawFrame 带进 Frame，合成图/真相机仍为 0
    pFrame->nTsUs      = raw.nTsUs;
    pFrame->nDeviceTsUs = raw.nDeviceTsUs;   // 20260929 ZJH M9 C2：相机自己的时间戳随帧带着（不拿来算帧龄）
    pFrame->strCamera  = strCamera;
    pFrame->source     = source;
    // 20260914 ZJH HC9：0 表示「未知」（Frame.h 的约定），与不传这个参数时完全一样。
    // 硬触发的从机由 PartSequencer 给出非 0 值，那是它与主机对齐件号的唯一落点
    // 20260929 ZJH ③ 复查顺带核实：参数**无条件**覆盖上面 RawFrame 带来的件号——要保留回放件号，调用方把 raw.nPartNo 传进来
    // （SolutionAssembler 非从机时就这么做）
    pFrame->nPartNo    = nPartNo;
    pFrame->pKeepAlive = pPool;   // 20260903 ZJH 帧活着池就不会死；相机先析构也没事
    return pFrame;
}

}

namespace quartz::vision {
abi::FramePtr buildFrameGroup(const std::vector<abi::FramePtr>& vecFrames, QString* pErr) {
    if (vecFrames.empty()) { if (pErr) *pErr = QStringLiteral("帧组一帧都没有"); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    try {
        Hlong nW0 = 0, nH0 = 0;       // 第一帧的尺寸
        QString strType0;             // 第一帧的像素类型
        HalconCpp::HImage hoArray;    // N 帧的图像数组（ConcatObj 攒起来，再合成多通道）
        for (size_t i = 0; i < vecFrames.size(); ++i) {
            const abi::FramePtr& p = vecFrames[i];
            if (!p) { if (pErr) *pErr = QStringLiteral("帧组第 %1 帧为空").arg(i + 1); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            const Hlong nCh = p->hoImage.CountChannels().L();
            if (nCh != 1) { if (pErr) *pErr = QStringLiteral("帧组第 %1 帧是 %2 通道：帧组只收单通道帧").arg(i + 1).arg(nCh); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            Hlong nW = 0, nH = 0;
            p->hoImage.GetImageSize(&nW, &nH);
            const QString strType = QString::fromUtf8(p->hoImage.GetImageType().S().Text());
            if (i == 0) {
                nW0 = nW; nH0 = nH; strType0 = strType;
            } else if (nW != nW0 || nH != nH0 || strType != strType0) {
                if (pErr) *pErr = QStringLiteral("帧组第 %1 帧 %2×%3 %4 与第 1 帧 %5×%6 %7 不一样（多帧采集的每一步必须同图幅、同像素格式）")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                                      .arg(i + 1).arg(nW).arg(nH).arg(strType).arg(nW0).arg(nH0).arg(strType0);
                return nullptr;
            }
            hoArray = (i == 0) ? p->hoImage : hoArray.ConcatObj(p->hoImage);
        }
        // 合成 N 通道后拷一份：ChannelsToImage 只是把各帧的像素矩阵拼成一个对象（还引用着各自的池块），不拷的话组帧会一直钉着 N 块
        const HalconCpp::HImage hoGroup = hoArray.ChannelsToImage().CopyImage();
        auto pGroup = std::make_shared<abi::Frame>();
        const abi::Frame& first = *vecFrames.front();
        pGroup->nFrameId = first.nFrameId;       // 身份、时刻、件号、相机、触发来源都取第一帧
        pGroup->nTsUs = first.nTsUs;
        pGroup->nPartNo = first.nPartNo;
        pGroup->strCamera = first.strCamera;
        pGroup->source = first.source;
        pGroup->nDeviceTsUs = first.nDeviceTsUs;
        pGroup->hoImage = hoGroup;               // HALCON 自有内存：pKeepAlive 留空，不保活任何池
        pGroup->nGroupFrames = static_cast<int>(vecFrames.size());
        return pGroup;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QStringLiteral("拼帧组失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return nullptr;
    }
}
}
