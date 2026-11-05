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
    // 20261031 ZJH 动作名对照表：同一动作可以有几种写法
    static const struct { const char* szName; AsmAction eAction; } s_arr[] = {
        // 20261031 ZJH 主干的五个动作与标定
        {"TARGET", AsmAction::Target}, {"OBJECT", AsmAction::Object}, {"COMPUTE", AsmAction::Compute}, {"RECHECK", AsmAction::Recheck},
        {"FULL", AsmAction::Full}, {"CALIB", AsmAction::Calibrate}, {"CALIBRATE", AsmAction::Calibrate},
        {"PICKTEACH", AsmAction::PickTeach}, {"TEACH", AsmAction::PickTeach}, {"PICK", AsmAction::Pick},   // 20261013 ZJH Q9c-T4 拾取示教 / 拾取
    };
    for (const auto& a : s_arr) {  // 20261031 ZJH 逐项比名字
        if (strName.compare(QLatin1String(a.szName), Qt::CaseInsensitive) == 0) {  // 20261031 ZJH 名字相同（不分大小写）
            *pOut = a.eAction;   // 20261012 ZJH 认得
            return true;         // 20261031 ZJH 认得
        }
    }
    return false;   // 20261012 ZJH 认不出
}

// 20261012 ZJH 回显的动作字段：空的写「?」（模板里 {cmd} 不留空洞）
QString cmdText(const QString& strCmd) { return strCmd.isEmpty() ? QStringLiteral("?") : strCmd; }

}   // namespace

// 20261031 ZJH 解析请求行「REQ 动作 品种 件号」：不是请求、认不出、正常请求、记抓取位四种结局
AsmRobotReqParse asmRobotParseRequest(const AsmRobotReqDef& def, const QByteArray& line, AsmRequest* pOut, QString* pstrCmd, QString* pErr) {
    if (pstrCmd) pstrCmd->clear();  // 20261031 ZJH 先清空回显，解析不到动作时就是空
    QString strRest;   // 20261012 ZJH 关键字之后
    if (!asmRobotLineIs(def.strRequest, line, &strRest)) return AsmRobotReqParse::NotRequest;   // 20261012 ZJH 不是请求
    static const QRegularExpression s_reSep(QStringLiteral("[,;\\s]+"));   // 20261012 ZJH 项之间的分隔
    const QStringList lst = strRest.split(s_reSep, Qt::SkipEmptyParts);   // 20261012 ZJH 各项
    // 20261031 ZJH 认不出时写原因，交回 Bad
    auto bad = [pErr](const QString& strWhy) {
        if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
        return AsmRobotReqParse::Bad;    // 20261031 ZJH 交回认不出
    };
    if (lst.isEmpty()) return bad(QCoreApplication::translate("AsmRobotListener", "请求里没有动作"));  // 20261031 ZJH 关键字之后一项都没有
    if (pstrCmd) *pstrCmd = lst.at(0);   // 20261012 ZJH 回显动作字段原样
    // 20261031 ZJH 超过三项：认不出
    if (lst.size() > 3) return bad(QCoreApplication::translate("AsmRobotListener", "请求最多三项（动作、品种、件号），收到 %1 项").arg(lst.size()));
    AsmRequest req;      // 20261012 ZJH 解出来的请求
    bool bNum = false;   // 20261012 ZJH 动作是不是数字
    const int nAct = lst.at(0).toInt(&bNum);  // 20261031 ZJH 先按数字试
    // 20261013 ZJH Q9c 评审 A-I2：GRIP / 9 = 记抓取位（不是主干动作，动作字段原样回显）
    const bool bGrip = bNum ? nAct == kAsmCmdRecordGrip : lst.at(0).compare(QStringLiteral("GRIP"), Qt::CaseInsensitive) == 0;
    // 20261031 ZJH 不是记抓取位，按数字或名字都认不出动作
    if (!bGrip && !(bNum ? actionFromInt(nAct, &req.eAction) : actionFromName(lst.at(0), &req.eAction))) {
        // 20261031 ZJH 原因：点名动作字段，列出认得的写法
        return bad(QCoreApplication::translate("AsmRobotListener", "动作「%1」认不出（要 1–9 或 TARGET / OBJECT / COMPUTE / RECHECK / FULL / CALIB / PICKTEACH / PICK / GRIP）").arg(lst.at(0)));
    }
    if (lst.size() >= 2) {  // 20261031 ZJH 有第二项：品种
        bool bOk = false;   // 20261012 ZJH 品种（1 起，0 = 不换；20261102 ZJH 第 2 刀 D3：只认不换，2 起中枢回错误码 3）
        const int nProduct = lst.at(1).toInt(&bOk);  // 20261031 ZJH 按整数解
        if (!bOk || nProduct < 0) return bad(QCoreApplication::translate("AsmRobotListener", "品种「%1」要是非负整数（写 0 或 1：品种已并进配方，不再按品种号换）").arg(lst.at(1)));  // 20261031 ZJH 不是非负整数：认不出
        req.nProduct = nProduct > 0 ? nProduct - 1 : -1;  // 20261031 ZJH 1 起转成 0 起，0 = 不换记成 −1
    }
    if (lst.size() >= 3) {  // 20261031 ZJH 有第三项：件号
        bool bOk = false;   // 20261012 ZJH 件号
        const quint64 nPart = lst.at(2).toULongLong(&bOk);  // 20261031 ZJH 按无符号整数解
        if (!bOk) return bad(QCoreApplication::translate("AsmRobotListener", "件号「%1」要是非负整数").arg(lst.at(2)));  // 20261031 ZJH 不是非负整数：认不出
        req.nPartNo = nPart;  // 20261031 ZJH 记下件号
    }
    if (pOut) *pOut = req;    // 20261031 ZJH 调用方要结果才写
    return bGrip ? AsmRobotReqParse::RecordGrip : AsmRobotReqParse::Ok;   // 20261012 ZJH 是请求（20261013 ZJH 记抓取位另走一条）
}

// 20261031 ZJH 按成功模板拼回复：实轴目标、偏差（换到同一坐标系）、闭环次数、件号
QByteArray asmRobotFormatOk(const AsmRobotReqDef& def, const QString& strCmd, const AsmCompletion& c, const align::AxisSign& devSign) {
    double dX = 0.0, dY = 0.0, dRz = 0.0;   // 20261012 ZJH 实轴目标（没有写 0）
    if (c.bHasStageAxes && c.stageAxes.nCount >= 3) {  // 20261031 ZJH 有实轴（至少三根）：取实轴
        dX = c.stageAxes.arrV[0];                      // 20261031 ZJH X
        dY = c.stageAxes.arrV[1];                      // 20261031 ZJH Y
        dRz = c.stageAxes.arrV[2];                     // 20261031 ZJH Rz
    } else if (c.bHasAxis) {   // 20261012 ZJH 没给实轴：虚拟轴位（XYθ 时就是实轴）
        dX = c.axisOut.dX;  // 20261031 ZJH X
        dY = c.axisOut.dY;  // 20261031 ZJH Y
        dRz = c.axisOut.dD;  // 20261031 ZJH D 当 Rz
    }
    align::Pose dev = c.bHasDev ? c.poseDev : align::Pose{};   // 20261012 ZJH 偏差 / 残差（没有写 0）
    // 20261012 ZJH Q9a 评审 A-I4：换到与 x / y / rz 同一个坐标系（机械手平台：控制器轴向 ⊙ 平台偏差；缺省 +1 不变）
    dev.dX *= devSign.nX;
    dev.dY *= devSign.nY;  // 20261031 ZJH Y 偏差乘轴向
    dev.dDeg *= devSign.nD;  // 20261031 ZJH 角度偏差乘轴向
    const int nDec = def.nDecimals;                                  // 20261012 ZJH 小数位
    QString str = def.strOk;                                         // 20261012 ZJH 模板（{x} 不是 {dx} 的子串，替换先后无所谓）
    str.replace(QStringLiteral("{cmd}"), cmdText(strCmd));           // 20261031 ZJH 回显的动作字段
    str.replace(QStringLiteral("{x}"), asmRobotNumber(dX, nDec));    // 20261031 ZJH X 目标
    str.replace(QStringLiteral("{y}"), asmRobotNumber(dY, nDec));    // 20261031 ZJH Y 目标
    str.replace(QStringLiteral("{rz}"), asmRobotNumber(dRz, nDec));  // 20261031 ZJH Rz 目标
    str.replace(QStringLiteral("{dx}"), asmRobotNumber(dev.dX, nDec));  // 20261031 ZJH X 偏差
    str.replace(QStringLiteral("{dy}"), asmRobotNumber(dev.dY, nDec));  // 20261031 ZJH Y 偏差
    str.replace(QStringLiteral("{dd}"), asmRobotNumber(dev.dDeg, nDec));  // 20261031 ZJH 角度偏差
    str.replace(QStringLiteral("{loops}"), QString::number(c.nLoops));    // 20261031 ZJH 闭环次数
    str.replace(QStringLiteral("{part}"), QString::number(c.req.nPartNo));  // 20261031 ZJH 件号
    return str.toUtf8();   // 20261012 ZJH 交回（不带结束符）
}

// 20261031 ZJH 按 NG 模板拼回复：动作回显、错误码数字、件号
QByteArray asmRobotFormatNg(const AsmRobotReqDef& def, const QString& strCmd, AsmErr eErr, quint64 nPartNo) {
    QString str = def.strNg;   // 20261012 ZJH 模板
    str.replace(QStringLiteral("{cmd}"), cmdText(strCmd));  // 20261031 ZJH 回显的动作字段
    str.replace(QStringLiteral("{err}"), QString::number(static_cast<int>(eErr)));   // 20261012 ZJH 错误码数字（同 PLC）
    str.replace(QStringLiteral("{part}"), QString::number(nPartNo));                 // 20261031 ZJH 件号
    return str.toUtf8();  // 20261031 ZJH 交回（不带结束符）
}

// 20261031 ZJH 构造：记下中枢、文本通道、请求设置与偏差轴向，登记中枢完成的监听
AsmRobotListener::AsmRobotListener(AsmTriggerHub* pHub, IAsmLineIo* pIo, AsmRobotReqDef def, align::AxisSign devSign)
    : m_pHub(pHub), m_pIo(pIo), m_def(std::move(def)), m_devSign(devSign) {
    // 20261012 ZJH 听中枢的完成：只记下（中枢回调在工位线程上，不许写通道），回复在监听线程上做
    if (m_pHub) {
        m_nListener = m_pHub->addListener([this](const AsmCompletion& c) {  // 20261031 ZJH 登记监听，留下登记号供析构摘掉
            // 20261012 ZJH Q9a 评审 A-I7：只收机器人请求的那一单（中枢上只有本监听器发「机器人」来源）。别的来源的完成会把「最后一次」冲掉——
            // 本单完成之后、监听线程取走之前若界面 / PLC 抢发一个动作又很快完成，本单就再也认不出，监听器一直卡在「忙」
            if (c.req.eSource != AsmSource::Robot) return;
            QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录由监听线程与本回调共用，持锁写
            m_bHaveDone = true;           // 20261031 ZJH 标记有一单完成还没回
            m_done = c;                   // 20261031 ZJH 存下这一次完成
        });
    }
}

// 20261031 ZJH 析构：先停线程（动作在跑时照规矩回复），再摘中枢监听
AsmRobotListener::~AsmRobotListener() {
    stop();                                                                  // 20261012 ZJH 先停线程
    if (m_pHub && m_nListener >= 0) m_pHub->removeListener(m_nListener);    // 20261012 ZJH 再摘监听
}

// 20261031 ZJH 起监听线程：先同步清掉启动期间到的请求，再起线程
bool AsmRobotListener::start(QString* pErr) {
    if (m_thread.joinable()) {  // 20261031 ZJH 线程已在跑
        // 20261031 ZJH 原因：已经在跑
        if (pErr) *pErr = QCoreApplication::translate("AsmRobotListener", "机器人请求监听已经在跑");
        return false;          // 20261031 ZJH 不重复起
    }
    m_bStop.store(false);      // 20261012 ZJH 复位停止旗
    m_bQuiesce.store(false);   // 20261012 ZJH 重新接请求
    // 20261012 ZJH 起线程之前同步清掉队列里启动期间到的请求（回被中止）：线程还没起，这里独占状态机；
    // 放到线程第一拍去清会把 start 之后马上到的新请求也当成旧的
    m_phase = Phase::Init;
    pollOnce(0);  // 20261031 ZJH 第一拍同步走：启动期间到的请求逐条回被中止
    m_thread = std::thread([this] {  // 20261031 ZJH 起线程：一拍一拍走，直到停止旗
        // 20261012 ZJH 一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            QElapsedTimer t;   // 20261012 ZJH 这一拍用了多久
            t.start();         // 20261031 ZJH 起表
            try {              // 20261031 ZJH 一拍里抛的异常在这里接住
                pollOnce(kIdleWaitMs);  // 20261031 ZJH 走一拍：最多等一行 50 ms
            } catch (...) {             // 20261031 ZJH 吞掉异常只记日志，线程照跑
                QZ_LOGW("Assembly", QStringLiteral("机器人请求监听一拍抛异常"));   // i18n: skip（日志）
            }
            // 20261012 ZJH 取行立刻返回（通道没在跑、解绑了）时别空转：小睡一下再来
            if (t.elapsed() < 2) QThread::msleep(5);
        }
    });
    return true;  // 20261031 ZJH 起成
}

// 20261031 ZJH 停监听：等线程退出，动作还在跑就把那一单收尾回复（不在跑不回）
void AsmRobotListener::stop() {
    m_bStop.store(true);                        // 20261012 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261012 ZJH 等线程退出（幂等）
    // 20261012 ZJH 线程已停（或从没起过：用例同步调 pollOnce），这里独占状态机。动作在跑时不一走了之——
    // 机械手会一直等这一单的回复：中枢已回完成就照常回；还没回（卡住 / 没等到）就回「被中止」。回完转空闲，再 stop 不重回
    if (m_phase != Phase::Busy) return;
    AsmCompletion c;      // 20261012 ZJH 中枢的完成
    bool bHave = false;   // 20261012 ZJH 有没有
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录要持锁取
        if (m_bHaveDone && m_done.nReqId == m_nReqId) {  // 20261031 ZJH 中枢已回完成且正是在等的那一单
            c = m_done;               // 20261031 ZJH 取出这一次完成
            bHave = true;             // 20261031 ZJH 有完成可回
            m_bHaveDone = false;      // 20261031 ZJH 取走了：清掉标记
        }
    }
    if (bHave) {              // 20261031 ZJH 有完成：照常回
        replyCompletion(c);   // 20261012 ZJH 照常回
    } else {                  // 20261031 ZJH 没完成：只能回被中止
        QZ_LOGW("Assembly", QStringLiteral("停机器人请求监听时请求 %1 还没收尾：回被中止").arg(m_strReqText));   // i18n: skip（日志）
        replyNg(m_strCmd, AsmErr::Aborted, m_nPart, m_strReqText);  // 20261031 ZJH 回 NG（被中止），带件号
    }
    m_phase = Phase::Idle;  // 20261031 ZJH 回完转空闲：再 stop 不重回
    m_bBusy.store(false);   // 20261031 ZJH 手上不再有单
}

// 20261031 ZJH 拆工位第一步：不再接新请求
void AsmRobotListener::quiesce() {
    m_bQuiesce.store(true);   // 20261012 ZJH 监听线程下一行起不接新请求
}

// 20261031 ZJH 手上有没有一单在等完成（原子读，不加锁）
bool AsmRobotListener::busy() const { return m_bBusy.load(); }

// 20261031 ZJH 最近一次请求与回复的一句话（阶段板悬停用）
QString AsmRobotListener::lastRequestText() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 与写入方共用一把锁
    return m_strLast;   // 20261012 ZJH 最近一次请求与回复
}

// 20261031 ZJH 回一行给机械手，回不出去记日志，并更新「最近一次」
void AsmRobotListener::reply(const QByteArray& line, const QString& strWhat) {
    QString strErr;   // 20261012 ZJH 回不出去的原因
    const bool bSent = m_pIo && m_pIo->sendLine(line, &strErr);   // 20261012 ZJH 回一行（通道加结束符）
    if (!bSent) QZ_LOGW("Assembly", QStringLiteral("机器人请求的回复发不出去：%1（%2）").arg(QString::fromUtf8(line), strErr));   // i18n: skip（日志）
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 改「最近一次」要持锁
    // 20261012 ZJH 阶段板悬停：时刻、请求、回复（回不出去也照实写）
    m_strLast = QCoreApplication::translate("AsmRobotListener", "%1 %2 → %3%4")
                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), strWhat, QString::fromUtf8(line),
                         bSent ? QString() : QCoreApplication::translate("AsmRobotListener", "（没发出去：%1）").arg(strErr));
}

// 20261031 ZJH 按 NG 模板回一行
void AsmRobotListener::replyNg(const QString& strCmd, AsmErr eErr, quint64 nPartNo, const QString& strWhat) {
    reply(asmRobotFormatNg(m_def, strCmd, eErr, nPartNo), strWhat);  // 20261031 ZJH 拼好 NG 行再回
}

// 20261031 ZJH 按中枢的完成回：成功 OK 模板，其余 NG 模板
void AsmRobotListener::replyCompletion(const AsmCompletion& c) {
    // 20261012 ZJH 成功回 OK 模板；判 NG / 出错回 NG 模板（错误码数字，同 PLC 的错误码表）
    if (c.bOk) reply(asmRobotFormatOk(m_def, m_strCmd, c, m_devSign), m_strReqText);
    // 20261031 ZJH 失败却没给错误码时按计算失败报
    else replyNg(m_strCmd, c.eErr == AsmErr::None ? AsmErr::ComputeFailed : c.eErr, c.req.nPartNo, m_strReqText);
}

// 20261031 ZJH 处理对端来的一行：分类、按状态决定回 NG、记抓取位或交中枢
void AsmRobotListener::handleLine(const QByteArray& line) {
    AsmRequest req;    // 20261012 ZJH 交给中枢的请求
    QString strCmd;    // 20261012 ZJH 动作字段原样（回显）
    QString strWhy;    // 20261012 ZJH 解析失败的原因
    // 20261031 ZJH 解析这一行
    const AsmRobotReqParse eParse = asmRobotParseRequest(m_def, line, &req, &strCmd, &strWhy);
    if (eParse == AsmRobotReqParse::NotRequest) {   // 20261012 ZJH 不是请求：记日志、不回
        // 20261012 ZJH Q9a 评审 B-A6：限频——机器人程序在请求通道上发心跳（常见 100 ms 一行）会刷屏；第 1 行与每满 100 行记一次累计
        const int nCount = ++m_nNotRequest;   // 20261012 ZJH 累计（只在监听线程上改）
        if (nCount == 1 || nCount % 100 == 0) {     // 20261031 ZJH 第 1 行与每满 100 行才记一次
            QZ_LOGI("Assembly", QStringLiteral("机器人请求通道收到不是请求的行，不理（累计 %1 行；这一行：%2）").arg(nCount).arg(QString::fromUtf8(line)));   // i18n: skip（日志）
        }
        return;  // 20261031 ZJH 不是请求：不回
    }
    const QString strWhat = QString::fromUtf8(line).trimmed();   // 20261012 ZJH 请求原文（最近一次）
    // 20261012 ZJH 起监听第一拍：队列里的是启动期间到的请求（那时视觉还没就绪）——不执行，回被中止，机械手重发即可
    if (m_phase == Phase::Init) {
        QZ_LOGW("Assembly", QStringLiteral("起机器人请求监听之前到的请求：不执行，回被中止（%1）").arg(strWhat));   // i18n: skip（日志）
        replyNg(strCmd, AsmErr::Aborted, req.nPartNo, strWhat);  // 20261031 ZJH 回被中止
        return;  // 20261031 ZJH 不执行
    }
    if (eParse == AsmRobotReqParse::Bad) {   // 20261012 ZJH 关键字对、动作 / 数认不出
        QZ_LOGW("Assembly", QStringLiteral("机器人请求认不出：%1（%2）").arg(strWhat, strWhy));   // i18n: skip（日志）
        replyNg(strCmd, AsmErr::UnknownCommand, req.nPartNo, strWhat);                 // 20261031 ZJH 回未知命令
        return;                // 20261031 ZJH 不执行
    }
    if (m_bQuiesce.load()) {   // 20261012 ZJH 拆工位中：不接
        replyNg(strCmd, AsmErr::Aborted, req.nPartNo, strWhat);  // 20261031 ZJH 回被中止
        return;                     // 20261031 ZJH 不执行
    }
    if (m_phase == Phase::Busy) {   // 20261012 ZJH 手上这一单还没完：新来的回忙，手上的照等
        replyNg(strCmd, AsmErr::Busy, req.nPartNo, strWhat);  // 20261031 ZJH 回忙
        return;                     // 20261031 ZJH 不执行
    }
    // 20261013 ZJH Q9c 评审 A-I2：记抓取位——当场借中枢读运动输出、写引擎变量、还，按完成回 OK（{x}{y}{rz} = 记下的位姿）/ NG（原因码）；不跑工位
    if (eParse == AsmRobotReqParse::RecordGrip) {
        m_strCmd = strCmd;          // 20261013 ZJH 回显
        m_strReqText = strWhat;     // 20261013 ZJH 请求原文（记进「最近一次」）
        // 20261031 ZJH 借中枢读运动输出、记下抓取位
        AsmCompletion c = m_pHub->recordGripRemote(QCoreApplication::translate("AsmRobotListener", "机器人记抓取位"));
        c.req.nPartNo = req.nPartNo;   // 20261013 ZJH 件号照样回显
        replyCompletion(c);            // 20261031 ZJH 按完成回 OK 或 NG
        return;                        // 20261031 ZJH 不跑工位
    }
    req.eSource = AsmSource::Robot;   // 20261012 ZJH 来源：机器人请求
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录要持锁改
        m_bHaveDone = false;          // 20261012 ZJH 清掉上一次的完成
    }
    quint64 nReq = 0;                 // 20261012 ZJH 请求号
    AsmErr eErr = AsmErr::None;       // 20261012 ZJH 没接的原因码
    if (m_fnBeforeFire) m_fnBeforeFire();   // 20261029 ZJH 审核 A3-4：只给用例（在这个窗口里造拆工位的时序）
    if (!m_pHub->fire(req, &nReq, &eErr, &strWhy)) {  // 20261031 ZJH 交中枢：被拒就回 NG
        QZ_LOGW("Assembly", QStringLiteral("机器人请求没接：%1（%2）").arg(strWhat, strWhy));   // i18n: skip（日志）
        replyNg(strCmd, eErr == AsmErr::None ? AsmErr::Config : eErr, req.nPartNo, strWhat);   // 20261012 ZJH 忙 / 品种越界 / 配置错
        return;               // 20261031 ZJH 没接：已回 NG
    }
    m_nReqId = nReq;          // 20261012 ZJH 等这一个
    m_strCmd = strCmd;        // 20261031 ZJH 回显的动作字段（回复时用）
    m_strReqText = strWhat;   // 20261012 ZJH 请求原文（回复时记进「最近一次」）
    m_nPart = req.nPartNo;    // 20261031 ZJH 件号（回被中止时用）
    m_phase = Phase::Busy;    // 20261031 ZJH 转入「动作在跑」
    m_bBusy.store(true);      // 20261031 ZJH 对外报忙
    // 20261029 ZJH 审核 A3-4（同数字 I/O 触发 Q13e 评审 A-M7）：过了「拆工位中」检查之后、交中枢之前，拆工位的人恰好 quiesce + 中止了中枢——
    // 那一刻还没有在跑的请求，中止落空，这一单会照跑。交出去之后再看一次：已在拆就当场中止它（完成会回「被中止」，照常回 NG 12）
    if (m_bQuiesce.load()) {
        QZ_LOGW("Assembly", QStringLiteral("机器人请求刚交出去就遇上拆工位：当场中止（%1）").arg(strWhat));   // i18n: skip（日志）
        m_pHub->abort();      // 20261029 ZJH 中止在跑的这一单
    }
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 改「最近一次」要持锁
    // 20261031 ZJH 最近一次写成「时刻 请求 → 在做」
    m_strLast = QCoreApplication::translate("AsmRobotListener", "%1 %2 → 在做").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), strWhat);
}

// 20261031 ZJH 走一拍：手上那一单完成了就回；第一拍清掉启动期间的请求；再取一行处理
void AsmRobotListener::pollOnce(int nWaitMs) {
    if (!m_pIo || !m_pHub) return;   // 20261012 ZJH 没接好：什么都不做
    // 20261012 ZJH ① 手上那一单完成了：回
    if (m_phase == Phase::Busy) {
        AsmCompletion c;      // 20261012 ZJH 完成
        bool bHave = false;   // 20261031 ZJH 有没有
        {
            QMutexLocker lock(&m_mutex);  // 20261031 ZJH 完成记录要持锁取
            if (m_bHaveDone && m_done.nReqId == m_nReqId) {  // 20261031 ZJH 中枢已回完成且正是在等的那一单
                c = m_done;               // 20261031 ZJH 取出这一次完成
                bHave = true;             // 20261031 ZJH 有完成可回
                m_bHaveDone = false;      // 20261031 ZJH 取走了：清掉标记
            }
        }
        if (bHave) {                      // 20261031 ZJH 有完成：回
            replyCompletion(c);           // 20261031 ZJH 按完成回 OK 或 NG
            m_phase = Phase::Idle;        // 20261031 ZJH 回空闲，接下一个请求
            m_bBusy.store(false);         // 20261031 ZJH 手上不再有单
        }
    }
    // 20261012 ZJH ② 起监听第一拍：把队列里已有的行一次处理完（启动期间到的请求回被中止），再转空闲
    if (m_phase == Phase::Init) {
        QByteArray line;   // 20261012 ZJH 一行
        while (m_pIo->takeLine(&line, 0)) handleLine(line);  // 20261031 ZJH 不等，把队列里已有的行逐条处理
        m_phase = Phase::Idle;  // 20261031 ZJH 转空闲
        return;                 // 20261031 ZJH 这一拍到此
    }
    // 20261012 ZJH ③ 取一行（动作在跑时等短一点：完成要尽快回）
    QByteArray line;
    // 20261031 ZJH 取到一行就处理（动作在跑时至多等 10 ms）
    if (m_pIo->takeLine(&line, m_phase == Phase::Busy ? std::min(nWaitMs, 10) : nWaitMs)) handleLine(line);
}

}   // namespace quartz::assembly
