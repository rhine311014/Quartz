// 20260905 ZJH 海康 MVS 相机插件（S2-a Task 7，S2 设计 §3）：真机实现，静态链 MvCameraControl.lib。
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

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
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
void ensureSdkInitialized() {
    std::call_once(g_sdkInitFlag, [] { MV_CC_Initialize(); });
}

// 20260905 ZJH 陷阱③（海康定长字符数组未必 '\0' 结尾）：chModelName/chSerialNumber/chUserDefinedName/
// chManufacturerName 这些定长 unsigned char 数组被写满时不保证有终止符（CLAUDE.md 海康陷阱 #3）。
// 裸 reinterpret_cast 构 std::string 会一路扫到下一个偶然出现的 0 字节，读到相邻字段的垃圾数据。
// 本函数以调用方传入的 nCap（字段的 sizeof）为硬上界，扫到 '\0' 或 nCap 即停，绝不越界读。
std::string fixedArrToStr(const unsigned char* p, size_t nCap) {
    if (!p) return std::string();
    size_t n = 0;
    while (n < nCap && p[n] != '\0') ++n;
    return std::string(reinterpret_cast<const char*>(p), n);
}

// 20260905 ZJH 陷阱④（曝光/增益语义名别名）：ExposureTime 与 ExposureTimeUs 两个语义名并存，都指向厂商节点
// "ExposureTime"——方便现场脚本用毫秒/微秒两种习惯叫法；PacketSize/PacketDelay 是比 GevSCPSPacketSize/
// GevSCPD 好记的别名。表里没有的名字按同名透传：TriggerMode/TriggerSource/TriggerActivation/Gain/Width/
// Height 等标准 GenICam 节点名本来就与语义名相同，不需要额外映射。返回 nullptr 表示同名透传，调用方用原名。
const char* vendorNodeName(const std::string& strName) {
    static const std::unordered_map<std::string, const char*> s_map = {
        {"PacketSize",     "GevSCPSPacketSize"},
        {"PacketDelay",    "GevSCPD"},
        {"ExposureTimeUs", "ExposureTime"},
        {"ExposureTime",   "ExposureTime"},
    };
    const auto it = s_map.find(strName);
    return it != s_map.end() ? it->second : nullptr;
}

// 20260905 ZJH setFeature 的布尔分支用：宽松接受几种常见写法。PluginCamera::setFeature 对 QVariant bool
// 固定写成 "true"/"false"（见 PluginCamera.cpp），这里额外兼容 "1"/"On" 这类现场脚本可能直接写的字面量。
bool parseBoolLoose(const std::string& strValue) {
    return strValue == "true" || strValue == "True" || strValue == "TRUE" ||
           strValue == "1" || strValue == "On" || strValue == "on";
}

struct HikCam {
    void*                pHandle = nullptr;   // MV_CC_CreateHandle 交回的句柄；空表示尚未成功 open()
    QuartzCameraHostApi  api{};                // open() 时整份写入一次，取流期间不再变（回调线程据此安全无锁读，同 FakeCamera.cpp 的 nWidth 注释同一道理）
    bool                 bGrabbing = false;    // 只在控制线程读写（startGrab/stopGrab 由调用方串行调用，ICamera.h 线程契约），不需要原子量
};

// 20260905 ZJH 取流回调：__stdcall 调用约定要与 MvImageCallbackEx 类型定义完全一致（MvCameraControl.h）。
// 回调体只做三件事：acquireBlock → 校验 nBytes>=nFrameLen 且 nFrameLen==nWidth*nHeight（Mono8，
// startGrab 前已经守卫过像素格式）→ memcpy → 填 QuartzRawFrameC → onFrame。块不够大就 releaseBlock+log(2,..)，
// 不 memcpy。这条线程是海康 SDK 自己的采集线程：绝不抛异常、绝不阻塞、绝不调 SDK 的控制函数
// （StartGrabbing/StopGrabbing/CloseDevice 等）——那些函数很可能与本线程的调用者产生锁序问题。
void __stdcall hikImageCallback(unsigned char* pData, MV_FRAME_OUT_INFO_EX* pFrameInfo, void* pUser) {
    HikCam* p = static_cast<HikCam*>(pUser);
    if (!p || !pData || !pFrameInfo) return;                 // 防御：SDK 理论上不会传空，但回调线程崩溃代价极高
    if (!p->api.acquireBlock || !p->api.onFrame) return;      // 宿主函数表不完整：没法交帧，直接放弃这一帧

    const unsigned long long nNeed = static_cast<unsigned long long>(pFrameInfo->nWidth) *
                                      static_cast<unsigned long long>(pFrameInfo->nHeight);   // Mono8：1 字节/像素
    unsigned long long nBytes = 0;
    unsigned char* pBlock = p->api.acquireBlock(p->api.pUser, &nBytes);
    if (!pBlock) return;   // 池空：插件直接丢帧返回，绝不自己分配顶上（CameraAbi.h::QuartzCameraHostApi 注释）

    if (nBytes < static_cast<unsigned long long>(pFrameInfo->nFrameLen) ||
        static_cast<unsigned long long>(pFrameInfo->nFrameLen) != nNeed) {
        // 块不够大，或者帧长与宽高不符（比如像素格式在取流期间被外部改掉）：还回去，绝不越界写
        if (p->api.releaseBlock) p->api.releaseBlock(p->api.pUser, pBlock);
        if (p->api.log) p->api.log(p->api.pUser, 2, "block too small or frame size mismatch");   // 2=Warn
        return;
    }
    std::memcpy(pBlock, pData, pFrameInfo->nFrameLen);

    QuartzRawFrameC f{};
    f.pData     = pBlock;
    f.nWidth    = static_cast<int>(pFrameInfo->nWidth);
    f.nHeight   = static_cast<int>(pFrameInfo->nHeight);
    f.nChannels = 1;                                                          // startGrab 前已守卫 PixelFormat==Mono8
    f.nFrameId  = static_cast<unsigned long long>(pFrameInfo->nFrameNum);
    // 20260905 ZJH nHostTimeStamp 单位：CameraParams.h 里的注释只写"主机生成的时间戳"，没有标注 ms/us；
    // 按海康官方文档口径（主机侧毫秒计时），×1000 换算成 QuartzRawFrameC::nTsUs 要求的微秒。这是按文档口径
    // 的假设，真机冒烟用例会用连续模式下的帧间隔核对（预期约 1e6/fps 微秒），核对结果写进 Task 7 报告。
    f.nTsUs       = static_cast<long long>(pFrameInfo->nHostTimeStamp) * 1000;
    f.nLostPacket = pFrameInfo->nLostPacket;
    p->api.onFrame(p->api.pUser, &f);
}

const char* hikBrand(void) { return "Hik"; }

int hikEnumerate(char* pBuf, int nBufBytes) {
    ensureSdkInitialized();
    MV_CC_DEVICE_INFO_LIST stList{};
    // 陷阱① 的另一半：枚举完成后不对 SDK/DLL 做任何卸载动作。没有网卡/相机时返回 0 台不算错误
    // （resolution 明确），只在 EnumDevices 本身失败时才提前返回。
    if (MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stList) != MV_OK) return 0;

    std::string strAll;
    int nCount = 0;
    for (unsigned int i = 0; i < stList.nDeviceNum; ++i) {
        MV_CC_DEVICE_INFO* pInfo = stList.pDeviceInfo[i];   // 陷阱③ 见下：定长数组一律走 fixedArrToStr
        if (!pInfo) continue;
        std::string strSerial, strModel;
        if (pInfo->nTLayerType == MV_GIGE_DEVICE) {
            const MV_GIGE_DEVICE_INFO& gige = pInfo->SpecialInfo.stGigEInfo;
            strSerial = fixedArrToStr(gige.chSerialNumber, sizeof(gige.chSerialNumber));   // 陷阱③
            strModel  = fixedArrToStr(gige.chModelName, sizeof(gige.chModelName));         // 陷阱③
        } else if (pInfo->nTLayerType == MV_USB_DEVICE) {
            const MV_USB3_DEVICE_INFO& usb = pInfo->SpecialInfo.stUsb3VInfo;
            strSerial = fixedArrToStr(usb.chSerialNumber, sizeof(usb.chSerialNumber));     // 陷阱③
            strModel  = fixedArrToStr(usb.chModelName, sizeof(usb.chModelName));           // 陷阱③
        } else {
            continue;   // 既非 GigE 也非 USB3：本插件目前只处理这两种传输层（枚举掩码本身也只要了这两种）
        }
        strAll += strSerial; strAll += '\t'; strAll += strModel; strAll += "\tHik\n";   // 每行「序列号\t型号\t品牌」
        ++nCount;
    }
    const int nNeed = static_cast<int>(strAll.size()) + 1;
    if (!pBuf || nBufBytes < nNeed) return -nNeed;   // 缓冲不足：按契约返回所需字节数的相反数
    quartzCamCopyStr(pBuf, nBufBytes, strAll.c_str());
    return nCount;
}

// 20260905 ZJH create()：new 失败（std::bad_alloc）与假插件同款处理——接住转成空指针，异常不出 C 边界
// （FakeCamera.cpp::fakeCreate 同一处注释）。ensureSdkInitialized 放在这里而不是只放 enumerate：
// 调用方也可能先 create() 再 open()，不经过 enumerate() 那条路径，两处都要保证初始化过。
void* hikCreate(void) {
    try {
        ensureSdkInitialized();
        return new HikCam();
    } catch (...) {
        return nullptr;
    }
}

void hikStopGrab(void* h) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->bGrabbing) return;   // 幂等：未取流时直接返回，避免对着没在采集的句柄重复调 SDK
    if (p->pHandle) (void)MV_CC_StopGrabbing(p->pHandle);   // 停止路径上的失败没有更好的补救，返回值不影响后续动作
    p->bGrabbing = false;
}

void hikClose(void* h) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p) return;
    hikStopGrab(h);   // 先停流（幂等），确保 CloseDevice 之前 SDK 不再往回调里塞新帧
    if (p->pHandle) {
        (void)MV_CC_CloseDevice(p->pHandle);
        (void)MV_CC_DestroyHandle(p->pHandle);
        p->pHandle = nullptr;
    }
}

void hikDestroy(void* h) {
    if (!h) return;
    hikClose(h);
    delete static_cast<HikCam*>(h);
}

int hikOpen(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !pApi) { quartzCamCopyStr(pErr, nErrBytes, "null handle or api"); return 1; }
    // 防御性幂等：正常路径下 PluginCamera::open() 自己已经幂等（m_bOpen 为真直接返回，不会重复调 vtable->open），
    // 这里是给直接摸 vtable 的调用方多一道保险——不加这条，重复 open() 会在没有先 close() 的情况下再跑一遍
    // CreateHandle/OpenDevice，覆盖掉 p->pHandle，泄漏第一次的真实 SDK 句柄（FakeCamera 没有这个风险，它没有
    // 真正的操作系统资源可漏；本插件有，这里补上假插件不需要的这一道）
    if (p->pHandle) return 0;
    ensureSdkInitialized();

    // quartzCameraVTable::enumerate 只吐字符串，MV_CC_CreateHandle 需要原始 MV_CC_DEVICE_INFO*，
    // 所以这里重新枚举一次拿指针——与官方 BasicDemo 的用法一致（枚举后立即用同一份列表 CreateHandle）
    MV_CC_DEVICE_INFO_LIST stList{};
    if (MV_CC_EnumDevices(MV_GIGE_DEVICE | MV_USB_DEVICE, &stList) != MV_OK || stList.nDeviceNum == 0) {
        quartzCamCopyStr(pErr, nErrBytes, "未枚举到任何海康相机");
        return 2;
    }

    // 逐台取序列号找目标：陷阱③ 定长数组一律走 fixedArrToStr，绝不裸 reinterpret_cast 构 std::string
    std::vector<std::pair<std::string, MV_CC_DEVICE_INFO*>> vecDevices;
    for (unsigned int i = 0; i < stList.nDeviceNum; ++i) {
        MV_CC_DEVICE_INFO* pInfo = stList.pDeviceInfo[i];
        if (!pInfo) continue;
        std::string strSerial;
        if (pInfo->nTLayerType == MV_GIGE_DEVICE)
            strSerial = fixedArrToStr(pInfo->SpecialInfo.stGigEInfo.chSerialNumber, sizeof(pInfo->SpecialInfo.stGigEInfo.chSerialNumber));
        else if (pInfo->nTLayerType == MV_USB_DEVICE)
            strSerial = fixedArrToStr(pInfo->SpecialInfo.stUsb3VInfo.chSerialNumber, sizeof(pInfo->SpecialInfo.stUsb3VInfo.chSerialNumber));
        else
            continue;
        vecDevices.emplace_back(std::move(strSerial), pInfo);
    }

    const std::string strWant(szSerial ? szSerial : "");
    MV_CC_DEVICE_INFO* pTarget = nullptr;
    if (strWant.empty()) {
        if (!vecDevices.empty()) pTarget = vecDevices.front().second;   // 空 serial：取枚举到的第一台
    } else {
        for (const auto& kv : vecDevices) { if (kv.first == strWant) { pTarget = kv.second; break; } }
    }
    if (!pTarget) {
        std::string strAvail;
        for (size_t i = 0; i < vecDevices.size(); ++i) { if (i) strAvail += ", "; strAvail += vecDevices[i].first; }
        const std::string strMsg = "未找到序列号 " + strWant + "，可见：" + strAvail;
        quartzCamCopyStr(pErr, nErrBytes, strMsg.c_str());
        return 3;
    }

    int nRc = MV_CC_CreateHandle(&p->pHandle, pTarget);
    if (nRc != MV_OK) {
        char szBuf[128];
        std::snprintf(szBuf, sizeof(szBuf), "MV_CC_CreateHandle 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        p->pHandle = nullptr;
        return 4;
    }

    nRc = MV_CC_OpenDevice(p->pHandle, MV_ACCESS_Exclusive, 0);
    if (nRc != MV_OK) {
        char szBuf[192];
        std::snprintf(szBuf, sizeof(szBuf), "MV_CC_OpenDevice 失败，错误码 0x%08X（相机是否被 MVS 客户端占用？）", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        (void)MV_CC_DestroyHandle(p->pHandle);
        p->pHandle = nullptr;
        return 5;
    }

    nRc = MV_CC_RegisterImageCallBackEx(p->pHandle, &hikImageCallback, p);
    if (nRc != MV_OK) {
        char szBuf[128];
        std::snprintf(szBuf, sizeof(szBuf), "MV_CC_RegisterImageCallBackEx 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        (void)MV_CC_CloseDevice(p->pHandle);
        (void)MV_CC_DestroyHandle(p->pHandle);
        p->pHandle = nullptr;
        return 6;
    }

    p->api = *pApi;   // 整份拷走，回调线程从此按这份读（HikCam::api 注释：取流期间不再变，安全无锁读）
    // 陷阱② open() 到此结束：不下发任何触发/曝光/像素格式默认值。TriggerMode/TriggerSource/TriggerActivation
    // 等全部交给宿主在 open() 成功之后按 CameraSpec.mapFeatures 或装配层的触发序列显式 setFeature——
    // 插件自己绝不假设"连续模式"或"硬触发"这类默认，避免出现"上电即锁死在某个触发模式"的现场事故
    // （CLAUDE.md 海康陷阱 #2 的教训）。
    return 0;
}

int hikSetFeature(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle || !szName || !szValue) { quartzCamCopyStr(pErr, nErrBytes, "null arg or camera not open"); return 1; }
    const std::string strName(szName);
    const char* szAlias = vendorNodeName(strName);          // 陷阱④ 别名表：命中用厂商节点名，否则同名透传
    const std::string strNode = szAlias ? szAlias : strName;

    // 陷阱④：写 ExposureTime 前先关自动曝光、写 Gain 前先关自动增益。GenICam 里 ExposureAuto/GainAuto
    // 出厂默认是 Continuous，此时 ExposureTime/Gain 节点只读，直接写会被拒（真机实测 rc=7 ParamRejected）。
    // 两次尝试失败都忽略——部分机型/虚拟相机没有对应的 Auto 节点，不能因为这一步失败就连累真正要写的那个值。
    if (strNode == "ExposureTime")      (void)MV_CC_SetEnumValueByString(p->pHandle, "ExposureAuto", "Off");
    else if (strNode == "Gain")         (void)MV_CC_SetEnumValueByString(p->pHandle, "GainAuto", "Off");

    // 分派顺序：先枚举、再浮点、再整型、再布尔、再字符串，第一个 MV_OK 即成功；全部失败把最后一个错误码
    // 以 0x%08X 写进 pErr。这样现场能直接调任意 GenICam 节点，不需要为每个节点类型单独写分支。
    int nLastRc = MV_CC_SetEnumValueByString(p->pHandle, strNode.c_str(), szValue);
    if (nLastRc == MV_OK) return 0;

    char* pEnd = nullptr;
    const double dVal = std::strtod(szValue, &pEnd);
    if (pEnd != szValue) {   // 能解析出数值才尝试数值类接口，纯字面量（"On"/"RisingEdge"等）留给下面的枚举/字符串
        const int nRc = MV_CC_SetFloatValue(p->pHandle, strNode.c_str(), static_cast<float>(dVal));
        if (nRc == MV_OK) return 0;
        nLastRc = nRc;
    }
    pEnd = nullptr;
    const long long nVal = std::strtoll(szValue, &pEnd, 10);
    if (pEnd != szValue) {
        const int nRc = MV_CC_SetIntValueEx(p->pHandle, strNode.c_str(), nVal);
        if (nRc == MV_OK) return 0;
        nLastRc = nRc;
    }
    {
        const int nRc = MV_CC_SetBoolValue(p->pHandle, strNode.c_str(), parseBoolLoose(std::string(szValue)));
        if (nRc == MV_OK) return 0;
        nLastRc = nRc;
    }
    {
        const int nRc = MV_CC_SetStringValue(p->pHandle, strNode.c_str(), szValue);
        if (nRc == MV_OK) return 0;
        nLastRc = nRc;
    }

    char szBuf[32];
    std::snprintf(szBuf, sizeof(szBuf), "0x%08X", static_cast<unsigned int>(nLastRc));
    quartzCamCopyStr(pErr, nErrBytes, szBuf);
    return 7;
}

int hikGetFeature(void* h, const char* szName, char* pOut, int nOutBytes) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle || !szName) return 1;
    const std::string strName(szName);
    const char* szAlias = vendorNodeName(strName);
    const std::string strNode = szAlias ? szAlias : strName;

    // 分派顺序：GetStringValue → GetEnumValue(+EntrySymbolic) → GetFloatValue → GetIntValueEx → GetBoolValue，
    // 第一个成功的转成字符串交回——每个 Get 函数只认对应的 GenICam 节点类型，类型不符会返回失败而不是垃圾值，
    // 所以按序尝试等价于"问 SDK 这个节点到底是什么类型"。
    MVCC_STRINGVALUE stStr{};
    if (MV_CC_GetStringValue(p->pHandle, strNode.c_str(), &stStr) == MV_OK) {
        quartzCamCopyStr(pOut, nOutBytes, stStr.chCurValue);
        return 0;
    }
    MVCC_ENUMVALUE stEnum{};
    if (MV_CC_GetEnumValue(p->pHandle, strNode.c_str(), &stEnum) == MV_OK) {
        MVCC_ENUMENTRY stEntry{};
        stEntry.nValue = stEnum.nCurValue;
        if (MV_CC_GetEnumEntrySymbolic(p->pHandle, strNode.c_str(), &stEntry) == MV_OK) {
            quartzCamCopyStr(pOut, nOutBytes, stEntry.chSymbolic);
        } else {
            char szBuf[32];
            std::snprintf(szBuf, sizeof(szBuf), "%u", stEnum.nCurValue);   // 拿不到符号名就退回数字，至少不是空
            quartzCamCopyStr(pOut, nOutBytes, szBuf);
        }
        return 0;
    }
    MVCC_FLOATVALUE stFloat{};
    if (MV_CC_GetFloatValue(p->pHandle, strNode.c_str(), &stFloat) == MV_OK) {
        char szBuf[64];
        std::snprintf(szBuf, sizeof(szBuf), "%g", static_cast<double>(stFloat.fCurValue));
        quartzCamCopyStr(pOut, nOutBytes, szBuf);
        return 0;
    }
    MVCC_INTVALUE_EX stInt{};
    if (MV_CC_GetIntValueEx(p->pHandle, strNode.c_str(), &stInt) == MV_OK) {
        char szBuf[32];
        std::snprintf(szBuf, sizeof(szBuf), "%lld", static_cast<long long>(stInt.nCurValue));
        quartzCamCopyStr(pOut, nOutBytes, szBuf);
        return 0;
    }
    bool bVal = false;
    if (MV_CC_GetBoolValue(p->pHandle, strNode.c_str(), &bVal) == MV_OK) {
        quartzCamCopyStr(pOut, nOutBytes, bVal ? "true" : "false");
        return 0;
    }
    return 3;   // 五种接口全部失败：节点不存在，或类型不在这五种之内
}

int hikStartGrab(void* h, char* pErr, int nErrBytes) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle) { quartzCamCopyStr(pErr, nErrBytes, "not open"); return 1; }
    if (p->bGrabbing) return 0;   // 幂等：已经在采集直接成功，与假插件 fakeStartGrab 同款约定

    // 像素格式守卫（S2 只支持 Mono8）：复用 hikGetFeature 走一遍 GetEnumValue+EntrySymbolic，不是 Mono8
    // 直接拒绝——宿主侧 S2 只建单通道 uint8 的 HImage（FrameBuilder 现有限制），喂别的格式会造成后续解释
    // 像素时的静默错误而不是明确报错，所以在这里挡住比让它流到下游更早暴露问题。
    char szPixFmt[64] = {};
    if (hikGetFeature(h, "PixelFormat", szPixFmt, static_cast<int>(sizeof(szPixFmt))) != 0) {
        quartzCamCopyStr(pErr, nErrBytes, "读取 PixelFormat 失败");
        return 2;
    }
    if (std::strcmp(szPixFmt, "Mono8") != 0) {
        char szMsg[96];
        std::snprintf(szMsg, sizeof(szMsg), "S2 只支持 Mono8，当前 %s", szPixFmt);
        quartzCamCopyStr(pErr, nErrBytes, szMsg);
        return 3;
    }

    const int nRc = MV_CC_StartGrabbing(p->pHandle);
    if (nRc != MV_OK) {
        char szBuf[96];
        std::snprintf(szBuf, sizeof(szBuf), "MV_CC_StartGrabbing 失败，错误码 0x%08X", static_cast<unsigned int>(nRc));
        quartzCamCopyStr(pErr, nErrBytes, szBuf);
        return 4;
    }
    p->bGrabbing = true;
    return 0;
}

long long hikPayloadSize(void* h) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle) return -1;   // 未打开返回 -1（C-ABI 契约原文）
    MVCC_INTVALUE_EX stVal{};
    if (MV_CC_GetIntValueEx(p->pHandle, "PayloadSize", &stVal) != MV_OK) return -1;
    return static_cast<long long>(stVal.nCurValue);
}

int hikSoftTrigger(void* h) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle) return 0;
    return (MV_CC_SetCommandValue(p->pHandle, "TriggerSoftware") == MV_OK) ? 1 : 0;
}

int hikIsConnected(void* h) {
    HikCam* p = static_cast<HikCam*>(h);
    if (!p || !p->pHandle) return 0;
    return MV_CC_IsDeviceConnected(p->pHandle) ? 1 : 0;   // 头文件确认有此 API（返回 bool），直接转发
}

const QuartzCameraVTable g_vtable = {
    static_cast<unsigned int>(sizeof(QuartzCameraVTable)),
    hikBrand, hikEnumerate, hikCreate, hikDestroy, hikOpen, hikClose,
    hikSetFeature, hikGetFeature, hikPayloadSize, hikStartGrab, hikStopGrab,
    hikSoftTrigger, hikIsConnected
};

}  // namespace

extern "C" QUARTZ_CAM_EXPORT unsigned int quartzCameraAbiVersion(void) { return QUARTZ_CAMERA_ABI_VERSION; }
extern "C" QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void) { return &g_vtable; }
