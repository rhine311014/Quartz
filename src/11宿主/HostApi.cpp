// 20260913 ZJH 导出层：校验参数 → 编组到 Qt 线程 → catch(...) 兜底。
// **异常绝不越过 C ABI 边界**——那是未定义行为。
//
// 20260913 ZJH QUARTZ_HOST_BUILDING 由 CMake 的 target_compile_definitions 下发，**这里不要再 #define**：
// 两处都定义会报 C4005 宏重定义，而本项目零警告是硬闸门。让 CMake 独家掌握它也更对——
// 编进本 DLL 的每个源文件（含 SolutionAssembler.cpp）都要看到同一份定义
#include "quartz_host.h"

#include "HostCore.h"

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

QZ_API void qz_destroy(QzInstance* h) {
    try {
        if (!h) return;
        h->core.stop();   // 同步等线程退出
        delete h;
    } catch (...) { /* 析构路径不抛 */ }
}

}   // extern "C"
