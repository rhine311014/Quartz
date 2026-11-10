// 20261110 ZJH 埃科（I-TEK OptoElectronics）相机插件：真机实现，静态链 IKapC.lib（埃科的 IKapLibrary / IKapC SDK）。
// 结构与海康插件 HikCamera.cpp、OPT 插件 OptCamera.cpp 一一对应：每个 vtable 函数一个实现、g_vtable 表、
// 两个 extern "C" 导出、quartzCamCopyStr 做安全字符串拷贝、异常不出 C 边界。绝不 include Qt/HALCON、绝不链 quartz_abi。
//
// 本插件只管「直连」的相机（GigE Vision / USB3 Vision），不管要经采集卡的相机（CameraLink / CoaXPress，那要另走 IKapBoard）。
//
// 与海康 SDK 的几处不同（实现时都按这里处理）：
// ① 设备按「枚举序号」打开（ItkDevOpen(index, …)），所以 open 里先重新枚举、按序列号找到序号再开；
// ② 取流要先「分配数据流」（ItkDevAllocStreamEx），流里的缓冲按分配那一刻的图像尺寸与像素格式建——
//    所以流在 startGrab 时才分配、stopGrab 时释放，中间改了宽高 / 像素格式下一次开流自然按新的来；
// ③ 帧完成回调不带帧数据，要自己 ItkStreamGetCurrentBuffer 取当前缓冲、ItkBufferGetInfo 取属性、ItkBufferRead 拷像素；
// ④ 读写参数有通用的文本接口（ItkDevToString / ItkDevFromString），不用按类型分接口；命令节点另用 ItkDevExecuteCommand；
// ⑤ ItkManInitialize 全进程只调一次、绝不调 ItkManTerminate（与海康 MV_CC_Finalize 同一道理：SDK 的后台线程还在跑）。
#include "CameraAbi.h"

// 20261110 ZJH 埃科 SDK 头是 GBK 编码：/utf-8 + /W4 下会报 C4819 / C4828（非法字符），可能还有 C4201（匿名结构）。只包住这一行 #include。
// 另：这份头文件改了结构体对齐却没有改回来（MSVC 报 C4103「包括标题后更改了对齐方式」）。放任不管的话，排在它后面的
// 标准库头与本文件自己的结构体都会按它留下的对齐编译，与别的模块对不上——所以外面再套一层带标识符的 pack(push, 名字) / pack(pop, 名字)：按名字弹栈会把头文件里漏弹的记录一并弹掉，对齐恢复到包含之前的值
#pragma warning(push)
#pragma warning(disable : 4103 4201 4819 4828)
#pragma pack(push, quartz_itek_pack_guard)
#include <IKapC.h>
#pragma pack(pop, quartz_itek_pack_guard)
#pragma warning(pop)

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr uint32_t kStreamBuffers = 4;   // 20261110 ZJH 数据流里的缓冲个数：SDK 自己周转用，帧一到就拷进宿主的池块，不需要多

// 20261110 ZJH 全进程只初始化一次 IKapC：枚举、建实例、打开前都先调它。永不 ItkManTerminate（见文件头 ⑤）
std::once_flag g_sdkInitFlag;
std::atomic<unsigned int> g_nSdkInitStatus{0};   // 20261110 ZJH ItkManInitialize 的返回码（0 = 成功）：枚举没有地方报错，留给 open 说明原因
void ensureSdkInitialized() {
    std::call_once(g_sdkInitFlag, [] { g_nSdkInitStatus.store(static_cast<unsigned int>(ItkManInitialize())); });   // 20261110 ZJH 多线程同时进来也只调一次
}

// 20261110 ZJH 枚举与按序号打开必须串行：序号只在「最近一次 ItkManGetDeviceCount」之后有效，两条线程交叉枚举会让序号对不上
std::mutex g_enumMutex;

// 20261110 ZJH 定长字符数组未必 '\0' 结尾：以字段的 sizeof 为硬上界取字符串，绝不越界读
std::string fixedArrToStr(const char* p, size_t nCap) {
    if (!p) return std::string();          // 20261110 ZJH 空指针：得空串
    size_t n = 0;                          // 20261110 ZJH 实际长度
    while (n < nCap && p[n] != '\0') ++n;  // 20261110 ZJH 扫到结尾零或字段容量即停
    return std::string(p, n);              // 20261110 ZJH 按扫到的长度构造
}

// 20261110 ZJH 转大写（比厂商名、布尔字面量用）
std::string upperOf(std::string str) {
    for (char& c : str) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');   // 20261110 ZJH 只动 ASCII 小写字母
    return str;
}

// 20261110 ZJH 语义名 → 厂商节点名。表里没有的同名透传。与海康 / OPT 插件同一张表：宿主对几家相机用同一套名字
const char* vendorNodeName(const std::string& strName) {
    static const std::unordered_map<std::string, const char*> s_map = {
        {"PacketSize",     "GevSCPSPacketSize"},   // 20261110 ZJH 包长
        {"PacketDelay",    "GevSCPD"},             // 20261110 ZJH 包间隔
        {"ExposureTimeUs", "ExposureTime"},        // 20261110 ZJH 曝光（微秒）的两种叫法
        {"ExposureTime",   "ExposureTime"},
        {"Model",          "DeviceModelName"},     // 20261110 ZJH 宿主 open 之后问一次型号
    };
    const auto it = s_map.find(strName);                  // 20261110 ZJH 按语义名查表
    return it != s_map.end() ? it->second : nullptr;      // 20261110 ZJH 查不到返回空（同名透传）
}

// 20261110 ZJH 一台设备的标识
struct ItekDevIdent {
    std::string strSerial;    // 20261110 ZJH 序列号
    std::string strModel;     // 20261110 ZJH 型号
    std::string strUser;      // 20261110 ZJH 用户自定义名
    std::string strVendor;    // 20261110 ZJH 厂商名
    std::string strClass;     // 20261110 ZJH 设备类别（GigEVision / USB3Vision / CameraLink / CoaXPress …）
    uint32_t    nIndex = 0;   // 20261110 ZJH 枚举序号（ItkDevOpen 要它；只在本次枚举之后有效）
};

// 20261110 ZJH 枚举埃科的直连相机。调用方必须已持有 g_enumMutex
std::vector<ItekDevIdent> discoverLocked() {
    std::vector<ItekDevIdent> vec;   // 20261110 ZJH 认得的设备
    uint32_t nCount = 0;             // 20261110 ZJH SDK 报的设备总数
    if (ItkManGetDeviceCount(&nCount) != ITKSTATUS_OK) return vec;   // 20261110 ZJH 枚举失败：当 0 台
    for (uint32_t i = 0; i < nCount; ++i) {                          // 20261110 ZJH 逐台取信息
        ITKDEV_INFO di{};            // 20261110 ZJH 这一台的信息
        if (ItkManGetDeviceInfo(i, &di) != ITKSTATUS_OK) continue;   // 20261110 ZJH 取不到：跳过
        ItekDevIdent id;
        id.strSerial = fixedArrToStr(di.SerialNumber, sizeof(di.SerialNumber));
        id.strModel  = fixedArrToStr(di.ModelName, sizeof(di.ModelName));
        id.strUser   = fixedArrToStr(di.UserDefinedName, sizeof(di.UserDefinedName));
        id.strVendor = fixedArrToStr(di.VendorName, sizeof(di.VendorName));
        id.strClass  = fixedArrToStr(di.DeviceClass, sizeof(di.DeviceClass));
        id.nIndex    = i;
        // 20261110 ZJH 只认埃科自己的相机：IKapC 走通用 GigE Vision 发现，同一网段上别家的相机也会被列出来（归各自品牌的插件管）。
        // 厂商名实测是「I-TEK OptoElectronics」；老固件 / 别的系列可能写 ITEK 或 IKAP，三种都认
        const std::string strVendorUp = upperOf(id.strVendor);
        if (strVendorUp.find("I-TEK") == std::string::npos && strVendorUp.find("ITEK") == std::string::npos &&
            strVendorUp.find("IKAP") == std::string::npos) continue;
        // 20261110 ZJH 只认直连的：类别里带 CameraLink / CoaXPress（CL / CXP）的要经采集卡，本插件不管
        const std::string strClassUp = upperOf(id.strClass);
        if (strClassUp.find("CAMERALINK") != std::string::npos || strClassUp.find("COAXPRESS") != std::string::npos ||
            strClassUp.find("BOARD") != std::string::npos ||   // 20261110 ZJH GigEVisionBoard：经万兆采集卡的相机，同样要走 IKapBoard
            strClassUp == "CL" || strClassUp == "CXP") continue;
        vec.push_back(std::move(id));   // 20261110 ZJH 收下这一台
    }
    return vec;                         // 20261110 ZJH 交回
}

// 20261110 ZJH 一台埃科相机实例的状态：create 时 new 出来，宿主拿的句柄就是它的地址
struct ItekCam {
    ITKDEVICE            hDev = nullptr;      // 20261110 ZJH ItkDevOpen 交回的设备句柄；空 = 尚未成功 open()
    ITKSTREAM            hStream = nullptr;   // 20261110 ZJH 数据流句柄：startGrab 时分配、stopGrab 时释放；只在控制线程读写
    std::atomic<ITKSTREAM> hStreamForCb{nullptr};   // 20261110 ZJH 回调线程用的那一份流句柄（起流前写入，停流后清空）
    QuartzCameraHostApi  api{};               // 20261110 ZJH open() 时整份写入一次，取流期间不再变
    std::atomic<bool>    bGrabbing{false};    // 20261110 ZJH 起流成功后为真；stopGrab 最先置假
    std::atomic<int>     nInCallback{0};      // 20261110 ZJH 正在执行帧回调函数体的线程数
};

// 20261110 ZJH RAII 计数器：进回调函数体加一，任何路径退出都减一（同海康 / OPT 插件）
struct InCallbackGuard {
    std::atomic<int>& n;   // 20261110 ZJH 被计数的原子量
    explicit InCallbackGuard(std::atomic<int>& counter) : n(counter) { n.fetch_add(1); }   // 20261110 ZJH 进回调加一
    ~InCallbackGuard() { n.fetch_sub(1); }                                                 // 20261110 ZJH 退出减一
    InCallbackGuard(const InCallbackGuard&) = delete;              // 20261110 ZJH 禁拷贝
    InCallbackGuard& operator=(const InCallbackGuard&) = delete;   // 20261110 ZJH 禁赋值
};

// 20261110 ZJH 帧完成回调（SDK 的采集线程上）：取当前缓冲 → 取属性 → 核格式 → 借块 → 拷像素 → onFrame。
// 绝不抛异常、绝不阻塞、绝不调 SDK 的控制函数。官方示例提醒：回调要在一个帧周期内做完，否则丢帧
void IKAPC_CC itekEndOfFrame(uint32_t, void* pContext) {
    ItekCam* p = static_cast<ItekCam*>(pContext);      // 20261110 ZJH 注册回调时传的上下文就是本实例
    if (!p) return;                                    // 20261110 ZJH 防御
    InCallbackGuard guard(p->nInCallback);             // 20261110 ZJH 先计数、再检查 bGrabbing，顺序不能反
    if (!p->bGrabbing.load()) return;                  // 20261110 ZJH stopGrab 已在收尾：这一帧不处理
    if (!p->api.acquireBlock || !p->api.onFrame) return;   // 20261110 ZJH 宿主函数表不完整
    const ITKSTREAM hStream = p->hStreamForCb.load();  // 20261110 ZJH 这一次起流用的流句柄
    if (!hStream) return;                              // 20261110 ZJH 流已清空：不处理

    ITKBUFFER hBuffer = nullptr;                       // 20261110 ZJH 刚收完的那块缓冲
    if (ItkStreamGetCurrentBuffer(hStream, &hBuffer) != ITKSTATUS_OK || !hBuffer) return;   // 20261110 ZJH 取不到：丢这一帧
    ITK_BUFFER_INFO info{};                            // 20261110 ZJH 缓冲的属性
    if (ItkBufferGetInfo(hBuffer, &info) != ITKSTATUS_OK) return;                           // 20261110 ZJH 取不到属性：丢
    // 20261110 ZJH 只收「满」与「不完整」两种状态（官方示例同此）；空的、溢出的不要
    if (info.State != ITKBUFFER_VAL_STATE_FULL && info.State != ITKBUFFER_VAL_STATE_UNCOMPLETED) return;

    // 20261110 ZJH 按像素格式定每像素字节数、格式码与有效位数：只收 Mono8 与非 Packed 的 Mono10 / 12 / 16
    unsigned long long nBpp       = 1;                  // 20261110 ZJH 每像素字节数
    unsigned int       nPixFmt    = QUARTZ_PIX_MONO8;   // 20261110 ZJH 交给宿主的格式码
    unsigned int       nValidBits = 8;                  // 20261110 ZJH 有效位数
    if (info.PixelFormat == ITKBUFFER_VAL_FORMAT_MONO8) {
        // 20261110 ZJH Mono8：用上面的缺省值
    } else if (info.PixelFormat == ITKBUFFER_VAL_FORMAT_MONO10) {
        nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 10;   // 20261110 ZJH 16 位容器装 10 位
    } else if (info.PixelFormat == ITKBUFFER_VAL_FORMAT_MONO12) {
        nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 12;   // 20261110 ZJH 16 位容器装 12 位
    } else if (info.PixelFormat == ITKBUFFER_VAL_FORMAT_MONO16) {
        nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 16;   // 20261110 ZJH 16 位全有效
    } else {   // 20261110 ZJH Packed、Bayer、彩色等：不收（startGrab 已拦，这里再兜一次）
        if (p->api.log) p->api.log(p->api.pUser, 2, "unsupported pixel format in frame (only Mono8 / Mono10 / Mono12 / Mono16)");   // 2 = Warn
        return;
    }
    const unsigned long long nWidth  = info.ImageWidth;    // 20261110 ZJH 图宽
    const unsigned long long nHeight = info.ImageHeight;   // 20261110 ZJH 图高
    if (nWidth == 0 || nHeight == 0 || nWidth > 0x7FFFFFFFull || nHeight > 0x7FFFFFFFull) return;   // 20261110 ZJH 尺寸防御
    const unsigned long long nNeed = nWidth * nHeight * nBpp;   // 20261110 ZJH 一帧的字节数
    // 20261110 ZJH 缓冲里的图像字节数要对得上宽高（对不上说明格式理解有误，宁可丢帧也不拷错）；ItkBufferRead 的长度参数是 32 位
    if (info.ImageSize < nNeed || nNeed > 0xFFFFFFFFull) {
        if (p->api.log) p->api.log(p->api.pUser, 2, "frame size mismatch");   // 2 = Warn
        return;
    }
    unsigned long long nBytes = 0;                               // 20261110 ZJH 借到的块的真实容量
    unsigned char* pBlock = p->api.acquireBlock(p->api.pUser, &nBytes);   // 20261110 ZJH 向宿主借一块池内存
    if (!pBlock) return;   // 20261110 ZJH 池空：直接丢帧，绝不自己分配
    if (nBytes < nNeed) {  // 20261110 ZJH 块装不下：还回去，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small for frame");   // 2 = Warn
        return;
    }
    // 20261110 ZJH 把缓冲里的像素拷进借来的块（官方示例的读法；失败就还块丢帧）
    if (ItkBufferRead(hBuffer, 0, pBlock, static_cast<uint32_t>(nNeed)) != ITKSTATUS_OK) {
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        return;
    }

    QuartzRawFrameC f{};   // 20261110 ZJH 交给宿主的帧描述，先全部清零
    f.pData        = pBlock;                          // 20261110 ZJH 像素在借来的块里
    f.nWidth       = static_cast<int>(nWidth);        // 20261110 ZJH 图宽
    f.nHeight      = static_cast<int>(nHeight);       // 20261110 ZJH 图高
    f.nChannels    = 1;                               // 20261110 ZJH 只收单通道格式
    f.nPixelFormat = nPixFmt;                         // 20261110 ZJH 1.1 帧尾：像素格式
    f.nValidBits   = nValidBits;                      // 20261110 ZJH 1.1 帧尾：有效位数
    f.nFrameId     = info.BlockID;                    // 20261110 ZJH 相机给的块号（帧号）
    // 20261110 ZJH 时间戳：字段名叫 TimestampNs，但 11-10 真机（UA20MARGV-9M）实测帧间隔约 170 ms 时相邻两帧只差 1,695,100——
    // 单位实际是 0.1 微秒（100 ns，相机的时间戳节拍），不是纳秒。除以 10 换成微秒（按纳秒除以 1000 会小 100 倍）
    f.nTsUs        = static_cast<long long>(info.TimestampNs / 10);
    // 20261110 ZJH 本帧丢包数；缓冲状态是「不完整」时至少记 1，免得宿主把残帧当完整帧
    const unsigned long long nLost = info.GevLostPacketCount > 0xFFFFFFFFull ? 0xFFFFFFFFull : info.GevLostPacketCount;
    f.nLostPacket  = (info.State == ITKBUFFER_VAL_STATE_UNCOMPLETED && nLost == 0) ? 1u : static_cast<unsigned int>(nLost);
    p->api.onFrame(p->api.pUser, &f);                 // 20261110 ZJH 交出这一帧
}

const char* itekBrand(void) { return "Itek"; }   // 20261110 ZJH 品牌名，宿主按它登记插件

// 20261110 ZJH 枚举埃科相机：每台一行「序列号\t型号\t品牌」，返回台数。缓冲不足返回负的所需字节数
int itekEnumerate(char* pBuf, int nBufBytes) {
    try {   // 20261110 ZJH 构造字符串可能抛，异常不许穿过 C 边界
        ensureSdkInitialized();                              // 20261110 ZJH 枚举前确保 SDK 已初始化
        std::vector<ItekDevIdent> vec;
        {
            std::lock_guard<std::mutex> lock(g_enumMutex);   // 20261110 ZJH 枚举串行（见 g_enumMutex 注释）
            vec = discoverLocked();
        }
        std::string strAll;                                  // 20261110 ZJH 拼好的全部行
        for (const ItekDevIdent& id : vec) {                 // 20261110 ZJH 一行一台
            strAll += id.strSerial; strAll += '\t'; strAll += id.strModel; strAll += "\tItek\n";
        }
        const int nNeed = static_cast<int>(strAll.size()) + 1;   // 20261110 ZJH 连结尾零一共要多少字节
        if (!pBuf || nBufBytes < nNeed) return -nNeed;           // 20261110 ZJH 缓冲不足
        quartzCamCopyStr(pBuf, nBufBytes, strAll.c_str());       // 20261110 ZJH 拷进调用方缓冲
        return static_cast<int>(vec.size());                     // 20261110 ZJH 台数
    } catch (...) {
        return -1;                                               // 20261110 ZJH 异常：调用方落到 <= 0 分支
    }
}

// 20261110 ZJH 新建实例
void* itekCreate(void) {
    try {
        ensureSdkInitialized();   // 20261110 ZJH 不经枚举直接 create 时也要初始化 SDK
        return new ItekCam();     // 20261110 ZJH 返回的指针就是句柄
    } catch (...) {
        return nullptr;           // 20261110 ZJH 异常不出 C 边界
    }
}

// 20261110 ZJH 有界自旋等在途回调数归零（上限 2 s）。等到了返回真
bool waitCallbacksIdle(ItekCam* p) {
    const auto tpDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);   // 20261110 ZJH 上限
    while (p->nInCallback.load() != 0 && std::chrono::steady_clock::now() < tpDeadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));   // 20261110 ZJH 每 1 ms 看一次
    }
    return p->nInCallback.load() == 0;   // 20261110 ZJH 归零 = 没有回调在途
}

// 20261110 ZJH 摘帧回调并释放数据流。bForce 为假时，回调还在途就不释放——在途回调手里拿着流句柄与缓冲句柄，
// 这时释放就是悬空访问；留着流，等下一次 stopGrab / startGrab / close 再收。返回真 = 流已经不在了
bool releaseStream(ItekCam* p, bool bForce) {
    if (!p->hStream) return true;            // 20261110 ZJH 本来就没有流
    p->hStreamForCb.store(nullptr);          // 20261110 ZJH 之后进来的回调拿不到流句柄，直接返回
    const bool bIdle = waitCallbacksIdle(p); // 20261110 ZJH 等已经进了函数体的回调退出
    if (!bIdle) {
        if (p->api.log) p->api.log(p->api.pUser, 3, "callback still in flight after ItkStreamStop");   // 3 = Error
        if (!bForce) return false;           // 20261110 ZJH 不强收：留着流
    }
    (void)ItkStreamUnregisterCallback(p->hStream, ITKSTREAM_VAL_EVENT_TYPE_END_OF_FRAME);   // 20261110 ZJH 摘帧回调
    (void)ItkDevFreeStream(p->hStream);      // 20261110 ZJH 释放数据流与它的缓冲
    p->hStream = nullptr;                    // 20261110 ZJH 下次 startGrab 重新分配
    return true;                             // 20261110 ZJH 流已收掉
}

// 20261110 ZJH 停止取流：① bGrabbing 置假（回调自己放弃后续帧）② 叫 SDK 停流 ③ 等在途回调退出后摘回调、释放数据流
// （回调等不到退出就先不释放，见 releaseStream）。幂等：没在取流时只做 ③，给上一次没收干净的情况兜底
void itekStopGrab(void* h) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p) return;                          // 20261110 ZJH 空句柄忽略
    const bool bWasGrabbing = p->bGrabbing.exchange(false);                 // 20261110 ZJH ①
    if (bWasGrabbing && p->hStream) (void)ItkStreamStop(p->hStream);        // 20261110 ZJH ②：失败没有更好的补救
    (void)releaseStream(p, false);                                          // 20261110 ZJH ③
}

// 20261110 ZJH 关相机：先停流（等在途回调退出、释放数据流），再关设备
void itekClose(void* h) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p) return;                          // 20261110 ZJH 空句柄忽略
    itekStopGrab(h);                         // 20261110 ZJH 停流；回调在途时流可能还留着
    (void)releaseStream(p, true);            // 20261110 ZJH 要关设备了：再等一轮，等不到也收（设备一关流也活不了，不能无限等）
    if (p->hDev) {                           // 20261110 ZJH 打开过才关
        (void)ItkDevClose(p->hDev);          // 20261110 ZJH 关设备，失败也没有补救
        p->hDev = nullptr;                   // 20261110 ZJH 回到未打开状态，可再 open
    }
}

// 20261110 ZJH 销毁实例：先关，再释放内存
void itekDestroy(void* h) {
    if (!h) return;                    // 20261110 ZJH 空句柄忽略
    itekClose(h);                      // 20261110 ZJH 停流、关设备
    delete static_cast<ItekCam*>(h);   // 20261110 ZJH 释放 create 时 new 出来的实例
}

// 20261110 ZJH 打开相机：重新枚举、按序列号或用户自定义名找到枚举序号、独占打开。0 = 成功，非 0 时原因写进 pErr
int itekOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }   // 20261110 ZJH 1 = 参数为空
    if (p->hDev) return 0;                   // 20261110 ZJH 已经打开：直接成功
    try {
        ensureSdkInitialized();              // 20261110 ZJH 确保 SDK 已初始化
        if (g_nSdkInitStatus.load() != ITKSTATUS_OK) {   // 20261110 ZJH SDK 没初始化成功：枚举只会得到 0 台，这里把真正的原因说出来
            char szInit[96];                 // 20261110 ZJH 拼错误文字用的缓冲
            std::snprintf(szInit, sizeof(szInit), "ItkManInitialize 失败，错误码 0x%08X", g_nSdkInitStatus.load());
            quartzCamCopyStr(pErr, nErrBytes, szInit);
            return 4;                        // 20261110 ZJH 4 = SDK 初始化失败
        }
        std::lock_guard<std::mutex> lock(g_enumMutex);   // 20261110 ZJH 枚举到打开之间不许别的线程再枚举（序号会变）
        const std::vector<ItekDevIdent> vec = discoverLocked();   // 20261110 ZJH 重新枚举一次拿序号
        if (vec.empty()) {
            quartzCamCopyStr(pErr, nErrBytes, "未枚举到任何埃科相机");
            return 2;                        // 20261110 ZJH 2 = 没枚举到相机
        }
        const std::string strWant(szSerial ? szSerial : "");   // 20261110 ZJH 要找的序列号或用户名
        const ItekDevIdent* pTarget = nullptr;                 // 20261110 ZJH 找到的那台
        if (strWant.empty()) {
            pTarget = &vec.front();          // 20261110 ZJH 没指定：取第一台
        } else {
            for (const ItekDevIdent& id : vec) if (id.strSerial == strWant) { pTarget = &id; break; }   // 20261110 ZJH 先按序列号
            if (!pTarget) {
                for (const ItekDevIdent& id : vec) if (id.strUser == strWant) { pTarget = &id; break; }  // 20261110 ZJH 再按用户自定义名
            }
        }
        if (!pTarget) {   // 20261110 ZJH 都没找到：列出看得见的每台「序列号/用户名」
            std::string strAvail;
            for (size_t i = 0; i < vec.size(); ++i) {
                if (i) strAvail += "; ";
                strAvail += vec[i].strSerial + "/" + vec[i].strUser;
            }
            const std::string strMsg = "未找到序列号或用户名 " + strWant + "，可见（序列号/用户名）：" + strAvail;
            quartzCamCopyStr(pErr, nErrBytes, strMsg.c_str());
            return 3;     // 20261110 ZJH 3 = 没找到指定的相机
        }
        char szBuf[360];  // 20261110 ZJH 拼文字用的缓冲
        ITKDEVICE hDev = nullptr;   // 20261110 ZJH SDK 交回的设备句柄
        const ITKSTATUS nRc = ItkDevOpen(pTarget->nIndex, ITKDEV_VAL_ACCESS_MODE_EXCLUSIVE, &hDev);   // 20261110 ZJH 按枚举序号独占打开
        if (nRc != ITKSTATUS_OK || !hDev) {
            // 20261110 ZJH 最常见的两个原因直接说出来
            std::snprintf(szBuf, sizeof(szBuf), "ItkDevOpen 失败，错误码 0x%08X（先看是否被 IKapStudio 或别的程序打开着；"
                          "GigE 相机再看它的 IP 与本机网卡是否同一网段）", static_cast<unsigned int>(nRc));
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            return 5;     // 20261110 ZJH 5 = 打开设备失败
        }
        p->hDev = hDev;   // 20261110 ZJH 记下设备句柄
        p->api = *pApi;   // 20261110 ZJH 整份拷走，回调线程从此按这份读
        std::snprintf(szBuf, sizeof(szBuf), "opened: vendor=%s model=%s serial=%s user=%s class=%s",
                      pTarget->strVendor.c_str(), pTarget->strModel.c_str(), pTarget->strSerial.c_str(),
                      pTarget->strUser.c_str(), pTarget->strClass.c_str());
        if (p->api.log) p->api.log(p->api.pUser, 1, szBuf);   // 1 = Info
        // 20261110 ZJH open 到此结束：不下发任何触发 / 曝光 / 像素格式默认值，全部交给宿主显式 setFeature
        return 0;
    } catch (...) {
        quartzCamCopyStr(pErr, nErrBytes, "exception");
        return 9;         // 20261110 ZJH 9 = 内部异常
    }
}

// 20261110 ZJH 问节点类型（ITKFEATURE_VAL_TYPE_*）；没有这个节点返回假
bool featureType(ItekCam* p, const char* szNode, uint8_t* pType, uint8_t* pEnumCount) {
    ITK_FEATURE_BASE_INFO info{};   // 20261110 ZJH 节点的基本信息（约 1.9 KB，栈上放得下）
    if (ItkDevGetFeatureInfo(p->hDev, szNode, &info) != ITKSTATUS_OK) return false;   // 20261110 ZJH 没有这个节点
    if (pType) *pType = info.Type;                 // 20261110 ZJH 类型
    if (pEnumCount) *pEnumCount = info.EnumCount;  // 20261110 ZJH 枚举项个数（非枚举节点为 0）
    return true;
}

// 20261110 ZJH 按名字写一个参数（值是文本）：命令节点执行一次，布尔节点先归一成 true / false，其余走通用文本接口。0 = 成功
int itekSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg or camera not open"); return 1; }
    try {
        const std::string strName(szName);                         // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);             // 20261110 ZJH 别名表
        const std::string strNode = szAlias ? szAlias : strName;   // 20261110 ZJH 最终要写的节点名
        // 20261110 ZJH 写曝光 / 增益前先关自动；没有 Auto 节点的机型失败忽略
        if (strNode == "ExposureTime") (void)ItkDevFromString(p->hDev, "ExposureAuto", "Off");
        else if (strNode == "Gain")    (void)ItkDevFromString(p->hDev, "GainAuto", "Off");

        char szBuf[200];                                           // 20261110 ZJH 拼错误文字用的缓冲
        uint8_t nType = ITKFEATURE_VAL_TYPE_UNDEFINED;             // 20261110 ZJH 节点类型
        if (!featureType(p, strNode.c_str(), &nType, nullptr)) {   // 20261110 ZJH 没有这个节点
            std::snprintf(szBuf, sizeof(szBuf), "相机没有参数 %s", strNode.c_str());
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            return 6;                                              // 20261110 ZJH 6 = 没有这个参数
        }
        ITKSTATUS nRc = ITKSTATUS_OK;                              // 20261110 ZJH SDK 返回码
        if (nType == ITKFEATURE_VAL_TYPE_COMMAND) {                // 20261110 ZJH 命令：值不用，执行一次
            nRc = ItkDevExecuteCommand(p->hDev, strNode.c_str());
        } else if (nType == ITKFEATURE_VAL_TYPE_BOOL) {            // 20261110 ZJH 布尔：宽松写法归一成 true / false 再写
            const std::string strUp = upperOf(std::string(szValue));
            const bool bVal = strUp == "TRUE" || strUp == "1" || strUp == "ON";
            nRc = ItkDevFromString(p->hDev, strNode.c_str(), bVal ? "true" : "false");
            if (nRc != ITKSTATUS_OK) nRc = ItkDevFromString(p->hDev, strNode.c_str(), bVal ? "1" : "0");   // 20261110 ZJH 有的固件只认 1 / 0
        } else if (nType == ITKFEATURE_VAL_TYPE_CATEGORY || nType == ITKFEATURE_VAL_TYPE_REGISTER) {
            quartzCamCopyStr(pErr, nErrBytes, "这个参数的类型不能直接写");   // 20261110 ZJH 分类、寄存器
            return 7;
        } else {                                                   // 20261110 ZJH 整数、浮点、枚举、字符串：通用文本接口
            nRc = ItkDevFromString(p->hDev, strNode.c_str(), szValue);
        }
        if (nRc == ITKSTATUS_OK) return 0;                         // 20261110 ZJH 写成功
        std::snprintf(szBuf, sizeof(szBuf), "相机拒绝了 %s = %s（错误码 0x%08X）", strNode.c_str(), szValue, static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        return 7;                                                  // 20261110 ZJH 7 = 值被拒（只读、越界、取流中不许改等）
    } catch (...) {
        quartzCamCopyStr(pErr, nErrBytes, "exception");
        return 9;                                                  // 20261110 ZJH 9 = 内部异常
    }
}

// 20261110 ZJH 把一个节点的当前值读成文本；布尔归一成 true / false。读不出返回假
bool featureText(ItekCam* p, const char* szNode, uint8_t nType, std::string* pOut) {
    char szVal[512] = {};                           // 20261110 ZJH SDK 写回的文本
    uint32_t nLen = static_cast<uint32_t>(sizeof(szVal));   // 20261110 ZJH 进去是缓冲大小，回来是实际长度
    if (ItkDevToString(p->hDev, szNode, szVal, &nLen) != ITKSTATUS_OK) return false;   // 20261110 ZJH 读不出
    std::string str = fixedArrToStr(szVal, sizeof(szVal));   // 20261110 ZJH 有界取
    if (nType == ITKFEATURE_VAL_TYPE_BOOL) {        // 20261110 ZJH 布尔：SDK 可能回 1 / 0 / True / False，统一成宿主认的写法
        const std::string strUp = upperOf(str);
        str = (strUp == "TRUE" || strUp == "1" || strUp == "ON") ? "true" : "false";
    }
    *pOut = std::move(str);
    return true;
}

// 20261110 ZJH 按名字读一个参数，值以文本写进输出缓冲：0 = 成功，1 = 参数为空或没打开，3 = 读不出，9 = 内部异常
int itekGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev || !szName) return 1;
    try {
        const std::string strName(szName);                         // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);             // 20261110 ZJH 别名表
        const std::string strNode = szAlias ? szAlias : strName;   // 20261110 ZJH 最终要读的节点名
        uint8_t nType = ITKFEATURE_VAL_TYPE_UNDEFINED;             // 20261110 ZJH 节点类型
        if (!featureType(p, strNode.c_str(), &nType, nullptr)) return 3;   // 20261110 ZJH 没有这个节点
        if (nType == ITKFEATURE_VAL_TYPE_COMMAND || nType == ITKFEATURE_VAL_TYPE_CATEGORY ||
            nType == ITKFEATURE_VAL_TYPE_REGISTER) return 3;       // 20261110 ZJH 没有可读的值
        std::string strVal;                                        // 20261110 ZJH 当前值的文本
        if (!featureText(p, strNode.c_str(), nType, &strVal)) return 3;
        quartzCamCopyStr(pOut, nOutBytes, strVal.c_str());         // 20261110 ZJH 截断拷进调用方缓冲
        return 0;
    } catch (...) {
        return 9;
    }
}

// 20261110 ZJH 一帧要多少字节：读「PayloadSize」节点，未打开或读不出返回 -1
long long itekPayloadSize(void* h) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev) return -1;           // 20261110 ZJH 未打开
    int64_t nVal = 0;                        // 20261110 ZJH 节点当前值
    if (ItkDevGetInt64(p->hDev, "PayloadSize", &nVal) != ITKSTATUS_OK) return -1;   // 20261110 ZJH 读不出
    return static_cast<long long>(nVal);     // 20261110 ZJH 当前一帧的字节数
}

// 20261110 ZJH 开始取流：核像素格式 → 分配数据流 → 注册帧回调 → 开始连续取流。已在取流直接当成功
int itekStartGrab(void* h, char* pErr, int nErrBytes) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;       // 20261110 ZJH 幂等
    if (!releaseStream(p, false)) {          // 20261110 ZJH 上一次停流时回调还在途、流留着没收：现在再收一次，收不掉就不许开新的
        quartzCamCopyStr(pErr, nErrBytes, "上一次停流还没有收尾（帧回调仍在执行），稍后再试");
        return 4;                            // 20261110 ZJH 4 = 起流失败
    }
    char szPixFmt[64] = {};                  // 20261110 ZJH 当前像素格式的符号名
    if (itekGetFeature(h, "PixelFormat", szPixFmt, static_cast<int>(sizeof(szPixFmt))) != 0) {
        quartzCamCopyStr(pErr, nErrBytes, "读取 PixelFormat 失败");
        return 2;                            // 20261110 ZJH 2 = 读不出像素格式
    }
    char szMsg[256];                         // 20261110 ZJH 拼错误文字用的缓冲
    if (std::strcmp(szPixFmt, "Mono8") != 0 && std::strcmp(szPixFmt, "Mono10") != 0 &&
        std::strcmp(szPixFmt, "Mono12") != 0 && std::strcmp(szPixFmt, "Mono16") != 0) {
        const size_t nLen = std::strlen(szPixFmt);   // 20261110 ZJH Packed 格式（…Packed / …p）单独说怎么改
        const bool bPacked = std::strstr(szPixFmt, "Packed") != nullptr || (nLen > 0 && szPixFmt[nLen - 1] == 'p');
        if (bPacked)
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s 是 Packed 格式：本插件只收非 Packed 的 Mono10 / Mono12，请把 PixelFormat 改成 Mono10 或 Mono12", szPixFmt);
        else
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s：本插件只收 Mono8 / Mono10 / Mono12 / Mono16（彩色格式待彩色相机验证）", szPixFmt);
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        return 3;                            // 20261110 ZJH 3 = 像素格式不支持
    }
    uint32_t nStreams = 0;                   // 20261110 ZJH 相机的数据流通道数
    if (ItkDevGetStreamCount(p->hDev, &nStreams) != ITKSTATUS_OK || nStreams == 0) {
        quartzCamCopyStr(pErr, nErrBytes, "相机没有图像数据流通道");
        return 4;                            // 20261110 ZJH 4 = 起流失败
    }
    ITKSTREAM hStream = nullptr;             // 20261110 ZJH 新分配的数据流（缓冲按此刻的宽高与像素格式建）
    ITKSTATUS nRc = ItkDevAllocStreamEx(p->hDev, 0, kStreamBuffers, &hStream);
    if (nRc != ITKSTATUS_OK || !hStream) {
        std::snprintf(szMsg, sizeof(szMsg), "ItkDevAllocStreamEx 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        return 4;
    }
    nRc = ItkStreamRegisterCallback(hStream, ITKSTREAM_VAL_EVENT_TYPE_END_OF_FRAME, &itekEndOfFrame, p);   // 20261110 ZJH 帧完成回调，上下文带本实例
    if (nRc != ITKSTATUS_OK) {
        std::snprintf(szMsg, sizeof(szMsg), "ItkStreamRegisterCallback 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        (void)ItkDevFreeStream(hStream);     // 20261110 ZJH 没注册上：释放刚分配的流
        return 4;
    }
    p->hStream = hStream;                    // 20261110 ZJH 控制线程用的那一份
    p->hStreamForCb.store(hStream);          // 20261110 ZJH 回调线程用的那一份
    p->bGrabbing.store(true);                // 20261110 ZJH 先置真再起流：第一帧可能在 ItkStreamStart 返回之前就到
    nRc = ItkStreamStart(hStream, ITKSTREAM_CONTINUOUS);   // 20261110 ZJH 连续取流
    if (nRc != ITKSTATUS_OK) {
        p->bGrabbing.store(false);           // 20261110 ZJH 没起来：撤回，并把流收掉（同样先等在途回调退出；等不到就留着，下次再收）
        (void)releaseStream(p, false);
        std::snprintf(szMsg, sizeof(szMsg), "ItkStreamStart 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        return 4;
    }
    return 0;                                // 20261110 ZJH 取流已开始
}

// 20261110 ZJH 软触发一次：执行「TriggerSoftware」命令，1 = 成功，0 = 失败
int itekSoftTrigger(void* h) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev) return 0;            // 20261110 ZJH 没打开：失败
    return ItkDevExecuteCommand(p->hDev, "TriggerSoftware") == ITKSTATUS_OK ? 1 : 0;
}

// 20261110 ZJH 连着没有：转问 SDK
int itekIsConnected(void* h) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev) return 0;            // 20261110 ZJH 没打开：当没连着
    bool bConnected = false;                 // 20261110 ZJH SDK 填
    if (ItkDevIsConnected(p->hDev, &bConnected) != ITKSTATUS_OK) return 0;   // 20261110 ZJH 问不到：当没连着
    return bConnected ? 1 : 0;
}

// 20261110 ZJH 参数描述（「键=值\n」多行，格式见 CameraAbi.h）：按节点类型取当前值与范围（整数带步长、枚举带全部项），访问权限另问
int itekGetFeatureInfo(void* h, const char* szName, char* pOut, int nOutBytes) {
    ItekCam* p = static_cast<ItekCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->hDev) return 1;            // 20261110 ZJH 未打开
    if (!szName) return 3;                   // 20261110 ZJH 没给名字
    try {
        const std::string strName(szName);                    // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);        // 20261110 ZJH 别名表
        const char* szNode  = szAlias ? szAlias : szName;     // 20261110 ZJH 最终的节点名
        uint8_t nType = ITKFEATURE_VAL_TYPE_UNDEFINED;        // 20261110 ZJH 节点类型
        uint8_t nEnumCount = 0;                               // 20261110 ZJH 枚举项个数
        if (!featureType(p, szNode, &nType, &nEnumCount)) return 3;   // 20261110 ZJH 没有这个节点
        std::string strOut;                                   // 20261110 ZJH 拼好的描述文本
        std::string strVal;                                   // 20261110 ZJH 当前值的文本
        char szBuf[256];                                      // 20261110 ZJH 格式化数值用的缓冲
        switch (nType) {
        case ITKFEATURE_VAL_TYPE_INT32:
        case ITKFEATURE_VAL_TYPE_INT64: {                     // 20261110 ZJH 整数：值、范围、步长
            int64_t nVal = 0;
            ITK_FEATURE_INT64_INFO st{};
            if (ItkDevGetInt64(p->hDev, szNode, &nVal) != ITKSTATUS_OK) return 3;
            if (ItkDevGetInt64FeatureInfo(p->hDev, szNode, &st) != ITKSTATUS_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%lld\nmin=%lld\nmax=%lld\ninc=%lld\n",
                          static_cast<long long>(nVal), static_cast<long long>(st.Min),
                          static_cast<long long>(st.Max), static_cast<long long>(st.Inc));
            strOut = szBuf;
            break;
        }
        case ITKFEATURE_VAL_TYPE_FLOAT:
        case ITKFEATURE_VAL_TYPE_DOUBLE: {                    // 20261110 ZJH 浮点：值、范围
            double dVal = 0;
            ITK_FEATURE_DOUBLE_INFO st{};
            if (ItkDevGetDouble(p->hDev, szNode, &dVal) != ITKSTATUS_OK) return 3;
            if (ItkDevGetDoubleFeatureInfo(p->hDev, szNode, &st) != ITKSTATUS_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%.9g\nmin=%.9g\nmax=%.9g\n", dVal, st.Min, st.Max);
            strOut = szBuf;
            break;
        }
        case ITKFEATURE_VAL_TYPE_ENUM: {                      // 20261110 ZJH 枚举：当前项与全部项的符号名
            if (!featureText(p, szNode, nType, &strVal)) return 3;
            std::string strEntries;                           // 20261110 ZJH 全部项，逗号分隔
            for (uint64_t i = 0; i < nEnumCount; ++i) {
                ITK_FEATURE_ENUM_ENTRY_INFO e{};              // 20261110 ZJH 第 i 项（约 1.2 KB）
                if (ItkDevGetEnumEntryFeatureInfo(p->hDev, szNode, i, &e) != ITKSTATUS_OK) continue;   // 20261110 ZJH 取不到的项跳过
                const std::string strSym = fixedArrToStr(e.ValueStr, sizeof(e.ValueStr));
                if (strSym.empty()) continue;
                if (!strEntries.empty()) strEntries += ",";
                strEntries += strSym;
            }
            strOut = "type=enum\nvalue=" + strVal + "\nentries=" + strEntries + "\n";
            break;
        }
        case ITKFEATURE_VAL_TYPE_BOOL:                        // 20261110 ZJH 布尔：只有当前值
            if (!featureText(p, szNode, nType, &strVal)) return 3;
            strOut = "type=bool\nvalue=" + strVal + "\n";
            break;
        case ITKFEATURE_VAL_TYPE_STRING:                      // 20261110 ZJH 字符串：只有当前值
            if (!featureText(p, szNode, nType, &strVal)) return 3;
            strOut = "type=string\nvalue=" + strVal + "\n";
            break;
        case ITKFEATURE_VAL_TYPE_COMMAND:                     // 20261110 ZJH 命令：没有值
            strOut = "type=command\n";
            break;
        default:
            return 3;                                         // 20261110 ZJH 分类、寄存器等：设备页不编辑
        }
        uint32_t nAccess = ITKFEATURE_VAL_ACCESS_MODE_UNDEFINED;   // 20261110 ZJH 访问权限
        if (ItkDevGetAccessMode(p->hDev, szNode, &nAccess) == ITKSTATUS_OK) {   // 20261110 ZJH 问得到才追加 access 一行
            const char* szAcc = nAccess == ITKFEATURE_VAL_ACCESS_MODE_RW ? "rw"
                              : (nAccess == ITKFEATURE_VAL_ACCESS_MODE_RO ? "ro" : (nAccess == ITKFEATURE_VAL_ACCESS_MODE_WO ? "wo" : "na"));
            strOut += std::string("access=") + szAcc + "\n";
        }
        const int nNeed = static_cast<int>(strOut.size()) + 1;   // 20261110 ZJH 连结尾零一共要多少字节
        if (!pOut || nOutBytes < nNeed) return -nNeed;           // 20261110 ZJH 缓冲不足
        quartzCamCopyStr(pOut, nOutBytes, strOut.c_str());       // 20261110 ZJH 拷进调用方缓冲
        return 0;
    } catch (...) {
        return 9;                                                // 20261110 ZJH 异常不许穿过 C 边界
    }
}

// 20261110 ZJH 函数表：成员顺序必须与 QuartzCameraVTable 一一对应
const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),   // 20261110 ZJH 首成员：本头的完整表大小（1.1 口径）
    itekBrand, itekEnumerate, itekCreate, itekDestroy, itekOpen, itekClose,
    itekSetFeature, itekGetFeature, itekPayloadSize, itekStartGrab, itekStopGrab,
    itekSoftTrigger, itekIsConnected,
    itekGetFeatureInfo   // 20261110 ZJH 1.1
};

}  // namespace

// 20261110 ZJH 导出：ABI 版本号，宿主比对主次版本决定加不加载
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
// 20261110 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
