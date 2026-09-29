#pragma once
// 20260904 ZJH 相机插件的 C 边界（S2 设计 §3）。与工具插件的根本区别：工具插件是 C++ 对象边界，
// 指纹要逐字段严格相等；相机插件只比一个版本号，因为现场换一个相机驱动不该要求整套软件同版本重编。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头——插件那一侧可能是纯 C 编译单元
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// 20260904 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
// 20260929 ZJH M9 C3（裁定 M9-b）：1.1 = 帧结构尾部加像素格式两字段 + 函数表尾部加 getFeatureInfo。
// 1.0 插件照常加载：宿主按函数表 nStructSize 判断插件按哪一版头编译，1.0 插件的帧只按 Mono8 读、不碰帧尾
#define QUARTZ_CAMERA_ABI_VERSION ((1u << 16) | 1u)
#define QUARTZ_CAM_ABI_MAJOR(v)   ((v) >> 16)
#define QUARTZ_CAM_ABI_MINOR(v)   ((v) & 0xFFFFu)

#ifdef _WIN32
#  define QUARTZ_CAM_EXPORT __declspec(dllexport)
#else
#  define QUARTZ_CAM_EXPORT
#endif

// 20260904 ZJH 插件交回来的一帧。像素已经拷进宿主给的块，插件永不分配像素内存
// 20260929 ZJH M9 C3（裁定 M9-c / M9-d）：1.1 起帧可带像素格式（QuartzRawFrameC::nPixelFormat）
#define QUARTZ_PIX_MONO8        0u   // 8 位单通道（1.0 唯一的格式）
#define QUARTZ_PIX_MONO16       1u   // 16 位单通道，低位对齐，有效位数见 nValidBits（10 / 12 / 16）
#define QUARTZ_PIX_RGB8_PLANAR  2u   // 8 位三通道：R、G、B 三个平面依次紧排（各 宽×高 字节），解交织由插件做；nChannels = 3

typedef struct QuartzRawFrameC {
    const unsigned char* pData;
    int                  nWidth;
    int                  nHeight;
    int                  nChannels;
    unsigned long long   nFrameId;      // 相机内递增
    long long            nTsUs;         // 相机侧时间戳，微秒，纪元任意（海康 = nHostTimeStamp×1000）；20260929 ZJH M9 C2：宿主原样存进 Frame::nDeviceTsUs，帧龄 / 时延用宿主自己在回调里取的主机单调时钟
    unsigned int         nLostPacket;   // 本帧丢包数，0 表示完整
    // ---- 1.1 起（插件按 1.1 头编译时必须填；宿主只在插件函数表 ≥ 1.1 大小时才读）----
    unsigned int         nPixelFormat;  // QUARTZ_PIX_*
    unsigned int         nValidBits;    // 有效位数：Mono8 / RGB = 8；Mono16 = 10 / 12 / 16
} QuartzRawFrameC;

// 20260904 ZJH 宿主给插件的四个回调。acquireBlock 返回 NULL 表示池空，插件应当直接丢弃这一帧并返回，
// 绝不能自己 malloc 顶上——那会让「运行期零分配」这条原则失效，也会绕过丢帧统计。
// 20260905 ZJH 终审修复波（⑩）：acquireBlock 通过 *pnBytes 交回这块内存的真实容量，插件绝不得写超过
// *pnBytes 字节——那是块的硬上限，不是"建议大小"；越界写是堆越界（UB，不一定当场崩，可能悄悄破坏相邻块或
// 池自身的元数据），比返回错误码严重得多。块不够大时正确做法是不 memcpy、releaseBlock 归还、log(Warn) 后
// 直接丢这一帧（HikCamera.cpp::hikImageCallback、FakeCamera.cpp::produceOne 都按这条实现）。
// 20260904 ZJH 单生产者约束（Task 4 评审 I2）：acquireBlock/onFrame 必须串行调用——同一时刻只允许一条线程
// 在调（通常就是 SDK 自己的回调线程）。插件若在 softTrigger 的调用线程上同步产帧（宿主没有另起线程去调
// softTrigger，而是直接在调用者的线程上执行 acquireBlock→填像素→onFrame 这一串），必须自己保证：那一刻
// 没有别的线程也在产帧（比如连续模式的定时器/回调线程恰好也在同时产一帧）。原因：宿主侧的 SPSC 队列是单
// 生产者实现，两个线程同时 push 会互相覆盖同一个写指针指向的槽位，被覆盖那份帧里引用的块永远不会被归还——
// 是块泄漏，不只是丢帧
typedef struct QuartzCameraHostApi {
    void*           pUser;
    unsigned char* (*acquireBlock)(void* pUser, unsigned long long* pnBytes);
    void           (*releaseBlock)(void* pUser, unsigned char* pBlock);
    void           (*onFrame)(void* pUser, const QuartzRawFrameC* pFrame);
    void           (*log)(void* pUser, int nLevel, const char* szMsg);   // 0 Debug 1 Info 2 Warn 3 Error，UTF-8
} QuartzCameraHostApi;

// 20260904 ZJH 函数表。只准尾部增长，宿主靠 nStructSize 判断可用范围
typedef struct QuartzCameraVTable {
    unsigned int nStructSize;
    const char* (*brand)(void);
    // 每行「序列号 \t 型号 \t 品牌 \n」，UTF-8；返回台数；缓冲不足返回负的所需字节数
    int         (*enumerate)(char* pBuf, int nBufBytes);
    void*       (*create)(void);
    void        (*destroy)(void* h);
    int         (*open)(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes);
    void        (*close)(void* h);
    int         (*setFeature)(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes);
    int         (*getFeature)(void* h, const char* szName, char* pOut, int nOutBytes);
    long long   (*payloadSize)(void* h);   // 未打开返回 -1
    int         (*startGrab)(void* h, char* pErr, int nErrBytes);
    void        (*stopGrab)(void* h);
    int         (*softTrigger)(void* h);   // 1 成功 0 失败
    int         (*isConnected)(void* h);
    // ---- 1.1 起（宿主按 nStructSize 判断有没有，用前判空）----
    // 20260929 ZJH M9 C3：读一个参数的描述，写成「键=值\n」多行 UTF-8 文本：type=int|float|enum|bool|string|command、value=当前值、
    // min= / max= / inc=（数值型）、entries=A,B,C（枚举项）、access=rw|ro|wo|na。
    // 返回 0 成功；1 未打开；3 没有这个参数；负数 = 缓冲不足（取负是需要的字节数）
    int         (*getFeatureInfo)(void* h, const char* szName, char* pOut, int nOutBytes);
} QuartzCameraVTable;

// 20260929 ZJH M9 C3（裁定 M9-b）：各版函数表的大小（该版最后一个函数指针的末尾）。宿主据此放宽加载判据：≥ 1.0 大小就认，
// 新版函数指针用前判空；插件按哪一版头编译也由它判断（≥ 1.1 大小 ⇔ 帧结构带尾部两字段）
#define QUARTZ_CAMERA_VTABLE_SIZE_V10 (offsetof(QuartzCameraVTable, isConnected) + sizeof(void*))
#define QUARTZ_CAMERA_VTABLE_SIZE_V11 (offsetof(QuartzCameraVTable, getFeatureInfo) + sizeof(void*))

// 20260904 ZJH 插件只导出这两个符号
QUARTZ_CAM_EXPORT unsigned int             quartzCameraAbiVersion(void);
QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void);

// 20260904 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'。定义成 static inline，
// 两边各自展开一份，不产生跨 DLL 的符号依赖
static inline void quartzCamCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;
    if (!pDst || nDstBytes <= 0) return;
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }
    pDst[i] = '\0';
}

#ifdef __cplusplus
}
#endif
