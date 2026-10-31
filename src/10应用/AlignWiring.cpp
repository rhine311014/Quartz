// 20261006 ZJH BetterVision 对位复刻 P1-6b：对位界面钩子的组合根实现（说明见 AlignWiring.h 文件头）。
#include "AlignWiring.h"
#include "AlignAssembler.h"     // 对位接线：引擎、运行数据、起停、拆工位收尾
#include "AlignBridge.h"        // ui::AlignBridge：引擎状态的主线程缓存
#include "AlignDataStore.h"     // align::AlignDataStore：品种数补齐
#include "CommPool.h"           // comm::CommPool：按名找通道
#include "ICommChannel.h"       // comm::ICommChannel::state：通道状态（原子量）
#include "Logger.h"             // QZ_LOG*
#include "Solution.h"           // vision::Solution：方案
#include "SolutionAssembler.h"  // 装配器：产线在不在跑、通道池
#include <QCoreApplication>     // QCoreApplication::translate：报错在产生处翻译

namespace quartz::app {

namespace {

constexpr const char* kLogTag = "AlignWiring";   // 20261006 ZJH 日志模块名

// 20261006 ZJH 写错误并返回假
bool fail(QString* pErr, const QString& strMsg) {
    // 20261006 ZJH 调用方要原因才写
    if (pErr != nullptr) {
        *pErr = strMsg;  // 20261031 ZJH 交出原因
    }
    return false;   // 20261006 ZJH 恒假
}

// 20261006 ZJH 位姿（P / C / O：X、Y、角度）→ 界面的三元组
ui::AlignAxisTriple tripleOf(const align::Pose& pose) {
    return ui::AlignAxisTriple{pose.dX, pose.dY, pose.dDeg};   // 20261006 ZJH D 取角度（度）
}

// 20261006 ZJH 轴位（A、当前平台位：X、Y、D）→ 界面的三元组
ui::AlignAxisTriple tripleOf(const align::Axis3& axis) {
    return ui::AlignAxisTriple{axis.dX, axis.dY, axis.dD};   // 20261006 ZJH D 是角度或直线行程（直线驱动），原样
}

}  // namespace

// 20261031 ZJH 构造：只记下方案、注册表、装配器、对位接线与状态桥的引用
AlignWiring::AlignWiring(vision::Solution& solution, const vision::ToolRegistry& registry, SolutionAssembler& assembler,
                         AlignAssembler& alignAsm, ui::AlignBridge& bridge)
    : m_solution(solution), m_registry(registry), m_assembler(assembler), m_alignAsm(alignAsm), m_bridge(bridge) {}   // 20261006 ZJH 只记引用

// 20261031 ZJH 把引擎状态监听挂到对位接线上，状态经桥投回主线程
void AlignWiring::attachStatusListener() {
    ui::AlignBridge* pBridge = &m_bridge;   // 20261006 ZJH 按指针捕获：监听在引擎线程上调，只碰桥的线程安全入口
    // 20261006 ZJH 挂到对位接线上：它给现有引擎挂上，之后每次 build 新建的引擎也挂（AlignAssembler::setStatusListener）
    m_alignAsm.setStatusListener([pBridge](const align::AlignEngineStatus& status) { pBridge->postStatus(status); });
}

// 20261031 ZJH 组装对位窗口要的整套界面钩子
ui::AlignHooks AlignWiring::makeHooks() {
    ui::AlignHooks hooks;   // 20261006 ZJH 一整套钩子（全部捕获 this，只在界面线程上调）
    hooks.fnSolution = [this] { return solution(); };                                            // 20261006 ZJH 方案
    hooks.fnStore = [this](const QString& strWs) { return store(strWs); };                       // 20261006 ZJH 运行数据
    hooks.fnRebuild = [this](bool bRunAfter, QString* pErr) { return rebuild(bRunAfter, pErr); };  // 20261006 ZJH 只重装对位
    hooks.fnImport = [this](const QString& strDir, const ui::AlignImportChoice& choice, ui::AlignImportOutcome* pOut) {   // 20261006 ZJH BV 导入
        return importDir(strDir, choice, pOut);   // 20261006 ZJH 转给本体
    };
    hooks.fnStatus = [this] { return status(); };                                                // 20261006 ZJH 状态表
    hooks.fnStartStop = [this](bool bStart, QString* pErr) { return startStop(bStart, pErr); };  // 20261006 ZJH 起停
    hooks.fnRunning = [this] { return running(); };                                              // 20261006 ZJH 在不在跑
    hooks.fnReloadToolParams = [this](const QString& strWs) { reloadToolParams(strWs); };        // 20261007 ZJH P2-3 评审 M1 对位工具重载
    hooks.fnVirtualTeach = [this](const QString& strWs, const ui::AlignTeachRequest& req, quint64* pnId, QString* pErr) { return virtualTeach(strWs, req, pnId, pErr); };   // 20261007 ZJH P2-5b 示教一步（评审 m3 带回请求号）
    hooks.fnVirtualTeachState = [this](const QString& strWs, ui::AlignTeachState* pOut) { return virtualTeachState(strWs, pOut); };                   // 20261007 ZJH P2-5b 示教状态
    return hooks;   // 20261006 ZJH 交给窗口
}

// 20261031 ZJH 对位工具参数改了：让这个工位的引擎下一条指令前重新锁存
void AlignWiring::reloadToolParams(const QString& strWorkstation) {
    align::AlignEngine* pEngine = m_alignAsm.engine(strWorkstation);   // 20261007 ZJH 这个工位装配好的引擎（没有为空）
    // 20261007 ZJH 没装配好：什么都不做（下次装配启动时引擎按品种装）
    if (pEngine == nullptr) {
        return;                    // 20261031 ZJH 没有引擎，无事可做
    }
    pEngine->reloadToolParams();   // 20261007 ZJH 只置旗：引擎下一条指令前按当前品种重新锁存（没在跑时等下次启动）
}

// 20261031 ZJH 这个工位的引擎是不是正在处理一条指令
bool AlignWiring::engineBusy(const QString& strWorkstation) const {
    const align::AlignEngine* pEngine = m_alignAsm.engine(strWorkstation);       // 20261007 ZJH 这个工位装配好的引擎（没有为空）
    return pEngine != nullptr && pEngine->isRunning() && pEngine->inCommand();   // 20261007 ZJH 在跑且手上有一条指令
}

// 20261031 ZJH 界面的示教请求转成引擎的示教请求
align::AlignVirtualTeachRequest AlignWiring::toEngineTeach(const ui::AlignTeachRequest& req) {
    align::AlignVirtualTeachRequest r;   // 20261007 ZJH 引擎那一份
    switch (req.eStep) {                 // 20261007 ZJH 五步逐个对应（枚举全覆盖、不写 default）
        case ui::AlignTeachStep::SnapObject: r.eOp = align::AlignVirtualTeachOp::SnapObject; break;         // 20261007 ZJH 搜对象
        case ui::AlignTeachStep::SnapVirtual: r.eOp = align::AlignVirtualTeachOp::SnapVirtual; break;       // 20261007 ZJH 搜虚拟对象
        case ui::AlignTeachStep::Compute: r.eOp = align::AlignVirtualTeachOp::Compute; break;               // 20261007 ZJH 计算
        case ui::AlignTeachStep::ComputeManual: r.eOp = align::AlignVirtualTeachOp::ComputeManual; break;   // 20261007 ZJH 手输计算
        case ui::AlignTeachStep::Save: r.eOp = align::AlignVirtualTeachOp::Save; break;                     // 20261007 ZJH 保存
    }
    r.nPos = req.nPos;                                                     // 20261007 ZJH 位置
    r.nEx = req.nEx;                                                       // 20261007 ZJH 扩展号
    for (const QPointF& pt : req.vecManual) r.vecManual.push_back(align::Vec2{pt.x(), pt.y()});    // 20261007 ZJH 手输偏移
    for (const QPointF& pt : req.vecOffsets) r.vecOffsets.push_back(align::Vec2{pt.x(), pt.y()});  // 20261007 ZJH 要存的偏移
    return r;   // 20261007 ZJH 交回
}

// 20261031 ZJH 引擎的示教状态转成界面的示教状态
ui::AlignTeachState AlignWiring::fromEngineTeach(const align::AlignVirtualTeachState& st) {
    ui::AlignTeachState s;               // 20261007 ZJH 界面那一份
    s.nSeq = st.nSeq;                    // 20261007 ZJH 步数
    s.bLastOk = st.bLastOk;              // 20261007 ZJH 最近一步成没成
    s.strLastError = st.strLastError;    // 20261007 ZJH 失败原因
    s.vecObjectOk = st.vecObjectOk;      // 20261007 ZJH 对象结果
    s.vecVirtualOk = st.vecVirtualOk;    // 20261007 ZJH 虚拟对象结果
    for (const align::Vec2& v : st.vecOffsets) s.vecOffsets.push_back(QPointF(v.dX, v.dY));   // 20261007 ZJH 偏移
    s.nLastRequestId = st.nLastRequestId;   // 20261007 ZJH P2-5b 评审 m3：最近处理完的请求号
    return s;   // 20261007 ZJH 交回
}

// 20261031 ZJH 投一步虚拟对象示教给这个工位的引擎，请求号经 pnRequestId 交回
bool AlignWiring::virtualTeach(const QString& strWorkstation, const ui::AlignTeachRequest& req, quint64* pnRequestId, QString* pErr) {
    align::AlignEngine* pEngine = m_alignAsm.engine(strWorkstation);   // 20261007 ZJH 这个工位装配好的引擎
    // 20261007 ZJH 没装配好：说原因
    if (pEngine == nullptr) {
        // 20261031 ZJH 交出没装配好的原因
        if (pErr != nullptr) *pErr = QCoreApplication::translate("quartz::app::AlignWiring", "对位工位 %1 没有装配好（方案里没有它，或装配失败）").arg(strWorkstation);
        return false;  // 20261031 ZJH 没有引擎，投不了
    }
    return pEngine->postVirtualTeach(toEngineTeach(req), pErr, pnRequestId);   // 20261007 ZJH 投（没在跑 / 排队满引擎自己说原因；评审 m3 交回请求号）
}

// 20261031 ZJH 取这个工位引擎快照里的示教状态，没有引擎时返回假
bool AlignWiring::virtualTeachState(const QString& strWorkstation, ui::AlignTeachState* pOut) const {
    const align::AlignEngine* pEngine = m_alignAsm.engine(strWorkstation);   // 20261007 ZJH 这个工位装配好的引擎
    if (pEngine == nullptr || pOut == nullptr) return false;                 // 20261007 ZJH 没有
    *pOut = fromEngineTeach(pEngine->status().virtualTeach);                 // 20261007 ZJH 快照里的那一份
    return true;                                                             // 20261007 ZJH 取到了
}

// 20261031 ZJH 取这个工位的运行数据，没装配好的为空
align::AlignDataStore* AlignWiring::store(const QString& strWorkstation) {
    return m_alignAsm.store(strWorkstation);   // 20261006 ZJH 对位接线持有、已 load 的那份（没装配好的工位为空）
}

// 20261031 ZJH 对位有没有在跑
bool AlignWiring::running() const {
    return m_alignAsm.isRunning();   // 20261006 ZJH 任一引擎在跑即真
}

// 20261031 ZJH 逐个工位把运行数据的品种数补到结构配置要求的个数，只补不删
bool AlignWiring::ensureProductCounts(QString* pErr) {
    const align::AlignConfig& cfg = m_alignAsm.config();   // 20261006 ZJH 刚装配好的结构配置
    // 20261006 ZJH 逐个工位
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {
        align::AlignDataStore* pStore = m_alignAsm.store(ws.strName);   // 20261006 ZJH 这个工位的运行数据
        // 20261006 ZJH 没有或没加载成功（build 成功时不会发生）：跳过，引擎启动时会自己拒绝并点名
        if (pStore == nullptr || !pStore->isLoaded()) {
            continue;
        }
        const int nNeed = ws.productCount(cfg.system);   // 20261006 ZJH 结构配置要求的品种数
        // 20261006 ZJH 已经够了：不写盘（只补不删）
        if (pStore->productCount() >= nNeed) {
            continue;
        }
        QString strErr;   // 20261006 ZJH 补齐失败原因
        // 20261006 ZJH 补齐（写时复制 + 原子落盘；引擎此刻停着，唯一写方就是这里）
        if (!pStore->ensureProductCount(nNeed, &strErr)) {
            // 20261031 ZJH 点名工位与目标品种数，交出补齐失败的原因
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignWiring", "对位工位 %1 补齐品种到 %2 个失败：%3")
                                  .arg(ws.strName).arg(nNeed).arg(strErr));
        }
        QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1 品种补齐到 %2 个").arg(ws.strName).arg(nNeed));   // 20261006 ZJH 留痕
    }
    return true;   // 20261006 ZJH 都够了
}

// 20261031 ZJH 只重装对位：收尾、按方案重装、补品种数，原来在跑且产线在跑才起
bool AlignWiring::rebuild(bool bRunAfter, QString* pErr) {
    // 20261006 ZJH ① 停：与拆工位钩子同一套收尾——暂停接收新指令 → 关位置端口（在途拍照立刻回失败）→ 共同截止内等在途指令把失败
    // 回给 PLC → 停引擎（写一次挂起）→ PLC 适配器解绑。不用 stop()：那条是急停语义（停机中不回复），结构改动不该让 PLC 干等自己的超时
    m_alignAsm.beforeTeardown();
    // 20261006 ZJH ② 按方案 align 段重装（结构没变的工位沿用原引擎，只把适配器重新绑到通道上；装配器不动，产线不停）
    QString strErr;   // 20261006 ZJH 失败原因
    if (!m_alignAsm.build(m_solution, m_assembler, &strErr)) {       // 20261031 ZJH 按方案的 align 段重装，失败原因写进 strErr
        QZ_LOGW(kLogTag, QStringLiteral("对位重装失败：%1").arg(strErr));   // 20261006 ZJH 留痕（界面标红显示同一句）
        return fail(pErr, strErr);   // 20261006 ZJH 对位此刻什么都没装（build 失败内部回到「什么都没建」）
    }
    m_bridge.retain(m_alignAsm.workstationNames());   // 20261006 ZJH 删掉的工位不再显示旧状态
    // 20261007 ZJH P2 收口 M3：只拒了某几个 BV 工位（别的照常装好）——照常往下走（起别的），最后如实回失败并点名，界面标红
    QStringList lstRejected;   // 20261007 ZJH 被拒的工位与原因
    // 20261031 ZJH 逐个结构配置里的工位，收集被拒的原因
    for (const align::AlignWorkstationConfig& ws : m_alignAsm.config().vecWorkstations) {
        const QString strReject = m_alignAsm.rejectionOf(ws.strName);   // 20261007 ZJH 原因
        if (!strReject.isEmpty()) lstRejected << QCoreApplication::translate("quartz::app::AlignWiring", "对位工位 %1 没有装配：%2").arg(ws.strName, strReject);   // 20261007 ZJH 被拒才收
    }
    const auto fnDone = [&](QString* pE) {   // 20261007 ZJH 收尾：有被拒的就回失败（原因点名），否则成功
        if (lstRejected.isEmpty()) return true;   // 20261007 ZJH 没有被拒的：成功
        QZ_LOGW(kLogTag, lstRejected.join(QStringLiteral("；")));   // 20261007 ZJH 留痕
        return fail(pE, lstRejected.join(QStringLiteral("；")));   // 20261007 ZJH 全角分号是分隔符（i18n: skip）
    };
    // 20261006 ZJH ③ 品种数补齐：结构配置改了品种数时，引擎停着界面也立刻看到新品种（引擎 start 时同样会补，这里不必等它）
    if (!ensureProductCounts(&strErr)) {
        QZ_LOGW(kLogTag, strErr);    // 20261006 ZJH 留痕
        return fail(pErr, strErr);   // 20261006 ZJH 引擎没起
    }
    // 20261006 ZJH ④ 原来在跑才起（界面传的是重装前的运行态）
    if (!bRunAfter) {
        return fnDone(pErr);   // 20261006 ZJH 停着的只装配，不替人把对位拉起来（20261007 ZJH 有被拒的工位如实说）
    }
    // 20261006 ZJH 产线停着：对位引擎随产线起停，这里不起（位置工位与 PLC 通道都没在跑，起了也拍不了照、收不到指令）
    if (!m_assembler.started()) {
        QZ_LOGI(kLogTag, QStringLiteral("对位重装完成；产线没在运行，对位引擎随产线启动时一起起"));   // 20261006 ZJH 留痕
        return fnDone(pErr);  // 20261031 ZJH 产线不在跑，按被拒情况回结果
    }
    // 20261006 ZJH 起（start 会把 PLC 适配器按当前一代通道池重新绑上、开位置端口）
    if (!m_alignAsm.start(&strErr)) {
        QZ_LOGW(kLogTag, QStringLiteral("对位重装后启动失败：%1").arg(strErr));   // 20261006 ZJH 留痕
        return fail(pErr, strErr);   // 20261006 ZJH 已起的在 start 内部停掉了
    }
    return fnDone(pErr);   // 20261006 ZJH 重装并起好（20261007 ZJH 有被拒的工位如实回失败）
}

// 20261031 ZJH BV 导入：先了断草稿，导入、存盘、全量重装，原来对位在跑再单独起
bool AlignWiring::importDir(const QString& strDir, const ui::AlignImportChoice& choice, ui::AlignImportOutcome* pOut) {
    ui::AlignImportOutcome out;                                // 20261006 ZJH 结果（失败也带报告）
    const bool bLineWasRunning = m_assembler.started();        // 20261006 ZJH 导入前产线在不在跑（导入完按它决定起不起产线）
    const bool bAlignWasRunning = m_alignAsm.isRunning();      // 20261006 ZJH 导入前对位在不在跑（importBvAlign 会把它停掉）
    AlignImportOptions opt = m_importBase;                     // 20261006 ZJH 基础选项（数据根、相机映射）
    opt.bAllowUnsupported = choice.bAllowUnsupported;          // 20261006 ZJH 界面勾的「不支持的项只标记」
    opt.bOwnPosTransfer = choice.bOwnPosTransfer;              // 20261007 ZJH P2-5b 界面勾的「共用相机各位置用自己的取图变换」（R-127，缺省关 = 照 BV）
    // 20261006 ZJH ⓪ 评审 m9：导入会整批换工位、强制重读编辑区——别处没了断的草稿先问一声（应用 / 丢弃 / 取消），取消就不导入、什么都不动
    if (m_fnBeforeImport) {
        QString strWhy;   // 20261006 ZJH 不导入的原因
        if (!m_fnBeforeImport(&strWhy)) {  // 20261031 ZJH 草稿那边说不导入（取消或别的原因）
            out.bOk = false;   // 20261006 ZJH 没导入
            out.strError = strWhy.isEmpty() ? QCoreApplication::translate("quartz::app::AlignWiring", "取消了导入") : strWhy;   // 20261006 ZJH 原因
            QZ_LOGI(kLogTag, QStringLiteral("BV 导入没做（方案与运行数据都没动）：%1").arg(out.strError));   // 20261006 ZJH 留痕
            // 20261006 ZJH 调用方要结果才交回
            if (pOut != nullptr) {
                *pOut = out;   // 20261031 ZJH 交回没导入的结果
            }
            return false;      // 20261006 ZJH 失败（没动）
        }
    }
    // 20261006 ZJH ① 导入：读 → 生成位置工位与节点参数 → 重训校验 → 落盘 → 换方案段 → 重新 load。失败什么都不动（停过的引擎按原样起回来）
    if (!importBvAlign(strDir, opt, m_registry, &m_solution, &m_alignAsm, &out)) {
        QZ_LOGW(kLogTag, QStringLiteral("BV 导入失败（方案与运行数据都没动）：%1").arg(out.strError));   // 20261006 ZJH 留痕
        out.bOk = false;          // 20261006 ZJH 以返回值为准
        // 20261006 ZJH 调用方要结果才交回
        if (pOut != nullptr) {
            *pOut = out;          // 20261031 ZJH 交回导入失败的报告
        }
        return false;             // 20261006 ZJH 失败
    }
    out.bOk = true;               // 20261006 ZJH 导入本体成功
    QString strErr;               // 20261006 ZJH 存盘 / 重装 / 起对位的失败原因
    // 20261006 ZJH ①' 评审 m8：立即存方案（运行数据与资产已经在盘上，方案文件跟上；装配崩了重启读到的也是一致的一份）。
    // 失败只告警：方案已置脏，关窗时脏则存兜底
    if (m_fnSave && !m_fnSave(&strErr)) {
        // 20261031 ZJH 存盘失败只进告警，导入照样算生效
        out.lstWarnings << QCoreApplication::translate("quartz::app::AlignWiring", "导入已生效，但方案没能立即存进文件：%1（关窗时会再存一次）").arg(strErr);
        QZ_LOGW(kLogTag, QStringLiteral("BV 导入后立即存盘失败：%1").arg(strErr));   // 20261006 ZJH 留痕
    }
    // 20261006 ZJH ② 方案的工位 / 相机 / 通道 / align 段都换了：按全量重装路径装配一次（与设备窗口重建、编辑器应用同一套）。
    // 评审 m2：对位不在这里起（bRunAlign 恒假）——全量重装里对位起不来会把整条产线回滚停掉，而「不支持的项只标记」导入时对位必然起不来
    bool bRebuilt = false;        // 20261006 ZJH 按新方案全量重装成功没有
    if (!m_fnReassemble) {        // 20261031 ZJH 没接全量重装
        // 20261006 ZJH 没接全量重装（不该发生：组合根总会给）：方案已换，只能等重启
        out.lstWarnings << QCoreApplication::translate("quartz::app::AlignWiring", "导入已写进方案，但没接重装：重启程序后生效");
    } else if (!m_fnReassemble(bLineWasRunning, false, &strErr)) {  // 20261031 ZJH 全量重装失败
        // 20261006 ZJH 重装失败不算导入失败（方案与运行数据已经换了、不能装作什么都没动），原因摆进告警
        out.lstWarnings << QCoreApplication::translate("quartz::app::AlignWiring", "导入已写进方案，但按新方案重装失败：%1（改正后在编辑器里应用一次或重启程序）")
                               .arg(strErr);
        QZ_LOGE(kLogTag, QStringLiteral("BV 导入后重装失败：%1").arg(strErr));   // 20261006 ZJH ERROR：产线可能因此停了
    } else {                      // 20261031 ZJH 全量重装成功
        bRebuilt = true;          // 20261006 ZJH 运行已按新方案装好（产线原来在跑的已经起来了）
        // 20261006 ZJH ③ 原来对位在跑、产线也起来了：单独起对位。起不来只告警（点名原因），产线照跑——对位引擎随后可在对位窗口运行页再起
        if (bAlignWasRunning && m_assembler.started() && !m_alignAsm.start(&strErr)) {
            // 20261031 ZJH 起不来只告警，产线照跑
            out.lstWarnings << QCoreApplication::translate("quartz::app::AlignWiring", "导入后对位引擎没能起来（产线照常运行）：%1").arg(strErr);
            QZ_LOGW(kLogTag, QStringLiteral("BV 导入后对位引擎没能起来（产线照常运行）：%1").arg(strErr));   // 20261006 ZJH 留痕
        }
    }
    m_bridge.retain(m_alignAsm.workstationNames());   // 20261006 ZJH 被导入替换掉的工位不再显示旧状态
    // 20261007 ZJH P2 收口 M3：按新方案装配时的告警（辅助点不足：该位置拍照会回失败 3003；被拒的工位与原因）进导入报告
    if (bRebuilt) {
        for (const QString& strWarn : m_alignAsm.warnings()) out.lstWarnings << strWarn;   // 20261007 ZJH 逐条进报告
    }
    // 20261006 ZJH 方案的工位整批换过：通知组合根（运行画面重铺工位网格与左栏、作废别处的旧快照；重装成功了编辑器欠的那次重装也作废）
    if (m_fnAfterImport) {
        m_fnAfterImport(bRebuilt);  // 20261031 ZJH 告诉组合根重装成功没有
    }
    // 20261006 ZJH 调用方要结果才交回
    if (pOut != nullptr) {
        *pOut = out;  // 20261031 ZJH 交回导入报告
    }
    return true;   // 20261006 ZJH 导入成功（重装失败已进告警）
}

// 20261031 ZJH 对位起停：停总能停，起要求有装配好的工位且产线在跑
bool AlignWiring::startStop(bool bStart, QString* pErr) {
    // 20261006 ZJH 停：写一次挂起 2（S-HSK-08，选项开时），产线照常跑（位置工位没人软触发，自然不出图）
    if (!bStart) {
        m_alignAsm.stop(false);  // 20261031 ZJH 按普通停止停，不按软件退出
        return true;   // 20261006 ZJH 停没有失败这一说
    }
    // 20261006 ZJH 起：方案里没有装配好的对位工位
    if (!m_alignAsm.isActive()) {
        // 20261031 ZJH 交出原因：没有装配好的对位工位
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignWiring", "没有装配好的对位工位：先在「工位」页配好（或导入 BV 配置），看结构页与日志里的装配原因"));
    }
    // 20261006 ZJH 起：产线没在跑（位置工位与 PLC 通道是产线的一部分）
    if (!m_assembler.started()) {
        // 20261031 ZJH 交出原因：产线没在运行
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignWiring", "产线没有在运行：对位引擎随产线起停，先在顶栏启动产线"));
    }
    return m_alignAsm.start(pErr);   // 20261006 ZJH 起（失败原因点名工位）
}

// 20261031 ZJH 状态表按哪份结构配置列工位，没有可列的返回空
const align::AlignConfig* AlignWiring::statusConfig() const {
    // 20261006 ZJH 装配好了：用装配时那份（与在跑的引擎一致）
    if (m_alignAsm.isActive()) {
        return &m_alignAsm.config();  // 20261031 ZJH 装配时那份结构配置
    }
    // 20261006 ZJH 方案没有对位段：没有工位可列
    if (m_solution.align.isEmpty()) {
        return nullptr;  // 20261031 ZJH 不列任何工位
    }
    // 20261006 ZJH 方案有对位段但没装配好（装配失败、或还没装配）：解析方案里的段，原文没变就用上次的结果（界面每 500 ms 取一次）
    if (!m_bCfgCacheValid || m_solution.align != m_joCfgCache) {
        m_joCfgCache = m_solution.align;   // 20261006 ZJH 记下原文（隐式共享，不深拷）
        QString strErr;                    // 20261006 ZJH 解析失败原因（结构页已经标红说过，这里不重复）
        m_bCfgCacheOk = align::AlignConfig::fromJson(m_joCfgCache, &m_cfgCache, &strErr);   // 20261006 ZJH 解析
        m_bCfgCacheValid = true;           // 20261006 ZJH 缓存有效
    }
    return m_bCfgCacheOk ? &m_cfgCache : nullptr;   // 20261006 ZJH 解析失败：没有工位可列
}

// 20261031 ZJH 把一个工位的配置、桥里的引擎快照、通道状态映射成状态表的一行
ui::AlignStationStatus AlignWiring::stationStatusOf(const align::AlignWorkstationConfig& ws, const ui::AlignBridgeEntry* pEntry,
                                                    bool bAssembled, bool bRunning, const comm::ICommChannel* pChannel) {
    ui::AlignStationStatus s;                       // 20261006 ZJH 这一行
    s.strWorkstation = ws.strName;                  // 20261006 ZJH 工位名
    s.strDisplayName = ws.strDisplayName;           // 20261006 ZJH 显示名
    s.bEngineRunning = bAssembled && bRunning;      // 20261006 ZJH 在不在跑（调用方读的是原子量）
    // ---- 20261006 ZJH 通信：通道状态是原子量；最近一次读写失败的原文取自状态桥缓存 ----
    if (pChannel == nullptr) {
        // 20261006 ZJH 通道不在当前装配里（方案 comm 段没有它、或装配失败）
        s.eLink = ui::AlignLinkState::Unknown;
        // 20261031 ZJH 点名不在装配里的通道
        s.strLinkText = QCoreApplication::translate("quartz::app::AlignWiring", "通道「%1」不在当前装配里").arg(ws.comm.strChannel);
    } else {  // 20261031 ZJH 通道在：映射链路状态
        // 20261006 ZJH 三档逐值映射（switch 不写 default，漏值由 /w44062 报）
        switch (pChannel->state()) {
            case comm::LinkState::Connected:  s.eLink = ui::AlignLinkState::Online; break;       // 20261006 ZJH 连着
            case comm::LinkState::Connecting: s.eLink = ui::AlignLinkState::Connecting; break;   // 20261006 ZJH 退避重连中
            case comm::LinkState::Offline:    s.eLink = ui::AlignLinkState::Offline; break;      // 20261006 ZJH 断开（含产线停着）
        }
        s.strLinkText = ws.comm.strChannel;   // 20261006 ZJH 通道名
        // 20261006 ZJH 引擎最近一次读写失败了（链路连着也可能 PLC 拒绝 / 超时）：附上原文
        if (pEntry != nullptr && pEntry->status.eLastIoError != align::BvIoError::None) {
            s.strLinkText += QStringLiteral("：") + pEntry->status.strLastIoError;   // i18n: skip（全角冒号是分隔符）
        }
    }
    // 20261006 ZJH 没装配好：说清楚，免得看起来像「装好了只是没起」（桥里可能还留着上一代引擎的最后一份，下面照样列出来当历史，但这句压过旧错误）
    const QString strNotAssembled = bAssembled
        ? QString()
        : QCoreApplication::translate("quartz::app::AlignWiring", "没有装配：方案里有这个工位，但对位装配没有成功（原因见结构页与日志）");
    // 20261006 ZJH 引擎从没报过状态（还没起过）：其余格子保持「没有数据」
    if (pEntry == nullptr) {
        s.strError = strNotAssembled;   // 20261006 ZJH 没装配好才有这句
        return s;                       // 20261006 ZJH 返回这一行
    }
    const align::AlignEngineStatus& es = pEntry->status;   // 20261006 ZJH 最近一份引擎快照（桥缓存，不是现取）
    s.nProduct = es.nCurrentProduct;                       // 20261006 ZJH 当前品种
    const bool bHasCmd = (es.nCommandCount > 0);           // 20261006 ZJH 开机后处理过指令没有
    s.strLastCommand = bHasCmd ? es.strLastCmd : QString();   // 20261006 ZJH 最近指令名（没有为空）
    s.dtLastCommand = pEntry->dtLastCommand;               // 20261006 ZJH 完成时刻（桥看到计数变化那一刻）
    s.dElapsedMs = bHasCmd ? es.dLastCmdMs : -1.0;         // 20261006 ZJH 耗时（没有为负）
    s.bHasResult = bHasCmd && es.bLastReplied;             // 20261006 ZJH 回复过结果码
    s.nResultCode = es.nLastResultCode;                    // 20261006 ZJH 结果码 R
    // 20261006 ZJH 成功码：双字 0 / 单字 1（05 §7.3；FACO 精度未达、失败都不算成功）；帧都写出去了才算
    const int nOkCode = (ws.comm.eRegMode == align::BvRegMode::DoubleWord) ? 0 : 1;
    s.bResultOk = s.bHasResult && es.bLastReplyOk && es.nLastResultCode == nOkCode;  // 20261031 ZJH 有结果码、帧都写出去了、码等于成功码才算成功
    // 20261006 ZJH 内部错误（S-HSK-11：只进状态与日志）：「[码] 说明」，与引擎日志同一格式
    if (es.eLastError != align::AlignErrCode::Ok) {
        const QString strText = es.strLastError.isEmpty() ? align::alignErrCodeText(es.eLastError) : es.strLastError;   // 20261006 ZJH 说明
        s.strError = QStringLiteral("[%1] %2").arg(static_cast<int>(es.eLastError)).arg(strText);                    // 20261006 ZJH 带码
    }
    s.bHasOutputs = es.bHasOutputs;                                  // 20261006 ZJH 算过对位没有
    s.product = tripleOf(es.lastOutputs.poseProduct);                // 20261006 ZJH P
    s.platformDisplay = tripleOf(es.lastOutputs.posePlatformDisplay);   // 20261006 ZJH C
    s.platformMotion = tripleOf(es.lastOutputs.posePlatformMotion);  // 20261006 ZJH O
    s.axisAbsolute = tripleOf(es.lastOutputs.axisAbsolute);          // 20261006 ZJH A
    s.nRound = es.bHasOutputs ? es.nLastReportTimes : 0;             // 20261006 ZJH 轮次（还没对位为 0）
    s.bHasPlatformPos = es.bHasCurrentPlatform;                      // 20261006 ZJH 有没有视觉当前平台位
    s.platformPos = tripleOf(es.axisCurrentPlatform);                // 20261006 ZJH 当前平台位
    // 20261006 ZJH 没装配好：「没有装配」压过上一代引擎留下的错误
    if (!strNotAssembled.isEmpty()) {
        s.strError = strNotAssembled;  // 20261031 ZJH 用没装配的说明替换旧错误
    }
    return s;   // 20261006 ZJH 返回这一行
}

// 20261031 ZJH 现算对位状态表：每个工位一行，只读原子量与桥的主线程缓存
QVector<ui::AlignStationStatus> AlignWiring::status() const {
    QVector<ui::AlignStationStatus> vec;                  // 20261006 ZJH 状态表
    const align::AlignConfig* pCfg = statusConfig();      // 20261006 ZJH 按哪份结构配置列工位
    // 20261006 ZJH 没有对位工位：空表（面板 / 运行页自己说「没有对位工位」）
    if (pCfg == nullptr) {
        return vec;  // 20261031 ZJH 空表
    }
    const comm::CommPool& pool = m_assembler.commPool();  // 20261006 ZJH 通道池（只在界面线程重建，与这里不并发）
    // 20261006 ZJH 逐个工位一行：只读三样不加锁的东西——引擎在不在跑（原子量）、通道状态（原子量）、桥的主线程缓存
    for (const align::AlignWorkstationConfig& ws : pCfg->vecWorkstations) {
        const align::AlignEngine* pEngine = m_alignAsm.engine(ws.strName);   // 20261006 ZJH 这个工位的引擎（没装配好为空）
        // 20261031 ZJH 用工位配置、桥缓存、引擎在不在跑与通道映射这一行
        ui::AlignStationStatus s = stationStatusOf(ws, m_bridge.find(ws.strName), pEngine != nullptr, pEngine != nullptr && pEngine->isRunning(),
                                                   pool.channel(ws.comm.strChannel));   // 20261006 ZJH 映射一行
        // 20261007 ZJH P2 收口 M3：只拒了这个工位（别的照常）——「没有装配」后面跟上被拒的原因；装配期告警进悬停说明
        const QString strReject = m_alignAsm.rejectionOf(ws.strName);       // 20261007 ZJH 被拒的原因（空 = 没被拒）
        if (pEngine == nullptr && !strReject.isEmpty()) {                   // 20261031 ZJH 没有引擎而且被点名拒了
            s.strError = QCoreApplication::translate("quartz::app::AlignWiring", "没有装配（配置错误，别的工位照常）：%1").arg(strReject);   // 20261007 ZJH 压过「没有装配」的笼统说法
        }
        s.lstConfigWarnings = m_alignAsm.warningsOf(ws.strName);           // 20261007 ZJH 告警
        vec.push_back(s);                                                   // 20261007 ZJH 收进
    }
    return vec;   // 20261006 ZJH 返回
}

}  // namespace quartz::app
