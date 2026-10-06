#pragma once
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段）：内存版字读写（IBvWordIo），TestBvLink 的夹具。
//
// 为什么不用 FakePlc：语义层的规格（先清触发、写序、任一帧失败后续不发、MMVA 判定、超时不清触发…）全是「发了哪些帧、按什么顺序」，
// 在内存里同步执行就能逐帧穷举，不受网络时序影响；帧的字节形状另由 TestBvGolden 经真通道逐字节核。
// 它自己维护一片寄存器：写进去再读回来是真往返；每一次读写按先后记进操作日志，用例按日志核帧序。
// 脚本 PLC：onWrite（写落地之后调）/ onRead（读执行之前调）钩子里可以改寄存器，模拟 PLC 收到 MMVA 后走位、到位写指令块。
// 故障注入：第 N 次操作（读写一起从 0 数）按指定分类失败；或从第 N 次起全部失败（拔线）。
#include "IBvWordIo.h"
#include <QString>
#include <QVector>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace quartz::test {

class BvMemoryIo final : public quartz::align::IBvWordIo {
public:
    // 20261005 ZJH 一次操作的记录
    struct Op {
        bool bWrite = false;          // 20261005 ZJH true 写 / false 读
        int nAddr = 0;                // 20261005 ZJH 起址
        int nCount = 0;               // 20261005 ZJH 字数
        QVector<quint16> vecWords;    // 20261005 ZJH 写：写的字；读：读回的字（失败时为空）
        bool bOk = true;              // 20261005 ZJH 这次操作成没成
        bool bOpenLink = false;       // 20261005 ZJH 评审 R3：这一笔读是否允许被拒后补发开链路（readWordsOpenLinkOnReject）
    };
    using WriteHook = std::function<void(BvMemoryIo& io, int nAddr, const QVector<quint16>& vecWords)>;   // 20261005 ZJH 写后钩子
    using ReadHook = std::function<void(BvMemoryIo& io, int nAddr, int nCount)>;                          // 20261005 ZJH 读前钩子

    explicit BvMemoryIo(int nRegisters = 8192) : m_vecReg(static_cast<std::size_t>(nRegisters), 0) {}   // 20261005 ZJH 寄存器全 0

    // 20261005 ZJH 评审 R3：允许开链路的读——内存版没有链路，读法相同，只在日志里打个标记，用例据此核「只有轮询读才允许」
    bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError,
                                   QString* pMsg) override {
        const bool bOk = readWords(nAddr, nCount, pOut, pError, pMsg);   // 20261005 ZJH 同一套读
        if (!m_vecOps.empty()) m_vecOps.back().bOpenLink = true;         // 20261005 ZJH 标记刚记下的那一笔
        return bOk;
    }
    // 20261005 ZJH 评审 R1/R2：心跳要求重开链路——内存版只计数
    void reopenIfFaulted() override { ++m_nReopenCalls; }

    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError, QString* pMsg) override {
        const int nIndex = static_cast<int>(m_vecOps.size());   // 20261005 ZJH 本次是第几次操作
        // 20261005 ZJH 读前钩子（脚本 PLC 在这里决定「这一读看到什么」）
        if (m_fnRead) {
            m_fnRead(*this, nAddr, nCount);
        }
        Op op;               // 20261005 ZJH 记录
        op.bWrite = false;   // 20261005 ZJH 读
        op.nAddr = nAddr;    // 20261005 ZJH 起址
        op.nCount = nCount;  // 20261005 ZJH 字数
        const quartz::align::BvIoError eFail = failureAt(nIndex);   // 20261005 ZJH 注入的故障
        // 20261005 ZJH 注入失败或越界
        if (eFail != quartz::align::BvIoError::None || !inRange(nAddr, nCount)) {
            op.bOk = false;   // 20261005 ZJH 失败
            m_vecOps.push_back(op);
            setErr(pError, pMsg, eFail != quartz::align::BvIoError::None ? eFail : quartz::align::BvIoError::Encode);
            return false;
        }
        // 20261005 ZJH 字数非 nCount 的应答（测 BadReply）
        int nReturn = nCount;   // 20261005 ZJH 实际返回几个字
        if (m_nShortReadAt == nIndex) {
            nReturn = nCount - 1;   // 20261005 ZJH 少一个
        }
        op.vecWords = peekWords(nAddr, nReturn);   // 20261005 ZJH 读
        m_vecOps.push_back(op);
        // 20261005 ZJH 输出
        if (pOut != nullptr) {
            *pOut = op.vecWords;
        }
        setErr(pError, pMsg, quartz::align::BvIoError::None);
        return true;
    }

    bool writeWords(int nAddr, const QVector<quint16>& vecWords, quartz::align::BvIoError* pError, QString* pMsg) override {
        const int nIndex = static_cast<int>(m_vecOps.size());   // 20261005 ZJH 本次是第几次操作
        Op op;                                                  // 20261005 ZJH 记录
        op.bWrite = true;                                       // 20261005 ZJH 写
        op.nAddr = nAddr;                                       // 20261005 ZJH 起址
        op.nCount = static_cast<int>(vecWords.size());          // 20261005 ZJH 字数
        op.vecWords = vecWords;                                 // 20261005 ZJH 内容（失败也记下想写什么）
        const quartz::align::BvIoError eFail = failureAt(nIndex);   // 20261005 ZJH 注入的故障
        // 20261005 ZJH 注入失败或越界：不落地
        if (eFail != quartz::align::BvIoError::None || !inRange(nAddr, op.nCount)) {
            op.bOk = false;
            m_vecOps.push_back(op);
            setErr(pError, pMsg, eFail != quartz::align::BvIoError::None ? eFail : quartz::align::BvIoError::Encode);
            return false;
        }
        pokeWords(nAddr, vecWords);   // 20261005 ZJH 落地
        m_vecOps.push_back(op);
        // 20261005 ZJH 写后钩子（脚本 PLC：看到 B+50=1 且 B+52=MMVA 就安排到位）
        if (m_fnWrite) {
            m_fnWrite(*this, nAddr, vecWords);
        }
        setErr(pError, pMsg, quartz::align::BvIoError::None);
        return true;
    }

    // ---- 故障注入 ----
    void failOp(int nOpIndex, quartz::align::BvIoError eError) { m_mapFail[nOpIndex] = eError; }   // 20261005 ZJH 第 N 次失败
    void failAllFrom(int nOpIndex, quartz::align::BvIoError eError) {                               // 20261005 ZJH 从第 N 次起全失败
        m_nFailFrom = nOpIndex;
        m_eFailFrom = eError;
    }
    void shortReadAt(int nOpIndex) { m_nShortReadAt = nOpIndex; }   // 20261005 ZJH 第 N 次读少回一个字
    void clearFaults() {                                            // 20261005 ZJH 清掉全部故障
        m_mapFail.clear();
        m_nFailFrom = -1;
        m_nShortReadAt = -1;
    }

    // ---- 脚本 PLC ----
    void setWriteHook(WriteHook fn) { m_fnWrite = std::move(fn); }   // 20261005 ZJH 写后钩子
    void setReadHook(ReadHook fn) { m_fnRead = std::move(fn); }      // 20261005 ZJH 读前钩子

    // ---- 寄存器 ----
    void pokeWords(int nAddr, const QVector<quint16>& vecWords) {
        // 20261005 ZJH 逐字写（越界的丢弃）
        for (qsizetype i = 0; i < vecWords.size(); ++i) {
            const std::size_t n = static_cast<std::size_t>(nAddr) + static_cast<std::size_t>(i);
            if (n < m_vecReg.size()) {
                m_vecReg[n] = vecWords[i];
            }
        }
    }
    // 20261005 ZJH 按双字写（低字在前）
    void pokeDwords(int nAddr, const std::vector<std::int32_t>& vecValues) {
        QVector<quint16> vec;
        for (std::int32_t v : vecValues) {
            const std::uint32_t u = static_cast<std::uint32_t>(v);
            vec.push_back(static_cast<quint16>(u & 0xFFFFu));
            vec.push_back(static_cast<quint16>(u >> 16));
        }
        pokeWords(nAddr, vec);
    }
    QVector<quint16> peekWords(int nAddr, int nCount) const {
        QVector<quint16> vec;
        for (int i = 0; i < nCount; ++i) {
            const std::size_t n = static_cast<std::size_t>(nAddr) + static_cast<std::size_t>(i);
            vec.push_back(n < m_vecReg.size() ? m_vecReg[n] : 0);
        }
        return vec;
    }
    // 20261005 ZJH 按双字读（低字在前）
    std::vector<std::int32_t> peekDwords(int nAddr, int nCount) const {
        std::vector<std::int32_t> vec;
        const QVector<quint16> w = peekWords(nAddr, 2 * nCount);
        for (int i = 0; i < nCount; ++i) {
            const std::uint32_t u = static_cast<std::uint32_t>(w[2 * i]) | (static_cast<std::uint32_t>(w[2 * i + 1]) << 16);
            vec.push_back(static_cast<std::int32_t>(u));
        }
        return vec;
    }

    // ---- 观测 ----
    const std::vector<Op>& ops() const { return m_vecOps; }   // 20261005 ZJH 全部操作
    std::vector<Op> writes() const {                          // 20261005 ZJH 只看写
        std::vector<Op> vec;
        for (const Op& op : m_vecOps) {
            if (op.bWrite) vec.push_back(op);
        }
        return vec;
    }
    int readCount() const {   // 20261005 ZJH 读了几次
        int n = 0;
        for (const Op& op : m_vecOps) {
            if (!op.bWrite) ++n;
        }
        return n;
    }
    void clearOps() { m_vecOps.clear(); }   // 20261005 ZJH 清日志（故障下标也从 0 重新数）
    int reopenCalls() const { return m_nReopenCalls; }   // 20261005 ZJH 心跳要求重开了几次

private:
    bool inRange(int nAddr, int nCount) const {
        return nAddr >= 0 && nCount >= 0 && static_cast<std::size_t>(nAddr) + static_cast<std::size_t>(nCount) <= m_vecReg.size();
    }
    quartz::align::BvIoError failureAt(int nIndex) const {
        const auto it = m_mapFail.find(nIndex);
        if (it != m_mapFail.end()) return it->second;
        if (m_nFailFrom >= 0 && nIndex >= m_nFailFrom) return m_eFailFrom;
        return quartz::align::BvIoError::None;
    }
    static void setErr(quartz::align::BvIoError* pError, QString* pMsg, quartz::align::BvIoError e) {
        if (pError != nullptr) *pError = e;
        if (pMsg != nullptr && e != quartz::align::BvIoError::None) *pMsg = QString::fromLatin1(quartz::align::bvIoErrorName(e));
    }

    std::vector<quint16> m_vecReg;                         // 20261005 ZJH 寄存器
    std::vector<Op> m_vecOps;                              // 20261005 ZJH 操作日志
    std::map<int, quartz::align::BvIoError> m_mapFail;     // 20261005 ZJH 第 N 次失败表
    int m_nFailFrom = -1;                                  // 20261005 ZJH 从第 N 次起全失败；−1 = 不
    quartz::align::BvIoError m_eFailFrom = quartz::align::BvIoError::LinkDown;   // 20261005 ZJH 全失败的分类
    int m_nShortReadAt = -1;                               // 20261005 ZJH 第 N 次读少回一个字；−1 = 不
    WriteHook m_fnWrite;                                   // 20261005 ZJH 写后钩子
    ReadHook m_fnRead;                                     // 20261005 ZJH 读前钩子
    int m_nReopenCalls = 0;                                // 20261005 ZJH reopenIfFaulted 被调了几次
};

}  // namespace quartz::test
