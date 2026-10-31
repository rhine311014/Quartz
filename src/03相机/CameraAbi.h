#pragma once
// 20260904 ZJH 相机插件的 C 边界（S2 设计 §3）。与工具插件的根本区别：工具插件是 C++ 对象边界，
// 指纹要逐字段严格相等；相机插件只比一个版本号，因为现场换一个相机驱动不该要求整套软件同版本重编。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头——插件那一侧可能是纯 C 编译单元
#include <stddef.h>

#ifdef __cplusplus  // 20261031 ZJH 按 C++ 编译时才包一层 C 链接，纯 C 编译单元看不到它
extern "C" {        // 20261031 ZJH 块内声明一律按 C 链接，导出名不做 C++ 名字修饰
#endif

// 20260904 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
// 20260929 ZJH M9 C3（裁定 M9-b）：1.1 = 帧结构尾部加像素格式两字段 + 函数表尾部加 getFeatureInfo。
// 1.0 插件照常加载：宿主按函数表 nStructSize 判断插件按哪一版头编译，1.0 插件的帧只按 Mono8 读、不碰帧尾
#define QUARTZ_CAMERA_ABI_VERSION ((1u << 16) | 1u)
#define QUARTZ_CAM_ABI_MAJOR(v)   ((v) >> 16)  // 20261031 ZJH 从版本号取主版本（高 16 位）
#define QUARTZ_CAM_ABI_MINOR(v)   ((v) & 0xFFFFu)  // 20261031 ZJH 从版本号取次版本（低 16 位）

#ifdef _WIN32  // 20261031 ZJH Windows 编译：导出入口要标成从 DLL 导出
#  define QUARTZ_CAM_EXPORT __declspec(dllexport)  // 20261031 ZJH 标成从 DLL 导出
#else          // 20261031 ZJH 其它平台：不需要导出修饰
#  define QUARTZ_CAM_EXPORT                        // 20261031 ZJH 定义成空
#endif

// 20260904 ZJH 插件交回来的一帧。像素已经拷进宿主给的块，插件永不分配像素内存
// 20260929 ZJH M9 C3（裁定 M9-c / M9-d）：1.1 起帧可带像素格式（QuartzRawFrameC::nPixelFormat）
#define QUARTZ_PIX_MONO8        0u   // 8 位单通道（1.0 唯一的格式）
#define QUARTZ_PIX_MONO16       1u   // 16 位单通道，低位对齐，有效位数见 nValidBits（10 / 12 / 16）
#define QUARTZ_PIX_RGB8_PLANAR  2u   // 8 位三通道：R、G、B 三个平面依次紧排（各 宽×高 字节），解交织由插件做；nChannels = 3

// 20261031 ZJH 插件经 onFrame 交回的一帧描述（纯 C 结构，1.1 起尾部多两个字段）
typedef struct QuartzRawFrameC {
    const unsigned char* pData;      // 20261031 ZJH 像素首地址，必须是宿主借给它的那块池内存
    int                  nWidth;     // 20261031 ZJH 图宽（像素）
    int                  nHeight;    // 20261031 ZJH 图高（像素）
    int                  nChannels;     // 20261031 ZJH 通道数：单通道为 1，RGB 平面为 3
    unsigned long long   nFrameId;      // 相机内递增
    long long            nTsUs;         // 相机侧时间戳，微秒，纪元任意（海康 = nHostTimeStamp×1000）；20260929 ZJH M9 C2：宿主原样存进 Frame::nDeviceTsUs，帧龄 / 时延用宿主自己在回调里取的主机单调时钟
    unsigned int         nLostPacket;   // 本帧丢包数，0 表示完整
    // ---- 1.1 起（插件按 1.1 头编译时必须填；宿主只在插件函数表 ≥ 1.1 大小时才读）----
    unsigned int         nPixelFormat;  // QUARTZ_PIX_*
    unsigned int         nValidBits;    // 有效位数：Mono8 / RGB = 8；Mono16 = 10 / 12 / 16
} QuartzRawFrameC;                      // 20261031 ZJH 帧描述的类型名（C 里不必再写 struct）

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
    void*           pUser;  // 20261031 ZJH 宿主自己的上下文，四个回调调用时原样带回
    unsigned char* (*acquireBlock)(void* pUser, unsigned long long* pnBytes);  // 20261031 ZJH 向宿主借一块池内存装像素，容量经 pnBytes 交回，池空返回空
    void           (*releaseBlock)(void* pUser, unsigned char* pBlock);        // 20261031 ZJH 把借来却没用上的块还给宿主（如块不够大要丢帧时）
    void           (*onFrame)(void* pUser, const QuartzRawFrameC* pFrame);     // 20261031 ZJH 交出一帧：像素已拷进借来的块
    void           (*log)(void* pUser, int nLevel, const char* szMsg);   // 0 Debug 1 Info 2 Warn 3 Error，UTF-8
} QuartzCameraHostApi;  // 20261031 ZJH 宿主回调表的类型名

// 20260904 ZJH 函数表。只准尾部增长，宿主靠 nStructSize 判断可用范围
typedef struct QuartzCameraVTable {
    unsigned int nStructSize;  // 20261031 ZJH 本表的字节数：宿主据此判断插件按哪一版头编译
    const char* (*brand)(void);  // 20261031 ZJH 品牌名（UTF-8）
    // 每行「序列号 \t 型号 \t 品牌 \n」，UTF-8；返回台数；缓冲不足返回负的所需字节数
    int         (*enumerate)(char* pBuf, int nBufBytes);
    void*       (*create)(void);  // 20261031 ZJH 新建一个相机实例，返回实例句柄
    void        (*destroy)(void* h);  // 20261031 ZJH 销毁 create 建出的实例
    int         (*open)(void* h, const char* szSerial, const QuartzCameraHostApi* pApi, char* pErr, int nErrBytes);  // 20261031 ZJH 按序列号打开并登记宿主回调表，0 = 成功，失败原因写进 pErr
    void        (*close)(void* h);    // 20261031 ZJH 关闭相机
    int         (*setFeature)(void* h, const char* szName, const char* szValue, char* pErr, int nErrBytes);          // 20261031 ZJH 按名字写一个参数（值用文本传），0 = 成功
    int         (*getFeature)(void* h, const char* szName, char* pOut, int nOutBytes);  // 20261031 ZJH 按名字读一个参数，值以文本写进 pOut，0 = 成功
    long long   (*payloadSize)(void* h);   // 未打开返回 -1
    int         (*startGrab)(void* h, char* pErr, int nErrBytes);                       // 20261031 ZJH 开始取流，帧经 onFrame 交回，0 = 成功
    void        (*stopGrab)(void* h);      // 20261031 ZJH 停止取流
    int         (*softTrigger)(void* h);   // 1 成功 0 失败
    int         (*isConnected)(void* h);   // 20261031 ZJH 连着没有：非 0 = 连着
    // ---- 1.1 起（宿主按 nStructSize 判断有没有，用前判空）----
    // 20260929 ZJH M9 C3：读一个参数的描述，写成「键=值\n」多行 UTF-8 文本：type=int|float|enum|bool|string|command、value=当前值、
    // min= / max= / inc=（数值型）、entries=A,B,C（枚举项）、access=rw|ro|wo|na。
    // 返回 0 成功；1 未打开；3 没有这个参数；负数 = 缓冲不足（取负是需要的字节数）
    int         (*getFeatureInfo)(void* h, const char* szName, char* pOut, int nOutBytes);
} QuartzCameraVTable;  // 20261031 ZJH 函数表的类型名

// 20260929 ZJH M9 C3（裁定 M9-b）：各版函数表的大小（该版最后一个函数指针的末尾）。宿主据此放宽加载判据：≥ 1.0 大小就认，
// 新版函数指针用前判空；插件按哪一版头编译也由它判断（≥ 1.1 大小 ⇔ 帧结构带尾部两字段）
#define QUARTZ_CAMERA_VTABLE_SIZE_V10 (offsetof(QuartzCameraVTable, isConnected) + sizeof(void*))
#define QUARTZ_CAMERA_VTABLE_SIZE_V11 (offsetof(QuartzCameraVTable, getFeatureInfo) + sizeof(void*))  // 20261031 ZJH 1.1 函数表的大小（到 getFeatureInfo 为止）

// 20260904 ZJH 插件只导出这两个符号
QUARTZ_CAM_EXPORT unsigned int             quartzCameraAbiVersion(void);
QUARTZ_CAM_EXPORT const QuartzCameraVTable* quartzCameraVTable(void);  // 20261031 ZJH 交出插件的函数表，宿主按 nStructSize 判可用范围

// 20260904 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'。定义成 static inline，
// 两边各自展开一份，不产生跨 DLL 的符号依赖
static inline void quartzCamCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;  // 20261031 ZJH 已拷的字符数，也是结尾零字符的落点
    if (!pDst || nDstBytes <= 0) return;  // 20261031 ZJH 目标缓冲无效就什么都不做
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }  // 20261031 ZJH 源串非空才拷，最多拷到只剩结尾零的位置
    pDst[i] = '\0';                       // 20261031 ZJH 补结尾零：源为空时得空串
}

#ifdef __cplusplus                        // 20261031 ZJH 与开头配对：按 C++ 编译时收起 C 链接块
}
#endif
