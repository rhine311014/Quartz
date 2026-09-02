#include "FrameBuilder.h"
#include <QMutex>
#include <algorithm>
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }
std::vector<foundation::ByteBlockPool*>& registryPools() { static auto* s_pPools = new std::vector<foundation::ByteBlockPool*>; return *s_pPools; }

// 20260903 ZJH HALCON 在图像最后一个引用消失时调它，可能在任何线程；只做归还，不碰 Qt 对象
void clearProc(void* pData) { BlockPoolRegistry::release(pData); }

}

void BlockPoolRegistry::add(foundation::ByteBlockPool* pPool) {
    QMutexLocker locker(&registryMutex());
    registryPools().push_back(pPool);
}

void BlockPoolRegistry::remove(foundation::ByteBlockPool* pPool) {
    QMutexLocker locker(&registryMutex());
    auto& pools = registryPools();
    pools.erase(std::remove(pools.begin(), pools.end(), pPool), pools.end());
}

bool BlockPoolRegistry::release(void* pData) {
    QMutexLocker locker(&registryMutex());
    for (foundation::ByteBlockPool* pPool : registryPools()) {
        if (pPool->owns(pData)) return pPool->release(pPool->fromData(pData));
    }
    return false;
}

abi::FramePtr buildFrame(const RawFrame& raw, const QString& strCamera, abi::TriggerSource source, QString* pErr) {
    if (!raw.pBlock || raw.nWidth <= 0 || raw.nHeight <= 0) {
        if (pErr) *pErr = QStringLiteral("bad raw frame");
        if (raw.pBlock) BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    if (raw.nChannels != 1) {   // 20260903 ZJH S0 只做 8 位单通道；彩色相机 S2 再加 GenImage3Extern
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    // 20260903 ZJH 尺寸守卫（终审 I2）：GenImage1Extern 只拿走裸指针，HALCON 之后按 宽×高×通道 读满整幅图，
    // 块比这小就是越界读——S2 海康路径改分辨率或开 ROI 而池块还是老尺寸时必然踩到，
    // 而 Windows 8 以上堆损坏是直接 __fastfail，既没有异常也没有 dump。宁可在这里丢一帧并说清原因
    const size_t nNeed = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight) * static_cast<size_t>(raw.nChannels);
    if (nNeed > raw.pBlock->nBytes) {
        if (pErr) *pErr = QStringLiteral("block too small: need %1, have %2").arg(nNeed).arg(raw.pBlock->nBytes);
        BlockPoolRegistry::release(raw.pBlock->pData);   // 20260903 ZJH 拒绝也要归还：块不能凭空消失，否则池会一点点漏干
        return nullptr;
    }
    auto pFrame = std::make_shared<abi::Frame>();
    try {
        pFrame->hoImage.GenImage1Extern("byte", static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                        raw.pBlock->pData, reinterpret_cast<void*>(&clearProc));
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    pFrame->nFrameId  = raw.nFrameId;
    pFrame->nTsUs     = raw.nTsUs;
    pFrame->strCamera = strCamera;
    pFrame->source    = source;
    return pFrame;
}

}
