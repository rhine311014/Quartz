// 20261010 ZJH Q1-7 PLC 命令字触发（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5）
#include "AsmPlcPoller.h"
#include "AsmPlcCodec.h"      // 地址表与编解码
#include "Logger.h"           // QZ_LOGW：读写失败只记日志
#include <QCoreApplication>
#include <QMutexLocker>
#include <QThread>

namespace quartz::assembly {

// 20261010 ZJH 判 NG 的错误码（状态 3）：工艺上的不合格；其余错误码是出错（状态 4）。
// 20261011 ZJH Q2a 评审 I4：卡槽判 NG（15）是工件不合格，也回 3——PLC 据此剔料，而不是当视觉故障去重拍 / 报警。
// 20261018 ZJH Q13e-T4：判据挪到 AsmTypes 的 asmIsNgError（数字 I/O 写 NG 线用同一份）

// 20261014 ZJH Q11a 评审 A-M6 单笔最多读写的字数（组合根核通道上限）
int AsmPlcPoller::requestWords() {
    return plcmap::kLoops + 1 - plcmap::kAxisOut;   // 20261014 ZJH 回复：目标轴位、偏差 / 残差、闭环次数（B+20..32）一笔写
}

// 20261031 ZJH 构造：记下中枢、字读写、基址、周期与实轴根数，登记中枢完成的监听
AsmPlcPoller::AsmPlcPoller(AsmTriggerHub* pHub, vision::IWordIo* pIo, int nBase, int nPollMs, int nStageAxes)
    : m_pHub(pHub), m_pIo(pIo), m_nBase(nBase), m_nPollMs(nPollMs < 1 ? 1 : nPollMs), m_nStageAxes(nStageAxes == 4 ? 4 : 3) {
    // 20261010 ZJH 听中枢的完成：只记下（中枢回调在工位线程上，不许写 PLC），写在轮询线程上做
    if (m_pHub) {
        m_nListener = m_pHub->addListener([this](const AsmCompletion& c) {  // 20261031 ZJH 登记监听，留下登记号供析构摘掉
            // 20261012 ZJH Q9a 评审 A-I7：只收 PLC 命令字的那一单（中枢上只有本轮询器发「PLC」来源）。别的来源的完成会把「最后一次」冲掉，
            // 本单就再也认不出、轮询器一直卡在「忙」
            if (c.req.eSource != AsmSource::Plc) return;
            QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录由轮询线程与本回调共用，持锁写
            m_bHaveDone = true;           // 20261031 ZJH 标记有一单完成还没写回 PLC
            m_done = c;                   // 20261031 ZJH 存下这一次完成
        });
    }
}

// 20261031 ZJH 析构：先停线程（动作在跑时照规矩写回），再摘中枢监听
AsmPlcPoller::~AsmPlcPoller() {
    stop();                                                  // 20261010 ZJH 先停线程
    if (m_pHub && m_nListener >= 0) m_pHub->removeListener(m_nListener);   // 20261010 ZJH 再摘监听
}

// 20261031 ZJH 起轮询线程：已在跑返回假
bool AsmPlcPoller::start(QString* pErr) {
    if (m_thread.joinable()) {  // 20261031 ZJH 线程已在跑
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcPoller", "PLC 命令字轮询已经在跑");  // 20261031 ZJH 原因：已经在跑
        return false;          // 20261031 ZJH 不重复起
    }
    m_bStop.store(false);      // 20261010 ZJH 复位停止旗
    m_bQuiesce.store(false);   // 20261010 ZJH 评审 I1：重新接命令
    m_phase = Phase::Init;     // 20261010 ZJH 评审 I1：第一拍先看命令字是不是 0（线程还没起，这里独占）
    m_thread = std::thread([this] {  // 20261031 ZJH 起线程：按周期走状态机，直到停止旗
        // 20261010 ZJH 轮询：一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try { pollOnce(); }      // 20261031 ZJH 走一拍状态机
            catch (...) { QZ_LOGW("Assembly", QStringLiteral("PLC 命令字轮询一拍抛异常（基址 %1）").arg(m_nBase)); }   // i18n: skip（日志）
            QThread::msleep(static_cast<unsigned long>(m_nPollMs));  // 20261031 ZJH 隔一个轮询周期
        }
    });
    return true;  // 20261031 ZJH 起成
}

// 20261031 ZJH 停轮询：等线程退出，动作还在跑就把那一单收尾写回 PLC（空闲或已回复不写）
void AsmPlcPoller::stop() {
    m_bStop.store(true);                     // 20261010 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261010 ZJH 等线程退出（幂等：第二次不可 join 就跳过）
    // 20261010 ZJH 评审 I1：线程已停（或从没起过：用例同步调 pollOnce），这里独占状态机。动作在跑时不能一走了之——
    // PLC 会一直看着状态 1 等下去：中枢已回了完成就照常写回；还没回（卡住 / 没等到）就回 4 / 中止。写完转 Done，再 stop 不重写
    if (m_phase != Phase::Busy || !m_pIo) return;   // 20261010 ZJH 空闲 / 已回复：什么都不写
    AsmCompletion c;      // 20261010 ZJH 中枢的完成
    bool bHave = false;   // 20261010 ZJH 有没有
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录要持锁取
        if (m_bHaveDone && m_done.nReqId == m_nReqId) {  // 20261031 ZJH 中枢已回完成且正是在等的那一单
            c = m_done;               // 20261031 ZJH 取出这一次完成
            bHave = true;             // 20261031 ZJH 有完成可写回
            m_bHaveDone = false;      // 20261031 ZJH 取走了：清掉标记
        }
    }
    if (bHave) {              // 20261031 ZJH 有完成：照常写回
        writeCompletion(c);   // 20261010 ZJH 照常写回
    } else {                  // 20261031 ZJH 没完成：只能按中止回
        QZ_LOGW("Assembly", QStringLiteral("停 PLC 轮询时命令 %1 还没收尾：回 4 / 中止（基址 %2）").arg(m_nEcho).arg(m_nBase));   // i18n: skip（日志）
        finishWith(plcmap::kStatusError, AsmErr::Aborted, m_nEcho, nullptr);  // 20261031 ZJH 回 4 / 中止，并回显命令字
    }
    m_phase = Phase::Done;   // 20261010 ZJH 已回复
}

// 20261031 ZJH 拆工位第一步：不再接新命令
void AsmPlcPoller::quiesce() {
    m_bQuiesce.store(true);   // 20261010 ZJH 评审 I1：轮询线程下一拍起不接新命令
}

// 20261031 ZJH 按中枢的完成写回：成功 2、判 NG 3、出错 4
void AsmPlcPoller::writeCompletion(const AsmCompletion& c) {
    const int nStatus = c.bOk ? plcmap::kStatusOk : (asmIsNgError(c.eErr) ? plcmap::kStatusNg : plcmap::kStatusError);   // 20261010 ZJH 2 / 3 / 4
    finishWith(nStatus, c.bOk ? AsmErr::None : c.eErr, m_nEcho, &c);  // 20261031 ZJH 失败时带错误码，成功错误码写 0
}

// 20261031 ZJH 写回 PLC：先结果块、再第 4 根、再错误码与回显，状态字最后写
void AsmPlcPoller::finishWith(int nStatus, AsmErr eErr, int nEcho, const AsmCompletion* pResult) {
    // 20261010 ZJH ① 结果块 B+20..32（没有结果写零：上一次的结果不能残留在寄存器里被当成这一次的）
    QVector<quint16> vecRes(13, 0);   // 20261010 ZJH 6 + 6 + 1
    QVector<quint16> vec4(2, 0);      // 20261012 ZJH Q4 评审 B-10：第 4 根实轴的两个字（四轴时写 B+50..51）
    if (pResult) {            // 20261031 ZJH 有结果才编结果块，没结果整块写零
        QVector<quint16> w;   // 20261010 ZJH 临时
        QString strEnc;       // 20261010 ZJH 编码失败原因
        bool bEncOk = true;   // 20261010 ZJH 编码成没成
        // 20261011 ZJH Q4-T4 有实轴就写实轴（UVW 的 X1 / X2 / Y …；XYθ 时实轴 = 虚拟轴，数值不变）；没有才写虚拟 A
        if (pResult->bHasStageAxes && pResult->stageAxes.nCount >= 3) {
            const align::AxisVec& a = pResult->stageAxes;   // 20261011 ZJH 前三根占 X / Y / D 的字
            bEncOk = encodeAxis(align::Axis3{a.arrV[0], a.arrV[1], a.arrV[2]}, &w, &strEnc, m_nIntExp) && bEncOk;  // 20261031 ZJH 前三根实轴编成六个字
            if (bEncOk) for (int i = 0; i < 6; ++i) vecRes[i] = w.at(i);  // 20261031 ZJH 编成了才填进结果块前六个字
        } else if (pResult->bHasAxis) {                     // 20261031 ZJH 没有实轴：写虚拟轴位 A
            bEncOk = encodeAxis(pResult->axisOut, &w, &strEnc, m_nIntExp) && bEncOk;  // 20261031 ZJH 虚拟轴位编成六个字
            if (bEncOk) for (int i = 0; i < 6; ++i) vecRes[i] = w.at(i);   // 20261031 ZJH 编成了才填进结果块前六个字
        }
        // 20261012 ZJH Q4 评审 B-10：第 4 根与前三根同一口径——编不进 32 位就整块清零、改报计算失败（原来静默写 0 还回 OK）
        if (bEncOk && m_nStageAxes == 4 && pResult->bHasStageAxes && pResult->stageAxes.nCount == 4) {
            qint32 n4 = 0;   // 20261012 ZJH × 1000 的整数
            if (scaleToInt(pResult->stageAxes.arrV[3], &n4, m_nIntExp)) {  // 20261031 ZJH 第 4 根整数化成功
                putI32(&vec4, 0, n4);  // 20261031 ZJH 按低字在前写进两个字
            } else {                   // 20261031 ZJH 第 4 根编不进 32 位
                bEncOk = false;        // 20261031 ZJH 记为编码失败，下面整块清零
                strEnc = QStringLiteral("第 4 根实轴 %1 编不进 32 位").arg(pResult->stageAxes.arrV[3]);   // i18n: skip（日志）
            }
        }
        if (pResult->bHasDev && bEncOk) {  // 20261031 ZJH 有偏差且前面都编成：写偏差
            bEncOk = encodePose(pResult->poseDev, &w, &strEnc, m_nIntExp) && bEncOk;       // 20261031 ZJH 偏差 / 残差编成六个字
            if (bEncOk) for (int i = 0; i < 6; ++i) vecRes[6 + i] = w.at(i);    // 20261031 ZJH 编成了才填进结果块第 6 到 11 个字
        }
        vecRes[12] = static_cast<quint16>(qBound(0, pResult->nLoops, 65535));   // 20261010 ZJH 闭环次数
        // 20261010 ZJH 编不进 32 位（值大得离谱）：不写半套结果，改报计算失败
        if (!bEncOk) {
            vecRes.fill(0);  // 20261031 ZJH 结果块整块清零
            vec4.fill(0);   // 20261012 ZJH 第 4 根一起清
            nStatus = plcmap::kStatusError;  // 20261031 ZJH 状态改成出错
            eErr = AsmErr::ComputeFailed;    // 20261031 ZJH 错误码改成计算失败
            QZ_LOGW("Assembly", QStringLiteral("结果写不进 PLC：%1").arg(strEnc));   // i18n: skip（日志）
        }
    }
    vision::WordIoError e = vision::WordIoError::None;   // 20261010 ZJH 失败分类
    QString strMsg;                                 // 20261010 ZJH 原文
    if (!m_pIo->writeWords(m_nBase + plcmap::kAxisOut, vecRes, &e, &strMsg)) QZ_LOGW("Assembly", QStringLiteral("写结果失败：%1").arg(strMsg));   // i18n: skip（日志）
    // 20261011 ZJH Q4-T4 四轴 UVW：第 4 根实轴写 B+50..51（在状态字之前；没结果、编不进时写零——上一单的不能留着被当成这一单的）
    if (m_nStageAxes == 4) {
        if (nStatus == plcmap::kStatusError) vec4.fill(0);   // 20261011 ZJH 失败的回复不带第 4 根（同 Q4-T4 口径）
        if (!m_pIo->writeWords(m_nBase + plcmap::kAxisOut4, vec4, &e, &strMsg)) QZ_LOGW("Assembly", QStringLiteral("写第 4 根实轴失败：%1").arg(strMsg));   // i18n: skip（日志）
    }
    // 20261010 ZJH ② 错误码与回显 B+11..12
    if (!m_pIo->writeWords(m_nBase + plcmap::kErr, {static_cast<quint16>(eErr), static_cast<quint16>(nEcho)}, &e, &strMsg)) {
        QZ_LOGW("Assembly", QStringLiteral("写错误码失败：%1").arg(strMsg));   // i18n: skip（日志）
    }
    // 20261010 ZJH ③ 状态字最后写：PLC 看到状态变了，结果一定已经齐了
    if (!m_pIo->writeWords(m_nBase + plcmap::kStatus, {static_cast<quint16>(nStatus)}, &e, &strMsg)) {
        QZ_LOGW("Assembly", QStringLiteral("写状态字失败：%1").arg(strMsg));   // i18n: skip（日志）
    }
}

// 20261031 ZJH 走一拍状态机：读命令区，按阶段决定接命令、等完成、写回或回空闲
void AsmPlcPoller::pollOnce() {
    if (!m_pIo || !m_pHub) return;   // 20261010 ZJH 没接好：什么都不做
    QVector<quint16> w;                             // 20261010 ZJH B+0..9
    vision::WordIoError e = vision::WordIoError::None;    // 20261010 ZJH 失败分类
    QString strMsg;                                 // 20261010 ZJH 原文
    // 20261010 ZJH 读不到：这一拍什么都不写（不能凭旧值做判断），下一拍再读
    if (!m_pIo->readWords(m_nBase + plcmap::kCmd, 10, &w, &e, &strMsg) || w.size() < 10) return;
    const int nCmd = w.at(plcmap::kCmd);   // 20261010 ZJH 命令字
    // 20261031 ZJH 按阶段分派
    switch (m_phase) {
    case Phase::Init:                      // 20261031 ZJH 起轮询的第一拍
        // 20261010 ZJH 评审 I1：起轮询第一拍。命令字非 0 = 上次停机遗留的那一单（不知道它跑没跑完、PLC 还等不等）：
        // 不接，回 4 / 中止并回显，等 PLC 清 0 再接下一个沿；命令字是 0：状态块清成 0 / 0 / 0（上次留下的状态不让 PLC 误读）
        if (nCmd != 0) {
            QZ_LOGW("Assembly", QStringLiteral("起 PLC 轮询时命令字已是 %1（上次遗留）：不接，回 4 / 中止（基址 %2）").arg(nCmd).arg(m_nBase));   // i18n: skip（日志）
            m_nEcho = nCmd;  // 20261031 ZJH 回显这个遗留的命令字
            finishWith(plcmap::kStatusError, AsmErr::Aborted, nCmd, nullptr);  // 20261031 ZJH 回 4 / 中止
            m_phase = Phase::Done;  // 20261031 ZJH 等 PLC 清命令字
            return;                 // 20261031 ZJH 这一拍到此
        }
        // 20261031 ZJH 命令字是 0：状态、错误码、回显三个字清 0
        if (m_pIo->writeWords(m_nBase + plcmap::kStatus, {0, 0, 0}, &e, &strMsg)) {
            m_phase = Phase::Idle;   // 20261010 ZJH 清好了：开始接命令
        } else {                     // 20261031 ZJH 清不掉：留在第一拍，下一拍重来
            QZ_LOGW("Assembly", QStringLiteral("起轮询清状态块失败：%1").arg(strMsg));   // i18n: skip（日志）（下一拍重来）
        }
        return;                  // 20261031 ZJH 这一拍到此
    case Phase::Idle: {          // 20261031 ZJH 空闲：看有没有新命令
        if (nCmd == 0) return;   // 20261010 ZJH 没有命令
        m_nEcho = nCmd;          // 20261010 ZJH 要回显的命令字
        // 20261010 ZJH 评审 I1：拆工位中——不接，当场回 4 / 中止（等收尾的这段时间里 PLC 可能清了命令字又发一个）
        if (m_bQuiesce.load()) {
            finishWith(plcmap::kStatusError, AsmErr::Aborted, nCmd, nullptr);  // 20261031 ZJH 拆工位中：回 4 / 中止
            m_phase = Phase::Done;  // 20261031 ZJH 等 PLC 清命令字
            return;                 // 20261031 ZJH 这一拍到此
        }
        // 20261013 ZJH Q9c 评审 A-I2：命令字 9 = 记抓取位（不是主干动作）——报忙后当场借中枢读运动输出、写引擎变量、还；
        // 结果块的轴位写记下的位姿（有实轴写实轴），回 2；借不到 / 没拾取段 / 读不到回 4 与原因码。换产时 PLC 自己就能「记 → 移开 → 发 7」示教
        if (nCmd == kAsmCmdRecordGrip) {
            // 20261031 ZJH 先报忙：状态 1、错误码 0、回显命令字
            if (!m_pIo->writeWords(m_nBase + plcmap::kStatus, {static_cast<quint16>(plcmap::kStatusBusy), 0, static_cast<quint16>(nCmd)}, &e, &strMsg)) {
                QZ_LOGW("Assembly", QStringLiteral("写忙状态失败：%1").arg(strMsg));   // i18n: skip（日志）
                return;   // 20261013 ZJH 连忙都报不出去：这一拍不接，下一拍重来
            }
            // 20261031 ZJH 借中枢读运动输出、记下抓取位
            const AsmCompletion c = m_pHub->recordGripRemote(QCoreApplication::translate("AsmPlcPoller", "PLC 记抓取位"));
            if (!c.bOk) QZ_LOGW("Assembly", QStringLiteral("PLC 记抓取位没成：%1").arg(c.strErr));   // i18n: skip（日志）
            writeCompletion(c);   // 20261013 ZJH 2 / 4
            m_phase = Phase::Done;             // 20261031 ZJH 已回复，等 PLC 清命令字
            return;               // 20261031 ZJH 这一拍到此
        }
        AsmAction eAction = AsmAction::None;   // 20261010 ZJH 动作
        if (!actionFromInt(nCmd, &eAction)) {  // 20261031 ZJH 命令字认不出动作
            finishWith(plcmap::kStatusError, AsmErr::UnknownCommand, nCmd, nullptr);   // 20261010 ZJH 未知命令：4 / 2
            m_phase = Phase::Done;             // 20261031 ZJH 已回复，等 PLC 清命令字
            return;  // 20261031 ZJH 这一拍到此
        }
        // 20261010 ZJH 先报忙（状态 1、错误码 0、回显）
        if (!m_pIo->writeWords(m_nBase + plcmap::kStatus, {static_cast<quint16>(plcmap::kStatusBusy), 0, static_cast<quint16>(nCmd)}, &e, &strMsg)) {
            QZ_LOGW("Assembly", QStringLiteral("写忙状态失败：%1").arg(strMsg));   // i18n: skip（日志）
            return;   // 20261010 ZJH 连忙都报不出去：这一拍不接，下一拍重来
        }
        AsmRequest req;                                   // 20261010 ZJH 交给中枢的请求
        req.eAction = eAction;  // 20261031 ZJH 要做的动作
        req.eSource = AsmSource::Plc;                     // 20261031 ZJH 来源记成 PLC
        const int nProduct = w.at(plcmap::kProduct);      // 20261010 ZJH 品种号（1 起，0 = 不换）
        req.nProduct = nProduct > 0 ? nProduct - 1 : -1;                  // 20261031 ZJH PLC 的品种 1 起，转成 0 起，0 = 不换记成 −1
        req.nPartNo = static_cast<quint32>(getI32(w, plcmap::kPartNo));   // 20261010 ZJH 件号（按无符号读）
        { QMutexLocker lock(&m_mutex); m_bHaveDone = false; }   // 20261010 ZJH 清掉上一次的完成
        quint64 nReq = 0;                // 20261010 ZJH 请求号
        AsmErr eErr = AsmErr::None;      // 20261010 ZJH 失败码
        QString strWhy;                  // 20261010 ZJH 失败原因
        if (!m_pHub->fire(req, &nReq, &eErr, &strWhy)) {             // 20261031 ZJH 交中枢：被拒（忙、品种越界、配置错）就回 4
            QZ_LOGW("Assembly", QStringLiteral("PLC 命令 %1 没接：%2").arg(nCmd).arg(strWhy));   // i18n: skip（日志）
            finishWith(plcmap::kStatusError, eErr, nCmd, nullptr);   // 20261010 ZJH 忙 / 品种越界 / 配置错：4 / 码
            m_phase = Phase::Done;  // 20261031 ZJH 已回复，等 PLC 清命令字
            return;                 // 20261031 ZJH 这一拍到此
        }
        m_nReqId = nReq;          // 20261010 ZJH 等这一个
        m_phase = Phase::Busy;    // 20261031 ZJH 转入「动作在跑」
        // 20261029 ZJH 审核 A3-4（同数字 I/O 触发 Q13e 评审 A-M7）：过了「拆工位中」检查之后要先写「忙」（一次 PLC 往返，最长 2 s）才交中枢——
        // 拆工位的人恰好在这段里 quiesce + 中止了中枢（那一刻还没有在跑的请求，中止落空），这一单就会照跑、拆工位最多等 3 s 照拆。
        // 交出去之后再看一次：已在拆就当场中止它（完成会回「被中止」，照常回 4 / 12）
        if (m_bQuiesce.load()) {
            QZ_LOGW("Assembly", QStringLiteral("PLC 命令 %1 刚交出去就遇上拆工位：当场中止（基址 %2）").arg(nCmd).arg(m_nBase));   // i18n: skip（日志）
            m_pHub->abort();      // 20261029 ZJH 中止在跑的这一单
        }
        return;                   // 20261031 ZJH 这一拍到此
    }
    case Phase::Busy: {    // 20261031 ZJH 动作在跑：看中枢回了没有
        AsmCompletion c;   // 20261010 ZJH 完成
        {
            QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录要持锁取
            if (!m_bHaveDone || m_done.nReqId != m_nReqId) return;   // 20261010 ZJH 还没完成
            c = m_done;                   // 20261031 ZJH 取出这一次完成
            m_bHaveDone = false;          // 20261031 ZJH 取走了：清掉标记
        }
        writeCompletion(c);   // 20261010 ZJH 写回 2 / 3 / 4
        m_phase = Phase::Done;            // 20261031 ZJH 已回复，等 PLC 清命令字
        return;               // 20261031 ZJH 这一拍到此
    }
    case Phase::Done:         // 20261031 ZJH 已回复：等 PLC 清命令字
        // 20261010 ZJH 等 PLC 读完清命令字；清了就回空闲（状态、错误码、回显都清 0）
        if (nCmd != 0) return;
        // 20261031 ZJH 命令字清了：状态、错误码、回显三个字清 0
        if (m_pIo->writeWords(m_nBase + plcmap::kStatus, {0, 0, 0}, &e, &strMsg)) {
            m_phase = Phase::Idle;  // 20261031 ZJH 清好了：回空闲接下一个命令
        } else {                    // 20261031 ZJH 清不掉：下一拍重来
            QZ_LOGW("Assembly", QStringLiteral("写空闲状态失败：%1").arg(strMsg));   // i18n: skip（日志）
        }
        return;  // 20261031 ZJH 这一拍到此
    }
}

}   // namespace quartz::assembly
