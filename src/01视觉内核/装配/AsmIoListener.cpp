// 20261018 ZJH Q13e-T4 装配工位的数字 I/O 触发（见 AsmIoListener.h）
#include "AsmIoListener.h"   // 20261018 ZJH 本类声明

#include "Logger.h"   // 20261018 ZJH QZ_LOGx：读写失败、没做成只记日志

#include <QCoreApplication>   // 20261018 ZJH translate：给用户看的原因过翻译
#include <QMutexLocker>       // 20261018 ZJH 作用域锁
#include <QThread>            // 20261018 ZJH msleep：轮询间隔

#include <algorithm>   // 20261018 ZJH std::clamp / std::min

namespace quartz::assembly {   // 20261018 ZJH 装配工艺命名空间

namespace {   // 20261018 ZJH 本文件内部的常量
constexpr int kReadLogBurst = 3;     // 20261018 ZJH 连续读失败只记前几条日志，之后每 kReadLogEvery 条记一条
constexpr int kReadLogEvery = 500;   // 20261018 ZJH 同上
}   // namespace

// 20261018 ZJH 构造：借中枢与设备、拷一份定义（周期再钳一次），向中枢登记完成监听（不起线程）
AsmIoListener::AsmIoListener(AsmTriggerHub* pHub, vision::IoDevice* pDevice, const AsmIoDef& def)
    : m_pHub(pHub), m_pDevice(pDevice), m_def(def) {   // 20261018 ZJH 借中枢与设备、拷一份定义
    m_def.nPollMs = std::clamp(m_def.nPollMs, 1, 1000);   // 20261018 ZJH 定义校验已核过；这里再钳一次，防手搓的定义
    // 20261018 ZJH 听中枢的完成：只记下（中枢回调在工位线程上，不许在那里写线），写在轮询线程上做
    if (m_pHub) {   // 20261018 ZJH 有中枢才登记（用例可不给）
        m_nListener = m_pHub->addListener([this](const AsmCompletion& c) {   // 20261018 ZJH 登记完成监听，记下登记号（析构时摘）
            // 20261018 ZJH 只收数字 I/O 的那一单（中枢的忙是全局的：别的来源的完成会把「最后一次」冲掉，本单就认不出了）
            if (c.req.eSource != AsmSource::Io) return;
            QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与轮询线程互斥
            m_bHaveDone = true;            // 20261018 ZJH 记下：中枢完成了一单
            m_done = c;                    // 20261018 ZJH 拷下这次完成（请求号、成败、错误码、原因）
        });
    }
}

// 20261018 ZJH 析构：先停线程，再摘监听
AsmIoListener::~AsmIoListener() {
    stop();                                                                  // 20261018 ZJH 先停线程
    if (m_pHub && m_nListener >= 0) m_pHub->removeListener(m_nListener);    // 20261018 ZJH 再摘监听
}

// 20261018 ZJH 起轮询线程（见头文件）
bool AsmIoListener::start(QString* pErr) {
    if (m_thread.joinable()) {   // 20261018 ZJH 已经在跑
        if (pErr) *pErr = QCoreApplication::translate("AsmIoListener", "数字 I/O 触发已经在跑");   // 20261018 ZJH 写原因
        return false;   // 20261018 ZJH 不重复起
    }
    if (!m_pDevice || !m_pDevice->isOpen()) {   // 20261018 ZJH 设备要装配器先开好
        if (pErr) *pErr = QCoreApplication::translate("AsmIoListener", "数字 I/O 触发的 IO 设备没有打开");   // 20261018 ZJH 写原因
        return false;   // 20261018 ZJH 起不了
    }
    m_bStop.store(false);      // 20261018 ZJH 复位停止旗
    m_bQuiesce.store(false);   // 20261018 ZJH 重新接动作
    m_phase = Phase::Init;     // 20261018 ZJH 第一拍先清握手输出、看有没有遗留（线程还没起，这里独占）
    m_hashWritten.clear();     // 20261018 ZJH 线上的值不可知：第一拍全写一遍
    m_nReadFailLogged = 0;     // 20261018 ZJH 读失败日志的限频重新计
    m_thread = std::thread([this] {   // 20261018 ZJH 起轮询线程（stop 里 join）
        // 20261018 ZJH 轮询：一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try {             // 20261018 ZJH 一拍里抛的异常就地接住
                pollOnce();   // 20261018 ZJH 走一拍
            } catch (...) {   // 20261018 ZJH 什么异常都接住：记日志，下一拍照跑
                // 20261018 ZJH 日志点名设备
                QZ_LOGW("Assembly", QStringLiteral("数字 I/O 触发一拍抛异常（设备 %1）").arg(m_def.strDevice));   // i18n: skip（日志）
            }
            QThread::msleep(static_cast<unsigned long>(m_def.nPollMs));   // 20261018 ZJH 睡一个周期（停的时候最多等一个周期）
        }
    });
    return true;   // 20261018 ZJH 起来了
}

// 20261018 ZJH 停（见头文件）：等线程退出；动作在跑就收尾写回
void AsmIoListener::stop() {
    m_bStop.store(true);                        // 20261018 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261018 ZJH 等线程退出（幂等）
    // 20261018 ZJH 线程已停（或从没起过：用例同步调 pollOnce），这里独占状态机。动作在跑时不能一走了之——PLC 会一直看着「忙」等下去：
    // 中枢已回了完成就照常写回；还没回就回出错 + 完成。写完转 Done，再 stop 不重写（之后设备会被装配器关掉）
    if (m_phase != Phase::Busy || !m_pDevice) return;
    AsmCompletion c;      // 20261018 ZJH 中枢的完成
    bool bHave = false;   // 20261018 ZJH 有没有
    {
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与中枢回调互斥
        if (m_bHaveDone && m_done.nReqId == m_nReqId) {   // 20261018 ZJH 中枢已回了本单的完成
            c = m_done;            // 20261018 ZJH 拷出来
            bHave = true;          // 20261018 ZJH 有
            m_bHaveDone = false;   // 20261018 ZJH 取走
        }
    }
    if (bHave) {   // 20261018 ZJH 中枢回过了
        finish(c.bOk, c.eErr);   // 20261018 ZJH 照常写回
    } else {       // 20261018 ZJH 还没回
        // 20261018 ZJH 日志点名动作与设备
        QZ_LOGW("Assembly", QStringLiteral("停数字 I/O 触发时动作 %1 还没收尾：回出错 + 完成（设备 %2）").arg(QString::number(static_cast<int>(m_eAction)), m_def.strDevice));   // i18n: skip（日志）
        finish(false, AsmErr::Aborted);   // 20261018 ZJH 回出错 + 完成（按被中止算）
    }
    flush();                 // 20261018 ZJH 写线（失败只能记日志：之后不再有拍）
    m_phase = Phase::Done;   // 20261018 ZJH 已回复
}

// 20261018 ZJH 拆工位第一步：不再接新动作（见头文件）
void AsmIoListener::quiesce() {
    m_bQuiesce.store(true);   // 20261018 ZJH 轮询线程下一拍起不接新动作
}

// 20261018 ZJH 读全部动作线：有没有为 1 的、为 1 的里动作码最小的那个；一根读不到返回假
bool AsmIoListener::readActions(bool* pAny, AsmAction* pAction, QString* pErr) const {
    *pAny = false;                   // 20261018 ZJH 缺省：一根都不是 1
    int nMin = kAsmMaxAction + 1;    // 20261018 ZJH 为 1 的动作码里最小的
    for (const AsmIoAction& a : m_def.vecActions) {   // 20261018 ZJH 逐根动作线
        bool bOn = false;   // 20261018 ZJH 这根的电平
        if (!m_pDevice->readInput(a.nLine, &bOn, pErr)) return false;   // 20261018 ZJH 一根读不到：这一拍不判断
        if (!bOn) continue;   // 20261018 ZJH 这根是 0：跳过
        *pAny = true;         // 20261018 ZJH 有一根为 1
        nMin = std::min(nMin, a.nAction);   // 20261018 ZJH 几根同时为 1 取动作码最小的那根
    }
    if (*pAny) actionFromInt(nMin, pAction);   // 20261018 ZJH 定义校验保证动作码合法
    return true;   // 20261018 ZJH 读成了
}

// 20261018 ZJH 一单收尾要写的值：OK / NG / 出错按完成定、忙 0、完成 1（真正写线在 flush）
void AsmIoListener::finish(bool bOk, AsmErr eErr) {
    const bool bNg = !bOk && asmIsNgError(eErr);   // 20261018 ZJH 工艺上不合格（同 PLC 命令字回 3）
    m_bOkOut = bOk;             // 20261018 ZJH 成了 = OK
    m_bNgOut = bNg;             // 20261018 ZJH 工艺上不合格 = NG
    m_bErrOut = !bOk && !bNg;   // 20261018 ZJH 别的失败（同 PLC 命令字回 4）
    m_bBusyOut = false;         // 20261018 ZJH 忙落
    m_bDoneOut = true;          // 20261018 ZJH 结果先写好、完成最后置（flush 的写序）
}

// 20261018 ZJH 写一根（见头文件）：没接 / 没变返回真；写失败记成「不知道」、记日志、返回假
bool AsmIoListener::put(int nLine, bool bOn) {
    if (nLine < 0) return true;   // 20261018 ZJH 不接
    const auto it = m_hashWritten.constFind(nLine);   // 20261018 ZJH 线上此刻的值（不在 = 不知道）
    if (it != m_hashWritten.constEnd() && it.value() == bOn) return true;   // 20261018 ZJH 没变：不写
    QString strErr;   // 20261018 ZJH 写不进的原因
    if (!m_pDevice->writeOutput(nLine, bOn, &strErr)) {   // 20261018 ZJH 写；写失败：
        m_hashWritten.remove(nLine);   // 20261018 ZJH 写没写进不知道：下一拍必写
        // 20261018 ZJH 日志点名线号与原因
        QZ_LOGW("Assembly", QStringLiteral("数字 I/O 触发写输出 %1 失败：%2").arg(nLine).arg(strErr));   // i18n: skip（日志）
        return false;   // 20261018 ZJH 这一根没写成
    }
    m_hashWritten.insert(nLine, bOn);   // 20261018 ZJH 记下线上的值
    return true;   // 20261018 ZJH 写成了
}

// 20261018 ZJH 按写序写变了的输出（见头文件）
bool AsmIoListener::flush() {
    bool bOk = true;   // 20261018 ZJH 全写成了没有
    // 20261018 ZJH 写序：OK → NG → 出错 → 忙 → 完成（PLC 看到完成变 1 时结果一定写好了；开单时先清结果再置忙）
    bOk = put(m_def.nOk, m_bOkOut) && bOk;       // 20261018 ZJH OK（put 在前：前一根失败后面照样写）
    bOk = put(m_def.nNg, m_bNgOut) && bOk;       // 20261018 ZJH NG
    bOk = put(m_def.nError, m_bErrOut) && bOk;   // 20261018 ZJH 出错
    bOk = put(m_def.nBusy, m_bBusyOut) && bOk;   // 20261018 ZJH 忙
    // 20261018 ZJH 前面有写失败就先不置完成（拉低总是安全的）：下一拍重写成了再置
    if (!bOk && m_bDoneOut) return false;
    bOk = put(m_def.nDone, m_bDoneOut) && bOk;   // 20261018 ZJH 最后写完成
    return bOk;   // 20261018 ZJH 全写成了才是真
}

// 20261018 ZJH 走一拍状态机：收在跑那一单的完成 → 读动作线 → 按相位（起监听第一拍 / 空闲 / 在跑 / 已回复）推进 → 写线
void AsmIoListener::pollOnce() {
    if (!m_pDevice || !m_pHub) return;   // 20261018 ZJH 没接好：什么都不做
    // 20261018 ZJH Q13e 评审 A-M3：在跑的那一单先收完成、写线——不等读输入（DIO 的输入、输出常是两块模块：输入读不到不该把做完的结果扣着，
    // PLC 看着「忙」等到超时）
    if (m_phase == Phase::Busy) {
        AsmCompletion c;      // 20261018 ZJH 完成
        bool bGot = false;    // 20261018 ZJH 到了没有
        {
            QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与中枢回调互斥
            if (m_bHaveDone && m_done.nReqId == m_nReqId) {   // 20261018 ZJH 是这一单的完成
                c = m_done;            // 20261018 ZJH 拷出完成
                m_bHaveDone = false;   // 20261018 ZJH 取走
                bGot = true;           // 20261018 ZJH 到了
            }
        }
        if (bGot) {   // 20261018 ZJH 完成到了：写回、转已回复
            // 20261018 ZJH 没成：日志记动作、错误码与原因
            if (!c.bOk) QZ_LOGI("Assembly", QStringLiteral("数字 I/O 动作 %1 没成（%2）：%3").arg(QString::number(static_cast<int>(m_eAction))).arg(static_cast<int>(c.eErr)).arg(c.strErr));   // i18n: skip（日志）
            finish(c.bOk, c.eErr);   // 20261018 ZJH OK / NG / 出错
            m_phase = Phase::Done;   // 20261018 ZJH 已回复：等全部回 0
            flush();                 // 20261018 ZJH 写线（结果先、完成后）
            return;                  // 20261018 ZJH 这一拍到此为止
        }
    }
    // 20261018 ZJH Q13e 评审 A-M3：起监听第一拍先把握手输出清 0——读不到输入也清（上次停线留在线上的完成 / OK 不能一直挂着让 PLC 误读）
    if (m_phase == Phase::Init) m_bBusyOut = m_bDoneOut = m_bOkOut = m_bNgOut = m_bErrOut = false;
    bool bAny = false;                   // 20261018 ZJH 有没有动作输入为 1
    AsmAction eAction = AsmAction::None;  // 20261018 ZJH 为 1 的里动作码最小的
    QString strErr;                      // 20261018 ZJH 读不到的原因
    if (!readActions(&bAny, &eAction, &strErr)) {   // 20261018 ZJH 读动作线；读不到：
        // 20261018 ZJH 读不到：这一拍不判断（不能凭旧值），上一拍没写成的输出照样重写
        if (m_nReadFailLogged < kReadLogBurst || m_nReadFailLogged % kReadLogEvery == 0) {   // 20261018 ZJH 限频：前几条都记，之后每若干条记一条
            // 20261018 ZJH 日志点名设备与原因
            QZ_LOGW("Assembly", QStringLiteral("数字 I/O 触发读输入失败（设备 %1）：%2").arg(m_def.strDevice, strErr));   // i18n: skip（日志）
        }
        ++m_nReadFailLogged;   // 20261018 ZJH 连续失败计数加 1
        flush();   // 20261018 ZJH 没写成的照样重写（起监听第一拍写的是全 0）
        return;   // 20261018 ZJH 这一拍到此为止
    }
    m_nReadFailLogged = 0;   // 20261018 ZJH 读成了：下一串失败重新计
    switch (m_phase) {   // 20261018 ZJH 按相位推进
    case Phase::Init:   // 20261018 ZJH 起监听第一拍
        // 20261018 ZJH 起监听第一拍：握手输出全清（上次留下的不让 PLC 误读）。动作输入已经是 1 = 上次停机遗留的那一单
        //（不知道它跑没跑完、PLC 还等不等）：不做，回出错 + 完成，等全部回 0 再接（同 PLC 命令字的遗留命令回 4 / 中止）
        // 20261018 ZJH （握手输出已在这一拍开头清 0）
        if (bAny) {   // 20261018 ZJH 有遗留的动作输入
            // 20261018 ZJH 日志点名设备
            QZ_LOGW("Assembly", QStringLiteral("起数字 I/O 触发时动作输入已是 1（上次遗留）：不做，回出错 + 完成（设备 %1）").arg(m_def.strDevice));   // i18n: skip（日志）
            finish(false, AsmErr::Aborted);   // 20261018 ZJH 回出错 + 完成
            m_phase = Phase::Done;            // 20261018 ZJH 等全部回 0 再接
        } else {   // 20261018 ZJH 干净：直接空闲
            m_phase = Phase::Idle;   // 20261018 ZJH 可以接单了
        }
        flush();   // 20261018 ZJH 写线（先清掉上次留下的握手输出）
        return;    // 20261018 ZJH 这一拍到此为止
    case Phase::Idle: {   // 20261018 ZJH 空闲：等动作输入
        if (!bAny) {   // 20261018 ZJH 没有动作：保持空闲（上一拍报忙没写成、输入又撤了时把忙落回 0）
            m_bBusyOut = false;   // 20261018 ZJH 忙保持 0
            flush();              // 20261018 ZJH 重写没写成的
            return;               // 20261018 ZJH 继续空闲
        }
        // 20261018 ZJH 拆工位中：不接，当场回出错 + 完成（等收尾的这段时间里 PLC 可能撤了输入又置）
        if (m_bQuiesce.load()) {
            finish(false, AsmErr::Aborted);   // 20261018 ZJH 回出错 + 完成
            m_phase = Phase::Done;            // 20261018 ZJH 等全部回 0
            flush();                          // 20261018 ZJH 写线
            return;                           // 20261018 ZJH 不接
        }
        // 20261018 ZJH 开单：清上一单的 OK / NG / 出错、置忙——写成了才交中枢（连忙都报不出去：这一拍不接，下一拍重来）
        m_bOkOut = m_bNgOut = m_bErrOut = false;
        m_bDoneOut = false;     // 20261018 ZJH 完成 0
        m_bBusyOut = true;      // 20261018 ZJH 置忙
        if (!flush()) return;   // 20261018 ZJH 没写成：这一拍不交中枢，下一拍重来
        AsmRequest req;               // 20261018 ZJH 交给中枢的请求
        req.eAction = eAction;        // 20261018 ZJH 为 1 的里动作码最小的那个
        req.eSource = AsmSource::Io;  // 20261018 ZJH 来源 IO（只认这个来源的完成）
        {
            QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与中枢回调互斥
            m_bHaveDone = false;      // 20261018 ZJH 清掉上一次的完成
        }
        quint64 nReq = 0;             // 20261018 ZJH 请求号
        AsmErr eErr = AsmErr::None;   // 20261018 ZJH 失败码
        QString strWhy;               // 20261018 ZJH 失败原因
        if (m_fnBeforeFire) m_fnBeforeFire();   // 20261018 ZJH Q13e 评审 A-M7：只给用例（在这个窗口里造拆工位的时序）
        if (!m_pHub->fire(req, &nReq, &eErr, &strWhy)) {   // 20261018 ZJH 交中枢；中枢拒了：
            // 20261018 ZJH 日志点名动作与原因
            QZ_LOGW("Assembly", QStringLiteral("数字 I/O 动作 %1 没接：%2").arg(QString::number(static_cast<int>(eAction)), strWhy));   // i18n: skip（日志）
            finish(false, eErr);      // 20261018 ZJH 忙 / 配置错 / 没生成这一段：出错 + 完成
            m_phase = Phase::Done;    // 20261018 ZJH 等全部回 0
            flush();                  // 20261018 ZJH 写线
            return;                   // 20261018 ZJH 这一单没接
        }
        m_nReqId = nReq;              // 20261018 ZJH 等这一个
        m_eAction = eAction;          // 20261018 ZJH 记下在跑的动作（日志用）
        m_phase = Phase::Busy;        // 20261018 ZJH 转在跑：等中枢完成
        // 20261018 ZJH Q13e 评审 A-M7：过了「拆工位中」检查之后、交中枢之前，拆工位的人恰好 quiesce + 中止了中枢——这一单没被中止就会跑完，
        // 拆工位最多等 3 s 照拆。再看一次：已在拆就当场中止它（完成会回「被中止」，照常回出错 + 完成）
        if (m_bQuiesce.load()) {
            QZ_LOGW("Assembly", QStringLiteral("数字 I/O 动作 %1 刚交出去就遇上拆工位：当场中止").arg(QString::number(static_cast<int>(eAction))));   // i18n: skip（日志）
            m_pHub->abort();          // 20261018 ZJH 中止在跑的这一单
        }
        return;                       // 20261018 ZJH 下一拍起看完成
    }
    case Phase::Busy:   // 20261018 ZJH 在跑、完成还没到（到了的已在这一拍开头收过）
        flush();        // 20261018 ZJH 报忙那一笔没写成的照样重写
        return;         // 20261018 ZJH 接着等
    case Phase::Done:   // 20261018 ZJH 已回复
        // 20261018 ZJH 等 PLC 撤掉全部动作输入；撤了就清完成、回空闲（OK / NG / 出错保持到下一单开始）
        if (!bAny) {
            m_bDoneOut = false;      // 20261018 ZJH 清完成
            m_phase = Phase::Idle;   // 20261018 ZJH 回空闲
        }
        flush();   // 20261018 ZJH 写线
        return;    // 20261018 ZJH 这一拍到此为止
    }
}

}   // namespace quartz::assembly
