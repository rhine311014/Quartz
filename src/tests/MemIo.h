#pragma once
// 20261018 ZJH Q13e-T2 用例专用的内存 IO 函数表（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R12）。
// 按设备名共享状态：同名的两个句柄看到同一块板子（被测开一个、用例直接改板子上的输入）；输入由用例直接设、输出不回环；
// 可注入读 / 写失败（整块或只一根线）、断开；写出去的每一笔按先后记下（核写序）。只认品牌 "Mem"；假 IO 插件（现场演示用）不动。
// 线程：板子上一把锁，被测的轮询线程与用例线程同时用也安全
#include "IoAbi.h"   // 20261018 ZJH IO 插件函数表

#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace quartz::test {

// 20261018 ZJH 一块内存 IO 板子（按设备名共享）
struct MemIoBoard {
    std::mutex                       mutex;                  // 20261018 ZJH 护下面全部
    int                              nInputs = 16;           // 20261018 ZJH 输入路数
    int                              nOutputs = 16;          // 20261018 ZJH 输出路数
    std::vector<int>                 vecIn = std::vector<int>(16, 0);    // 20261018 ZJH 输入电平（用例设）
    std::vector<int>                 vecOut = std::vector<int>(16, 0);   // 20261018 ZJH 输出电平（被测写）
    bool                             bFailRead = false;      // 20261018 ZJH 注入：所有读都失败
    int                              nFailReadLine = -1;     // 20261018 ZJH 注入：只这根输入读失败（-1 = 不注入）
    bool                             bFailWrite = false;     // 20261018 ZJH 注入：所有写都失败
    int                              nFailWriteLine = -1;    // 20261018 ZJH 注入：只这根输出写失败（-1 = 不注入）
    bool                             bFailOpen = false;      // 20261018 ZJH 注入：打不开
    bool                             bConnected = true;      // 20261018 ZJH isConnected 回什么
    std::vector<std::pair<int, int>> vecWriteLog;            // 20261018 ZJH 写出去的（线号、值），按先后
    int                              nOpenHandles = 0;       // 20261018 ZJH 此刻开着几个句柄（核「常驻 / 关了」）

    // 20261018 ZJH 改路数（输入输出电平清零、写序清空）
    void resize(int nIn, int nOut) {
        std::lock_guard<std::mutex> lock(mutex);
        nInputs = nIn;
        nOutputs = nOut;
        vecIn.assign(static_cast<size_t>(nIn), 0);
        vecOut.assign(static_cast<size_t>(nOut), 0);
        vecWriteLog.clear();
    }
    // 20261018 ZJH 用例设一根输入
    void setInput(int nLine, bool bOn) {
        std::lock_guard<std::mutex> lock(mutex);
        if (nLine >= 0 && nLine < nInputs) vecIn[static_cast<size_t>(nLine)] = bOn ? 1 : 0;
    }
    // 20261018 ZJH 用例读一根输出（越界 = -1）
    int output(int nLine) {
        std::lock_guard<std::mutex> lock(mutex);
        return (nLine >= 0 && nLine < nOutputs) ? vecOut[static_cast<size_t>(nLine)] : -1;
    }
    // 20261018 ZJH 拷一份写序并清空
    std::vector<std::pair<int, int>> takeWriteLog() {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<std::pair<int, int>> vec;
        vec.swap(vecWriteLog);
        return vec;
    }
};

// 20261018 ZJH 按设备名取板子（没有就建一块 16 入 16 出的；进程内终身有效）
inline MemIoBoard& memIoBoard(const std::string& strDevice) {
    static std::mutex s_mutex;                                              // 20261018 ZJH 护登记表
    static std::map<std::string, std::unique_ptr<MemIoBoard>> s_mapBoards;  // 20261018 ZJH 设备名 → 板子（只建不毁：句柄存着指针）
    std::lock_guard<std::mutex> lock(s_mutex);
    std::unique_ptr<MemIoBoard>& p = s_mapBoards[strDevice];
    if (!p) p = std::make_unique<MemIoBoard>();
    return *p;
}

// 20261018 ZJH 把一块板子恢复成初始样子（16 入 16 出、全 0、不注入、写序空）——每条用例开头调，别的用例留下的状态不串
inline MemIoBoard& memIoFresh(const std::string& strDevice, int nIn = 16, int nOut = 16) {
    MemIoBoard& b = memIoBoard(strDevice);
    b.resize(nIn, nOut);
    std::lock_guard<std::mutex> lock(b.mutex);
    b.bFailRead = false;
    b.nFailReadLine = -1;
    b.bFailWrite = false;
    b.nFailWriteLine = -1;
    b.bFailOpen = false;
    b.bConnected = true;
    b.nOpenHandles = 0;   // 20261018 ZJH Q13e 评审 B-M13：句柄计数也清（上一条用例没关的不算到这一条头上）
    return b;
}

namespace memio_detail {

// 20261018 ZJH 句柄：开着时指向一块板子
struct Handle {
    MemIoBoard* pBoard = nullptr;   // 20261018 ZJH 开着的板子（没开 = 空）
};

inline void fail(char* pErr, int nErrBytes, const char* szWhy) { quartzIoCopyStr(pErr, nErrBytes, szWhy); }   // 20261018 ZJH 写失败原因

inline const char* brand() { return "Mem"; }   // 20261018 ZJH 品牌
inline int enumerate(char* pOut, int nOutBytes) {
    quartzIoCopyStr(pOut, nOutBytes, "mem0\nmem1");   // 20261018 ZJH 列两台（名字随便取：任何名字都打得开）
    return 2;
}
inline void* create() { return new Handle; }                      // 20261018 ZJH 建句柄
inline void destroy(void* h) { delete static_cast<Handle*>(h); }   // 20261018 ZJH 毁句柄
inline int open(void* h, const char* szDevice, const QuartzIoHostApi*, char* pErr, int nErrBytes) {
    Handle* p = static_cast<Handle*>(h);
    MemIoBoard& b = memIoBoard(szDevice ? szDevice : "");
    std::lock_guard<std::mutex> lock(b.mutex);
    if (b.bFailOpen) {   // 20261018 ZJH 注入：打不开
        fail(pErr, nErrBytes, "mem open failed");
        return 1;
    }
    if (p->pBoard == &b) return 0;   // 20261018 ZJH 已开着同一块
    p->pBoard = &b;
    ++b.nOpenHandles;
    return 0;
}
inline void close(void* h) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) return;   // 20261018 ZJH 没开
    {
        std::lock_guard<std::mutex> lock(p->pBoard->mutex);
        --p->pBoard->nOpenHandles;
    }
    p->pBoard = nullptr;
}
inline int isConnected(void* h) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) return 0;
    std::lock_guard<std::mutex> lock(p->pBoard->mutex);
    return p->pBoard->bConnected ? 1 : 0;
}
inline int inputCount(void* h) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) return 0;
    std::lock_guard<std::mutex> lock(p->pBoard->mutex);
    return p->pBoard->nInputs;
}
inline int outputCount(void* h) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) return 0;
    std::lock_guard<std::mutex> lock(p->pBoard->mutex);
    return p->pBoard->nOutputs;
}
inline int readInput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) {
        fail(pErr, nErrBytes, "not open");
        return 1;
    }
    MemIoBoard& b = *p->pBoard;
    std::lock_guard<std::mutex> lock(b.mutex);
    if (b.bFailRead || nLine == b.nFailReadLine || !b.bConnected) {   // 20261018 ZJH 注入：读失败 / 断开
        fail(pErr, nErrBytes, "mem read failed");
        return 1;
    }
    if (nLine < 0 || nLine >= b.nInputs) {
        fail(pErr, nErrBytes, "input line out of range");
        return 1;
    }
    if (pValue) *pValue = b.vecIn[static_cast<size_t>(nLine)];
    return 0;
}
inline int writeOutput(void* h, int nLine, int nValue, char* pErr, int nErrBytes) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) {
        fail(pErr, nErrBytes, "not open");
        return 1;
    }
    MemIoBoard& b = *p->pBoard;
    std::lock_guard<std::mutex> lock(b.mutex);
    if (b.bFailWrite || nLine == b.nFailWriteLine || !b.bConnected) {   // 20261018 ZJH 注入：写失败 / 断开
        fail(pErr, nErrBytes, "mem write failed");
        return 1;
    }
    if (nLine < 0 || nLine >= b.nOutputs) {
        fail(pErr, nErrBytes, "output line out of range");
        return 1;
    }
    b.vecOut[static_cast<size_t>(nLine)] = nValue ? 1 : 0;   // 20261018 ZJH 不回环：输入不动
    b.vecWriteLog.emplace_back(nLine, nValue ? 1 : 0);
    return 0;
}
inline int readOutput(void* h, int nLine, int* pValue, char* pErr, int nErrBytes) {
    Handle* p = static_cast<Handle*>(h);
    if (!p->pBoard) {
        fail(pErr, nErrBytes, "not open");
        return 1;
    }
    MemIoBoard& b = *p->pBoard;
    std::lock_guard<std::mutex> lock(b.mutex);
    if (nLine < 0 || nLine >= b.nOutputs) {
        fail(pErr, nErrBytes, "output line out of range");
        return 1;
    }
    if (pValue) *pValue = b.vecOut[static_cast<size_t>(nLine)];
    return 0;
}
// 20261018 ZJH 脉冲：用例不需要真定时，按「置位」记一笔（宽度不管）
inline int pulseOutput(void* h, int nLine, int, char* pErr, int nErrBytes) { return writeOutput(h, nLine, 1, pErr, nErrBytes); }
inline int lightCount(void*) { return 0; }   // 20261018 ZJH 没有光源
inline int noLight(char* pErr, int nErrBytes) {
    fail(pErr, nErrBytes, "no light");
    return 1;
}
inline int setLight(void*, int, int, char* pErr, int nErrBytes) { return noLight(pErr, nErrBytes); }
inline int getLight(void*, int, int*, char* pErr, int nErrBytes) { return noLight(pErr, nErrBytes); }
inline int strobe(void*, int, int, char* pErr, int nErrBytes) { return noLight(pErr, nErrBytes); }

}   // namespace memio_detail

// 20261018 ZJH 函数表（进程内一份）
inline const QuartzIoVTable* memIoVTable() {
    static const QuartzIoVTable s_vt = {
        sizeof(QuartzIoVTable),     memio_detail::brand,       memio_detail::enumerate,  memio_detail::create,
        memio_detail::destroy,      memio_detail::open,        memio_detail::close,      memio_detail::isConnected,
        memio_detail::inputCount,   memio_detail::outputCount, memio_detail::readInput,  memio_detail::writeOutput,
        memio_detail::readOutput,   memio_detail::pulseOutput, memio_detail::lightCount, memio_detail::setLight,
        memio_detail::getLight,     memio_detail::strobe,
    };
    return &s_vt;
}

}   // namespace quartz::test
