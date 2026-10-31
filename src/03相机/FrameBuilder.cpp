#include "FrameBuilder.h"
#include <QMutex>
#include <algorithm>
#include <unordered_map>   // 20260929 ZJH M9 C3：块引用计数
#include <vector>

namespace quartz::vision {
namespace {

QMutex& registryMutex() { static QMutex* s_pMutex = new QMutex; return *s_pMutex; }  // 20261031 ZJH 登记表的锁：new 出来永不析构，进程退出阶段也可用
// 20261031 ZJH 登记过的池（只持弱引用，不延长池的寿命）
std::vector<std::weak_ptr<foundation::ByteBlockPool>>& registryPools() {
    static auto* s_pPools = new std::vector<std::weak_ptr<foundation::ByteBlockPool>>;  // 20261031 ZJH 同样 new 出来永不析构
    return *s_pPools;  // 20261031 ZJH 交出登记表的引用
}

// 20260929 ZJH M9 C3：多通道共用的块的剩余引用数（键 = 块首地址 ByteBlock::pData）；与池表同一把锁
std::unordered_map<const void*, int>& registryRefs() {
    static auto* s_pRefs = new std::unordered_map<const void*, int>;  // 20261031 ZJH 同样 new 出来永不析构
    return *s_pRefs;  // 20261031 ZJH 交出引用数表
}

// 20260903 ZJH 锁内调用：剔除已经析构的池
void pruneLocked() {
    auto& pools = registryPools();  // 20261031 ZJH 池登记表
    // 20261031 ZJH 删掉弱引用已失效（池已析构）的项
    pools.erase(std::remove_if(pools.begin(), pools.end(), [](const std::weak_ptr<foundation::ByteBlockPool>& w) { return w.expired(); }), pools.end());
}

// 20260903 ZJH HALCON 在图像最后一个引用消失时调它，可能在任何线程；只做归还，不碰 Qt 对象
void clearProc(void* pData) { BlockPoolRegistry::release(pData); }

}

// 20261031 ZJH 登记一个池：之后它的块才能被释放回调反查到
void BlockPoolRegistry::add(const std::shared_ptr<foundation::ByteBlockPool>& pPool) {
    if (!pPool) return;  // 20261031 ZJH 空池不登记
    QMutexLocker locker(&registryMutex());  // 20261031 ZJH 整段持登记表的锁
    pruneLocked();       // 20261031 ZJH 顺手剔除已死的池
    registryPools().push_back(pPool);       // 20261031 ZJH 存成弱引用，不延长池的寿命
}

// 20261031 ZJH 按像素指针找到拥有它的活池并归还，找不到返回假
bool BlockPoolRegistry::release(void* pData) {
    QMutexLocker locker(&registryMutex());  // 20261031 ZJH 整段持登记表的锁
    pruneLocked();  // 20261031 ZJH 先剔除已死的池
    for (const auto& w : registryPools()) {  // 20261031 ZJH 逐个池问是不是它的块
        // 20261031 ZJH 池还活着且这块内存属于它
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) {
            foundation::ByteBlock* pBlock = p->fromData(pData);  // 20261031 ZJH 由像素指针反查块描述符
            // 20260929 ZJH M9 C3：登记过引用数的块（RGB 平面，三个通道指针各指块内一处）数到 0 才归还
            if (pBlock) {
                auto& refs = registryRefs();             // 20261031 ZJH 多通道共用块的引用数表
                const auto it = refs.find(pBlock->pData);  // 20261031 ZJH 按块首地址查有没有登记引用数
                if (it != refs.end()) {                  // 20261031 ZJH 登记过：这块被多个通道共用
                    if (--it->second > 0) return true;   // 还有通道在用：这一次只减计数
                    refs.erase(it);                      // 20261031 ZJH 数到 0：去掉记录，下面真归还
                }
            }
            return p->release(pBlock);                   // 20261031 ZJH 还回池，返回池是否收下
        }
    }
    return false;  // 20261031 ZJH 没有哪个活池拥有这块内存
}

// 20261031 ZJH 登记一块被几个通道共用（nRefs 为 1 时撤销登记）
void BlockPoolRegistry::retain(void* pData, int nRefs) {
    QMutexLocker locker(&registryMutex());  // 20261031 ZJH 整段持登记表的锁
    pruneLocked();  // 20261031 ZJH 先剔除已死的池
    for (const auto& w : registryPools()) {  // 20261031 ZJH 找拥有这块内存的活池
        // 20261031 ZJH 池还活着且这块内存属于它
        if (const std::shared_ptr<foundation::ByteBlockPool> p = w.lock(); p && p->owns(pData)) {
            if (foundation::ByteBlock* pBlock = p->fromData(pData)) {   // 20261031 ZJH 反查到块描述符才登记
                if (nRefs > 1) registryRefs()[pBlock->pData] = nRefs;   // 引用数按块首地址记
                else registryRefs().erase(pBlock->pData);                // 1 = 普通块：不留记录
            }
            return;  // 20261031 ZJH 找到了就不再往下找
        }
    }
}

// 20261031 ZJH 剔除已死的池后还剩几个（用例用）
int BlockPoolRegistry::liveCount() {
    QMutexLocker locker(&registryMutex());  // 20261031 ZJH 整段持登记表的锁
    pruneLocked();  // 20261031 ZJH 先剔除已死的池
    return static_cast<int>(registryPools().size());  // 20261031 ZJH 活池个数
}

// 20261031 ZJH 把原始帧包成 Frame：HImage 直接引用池块不拷贝，失败时归还块并返回空
abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr,
                         quint64 nPartNo) {
    if (!raw.pBlock || raw.nWidth <= 0 || raw.nHeight <= 0 || !pPool) {  // 20261031 ZJH 原始帧不完整或没给池
        if (pErr) *pErr = QStringLiteral("bad raw frame");               // 20261031 ZJH 说明原因
        if (raw.pBlock) BlockPoolRegistry::release(raw.pBlock->pData);   // 20261031 ZJH 有块就先归还，不漏块
        return nullptr;  // 20261031 ZJH 建帧失败
    }
    // 20260929 ZJH M9 C3（裁定 M9-c / M9-d）：按像素格式定每像素字节数、平面数与 HALCON 图像类型。
    // 原来只收 8 位单通道且不看格式——插件交来 16 位数据会被静默建成 byte 图（像素值全错、不报错）
    size_t      nBpp    = 1;        // 每通道每像素字节数
    int         nPlanes = 1;        // 平面数（= 通道数）
    const char* szType  = "byte";   // HALCON 图像类型
    switch (raw.ePixel) {           // 20261031 ZJH 按像素格式定参数
    case PixelFormat::Mono8:      break;  // 20261031 ZJH 8 位单通道：用上面的缺省值
    case PixelFormat::Mono16:     nBpp = 2; szType = "uint2"; break;   // 16 位容器、低位对齐（Mono10 / 12 / 16）
    case PixelFormat::Rgb8Planar: nPlanes = 3; break;                  // R、G、B 三个平面依次紧排
    default:  // 20261031 ZJH 宿主不认识的格式：拒绝
        if (pErr) *pErr = QStringLiteral("unsupported pixel format");  // 20261031 ZJH 说明原因
        BlockPoolRegistry::release(raw.pBlock->pData);                 // 20261031 ZJH 归还块
        return nullptr;               // 20261031 ZJH 建帧失败
    }
    if (raw.nChannels != nPlanes) {   // 20260903 ZJH 原「S0 只做 8 位单通道」；C3 起按格式核对：单通道格式只收 1、RGB 平面只收 3
        if (pErr) *pErr = QStringLiteral("unsupported channels: %1").arg(raw.nChannels);  // 20261031 ZJH 说明原因
        BlockPoolRegistry::release(raw.pBlock->pData);  // 20261031 ZJH 归还块
        return nullptr;               // 20261031 ZJH 建帧失败
    }
    const size_t nPlaneBytes = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight) * nBpp;   // 一个平面的字节数
    const size_t nNeed = nPlaneBytes * static_cast<size_t>(nPlanes);  // 20261031 ZJH 整帧需要的字节数
    if (nNeed > raw.pBlock->nBytes) {   // 20260903 ZJH 块比图小：越界读会走 __fastfail 连 dump 都没有，这里先拦
        // 20261031 ZJH 说明需要与实有的字节数
        if (pErr) *pErr = QStringLiteral("block too small: need %1, have %2").arg(nNeed).arg(raw.pBlock->nBytes);
        BlockPoolRegistry::release(raw.pBlock->pData);                // 20261031 ZJH 归还块
        return nullptr;                 // 20261031 ZJH 建帧失败
    }
    auto pFrame = std::make_shared<abi::Frame>();                     // 20261031 ZJH 新帧
    try {  // 20261031 ZJH HALCON 建图失败会抛异常
        if (nPlanes == 1) {  // 20261031 ZJH 单平面：建单通道图
            // 20261031 ZJH 用外部内存建图：直接引用池块，最后一个引用消失时 HALCON 调释放回调归还
            pFrame->hoImage.GenImage1Extern(szType, static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                            raw.pBlock->pData, reinterpret_cast<void*>(&clearProc));
        } else {             // 20261031 ZJH 三平面：建三通道图
            // 20260929 ZJH M9 C3：三个平面在同一块里——HALCON 每个通道各调一次释放回调，先登记 3 个引用，数到 0 才真归还
            BlockPoolRegistry::retain(raw.pBlock->pData, nPlanes);
            quint8* pBase = raw.pBlock->pData;  // 20261031 ZJH 块首地址，三个平面依次从这里排
            // 20261031 ZJH 三个通道指针分别指向块内的 R、G、B 平面
            pFrame->hoImage.GenImage3Extern(szType, static_cast<Hlong>(raw.nWidth), static_cast<Hlong>(raw.nHeight),
                                            pBase, pBase + nPlaneBytes, pBase + 2 * nPlaneBytes, reinterpret_cast<void*>(&clearProc));
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 建图失败
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());       // 20261031 ZJH 交出 HALCON 的错误文本
        if (nPlanes > 1) BlockPoolRegistry::retain(raw.pBlock->pData, 1);   // 没建成：引用数退回 1，下面这一次就真归还
        BlockPoolRegistry::release(raw.pBlock->pData);                      // 20261031 ZJH 归还块
        return nullptr;                 // 20261031 ZJH 建帧失败
    }
    pFrame->nFrameId   = raw.nFrameId;  // 20261031 ZJH 帧号随原始帧
    pFrame->nPartNo    = raw.nPartNo;   // 20260903 ZJH S1 文件夹回放：件号随 RawFrame 带进 Frame，合成图/真相机仍为 0
    pFrame->nTsUs      = raw.nTsUs;          // 20261031 ZJH 主机单调时钟的出帧时刻，帧龄按它算
    pFrame->nDeviceTsUs = raw.nDeviceTsUs;   // 20260929 ZJH M9 C2：相机自己的时间戳随帧带着（不拿来算帧龄）
    pFrame->strCamera  = strCamera;          // 20261031 ZJH 出自哪台相机
    pFrame->source     = source;             // 20261031 ZJH 触发来源
    // 20260914 ZJH HC9：0 表示「未知」（Frame.h 的约定），与不传这个参数时完全一样。
    // 硬触发的从机由 PartSequencer 给出非 0 值，那是它与主机对齐件号的唯一落点
    // 20260929 ZJH ③ 复查顺带核实：参数**无条件**覆盖上面 RawFrame 带来的件号——要保留回放件号，调用方把 raw.nPartNo 传进来
    // （SolutionAssembler 非从机时就这么做）
    pFrame->nPartNo    = nPartNo;
    pFrame->pKeepAlive = pPool;   // 20260903 ZJH 帧活着池就不会死；相机先析构也没事
    return pFrame;                // 20261031 ZJH 建好的帧
}

}

namespace quartz::vision {
// 20261031 ZJH 把多帧采集的 N 帧拼成一个 N 通道的帧组，拼不成返回空并说明
abi::FramePtr buildFrameGroup(const std::vector<abi::FramePtr>& vecFrames, QString* pErr) {
    if (vecFrames.empty()) { if (pErr) *pErr = QStringLiteral("帧组一帧都没有"); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    try {  // 20261031 ZJH HALCON 操作失败会抛异常
        Hlong nW0 = 0, nH0 = 0;       // 第一帧的尺寸
        QString strType0;             // 第一帧的像素类型
        HalconCpp::HImage hoArray;    // N 帧的图像数组（ConcatObj 攒起来，再合成多通道）
        for (size_t i = 0; i < vecFrames.size(); ++i) {  // 20261031 ZJH 逐帧核对并攒进图像数组
            const abi::FramePtr& p = vecFrames[i];       // 20261031 ZJH 第 i 帧
            if (!p) { if (pErr) *pErr = QStringLiteral("帧组第 %1 帧为空").arg(i + 1); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            const Hlong nCh = p->hoImage.CountChannels().L();  // 20261031 ZJH 这一帧的通道数
            if (nCh != 1) { if (pErr) *pErr = QStringLiteral("帧组第 %1 帧是 %2 通道：帧组只收单通道帧").arg(i + 1).arg(nCh); return nullptr; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            Hlong nW = 0, nH = 0;  // 20261031 ZJH 这一帧的图宽、图高
            p->hoImage.GetImageSize(&nW, &nH);                 // 20261031 ZJH 读图幅
            const QString strType = QString::fromUtf8(p->hoImage.GetImageType().S().Text());  // 20261031 ZJH 这一帧的像素类型（如 byte、uint2）
            if (i == 0) {          // 20261031 ZJH 第一帧：记作基准
                nW0 = nW; nH0 = nH; strType0 = strType;        // 20261031 ZJH 记下基准图幅与类型
            } else if (nW != nW0 || nH != nH0 || strType != strType0) {                       // 20261031 ZJH 之后的帧与第一帧图幅或类型不同
                if (pErr) *pErr = QStringLiteral("帧组第 %1 帧 %2×%3 %4 与第 1 帧 %5×%6 %7 不一样（多帧采集的每一步必须同图幅、同像素格式）")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                                      .arg(i + 1).arg(nW).arg(nH).arg(strType).arg(nW0).arg(nH0).arg(strType0);
                return nullptr;  // 20261031 ZJH 拼不成
            }
            hoArray = (i == 0) ? p->hoImage : hoArray.ConcatObj(p->hoImage);  // 20261031 ZJH 第一帧作起点，之后逐帧接到数组尾
        }
        // 合成 N 通道后拷一份：ChannelsToImage 只是把各帧的像素矩阵拼成一个对象（还引用着各自的池块），不拷的话组帧会一直钉着 N 块
        const HalconCpp::HImage hoGroup = hoArray.ChannelsToImage().CopyImage();
        auto pGroup = std::make_shared<abi::Frame>();  // 20261031 ZJH 帧组
        const abi::Frame& first = *vecFrames.front();  // 20261031 ZJH 第一帧：身份信息都取它
        pGroup->nFrameId = first.nFrameId;       // 身份、时刻、件号、相机、触发来源都取第一帧
        pGroup->nTsUs = first.nTsUs;             // 20261031 ZJH 出帧时刻
        pGroup->nPartNo = first.nPartNo;         // 20261031 ZJH 件号
        pGroup->strCamera = first.strCamera;     // 20261031 ZJH 相机名
        pGroup->source = first.source;           // 20261031 ZJH 触发来源
        pGroup->nDeviceTsUs = first.nDeviceTsUs;  // 20261031 ZJH 相机自己的时间戳
        pGroup->hoImage = hoGroup;               // HALCON 自有内存：pKeepAlive 留空，不保活任何池
        pGroup->nGroupFrames = static_cast<int>(vecFrames.size());  // 20261031 ZJH 组里的帧数 N
        return pGroup;  // 20261031 ZJH 拼好的帧组
    } catch (HalconCpp::HException& e) {         // 20261031 ZJH HALCON 操作失败
        if (pErr) *pErr = QStringLiteral("拼帧组失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return nullptr;  // 20261031 ZJH 拼不成
    }
}
}
