#pragma once
// 20261020 ZJH Q15a（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R2–R6、R10，ADR 0039）：
// 通讯插件的 C 边界。写法同 IoAbi.h / MotionAbi.h：纯 C、只比版本号（现场换插件不该要求整套同版本重编）、函数表只许末尾追加。
// 通讯插件 = 对外通讯的一种方式（MQTT、REST、OPC UA、TCP 文本、存结果……），每个插件可以开多个**实例**（各自的参数）。
// 插件收**事件**（监视：状态变了、结果出来了……）、发**动作**（控制：启动、停止、准备配方……），照 MERLIC 通讯插件的模型。
// 事件与动作的载荷一律 UTF-8 JSON（结构见设计 R4 / R5 / R7 / R8，宿主 CommPluginModel 生成 / 解析、用例钉住）。
// 本文件绝不包含 Qt、HALCON 或任何 C++ 标准库头
//
// 线程约定（插件必须遵守）：
//   · name / version / description / capabilities / paramSpecs / validate / create / destroy / start / stop 都由宿主在界面线程上调（串行）；
//     start 里起插件自己的线程、立即返回；stop 里 join、**很快返回**（卡住 = 整个程序无响应），返回时插件线程必须已停、之后不许再碰宿主表
//     （宿主表只在 start 到 stop 返回之间有效）。validate 可能在本插件的实例正在运行时被调到：它与插件自己的线程之间要线程安全。
//   · start / validate 收到的 szConfig 只在这一次调用期间有效：要留就自己拷。
//   · waitEvent 同一实例只许一条线程调（返回的指针有效到这一实例下一次 waitEvent）；queueAction / getStatus / getRecipes / getResult /
//     getResults / log / getLayout（1.2）任何线程都能调（宿主加锁）。
//   · 宿主停实例时先往它的队列放一个 Shutdown 事件、再调 stop：插件的事件循环收到 Shutdown 就该收尾退出；Shutdown 之后队列空了 waitEvent 立即返回 NULL。
// 演进约定：宿主只会在末尾追加事件类型、在 JSON 里加字段——**不认识的事件类型与字段一律忽略**（不升主版本全靠这一条）。
// 事件发给全部运行着的实例（control 级也收）；新起的实例不补发当前状态，起来先 getStatus 对齐。动作号每次起实例从 1 起；作业号、结果号重启程序归零
#include <stddef.h>

#ifdef __cplusplus  // 20261031 ZJH 按 C++ 编译时（宿主与插件都是 C++）
extern "C" {        // 20261031 ZJH 下面的声明一律按 C 链接，函数名不做 C++ 名字修饰
#endif

// 20261020 ZJH 版本号 = (主 << 16) | 次。主版本必须相等才加载；次版本插件可小于等于宿主
// 20261020 ZJH 1.1（Q15d）：追加事件 RecipesChanged、起作业的动作可带 recipeId（宿主核对）。按 1.1 编的插件在 1.0 宿主上被拒载——
// 靠新事件的插件不会在旧宿主上永远等不到（评审 A-M12，取舍 D-w）；1.0 的插件照常加载
// 20261020 ZJH 1.2（Q15g）：宿主表末尾追加 getLayout（此刻的结果区清单）、追加事件 LayoutChanged。按 1.2 编的插件在 1.1 宿主上被拒载（宿主表没有 getLayout）；1.0 / 1.1 的插件照常加载
#define QUARTZ_COMM_ABI_VERSION  ((1u << 16) | 2u)
#define QUARTZ_COMM_ABI_MAJOR(v) ((v) >> 16)  // 20261031 ZJH 取版本号的高 16 位：主版本
#define QUARTZ_COMM_ABI_MINOR(v) ((v) & 0xFFFFu)  // 20261031 ZJH 取版本号的低 16 位：次版本

#ifdef _WIN32  // 20261031 ZJH Windows 下编译
#  define QUARTZ_COMM_EXPORT __declspec(dllexport)  // 20261031 ZJH 插件 DLL 导出符号
#else          // 20261031 ZJH 其它平台
#  define QUARTZ_COMM_EXPORT                        // 20261031 ZJH 不需要导出修饰
#endif

// 20261020 ZJH 访问等级的位（设计 R6）：插件声明自己能做什么（capabilities），实例配置可以收窄，宿主表 nAccess 告诉插件实际授予
#define QUARTZ_COMM_ACCESS_MONITOR 0x1u   // 收事件、查状态 / 配方 / 结果（只有这一样）
#define QUARTZ_COMM_ACCESS_CONTROL 0x2u   // 在监视之上还能发动作（运行着的 control 实例算受控来源：界面要先接管才能启停、重装，开机也不自动运行）

// 20261020 ZJH 事件类型（设计 R4；waitEvent 的 *pType）。0 = 等到超时没有事件
#define QUARTZ_COMM_EVENT_NONE              0
#define QUARTZ_COMM_EVENT_STATE_CHANGED     1   // {from, to, stateCode, busy, takenOver}：状态或状态码变了（接管 / 交还时 from = to、状态码 264 进出）
#define QUARTZ_COMM_EVENT_READY             2   // {jobId}：每次进就绪都发；jobId = 刚结束的作业（开机、复位、准备配方之后 = 0）
#define QUARTZ_COMM_EVENT_RECIPE_PREPARED   3   // {recipeNo}
#define QUARTZ_COMM_EVENT_RECIPE_UNPREPARED 4   // {recipeNo}
#define QUARTZ_COMM_EVENT_JOB_STARTED       5   // {jobId, recipeNo, continuous, measId, partId}
#define QUARTZ_COMM_EVENT_RESULT_READY      6   // 结果记录全文（设计 R7）；Q15f 起多一个 timing {execStart, execEnd, acqMs, procMs} 或 null（只加字段，旧插件不看即可）
#define QUARTZ_COMM_EVENT_ERROR             7   // {code, why, source}：source = Ui / Plc / Io / Boot / Recipe / Reassemble / Link / Plugin（自己动作出的错看 ActionDone）
#define QUARTZ_COMM_EVENT_ACTION_DONE       8   // {actionId, userId, action, ok, code, why, jobId}：只回给发动作的那个实例；jobId = 这个动作起的作业
#define QUARTZ_COMM_EVENT_SHUTDOWN          9   // {}：宿主要停这个实例了（之后马上调 stop）
#define QUARTZ_COMM_EVENT_RECIPES_CHANGED  10   // {}：配方表变了（加 / 删方案、改名；准备着的变了另发 RecipePrepared / Unprepared）——Q15d 追加，旧插件忽略即可
#define QUARTZ_COMM_EVENT_LAYOUT_CHANGED   11   // {}：结果区清单换了（装配完、开放标记改了、换型）；之后的结果按新清单排，getLayout 取新的——Q15g 追加（1.2）

// 20261020 ZJH 日志级别（宿主表 log 的 nLevel，同 IO / 运动插件）
#define QUARTZ_COMM_LOG_DEBUG 0
#define QUARTZ_COMM_LOG_INFO  1  // 20261031 ZJH 一般信息
#define QUARTZ_COMM_LOG_WARN  2  // 20261031 ZJH 警告：可继续但值得注意
#define QUARTZ_COMM_LOG_ERROR 3  // 20261031 ZJH 错误：某件事没做成

// 20261020 ZJH 宿主给插件的表（每个实例一份，start 时给）。
// 查询类（getStatus / getRecipes / getResult / getResults / getLayout）返回「需要的字节数（含结尾 0）」：nOutBytes 不够就只写一个结尾 0（不写半份 JSON）；
// 内容在两次调用之间会变，所以要**循环**：返回值 > 缓冲就按返回值开够了再调，直到返回值 ≤ 缓冲。查不到返回 0。
// 返回 int 的动作类一律 0 = 成功、非 0 = 被拒（原因写进 pErr，UTF-8；只看是不是 0，具体值见 queueAction）
typedef struct QuartzCommHostApi {
    void*        pCtx;      // 宿主上下文（这一实例），原样传回
    unsigned int nAccess;   // 实际授予的访问等级位（QUARTZ_COMM_ACCESS_*）
    // 等下一个事件，最多 nTimeoutMs 毫秒（< 0 = 一直等）。返回事件的 JSON（UTF-8）、*pType = 类型；超时返回 NULL、*pType = 0。
    // JSON 里的 dropped 字段 = 这个事件之前因队列满丢掉的事件数（插件必须容忍丢事件，同 MERLIC）
    const char* (*waitEvent)(void* pCtx, int nTimeoutMs, int* pType);
    // 下一个动作（JSON：{"action": "StartContinuous", "recipeId": 3, "measId": "…", "partId": "…", "userId": 任意}；recipeId：PrepareRecipe 必带；
    // 1.1 起 StartSingleJob / StartContinuous / UnprepareRecipe 也可带，宿主在执行那一刻核对是不是准备着的那个，不是就不执行、ActionDone 带 0x2402 与原因）。
    // 入队即返回 0 并写 *pActionId；做完宿主发 ActionDone 事件带这个号。被拒返回非 0 + 原因：1 只有监视权限、2 实例正在停、
    // 3 JSON 读不出 / 动作认不出 / 字段不对、4 宿主已退出、5 在途动作太多（排着还没执行的超过 64 个）
    int (*queueAction)(void* pCtx, const char* szJson, unsigned int* pActionId, char* pErr, int nErrBytes);
    int (*getStatus)(void* pCtx, char* pOut, int nOutBytes);                               // 状态快照 JSON（设计 R8；stateName 是中文原文、不翻译）
    int (*getRecipes)(void* pCtx, char* pOut, int nOutBytes);                              // 配方列表 JSON 数组
    int (*getResult)(void* pCtx, unsigned int nResultId, char* pOut, int nOutBytes);       // 按结果号取一条（0 = 最近一条）；宿主只留最近 N 条
    int (*getResults)(void* pCtx, int nMax, char* pOut, int nOutBytes);                    // 最近 nMax 条（JSON 数组，旧的在前）
    void (*log)(void* pCtx, int nLevel, const char* szText);                               // 进实例日志与程序日志（模块「通讯插件」）
    // 20261020 ZJH 1.2（Q15g）：此刻的结果区清单 JSON 数组 [{name, type, slot}]（次序 = RESULT_READY 里 values 的次序；type 同 values 的 type）。
    // 同查询类的循环约定；清单换了宿主发 LayoutChanged。只有按 1.2 及以上编的插件能用（旧宿主拒载这样的插件）
    int (*getLayout)(void* pCtx, char* pOut, int nOutBytes);
} QuartzCommHostApi;  // 20261031 ZJH 宿主表类型名

// 20261020 ZJH 函数表
typedef struct QuartzCommVTable {
    unsigned int nStructSize;                     // = 插件编译时的 sizeof(QuartzCommVTable)
    const char*  (*name)(void);                   // 插件名（登记、配置里 plugin 键用），如 "mqtt"；重名后来的拒
    const char*  (*version)(void);                // 插件自己的版本（显示用），如 "1.0.0"
    const char*  (*description)(void);            // 一句话说明（显示用，UTF-8）
    unsigned int (*capabilities)(void);           // 能做什么（QUARTZ_COMM_ACCESS_* 的位）
    // 声明参数（JSON 数组，设计 R10）：[{key, title, category, type: int|real|bool|text|password|enum, default, min, max, step, items:[{value, title}], suffix, hint}]；
    // 可为 NULL = 没有参数。宿主按声明收拾配置（缺的补缺省、类型不符取缺省、越界钳）、界面按声明生成配置页
    const char*  (*paramSpecs)(void);
    // 校验一份配置（同 start 收到的 JSON）：写 {messages:[{level, text}], fields:{key: level}, disabled:[key]}，返回需要的字节数（同查询类）；
    // 可为 NULL = 只按声明收拾。level：info / warning / error（有 error 的配置宿主不让启动）
    int          (*validate)(const char* szConfig, char* pOut, int nOutBytes);
    void*        (*create)(void);                 // 新实例（还没起）；返回 NULL = 失败
    void         (*destroy)(void* h);             // 删实例（宿主保证已 stop）
    // 起实例：szConfig = {"id", "name", "access", "logLevel", "params": {…}}（params 已按声明收拾）；pApi 有效到 stop 返回。
    // 在里面起自己的线程、立即返回 0；起不来返回非 0 + 原因
    int          (*start)(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes);
    void         (*stop)(void* h);                // 停实例：join 自己的线程，返回时线程必须已停
} QuartzCommVTable;  // 20261031 ZJH 函数表类型名

// 20261020 ZJH 各版函数表的大小（该版最后一个函数指针的末尾）。宿主判据同 IO：≥ 1.0 大小就认，新版函数指针用前判空
#define QUARTZ_COMM_VTABLE_SIZE_V10 (offsetof(QuartzCommVTable, stop) + sizeof(void*))

// 20261020 ZJH 插件只导出这两个符号
QUARTZ_COMM_EXPORT unsigned int            quartzCommAbiVersion(void);
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void);  // 20261031 ZJH 返回插件的函数表，宿主据此调插件

// 20261020 ZJH 插件与宿主共用的安全字符串拷贝：截断并保证结尾 '\0'（static inline，不产生跨 DLL 符号）
static inline void quartzCommCopyStr(char* pDst, int nDstBytes, const char* szSrc) {
    int i = 0;  // 20261031 ZJH 已拷的字符数，也是结尾 0 的位置
    if (!pDst || nDstBytes <= 0) return;  // 20261031 ZJH 目标为空或没有空间：什么也不做
    if (szSrc) { for (; i < nDstBytes - 1 && szSrc[i]; ++i) pDst[i] = szSrc[i]; }  // 20261031 ZJH 源串非空时逐字拷，留一个字节给结尾 0
    pDst[i] = '\0';                       // 20261031 ZJH 无论截断与否都补结尾 0
}

// 20261020 ZJH 查询类的写法（宿主与插件的 validate 共用）：放得下就整份写进去，返回需要的字节数（含结尾 0）；
// 放不下只写一个结尾 0（不截断半份 JSON；不判返回值直接用缓冲的插件读到空串而不是垃圾）
static inline int quartzCommPutStr(char* pOut, int nOutBytes, const char* szSrc) {
    int nLen = 0;  // 20261031 ZJH 源串长度（不含结尾 0）
    if (!szSrc) return 0;  // 20261031 ZJH 源串为空：查不到，返回 0
    while (szSrc[nLen]) ++nLen;  // 20261031 ZJH 数出源串长度
    // 20261031 ZJH 缓冲放得下整串加结尾 0：整份写入
    if (pOut && nOutBytes >= nLen + 1) {
        int i = 0;               // 20261031 ZJH 写入下标
        for (; i < nLen; ++i) pOut[i] = szSrc[i];  // 20261031 ZJH 逐字拷整串
        pOut[nLen] = '\0';       // 20261031 ZJH 补结尾 0
    } else if (pOut && nOutBytes > 0) {            // 20261031 ZJH 放不下但缓冲有空间：只写结尾 0，不留半份
        pOut[0] = '\0';          // 20261031 ZJH 写成空串
    }
    return nLen + 1;             // 20261031 ZJH 返回需要的字节数（含结尾 0），供调用方开够再调
}

#ifdef __cplusplus               // 20261031 ZJH 与开头的「extern "C"」配对收尾
}
#endif
