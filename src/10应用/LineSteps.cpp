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

#include <QCoreApplication>

namespace quartz::app {

bool lineAssemble(const LineStepDeps& deps, QString* pErr) {
    // 20261015 ZJH 必需的三样缺一样就不装（组合根接错的那种，当场点名）
    if (!deps.pSa || !deps.pSol || !deps.pCamTemplate) {
        if (pErr) *pErr = QStringLiteral("产线步骤没接全（装配器 / 方案 / 相机模板）");   // i18n: skip（组合根接线错，只进日志）
        return false;
    }
    SolutionAssembler& assembler = *deps.pSa;   // 20261015 ZJH 下面沿用原 main 的名字，便于对照
    vision::Solution& solution = *deps.pSol;
    QString strStepErr;
    // 20261015 ZJH Q13a 评审 B-I5：方案的通道与产线控制块抢同一个串口 / 监听端口——不装、点名（两边都只会静默重连，现场看不出原因）。
    // 开机、换型、重装都经这里，换型后的新方案同样核
    if (deps.fnCommCheck && !deps.fnCommCheck(solution.comm, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("comm conflict: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案装配失败：%1").arg(strStepErr);
        return false;
    }
    // 20261011 ZJH Q2a-T5 旧版本存的装配工位主干先升级（少了新段时装配器会拒装）：同名节点参数照留、方案置脏
    if (deps.pAsm) deps.pAsm->upgradeTrunks(&solution);
    // 20261010 ZJH Q1 装配：虚拟场景要在装配器开相机之前画好参考图与首帧（模拟相机打开时扫文件夹、粗定位实例化时读参考图）
    if (deps.pAsm && !deps.pAsm->prepare(solution, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("assembly prepare: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位准备失败：%1").arg(strStepErr);
        return false;
    }
    if (!assembler.build(solution, *deps.pCamTemplate, &strStepErr)) {
        // 20260903 ZJH 终审 I1（原样保留）：装配失败不能只写一行日志就继续。build() 失败时容器已被清空（Ruling 13），窗口会显示
        // 「（空方案）」——用户加载的明明是有工位的方案，看到的却是「没配工位」的字样，唯一线索埋在日志文件里。
        // 20261015 ZJH Q13a：界面模式不再弹框退出，产线进出错态、报警台账记原因（设计 §3.4）
        QZ_LOGE("main", QStringLiteral("assemble: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案装配失败：%1").arg(strStepErr);
        return false;
    }
    assembler.bindSolution(solution);   // 20260903 ZJH 终审 I4：接上 §5.6 热更新链的中间一跳，S1 的属性表直接可用
    // 20260914 ZJH HC7：主从接线。方案里没有 link 段（出货方案都没有）时它什么都不建、直接成功，
    // 单机路径一行网络代码都不跑。失败当场报——「工位派给了一台没配的从机」这种错必须在
    // 装配期炸出来，留到运行期的表现是那一站永远没有结果
    if (deps.pLink && !deps.pLink->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("link: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "主从装配失败：%1").arg(strStepErr);
        return false;
    }
    // 20261006 ZJH BV 对位 P1-4D：对位接线排在装配器 build 之后（位置工位与 PLC 通道要从它那里取），与 linkAsm 同法每次装配都重建；
    // 结构配置没变的 BV 工位沿用原引擎（只把 PLC 适配器重新绑到新通道上）。方案没有 align 段时什么都不建。
    // 不另调 setPublisher：引擎经位置端口按请求取结果，不抢发布回调。第一次 build 时把拆工位钩子挂到装配器上——
    // 之后每条重装路径（应用拓扑、编辑器重装、换型、标定重装、设备窗口重建、从机收推送、退出）的 stopAll / build 都先停引擎、关端口
    if (deps.pAlign && !deps.pAlign->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("align: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位装配失败：%1").arg(strStepErr);
        return false;
    }
    // 20261006 ZJH BV 对位 P1-4D：位置工位只许对位引擎驱动——主从件号源也给它软触发的话，两边抢同一帧
    //（引擎上膛之后到的第一帧不论谁触发都归引擎，件号源那一件就少一条结果；反过来引擎的请求上不了膛）
    if (deps.pAlign && deps.pLink) {
        for (const QString& strSt : deps.pAlign->positionStations()) {
            // 20261006 ZJH 这个位置工位同时由件号源驱动：装配期点名失败
            if (deps.pLink->drivesStation(strSt)) {
                // 20261006 ZJH 评审 F2：对位已经装好、门也开着——作废它，不让下一次「启动」绕过这条拒绝、让引擎与件号源同时驱动这个工位
                deps.pAlign->discard();
                QZ_LOGE("main", QStringLiteral("align: 工位 %1 同时被件号源驱动").arg(strSt));
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位装配失败：工位「%1」既是对位位置工位、又由主从件号源驱动").arg(strSt);
                return false;
            }
        }
    }
    // 20261010 ZJH Q1 装配：装配工位接线排在对位之后（同法：运行器与通信通道要从装配器取）；方案没有装配工位时什么都不建
    if (deps.pAsm && !deps.pAsm->build(solution, assembler, &strStepErr)) {
        QZ_LOGE("main", QStringLiteral("assembly: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位装配失败：%1").arg(strStepErr);
        return false;
    }
    const bool bLinkActive = deps.pLink && deps.pLink->isActive();   // 20261015 ZJH 方案里有没有主从
    // 20260914 ZJH 跨线协调（架构线 → 界面线）：主从三个推送出口**在 build 之后、start 之前**挂上桥。
    // 为什么必须在这里而不是 main() 末尾——实测踩过：主机装配完成到「从机A：握手中 → 已上线」只隔几毫秒，
    // 全部发生在启动里；回调若挂在它之后，那两次转变发生时回调还是空的，屏幕上永远看不到
    // 这条链路（日志里却记得清清楚楚，正是最难往回查的那种不一致）。
    // 另外 setVerdictSink 要求聚合器已建（build 里建的），而换型/应用拓扑会**重建**聚合器——挂在这里，
    // 每次重建都会重挂，不会在换型之后悄悄丢掉全线判定
    if (deps.pLinkBridge && bLinkActive) {
        ui::LinkBridge* pB = deps.pLinkBridge;
        deps.pLink->setLinkStateFn([pB](const QString& strLink, link::SessionState state) {
            pB->postLinkState(strLink, state);   // 链路线程调，桥内部转投主线程
        });
        deps.pLink->setPartAlignFn([pB](const QString& strStation, bool bAligned, const QString& strWhy) {
            pB->postPartAlign(strStation, bAligned, strWhy);
        });
        deps.pLink->setVerdictSink([pB](const link::PartVerdict& v) {
            pB->postVerdict(v);   // 汇总线程调（架构线点名的唯一例外），同样转投主线程
        });
        // 20260914 ZJH 把此刻的快照也推一遍：重建之后链路可能已经在某一档上（应用拓扑时链路不断），
        // 若只等下一次转变，屏幕会一直空到它再变一次为止
        const auto mapStates = deps.pLink->linkStates();
        for (auto it = mapStates.cbegin(); it != mapStates.cend(); ++it) pB->postLinkState(it.key(), it.value());
    }
    // 20260914 ZJH 记录**扇给两条链**：界面那条照旧，主从这条是新加的。
    // LinkAssembler 刻意不抢这个回调（见它的类注释 ②）——抢过来运行画面就没图了
    if (bLinkActive) {
        vision::RecordPublisher uiPublish = deps.pBridge ? deps.pBridge->publisher() : vision::RecordPublisher();   // 20261015 ZJH 用例不接界面时只扇主从
        LinkAssembler* pLink = deps.pLink;
        assembler.setPublisher([uiPublish, pLink](const vision::RunRecord& rec) {
            if (uiPublish) uiPublish(rec);
            pLink->onRecord(rec);
        });
    } else if (deps.pBridge) {
        assembler.setPublisher(deps.pBridge->publisher());
    }
    // 20260905 ZJH S2-b Task 3：相机链路变化（掉线进入重连/重连恢复）转发给告警桥。装配器只认回调，不认识
    // alarmBridge 是谁——组合根负责把两层粘起来，两层互相都不认识对方的类型。窗口订阅 alarmBridge 的信号槽接线在 main() 里，
    // 这里只保证告警一路投递到桥、桥稳定发出 Qt 信号
    if (deps.pAlarmBridge) {
        ui::AlarmBridge* pAlarm = deps.pAlarmBridge;
        assembler.setCameraLinkCallback(
            [pAlarm](const QString& strCam, vision::CameraLink state, int nAttempt, int nReconnects, const QString& strDetail) {
                pAlarm->postCameraLink(strCam, state, nAttempt, nReconnects, strDetail);   // 监视线程调，桥内部转投主线程
            });
    }
    return true;
}

bool lineStart(const LineStepDeps& deps, bool bStartAlign, QString* pErr) {
    if (!deps.pSa || !deps.pSol) {
        if (pErr) *pErr = QStringLiteral("产线步骤没接全（装配器 / 方案）");   // i18n: skip（组合根接线错）
        return false;
    }
    SolutionAssembler& assembler = *deps.pSa;
    QString strStepErr;
    // 20260907 ZJH 终审 I3：「应用到运行」的 build() 失败会清空装配容器（resetContainers），而
    // startAll() 在空容器上恒返回真并置 m_bStarted——一个工位都没有，那个"挨个启动"的循环体一次
    // 都不进，按钮从此显示「运行中」却一帧不来，操作员会以为是相机坏了。先拦住，把真正的处置方式说出来
    // 20261015 ZJH Q13a：运行时在这种情况下已是「未装配 / 出错」，启动命令到不了这里；留着做第二道防线。
    // Q13a 评审 A-I1：口径同运行时判「有工位」——纯主机（本机零工位、工位全派给从机）照样能起（链路与件号源在下面起）
    if (!lineHasStations(deps)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "方案未装配：上一次装配失败，修好原因后复位或重新应用");
        return false;
    }
    // 20261012 ZJH Q9a 评审 A-I8：「停止」的拆工位钩子把装配工位的接线整批退役了——不重装就「启动」时按方案重接
    //（运行器与通道还是这一代的）；刚装配过的什么都不做。原来顶栏「停止 → 启动」、开机不自动运行之后，机器人请求监听与 PLC 命令字轮询再也起不来
    if (deps.pAsm && !deps.pAsm->rewireForStart(*deps.pSol, assembler, &strStepErr)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位装配失败：%1").arg(strStepErr);
        return false;
    }
    // 20260914 ZJH 链路先起、工位后起：链路起来只是开始连（连不上就退避重试，不阻塞），
    // 而工位一起来就可能出结果——那时链路已经在了，第一条结果就不会白白进失联缓冲
    if (deps.pLink && !deps.pLink->start(&strStepErr)) {
        QZ_LOGE("main", QStringLiteral("link start: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "主从链路启动失败：%1").arg(strStepErr);
        return false;
    }
    if (!assembler.startAll(&strStepErr)) {
        // 20260929 ZJH ③ 修复（P0-2）：链路跟着停——启动失败时它还留着：件号源照旧每 20 ms 往已经回滚的通道池里投，
        // 下次「启动」还会报一句误导的「链路 X 启动失败」
        if (deps.pLink) deps.pLink->stop();
        // 20260903 ZJH 终审 I1：相机打不开/取流失败同理——「软件开起来了但一台相机没接，界面不说话」是产线最怕的那种
        QZ_LOGE("main", QStringLiteral("start: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "工位或相机启动失败：%1").arg(strStepErr);
        return false;
    }
    // 20261010 ZJH Q1 装配：工位起来之后起 PLC 命令字轮询与机器人请求监听（与对位引擎留不留着停无关，排在那个早退之前）。
    // 20261015 ZJH Q13a：换型的启动回调原来漏了这一步（换型 / 回滚后装配工位不接 PLC 与机器人命令）——三条路现在都是这一份
    if (deps.pAsm && !deps.pAsm->start(&strStepErr)) {
        assembler.stopAll();
        if (deps.pLink) deps.pLink->stop();
        QZ_LOGE("main", QStringLiteral("assembly start: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "装配工位启动失败：%1").arg(strStepErr);
        return false;
    }
    // 20261006 ZJH BV 对位 P1-6b：调用方要求对位留着停（导入前对位就停着）：产线起来即成功
    if (!bStartAlign || !deps.pAlign) return true;
    // 20261006 ZJH BV 对位 P1-4D：引擎最后起——位置工位与通道都已在跑，引擎一起来就可能轮询到 PLC 指令、请工位拍照。
    // 起不来就整条回滚（产线不能带着「以为在对位」跑）：stopAll 的拆工位钩子顺带关掉位置端口
    if (!deps.pAlign->start(&strStepErr)) {
        assembler.stopAll();
        if (deps.pLink) deps.pLink->stop();
        QZ_LOGE("main", QStringLiteral("align start: %1").arg(strStepErr));
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::main", "对位引擎启动失败：%1").arg(strStepErr);
        return false;
    }
    return true;
}

void lineStop(const LineStepDeps& deps) {
    // 20261006 ZJH BV 对位 P1-4D：引擎先停（急停语义：停机中不回复 PLC，线程收尾写一次「挂起」），通道随后由 stopAll 停
    if (deps.pAlign) deps.pAlign->stop();
    // 20260914 ZJH 停时链路先：不让从机按旧方案继续上报（换型、重装都按这个顺序）
    if (deps.pLink) deps.pLink->stop();
    // 20260904 ZJH stopAll() 没有失败这一说（挨个停相机与工位，各自内部幂等）；拆工位钩子先让装配工位不接新命令、中止、等收尾
    if (deps.pSa) deps.pSa->stopAll();
}

void lineStopForRebuild(const LineStepDeps& deps) {
    // 20260914 ZJH 停时链路先：不让从机按旧方案继续上报（换型、重装都按这个顺序）
    if (deps.pLink) deps.pLink->stop();
    // 20261006 ZJH 对位不先急停：stopAll 最前面的拆工位钩子暂停收指令 → 关端口 → 共同截止内等在途指令把失败回给 PLC → 停（评审 F7 的口径，
    // 见 AlignWiring::rebuild 的注释；20261015 ZJH Q13a 评审 A-I4：九条路收口时一度改成了急停，这里恢复）
    if (deps.pSa) deps.pSa->stopAll();
}

bool lineHasStations(const LineStepDeps& deps) {
    if (deps.pSa && !deps.pSa->stationNames().isEmpty()) return true;   // 20261015 ZJH 本机有工位
    return deps.pLink && deps.pLink->hasRemoteStations();              // 20261015 ZJH 主机派给从机的工位（装配器跳过 executor 不是 local 的）
}

void lineRelease(const LineStepDeps& deps) {
    lineStop(deps);   // 20261015 ZJH 先停
    // 20261015 ZJH 再拆：对位作废（引擎拆掉、端口关掉）→ 主从清空（链路线程、件号源、执行器）→ 装配容器回到从未装配（相机、IO、运动设备、通道关掉）。
    // 顺序同正常重装（装配器 build 之前对位 / 主从先放手），拆完谁都不再持着工位与通道的指针；之后只有复位（重新装配）能回来
    if (deps.pAlign) deps.pAlign->discard();
    if (deps.pLink) deps.pLink->release();
    if (deps.pSa) deps.pSa->releaseAll();
}

vision::ReassemblePolicy reassemblePolicyFor(ReassemblePath ePath, bool bRunAfter) {
    switch (ePath) {
        case ReassemblePath::ApplyTopology:
        case ReassemblePath::Calibration:
        case ReassemblePath::AsmTable:
            return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 原来在跑才起，停着的装完仍停着
        case ReassemblePath::DeviceRebuild:
        case ReassemblePath::BvImport:
            return bRunAfter ? vision::ReassemblePolicy::Run : vision::ReassemblePolicy::Stay;   // 20261015 ZJH 照传入
        case ReassemblePath::SlavePush:
            return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 见枚举注释（Q13a 评审 A-C2）
    }
    return vision::ReassemblePolicy::KeepState;   // 20261015 ZJH 兜底
}

vision::LineSteps makeLineSteps(const LineStepDeps& deps) {
    vision::LineSteps steps;   // 20261015 ZJH 每个 lambda 按值捕一份依赖（全是借用指针）
    steps.fnAssemble = [deps](QString* pErr) { return lineAssemble(deps, pErr); };
    steps.fnStart = [deps](bool bStartAlign, QString* pErr) { return lineStart(deps, bStartAlign, pErr); };
    steps.fnStop = [deps] { lineStop(deps); };
    steps.fnStopForRebuild = [deps] { lineStopForRebuild(deps); };   // 20261015 ZJH Q13a 评审 A-I4
    steps.fnRelease = [deps] { lineRelease(deps); };
    steps.fnStarted = [deps] { return deps.pSa && deps.pSa->started(); };
    steps.fnHasStations = [deps] { return lineHasStations(deps); };   // 20261015 ZJH Q13a 评审 A-I1：纯主机也算有
    steps.fnBusyAction = [deps] { return deps.pAsm ? deps.pAsm->busyStation() : QString(); };
    steps.fnQuiesce = [deps] {
        if (deps.pAsm) deps.pAsm->quiesce();   // 20261015 ZJH 装配工位不接新命令（PLC / 机器人新来的当场回「被中止」）
    };
    steps.fnBeforeStart = deps.fnBeforeStart;       // 20261015 ZJH 编辑器欠的重装（可空）
    steps.fnAfterAssemble = deps.fnAfterAssemble;   // 20261015 ZJH 编辑器欠的重装作废（可空）
    return steps;
}

}   // namespace quartz::app
