// 20260913 ZJH 导出层：校验参数 → 编组到 Qt 线程 → catch(...) 兜底。
// **异常绝不越过 C ABI 边界**——那是未定义行为。
//
// 20260913 ZJH QUARTZ_HOST_BUILDING 由 CMake 的 target_compile_definitions 下发，**这里不要再 #define**：
// 两处都定义会报 C4005 宏重定义，而本项目零警告是硬闸门。让 CMake 独家掌握它也更对——
// 编进本 DLL 的每个源文件（含 SolutionAssembler.cpp）都要看到同一份定义
#include "quartz_host.h"

#include "HostCore.h"
#include "ExceptionText.h"   // 20260929 ZJH 规范审查 P0-6：兜底时取异常文本（认得 HALCON）
#include "HostImage.h"
#include "Logger.h"          // 20260929 ZJH 规范审查 P0-6：兜底时记错误日志
#include "OverlayPainter.h"
#include <QImage>
#include <vector>

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <cstring>
#include <memory>

namespace {

// 20260913 ZJH 所有字符串出参共用这一份：恒返回所需字节数（含结尾 0），
// 缓冲不够时**一个字节都不写**。写成一个函数，免得十几个出口各写一遍、其中一处写漏
int writeUtf8(const QByteArray& utf8, char* buf, int cap) {
    const int nNeed = static_cast<int>(utf8.size()) + 1;  // 20261031 ZJH 所需字节数 = 内容长度加结尾 0
    if (!buf || cap < nNeed) return nNeed;   // 不够：不写，仍报所需
    std::memcpy(buf, utf8.constData(), static_cast<size_t>(utf8.size()));  // 20261031 ZJH 缓冲够：拷内容（不含结尾 0）
    buf[utf8.size()] = '\0';                 // 20261031 ZJH 补上结尾 0
    return nNeed;  // 20261031 ZJH 返回所需字节数（含结尾 0）
}

// 20260913 ZJH 把 UTF-8 串截到最多 nMaxBytes 字节，且**不从多字节字符中间劈开**。
// 直接 left(n) 会把一个汉字切成半截，上位机拿到的是乱码尾巴。
// 续字节的高两位恒为 10，从截点往回退到第一个非续字节为止
QByteArray truncateUtf8(const QByteArray& utf8, int nMaxBytes) {
    if (nMaxBytes <= 0) return QByteArray();  // 20261031 ZJH 最多写 0 个字节：返回空串
    if (utf8.size() <= nMaxBytes) return utf8;  // 20261031 ZJH 本来就放得下：原样返回
    int nCut = nMaxBytes;                       // 20261031 ZJH 截点先放在上限处
    // 20261031 ZJH 截点落在续字节（高两位是 10）上说明劈在字符中间，往回退到字符起始处
    while (nCut > 0 && (static_cast<unsigned char>(utf8[nCut]) & 0xC0) == 0x80) --nCut;
    return utf8.left(nCut);                     // 20261031 ZJH 返回截好的前 nCut 个字节
}

// 20260913 ZJH 错误串的出口。与 writeUtf8 不同：错误信息**宁可截断也要写进去**——
// 上位机拿到半句话仍比拿到空串有用，而它多半只给了个固定大小的栈缓冲
void writeErr(char* err, int errcap, const QString& strMsg) {
    if (!err || errcap <= 0) return;  // 20261031 ZJH 没有缓冲可写：什么都不做
    // 20261031 ZJH 先按 UTF-8 边界截到 errcap 减 1 字节再写出，留一个字节给结尾 0
    writeUtf8(truncateUtf8(strMsg.toUtf8(), errcap - 1), err, errcap);
}

// 20260929 ZJH 规范审查 P0-6：导出函数兜底时记一条错误日志，并交回异常文本（带错误串的出口一并写给上位机）。
// 原来 17 处 catch (...) 只回错误码，上位机拿到 QZ_ERR_INTERNAL 时现场没有任何线索可查。
// 只能在 catch 块里调；自己绝不抛——它就是在兜底路径上跑的
QString noteCaught(const char* szFn) noexcept {
    try {  // 20261031 ZJH 记日志本身也可能抛，所以再包一层 try
        const QString strWhat = quartz::vision::describeCurrentException();   // 异常的一句话（认得 HALCON）
        // 20261031 ZJH 记一条错误日志：哪个导出函数接住了什么异常
        QZ_LOGE("HostApi", QStringLiteral("%1 兜底接住异常：%2").arg(QLatin1String(szFn), strWhat));
        return strWhat;     // 20261031 ZJH 交回异常的一句话
    } catch (...) {         // 20261031 ZJH 连记日志都失败的兜底
        return QString();   // 连记日志都失败：交空串，调用方照常回错误码
    }
}

// 20260913 ZJH 把 UTF-8 串塞进 POD 里的定长字符数组。截断同样走 UTF-8 边界，
// 并**恒以 0 结尾**——C# 那边按 [MarshalAs(UnmanagedType.ByValTStr)] 读，没有结尾 0 会一直读到相邻字段
void copyFixed(char* dst, int nCap, const QString& str) {
    if (!dst || nCap <= 0) return;  // 20261031 ZJH 目标空或容量非正：什么都不写
    const QByteArray utf8 = truncateUtf8(str.toUtf8(), nCap - 1);  // 20261031 ZJH 截到 nCap-1 字节且不劈字符
    std::memcpy(dst, utf8.constData(), static_cast<size_t>(utf8.size()));  // 20261031 ZJH 拷入内容
    // 20261031 ZJH 余下的字节全部清零（含结尾 0），不留旧数据
    std::memset(dst + utf8.size(), 0, static_cast<size_t>(nCap) - static_cast<size_t>(utf8.size()));
}

}   // namespace

// 20260913 ZJH 句柄的真身。C 那边只看得到不透明的 QzInstance*
struct QzInstance_ {
    quartz::host::HostCore core;  // 20261031 ZJH 实例里的宿主核心：线程、内核和结果队列都在其中
};

// 20261031 ZJH 以下导出函数一律按 C 链接，供 C# 或 C++ 上位机调用
extern "C" {

// 20261031 ZJH 取版本串（UTF-8）：恒返回所需字节数，cap 为 0 可探长度
QZ_API int qz_version(char* buf, int cap) {
    try {  // 20261031 ZJH 整个函数包在 try 里，异常不能越过 C 接口
        return writeUtf8(QByteArrayLiteral("Quartz Host API 0.1"), buf, cap);  // 20261031 ZJH 把版本串写进调用方缓冲，返回所需字节数
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }            // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 创建实例：起 Qt 线程并装配内核。成功返回句柄，失败返回空指针并把原因写进 err
QZ_API QzInstance* qz_create(const char* root_utf8, char* err, int errcap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        // 20260929 ZJH 规范审查 P0-2：上一次启动超时被弃的线程还没收尾时，它可能还握着本进程唯一的 Qt 应用实例——
        // 先查这个并说清原因（原来落到下面那条，报「本进程已存在 Qt 应用实例…请改用独立进程形态」，把现场带去改架构）
        if (quartz::host::HostCore::abandonedStartsAlive() > 0) {
            // 20261031 ZJH 写出原因：上次超时留下的线程还没退出
            writeErr(err, errcap,
                     QStringLiteral("上一次启动超时后留下的线程还没退出（多半在等 HALCON 授权或加密狗），请稍后重试"));
            return nullptr;  // 20261031 ZJH 创建失败，返回空句柄
        }
        // 20260913 ZJH 一个进程只能有一个 Qt 应用实例。上位机自己是 Qt 程序时必须明确拒绝——
        // 硬闯会崩在 Qt 深处，栈完全没有指向性，现场根本查不出病因
        if (QCoreApplication::instance() != nullptr) {
            // 20261031 ZJH 写出原因：本进程已有 Qt 应用实例
            writeErr(err, errcap,
                     QStringLiteral("本进程已存在 Qt 应用实例，无法在同一进程内加载 Quartz；"
                                    "请改用独立进程形态"));
            return nullptr;  // 20261031 ZJH 创建失败，返回空句柄
        }
        auto p = std::make_unique<QzInstance_>();  // 20261031 ZJH 新建实例，由智能指针暂管（失败时自动释放）
        QString       strErr;                      // 20261031 ZJH 启动失败的原因
        const QString strRoot = root_utf8 ? QString::fromUtf8(root_utf8) : QString();  // 20261031 ZJH 根目录：传 NULL 时留空，核心改用 DLL 所在目录
        // 20261031 ZJH 起 Qt 线程并装配内核，失败（含超时）就把原因写给调用方
        if (!p->core.start(strRoot, &strErr)) {
            writeErr(err, errcap, strErr);         // 20261031 ZJH 把失败原因写进 err
            return nullptr;                        // 20261031 ZJH 创建失败，返回空句柄（实例自动释放）
        }
        return p.release();                        // 20261031 ZJH 成功：放手智能指针，把句柄交给上位机
    } catch (...) {  // 20261031 ZJH 兜底：任何异常都转成创建失败
        // 20261031 ZJH 记日志并把异常文本写进 err
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return nullptr;  // 20261031 ZJH 返回空句柄
    }
}

// 20260913 ZJH 下面每个导出函数的骨架都一样：判空 → 调 HostCore 的动词（它自己编组）→ catch(...) 兜底。
// 骨架重复是**有意**的：C ABI 的每个出口都必须自己保证不抛，抽成宏或模板会让「这里到底捕没捕」
// 变成要跳转两次才看得清的事

// 20261031 ZJH 打开方案文件（换型就是再调一次）。成功返回 0，失败返回错误码，原因写进 err
QZ_API int qz_open_recipe(QzInstance* h, const char* path_utf8, char* err, int errcap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        // 20261031 ZJH 句柄或路径为空：参数非法
        if (!h || !path_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));  // 20261031 ZJH 写出原因：参数为空
            return QZ_ERR_ARG;  // 20261031 ZJH 返回参数错误码
        }
        QString strErr;         // 20261031 ZJH 核心给出的失败原因
        // 20261031 ZJH 装载并装配方案，失败就把原因写给调用方
        if (!h->core.openRecipe(QString::fromUtf8(path_utf8), &strErr)) {
            writeErr(err, errcap, strErr);  // 20261031 ZJH 把失败原因写进 err
            return QZ_ERR_FAILED;           // 20261031 ZJH 返回操作失败码
        }
        return QZ_OK;                       // 20261031 ZJH 开方案成功
    } catch (...) {  // 20261031 ZJH 兜底：异常转成内部错误
        // 20261031 ZJH 记日志并把异常文本写进 err
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;             // 20261031 ZJH 返回内部错误码
    }
}

// 20261031 ZJH 取当前方案文件路径（UTF-8）：恒返回所需字节数
QZ_API int qz_recipe_path(QzInstance* h, char* buf, int cap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h) return QZ_ERR_ARG;  // 20261031 ZJH 句柄为空：参数错误
        return writeUtf8(h->core.recipePath().toUtf8(), buf, cap);  // 20261031 ZJH 把路径写进调用方缓冲，返回所需字节数
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 取全部工位名（UTF-8，换行分隔）：恒返回所需字节数
QZ_API int qz_station_names(QzInstance* h, char* buf, int cap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h) return QZ_ERR_ARG;  // 20261031 ZJH 句柄为空：参数错误
        // 20260913 ZJH 换行分隔。工位名里不可能有换行（方案 schema 不允许），所以这个分隔符不会有歧义；
        // 用逗号反而会与将来可能出现的带逗号的名字打架
        return writeUtf8(h->core.stationNames().join(QLatin1Char('\n')).toUtf8(), buf, cap);
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 启动方案：相机开始取流、工位线程开始跑。成功返回 0，失败返回错误码，原因写进 err
QZ_API int qz_start(QzInstance* h, char* err, int errcap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        // 20261031 ZJH 句柄为空：参数非法
        if (!h) {
            writeErr(err, errcap, QStringLiteral("参数为空"));  // 20261031 ZJH 写出原因：参数为空
            return QZ_ERR_ARG;  // 20261031 ZJH 返回参数错误码
        }
        QString strErr;         // 20261031 ZJH 核心给出的失败原因
        // 20261031 ZJH 启动失败：把原因写给调用方
        if (!h->core.startAll(&strErr)) {
            writeErr(err, errcap, strErr);  // 20261031 ZJH 把失败原因写进 err
            return QZ_ERR_FAILED;           // 20261031 ZJH 返回操作失败码
        }
        return QZ_OK;                       // 20261031 ZJH 启动成功
    } catch (...) {  // 20261031 ZJH 兜底：异常转成内部错误
        // 20261031 ZJH 记日志并把异常文本写进 err
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;             // 20261031 ZJH 返回内部错误码
    }
}

// 20261031 ZJH 停止方案运行（之后还能再 start，不必重建实例）
QZ_API int qz_stop(QzInstance* h) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h) return QZ_ERR_ARG;  // 20261031 ZJH 句柄为空：参数错误
        h->core.stopAll();          // 20261031 ZJH 停相机与工位
        return QZ_OK;               // 20261031 ZJH 停止完成
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 方案是否在运行：1 在跑，0 没跑，负数是错误码
QZ_API int qz_running(QzInstance* h) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h) return QZ_ERR_ARG;  // 20261031 ZJH 句柄为空：参数错误
        // 20260913 ZJH 报的是「方案有没有在跑」，不是「Qt 线程活没活」——
        // 上位机按钮上要写「启动」还是「停止」，看的是前者
        return h->core.isStarted() ? 1 : 0;
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 软触发一个工位拍一次。成功返回 0，失败返回错误码，原因写进 err
QZ_API int qz_trigger(QzInstance* h, const char* station_utf8, char* err, int errcap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        // 20261031 ZJH 句柄或工位名为空：参数非法
        if (!h || !station_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));  // 20261031 ZJH 写出原因：参数为空
            return QZ_ERR_ARG;  // 20261031 ZJH 返回参数错误码
        }
        QString strErr;         // 20261031 ZJH 核心给出的失败原因
        // 20261031 ZJH 软触发失败（未启动、工位不存在、模式不对等）：把原因写给调用方
        if (!h->core.trigger(QString::fromUtf8(station_utf8), &strErr)) {
            writeErr(err, errcap, strErr);  // 20261031 ZJH 把失败原因写进 err
            return QZ_ERR_FAILED;           // 20261031 ZJH 返回操作失败码
        }
        return QZ_OK;                       // 20261031 ZJH 触发成功
    } catch (...) {  // 20261031 ZJH 兜底：异常转成内部错误
        // 20261031 ZJH 记日志并把异常文本写进 err
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;             // 20261031 ZJH 返回内部错误码
    }
}

// 20261031 ZJH 拉一条结果（最多等 timeout_ms 毫秒）：返回 1 取到，0 超时没有结果，负数是错误码
QZ_API int qz_poll_result(QzInstance* h, QzResult* out, int timeout_ms) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h || !out) return QZ_ERR_ARG;                   // 20261031 ZJH 句柄或出参为空：参数错误
        quartz::host::HostResultQueue::Entry e;              // 20261031 ZJH 取到的队列项
        if (!h->core.pollResult(&e, timeout_ms)) return 0;   // 超时内没有结果，不是错

        const quartz::vision::RunRecord& rec = e.record;     // 20261031 ZJH 这一条的运行记录
        out->run_id     = e.nRunId;  // 20261031 ZJH 结果句柄：之后取检查项和图像都靠它
        copyFixed(out->station, static_cast<int>(sizeof(out->station)), rec.strStation);  // 20261031 ZJH 工位名（定长数组，UTF-8，以 0 结尾）
        out->part_no    = static_cast<long long>(rec.nPartNo);  // 20261031 ZJH 件号
        // 20260913 ZJH 用 rec.bOk（工位判定）而不是 report.bOk（引擎「节点都没报错」）。
        // NG 件的 report.bOk 是真而 bOk 是假——报错了后者，上位机会把废品放行
        out->ok         = rec.bOk ? 1 : 0;
        out->frame_id   = static_cast<long long>(rec.nFrameId);  // 20261031 ZJH 帧号
        out->done_ts_us = rec.nDoneTsUs;  // 20261031 ZJH 完成时刻（单调时钟，微秒）
        // 20260913 ZJH 超时记录没有显示包，检查项数就是 0
        out->item_count = rec.pDisplay ? static_cast<int>(rec.pDisplay->items.size()) : 0;
        return 1;  // 20261031 ZJH 取到一条，返回 1
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 取某条结果的第 index 个检查项：成功返回 0，找不到该结果或下标越界返回找不到
QZ_API int qz_item(QzInstance* h, long long run_id, int index, QzItem* out) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h || !out || index < 0) return QZ_ERR_ARG;  // 20261031 ZJH 句柄、出参为空或下标为负：参数错误
        int nRc = QZ_ERR_NOT_FOUND;                      // 20261031 ZJH 返回码，缺省为找不到（回调没跑到就是它）
        // 20261031 ZJH 在已取未放的结果里找这一条，找到才进回调取检查项
        h->core.queue().withEntry(run_id, [&](quartz::host::HostResultQueue::Entry& e) {
            const auto pPack = e.record.pDisplay;        // 20261031 ZJH 这一条的显示包（超时记录没有）
            if (!pPack || index >= pPack->items.size()) { nRc = QZ_ERR_NOT_FOUND; return; }  // 20261031 ZJH 没有显示包或下标越界：找不到
            const quartz::abi::CheckItem& it = pPack->items[index];  // 20261031 ZJH 取第 index 个检查项
            copyFixed(out->node, static_cast<int>(sizeof(out->node)), it.strNode);           // 20261031 ZJH 节点名
            copyFixed(out->name, static_cast<int>(sizeof(out->name)), it.strName);           // 20261031 ZJH 检查项名
            copyFixed(out->unit, static_cast<int>(sizeof(out->unit)), it.strUnit);           // 20261031 ZJH 单位
            out->value = it.dValue;  // 20261031 ZJH 实测值
            out->min   = it.dMin;    // 20261031 ZJH 下限（绝对值在 1e9 以上视为不限）
            out->max   = it.dMax;    // 20261031 ZJH 上限（同样 1e9 以上视为不限）
            out->ok    = it.bOk ? 1 : 0;  // 20261031 ZJH 单项是否合格：1 合格，0 不合格
            nRc        = QZ_OK;           // 20261031 ZJH 取到了，返回码置成功
        });
        return nRc;                       // 20261031 ZJH 返回成功或找不到
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

namespace {

// 20260913 ZJH 取（必要时先烧）这一条的显示图。
//
// **烧图必须在队列锁之外做**：入队是工位线程干的，而队列的锁是同一把。
// 在锁内烧一张 12 MP 的图会把工位线程挡住几十毫秒——产线节拍就是被它决定的。
// 所以分三步：持锁取出 shared_ptr（廉价）→ 放锁、烧 → 回写缓存。
// 取出来的 FramePtr 与 DisplayPack 都是 shared_ptr，放锁之后它们照样活着。
//
// 烧图**推迟到真的有人要显示图时**才做，做完缓存在这一条上。
// 上位机多半只在界面可见时取图，每帧都烧是白烧 CPU
int ensureDisplay(QzInstance* h, long long nRunId, std::shared_ptr<const QImage>* pOut) {
    quartz::abi::FramePtr                              pFrame;  // 20261031 ZJH 这一条的原图帧（放锁后要用）
    std::shared_ptr<const quartz::vision::DisplayPack> pPack;   // 20261031 ZJH 这一条的显示包（带叠加图元）
    std::shared_ptr<const QImage>                      pCached;  // 20261031 ZJH 已经烧好的缓存显示图

    // 20261031 ZJH 持队列锁，只取三个共享指针的拷贝，随后放锁
    const bool bFound = h->core.queue().withEntry(
        nRunId, [&](quartz::host::HostResultQueue::Entry& e) {
            pCached = e.pDisplay;  // 20261031 ZJH 已缓存的显示图
            pFrame  = e.record.pFrame;  // 20261031 ZJH 原图帧
            pPack   = e.record.pDisplay;  // 20261031 ZJH 显示包
        });
    if (!bFound) return QZ_ERR_NOT_FOUND;   // 20261031 ZJH 没有这一条结果：找不到
    if (pCached) { *pOut = pCached; return QZ_OK; }  // 20261031 ZJH 已有缓存：直接交出
    if (!pFrame) return QZ_ERR_NOT_FOUND;   // 超时记录没有帧，烧不出图

    quartz::host::RawImageView view;        // 20261031 ZJH 原图的裸像素视图
    QString                    strErr;      // 20261031 ZJH 出错文本（本函数不外传）
    // 20261031 ZJH 描述原图（通道数或位深不支持则失败）
    if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;

    // 20260913 ZJH 先把原图弄成紧凑排列（处理行间距与平面交错），再在上面画
    std::vector<unsigned char> scratch(static_cast<size_t>(view.bytes()));
    // 20261031 ZJH 拷成紧凑排列（含平面转交错），失败返回操作失败
    if (!quartz::host::copyImage(view, scratch.data(), view.bytes(), &strErr)) return QZ_ERR_FAILED;

    quartz::host::BaseImage base;  // 20261031 ZJH 底图描述，交给烧图函数
    base.pData     = scratch.data();  // 20261031 ZJH 紧凑像素的首地址
    base.nWidth    = view.nWidth;     // 20261031 ZJH 图宽
    base.nHeight   = view.nHeight;    // 20261031 ZJH 图高
    base.nChannels = view.nChannels;  // 20261031 ZJH 通道数
    base.nStride   = view.nStride;    // 20261031 ZJH 每行字节数

    // 20261031 ZJH 把叠加图元烧到底图上（没有显示包就不画图元）
    QImage img = quartz::host::bakeOverlay(
        base, pPack ? pPack->overlays : QVector<quartz::abi::OverlayItem>{});
    if (img.isNull()) return QZ_ERR_FAILED;  // 20261031 ZJH 烧图失败（返回了空图）

    auto pImg = std::make_shared<const QImage>(std::move(img));  // 20261031 ZJH 转成共享的只读图，供缓存和交出
    // 20260913 ZJH 回写缓存。这中间这一条可能已经被 release 掉了，setDisplay 会返回 false——
    // 那不是错，本次照样把烧好的图交出去
    h->core.queue().setDisplay(nRunId, pImg);
    *pOut = pImg;  // 20261031 ZJH 交出烧好的图
    return QZ_OK;  // 20261031 ZJH 成功
}

// 20261029 ZJH 全仓审核 A4-4：取这一条的原图帧。与 ensureDisplay 同一条规矩——**锁内只取出 FramePtr 的拷贝**（廉价），
// 调 HALCON（describeImage）与整幅拷像素都放到锁外做。原来 qz_image_info / qz_image_copy 的 RAW 档在 withEntry 里做这两件事，
// 12 MP 单通道约 12 MB 逐行拷、三通道 36 MB 逐像素交错，期间工位线程的结果发布（入队）等同一把锁，节拍跟着抖。
// FramePtr 是 shared_ptr：放锁之后这一条哪怕被 release，帧照样活到用完。找不到这一条、或它没有帧（超时记录）都回 QZ_ERR_NOT_FOUND（同原行为）
int rawFrameOf(QzInstance* h, long long nRunId, quartz::abi::FramePtr* pOut) {
    // 20261031 ZJH 在已取未放的结果里找这一条，取出它的帧指针
    const bool bFound = h->core.queue().withEntry(
        nRunId, [&](quartz::host::HostResultQueue::Entry& e) { *pOut = e.record.pFrame; });   // 20261029 ZJH 锁内只拷指针
    if (!bFound || !*pOut) return QZ_ERR_NOT_FOUND;   // 20261029 ZJH 没有这一条 / 没有帧
    return QZ_OK;   // 20261029 ZJH 取到了
}

}   // namespace

// 20261031 ZJH 取某条结果某种图像（原图或显示图）的形状：宽、高、通道数、每行字节数和总字节数
QZ_API int qz_image_info(QzInstance* h, long long run_id, int kind, QzImage* out) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h || !out) return QZ_ERR_ARG;  // 20261031 ZJH 句柄或出参为空：参数错误
        // 20261031 ZJH 显示图：必要时现烧，形状恒为三通道紧凑排列
        if (kind == QZ_IMAGE_DISPLAY) {
            std::shared_ptr<const QImage> pImg;  // 20261031 ZJH 烧好的显示图
            const int                     nRc = ensureDisplay(h, run_id, &pImg);  // 20261031 ZJH 取（或烧）显示图
            if (nRc != QZ_OK) return nRc;        // 20261031 ZJH 取不到：原样返回错误码
            out->width    = pImg->width();       // 20261031 ZJH 图宽
            out->height   = pImg->height();           // 20261031 ZJH 图高
            out->channels = 3;                        // 显示图恒三通道
            out->stride   = pImg->width() * 3;        // 紧凑排列，不是 QImage 自己的 bytesPerLine
            out->bytes    = out->stride * out->height;  // 20261031 ZJH 总字节数 = 每行字节数乘图高
            return QZ_OK;  // 20261031 ZJH 形状已填好
        }
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;          // 20261031 ZJH 种类既不是显示图也不是原图：参数错误

        // 20261029 ZJH 全仓审核 A4-4：锁内只取帧指针，describeImage（调 HALCON）放到锁外（见 rawFrameOf）
        quartz::abi::FramePtr pFrame;                         // 20261029 ZJH 这一条的帧（放锁后照样活着）
        const int nFound = rawFrameOf(h, run_id, &pFrame);    // 20261029 ZJH 取不到就是 QZ_ERR_NOT_FOUND
        if (nFound != QZ_OK) return nFound;                   // 20261031 ZJH 取不到帧：找不到
        quartz::host::RawImageView view;                      // 20261031 ZJH 原图的裸像素视图
        QString                    strErr;                    // 20261031 ZJH 出错文本（本函数不外传）
        if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;   // 20261029 ZJH 描述不出（通道数不支持等）
        out->width    = view.nWidth;  // 20261031 ZJH 图宽
        out->height   = view.nHeight;  // 20261031 ZJH 图高
        out->channels = view.nChannels;  // 20261031 ZJH 通道数（1 灰度，3 彩色）
        out->stride   = view.nStride;    // 20261031 ZJH 每行字节数
        out->bytes    = view.bytes();    // 20261031 ZJH 总字节数
        return QZ_OK;   // 20261029 ZJH 形状已填好
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 把某条结果某种图像拷进调用方缓冲：返回所需或实际字节数，缓冲不够一个字节都不写
QZ_API int qz_image_copy(QzInstance* h, long long run_id, int kind, unsigned char* buf, int cap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h || !buf || cap < 0) return QZ_ERR_ARG;  // 20261031 ZJH 句柄、缓冲为空或容量为负：参数错误
        // 20261031 ZJH 显示图：现烧或取缓存，转成 BGR 次序交出
        if (kind == QZ_IMAGE_DISPLAY) {
            std::shared_ptr<const QImage> pImg;        // 20261031 ZJH 烧好的显示图
            const int                     nRc = ensureDisplay(h, run_id, &pImg);  // 20261031 ZJH 取（或烧）显示图
            if (nRc != QZ_OK) return nRc;              // 20261031 ZJH 取不到：原样返回错误码
            const int nStride = pImg->width() * 3;     // 20261031 ZJH 目标每行字节数（三通道紧凑排列）
            const int nNeed   = nStride * pImg->height();  // 20261031 ZJH 目标总字节数
            if (cap < nNeed) return nNeed;   // 不够就一个字节都不写，返回所需

            // 20260913 ZJH **这里是唯一做色序转换的地方**：烧图那一层用自然的 RGB（好读好测），
            // 交出去时换成 **BGR**。因为显示图的唯一用途就是被贴出来，而两个最可能的消费者——
            // GDI+ 的 Format24bppRgb 与 OpenCV 的 CV_8UC3——在内存里都是 BGR。
            // 在 C++ 侧换一次，好过让每个客户各写一遍通道交换、其中一个写错。
            // 注意与 QZ_IMAGE_RAW 的分工：原图保持**相机原序**（HALCON 是 R、G、B），
            // 它要的是保真；显示图要的是能直接贴。两条都写进了 quartz_host.h
            for (int r = 0; r < pImg->height(); ++r) {
                const uchar* pSrc = pImg->constScanLine(r);   // RGB888，行内可能有对齐填充
                unsigned char* pDst = buf + static_cast<size_t>(r) * nStride;  // 20261031 ZJH 目标缓冲里第 r 行的起点
                // 20261031 ZJH 逐像素把 RGB 换成 BGR
                for (int c = 0; c < pImg->width(); ++c) {
                    pDst[c * 3 + 0] = pSrc[c * 3 + 2];   // B
                    pDst[c * 3 + 1] = pSrc[c * 3 + 1];   // G
                    pDst[c * 3 + 2] = pSrc[c * 3 + 0];   // R
                }
            }
            return nNeed;  // 20261031 ZJH 返回写入的字节数
        }
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;          // 20261031 ZJH 种类不对：参数错误

        // 20261029 ZJH 全仓审核 A4-4：锁内只取帧指针，describe 与整幅拷像素都在锁外做（原来在 withEntry 里拷，挡住工位线程入队）
        quartz::abi::FramePtr pFrame;                         // 20261029 ZJH 这一条的帧（放锁后照样活着）
        const int nFound = rawFrameOf(h, run_id, &pFrame);    // 20261029 ZJH 取不到就是 QZ_ERR_NOT_FOUND
        if (nFound != QZ_OK) return nFound;                   // 20261031 ZJH 取不到帧：找不到
        quartz::host::RawImageView view;                      // 20261031 ZJH 原图的裸像素视图
        QString                    strErr;                    // 20261031 ZJH 出错文本（本函数不外传）
        if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;   // 20261029 ZJH 描述不出
        // 20260913 ZJH 与字符串出参同一套约定：缓冲不够时**一个字节都不写**，
        // 但返回的是所需字节数（正数），调用方按它重开缓冲再来一次
        if (cap < view.bytes()) return view.bytes();
        return quartz::host::copyImage(view, buf, cap, &strErr) ? view.bytes() : QZ_ERR_FAILED;   // 20261029 ZJH 拷成交回字节数
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }  // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 放掉一条结果钉着的帧池块，句柄为空或找不到都静默返回
QZ_API void qz_release_result(QzInstance* h, long long run_id) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h) return;  // 20261031 ZJH 句柄为空：直接返回
        // 20260913 ZJH 放掉这一条钉着的帧池块。上位机忘了放也不会把池吃光
        //（队列两段都限长），但会白丢结果——所以文档里把它写成必须调
        h->core.queue().release(run_id);
    } catch (...) { noteCaught(__func__); /* 释放路径不抛 */ }
}

// 20261031 ZJH 读某工位某节点某参数的当前值（UTF-8 字符串）：恒返回所需字节数
QZ_API int qz_param_get(QzInstance* h, const char* station, const char* node, const char* key,
                        char* buf, int cap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        if (!h || !station || !node || !key) return QZ_ERR_ARG;  // 20261031 ZJH 任一参数为空：参数错误
        QString strVal, strErr;  // 20261031 ZJH 读到的值与错误文本
        // 20261031 ZJH 读参数：工位、节点、键都从 UTF-8 转成 QString
        const auto rc = h->core.paramGet(QString::fromUtf8(station), QString::fromUtf8(node),
                                         QString::fromUtf8(key), &strVal, &strErr);
        if (rc == quartz::host::HostCore::ParamRc::NotFound) return QZ_ERR_NOT_FOUND;  // 20261031 ZJH 工位、节点或键不存在：找不到
        if (rc != quartz::host::HostCore::ParamRc::Ok) return QZ_ERR_FAILED;           // 20261031 ZJH 其他失败（宿主没起等）
        return writeUtf8(strVal.toUtf8(), buf, cap);  // 20261031 ZJH 把值写进调用方缓冲，返回所需字节数
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }                    // 20261031 ZJH 兜底：记日志并回内部错误码
}

// 20261031 ZJH 在线改参：值按字符串交给内核校验并钳制。成功返回 0，失败返回错误码，原因写进 err
QZ_API int qz_param_set(QzInstance* h, const char* station, const char* node, const char* key,
                        const char* value_utf8, char* err, int errcap) {
    try {  // 20261031 ZJH 异常统一在下面的 catch 里兜底
        // 20261031 ZJH 任一参数为空：参数非法
        if (!h || !station || !node || !key || !value_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));  // 20261031 ZJH 写出原因：参数为空
            return QZ_ERR_ARG;  // 20261031 ZJH 返回参数错误码
        }
        QString    strErr;      // 20261031 ZJH 核心给出的失败原因
        // 20261031 ZJH 改参：工位、节点、键、值都从 UTF-8 转成 QString
        const auto rc = h->core.paramSet(QString::fromUtf8(station), QString::fromUtf8(node),
                                         QString::fromUtf8(key), QString::fromUtf8(value_utf8),
                                         &strErr);
        if (rc == quartz::host::HostCore::ParamRc::Ok) return QZ_OK;  // 20261031 ZJH 改参成功
        writeErr(err, errcap, strErr);  // 20261031 ZJH 没改成：把原因写进 err
        // 20260913 ZJH 「名字不存在」与「值不合法」必须分开报：前者重试没用（是上位机写错了），
        // 后者换个值就能过。混成一个码会让现场把两件事一起试一遍
        return rc == quartz::host::HostCore::ParamRc::NotFound ? QZ_ERR_NOT_FOUND : QZ_ERR_FAILED;
    } catch (...) {  // 20261031 ZJH 兜底：异常转成内部错误
        // 20261031 ZJH 记日志并把异常文本写进 err
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;  // 20261031 ZJH 返回内部错误码
    }
}

// 20261031 ZJH 销毁实例：同步等 Qt 线程退出再释放，句柄为空也安全
QZ_API void qz_destroy(QzInstance* h) {
    // 20260929 ZJH 规范审查（附录 A 审查表 O5）：原来 stop() 一抛，下一行 delete 就被跳过，实例连同整套内核泄漏。
    // 改由 unique_ptr 接管：stop() 正常返回也好、抛出也好，出作用域都会 delete（空指针也安全）
    std::unique_ptr<QzInstance_> pOwned(h);   // 接管上位机交回的实例
    try {  // 20261031 ZJH 停线程时抛异常也在下面兜住
        if (pOwned) pOwned->core.stop();   // 同步等线程退出
    } catch (...) { noteCaught(__func__); /* 析构路径不抛 */ }
}

}   // extern "C"
