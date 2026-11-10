// 20261010 ZJH Q1-11 装配工位的组合根接线（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、§7）
#include "AssemblyAssembler.h"
#include "AcqSequenceRunner.h"    // 20261014 ZJH Q10c-T3 采集序列的执行模板（acqRunInputOf）
#include "AsmCalibStore.h"        // 虚拟场景补真标定
#include "AsmCreate.h"            // 20261011 ZJH Q2e-T4 新建 / 删除 / 改设置（方案层事务）
#include "AsmCyclicMotion.h"      // 20261014 ZJH Q11a-T4 周期交换的实轴驱动
#include "AsmPluginMotion.h"      // 20261014 ZJH Q11b-T3 运动插件的实轴驱动
#include "AsmPlcCodec.h"          // 20261014 ZJH Q11a-T2 plcmap：映射区占的字数（核从站映像）
#include "AsmPlcMotion.h"         // PLC 寄存器运动输出
#include "AsmPlcPoller.h"         // 20261014 ZJH Q11a 评审 A-M6：命令字单笔字数
#include "AsmRobotDrive.h"        // 20261012 ZJH Q9a-T3 机械手文本协议的实轴驱动
#include "AsmStageMotion.h"       // 20261011 ZJH Q4-T5 平台换算（UVW / θXY）
#include "AsmSlots.h"             // 20261011 ZJH Q2a-T10 装配前对齐卡槽（记录工位重抄定位参数）
#include "AsmTrunk.h"             // trunkMatches
#include "Audit.h"                // 20261011 ZJH Q2a-T10 卡槽对齐记审计
#include "AsmVars.h"              // 20261011 ZJH Q2a-T6 asmSafeDirName：工位名做目录名
#include "AssemblyDef.h"          // assemblyDefOf
#include "CommPool.h"             // comm::CommPool：通道池
#include "Logger.h"               // QZ_LOG*
#include "Paths.h"                // foundation::Paths::recipes：缺省配方根
#include "RecipeDoc.h"            // 20261102 ZJH 第 2 刀 P2 vision::assetPrefixOf：引擎变量按配方的资产前缀存
#include "SlaveChannel.h"         // 20261014 ZJH Q11a-T2 认出从站通道（映像字数 = 一次最多读写的字数）
#include "SolutionAssembler.h"    // 装配器：工位、通道池、钩子
#include "StationFrameSource.h"   // frameSourceOf：位置工位要相机来源
#include "StationRunner.h"        // 运行器钩子
#include <QCoreApplication>       // QCoreApplication::translate：报错在产生处翻译
#include <QJsonArray>             // 20261011 ZJH Q2e 评审 I2：读 comm 段的通道表
#include <QJsonObject>            // 20261102 ZJH 第 2 刀 P3：只读读引擎变量文件
#include <QElapsedTimer>          // 拆之前等在跑的动作收尾
#include <QFileInfo>              // 20261102 ZJH 第 2 刀 P3：源配方的引擎变量文件在不在
#include <QHash>                  // 20261014 ZJH Q10c 评审 B-I7：相机 → 通道里的图像名
#include <QSet>                   // 20261014 ZJH Q10c 评审 A-M5：本工位的拍照相机
#include <QThread>

namespace quartz::app {

namespace {
const QString kHookKey = QStringLiteral("assembly");   // 20261010 ZJH 在装配器上挂拆工位钩子的键（与对位引擎那个钩子并存）
// 20261012 ZJH Q6 评审 B-M12：拆工位钩子按键的字典序调。精度体检的键「0-precision」必须排在本键之前（先停体检、等它走回起点、
// 还中枢，装配工位才拆）——改本键或体检的键时核一遍这条顺序（TestPrecisionWiring「a rebuild stops a running check first」钉着）
constexpr int kAbortWaitMs = 3000;                     // 20261010 ZJH 拆之前等在跑的动作协作退出的上限

// 20261010 ZJH 报错
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;  // 20261031 ZJH 写出原因
    return false;              // 20261031 ZJH 统一返回失败
}

// 20261011 ZJH Q2e-T4 已进方案之后：全量重装（没成记告警）→ 告警交出去 → 收尾回调（运行画面重铺）
void reassembleAndFinish(const AsmTableApplyHooks& hooks, QStringList lstWarn, QString* pErr) {
    if (hooks.fnReassemble) {  // 20261031 ZJH 接了全量重装才重装
        QString strRe;   // 20261011 ZJH 重装失败原因
        // 20261031 ZJH 重装没成就记一条告警
        if (!hooks.fnReassemble(&strRe)) lstWarn << QCoreApplication::translate("AssemblyAssembler", "运行没重装成：%1").arg(strRe);
    }
    if (pErr) *pErr = lstWarn.join(QCoreApplication::translate("AssemblyAssembler", "；"));   // 20261011 ZJH 告警交出去（空 = 没有）
    if (hooks.fnAfter) hooks.fnAfter();   // 20261011 ZJH 收尾
}

// 20261011 ZJH Q2e-T4 位置删了、挂在上面的卡槽跟着去掉：说出来（同改位置表那一跳）
QStringList droppedSlotWarnings(const assembly::AsmTableChange& chg) {
    QStringList lst;   // 20261011 ZJH 告警
    if (!chg.lstSlotsDropped.isEmpty()) {  // 20261031 ZJH 有位置被删、挂着的卡槽跟着去掉
        // 20261031 ZJH 点名去掉的卡槽
        lst << QCoreApplication::translate("AssemblyAssembler", "删掉的位置上挂着的卡槽跟着去掉了：%1")
                   .arg(chg.lstSlotsDropped.join(QCoreApplication::translate("AssemblyAssembler", "、")));
    }
    return lst;   // 20261011 ZJH 交回
}
}   // namespace

// 20261031 ZJH 构造：记下运行时目录，配方根缺省取「Paths::recipes」
AssemblyAssembler::AssemblyAssembler(std::shared_ptr<assembly::AsmRuntimeDirectory> pDir)
    : m_pDir(std::move(pDir)), m_strRoot(foundation::Paths::recipes()) {}

// 20261031 ZJH 析构：先拆接线，再从装配器上摘钩子与改参监听
AssemblyAssembler::~AssemblyAssembler() {
    beforeTeardown();                                                 // 20261010 ZJH 停轮询、中止、出目录
    if (m_pSa) m_pSa->setExtraTeardownHook(kHookKey, {});            // 20261010 ZJH 摘钩子（装配器比本对象活得久：main 里先声明它）
    if (m_pSa) m_pSa->setExtraParamListener(kHookKey, {});           // 20261011 ZJH Q2a-T3 摘改参监听
}

// 20261031 ZJH 设配方根，之后的数据目录都相对它
void AssemblyAssembler::setDataRoot(const QString& strRecipesDir) {
    m_strRoot = strRecipesDir;   // 20261010 ZJH 配方根
}

// 20261106 ZJH 现场简化 P4 标定前核 Mark 的判法（见头文件）：记下，已建的中枢也换上
void AssemblyAssembler::setMarkTrainedFn(assembly::AsmTriggerHub::MarkTrainedFn fn) {
    m_fnMarkTrained = std::move(fn);   // 20261106 ZJH 之后 build 的中枢用它
    for (const std::unique_ptr<Slot>& pSlot : m_vecSlots) {   // 20261106 ZJH 在用的接线
        if (pSlot && pSlot->pHub) pSlot->pHub->setMarkTrainedFn(m_fnMarkTrained);   // 20261106 ZJH 换上
    }
}

// 20261031 ZJH 工位的数据目录，工位名先换掉非法字符
QString AssemblyAssembler::dataDirOf(const QString& strStation) const {
    // 20261010 ZJH recipes/assembly/<工位>；20261011 ZJH Q2a-T6（Q1 M11）工位名先过滤 Windows 非法字符（换全角）
    return m_strRoot + QStringLiteral("/assembly/") + assembly::asmSafeDirName(strStation);
}

// 20261031 ZJH 方案打开后升级旧版主干并对齐卡槽，返回升级了几个工位
int AssemblyAssembler::upgradeTrunks(vision::Solution* pSol) {
    QStringList lstUpgraded;   // 20261011 ZJH 升级了哪些工位
    const int n = assembly::upgradeAssemblyTrunks(pSol, &lstUpgraded);  // 20261031 ZJH 升级了的工位名收进表
    // 20261011 ZJH 记日志（审计已在升级函数里记）：现场看日志能知道「为什么方案一打开就是改过的」
    for (const QString& s : lstUpgraded) QZ_LOGI("Assembly", QStringLiteral("装配工位 %1 的主干是旧版本结构，已按生成器重生成（参数照留）").arg(s));   // i18n: skip（日志）
    // 20261011 ZJH Q2a-T10 卡槽对齐：记录工位的定位节点重抄位置工位的（位置工位里重训了模板、调了参数都跟过来）、卡槽区与卡槽表对齐。
    // 有变化才置脏、记审计；对不齐（方案被手改过）只记日志——拍照时端口会点名缺的卡槽节点
    if (!pSol) return n;
    QStringList lstAsm;   // 20261011 ZJH 装配工位名（先拷出来：对齐会整表换 stations）
    for (const vision::StationDef& st : pSol->stations) {  // 20261031 ZJH 逐个工位挑出装配工位
        if (vision::isAssemblyStation(st)) lstAsm << st.strName;  // 20261031 ZJH 是装配工位才收
    }
    // 20261031 ZJH 逐个装配工位对齐卡槽
    for (const QString& strAsm : lstAsm) {
        const vision::StationDef* pSt = pSol->station(strAsm);   // 20261011 ZJH 装配工位
        assembly::AssemblyDef def;     // 20261031 ZJH 装配定义
        QString strErr;                // 20261031 ZJH 读不出或不合法的原因
        if (!pSt || !assembly::assemblyDefOf(*pSt, &def, &strErr) || !def.validate(&strErr) || def.vecSlots.isEmpty()) continue;   // 20261011 ZJH 读不出 / 不合法 / 没卡槽：不碰
        assembly::AsmSlotChange chg;   // 20261011 ZJH 改动
        if (!assembly::syncSlotStations(pSol, strAsm, def, &chg, &strErr)) {                // 20261031 ZJH 对不齐：只记日志
            QZ_LOGW("Assembly", QStringLiteral("装配工位 %1 的卡槽对不齐：%2").arg(strAsm, strErr));   // i18n: skip（日志）
            continue;
        }
        if (chg.lstMounted.isEmpty() && chg.lstAdded.isEmpty() && chg.lstRemoved.isEmpty()) continue;   // 20261011 ZJH 本来就对齐
        pSol->markDirty();   // 20261011 ZJH 方案改过
        const QString strWhat = (chg.lstMounted + chg.lstAdded + chg.lstRemoved).join(QStringLiteral("、"));   // 20261011 ZJH 动过的工位  // i18n: skip（审计与日志）
        foundation::Audit::record(QStringLiteral("卡槽同步/%1").arg(strAsm), strWhat, QStringLiteral("与卡槽表、位置工位的定位参数对齐"));   // i18n: skip（审计照旧中文）
        QZ_LOGI("Assembly", QStringLiteral("装配工位 %1 的卡槽已对齐：%2").arg(strAsm, strWhat));   // i18n: skip（日志）
    }
    return n;  // 20261031 ZJH 升级了几个工位
}

// 20261031 ZJH 装配之前：为虚拟场景画参考图与首帧，场景要求时按真几何补标定
bool AssemblyAssembler::prepare(const vision::Solution& sol, QString* pErr) {
    m_mapScenes.clear();   // 20261010 ZJH 每次装配重来（仿真平台也会回到起始轴位）
    // 20261031 ZJH 逐个装配工位
    for (const vision::StationDef& st : sol.stations) {
        if (!vision::isAssemblyStation(st)) continue;   // 20261010 ZJH 只管装配工位
        assembly::AssemblyDef def;                      // 20261031 ZJH 装配定义
        QString strErr;  // 20261031 ZJH 失败原因
        // 20261031 ZJH 定义读不出：点名工位
        if (!assembly::assemblyDefOf(st, &def, &strErr)) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」：%2").arg(st.strName, strErr));
        if (def.motion.eKind != assembly::AsmMotionKind::Sim || def.motion.sim.scene.isEmpty()) continue;   // 20261010 ZJH 没有虚拟场景
        auto pScene = std::make_shared<assembly::AsmSceneRenderer>();  // 20261031 ZJH 新建虚拟场景
        // 20261031 ZJH 按定义读场景配置
        if (!assembly::AsmSceneRenderer::fromJson(def.motion.sim.scene, m_strRoot, def.platform.sign, pScene.get(), &strErr)) {
            // 20261031 ZJH 读不出：点名工位与原因
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的虚拟场景：%2").arg(st.strName, strErr));
        }
        // 20261014 ZJH Q10b-T5 场景相机的安装方式按装配定义（界面上改了安装方式，仿真跟着随动 / 眼在手上）
        for (const assembly::AsmSceneCamera& c : QVector<assembly::AsmSceneCamera>(pScene->cameras())) {
            pScene->setCameraMount(c.strName, assembly::asmCameraMount(def, c.strName));  // 20261031 ZJH 按装配定义设这台场景相机的安装方式
        }
        // 20261031 ZJH 写参考图并按起始轴位画首帧
        if (!pScene->writeReferences(&strErr) || !pScene->renderAt(def.motion.sim.axisStart, &strErr)) {
            // 20261031 ZJH 任一步失败：点名工位与原因
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的虚拟场景：%2").arg(st.strName, strErr));
        }
        // 20261010 ZJH 场景要求自动标定：按真几何写各拍照位置的标定（Q1 没有标定节点，演示靠它）
        if (def.motion.sim.scene.value(QStringLiteral("autoCalib")).toBool()) {
            assembly::AsmCalibStore calib(dataDirOf(st.strName) + QStringLiteral("/calib.json"));  // 20261031 ZJH 这个工位的标定库
            QString strWarn;  // 20261031 ZJH 读标定时的告警（这里不报）
            calib.load(&strWarn);                     // 20261031 ZJH 读已有的标定，不存在为空
            QStringList lstMigrate;                   // 20261011 ZJH Q2a-T4 旧文件先迁（不迁的话落盘写 v2 时旧条目就丢了）
            calib.migrateLegacy(def, &lstMigrate);    // 20261031 ZJH 按位置表迁移旧条目
            for (const QString& s : lstMigrate) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(st.strName, s));   // i18n: skip（日志）
            calib.setFingerprints(assembly::asmCalibFingerprints(def));   // 20261026 ZJH P2-f2b 评审重要 4：平台改过的当没有、按真几何重写
            // 20261011 ZJH Q2a-T4 按「相机/用途」写：同一台相机的同一用途只写一份。
            // 20261011 ZJH Q2a-T5 只补没有的：有了「标定」动作之后现场可能标过，每次开机都按真几何覆盖会把现场的标定冲掉
            for (const assembly::AsmPosition& p : def.vecPositions) {
                // 20261012 ZJH Q8 评审 A-I1：场景相机的图幅一并写进附带信息（机台示意画视野框）。场景按未旋转的像素出图，真标定也是这个口径
                const assembly::AsmSceneCamera* pCam = nullptr;   // 20261012 ZJH 这台相机
                // 20261031 ZJH 在场景相机里找这个位置用的那台
                for (const assembly::AsmSceneCamera& c : pScene->cameras()) {
                    if (c.strName == p.strCamera) pCam = &c;      // 20261031 ZJH 名字对上就记下
                }
                align::CalibInfo infoHave;   // 20261012 ZJH 已有的那份
                // 20261014 ZJH Q10b-T5 按这个位置的安装方式取：安装方式改了（对不上）当没有，按真几何重写
                if (calib.calibFor(p.strCamera, p.eRole, &infoHave, p.eMount)) {
                    // 20261012 ZJH 已有：标定不动（不冲掉现场标定），只给没有图幅的回填图幅（Q2a–Q7 写下的演示 calib.json 也补上）
                    assembly::AsmCalibExtra exHave;   // 20261012 ZJH 已有的附带信息（没有 = 空）
                    calib.extraFor(p.strCamera, p.eRole, &exHave);  // 20261031 ZJH 取已有的附带信息
                    if (pCam && (exHave.nImageW <= 0 || exHave.nImageH <= 0)) {  // 20261031 ZJH 有场景相机且已有的附带信息没有图幅
                        exHave.nImageW = pCam->nWidth;              // 20261031 ZJH 回填图幅宽
                        exHave.nImageH = pCam->nHeight;             // 20261031 ZJH 回填图幅高
                        calib.setCalibFor(p.strCamera, p.eRole, infoHave, exHave);  // 20261031 ZJH 只回填图幅，标定原样写回
                    }
                    continue;
                }
                align::CalibInfo info;            // 20261031 ZJH 场景按真几何算出的标定
                if (pScene->trueCalib(p.strCamera, align::Axis3{}, &info)) {      // 20261031 ZJH 场景算得出这台相机的真标定才写
                    assembly::AsmCalibExtra ex;   // 20261012 ZJH 附带信息：图幅
                    ex.eMount = p.eMount;          // 20261014 ZJH Q10b-T5 安装方式（随动的真标定按它算）
                    ex.strFp = assembly::asmCalibFingerprint(def, p.strCamera);   // 20261026 ZJH P2-f2b 评审重要 4：记指纹（同存标定）
                    if (pCam) {                    // 20261031 ZJH 有场景相机就记它的图幅
                        ex.nImageW = pCam->nWidth;  // 20261031 ZJH 图幅宽
                        ex.nImageH = pCam->nHeight;  // 20261031 ZJH 图幅高
                    }
                    calib.setCalibFor(p.strCamera, p.eRole, info, ex);  // 20261031 ZJH 写进标定库（内存）
                }
            }
            // 20261031 ZJH 落盘，失败点名工位
            if (!calib.save(&strErr)) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」写标定失败：%2").arg(st.strName, strErr));
        }
        m_mapScenes.insert(st.strName, pScene);  // 20261031 ZJH 记下场景，build 时接给仿真平台
    }
    return true;  // 20261031 ZJH 全部装配工位准备好
}

// 20261031 ZJH 装配之后：逐个装配工位建运行时与接线，全部合格才换上
bool AssemblyAssembler::build(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr) {
    beforeTeardown();         // 20261010 ZJH 上一代的接线先拆（钩子已拆过的话这里什么都不做）
    m_vecRetired.clear();     // 20261010 ZJH 上一代运行器此刻已被装配器换掉：留着防悬空的旧接线可以放了
    m_lstWarn.clear();   // 20261031 ZJH 告警重新收
    m_mapWarn.clear();   // 20261011 ZJH Q2a-T8 按工位的告警一起清
    m_pSa = &sa;         // 20261031 ZJH 记下装配器，析构时从它上面摘钩子
    sa.setExtraTeardownHook(kHookKey, [this] { beforeTeardown(); });   // 20261010 ZJH 之后每次重装 / 停机先拆我们
    // 20261011 ZJH Q2a-T3 方案改参（转给工位之后）：装配工位的主干节点改动同步进运行时的参数镜像（裁定 Q2a-2）
    sa.setExtraParamListener(kHookKey, [this](const QString& strStation, const QString& strNode, const QVariantMap& values) {
        Slot* pSlot = slotOf(strStation);   // 20261011 ZJH 只管装配工位
        if (!pSlot || !pSlot->pRt) return;  // 20261031 ZJH 不是装配工位或没有运行时：不管
        for (auto it = values.cbegin(); it != values.cend(); ++it) pSlot->pRt->setNodeParam(strNode, it.key(), it.value());  // 20261031 ZJH 逐键同步进运行时的参数镜像
    });
    std::vector<std::unique_ptr<Slot>> vecNew;   // 20261010 ZJH 这一代（全部成才换上）
    QMap<QString, AcqRunInput> mapAcq;           // 20261014 ZJH Q10c-T3 各装配工位引用的采集序列 → 执行模板（全部成才交给端口）
    std::vector<std::pair<QString, std::shared_ptr<assembly::AsmCyclicMotion>>> vecPrime;   // 20261014 ZJH Q11a 评审 A-S1 从站上的周期交换（工位名, 驱动）：全部核过再预置停止位
    // 20261031 ZJH 逐个装配工位建接线
    for (const vision::StationDef& st : sol.stations) {
        if (!vision::isAssemblyStation(st)) continue;  // 20261031 ZJH 只管装配工位
        auto pSlot = std::make_unique<Slot>();         // 20261031 ZJH 这个工位的一套接线
        pSlot->strStation = st.strName;                // 20261031 ZJH 记工位名
        QString strErr;  // 20261031 ZJH 失败原因
        // 20261010 ZJH ① 定义与主干
        if (!assembly::assemblyDefOf(st, &pSlot->def, &strErr) || !pSlot->def.validate(&strErr)) {
            // 20261031 ZJH 点名工位与定义的错误
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」：%2").arg(st.strName, strErr));
        }
        if (!assembly::trunkMatches(st.flow, pSlot->def, &strErr)) {  // 20261031 ZJH 主干与位置表对不上
            // 20261031 ZJH 点名工位，提示改一下位置表即可重生成
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的主干与拍照位置表不一致：%2（在装配页改一下拍照位置表即可重生成）").arg(st.strName, strErr));
        }
        // 20261018 ZJH Q13e-T4（设计 R10）：装配工位自己的工位触发不许是 IO——那条路的沿绕过触发中枢直接软触发（不报忙、不回完成、动作为空），
        // 还占住运行器的等帧位、让中枢的动作回配置错。与其悄悄坏着，不如装配期点名、给出路
        if (st.trigger == vision::TriggerMode::Io) {   // 20261018 ZJH 工位触发设成了 IO
            // 20261018 ZJH 拒装并点名、给改法（工位触发改回软触发，到触发来源里选数字 I/O）
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的工位触发设成了 IO：那条路绕过触发中枢（不报忙、不回完成、不带动作）——"
                                                                       "把工位触发改回软触发，到装配工位的触发来源里选「数字 I/O」").arg(st.strName));
        }
        vision::StationRunner* pRunner = sa.runner(st.strName);   // 20261010 ZJH 装配工位的运行器
        // 20261031 ZJH 没有运行器：点名工位
        if (!pRunner) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」没有运行器（不在本机执行？）").arg(st.strName));
        // 20261010 ZJH ② 位置工位：要在本机、软触发、相机来源
        // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：放行单张图片 / 图片文件夹来源——
        // 位置端口对它们本来就走「推节拍器出一帧」（AssemblerPositionPort::triggerCameraOf 空、fireTrigger），软触发的文件来源工位装配器也建节拍器
        // （SolutionAssembler::build 文件来源那一支）。仍要软触发；装配节拍（Tick）是装配工位自己的来源，不能当位置
        for (const assembly::AsmPosition& p : pSlot->def.vecPositions) {
            vision::StationRunner* pPos = sa.runner(p.strStation);  // 20261031 ZJH 位置工位的运行器
            // 20261031 ZJH 位置工位不在：点名
            if (!pPos) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的位置工位「%2」不在方案里").arg(st.strName, p.strStation));
            // 20261031 ZJH 位置工位要等触发、从相机或图片取图
            if (!vision::waitsForTrigger(pPos->def().trigger) || vision::frameSourceOf(pPos->def()).kind == vision::FrameSourceKind::Tick) {
                // 20261031 ZJH 点名不合格的位置工位
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "位置工位「%1」要软触发、从相机或图片取图").arg(p.strStation));
            }
        }
        // 20261109 ZJH CPK 统计 P3（设计「P3 定」origin）：对位工位的行按拍照位置用的相机定落盘来源——补登给出口（装配器按节拍来源先登成了文件来源，
        // 关了「模拟 / 回放也落盘」时对位行一行不写）：相机来源的位置工位消费的相机（去重；图片 / 文件夹来源的位置不算），一台都没有才照旧按文件来源
        {
            QStringList lstPosCams;   // 20261109 ZJH 拍照位置用的相机
            for (const assembly::AsmPosition& p : pSlot->def.vecPositions) {   // 20261109 ZJH 逐个拍照位置
                const vision::StationRunner* pPos = sa.runner(p.strStation);    // 20261109 ZJH 它的位置工位（上面核过在）
                if (!pPos || vision::frameSourceOf(pPos->def()).kind != vision::FrameSourceKind::Camera) continue;   // 20261109 ZJH 图片来源：不算相机
                for (const QString& strCam : pPos->def().lstCameras) {
                    if (!lstPosCams.contains(strCam)) lstPosCams << strCam;   // 20261109 ZJH 去重（目标 / 对象共用一台相机）
                }
            }
            sa.notePersistStation(st.strName, lstPosCams.isEmpty(), lstPosCams);   // 20261109 ZJH 补登（覆盖 build() 里的文件来源）
        }
        // 20261014 ZJH Q10c-T3 ②b 采集序列（裁定 Q10c-R5）：拍照阶段引用的序列要在方案里且可用（同 MERLIC「引用了有问题的序列，准备配方失败」）；
        // 硬触发同步下不许用已在 validate 里拒（R7）。几个装配工位引用同一条只取一次模板。
        // 20261014 ZJH 评审 B-I2：只核现有的拍照阶段（关掉的工段留下的那一项不挡）；B-I4：带装配好的 IO 设备的光源路数核通道上限；
        // A-M5：序列里的相机通道都要是这个装配工位的拍照位置用的相机（不然每拍去戳、改一台别人的相机）；B-I7：位置名对不上序列里的图像名时出告警
        QMap<QString, int> mapIoLights;   // 20261014 ZJH IO 设备 → 光源路数（装配好的才有）
        for (const QString& strDev : sol.ioDeviceNames()) {   // 20261014 ZJH 方案里的 IO 设备
            vision::IoDevice* pIo = sa.ioDevice(strDev);   // 20261014 ZJH 装配好的那台
            mapIoLights.insert(strDev, pIo ? pIo->lightCount() : -1);   // 20261014 ZJH 没装配上 = 不知道
        }
        QSet<QString> setPosCams;         // 20261014 ZJH 这个装配工位的拍照位置用的相机
        for (const assembly::AsmPosition& p : pSlot->def.vecPositions) setPosCams.insert(p.strCamera);   // 20261014 ZJH 逐个位置收相机
        QStringList lstSeqWarn;           // 20261014 ZJH 图像名对不上的告警
        const QMap<int, QString> mapLive = pSlot->def.liveAcqSequences();   // 20261014 ZJH 现有拍照阶段用的序列
        for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) {   // 20261014 ZJH 逐个阶段
            const auto eShot = static_cast<assembly::AsmShot>(it.key());   // 20261014 ZJH 拍照阶段
            const QString strShot = assembly::shotText(eShot);             // 20261014 ZJH 给人看
            AcqRunInput in;                                                // 20261014 ZJH 模板
            if (!acqRunInputOf(sol, it.value(), &in, &strErr, mapIoLights)) {   // 20261014 ZJH 不可用（没有 / 读不出 / 有问题，含光源路数）
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的%2：%3").arg(st.strName, strShot, strErr));   // 20261014 ZJH 点名工位、阶段与原因：装配失败
            }
            QHash<QString, QStringList> mapLaneImages;   // 20261014 ZJH 相机 → 它通道里的图像名
            for (const vision::AcqLane& lane : in.seq.vecLanes) {   // 20261014 ZJH 逐条通道
                if (lane.eDevice != vision::AcqDeviceType::ImageSource) continue;   // 20261014 ZJH IO 通道不出图
                if (!setPosCams.contains(lane.strDevice)) {                       // 20261014 ZJH A-M5：不是本工位的拍照相机
                    return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的%2用的采集序列「%3」里有相机「%4」的通道，"   // 20261014 ZJH 点名工位、阶段、序列与相机，给出路
                                                                                       "但它不是这个装配工位的拍照位置用的相机（序列每拍会去戳它、改它的参数）：删掉这条通道或换一条序列")   // 20261014 ZJH （续上一行的文字）
                                          .arg(st.strName, strShot, it.value(), lane.strDevice));   // 20261014 ZJH %1 工位、%2 阶段、%3 序列、%4 相机
                }
                QStringList& lst = mapLaneImages[lane.strDevice];   // 20261014 ZJH 这台相机的图像名
                for (const vision::AcqAction& a : lane.vecActions) {   // 20261014 ZJH 逐个动作
                    if (a.eType == vision::AcqActionType::AcquireImage) lst << a.strImage;   // 20261014 ZJH 只收采图动作的名字
                }
            }
            // 20261014 ZJH B-I7：这一阶段拍的位置（拍目标 = 目标、拍对象 / 复检 = 对象、拾取 = 料、标定走位 = 全部）名字对不上通道里的图像名 → 告警（端口照取第一张、不拒）
            for (const assembly::AsmPosition& p : pSlot->def.vecPositions) {
                const bool bShot = eShot == assembly::AsmShot::Calib   // 20261014 ZJH 这个位置在这一阶段拍不拍
                                   || (eShot == assembly::AsmShot::Target && p.eRole == assembly::AsmRole::Target)   // 20261014 ZJH 拍目标：目标位置
                                   // 20261014 ZJH 拍对象 / 复检：对象位置（20261026 ZJH P2-g1 含目标+对象）
                                   || ((eShot == assembly::AsmShot::Object || eShot == assembly::AsmShot::Recheck) && assembly::asmObjectSide(p.eRole))
                                   || (eShot == assembly::AsmShot::Pick && p.eRole == assembly::AsmRole::Part);   // 20261014 ZJH 拾取：料位置
                const QStringList lstImgs = mapLaneImages.value(p.strCamera);   // 20261014 ZJH 这台相机的图（没有通道 = 基本拍一张，不用对名字）
                if (!bShot || lstImgs.isEmpty() || lstImgs.contains(p.strName)) continue;   // 20261014 ZJH 不拍 / 基本拍 / 名字对得上：不告警
                lstSeqWarn << QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的%2用的采集序列「%3」里没有叫「%4」的图：这个位置取相机「%5」通道的第一张「%6」")   // 20261014 ZJH 点名工位、阶段、序列、位置与实际取的那张
                                  .arg(st.strName, strShot, it.value(), p.strName, p.strCamera, lstImgs.first());   // 20261014 ZJH %1 工位 … %6 第一张图名
            }
            if (!mapAcq.contains(it.value())) mapAcq.insert(it.value(), in);   // 20261014 ZJH 几个装配工位引用同一条只存一次
        }
        // 20261010 ZJH ③ 运行时：引擎变量（当前品种）与标定
        // 20261102 ZJH 第 2 刀 P2（U1 / D1）：引擎变量按配方存——这份方案的资产前缀下（换配方 = 换基准 / 补偿 / EWMA）；标定照旧在工位数据目录（方案级）
        const QString strPrefix = vision::assetPrefixOf(sol);   // 20261102 ZJH 当前配方的资产前缀（老整份方案 = assets）
        pSlot->pRt = std::make_shared<assembly::AsmRuntime>(st.strName, pSlot->def, dataDirOf(st.strName),
                                                            assembly::asmRecipeVarsFile(m_strRoot, strPrefix, st.strName), strPrefix);
        QStringList lstWarn;     // 20261031 ZJH 打开时的告警（读坏的变量或标定）
        pSlot->pRt->open(&lstWarn);  // 20261031 ZJH 读引擎变量（当前品种）与标定
        lstWarn << lstSeqWarn;   // 20261014 ZJH Q10c 评审 B-I7：序列的图像名对不上（阶段板显示）
        m_lstWarn << lstWarn;    // 20261031 ZJH 并进总告警
        if (!lstWarn.isEmpty()) m_mapWarn.insert(st.strName, lstWarn);   // 20261011 ZJH Q2a-T8 按工位记一份（阶段板显示）
        pSlot->pRt->setPositionPort(&m_port);  // 20261031 ZJH 拍照经这个位置端口
        // 20261011 ZJH Q2a-T3 主干节点参数镜像：整份灌入方案里的参数（之后改参经上面的监听逐键跟上）
        for (const vision::FlowNode& node : st.flow.nodes) pSlot->pRt->setNodeParams(node.strName, node.params);
        // 20261010 ZJH ④ 运动输出。20261011 ZJH Q4-T5：物理平台（UVW / θXY）时实轴驱动外面包一层平台换算——引擎只看虚拟 XYD，
        // 下发前逆解、读轴后正解（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）；XYθ 照旧直接接
        const align::StageParam stage = pSlot->def.stage;                      // 20261011 ZJH 物理平台
        const bool bPhys = stage.eKind != align::StageKind::Xyd;               // 20261011 ZJH 要不要换算
        const int nStageAxes = align::stageAxisCount(stage);                   // 20261011 ZJH 实轴根数（3 / 4）
        // 20261014 ZJH Q11a-T2（裁定 Q11a-R8）：从站通道的寄存器映像要放得下 [nBase, nBase + nWords)——放不下时原来要到运行时写失败才知道。
        // 主站通道不核（地址空间在 PLC 那边，Quartz 不知道）；放得下 / 不是从站返回真
        auto slaveFits = [&](comm::ICommChannel* pCh, const QString& strChannel, const QString& strWhat, int nBase, int nWords) -> bool {
            if (!dynamic_cast<comm::SlaveChannel*>(pCh)) return true;    // 20261014 ZJH 主站：不核
            const int nImage = pCh->maxWordsPerRequest();                // 20261014 ZJH 从站映像字数
            // 20261014 ZJH 评审 A-M1：比较不做「基址 + 字数」（基址接近 INT_MAX 时有符号溢出回绕会放行）
            if (nBase >= 0 && nWords <= nImage && nBase <= nImage - nWords) return true;     // 20261014 ZJH 放得下
            if (pErr) {   // 20261014 ZJH 调用方要原因才写
                // 20261014 ZJH 评审 B-m5：用户填的名字与数一次多参数替换（名字里带 %N 时链式替换会被后一个 arg 吃掉）
                *pErr = QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的%2：通道「%3」是从站，寄存器映像只有 %4 个字（地址 0–%5），放不下地址 %6 起的 %7 个字")
                            .arg(st.strName, strWhat, strChannel, QString::number(nImage), QString::number(nImage - 1), QString::number(nBase), QString::number(nWords));
            }
            return false;   // 20261014 ZJH 放不下
        };
        const int nPlcSpan = nStageAxes == 4 ? assembly::plcmap::kSpan4 : assembly::plcmap::kSpan;   // 20261014 ZJH PLC 通用映射占的字数（四轴多扩展字）
        // 20261031 ZJH 按运动输出的种类接实轴驱动
        switch (pSlot->def.motion.eKind) {
        case assembly::AsmMotionKind::None:  // 20261031 ZJH 没有运动输出
            break;   // 20261010 ZJH 没有：闭环对位报配置错
        case assembly::AsmMotionKind::Sim: {  // 20261031 ZJH 仿真平台
            if (bPhys) {   // 20261011 ZJH 起始位姿（虚拟）逆解成实轴：仿真平台存实轴
                const align::Axis3& s = pSlot->def.motion.sim.axisStart;  // 20261031 ZJH 起始位姿（虚拟）
                align::AxisVec start;         // 20261031 ZJH 逆解出来的实轴起始位
                // 20261012 ZJH Q9a 评审 A-M12：起始位姿是「仿真平台原本在哪」（读数口径），不是要下发的目标——带读数余量逆解，
                // 机械手不核工作范围（机械手原位常在基座边上，本来就不在工作范围里）
                const align::AlignStatus e = align::stageInverse(stage, align::Pose{s.dX, s.dY, s.dD}, &start, align::kStageReadSlackDeg);
                if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 起始位姿逆解不出
                    // 20261031 ZJH 点名工位与逆解失败的原因
                    return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的仿真平台起始位姿转不到：%2")
                                          .arg(st.strName, assembly::asmStageInverseError(stage, align::Pose{s.dX, s.dY, s.dD}, e)));
                }
                pSlot->pSim = std::make_shared<assembly::AsmSimStage>(pSlot->def.motion.sim, start, stage.eKind);   // 20261014 ZJH Q11a-T1 记住构型
            } else {  // 20261031 ZJH XYθ 平台：起始位姿就是实轴
                pSlot->pSim = std::make_shared<assembly::AsmSimStage>(pSlot->def.motion.sim);                       // 20261031 ZJH 仿真平台按起始位姿起
            }
            pSlot->pScene = m_mapScenes.value(st.strName);  // 20261031 ZJH 这个工位的虚拟场景（prepare 建的）
            if (pSlot->pScene) {        // 20261031 ZJH 有场景：仿真平台到位后重画
                std::shared_ptr<assembly::AsmSceneRenderer> pScene = pSlot->pScene;   // 20261010 ZJH 到位后重画（工位线程上、返回前）
                pSlot->pSim->setMovedFn([pScene, stage](const align::AxisVec& a) {   // 20261011 ZJH Q4-T3 到位回调交实轴（XYθ 就是 X / Y / D）
                    align::Pose pose;   // 20261011 ZJH Q4-T5 场景按虚拟位姿画：实轴先正解（XYθ 原样）
                    if (align::stageForward(stage, a, &pose) != align::AlignStatus::Ok) {  // 20261031 ZJH 实轴正解不出
                        QZ_LOGW("Assembly", QStringLiteral("虚拟场景重画失败：实轴正解不出（%1）").arg(assembly::asmAxesText(stage, a)));   // i18n: skip（日志）
                        return;         // 20261031 ZJH 不画了
                    }
                    QString strRenderErr;  // 20261031 ZJH 画失败的原因
                    if (!pScene->renderAt(align::Axis3{pose.dX, pose.dY, pose.dDeg}, &strRenderErr)) {  // 20261031 ZJH 按虚拟位姿重画场景
                        QZ_LOGW("Assembly", QStringLiteral("虚拟场景重画失败：%1").arg(strRenderErr));   // i18n: skip（日志）
                    }
                });
            }
            // 20261014 ZJH Q11a-T1（裁定 Q11a-R2）：经唯一装配口——XYθ 直通、物理平台包换算、轴数不符拒（原来这里手抄 bPhys 分支）
            std::shared_ptr<assembly::IAsmMotion> pMotion = assembly::asmMotionOf(pSlot->pSim, stage, &strErr);
            // 20261014 ZJH 接不成：点名工位
            if (!pMotion) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出：%2").arg(st.strName, strErr));
            pSlot->pRt->setMotion(pMotion);   // 20261014 ZJH 运行时用它下发
            break;
        }
        case assembly::AsmMotionKind::Robot: {  // 20261031 ZJH 机械手文本协议
            // 20261012 ZJH Q9a-T3：机械手文本协议——驱动收发控制器 X / Y / Rz（实轴），外面包平台换算（机械手平台：轴向 ⊙ 位姿，逆解时核工作范围）。
            // 定义校验已保证平台是机械手（裁定 Q9a-R1），这里总是包一层
            QString strChErr;   // 20261012 ZJH 查不到 / 不是文本通道的原因
            comm::TextChannel* pText = sa.commPool().textChannel(pSlot->def.motion.strChannel, &strChErr);  // 20261031 ZJH 按名取文本通道，查不到写原因
            // 20261031 ZJH 文本通道取不到：点名工位
            if (!pText) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出走机械手：%2").arg(st.strName, strChErr));
            pSlot->pRobotIo = std::make_unique<TextLineIo>(pSlot->def.motion.strChannel);                   // 20261031 ZJH 文本行读写适配器
            pSlot->pRobotIo->bind(pText);  // 20261031 ZJH 绑到这一次装配的文本通道
            auto pDrive = std::make_shared<assembly::AsmRobotDrive>(pSlot->pRobotIo.get(), pSlot->def.motion.robot);  // 20261031 ZJH 机械手驱动
            std::shared_ptr<assembly::IAsmMotion> pMotion = assembly::asmMotionOf(pDrive, stage, &strErr);   // 20261014 ZJH Q11a-T1 唯一装配口
            // 20261014 ZJH 接不成：点名工位
            if (!pMotion) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出：%2").arg(st.strName, strErr));
            pSlot->pRt->setMotion(pMotion);   // 20261014 ZJH 运行时用它下发
            break;
        }
        case assembly::AsmMotionKind::Cyclic: {   // 20261014 ZJH 周期交换
            // 20261014 ZJH Q11a-T4 周期交换（裁定 Q11a-R3）：字读写通道（主站或从站）→ 实轴驱动 → 唯一装配口（XYθ 也包一层恒等换算）
            comm::ICommChannel* pCh = sa.commPool().channel(pSlot->def.motion.strChannel);
            // 20261014 ZJH 通道不在方案里：点名
            if (!pCh) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出通道「%2」不在方案里").arg(st.strName, pSlot->def.motion.strChannel));
            const int nInWords = assembly::cyclicmap::inWords(nStageAxes);   // 20261014 ZJH 输入块要一次读完（同一拍的状态、回显、位置）
            // 20261014 ZJH 评审 B-m5：文本 / ASCII 模板通道与 PLC 那条同口径说「不读写字」；字读写通道一次读不完输入块另说
            if (pCh->maxWordsPerRequest() <= 0) {
                // 20261014 ZJH 文本 / ASCII 模板通道：拒
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出走周期交换，可通道「%2」不读写字（文本 / ASCII 模板通道只收发文本）：要配能读写寄存器的通道")
                                      .arg(st.strName, pSlot->def.motion.strChannel));
            }
            if (pCh->maxWordsPerRequest() < nInWords) {   // 20261014 ZJH 一次读不完输入块
                // 20261014 ZJH 一次读不完输入块：拒、点名两个数
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出走周期交换，可通道「%2」一次最多读写 %3 个字：输入块要一次读完 %4 个字")
                                      .arg(st.strName, pSlot->def.motion.strChannel, QString::number(pCh->maxWordsPerRequest()), QString::number(nInWords)));
            }
            const QString strWhat = QCoreApplication::translate("AssemblyAssembler", "运动输出（周期交换）");   // 20261014 ZJH 报错点名
            // 20261014 ZJH 从站：输出块要在映像里
            if (!slaveFits(pCh, pSlot->def.motion.strChannel, strWhat, pSlot->def.motion.cyclic.nOutBase, assembly::cyclicmap::outWords(nStageAxes))) return false;
            // 20261014 ZJH 从站：输入块要在映像里
            if (!slaveFits(pCh, pSlot->def.motion.strChannel, strWhat, pSlot->def.motion.cyclic.nInBase, nInWords)) return false;
            pSlot->pMotionIo = std::make_unique<ChannelWordIo>(pSlot->def.motion.strChannel);   // 20261014 ZJH 字读写适配器
            pSlot->pMotionIo->bind(pCh);   // 20261014 ZJH 绑到这一次装配的通道
            // 20261014 ZJH 周期交换驱动
            auto pDrive = std::make_shared<assembly::AsmCyclicMotion>(pSlot->pMotionIo.get(), pSlot->def.motion.cyclic, nStageAxes, pSlot->def.motion.nPollMs);
            // 20261014 ZJH 评审 A-S1：从站映像每次装配都重建清零——全部核过之后把输出块头预置成 {停止, 序号 0}（序号 0 永远不算指令，停止位等第一笔下发时清）。
            // 主站不写：输出块在 PLC / 网关那边，装配时不去动现场设备
            if (dynamic_cast<comm::SlaveChannel*>(pCh)) vecPrime.push_back(std::make_pair(st.strName, pDrive));
            std::shared_ptr<assembly::IAsmMotion> pMotion = assembly::asmMotionOf(pDrive, stage, &strErr);   // 20261014 ZJH 唯一装配口
            // 20261014 ZJH 接不成：点名工位
            if (!pMotion) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出：%2").arg(st.strName, strErr));
            pSlot->pRt->setMotion(pMotion);   // 20261014 ZJH 运行时用它下发
            break;
        }
        case assembly::AsmMotionKind::Plugin: {   // 20261014 ZJH Q11b-T3 运动插件（裁定 Q11b-R4）：借用装配器开好的运动设备 → 实轴驱动 → 唯一装配口
            vision::MotionDevice* pDev = sa.motionDevice(pSlot->def.motion.strDevice);   // 20261014 ZJH 按名字借用
            if (!pDev) {   // 20261014 ZJH 方案 motion.devices 里没有，或打不开（装配器那一步已失败时到不了这里）
                // 20261031 ZJH 点名工位与没装配的运动设备
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出指的运动设备「%2」没装配（方案 motion.devices 里没有）")
                                      .arg(st.strName, pSlot->def.motion.strDevice));
            }
            const QVector<int> vecMap = assembly::asmPluginAxisMap(pSlot->def);   // 20261014 ZJH 实际用的轴映射（缺省 0..n−1）
            for (const int nAxis : vecMap) {   // 20261014 ZJH 轴号要在设备的轴数内
                if (nAxis >= pDev->axisCount()) {  // 20261031 ZJH 轴号超出设备的轴数
                    // 20261031 ZJH 点名工位、设备、轴号与轴数
                    return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出用运动设备「%2」的轴 %3，可它只有 %4 根轴（在方案 motion.axisMap 里改）")
                                          .arg(st.strName, pSlot->def.motion.strDevice, QString::number(nAxis), QString::number(pDev->axisCount())));
                }
            }
            auto pDrive = std::make_shared<assembly::AsmPluginMotion>(pDev, vecMap, pSlot->def.motion.nPollMs);   // 20261014 ZJH 驱动
            std::shared_ptr<assembly::IAsmMotion> pMotion = assembly::asmMotionOf(pDrive, stage, &strErr);   // 20261014 ZJH 唯一装配口
            // 20261014 ZJH 接不成：点名工位
            if (!pMotion) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出：%2").arg(st.strName, strErr));
            pSlot->pRt->setMotion(pMotion);   // 20261014 ZJH 运行时用它下发
            break;
        }
        case assembly::AsmMotionKind::Plc: {  // 20261031 ZJH 运动输出走 PLC 寄存器
            comm::ICommChannel* pCh = sa.commPool().channel(pSlot->def.motion.strChannel);  // 20261031 ZJH 按名取字读写通道
            // 20261031 ZJH 通道不在方案里：点名
            if (!pCh) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出通道「%2」不在方案里").arg(st.strName, pSlot->def.motion.strChannel));
            // 20261012 ZJH Q9a 评审 A-M13：文本 / ASCII 模板通道不读写字（向导不列它们，手改方案会配上）——装配时就点名，别等运行时才报写失败
            if (pCh->maxWordsPerRequest() <= 0) {
                // 20261031 ZJH 点名工位与不读写字的通道
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出走 PLC，可通道「%2」不读写字（文本 / ASCII 模板通道只收发文本）：要配能读写寄存器的通道")
                                      .arg(st.strName, pSlot->def.motion.strChannel));
            }
            // 20261014 ZJH 评审 A-M6：单笔字数要够（四轴读当前轴位一次读完 B+4..49 共 46 个字）——上限配小了运行时每次读都失败
            if (pCh->maxWordsPerRequest() < assembly::AsmPlcMotion::requestWords(nStageAxes)) {
                // 20261014 ZJH 单笔字数不够：拒、点名两个数
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出走 PLC，可通道「%2」一次最多读写 %3 个字：读当前轴位要一次读完 %4 个字")
                                      .arg(st.strName, pSlot->def.motion.strChannel, QString::number(pCh->maxWordsPerRequest()),
                                           QString::number(assembly::AsmPlcMotion::requestWords(nStageAxes))));
            }
            // 20261014 ZJH 从站：映射区要在映像里
            if (!slaveFits(pCh, pSlot->def.motion.strChannel, QCoreApplication::translate("AssemblyAssembler", "运动输出"), pSlot->def.motion.nBase, nPlcSpan)) return false;
            pSlot->pMotionIo = std::make_unique<ChannelWordIo>(pSlot->def.motion.strChannel);  // 20261031 ZJH 字读写适配器
            pSlot->pMotionIo->bind(pCh);  // 20261031 ZJH 绑到这一次装配的通道
            // 20261011 ZJH Q4-T5 实轴 3 / 4 根（四轴 UVW 第 4 根走扩展字）；物理平台包平台换算
            // 20261014 ZJH Q11a-T1 记住构型；Q11a-T2 轮询周期按方案（原来写死 10 ms）
            auto pPlc = std::make_shared<assembly::AsmPlcMotion>(pSlot->pMotionIo.get(), pSlot->def.motion.nBase, pSlot->def.motion.nPollMs, nStageAxes, stage.eKind);
            pPlc->setIntExp(pSlot->def.plc.nIntExp);   // 20261106 ZJH 现场简化 P4：整数倍率按方案（PLC 通用映射同一个口径）
            std::shared_ptr<assembly::IAsmMotion> pMotion = assembly::asmMotionOf(pPlc, stage, &strErr);   // 20261014 ZJH Q11a-T1 唯一装配口
            // 20261014 ZJH 接不成：点名工位
            if (!pMotion) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出：%2").arg(st.strName, strErr));
            pSlot->pRt->setMotion(pMotion);   // 20261014 ZJH 运行时用它下发
            break;
        }
        }
        // 20261010 ZJH ⑤ 触发中枢与 PLC 命令字
        pSlot->pRunPort = std::make_unique<assembly::AsmRunnerPort>(pRunner);
        pSlot->pHub = std::make_unique<assembly::AsmTriggerHub>(pSlot->pRt, pSlot->pRunPort.get());  // 20261031 ZJH 中枢用运行时与运行口
        pSlot->pHub->setMarkTrainedFn(m_fnMarkTrained);   // 20261106 ZJH 现场简化 P4：PLC 发标定前核标定来源 Mark（没接 = 不核）
        if (pSlot->def.plc.bEnabled) {              // 20261031 ZJH 开了 PLC 命令字才接
            comm::ICommChannel* pCh = sa.commPool().channel(pSlot->def.plc.strChannel);              // 20261031 ZJH 按名取命令字通道
            // 20261031 ZJH 通道不在方案里：点名
            if (!pCh) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的 PLC 命令字通道「%2」不在方案里").arg(st.strName, pSlot->def.plc.strChannel));
            if (pCh->maxWordsPerRequest() <= 0) {   // 20261012 ZJH Q9a 评审 A-M13：同上
                // 20261031 ZJH 点名工位与不读写字的通道
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的 PLC 命令字通道「%2」不读写字（文本 / ASCII 模板通道只收发文本）：要配能读写寄存器的通道")
                                      .arg(st.strName, pSlot->def.plc.strChannel));
            }
            if (pCh->maxWordsPerRequest() < assembly::AsmPlcPoller::requestWords()) {   // 20261014 ZJH 评审 A-M6：同上（回复一次写 13 个字）
                // 20261014 ZJH 单笔字数不够：拒、点名两个数
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的 PLC 命令字通道「%2」一次最多读写 %3 个字：回复要一次写 %4 个字")
                                      .arg(st.strName, pSlot->def.plc.strChannel, QString::number(pCh->maxWordsPerRequest()),
                                           QString::number(assembly::AsmPlcPoller::requestWords())));
            }
            if (!slaveFits(pCh, pSlot->def.plc.strChannel, QCoreApplication::translate("AssemblyAssembler", "PLC 命令字"), pSlot->def.plc.nBase, nPlcSpan)) return false;   // 20261014 ZJH Q11a-T2 同上
            pSlot->pPlcIo = std::make_unique<ChannelWordIo>(pSlot->def.plc.strChannel);  // 20261031 ZJH 命令字的字读写适配器
            pSlot->pPlcIo->bind(pCh);  // 20261031 ZJH 绑到这一次装配的通道
            // 20261011 ZJH Q4-T5 四轴 UVW：回复多写第 4 根（B+50..51）
            pSlot->pPoller = std::make_unique<assembly::AsmPlcPoller>(pSlot->pHub.get(), pSlot->pPlcIo.get(), pSlot->def.plc.nBase, pSlot->def.plc.nPollMs, nStageAxes);
            pSlot->pPoller->setIntExp(pSlot->def.plc.nIntExp);   // 20261106 ZJH 现场简化 P4：整数倍率按方案
        }
        // 20261012 ZJH Q9a-T4 机器人请求：文本通道 → 一行一问一答 → 监听器（照 PLC 轮询器：start 起、拆工位先 quiesce 再 stop）。
        // 与机械手运动输出同一条通道由定义校验拒（裁定 Q9a-R5）
        if (pSlot->def.robotReq.bEnabled) {
            QString strChErr;   // 20261012 ZJH 查不到 / 不是文本通道的原因
            // 20261031 ZJH 按名取文本通道，查不到写原因
            comm::TextChannel* pText = sa.commPool().textChannel(pSlot->def.robotReq.strChannel, &strChErr);
            // 20261031 ZJH 文本通道取不到：点名工位
            if (!pText) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的机器人请求：%2").arg(st.strName, strChErr));
            pSlot->pReqIo = std::make_unique<TextLineIo>(pSlot->def.robotReq.strChannel);  // 20261031 ZJH 文本行读写适配器
            pSlot->pReqIo->bind(pText);  // 20261031 ZJH 绑到这一次装配的文本通道
            // 20261012 ZJH Q9a 评审 A-I4：回复里偏差 / 残差换到与 x / y / rz 同一个坐标系（机械手平台 = 控制器轴向）
            pSlot->pListener = std::make_unique<assembly::AsmRobotListener>(pSlot->pHub.get(), pSlot->pReqIo.get(), pSlot->def.robotReq,
                                                                             assembly::asmControllerSign(pSlot->def));
        }
        // 20261018 ZJH Q13e-T4 数字 I/O 触发（设计 R8）：借装配器这一代开好的 IO 设备（重装 / 停机 / 卸载都会换代：拆工位钩子里先停监听器）；
        // 线号要在设备的路数之内。监听器照 PLC 轮询器：start 起、拆工位先 quiesce 再 stop
        if (pSlot->def.io.bEnabled) {
            vision::IoDevice* pIoDev = sa.ioDevice(pSlot->def.io.strDevice);   // 20261018 ZJH 按名字借用
            if (!pIoDev) {   // 20261018 ZJH 方案 io.devices 里没有这台（或没装配上）
                // 20261018 ZJH 拒装并点名工位与设备
                return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的数字 I/O 触发指的 IO 设备「%2」没装配（方案 io.devices 里没有）")
                                      .arg(st.strName, pSlot->def.io.strDevice));
            }
            for (const assembly::AsmIoAction& a : pSlot->def.io.vecActions) {   // 20261018 ZJH 动作输入线在输入路数之内
                if (a.nLine >= pIoDev->inputCount()) {   // 20261018 ZJH 超出输入路数
                    // 20261018 ZJH 拒装并点名线号与路数
                    return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的数字 I/O 触发用输入线 %2，可 IO 设备「%3」只有 %4 路输入")
                                          .arg(st.strName, QString::number(a.nLine), pSlot->def.io.strDevice, QString::number(pIoDev->inputCount())));
                }
            }
            for (const int nOut : {pSlot->def.io.nBusy, pSlot->def.io.nDone, pSlot->def.io.nOk, pSlot->def.io.nNg, pSlot->def.io.nError}) {   // 20261018 ZJH 握手输出线
                if (nOut >= pIoDev->outputCount()) {   // 20261018 ZJH 超出输出路数（-1 = 不接，自然不超）
                    // 20261018 ZJH 拒装并点名线号与路数
                    return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的数字 I/O 触发用输出线 %2，可 IO 设备「%3」只有 %4 路输出")
                                          .arg(st.strName, QString::number(nOut), pSlot->def.io.strDevice, QString::number(pIoDev->outputCount())));
                }
            }
            // 20261018 ZJH 建监听器（构造时向中枢登记完成监听；start 时才起线程）
            pSlot->pIoListener = std::make_unique<assembly::AsmIoListener>(pSlot->pHub.get(), pIoDev, pSlot->def.io);
        }
        // 20261010 ZJH ⑥ 追踪钩子：节点开始时刻、一轮结束成条
        std::shared_ptr<assembly::AsmRuntime> pRt = pSlot->pRt;
        // 20261031 ZJH 工位每个节点开始时记下时刻
        pRunner->setNodeStartFn([pRt](quint64 nSeq, const QString& strNode) { pRt->noteNodeStart(nSeq, strNode); });
        // 20261031 ZJH 一轮跑完由运行时成条
        pRunner->setRunDoneFn([pRt](const vision::RunRecord& rec) { pRt->finishRun(rec); });
        // 20261109 ZJH CPK 统计 P2：对位结果每件随件落盘（产品偏差 / 复检偏差 / 贴合残差，进记录库 runs.vals）——
        // 工位线程跑完一轮、回复与发布之前从结果表抄，同一件的记录带着自己的对位数进落盘出口，不另开跨线程的共享状态
        pRunner->setFixedRecordValues(assembly::asmRecordValueSpecs());
        vecNew.push_back(std::move(pSlot));  // 20261031 ZJH 收进这一代
    }
    // 20261012 ZJH Q9a 评审 A-I2：文本通道一条只给一个用处——跨装配工位也核（一问一答发前丢旧、对端主动来的行要被取走，共用就互相抢）
    {
        QVector<QPair<QString, assembly::AssemblyDef>> vecDefs;   // 20261012 ZJH 各装配工位（工位名, 定义）
        for (const auto& p : vecNew) vecDefs.append(qMakePair(p->strStation, p->def));  // 20261031 ZJH 逐个工位收（工位名, 定义）
        QString strClaimErr;   // 20261012 ZJH 哪条通道被谁和谁同时用
        // 20261031 ZJH 文本通道被多个用处共用：拒
        if (!assembly::asmCheckTextChannelClaims(vecDefs, &strClaimErr)) return fail(pErr, strClaimErr);
        // 20261014 ZJH Q11a 评审 A-M6：周期交换的两块与同一条字读写通道上别的映射区（别的工位的块、PLC 通用映射）不能重叠
        if (!assembly::asmCheckWordRangeClaims(vecDefs, &strClaimErr)) return fail(pErr, strClaimErr);
        // 20261014 ZJH Q11b（裁定 Q11b-R6）：同一台运动设备的同一根轴只给一个装配工位（不同的轴可以分给不同的工位）
        if (!assembly::asmCheckMotionAxisClaims(vecDefs, &strClaimErr)) return fail(pErr, strClaimErr);
        // 20261018 ZJH Q13e 评审 B-I4 / A-M4：同一台方案 IO 设备上，数字 I/O 的握手线只许一个写者、动作线只许一个读者（与塔灯、相机同步线、普通工位的线一起核）
        if (!assembly::asmCheckIoLineClaims(sol, vecDefs, &strClaimErr)) return fail(pErr, strClaimErr);
    }
    // 20261014 ZJH Q11a 评审 A-S1：从站上的周期交换预置停止位（核都过了才写；写的是本机映像，失败只会是映像出了事）
    for (const auto& p : vecPrime) {
        QString strPrimeErr;   // 20261014 ZJH 写不进的原因
        if (!p.second->primeHalt(&strPrimeErr)) {   // 20261014 ZJH 写 {停止, 序号 0}
            // 20261014 ZJH 写不进：拒、点名工位
            return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的运动输出（周期交换）：预置停止位写不进从站映像：%2").arg(p.first, strPrimeErr));
        }
    }
    // 20261010 ZJH 全部合格：换上、运行时进目录、开端口
    m_vecSlots = std::move(vecNew);
    for (const auto& p : m_vecSlots) m_pDir->add(p->pRt);  // 20261031 ZJH 运行时进目录，工步节点运行时按工位名取到它
    m_port.setAcqSequences(mapAcq);   // 20261014 ZJH Q10c-T3 执行模板（没有引用的 = 空表，请求带了序列名的那一拍拒）
    if (!m_vecSlots.empty()) m_port.open(&sa);             // 20261031 ZJH 有装配工位才开端口
    return true;                      // 20261031 ZJH 全部装配好
}

// 20261031 ZJH 顶栏启动之前：接线被停止拆掉而方案里又有装配工位时按方案重接
bool AssemblyAssembler::rewireForStart(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr) {
    if (isActive()) return true;   // 20261012 ZJH 接线还在（装配过、还没被停止拆掉）：不动
    bool bHasAsm = false;          // 20261012 ZJH 方案里有没有装配工位
    for (const vision::StationDef& st : sol.stations) {  // 20261031 ZJH 看方案里有没有装配工位
        if (vision::isAssemblyStation(st)) {             // 20261031 ZJH 是装配工位
            bHasAsm = true;        // 20261031 ZJH 有一个就够
            break;
        }
    }
    if (!bHasAsm) return true;     // 20261012 ZJH 没有装配工位：什么都不接
    // 20261012 ZJH 按方案重接：虚拟场景回到起点重画（仿真平台也回起点）→ 接线（运行器与通道取装配器这一代的）
    if (!prepare(sol, pErr)) return false;
    return build(sol, sa, pErr);   // 20261031 ZJH 用装配器这一代的运行器与通道重接
}

// 20261031 ZJH 起全部装配工位的轮询与监听，任一起不来返回假
bool AssemblyAssembler::start(QString* pErr) {
    for (const auto& p : m_vecSlots) {  // 20261031 ZJH 逐个装配工位
        if (p->pPoller && !p->pPoller->start(pErr)) return false;   // 20261010 ZJH 起 PLC 命令字轮询
        if (p->pListener && !p->pListener->start(pErr)) return false;   // 20261012 ZJH Q9a-T4 起机器人请求监听
        if (p->pIoListener && !p->pIoListener->start(pErr)) return false;   // 20261018 ZJH Q13e-T4 起数字 I/O 触发
    }
    return true;  // 20261031 ZJH 都起来了
}

// 20261031 ZJH 停全部装配工位的轮询与监听，运行时保留
void AssemblyAssembler::stop() {
    for (const auto& p : m_vecSlots) {        // 20261031 ZJH 逐个装配工位
        if (p->pPoller) p->pPoller->stop();   // 20261010 ZJH 停轮询（不再接 PLC 命令）
        if (p->pListener) p->pListener->stop();   // 20261012 ZJH Q9a-T4 停机器人请求监听（动作在跑：回完成或被中止）
        if (p->pIoListener) p->pIoListener->stop();   // 20261018 ZJH Q13e-T4 停数字 I/O 触发（动作在跑：写回完成或出错 + 完成）
    }
}

// 20261031 ZJH 优雅停止第一步：不再接新命令，在跑的动作照常做完
void AssemblyAssembler::quiesce() {
    // 20261015 ZJH Q13a-T2 只做拆工位的第一步：不再接新命令（新来的当场回 4 / 中止、机器人回被中止），在跑的动作照常做完
    for (const auto& p : m_vecSlots) {
        if (p->pPoller) p->pPoller->quiesce();       // 20261015 ZJH PLC 命令字
        if (p->pListener) p->pListener->quiesce();   // 20261015 ZJH 机器人请求
        if (p->pIoListener) p->pIoListener->quiesce();   // 20261018 ZJH Q13e-T4 数字 I/O 触发
    }
}

// 20261031 ZJH 拆工位钩子：不接新命令、中止、等收尾、停轮询、出目录、关端口、解绑、接线留到下一代
void AssemblyAssembler::beforeTeardown() {
    if (m_vecSlots.empty()) return;   // 20261010 ZJH 没有接线：什么都不做
    // 20261010 ZJH 评审 I1：顺序是「不接新命令 → 中止 → 等收尾 → 停轮询」。原来先停轮询：动作被中止的完成没人写回，
    // PLC 一直看着状态 1 等下去。现在轮询线程在等收尾期间照常把「被中止」写回；没赶上的由 stop 当场补写 4 / 中止
    for (const auto& p : m_vecSlots) {
        if (p->pPoller) p->pPoller->quiesce();   // 20261010 ZJH ① 不再接新命令（新来的当场回 4 / 中止）
        if (p->pListener) p->pListener->quiesce();   // 20261012 ZJH Q9a-T4 机器人请求同理（新来的当场回被中止）
        if (p->pIoListener) p->pIoListener->quiesce();   // 20261018 ZJH Q13e-T4 数字 I/O 触发同理（新来的当场回出错 + 完成）
    }
    for (const auto& p : m_vecSlots) {   // 20261031 ZJH 逐个中止在跑的动作
        if (p->pHub) p->pHub->abort();   // 20261010 ZJH ② 中止在跑的动作（工步协作退出）
    }
    // 20261010 ZJH ③ 等它们收尾（有上限：卡住就记日志照拆，接线留到下一代才放，不会悬空）
    QElapsedTimer t;
    t.start();  // 20261031 ZJH 开始计等待时间
    for (const auto& p : m_vecSlots) {  // 20261031 ZJH 逐个等收尾，共用一个上限
        while (p->pHub && p->pHub->busy() && t.elapsed() < kAbortWaitMs) QThread::msleep(5);  // 20261031 ZJH 在忙且没到上限就睡一小片
        if (p->pHub && p->pHub->busy()) QZ_LOGW("Assembly", QStringLiteral("装配工位 %1 的动作 %2 ms 内没收尾，照拆").arg(p->strStation).arg(kAbortWaitMs));   // i18n: skip（日志）
    }
    stop();                                                           // 20261010 ZJH ④ 停轮询（还在等完成的当场回 4 / 中止）
    for (const auto& p : m_vecSlots) m_pDir->remove(p->strStation);   // 20261010 ZJH ⑤ 出目录（之后的工步拿不到服务，报配置错）
    m_port.close();                                                   // 20261010 ZJH ⑥ 关端口（中止端口里在途的拍照请求）
    // 20261012 ZJH Q9a-T3 解绑文本通道：通道随通道池拆掉，没收尾的工步再发一律报「没接上」，不碰已拆的通道
    for (const auto& p : m_vecSlots) {
        if (p->pRobotIo) p->pRobotIo->bind(nullptr);                  // 20261031 ZJH 解绑机械手运动的文本通道
        if (p->pReqIo) p->pReqIo->bind(nullptr);   // 20261012 ZJH Q9a-T4 机器人请求同理
    }
    for (auto& p : m_vecSlots) m_vecRetired.push_back(std::move(p));  // 20261010 ZJH ⑦ 接线留到下一代
    m_vecSlots.clear();  // 20261031 ZJH 在用的接线已全部移走
}

// 20261031 ZJH 改拍照位置表：忙时拒，只换位置行，全量重装后回调
bool applyAssemblyTable(vision::Solution* pSol, const QString& strStation, const QVector<assembly::AsmPosition>& vecRows,
                        assembly::AsmTriggerHub* pHub, const AsmTableApplyHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261010 ZJH 成功时 *pErr 只装告警
    // 20261010 ZJH ① 动作进行中：拒、方案不动（重装会把它中止；改到一半的表也不该接着跑）
    if (pHub && pHub->busy()) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "动作进行中，跑完再改拍照位置表"));
    // 20261010 ZJH ② 只换位置行（品种、平台、运动、PLC 取方案现行那份）：改表、重生成主干、增删位置工位、记审计；失败方案原样
    assembly::AsmTableChange chg;   // 20261010 ZJH 增删了哪些位置工位（记日志）
    QString strErr;                 // 20261010 ZJH 失败原因
    // 20261031 ZJH 改位置行，失败方案原样
    if (!assembly::applyPositionRows(pSol, strStation, vecRows, &chg, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("Assembly", QStringLiteral("拍照位置表 %1：新建 %2 个、删 %3 个、保留 %4 个位置工位")   // i18n: skip（日志）
                            .arg(strStation).arg(chg.lstAdded.size()).arg(chg.lstRemoved.size()).arg(chg.lstKept.size()));
    QStringList lstWarn;   // 20261011 ZJH Q2a 评审 C1：表进了方案但要让人知道的事
    // 20261011 ZJH Q2a 评审 C1：位置真删了，挂在上面的卡槽跟着去掉——说出来（原来只记审计，界面上看不出检测少了）
    if (!chg.lstSlotsDropped.isEmpty()) {
        // 20261031 ZJH 点名去掉的卡槽
        lstWarn << QCoreApplication::translate("AssemblyAssembler", "删掉的位置上挂着的卡槽跟着去掉了：%1")
                       .arg(chg.lstSlotsDropped.join(QCoreApplication::translate("AssemblyAssembler", "、")));
    }
    // 20261010 ZJH ③ 全量重装：位置工位增删了，运行器、相机、触发中枢都要换一套。没成表照样留在方案里（返回真），告警交出去
    if (hooks.fnReassemble) {
        QString strRe;   // 20261010 ZJH 重装失败原因
        // 20261031 ZJH 重装没成就记一条告警
        if (!hooks.fnReassemble(&strRe)) lstWarn << QCoreApplication::translate("AssemblyAssembler", "运行没重装成：%1").arg(strRe);
    }
    if (pErr) *pErr = lstWarn.join(QCoreApplication::translate("AssemblyAssembler", "；"));   // 20261011 ZJH 告警交出去（空 = 没有）
    // 20261010 ZJH ④ 收尾：运行画面重铺、留在这个装配工位上
    if (hooks.fnAfter) hooks.fnAfter();
    return true;   // 20261010 ZJH 表已进方案
}

// 20261031 ZJH 改卡槽表：忙时拒，改表后全量重装再回调
bool applyAssemblySlots(vision::Solution* pSol, const QString& strStation, const QVector<assembly::AsmSlot>& vecSlots,
                        assembly::AsmTriggerHub* pHub, const AsmTableApplyHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261011 ZJH 成功时 *pErr 只装告警
    // 20261011 ZJH ① 动作进行中：拒、方案不动（重装会把它中止）
    if (pHub && pHub->busy()) return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "动作进行中，跑完再改卡槽"));
    // 20261011 ZJH ② 改卡槽表：校验、挂进位置工位 / 记录工位、写回定义、记审计；失败方案原样
    assembly::AsmSlotChange chg;   // 20261011 ZJH 动了哪些工位（记日志）
    QString strErr;                // 20261011 ZJH 失败原因
    // 20261031 ZJH 改卡槽表，失败方案原样
    if (!assembly::applySlotTable(pSol, strStation, vecSlots, &chg, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("Assembly", QStringLiteral("卡槽表 %1：%2 个卡槽；卡槽区变了 %3 个工位、新建记录工位 %4 个、删 %5 个")   // i18n: skip（日志）
                            .arg(strStation).arg(vecSlots.size()).arg(chg.lstMounted.size()).arg(chg.lstAdded.size()).arg(chg.lstRemoved.size()));
    // 20261011 ZJH ③ 全量重装：位置工位的流程变了、记录工位增删了。没成卡槽表照样留在方案里（返回真），告警交出去
    if (hooks.fnReassemble) {
        QString strRe;   // 20261011 ZJH 重装失败原因
        // 20261031 ZJH 重装没成就把原因作为告警交出去
        if (!hooks.fnReassemble(&strRe) && pErr) *pErr = QCoreApplication::translate("AssemblyAssembler", "运行没重装成：%1").arg(strRe);
    }
    // 20261011 ZJH ④ 收尾：运行画面重铺、留在这个装配工位上
    if (hooks.fnAfter) hooks.fnAfter();
    return true;   // 20261011 ZJH 卡槽表已进方案
}

// 20261031 ZJH 新建装配工位：任一装配工位在忙就拒，建好后全量重装再回调
bool createAssembly(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                    const AsmTableApplyHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261011 ZJH 成功时 *pErr 只装告警
    // 20261011 ZJH ① 任一装配工位动作进行中：拒、方案不动（新建要整份重装，会把在跑的动作都中止）
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261011 ZJH 在忙的工位
    if (!strBusy.isEmpty()) {  // 20261031 ZJH 有工位在忙
        // 20261031 ZJH 点名在忙的工位
        return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」动作进行中：跑完再新建装配工位（新建要整份重装，会把在跑的动作中止）").arg(strBusy));
    }
    // 20261011 ZJH ② 方案里建：装配工位 + 位置工位 + 主干 + 卡槽、记审计；失败方案原样
    assembly::AsmTableChange chg;   // 20261011 ZJH 建了哪些位置工位（记日志）
    QString strErr;                 // 20261011 ZJH 失败原因
    // 20261031 ZJH 在方案里建，失败方案原样
    if (!assembly::createAssemblyStation(pSol, strName, def, &chg, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("Assembly", QStringLiteral("新建装配工位 %1：位置工位 %2 个").arg(strName.trimmed()).arg(chg.lstAdded.size()));   // i18n: skip（日志）
    if (hooks.fnBeforeReassemble) hooks.fnBeforeReassemble();   // 20261104 ZJH P5-5 重装之前的补充（位置工位的图像来源）
    // 20261011 ZJH ③ 全量重装 → 收尾（重装没成工位照样留在方案里，告警交出去）
    reassembleAndFinish(hooks, QStringList(), pErr);
    return true;   // 20261011 ZJH 已进方案
}

// 20261031 ZJH 删除装配工位：任一装配工位在忙就拒，删完全量重装再回调
bool removeAssembly(vision::Solution* pSol, const QString& strName, const AssemblyAssembler* pAsm, const AsmTableApplyHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261011 ZJH 成功时 *pErr 只装告警
    // 20261011 ZJH ① 任一装配工位动作进行中：拒、方案不动
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261011 ZJH 在忙的工位
    if (!strBusy.isEmpty()) {  // 20261031 ZJH 有工位在忙
        // 20261031 ZJH 点名在忙的工位
        return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」动作进行中：跑完再删装配工位").arg(strBusy));
    }
    // 20261011 ZJH ② 方案里删：它自己与归它的位置 / 记录工位、记审计；失败方案原样
    QStringList lstRemoved;   // 20261011 ZJH 删掉的工位（记日志）
    QString strErr;           // 20261011 ZJH 失败原因
    // 20261031 ZJH 在方案里删，失败方案原样
    if (!assembly::removeAssemblyStation(pSol, strName, &lstRemoved, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("Assembly", QStringLiteral("删除装配工位 %1：共删 %2 个工位").arg(strName).arg(lstRemoved.size()));   // i18n: skip（日志）
    // 20261011 ZJH ③ 全量重装 → 收尾
    reassembleAndFinish(hooks, QStringList(), pErr);
    return true;   // 20261011 ZJH 已进方案
}

// 20261031 ZJH 改装配工位设置：任一装配工位在忙就拒，改完全量重装再回调
bool applyAssemblyDef(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                      const AsmTableApplyHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261011 ZJH 成功时 *pErr 只装告警
    // 20261011 ZJH ① 任一装配工位动作进行中：拒、方案不动
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261011 ZJH 在忙的工位
    if (!strBusy.isEmpty()) {  // 20261031 ZJH 有工位在忙
        // 20261031 ZJH 点名在忙的工位
        return fail(pErr, QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」动作进行中：跑完再改设置").arg(strBusy));
    }
    // 20261011 ZJH ② 方案里改：向导管的字段（位置表、轴向、运动、触发、工段）写进去，位置表变了走改表那条路；失败方案原样
    assembly::AsmTableChange chg;   // 20261011 ZJH 位置工位的增删（记日志）
    QString strErr;                 // 20261011 ZJH 失败原因
    // 20261031 ZJH 在方案里改，失败方案原样
    if (!assembly::applyAssemblySettings(pSol, strName, def, &chg, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("Assembly", QStringLiteral("装配工位设置 %1：新建 %2 个、删 %3 个、保留 %4 个位置工位")   // i18n: skip（日志）
                            .arg(strName).arg(chg.lstAdded.size()).arg(chg.lstRemoved.size()).arg(chg.lstKept.size()));
    // 20261011 ZJH ③ 全量重装 → 收尾（位置删了、卡槽跟着去掉的告警一起交出去）
    reassembleAndFinish(hooks, droppedSlotWarnings(chg), pErr);
    return true;   // 20261011 ZJH 已进方案
}

// 20261031 ZJH 方案 comm 段里能读写寄存器的通道名
QStringList asmWordChannels(const QJsonObject& comm) {
    QStringList lst;   // 20261011 ZJH 交回
    // 20261011 ZJH comm 段的形状由 04通信/CommConfig 定（{"channels":[{"name", "protocol":{"type"}}]}）；逐条看协议
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {
        const QJsonObject o = v.toObject();                                     // 20261011 ZJH 一条通道
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();   // 20261011 ZJH 通道名（CommConfig 同样去首尾空白）
        if (strName.isEmpty()) continue;                                        // 20261011 ZJH 空名跳过
        const QString strType = o.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString(QStringLiteral("modbusTcp"));   // 20261011 ZJH 缺省同 CommConfig
        if (strType == QLatin1String("ascii")) continue;                        // 20261011 ZJH ASCII 模板只收发文本，不能读写寄存器
        if (strType == QLatin1String("text")) continue;                         // 20261012 ZJH Q9a-T3 文本协议（机械手）也不能
        lst << strName;  // 20261031 ZJH 收进候选
    }
    return lst;          // 20261031 ZJH 交回通道名表
}

// 20261031 ZJH 方案 comm 段里文本协议的通道名
QStringList asmTextChannels(const QJsonObject& comm) {
    QStringList lst;   // 20261012 ZJH 交回
    // 20261031 ZJH 逐条通道看协议
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {
        const QJsonObject o = v.toObject();                                     // 20261012 ZJH 一条通道
        const QString strName = o.value(QStringLiteral("name")).toString().trimmed();   // 20261012 ZJH 通道名（同 CommConfig 去首尾空白）
        if (strName.isEmpty()) continue;                                        // 20261012 ZJH 空名跳过
        if (o.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() != QLatin1String("text")) continue;   // 20261012 ZJH 只要文本协议
        lst << strName;  // 20261031 ZJH 收进候选
    }
    return lst;          // 20261031 ZJH 交回通道名表
}

// 20261031 ZJH 这个装配工位机械手链路的一句话，没有机械手链路时 pbHas 为假
QString AssemblyAssembler::robotStatusText(const QString& strStation, bool* pbHas) const {
    if (pbHas) *pbHas = false;                // 20261031 ZJH 先当没有机械手链路
    const Slot* pSlot = slotOf(strStation);   // 20261012 ZJH 这个装配工位的接线
    if (!pSlot || (!pSlot->pRobotIo && !pSlot->pListener)) return QString();   // 20261012 ZJH 没有机械手链路
    if (pbHas) *pbHas = true;                 // 20261031 ZJH 有机械手运动输出或机器人请求
    QStringList lst;   // 20261012 ZJH 逐段
    // 20261012 ZJH Q9a 评审 B-5：没连上时分清是等机械手连进来（服务端）、在重连（客户端退避中）还是没接上
    auto linkText = [](const TextLineIo* pIo) {
        if (pIo->linkUp()) return QCoreApplication::translate("AssemblyAssembler", "已连");  // 20261031 ZJH 链路连着
        const comm::TextChannel* pCh = pIo->channel();   // 20261012 ZJH 绑的通道（没绑 = 没接上）
        if (!pCh) return QCoreApplication::translate("AssemblyAssembler", "没接上");          // 20261031 ZJH 没绑通道
        if (pCh->isServer()) return QCoreApplication::translate("AssemblyAssembler", "等机械手连进来");  // 20261031 ZJH 服务端：等机械手连进来
        if (pCh->state() == comm::LinkState::Connecting) return QCoreApplication::translate("AssemblyAssembler", "重连中");  // 20261031 ZJH 客户端在退避重连
        return QCoreApplication::translate("AssemblyAssembler", "没连上");                    // 20261031 ZJH 别的情况都算没连上
    };
    if (pSlot->pRobotIo) {  // 20261031 ZJH 有机械手运动输出
        // 20261031 ZJH 一段：机械手运动的通道名与连接状态
        lst << QCoreApplication::translate("AssemblyAssembler", "机械手运动：文本通道 %1 %2").arg(pSlot->pRobotIo->channelName(), linkText(pSlot->pRobotIo.get()));
    }
    if (pSlot->pListener && pSlot->pReqIo) {  // 20261031 ZJH 开了机器人请求
        const QString strLast = pSlot->pListener->lastRequestText();   // 20261012 ZJH 最近一次请求与回复
        // 20261031 ZJH 一段：机器人请求的通道名、连接状态与最近一次请求
        lst << QCoreApplication::translate("AssemblyAssembler", "机器人请求：文本通道 %1 %2；%3")
                   .arg(pSlot->pReqIo->channelName(), linkText(pSlot->pReqIo.get()),
                        strLast.isEmpty() ? QCoreApplication::translate("AssemblyAssembler", "还没有请求")
                                          : QCoreApplication::translate("AssemblyAssembler", "最近一次 %1").arg(strLast));
    }
    return lst.join(QLatin1Char('\n'));   // 20261012 ZJH 一段一行
}

// 20261031 ZJH 按工位名找在用的接线，没有返回空
AssemblyAssembler::Slot* AssemblyAssembler::slotOf(const QString& strStation) const {
    for (const auto& p : m_vecSlots) {  // 20261031 ZJH 逐个在用的接线
        if (p->strStation == strStation) return p.get();  // 20261031 ZJH 名字对上就交回
    }
    return nullptr;                     // 20261031 ZJH 没有
}

// 20261031 ZJH 在用的装配工位名
QStringList AssemblyAssembler::stations() const {
    QStringList lst;  // 20261031 ZJH 工位名表
    for (const auto& p : m_vecSlots) lst << p->strStation;  // 20261031 ZJH 按装配顺序收
    return lst;       // 20261031 ZJH 交回
}

// 20261031 ZJH 全部装配工位用到的位置工位名
QStringList AssemblyAssembler::positionStations() const {
    QStringList lst;  // 20261031 ZJH 位置工位名表
    for (const auto& p : m_vecSlots) {  // 20261031 ZJH 逐个装配工位
        for (const assembly::AsmPosition& pos : p->def.vecPositions) lst << pos.strStation;  // 20261031 ZJH 收它的每个位置工位
    }
    return lst;  // 20261031 ZJH 交回
}

// 20261031 ZJH 动作进行中的第一个装配工位，都闲着为空
QString AssemblyAssembler::busyStation() const {
    // 20261011 ZJH 按装配顺序找第一个动作进行中的装配工位
    for (const auto& p : m_vecSlots) {
        if (p->pHub && p->pHub->busy()) return p->strStation;   // 20261011 ZJH 在忙：点名它
    }
    return QString();   // 20261011 ZJH 都闲着
}

// 20261031 ZJH 某个装配工位的触发中枢，没有为空
assembly::AsmTriggerHub* AssemblyAssembler::hub(const QString& strStation) const {
    Slot* p = slotOf(strStation);  // 20261031 ZJH 找接线
    return p ? p->pHub.get() : nullptr;  // 20261031 ZJH 有接线交回中枢
}

// 20261031 ZJH 某个装配工位的运行时，没有为空
std::shared_ptr<assembly::AsmRuntime> AssemblyAssembler::runtime(const QString& strStation) const {
    Slot* p = slotOf(strStation);  // 20261031 ZJH 找接线
    return p ? p->pRt : nullptr;   // 20261031 ZJH 有接线交回运行时
}

// 20261031 ZJH 某个装配工位的仿真平台，不是仿真为空
std::shared_ptr<assembly::AsmSimStage> AssemblyAssembler::simStage(const QString& strStation) const {
    Slot* p = slotOf(strStation);  // 20261031 ZJH 找接线
    return p ? p->pSim : nullptr;  // 20261031 ZJH 有接线交回仿真平台
}

// 20261031 ZJH 某个装配工位的虚拟场景，没有为空
std::shared_ptr<assembly::AsmSceneRenderer> AssemblyAssembler::scene(const QString& strStation) const {
    Slot* p = slotOf(strStation);  // 20261031 ZJH 找接线
    return p ? p->pScene : nullptr;  // 20261031 ZJH 有接线交回虚拟场景
}

// 20261102 ZJH 第 2 刀 P3：只读读一份引擎变量文件（不存在 / 读坏 / 字段不对都返回假、什么都不动——不像 AsmVarsStore::load 会另存 .bad）
static bool readVarsQuiet(const QString& strFile, assembly::AsmVarsData* pOut) {
    QJsonObject o;            // 20261102 ZJH 文件内容
    bool bMissing = false;    // 20261102 ZJH 文件不在
    QString strErr;           // 20261102 ZJH 读 / 解析的原因（这里不用）
    if (!assembly::asmReadJsonObject(strFile, &o, &bMissing, &strErr)) return false;   // 20261102 ZJH 不在或不是 JSON 对象
    assembly::AsmVarsData d;  // 20261102 ZJH 解析结果
    if (!assembly::AsmVarsData::fromJson(o, &d, &strErr, nullptr)) return false;     // 20261102 ZJH 字段不对
    *pOut = d;                // 20261102 ZJH 交出去
    return true;              // 20261102 ZJH 读到了
}

// 20261102 ZJH 第 2 刀 P3：另存为新配方时各装配工位的引擎变量（见头文件）
void forkAssemblyRecipeVars(const vision::Solution& sol, const QString& strRecipesRoot, const QString& strFromPrefix, const QString& strToPrefix,
                            bool bCopy, const AssemblyAssembler* pAsm, QStringList* pWarn) {
    for (const vision::StationDef& st : sol.stations) {           // 20261102 ZJH 逐个工位
        if (!vision::isAssemblyStation(st)) continue;             // 20261102 ZJH 只管装配工位
        assembly::AsmVarsData src;                                 // 20261102 ZJH 源配方那一份（全部缺省时保持空）
        if (bCopy) {                                               // 20261102 ZJH 照抄当前：找源
            const std::shared_ptr<assembly::AsmRuntime> pRt = pAsm ? pAsm->runtime(st.strName) : nullptr;   // 20261102 ZJH 现取运行时
            const QString strFromFile = assembly::asmRecipeVarsFile(strRecipesRoot, strFromPrefix, st.strName);   // 20261102 ZJH 源配方的文件
            if (pRt && pRt->vars().owner() == strFromPrefix) {     // 20261102 ZJH 装配上了、就是这份配方
                src = pRt->vars().snapshot();                      // 20261102 ZJH 取内存里的（可能还没落盘）
            } else if (QFileInfo::exists(strFromFile)) {           // 20261102 ZJH 没装配上、源配方有文件
                readVarsQuiet(strFromFile, &src);                  // 20261102 ZJH 只读读它（坏了按空）
            } else {                                               // 20261102 ZJH 源配方还没有文件：老数据还没迁过
                assembly::AssemblyDef def;                         // 20261102 ZJH 这个工位的定义（认当前品种）
                if (assembly::assemblyDefOf(st, &def, nullptr)) {  // 20261102 ZJH 读得出才找旧文件
                    const QString strDataDir = strRecipesRoot + QStringLiteral("/assembly/") + assembly::asmSafeDirName(st.strName);   // 20261102 ZJH 工位数据目录（同 dataDirOf）
                    readVarsQuiet(assembly::asmLegacyProductVarsFile(strDataDir, def.productName()), &src);   // 20261102 ZJH 旧的当前品种那份（没有 = 空）
                }
            }
        }
        assembly::AsmVarsStore dst(assembly::asmRecipeVarsFile(strRecipesRoot, strToPrefix, st.strName), strToPrefix);   // 20261102 ZJH 新配方那一份
        const assembly::AsmVarsData forked = assembly::asmForkedVars(src);   // 20261102 ZJH 照抄设定（全部缺省时 src 是空的 → 全空；变异 M21：取舍只在上面 bCopy 一处）
        dst.update([&forked](assembly::AsmVarsData& d) { d = forked; });   // 20261102 ZJH 换上
        QString strErr;                                            // 20261102 ZJH 写不进去的原因
        if (!dst.save(&strErr) && pWarn) {                         // 20261102 ZJH 写不进去：点名工位
            // 20261102 ZJH 说清后果：这份没写成，新配方第一次打开时还会从旧的品种文件迁（有的话），要在检查器里核一遍
            *pWarn << QCoreApplication::translate("AssemblyAssembler", "装配工位「%1」的基准、补偿没带过去（%2）：新配方里要在检查器核一遍、重新设").arg(st.strName, strErr);
        }
    }
}

}   // namespace quartz::app
