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
    const int nNeed = static_cast<int>(utf8.size()) + 1;
    if (!buf || cap < nNeed) return nNeed;   // 不够：不写，仍报所需
    std::memcpy(buf, utf8.constData(), static_cast<size_t>(utf8.size()));
    buf[utf8.size()] = '\0';
    return nNeed;
}

// 20260913 ZJH 把 UTF-8 串截到最多 nMaxBytes 字节，且**不从多字节字符中间劈开**。
// 直接 left(n) 会把一个汉字切成半截，上位机拿到的是乱码尾巴。
// 续字节的高两位恒为 10，从截点往回退到第一个非续字节为止
QByteArray truncateUtf8(const QByteArray& utf8, int nMaxBytes) {
    if (nMaxBytes <= 0) return QByteArray();
    if (utf8.size() <= nMaxBytes) return utf8;
    int nCut = nMaxBytes;
    while (nCut > 0 && (static_cast<unsigned char>(utf8[nCut]) & 0xC0) == 0x80) --nCut;
    return utf8.left(nCut);
}

// 20260913 ZJH 错误串的出口。与 writeUtf8 不同：错误信息**宁可截断也要写进去**——
// 上位机拿到半句话仍比拿到空串有用，而它多半只给了个固定大小的栈缓冲
void writeErr(char* err, int errcap, const QString& strMsg) {
    if (!err || errcap <= 0) return;
    writeUtf8(truncateUtf8(strMsg.toUtf8(), errcap - 1), err, errcap);
}

// 20260929 ZJH 规范审查 P0-6：导出函数兜底时记一条错误日志，并交回异常文本（带错误串的出口一并写给上位机）。
// 原来 17 处 catch (...) 只回错误码，上位机拿到 QZ_ERR_INTERNAL 时现场没有任何线索可查。
// 只能在 catch 块里调；自己绝不抛——它就是在兜底路径上跑的
QString noteCaught(const char* szFn) noexcept {
    try {
        const QString strWhat = quartz::vision::describeCurrentException();   // 异常的一句话（认得 HALCON）
        QZ_LOGE("HostApi", QStringLiteral("%1 兜底接住异常：%2").arg(QLatin1String(szFn), strWhat));
        return strWhat;
    } catch (...) {
        return QString();   // 连记日志都失败：交空串，调用方照常回错误码
    }
}

// 20260913 ZJH 把 UTF-8 串塞进 POD 里的定长字符数组。截断同样走 UTF-8 边界，
// 并**恒以 0 结尾**——C# 那边按 [MarshalAs(UnmanagedType.ByValTStr)] 读，没有结尾 0 会一直读到相邻字段
void copyFixed(char* dst, int nCap, const QString& str) {
    if (!dst || nCap <= 0) return;
    const QByteArray utf8 = truncateUtf8(str.toUtf8(), nCap - 1);
    std::memcpy(dst, utf8.constData(), static_cast<size_t>(utf8.size()));
    std::memset(dst + utf8.size(), 0, static_cast<size_t>(nCap) - static_cast<size_t>(utf8.size()));
}

}   // namespace

// 20260913 ZJH 句柄的真身。C 那边只看得到不透明的 QzInstance*
struct QzInstance_ {
    quartz::host::HostCore core;
};

extern "C" {

QZ_API int qz_version(char* buf, int cap) {
    try {
        return writeUtf8(QByteArrayLiteral("Quartz Host API 0.1"), buf, cap);
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API QzInstance* qz_create(const char* root_utf8, char* err, int errcap) {
    try {
        // 20260929 ZJH 规范审查 P0-2：上一次启动超时被弃的线程还没收尾时，它可能还握着本进程唯一的 Qt 应用实例——
        // 先查这个并说清原因（原来落到下面那条，报「本进程已存在 Qt 应用实例…请改用独立进程形态」，把现场带去改架构）
        if (quartz::host::HostCore::abandonedStartsAlive() > 0) {
            writeErr(err, errcap,
                     QStringLiteral("上一次启动超时后留下的线程还没退出（多半在等 HALCON 授权或加密狗），请稍后重试"));
            return nullptr;
        }
        // 20260913 ZJH 一个进程只能有一个 Qt 应用实例。上位机自己是 Qt 程序时必须明确拒绝——
        // 硬闯会崩在 Qt 深处，栈完全没有指向性，现场根本查不出病因
        if (QCoreApplication::instance() != nullptr) {
            writeErr(err, errcap,
                     QStringLiteral("本进程已存在 Qt 应用实例，无法在同一进程内加载 Quartz；"
                                    "请改用独立进程形态"));
            return nullptr;
        }
        auto p = std::make_unique<QzInstance_>();
        QString       strErr;
        const QString strRoot = root_utf8 ? QString::fromUtf8(root_utf8) : QString();
        if (!p->core.start(strRoot, &strErr)) {
            writeErr(err, errcap, strErr);
            return nullptr;
        }
        return p.release();
    } catch (...) {
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return nullptr;
    }
}

// 20260913 ZJH 下面每个导出函数的骨架都一样：判空 → 调 HostCore 的动词（它自己编组）→ catch(...) 兜底。
// 骨架重复是**有意**的：C ABI 的每个出口都必须自己保证不抛，抽成宏或模板会让「这里到底捕没捕」
// 变成要跳转两次才看得清的事

QZ_API int qz_open_recipe(QzInstance* h, const char* path_utf8, char* err, int errcap) {
    try {
        if (!h || !path_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));
            return QZ_ERR_ARG;
        }
        QString strErr;
        if (!h->core.openRecipe(QString::fromUtf8(path_utf8), &strErr)) {
            writeErr(err, errcap, strErr);
            return QZ_ERR_FAILED;
        }
        return QZ_OK;
    } catch (...) {
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API int qz_recipe_path(QzInstance* h, char* buf, int cap) {
    try {
        if (!h) return QZ_ERR_ARG;
        return writeUtf8(h->core.recipePath().toUtf8(), buf, cap);
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_station_names(QzInstance* h, char* buf, int cap) {
    try {
        if (!h) return QZ_ERR_ARG;
        // 20260913 ZJH 换行分隔。工位名里不可能有换行（方案 schema 不允许），所以这个分隔符不会有歧义；
        // 用逗号反而会与将来可能出现的带逗号的名字打架
        return writeUtf8(h->core.stationNames().join(QLatin1Char('\n')).toUtf8(), buf, cap);
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_start(QzInstance* h, char* err, int errcap) {
    try {
        if (!h) {
            writeErr(err, errcap, QStringLiteral("参数为空"));
            return QZ_ERR_ARG;
        }
        QString strErr;
        if (!h->core.startAll(&strErr)) {
            writeErr(err, errcap, strErr);
            return QZ_ERR_FAILED;
        }
        return QZ_OK;
    } catch (...) {
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API int qz_stop(QzInstance* h) {
    try {
        if (!h) return QZ_ERR_ARG;
        h->core.stopAll();
        return QZ_OK;
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_running(QzInstance* h) {
    try {
        if (!h) return QZ_ERR_ARG;
        // 20260913 ZJH 报的是「方案有没有在跑」，不是「Qt 线程活没活」——
        // 上位机按钮上要写「启动」还是「停止」，看的是前者
        return h->core.isStarted() ? 1 : 0;
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_trigger(QzInstance* h, const char* station_utf8, char* err, int errcap) {
    try {
        if (!h || !station_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));
            return QZ_ERR_ARG;
        }
        QString strErr;
        if (!h->core.trigger(QString::fromUtf8(station_utf8), &strErr)) {
            writeErr(err, errcap, strErr);
            return QZ_ERR_FAILED;
        }
        return QZ_OK;
    } catch (...) {
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API int qz_poll_result(QzInstance* h, QzResult* out, int timeout_ms) {
    try {
        if (!h || !out) return QZ_ERR_ARG;
        quartz::host::HostResultQueue::Entry e;
        if (!h->core.pollResult(&e, timeout_ms)) return 0;   // 超时内没有结果，不是错

        const quartz::vision::RunRecord& rec = e.record;
        out->run_id     = e.nRunId;
        copyFixed(out->station, static_cast<int>(sizeof(out->station)), rec.strStation);
        out->part_no    = static_cast<long long>(rec.nPartNo);
        // 20260913 ZJH 用 rec.bOk（工位判定）而不是 report.bOk（引擎「节点都没报错」）。
        // NG 件的 report.bOk 是真而 bOk 是假——报错了后者，上位机会把废品放行
        out->ok         = rec.bOk ? 1 : 0;
        out->frame_id   = static_cast<long long>(rec.nFrameId);
        out->done_ts_us = rec.nDoneTsUs;
        // 20260913 ZJH 超时记录没有显示包，检查项数就是 0
        out->item_count = rec.pDisplay ? static_cast<int>(rec.pDisplay->items.size()) : 0;
        return 1;
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_item(QzInstance* h, long long run_id, int index, QzItem* out) {
    try {
        if (!h || !out || index < 0) return QZ_ERR_ARG;
        int nRc = QZ_ERR_NOT_FOUND;
        h->core.queue().withEntry(run_id, [&](quartz::host::HostResultQueue::Entry& e) {
            const auto pPack = e.record.pDisplay;
            if (!pPack || index >= pPack->items.size()) { nRc = QZ_ERR_NOT_FOUND; return; }
            const quartz::abi::CheckItem& it = pPack->items[index];
            copyFixed(out->node, static_cast<int>(sizeof(out->node)), it.strNode);
            copyFixed(out->name, static_cast<int>(sizeof(out->name)), it.strName);
            copyFixed(out->unit, static_cast<int>(sizeof(out->unit)), it.strUnit);
            out->value = it.dValue;
            out->min   = it.dMin;
            out->max   = it.dMax;
            out->ok    = it.bOk ? 1 : 0;
            nRc        = QZ_OK;
        });
        return nRc;
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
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
    quartz::abi::FramePtr                              pFrame;
    std::shared_ptr<const quartz::vision::DisplayPack> pPack;
    std::shared_ptr<const QImage>                      pCached;

    const bool bFound = h->core.queue().withEntry(
        nRunId, [&](quartz::host::HostResultQueue::Entry& e) {
            pCached = e.pDisplay;
            pFrame  = e.record.pFrame;
            pPack   = e.record.pDisplay;
        });
    if (!bFound) return QZ_ERR_NOT_FOUND;
    if (pCached) { *pOut = pCached; return QZ_OK; }
    if (!pFrame) return QZ_ERR_NOT_FOUND;   // 超时记录没有帧，烧不出图

    quartz::host::RawImageView view;
    QString                    strErr;
    if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;

    // 20260913 ZJH 先把原图弄成紧凑排列（处理行间距与平面交错），再在上面画
    std::vector<unsigned char> scratch(static_cast<size_t>(view.bytes()));
    if (!quartz::host::copyImage(view, scratch.data(), view.bytes(), &strErr)) return QZ_ERR_FAILED;

    quartz::host::BaseImage base;
    base.pData     = scratch.data();
    base.nWidth    = view.nWidth;
    base.nHeight   = view.nHeight;
    base.nChannels = view.nChannels;
    base.nStride   = view.nStride;

    QImage img = quartz::host::bakeOverlay(
        base, pPack ? pPack->overlays : QVector<quartz::abi::OverlayItem>{});
    if (img.isNull()) return QZ_ERR_FAILED;

    auto pImg = std::make_shared<const QImage>(std::move(img));
    // 20260913 ZJH 回写缓存。这中间这一条可能已经被 release 掉了，setDisplay 会返回 false——
    // 那不是错，本次照样把烧好的图交出去
    h->core.queue().setDisplay(nRunId, pImg);
    *pOut = pImg;
    return QZ_OK;
}

// 20261029 ZJH 全仓审核 A4-4：取这一条的原图帧。与 ensureDisplay 同一条规矩——**锁内只取出 FramePtr 的拷贝**（廉价），
// 调 HALCON（describeImage）与整幅拷像素都放到锁外做。原来 qz_image_info / qz_image_copy 的 RAW 档在 withEntry 里做这两件事，
// 12 MP 单通道约 12 MB 逐行拷、三通道 36 MB 逐像素交错，期间工位线程的结果发布（入队）等同一把锁，节拍跟着抖。
// FramePtr 是 shared_ptr：放锁之后这一条哪怕被 release，帧照样活到用完。找不到这一条、或它没有帧（超时记录）都回 QZ_ERR_NOT_FOUND（同原行为）
int rawFrameOf(QzInstance* h, long long nRunId, quartz::abi::FramePtr* pOut) {
    const bool bFound = h->core.queue().withEntry(
        nRunId, [&](quartz::host::HostResultQueue::Entry& e) { *pOut = e.record.pFrame; });   // 20261029 ZJH 锁内只拷指针
    if (!bFound || !*pOut) return QZ_ERR_NOT_FOUND;   // 20261029 ZJH 没有这一条 / 没有帧
    return QZ_OK;   // 20261029 ZJH 取到了
}

}   // namespace

QZ_API int qz_image_info(QzInstance* h, long long run_id, int kind, QzImage* out) {
    try {
        if (!h || !out) return QZ_ERR_ARG;
        if (kind == QZ_IMAGE_DISPLAY) {
            std::shared_ptr<const QImage> pImg;
            const int                     nRc = ensureDisplay(h, run_id, &pImg);
            if (nRc != QZ_OK) return nRc;
            out->width    = pImg->width();
            out->height   = pImg->height();
            out->channels = 3;                        // 显示图恒三通道
            out->stride   = pImg->width() * 3;        // 紧凑排列，不是 QImage 自己的 bytesPerLine
            out->bytes    = out->stride * out->height;
            return QZ_OK;
        }
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;

        // 20261029 ZJH 全仓审核 A4-4：锁内只取帧指针，describeImage（调 HALCON）放到锁外（见 rawFrameOf）
        quartz::abi::FramePtr pFrame;                         // 20261029 ZJH 这一条的帧（放锁后照样活着）
        const int nFound = rawFrameOf(h, run_id, &pFrame);    // 20261029 ZJH 取不到就是 QZ_ERR_NOT_FOUND
        if (nFound != QZ_OK) return nFound;
        quartz::host::RawImageView view;
        QString                    strErr;
        if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;   // 20261029 ZJH 描述不出（通道数不支持等）
        out->width    = view.nWidth;
        out->height   = view.nHeight;
        out->channels = view.nChannels;
        out->stride   = view.nStride;
        out->bytes    = view.bytes();
        return QZ_OK;   // 20261029 ZJH 形状已填好
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_image_copy(QzInstance* h, long long run_id, int kind, unsigned char* buf, int cap) {
    try {
        if (!h || !buf || cap < 0) return QZ_ERR_ARG;
        if (kind == QZ_IMAGE_DISPLAY) {
            std::shared_ptr<const QImage> pImg;
            const int                     nRc = ensureDisplay(h, run_id, &pImg);
            if (nRc != QZ_OK) return nRc;
            const int nStride = pImg->width() * 3;
            const int nNeed   = nStride * pImg->height();
            if (cap < nNeed) return nNeed;   // 不够就一个字节都不写，返回所需

            // 20260913 ZJH **这里是唯一做色序转换的地方**：烧图那一层用自然的 RGB（好读好测），
            // 交出去时换成 **BGR**。因为显示图的唯一用途就是被贴出来，而两个最可能的消费者——
            // GDI+ 的 Format24bppRgb 与 OpenCV 的 CV_8UC3——在内存里都是 BGR。
            // 在 C++ 侧换一次，好过让每个客户各写一遍通道交换、其中一个写错。
            // 注意与 QZ_IMAGE_RAW 的分工：原图保持**相机原序**（HALCON 是 R、G、B），
            // 它要的是保真；显示图要的是能直接贴。两条都写进了 quartz_host.h
            for (int r = 0; r < pImg->height(); ++r) {
                const uchar* pSrc = pImg->constScanLine(r);   // RGB888，行内可能有对齐填充
                unsigned char* pDst = buf + static_cast<size_t>(r) * nStride;
                for (int c = 0; c < pImg->width(); ++c) {
                    pDst[c * 3 + 0] = pSrc[c * 3 + 2];   // B
                    pDst[c * 3 + 1] = pSrc[c * 3 + 1];   // G
                    pDst[c * 3 + 2] = pSrc[c * 3 + 0];   // R
                }
            }
            return nNeed;
        }
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;

        // 20261029 ZJH 全仓审核 A4-4：锁内只取帧指针，describe 与整幅拷像素都在锁外做（原来在 withEntry 里拷，挡住工位线程入队）
        quartz::abi::FramePtr pFrame;                         // 20261029 ZJH 这一条的帧（放锁后照样活着）
        const int nFound = rawFrameOf(h, run_id, &pFrame);    // 20261029 ZJH 取不到就是 QZ_ERR_NOT_FOUND
        if (nFound != QZ_OK) return nFound;
        quartz::host::RawImageView view;
        QString                    strErr;
        if (!quartz::host::describeImage(pFrame->hoImage, &view, &strErr)) return QZ_ERR_FAILED;   // 20261029 ZJH 描述不出
        // 20260913 ZJH 与字符串出参同一套约定：缓冲不够时**一个字节都不写**，
        // 但返回的是所需字节数（正数），调用方按它重开缓冲再来一次
        if (cap < view.bytes()) return view.bytes();
        return quartz::host::copyImage(view, buf, cap, &strErr) ? view.bytes() : QZ_ERR_FAILED;   // 20261029 ZJH 拷成交回字节数
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API void qz_release_result(QzInstance* h, long long run_id) {
    try {
        if (!h) return;
        // 20260913 ZJH 放掉这一条钉着的帧池块。上位机忘了放也不会把池吃光
        //（队列两段都限长），但会白丢结果——所以文档里把它写成必须调
        h->core.queue().release(run_id);
    } catch (...) { noteCaught(__func__); /* 释放路径不抛 */ }
}

QZ_API int qz_param_get(QzInstance* h, const char* station, const char* node, const char* key,
                        char* buf, int cap) {
    try {
        if (!h || !station || !node || !key) return QZ_ERR_ARG;
        QString strVal, strErr;
        const auto rc = h->core.paramGet(QString::fromUtf8(station), QString::fromUtf8(node),
                                         QString::fromUtf8(key), &strVal, &strErr);
        if (rc == quartz::host::HostCore::ParamRc::NotFound) return QZ_ERR_NOT_FOUND;
        if (rc != quartz::host::HostCore::ParamRc::Ok) return QZ_ERR_FAILED;
        return writeUtf8(strVal.toUtf8(), buf, cap);
    } catch (...) { noteCaught(__func__); return QZ_ERR_INTERNAL; }
}

QZ_API int qz_param_set(QzInstance* h, const char* station, const char* node, const char* key,
                        const char* value_utf8, char* err, int errcap) {
    try {
        if (!h || !station || !node || !key || !value_utf8) {
            writeErr(err, errcap, QStringLiteral("参数为空"));
            return QZ_ERR_ARG;
        }
        QString    strErr;
        const auto rc = h->core.paramSet(QString::fromUtf8(station), QString::fromUtf8(node),
                                         QString::fromUtf8(key), QString::fromUtf8(value_utf8),
                                         &strErr);
        if (rc == quartz::host::HostCore::ParamRc::Ok) return QZ_OK;
        writeErr(err, errcap, strErr);
        // 20260913 ZJH 「名字不存在」与「值不合法」必须分开报：前者重试没用（是上位机写错了），
        // 后者换个值就能过。混成一个码会让现场把两件事一起试一遍
        return rc == quartz::host::HostCore::ParamRc::NotFound ? QZ_ERR_NOT_FOUND : QZ_ERR_FAILED;
    } catch (...) {
        writeErr(err, errcap, QStringLiteral("内部异常：%1").arg(noteCaught(__func__)));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API void qz_destroy(QzInstance* h) {
    // 20260929 ZJH 规范审查（附录 A 审查表 O5）：原来 stop() 一抛，下一行 delete 就被跳过，实例连同整套内核泄漏。
    // 改由 unique_ptr 接管：stop() 正常返回也好、抛出也好，出作用域都会 delete（空指针也安全）
    std::unique_ptr<QzInstance_> pOwned(h);   // 接管上位机交回的实例
    try {
        if (pOwned) pOwned->core.stop();   // 同步等线程退出
    } catch (...) { noteCaught(__func__); /* 析构路径不抛 */ }
}

}   // extern "C"
