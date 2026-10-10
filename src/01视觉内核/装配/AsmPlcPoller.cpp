// 20261010 ZJH Q1-7 PLC 命令字触发（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）
#include "AsmPlcPoller.h"
#include "AsmPlcCodec.h"      // 地址表与编解码
#include "Logger.h"           // QZ_LOGW：读写失败只记日志
#include <QCoreApplication>
#include <QMutexLocker>
#include <QThread>

namespace quartz::assembly {

namespace {
// 20261010 ZJH 判 NG 的错误码（状态 3）：工艺上的不合格；其余错误码是出错（状态 4）
bool isNgError(AsmErr e) {
    return e == AsmErr::OverRun || e == AsmErr::NotConverged || e == AsmErr::RecheckOutOfTol;
}
}   // namespace

AsmPlcPoller::AsmPlcPoller(AsmTriggerHub* pHub, align::IBvWordIo* pIo, int nBase, int nPollMs)
    : m_pHub(pHub), m_pIo(pIo), m_nBase(nBase), m_nPollMs(nPollMs < 1 ? 1 : nPollMs) {
    // 20261010 ZJH 听中枢的完成：只记下（中枢回调在工位线程上，不许写 PLC），写在轮询线程上做
    if (m_pHub) {
        m_nListener = m_pHub->addListener([this](const AsmCompletion& c) {
            QMutexLocker lock(&m_mutex);
            m_bHaveDone = true;
            m_done = c;
        });
    }
}

AsmPlcPoller::~AsmPlcPoller() {
    stop();                                                  // 20261010 ZJH 先停线程
    if (m_pHub && m_nListener >= 0) m_pHub->removeListener(m_nListener);   // 20261010 ZJH 再摘监听
}

bool AsmPlcPoller::start(QString* pErr) {
    if (m_thread.joinable()) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcPoller", "PLC 命令字轮询已经在跑");
        return false;
    }
    m_bStop.store(false);   // 20261010 ZJH 复位停止旗
    m_thread = std::thread([this] {
        // 20261010 ZJH 轮询：一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try { pollOnce(); }
            catch (...) { QZ_LOGW("Assembly", QStringLiteral("PLC 命令字轮询一拍抛异常（基址 %1）").arg(m_nBase)); }   // i18n: skip（日志）
            QThread::msleep(static_cast<unsigned long>(m_nPollMs));
        }
    });
    return true;
}

void AsmPlcPoller::stop() {
    m_bStop.store(true);                     // 20261010 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261010 ZJH 等线程退出（幂等：第二次不可 join 就跳过）
}

void AsmPlcPoller::finishWith(int nStatus, AsmErr eErr, int nEcho, const AsmCompletion* pResult) {
    // 20261010 ZJH ① 结果块 B+20..32（没有结果写零：上一次的结果不能残留在寄存器里被当成这一次的）
    QVector<quint16> vecRes(13, 0);   // 20261010 ZJH 6 + 6 + 1
    if (pResult) {
        QVector<quint16> w;   // 20261010 ZJH 临时
        QString strEnc;       // 20261010 ZJH 编码失败原因
        bool bEncOk = true;   // 20261010 ZJH 编码成没成
        if (pResult->bHasAxis) {
            bEncOk = encodeAxis(pResult->axisOut, &w, &strEnc) && bEncOk;
            if (bEncOk) for (int i = 0; i < 6; ++i) vecRes[i] = w.at(i);
        }
        if (pResult->bHasDev && bEncOk) {
            bEncOk = encodePose(pResult->poseDev, &w, &strEnc) && bEncOk;
            if (bEncOk) for (int i = 0; i < 6; ++i) vecRes[6 + i] = w.at(i);
        }
        vecRes[12] = static_cast<quint16>(qBound(0, pResult->nLoops, 65535));   // 20261010 ZJH 闭环次数
        // 20261010 ZJH 编不进 32 位（值大得离谱）：不写半套结果，改报计算失败
        if (!bEncOk) {
            vecRes.fill(0);
            nStatus = plcmap::kStatusError;
            eErr = AsmErr::ComputeFailed;
            QZ_LOGW("Assembly", QStringLiteral("结果写不进 PLC：%1").arg(strEnc));   // i18n: skip（日志）
        }
    }
    align::BvIoError e = align::BvIoError::None;   // 20261010 ZJH 失败分类
    QString strMsg;                                 // 20261010 ZJH 原文
    if (!m_pIo->writeWords(m_nBase + plcmap::kAxisOut, vecRes, &e, &strMsg)) QZ_LOGW("Assembly", QStringLiteral("写结果失败：%1").arg(strMsg));   // i18n: skip（日志）
    // 20261010 ZJH ② 错误码与回显 B+11..12
    if (!m_pIo->writeWords(m_nBase + plcmap::kErr, {static_cast<quint16>(eErr), static_cast<quint16>(nEcho)}, &e, &strMsg)) {
        QZ_LOGW("Assembly", QStringLiteral("写错误码失败：%1").arg(strMsg));   // i18n: skip（日志）
    }
    // 20261010 ZJH ③ 状态字最后写：PLC 看到状态变了，结果一定已经齐了
    if (!m_pIo->writeWords(m_nBase + plcmap::kStatus, {static_cast<quint16>(nStatus)}, &e, &strMsg)) {
        QZ_LOGW("Assembly", QStringLiteral("写状态字失败：%1").arg(strMsg));   // i18n: skip（日志）
    }
}

void AsmPlcPoller::pollOnce() {
    if (!m_pIo || !m_pHub) return;   // 20261010 ZJH 没接好：什么都不做
    QVector<quint16> w;                             // 20261010 ZJH B+0..9
    align::BvIoError e = align::BvIoError::None;    // 20261010 ZJH 失败分类
    QString strMsg;                                 // 20261010 ZJH 原文
    // 20261010 ZJH 读不到：这一拍什么都不写（不能凭旧值做判断），下一拍再读
    if (!m_pIo->readWords(m_nBase + plcmap::kCmd, 10, &w, &e, &strMsg) || w.size() < 10) return;
    const int nCmd = w.at(plcmap::kCmd);   // 20261010 ZJH 命令字
    switch (m_phase) {
    case Phase::Idle: {
        if (nCmd == 0) return;   // 20261010 ZJH 没有命令
        m_nEcho = nCmd;          // 20261010 ZJH 要回显的命令字
        AsmAction eAction = AsmAction::None;   // 20261010 ZJH 动作
        if (!actionFromInt(nCmd, &eAction)) {
            finishWith(plcmap::kStatusError, AsmErr::UnknownCommand, nCmd, nullptr);   // 20261010 ZJH 未知命令：4 / 2
            m_phase = Phase::Done;
            return;
        }
        // 20261010 ZJH 先报忙（状态 1、错误码 0、回显）
        if (!m_pIo->writeWords(m_nBase + plcmap::kStatus, {static_cast<quint16>(plcmap::kStatusBusy), 0, static_cast<quint16>(nCmd)}, &e, &strMsg)) {
            QZ_LOGW("Assembly", QStringLiteral("写忙状态失败：%1").arg(strMsg));   // i18n: skip（日志）
            return;   // 20261010 ZJH 连忙都报不出去：这一拍不接，下一拍重来
        }
        AsmRequest req;                                   // 20261010 ZJH 交给中枢的请求
        req.eAction = eAction;
        req.eSource = AsmSource::Plc;
        const int nProduct = w.at(plcmap::kProduct);      // 20261010 ZJH 品种号（1 起，0 = 不换）
        req.nProduct = nProduct > 0 ? nProduct - 1 : -1;
        req.nPartNo = static_cast<quint32>(getI32(w, plcmap::kPartNo));   // 20261010 ZJH 件号（按无符号读）
        { QMutexLocker lock(&m_mutex); m_bHaveDone = false; }   // 20261010 ZJH 清掉上一次的完成
        quint64 nReq = 0;                // 20261010 ZJH 请求号
        AsmErr eErr = AsmErr::None;      // 20261010 ZJH 失败码
        QString strWhy;                  // 20261010 ZJH 失败原因
        if (!m_pHub->fire(req, &nReq, &eErr, &strWhy)) {
            QZ_LOGW("Assembly", QStringLiteral("PLC 命令 %1 没接：%2").arg(nCmd).arg(strWhy));   // i18n: skip（日志）
            finishWith(plcmap::kStatusError, eErr, nCmd, nullptr);   // 20261010 ZJH 忙 / 品种越界 / 配置错：4 / 码
            m_phase = Phase::Done;
            return;
        }
        m_nReqId = nReq;          // 20261010 ZJH 等这一个
        m_phase = Phase::Busy;
        return;
    }
    case Phase::Busy: {
        AsmCompletion c;   // 20261010 ZJH 完成
        {
            QMutexLocker lock(&m_mutex);
            if (!m_bHaveDone || m_done.nReqId != m_nReqId) return;   // 20261010 ZJH 还没完成
            c = m_done;
            m_bHaveDone = false;
        }
        const int nStatus = c.bOk ? plcmap::kStatusOk : (isNgError(c.eErr) ? plcmap::kStatusNg : plcmap::kStatusError);   // 20261010 ZJH 2 / 3 / 4
        finishWith(nStatus, c.bOk ? AsmErr::None : c.eErr, m_nEcho, &c);
        m_phase = Phase::Done;
        return;
    }
    case Phase::Done:
        // 20261010 ZJH 等 PLC 读完清命令字；清了就回空闲（状态、错误码、回显都清 0）
        if (nCmd != 0) return;
        if (m_pIo->writeWords(m_nBase + plcmap::kStatus, {0, 0, 0}, &e, &strMsg)) {
            m_phase = Phase::Idle;
        } else {
            QZ_LOGW("Assembly", QStringLiteral("写空闲状态失败：%1").arg(strMsg));   // i18n: skip（日志）
        }
        return;
    }
}

}   // namespace quartz::assembly
