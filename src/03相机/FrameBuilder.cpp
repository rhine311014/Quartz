#include "FrameBuilder.h"
#include <QMutex>
#include <algorithm>
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }
std::vector<std::weak_ptr<foundation::ByteBlockPool>>& registryPools() {
    static auto* s_pPools = new std::vector<std::weak_ptr<foundation::ByteBlockPool>>;
    return *s_pPools;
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
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) return p->release(p->fromData(pData));
    }
    return false;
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
    if (raw.nChannels != 1) {   // 20260903 ZJH S0 只做 8 位单通道；彩色相机 S2 再加 GenImage3Extern
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);
        BlockPoolRegistry::release(raw.pBlock->pData);
        return nullptr;
    }
    const size_t nNeed = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight) * static_cast<size_t>(raw.nChannels);
    if (nNeed > raw.pBlock->nBytes) {   // 20260903 ZJH 块比图小：越界读会走 __fastfail 连 dump 都没有，这里先拦
        if (pErr) *pErr = QStringLiteral("block too small: need %1, have %2").arg(nNeed).arg(raw.pBlock->nBytes);
        BlockPoolRegistry::release(raw.pBlock->pData);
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
