// 20261110 ZJH 奥普特（OPT Machine Vision）相机插件：真机实现，静态链 SciCamSDK.lib（OPT 的 SciCam SDK）。
// 结构与海康插件 HikCamera.cpp 一一对应（那是本文件的结构样板）：每个 vtable 函数一个实现、g_vtable 表、
// 两个 extern "C" 导出、quartzCamCopyStr 做安全字符串拷贝、异常不出 C 边界。
// 本文件绝不 include Qt/HALCON、绝不链 quartz_abi——相机插件是 C 边界（CameraAbi.h 顶部注释）。
//
// 与海康 SDK 的几处不同（实现时都按这里处理）：
// ① 没有全局初始化 / 反初始化函数，直接枚举即可；
// ② 帧经「payload」对象交付：回调里先 SciCam_Payload_GetAttribute 取宽高 / 像素类型 / 帧号，再 SciCam_Payload_GetImage 取像素指针；
//    注册回调时 autoFree = true，回调返回后 SDK 自己释放 payload；
// ③ 能直接问节点类型（SciCam_GetNodeType），所以读写参数按类型分派，不用海康那样「五种接口挨个试」；
// ④ 枚举结果 SCI_DEVICE_INFO_LIST 是 256 台的定长数组（约 0.8 MB），绝不放栈上；
// ⑤ 掉线经事件回调（SCI_CAM_EVENT_OFFLINE）通知。
#include "CameraAbi.h"

// 20261110 ZJH OPT SDK 头是 GBK 编码、带匿名 union：/utf-8 + /W4 下会报 C4819 / C4828（非法字符）与 C4201（匿名结构），
// 只包住这一行 #include，不放大到本文件其余部分
#pragma warning(push)
#pragma warning(disable : 4201 4819 4828)
#include <SciCam.h>
#pragma warning(pop)

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

// 20261110 ZJH 定长字符数组未必 '\0' 结尾（SCI_DEVICE_GIGE_INFO::serialNumber[16] 这类字段写满时没有终止符，与海康陷阱③同款）：
// 以调用方传入的 nCap（字段的 sizeof）为硬上界，扫到 '\0' 或 nCap 即停，绝不越界读
std::string fixedArrToStr(const unsigned char* p, size_t nCap) {
    if (!p) return std::string();          // 20261110 ZJH 空指针：得空串
    size_t n = 0;                          // 20261110 ZJH 实际长度
    while (n < nCap && p[n] != '\0') ++n;  // 20261110 ZJH 扫到结尾零或字段容量即停
    return std::string(reinterpret_cast<const char*>(p), n);   // 20261110 ZJH 按扫到的长度构造
}

// 20261110 ZJH 同上，给 char 数组用（SCI_NODE_VAL_STRING::val、SCI_NODE_VAL_ENUM_ITEM::desc）
std::string fixedArrToStr(const char* p, size_t nCap) {
    return fixedArrToStr(reinterpret_cast<const unsigned char*>(p), nCap);   // 20261110 ZJH 转到无符号版本
}

// 20261110 ZJH 语义名 → 厂商节点名。表里没有的同名透传（TriggerMode / Gain / Width 等标准 GenICam 名本来就相同）。
// 与海康插件同一张表：宿主与现场脚本对两家相机用同一套名字
const char* vendorNodeName(const std::string& strName) {
    static const std::unordered_map<std::string, const char*> s_map = {
        {"PacketSize",     "GevSCPSPacketSize"},   // 20261110 ZJH 包长：GigE 流通道包大小
        {"PacketDelay",    "GevSCPD"},             // 20261110 ZJH 包间隔
        {"ExposureTimeUs", "ExposureTime"},        // 20261110 ZJH 曝光（微秒）的两种叫法
        {"ExposureTime",   "ExposureTime"},
        {"Model",          "DeviceModelName"},     // 20261110 ZJH 宿主 open 之后问一次型号
    };
    const auto it = s_map.find(strName);                  // 20261110 ZJH 按语义名查表
    return it != s_map.end() ? it->second : nullptr;      // 20261110 ZJH 查不到返回空（同名透传）
}

// 20261110 ZJH setFeature 的布尔分支：宽松接受几种常见写法（宿主固定写 "true" / "false"，现场脚本可能写 1 / On）
bool parseBoolLoose(const std::string& strValue) {
    return strValue == "true" || strValue == "True" || strValue == "TRUE" ||
           strValue == "1" || strValue == "On" || strValue == "on";   // 20261110 ZJH 其余一律当假
}

// 20261110 ZJH 一台设备的标识：GigE 与 USB3 两种传输层的字段在这里统一取出
struct OptDevIdent {
    std::string  strSerial;    // 20261110 ZJH 序列号
    std::string  strModel;     // 20261110 ZJH 型号
    std::string  strUser;      // 20261110 ZJH 用户自定义名
    std::string  strVendor;    // 20261110 ZJH 厂商名
    unsigned int nIp = 0;      // 20261110 ZJH 仅 GigE 有意义；USB3 恒为 0
    bool         bValid = false;   // 20261110 ZJH 既非 GigE 也非 USB3 时为假，调用方跳过这一台
};

// 20261110 ZJH 从一台设备的枚举信息里取出标识
OptDevIdent identOf(const SCI_DEVICE_INFO& info) {
    OptDevIdent id;   // 20261110 ZJH 缺省无效
    if (info.tlType == SciCam_TLType_Gige) {            // 20261110 ZJH GigE 相机
        const SCI_DEVICE_GIGE_INFO& g = info.info.gigeInfo;   // 20261110 ZJH 联合体里的 GigE 那一支
        id.strSerial = fixedArrToStr(g.serialNumber, sizeof(g.serialNumber));
        id.strModel  = fixedArrToStr(g.modelName, sizeof(g.modelName));
        id.strUser   = fixedArrToStr(g.userDefineName, sizeof(g.userDefineName));
        id.strVendor = fixedArrToStr(g.manufactureName, sizeof(g.manufactureName));
        id.nIp       = g.ip;      // 20261110 ZJH 当前 IP
        id.bValid    = true;      // 20261110 ZJH 标识有效
    } else if (info.tlType == SciCam_TLType_Usb3) {     // 20261110 ZJH USB3 相机
        const SCI_DEVICE_USB3_INFO& u = info.info.usb3Info;   // 20261110 ZJH 联合体里的 USB3 那一支
        id.strSerial = fixedArrToStr(u.serialNumber, sizeof(u.serialNumber));
        id.strModel  = fixedArrToStr(u.modelName, sizeof(u.modelName));
        id.strUser   = fixedArrToStr(u.userDefineName, sizeof(u.userDefineName));
        id.strVendor = fixedArrToStr(u.manufactureName, sizeof(u.manufactureName));
        id.bValid    = true;      // 20261110 ZJH 标识有效
    }
    // 20261110 ZJH 只认 OPT 自己的相机。SciCam SDK 走通用 GigE Vision 发现，会把同一网段上别家的相机也列出来
    // （11-10 真机：埃科 UA20MARGV-9M 被列成了 OPT 品牌）——那些相机归各自品牌的插件管，这里不列、也不许按序列号打开
    if (id.bValid) {
        std::string strUpper = id.strVendor;   // 20261110 ZJH 厂商名转大写再比（实测原文是「OPT Machine Vision」）
        for (char& c : strUpper) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        // 20261110 ZJH 要「以 OPT 开头」而不是「含有 OPT」：埃科的厂商名「I-TEK OptoElectronics」里也有 opt 三个字母（11-10 实测被误认）
        if (strUpper.rfind("OPT", 0) != 0) id.bValid = false;   // 20261110 ZJH 不以 OPT 开头：不是本插件的相机
    }
    return id;   // 20261110 ZJH 其余传输层（CameraLink 采集卡等）：bValid 保持假
}

// 20261110 ZJH 枚举 GigE 与 USB3 相机。列表约 0.8 MB，放堆上；枚举失败交回空指针
std::unique_ptr<SCI_DEVICE_INFO_LIST> discover() {
    auto pList = std::make_unique<SCI_DEVICE_INFO_LIST>();   // 20261110 ZJH 值初始化：count = 0
    // 20261110 ZJH 只搜 GigE 与 USB3（0 = 搜全部，会把 CameraLink 采集卡也扫一遍，慢且用不上）
    if (SciCam_DiscoveryDevices(pList.get(), SciCam_TLType_Gige | SciCam_TLType_Usb3) != SCI_CAMERA_OK) return nullptr;
    if (pList->count > 256) pList->count = 256;              // 20261110 ZJH 防御：数组只有 256 项，不信任 SDK 写回的台数
    return pList;                                            // 20261110 ZJH 交回列表
}

// 20261110 ZJH 一台 OPT 相机实例的状态：create 时 new 出来，宿主拿的句柄就是它的地址
struct OptCam {
    void*                pHandle = nullptr;   // 20261110 ZJH SciCam_CreateDevice 交回的句柄；空 = 尚未成功 open()
    QuartzCameraHostApi  api{};               // 20261110 ZJH open() 时整份写入一次，取流期间不再变（回调线程无锁读）
    std::atomic<bool>    bGrabbing{false};    // 20261110 ZJH 起流成功后为真；stopGrab 最先置假，回调据此放弃这一帧
    std::atomic<int>     nInCallback{0};      // 20261110 ZJH 正在执行取流回调或事件回调函数体的线程数
    std::atomic<bool>    bOffline{false};     // 20261110 ZJH 收到掉线事件后为真；open 成功时清掉
};

// 20261110 ZJH RAII 计数器：进回调函数体加一，任何路径退出都减一。让 optStopGrab 能数出有没有回调在途
// （与海康插件 InCallbackGuard 同一道理：不依赖「StopGrabbing 返回时在途回调已经跑完」这个 SDK 没有写明的承诺）
struct InCallbackGuard {
    std::atomic<int>& n;   // 20261110 ZJH 被计数的原子量
    explicit InCallbackGuard(std::atomic<int>& counter) : n(counter) { n.fetch_add(1); }   // 20261110 ZJH 进回调加一
    ~InCallbackGuard() { n.fetch_sub(1); }                                                 // 20261110 ZJH 退出减一
    InCallbackGuard(const InCallbackGuard&) = delete;              // 20261110 ZJH 禁拷贝：多一份就多减一次
    InCallbackGuard& operator=(const InCallbackGuard&) = delete;   // 20261110 ZJH 禁赋值
};

// 20261110 ZJH 取流回调（SDK 自己的采集线程上）：取属性 → 核格式 → 借块 → 拷像素 → onFrame。
// 绝不抛异常、绝不阻塞、绝不调 SDK 的控制函数。payload 由 SDK 在回调返回后释放（注册时 autoFree = true）
void SCICALL optPayloadCallback(void* pPayload, void* pTag) {
    OptCam* p = static_cast<OptCam*>(pTag);            // 20261110 ZJH 注册回调时传的上下文就是本实例
    if (!p || !pPayload) return;                       // 20261110 ZJH 防御：p 判空排最前，没有它没法碰计数器
    InCallbackGuard guard(p->nInCallback);             // 20261110 ZJH 先计数、再检查 bGrabbing，顺序不能反（见海康插件同处注释）
    if (!p->bGrabbing.load()) return;                  // 20261110 ZJH stopGrab 已在收尾：这一帧不处理
    if (!p->api.acquireBlock || !p->api.onFrame) return;   // 20261110 ZJH 宿主函数表不完整：没法交帧

    SCI_CAM_PAYLOAD_ATTRIBUTE attr{};                  // 20261110 ZJH 这一帧的属性
    if (SciCam_Payload_GetAttribute(pPayload, &attr) != SCI_CAMERA_OK) return;   // 20261110 ZJH 取不到属性：丢这一帧
    if (attr.payloadMode != SciCam_PayloadMode_2D) return;                       // 20261110 ZJH 只收二维图像（3D 轮廓等不收）

    // 20261110 ZJH 按像素类型定每像素字节数、格式码与有效位数：只收 Mono8 与非 Packed 的 Mono10 / 12 / 16（16 位容器、低位对齐）
    unsigned long long nBpp       = 1;                  // 20261110 ZJH 每像素字节数
    unsigned int       nPixFmt    = QUARTZ_PIX_MONO8;   // 20261110 ZJH 交给宿主的格式码
    unsigned int       nValidBits = 8;                  // 20261110 ZJH 有效位数
    switch (attr.imgAttr.pixelType) {
    case Mono8:  break;                                                               // 20261110 ZJH 用上面的缺省值
    case Mono10: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 10; break;       // 20261110 ZJH 16 位容器装 10 位
    case Mono12: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 12; break;       // 20261110 ZJH 16 位容器装 12 位
    case Mono16: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 16; break;       // 20261110 ZJH 16 位全有效
    default:     // 20261110 ZJH Packed、Bayer、彩色等：不收（startGrab 已拦，这里再兜一次）
        if (p->api.log) p->api.log(p->api.pUser, 2, "unsupported pixel type in frame (only Mono8 / Mono10 / Mono12 / Mono16)");   // 2 = Warn
        return;  // 20261110 ZJH 还没借块，直接丢
    }
    const unsigned long long nWidth  = attr.imgAttr.width;    // 20261110 ZJH 图宽
    const unsigned long long nHeight = attr.imgAttr.height;   // 20261110 ZJH 图高
    // 20261110 ZJH 尺寸防御：0 或大得离谱（超过 int）都丢——下面要转成 int 交给宿主
    if (nWidth == 0 || nHeight == 0 || nWidth > 0x7FFFFFFFull || nHeight > 0x7FFFFFFFull) return;
    void* pImg = nullptr;                              // 20261110 ZJH 像素首地址（SDK 的缓冲）
    if (SciCam_Payload_GetImage(pPayload, &pImg) != SCI_CAMERA_OK || !pImg) return;   // 20261110 ZJH 取不到像素：丢这一帧

    const unsigned long long nRowBytes = nWidth * nBpp;          // 20261110 ZJH 一行像素的字节数
    const unsigned long long nNeed = nRowBytes * nHeight;        // 20261110 ZJH 紧排后一帧的字节数
    unsigned long long nBytes = 0;                               // 20261110 ZJH 借到的块的真实容量
    unsigned char* pBlock = p->api.acquireBlock(p->api.pUser, &nBytes);   // 20261110 ZJH 向宿主借一块池内存
    if (!pBlock) return;   // 20261110 ZJH 池空：直接丢帧，绝不自己分配（CameraAbi.h 的约定）
    if (nBytes < nNeed) {  // 20261110 ZJH 块装不下（取流期间有人把图改大了）：还回去，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small for frame");   // 2 = Warn
        return;            // 20261110 ZJH 丢这一帧
    }
    // 20261110 ZJH 行尾填充（paddingX）：为 0 时整帧紧排，一次拷完；非 0 时逐行拷、跳过每行尾部的填充字节
    if (attr.imgAttr.paddingX == 0) {
        std::memcpy(pBlock, pImg, static_cast<size_t>(nNeed));   // 20261110 ZJH 整帧拷进借来的块
    } else {
        const unsigned char* pSrc = static_cast<const unsigned char*>(pImg);   // 20261110 ZJH 源行首
        const unsigned long long nStride = nRowBytes + attr.imgAttr.paddingX;  // 20261110 ZJH 源每行的步长
        for (unsigned long long y = 0; y < nHeight; ++y) {                     // 20261110 ZJH 逐行拷
            std::memcpy(pBlock + y * nRowBytes, pSrc + y * nStride, static_cast<size_t>(nRowBytes));
        }
    }

    QuartzRawFrameC f{};   // 20261110 ZJH 交给宿主的帧描述，先全部清零
    f.pData        = pBlock;                          // 20261110 ZJH 像素在借来的块里
    f.nWidth       = static_cast<int>(nWidth);        // 20261110 ZJH 图宽
    f.nHeight      = static_cast<int>(nHeight);       // 20261110 ZJH 图高
    f.nChannels    = 1;                               // 20261110 ZJH 只收单通道格式
    f.nPixelFormat = nPixFmt;                         // 20261110 ZJH 1.1 帧尾：像素格式
    f.nValidBits   = nValidBits;                      // 20261110 ZJH 1.1 帧尾：有效位数
    f.nFrameId     = attr.frameID;                    // 20261110 ZJH 相机给的帧号
    // 20261110 ZJH 时间戳：SDK 头只写「时间戳」没标单位。11-10 真机（OPT-CC1-M200-GR0-10）实测帧间隔约 172.6 ms 时
    // 相邻两帧的时间戳差 1,725,785——单位是 0.1 微秒（100 ns），除以 10 换成 QuartzRawFrameC::nTsUs 要的微秒
    f.nTsUs        = static_cast<long long>(attr.timeStamp / 10);
    // 20261110 ZJH 本帧丢包数；SDK 另报「不完整」时至少记 1，免得宿主把残帧当完整帧
    const unsigned long long nLost = attr.lostPacketCount > 0xFFFFFFFFull ? 0xFFFFFFFFull : attr.lostPacketCount;
    f.nLostPacket  = (!attr.isComplete && nLost == 0) ? 1u : static_cast<unsigned int>(nLost);
    p->api.onFrame(p->api.pUser, &f);                 // 20261110 ZJH 交出这一帧
}

// 20261110 ZJH 事件回调（SDK 线程上）：只关心掉线。只置一个原子标志，不调 SDK、不调宿主
void SCICALL optEventCallback(PSCI_CAM_EVENT pEvt, void* pTag) {
    OptCam* p = static_cast<OptCam*>(pTag);                          // 20261110 ZJH 注册时传的上下文
    if (!p || !pEvt) return;                                         // 20261110 ZJH 防御
    InCallbackGuard guard(p->nInCallback);                           // 20261110 ZJH 也计入在途回调：optClose 摘掉回调后要等它退出才许删实例
    if (pEvt->id == SCI_CAM_EVENT_OFFLINE) p->bOffline.store(true);  // 20261110 ZJH 掉线：isConnected 从此报 0，宿主的看门狗据此重连
}

const char* optBrand(void) { return "OPT"; }   // 20261110 ZJH 品牌名，宿主按它登记插件

// 20261110 ZJH 枚举 OPT 相机：每台一行「序列号\t型号\t品牌」，返回台数。缓冲不足返回负的所需字节数
int optEnumerate(char* pBuf, int nBufBytes) {
    try {   // 20261110 ZJH 构造字符串 / 分配列表可能抛，异常不许穿过 C 边界
        const std::unique_ptr<SCI_DEVICE_INFO_LIST> pList = discover();   // 20261110 ZJH 枚举（约 0.8 MB，在堆上）
        if (!pList) return 0;                    // 20261110 ZJH 枚举本身失败：当 0 台
        std::string strAll;                      // 20261110 ZJH 拼好的全部行
        int nCount = 0;                          // 20261110 ZJH 认得的台数
        for (unsigned int i = 0; i < pList->count; ++i) {   // 20261110 ZJH 逐台取标识
            const OptDevIdent id = identOf(pList->pDevInfo[i]);
            if (!id.bValid) continue;            // 20261110 ZJH 传输层不认识：跳过
            strAll += id.strSerial; strAll += '\t'; strAll += id.strModel; strAll += "\tOPT\n";   // 20261110 ZJH 一行一台
            ++nCount;                            // 20261110 ZJH 记一台
        }
        const int nNeed = static_cast<int>(strAll.size()) + 1;   // 20261110 ZJH 连结尾零一共要多少字节
        if (!pBuf || nBufBytes < nNeed) return -nNeed;           // 20261110 ZJH 缓冲不足：按约定返回所需字节数的相反数
        quartzCamCopyStr(pBuf, nBufBytes, strAll.c_str());       // 20261110 ZJH 拷进调用方缓冲
        return nCount;                           // 20261110 ZJH 台数（没有相机时为 0）
    } catch (...) {
        return -1;                               // 20261110 ZJH 异常：按「需要至少 1 字节」上报，调用方落到 <= 0 分支
    }
}

// 20261110 ZJH 新建实例：new 失败接住转成空指针
void* optCreate(void) {
    try { return new OptCam(); } catch (...) { return nullptr; }   // 20261110 ZJH 异常不出 C 边界
}

// 20261110 ZJH 停止取流：① 先把 bGrabbing 置假（回调自己放弃后续帧）② 叫 SDK 停（只挡「发起新的回调」）
// ③ 有界自旋等在途回调数归零（真正的同步点，上限 2 s，超时记一条 Error 后照常返回）。
// 幂等门只挡重复调 SDK；③ 无条件执行——optClose 里的第二次调用因此能给第一次没等够的情况兜底
void optStopGrab(void* h) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p) return;                        // 20261110 ZJH 空句柄忽略
    const bool bWasGrabbing = p->bGrabbing.exchange(false);                    // 20261110 ZJH ①：由真变假的这一次才调 SDK
    if (bWasGrabbing && p->pHandle) (void)SciCam_StopGrabbing(p->pHandle);     // 20261110 ZJH ②：失败没有更好的补救
    const auto tpDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);   // 20261110 ZJH ③ 的上限
    while (p->nInCallback.load() != 0 && std::chrono::steady_clock::now() < tpDeadline) {         // 20261110 ZJH 每 1 ms 看一次
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (p->nInCallback.load() != 0 && p->api.log) {   // 20261110 ZJH 等满上限还有回调在途
        p->api.log(p->api.pUser, 3, "callback still in flight after StopGrabbing");   // 3 = Error
    }
}

// 20261110 ZJH 关相机：先停流并等在途回调退出，再摘回调、关设备、删句柄
void optClose(void* h) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p) return;                        // 20261110 ZJH 空句柄忽略
    optStopGrab(h);                        // 20261110 ZJH 保证回调不再碰这个实例（见 optStopGrab 注释）
    if (p->pHandle) {                      // 20261110 ZJH 打开过才收
        (void)SciCam_RegisterPayloadCallBack(p->pHandle, nullptr, nullptr, true);   // 20261110 ZJH 摘取流回调（官方示例的注销写法）
        (void)SciCam_RegisterEventCallback(p->pHandle, nullptr, nullptr);           // 20261110 ZJH 摘事件回调
        // 20261110 ZJH 摘掉之后再等一轮在途回调（掉线事件可能正好在路上）：上限 2 s，等不到照常往下关——不能无限等
        const auto tpDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
        while (p->nInCallback.load() != 0 && std::chrono::steady_clock::now() < tpDeadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));   // 20261110 ZJH 每 1 ms 看一次
        }
        (void)SciCam_CloseDevice(p->pHandle);     // 20261110 ZJH 关设备，失败也没有补救
        (void)SciCam_DeleteDevice(p->pHandle);    // 20261110 ZJH 删 SDK 句柄
        p->pHandle = nullptr;                     // 20261110 ZJH 回到未打开状态，可再 open
    }
}

// 20261110 ZJH 销毁实例：先关，再释放内存
void optDestroy(void* h) {
    if (!h) return;                    // 20261110 ZJH 空句柄忽略
    optClose(h);                       // 20261110 ZJH 停流、关设备
    delete static_cast<OptCam*>(h);    // 20261110 ZJH 释放 create 时 new 出来的实例
}

// 20261110 ZJH 打开失败时的善后：删掉刚建的 SDK 句柄，回到未打开状态
void dropHandle(OptCam* p, bool bOpened) {
    if (bOpened) (void)SciCam_CloseDevice(p->pHandle);   // 20261110 ZJH 已经打开过：先关设备
    (void)SciCam_DeleteDevice(p->pHandle);               // 20261110 ZJH 删句柄，免得泄漏
    p->pHandle = nullptr;                                // 20261110 ZJH 保持未打开状态
}

// 20261110 ZJH 打开相机：按序列号或用户自定义名找到设备，建句柄、打开、注册取流与事件回调。0 = 成功，非 0 时原因写进 pErr
int optOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }   // 20261110 ZJH 1 = 参数为空
    if (p->pHandle) return 0;              // 20261110 ZJH 已经打开：直接成功（不重复建句柄，免得泄漏第一次的）
    try {   // 20261110 ZJH 从枚举到匹配全程在构造字符串与容器，异常不许穿过 C 边界
        const std::unique_ptr<SCI_DEVICE_INFO_LIST> pList = discover();   // 20261110 ZJH 重新枚举一次拿原始设备信息（CreateDevice 要它）
        std::vector<std::pair<OptDevIdent, SCI_DEVICE_INFO*>> vecDevices;  // 20261110 ZJH 认得的设备：标识 + 原始信息指针
        if (pList) {
            for (unsigned int i = 0; i < pList->count; ++i) {   // 20261110 ZJH 逐台取标识
                OptDevIdent id = identOf(pList->pDevInfo[i]);
                if (!id.bValid) continue;                       // 20261110 ZJH 传输层不认识：跳过
                vecDevices.emplace_back(std::move(id), &pList->pDevInfo[i]);
            }
        }
        if (vecDevices.empty()) {   // 20261110 ZJH 一台都没有
            quartzCamCopyStr(pErr, nErrBytes, "未枚举到任何 OPT 相机");
            return 2;               // 20261110 ZJH 2 = 没枚举到相机
        }
        const std::string strWant(szSerial ? szSerial : "");   // 20261110 ZJH 要找的序列号或用户名
        SCI_DEVICE_INFO* pTarget = nullptr;                    // 20261110 ZJH 找到的那台的原始信息
        OptDevIdent identTarget;                               // 20261110 ZJH 找到的那台的标识（打日志用）
        if (strWant.empty()) {                                 // 20261110 ZJH 没指定：取第一台
            pTarget = vecDevices.front().second; identTarget = vecDevices.front().first;
        } else {
            for (const auto& kv : vecDevices) {                // 20261110 ZJH 先按序列号找
                if (kv.first.strSerial == strWant) { pTarget = kv.second; identTarget = kv.first; break; }
            }
            if (!pTarget) {                                    // 20261110 ZJH 再按用户自定义名找（现场常给相机起别名）
                for (const auto& kv : vecDevices) {
                    if (kv.first.strUser == strWant) { pTarget = kv.second; identTarget = kv.first; break; }
                }
            }
        }
        if (!pTarget) {   // 20261110 ZJH 都没找到：错误文字列出看得见的每台「序列号/用户名」
            std::string strAvail;
            for (size_t i = 0; i < vecDevices.size(); ++i) {
                if (i) strAvail += "; ";
                strAvail += vecDevices[i].first.strSerial + "/" + vecDevices[i].first.strUser;
            }
            const std::string strMsg = "未找到序列号或用户名 " + strWant + "，可见（序列号/用户名）：" + strAvail;
            quartzCamCopyStr(pErr, nErrBytes, strMsg.c_str());
            return 3;     // 20261110 ZJH 3 = 没找到指定的相机
        }

        char szBuf[320];  // 20261110 ZJH 拼错误文字用的缓冲
        unsigned int nRc = SciCam_CreateDevice(&p->pHandle, pTarget);   // 20261110 ZJH 按选中的设备信息建 SDK 句柄
        if (nRc != SCI_CAMERA_OK || !p->pHandle) {
            std::snprintf(szBuf, sizeof(szBuf), "SciCam_CreateDevice 失败，错误码 %u", nRc);
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            p->pHandle = nullptr;   // 20261110 ZJH 保持未打开状态
            return 4;               // 20261110 ZJH 4 = 建句柄失败
        }
        nRc = SciCam_OpenDevice(p->pHandle);   // 20261110 ZJH 打开设备
        if (nRc != SCI_CAMERA_OK) {
            // 20261110 ZJH 最常见的两个原因直接说出来：被别的程序占着、相机 IP 与网卡不在同一网段
            std::snprintf(szBuf, sizeof(szBuf), "SciCam_OpenDevice 失败，错误码 %u（先看是否被 OPT Camera Viewer 或别的程序打开着；"
                          "GigE 相机再看它的 IP 与本机网卡是否同一网段）", nRc);
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            dropHandle(p, false);   // 20261110 ZJH 没打开成功：删句柄
            return 5;               // 20261110 ZJH 5 = 打开设备失败
        }
        // 20261110 ZJH 注册取流回调，上下文带本实例；autoFree = true：回调返回后 SDK 自己释放 payload
        nRc = SciCam_RegisterPayloadCallBack(p->pHandle, &optPayloadCallback, p, true);
        if (nRc != SCI_CAMERA_OK) {
            std::snprintf(szBuf, sizeof(szBuf), "SciCam_RegisterPayloadCallBack 失败，错误码 %u", nRc);
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            dropHandle(p, true);    // 20261110 ZJH 已打开：关设备、删句柄
            return 6;               // 20261110 ZJH 6 = 注册取流回调失败
        }
        p->bOffline.store(false);   // 20261110 ZJH 新连接：清掉上一次的掉线标志
        (void)SciCam_RegisterEventCallback(p->pHandle, &optEventCallback, p);   // 20261110 ZJH 掉线事件；注册不上不算打开失败（只是少了掉线通知）
        p->api = *pApi;             // 20261110 ZJH 整份拷走，回调线程从此按这份读

        // 20261110 ZJH open 成功后打一行诊断日志（Info）：厂商、型号、序列号、用户名
        std::snprintf(szBuf, sizeof(szBuf), "opened: vendor=%s model=%s serial=%s user=%s",
                      identTarget.strVendor.c_str(), identTarget.strModel.c_str(),
                      identTarget.strSerial.c_str(), identTarget.strUser.c_str());
        if (p->api.log) p->api.log(p->api.pUser, 1, szBuf);   // 1 = Info
        // 20261110 ZJH open 到此结束：不下发任何触发 / 曝光 / 像素格式默认值，全部交给宿主显式 setFeature（海康陷阱 #2 的教训）
        return 0;
    } catch (...) {
        quartzCamCopyStr(pErr, nErrBytes, "exception");
        return 9;   // 20261110 ZJH 9 = 内部异常
    }
}

// 20261110 ZJH 按名字写一个参数（值是文本）：先问节点类型，再按类型调对应的接口。0 = 成功
int optSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg or camera not open"); return 1; }
    try {   // 20261110 ZJH 构造字符串可能抛
        const std::string strName(szName);                         // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);             // 20261110 ZJH 别名表：命中用厂商节点名
        const std::string strNode = szAlias ? szAlias : strName;   // 20261110 ZJH 最终要写的节点名
        // 20261110 ZJH 写曝光 / 增益前先关自动（GenICam 里 Auto = Continuous 时这两个节点只读）；没有 Auto 节点的机型失败忽略
        if (strNode == "ExposureTime") (void)SciCam_SetEnumValueByString(p->pHandle, "ExposureAuto", "Off");
        else if (strNode == "Gain")    (void)SciCam_SetEnumValueByString(p->pHandle, "GainAuto", "Off");

        SciCamNodeType eType = SciCam_NodeType_Unknown;            // 20261110 ZJH 节点类型，由 SDK 填
        unsigned int nRc = SciCam_GetNodeType(p->pHandle, strNode.c_str(), &eType);   // 20261110 ZJH 先问类型
        char szBuf[160];                                           // 20261110 ZJH 拼错误文字用的缓冲
        if (nRc != SCI_CAMERA_OK) {                                // 20261110 ZJH 问不到：没有这个节点
            std::snprintf(szBuf, sizeof(szBuf), "相机没有参数 %s（错误码 %u）", strNode.c_str(), nRc);
            quartzCamCopyStr(pErr, nErrBytes, szBuf);
            return 6;                                              // 20261110 ZJH 6 = 没有这个参数
        }
        char* pEnd = nullptr;                                      // 20261110 ZJH 数值解析停下的位置
        switch (eType) {
        case SciCam_NodeType_Enum:                                 // 20261110 ZJH 枚举：按符号名写
            nRc = SciCam_SetEnumValueByString(p->pHandle, strNode.c_str(), szValue);
            break;
        case SciCam_NodeType_Int: {                                // 20261110 ZJH 整数：先按十进制整数解析，不行再按浮点取整（宿主可能给 "1000.0"）
            long long nVal = std::strtoll(szValue, &pEnd, 10);
            if (pEnd == szValue || *pEnd != '\0') {
                const double dVal = std::strtod(szValue, &pEnd);
                if (pEnd == szValue) { quartzCamCopyStr(pErr, nErrBytes, "值不是数字"); return 7; }   // 20261110 ZJH 7 = 值被拒
                nVal = static_cast<long long>(dVal >= 0 ? dVal + 0.5 : dVal - 0.5);                   // 20261110 ZJH 四舍五入
            }
            nRc = SciCam_SetIntValue(p->pHandle, strNode.c_str(), nVal);
            break;
        }
        case SciCam_NodeType_Float: {                              // 20261110 ZJH 浮点
            const double dVal = std::strtod(szValue, &pEnd);
            if (pEnd == szValue) { quartzCamCopyStr(pErr, nErrBytes, "值不是数字"); return 7; }
            nRc = SciCam_SetFloatValue(p->pHandle, strNode.c_str(), dVal);
            break;
        }
        case SciCam_NodeType_Bool:                                 // 20261110 ZJH 布尔：宽松写法
            nRc = SciCam_SetBoolValue(p->pHandle, strNode.c_str(), parseBoolLoose(std::string(szValue)));
            break;
        case SciCam_NodeType_String:                               // 20261110 ZJH 字符串：原样写
            nRc = SciCam_SetStringValue(p->pHandle, strNode.c_str(), szValue);
            break;
        case SciCam_NodeType_Cmd:                                  // 20261110 ZJH 命令：值不用，执行一次
            nRc = SciCam_SetCommandValue(p->pHandle, strNode.c_str());
            break;
        default:                                                   // 20261110 ZJH 分类、寄存器等：不能按值写
            quartzCamCopyStr(pErr, nErrBytes, "这个参数的类型不能直接写");
            return 7;
        }
        if (nRc == SCI_CAMERA_OK) return 0;                        // 20261110 ZJH 写成功
        std::snprintf(szBuf, sizeof(szBuf), "相机拒绝了 %s = %s（错误码 %u）", strNode.c_str(), szValue, nRc);
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        return 7;                                                  // 20261110 ZJH 7 = 值被拒（只读、越界、取流中不许改等）
    } catch (...) {
        quartzCamCopyStr(pErr, nErrBytes, "exception");
        return 9;                                                  // 20261110 ZJH 9 = 内部异常
    }
}

// 20261110 ZJH 枚举节点当前项的符号名：在全部项里找数值等于当前值的那一项；找不到交空串
std::string enumCurrentSymbol(const SCI_NODE_VAL_ENUM& st) {
    const unsigned int nItems = st.itemCount > 64 ? 64u : st.itemCount;   // 20261110 ZJH 数组只有 64 项，不信任 SDK 写回的个数
    for (unsigned int i = 0; i < nItems; ++i) {
        if (st.items[i].val == st.nVal) return fixedArrToStr(st.items[i].desc, sizeof(st.items[i].desc));   // 20261110 ZJH 找到当前项
    }
    return std::string();   // 20261110 ZJH 没找到
}

// 20261110 ZJH 按名字读一个参数，值以文本写进输出缓冲：0 = 成功，1 = 参数为空或没打开，3 = 读不出，9 = 内部异常
int optGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle || !szName) return 1;
    try {
        const std::string strName(szName);                         // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);             // 20261110 ZJH 别名表
        const std::string strNode = szAlias ? szAlias : strName;   // 20261110 ZJH 最终要读的节点名
        SciCamNodeType eType = SciCam_NodeType_Unknown;            // 20261110 ZJH 节点类型
        if (SciCam_GetNodeType(p->pHandle, strNode.c_str(), &eType) != SCI_CAMERA_OK) return 3;   // 20261110 ZJH 没有这个节点
        char szBuf[64];                                            // 20261110 ZJH 印数值用的缓冲
        switch (eType) {
        case SciCam_NodeType_Int: {                                // 20261110 ZJH 整数：十进制
            SCI_NODE_VAL_INT st{};
            if (SciCam_GetIntValue(p->pHandle, strNode.c_str(), &st) != SCI_CAMERA_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "%lld", static_cast<long long>(st.nVal));
            quartzCamCopyStr(pOut, nOutBytes, szBuf);
            return 0;
        }
        case SciCam_NodeType_Float: {                              // 20261110 ZJH 浮点：%g 只印必要位数
            SCI_NODE_VAL_FLOAT st{};
            if (SciCam_GetFloatValue(p->pHandle, strNode.c_str(), &st) != SCI_CAMERA_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "%g", st.dVal);
            quartzCamCopyStr(pOut, nOutBytes, szBuf);
            return 0;
        }
        case SciCam_NodeType_Bool: {                               // 20261110 ZJH 布尔：true / false
            bool bVal = false;
            if (SciCam_GetBoolValue(p->pHandle, strNode.c_str(), &bVal) != SCI_CAMERA_OK) return 3;
            quartzCamCopyStr(pOut, nOutBytes, bVal ? "true" : "false");
            return 0;
        }
        case SciCam_NodeType_String: {                             // 20261110 ZJH 字符串：定长数组有界取
            const auto pSt = std::make_unique<SCI_NODE_VAL_STRING>();   // 20261110 ZJH 1 KB，放堆上
            if (SciCam_GetStringValue(p->pHandle, strNode.c_str(), pSt.get()) != SCI_CAMERA_OK) return 3;
            quartzCamCopyStr(pOut, nOutBytes, fixedArrToStr(pSt->val, sizeof(pSt->val)).c_str());
            return 0;
        }
        case SciCam_NodeType_Enum: {                               // 20261110 ZJH 枚举：交当前项的符号名，取不到退回数值
            const auto pSt = std::make_unique<SCI_NODE_VAL_ENUM>();     // 20261110 ZJH 约 17 KB，放堆上
            if (SciCam_GetEnumValue(p->pHandle, strNode.c_str(), pSt.get()) != SCI_CAMERA_OK) return 3;
            const std::string strSym = enumCurrentSymbol(*pSt);
            if (!strSym.empty()) { quartzCamCopyStr(pOut, nOutBytes, strSym.c_str()); return 0; }
            std::snprintf(szBuf, sizeof(szBuf), "%lld", static_cast<long long>(pSt->nVal));
            quartzCamCopyStr(pOut, nOutBytes, szBuf);
            return 0;
        }
        default:
            return 3;   // 20261110 ZJH 命令、分类、寄存器：没有可读的值
        }
    } catch (...) {
        return 9;       // 20261110 ZJH 没有 pErr 可写，靠非零返回码告诉调用方失败
    }
}

// 20261110 ZJH 开始取流：先核像素格式（只收 Mono8 / 10 / 12 / 16），再叫 SDK 开始。已在取流直接当成功
int optStartGrab(void* h, char* pErr, int nErrBytes) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing.load()) return 0;     // 20261110 ZJH 幂等
    char szPixFmt[64] = {};                // 20261110 ZJH 当前像素格式的符号名
    if (optGetFeature(h, "PixelFormat", szPixFmt, static_cast<int>(sizeof(szPixFmt))) != 0) {
        quartzCamCopyStr(pErr, nErrBytes, "读取 PixelFormat 失败");
        return 2;                          // 20261110 ZJH 2 = 读不出像素格式
    }
    if (std::strcmp(szPixFmt, "Mono8") != 0 && std::strcmp(szPixFmt, "Mono10") != 0 &&
        std::strcmp(szPixFmt, "Mono12") != 0 && std::strcmp(szPixFmt, "Mono16") != 0) {
        char szMsg[256];                   // 20261110 ZJH 拼错误文字用的缓冲
        // 20261110 ZJH Packed 格式（Mono10p / Mono12p / …Packed）单独说怎么改；其余（Bayer、彩色）列出支持的格式
        const size_t nLen = std::strlen(szPixFmt);
        const bool bPacked = std::strstr(szPixFmt, "Packed") != nullptr || (nLen > 0 && szPixFmt[nLen - 1] == 'p');
        if (bPacked)
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s 是 Packed 格式：本插件只收非 Packed 的 Mono10 / Mono12，请把 PixelFormat 改成 Mono10 或 Mono12", szPixFmt);
        else
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s：本插件只收 Mono8 / Mono10 / Mono12 / Mono16（彩色格式待彩色相机验证）", szPixFmt);
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        return 3;                          // 20261110 ZJH 3 = 像素格式不支持
    }
    // 20261110 ZJH 先置真再起流：SDK 可能在 StartGrabbing 返回之前就送来第一帧，回调读到假会把它丢掉
    p->bGrabbing.store(true);
    const unsigned int nRc = SciCam_StartGrabbing(p->pHandle);   // 20261110 ZJH 叫 SDK 开始取流
    if (nRc != SCI_CAMERA_OK) {
        p->bGrabbing.store(false);         // 20261110 ZJH 没起来：撤回
        char szBuf[96];
        std::snprintf(szBuf, sizeof(szBuf), "SciCam_StartGrabbing 失败，错误码 %u", nRc);
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        return 4;                          // 20261110 ZJH 4 = SDK 开始取流失败
    }
    return 0;                              // 20261110 ZJH 取流已开始
}

// 20261110 ZJH 一帧要多少字节（宿主按它备块）：读「PayloadSize」节点，未打开或读不出返回 -1
long long optPayloadSize(void* h) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return -1;      // 20261110 ZJH 未打开
    SCI_NODE_VAL_INT st{};                 // 20261110 ZJH 整型节点的当前值与范围
    if (SciCam_GetIntValue(p->pHandle, "PayloadSize", &st) != SCI_CAMERA_OK) return -1;   // 20261110 ZJH 读不出
    return static_cast<long long>(st.nVal);   // 20261110 ZJH 当前一帧的字节数
}

// 20261110 ZJH 软触发一次：执行「TriggerSoftware」命令，1 = 成功，0 = 失败
int optSoftTrigger(void* h) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 0;       // 20261110 ZJH 没打开：失败
    return SciCam_SetCommandValue(p->pHandle, "TriggerSoftware") == SCI_CAMERA_OK ? 1 : 0;
}

// 20261110 ZJH 连着没有：没收到掉线事件、且 SDK 说设备开着，才算连着
int optIsConnected(void* h) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 0;       // 20261110 ZJH 没打开：当没连着
    if (p->bOffline.load()) return 0;      // 20261110 ZJH 收到过掉线事件
    return SciCam_IsDeviceOpen(p->pHandle) ? 1 : 0;
}

// 20261110 ZJH 参数描述（「键=值\n」多行，格式见 CameraAbi.h）：按节点类型取当前值与范围（整数带步长、枚举带全部项），访问权限另问
int optGetFeatureInfo(void* h, const char* szName, char* pOut, int nOutBytes) {
    OptCam* p = static_cast<OptCam*>(h);   // 20261110 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 1;       // 20261110 ZJH 未打开
    if (!szName) return 3;                 // 20261110 ZJH 没给名字：当没有这个参数
    try {
        const std::string strName(szName);                    // 20261110 ZJH 语义名
        const char* szAlias = vendorNodeName(strName);        // 20261110 ZJH 别名表
        const char* szNode  = szAlias ? szAlias : szName;     // 20261110 ZJH 最终的节点名
        SciCamNodeType eType = SciCam_NodeType_Unknown;       // 20261110 ZJH 节点类型
        if (SciCam_GetNodeType(p->pHandle, szNode, &eType) != SCI_CAMERA_OK) return 3;   // 20261110 ZJH 没有这个节点
        std::string strOut;                                   // 20261110 ZJH 拼好的描述文本
        char szBuf[512];                                      // 20261110 ZJH 格式化数值用的缓冲
        switch (eType) {
        case SciCam_NodeType_Int: {                           // 20261110 ZJH 整数：值、范围、步长
            SCI_NODE_VAL_INT st{};
            if (SciCam_GetIntValue(p->pHandle, szNode, &st) != SCI_CAMERA_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%lld\nmin=%lld\nmax=%lld\ninc=%lld\n",
                          static_cast<long long>(st.nVal), static_cast<long long>(st.nMin),
                          static_cast<long long>(st.nMax), static_cast<long long>(st.nInc));
            strOut = szBuf;
            break;
        }
        case SciCam_NodeType_Float: {                         // 20261110 ZJH 浮点：值、范围（9 位有效数字）
            SCI_NODE_VAL_FLOAT st{};
            if (SciCam_GetFloatValue(p->pHandle, szNode, &st) != SCI_CAMERA_OK) return 3;
            std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%.9g\nmin=%.9g\nmax=%.9g\n", st.dVal, st.dMin, st.dMax);
            strOut = szBuf;
            break;
        }
        case SciCam_NodeType_Enum: {                          // 20261110 ZJH 枚举：当前项与全部项的符号名
            const auto pSt = std::make_unique<SCI_NODE_VAL_ENUM>();   // 20261110 ZJH 约 17 KB，放堆上
            if (SciCam_GetEnumValue(p->pHandle, szNode, pSt.get()) != SCI_CAMERA_OK) return 3;
            std::string strEntries;                           // 20261110 ZJH 全部项，逗号分隔
            const unsigned int nItems = pSt->itemCount > 64 ? 64u : pSt->itemCount;   // 20261110 ZJH 不超过数组上限
            for (unsigned int i = 0; i < nItems; ++i) {
                const std::string strSym = fixedArrToStr(pSt->items[i].desc, sizeof(pSt->items[i].desc));
                if (strSym.empty()) continue;                 // 20261110 ZJH 没有符号名的项跳过
                if (!strEntries.empty()) strEntries += ",";   // 20261110 ZJH 第二项起先加逗号
                strEntries += strSym;
            }
            strOut = "type=enum\nvalue=" + enumCurrentSymbol(*pSt) + "\nentries=" + strEntries + "\n";
            break;
        }
        case SciCam_NodeType_Bool: {                          // 20261110 ZJH 布尔：只有当前值
            bool bVal = false;
            if (SciCam_GetBoolValue(p->pHandle, szNode, &bVal) != SCI_CAMERA_OK) return 3;
            strOut = std::string("type=bool\nvalue=") + (bVal ? "true" : "false") + "\n";
            break;
        }
        case SciCam_NodeType_String: {                        // 20261110 ZJH 字符串：只有当前值
            const auto pSt = std::make_unique<SCI_NODE_VAL_STRING>();
            if (SciCam_GetStringValue(p->pHandle, szNode, pSt.get()) != SCI_CAMERA_OK) return 3;
            strOut = "type=string\nvalue=" + fixedArrToStr(pSt->val, sizeof(pSt->val)) + "\n";
            break;
        }
        case SciCam_NodeType_Cmd:                             // 20261110 ZJH 命令：没有值，只报类型
            strOut = "type=command\n";
            break;
        default:
            return 3;                                         // 20261110 ZJH 分类、寄存器等：设备页不编辑
        }
        SciCamNodeAccessMode eAccess = SciCam_NodeAccessMode_Unknown;   // 20261110 ZJH 访问权限
        if (SciCam_GetNodeAccessMode(p->pHandle, szNode, &eAccess) == SCI_CAMERA_OK) {   // 20261110 ZJH 问得到才追加 access 一行
            const char* szAcc = eAccess == SciCam_NodeAccessMode_RW ? "rw"
                              : (eAccess == SciCam_NodeAccessMode_RO ? "ro" : (eAccess == SciCam_NodeAccessMode_WO ? "wo" : "na"));
            strOut += std::string("access=") + szAcc + "\n";
        }
        const int nNeed = static_cast<int>(strOut.size()) + 1;   // 20261110 ZJH 连结尾零一共要多少字节
        if (!pOut || nOutBytes < nNeed) return -nNeed;           // 20261110 ZJH 缓冲不足：报需要的字节数
        quartzCamCopyStr(pOut, nOutBytes, strOut.c_str());       // 20261110 ZJH 拷进调用方缓冲
        return 0;                                                // 20261110 ZJH 成功
    } catch (...) {
        return 9;                                                // 20261110 ZJH 异常不许穿过 C 边界
    }
}

// 20261110 ZJH 函数表：成员顺序必须与 QuartzCameraVTable 一一对应
const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),   // 20261110 ZJH 首成员：本头的完整表大小（1.1 口径）
    optBrand, optEnumerate, optCreate, optDestroy, optOpen, optClose,
    optSetFeature, optGetFeature, optPayloadSize, optStartGrab, optStopGrab,
    optSoftTrigger, optIsConnected,
    optGetFeatureInfo   // 20261110 ZJH 1.1
};

}  // namespace

// 20261110 ZJH 导出：ABI 版本号，宿主比对主次版本决定加不加载
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
// 20261110 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
