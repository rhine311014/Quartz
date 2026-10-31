// 20260905 ZJH 海康 MVS 相机插件（S2-a Task 7，S2 设计 §4）：真机实现，静态链 MvCameraControl.lib。
// 结构与假插件 FakeCamera.cpp 一一对应（那是本文件的结构样板）：每个 vtable 函数一个实现、g_vtable 表、
// 两个 extern "C" 导出、quartzCamCopyStr 做安全字符串拷贝、异常不出 C 边界。
// 本文件绝不 include Qt/HALCON、绝不链 quartz_abi——相机插件是 C 边界（CameraAbi.h 顶部注释），
// 换一个相机驱动不该要求整套软件同版本重编。
#include "CameraAbi.h"

// 20260905 ZJH 海康 SDK 头在 /W4 下会报 C4201（匿名 union/struct，MV_CC_DEVICE_INFO::SpecialInfo 那种写法）：
// 只包住这几行 #include，不放大到本文件其余部分——那些警告是厂商头文件的写法，不是本文件自己的问题
#pragma warning(push)
#pragma warning(disable : 4201)
#include <MvCameraControl.h>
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

// 20260905 ZJH 陷阱①（枚举后绝不卸载，CLAUDE.md 海康陷阱 #1 的插件侧对应）：MV_CC_Initialize 全进程只调
// 一次、绝不调配对的 MV_CC_Finalize。海康 SDK 首次枚举/打开会起后台线程（设备发现/取流），Finalize 释放内部
// 资源后，若这类线程还在跑并访问已经释放的资源，就是与调用点本身无关的异步崩溃——跟"卸载 DLL 本身"是同一类
// 风险。本 DLL 会不会被卸载由宿主 CameraPluginHost 决定，它已经承诺绝不 FreeLibrary（其类注释②）；本文件
// 这一侧对应的承诺就是：Initialize 用 std::call_once 保证只调一次，永不调用 MV_CC_Finalize。
std::once_flag g_sdkInitFlag;
// 20261031 ZJH 全进程只初始化一次海康 SDK：枚举、建实例、打开前都先调它
void ensureSdkInitialized() {
    std::call_once(g_sdkInitFlag, [] { MV_CC_Initialize(); });  // 20261031 ZJH 多线程同时进来也只调一次初始化（返回值不看）
}

// 20260905 ZJH 陷阱③（海康定长字符数组未必 '\0' 结尾）：chModelName/chSerialNumber/chUserDefinedName/
// chManufacturerName 这些定长 unsigned char 数组被写满时不保证有终止符（CLAUDE.md 海康陷阱 #3）。
// 裸 reinterpret_cast 构 std::string 会一路扫到下一个偶然出现的 0 字节，读到相邻字段的垃圾数据。
// 本函数以调用方传入的 nCap（字段的 sizeof）为硬上界，扫到 '\0' 或 nCap 即停，绝不越界读。
std::string fixedArrToStr(const unsigned char* p, size_t nCap) {
    if (!p) return std::string();  // 20261031 ZJH 空指针：得空串
    size_t n = 0;                  // 20261031 ZJH 实际长度：扫到的字节数
    while (n < nCap && p[n] != '\0') ++n;  // 20261031 ZJH 扫到结尾零或字段容量即停，绝不越界
    return std::string(reinterpret_cast<const char*>(p), n);  // 20261031 ZJH 按扫到的长度构造，不依赖结尾零
}

// 20260905 ZJH 陷阱④（曝光/增益语义名别名）：ExposureTime 与 ExposureTimeUs 两个语义名并存，都指向厂商节点
// "ExposureTime"——方便现场脚本用毫秒/微秒两种习惯叫法；PacketSize/PacketDelay 是比 GevSCPSPacketSize/
// GevSCPD 好记的别名。表里没有的名字按同名透传：TriggerMode/TriggerSource/TriggerActivation/Gain/Width/
// Height 等标准 GenICam 节点名本来就与语义名相同，不需要额外映射。返回 nullptr 表示同名透传，调用方用原名。
// 20260905 ZJH 折叠 S2-b Task 1 评审 minor ②补充：新增 "Model"→"DeviceModelName"——SolutionAssembler::build()
// 现在 open() 成功后会问一次语义名 "Model" 填运行期状态；GenICam 标准节点名是 DeviceModelName，不是
// "Model" 本身，不加这条别名的话 "Model" 会按同名透传去问一个不存在的厂商节点，GetStringValue 等五种接口
// 全部失败（hikGetFeature 返回码 3），型号永远读不到
const char* vendorNodeName(const std::string& strName) {
    // 20261031 ZJH 语义名到厂商节点名的对照表，首次调用时建一次
    static const std::unordered_map<std::string, const char*> s_map = {
        {"PacketSize",     "GevSCPSPacketSize"},  // 20261031 ZJH 包长：GigE 流通道包大小节点
        {"PacketDelay",    "GevSCPD"},
        {"ExposureTimeUs", "ExposureTime"},
        {"ExposureTime",   "ExposureTime"},
        {"Model",          "DeviceModelName"},
    };
    const auto it = s_map.find(strName);  // 20261031 ZJH 按语义名查表
    return it != s_map.end() ? it->second : nullptr;  // 20261031 ZJH 查到给厂商节点名，查不到返回空（同名透传）
}

// 20260905 ZJH setFeature 的布尔分支用：宽松接受几种常见写法。PluginCamera::setFeature 对 QVariant bool
// 固定写成 "true"/"false"（见 PluginCamera.cpp），这里额外兼容 "1"/"On" 这类现场脚本可能直接写的字面量。
bool parseBoolLoose(const std::string& strValue) {
    // 20261031 ZJH 这几种写法当真，其余一律当假
    return strValue == "true" || strValue == "True" || strValue == "TRUE" ||
           strValue == "1" || strValue == "On" || strValue == "on";
}

// 20260905 ZJH 评审修复轮 1（I1）：陷阱③要求的四个定长字段——chSerialNumber/chModelName/chUserDefinedName/
// chManufacturerName——原来只用了前两个，后两个"为读而读"没有真实用途。抽出这个结构体让四个字段都派上用场：
// chUserDefinedName 用于 hikOpen 按用户自定义名匹配（现场常在 MVS 客户端给相机起别名，比序列号好记好维护），
// chManufacturerName 用于 open 成功后的一行诊断日志。GigE 与 USB3 两条 SpecialInfo 分支只在这一处出现，
// hikEnumerate 与 hikOpen 都调用本函数，不再各抄一遍（M1 DRY）。
struct HikDevIdent {
    std::string  strSerial;    // 20261031 ZJH 序列号（chSerialNumber）
    std::string  strModel;     // 20261031 ZJH 型号（chModelName）
    std::string  strUser;      // chUserDefinedName
    std::string  strVendor;    // chManufacturerName（GigE/USB3 两种结构体都有这个字段，语义一致）
    unsigned int nIp = 0;      // 仅 GigE 有意义（主机字节序，高位在前）；USB3 恒为 0
    bool         bValid = false;   // nTLayerType 既非 GigE 也非 USB3 时为假，调用方应跳过这一台
};

// 20261031 ZJH 从一台设备的枚举信息里取出标识：只认 GigE 与 USB3 两种传输层
HikDevIdent identOf(const MV_CC_DEVICE_INFO* pInfo) {
    HikDevIdent id;  // 20261031 ZJH 缺省无效（bValid 为假）
    if (!pInfo) return id;  // 20261031 ZJH 空指针：返回无效标识
    // 20261031 ZJH GigE 相机：标识在 GigE 专属信息里
    if (pInfo->nTLayerType == MV_GIGE_DEVICE) {
        const MV_GIGE_DEVICE_INFO& gige = pInfo->SpecialInfo.stGigEInfo;  // 20261031 ZJH 联合体里的 GigE 那一支
        id.strSerial = fixedArrToStr(gige.chSerialNumber, sizeof(gige.chSerialNumber));           // 陷阱③
        id.strModel  = fixedArrToStr(gige.chModelName, sizeof(gige.chModelName));                 // 陷阱③
        id.strUser   = fixedArrToStr(gige.chUserDefinedName, sizeof(gige.chUserDefinedName));     // 陷阱③
        id.strVendor = fixedArrToStr(gige.chManufacturerName, sizeof(gige.chManufacturerName));   // 陷阱③
        id.nIp       = gige.nCurrentIp;  // 20261031 ZJH 当前 IP（高位字节在前）
        id.bValid    = true;             // 20261031 ZJH 标识有效
    } else if (pInfo->nTLayerType == MV_USB_DEVICE) {  // 20261031 ZJH USB3 相机：标识在 USB3 专属信息里
        const MV_USB3_DEVICE_INFO& usb = pInfo->SpecialInfo.stUsb3VInfo;  // 20261031 ZJH 联合体里的 USB3 那一支
        id.strSerial = fixedArrToStr(usb.chSerialNumber, sizeof(usb.chSerialNumber));             // 陷阱③
        id.strModel  = fixedArrToStr(usb.chModelName, sizeof(usb.chModelName));                   // 陷阱③
        id.strUser   = fixedArrToStr(usb.chUserDefinedName, sizeof(usb.chUserDefinedName));       // 陷阱③
        id.strVendor = fixedArrToStr(usb.chManufacturerName, sizeof(usb.chManufacturerName));     // 陷阱③
        id.nIp       = 0;   // USB3 没有网络地址
        id.bValid    = true;  // 20261031 ZJH 标识有效
    }
    return id;   // 既非 GigE 也非 USB3：bValid 保持假，调用方按此跳过
}

// 20261031 ZJH 一台海康相机实例的状态：create 时 new 出来，宿主拿的句柄就是它的地址
struct HikCam {
    void*                pHandle = nullptr;   // MV_CC_CreateHandle 交回的句柄；空表示尚未成功 open()
    QuartzCameraHostApi  api{};                // open() 时整份写入一次，取流期间不再变（回调线程据此安全无锁读，同 FakeCamera.cpp 的 nWidth 注释同一道理）
    // 20260905 ZJH 评审修复轮 1（C1）：两个字段都改成原子量、且都要被回调线程真正读/写，不再是"只在控制线程
    // 读写"的旧结论——旧结论的漏洞正是本轮要修的东西，见 InCallbackGuard 与 hikStopGrab 的注释
    std::atomic<bool>    bGrabbing{false};    // 起流成功后为真；stopGrab 最先置假，回调据此决定还要不要处理这一帧
    std::atomic<int>     nInCallback{0};      // 正在执行 hikImageCallback 函数体的线程数（正常只会是 0 或 1）
};

// 20260905 ZJH 评审修复轮 1（C1）：RAII 计数器，进 hikImageCallback 函数体的瞬间加一，任何路径退出（包括提前
// return）都保证减一。存在的唯一目的是让 hikStopGrab 能"数出"当前有没有回调正在执行，从而不依赖
// "MV_CC_StopGrabbing 返回时在途回调已经跑完"这个头文件（MvCameraControl.h:638-653 remarks）没有做出的承诺。
struct InCallbackGuard {
    std::atomic<int>& n;  // 20261031 ZJH 被计数的那个原子量（实例的在途回调数）
    // 20261031 ZJH 构造：绑定计数器并加一（进了回调函数体）
    explicit InCallbackGuard(std::atomic<int>& counter) : n(counter) { n.fetch_add(1); }
    ~InCallbackGuard() { n.fetch_sub(1); }  // 20261031 ZJH 析构减一：回调从任何路径退出都会走到
    InCallbackGuard(const InCallbackGuard&) = delete;  // 20261031 ZJH 禁拷贝：多一份就会多减一次
    InCallbackGuard& operator=(const InCallbackGuard&) = delete;  // 20261031 ZJH 禁赋值，理由同上
};

// 20260905 ZJH 取流回调：__stdcall 调用约定要与 MvImageCallbackEx 类型定义完全一致（MvCameraControl.h）。
// 回调体只做三件事：acquireBlock → 校验 nBytes>=nFrameLen 且 nFrameLen==nWidth*nHeight（Mono8，
// startGrab 前已经守卫过像素格式）→ memcpy → 填 QuartzRawFrameC → onFrame。块不够大就 releaseBlock+log(2,..)，
// 不 memcpy。这条线程是海康 SDK 自己的采集线程：绝不抛异常、绝不阻塞、绝不调 SDK 的控制函数
// （StartGrabbing/StopGrabbing/CloseDevice 等）——那些函数很可能与本线程的调用者产生锁序问题。
void __stdcall hikImageCallback(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser) {
    HikCam* p = static_cast<HikCam*>(pUser);                 // 20261031 ZJH 注册回调时传的上下文就是本实例
    if (!p || !pData || !pFrameInfo) return;                 // 防御：SDK 理论上不会传空，但回调线程崩溃代价极高；
                                                               // p 判空必须排在最前——没有它没法碰 p->nInCallback

    // 20260905 ZJH 评审修复轮 1（C1）：先计数、再检查 bGrabbing，顺序不能反。反了的话会有这样一个窗口：
    // hikStopGrab 已经读过 nInCallback==0（判定"没有在途回调"）并往下走 CloseDevice/DestroyHandle，
    // 但本线程这次调用其实是"检查 bGrabbing 那一刻还没来得及加计数"——加计数在检查之后，stopGrab 那边数
    // 的时候数不到它。先加计数（RAII，任何 return 都会在析构里减回去）再检查，就不存在这个窗口：stopGrab
    // 只要观察到计数归零，就能保证所有"检查 bGrabbing 之前已经进了函数体"的调用都已经跑完退出。
    InCallbackGuard guard(p->nInCallback);
    if (!p->bGrabbing.load()) return;   // stopGrab 已经在收尾（已置假）：这一帧不再处理，直接放弃

    if (!p->api.acquireBlock || !p->api.onFrame) return;      // 宿主函数表不完整：没法交帧，直接放弃这一帧

    // 20260929 ZJH M9 C3（裁定 M9-d / M9-k）：按本帧的像素类型定字节数与格式——只收 Mono8 与非 Packed 的 Mono10 / 12 / 16
    // （16 位容器、低位对齐）；Packed 与彩色在 startGrab 已拦，这里再兜一次。先判格式再借块，免得借了又还
    unsigned long long nBpp       = 1;                  // 每像素字节数
    unsigned int       nPixFmt    = QUARTZ_PIX_MONO8;   // 交给宿主的格式码
    unsigned int       nValidBits = 8;                  // 有效位数
    // 20261031 ZJH 按本帧像素类型定每像素字节数、格式码与有效位数
    switch (pFrameInfo->enPixelType) {
    case PixelType_Gvsp_Mono8:  break;                  // 20261031 ZJH Mono8：用上面的缺省值
    case PixelType_Gvsp_Mono10: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 10; break;  // 20261031 ZJH Mono10：16 位容器装 10 位数据
    case PixelType_Gvsp_Mono12: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 12; break;  // 20261031 ZJH Mono12：16 位容器装 12 位数据
    case PixelType_Gvsp_Mono16: nBpp = 2; nPixFmt = QUARTZ_PIX_MONO16; nValidBits = 16; break;  // 20261031 ZJH Mono16：16 位全有效
    default:  // 20261031 ZJH Packed、彩色等其余格式：不收
        if (p->api.log) p->api.log(p->api.pUser, 2, "unsupported pixel type in frame (only Mono8 / Mono10 / Mono12 / Mono16)");   // 2=Warn
        return;  // 20261031 ZJH 还没借块，直接丢这一帧
    }
    // 20261031 ZJH 按宽高与每像素字节数推算的应有帧长
    const unsigned long long nNeed = static_cast<unsigned long long>(pFrameInfo->nWidth) *
                                      static_cast<unsigned long long>(pFrameInfo->nHeight) * nBpp;
    unsigned long long nBytes = 0;  // 20261031 ZJH 借到的块的真实容量，由宿主填
    unsigned char* pBlock = p->api.acquireBlock(p->api.pUser, &nBytes);  // 20261031 ZJH 向宿主借一块池内存装像素
    if (!pBlock) return;   // 池空：插件直接丢帧返回，绝不自己分配顶上（CameraAbi.h::QuartzCameraHostApi 注释）

    // 20261031 ZJH 两条校验：块装得下整帧，且帧长等于宽高推算的长度
    if (nBytes < static_cast<unsigned long long>(pFrameInfo->nFrameLen) ||
        static_cast<unsigned long long>(pFrameInfo->nFrameLen) != nNeed) {
        // 块不够大，或者帧长与宽高不符（比如像素格式在取流期间被外部改掉）：还回去，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small or frame size mismatch");   // 2=Warn
        return;  // 20261031 ZJH 丢掉这一帧
    }
    std::memcpy(pBlock, pData, pFrameInfo->nFrameLen);  // 20261031 ZJH 把 SDK 缓冲里的像素拷进借来的块

    QuartzRawFrameC f{};  // 20261031 ZJH 交给宿主的帧描述，先全部清零
    f.pData     = pBlock;  // 20261031 ZJH 像素在借来的块里
    f.nWidth    = static_cast<int>(pFrameInfo->nWidth);                       // 20261031 ZJH 图宽（像素）
    f.nHeight   = static_cast<int>(pFrameInfo->nHeight);                      // 20261031 ZJH 图高（像素）
    f.nChannels = 1;                                                          // 20260929 ZJH M9 C3：只收单通道格式（彩色待彩色相机验证，裁定 M9-k）
    f.nPixelFormat = nPixFmt;                                                 // 20260929 ZJH M9 C3：1.1 帧尾
    f.nValidBits   = nValidBits;  // 20261031 ZJH 1.1 帧尾：有效位数
    f.nFrameId  = static_cast<unsigned long long>(pFrameInfo->nFrameNum);     // 20261031 ZJH 相机给的帧号
    // 20260905 ZJH nHostTimeStamp 单位：CameraParams.h 里的注释只写"主机生成的时间戳"，没有标注 ms/us；
    // 按海康官方文档口径（主机侧毫秒计时），×1000 换算成 QuartzRawFrameC::nTsUs 要求的微秒。这是按文档口径
    // 的假设，真机冒烟用例会用连续模式下的帧间隔核对（预期约 1e6/fps 微秒），核对结果写进 Task 7 报告。
    f.nTsUs       = static_cast<long long>(pFrameInfo->nHostTimeStamp) * 1000;   // 20260929 ZJH M9 C2：宿主只把它存进 Frame::nDeviceTsUs，帧龄 / 时延用宿主自己的单调时钟
    f.nLostPacket = pFrameInfo->nLostPacket;  // 20261031 ZJH 本帧丢包数，0 = 完整
    p->api.onFrame(p->api.pUser, &f);         // 20261031 ZJH 交出这一帧（回调表齐不齐前面已判过）
}

const char* hikBrand(void) { return "Hik"; }  // 20261031 ZJH 品牌名，宿主按它登记插件

// 20261031 ZJH 枚举海康相机：每台一行「序列号、型号、品牌」，返回台数。缓冲不足返回负的所需字节数
int hikEnumerate(char* pBuf, int nBufBytes) {
    // 20260905 ZJH 评审修复轮 1（M2）：本函数会构造多个 std::string，理论上可能抛 std::bad_alloc；
    // 异常不许穿过 C-ABI 边界（文件头注释），接住转成"0 台"这个已经在契约里的合法返回值——
    // enumerate() 的调用方（PluginCamera::enumerate）本来就把 <=0 当"没有更多可用"处理，语义上不冲突。
    try {
        ensureSdkInitialized();  // 20261031 ZJH 枚举前确保 SDK 已初始化
        MV_CC_DEVICE_INFO_LIST stList{};  // 20261031 ZJH SDK 填的设备列表
        // 陷阱① 的另一半：枚举完成后不对 SDK/DLL 做任何卸载动作。没有网卡/相机时返回 0 台不算错误
        // （resolution 明确），只在 EnumDevices 本身失败时才提前返回。
        if (MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stList) != MV_OK) return 0;

        std::string strAll;  // 20261031 ZJH 拼好的全部行
        int nCount = 0;      // 20261031 ZJH 认得的台数
        // 20261031 ZJH 逐台取标识，认得的拼成一行
        for (unsigned int i = 0; i < stList.nDeviceNum; ++i) {
            const HikDevIdent id = identOf(stList.pDeviceInfo[i]);   // 陷阱③：定长数组一律走 fixedArrToStr，见 identOf()
            if (!id.bValid) continue;   // 既非 GigE 也非 USB3：本插件目前只处理这两种传输层（枚举掩码本身也只要了这两种）
            strAll += id.strSerial; strAll += '\t'; strAll += id.strModel; strAll += "\tHik\n";   // 每行「序列号\t型号\t品牌」
            ++nCount;                   // 20261031 ZJH 记一台
        }
        const int nNeed = static_cast<int>(strAll.size()) + 1;  // 20261031 ZJH 连结尾零一共要多少字节
        if (!pBuf || nBufBytes < nNeed) return -nNeed;   // 缓冲不足：按契约返回所需字节数的相反数
        quartzCamCopyStr(pBuf, nBufBytes, strAll.c_str());      // 20261031 ZJH 拷进调用方缓冲
        return nCount;  // 20261031 ZJH 台数（没有相机时为 0）
    } catch (...) {  // 20261031 ZJH 构造字符串时抛的异常一律接住
        return -1;   // M2：异常按"需要至少 1 字节缓冲"上报，调用方重试一次后仍会因为拿不到真实数据而落到 <=0 分支
    }
}

// 20260905 ZJH create()：new 失败（std::bad_alloc）与假插件同款处理——接住转成空指针，异常不出 C 边界
// （FakeCamera.cpp::fakeCreate 同一处注释）。ensureSdkInitialized 放在这里而不是只放 enumerate：
// 调用方也可能先 create() 再 open()，不经过 enumerate() 那条路径，两处都要保证初始化过。
void* hikCreate(void) {
    try {  // 20261031 ZJH 初始化与 new 都可能抛，在这里接住
        ensureSdkInitialized();  // 20261031 ZJH 不经枚举直接 create 时也要初始化 SDK
        return new HikCam();     // 20261031 ZJH 新建实例，返回的指针就是句柄
    } catch (...) {              // 20261031 ZJH 任何异常都当创建失败
        return nullptr;          // 20261031 ZJH 按 C-ABI 惯例返回空指针
    }
}

// 20260905 ZJH 评审修复轮 1（C1）：原来的正确性押在"MV_CC_StopGrabbing 返回时在途回调已经跑完"，但
// MvCameraControl.h:638-653 的 remarks 没有做这个承诺。改成不依赖它的写法，分三步：
//   ① bGrabbing 先置假——下一次（或正在检查的这一次）hikImageCallback 读到假就会自己放弃这一帧；
//   ② MV_CC_StopGrabbing——现在只用来让 SDK 不再"发起新的"回调，不再指望它替我们等在途回调收尾；
//   ③ 有界自旋等 nInCallback 归零——这才是真正的同步点：InCallbackGuard 保证只要回调函数体还没退出，
//     计数就不会是 0，等到 0 就意味着所有"在①③之间已经进入函数体"的回调都已经跑完退出，可以安全往下
//     CloseDevice/DestroyHandle 了。上限 2000ms，超时不代表可以无限等——记一条 Error 日志后照常往下走
//     （宁可担一次极小概率的"delete 时回调仍在跑"的残余风险，也不能让 close() 卡死不返回）。
// 现在唯一剩下的弱假设是"StopGrabbing 返回后 SDK 不会再发起新的回调"——这条比"在途回调已跑完"弱得多，
// 是几乎所有厂商 GigE Vision SDK 都会遵守的基本约定（不这样实现，StopGrabbing 这个 API 本身就没有意义）。
// 20260905 ZJH 终审修复波（I1）：原来在函数最开头用 `if (!p->bGrabbing.load()) return;` 当"幂等门"，本意
// 只是"别对着已经停了的句柄重复调 SDK"，但它把③的自旋等待也一并挡掉了——`PluginCamera::stopGrab` 会先调
// 一次本函数（可能等满 2000ms 才超时返回），随后 `close()` 走到 `hikClose` 时无条件再调一次本函数，此时
// `bGrabbing` 已经是假，旧写法直接 return，根本不会再等 nInCallback；如果第一次那 2000ms 恰好没等够（回调
// 线程被系统调度晚跑一拍这种极小概率场景），第二次调用本该是"再给一次机会等它跑完"，结果却被幂等门连自旋
// 都省了，`hikClose` 紧接着的 CloseDevice/DestroyHandle 就可能在回调仍然在途时执行。
// 修法：幂等门只挡"重复调用 SDK 的 MV_CC_StopGrabbing"这一件事（用 exchange 的返回值判断是不是由真变假的
// 这一次），③的自旋等待改成无条件执行——已经是 0 的情况下 while 条件一次性为假，只多一次原子读，代价可
// 忽略；`bGrabbing` 早已是假的第二次调用（典型是 hikClose 里那次）因此也能替第一次没等够的情况兜底。
void hikStopGrab(void* h) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p) return;                       // 20261031 ZJH 空句柄直接忽略
    const bool bWasGrabbing = p->bGrabbing.exchange(false);                    // ①：只有由真变假的这一次才需要往下②调 SDK
    if (bWasGrabbing && p->pHandle) (void)MV_CC_StopGrabbing(p->pHandle);      // ②：失败没有更好的补救，返回值不影响后续动作；已经停过的句柄不重复调

    const auto tpDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);   // ③：无条件执行，不受幂等门影响
    // 20261031 ZJH 每 1 ms 看一次在途回调数，归零或到 2 秒上限就停
    while (p->nInCallback.load() != 0 && std::chrono::steady_clock::now() < tpDeadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));                    // 20261031 ZJH 睡 1 ms 再看
    }
    // 20261031 ZJH 等满上限还有回调在途：记一条错误日志，照常返回
    if (p->nInCallback.load() != 0 && p->api.log) {
        p->api.log(p->api.pUser, 3, "callback still in flight after StopGrabbing");   // 3=Error，见 hikClose 调用点注释
    }
}

// 20261031 ZJH 关相机：先停流并等在途回调退出，再关设备、销毁 SDK 句柄
void hikClose(void* h) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p) return;                       // 20261031 ZJH 空句柄直接忽略
    // 20260905 ZJH 评审修复轮 1（C1）：无条件先经 hikStopGrab——它内部的有界自旋等待是本文件里唯一
    // 保证"回调不再碰这个 HikCam"的地方，DestroyHandle 之前必须先走这一步。超时（对应 log 级别 3=Error）
    // 后 hikStopGrab 仍会返回、本函数仍会继续往下 Close/Destroy——见 hikStopGrab 注释，这是"不能无限等"
    // 与"尽量安全"之间的权衡，不是漏改。
    // 20260905 ZJH 终审修复波（I1）：本函数几乎总是 hikStopGrab 的"第二次调用"（正常路径下调用方已经先
    // 显式 stopGrab 过一次）——幂等门只跳过重复调 SDK 的那一步，自旋等待本身无条件执行，已经是 0 时只是
    // 一次原子读，代价可忽略；若第一次调用恰好没等够（nInCallback 仍非零），这一次会再给一个 2000ms 的
    // 窗口，不会因为 bGrabbing 早已是假就直接跳过等待——见 hikStopGrab 函数体上方的详细注释
    hikStopGrab(h);
    // 20261031 ZJH 打开过（有 SDK 句柄）才关设备、销毁句柄
    if (p->pHandle) {
        (void)MV_CC_CloseDevice(p->pHandle);  // 20261031 ZJH 关设备，失败也没有补救，返回值不看
        (void)MV_CC_DestroyHandle(p->pHandle);  // 20261031 ZJH 销毁 SDK 句柄
        p->pHandle = nullptr;                   // 20261031 ZJH 置空：回到未打开状态，可再 open
    }
}

// 20261031 ZJH 销毁实例：先关，再释放内存
void hikDestroy(void* h) {
    if (!h) return;  // 20261031 ZJH 空句柄直接忽略
    hikClose(h);     // 20261031 ZJH 停流、关设备，保证回调不再碰这个实例
    delete static_cast<HikCam*>(h);  // 20261031 ZJH 释放 create 时 new 出来的实例
}

// 20261031 ZJH 打开相机：按序列号或用户自定义名找到设备，建句柄、独占打开、注册取流回调。0 = 成功，非 0 时原因写进 pErr
int hikOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20261031 ZJH 空句柄或没给回调表：返回 1
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }
    // 20260905 ZJH 评审修复轮 1（M3 补充）：已经打开时忽略新传入的 pApi/szSerial，直接成功返回——
    // 宿主 PluginCamera::open() 自身已经幂等（m_bOpen 为真直接返回，不会重复调 vtable->open），这一条短路
    // 是给直接摸 vtable 的调用方多一道保险：不加的话，不经 close() 直接再次 open() 会重新
    // CreateHandle/OpenDevice，覆盖掉 p->pHandle，泄漏第一次的真实 SDK 句柄（FakeCamera 没有这个风险，
    // 它没有真正的操作系统资源可漏）。直接摸 vtable 的调用方如果确实需要换相机/换 pApi，必须自己先
    // close() 再 open()，本函数不会替它做这个判断。
    if (p->pHandle) return 0;

    // 20260905 ZJH 评审修复轮 1（M2）：从枚举到匹配全程在构造 std::string/std::vector，理论上可能抛
    // std::bad_alloc；异常不许穿过 C-ABI 边界（文件头注释），整段包 try/catch。
    try {
        ensureSdkInitialized();  // 20261031 ZJH 确保 SDK 已初始化

        // quartzCameraVTable::enumerate 只吐字符串，MV_CC_CreateHandle 需要原始 MV_CC_DEVICE_INFO*，
        // 所以这里重新枚举一次拿指针——与官方 BasicDemo 的用法一致（枚举后立即用同一份列表 CreateHandle）
        MV_CC_DEVICE_INFO_LIST stList{};
        // 20261031 ZJH 枚举 GigE 与 USB3 相机：失败或一台都没有就返回 2
        if (MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stList) != MV_OK || stList.nDeviceNum == 0) {
            quartzCamCopyStr(pErr, nErrBytes, "未枚举到任何海康相机");  // 20261031 ZJH 报一台都没找到
            return 2;  // 20261031 ZJH 2 = 没枚举到相机
        }

        // 20260905 ZJH 评审修复轮 1（I1/M1）：陷阱③的四个字段现在真正派上用场，用 identOf() 统一取出——
        // GigE/USB3 分支只在 identOf() 内部出现一次，hikEnumerate 与这里都调它，不再各抄一遍
        std::vector<std::pair<HikDevIdent, MV_CC_DEVICE_INFO*>> vecDevices;
        // 20261031 ZJH 逐台取标识，只留 GigE 与 USB3 的，连同原始设备信息指针一起存
        for (unsigned int i = 0; i < stList.nDeviceNum; ++i) {
            HikDevIdent id = identOf(stList.pDeviceInfo[i]);  // 20261031 ZJH 取这一台的标识
            if (!id.bValid) continue;  // 20261031 ZJH 传输层不认识：跳过
            vecDevices.emplace_back(std::move(id), stList.pDeviceInfo[i]);  // 20261031 ZJH 标识与原始指针成对存下
        }

        const std::string strWant(szSerial ? szSerial : "");                // 20261031 ZJH 要找的序列号或用户名，空指针当空串
        MV_CC_DEVICE_INFO* pTarget = nullptr;  // 20261031 ZJH 找到的那台的原始设备信息
        HikDevIdent identTarget;               // 20261031 ZJH 找到的那台的标识（打日志用）
        if (strWant.empty()) {                 // 20261031 ZJH 没指定要哪一台
            // 空 serial：取枚举到的第一台
            if (!vecDevices.empty()) { pTarget = vecDevices.front().second; identTarget = vecDevices.front().first; }
        } else {  // 20261031 ZJH 指定了要哪一台
            // 20260905 ZJH 评审修复轮 1（I1）：先按序列号匹配，找不到再按用户自定义名（chUserDefinedName）
            // 匹配——现场常在 MVS 客户端给相机起了好记的别名（比如 "Cam1"），方案文件写别名比写一串序列号
            // 数字好维护
            for (const auto& kv : vecDevices) {
                // 20261031 ZJH 序列号对上：记下这台，不再往下找
                if (kv.first.strSerial == strWant) { pTarget = kv.second; identTarget = kv.first; break; }
            }
            if (!pTarget) {  // 20261031 ZJH 序列号没对上任何一台
                // 20261031 ZJH 再按用户自定义名逐台比
                for (const auto& kv : vecDevices) {
                    // 20261031 ZJH 用户名对上：记下这台，不再往下找
                    if (kv.first.strUser == strWant) { pTarget = kv.second; identTarget = kv.first; break; }
                }
            }
        }
        // 20261031 ZJH 都没找到：错误文字列出看得见的每台「序列号/用户名」，返回 3
        if (!pTarget) {
            std::string strAvail;  // 20261031 ZJH 可见设备清单
            // 20261031 ZJH 逐台拼「序列号/用户名」，分号分隔
            for (size_t i = 0; i < vecDevices.size(); ++i) {
                if (i) strAvail += "; ";  // 20261031 ZJH 第二台起先加分隔符
                strAvail += vecDevices[i].first.strSerial + "/" + vecDevices[i].first.strUser;  // 20261031 ZJH 序列号与用户名用斜杠连起来
            }
            // 20261031 ZJH 拼出完整的错误文字
            const std::string strMsg = "未找到序列号或用户名 " + strWant + "，可见（序列号/用户名）：" + strAvail;
            quartzCamCopyStr(pErr, nErrBytes, strMsg.c_str());  // 20261031 ZJH 截断拷进调用方的错误缓冲
            return 3;  // 20261031 ZJH 3 = 没找到指定的相机
        }

        int nRc = MV_CC_CreateHandle(&p->pHandle, pTarget);  // 20261031 ZJH 按选中的设备信息建 SDK 句柄，写进实例
        // 20261031 ZJH 建句柄失败：报错误码，返回 4
        if (nRc != MV_OK) {
            char szBuf[128];  // 20261031 ZJH 拼错误文字用的缓冲
            // 20261031 ZJH 错误文字带上 8 位十六进制的错误码
            std::snprintf(szBuf, sizeof(szBuf), "MV_CC_CreateHandle 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
            quartzCamCopyStr(pErr, nErrBytes, szBuf);  // 20261031 ZJH 截断拷进调用方的错误缓冲
            p->pHandle = nullptr;                      // 20261031 ZJH 保持未打开状态
            return 4;  // 20261031 ZJH 4 = 建句柄失败
        }

        nRc = MV_CC_OpenDevice(p->pHandle, MV_ACCESS_Exclusive, 0);  // 20261031 ZJH 独占方式打开设备
        // 20261031 ZJH 打开失败：按错误码给排查提示，销毁句柄后返回 5
        if (nRc != MV_OK) {
            // 20261004 ZJH 原来不管什么错码都提示「相机是否被 MVS 客户端占用？」。10-04 实机打开 DA4634385 报的是 0x80000206（MV_E_NETER，
            // 网络相关错误：相机 IP 与网卡不在一个网段），照着「被占用」去找会找错方向。按 MvErrorDefine.h 的定义分开说
            const char* szHint = "看 MVS 客户端能不能打开它";                                                          // 其余错码：先用厂商工具排查
            if (nRc == MV_E_ACCESS_DENIED) szHint = "没有访问权限：多半被 MVS 客户端或别的程序独占打开着，先关掉它";   // 0x80000203
            else if (nRc == MV_E_BUSY) szHint = "设备忙或网络断开：查网线、交换机，或等别的程序放开它";                 // 0x80000204
            else if (nRc == MV_E_NETER) szHint = "网络不通：相机 IP 与本机网卡不在同一网段，或被防火墙挡住——用 MVS 客户端改 IP / 网卡地址后再试";   // 0x80000206
            else if (nRc == MV_E_IP_CONFLICT) szHint = "相机 IP 与网上别的设备冲突：用 MVS 客户端给它换一个 IP";       // 0x80000221
            char szBuf[384];  // 20261031 ZJH 拼错误文字用的缓冲（提示较长）
            // 20261031 ZJH 错误文字带错误码与排查提示
            std::snprintf(szBuf, sizeof(szBuf), "MV_CC_OpenDevice 失败，错误码 0x%08X（%s）", static_cast<unsigned int>(nRc), szHint);
            quartzCamCopyStr(pErr, nErrBytes, szBuf);  // 20261031 ZJH 截断拷进调用方的错误缓冲
            (void)MV_CC_DestroyHandle(p->pHandle);     // 20261031 ZJH 没打开成功：销毁刚建的句柄，免得泄漏
            p->pHandle = nullptr;                      // 20261031 ZJH 保持未打开状态
            return 5;  // 20261031 ZJH 5 = 打开设备失败
        }

        nRc = MV_CC_RegisterImageCallBackEx(p->pHandle, &hikImageCallback, p);  // 20261031 ZJH 注册取流回调，上下文带本实例
        // 20261031 ZJH 注册失败：报错误码，关设备并销毁句柄，返回 6
        if (nRc != MV_OK) {
            char szBuf[128];  // 20261031 ZJH 拼错误文字用的缓冲
            // 20261031 ZJH 错误文字带上 8 位十六进制的错误码
            std::snprintf(szBuf, sizeof(szBuf), "MV_CC_RegisterImageCallBackEx 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
            quartzCamCopyStr(pErr, nErrBytes, szBuf);  // 20261031 ZJH 截断拷进调用方的错误缓冲
            (void)MV_CC_CloseDevice(p->pHandle);       // 20261031 ZJH 已打开：先关设备
            (void)MV_CC_DestroyHandle(p->pHandle);     // 20261031 ZJH 再销毁句柄
            p->pHandle = nullptr;                      // 20261031 ZJH 保持未打开状态
            return 6;     // 20261031 ZJH 6 = 注册取流回调失败
        }

        p->api = *pApi;   // 整份拷走，回调线程从此按这份读（HikCam::api 注释：取流期间不再变，安全无锁读）

        // 20260905 ZJH 评审修复轮 1（I1）：open 成功后打一行诊断日志，四个陷阱③字段全部用上（不再是
        // "为读而读"）。GigE 用 nCurrentIp 拆四段点分十进制（高位字节在前，与 MVS 客户端界面显示一致）；
        // USB3 没有网络地址，写死 "usb"。level=1（Info）：不是错误，是正常打开时留的一条现场可查记录。
        {
            char szMsg[400];   // 四个字段最长各到 64 字节（USB3 INFO_MAX_BUFFER_SIZE）+ 字面量前缀，留够余量
            // 20261031 ZJH 有 IP（GigE）：日志带四段点分十进制的 IP
            if (identTarget.nIp != 0) {
                // 20261031 ZJH 厂商、型号、序列号、用户名，再加 IP 四段（高位字节在前）
                std::snprintf(szMsg, sizeof(szMsg), "opened: vendor=%s model=%s serial=%s user=%s ip=%u.%u.%u.%u",
                    identTarget.strVendor.c_str(), identTarget.strModel.c_str(),
                    identTarget.strSerial.c_str(), identTarget.strUser.c_str(),
                    (identTarget.nIp >> 24) & 0xFFu, (identTarget.nIp >> 16) & 0xFFu,
                    (identTarget.nIp >> 8) & 0xFFu, identTarget.nIp & 0xFFu);
            } else {  // 20261031 ZJH 没有 IP（USB3）
                // 20261031 ZJH 同样四个字段，IP 一栏写死 usb
                std::snprintf(szMsg, sizeof(szMsg), "opened: vendor=%s model=%s serial=%s user=%s ip=usb",
                    identTarget.strVendor.c_str(), identTarget.strModel.c_str(),
                    identTarget.strSerial.c_str(), identTarget.strUser.c_str());
            }
            if (p->api.log) p->api.log(p->api.pUser, 1, szMsg);  // 20261031 ZJH 按信息级别（1）记这一行
        }

        // 陷阱② open() 到此结束：不下发任何触发/曝光/像素格式默认值。TriggerMode/TriggerSource/TriggerActivation
        // 等全部交给宿主在 open() 成功之后按 CameraSpec.mapFeatures 或装配层的触发序列显式 setFeature——
        // 插件自己绝不假设"连续模式"或"硬触发"这类默认，避免出现"上电即锁死在某个触发模式"的现场事故
        // （CLAUDE.md 海康陷阱 #2 的教训）。
        return 0;
    } catch (...) {  // 20261031 ZJH 构造字符串或容器时抛的异常一律接住
        quartzCamCopyStr(pErr, nErrBytes, "exception");  // 20261031 ZJH 报出了异常
        return 9;  // 20261031 ZJH 9 = 内部异常
    }
}

// 20261031 ZJH 按名字写一个参数（值是文本）：依次试枚举、浮点、整型、布尔、字符串（浮点与整型只在值能解析成数时试），有一种成功即返回 0
int hikSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    // 20261031 ZJH 参数为空或相机没打开：返回 1
    if (!p || !p->pHandle || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg or camera not open"); return 1; }
    // 20260905 ZJH 评审修复轮 1（M2）：strName/strNode/parseBoolLoose 里都在构造 std::string，
    // 理论上可能抛 std::bad_alloc；异常不许穿过 C-ABI 边界
    try {
        const std::string strName(szName);                      // 20261031 ZJH 语义名转成字符串，查别名表用
        const char* szAlias = vendorNodeName(strName);          // 陷阱④ 别名表：命中用厂商节点名，否则同名透传
        const std::string strNode = szAlias ? szAlias : strName;  // 20261031 ZJH 最终要写的厂商节点名

        // 陷阱④：写 ExposureTime 前先关自动曝光、写 Gain 前先关自动增益。GenICam 里 ExposureAuto/GainAuto
        // 出厂默认是 Continuous，此时 ExposureTime/Gain 节点只读，直接写会被拒（真机实测 rc=7 ParamRejected）。
        // 两次尝试失败都忽略——部分机型/虚拟相机没有对应的 Auto 节点，不能因为这一步失败就连累真正要写的那个值。
        if (strNode == "ExposureTime")      (void)MV_CC_SetEnumValueByString(p->pHandle, "ExposureAuto", "Off");
        else if (strNode == "Gain")         (void)MV_CC_SetEnumValueByString(p->pHandle, "GainAuto", "Off");  // 20261031 ZJH 写增益前先关自动增益（失败忽略）

        // 分派顺序：先枚举、再浮点、再整型、再布尔、再字符串，第一个 MV_OK 即成功；全部失败把最后一个错误码
        // 以 0x%08X 写进 pErr。这样现场能直接调任意 GenICam 节点，不需要为每个节点类型单独写分支。
        int nLastRc = MV_CC_SetEnumValueByString(p->pHandle, strNode.c_str(), szValue);
        if (nLastRc == MV_OK) return 0;  // 20261031 ZJH 按枚举写成功

        char* pEnd = nullptr;    // 20261031 ZJH 解析停下的位置：没动说明不是数
        const double dVal = std::strtod(szValue, &pEnd);  // 20261031 ZJH 试着按浮点数解析
        if (pEnd != szValue) {   // 能解析出数值才尝试数值类接口，纯字面量（"On"/"RisingEdge"等）留给下面的枚举/字符串
            // 20261031 ZJH 按浮点节点写（SDK 接口收单精度）
            const int nRc = MV_CC_SetFloatValue(p->pHandle, strNode.c_str(), static_cast<float>(dVal));
            if (nRc == MV_OK) return 0;                   // 20261031 ZJH 按浮点写成功
            nLastRc = nRc;       // 20261031 ZJH 记下这次的错误码
        }
        pEnd = nullptr;          // 20261031 ZJH 复位，供整数解析再判一次
        const long long nVal = std::strtoll(szValue, &pEnd, 10);  // 20261031 ZJH 试着按十进制整数解析
        if (pEnd != szValue) {   // 20261031 ZJH 解析出了整数才试整型接口
            const int nRc = MV_CC_SetIntValueEx(p->pHandle, strNode.c_str(), nVal);  // 20261031 ZJH 按整型节点写（64 位）
            if (nRc == MV_OK) return 0;  // 20261031 ZJH 按整型写成功
            nLastRc = nRc;               // 20261031 ZJH 记下这次的错误码
        }
        {
            // 20261031 ZJH 按布尔节点写，值按宽松写法解析
            const int nRc = MV_CC_SetBoolValue(p->pHandle, strNode.c_str(), parseBoolLoose(std::string(szValue)));
            if (nRc == MV_OK) return 0;  // 20261031 ZJH 按布尔写成功
            nLastRc = nRc;               // 20261031 ZJH 记下这次的错误码
        }
        {
            const int nRc = MV_CC_SetStringValue(p->pHandle, strNode.c_str(), szValue);  // 20261031 ZJH 最后按字符串节点原样写
            if (nRc == MV_OK) return 0;  // 20261031 ZJH 按字符串写成功
            nLastRc = nRc;               // 20261031 ZJH 记下这次的错误码
        }

        char szBuf[32];                  // 20261031 ZJH 印错误码用的缓冲
        std::snprintf(szBuf, sizeof(szBuf), "0x%08X", static_cast<unsigned int>(nLastRc));  // 20261031 ZJH 最后一次失败的错误码印成 8 位十六进制
        quartzCamCopyStr(pErr, nErrBytes, szBuf);  // 20261031 ZJH 错误码文字交给调用方
        return 7;                        // 20261031 ZJH 7 = 试过的写法全被拒
    } catch (...) {                      // 20261031 ZJH 构造字符串时抛的异常一律接住
        quartzCamCopyStr(pErr, nErrBytes, "exception");  // 20261031 ZJH 报出了异常
        return 9;                        // 20261031 ZJH 9 = 内部异常
    }
}

// 20261031 ZJH 按名字读一个参数，值以文本写进输出缓冲：0 = 成功，1 = 参数为空或没打开，3 = 读不出，9 = 内部异常
int hikGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle || !szName) return 1;  // 20261031 ZJH 参数为空或相机没打开：返回 1
    // 20260905 ZJH 评审修复轮 1（M2）：strName/strNode 在构造 std::string，理论上可能抛 std::bad_alloc；
    // 异常不许穿过 C-ABI 边界。本函数没有 pErr 可写，异常与"五种接口全部失败"用同一个返回码（9）区分于其它
    // 失败码即可，调用方（PluginCamera::getFeature）只关心 nRc!=0
    try {
        const std::string strName(szName);  // 20261031 ZJH 语义名转成字符串，查别名表用
        const char* szAlias = vendorNodeName(strName);  // 20261031 ZJH 查别名表：命中用厂商节点名，否则同名透传
        const std::string strNode = szAlias ? szAlias : strName;  // 20261031 ZJH 最终要读的厂商节点名

        // 分派顺序：GetStringValue → GetEnumValue(+EntrySymbolic) → GetFloatValue → GetIntValueEx → GetBoolValue，
        // 第一个成功的转成字符串交回——每个 Get 函数只认对应的 GenICam 节点类型，类型不符会返回失败而不是垃圾值，
        // 所以按序尝试等价于"问 SDK 这个节点到底是什么类型"。
        MVCC_STRINGVALUE stStr{};
        // 20261031 ZJH 第一种：按字符串节点读
        if (MV_CC_GetStringValue(p->pHandle, strNode.c_str(), &stStr) == MV_OK) {
            // 20260905 ZJH 评审修复轮 1（M4）：chCurValue[256] 与陷阱③同款问题——头文件没有承诺 NUL 结尾，
            // 裸传给 quartzCamCopyStr（内部逐字节扫到 '\0' 才停）在字段被写满时有越界读风险；
            // 用 fixedArrToStr 先按 sizeof 上界取出安全的 std::string，再拷进 pOut
            const std::string strVal = fixedArrToStr(reinterpret_cast<const unsigned char*>(stStr.chCurValue), sizeof(stStr.chCurValue));
            quartzCamCopyStr(pOut, nOutBytes, strVal.c_str());  // 20261031 ZJH 截断拷进调用方缓冲
            return 0;  // 20261031 ZJH 读成功
        }
        MVCC_ENUMVALUE stEnum{};  // 20261031 ZJH 枚举节点的当前值（数值形式）
        // 20261031 ZJH 第二种：按枚举节点读，再把数值换成符号名
        if (MV_CC_GetEnumValue(p->pHandle, strNode.c_str(), &stEnum) == MV_OK) {
            MVCC_ENUMENTRY stEntry{};  // 20261031 ZJH 按数值查符号名用的条目
            stEntry.nValue = stEnum.nCurValue;  // 20261031 ZJH 要查的是当前值
            // 20261031 ZJH 查到符号名（如「Mono8」）就交符号名
            if (MV_CC_GetEnumEntrySymbolic(p->pHandle, strNode.c_str(), &stEntry) == MV_OK) {
                // 20260905 ZJH chSymbolic[64] 同款问题：MVCC_ENUMENTRY 也是定长字符数组，同样没有 NUL 结尾承诺
                const std::string strSym = fixedArrToStr(reinterpret_cast<const unsigned char*>(stEntry.chSymbolic), sizeof(stEntry.chSymbolic));
                quartzCamCopyStr(pOut, nOutBytes, strSym.c_str());             // 20261031 ZJH 截断拷进调用方缓冲
            } else {  // 20261031 ZJH 查不到符号名：退回交数值
                char szBuf[32];  // 20261031 ZJH 印数值用的缓冲
                std::snprintf(szBuf, sizeof(szBuf), "%u", stEnum.nCurValue);   // 拿不到符号名就退回数字，至少不是空
                quartzCamCopyStr(pOut, nOutBytes, szBuf);                      // 20261031 ZJH 截断拷进调用方缓冲
            }
            return 0;  // 20261031 ZJH 读成功
        }
        MVCC_FLOATVALUE stFloat{};  // 20261031 ZJH 浮点节点的当前值与范围
        // 20261031 ZJH 第三种：按浮点节点读
        if (MV_CC_GetFloatValue(p->pHandle, strNode.c_str(), &stFloat) == MV_OK) {
            char szBuf[64];         // 20261031 ZJH 印数值用的缓冲
            std::snprintf(szBuf, sizeof(szBuf), "%g", static_cast<double>(stFloat.fCurValue));  // 20261031 ZJH 按「%g」印，只印必要位数
            quartzCamCopyStr(pOut, nOutBytes, szBuf);  // 20261031 ZJH 截断拷进调用方缓冲
            return 0;               // 20261031 ZJH 读成功
        }
        MVCC_INTVALUE_EX stInt{};   // 20261031 ZJH 整型节点的当前值与范围（64 位）
        // 20261031 ZJH 第四种：按整型节点读
        if (MV_CC_GetIntValueEx(p->pHandle, strNode.c_str(), &stInt) == MV_OK) {
            char szBuf[32];         // 20261031 ZJH 印数值用的缓冲
            std::snprintf(szBuf, sizeof(szBuf), "%lld", static_cast<long long>(stInt.nCurValue));  // 20261031 ZJH 按十进制印
            quartzCamCopyStr(pOut, nOutBytes, szBuf);  // 20261031 ZJH 截断拷进调用方缓冲
            return 0;               // 20261031 ZJH 读成功
        }
        bool bVal = false;          // 20261031 ZJH 布尔节点的当前值
        // 20261031 ZJH 第五种：按布尔节点读，交 true / false
        if (MV_CC_GetBoolValue(p->pHandle, strNode.c_str(), &bVal) == MV_OK) {
            quartzCamCopyStr(pOut, nOutBytes, bVal ? "true" : "false");  // 20261031 ZJH 布尔值写成文本
            return 0;               // 20261031 ZJH 读成功
        }
        return 3;   // 五种接口全部失败：节点不存在，或类型不在这五种之内
    } catch (...) {                 // 20261031 ZJH 构造字符串时抛的异常一律接住
        return 9;   // M2：没有 pErr 可写，只能靠非零返回码告诉调用方失败
    }
}

// 20261031 ZJH 开始取流：先核像素格式（只收 Mono8 / 10 / 12 / 16），再叫 SDK 开始取流。已在取流直接当成功
int hikStartGrab(void* h, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }  // 20261031 ZJH 空句柄或没打开：返回 1
    if (p->bGrabbing.load()) return 0;   // 幂等：已经在采集直接成功，与假插件 fakeStartGrab 同款约定

    // 像素格式守卫（S2 只支持 Mono8）：复用 hikGetFeature 走一遍 GetEnumValue+EntrySymbolic，不是 Mono8
    // 直接拒绝——宿主侧 S2 只建单通道 uint8 的 HImage（FrameBuilder 现有限制），喂别的格式会造成后续解释
    // 像素时的静默错误而不是明确报错，所以在这里挡住比让它流到下游更早暴露问题。
    char szPixFmt[64] = {};
    // 20261031 ZJH 读当前像素格式的符号名，读不出就返回 2
    if (hikGetFeature(h, "PixelFormat", szPixFmt, static_cast<int>(sizeof(szPixFmt))) != 0) {
        quartzCamCopyStr(pErr, nErrBytes, "读取 PixelFormat 失败");  // 20261031 ZJH 报读不出像素格式
        return 2;  // 20261031 ZJH 2 = 读不出像素格式
    }
    // 20260929 ZJH M9 C3（裁定 M9-d / M9-k）：放开非 Packed 的 Mono10 / Mono12 / Mono16（宿主建 uint2 图）；
    // Packed 要解包、彩色没有真机可验——都明确拒绝并说清怎么改
    if (std::strcmp(szPixFmt, "Mono8") != 0 && std::strcmp(szPixFmt, "Mono10") != 0 &&
        std::strcmp(szPixFmt, "Mono12") != 0 && std::strcmp(szPixFmt, "Mono16") != 0) {
        char szMsg[256];  // 20261031 ZJH 拼错误文字用的缓冲
        // 20261031 ZJH Packed 格式：提示改成非 Packed 的 Mono10 或 Mono12
        if (std::strstr(szPixFmt, "Packed") != nullptr)
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s 是 Packed 格式：本插件只收非 Packed 的 Mono10 / Mono12，请把 PixelFormat 改成 Mono10 或 Mono12", szPixFmt);
        else              // 20261031 ZJH 其余格式（如彩色）：列出支持的格式
            std::snprintf(szMsg, sizeof(szMsg), "PixelFormat=%s：本插件只收 Mono8 / Mono10 / Mono12 / Mono16（彩色格式待彩色相机验证）", szPixFmt);
        quartzCamCopyStr(pErr, nErrBytes, szMsg);  // 20261031 ZJH 截断拷进调用方的错误缓冲
        return 3;         // 20261031 ZJH 3 = 像素格式不支持
    }

    const int nRc = MV_CC_StartGrabbing(p->pHandle);  // 20261031 ZJH 叫 SDK 开始取流，帧从此经取流回调到达
    // 20261031 ZJH 开始取流失败：报错误码，返回 4
    if (nRc != MV_OK) {
        char szBuf[96];  // 20261031 ZJH 拼错误文字用的缓冲
        // 20261031 ZJH 错误文字带上 8 位十六进制的错误码
        std::snprintf(szBuf, sizeof(szBuf), "MV_CC_StartGrabbing 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);  // 20261031 ZJH 截断拷进调用方的错误缓冲
        return 4;               // 20261031 ZJH 4 = SDK 开始取流失败
    }
    p->bGrabbing.store(true);   // 只有 MV_CC_StartGrabbing 真正成功之后才置真：回调据此判断"现在该不该处理帧"
    return 0;                   // 20261031 ZJH 取流已开始
}

// 20261031 ZJH 一帧要多少字节（宿主按它备块）：读相机的「PayloadSize」节点，未打开或读不出返回 -1
long long hikPayloadSize(void* h) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return -1;   // 未打开返回 -1（C-ABI 契约原文）
    MVCC_INTVALUE_EX stVal{};           // 20261031 ZJH 整型节点的当前值与范围
    if (MV_CC_GetIntValueEx(p->pHandle, "PayloadSize", &stVal) != MV_OK) return -1;  // 20261031 ZJH 读不出也按 -1 报
    return static_cast<long long>(stVal.nCurValue);  // 20261031 ZJH 当前一帧的字节数
}

// 20261031 ZJH 软触发一次：执行相机的「TriggerSoftware」命令，1 = 成功，0 = 失败
int hikSoftTrigger(void* h) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 0;      // 20261031 ZJH 空句柄或没打开：按失败报 0
    return (MV_CC_SetCommandValue(p->pHandle, "TriggerSoftware") == MV_OK) ? 1 : 0;  // 20261031 ZJH 执行命令节点，成功报 1
}

// 20261031 ZJH 连着没有：转问 SDK，1 = 连着
int hikIsConnected(void* h) {
    HikCam* p = static_cast<HikCam*>(h);                  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 0;                      // 20261031 ZJH 空句柄或没打开：当没连着
    return MV_CC_IsDeviceConnected(p->pHandle) ? 1 : 0;   // 头文件确认有此 API（返回 bool），直接转发
}

// 20260929 ZJH M9 C3：参数描述（「键=值\n」多行，格式见 CameraAbi.h）。先问节点类型，再按类型取当前值与范围（整数带步长、枚举带全部项），
// 访问权限另问。名字走与 setFeature / getFeature 同一张别名表（ExposureTimeUs 等）
int hikGetFeatureInfo(void* h, const char* szName, char* pOut, int nOutBytes) {
    HikCam* p = static_cast<HikCam*>(h);  // 20261031 ZJH 句柄还原成实例
    if (!p || !p->pHandle) return 1;   // 未打开
    if (!szName) return 3;             // 20261031 ZJH 没给名字：当没有这个参数
    try {  // 20261031 ZJH 构造字符串可能抛，在这里接住
        const std::string strName(szName);                  // 20261031 ZJH 语义名转成字符串，查别名表用
        const char* szAlias = vendorNodeName(strName);      // 20261031 ZJH 查别名表：命中用厂商节点名
        const char* szNode  = szAlias ? szAlias : szName;   // 别名表里没有：同名透传
        MV_XML_InterfaceType eType = IFT_IValue;            // 20261031 ZJH 节点的接口类型，由 SDK 填
        if (MV_XML_GetNodeInterfaceType(p->pHandle, szNode, &eType) != MV_OK) return 3;   // 没有这个节点
        std::string strOut;  // 20261031 ZJH 拼好的描述文本
        char szBuf[512];     // 20261031 ZJH 格式化数值用的缓冲
        // 20261031 ZJH 按节点类型取当前值与范围
        switch (eType) {
        case IFT_IInteger: {  // 20261031 ZJH 整数：带最小、最大与步长
            MVCC_INTVALUE_EX st{};  // 20261031 ZJH 整型节点的当前值与范围
            if (MV_CC_GetIntValueEx(p->pHandle, szNode, &st) != MV_OK) return 3;  // 20261031 ZJH 读不出：当没有这个参数
            // 20261031 ZJH 按模板写出类型、当前值、范围与步长
            std::snprintf(szBuf, sizeof(szBuf), "type=int\nvalue=%lld\nmin=%lld\nmax=%lld\ninc=%lld\n",
                          static_cast<long long>(st.nCurValue), static_cast<long long>(st.nMin),
                          static_cast<long long>(st.nMax), static_cast<long long>(st.nInc));
            strOut = szBuf;  // 20261031 ZJH 存进描述文本
            break;
        }
        case IFT_IFloat: {   // 20261031 ZJH 浮点：带最小、最大
            MVCC_FLOATVALUE st{};  // 20261031 ZJH 浮点节点的当前值与范围
            if (MV_CC_GetFloatValue(p->pHandle, szNode, &st) != MV_OK) return 3;  // 20261031 ZJH 读不出：当没有这个参数
            // 20261031 ZJH 按模板写出类型、当前值与范围（9 位有效数字）
            std::snprintf(szBuf, sizeof(szBuf), "type=float\nvalue=%.9g\nmin=%.9g\nmax=%.9g\n",
                          static_cast<double>(st.fCurValue), static_cast<double>(st.fMin), static_cast<double>(st.fMax));
            strOut = szBuf;  // 20261031 ZJH 存进描述文本
            break;
        }
        case IFT_IEnumeration: {              // 20261031 ZJH 枚举：带当前项与全部项的符号名
            MVCC_ENUMVALUE st{};              // 20261031 ZJH 枚举节点的当前值与全部支持值
            if (MV_CC_GetEnumValue(p->pHandle, szNode, &st) != MV_OK) return 3;  // 20261031 ZJH 读不出：当没有这个参数
            std::string strCur, strEntries;   // 当前项的符号名；全部项逗号分隔
            // 20261031 ZJH 逐个支持值查符号名，个数不超过 SDK 数组上限
            for (unsigned int i = 0; i < st.nSupportedNum && i < MV_MAX_XML_SYMBOLIC_NUM; ++i) {
                MVCC_ENUMENTRY e{};           // 20261031 ZJH 按数值查符号名用的条目
                e.nValue = st.nSupportValue[i];  // 20261031 ZJH 要查的是第 i 个支持值
                if (MV_CC_GetEnumEntrySymbolic(p->pHandle, szNode, &e) != MV_OK) continue;   // 取不到符号名的项跳过
                const std::string strSym = fixedArrToStr(reinterpret_cast<const unsigned char*>(e.chSymbolic), sizeof(e.chSymbolic));   // 陷阱③
                if (!strEntries.empty()) strEntries += ",";  // 20261031 ZJH 第二项起先加逗号
                strEntries += strSym;                        // 20261031 ZJH 追加这一项
                if (st.nSupportValue[i] == st.nCurValue) strCur = strSym;  // 20261031 ZJH 这一项就是当前值：记下符号名
            }
            strOut = "type=enum\nvalue=" + strCur + "\nentries=" + strEntries + "\n";  // 20261031 ZJH 拼出类型、当前项与全部项
            break;
        }
        case IFT_IBoolean: {  // 20261031 ZJH 布尔：只有当前值
            bool bVal = false;  // 20261031 ZJH 布尔节点的当前值
            if (MV_CC_GetBoolValue(p->pHandle, szNode, &bVal) != MV_OK) return 3;  // 20261031 ZJH 读不出：当没有这个参数
            strOut = std::string("type=bool\nvalue=") + (bVal ? "true" : "false") + "\n";  // 20261031 ZJH 拼出类型与当前值
            break;
        }
        case IFT_IString: {  // 20261031 ZJH 字符串：只有当前值
            MVCC_STRINGVALUE st{};  // 20261031 ZJH 字符串节点的当前值
            if (MV_CC_GetStringValue(p->pHandle, szNode, &st) != MV_OK) return 3;  // 20261031 ZJH 读不出：当没有这个参数
            strOut = "type=string\nvalue=" + fixedArrToStr(reinterpret_cast<const unsigned char*>(st.chCurValue), sizeof(st.chCurValue)) + "\n";   // 陷阱③
            break;
        }
        case IFT_ICommand:  // 20261031 ZJH 命令：没有值，只报类型
            strOut = "type=command\n";  // 20261031 ZJH 只有类型一行
            break;
        default:        // 20261031 ZJH 其余类型不给描述
            return 3;   // 分类、寄存器等：设备页不编辑
        }
        MV_XML_AccessMode eAccess = AM_NI;  // 20261031 ZJH 节点的访问权限，缺省按「未实现」
        // 20261031 ZJH 问得到访问权限才追加 access 一行，问不到就不写
        if (MV_XML_GetNodeAccessMode(p->pHandle, szNode, &eAccess) == MV_OK) {
            // 20261031 ZJH 读写、只读、只写各自对应，其余一律当不可用
            const char* szAcc = eAccess == AM_RW ? "rw" : (eAccess == AM_RO ? "ro" : (eAccess == AM_WO ? "wo" : "na"));
            strOut += std::string("access=") + szAcc + "\n";  // 20261031 ZJH 追加访问权限一行
        }
        const int nNeed = static_cast<int>(strOut.size()) + 1;  // 20261031 ZJH 连结尾零一共要多少字节
        if (!pOut || nOutBytes < nNeed) return -nNeed;   // 缓冲不足：报需要的字节数
        quartzCamCopyStr(pOut, nOutBytes, strOut.c_str());      // 20261031 ZJH 拷进调用方缓冲
        return 0;   // 20261031 ZJH 成功
    } catch (...) {  // 20261031 ZJH 构造字符串时抛的异常一律接住
        return 9;   // C++ 异常不许穿过 C 边界
    }
}

// 20261031 ZJH 函数表：成员顺序必须与「QuartzCameraVTable」一一对应
const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),  // 20261031 ZJH 首成员：本头的完整表大小（1.1 口径）
    hikBrand, hikEnumerate, hikCreate, hikDestroy, hikOpen, hikClose,
    hikSetFeature, hikGetFeature, hikPayloadSize, hikStartGrab, hikStopGrab,
    hikSoftTrigger, hikIsConnected,
    hikGetFeatureInfo   // 20260929 ZJH M9 C3：1.1
};

}  // namespace

// 20261031 ZJH 导出：ABI 版本号（同宿主头文件），宿主比对主次版本决定加不加载
extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
// 20261031 ZJH 导出：函数表地址，宿主经它调全部功能
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
