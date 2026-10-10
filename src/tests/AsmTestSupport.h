#pragma once
// 20261010 ZJH Q1 装配用例的共用夹具（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md）。
// 这一份先放「内存字读写」：装配的 PLC 运动输出与 PLC 命令字触发都只认 align::IBvWordIo，
// 用例用一块内存扮 PLC 的寄存器，写钩子扮 PLC 程序（收到请求就走、到了置到位……），不必起 TCP
#include "IBvWordIo.h"
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QVector>
#include <functional>

namespace quartz::test {

// 20261010 ZJH 内存寄存器：线程安全；写之后同步调写钩子（钩子里可以再读写寄存器，扮 PLC 的即时反应）
class AsmMemoryIo final : public quartz::align::IBvWordIo {
public:
    using WriteHook = std::function<void(AsmMemoryIo& io, int nAddr, const QVector<quint16>& vecWords)>;

    explicit AsmMemoryIo(int nWords = 1024) : m_vec(nWords, 0) {}

    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, quartz::align::BvIoError* pError, QString* pMsg) override {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        ++m_nReads;
        // 20261010 ZJH 故障注入：读失败
        if (m_bFailRead || nAddr < 0 || nAddr + nCount > m_vec.size()) {
            if (pError) *pError = quartz::align::BvIoError::LinkDown;
            if (pMsg) *pMsg = QStringLiteral("内存寄存器读失败");
            return false;
        }
        if (pOut) *pOut = m_vec.mid(nAddr, nCount);   // 20261010 ZJH 拷出
        if (pError) *pError = quartz::align::BvIoError::None;
        return true;
    }

    bool writeWords(int nAddr, const QVector<quint16>& vecWords, quartz::align::BvIoError* pError, QString* pMsg) override {
        WriteHook hook;   // 20261010 ZJH 锁外调钩子（钩子会回头读写寄存器）
        {
            QMutexLocker lock(&m_mutex);
            ++m_nWrites;
            if (m_bFailWrite || nAddr < 0 || nAddr + vecWords.size() > m_vec.size()) {
                if (pError) *pError = quartz::align::BvIoError::LinkDown;
                if (pMsg) *pMsg = QStringLiteral("内存寄存器写失败");
                return false;
            }
            for (int i = 0; i < vecWords.size(); ++i) m_vec[nAddr + i] = vecWords.at(i);   // 20261010 ZJH 写入
            m_lstWriteLog.push_back(qMakePair(nAddr, vecWords));                           // 20261010 ZJH 记写序
            hook = m_hook;
        }
        if (pError) *pError = quartz::align::BvIoError::None;
        if (hook) hook(*this, nAddr, vecWords);   // 20261010 ZJH 扮 PLC 的即时反应
        return true;
    }

    // 20261010 ZJH 用例直接看 / 改寄存器（不触发钩子）
    quint16 peek(int nAddr) { QMutexLocker lock(&m_mutex); return m_vec.value(nAddr); }
    QVector<quint16> peek(int nAddr, int nCount) { QMutexLocker lock(&m_mutex); return m_vec.mid(nAddr, nCount); }
    void poke(int nAddr, const QVector<quint16>& vec) {
        QMutexLocker lock(&m_mutex);
        for (int i = 0; i < vec.size(); ++i) m_vec[nAddr + i] = vec.at(i);
    }
    void setHook(WriteHook hook) { QMutexLocker lock(&m_mutex); m_hook = std::move(hook); }
    void setFailRead(bool b) { QMutexLocker lock(&m_mutex); m_bFailRead = b; }
    void setFailWrite(bool b) { QMutexLocker lock(&m_mutex); m_bFailWrite = b; }
    QList<QPair<int, QVector<quint16>>> writeLog() { QMutexLocker lock(&m_mutex); return m_lstWriteLog; }
    void clearWriteLog() { QMutexLocker lock(&m_mutex); m_lstWriteLog.clear(); }
    int reads() { QMutexLocker lock(&m_mutex); return m_nReads; }

private:
    QMutex                              m_mutex;            // 20261010 ZJH 保护下面全部
    QVector<quint16>                    m_vec;              // 20261010 ZJH 寄存器
    WriteHook                           m_hook;             // 20261010 ZJH 写钩子
    bool                                m_bFailRead = false;
    bool                                m_bFailWrite = false;
    QList<QPair<int, QVector<quint16>>> m_lstWriteLog;      // 20261010 ZJH 写序（验「结果字在状态字之前写」）
    int                                 m_nReads = 0;
    int                                 m_nWrites = 0;
};

}   // namespace quartz::test
