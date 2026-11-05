#pragma once
// 20260929 ZJH M9 C6a（设计 docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md §1「C6 细化」，总体计划 M9-T4）：
// IO 卡与光源控制器插件的 C 边界。写法同 CameraAbi.h：纯 C、只比版本号（现场换驱动不该要求整套同版本重编）、函数表只许末尾追加。
// 一台设备可以只有 IO（输入 / 输出）、只有光源通道、或两样都有——个数为 0 的那一类函数宿主不会调。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头
//
// 线程约定（插件必须遵守）：create / destroy / open / close 由宿主的控制线程串行调；**其余函数插件必须线程安全**——
// 宿主会从多条线程同时调（工位线程打结果脉冲、界面线程点塔灯、多帧采集的工位线程设光源）。
// onInputEdge 由插件在它自己的线程上回调（轮询线程 / 驱动中断线程），不许在宿主调进来的函数里同步回调（宿主可能正持着锁）
#include <stddef.h>

#ifdef __cplusplus  // 20261031 ZJH 按 C++ 编译时才包一层 C 链接，纯 C 编译单元看不到它
extern "C" {        // 20261031 ZJH 块内声明一律按 C 链接，导出名不做 C++ 名字修饰
#endif

// 20260929 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
#define QUARTZ_IO_ABI_VERSION  ((1u << 16) | 0u)
#define QUARTZ_IO_ABI_MAJOR(v) ((v) >> 16)  // 20261031 ZJH 从版本号取主版本（高 16 位）
#define QUARTZ_IO_ABI_MINOR(v) ((v) & 0xFFFFu)  // 20261031 ZJH 从版本号取次版本（低 16 位）

#ifdef _WIN32  // 20261031 ZJH Windows 编译：导出入口要标成从 DLL 导出
#  define QUARTZ_IO_EXPORT __declspec(dllexport)  // 20261031 ZJH 标成从 DLL 导出
#else          // 20261031 ZJH 其它平台：不需要导出修饰
#  define QUARTZ_IO_EXPORT                        // 20261031 ZJH 定义成空
#endif

// 20260929 ZJH 光源亮度的量程：千分比（0 = 灭，1000 = 满亮）。控制器自己的档位（0–255、0–100）由插件换算
#define QUARTZ_IO_LIGHT_MAX 1000

// 20260929 ZJH 宿主给插件的回调。输入沿的时刻由宿主在回调到达那一刻打主机单调时钟（同相机帧的口径，裁定 M9-a），插件不必给
typedef struct QuartzIoHostApi {
    void* pUser;                                                  // 宿主上下文，原样传回
    void (*onInputEdge)(void* pUser, int nLine, int bRising);     // 输入沿：线号（0 起），1 = 上升沿、0 = 下降沿
    void (*log)(void* pUser, int nLevel, const char* szText);     // 0 调试、1 信息、2 警告、3 错误
} QuartzIoHostApi;  // 20261031 ZJH 宿主回调表的类型名

// 20260929 ZJH 函数表。返回 int 的一律 0 = 成功、非 0 = 失败（原因写进 pErr，UTF-8）
typedef struct QuartzIoVTable {
    unsigned int nStructSize;                                                              // = 插件编译时的 sizeof(QuartzIoVTable)
    const char* (*brand)(void);                                                            // 品牌名（登记用），如 "Fake"
    int   (*enumerate)(char* pOut, int nOutBytes);                                          // 设备名，'\n' 分隔；返回个数
    void* (*create)(void);  // 20261031 ZJH 新建一个设备实例，返回实例句柄
    void  (*destroy)(void* h);  // 20261031 ZJH 销毁 create 建出的实例
    // 20261031 ZJH 按设备名打开并登记宿主回调表
    int   (*open)(void* h, const char* szDevice, const QuartzIoHostApi* pApi, char* pErr, int nErrBytes);
    void  (*close)(void* h);    // 20261031 ZJH 关闭设备
    int   (*isConnected)(void* h);                                                          // 1 = 连着
    int   (*inputCount)(void* h);  // 20261031 ZJH 输入线个数，0 = 没有输入
    int   (*outputCount)(void* h);  // 20261031 ZJH 输出线个数，0 = 没有输出
    int   (*readInput)(void* h, int nLine, int* pValue, char* pErr, int nErrBytes);          // *pValue：0 / 1
    int   (*writeOutput)(void* h, int nLine, int nValue, char* pErr, int nErrBytes);         // 20261031 ZJH 写一条输出线的电平（0 / 1）
    int   (*readOutput)(void* h, int nLine, int* pValue, char* pErr, int nErrBytes);         // 输出当前电平（界面显示、用例核对）
    int   (*pulseOutput)(void* h, int nLine, int nWidthMs, char* pErr, int nErrBytes);       // 置位、nWidthMs 毫秒后复位；不阻塞调用方
    int   (*lightCount)(void* h);  // 20261031 ZJH 光源通道个数，0 = 没有光源
    int   (*setLight)(void* h, int nChannel, int nLevel, char* pErr, int nErrBytes);         // 亮度 0..QUARTZ_IO_LIGHT_MAX
    int   (*getLight)(void* h, int nChannel, int* pLevel, char* pErr, int nErrBytes);        // 20261031 ZJH 读一个光源通道的当前亮度（千分比）
    int   (*strobe)(void* h, int nChannel, int nWidthUs, char* pErr, int nErrBytes);         // 频闪一次（按当前亮度亮 nWidthUs 微秒）
} QuartzIoVTable;  // 20261031 ZJH 函数表的类型名

// 20260929 ZJH 各版函数表的大小（该版最后一个函数指针的末尾）。宿主判据同相机：≥ 1.0 大小就认，新版函数指针用前判空
#define QUARTZ_IO_VTABLE_SIZE_V10 (offsetof(QuartzIoVTable, strobe) + sizeof(void*))

// 20260929 ZJH 插件只导出这两个符号
QUARTZ_IO_EXPORT unsigned int          quartzIoAbiVersion(void);
QUARTZ_IO_EXPORT const QuartzIoVTable* quartzIoVTable(void);  // 20261031 ZJH 交出插件的函数表，宿主按 nStructSize 判可用范围

// 20260929 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'（static inline，不产生跨 DLL 符号）
static inline void quartzIoCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;  // 20261031 ZJH 已拷的字符数，也是结尾零字符的落点
    if (!pDst || nDstBytes <= 0) return;  // 20261031 ZJH 目标缓冲无效就什么都不做
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }  // 20261031 ZJH 源串非空才拷，最多拷到只剩结尾零的位置
    pDst[i] = '\0';                       // 20261031 ZJH 补结尾零：源为空时得空串
}

#ifdef __cplusplus                        // 20261031 ZJH 与开头配对：按 C++ 编译时收起 C 链接块
}
#endif
