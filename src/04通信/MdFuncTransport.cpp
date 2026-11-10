// 20261110 ZJH 三菱 MELSEC 数据链接板卡传输实现（做法、错误分类、句柄重开与位软元件的处理见头文件）
#include "MdFuncTransport.h"
#include <QCoreApplication>   // 20261110 ZJH 报错文案的翻译（QCoreApplication::translate）
#include <QVector>            // 20261110 ZJH 非对齐读 M 的中间字缓冲
#include <algorithm>          // 20261110 ZJH std::clamp
#include <chrono>             // 20261110 ZJH 限时等工作线程的结果
#include <condition_variable> // 20261110 ZJH 通道线程与工作线程之间的交接
#include <map>                // 20261110 ZJH （函数表, 通道号）→ 共用句柄
#include <mutex>              // 20261110 ZJH 句柄表、句柄、交接状态各有一把锁
#include <utility>            // 20261110 ZJH std::pair / std::move
#ifdef _WIN32                 // 20261110 ZJH 只有 Windows 有板卡驱动
#  ifndef WIN32_LEAN_AND_MEAN  // 20261110 ZJH 工程已在命令行定义时不重复定义
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX             // 20261110 ZJH 同上：不让 windows.h 的 min / max 宏挡住 std::min / std::max
#    define NOMINMAX
#  endif
#  include <windows.h>        // 20261110 ZJH LoadLibraryExW / GetProcAddress
#endif

namespace quartz::comm {

namespace {

constexpr int     kHeaderSize      = 9;        // 20261110 ZJH 3E 头：副头 2 + 网络 1 + PC 1 + IO 2 + 站 1 + 数据长 2
constexpr int     kRequestMinSize  = 21;       // 20261110 ZJH 成批读写字请求的最短长度：头 9 + 定时器 2 + 指令 2 + 子指令 2 + 首编号 3 + 代码 1 + 点数 2
constexpr quint16 kCmdBatchRead    = 0x0401;   // 20261110 ZJH 指令：成批读
constexpr quint16 kCmdBatchWrite   = 0x1401;   // 20261110 ZJH 指令：成批写
constexpr quint16 kSubCmdWord      = 0x0000;   // 20261110 ZJH 子指令：按字访问
constexpr quint16 kEndUnsupported  = 0xC059;   // 20261110 ZJH 3E 结束代码「指令 / 子指令不支持」：认不出的请求按它拒
constexpr quint16 kEndDevNoRange   = 0x4031;   // 20261110 ZJH 结束代码「软元件编号超范围」：驱动的 -2 换成它
constexpr quint16 kEndDevType      = 0x4030;   // 20261110 ZJH 结束代码「软元件类型不能处理」：驱动的 -3 换成它
constexpr long    kPlcEndCodeMin   = 0x4000;   // 20261110 ZJH 驱动返回的正数从这里起才是 PLC 的结束代码，更小的是网络路由一侧的错
constexpr long    kRcDevNo         = -2;       // 20261110 ZJH 驱动返回码：软元件编号错（11-10 实测）
constexpr long    kRcDevType       = -3;       // 20261110 ZJH 驱动返回码：软元件类型错（11-10 实测）
constexpr long    kRcNetStation    = -16;      // 20261110 ZJH 驱动返回码：网络号 / 站号错（11-10 实测）
constexpr long    kDevM            = 4;        // 20261110 ZJH Mdfunc.h 的 DevM：位软元件，按字访问时首编号须是 8 的倍数
constexpr long    kBitAlign        = 8;        // 20261110 ZJH 驱动对位软元件首编号的对齐要求
constexpr int     kStallCooldownMaxFactor = 6; // 20261110 ZJH 冷却期最多是基数的几倍（缺省基数 10 s → 封顶 60 s）

// 20261110 ZJH 从 nAt 起按小端读 16 位，调用方保证两个字节都在
quint16 readLe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>(static_cast<quint8>(b[nAt]) | (static_cast<quint8>(b[nAt + 1]) << 8));   // 20261110 ZJH 低字节在前
}

// 20261110 ZJH 从 nAt 起按小端读 24 位（3E 的首软元件编号只有三字节）
quint32 readLe24(const QByteArray& b, int nAt) {
    return static_cast<quint32>(static_cast<quint8>(b[nAt]))                // 20261110 ZJH 最低字节
         | (static_cast<quint32>(static_cast<quint8>(b[nAt + 1])) << 8)     // 20261110 ZJH 中间字节
         | (static_cast<quint32>(static_cast<quint8>(b[nAt + 2])) << 16);   // 20261110 ZJH 最高字节
}

// 20261110 ZJH 按小端追加 16 位
void appendLe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>(v & 0xFF));          // 20261110 ZJH 低字节
    p->append(static_cast<char>((v >> 8) & 0xFF));   // 20261110 ZJH 高字节
}

// 20261110 ZJH 拼 3E 应答帧：副头 D0 00，网络号 / PC 号 / IO 号 / 站号照抄请求，数据长 = 结束代码 2 + 数据段。
// 请求不足 7 字节（头都不全）时这五个字节填 0
QByteArray buildResponse(const QByteArray& request, quint16 nEndCode, const QByteArray& data) {
    QByteArray out;                                      // 20261110 ZJH 拼好的应答
    out.reserve(kHeaderSize + 2 + data.size());          // 20261110 ZJH 预留整帧长度
    out.append(static_cast<char>(0xD0));                 // 20261110 ZJH 应答副头第一字节
    out.append(static_cast<char>(0x00));                 // 20261110 ZJH 应答副头第二字节
    out.append(request.size() >= 7 ? request.mid(2, 5) : QByteArray(5, '\0'));   // 20261110 ZJH 网络号 1 + PC 号 1 + IO 号 2 + 站号 1
    appendLe16(&out, static_cast<quint16>(2 + data.size()));   // 20261110 ZJH 应答数据长：结束代码 + 数据段
    appendLe16(&out, nEndCode);                          // 20261110 ZJH 结束代码
    out.append(data);                                    // 20261110 ZJH 数据段（写应答与拒绝应答为空）
    return out;                                          // 20261110 ZJH 交回
}

// 20261110 ZJH 一块板卡的一个通道号在本进程里的共用句柄。几条通道的传输与各自的工作线程都拿着它的 shared_ptr
struct BoardHandle {
    std::mutex       mutex;            // 20261110 ZJH 守护下面全部字段
    const MdFuncApi* pApi = nullptr;   // 20261110 ZJH 这块板卡用的函数表
    int              nChannel = 0;     // 20261110 ZJH 通道号
    long             nPath = 0;        // 20261110 ZJH mdOpen 交回的句柄
    bool             bOpen = false;    // 20261110 ZJH 句柄此刻是否开着
    int              nRefs = 0;        // 20261110 ZJH 还有几个传输挂在上面
    int              nInFlight = 0;    // 20261110 ZJH 此刻有几笔调用正在驱动里
    quint64          nOkCount = 0;     // 20261110 ZJH 累计多少笔调用被驱动正常处理过（判断「句柄是不是好的」）
};

// 20261110 ZJH 句柄表：进程内常驻、故意不析构——被放手的工作线程可能在程序退出阶段才从驱动里返回，
// 那时函数内静态 / 全局对象已经析构，碰它们就是崩（见「放手的线程撞上静态析构」）
struct BoardRegistry {
    std::mutex mutex;                                                              // 20261110 ZJH 守护下面这张表
    std::map<std::pair<const MdFuncApi*, int>, std::shared_ptr<BoardHandle>> map;  // 20261110 ZJH （函数表, 通道号）→ 句柄
};
BoardRegistry& registry() {
    static BoardRegistry* s_pRegistry = new BoardRegistry;   // 20261110 ZJH 只 new 不 delete：交进程退出回收
    return *s_pRegistry;                                     // 20261110 ZJH 交回常驻的那一份
}

// 20261110 ZJH 取（没有就建）这块板卡这个通道号的共用句柄记录
std::shared_ptr<BoardHandle> handleOf(const MdFuncApi* pApi, int nChannel) {
    BoardRegistry& reg = registry();                         // 20261110 ZJH 常驻的句柄表
    std::lock_guard<std::mutex> lock(reg.mutex);             // 20261110 ZJH 几条通道可能同时 open
    std::shared_ptr<BoardHandle>& p = reg.map[{pApi, nChannel}];   // 20261110 ZJH 没有就插一条空指针
    if (!p) {                                                // 20261110 ZJH 第一次用到这个通道号
        p = std::make_shared<BoardHandle>();                 // 20261110 ZJH 新建记录（还没 mdOpen）
        p->pApi = pApi;                                      // 20261110 ZJH 记下函数表
        p->nChannel = nChannel;                              // 20261110 ZJH 记下通道号
    }
    return p;                                                // 20261110 ZJH 交回（记录建了就不删：通道号就那么几个）
}

// 20261110 ZJH 驱动返回码说明「句柄本身是好的」吗：成功、PLC 的结束代码、驱动本地拒掉的参数错都算（驱动正常处理了这一笔）
bool handleHealthy(long nRc) {
    return nRc == 0 || nRc >= kPlcEndCodeMin || nRc == kRcDevNo || nRc == kRcDevType;   // 20261110 ZJH 其余是链路类错
}

// 20261110 ZJH 在共用句柄上做一笔驱动调用：进出各记一次在途数，调用本身不持锁（驱动可能阻塞几秒）。
// 句柄已被关掉（别的通道正在重开）时不调驱动、*pClosed 置真。最后一个使用者已经走了、自己又是最后一笔在途时顺手 mdClose
template <typename Fn>
long callDriver(BoardHandle& h, Fn fn, bool* pClosed) {
    long nPath = 0;                                    // 20261110 ZJH 这一笔用的句柄
    {
        std::lock_guard<std::mutex> lock(h.mutex);     // 20261110 ZJH 读句柄、记在途
        if (!h.bOpen) {                                // 20261110 ZJH 句柄已关：不能拿旧值去调驱动
            *pClosed = true;                           // 20261110 ZJH 告诉调用方
            return 0;                                  // 20261110 ZJH 返回码无意义
        }
        nPath = h.nPath;                               // 20261110 ZJH 取此刻的句柄（重开后会变）
        ++h.nInFlight;                                 // 20261110 ZJH 进驱动
    }
    const long nRc = fn(nPath);                        // 20261110 ZJH 真调驱动（可能阻塞）
    {
        std::lock_guard<std::mutex> lock(h.mutex);     // 20261110 ZJH 出驱动：记账
        --h.nInFlight;                                 // 20261110 ZJH 在途减一
        if (handleHealthy(nRc)) ++h.nOkCount;          // 20261110 ZJH 驱动正常处理了：句柄是好的
        if (h.nRefs == 0 && h.nInFlight == 0 && h.bOpen) {   // 20261110 ZJH 使用者都走了（这一笔是被放手的）：替它们收尾
            h.pApi->mdClose(h.nPath);                  // 20261110 ZJH 关句柄（返回值不看：关不掉也没有别的补救）
            h.bOpen = false;                           // 20261110 ZJH 记为已关
        }
    }
    return nRc;                                        // 20261110 ZJH 交回驱动返回码
}

// 20261110 ZJH 工作线程做完一笔请求的结论。只带数据不带文案：文案要翻译，而被放手的工作线程可能在 QCoreApplication 没了之后才返回
struct ExecResult {
    QByteArray response;              // 20261110 ZJH 备好的 3E 应答帧（成功或拒绝）；链路类错时为空
    long       nRc = 0;               // 20261110 ZJH 链路类错时的驱动返回码
    bool       bLinkError = false;    // 20261110 ZJH 驱动 / 板卡 / 网络路由一侧的错
    bool       bHandleClosed = false; // 20261110 ZJH 句柄已被关掉（别的通道正在重开）
};

// 20261110 ZJH 把一个非 0 的驱动返回码归类进结论：返回真 = 已处理（调用方直接交回 res）
bool classifyError(long nRc, bool bClosed, const QByteArray& request, ExecResult* pRes) {
    if (bClosed) {                                     // 20261110 ZJH 句柄被关：按链路错报，通道随后重连
        pRes->bLinkError = true;                       // 20261110 ZJH 链路类
        pRes->bHandleClosed = true;                    // 20261110 ZJH 文案据此另说一句
        return true;                                   // 20261110 ZJH 已处理
    }
    if (nRc == 0) return false;                        // 20261110 ZJH 成功：没有错可归类
    if (nRc == kRcDevNo || nRc == kRcDevType) {        // 20261110 ZJH 驱动本地拒掉的参数错：换成含义相同的结束代码，不断链
        pRes->response = buildResponse(request, nRc == kRcDevNo ? kEndDevNoRange : kEndDevType, QByteArray());
        return true;                                   // 20261110 ZJH 已处理
    }
    if (nRc >= kPlcEndCodeMin) {                       // 20261110 ZJH PLC 的结束代码：拼拒绝应答交给协议照常报
        // 20261110 ZJH 结束代码只有 16 位：超出的高位丢掉后若成了 0 会被当成成功，改用 0xFFFF 兜住
        const quint16 nEnd = (nRc & 0xFFFF) != 0 ? static_cast<quint16>(nRc & 0xFFFF) : quint16(0xFFFF);
        pRes->response = buildResponse(request, nEnd, QByteArray());
        return true;                                   // 20261110 ZJH 已处理
    }
    pRes->bLinkError = true;                           // 20261110 ZJH 其余负数、小于 0x4000 的正数：链路类错
    pRes->nRc = nRc;                                   // 20261110 ZJH 带上原码
    return true;                                       // 20261110 ZJH 已处理
}

// 20261110 ZJH 执行一笔 3E 请求（在工作线程上）：认帧 → 调驱动 → 备好应答或错误结论
ExecResult executeRequest(BoardHandle& h, const MdFuncTarget& target, const QByteArray& data) {
    ExecResult res;                                    // 20261110 ZJH 交回的结论
    const MdFuncApi* pApi = h.pApi;                    // 20261110 ZJH 这块板卡的函数表
    const long nNet = target.nNetwork;                 // 20261110 ZJH 目标网络号
    const long nSt = target.nStation;                  // 20261110 ZJH 目标站号

    // 20261110 ZJH 认出 3E 成批读写字请求；任何一处不符都按「指令不支持」拒（只能是上层协议对象的 bug，不会是现场问题）
    const bool bShapeOk = data.size() >= kRequestMinSize
                       && static_cast<quint8>(data[0]) == 0x50 && static_cast<quint8>(data[1]) == 0x00   // 20261110 ZJH 请求副头
                       && readLe16(data, 7) == data.size() - kHeaderSize;                                // 20261110 ZJH 数据长与实长相符
    const quint16 nCmd     = bShapeOk ? readLe16(data, 11) : quint16(0);   // 20261110 ZJH 指令
    const quint16 nSubCmd  = bShapeOk ? readLe16(data, 13) : quint16(0);   // 20261110 ZJH 子指令
    const long    nDevNo   = bShapeOk ? static_cast<long>(readLe24(data, 15)) : 0;   // 20261110 ZJH 首软元件编号
    const long    nDevType = bShapeOk ? MdFuncTransport::devTypeOfMcCode(static_cast<quint8>(data[18])) : 0;   // 20261110 ZJH 软元件类型
    const int     nCount   = bShapeOk ? readLe16(data, 19) : 0;            // 20261110 ZJH 点数（字）
    const bool bRead  = bShapeOk && nCmd == kCmdBatchRead  && data.size() == kRequestMinSize;                // 20261110 ZJH 成批读：没有数据段
    const bool bWrite = bShapeOk && nCmd == kCmdBatchWrite && data.size() == kRequestMinSize + nCount * 2;   // 20261110 ZJH 成批写：数据段 = 点数 × 2
    if ((!bRead && !bWrite) || nSubCmd != kSubCmdWord || nDevType == 0 || nCount <= 0) {
        res.response = buildResponse(data, kEndUnsupported, QByteArray());   // 20261110 ZJH 拒绝应答
        return res;                                    // 20261110 ZJH 应答里说不支持
    }

    bool bClosed = false;                              // 20261110 ZJH 句柄是否已被关掉
    const long nShift = nDevType == kDevM ? nDevNo % kBitAlign : 0;   // 20261110 ZJH 位软元件首编号离对齐位置差几位（字软元件恒 0）

    if (bRead) {                                       // 20261110 ZJH ---- 成批读 ----
        // 20261110 ZJH 非对齐的 M：从对齐位置起多读一个字，再整体右移 nShift 位
        const int  nWords = nShift != 0 ? nCount + 1 : nCount;   // 20261110 ZJH 实际向驱动要的字数
        long       nSize = nWords * 2;                 // 20261110 ZJH 驱动按字节数收发
        QByteArray raw(nSize, '\0');                   // 20261110 ZJH 驱动写进来的数据
        const long nRc = callDriver(h, [&](long nPath) {
            return pApi->mdReceiveEx(nPath, nNet, nSt, nDevType, nDevNo - nShift, &nSize, raw.data());   // 20261110 ZJH 从对齐位置读
        }, &bClosed);
        if (classifyError(nRc, bClosed, data, &res)) return res;   // 20261110 ZJH 出错：结论已写好
        // 20261110 ZJH 驱动交回的实读字节数钳到 [0, 缓冲长度]：不信任驱动写回的 *pSize
        const qsizetype nGot = std::clamp<qsizetype>(nSize, 0, raw.size());
        if (nShift == 0) {                             // 20261110 ZJH 对齐：原样交回（协议会核对字数）
            res.response = buildResponse(data, 0, raw.left(nGot));
            return res;                                // 20261110 ZJH 读成功
        }
        if (nGot < raw.size()) {                       // 20261110 ZJH 非对齐却没读够：拼不出完整的字，按编号超范围拒
            res.response = buildResponse(data, kEndDevNoRange, QByteArray());
            return res;                                // 20261110 ZJH 拒绝
        }
        QByteArray out;                                // 20261110 ZJH 移位后的数据段
        out.reserve(nCount * 2);                       // 20261110 ZJH 预留
        for (int i = 0; i < nCount; ++i) {             // 20261110 ZJH 逐字：本字的高位 + 下一字的低位
            const quint32 nLo = readLe16(raw, i * 2);          // 20261110 ZJH 对齐读回的第 i 个字
            const quint32 nHi = readLe16(raw, (i + 1) * 2);    // 20261110 ZJH 第 i + 1 个字
            appendLe16(&out, static_cast<quint16>(((nLo >> nShift) | (nHi << (16 - nShift))) & 0xFFFF));   // 20261110 ZJH 右移拼合
        }
        res.response = buildResponse(data, 0, out);    // 20261110 ZJH 读成功
        return res;
    }

    // 20261110 ZJH ---- 成批写 ----
    const QByteArray payload = data.mid(kRequestMinSize);   // 20261110 ZJH 3E 的数据段就是小端字序列，与驱动要的内存布局相同（x86 小端）
    if (nShift == 0) {                                 // 20261110 ZJH 字软元件或对齐的 M：一次成批写
        long       nSize = nCount * 2;                 // 20261110 ZJH 字节数
        QByteArray buf = payload;                      // 20261110 ZJH 驱动要可写指针：拷一份
        const long nRc = callDriver(h, [&](long nPath) {
            return pApi->mdSendEx(nPath, nNet, nSt, nDevType, nDevNo, &nSize, buf.data());
        }, &bClosed);
        if (classifyError(nRc, bClosed, data, &res)) return res;   // 20261110 ZJH 出错：结论已写好
        res.response = buildResponse(data, 0, QByteArray());       // 20261110 ZJH 写成功：只有结束代码
        return res;
    }

    // 20261110 ZJH 非对齐的 M：把 16 × nCount 位看成一条位流（第 k 位 = 第 k / 16 个字的第 k % 16 位，写到 M(nDevNo + k)）。
    // 头 nHead 位到下一个对齐位置为止，中间 nCount - 1 个整字从对齐位置成批写，尾巴剩 16 - nHead 位；头尾逐位置位 / 复位
    const long nHead = kBitAlign - nShift;             // 20261110 ZJH 头上零散的位数（1–7）
    const long nTotalBits = static_cast<long>(nCount) * 16;   // 20261110 ZJH 位流总长
    const auto bitAt = [&payload](long k) {            // 20261110 ZJH 位流第 k 位的值
        return ((readLe16(payload, static_cast<int>(k / 16) * 2) >> (k % 16)) & 1) != 0;
    };
    const auto writeBit = [&](long k) {                // 20261110 ZJH 把位流第 k 位写到 M(nDevNo + k)，交回驱动返回码
        const bool bOn = bitAt(k);                     // 20261110 ZJH 要写 1 还是 0
        return callDriver(h, [&](long nPath) {
            return bOn ? pApi->mdDevSetEx(nPath, nNet, nSt, nDevType, nDevNo + k)    // 20261110 ZJH 置位
                       : pApi->mdDevRstEx(nPath, nNet, nSt, nDevType, nDevNo + k);   // 20261110 ZJH 复位
        }, &bClosed);
    };
    for (long k = 0; k < nHead; ++k) {                 // 20261110 ZJH 头：逐位
        if (classifyError(writeBit(k), bClosed, data, &res)) return res;   // 20261110 ZJH 出错即停
    }
    if (nCount > 1) {                                  // 20261110 ZJH 中间的整字：从位流第 nHead 位起重新按 16 位切
        QByteArray mid;                                // 20261110 ZJH 重切后的字序列
        mid.reserve((nCount - 1) * 2);                 // 20261110 ZJH 预留
        for (int i = 0; i < nCount - 1; ++i) {         // 20261110 ZJH 逐字
            quint16 nWord = 0;                         // 20261110 ZJH 这一个字
            for (int b = 0; b < 16; ++b) {             // 20261110 ZJH 逐位从位流取
                if (bitAt(nHead + static_cast<long>(i) * 16 + b)) nWord = static_cast<quint16>(nWord | (1u << b));
            }
            appendLe16(&mid, nWord);                   // 20261110 ZJH 追加
        }
        long nSize = static_cast<long>(mid.size());    // 20261110 ZJH 字节数（最多 959 个字，long 放得下）
        const long nRc = callDriver(h, [&](long nPath) {
            return pApi->mdSendEx(nPath, nNet, nSt, nDevType, nDevNo + nHead, &nSize, mid.data());   // 20261110 ZJH 从对齐位置成批写
        }, &bClosed);
        if (classifyError(nRc, bClosed, data, &res)) return res;   // 20261110 ZJH 出错即停
    }
    for (long k = nHead + static_cast<long>(nCount - 1) * 16; k < nTotalBits; ++k) {   // 20261110 ZJH 尾：逐位
        if (classifyError(writeBit(k), bClosed, data, &res)) return res;   // 20261110 ZJH 出错即停
    }
    res.response = buildResponse(data, 0, QByteArray());   // 20261110 ZJH 写成功
    return res;
}

}   // namespace

// 20261110 ZJH 本传输与工作线程共同持有的状态。线程被放手后只剩它自己拿着，返回时安全收尾
struct MdFuncTransport::Shared {
    std::mutex              mutex;               // 20261110 ZJH 守护下面全部字段
    std::condition_variable cv;                  // 20261110 ZJH 来活了 / 做完了 / 该退了
    MdFuncTarget            target;              // 20261110 ZJH 目标站（构造后不变）
    std::shared_ptr<BoardHandle> pHandle;        // 20261110 ZJH 当前挂着的共用句柄（open 时换上）
    bool                    bQuit = false;       // 20261110 ZJH 让工作线程退出
    bool                    bHasJob = false;     // 20261110 ZJH 有一笔请求等着做
    bool                    bBusy = false;       // 20261110 ZJH 工作线程正在驱动里
    QByteArray              job;                 // 20261110 ZJH 等着做的请求帧
    quint64                 nJobSeq = 0;         // 20261110 ZJH 最近交出去的请求的序号
    bool                    bHasResult = false;  // 20261110 ZJH 有结论等着取
    quint64                 nResultSeq = 0;      // 20261110 ZJH 这份结论对应的请求序号（超时后迟到的旧结论据此丢掉）
    ExecResult              result;              // 20261110 ZJH 结论
    quint64                 nLastDoneSeq = 0;    // 20261110 ZJH 最近做完的那一笔的序号（不随取走 / 丢弃清掉：冷却判断要看迟到的那一笔）
    bool                    bLastDoneLinkError = false;   // 20261110 ZJH 最近做完的那一笔是不是链路类错
};

// 20261110 ZJH 系统驱动的函数表：成功加载一次后一直用同一份；失败不缓存（驱动可能稍后装上）
const MdFuncApi* systemMdFuncApi(QString* pErr) {
    static std::mutex s_mutex;             // 20261110 ZJH 守护下面两个静态量
    static MdFuncApi  s_api;               // 20261110 ZJH 加载成功后的函数表（平凡类型，进程退出阶段仍可读）
    static bool       s_bLoaded = false;   // 20261110 ZJH 是否已经加载成功
    std::lock_guard<std::mutex> lock(s_mutex);   // 20261110 ZJH 多条通道可能同时在各自线程里 open
    if (s_bLoaded) return &s_api;          // 20261110 ZJH 已加载：直接交回
#ifdef _WIN32
    // 20261110 ZJH 只许从 System32 加载（驱动安装时把 64 位 MdFunc32.dll 放在那里，11-10 工控机实测）：
    // 缺省搜索顺序先看 exe 目录与当前目录，同名 DLL 放在那里就会被装进来
    HMODULE hDll = ::LoadLibraryExW(L"MdFunc32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!hDll) {   // 20261110 ZJH 没装驱动或装的是 32 位
        const DWORD nWinErr = ::GetLastError();   // 20261110 ZJH 先取错误码：下面拼文案的调用可能把它改掉
        if (pErr) {
            *pErr = QCoreApplication::translate("MdFuncTransport", "加载 MdFunc32.dll 失败（Windows 错误 %1）：这台电脑没装三菱 MELSEC 板卡驱动，或装的不是 64 位")
                        .arg(nWinErr);
        }
        return nullptr;   // 20261110 ZJH 交回空：open 据此失败
    }
    // 20261110 ZJH 取六个入口。从此不 FreeLibrary（见头文件）
    MdFuncApi api;
    api.mdOpen      = reinterpret_cast<decltype(api.mdOpen)>(::GetProcAddress(hDll, "mdOpen"));
    api.mdClose     = reinterpret_cast<decltype(api.mdClose)>(::GetProcAddress(hDll, "mdClose"));
    api.mdReceiveEx = reinterpret_cast<decltype(api.mdReceiveEx)>(::GetProcAddress(hDll, "mdReceiveEx"));
    api.mdSendEx    = reinterpret_cast<decltype(api.mdSendEx)>(::GetProcAddress(hDll, "mdSendEx"));
    api.mdDevSetEx  = reinterpret_cast<decltype(api.mdDevSetEx)>(::GetProcAddress(hDll, "mdDevSetEx"));
    api.mdDevRstEx  = reinterpret_cast<decltype(api.mdDevRstEx)>(::GetProcAddress(hDll, "mdDevRstEx"));
    if (!api.complete()) {   // 20261110 ZJH 版本太老，缺 Ex 系列函数
        if (pErr) *pErr = QCoreApplication::translate("MdFuncTransport", "MdFunc32.dll 缺少 mdReceiveEx / mdSendEx / mdDevSetEx 等入口：板卡驱动版本太老");
        return nullptr;      // 20261110 ZJH 交回空
    }
    s_api = api;             // 20261110 ZJH 记下函数表
    s_bLoaded = true;        // 20261110 ZJH 之后直接用
    return &s_api;           // 20261110 ZJH 交回
#else
    if (pErr) *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡只支持 Windows");   // 20261110 ZJH 其它平台没有驱动
    return nullptr;          // 20261110 ZJH 交回空
#endif
}

// 20261110 ZJH 构造：建共用状态并记下目标；工作线程与通道句柄都等到 open 才要
MdFuncTransport::MdFuncTransport(MdFuncTarget target, const MdFuncApi* pApi)
    : m_target(target), m_pInjectedApi(pApi), m_pShared(std::make_shared<Shared>()) {
    m_pShared->target = target;   // 20261110 ZJH 工作线程按它找目标站
}

// 20261110 ZJH 析构：交还通道引用，收工作线程；线程还卡在驱动里就放手
MdFuncTransport::~MdFuncTransport() {
    close();                      // 20261110 ZJH 交还引用（在途的那一笔返回后由 callDriver 顺手关句柄）
    if (!m_worker.joinable()) return;   // 20261110 ZJH 从没 open 过：没有线程要收
    bool bBusy = false;           // 20261110 ZJH 线程此刻是否在驱动里
    {
        std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 与工作线程交接
        m_pShared->bQuit = true;  // 20261110 ZJH 让它做完手上的就退
        bBusy = m_pShared->bBusy; // 20261110 ZJH 记下此刻的状态
    }
    m_pShared->cv.notify_all();   // 20261110 ZJH 叫醒空等着的线程
    if (bBusy) m_worker.detach(); // 20261110 ZJH 卡在驱动里（可能几秒）：放手，不拖住停机；它只碰自己拿着的共享状态
    else       m_worker.join();   // 20261110 ZJH 空闲：马上就退，等它
}

// 20261110 ZJH MC 3E 软元件代码 → Mdfunc.h 的软元件类型。只映射 MitsubishiMc3e::parseDevice 认得的五种
long MdFuncTransport::devTypeOfMcCode(quint8 nMcCode) {
    switch (nMcCode) {
        case 0xA8: return 13;      // 20261110 ZJH D  数据寄存器 → DevD
        case 0xB4: return 24;      // 20261110 ZJH W  链接寄存器 → DevW
        case 0xAF: return 22;      // 20261110 ZJH R  文件寄存器 → DevR
        case 0x90: return kDevM;   // 20261110 ZJH M  内部继电器 → DevM（按字访问：16 点一个字）
        case 0xB0: return 220;     // 20261110 ZJH ZR 文件寄存器连号 → DevZR
        default:   return 0;       // 20261110 ZJH 其余不认
    }
}

// 20261110 ZJH 工作线程主循环：等活 → 在驱动里做 → 交结论。只碰 pShared（transport 可能已经析构）
void MdFuncTransport::workerLoop(std::shared_ptr<Shared> pShared) {
    std::unique_lock<std::mutex> lock(pShared->mutex);   // 20261110 ZJH 交接状态的锁（等待与做活期间放开）
    while (true) {
        pShared->cv.wait(lock, [&] { return pShared->bQuit || pShared->bHasJob; });   // 20261110 ZJH 等来活或退出
        if (pShared->bQuit) return;                       // 20261110 ZJH 该退了
        const QByteArray request = pShared->job;          // 20261110 ZJH 取走请求
        const quint64 nSeq = pShared->nJobSeq;            // 20261110 ZJH 它的序号
        const std::shared_ptr<BoardHandle> pHandle = pShared->pHandle;   // 20261110 ZJH 此刻挂着的句柄（自己拿一份引用）
        const MdFuncTarget target = pShared->target;      // 20261110 ZJH 目标站
        pShared->bHasJob = false;                         // 20261110 ZJH 活已取走
        pShared->bBusy = true;                            // 20261110 ZJH 进驱动
        lock.unlock();                                    // 20261110 ZJH 做活期间不持锁（可能阻塞几秒）
        ExecResult res;                                   // 20261110 ZJH 结论
        if (pHandle) res = executeRequest(*pHandle, target, request);   // 20261110 ZJH 真做
        else         res.bLinkError = res.bHandleClosed = true;         // 20261110 ZJH 没挂句柄（不该发生）：按链路错
        lock.lock();                                      // 20261110 ZJH 回来交结论
        pShared->bBusy = false;                           // 20261110 ZJH 出驱动
        pShared->nLastDoneSeq = nSeq;                     // 20261110 ZJH 记下做完的是哪一笔
        pShared->bLastDoneLinkError = res.bLinkError;     // 20261110 ZJH 以及它是不是链路类错
        pShared->result = std::move(res);                 // 20261110 ZJH 放下结论
        pShared->nResultSeq = nSeq;                       // 20261110 ZJH 标上是哪一笔的
        pShared->bHasResult = true;                       // 20261110 ZJH 可以取了
        pShared->cv.notify_all();                         // 20261110 ZJH 叫醒等结论的通道线程
    }
}

// 20261110 ZJH 打开：取函数表、挂上共用句柄（没开就 mdOpen；上次因链路错断开且句柄无人证明是好的就真的重开）
bool MdFuncTransport::open(QString* pErr) {
    if (m_bOpen) return true;   // 20261110 ZJH 幂等：上层重连逻辑会无脑调 open
    bool bLateOk = false;       // 20261110 ZJH 卡到超时的那一笔后来是不是被驱动正常做完了
    {
        std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 看工作线程的状态
        // 20261110 ZJH 迟到但正常做完：这条通道只是被同板卡上别人卡住的调用连带拖慢的（驱动把调用排成一队），不是它自己的站有毛病
        bLateOk = m_pShared->nLastDoneSeq == m_pShared->nJobSeq && !m_pShared->bLastDoneLinkError;
        if (m_pShared->bBusy || m_pShared->bHasJob) {         // 20261110 ZJH 上一笔还卡在驱动里：现在连上也发不了请求
            if (pErr) {
                *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1：上一笔调用还没有从驱动返回（网络 %2 站 %3 可能不在线）")
                            .arg(m_target.nChannel).arg(m_target.nNetwork).arg(m_target.nStation);
            }
            return false;       // 20261110 ZJH 打开失败，通道按退避再试
        }
    }
    if (bLateOk) {              // 20261110 ZJH 被连带拖慢的受害者：不冷却
        m_nStallStreak = 0;     // 20261110 ZJH 连续卡住的计数清零
        m_stallTimer.invalidate();   // 20261110 ZJH 不在冷却
    }
    // 20261110 ZJH 冷却期：上一次是卡到超时断开的，没等够就不许再连——连上了上层马上又会发请求，再卡驱动几秒、连累同板卡的别的通道
    if (m_nStallStreak > 0 && m_stallTimer.isValid()) {
        const int nFactor = std::min(1 << std::min(m_nStallStreak - 1, 3), kStallCooldownMaxFactor);   // 20261110 ZJH ×1、×2、×4，封顶 ×6
        const qint64 nCooldownMs = static_cast<qint64>(std::max(0, m_target.nStallCooldownMs)) * nFactor;   // 20261110 ZJH 这一次要等多久
        const qint64 nLeftMs = nCooldownMs - m_stallTimer.elapsed();   // 20261110 ZJH 还差多少
        if (nLeftMs > 0) {                                             // 20261110 ZJH 没等够
            if (pErr) {
                *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1：网络 %2 站 %3 上一笔卡到超时，冷却中，%4 秒后再试")
                            .arg(m_target.nChannel).arg(m_target.nNetwork).arg(m_target.nStation).arg((nLeftMs + 999) / 1000);
            }
            return false;       // 20261110 ZJH 打开失败，不碰驱动；通道按退避再来问
        }
    }
    QString strLoadErr;        // 20261110 ZJH 加载驱动的失败原因
    const MdFuncApi* pApi = m_pInjectedApi ? m_pInjectedApi : systemMdFuncApi(&strLoadErr);   // 20261110 ZJH 用例的假表优先
    if (!pApi || !pApi->complete()) {   // 20261110 ZJH 拿不到可用的函数表
        if (pErr) *pErr = strLoadErr.isEmpty() ? QCoreApplication::translate("MdFuncTransport", "MdFunc 函数表不完整") : strLoadErr;
        return false;           // 20261110 ZJH 打开失败，通道进重连
    }
    const std::shared_ptr<BoardHandle> pHandle = handleOf(pApi, m_target.nChannel);   // 20261110 ZJH 这块板卡这个通道号的共用记录
    {
        std::lock_guard<std::mutex> lock(pHandle->mutex);     // 20261110 ZJH 句柄的状态
        // 20261110 ZJH 真的重开：上次是链路类错断的、句柄还开着、出错之后没有任何一笔成功过、此刻没有调用在驱动里
        if (m_bReopenWanted && pHandle->bOpen && pHandle->nOkCount == m_nOkCountAtError && pHandle->nInFlight == 0) {
            pApi->mdClose(pHandle->nPath);                    // 20261110 ZJH 关掉可疑的句柄
            pHandle->bOpen = false;                           // 20261110 ZJH 记为已关：下面重新 mdOpen
        }
        m_bReopenWanted = false;                              // 20261110 ZJH 这一次的重开意图已处理
        if (!pHandle->bOpen) {                                // 20261110 ZJH 句柄没开（第一次用、都关过了、或刚关掉）
            long nPath = 0;                                   // 20261110 ZJH 驱动交回的句柄
            const short nRc = pApi->mdOpen(static_cast<short>(m_target.nChannel), -1, &nPath);   // 20261110 ZJH 模式固定 -1（手册约定）
            if (nRc != 0) {                                   // 20261110 ZJH 打不开：通道号不对、驱动没起来、板卡没插
                if (pErr) {
                    *pErr = QCoreApplication::translate("MdFuncTransport", "打开 MELSEC 板卡通道 %1 失败：mdOpen 返回 %2")
                                .arg(m_target.nChannel).arg(nRc);
                }
                return false;                                 // 20261110 ZJH 打开失败（共用它的别的通道随后也会各自重连）
            }
            pHandle->nPath = nPath;                           // 20261110 ZJH 记下新句柄：共用者下一笔调用就用它
            pHandle->bOpen = true;                            // 20261110 ZJH 开着
        }
        ++pHandle->nRefs;                                     // 20261110 ZJH 本传输占一份引用
    }
    {
        std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 把句柄交给工作线程，清掉旧结论
        m_pShared->pHandle = pHandle;                         // 20261110 ZJH 之后的请求在它上面做
        m_pShared->bHasResult = false;                        // 20261110 ZJH 新链路，旧应答一定作废
    }
    if (!m_worker.joinable()) {                               // 20261110 ZJH 第一次 open：起工作线程
        m_worker = std::thread(&MdFuncTransport::workerLoop, m_pShared);   // 20261110 ZJH 线程只拿共享状态，不拿 this
    }
    m_bOpen = true;             // 20261110 ZJH 开着
    return true;                // 20261110 ZJH 打开成功（不代表目标站在线：第一笔交换才知道）
}

// 20261110 ZJH 关闭：交还引用；最后一个交还且没有调用在途时才 mdClose
void MdFuncTransport::close() {
    if (!m_bOpen) return;       // 20261110 ZJH 幂等：没开过或已关过
    std::shared_ptr<BoardHandle> pHandle;                     // 20261110 ZJH 本传输挂着的句柄
    {
        std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 与工作线程交接
        pHandle = m_pShared->pHandle;                         // 20261110 ZJH 取出来（工作线程在途的那一笔自己还拿着一份）
        m_pShared->bHasResult = false;                        // 20261110 ZJH 没交出的结论一起丢
    }
    if (pHandle) {
        std::lock_guard<std::mutex> lock(pHandle->mutex);     // 20261110 ZJH 句柄的状态
        if (--pHandle->nRefs <= 0) {                          // 20261110 ZJH 自己是最后一个使用者
            pHandle->nRefs = 0;                               // 20261110 ZJH 防御：不许变负
            if (pHandle->nInFlight == 0 && pHandle->bOpen) {  // 20261110 ZJH 没有调用在驱动里：现在就关
                pHandle->pApi->mdClose(pHandle->nPath);       // 20261110 ZJH 真关句柄（返回值不看）
                pHandle->bOpen = false;                       // 20261110 ZJH 记为已关，下次 open 重新 mdOpen
            }
            // 20261110 ZJH 还有调用在途（被卡住的那一笔）：留给 callDriver 在它返回时关
        }
    }
    m_bOpen = false;            // 20261110 ZJH 关了
}

// 20261110 ZJH 持有通道引用即为开着
bool MdFuncTransport::isOpen() const {
    return m_bOpen;   // 20261110 ZJH 不代表目标站在线
}

// 20261110 ZJH 链路状态：两档
LinkState MdFuncTransport::state() const {
    return m_bOpen ? LinkState::Connected : LinkState::Offline;   // 20261110 ZJH Connecting 由 MasterChannel 给出
}

// 20261110 ZJH 把请求帧交给工作线程，不等它做完
bool MdFuncTransport::writeAll(const QByteArray& data, int, QString* pErr) {
    if (!m_bOpen) {   // 20261110 ZJH 没打开：链路层面的失败
        if (pErr) *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1 未打开").arg(m_target.nChannel);
        return false; // 20261110 ZJH 发不出去
    }
    {
        std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 与工作线程交接
        if (m_pShared->bBusy || m_pShared->bHasJob) {         // 20261110 ZJH 上一笔还没返回（正常不会走到：超时后通道会先断链）
            if (pErr) *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1：上一笔调用还没有从驱动返回").arg(m_target.nChannel);
            return false;                                     // 20261110 ZJH 按链路错报
        }
        m_pShared->job = data;                                // 20261110 ZJH 放下请求
        ++m_pShared->nJobSeq;                                 // 20261110 ZJH 新序号：之前的结论全部作废
        m_pShared->bHasJob = true;                            // 20261110 ZJH 有活了
        m_pShared->bHasResult = false;                        // 20261110 ZJH 一问一答：上一笔没读走的应答作废
    }
    m_pShared->cv.notify_all();   // 20261110 ZJH 叫醒工作线程
    return true;                  // 20261110 ZJH 交出去了
}

// 20261110 ZJH 限时等结论：应答帧追加到 pBuf；到点没返回报读超时；链路类错报失败并记下重开意图
bool MdFuncTransport::readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) {
    if (!pBuf) return false;   // 20261110 ZJH 防御：空指针是编程错误
    if (!m_bOpen) {            // 20261110 ZJH 没打开：通道见 isOpen 为假判 LinkDown
        if (pErr) *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1 未打开").arg(m_target.nChannel);
        return false;          // 20261110 ZJH 读不了
    }
    ExecResult res;            // 20261110 ZJH 取出来的结论
    {
        std::unique_lock<std::mutex> lock(m_pShared->mutex);  // 20261110 ZJH 与工作线程交接
        const quint64 nWant = m_pShared->nJobSeq;             // 20261110 ZJH 要等的是最近那一笔的结论
        const bool bGot = m_pShared->cv.wait_for(lock, std::chrono::milliseconds(std::max(0, nTimeoutMs)), [&] {
            return m_pShared->bHasResult && m_pShared->nResultSeq == nWant;   // 20261110 ZJH 迟到的旧结论不算
        });
        if (!bGot) {                                          // 20261110 ZJH 到点了驱动还没返回（或根本没发请求）
            m_bReopenWanted = true;                           // 20261110 ZJH 卡住也算链路类错：重连时考虑真的重开句柄
            ++m_nStallStreak;                                 // 20261110 ZJH 又卡了一次：冷却期按连续次数加长
            m_stallTimer.start();                             // 20261110 ZJH 冷却从此刻起算
            if (m_pShared->pHandle) {                         // 20261110 ZJH 记下此刻句柄上的成功数（锁序：先交接锁后句柄锁，与别处一致）
                std::lock_guard<std::mutex> lockHandle(m_pShared->pHandle->mutex);
                m_nOkCountAtError = m_pShared->pHandle->nOkCount;
            }
            if (pErr) {
                *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1 访问网络 %2 站 %3：驱动 %4 ms 内没有返回")
                            .arg(m_target.nChannel).arg(m_target.nNetwork).arg(m_target.nStation).arg(nTimeoutMs);
            }
            return false;                                     // 20261110 ZJH 链路仍开着：通道归 Timeout、断链重连
        }
        res = std::move(m_pShared->result);                   // 20261110 ZJH 取走结论
        m_pShared->bHasResult = false;                        // 20261110 ZJH 交出即清
    }
    if (res.bLinkError) {      // 20261110 ZJH 驱动 / 板卡 / 网络路由一侧的错
        // 20261110 ZJH 记下重开意图与此刻句柄上的成功数：重连时据此决定要不要真的 mdClose / mdOpen
        m_bReopenWanted = true;
        std::shared_ptr<BoardHandle> pHandle;                 // 20261110 ZJH 本传输挂着的句柄
        {
            std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 取句柄指针
            pHandle = m_pShared->pHandle;
        }
        if (pHandle) {
            std::lock_guard<std::mutex> lock(pHandle->mutex);     // 20261110 ZJH 读成功数
            m_nOkCountAtError = pHandle->nOkCount;                // 20261110 ZJH 之后有增长 = 句柄是好的
        }
        if (pErr) {
            if (res.bHandleClosed) {                          // 20261110 ZJH 句柄被别的通道关掉重开中
                *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1 的句柄已关闭（同一块板卡上的另一条通道正在重开）").arg(m_target.nChannel);
            } else {                                          // 20261110 ZJH 带原始返回码；实测对上过的码加一句提示（其余不猜）
                const QString strHint = res.nRc == kRcNetStation ? QCoreApplication::translate("MdFuncTransport", "（网络号或站号不对）") : QString();
                *pErr = QCoreApplication::translate("MdFuncTransport", "MELSEC 板卡通道 %1 访问网络 %2 站 %3 失败：MdFunc 返回 %4%5")
                            .arg(m_target.nChannel).arg(m_target.nNetwork).arg(m_target.nStation).arg(res.nRc).arg(strHint);
            }
        }
        return false;          // 20261110 ZJH 链路仍开着：通道归 Timeout、断链重连
    }
    m_nStallStreak = 0;           // 20261110 ZJH 驱动按时返回了一笔（成功或 PLC 拒绝都算）：连续卡住的计数清零
    m_stallTimer.invalidate();    // 20261110 ZJH 不在冷却
    pBuf->append(res.response);   // 20261110 ZJH 追加不清空（ITransport 约定）
    return true;                  // 20261110 ZJH 读到了
}

// 20261110 ZJH 丢掉没被读走的应答
qint64 MdFuncTransport::discardInput() {
    std::lock_guard<std::mutex> lock(m_pShared->mutex);   // 20261110 ZJH 与工作线程交接
    if (!m_pShared->bHasResult) return 0;                 // 20261110 ZJH 没有可丢的
    const qint64 n = m_pShared->result.response.size();   // 20261110 ZJH 要丢的字节数
    m_pShared->bHasResult = false;                        // 20261110 ZJH 丢掉
    return n;                                             // 20261110 ZJH 交回丢了多少
}

}   // namespace quartz::comm
