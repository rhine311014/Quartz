// 20261015 ZJH Q13a-T2 产线运行时的生命周期步骤（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3.1）。
// lineAssemble 是原 main.cpp 的 assembleOnly 原样搬过来（含历次注释），lineStart 是原顶栏启动与 assembleAndStart 启动段合一
#include "LineSteps.h"

#include "AlarmBridge.h"         // 20260905 ZJH S2-b Task 3：相机链路告警投递主线程的桥
#include "AlignAssembler.h"      // 20261006 ZJH BV 对位 P1-4D：对位接线
#include "AssemblyAssembler.h"   // 20261010 ZJH Q1 装配工位组合根
#include "LinkAssembler.h"       // 20260914 ZJH HC7：主从接线
#include "LinkBridge.h"          // 20260914 ZJH 主从三个推送出口 → 主线程信号
#include "Logger.h"              // 20261015 ZJH QZ_LOGx
#include "SignalBridge.h"        // 20260903 ZJH 记录出口
#include "SimCamera.h"           // 20261015 ZJH SimCameraConfig
#include "SolutionAssembler.h"   // 20261015 ZJH 装配器
#include "StationFrameSource.h"  // 20261026 ZJH P2-c1：stationTriggerCameras（工位一次触发要戳的相机）
#include "LineResults.h"         // 20261015 ZJH Q13d-T4：结果汇集器、结果区清单
#include "LineVerdict.h"         // 20261026 ZJH P2-e1：单机整线判定
#include "Clock.h"               // 20261026 ZJH P2-e1：foundation::nowUs（交记录的时刻）
#include "SolutionInterface.h"   // 20261015 ZJH Q13d-T4：收齐开放参数（迭代参数对位）
#include "StationRunner.h"       // 20261015 ZJH Q13d-T4：会话覆盖、软触发
#include "AsmSlots.h"            // 20261015 ZJH Q13d-T4：记录工位的归属键

#include <QCoreApplication>
#include <QSet>
#include <charconv>   // 20261015 ZJH Q13d 评审 A-M4：单精度最短十进制（std::to_chars）
#include <cmath>

namespace quartz::app {

namespace {   // 20261026 ZJH P2-e1：整线判定的辅助

// 20261026 ZJH P2-e1 整线判定换一段：参与工位按此刻的方案定（pOnly 非空 = 只算其中这几个：单次运行这一单的工位）；
// 方案里有主从时本机不判、参与工位为空（主机有自己的整线判定 PartAggregator，评审 I1：两条整线条不同时露）
void resetLineVerdict(const LineStepDeps& deps, const QStringList* pOnly) {
    if (!deps.pLineVerdict || !deps.pSol) return;   // 20261026 ZJH 没接（用例）
    QStringList lstVerdict;                          // 20261026 ZJH 这一段的参与工位
    const bool bLinkActive = deps.pLink && deps.pLink->isActive();   // 20261026 ZJH 方案里有没有主从
    if (!bLinkActive) {  // 20261031 ZJH 有主从时本机不判，参与工位留空
        for (const QString& strSt : vision::lineVerdictStations(*deps.pSol)) {  // 20261031 ZJH 逐个按方案算出的参与工位
            if (!pOnly || pOnly->contains(strSt)) lstVerdict << strSt;   // 20261026 ZJH 限定了就只收其中的
        }
    }
    deps.pLineVerdict->reset(lstVerdict, vision::lineVerdictTimeoutUs(*deps.pSol, lstVerdict));   // 20261026 ZJH 清零、交界面
}

}   // namespace

// 20261031 ZJH 装配一次产线：核冲突、装配器、主从、对位、装配工位，再挂各条发布与回调
bool lineAssemble(const LineStepDeps& deps, QString* pErr) {
    // 20261015 ZJH 必需的三样缺一样就不装（组合根接错的那种，当场点名）
    if (!deps.pSa || !deps.pSol || !deps.pCamTemplate) {
        if (pErr) *pErr = QStringLiteral("产线步骤没接全（装配器 / 方案 / 相机模板）");   // i18n: skip（组合根接线错，只进日志）
        return false;  // 20261031 ZJH 不装
    }
    SolutionAssembler& assembler = *deps.pSa;   // 20261015 ZJH 下面沿用原 main 的名字，便于对照
    vision::Solution& solution = *deps.pSol;    // 20261031 ZJH 当前方案
    QString strStepErr;  // 20261031 ZJH 各步失败原因共用
    // 20261015 ZJH Q13a 评审 B-I5：方案的通道与产线控制块抢同一个串口 / 监听端口——不装、点名（两边都只会静默重连，现场看不出原因）。
    // 开机、换型、重装都经这里，换型后的新方案同样核
    if (deps.fnCommCheck && !deps.fnCommCheck(solution.comm, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("comm conflict: %1").arg(strStepErr));  // 20261031 ZJH 日志点名冲突
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不装
    }
    // 20261018 ZJH Q13e-T3（设计 R1）：方案的 IO 设备与 IO 控制线是同一台——不装、点名（两个句柄开同一张卡的行为取决于插件）。
    // 开机、换型、重装都经这里
    if (deps.fnIoCheck && !deps.fnIoCheck(solution.io, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("io conflict: %1").arg(strStepErr));   // 20261018 ZJH 日志点名冲突的设备
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案装配失败：%1").arg(strStepErr);   // 20261018 ZJH 原因交回调用方
        return false;   // 20261018 ZJH 不装
    }
    // 20261011 ZJH Q2a-T5 旧版本存的装配工位主干先升级（少了新段时装配器会拒装）：同名节点参数照留、方案置脏
    if (deps.pAsm) deps.pAsm->upgradeTrunks(&solution);
    // 20261010 ZJH Q1 装配：虚拟场景要在装配器开相机之前画好参考图与首帧（模拟相机打开时扫文件夹、粗定位实例化时读参考图）
    if (deps.pAsm && !deps.pAsm->prepare(solution, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("assembly prepare: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位准备失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不装
    }
    if (!assembler.build(solution, *deps.pCamTemplate, &strStepErr)) {  // 20261031 ZJH 装配器按方案与相机模板建相机与工位
        // 20260903 ZJH 终审 I1（原样保留）：装配失败不能只写一行日志就继续。build() 失败时容器已被清空（Ruling 13），窗口会显示
        // 「（空方案）」——用户加载的明明是有工位的方案，看到的却是「没配工位」的字样，唯一线索埋在日志文件里。
        // 20261015 ZJH Q13a：界面模式不再弹框退出，产线进出错态、报警台账记原因（设计 §3.4）
        QZ_LOGE("main", QStringLiteral("assemble: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;                   // 20261031 ZJH 不装
    }
    assembler.bindSolution(solution);   // 20260903 ZJH 终审 I4：接上 §5.6 热更新链的中间一跳，S1 的属性表直接可用
    // 20260914 ZJH HC7：主从接线。方案里没有 link 段（出货方案都没有）时它什么都不建、直接成功，
    // 单机路径一行网络代码都不跑。失败当场报——「工位派给了一台没配的从机」这种错必须在
    // 装配期炸出来，留到运行期的表现是那一站永远没有结果
    if (deps.pLink && !deps.pLink->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("link: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "主从装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不装
    }
    // 20261006 ZJH BV 对位 P1-4D：对位接线排在装配器 build 之后（位置工位与 PLC 通道要从它那里取），与 linkAsm 同法每次装配都重建；
    // 结构配置没变的 BV 工位沿用原引擎（只把 PLC 适配器重新绑到新通道上）。方案没有 align 段时什么都不建。
    // 不另调 setPublisher：引擎经位置端口按请求取结果，不抢发布回调。第一次 build 时把拆工位钩子挂到装配器上——
    // 之后每条重装路径（应用拓扑、编辑器重装、换型、标定重装、设备窗口重建、从机收推送、退出）的 stopAll / build 都先停引擎、关端口
    if (deps.pAlign && !deps.pAlign->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("align: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不装
    }
    // 20261006 ZJH BV 对位 P1-4D：位置工位只许对位引擎驱动——主从件号源也给它软触发的话，两边抢同一帧
    //（引擎上膛之后到的第一帧不论谁触发都归引擎，件号源那一件就少一条结果；反过来引擎的请求上不了膛）
    if (deps.pAlign && deps.pLink) {
        for (const QString& strSt : deps.pAlign->positionStations()) {  // 20261031 ZJH 逐个对位位置工位
            // 20261006 ZJH 这个位置工位同时由件号源驱动：装配期点名失败
            if (deps.pLink->drivesStation(strSt)) {
                // 20261006 ZJH 评审 F2：对位已经装好、门也开着——作废它，不让下一次「启动」绕过这条拒绝、让引擎与件号源同时驱动这个工位
                deps.pAlign->discard();
                QZ_LOGE("main", QStringLiteral("align: 工位 %1 同时被件号源驱动").arg(strSt));  // 20261031 ZJH 记错误日志
                // 20261031 ZJH 原因交回调用方：点名工位
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位装配失败：工位「%1」既是对位位置工位、又由主从件号源驱动").arg(strSt);
                return false;  // 20261031 ZJH 不装
            }
        }
    }
    // 20261010 ZJH Q1 装配：装配工位接线排在对位之后（同法：运行器与通信通道要从装配器取）；方案没有装配工位时什么都不建
    if (deps.pAsm && !deps.pAsm->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("assembly: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不装
    }
    const bool bLinkActive = deps.pLink && deps.pLink->isActive();   // 20261015 ZJH 方案里有没有主从
    // 20260914 ZJH 跨线协调（架构线 → 界面线）：主从三个推送出口**在 build 之后、start 之前**挂上桥。
    // 为什么必须在这里而不是 main() 末尾——实测踩过：主机装配完成到「从机A：握手中 → 已上线」只隔几毫秒，
    // 全部发生在启动里；回调若挂在它之后，那两次转变发生时回调还是空的，屏幕上永远看不到
    // 这条链路（日志里却记得清清楚楚，正是最难往回查的那种不一致）。
    // 另外 setVerdictSink 要求聚合器已建（build 里建的），而换型/应用拓扑会**重建**聚合器——挂在这里，
    // 每次重建都会重挂，不会在换型之后悄悄丢掉全线判定
    if (deps.pLinkBridge && bLinkActive) {
        ui::LinkBridge* pB = deps.pLinkBridge;   // 20261031 ZJH 主从链路桥，下面几个回调按值捕获
        deps.pLink->setLinkStateFn([pB](const QString& strLink, link::SessionState state) {  // 20261031 ZJH 链路状态变化时投给界面
            pB->postLinkState(strLink, state);   // 链路线程调，桥内部转投主线程
        });
        deps.pLink->setPartAlignFn([pB](const QString& strStation, bool bAligned, const QString& strWhy) {  // 20261031 ZJH 件号对齐结果投给界面
            pB->postPartAlign(strStation, bAligned, strWhy);  // 20261031 ZJH 工位、对没对上、原因
        });
        deps.pLink->setVerdictSink([pB](const link::PartVerdict& v) {  // 20261031 ZJH 整件判定投给界面
            pB->postVerdict(v);   // 汇总线程调（架构线点名的唯一例外），同样转投主线程
        });
        // 20260914 ZJH 把此刻的快照也推一遍：重建之后链路可能已经在某一档上（应用拓扑时链路不断），
        // 若只等下一次转变，屏幕会一直空到它再变一次为止
        const auto mapStates = deps.pLink->linkStates();
        for (auto it = mapStates.cbegin(); it != mapStates.cend(); ++it) pB->postLinkState(it.key(), it.value());  // 20261031 ZJH 逐条补推此刻的链路状态
        // 20261018 ZJH Q13f-T5（设计 R9）：【主机侧】那头从机的产线状态（链路线程调，桥内部转投主线程）；此刻的快照也推一遍
        deps.pLink->setSlaveLineFn([pB](const QString& strLink, const LinkAssembler::SlaveLine& line) {
            pB->postSlaveLine(strLink, line.bKnown, static_cast<int>(line.nBits), line.strError);  // 20261019 ZJH 只传内建类型（不注册元类型）
        });
        const auto mapLines = deps.pLink->slaveLines();   // 20261018 ZJH 快照
        for (auto it = mapLines.cbegin(); it != mapLines.cend(); ++it) pB->postSlaveLine(it.key(), it.value().bKnown, static_cast<int>(it.value().nBits), it.value().strError);  // 20261019 ZJH 逐条补推
    }
    // 20260914 ZJH 记录**扇给两条链**：界面那条照旧，主从这条是新加的。
    // LinkAssembler 刻意不抢这个回调（见它的类注释 ②）——抢过来运行画面就没图了
    // 20261015 ZJH Q13d-T4：第三条链——结果汇集器（作业的结果、PLC 结果区）。同主从那条：每次装配重挂，重装之后不丢
    // 20261026 ZJH P2-e1：整线判定的参与工位按此刻的方案定（重装 = 方案可能变了）；在等的件作废、计数从头算
    resetLineVerdict(deps, nullptr);
    if (bLinkActive || deps.pResultHub || deps.pLineVerdict) {       // 20261031 ZJH 有任一条额外的链就要扇出
        vision::RecordPublisher uiPublish = deps.pBridge ? deps.pBridge->publisher() : vision::RecordPublisher();   // 20261015 ZJH 用例不接界面时只扇别的
        LinkAssembler* pLink = bLinkActive ? deps.pLink : nullptr;   // 20261015 ZJH 没有主从时不扇
        vision::LineResultHub* pHub = deps.pResultHub;               // 20261015 ZJH Q13d-T4：没接时为空
        vision::LineVerdictHub* pVerdict = deps.pLineVerdict;        // 20261026 ZJH P2-e1：没接时为空
        assembler.setPublisher([uiPublish, pLink, pHub, pVerdict](const vision::RunRecord& rec) {   // 20261015 ZJH 一条记录按值捕获的几条链依次扇出
            if (uiPublish) uiPublish(rec);     // 20261031 ZJH 界面那条：运行画面
            if (pLink) pLink->onRecord(rec);   // 20261015 ZJH 有主从链路才交给主从
            if (pHub) pHub->onRecord(rec);   // 20261015 ZJH 工位线程上：汇集器锁内归并、锁外交收件人（不阻塞）
            if (pVerdict) pVerdict->onRecord(rec, foundation::nowUs());   // 20261026 ZJH P2-e1：整线判定（锁内归件、锁外交结论；不阻塞）
        });
    } else if (deps.pBridge) {               // 20261031 ZJH 没有额外的链，只接界面
        assembler.setPublisher(deps.pBridge->publisher());                // 20261031 ZJH 界面的发布回调直接给装配器
    }
    // 20261015 ZJH Q13d-T4：结果区清单（全方案本机工位、核对没问题的开放结果）——装配完设一次，开放标记改了经装配器的监听再算
    if (deps.pResultHub) {   // 20261015 ZJH 接了汇集器才算清单、挂监听
        lineRefreshResultLayout(deps);   // 20261015 ZJH 装配完当场算一次结果区清单
        assembler.setExposesListener([deps] { lineRefreshResultLayout(deps); });   // 20261015 ZJH 按值捕依赖（全是借用指针）
    }
    // 20260905 ZJH S2-b Task 3：相机链路变化（掉线进入重连/重连恢复）转发给告警桥。装配器只认回调，不认识
    // alarmBridge 是谁——组合根负责把两层粘起来，两层互相都不认识对方的类型。窗口订阅 alarmBridge 的信号槽接线在 main() 里，
    // 这里只保证告警一路投递到桥、桥稳定发出 Qt 信号
    if (deps.pAlarmBridge) {
        ui::AlarmBridge* pAlarm = deps.pAlarmBridge;  // 20261031 ZJH 告警桥，按值捕获
        assembler.setCameraLinkCallback(              // 20261031 ZJH 相机链路变化时转发给告警桥
            [pAlarm](const QString& strCam, vision::CameraLink state, int nAttempt, int nReconnects, const QString& strDetail) {
                pAlarm->postCameraLink(strCam, state, nAttempt, nReconnects, strDetail);   // 监视线程调，桥内部转投主线程
            });
    }
    // 20261021 ZJH HC13-P3（设计 R3-1 / R3-2）：出结果的工位打开漏检记录（运行器自己只认硬触发单帧工位：一帧一件、丢了就是这一件没检）。
    // 装配工位 / 拍照位置 / 记录 / 对位位置工位不在出结果工位里（它们由引擎按请求驱动，丢帧由请求超时兜）
    for (const QString& strJob : lineJobStations(deps)) {
        if (vision::StationRunner* pJob = assembler.runner(strJob)) pJob->setMissedPartRecords(true);  // 20261031 ZJH 有执行器才打开漏检记录
    }
    // 20261018 ZJH Q13f-T3（设计 R1）：从机链路随装配起（不随运行 / 停止）——停着的从机主机也连得上、推得下流程、发得下启动；
    // 工位门关着（起线才开）。主机 / 单机什么都不做。排在全部接线之后：链路一起来主机就可能推流程、发命令
    if (bLinkActive && !deps.pLink->startEndpoint(&strStepErr)) {
        QZ_LOGE("main", QStringLiteral("link endpoint: %1").arg(strStepErr));   // 20261018 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "主从链路启动失败：%1").arg(strStepErr);   // 20261018 ZJH 装配失败（产线进出错态）
        return false;  // 20261019 ZJH 装配失败
    }
    return true;       // 20261031 ZJH 装配完成
}

// 20261031 ZJH 起产线：主从链路、工位与相机、装配工位，最后按需起对位引擎，任一步失败就回滚
bool lineStart(const LineStepDeps& deps, bool bStartAlign, QString* pErr) {
    if (!deps.pSa || !deps.pSol) {  // 20261031 ZJH 依赖没接全
        if (pErr) *pErr = QStringLiteral("产线步骤没接全（装配器 / 方案）");   // i18n: skip（组合根接线错）
        return false;               // 20261031 ZJH 不起
    }
    SolutionAssembler& assembler = *deps.pSa;                    // 20261031 ZJH 方案装配器
    QString strStepErr;             // 20261031 ZJH 各步失败原因共用
    // 20260907 ZJH 终审 I3：「应用到运行」的 build() 失败会清空装配容器（resetContainers），而
    // startAll() 在空容器上恒返回真并置 m_bStarted——一个工位都没有，那个"挨个启动"的循环体一次
    // 都不进，按钮从此显示「运行中」却一帧不来，操作员会以为是相机坏了。先拦住，把真正的处置方式说出来
    // 20261015 ZJH Q13a：运行时在这种情况下已是「未装配 / 出错」，启动命令到不了这里；留着做第二道防线。
    // Q13a 评审 A-I1：口径同运行时判「有工位」——纯主机（本机零工位、工位全派给从机）照样能起（链路与件号源在下面起）
    if (!lineHasStations(deps)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案未装配：上一次装配失败，修好原因后复位或重新应用");  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    // 20261012 ZJH Q9a 评审 A-I8：「停止」的拆工位钩子把装配工位的接线整批退役了——不重装就「启动」时按方案重接
    //（运行器与通道还是这一代的）；刚装配过的什么都不做。原来顶栏「停止 → 启动」、开机不自动运行之后，机器人请求监听与 PLC 命令字轮询再也起不来
    if (deps.pAsm && !deps.pAsm->rewireForStart(*deps.pSol, assembler, &strStepErr)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位装配失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    // 20260914 ZJH 链路先起、工位后起：链路起来只是开始连（连不上就退避重试，不阻塞），
    // 而工位一起来就可能出结果——那时链路已经在了，第一条结果就不会白白进失联缓冲
    // 20261019 ZJH Q13f 评审 B-I2：从机的工位门等全部起来再开（下面两处成功出口）——门开早了，主机的触发、改参会派到正在起 / 回滚时正在停的工位上
    if (deps.pLink && !deps.pLink->start(&strStepErr, /*bOpenStations*/false)) {   // 20261018 ZJH Q13f-T3：从机链路随装配已经起了（这里只置起线）
        QZ_LOGE("main", QStringLiteral("link start: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "主从链路启动失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    // 20261026 ZJH P2-e1：开线——整线判定清零（停线前在等的件不和这一段的混；计数从头算）
    resetLineVerdict(deps, nullptr);
    if (!assembler.startAll(&strStepErr)) {  // 20261031 ZJH 起全部工位与相机
        // 20260929 ZJH ③ 修复（P0-2）：链路跟着停——启动失败时它还留着：件号源照旧每 20 ms 往已经回滚的通道池里投，
        // 下次「启动」还会报一句误导的「链路 X 启动失败」。20261018 ZJH Q13f-T3：从机只关门（链路随装配在，停着也要连得上）
        if (deps.pLink) deps.pLink->stopLine();
        // 20260903 ZJH 终审 I1：相机打不开/取流失败同理——「软件开起来了但一台相机没接，界面不说话」是产线最怕的那种
        QZ_LOGE("main", QStringLiteral("start: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "工位或相机启动失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    // 20261010 ZJH Q1 装配：工位起来之后起 PLC 命令字轮询与机器人请求监听（与对位引擎留不留着停无关，排在那个早退之前）。
    // 20261015 ZJH Q13a：换型的启动回调原来漏了这一步（换型 / 回滚后装配工位不接 PLC 与机器人命令）——三条路现在都是这一份
    if (deps.pAsm && !deps.pAsm->start(&strStepErr)) {
        if (deps.pLink) deps.pLink->stopLine();   // 20261018 ZJH Q13f-T3：从机只关门（20261019 ZJH Q13f 评审 A-M1：排在停工位之前，同 lineStop）
        assembler.stopAll();                      // 20261031 ZJH 回滚：停已起的工位与相机
        QZ_LOGE("main", QStringLiteral("assembly start: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位启动失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    // 20261006 ZJH BV 对位 P1-6b：调用方要求对位留着停（导入前对位就停着）：产线起来即成功
    // 20261006 ZJH BV 对位 P1-4D：引擎最后起——位置工位与通道都已在跑，引擎一起来就可能轮询到 PLC 指令、请工位拍照。
    // 起不来就整条回滚（产线不能带着「以为在对位」跑）：stopAll 的拆工位钩子顺带关掉位置端口
    // 20261019 ZJH Q13f 评审：两条成功出口合成一条（开从机工位门那一句只写一次）——对位留着停 / 没有对位时不起引擎，直接到下面
    if (bStartAlign && deps.pAlign && !deps.pAlign->start(&strStepErr)) {
        if (deps.pLink) deps.pLink->stopLine();   // 20261018 ZJH Q13f-T3：从机只关门（20261019 ZJH Q13f 评审 A-M1：排在停工位之前）
        assembler.stopAll();                      // 20261031 ZJH 回滚：停已起的工位与相机
        QZ_LOGE("main", QStringLiteral("align start: %1").arg(strStepErr));  // 20261031 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位引擎启动失败：%1").arg(strStepErr);  // 20261031 ZJH 原因交回调用方
        return false;  // 20261031 ZJH 不起
    }
    if (deps.pLink) deps.pLink->openStations();   // 20261019 ZJH Q13f 评审 B-I2：全部起来了：开从机的工位门
    return true;       // 20261031 ZJH 全部起来了
}

// 20261031 ZJH 停产线：对位引擎、主从、工位依次停，整线判定作废半截的件
void lineStop(const LineStepDeps& deps) {
    // 20261006 ZJH BV 对位 P1-4D：引擎先停（急停语义：停机中不回复 PLC，线程收尾写一次「挂起」），通道随后由 stopAll 停
    if (deps.pAlign) deps.pAlign->stop();
    // 20260914 ZJH 停时链路先：不让从机按旧方案继续上报（换型、重装都按这个顺序）。
    // 20261018 ZJH Q13f-T3（设计 R1 / R2）：从机只关工位门（等在途的触发派完），链路照旧在——停着的从机主机也连得上；主机照旧停链路
    if (deps.pLink) deps.pLink->stopLine();
    // 20260904 ZJH stopAll() 没有失败这一说（挨个停相机与工位，各自内部幂等）；拆工位钩子先让装配工位不接新命令、中止、等收尾
    if (deps.pSa) deps.pSa->stopAll();
    if (deps.pLineVerdict) deps.pLineVerdict->stopped();   // 20261026 ZJH P2-e1 评审 I6：工位都停了——半截的件作废（定时器不再把它判成「缺 X」）
}

// 20261031 ZJH 重装前的停：先停链路，对位不急停而由拆工位钩子按序收尾
void lineStopForRebuild(const LineStepDeps& deps) {
    // 20260914 ZJH 停时链路先：不让从机按旧方案继续上报（换型、重装都按这个顺序）
    if (deps.pLink) deps.pLink->stop();
    // 20261006 ZJH 对位不先急停：stopAll 最前面的拆工位钩子暂停收指令 → 关端口 → 共同截止内等在途指令把失败回给 PLC → 停（评审 F7 的口径，
    // 见 AlignWiring::rebuild 的注释；20261015 ZJH Q13a 评审 A-I4：九条路收口时一度改成了急停，这里恢复）
    if (deps.pSa) deps.pSa->stopAll();
    if (deps.pLineVerdict) deps.pLineVerdict->stopped();   // 20261026 ZJH P2-e1 评审 I6：同上
}

// 20261031 ZJH 有没有工位可起：本机有，或主机派给了从机
bool lineHasStations(const LineStepDeps& deps) {
    if (deps.pSa && !deps.pSa->stationNames().isEmpty()) return true;   // 20261015 ZJH 本机有工位
    return deps.pLink && deps.pLink->hasRemoteStations();              // 20261015 ZJH 主机派给从机的工位（装配器跳过 executor 不是 local 的）
}

// 20261031 ZJH 卸载产线：停下后拆掉对位、主从与装配容器，之后只能复位重装
void lineRelease(const LineStepDeps& deps) {
    lineStop(deps);   // 20261015 ZJH 先停
    // 20261015 ZJH 再拆：对位作废（引擎拆掉、端口关掉）→ 主从清空（链路线程、件号源、执行器）→ 装配容器回到从未装配（相机、IO、运动设备、通道关掉）。
    // 顺序同正常重装（装配器 build 之前对位 / 主从先放手），拆完谁都不再持着工位与通道的指针；之后只有复位（重新装配）能回来
    if (deps.pAlign) deps.pAlign->discard();
    if (deps.pLink) deps.pLink->release();  // 20261031 ZJH 主从清空
    if (deps.pSa) deps.pSa->releaseAll();   // 20261031 ZJH 装配容器回到从未装配
}

// ---------------------------------------------------------------------------
// 20261015 ZJH Q13d-T4 单次运行、迭代参数、结果区清单
// ---------------------------------------------------------------------------

QStringList lineJobStations(const LineStepDeps& deps) {
    if (!deps.pSa || !deps.pSol) return {};   // 20261015 ZJH 没接全：没有
    QSet<QString> setDriven;   // 20261015 ZJH 由别的引擎驱动的工位
    if (deps.pAsm) {   // 20261015 ZJH 接了装配工位引擎才有拍照位置工位
        for (const QString& s : deps.pAsm->positionStations()) setDriven.insert(s);   // 20261015 ZJH 装配工位的拍照位置工位
    }
    QStringList lst;   // 20261015 ZJH 出结果的工位
    for (const QString& strName : deps.pSa->stationNames()) {   // 20261015 ZJH 装配器里的本机工位（远程的不在这里）
        const vision::StationDef* pDef = deps.pSol->station(strName);   // 20261015 ZJH 定义
        if (!pDef) continue;                                            // 20261015 ZJH 方案里没了（不会：装配器按方案建的）
        if (vision::isAssemblyStation(*pDef)) continue;                 // 20261015 ZJH 装配工位（节拍器来源，PLC / 机器人命令驱动）
        if (pDef->extra.contains(QLatin1String(assembly::kRecordOwnerKey))) continue;   // 20261015 ZJH 记录工位（跟着拍照位置）
        if (setDriven.contains(strName)) continue;                      // 20261015 ZJH 拍照位置工位
        if (deps.pAlign && deps.pAlign->usesStation(strName)) continue;  // 20261015 ZJH 对位位置工位
        lst << strName;   // 20261015 ZJH 收下
    }
    return lst;   // 20261015 ZJH 交回
}

// 20261015 ZJH 单次运行起：只起装配器，再把软触发 / 硬触发同步的参与工位全部上膛、按触发源各戳一次
bool lineSingleStart(const LineStepDeps& deps, const QStringList& lstStations, QString* pErr) {
    if (!deps.pSa || !deps.pSol) {   // 20261015 ZJH 装配器或方案没接：起不了
        if (pErr) *pErr = QStringLiteral("产线步骤没接全（装配器 / 方案）");   // i18n: skip（组合根接线错）
        return false;   // 20261015 ZJH 失败（原因已写）
    }
    SolutionAssembler& assembler = *deps.pSa;   // 20261015 ZJH 装配器
    QString strStepErr;                          // 20261015 ZJH 一步的原因
    // 20261015 ZJH 只起装配器：相机、工位线程、方案通道（装配工位的 PLC 轮询与机器人监听、对位、主从链路都不起——单次运行不用它们，
    // 它们驱动的工位也不参与）。拆工位钩子在 stopAll 里照常收
    // 20261026 ZJH P2-e1：单次运行——整线判定只算这一单的参与工位（在其中的检测 / 装配工位），清零（一单一件：累计「通过 1 / 共 1」）
    resetLineVerdict(deps, &lstStations);
    if (!assembler.startAll(&strStepErr)) {   // 20261015 ZJH 起装配器（相机、工位线程、方案通道）失败
        QZ_LOGE("main", QStringLiteral("single start: %1").arg(strStepErr));   // 20261015 ZJH 记错误日志
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "工位或相机启动失败：%1").arg(strStepErr);   // 20261015 ZJH 给调用方的原因
        return false;   // 20261015 ZJH startAll 失败自己回滚
    }
    // 20261015 ZJH 软触发 / 硬触发同步的参与工位由作业戳；连续 / 硬触发 / IO 的等各自的帧。
    // Q13d 评审 B-I1（设计 R2「同一台相机只戳一次」）：先全部上膛、再按触发源只戳一次——一帧经扇出进每个已上膛工位的队列。
    // 原来逐个工位 softTrigger：共用相机多曝光几张，同一根同步线连打脉冲时第二个撞最小间隔被拒、整单进出错态
    QVector<vision::StationRunner*> vecArmed;   // 20261015 ZJH 上过膛的（按参与顺序）
    QStringList lstArmedNames;                  // 20261015 ZJH 与 vecArmed 同序的工位名（报错点名用）
    QStringList lstFireKeys;                    // 20261015 ZJH 与 vecArmed 同序的触发源键（空 = 不用戳：多帧采集工位由工作线程自己按步拍）
    for (const QString& strName : lstStations) {   // 20261015 ZJH 第一轮：逐个参与工位上膛、算出触发源
        const vision::StationDef* pDef = deps.pSol->station(strName);   // 20261015 ZJH 定义
        vision::StationRunner* pRunner = assembler.runner(strName);      // 20261015 ZJH 运行实例
        if (!pDef || !pRunner) continue;   // 20261015 ZJH 不会：参与工位来自装配器
        if (pDef->trigger != vision::TriggerMode::Software && pDef->trigger != vision::TriggerMode::HwSync) continue;   // 20261015 ZJH 不由作业戳
        if (!pRunner->armTrigger(0)) {   // 20261015 ZJH 上不了膛（工位刚起来不该忙）：整条回滚
            assembler.stopAll();   // 20261015 ZJH 回滚到停着
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "单次运行：工位「%1」触发不出去").arg(strName);   // 20261015 ZJH 点名上不了膛的工位
            return false;   // 20261015 ZJH 失败（原因已写）
        }
        QString strKey;   // 20261015 ZJH 触发源：工位的触发函数戳的是什么（同 SolutionAssembler::build 装的触发函数）
        if (!pDef->vecCaptureSteps.isEmpty()) {   // 20261015 ZJH 有采集序列（多帧采集）
            strKey.clear();   // 20261015 ZJH 多帧采集：上膛即登记了一组，工作线程按步改参、触发、收帧——不用戳
        } else if (pDef->trigger == vision::TriggerMode::HwSync) {   // 20261015 ZJH 硬触发同步：按同步设备 + 线号认源
            strKey = QStringLiteral("sync:%1/%2").arg(pDef->strSyncDevice).arg(pDef->nSyncLine);   // 20261015 ZJH 同一根同步线一个脉冲触发线上全部相机
        } else if (!pDef->lstCameras.isEmpty()) {   // 20261015 ZJH 软触发且有相机：按相机认源
            // 20261026 ZJH P2-c1 评审 I1：按这个工位一次要戳的整张相机表认（排序后拼）——原来只认第一台：单相机工位 B（X）排在多相机工位 A（X、Y）前面时，
            // B 戳了 X、A 的源键 cam:X 就算戳过，Y 永远没戳、A 必超时。两张表不同就各戳各的（X 会多拍一次，扇给 B 的那一帧没人认领、丢掉）
            QStringList lstCams = vision::stationTriggerCameras(*pDef);   // 20261026 ZJH 要戳的相机
            lstCams.sort();                                                // 20261026 ZJH 同一组相机不管列的顺序算一个源
            strKey = QStringLiteral("cam:%1").arg(lstCams.isEmpty() ? pDef->lstCameras.first() : lstCams.join(QLatin1Char('|')));   // 20261026 ZJH 源键
        } else {                       // 20261031 ZJH 文件或文件夹来源
            strKey = QStringLiteral("station:%1").arg(strName);   // 20261015 ZJH 文件 / 文件夹来源：各工位自己的节拍器，各戳各的
        }
        vecArmed.push_back(pRunner);   // 20261015 ZJH 记下
        lstArmedNames << strName;   // 20261015 ZJH 同序记工位名
        lstFireKeys << strKey;      // 20261015 ZJH 同序记触发源键
    }
    QSet<QString> setFired;   // 20261015 ZJH 已经戳过的触发源
    for (int i = 0; i < vecArmed.size(); ++i) {   // 20261015 ZJH 全部上膛之后再戳：先戳后上膛的工位会把扇出来的帧当陈帧丢掉
        const QString& strKey = lstFireKeys[i];   // 20261015 ZJH 这个工位的触发源
        if (strKey.isEmpty() || setFired.contains(strKey)) continue;   // 20261015 ZJH 不用戳 / 这一源已经戳过（一帧扇给它）
        setFired.insert(strKey);   // 20261015 ZJH 记下（戳失败也不再换别的工位重戳：整条回滚）
        if (!vecArmed[i]->fireTrigger()) {   // 20261015 ZJH 戳不出去（相机拒绝 / 同步线打不出）：整条回滚
            assembler.stopAll();   // 20261015 ZJH 回滚到停着
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "单次运行：工位「%1」触发不出去").arg(lstArmedNames[i]);   // 20261015 ZJH 点名戳不出去的工位
            return false;   // 20261015 ZJH 失败（原因已写）
        }
    }
    return true;   // 20261015 ZJH 起了、戳了
}

// 20261015 ZJH 单次运行停：只停装配器
void lineSingleStop(const LineStepDeps& deps) {
    if (deps.pSa) deps.pSa->stopAll();   // 20261015 ZJH 停装配器（没有失败这一说；拆工位钩子照常）
    if (deps.pLineVerdict) deps.pLineVerdict->stopped();   // 20261026 ZJH P2-e1 评审 I6：这一单没凑齐的不判
}

namespace {   // 20261015 ZJH 本文件内部用的辅助函数
// 20261015 ZJH 迭代参数的值换成参数要的类型（按开放类型）；范围在调用方按规格核
QVariant iterValueFor(const vision::LineIterParam& p) {
    switch (p.eType) {   // 20261015 ZJH 按开放类型分支转换
        case vision::ExposeType::Bool:   return QVariant(p.value.toBool());     // 20261015 ZJH 布尔
        case vision::ExposeType::Int:   // 20261015 ZJH 与 DInt 同走整数
        case vision::ExposeType::DInt:   return QVariant(p.value.toInt());      // 20261015 ZJH 整数
        case vision::ExposeType::Real:   return QVariant(iterRealValue(p.value.toFloat()));   // 20261015 ZJH 浮点（参数是 double；Q13d 评审 A-M4：按最短十进制转）
        case vision::ExposeType::String: return QVariant(p.value.toString());   // 20261015 ZJH 文字
    }
    return p.value;   // 20261015 ZJH 兜底
}
}   // namespace

// 20261015 ZJH 单精度按最短十进制写法读成 double，避免加宽带出的尾数误差
double iterRealValue(float f) {
    char buf[32] = {};   // 20261015 ZJH 最短十进制写法（单精度最多 9 位有效数字 + 指数，32 字节足够）
    const auto res = std::to_chars(buf, buf + sizeof(buf) - 1, f);   // 20261015 ZJH 不给精度 = 能原样读回这个单精度的最短写法
    if (res.ec != std::errc()) return static_cast<double>(f);         // 20261015 ZJH 写不出（不会）：退回直接加宽
    return QByteArray(buf, static_cast<int>(res.ptr - buf)).toDouble();   // 20261015 ZJH 按十进制读回 double（0.3f → "0.3" → 0.3）
}

// 20261015 ZJH 迭代参数整组核对后设成各工位的会话覆盖；有一项不过就全部清掉
bool lineSetIterParams(const LineStepDeps& deps, const QVector<vision::LineIterParam>& vecIter, QString* pWhy) {
    if (!deps.pSa || !deps.pSol) return vecIter.isEmpty();   // 20261015 ZJH 没接全：空组算成，有参数算没用上
    SolutionAssembler& assembler = *deps.pSa;   // 20261015 ZJH 装配器
    const auto clearAll = [&assembler] {   // 20261015 ZJH 全部工位的会话覆盖清掉
        for (const QString& strName : assembler.stationNames()) {   // 20261015 ZJH 遍历装配器里的全部工位
            if (vision::StationRunner* p = assembler.runner(strName)) p->setSessionOverrides({}, nullptr);   // 20261015 ZJH 设空组 = 清掉覆盖
        }
    };
    const auto fail = [&](const QString& strWhy) {   // 20261015 ZJH 整组不用：清掉、说原因
        clearAll();   // 20261015 ZJH 先把各工位已设的覆盖清掉
        if (pWhy) *pWhy = strWhy;   // 20261015 ZJH 写回原因
        return false;   // 20261015 ZJH 失败
    };
    QHash<QString, QVector<vision::RunOverride>> mapByStation;   // 20261015 ZJH 工位 → 它的会话覆盖
    if (!vecIter.isEmpty()) {   // 20261015 ZJH 有迭代参数才对位核对；空组直接走下面全部清掉
        const QVector<vision::ExposeItem> vecAll = vision::collectExposes(*deps.pSol);   // 20261015 ZJH 全方案开放项
        // 20261015 ZJH Q13d 评审 A-M5：核对有问题的开放项（手改文件、删节点再撤销留下的撞位）——同结果区（R7）的口径，迭代参数也不往上落
        QHash<int, QString> mapBad;   // 20261015 ZJH 有问题的项的下标 → 第一条原因
        for (const vision::ExposeProblem& pr : vision::checkExposes(*deps.pSol, vecAll, &assembler.registry())) {   // 20261015 ZJH 逐条核对问题
            if (!mapBad.contains(pr.nIndex)) mapBad.insert(pr.nIndex, pr.strWhy);   // 20261015 ZJH 只留第一条原因
        }
        for (const vision::LineIterParam& p : vecIter) {   // 20261015 ZJH 逐项对位
            const vision::ExposeItem* pItem = nullptr;   // 20261015 ZJH 对上的开放参数
            int nItem = -1;                               // 20261015 ZJH 它在全方案开放项里的下标
            int nMatches = 0;                             // 20261015 ZJH 同「参数 × 类型 × 位号」的有几项（撞位 > 1）
            for (int i = 0; i < vecAll.size(); ++i) {   // 20261015 ZJH 扫全方案开放项，数对上的有几项
                const vision::ExposeItem& it = vecAll[i];   // 20261015 ZJH 这一项
                if (it.eKind != vision::ExposeKind::Param || it.eType != p.eType || it.nSlot != p.nSlot) continue;   // 20261015 ZJH 参数 × 类型 × 位号
                if (++nMatches == 1) {   // 20261015 ZJH 第一个对上的
                    pItem = &it;   // 20261015 ZJH 记下这一项
                    nItem = i;     // 20261015 ZJH 记下它的下标（查核对问题用）
                }
            }
            const QString strTag = QStringLiteral("%1#%2").arg(vision::exposeTypeName(p.eType)).arg(p.nSlot);   // i18n: skip（类型#位号）
            if (p.eType == vision::ExposeType::String && !p.value.isValid())   // 20261015 ZJH Q13d 评审 A-M9：解码时认出不是合法 UTF-8（先于对位：坏值本身就不能用）
                return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1 不是合法的 UTF-8 文字").arg(strTag));   // 20261015 ZJH 整组拒、点名坏值
            // 20261015 ZJH NaN / 无穷：不是能用的值（Q13d 变异 P11：先于对位——坏值本身就不能用，同 UTF-8；原来在对上参数之后，夹具没有浮点参数时照不到）
            if (p.eType == vision::ExposeType::Real && !std::isfinite(p.value.toDouble()))
                return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1 不是有效的数").arg(strTag));   // 20261015 ZJH 整组拒、点名
            if (!pItem) return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1 没有对应的开放参数").arg(strTag));   // 20261015 ZJH 对不上任何开放参数：整组拒
            if (nMatches > 1)   // 20261015 ZJH 撞位（核对可能只标后加的那一项，第一个对上的不一定带问题）：落在哪一项说不准，整组拒、点名
                return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1 对应的开放参数「%2」有问题：%3")
                                .arg(strTag, pItem->strName, QCoreApplication::translate("quartz::app::main", "有 %1 项开放参数撞在这个位号上").arg(nMatches)));   // 20261015 ZJH 原因里写撞了几项
            if (mapBad.contains(nItem))   // 20261015 ZJH 对上的那一项核对有别的问题：整组拒、点名
                return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1 对应的开放参数「%2」有问题：%3").arg(strTag, pItem->strName, mapBad.value(nItem)));   // 20261015 ZJH 原因取核对的第一条
            if (!assembler.runner(pItem->strStation))   // 20261015 ZJH 远程工位 / 没装配的工位：改不了
                return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1（%2）所在的工位「%3」不在本机运行").arg(strTag, pItem->strName, pItem->strStation));   // 20261015 ZJH 点名所在工位
            const vision::StationDef* pDef = deps.pSol->station(pItem->strStation);   // 20261015 ZJH 工位定义
            const vision::FlowNode* pNode = pDef ? pDef->flow.node(pItem->strNode) : nullptr;   // 20261015 ZJH 节点
            if (!pNode) return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1（%2）的节点不在了").arg(strTag, pItem->strName));   // 20261015 ZJH 节点被删了：整组拒
            const QVariant v = iterValueFor(p);   // 20261015 ZJH 换成参数的类型
            // 20261015 ZJH 范围：按参数规格核，超了就拒（不钳：照 MERLIC 要无损；ParamSet::validate 是钳位，不能靠它）
            for (const abi::ParamSpec& sp : assembler.registry().paramSpecs(pNode->strType)) {
                if (sp.strKey != pItem->strRef) continue;   // 20261015 ZJH 找这个键
                const bool bNum = p.eType == vision::ExposeType::Int || p.eType == vision::ExposeType::DInt || p.eType == vision::ExposeType::Real;   // 20261015 ZJH 数值类才核范围
                const double d = v.toDouble();   // 20261015 ZJH 值
                if (bNum && ((sp.varMin.isValid() && d < sp.varMin.toDouble()) || (sp.varMax.isValid() && d > sp.varMax.toDouble()))) {   // 20261015 ZJH 数值低于下限或高于上限（没设的边不核）
                    // 20261015 ZJH 超范围：整组拒，原因里带值和上下限
                    return fail(QCoreApplication::translate("quartz::app::main", "迭代参数 %1（%2）= %3 超出范围 %4–%5")
                                    .arg(strTag, pItem->strName, v.toString(), sp.varMin.toString(), sp.varMax.toString()));
                }
            }
            mapByStation[pItem->strStation].push_back(vision::RunOverride{pItem->strNode, pItem->strRef, v});   // 20261015 ZJH 记进这个工位的一组
        }
    }
    // 20261015 ZJH 各工位设上（没有的工位清掉）；运行器还会再核一次（规格、被钳）——有一个不过就全部清掉、整组不用
    for (const QString& strName : assembler.stationNames()) {
        vision::StationRunner* pRunner = assembler.runner(strName);   // 20261015 ZJH 运行实例
        if (!pRunner) continue;   // 20261015 ZJH 没有运行实例的跳过
        QString strErr;   // 20261015 ZJH 不过的原因
        if (!pRunner->setSessionOverrides(mapByStation.value(strName), &strErr)) return fail(strErr);   // 20261015 ZJH 设这个工位的一组（没有的给空组 = 清掉）；不过就全清、交回原因
    }
    return true;   // 20261015 ZJH 设上了
}

// 20261015 ZJH 重算结果区清单交给汇集器，有问题被去掉的项打警告并点名
void lineRefreshResultLayout(const LineStepDeps& deps) {
    if (!deps.pResultHub || !deps.pSa || !deps.pSol) return;   // 20261015 ZJH 没接汇集器
    QStringList lstDropped;   // 20261015 ZJH 去掉的项与原因
    deps.pResultHub->setLayout(vision::resultLayoutOf(*deps.pSol, deps.pSa->registry(), &lstDropped));   // 20261015 ZJH 换清单
    if (lstDropped.isEmpty()) return;   // 20261015 ZJH 都没问题
    // 20261015 ZJH Q13c 评审 B-Q1 留下的：有问题的开放结果不进结果区（PLC 读不到），点名
    const QString strWhy = QCoreApplication::translate("quartz::app::main", "这些开放结果有问题，不进 PLC 结果区：%1").arg(lstDropped.join(QCoreApplication::translate("quartz::app::main", "；")));
    QZ_LOGW("main", strWhy);   // 20261015 ZJH 记警告日志
    if (deps.fnWarn) deps.fnWarn(strWhy);   // 20261015 ZJH 接了报警台账就报一条警告
}

// 20261019 ZJH Q13f 评审 B-I5：主机的控制动作 → 本机产线命令（见头文件）
bool slaveControlCommand(const QString& strAction, vision::LineCommand* pCmd, QString* pWhy) {
    if (strAction == QStringLiteral("Start")) {   // 20261018 ZJH 启动 = 连续运行
        if (pCmd) *pCmd = vision::LineCommand::StartContinuous;  // 20261019 ZJH 连续启动
        return true;   // 20261019 ZJH 认得
    }
    if (strAction == QStringLiteral("Stop")) {    // 20261018 ZJH 停止（优雅：做完在跑的动作）
        if (pCmd) *pCmd = vision::LineCommand::Stop;  // 20261019 ZJH 优雅停止（不是中止）
        return true;   // 20261019 ZJH 认得
    }
    if (strAction == QStringLiteral("SwitchProduct")) {   // 20261018 ZJH 从机没有方案库，流程随主机推送（设计 R4 / R11）
        if (pWhy) *pWhy = QStringLiteral("从机不管配方：流程随主机推送");   // 20261018 ZJH 回给主机的应答（走网络），照旧中文（i18n: skip）
        return false;   // 20261018 ZJH 拒
    }
    if (pWhy) *pWhy = QStringLiteral("不认识的控制动作 %1").arg(strAction);   // 20261019 ZJH 代理先拦过、到不了这里；兜底照样拒（i18n: skip）
    return false;   // 20261019 ZJH 拒
}

// 20261031 ZJH 各条重装路径的运行态策略：保持原样，或照调用方传的起或不起
vision::ReassemblePolicy reassemblePolicyFor(ReassemblePath ePath, bool bRunAfter) {
    switch (ePath) {  // 20261031 ZJH 按重装路径分
        case ReassemblePath::ApplyTopology:               // 20261031 ZJH 编辑器改了就生效
        case ReassemblePath::Calibration:                 // 20261031 ZJH 标定保存后
        case ReassemblePath::AsmTable:                    // 20261031 ZJH 改拍照位置表、卡槽或装配工位
            return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 原来在跑才起，停着的装完仍停着
        case ReassemblePath::DeviceRebuild:               // 20261031 ZJH 设备窗口重建
        case ReassemblePath::BvImport:                    // 20261031 ZJH BV 导入
            return bRunAfter ? vision::ReassemblePolicy::Run : vision::ReassemblePolicy::Stay;   // 20261015 ZJH 照传入
        case ReassemblePath::SlavePush:                   // 20261031 ZJH 从机收到主机推送
            return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 见枚举注释（Q13a 评审 A-C2）
    }
    return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 兜底
}

// 20261031 ZJH 界面各条路的重装入口：不忙当场装，忙就记成欠装、忙完补做
bool reassembleFromUi(vision::LineRuntime& rt, ReassemblePath ePath, QString* pErr, bool bRunAfter, bool bStartAlign) {
    // 20261029 ZJH 审核 A6-1：原来 main 里各条路直接 reassemble——忙时被拒、不记欠装、只写日志。改走 reassembleWhenIdle：不忙当场装（受 PLC 控制没接管照旧
    // 20261029 ZJH 记欠装、交回假），忙就记成欠装、忙一结束补做（「装完就起」在那里降成保持原运行态，补做那一刻按当时的运行态重判）
    // 20261029 ZJH 审核 P3c：起不起线、起不起对位照传入（BV 导入要；别的路用缺省 = 原来的写死值）
    return rt.reassembleWhenIdle(vision::LineCaller{vision::LineSource::Reassemble, QString()}, reassemblePolicyFor(ePath, bRunAfter), bStartAlign, pErr);   // 20261029 ZJH 来源「重装」
}

// 20261031 ZJH 把各个产线步骤包成运行时要的函数表
vision::LineSteps makeLineSteps(const LineStepDeps& deps) {
    vision::LineSteps steps;   // 20261015 ZJH 每个 lambda 按值捕一份依赖（全是借用指针）
    steps.fnAssemble = [deps](QString* pErr) { return lineAssemble(deps, pErr); };  // 20261031 ZJH 装配
    steps.fnStart = [deps](bool bStartAlign, QString* pErr) { return lineStart(deps, bStartAlign, pErr); };  // 20261031 ZJH 起线，可选起不起对位
    steps.fnStop = [deps] { lineStop(deps); };                       // 20261031 ZJH 停线
    steps.fnStopForRebuild = [deps] { lineStopForRebuild(deps); };   // 20261015 ZJH Q13a 评审 A-I4
    steps.fnRelease = [deps] { lineRelease(deps); };                 // 20261031 ZJH 卸载
    steps.fnStarted = [deps] { return deps.pSa && deps.pSa->started(); };  // 20261031 ZJH 装配器起着没有
    steps.fnHasStations = [deps] { return lineHasStations(deps); };   // 20261015 ZJH Q13a 评审 A-I1：纯主机也算有
    steps.fnBusyAction = [deps] { return deps.pAsm ? deps.pAsm->busyStation() : QString(); };  // 20261031 ZJH 在忙的装配工位名，空 = 不忙
    steps.fnQuiesce = [deps] {                 // 20261031 ZJH 停止前让装配工位不再接新命令
        if (deps.pAsm) deps.pAsm->quiesce();   // 20261015 ZJH 装配工位不接新命令（PLC / 机器人新来的当场回「被中止」）
    };
    steps.fnBeforeStart = deps.fnBeforeStart;       // 20261015 ZJH 编辑器欠的重装（可空）
    steps.fnAfterAssemble = deps.fnAfterAssemble;   // 20261015 ZJH 编辑器欠的重装作废（可空）
    // 20261015 ZJH Q13d-T4：单次运行与迭代参数
    steps.fnJobStations = [deps] { return lineJobStations(deps); };   // 20261015 ZJH 出结果的工位清单
    steps.fnSingleStart = [deps](const QStringList& lstStations, QString* pErr) { return lineSingleStart(deps, lstStations, pErr); };   // 20261015 ZJH 单次运行起
    steps.fnSingleStop = [deps] { lineSingleStop(deps); };   // 20261015 ZJH 单次运行停
    steps.fnSetIterParams = [deps](const QVector<vision::LineIterParam>& vecIter, QString* pWhy) { return lineSetIterParams(deps, vecIter, pWhy); };   // 20261015 ZJH 迭代参数设成会话覆盖
    // 20261018 ZJH Q13f-T4（设计 R6）：要离开连续运行（停止 / 中止 / 停机 / 复位 / 卸载）——停链路之前给在线的从机发 Stop、等送出（最多 300 ms）。
    // 不是主机：什么都不做
    // 20261019 ZJH Q13f 评审 B-M2：卸载只在停着时收，实际是停止 / 中止 / 停机 / 复位四条；等的是从机的应答（Q13f-T4 补）
    steps.fnLeaveRunning = [deps] {
        if (deps.pLink) deps.pLink->sendControlToSlaves(QStringLiteral("Stop"), 300);  // 20261019 ZJH 最多等 300 ms 的应答（不是主机：什么都不做）
    };
    return steps;  // 20261031 ZJH 交给产线运行时
}

}   // namespace quartz::app
