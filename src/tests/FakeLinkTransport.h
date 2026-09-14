#pragma once
// 20260913 ZJH HC6 主从的传输替身，与 `FakePlc` 同款定位：一处写好，所有碰链路的用例共用。
//
// 为什么不是真 socket：真 socket 上**最难在用例里造出来的两种情形，恰恰是产线上最常发生的**
// ——「连不上」与「写一半断了」。替身两行就能注入，而且不占端口、不靠时序、不会偶发红灯。
#include "LinkSession.h"
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <memory>

namespace quartz::link::test {

// 20260913 ZJH 一条「线」，两端各读各的收件箱：A 写进 toB，B 写进 toA
struct FakeWire {
    QByteArray toA, toB;
    bool bBreakOnWrite = false;   // 注入「写一半断了」
};

class FakeTransport : public ILinkTransport {
public:
    // 20260913 ZJH nOpenFailures 记在**传输**上而不是线上：线是两端共用的，
    // 记在线上的话「主机前三次连不上」会把从机那一次 open 也吃掉一格
    FakeTransport(FakeWire* pWire, bool bSideA, int nOpenFailures = 0)
        : m_pWire(pWire), m_bSideA(bSideA), m_nOpenFailures(nOpenFailures) {}
    bool open(QString* pErr) override {
        if (m_nOpenFailures > 0) {
            --m_nOpenFailures;
            if (pErr) *pErr = QStringLiteral("模拟连不上");
            return false;
        }
        m_bOpen = true;
        return true;
    }
    void close() override { m_bOpen = false; }
    bool isOpen() const override { return m_bOpen; }
    bool writeAll(const QByteArray& data, QString* pErr) override {
        if (!m_bOpen) { if (pErr) *pErr = QStringLiteral("未连接"); return false; }
        if (m_pWire->bBreakOnWrite) { m_bOpen = false; if (pErr) *pErr = QStringLiteral("模拟断线"); return false; }
        (m_bSideA ? m_pWire->toB : m_pWire->toA).append(data);
        return true;
    }
    bool readAvailable(QByteArray* pBuf, QString* pErr) override {
        if (!m_bOpen) { if (pErr) *pErr = QStringLiteral("未连接"); return false; }
        QByteArray& src = m_bSideA ? m_pWire->toA : m_pWire->toB;
        pBuf->append(src);
        src.clear();
        return true;
    }
private:
    FakeWire* m_pWire;
    bool m_bSideA;
    int  m_nOpenFailures = 0;
    bool m_bOpen = false;
};

inline LinkSession::Config masterCfg(const QString& strPw = QString()) {
    LinkSession::Config c;
    c.bIsMaster = true;
    c.hello.nProtocolVersion = 1;
    c.hello.strSoftwareVersion = QStringLiteral("0.9.3");
    c.hello.strHalconVersion = QStringLiteral("26.5");
    c.hello.strPassword = strPw;
    return c;
}

inline LinkSession::Config slaveCfg(const QString& strPw = QString(), const QStringList& lstTools = {}) {
    LinkSession::Config c = masterCfg(strPw);
    c.bIsMaster = false;
    c.lstLocalTools = lstTools;
    return c;
}

// 20260913 ZJH 把两端各推一次，直到不再有字节在飞（握手是几个来回，一次 poll 推不完）
inline void pump(LinkSession* pA, LinkSession* pB, qint64 nNowUs, int nRounds = 6) {
    for (int i = 0; i < nRounds; ++i) { pA->poll(nNowUs); pB->poll(nNowUs); }
}

}
