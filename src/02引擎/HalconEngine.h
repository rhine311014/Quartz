#pragma once
#include <QDate>
#include <QSize>
#include <QString>
#include <QVector>
#include <HalconCpp.h>

// 20260903 ZJH HC_LARGE_IMAGES 的 ODR 哨兵（spec §6.1、§17）：哪个 target 少了这个宏，Hlong 就是 4 字节，这里编不过
static_assert(sizeof(Hlong) == 8, "HC_LARGE_IMAGES 没生效：Hlong 必须是 8 字节，检查顶层 CMake 的 add_compile_definitions");

namespace quartz::vision {

// ============================================================================
// 20260929 ZJH 讲义精读 P3：HALCON 运行时与授权的「身份证」。
// 全部来自 get_system（26.05 文档逐项核过），**运行时读**，不是编译期宏：
//   · 实际加载的是哪个库（library_fullname）——混装 halcon.dll / halconxl.dll、PATH 上抓到旧版本，
//     症状都是「莫名其妙的算子错」，一行日志就能照出来；
//   · 授权何时到期（current_license_info 第 4 元：ISO 8601 或 'permanent'）——到期后所有算子报 #2042，
//     产线整条停，而这件事此前没有任何地方提前说
// ============================================================================
struct HalconRuntimeInfo {
    QString strVersion;          // 'version'，如 26.05
    QString strFileVersion;      // 'file_version'：版本 + 修订 + 构建号
    QString strLibrary;          // 'library_fullname'：实际加载的 HALCON 库全路径
    bool    bXl = false;         // 'halcon_xl'：XL 版（允许 32768 以上的图）
    QString strEdition;          // 'licensed_product_edition'（Progress / Steady …）
    bool    bLicenseValid = false;   // current_license_info 不是单个 'invalid'
    QString strLicenseType;      // current_license_info[1]：runtime / development / sasl
    QString strLicensedVersion;  // [2]：授权允许的最高 HALCON 版本
    QString strExpiry;           // [3]：到期日（ISO 8601）或 'permanent'
    QString strModules;          // [4]：授权模块，以 ' | ' 分隔
    QString strHostId;           // [7]：取得授权所用的主机号
    int     nDaysToExpiry = -1;  // 离到期还有几天；永久授权或取不到 = -1
};

// 20260903 ZJH 进程内一次初始化：跑一个最小算子做授权与运行时自检（启动自检，spec §10），版本串来自编译期宏，
// 每条工位线程起始时按并行预算设置线程数（spec §9）
class HalconEngine {
public:
    static bool    init(QString* pErr);              // 幂等；自检失败返回 false 并给 HALCON 的错误文本
    static bool    isInitialized();
    static QString versionString();                  // "26.5"
    // 当前线程的自动并行线程数（tsp_thread_num）。20261029 ZJH 审核 A2-18：设完读回核对，读回 ≠ 所设（各线程专属预算之和超核数时读回 -1）返回假、*pErr 带读回值
    static bool    setThreadNum(int nThreads, QString* pErr);
    // 20261106 ZJH 把当前线程的区域裁剪范围（tsp_width / tsp_height）撑到装得下这张图，只增不减。
    // clip_region 按线程裁：线程第一次碰 HALCON 时抄一份全局值（缺省 128×128），之后只有本线程建更大的图才长——
    // 图在别的线程建（相机帧在采集线程）、本线程又不转灰度不平滑时，本线程生成的搜索框 / ROI 会被悄悄裁成 128×128。
    // 在别的线程建的图上生成区域之前调一次（FlowEngine::run 入口、HalconView 换上图）。没初始化的图不动；HALCON 报错每线程只记一次 WARN、不抛
    static void    ensureRegionClipFits(const HalconCpp::HImage& hoImage);

    // 20260929 ZJH 讲义精读 P3：运行时读一遍库与授权信息。每一项各自 try：一项取不到不影响其余（关于框与启动日志都用它）
    static HalconRuntimeInfo runtimeInfo();
    // 20260929 ZJH 一行摘要（启动日志用）
    static QString           runtimeSummary(const HalconRuntimeInfo& info);
    // 20260929 ZJH 只说授权那一段：「类型 · 最高版本 · 到期」/「永久授权」/「授权无效」（关于框与摘要共用一份措辞）
    static QString           licenseText(const HalconRuntimeInfo& info);
    // 20260929 ZJH 到期日 → 距 today 的天数（已过期为负）。'permanent'、空串、解析不了一律 -1——
    // 这里的 -1 表示「不适用」，与「昨天过期」的 -1 撞了，所以调用方要先看 strExpiry 是不是 permanent 再解读
    static int               daysToExpiry(const QString& strExpiry, const QDate& today);
    // 20260929 ZJH 离到期少于这么多天就在启动日志里落 WARN
    static constexpr int     kLicenseWarnDays = 30;

    // ---- 20260929 ZJH 讲义精读 P4：实数 FFT 的优化数据持久化（本机专用）----
    // optimize_rft_speed 能让 rft_generic 快 16–20%（本机 20 MP 往返 81 → 68 ms，2048² 11.6 → 9.3 ms；1024² 无收益），
    // 但一次要 5 秒上下——放在首帧就是一次停顿（HALCON 优化线 09-28 因此没采用）。
    // 做法：一次性生成、落成文件，每次启动 init 里读（实测 2 ms）。
    // **文档没写的一条**：write/read_fft_optimization_data 的文档只说 optimize_fft_speed（复数 FFT），
    // 读的影响范围里也没列 rft_generic；09-29 三个独立进程实测 rft 的优化照样随文件带走（新进程读文件后 80.1 → 68.8 ms，
    // 不读的对照进程 80.7 ms）。将来某个 HALCON 版本不再带走，后果只是慢回原样、读数不变——所以值得做、不会做错。
    // 文件只能本机用（文档：换机器不是最优），Standard 与 Parallel HALCON 之间也不通用
    static QString fftOptimizationPath();   // <root>/config/halcon_fft_optimization.dat
    // 20260929 ZJH 读优化数据；init 在文件存在时自动调它。失败返回 false（不致命：只是按未优化跑）
    static bool    loadFftOptimization(const QString& strPath, QString* pErr);
    // 20260929 ZJH 按给定图幅逐个 optimize_rft_speed（standard 档）再整体写文件（先写 .tmp 再换名，写一半不留坏文件）
    static bool    optimizeRftAndSave(const QVector<QSize>& vecSizes, const QString& strPath, QString* pErr);
    // 20260929 ZJH 解析「5472x3648,2048x2048」这种图幅清单（命令行 --optimize-fft 用）；宽高都要 ≥ 8
    static bool    parseFftSizes(const QString& strSpec, QVector<QSize>* pOut, QString* pErr);

    // 20260913 ZJH HC4-T2：HALCON 临时内存缓存策略（HALCON 的 `temporary_mem_cache`）。
    // 本机实测（4 线程 × 12 MP × 180 轮，五轮交错取中位，见 docs/架构基线-HC4.md）：
    //   exclusive（HALCON 缺省，每线程各缓存一份）3233 MB，吞吐中位 211.6 轮/秒
    //   shared（全局共用一个池）                 3001 MB，吞吐中位 219.1 轮/秒
    //   idle（关掉缓存）                          **651 MB**，吞吐中位 215.1 轮/秒
    // 三档的吞吐区间**完全重叠**（209–216 / 214–226 / 210–220），分不出差别；
    // 而内存差 **5 倍**。所以本项目缺省选 Idle —— 这与 HALCON 文档「idle 会降低性能」
    // 的一般性说法不同，原因是本项目的算子在大图上单次耗时远大于分配开销，
    // 缓存省下的那点分配时间淹没在噪声里。**小图高频**的负载不适用这条结论，要另行实测。
    //
    // 还有两件实测到的事实：① 缓存**有上界**（30/90/180 轮 → 1977/2490/2490 MB，会稳住，不是泄漏）；
    // ② 一旦缓存起来就**收不回**——`global_mem_cache=cleanup` 实测还回 0 MB，
    // 因为扣着内存的是每线程的临时缓存，而它根本没有 cleanup 这个动作。
    // 唯一的旋钮就是启动时这一次设置。
    enum class MemCachePolicy { Exclusive, Shared, Idle };
    // 20260913 ZJH init() 会应用一次缺省策略；环境变量 QUARTZ_HALCON_MEM_CACHE
    // （exclusive|shared|idle）可覆盖，便于现场不改代码做 A/B
    static bool           setMemCachePolicy(MemCachePolicy policy, QString* pErr);
    static MemCachePolicy memCachePolicy();          // 从 HALCON 读回来，不是读我们自己存的副本
    static MemCachePolicy defaultMemCachePolicy();   // 缺省 Idle，可被环境变量覆盖
    static QString        memCachePolicyName(MemCachePolicy p);   // 进日志与报文用
};

}
