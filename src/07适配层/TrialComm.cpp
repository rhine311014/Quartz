// 20260927 ZJH ③ P1：本地试跑的通信替身（见 TrialComm.h 头注）
#include "TrialComm.h"

#include "Logger.h"   // 真发审计缺省写 Logger 的审计流（它自带队列、线程安全，试跑工作线程上直接调）

#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260927 ZJH 在途登记：先登记、再看撤销令牌（撤销方先置位、再等在途归零——两边这样排，撤销那一刻正要发的调用不会漏等）
struct InFlightGuard {
    TrialLiveGate* pGate;   // 可空：没有令牌就不登记
    // 20261031 ZJH 构造即登记在途
    explicit InFlightGuard(TrialLiveGate* p) : pGate(p) {
        if (pGate) pGate->nInFlight.fetch_add(1);   // 登记：此刻起撤销方要等这一次做完
    }
    // 20261031 ZJH 析构即撤掉登记（出作用域就撤）
    ~InFlightGuard() {
        if (pGate) pGate->nInFlight.fetch_sub(1);   // 做完（或改走拦截）了：撤掉登记
    }
    InFlightGuard(const InFlightGuard&) = delete;   // 20261031 ZJH 禁拷贝：一次登记只撤一次
    InFlightGuard& operator=(const InFlightGuard&) = delete;  // 20261031 ZJH 禁赋值：同样防重复撤登记
};

}   // namespace

// 20261031 ZJH 字表 → 给人看的文字：前 nMax 个十进制、逗号分隔，超出报总数
QString trialWordsText(const QVector<quint16>& words, int nMax, bool bForAudit) {
    QStringList lst;   // 逐个十进制
    for (int i = 0; i < words.size() && i < nMax; ++i) lst << QString::number(words.at(i));  // 20261031 ZJH 只取前 nMax 个
    QString str = lst.join(QLatin1Char(','));   // 用逗号连起来
    if (words.size() > nMax) {   // 超长只列前 nMax 个
        str += bForAudit ? QStringLiteral("…（共 %1 个）").arg(words.size())   // 进审计：中文原文（i18n: skip）
                         : QCoreApplication::translate("quartz::ui::TrialComm", "…（共 %1 个）").arg(words.size());
    }
    return str;  // 20261031 ZJH 交回文字
}

// 20261031 ZJH 字节 → 给人看的文字：可打印 ASCII 原样、控制符转义，超出报总数
QString trialBytesText(const QByteArray& bytes, int nMax, bool bForAudit) {
    QString str;   // 可打印 ASCII 原样，控制符转义成 \r \n \xNN（报文外壳里的起止符、校验要看得见）
    // 20261031 ZJH 只看前 nMax 个字节
    for (int i = 0; i < bytes.size() && i < nMax; ++i) {
        const unsigned char ch = static_cast<unsigned char>(bytes.at(i));  // 20261031 ZJH 按无符号取，比较范围不受符号影响
        if (ch == '\r') str += QStringLiteral("\\r");                      // 20261031 ZJH 回车转义成可见的两个字符
        else if (ch == '\n') str += QStringLiteral("\\n");                 // 20261031 ZJH 换行同样转义
        else if (ch == '\\') str += QStringLiteral("\\\\");                // 20261031 ZJH 反斜杠本身双写，免得与转义混淆
        else if (ch >= 0x20 && ch < 0x7f) str += QLatin1Char(static_cast<char>(ch));              // 20261031 ZJH 可打印 ASCII 原样
        else str += QStringLiteral("\\x%1").arg(static_cast<int>(ch), 2, 16, QLatin1Char('0'));   // 其余（含中文的 UTF-8 字节）按十六进制
    }
    if (bytes.size() > nMax) {   // 超长只列前 nMax 个字节
        str += bForAudit ? QStringLiteral("…（共 %1 字节）").arg(bytes.size())   // 进审计：中文原文（i18n: skip）
                         : QCoreApplication::translate("quartz::ui::TrialComm", "…（共 %1 字节）").arg(bytes.size());
    }
    return str;  // 20261031 ZJH 交回文字
}

// 20261031 ZJH 一条记录 → 一行给人看的话：做了什么，加括号里的结局
QString describeTrialOutput(const TrialOutput& out) {
    QString strWhat;   // 做了什么
    // 20261031 ZJH 按调用种类说做了什么
    switch (out.kind) {
    case TrialOutput::Kind::WriteWords:  // 20261031 ZJH 写字
        // 20261031 ZJH 通道、地址、字数，再列前 16 个字
        strWhat = QCoreApplication::translate("quartz::ui::TrialComm", "通道 %1 写地址 %2 共 %3 字：%4").arg(out.strChannel).arg(out.nAddress).arg(out.words.size()).arg(trialWordsText(out.words, 16));
        break;
    case TrialOutput::Kind::SendBytes:   // 20261031 ZJH 发字节
        // 20261031 ZJH 通道、字节数，再列前 64 个字节
        strWhat = QCoreApplication::translate("quartz::ui::TrialComm", "通道 %1 发 %2 字节：%3").arg(out.strChannel).arg(out.bytes.size()).arg(trialBytesText(out.bytes, 64));
        break;
    case TrialOutput::Kind::ReadWords:   // 20261031 ZJH 读字
        // 20261031 ZJH 通道、地址、请求的字数
        strWhat = QCoreApplication::translate("quartz::ui::TrialComm", "通道 %1 读地址 %2 共 %3 字").arg(out.strChannel).arg(out.nAddress).arg(out.nCount);
        if (out.bLive && out.bOk) strWhat += QCoreApplication::translate("quartz::ui::TrialComm", "：%1").arg(trialWordsText(out.words, 16));   // 真读成功才有读数
        break;
    case TrialOutput::Kind::TriggerStation:   // 20261011 ZJH Q2d：触发工位（strChannel 装目标工位名）
        // 20261031 ZJH 目标工位与件号
        strWhat = QCoreApplication::translate("quartz::ui::TrialComm", "触发工位 %1（件号 %2）").arg(out.strChannel).arg(out.nPartNo);
        break;
    }
    QString strFate;   // 结局：拦下 / 已发出 / 没读 / 失败
    // 20260929 ZJH ③ 修复（TRIAL-PA-4）：真写 / 真发失败叫「未确认」——通道先写出再等应答，超时的那种报文可能已到 PLC，
    // 叫「失败」会让人以为那边什么都没发生；原因照原话（分得清「链路未连接」没发出与「读应答超时」发了没应答）。
    // 拦下时校验不过（根本没上线）、读失败（不改 PLC 的状态）仍叫失败
    if (!out.bOk) {
        // 20261031 ZJH 真写 / 真发失败叫「未确认」，其余失败叫「失败」，都带原因
        strFate = (out.bLive && out.kind != TrialOutput::Kind::ReadWords) ? QCoreApplication::translate("quartz::ui::TrialComm", "未确认：%1").arg(out.strError)
                                                                         : QCoreApplication::translate("quartz::ui::TrialComm", "失败：%1").arg(out.strError);
    }
    else if (out.bLive) strFate = out.kind == TrialOutput::Kind::ReadWords ? QCoreApplication::translate("quartz::ui::TrialComm", "已读") : QCoreApplication::translate("quartz::ui::TrialComm", "已发出");  // 20261031 ZJH 没失败且真走了通道：读叫已读，写发叫已发出
    else if (out.kind == TrialOutput::Kind::TriggerStation) strFate = QCoreApplication::translate("quartz::ui::TrialComm", "拦下，未触发");   // 20261011 ZJH Q2d
    else strFate = QCoreApplication::translate("quartz::ui::TrialComm", "拦下，未发送");  // 20261031 ZJH 其余都是拦下、没上线
    if (!out.strNote.isEmpty() && out.bOk) strFate += QCoreApplication::translate("quartz::ui::TrialComm", "——%1").arg(out.strNote);   // 为什么只拦截（失败时原因已在错误里）；20260930 ZJH P6h：破折号随界面语言（英文 " — "）
    return QCoreApplication::translate("quartz::ui::TrialComm", "%1（%2）").arg(strWhat, strFate);  // 20261031 ZJH 拼成「做了什么（结局）」
}

// 20261031 ZJH 一轮的通信小结：数拦下的与真发成功的输出（读不算，触发工位记作拦下），两样都有用顿号连
QString trialOutputsSummary(const QVector<TrialOutput>& vecOutputs) {
    int nIntercepted = 0;   // 拦下的写 / 发（校验通过、没上线）
    int nSent = 0;          // 真发成功的写 / 发
    // 20261031 ZJH 逐条数
    for (const TrialOutput& out : vecOutputs) {
        if (out.kind == TrialOutput::Kind::ReadWords || !out.bOk) continue;   // 读、失败的不在这里数（失败已是节点报错）
        if (out.bLive) ++nSent;  // 20261031 ZJH 真发成功
        else ++nIntercepted;     // 20261031 ZJH 拦下（校验通过、没上线）
    }
    QStringList lst;   // 有几样说几样
    if (nIntercepted > 0) lst << QCoreApplication::translate("quartz::ui::TrialComm", "拦下 %1 条输出（未发送）").arg(nIntercepted);  // 20261031 ZJH 有拦下的才说
    if (nSent > 0) lst << QCoreApplication::translate("quartz::ui::TrialComm", "已发出 %1 条（真发）").arg(nSent);                  // 20261031 ZJH 有真发的才说
    return lst.join(QCoreApplication::translate("quartz::ui::TrialComm", "、"));  // 20261031 ZJH 用顿号连起来，什么都没有为空串
}

// 20261031 ZJH 一轮里上了真通道的写 / 发：全成功与有失败的说法不同，一条都没有为空串
QString trialLiveSentText(const QVector<TrialOutput>& vecOutputs) {
    int nTried = 0;   // 上了真通道的写 / 发
    int nOk = 0;      // 其中成功的
    // 20261031 ZJH 逐条数上了真通道的写 / 发
    for (const TrialOutput& out : vecOutputs) {
        if (!out.bLive || out.kind == TrialOutput::Kind::ReadWords) continue;   // 拦下的、读：不算
        ++nTried;     // 20261031 ZJH 上了真通道
        if (out.bOk) ++nOk;  // 20261031 ZJH 其中成功的
    }
    if (nTried == 0) return QString();                                           // 一条都没上线
    if (nOk == nTried) return QCoreApplication::translate("quartz::ui::TrialComm", "已真发 %1 条").arg(nTried);       // 全成功
    return QCoreApplication::translate("quartz::ui::TrialComm", "真发尝试 %1 条（成功 %2 条，其余未确认）").arg(nTried).arg(nOk);   // 有失败的：失败的也可能已上线
}

// 20261031 ZJH 判这一轮的通信模式：手点、开关开着、产线没跑、不是从机，四个都成立才真发
TrialCommMode decideTrialComm(TrialOrigin origin, bool bLiveSwitchOn, bool bProductionRunning, bool bSlaveProcess) {
    if (origin != TrialOrigin::User) return TrialCommMode::Intercept;   // 自动重跑 / 节点设置窗口 / 批跑：永远只拦截
    if (!bLiveSwitchOn) return TrialCommMode::Intercept;               // 开关没开
    if (bProductionRunning) return TrialCommMode::Intercept;           // 产线在跑：试跑自有池会与产线池各连一条到同一台 PLC
    if (bSlaveProcess) return TrialCommMode::Intercept;                // 从机进程：它的流程由主机推送，本机不对外发
    return TrialCommMode::Live;                                        // 四个条件同时成立才真发
}

// 20261031 ZJH 组一次试跑的通信安排：没有校验件就整个为空，判真发时才放真通道与撤销令牌
TrialCommPlan makeTrialPlan(TrialOrigin origin, const TrialDryRunFn& fnDryRun, const std::shared_ptr<abi::ICommAccess>& pLive,
                            const std::shared_ptr<TrialLiveGate>& pGate, bool bProductionRunning, bool bSlaveProcess, const QString& strActor) {
    TrialCommPlan plan;           // 20261031 ZJH 缺省为空安排
    if (!fnDryRun) return plan;   // 没注入校验件：整个安排为空，执行器不注入通信替身（与改动前逐字一致）
    plan.pDryRun = fnDryRun();    // 每次请求新建一份（从站的试跑映像会被写，不跨请求共享）
    plan.strActor = strActor;     // 派工那一刻的操作人：真发审计记在他头上
    // 20261031 ZJH 校验件取到了、且判为真发（真通道非空即开关开着）
    if (plan.pDryRun && decideTrialComm(origin, pLive != nullptr, bProductionRunning, bSlaveProcess) == TrialCommMode::Live) {
        plan.pLive = pLive;   // 这一轮允许真发
        plan.pGate = pGate;   // 连同撤销令牌：复位时同一轮剩下的调用改走拦截
    }
    return plan;              // 20261031 ZJH 交回这一轮的安排
}

// 20261031 ZJH 构造：按值接过安排与工位名再移进成员
TrialCommAccess::TrialCommAccess(TrialCommPlan plan, QString strStation)
    : m_plan(std::move(plan)), m_strStation(std::move(strStation)) {}

// 20261031 ZJH 这条通道此刻能不能走真通道：拦截模式、已撤销、不在范围、通道不支持，都不能
bool TrialCommAccess::liveFor(const QString& strChannel, QString* pNote, bool bOutput) const {
    if (!m_plan.pLive) return false;   // 拦截模式：普通拦截，不写原因
    // 20261031 ZJH 撤销令牌已置位
    if (m_plan.pGate && m_plan.pGate->bRevoked.load()) {
        // 开关已弹起（产线启动、换型、换人、关开关、超时撤防……）：这一轮剩下的调用一律改走拦截
        if (pNote) *pNote = QCoreApplication::translate("quartz::ui::TrialComm", "真发已关闭（开关已弹起），本条未发送");
        return false;  // 20261031 ZJH 已撤销：改走拦截
    }
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：写 / 发只给这次点的范围里的节点（并行支路、退化后多跑的节点只拦截）
    if (bOutput && !m_plan.setLiveNodes.isEmpty() && !m_plan.setLiveNodes.contains(m_strNode)) {
        // 20261031 ZJH 写明哪个节点不在范围里
        if (pNote) *pNote = QCoreApplication::translate("quartz::ui::TrialComm", "「%1」不在这次点的范围里（只真发所点节点及其上游），本条只拦截").arg(m_strNode);
        return false;  // 20261031 ZJH 范围外：只拦截
    }
    // 从站与监听型主站：试跑不开监听（原因由校验件给，它知道通道是哪种）
    return m_plan.pDryRun->liveCapable(strChannel, pNote);
}

// 20261031 ZJH 记一条：失败时把原因交给算子，返回给算子的值
bool TrialCommAccess::record(TrialOutput out, QString* pErr) {
    const bool bOk = out.bOk;   // 给算子的返回值
    if (!bOk && pErr) *pErr = out.strError;   // 失败原因原样交给算子（算子写进节点报错）
    m_vecOutputs.push_back(std::move(out));   // 20261031 ZJH 按发生先后记下
    return bOk;                 // 20261031 ZJH 算子拿到的返回值
}

// 20261031 ZJH 真写 / 真发之后当场记一条审计：谁、做了什么、从哪到哪、成没成
void TrialCommAccess::auditLive(const TrialOutput& out) const {
    if (out.kind == TrialOutput::Kind::ReadWords) return;   // 读不改 PLC 的状态，不进审计（读数照样随结果带回界面）
    // 20260930 ZJH P6f：下面几句只进审计，照旧中文（裁定 P6-g）——先拼进变量再交审计，包翻译的脚本看不出来，逐行标 skip
    const QString strWhat = QStringLiteral("试跑真发");   // i18n: skip
    const QString strFrom = QStringLiteral("%1/%2 → 通道 %3").arg(m_strStation, out.strNode, out.strChannel);   // i18n: skip
    // 20261031 ZJH 写：地址、字数与字表，发：字节数与字节（审计口径，中文原文）
    QString strTo = out.kind == TrialOutput::Kind::WriteWords
                        ? QStringLiteral("写地址 %1 共 %2 字：%3").arg(out.nAddress).arg(out.words.size()).arg(trialWordsText(out.words, 16, true))   // i18n: skip
                        : QStringLiteral("发 %1 字节：%2").arg(out.bytes.size()).arg(trialBytesText(out.bytes, 64, true));   // i18n: skip
    // 20260929 ZJH ③ 修复（TRIAL-PA-4）：失败记「未确认」（见 describeTrialOutput）——审计是事后追「PLC 那边收没收到」的地方
    strTo += out.bOk ? QStringLiteral("（成功）") : QStringLiteral("（未确认：%1）").arg(out.strError);   // i18n: skip
    if (m_plan.fnAudit) m_plan.fnAudit(m_plan.strActor, strWhat, strFrom, strTo);   // 用例注入的收集器
    else foundation::Logger::instance().audit(m_plan.strActor, strWhat, strFrom, strTo);   // 生产：Logger 审计流（线程安全）
}

// 20261031 ZJH 写字：先查通道、再按产线口径校验，过了按模式拦下或真写
bool TrialCommAccess::writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) {
    if (!m_plan.pDryRun) {   // 防御：执行器只在有校验件时才注入本对象
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TrialComm", "试跑没有通信校验件（内部错误）");
        return false;  // 20261031 ZJH 没有校验件：拒
    }
    TrialOutput out;   // 这一次调用的记录
    out.kind = TrialOutput::Kind::WriteWords;  // 20261031 ZJH 写字
    out.strNode = m_strNode;                   // 20261031 ZJH 记在当前节点名下
    out.strChannel = strChannel;               // 20261031 ZJH 通道名照原样
    out.nAddress = nAddress;                   // 20261031 ZJH 起始地址
    out.words = words;  // 20261031 ZJH 要写的字
    QString strErr;     // 20261031 ZJH 校验或真写失败的原因
    if (!m_plan.pDryRun->hasChannel(strChannel, &strErr)) {   // 通道名写错：照产线原文（列出全部通道）
        out.bOk = false;  // 20261031 ZJH 判失败
        out.strError = strErr;          // 20261031 ZJH 原因用产线原文
        return record(out, pErr);       // 20261031 ZJH 记下并把失败交给算子
    }
    if (words.isEmpty()) return true;   // 产线：写零个字直接成功、不发任何东西（主站 / 从站同）——不记
    if (!m_plan.pDryRun->checkWrite(strChannel, nAddress, words, &strErr)) {   // 编不出报文 / 越界：产线也会失败
        out.bOk = false;                // 20261031 ZJH 判失败
        out.strError = strErr;          // 20261031 ZJH 原因用产线原文
        return record(out, pErr);       // 20261031 ZJH 记下并把失败交给算子
    }
    // 20261031 ZJH 这一轮允许真发
    if (m_plan.pLive) {
        InFlightGuard guard(m_plan.pGate.get());   // 先登记在途，再看撤销令牌
        QString strNote;  // 20261031 ZJH 不能真发的原因
        // 20261031 ZJH 这条通道此刻能真发（写受范围限制）
        if (liveFor(strChannel, &strNote, true)) {
            out.bLive = true;                      // 20261031 ZJH 记为走了真通道
            out.bOk = m_plan.pLive->writeWords(strChannel, nAddress, words, &strErr);   // 真写
            if (!out.bOk) out.strError = strErr;   // 20261031 ZJH 真写失败记原因
            auditLive(out);   // 当场记审计（字已经写出去了，不等结果回界面）
            return record(out, pErr);              // 20261031 ZJH 记下，真写的结果交给算子
        }
        out.strNote = strNote;   // 从站 / 监听型主站 / 真发已关闭：只拦截
    }
    return record(out, pErr);   // 拦下：校验通过即成功
}

// 20261031 ZJH 触发工位：试跑从不真触发，只记本来要按哪个件号触发哪个工位
// 20261101 ZJH P2-4：通道在不在方案的通道表里——问这一轮的校验件（与产线同一张表）；没有校验件（不会发生：执行器只在有校验件时注入本对象）答「在」
bool TrialCommAccess::hasChannel(const QString& strChannel) {
    return !m_plan.pDryRun || m_plan.pDryRun->hasChannel(strChannel, nullptr);   // 20261101 ZJH 只要真假、不要原因
}

bool TrialCommAccess::triggerStation(const QString& strStation, quint64 nPartNo, QString* pErr) {
    TrialOutput out;   // 这一次调用的记录
    out.kind = TrialOutput::Kind::TriggerStation;  // 20261031 ZJH 触发工位
    out.strNode = m_strNode;       // 20261031 ZJH 记在当前节点名下
    out.strChannel = strStation;   // 20261011 ZJH 目标工位名放在通道名那一格（结果页、清单照原样列）
    out.nPartNo = nPartNo;         // 20261031 ZJH 本来要用的件号
    out.bLive = false;             // 20261011 ZJH 从不真触发
    out.bOk = true;                // 20261011 ZJH 给算子的返回值：照「拦下但校验通过」算成功（产线那边才真去问目标收不收）
    // 20261031 ZJH 说明为什么没触发
    out.strNote = QCoreApplication::translate("quartz::ui::TrialComm", "试跑不触发别的工位");
    return record(out, pErr);      // 20261031 ZJH 记下，给算子交回成功
}

// 20261031 ZJH 发字节：先查通道、再按产线口径校验并算出上线字节，过了按模式拦下或真发
bool TrialCommAccess::sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) {
    if (!m_plan.pDryRun) {   // 防御：同 writeWords
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TrialComm", "试跑没有通信校验件（内部错误）");
        return false;  // 20261031 ZJH 没有校验件：拒
    }
    TrialOutput out;   // 这一次调用的记录
    out.kind = TrialOutput::Kind::SendBytes;  // 20261031 ZJH 发字节
    out.strNode = m_strNode;                  // 20261031 ZJH 记在当前节点名下
    out.strChannel = strChannel;              // 20261031 ZJH 通道名照原样
    out.bytes = data;   // 校验不过时记算子给的载荷；过了换成上线字节
    QString strErr;     // 20261031 ZJH 校验或真发失败的原因
    if (!m_plan.pDryRun->hasChannel(strChannel, &strErr)) {   // 通道名写错：照产线原文
        out.bOk = false;  // 20261031 ZJH 判失败
        out.strError = strErr;  // 20261031 ZJH 原因用产线原文
        return record(out, pErr);  // 20261031 ZJH 记下并把失败交给算子
    }
    QByteArray wire;   // 真正会上线的字节（协议套壳后）
    if (!m_plan.pDryRun->checkSend(strChannel, data, &wire, &strErr)) {   // 从站不发字节等：产线也会失败
        out.bOk = false;  // 20261031 ZJH 判失败
        out.strError = strErr;         // 20261031 ZJH 原因用产线原文
        return record(out, pErr);      // 20261031 ZJH 记下并把失败交给算子
    }
    if (data.isEmpty()) return true;   // 主站空载荷：产线直接成功、一个字节都不发（从站在上面已经恒失败）——不记
    out.bytes = wire;                  // 20261031 ZJH 记录换成上线字节（套壳后）
    // 20261031 ZJH 这一轮允许真发
    if (m_plan.pLive) {
        InFlightGuard guard(m_plan.pGate.get());   // 先登记在途，再看撤销令牌
        QString strNote;               // 20261031 ZJH 不能真发的原因
        // 20261031 ZJH 这条通道此刻能真发（发受范围限制）
        if (liveFor(strChannel, &strNote, true)) {
            out.bLive = true;          // 20261031 ZJH 记为走了真通道
            out.bOk = m_plan.pLive->sendBytes(strChannel, data, &strErr);   // 真发：载荷交给通道，套壳由通道自己做（与上面算出来的上线字节同一协议配置）
            if (!out.bOk) out.strError = strErr;  // 20261031 ZJH 真发失败记原因
            auditLive(out);   // 当场记审计
            return record(out, pErr);             // 20261031 ZJH 记下，真发的结果交给算子
        }
        out.strNote = strNote;   // 只拦截的原因
    }
    return record(out, pErr);   // 拦下：校验通过即成功
}

// 20261031 ZJH 读字：先查通道与校验，能真读才读，否则判失败、不给占位值
bool TrialCommAccess::readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) {
    if (!m_plan.pDryRun) {   // 防御：同 writeWords
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TrialComm", "试跑没有通信校验件（内部错误）");
        return false;  // 20261031 ZJH 没有校验件：拒
    }
    TrialOutput out;   // 这一次调用的记录
    out.kind = TrialOutput::Kind::ReadWords;  // 20261031 ZJH 读字
    out.strNode = m_strNode;                  // 20261031 ZJH 记在当前节点名下
    out.strChannel = strChannel;              // 20261031 ZJH 通道名照原样
    out.nAddress = nAddress;                  // 20261031 ZJH 起始地址
    out.nCount = nCount;                      // 20261031 ZJH 请求的字数
    QString strErr;  // 20261031 ZJH 校验或真读失败的原因
    if (!m_plan.pDryRun->hasChannel(strChannel, &strErr)) {   // 通道名写错：照产线原文（产线也是先查通道再看输出指针）
        out.bOk = false;                      // 20261031 ZJH 判失败
        out.strError = strErr;                // 20261031 ZJH 原因用产线原文
        return record(out, pErr);             // 20261031 ZJH 记下并把失败交给算子
    }
    if (!pOut) return false;   // 与产线通道同：没有输出位置直接失败
    pOut->clear();             // 失败时不留半份数据（算子可能只看返回值就用它）
    if (!m_plan.pDryRun->checkRead(strChannel, nAddress, nCount, &strErr)) {   // 数量不对 / 编不出读请求：产线也会失败
        out.bOk = false;       // 20261031 ZJH 判失败
        out.strError = strErr;  // 20261031 ZJH 原因用产线原文
        return record(out, pErr);  // 20261031 ZJH 记下并把失败交给算子
    }
    QString strNote;   // 没真读的原因
    // 20261031 ZJH 这一轮允许真发（真读也走它）
    if (m_plan.pLive) {
        InFlightGuard guard(m_plan.pGate.get());   // 先登记在途，再看撤销令牌
        if (liveFor(strChannel, &strNote, false)) {   // 20260929 ZJH ③ 修复：读不受真发范围限制
            out.bLive = true;                      // 20261031 ZJH 记为走了真通道
            out.bOk = m_plan.pLive->readWords(strChannel, nAddress, nCount, pOut, &strErr);   // 真读
            if (out.bOk) out.words = *pOut;        // 20261031 ZJH 真读成功：记下读数
            else out.strError = strErr;            // 20261031 ZJH 真读失败：记原因
            return record(out, pErr);   // 读不进审计（见 auditLive）
        }
    }
    // 20260927 ZJH ③ 设计修订 v2（③-c'）：没真读就**失败**，不给占位值——占位的 0 会经单跑旧表、图集定限、真发写出变成真数
    out.bOk = false;
    // 20261031 ZJH 没有原因时提示打开「试跑真发」，有原因（从站、已撤销等）就照写
    out.strError = strNote.isEmpty()
                       ? QCoreApplication::translate("quartz::ui::TrialComm", "试跑不读 PLC：通道 %1 地址 %2 共 %3 个字没有读——要读真值请打开「试跑真发」").arg(strChannel).arg(nAddress).arg(nCount)
                       : QCoreApplication::translate("quartz::ui::TrialComm", "试跑没有读通道 %1：%2").arg(strChannel, strNote);
    return record(out, pErr);  // 20261031 ZJH 记下，给算子交回失败
}

}   // namespace quartz::ui
