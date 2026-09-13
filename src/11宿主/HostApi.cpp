// 20260913 ZJH 导出层：校验参数 → 编组到 Qt 线程 → catch(...) 兜底。
// **异常绝不越过 C ABI 边界**——那是未定义行为。
//
// 20260913 ZJH QUARTZ_HOST_BUILDING 由 CMake 的 target_compile_definitions 下发，**这里不要再 #define**：
// 两处都定义会报 C4005 宏重定义，而本项目零警告是硬闸门。让 CMake 独家掌握它也更对——
// 编进本 DLL 的每个源文件（含 SolutionAssembler.cpp）都要看到同一份定义
#include "quartz_host.h"

#include "HostCore.h"
#include "HostImage.h"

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
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API QzInstance* qz_create(const char* root_utf8, char* err, int errcap) {
    try {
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
        writeErr(err, errcap, QStringLiteral("内部异常"));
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
        writeErr(err, errcap, QStringLiteral("内部异常"));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API int qz_recipe_path(QzInstance* h, char* buf, int cap) {
    try {
        if (!h) return QZ_ERR_ARG;
        return writeUtf8(h->core.recipePath().toUtf8(), buf, cap);
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API int qz_station_names(QzInstance* h, char* buf, int cap) {
    try {
        if (!h) return QZ_ERR_ARG;
        // 20260913 ZJH 换行分隔。工位名里不可能有换行（方案 schema 不允许），所以这个分隔符不会有歧义；
        // 用逗号反而会与将来可能出现的带逗号的名字打架
        return writeUtf8(h->core.stationNames().join(QLatin1Char('\n')).toUtf8(), buf, cap);
    } catch (...) { return QZ_ERR_INTERNAL; }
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
        writeErr(err, errcap, QStringLiteral("内部异常"));
        return QZ_ERR_INTERNAL;
    }
}

QZ_API int qz_stop(QzInstance* h) {
    try {
        if (!h) return QZ_ERR_ARG;
        h->core.stopAll();
        return QZ_OK;
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API int qz_running(QzInstance* h) {
    try {
        if (!h) return QZ_ERR_ARG;
        // 20260913 ZJH 报的是「方案有没有在跑」，不是「Qt 线程活没活」——
        // 上位机按钮上要写「启动」还是「停止」，看的是前者
        return h->core.isStarted() ? 1 : 0;
    } catch (...) { return QZ_ERR_INTERNAL; }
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
        writeErr(err, errcap, QStringLiteral("内部异常"));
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
    } catch (...) { return QZ_ERR_INTERNAL; }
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
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API int qz_image_info(QzInstance* h, long long run_id, int kind, QzImage* out) {
    try {
        if (!h || !out) return QZ_ERR_ARG;
        // 20260913 ZJH 显示图留到 Task 5；现在明确报「不支持」而不是悄悄给原图——
        // 悄悄给的后果是上位机以为叠加没画出来，回头查算法，而其实是这里偷了懒
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;

        int nRc = QZ_ERR_NOT_FOUND;
        h->core.queue().withEntry(run_id, [&](quartz::host::HostResultQueue::Entry& e) {
            if (!e.record.pFrame) { nRc = QZ_ERR_NOT_FOUND; return; }
            quartz::host::RawImageView view;
            QString                    strErr;
            if (!quartz::host::describeImage(e.record.pFrame->hoImage, &view, &strErr)) {
                nRc = QZ_ERR_FAILED;
                return;
            }
            out->width    = view.nWidth;
            out->height   = view.nHeight;
            out->channels = view.nChannels;
            out->stride   = view.nStride;
            out->bytes    = view.bytes();
            nRc           = QZ_OK;
        });
        return nRc;
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API int qz_image_copy(QzInstance* h, long long run_id, int kind, unsigned char* buf, int cap) {
    try {
        if (!h || !buf || cap < 0) return QZ_ERR_ARG;
        if (kind != QZ_IMAGE_RAW) return QZ_ERR_ARG;

        int nRc = QZ_ERR_NOT_FOUND;
        h->core.queue().withEntry(run_id, [&](quartz::host::HostResultQueue::Entry& e) {
            if (!e.record.pFrame) { nRc = QZ_ERR_NOT_FOUND; return; }
            quartz::host::RawImageView view;
            QString                    strErr;
            if (!quartz::host::describeImage(e.record.pFrame->hoImage, &view, &strErr)) {
                nRc = QZ_ERR_FAILED;
                return;
            }
            // 20260913 ZJH 与字符串出参同一套约定：缓冲不够时**一个字节都不写**，
            // 但返回的是所需字节数（正数），调用方按它重开缓冲再来一次
            if (cap < view.bytes()) { nRc = view.bytes(); return; }
            nRc = quartz::host::copyImage(view, buf, cap, &strErr) ? view.bytes() : QZ_ERR_FAILED;
        });
        return nRc;
    } catch (...) { return QZ_ERR_INTERNAL; }
}

QZ_API void qz_release_result(QzInstance* h, long long run_id) {
    try {
        if (!h) return;
        // 20260913 ZJH 放掉这一条钉着的帧池块。上位机忘了放也不会把池吃光
        //（队列两段都限长），但会白丢结果——所以文档里把它写成必须调
        h->core.queue().release(run_id);
    } catch (...) { /* 释放路径不抛 */ }
}

QZ_API void qz_destroy(QzInstance* h) {
    try {
        if (!h) return;
        h->core.stop();   // 同步等线程退出
        delete h;
    } catch (...) { /* 析构路径不抛 */ }
}

}   // extern "C"
