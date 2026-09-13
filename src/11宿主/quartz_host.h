#ifndef QUARTZ_HOST_H
#define QUARTZ_HOST_H
/* 20260913 ZJH Quartz 宿主接口。**纯 C**：绝不 include Qt / HALCON / 任何 C++ 头。
 * 上位机（C# / C++）只看得到基本类型与不透明句柄。
 *
 * 三条贯穿全文件的约定：
 *   ① 返回值：**负数一律是错误码**，非负数是结果本身。只有成败之分的动作返回 QZ_OK。
 *   ② 字符串一律 UTF-8。输出字符串类函数**恒返回所需字节数（含结尾 0）**；缓冲不够时
 *      **一个字节都不写**、仍返回该数；cap = 0 可探长度。不用负数表示缓冲不足——那会与
 *      错误码撞车（需要 5 字节返回 -5，正好是缓冲错误码，两种含义分不开）。
 *   ③ 图像**一律拷进调用方给的缓冲**，绝不交出内部指针。帧池是定长的，漏一次释放就会
 *      饿死采集侧；且日后包成服务进程时跨进程根本没法交指针。
 *
 * 三条硬约束（详见 docs/SDK.md）：
 *   · 上位机必须是 **x64** 进程。
 *   · 目标机器必须装 HALCON 运行时与许可。
 *   · 本 DLL 与 Quartz 的图形界面是**两个独立实例**，各自装配各自的方案，
 *     **不能共用同一台相机**（相机是独占资源）。
 */
#ifdef __cplusplus
extern "C" {
#endif

#ifdef QUARTZ_HOST_BUILDING
#  define QZ_API __declspec(dllexport)
#else
#  define QZ_API __declspec(dllimport)
#endif

/* ---- 错误码 ---- */
#define QZ_OK              0
#define QZ_ERR_ARG        -1   /* 参数非法（空指针、容量为负…） */
#define QZ_ERR_STATE      -2   /* 状态不对（未 start 就 trigger、重复 create…） */
#define QZ_ERR_QT_EXISTS  -3   /* 本进程已存在 Qt 应用实例，无法在同一进程内加载 */
#define QZ_ERR_NOT_FOUND  -4   /* run_id / 工位 / 节点 / 参数键 不存在 */
#define QZ_ERR_FAILED     -5   /* 操作失败，原因见 err 缓冲 */
#define QZ_ERR_INTERNAL   -6   /* 内部异常（不该发生；发生了就是缺陷） */

/* ---- 图像种类 ---- */
/* 20260913 ZJH **两档的色序不同，这是有意的，用错了整幅图会红蓝颠倒**：
 *   · RAW 要的是**保真**——通道数与相机一致，彩色时是相机/HALCON 的原序 R、G、B；
 *   · DISPLAY 要的是**能直接贴**——恒三通道，且是 **BGR**，
 *     正好对上 GDI+ 的 Format24bppRgb 与 OpenCV 的 CV_8UC3（这两个在内存里都是 BGR）。
 * 换句话说：要拿去算的取 RAW，要拿去显示的取 DISPLAY，别拿 RAW 去贴。
 * 工业相机多数是单色的，那种情况下 RAW 是单通道，不涉及色序。 */
#define QZ_IMAGE_RAW      0    /* 原图裸像素；1 通道灰度，或 3 通道 RGB（相机原序） */
#define QZ_IMAGE_DISPLAY  1    /* 烧好叠加的显示图；恒 3 通道 BGR，可直接喂 GDI+ / OpenCV */

typedef struct QzInstance_ QzInstance;

/* 20260913 ZJH 三个 POD 只含定长字段与定长字符数组、不含指针，
 * 便于 C# 用 [StructLayout(LayoutKind.Sequential)] 直接映射 */
typedef struct {
    long long run_id;         /* 结果句柄。用它取检查项与图像，用完 qz_release_result */
    char      station[64];    /* 工位名，UTF-8，以 0 结尾 */
    long long part_no;
    int       ok;             /* 1 = 工位判定通过 */
    long long frame_id;
    long long done_ts_us;     /* 单调时钟微秒 */
    int       item_count;
} QzResult;

typedef struct {
    char   node[64];
    char   name[64];
    char   unit[16];
    double value;
    double min;               /* |min| >= 1e9 视为不限 */
    double max;
    int    ok;
} QzItem;

typedef struct {
    int width;
    int height;
    int channels;             /* 1 = 灰度；3 = 彩色（色序见上面两个 QZ_IMAGE_* 的说明） */
    int stride;               /* 每行字节数 */
    int bytes;                /* 总字节数 = stride * height */
} QzImage;

/* ---- 生命周期 ---- */
QZ_API int          qz_version(char* buf, int cap);
/* 20260913 ZJH root 是 Quartz 的根目录（下有 plugins/ recipes/ logs/）。传 NULL 用 DLL 所在目录。
 * 本进程已有 Qt 应用实例时返回 NULL 并在 err 里说明——**绝不硬闯**，硬闯会崩在 Qt 深处、栈毫无指向性 */
QZ_API QzInstance*  qz_create(const char* root_utf8, char* err, int errcap);
/* 20260913 ZJH 同步等 Qt 线程退出后才返回。不等的话上位机卸载 DLL 时线程还在跑，必崩 */
QZ_API void         qz_destroy(QzInstance* h);

/* ---- 方案与换型 ---- */
QZ_API int qz_open_recipe  (QzInstance* h, const char* path_utf8, char* err, int errcap);
QZ_API int qz_recipe_path  (QzInstance* h, char* buf, int cap);
QZ_API int qz_station_names(QzInstance* h, char* buf, int cap);   /* 换行分隔 */

/* ---- 运行 ---- */
QZ_API int qz_start  (QzInstance* h, char* err, int errcap);
QZ_API int qz_stop   (QzInstance* h);
QZ_API int qz_running(QzInstance* h);                              /* 1 / 0 */
QZ_API int qz_trigger(QzInstance* h, const char* station_utf8, char* err, int errcap);

/* ---- 结果：拉模式 ---- */
/* 20260913 ZJH 返回 1 = 取到、0 = 超时内无结果、负数 = 错误。
 * 有意不做回调：回调会发生在 Qt 线程上，C# 那边直接碰界面控件就崩，且栈毫无指向性 */
QZ_API int  qz_poll_result   (QzInstance* h, QzResult* out, int timeout_ms);
QZ_API int  qz_item          (QzInstance* h, long long run_id, int index, QzItem* out);
QZ_API void qz_release_result(QzInstance* h, long long run_id);

/* ---- 图像 ---- */
QZ_API int qz_image_info(QzInstance* h, long long run_id, int kind, QzImage* out);
/* 20260913 ZJH 与字符串出参**同一套约定**：恒返回所需字节数，缓冲不够时一个字节都不写。
 * 所以判断成败要拿返回值**跟你自己传的 cap 比**：
 *   rc <  0     出错（见错误码）
 *   rc >  cap   缓冲不足，一个字节都没写，rc 就是所需字节数
 *   rc <= cap   拷好了，rc 是写入的字节数（等于 QzImage.bytes）
 * 常规用法是先 qz_image_info 拿 bytes 再按它开缓冲，那时 rc 恒等于 bytes。 */
QZ_API int qz_image_copy(QzInstance* h, long long run_id, int kind, unsigned char* buf, int cap);

/* ---- 在线改参 ---- */
QZ_API int qz_param_get(QzInstance* h, const char* station, const char* node, const char* key,
                        char* buf, int cap);
QZ_API int qz_param_set(QzInstance* h, const char* station, const char* node, const char* key,
                        const char* value_utf8, char* err, int errcap);

#ifdef __cplusplus
}
#endif
#endif /* QUARTZ_HOST_H */
