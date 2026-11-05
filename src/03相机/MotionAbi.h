#pragma once
// 20261014 ZJH Q11b-T1 运动控制器插件的 C 边界（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §1，裁定 Q11b-R1；ADR 0023）。
// 写法同 IoAbi.h / CameraAbi.h：纯 C、只比版本号（现场换驱动不该要求整套同版本重编）、函数表只许末尾追加。
// 厂商运动控制器（ACS、PMAC、倍福 ADS、机器人控制器 SDK…）照这个边界写插件，装配工位的运动输出「运动插件」经它下发、读位置、中止。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头
//
// 约定（插件必须遵守）：
//   · 线程：create / destroy / open / close 由宿主的控制线程串行调；**其余函数插件必须线程安全**——宿主会从多条线程同时调
//     （装配工位线程下发与等到位、界面线程回读与点动、设备窗口定时回读）。log 回调插件可在任意线程调。
//     宿主保证 close / destroy 不与别的线程正在进行的调用重叠：先挡新调用、再等在途调用返回；等不到（有线程卡死在插件里）就不再调插件、
//     不 close / destroy（漏一个句柄，不挂死），记一条致命日志（Q11b 评审 A-I3）。
//   · 时限：除 open 以外每个函数都必须在有限时间内返回——插件给 SDK 的通信设超时（建议 ≤ 1 s）；moveAbs 不阻塞，见下。界面线程也会调这些函数，
//     卡住就是整个程序无响应。
//   · 必需与可空（宿主加载时核，缺必需的不登记、点名缺哪个——Q11b 评审 A-I4）：brand / create / destroy / open / close / axisCount / moveAbs /
//     readPos / status / halt 必需；enumerate / isConnected / axisName / resetFault 可空（= 不支持）。中止尤其不能缺：视觉放弃之后要停得住轴。
//   · 按轴：一台控制器有若干根轴（轴号 0 起），一个装配工位用其中几根（轴映射），几根轴可以分给不同的工位——所以下发、读位置、状态、中止、复位都带轴号数组。
//   · 单位：直线轴 mm、旋转轴度（与 Quartz 实轴同口径）；脉冲 / 编码器计数由插件换算。
//   · moveAbs 不阻塞：收下就返回 0；**返回 0 之前必须把这几根轴的「到位」清掉**——到位位永远指最近一笔（真控制器的状态有滞后时，插件自己记一个
//     「下发了还没见到运动」的标记，别让宿主读到上一笔的到位）；走的途中收新目标（按新目标走）；轴故障或没就绪时拒（非 0 + 原因）。
//     几根轴一起下发时**要么全收、要么一根都不动**。**返回非 0 必须保证这一笔一根都没送到控制器**；送没送到拿不准时（比如 SDK 发出后等应答超时），
//     插件先对这几根轴中止、再返回非 0 并在原因里写明。宿主被拒时也会补发一次中止兜底（Q11b 评审 A-I1；中止空闲轴没有副作用）。
//   · readPos 成功时必须写满 nCount 个位置；宿主预填 NaN，漏填的轴当读不出（Q11b 评审 A-I6）。
//   · halt 是中止：减速停下、不续走被中止的那一笔、到位位保持 0；之后新的 moveAbs 照收（插件里没有锁存的停止状态——设备窗口「停止」的锁存在宿主侧，
//     插件不知道）。close 之前插件中止**本句柄下发过、还在走的轴**；没下发过的轴不碰（同一台控制器上不归 Quartz 管的轴照常——Q11b 评审 A-M8）。
//     注意宿主每次全量重装都会 close 再 open。
//   · status 把给定的几根轴合起来报：就绪 = 都就绪、到位 = 都走到了各自最近一笔的目标、故障 = 任一故障（故障码取第一根故障轴的）、运动中 = 任一在动。
//     就绪 = 能收指令：**走的途中保持 1**（能收新目标）；掉使能、急停时清就绪或置故障——宿主在途中看到就绪掉了，按故障同口径中止（Q11b 评审 A-M9）。
//   · 返回 int 的一律 0 = 成功、非 0 = 失败（原因写进 pErr，UTF-8）；轴号越界拒。
#include <stddef.h>

#ifdef __cplusplus  // 20261031 ZJH 按 C++ 编译时才包一层 C 链接，纯 C 编译单元看不到它
extern "C" {        // 20261031 ZJH 块内声明一律按 C 链接，导出名不做 C++ 名字修饰
#endif

// 20261014 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
#define QUARTZ_MOTION_ABI_VERSION  ((1u << 16) | 0u)
#define QUARTZ_MOTION_ABI_MAJOR(v) ((v) >> 16)  // 20261031 ZJH 从版本号取主版本（高 16 位）
#define QUARTZ_MOTION_ABI_MINOR(v) ((v) & 0xFFFFu)  // 20261031 ZJH 从版本号取次版本（低 16 位）

#ifdef _WIN32  // 20261031 ZJH Windows 编译：导出入口要标成从 DLL 导出
#  define QUARTZ_MOTION_EXPORT __declspec(dllexport)  // 20261031 ZJH 标成从 DLL 导出
#else          // 20261031 ZJH 其它平台：不需要导出修饰
#  define QUARTZ_MOTION_EXPORT                        // 20261031 ZJH 定义成空
#endif

// 20261014 ZJH 状态位（status 把给定的几根轴合起来报）
#define QUARTZ_MOTION_ST_READY  0x0001u   // 都就绪（能收指令）
#define QUARTZ_MOTION_ST_INPOS  0x0002u   // 都走到了各自最近一笔的目标
#define QUARTZ_MOTION_ST_FAULT  0x0004u   // 任一故障（故障码取第一根故障轴的）
#define QUARTZ_MOTION_ST_MOVING 0x0008u   // 任一在动（只给人看，宿主不靠它判到位）

// 20261014 ZJH 宿主给插件的回调
typedef struct QuartzMotionHostApi {
    void* pUser;                                                  // 宿主上下文，原样传回
    void (*log)(void* pUser, int nLevel, const char* szText);     // 0 调试、1 信息、2 警告、3 错误
} QuartzMotionHostApi;  // 20261031 ZJH 宿主回调表的类型名

// 20261014 ZJH 函数表。返回 int 的一律 0 = 成功、非 0 = 失败（原因写进 pErr，UTF-8）
typedef struct QuartzMotionVTable {
    unsigned int nStructSize;                                                                            // = 插件编译时的 sizeof(QuartzMotionVTable)
    const char* (*brand)(void);                                                                          // 品牌名（登记用），如 "Fake"
    int   (*enumerate)(char* pOut, int nOutBytes);                                                        // 设备名，'\n' 分隔；返回个数
    void* (*create)(void);  // 20261031 ZJH 新建一个控制器实例，返回实例句柄
    void  (*destroy)(void* h);  // 20261031 ZJH 销毁 create 建出的实例
    // 20261031 ZJH 按设备名打开并登记宿主回调表
    int   (*open)(void* h, const char* szDevice, const QuartzMotionHostApi* pApi, char* pErr, int nErrBytes);
    void  (*close)(void* h);                                                                              // 先中止本句柄下发过、还在走的轴；返回后不再回调
    int   (*isConnected)(void* h);                                                                        // 1 = 连着
    int   (*axisCount)(void* h);                                                                          // 轴数（打开之后有效）
    int   (*axisName)(void* h, int nAxis, char* pOut, int nOutBytes);                                     // 轴名（"X"、"T1"…，界面与报错用）
    int   (*moveAbs)(void* h, const int* pAxes, const double* pTargets, int nCount, char* pErr, int nErrBytes);   // 不阻塞；返回 0 前清这几根轴的到位
    int   (*readPos)(void* h, const int* pAxes, double* pOut, int nCount, char* pErr, int nErrBytes);            // 实际位置（成功时写满 nCount 个）
    // 20261031 ZJH 给定几根轴合起来的状态位与故障码
    int   (*status)(void* h, const int* pAxes, int nCount, unsigned int* pFlags, int* pFaultCode, char* pErr, int nErrBytes);
    int   (*halt)(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes);                       // 中止（不续走）
    int   (*resetFault)(void* h, const int* pAxes, int nCount, char* pErr, int nErrBytes);                 // 复位故障（可空 = 不支持）
} QuartzMotionVTable;  // 20261031 ZJH 函数表的类型名

// 20261014 ZJH 各版函数表的大小（该版最后一个函数指针的末尾）。宿主判据同 IO：≥ 1.0 大小就认；以后末尾追加的函数，宿主用前先判表大小
// （nStructSize 够不够到这一项——1.0 插件被 1.1 宿主加载时函数表更短，只判空会读到表外），再判空指针（Q11b 评审 B-M3）
#define QUARTZ_MOTION_VTABLE_SIZE_V10 (offsetof(QuartzMotionVTable, resetFault) + sizeof(void*))

// 20261014 ZJH 插件只导出这两个符号
QUARTZ_MOTION_EXPORT unsigned int              quartzMotionAbiVersion(void);
QUARTZ_MOTION_EXPORT const QuartzMotionVTable* quartzMotionVTable(void);  // 20261031 ZJH 交出插件的函数表，宿主按 nStructSize 判可用范围

// 20261014 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'（static inline，不产生跨 DLL 符号）
static inline void quartzMotionCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;                                                             // 20261014 ZJH 已拷的字节数
    if (!pDst || nDstBytes <= 0) return;                                   // 20261014 ZJH 没地方写
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }   // 20261014 ZJH 拷到满或源串结束
    pDst[i] = '\0';                                                        // 20261014 ZJH 收尾
}

#ifdef __cplusplus  // 20261031 ZJH 与开头配对：按 C++ 编译时收起 C 链接块
}
#endif
