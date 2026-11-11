#pragma once
#include "AbiExport.h"
#include <QtGlobal>
#include <QString>
#include <cstring>
#include <exception>   // 20260929 ZJH 规范审查 P0-8：guardRegistration 接 std::exception
#include <HVersNum.h>   // 20260902 ZJH HLIB_MAJOR_NUM / HLIB_MINOR_NUM：指纹里的 HALCON 版本来自编译期，不靠运行时查

namespace quartz::abi {

class IToolRegistry;   // Task 2 定义

// 20260903 ZJH v2（S0-b3）：ToolStatus 追加 Aborted；Frame 加 pKeepAlive；RunContext 加 strStation/nRunSeq/nDeadlineUs；
// ToolContext 改由 RunContext 构造并加 nNodeIndex。任何契约改动即 +1，主程序要求严格相等
// 20260903 ZJH v2 布局意图（终审 C1）：Frame 里 pKeepAlive 声明在 hoImage 之前，池要比引用它内存的 HImage 后析构；
// 这是同一版本内的定案（v2 尚未推送、仓库外没有第三方插件编过 v2），故 kAbiVersion 不再动，但改回去就是布局变更
// 20260928 ZJH v3（⑤a 一图多件铺路）：FieldDesc 尾部追加 nElemType / strAxis。QVector<FieldDesc> 跨 DLL 传，旧插件元素尺寸
// 对不上是未定义行为、加载器拦不住——升版后没重建的插件在注册之前就被点名拒绝（「nAbiVersion 3 != 2」）。
// 顺带补上一个洞：ParamSpec 追加 strFileFilter / bMultiKey 时没升版（同样是跨 DLL 的 QVector<ParamSpec>），这次一并算进 v3
// 20260930 ZJH v4（合 main 时对上规范审查 P0-7 的尺寸快照）：设备线 M9 C2 / C6c 在 Frame 末尾追加 nDeviceTsUs / nGroupFrames（88 → 104 字节）。
// 当时按「只追加在末尾、旧插件读前面字段不受影响」没升版；尺寸快照的规矩是尺寸一变就升（插件与宿主各按自己的布局构造 / 拷贝整个 Frame）
// 20261026 ZJH v5（P2-c1 多相机检测工位）：Frame 末尾追加 vecPeers（同组其它相机的帧，104 → 136 字节，Debug）。按 v4 定下的规矩尺寸一变就升：
// 没重建的旧算子插件在注册之前就被点名拒绝，不在布局对不上的 Frame 上跑
// 20261111 ZJH v6（标定 P4 多路各自一份标定）：RunContext 末尾追加 pCalibs（96 → 104 字节，Debug）；ICalibView 同期在末尾追加的 unusableReason / statusNote
// （P3，虚函数表尾部、纯调用方不受影响）也一并算进这次升版。没重建的旧算子插件在注册之前就被点名拒绝
inline constexpr quint32 kAbiVersion = 6;

// 20260902 ZJH 插件指纹（spec §5.7）：只准尾部增长，全部字段 trivially copyable，跨 DLL 按字节比
struct ToolPluginAbi {
    quint32 nStructSize;     // 20261031 ZJH 本结构的字节数，主程序据此认出布局是否同代
    quint32 nAbiVersion;     // 20261031 ZJH 插件编译时的契约版本，与 kAbiVersion 严格相等才加载
    quint32 nMsvcVersion;    // _MSC_VER
    quint32 nQtVersion;      // QT_VERSION
    quint32 nHalconMajor;    // 20261031 ZJH 编译期 HALCON 主版本号
    quint32 nHalconMinor;    // 20261031 ZJH 编译期 HALCON 次版本号
    quint32 nDebugBuild;     // 1 = _DEBUG；Debug 与 Release 绝不混装
    char    szPluginName[32];  // 20261031 ZJH 插件名，定长且保证以零结尾
    char    szPluginVersion[16];  // 20261031 ZJH 插件自报的版本串，定长且保证以零结尾
};
// 20261031 ZJH 编译期把关：指纹只能是纯数据，才能按字节比对
static_assert(std::is_trivially_copyable_v<ToolPluginAbi>, "指纹必须能按字节跨 DLL 传递");

// 20260902 ZJH inline 而不是导出函数：宏值要取「调用方自己这个编译单元」的，插件编它自己的、主程序编主程序的，
// 若做成 DLL 里的导出函数，所有人拿到的都是 DLL 的编译环境，指纹就失去意义
inline ToolPluginAbi makeFingerprint(const char* szName, const char* szVersion) {
    ToolPluginAbi fp{};  // 20261031 ZJH 值初始化，未写到的字节全为零
    fp.nStructSize   = static_cast<quint32>(sizeof(ToolPluginAbi));  // 20261031 ZJH 记下本编译单元看到的结构尺寸
    fp.nAbiVersion   = kAbiVersion;  // 20261031 ZJH 记下本编译单元看到的契约版本
    fp.nMsvcVersion  = static_cast<quint32>(_MSC_VER);               // 20261031 ZJH 编译器版本取自调用方自己的编译环境
    fp.nQtVersion    = static_cast<quint32>(QT_VERSION);             // 20261031 ZJH Qt 版本取自调用方自己的编译环境
    fp.nHalconMajor  = static_cast<quint32>(HLIB_MAJOR_NUM);         // 20261031 ZJH HALCON 主版本，来自编译期头文件
    fp.nHalconMinor  = static_cast<quint32>(HLIB_MINOR_NUM);         // 20261031 ZJH HALCON 次版本，来自编译期头文件
#if defined(_DEBUG)  // 20261031 ZJH 调试版编译时走这一支
    fp.nDebugBuild = 1;  // 20261031 ZJH 标记为 Debug 构建
#else                    // 20261031 ZJH 发布版编译时走这一支
    fp.nDebugBuild = 0;  // 20261031 ZJH 标记为 Release 构建
#endif
    // 20260902 ZJH 定长数组必须保证 '\0' 结尾：strncpy 填满时不补零，主程序读到相邻字段就是越界读。
    // 20260902 ZJH 构建期发现 std::strncpy 在 MSVC 下报 C4996 弃用警告（/W4 零警告红线不能破），
    // 改用 strncpy_s + _TRUNCATE：数组重载自动推导缓冲区大小，源串过长时截断且始终补 '\0'，语义与原写法一致
    strncpy_s(fp.szPluginName, szName ? szName : "", _TRUNCATE);
    strncpy_s(fp.szPluginVersion, szVersion ? szVersion : "", _TRUNCATE);  // 20261031 ZJH 版本串同样截断并补零，空指针当空串
    return fp;  // 20261031 ZJH 返回填好的指纹（按值返回，不跨 DLL 共享内存）
}

// 20260902 ZJH 逐字段比对，返回第一个不等字段的说明（含双方值）；空串表示全等。名字与版本不参与比对
QUARTZ_ABI_API QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs);

// 20260903 ZJH quartz_abi.dll 自己的指纹（终审 I5）：这里刻意**不是** inline，实现放 .cpp 里，
// 宏在编 DLL 的那一刻展开，返回的就是「这个 .dll 文件是怎么编出来的」。
// 为什么需要它：原来只校验插件，abi 自身被换成旧版或 Release 版时符号照样解析得到，
// 结构布局却已经变了，谁都不报错，直接静默 UB。主程序启动时拿本地 makeFingerprint 与它比一下就能挡住。
QUARTZ_ABI_API ToolPluginAbi abiSelfFingerprint();

// 20260902 ZJH 每个算子 DLL 必须导出且签名永不变更的两个函数（extern "C"，名字不修饰）
using QuartzToolAbiFn       = const ToolPluginAbi* (*)();
using QuartzRegisterToolsFn = void (*)(IToolRegistry&);  // 20261031 ZJH 注册函数的签名：拿到注册接口，往里登记算子
inline constexpr const char* kToolAbiFnName       = "quartzToolAbi";  // 20261031 ZJH 指纹导出函数的符号名，宿主按名查找
inline constexpr const char* kRegisterToolsFnName = "quartzRegisterTools";  // 20261031 ZJH 注册导出函数的符号名，宿主按名查找

// 20260929 ZJH 规范审查 P0-8：插件注册入口的异常屏障。quartzRegisterTools 是 extern "C" 函数，MSVC /EHsc 下编译器
// 假定 extern "C" 函数不抛——异常从这里穿出去是未定义行为（可能连栈上对象的析构都不跑），宿主 PluginHost 那边的 catch 救不了。
// 每个插件的注册体都经它跑：接住一切、qWarning 报出来，绝不外抛。inline 放头文件：它在插件自己的编译单元里展开，
// 不跨 DLL 边界，不改任何跨 DLL 的布局，所以**不**升 kAbiVersion
template <class Fn>
void guardRegistration(const char* szPlugin, Fn&& fnRegister) noexcept {
    try {               // 20261031 ZJH 注册体里的任何异常都在这里截住
        fnRegister();   // 插件原来的注册体
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常：带上原因文字报警
        // 20261031 ZJH 报警本身也包一层，连打日志抛的异常都吞掉
        try { qWarning("%s: quartzRegisterTools 抛异常：%s", szPlugin, e.what()); } catch (...) {}
    } catch (...) {     // 20261031 ZJH 非标准异常：只报插件名
        // 20261031 ZJH 同样把报警自身可能抛的异常吞掉
        try { qWarning("%s: quartzRegisterTools 抛非标准异常", szPlugin); } catch (...) {}
    }
}

}
