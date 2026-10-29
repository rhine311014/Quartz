// 20261012 ZJH Q9a-T4 机器人请求（见 AsmRobotListener.h）
#include "AsmRobotListener.h"
#include "Logger.h"           // QZ_LOGW / QZ_LOGI：回不出去、杂行只记日志

#include <QCoreApplication>
#include <QElapsedTimer>        // 一拍用了多久（防空转）
#include <QMutexLocker>
#include <QRegularExpression>   // 请求里各项的分隔
#include <QThread>              // 空转时小睡
#include <QStringList>
#include <algorithm>            // std::min

namespace quartz::assembly {

namespace {

constexpr int kIdleWaitMs = 50;   // 20261012 ZJH 监听线程一拍最多等一行这么久（停止旗至多晚这么久被看到）

// 20261012 ZJH 动作名 → 动作（不分大小写）
bool actionFromName(const QString& strName, AsmAction* pOut) {
    static const struct { const char* szName; AsmAction eAction; } s_arr[] = {
        {"TARGET", AsmAction::Target}, {"OBJECT", AsmAction::Object}, {"COMPUTE", AsmAction::Compute}, {"RECHECK", AsmAction::Recheck},
        {"FULL", AsmAction::Full}, {"CALIB", AsmAction::Calibrate}, {"CALIBRATE", AsmAction::Calibrate},
        {"PICKTEACH", AsmAction::PickTeach}, {"TEACH", AsmAction::PickTeach}, {"PICK", AsmAction::Pick},   // 20261013 ZJH Q9c-T4 拾取示教 / 拾取
    };
    for (const auto& a : s_arr) {
        if (strName.compare(QLatin1String(a.szName), Qt::CaseInsensitive) == 0) {
            *pOut = a.eAction;   // 20261012 ZJH 认得
            return true;
        }
    }
    return false;   // 20261012 ZJH 认不出
}

// 20261012 ZJH 回显的动作字段：空的写「?」（模板里 {cmd} 不留空洞）
QString cmdText(const QString& strCmd) { return strCmd.isEmpty() ? QStringLiteral("?") : strCmd; }

}   // namespace

AsmRobotReqParse asmRobotParseRequest(const AsmRobotReqDef& def, const QByteArray& line, AsmRequest* pOut, QString* pstrCmd, QString* pErr) {
    if (pstrCmd) pstrCmd->clear();
    QString strRest;   // 20261012 ZJH 关键字之后
    if (!asmRobotLineIs(def.strRequest, line, &strRest)) return AsmRobotReqParse::NotRequest;   // 20261012 ZJH 不是请求
    static const QRegularExpression s_reSep(QStringLiteral("[,;\\s]+"));   // 20261012 ZJH 项之间的分隔
    const QStringList lst = strRest.split(s_reSep, Qt::SkipEmptyParts);   // 20261012 ZJH 各项
    auto bad = [pErr](const QString& strWhy) {
        if (pErr) *pErr = strWhy;
        return AsmRobotReqParse::Bad;
    };
    if (lst.isEmpty()) return bad(QCoreApplication::translate("AsmRobotListener", "请求里没有动作"));
    if (pstrCmd) *pstrCmd = lst.at(0);   // 20261012 ZJH 回显动作字段原样
    if (lst.size() > 3) return bad(QCoreApplication::translate("AsmRobotListener", "请求最多三项（动作、品种、件号），收到 %1 项").arg(lst.size()));
    AsmRequest req;      // 20261012 ZJH 解出来的请求
    bool bNum = false;   // 20261012 ZJH 动作是不是数字
    const int nAct = lst.at(0).toInt(&bNum);
    // 20261013 ZJH Q9c 评审 A-I2：GRIP / 9 = 记抓取位（不是主干动作，动作字段原样回显）
    const bool bGrip = bNum ? nAct == kAsmCmdRecordGrip : lst.at(0).compare(QStringLiteral("GRIP"), Qt::CaseInsensitive) == 0;
    if (!bGrip && !(bNum ? actionFromInt(nAct, &req.eAction) : actionFromName(lst.at(0), &req.eAction))) {
        return bad(QCoreApplication::translate("AsmRobotListener", "动作「%1」认不出（要 1–9 或 TARGET / OBJECT / COMPUTE / RECHECK / FULL / CALIB / PICKTEACH / PICK / GRIP）").arg(lst.at(0)));
    }
    if (lst.size() >= 2) {
        bool bOk = false;   // 20261012 ZJH 品种（1 起，0 = 不换）
        const int nProduct = lst.at(1).toInt(&bOk);
        if (!bOk || nProduct < 0) return bad(QCoreApplication::translate("AsmRobotListener", "品种「%1」要是非负整数（1 起，0 = 不换）").arg(lst.at(1)));
        req.nProduct = nProduct > 0 ? nProduct - 1 : -1;
    }
    if (lst.size() >= 3) {
        bool bOk = false;   // 20261012 ZJH 件号
        const quint64 nPart = lst.at(2).toULongLong(&bOk);
        if (!bOk) return bad(QCoreApplication::translate("AsmRobotListener", "件号「%1」要是非负整数").arg(lst.at(2)));
        req.nPartNo = nPart;
    }
    if (pOut) *pOut = req;
    return bGrip ? AsmRobotReqParse::RecordGrip : AsmRobotReqParse::Ok;   // 20261012 ZJH 是请求（20261013 ZJH 记抓取位另走一条）
}

QByteArray asmRobotFormatOk(const AsmRobotReqDef& def, const QString& strCmd, const AsmCompletion& c, const align::AxisSign& devSign) {
    double dX = 0.0, dY = 0.0, dRz = 0.0;   // 20261012 ZJH 实轴目标（没有写 0）
    if (c.bHasStageAxes && c.stageAxes.nCount >= 3) {
        dX = c.stageAxes.arrV[0];
        dY = c.stageAxes.arrV[1];
        dRz = c.stageAxes.arrV[2];
    } else if (c.bHasAxis) {   // 20261012 ZJH 没给实轴：虚拟轴位（XYθ 时就是实轴）
        dX = c.axisOut.dX;
        dY = c.axisOut.dY;
        dRz = c.axisOut.dD;
    }
    align::Pose dev = c.bHasDev ? c.poseDev : align::Pose{};   // 20261012 ZJH 偏差 / 残差（没有写 0）
    // 20261012 ZJH Q9a 评审 A-I4：换到与 x / y / rz 同一个坐标系（机械手平台：控制器轴向 ⊙ 平台偏差；缺省 +1 不变）
    dev.dX *= devSign.nX;
    dev.dY *= devSign.nY;
    dev.dDeg *= devSign.nD;
    const int nDec = def.nDecimals;                                  // 20261012 ZJH 小数位
    QString str = def.strOk;                                         // 20261012 ZJH 模板（{x} 不是 {dx} 的子串，替换先后无所谓）
    str.replace(QStringLiteral("{cmd}"), cmdText(strCmd));
    str.replace(QStringLiteral("{x}"), asmRobotNumber(dX, nDec));
    str.replace(QStringLiteral("{y}"), asmRobotNumber(dY, nDec));
    str.replace(QStringLiteral("{rz}"), asmRobotNumber(dRz, nDec));
    str.replace(QStringLiteral("{dx}"), asmRobotNumber(dev.dX, nDec));
    str.replace(QStringLiteral("{dy}"), asmRobotNumber(dev.dY, nDec));
    str.replace(QStringLiteral("{dd}"), asmRobotNumber(dev.dDeg, nDec));
    str.replace(QStringLiteral("{loops}"), QString::number(c.nLoops));
    str.replace(QStringLiteral("{part}"), QString::number(c.req.nPartNo));
    return str.toUtf8();   // 20261012 ZJH 交回（不带结束符）
}

QByteArray asmRobotFormatNg(const AsmRobotReqDef& def, const QString& strCmd, AsmErr eErr, quint64 nPartNo) {
    QString str = def.strNg;   // 20261012 ZJH 模板
    str.replace(QStringLiteral("{cmd}"), cmdText(strCmd));
    str.replace(QStringLiteral("{err}"), QString::number(static_cast<int>(eErr)));   // 20261012 ZJH 错误码数字（同 PLC）
    str.replace(QStringLiteral("{part}"), QString::number(nPartNo));
    return str.toUtf8();
}

AsmRobotListener::AsmRobotListener(AsmTriggerHub* pHub, IAsmLineIo* pIo, AsmRobotReqDef def, align::AxisSign devSign)
    : m_pHub(pHub), m_pIo(pIo), m_def(std::move(def)), m_devSign(devSign) {
    // 20261012 ZJH 听中枢的完成：只记下（中枢回调在工位线程上，不许写通道），回复在监听线程上做
    if (m_pHub) {
        m_nListener = m_pHub->addListener([this](const AsmCompletion& c) {
            // 20261012 ZJH Q9a 评审 A-I7：只收机器人请求的那一单（中枢上只有本监听器发「机器人」来源）。别的来源的完成会把「最后一次」冲掉——
            // 本单完成之后、监听线程取走之前若界面 / PLC 抢发一个动作又很快完成，本单就再也认不出，监听器一直卡在「忙」
            if (c.req.eSource != AsmSource::Robot) return;
            QMutexLocker lock(&m_mutex);
            m_bHaveDone = true;
            m_done = c;
        });
    }
}

AsmRobotListener::~AsmRobotListener() {
    stop();                                                                  // 20261012 ZJH 先停线程
    if (m_pHub && m_nListener >= 0) m_pHub->removeListener(m_nListener);    // 20261012 ZJH 再摘监听
}

bool AsmRobotListener::start(QString* pErr) {
    if (m_thread.joinable()) {
        if (pErr) *pErr = QCoreApplication::translate("AsmRobotListener", "机器人请求监听已经在跑");
        return false;
    }
    m_bStop.store(false);      // 20261012 ZJH 复位停止旗
    m_bQuiesce.store(false);   // 20261012 ZJH 重新接请求
    // 20261012 ZJH 起线程之前同步清掉队列里启动期间到的请求（回被中止）：线程还没起，这里独占状态机；
    // 放到线程第一拍去清会把 start 之后马上到的新请求也当成旧的
    m_phase = Phase::Init;
    pollOnce(0);
    m_thread = std::thread([this] {
        // 20261012 ZJH 一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            QElapsedTimer t;   // 20261012 ZJH 这一拍用了多久
            t.start();
            try {
                pollOnce(kIdleWaitMs);
            } catch (...) {
                QZ_LOGW("Assembly", QStringLiteral("机器人请求监听一拍抛异常"));   // i18n: skip（日志）
            }
            // 20261012 ZJH 取行立刻返回（通道没在跑、解绑了）时别空转：小睡一下再来
            if (t.elapsed() < 2) QThread::msleep(5);
        }
    });
    return true;
}

void AsmRobotListener::stop() {
    m_bStop.store(true);                        // 20261012 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261012 ZJH 等线程退出（幂等）
    // 20261012 ZJH 线程已停（或从没起过：用例同步调 pollOnce），这里独占状态机。动作在跑时不一走了之——
    // 机械手会一直等这一单的回复：中枢已回完成就照常回；还没回（卡住 / 没等到）就回「被中止」。回完转空闲，再 stop 不重回
    if (m_phase != Phase::Busy) return;
    AsmCompletion c;      // 20261012 ZJH 中枢的完成
    bool bHave = false;   // 20261012 ZJH 有没有
    {
        QMutexLocker lock(&m_mutex);
        if (m_bHaveDone && m_done.nReqId == m_nReqId) {
            c = m_done;
            bHave = true;
            m_bHaveDone = false;
        }
    }
    if (bHave) {
        replyCompletion(c);   // 20261012 ZJH 照常回
    } else {
        QZ_LOGW("Assembly", QStringLiteral("停机器人请求监听时请求 %1 还没收尾：回被中止").arg(m_strReqText));   // i18n: skip（日志）
        replyNg(m_strCmd, AsmErr::Aborted, m_nPart, m_strReqText);
    }
    m_phase = Phase::Idle;
    m_bBusy.store(false);
}

void AsmRobotListener::quiesce() {
    m_bQuiesce.store(true);   // 20261012 ZJH 监听线程下一行起不接新请求
}

bool AsmRobotListener::busy() const { return m_bBusy.load(); }

QString AsmRobotListener::lastRequestText() const {
    QMutexLocker lock(&m_mutex);
    return m_strLast;   // 20261012 ZJH 最近一次请求与回复
}

void AsmRobotListener::reply(const QByteArray& line, const QString& strWhat) {
    QString strErr;   // 20261012 ZJH 回不出去的原因
    const bool bSent = m_pIo && m_pIo->sendLine(line, &strErr);   // 20261012 ZJH 回一行（通道加结束符）
    if (!bSent) QZ_LOGW("Assembly", QStringLiteral("机器人请求的回复发不出去：%1（%2）").arg(QString::fromUtf8(line), strErr));   // i18n: skip（日志）
    QMutexLocker lock(&m_mutex);
    // 20261012 ZJH 阶段板悬停：时刻、请求、回复（回不出去也照实写）
    m_strLast = QCoreApplication::translate("AsmRobotListener", "%1 %2 → %3%4")
                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), strWhat, QString::fromUtf8(line),
                         bSent ? QString() : QCoreApplication::translate("AsmRobotListener", "（没发出去：%1）").arg(strErr));
}

void AsmRobotListener::replyNg(const QString& strCmd, AsmErr eErr, quint64 nPartNo, const QString& strWhat) {
    reply(asmRobotFormatNg(m_def, strCmd, eErr, nPartNo), strWhat);
}

void AsmRobotListener::replyCompletion(const AsmCompletion& c) {
    // 20261012 ZJH 成功回 OK 模板；判 NG / 出错回 NG 模板（错误码数字，同 PLC 的错误码表）
    if (c.bOk) reply(asmRobotFormatOk(m_def, m_strCmd, c, m_devSign), m_strReqText);
    else replyNg(m_strCmd, c.eErr == AsmErr::None ? AsmErr::ComputeFailed : c.eErr, c.req.nPartNo, m_strReqText);
}

void AsmRobotListener::handleLine(const QByteArray& line) {
    AsmRequest req;    // 20261012 ZJH 交给中枢的请求
    QString strCmd;    // 20261012 ZJH 动作字段原样（回显）
    QString strWhy;    // 20261012 ZJH 解析失败的原因
    const AsmRobotReqParse eParse = asmRobotParseRequest(m_def, line, &req, &strCmd, &strWhy);
    if (eParse == AsmRobotReqParse::NotRequest) {   // 20261012 ZJH 不是请求：记日志、不回
        // 20261012 ZJH Q9a 评审 B-A6：限频——机器人程序在请求通道上发心跳（常见 100 ms 一行）会刷屏；第 1 行与每满 100 行记一次累计
        const int nCount = ++m_nNotRequest;   // 20261012 ZJH 累计（只在监听线程上改）
        if (nCount == 1 || nCount % 100 == 0) {
            QZ_LOGI("Assembly", QStringLiteral("机器人请求通道收到不是请求的行，不理（累计 %1 行；这一行：%2）").arg(nCount).arg(QString::fromUtf8(line)));   // i18n: skip（日志）
        }
        return;
    }
    const QString strWhat = QString::fromUtf8(line).trimmed();   // 20261012 ZJH 请求原文（最近一次）
    // 20261012 ZJH 起监听第一拍：队列里的是启动期间到的请求（那时视觉还没就绪）——不执行，回被中止，机械手重发即可
    if (m_phase == Phase::Init) {
        QZ_LOGW("Assembly", QStringLiteral("起机器人请求监听之前到的请求：不执行，回被中止（%1）").arg(strWhat));   // i18n: skip（日志）
        replyNg(strCmd, AsmErr::Aborted, req.nPartNo, strWhat);
        return;
    }
    if (eParse == AsmRobotReqParse::Bad) {   // 20261012 ZJH 关键字对、动作 / 数认不出
        QZ_LOGW("Assembly", QStringLiteral("机器人请求认不出：%1（%2）").arg(strWhat, strWhy));   // i18n: skip（日志）
        replyNg(strCmd, AsmErr::UnknownCommand, req.nPartNo, strWhat);
        return;
    }
    if (m_bQuiesce.load()) {   // 20261012 ZJH 拆工位中：不接
        replyNg(strCmd, AsmErr::Aborted, req.nPartNo, strWhat);
        return;
    }
    if (m_phase == Phase::Busy) {   // 20261012 ZJH 手上这一单还没完：新来的回忙，手上的照等
        replyNg(strCmd, AsmErr::Busy, req.nPartNo, strWhat);
        return;
    }
    // 20261013 ZJH Q9c 评审 A-I2：记抓取位——当场借中枢读运动输出、写引擎变量、还，按完成回 OK（{x}{y}{rz} = 记下的位姿）/ NG（原因码）；不跑工位
    if (eParse == AsmRobotReqParse::RecordGrip) {
        m_strCmd = strCmd;          // 20261013 ZJH 回显
        m_strReqText = strWhat;     // 20261013 ZJH 请求原文（记进「最近一次」）
        AsmCompletion c = m_pHub->recordGripRemote(QCoreApplication::translate("AsmRobotListener", "机器人记抓取位"));
        c.req.nPartNo = req.nPartNo;   // 20261013 ZJH 件号照样回显
        replyCompletion(c);
        return;
    }
    req.eSource = AsmSource::Robot;   // 20261012 ZJH 来源：机器人请求
    {
        QMutexLocker lock(&m_mutex);
        m_bHaveDone = false;          // 20261012 ZJH 清掉上一次的完成
    }
    quint64 nReq = 0;                 // 20261012 ZJH 请求号
    AsmErr eErr = AsmErr::None;       // 20261012 ZJH 没接的原因码
    if (m_fnBeforeFire) m_fnBeforeFire();   // 20261029 ZJH 审核 A3-4：只给用例（在这个窗口里造拆工位的时序）
    if (!m_pHub->fire(req, &nReq, &eErr, &strWhy)) {
        QZ_LOGW("Assembly", QStringLiteral("机器人请求没接：%1（%2）").arg(strWhat, strWhy));   // i18n: skip（日志）
        replyNg(strCmd, eErr == AsmErr::None ? AsmErr::Config : eErr, req.nPartNo, strWhat);   // 20261012 ZJH 忙 / 品种越界 / 配置错
        return;
    }
    m_nReqId = nReq;          // 20261012 ZJH 等这一个
    m_strCmd = strCmd;
    m_strReqText = strWhat;   // 20261012 ZJH 请求原文（回复时记进「最近一次」）
    m_nPart = req.nPartNo;
    m_phase = Phase::Busy;
    m_bBusy.store(true);
    // 20261029 ZJH 审核 A3-4（同数字 I/O 触发 Q13e 评审 A-M7）：过了「拆工位中」检查之后、交中枢之前，拆工位的人恰好 quiesce + 中止了中枢——
    // 那一刻还没有在跑的请求，中止落空，这一单会照跑。交出去之后再看一次：已在拆就当场中止它（完成会回「被中止」，照常回 NG 12）
    if (m_bQuiesce.load()) {
        QZ_LOGW("Assembly", QStringLiteral("机器人请求刚交出去就遇上拆工位：当场中止（%1）").arg(strWhat));   // i18n: skip（日志）
        m_pHub->abort();      // 20261029 ZJH 中止在跑的这一单
    }
    QMutexLocker lock(&m_mutex);
    m_strLast = QCoreApplication::translate("AsmRobotListener", "%1 %2 → 在做").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), strWhat);
}

void AsmRobotListener::pollOnce(int nWaitMs) {
    if (!m_pIo || !m_pHub) return;   // 20261012 ZJH 没接好：什么都不做
    // 20261012 ZJH ① 手上那一单完成了：回
    if (m_phase == Phase::Busy) {
        AsmCompletion c;      // 20261012 ZJH 完成
        bool bHave = false;
        {
            QMutexLocker lock(&m_mutex);
            if (m_bHaveDone && m_done.nReqId == m_nReqId) {
                c = m_done;
                bHave = true;
                m_bHaveDone = false;
            }
        }
        if (bHave) {
            replyCompletion(c);
            m_phase = Phase::Idle;
            m_bBusy.store(false);
        }
    }
    // 20261012 ZJH ② 起监听第一拍：把队列里已有的行一次处理完（启动期间到的请求回被中止），再转空闲
    if (m_phase == Phase::Init) {
        QByteArray line;   // 20261012 ZJH 一行
        while (m_pIo->takeLine(&line, 0)) handleLine(line);
        m_phase = Phase::Idle;
        return;
    }
    // 20261012 ZJH ③ 取一行（动作在跑时等短一点：完成要尽快回）
    QByteArray line;
    if (m_pIo->takeLine(&line, m_phase == Phase::Busy ? std::min(nWaitMs, 10) : nWaitMs)) handleLine(line);
}

}   // namespace quartz::assembly
