// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段 第 4 条）：拍照族指令执行体——FTGT / FTGC / FOBJ / FOBC / FCNT / FCNO。
// 规格：03 §1.4（位置码）、§1.5（执行骨架、取轴位两表、延时、候补规则）、§1.6（测试旗）、§2.8 / §2.9 / §2.12 / §2.13 / §2.23 / §2.36；
//       04 §3.4–§4.6、§5.3、§5.5；10 章 S-SNP-01…10、S-REG-06 / 07、S-RT-02…05、S-HSK-10。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）14052-14994（FTGT）、15960-17054（FTGC）、17986-19957（FCNO）、20024-20869（FOBJ）、
//     21496-22511（FOBC）、26891-29567（FCNT）、31379-31626（SetDefault*SearchMarkPos）；vsBaseVisionAlign.cpp（下称 B）33754-34198（切曝光）。
//
// 每个执行体的骨架（S-SNP-01）：预检 →［切曝光］→ 取轴位 → 写轴位槽 → 延时 → 采图 + 设候补区间搜索 → 重试 → 写结果槽（失败也覆盖）
// → 落盘（规则见 S-SNP-10）→ 回复。20261006 ZJH P2-2b 接上：手动选点（重试之后，manualPickFailed）、拍照阶段的尺寸复核（snapSizeChecks，S-SNP-12）、
// FGAP / FGTC 不读轴的分支（SnapSpec::bReadAxis）与各自的重拍延时、软件 Gamma 跨指令保持（m_mapStickyGamma）。
// P1 不做的步骤：多标记点展开、距离 / 角度复核（S-SNP-12 归 P2，20261006 ZJH P2-2b 已接上）、多目标槽与扩展槽（S-SNP-13 归 P2，
// 20261006 ZJH P2-2a 已接上：拍照写当前扩展槽与多目标槽，见 snapCommand / captureAndSearch / applyResults）、
// 分离时把目标点投影到对象相机（只影响显示）、VDB 存图。
//
// 已登记的偏离（差异登记表 P1-4B）：
//   · S-SNP-09：测试旗改显式参数，PLC 顶层指令一律回复（BV 被测试旗门控的失败路径——FTGC 入口检查用了对象旗——在 Quartz 回本指令的失败，X-26 / X-56）；
//   · 起始候补 P2 = 10（码 9）或 ≥ 5 时 BV 切曝光拿原值去索引 [位置][候补] 表（越界、未定义），Quartz 用规则 S 解析后的起点；P2 = 0（码 −1）照 BV 报 3010、不切曝光；
//   · 成对同步候补：BV 在同一幅图上逐个模板号重搜，Quartz 每个模板号重拍一帧（位置端口没有「同帧重搜」），PLC 不可见、只多耗时；
//   · FCNO 集合版入口查了对象工具、报的是「目标工具无效」（VA.cpp:19308-19316）：Quartz 查目标工具。
#include "AlignEngine.h"
#include "AlignSolve.h"       // 20261006 ZJH isRestructRequired：2v2 方式 7/8 要辅助点（评审 F1）
#include <QCoreApplication>   // QCoreApplication::translate：报错在产生处翻译
#include <QStringList>        // 20261029 ZJH 全仓审核 A1-1：一次没搜时列出已启用的候补号
#include <algorithm>          // std::clamp

namespace quartz::align {

namespace {

// 20261005 ZJH 一个辅助点的 PosAux → CoordPos 的辅助点
void copyAux(const PosResult& r, CoordPos* pCoord) {
    // 20261005 ZJH 4 个辅助点逐个拷（失败时也拷：保留末模板的辅助点，S-SNP-06）
    for (std::size_t a = 0; a < pCoord->arrAux.size() && a < r.arrAux.size(); ++a) {
        pCoord->arrAux[a] = Vec2{r.arrAux[a].dX, r.arrAux[a].dY};   // 20261005 ZJH 坐标
        pCoord->arrAuxAngle[a] = r.arrAux[a].dAngle;                // 20261005 ZJH 角度
    }
}

}  // namespace

// ============================================================================
// 20261005 ZJH 分离时的缺省填充（S-SNP-07 前提：「全部 OK」判定要能通过）
// ============================================================================

void AlignEngine::setDefaultTargetSlots() {
    // 20261005 ZJH 只在目标对象分离时填（VA.cpp:31379-31433）
    if (!m_ws.bTargetObjectSeparate) {
        return;                     // 20261031 ZJH 不分离不填
    }
    const int nN = positionNum();   // 20261005 ZJH 位置数
    int nBegin = 0;                 // 20261005 ZJH 填充区间起点
    int nEnd = nN / 2;              // 20261005 ZJH 填充区间终点（开区间）
    // 20261005 ZJH 码 19：只填 [0, N/4)；码 20：只填 [N/4, N/2)（照抄 BV 的四分之一组）
    if (m_nCheckTargetDistanceIndex == 19) {
        nEnd = nN / 4;              // 20261031 ZJH 码 19 只填前四分之一
    } else if (m_nCheckTargetDistanceIndex == 20) {  // 20261031 ZJH 码 20
        nBegin = nN / 4;            // 20261031 ZJH 码 20 从四分之一处起填
    }
    // 20261005 ZJH 逐位置：图像点 (0,0,0)、OK、轴位清零（模板号不动）
    for (int p = nBegin; p < nEnd && p < m_search.vecTarget.size(); ++p) {
        AlignSearchSlot& slot = m_search.vecTarget[p];   // 20261005 ZJH 该槽
        slot.bValid = true;                              // 20261005 ZJH OK
        slot.coord = CoordPos();                         // 20261005 ZJH (0,0,0)
        slot.axisPlatform = Axis3();                     // 20261005 ZJH 轴位清零
        m_vecTargetAxisKnown[p] = true;                  // 20261005 ZJH 轴位槽有值了
    }
}

// 20261031 ZJH 分离时把对象数组后半填成零点加 OK，「全部 OK」判定才能通过
void AlignEngine::setDefaultObjectSlots() {
    // 20261005 ZJH 只在目标对象分离时填（VA.cpp:31602-31626）：对象数组后半
    if (!m_ws.bTargetObjectSeparate) {
        return;                     // 20261031 ZJH 不分离不填
    }
    const int nN = positionNum();   // 20261005 ZJH 位置数
    // 20261005 ZJH [N/2, N)：图像点 (0,0,0)、OK、轴位清零（对位用的与 Temp 槽都清）
    for (int p = nN / 2; p < nN && p < m_search.vecObject.size(); ++p) {
        AlignSearchSlot& slot = m_search.vecObject[p];   // 20261005 ZJH 该槽
        slot.bValid = true;                              // 20261005 ZJH OK
        slot.coord = CoordPos();                         // 20261005 ZJH (0,0,0)
        slot.axisPlatform = Axis3();                     // 20261005 ZJH Temp 槽清零
        m_vecObjectAxisAlign[p] = Axis3();               // 20261005 ZJH 对位用的清零
        m_vecObjectAxisKnown[p] = true;                  // 20261005 ZJH 轴位槽有值了
    }
}

// ============================================================================
// 20261005 ZJH 落盘与旗
// ============================================================================

bool AlignEngine::objectPersistAllowed() const {
    // 20261005 ZJH S-SNP-10：对象侧只在「非自动对位」或「自动对位第 1 轮」落盘（Temp 轴位槽同一条件才写）
    return !m_bAutoAlign || m_nAlignTime == 1;
}

// 20261031 ZJH 把要存的一侧结果槽连同扩展槽、多目标槽写盘，以盘上那份为底
void AlignEngine::persistSearch(bool bTarget, bool bObject) {
    // 20261005 ZJH 两侧都不存：什么都不做
    if (!bTarget && !bObject) {
        return;  // 20261031 ZJH 没有要存的
    }
    const AlignStoreShape shape = m_ws.storeShape();                                   // 20261005 ZJH 形状
    const std::shared_ptr<const AlignSearchData> pDisk = m_pStore->searchData(m_nProduct);   // 20261005 ZJH 盘上那份（发布的快照）
    AlignSearchData data = pDisk ? *pDisk : AlignSearchData::makeDefault(shape);       // 20261005 ZJH 以盘上为底
    // 20261005 ZJH 盘上那份形状不对：以空缓存为底
    if (!data.matchesShape(shape, nullptr)) {
        data = AlignSearchData::makeDefault(shape);  // 20261031 ZJH 按当前形状新建空缓存
    }
    // 20261005 ZJH 只换要存的一侧（BV SaveTargetPosInfo / SaveObjectPosInfo 各写各的节点）
    if (bTarget) {
        data.vecTarget = m_search.vecTarget;  // 20261031 ZJH 换目标侧
    }
    if (bObject) {  // 20261031 ZJH 要存对象侧
        data.vecObject = m_search.vecObject;  // 20261031 ZJH 换对象侧
    }
    // 20261006 ZJH P2-2a 扩展槽：组数按当前配置（盘上组数不同就按当前的重排），同样只换要存的一侧（目标 ProducetMultiExTarget、对象 ProducetMultiExObject）
    if (data.vecEx.size() != m_vecEx.size()) {
        AlignSearchExSlots exDefault;                              // 20261006 ZJH 一组空槽
        exDefault.vecTarget.resize(shape.nPositionNum);            // 20261006 ZJH 目标 N 个
        exDefault.vecObject.resize(shape.nPositionNum);            // 20261006 ZJH 对象 N 个
        data.vecEx = QVector<AlignSearchExSlots>(m_vecEx.size(), exDefault);   // 20261006 ZJH 重排
    }
    // 20261006 ZJH 逐组换要存的一侧
    for (int e = 0; e < m_vecEx.size(); ++e) {
        if (bTarget) data.vecEx[e].vecTarget = m_vecEx[e].vecTarget;   // 20261006 ZJH 目标扩展槽
        if (bObject) data.vecEx[e].vecObject = m_vecEx[e].vecObject;   // 20261006 ZJH 对象扩展槽
    }
    // 20261006 ZJH P2-2a 多目标槽随目标一起存（BV SaveTargetPosInfo 写 MutiTargetResult*）；没开多目标为空表、不写出
    if (bTarget) {
        data.vecMultiTarget = m_vecMultiTarget;  // 20261031 ZJH 多目标槽随目标一起换
    }
    QString strErr;   // 20261005 ZJH 落盘失败原因
    // 20261005 ZJH 原子写；失败只记（BV 不检查 Save*PosInfo 的返回值），内存照用
    if (!m_pStore->saveSearchData(m_nProduct, data, &strErr)) {
        // 20261031 ZJH 落盘失败只记日志
        logProcess(QCoreApplication::translate("AlignEngine", "SearchData 落盘失败：%1").arg(strErr));
    }
}

// 20261031 ZJH 按侧设置「已拍好」旗
void AlignEngine::setSideSucceed(MarkSide eSide, bool bOk) {
    // 20261005 ZJH 拍照入口的返回值赋给「已拍好」旗（m_bTarget/ObjectMarkSearchSucceed）
    if (eSide == MarkSide::Target) {
        m_bTargetSucceed = bOk;  // 20261031 ZJH 目标侧
    } else {                     // 20261031 ZJH 对象侧
        m_bObjectSucceed = bOk;  // 20261031 ZJH 对象侧
    }
}

// ============================================================================
// 20261005 ZJH 预检、切曝光、取轴位
// ============================================================================

bool AlignEngine::precheckSnap(const SnapSpec& spec) {
    // 20261005 ZJH 要拍的位置不能为空（BV FOBJ 执行体 nPosNum<=0 报 eCmdParamIsError）
    if (spec.vecPos.empty()) {
        // 20261031 ZJH 位置为空：记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "要拍的位置为空"));
        return false;               // 20261031 ZJH 预检不过
    }
    const int nN = positionNum();   // 20261005 ZJH 位置数
    // 20261005 ZJH 每个位置都在 [0, N)（BV FTGC / FCNT / FCNO 单位置都查；FTGT 越界会在下游搜索失败，PLC 同样收到失败）
    for (int p : spec.vecPos) {
        if (p < 0 || p >= nN) {     // 20261031 ZJH 位置越界
            // 20261031 ZJH 记参数错误并带位置数
            setError(AlignErrCode::CmdParamIsError, {p}, QCoreApplication::translate("AlignEngine", "位置号超出范围（位置数 %1）").arg(nN));
            return false;           // 20261031 ZJH 预检不过
        }
    }
    // 20261005 ZJH 相机在采集（BV CheckAllCameraIsGrabing，X-16【修】一律检查）：本工位映射的全部位置工位都要能拍
    QStringList lstChecked;   // 20261005 ZJH 已查过的工位（多个位置共用一个工位时只查一次）
    // 20261031 ZJH 逐个映射了的位置工位查能否采图
    for (const AlignPositionConfig& pos : m_ws.vecPositions) {
        // 20261005 ZJH 没映射工位或已查过：跳过
        if (pos.strStation.isEmpty() || lstChecked.contains(pos.strStation)) {
            continue;
        }
        lstChecked << pos.strStation;   // 20261005 ZJH 记下
        // 20261006 ZJH 评审 F1：停止运行了就不再挨个问
        if (stopRequested()) {
            setError(AlignErrCode::EngineStopped);   // 20261006 ZJH 9100：停止打断
            return false;                            // 20261006 ZJH 预检不过（停机中不回复）
        }
        QString strErr;                 // 20261005 ZJH 原因
        // 20261005 ZJH 不能拍：eCameraNotGrab（20261006 ZJH 带停止标志）
        if (!m_pPort->isReady(pos.strStation, m_bStop, &strErr)) {
            // 20261031 ZJH 记相机没在采集，带位置号与原因
            setError(AlignErrCode::CameraNotGrab, {pos.nIndex}, strErr);
            return false;  // 20261031 ZJH 预检不过
        }
    }
    // 20261006 ZJH P2-2b 评审 m2：FGTP 不查定位工具（VA:35207-35227）——节点没映射时由位置端口在采图时拒（3003），PLC 同样收到失败
    if (!spec.bCheckTool) {
        return true;  // 20261031 ZJH 不查定位工具，直接通过
    }
    // 20261005 ZJH 模板有效（BV Check*SearchToolValid）：要拍的位置都映射了工位与该侧的定位节点
    const MarkSide eToolSide = spec.bCheckTargetTool ? MarkSide::Target : MarkSide::Object;   // 20261005 ZJH 查哪一侧
    // 20261031 ZJH 逐个要拍的位置查是否映射了定位节点
    for (int p : spec.vecPos) {
        // 20261005 ZJH 没映射：该侧模板无效
        if (positionStation(p).isEmpty() || positionNode(p, eToolSide).isEmpty() || positionNode(p, spec.eSide).isEmpty()) {
            // 20261031 ZJH 按查的那一侧记模板无效
            setError(eToolSide == MarkSide::Target ? AlignErrCode::TargetSearchToolInvalid : AlignErrCode::ObjectSearchToolInvalid, {p},
                     QCoreApplication::translate("AlignEngine", "位置没有映射工位或定位节点"));
            return false;  // 20261031 ZJH 预检不过
        }
        // 20261006 ZJH P1-7 撤销 P1-5b 的「模板没装进位置工位」拒拍（D-084 已撤销）：位置工位装了全部品种的模板，
        // 当前品种在这个位置没有模板时由定位节点报未训练，searchOnce 按该侧模板无效记码（D-102）
        // 20261006 ZJH 核 BV 源码（D-103）：这里**不**问端口 hasProductTemplate、不拦——BV 的 Check*SearchToolValid 只看模板库整体加载成没成，
        // 单个位置缺模板时 BV 照常切曝光、读轴、延时、取图、重试后才回失败；拍照前就拦反而让 PLC 看到与 BV 不同的时序（用例「P1-7 D-103 核 BV 源码」钉住）
    }
    return true;   // 20261005 ZJH 通过
}

// 20261031 ZJH 求某个位置的起始候补号：按指令参数或该位置上次成功的模板号
int AlignEngine::resolveStart(const SnapSpec& spec, int nPos) const {
    // 20261005 ZJH 规则 S（03 §1.5）：P2−1 ∈ [0,5) 取它本身；== 9（PLC 发 10）取该位置上次成功的模板号；其余 0（已由 bvDecodeCandidateStart 解好）
    if (!spec.start.bUseLastSuccess) {
        return std::clamp(spec.start.nIndex, 0, kPosCandidateSlots - 1);   // 20261005 ZJH 解码已保证 0..4，再钳一次防御
    }
    const QVector<AlignSearchSlot>& vecSlots = (spec.eSide == MarkSide::Target) ? m_search.vecTarget : m_search.vecObject;   // 20261005 ZJH 该侧的槽
    // 20261005 ZJH 位置越界（预检已挡，防御）
    if (nPos < 0 || nPos >= vecSlots.size()) {
        return 0;  // 20261031 ZJH 越界按 0
    }
    // 20261005 ZJH m_vn*SearchSuccessPatIndex：成功 = 成功模板号、失败 = 区间起点；初值 0（B:29678-29706）；重启从 SearchData 恢复
    return std::clamp(vecSlots[nPos].nCandidate, 0, kPosCandidateSlots - 1);
}

// 20261031 ZJH 按位置与候补号切曝光、增益与 Gamma，返回这一轮各位置的软件 Gamma
QHash<int, double> AlignEngine::switchExposure(const SnapSpec& spec, QSet<int>* pSwitched) {
    QHash<int, double> mapGamma;   // 20261005 ZJH 这一轮各位置的软件 Gamma（开关开才有）
    // 20261005 ZJH FTGC / FOBC 的起始候补原值 < 0（PLC 写 0）：BV CameraExposureSetting 参数校验不过报 3010、整次不切（B:40161），只报警。
    // 20261006 ZJH P2-2b 评审 M8：FGAP 用 P2−1 原值同样如此
    if ((spec.bExposureWithStart || spec.bExposureRaw) && spec.nStartRaw < 0) {
        // 20261031 ZJH 日志说明参数错误、本次不切
        logProcess(QCoreApplication::translate("AlignEngine", "切曝光参数错误（起始候补 %1），本次不切曝光").arg(spec.nStartRaw + 1));
        return mapGamma;   // 20261005 ZJH 不切
    }
    // 20261005 ZJH 逐位置按（位置, 候补）取曝光、增益、Gamma（S-RT-05）；开关关的项回到相机基准（端口负责）
    for (int p : spec.vecPos) {
        // 20261006 ZJH 评审 F1：位置之间看停止标志——每个位置在控制锁忙时最多等两份锁（曝光、增益），4 个位置累加就会越过强杀时限
        if (stopRequested()) {
            // 20261031 ZJH 日志说明停止运行、中止切曝光
            logProcess(QCoreApplication::translate("AlignEngine", "停止运行，切曝光中止"));
            break;   // 20261006 ZJH 后面的位置不再切（下一步取轴位 / 延时会看到停止标志收场）
        }
        // 20261005 ZJH 候补：FTGC / FOBC 用起始候补（9 / ≥5 用解析后的起点，BV 原值越界是未定义），其余指令候补 0（缺省参数）。
        // 20261006 ZJH P2-2b 评审 M8：FGAP 用 P2−1 原值（≥5 时取表外 = 开关全关、回相机基准，与 BV GetEnable*SearchShutter 越界返回缺省一致）
        const int nCand = spec.bExposureRaw ? spec.nStartRaw : (spec.bExposureWithStart ? resolveStart(spec, p) : 0);
        bool bGamma = false;   // 20261006 ZJH P2-2b 这个（位置, 候补）开着 Gamma
        // 20261005 ZJH 切换失败只报警、不中止（S-RT-05）；切成功的位置记下（「切后丢一帧」只对真切过的位置）
        if (applyTemplateExposure(spec.eSide, p, nCand, &bGamma) && pSwitched != nullptr) {
            pSwitched->insert(p);  // 20261031 ZJH 记下真切成功的位置
        }
        // 20261005 ZJH Gamma 开：这一轮用表值（软件变换，随定位请求下发）；关：用位置工位自己的（ImageRoi 的 Gamma）
        if (bGamma) {
            mapGamma.insert(p, m_mapStickyGamma.value(p));  // 20261031 ZJH 用跨指令保持的 Gamma 值
        }
    }
    return mapGamma;   // 20261005 ZJH 返回
}

// 20261031 ZJH 按模板级曝光表给某个位置下发曝光与增益，并记下 Gamma 的保持状态
bool AlignEngine::applyTemplateExposure(MarkSide eSide, int nPos, int nCand, bool* pbGamma) {
    const AlignTemplateSet& ts = (eSide == MarkSide::Target) ? m_prodCmd.target : m_prodCmd.object;   // 20261005 ZJH 该侧的模板级曝光表
    AlignSearchShutter sh;   // 20261005 ZJH 该（位置, 候补）的设置；表里没有这个位置就全关
    // 20261005 ZJH 表里有这个位置、候补号合法
    if (nPos >= 0 && nPos < ts.vecShutters.size() && nCand >= 0 && nCand < kPosCandidateSlots) {
        sh = ts.vecShutters[nPos][static_cast<std::size_t>(nCand)];  // 20261031 ZJH 取该位置该候补的设置
    }
    PosExposure exp;                        // 20261005 ZJH 下发内容
    exp.nPosition = nPos;                   // 20261005 ZJH 位置
    exp.strStation = positionStation(nPos);  // 20261005 ZJH 工位
    exp.bShutter = sh.bShutterEnable;       // 20261005 ZJH 开 = 表值；关 = 相机基准
    exp.dShutterMs = sh.dShutterMs;         // 20261005 ZJH 曝光（ms）
    exp.bGain = sh.bGainEnable;             // 20261005 ZJH 开 = 表值；关 = 相机基准
    exp.dGain = sh.dGain;                   // 20261005 ZJH 增益
    QString strErr;                         // 20261005 ZJH 失败原因
    // 20261005 ZJH 切换失败只报警（S-RT-05）。20261006 ZJH 带停止标志（评审 F1）
    const bool bOk = m_pPort->setExposure(exp, m_bStop, &strErr);
    if (!bOk) {  // 20261031 ZJH 切换失败
        // 20261031 ZJH 日志记下失败位置与原因
        logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]相机曝光设置失败：%2").arg(nPos + 1).arg(strErr));
    }
    // 20261006 ZJH P2-2b：BV 的 Gamma 是图像变换器的状态（m_vImageTransfer[pos].SetGammaPara），切过就一直保持到下一次切——
    // 记进 m_mapStickyGamma，之后不切曝光的拍照（EnableSearchShutter 关、FSPE 之后）同样用它；关 = 撤回到位置工位自己的
    if (sh.bGammaEnable) {
        m_mapStickyGamma.insert(nPos, sh.dGamma);  // 20261031 ZJH 记下这个位置的 Gamma 值
    } else {  // 20261031 ZJH 关着 Gamma
        m_mapStickyGamma.remove(nPos);             // 20261031 ZJH 撤回该位置的保持值
    }
    // 20261006 ZJH 输出 Gamma 开关（可空）
    if (pbGamma != nullptr) {
        *pbGamma = sh.bGammaEnable;  // 20261031 ZJH 写出 Gamma 开关
    }
    return bOk;   // 20261006 ZJH 端口切成功与否
}

// 20261031 ZJH 读 PLC 当前平台轴位，失败时按通信错误种类记码
bool AlignEngine::readPlcAxis(Axis3* pOut) {
    BvIoReport rep;   // 20261005 ZJH 读的结果
    // 20261005 ZJH 寄存器版 MNPS：读 B+14 起 3 个双字（单字也按双字），按 YXD 设置定槽位，不重试（03 §1.5「读 PLC 轴位的细节」）
    if (!m_pLink->readCurrentAxis(pOut, &rep)) {
        noteIoError(rep);   // 20261005 ZJH 通信状态
        setError(ioErrorCode(rep.eError), {}, QCoreApplication::translate("AlignEngine", "获取平台当前轴位失败：%1").arg(rep.strMsg));   // 20261005 ZJH 分类 → BV 码
        return false;   // 20261005 ZJH 失败
    }
    return true;   // 20261005 ZJH 读到
}

// 20261031 ZJH 取目标侧拍照轴位：复制缓存、用指令参数或读 PLC
bool AlignEngine::targetAxis(const SnapSpec& spec, Axis3* pOut) {
    // 20261005 ZJH 目标侧三档（03 §1.5、VA.cpp:14444-14475）：① 位置一致 → 复制缓存 ② 指令带轴 → 指令参数 ③ 读 PLC
    if (m_ws.options.bTargetPosSame) {
        const int p0 = spec.vecPos.front();   // 20261005 ZJH 首位置（预检保证非空）
        // 20261005 ZJH 缓存为空算失败
        if (p0 < 0 || p0 >= m_vecTargetAxisKnown.size() || !m_vecTargetAxisKnown[p0]) {
            setError(AlignErrCode::CommGetAxisPosIsNull, {p0});  // 20261031 ZJH 记轴位缓存为空
            return false;  // 20261031 ZJH 失败
        }
        *pOut = m_search.vecTarget[p0].axisPlatform;   // 20261005 ZJH 复用缓存，不通信
        return true;       // 20261031 ZJH 取到
    }
    // 20261005 ZJH 指令自带轴位（合帧）
    if (m_cmd.cmd.bHasAxis) {
        *pOut = m_cmd.cmd.axis;   // 20261005 ZJH 用指令参数
        return true;              // 20261031 ZJH 取到
    }
    return readPlcAxis(pOut);   // 20261005 ZJH 读 PLC
}

// 20261031 ZJH 取对象侧拍照轴位：按自动对位轮次、位置一致与指令带轴六档取
bool AlignEngine::objectAxis(const SnapSpec& spec, Axis3* pOut) {
    const AlignPlatformOptions& opt = m_ws.options;              // 20261005 ZJH 平台选项
    const bool bLaterRound = m_bAutoAlign && m_nAlignTime > 1;   // 20261005 ZJH 自动对位第 2 轮起
    // 20261005 ZJH 对象侧六档（03 §1.5、VA.cpp:20343-20390；S-SNP-02 / S-ITR-06）
    // ① 不要求每次询问 && 自动 && 第 2 轮起：直接用视觉记录的当前位，不通信
    if (!opt.bAskStagePosEachMove && bLaterRound) {
        *pOut = m_axisCurPlatform;  // 20261031 ZJH 视觉记录的当前位
        return true;                // 20261031 ZJH 取到
    }
    // ② ③ 对象拍照平台位置一致
    if (opt.bObjectPosSame) {
        // ② 每次询问 && 自动 && 第 2 轮起：读 PLC
        if (opt.bAskStagePosEachMove && bLaterRound) {
            return readPlcAxis(pOut);  // 20261031 ZJH 读 PLC
        }
        // ③ 其余：复制缓存（全部位置版的 FCNT 取位置 0 且要求缓存满 N；其它取首位置）
        const int nIdx = (spec.eObjectCache == ObjectAxisCache::PositionZeroFullN) ? 0 : spec.vecPos.front();
        const bool bFull = (spec.eObjectCache != ObjectAxisCache::PositionZeroFullN) || (m_vecObjectAxisKnown.size() == positionNum());  // 20261031 ZJH 位置零版要求轴位缓存表长度等于位置数
        // 20261005 ZJH 缓存为空算失败
        if (!bFull || nIdx < 0 || nIdx >= m_vecObjectAxisKnown.size() || !m_vecObjectAxisKnown[nIdx]) {
            setError(AlignErrCode::CommGetAxisPosIsNull, {nIdx});  // 20261031 ZJH 记轴位缓存为空
            return false;  // 20261031 ZJH 失败
        }
        *pOut = m_search.vecObject[nIdx].axisPlatform;   // 20261005 ZJH 复用 Temp 槽
        return true;       // 20261031 ZJH 取到
    }
    // ④ ⑤ 指令带轴：自动且第 2 轮起读 PLC，否则用指令参数
    if (m_cmd.cmd.bHasAxis) {
        if (bLaterRound) {  // 20261031 ZJH 自动对位第 2 轮起
            return readPlcAxis(pOut);  // 20261031 ZJH 读 PLC
        }
        *pOut = m_cmd.cmd.axis;        // 20261031 ZJH 用指令参数
        return true;                   // 20261031 ZJH 取到
    }
    return readPlcAxis(pOut);   // ⑥ 读 PLC
}

// 20261031 ZJH 对象拍照前的延时：自动对位第 1 轮与之后可用两档
int AlignEngine::objectDelayMs() const {
    // 20261005 ZJH S-SNP-03：自动对位中且启用延时 2 时第 1 轮用延时 1、之后用延时 2；否则一律延时 1（VA.cpp:20504-20530）
    if (m_bAutoAlign && m_prodCmd.bObjectSearchDelay2Enable) {
        return (m_nAlignTime == 1) ? m_prodCmd.nObjectSearchDelayMs : m_prodCmd.nObjectSearchDelay2Ms;  // 20261031 ZJH 第 1 轮用延时 1，之后用延时 2
    }
    return m_prodCmd.nObjectSearchDelayMs;   // 20261005 ZJH 延时 1
}

// ============================================================================
// 20261005 ZJH 采图 + 搜索
// ============================================================================

// 20261031 ZJH 发一次采图加搜索：建请求、等结果、记图像尺寸、写结果槽，定位失败记码
bool AlignEngine::searchOnce(const SnapSpec& spec, const std::vector<std::pair<int, int>>& vecRanges, const QHash<int, double>& mapGamma,
                             QVector<PosResult>* pResults, bool* pbAllOk) {
    const AlignTemplateSet& ts = (spec.eSide == MarkSide::Target) ? m_prodCmd.target : m_prodCmd.object;   // 20261005 ZJH 该侧模板设置
    std::array<bool, kPosCandidateSlots> arrEnabled{};   // 20261005 ZJH 候补启用表（线程层跳过未启用的候补，04 §4.3）
    // 20261005 ZJH 拷品种的候补有效位
    for (int j = 0; j < kPosCandidateSlots; ++j) {
        arrEnabled[static_cast<std::size_t>(j)] = ts.arrCandidateValid[static_cast<std::size_t>(j)];  // 20261031 ZJH 第 j 个候补启用与否
    }
    arrEnabled[0] = true;   // 20261005 ZJH 模板 0 恒参与
    // 20261006 ZJH 评审 F1：当前品种要做 2v2 方式 7/8 的重构（R-002，对象与目标两侧都做）时，这一拍必须带回 aux0 与 aux1——
    // 告诉端口，定位节点不出这两个辅助点就当场拒（3003 点名），不拿 (0,0) 去重构
    // 20261006 ZJH P2-2a：4v4 / 5v5 重构同样要 aux0 / aux1，4v4 方式 8–11 的权重解还要 aux2（圆心）。
    // 20261006 ZJH 评审 m3：按位置给（alignAuxMaskAt）——aux2 只在圆位置要、aux0 / aux1 只在用得到它们的位置要（含 2v2 方式 3–6 的辅助边）
    const AlignLayout layout = m_ws.layout();   // 20261006 ZJH 对位形态
    QVector<PosRequest> vecReq;   // 20261005 ZJH 一组请求（一次上膛、按相机去重各戳一次）
    // 20261005 ZJH 逐位置建请求
    for (std::size_t i = 0; i < spec.vecPos.size(); ++i) {
        const int p = spec.vecPos[i];                 // 20261005 ZJH 位置
        PosRequest req;                               // 20261005 ZJH 请求
        req.nPosition = p;                            // 20261005 ZJH 位置号
        req.strStation = positionStation(p);          // 20261005 ZJH 工位
        req.strMarkNode = positionNode(p, spec.eSide);   // 20261005 ZJH 该侧定位节点
        req.nCandStart = vecRanges[i].first;          // 20261005 ZJH 候补区间起点
        req.nCandEnd = vecRanges[i].second;           // 20261005 ZJH 候补区间终点
        req.arrCandEnabled = arrEnabled;              // 20261005 ZJH 启用表
        // 20261005 ZJH 这一轮的软件 Gamma（20261006 ZJH P2-2b：调用方给的是切曝光之后、跨指令保持的那份）
        if (mapGamma.contains(p)) {
            req.optGamma = mapGamma.value(p);               // 20261031 ZJH 这个位置用 Gamma
        }
        req.bDropFirstFrame = m_setDropFrame.contains(p);   // 20261005 ZJH QZ-23：刚切过曝光的位置先丢一帧
        req.nAuxMask = alignAuxMaskAt(layout, m_prodCmd.solve, p);   // 20261006 ZJH 这个位置这一拍要带回哪些辅助点（评审 F1；评审 m3 按位置）
        req.nProduct = m_nProduct;                          // 20261006 ZJH P1-7 当前品种：定位节点用它自己的模板（FSPC 切品种后自然生效）
        vecReq.push_back(req);   // 20261005 ZJH 收进
    }
    // 20261005 ZJH 取图上限 T（S-RT-04）：有位置开了 Gamma 取 5000 ms，否则 1000 ms（软触发，T2 不放宽）
    const int nTimeout = mapGamma.isEmpty() ? m_opts.nSnapTimeoutMs : std::max(m_opts.nSnapTimeoutMs, m_opts.nSnapTimeoutGammaMs);
    QVector<PosResult> vecRes;   // 20261005 ZJH 结果
    QString strErr;              // 20261005 ZJH 端口给的原因
    const bool bSnap = m_pPort->snapAndSearch(vecReq, &vecRes, m_bStop, nTimeout, &strErr);   // 20261005 ZJH 采图 + 搜索
    m_setDropFrame.clear();   // 20261005 ZJH 丢帧只在切曝光后的第一次采图上（重拍、成对同步的后续模板号不再丢）
    feedWatchdog();   // 20261005 ZJH 端口可能阻塞到上限
    // 20261005 ZJH 结果个数不对：端口实现错，按采图失败（不拿半套结果去写槽）
    if (vecRes.size() != vecReq.size()) {
        // 20261031 ZJH 结果个数不对：按采图失败记
        setError(AlignErrCode::CameraGrabFailed, {}, QCoreApplication::translate("AlignEngine", "位置端口回的结果个数不对"));
        return false;  // 20261031 ZJH 不写槽
    }
    // 20261006 ZJH P2-2a：记下各位置这一帧的图像尺寸（BV m_vImageSearch，居中十字用）。评审 m7：BV 在相机线程里逐个位置「拿到帧就更新」，
    // 与这一次整体采图成没成无关——所以放在采图失败判断之前，只看该位置拿到了帧
    for (const PosResult& r : vecRes) {
        // 20261006 ZJH 拿到帧的位置才记（宽高非正、位置越界由 noteImageSize 挡掉）
        if (r.eSnap == PosSnapStatus::Ok) {
            noteImageSize(r.nPosition, r.nImageWidth, r.nImageHeight);  // 20261031 ZJH 记下这一帧的宽高
        }
    }
    // 20261005 ZJH 采图失败（BV SnapSearchImage 失败：不搜、不写结果槽，回失败）
    if (!bSnap) {
        noteSnapFailure(vecRes, strErr);   // 20261005 ZJH 按结局归类记错误码
        return false;                      // 20261005 ZJH 采图失败
    }
    applyResults(spec, vecRes, vecRanges);   // 20261005 ZJH 写结果槽（成败都写，S-SNP-06）
    // 20261006 ZJH P2-2a：对象侧顺带生成图像中心十字（BV 对象搜索附带 ExecuteAlnCrossBenchSearch 写 m_mpCrossBenchMarkImagePos，B:45457）——
    // 不分离工位的居中基准就用这一份（只在真的搜过时生成：采图失败时 BV 不进搜索，十字缓存不动）
    ensureP2Slots();
    for (const PosResult& r : vecRes) {  // 20261031 ZJH 逐个结果生成十字
        // 20261006 ZJH 只认拿到帧的位置、位置号合法
        if (r.eSnap != PosSnapStatus::Ok || r.nPosition < 0 || r.nPosition >= m_vecCrossBench.size()) {
            continue;
        }
        // 20261006 ZJH 对象侧：十字 = (W/2, H/2)、角 0、OK（BV 浮点除）
        if (spec.eSide == MarkSide::Object && r.nImageWidth > 0 && r.nImageHeight > 0) {
            AlignSearchSlot& cross = m_vecCrossBench[r.nPosition];               // 20261006 ZJH 该位置的十字
            cross.bValid = true;                                                // 20261006 ZJH OK
            cross.coord = crossBenchImagePoint(r.nImageWidth, r.nImageHeight);  // 20261006 ZJH 图像中心、角 0、辅助点 0
        }
    }
    QVector<int> vecFailed;                  // 20261005 ZJH 定位失败的位置
    for (const PosResult& r : vecRes) {      // 20261031 ZJH 收集失败的位置
        if (!r.bOk) vecFailed << r.nPosition;  // 20261031 ZJH 没找到的位置记下
    }
    // 20261005 ZJH SearchMark 有失败位置时报 2032 并附位置（B:39834-39855）。
    // 20261006 ZJH P1-7 其中有定位节点报未训练的（这个品种在该位置没有可用模板）：照 BV 报该侧模板无效（目标 2011 / 对象 2010），优先于 2032
    // 20261006 ZJH 更正（核 BV 源码，D-103）：BV 此时记的是 2032（空工具搜索返回 FALSE，设 2011 / 2010 的那句被注释掉了）；
    // 这里点名更细只进报警日志，PLC 收到的同样是失败
    if (!vecFailed.isEmpty()) {
        const AlignErrCode eToolCode = (spec.eSide == MarkSide::Target) ? AlignErrCode::TargetSearchToolInvalid : AlignErrCode::ObjectSearchToolInvalid;   // 20261006 ZJH 该侧的码
        if (!noteUntrained(vecRes, eToolCode)) {  // 20261031 ZJH 没有未训练的位置时
            setError(AlignErrCode::SearchToolSearchFailed, vecFailed);   // 20261006 ZJH 普通的没找到
        }
    }
    *pResults = vecRes;               // 20261005 ZJH 结果
    *pbAllOk = vecFailed.isEmpty();   // 20261005 ZJH 全部成功
    return true;                      // 20261005 ZJH 采图成功
}

// 20261031 ZJH 把这次搜过的各位置结果写进该侧结果槽，必要时同步扩展槽
void AlignEngine::applyResults(const SnapSpec& spec, const QVector<PosResult>& vecResults, const std::vector<std::pair<int, int>>& vecRanges) {
    QVector<AlignSearchSlot>& vecSlots = (spec.eSide == MarkSide::Target) ? m_search.vecTarget : m_search.vecObject;   // 20261005 ZJH 该侧的槽
    // 20261005 ZJH 逐位置写槽（只写这次搜过的位置；没拍的位置保留原值，多条指令分批拍的结果在槽里累积，S-RT-07）
    for (qsizetype i = 0; i < vecResults.size() && static_cast<std::size_t>(i) < spec.vecPos.size(); ++i) {
        const int p = spec.vecPos[static_cast<std::size_t>(i)];   // 20261005 ZJH 位置
        // 20261005 ZJH 位置越界（预检已挡，防御）
        if (p < 0 || p >= vecSlots.size()) {
            continue;
        }
        const PosResult& r = vecResults[i];   // 20261005 ZJH 结果
        AlignSearchSlot& slot = vecSlots[p];  // 20261005 ZJH 槽
        slot.bValid = r.bOk;                  // 20261005 ZJH OK 与否
        copyAux(r, &slot.coord);              // 20261005 ZJH 辅助点（失败也拷：末模板的辅助点）
        // 20261005 ZJH 成功：主点、角度、成功模板号；失败：XYθ 清 0、模板号 = 区间起点（S-SNP-06、04 §4.4）
        if (r.bOk) {
            slot.coord.vPos = Vec2{r.dX, r.dY};                                         // 20261005 ZJH 主点
            slot.coord.dAngle = r.dAngleDeg;                                            // 20261005 ZJH 角度
            slot.nCandidate = std::clamp(r.nCandidate, 0, kPosCandidateSlots - 1);     // 20261005 ZJH 成功模板号
        } else {  // 20261031 ZJH 定位失败
            slot.coord.vPos = Vec2{};                                                   // 20261005 ZJH 清 0
            slot.coord.dAngle = 0.0;                                                    // 20261005 ZJH 清 0
            slot.nCandidate = vecRanges[static_cast<std::size_t>(i)].first;             // 20261005 ZJH 区间起点
        }
    }
    // 20261006 ZJH P2-2a：工作槽整侧拷进当前扩展号的扩展槽（BV SetTemp*MarkSearchResults_MultiEx，成败都拷）。
    // 20261006 ZJH P2-2b：FGTW / FGTP / FGTC 只在整次成功后拷（BV 失败时直接返回、不调它），由执行体自己调
    if (spec.bWriteExSlots && !spec.bDeferExImages) {
        syncExImages(spec.eSide);  // 20261031 ZJH 整侧拷进当前扩展槽
    }
}

// 20261031 ZJH 按候补规则决定搜索区间并采图搜索，结果写进结局
bool AlignEngine::searchWithRule(const SnapSpec& spec, const QHash<int, double>& mapGamma, SnapOutcome* pOut) {
    const AlignTemplateSet& ts = (spec.eSide == MarkSide::Target) ? m_prodCmd.target : m_prodCmd.object;   // 20261005 ZJH 该侧模板设置
    const bool bSystem = m_ws.options.bSearchCandidate;   // 20261005 ZJH 系统开关 EnableSearchCindidate
    bool bCandidate = false;                              // 20261005 ZJH 走候补
    bool bSync = false;                                   // 20261005 ZJH 成对同步
    // 20261005 ZJH 按规则定开关（03 §1.5 表）
    switch (spec.eRule) {
        case CandidateRule::Fixed0:                       // 20261031 ZJH 只用模板 0
            break;   // 20261005 ZJH 只用模板 0
        case CandidateRule::SystemAndProduct:               // 20261031 ZJH 系统与产品开关
            bCandidate = bSystem && ts.bCandidateEnable;    // 20261005 ZJH 两个开关都开
            bSync = bCandidate && ts.bCandidateSync;        // 20261005 ZJH 产品开了成对同步
            break;
        case CandidateRule::SystemAndProductNoSync:         // 20261031 ZJH 系统与产品开关，不同步
            bCandidate = bSystem && ts.bCandidateEnable;    // 20261005 ZJH 两个开关都开；没有同步分支
            break;
        case CandidateRule::ProductFromStart:               // 20261031 ZJH 产品开关，从起点起
            bCandidate = ts.bCandidateEnable;               // 20261005 ZJH 只看产品开关
            bSync = bCandidate && ts.bCandidateSync;        // 20261005 ZJH 成对同步
            break;
        case CandidateRule::ProductFromStartNoSync:         // 20261031 ZJH 产品开关，不同步
            bCandidate = ts.bCandidateEnable;               // 20261006 ZJH P2-2b FGOW：只看产品开关，没有同步分支
            break;
        case CandidateRule::FixedRange:                     // 20261031 ZJH 固定区间
            break;                                          // 20261006 ZJH P2-2b FGAP：区间由执行体定好（下面单独处理）
    }
    // 20261006 ZJH P2-2b FGAP：每位置 [n, n]，n 由执行体按 P2 与产品候补开关定好（26490-26531），不看任何开关
    if (spec.eRule == CandidateRule::FixedRange) {
        const int nCand = std::clamp(spec.nFixedCand, 0, kPosCandidateSlots - 1);                 // 20261006 ZJH 防御钳位
        const std::vector<std::pair<int, int>> vecRanges(spec.vecPos.size(), {nCand, nCand});   // 20261006 ZJH 区间
        bool bAllOkFixed = false;   // 20261006 ZJH 全成功
        // 20261006 ZJH 采图失败
        if (!searchOnce(spec, vecRanges, mapGamma, &pOut->results, &bAllOkFixed)) {
            return false;                 // 20261031 ZJH 采图失败
        }
        pOut->bSearched = true;           // 20261006 ZJH 搜过
        pOut->bSearchOk = bAllOkFixed;    // 20261006 ZJH 结果
        return true;                      // 20261006 ZJH 采图成功
    }
    const std::size_t nCount = spec.vecPos.size();   // 20261005 ZJH 位置个数
    // 20261005 ZJH 不走候补：每位置 [0, 0]
    if (!bCandidate) {
        const std::vector<std::pair<int, int>> vecRanges(nCount, {0, 0});   // 20261005 ZJH 区间
        bool bAllOk = false;   // 20261005 ZJH 全成功
        // 20261005 ZJH 采图失败
        if (!searchOnce(spec, vecRanges, mapGamma, &pOut->results, &bAllOk)) {
            return false;             // 20261031 ZJH 采图失败
        }
        pOut->bSearched = true;       // 20261005 ZJH 搜过
        pOut->bSearchOk = bAllOk;     // 20261005 ZJH 结果
        return true;                  // 20261005 ZJH 采图成功
    }
    // 20261005 ZJH 成对同步：j 从起点走到 4，j > 0 且未启用就跳过；每个 j 所有位置都用 [j, j]，第一次全部成功即停（04-C2）
    if (bSync) {
        const int nStart = (spec.eRule == CandidateRule::ProductFromStart) ? resolveStart(spec, spec.vecPos.front()) : 0;   // 20261005 ZJH 同步模式取首位置的
        pOut->bSearchOk = false;   // 20261005 ZJH 先当失败
        // 20261031 ZJH 逐个候补号试
        for (int j = nStart; j < kPosCandidateSlots; ++j) {
            // 20261005 ZJH 未启用的候补跳过（模板 0 恒参与）
            if (j > 0 && !ts.arrCandidateValid[static_cast<std::size_t>(j)]) {
                continue;
            }
            const std::vector<std::pair<int, int>> vecRanges(nCount, {j, j});   // 20261005 ZJH 全部位置同一个模板号
            bool bAllOk = false;   // 20261005 ZJH 这一组全成功
            // 20261005 ZJH 采图失败：整次失败（偏离：BV 同一幅图重搜，Quartz 每个模板号重拍一帧）
            if (!searchOnce(spec, vecRanges, mapGamma, &pOut->results, &bAllOk)) {
                return false;            // 20261031 ZJH 采图失败
            }
            pOut->bSearched = true;      // 20261005 ZJH 搜过
            pOut->bSearchOk = bAllOk;    // 20261005 ZJH 这一组的结果
            // 20261005 ZJH 全成功：停
            if (bAllOk) {
                break;
            }
        }
        // 20261029 ZJH 全仓审核 A1-1（S5）：起点越过全部已启用模板（起点 ≥ 1 而它及之后都没启用）时每个 j 都被跳过、一次没搜，结果表是空的。
        // 这不是「搜过没找到」：记 2032 点名起点与启用表（指令开头已清成 Ok，不记的话现场看不出原因）；bSearched 留假，调用方据此不进手动选点
        if (!pOut->bSearched) {
            QStringList lstEnabled;   // 20261029 ZJH 已启用的候补号（1 起，与 PLC 的 P2 同口径）
            // 20261029 ZJH 逐个候补看启用位（模板 0 恒参与）
            for (int j = 0; j < kPosCandidateSlots; ++j) {
                // 20261029 ZJH 启用的才列
                if (j == 0 || ts.arrCandidateValid[static_cast<std::size_t>(j)]) {
                    // 20261031 ZJH 收进启用的候补号
                    lstEnabled << QString::number(j + 1);
                }
            }
            const QVector<int> vecPos(spec.vecPos.begin(), spec.vecPos.end());   // 20261029 ZJH 这次要拍的位置（点名进报警）
            // 20261031 ZJH 记 2032：点名起点与已启用候补
            setError(AlignErrCode::SearchToolSearchFailed, vecPos,
                     QCoreApplication::translate("AlignEngine", "成对同步的起始候补 %1 及之后没有启用的模板（已启用：%2），一次也没搜")
                         .arg(nStart + 1)
                         .arg(lstEnabled.join(QStringLiteral(", "))));
        }
        return true;   // 20261005 ZJH 采图都成功（一个模板都没启用时 bSearched 为假、bSearchOk 为假）
    }
    // 20261005 ZJH 不同步：每位置 [S, 4]（FTGT 类 S = 0），一次搜完，线程层在区间里逐个试
    std::vector<std::pair<int, int>> vecRanges;   // 20261005 ZJH 每位置的区间
    for (int p : spec.vecPos) {                   // 20261031 ZJH 逐个位置定区间
        const int nStart = (spec.eRule == CandidateRule::ProductFromStart) ? resolveStart(spec, p) : 0;   // 20261005 ZJH 起点
        vecRanges.emplace_back(nStart, kPosCandidateSlots - 1);   // 20261005 ZJH [S, 4]
    }
    bool bAllOk = false;   // 20261005 ZJH 全成功
    // 20261005 ZJH 采图失败
    if (!searchOnce(spec, vecRanges, mapGamma, &pOut->results, &bAllOk)) {
        return false;           // 20261031 ZJH 采图失败
    }
    pOut->bSearched = true;     // 20261005 ZJH 搜过
    pOut->bSearchOk = bAllOk;   // 20261005 ZJH 结果
    return true;                // 20261005 ZJH 采图成功
}

// 20261031 ZJH 拍照族的完整流程：预检、切曝光、取轴、写轴位槽、延时、采图搜索、重试、手动选点
AlignEngine::SnapOutcome AlignEngine::captureAndSearch(const SnapSpec& spec) {
    SnapOutcome out;   // 20261005 ZJH 结局
    // 20261005 ZJH ① 预检（失败已记错误码）
    if (!precheckSnap(spec)) {
        return out;           // 20261031 ZJH 预检失败
    }
    out.bPrecheckOk = true;   // 20261005 ZJH 通过
    // 20261005 ZJH ② 切曝光：只在系统选项 EnableSearchShutter 打开时（S-RT-05）。20261006 ZJH P2-2b 评审 m4：FGOW 一律不切
    QHash<int, double> mapGamma;   // 20261005 ZJH 各位置这一轮的软件 Gamma
    m_setDropFrame.clear();        // 20261005 ZJH 上一条指令没用掉的不留
    if (m_ws.options.bSearchShutter && spec.bSwitchExposure) {  // 20261031 ZJH 开着切曝光且本指令要切
        QSet<int> setSwitched;                           // 20261005 ZJH 真切成功的位置
        switchExposure(spec, &setSwitched);              // 20261005 ZJH 切（20261006 ZJH P2-2b：Gamma 记进 m_mapStickyGamma）
        // 20261005 ZJH QZ-23 选项（缺省关 = 同 BV 不丢帧）
        if (m_opts.bDropFrameAfterExposureSwitch) {
            m_setDropFrame = setSwitched;                // 20261031 ZJH 刚切过的位置先丢一帧
        }
    }
    // 20261006 ZJH P2-2b：这一轮各位置的软件 Gamma = 图像变换器当前的状态（刚切过的，或之前切曝光 / FSPE 留下的）
    for (int p : spec.vecPos) {
        if (m_mapStickyGamma.contains(p)) {  // 20261031 ZJH 该位置有保持的 Gamma
            mapGamma.insert(p, m_mapStickyGamma.value(p));  // 20261031 ZJH 这一轮带上它
        }
    }
    // 20261005 ZJH ③ 取轴位（目标三档 / 对象六档）。20261006 ZJH P2-2b：FGAP / FGTC 不读轴、不写轴位槽（03 §2.11 / §2.30）
    Axis3 axis;   // 20261005 ZJH 拍照时的平台轴位
    const bool bAxis = !spec.bReadAxis || ((spec.eSide == MarkSide::Target) ? targetAxis(spec, &axis) : objectAxis(spec, &axis));  // 20261031 ZJH 不读轴的指令直接算取到，否则按侧取轴位
    // 20261005 ZJH 取不到：BV 报「获取平台当前轴位失败」并回失败
    if (!bAxis) {
        return out;       // 20261031 ZJH 取不到轴位
    }
    out.bAxisOk = true;   // 20261005 ZJH 取到
    out.axis = axis;      // 20261005 ZJH 记下
    // 20261005 ZJH ④ 写轴位槽：目标侧每个位置都写；对象侧对位用的每轮都写、Temp 槽只在非自动或第 1 轮写（VA.cpp:20419-20437）
    for (int p : spec.vecPos) {
        // 20261006 ZJH P2-2b 不读轴的指令：轴位槽不动
        if (!spec.bReadAxis) {
            break;
        }
        if (spec.eSide == MarkSide::Target) {            // 20261031 ZJH 目标侧
            m_search.vecTarget[p].axisPlatform = axis;   // 20261005 ZJH 目标轴位槽
            m_vecTargetAxisKnown[p] = true;              // 20261005 ZJH 有值了
        } else {  // 20261031 ZJH 对象侧
            m_vecObjectAxisAlign[p] = axis;              // 20261005 ZJH 交给对位库的
            // 20261005 ZJH Temp 槽
            if (objectPersistAllowed()) {
                m_search.vecObject[p].axisPlatform = axis;  // 20261031 ZJH 写 Temp 槽轴位
                m_vecObjectAxisKnown[p] = true;             // 20261031 ZJH Temp 槽有值了
            }
        }
    }
    // 20261006 ZJH P2-2a：轴位同步写当前扩展槽（SetTemp*PlatformAxisPos_MultiEx）与多目标槽（SetTempMutiTargetPlatformPos，只目标侧）
    if (spec.bReadAxis) {
        syncExAxis(spec, axis);  // 20261031 ZJH 同步扩展槽与多目标槽
    }
    // 20261005 ZJH ⑤ 延时：在读轴之后、采图之前（S-SNP-03）；分片睡，停止即打断
    const int nDelay = (spec.eSide == MarkSide::Target) ? m_prodCmd.nTargetSearchDelayMs : objectDelayMs();
    if (!sleepSliced(nDelay)) {                  // 20261031 ZJH 等待中被停止
        setError(AlignErrCode::EngineStopped);   // 20261005 ZJH S-RT-02
        return out;  // 20261031 ZJH 回结局，按采图失败处理
    }
    // 20261005 ZJH ⑥ 采图 + 按候补规则搜索
    if (!searchWithRule(spec, mapGamma, &out)) {
        return out;   // 20261005 ZJH 采图失败（错误码已记）
    }
    out.bSnapOk = true;   // 20261005 ZJH 采图成功
    // 20261005 ZJH ⑦ 重试：SearchTimes 开时最多再试 n 次，每次重新采图 + 同规则重搜（S-SNP-05）
    // 20261029 ZJH 审核 P3b2：只对「搜了没找到」重试。一次没搜（bSearched 假：成对同步起点越过全部已启用模板，2032 已记）时
    // 同样的规格每轮还是一次没搜——原来照样跑满 n 轮（一帧不采、2032 记 n 遍），开着重拍前的延时（FGTC 目标延时、延时 2）还白等 n 轮
    if (out.bSearched && !out.bSearchOk && m_ws.options.bSearchRetry) {
        for (int k = 0; k < m_ws.options.nSearchTimes; ++k) {  // 20261031 ZJH 最多再试 n 次
            // 20261005 ZJH 单位置 FCNT：重采前再等延时 2（VA.cpp:27310-27313，启用延时 2 时）。
            // 20261006 ZJH P2-2b：FGAP / FGOW 同样（26561-26564、64920-64923：开着延时 2 才等）
            if ((spec.bRetryDelay2 || spec.bRetryObjectDelay2) && m_prodCmd.bObjectSearchDelay2Enable &&
                !sleepSliced(m_prodCmd.nObjectSearchDelay2Ms)) {
                setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 记停止
                out.bSnapOk = false;   // 20261005 ZJH 当采图失败处理（不回成功）
                return out;            // 20261031 ZJH 结束
            }
            // 20261006 ZJH P2-2b FGTC：重采前再等目标延时（17470 起每次重拍先 Sleep(nDelayTime)）
            if (spec.bRetryTargetDelay && !sleepSliced(m_prodCmd.nTargetSearchDelayMs)) {
                setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 记停止
                out.bSnapOk = false;   // 20261006 ZJH 当采图失败处理
                return out;            // 20261031 ZJH 结束
            }
            // 20261005 ZJH 重拍失败：整次按采图失败
            if (!searchWithRule(spec, mapGamma, &out)) {
                out.bSnapOk = false;  // 20261031 ZJH 重拍失败
                return out;           // 20261031 ZJH 结束
            }
            // 20261005 ZJH 成功即停
            if (out.bSearchOk) {
                break;
            }
        }
    }
    // 20261006 ZJH P2-2b ⑧ 手动选点（03 §1.5 第 8 步、04 §4.6）：重试之后仍失败、对应侧开了手动选点时，逐个请界面选点；选成按成功处理。
    // 20261029 ZJH 全仓审核 A1-1（S5）：一次没搜（bSearched 假：成对同步起点越过全部已启用模板）时没有失败的帧可选，不进手动选点（错误码已记）
    if (out.bSnapOk && out.bSearched && !out.bSearchOk && spec.bManualPick) {
        const bool bEnabled = (spec.eSide == MarkSide::Target) ? m_ws.options.bManualAfTarSearchFail : m_ws.options.bManualAfObjSearchFail;   // 20261006 ZJH 该侧开关
        // 20261006 ZJH 开着才弹
        if (bEnabled) {
            out.bSearchOk = manualPickFailed(spec, &out);  // 20261031 ZJH 选成按成功处理
        }
    }
    return out;   // 20261005 ZJH 结局（成功时清掉中途记下的 2032 由调用方做）
}

// ============================================================================
// 20261005 ZJH 采图失败的归类（拍照族与标定走位共用）
// ============================================================================
// 20261031 ZJH 采图失败时按各位置结局归类记最严重的错误码
void AlignEngine::noteSnapFailure(const QVector<PosResult>& vecRes, const QString& strErr) {
    // 20261005 ZJH 停止运行打断（S-RT-02）
    if (stopRequested()) {
        setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 记停止运行
        return;                // 20261031 ZJH 结束
    }
    // 20261005 ZJH 按结局归类：掉线 3002 > 超时 3001（列出未到图位置）> 没在采集 3000 > 其它 3003
    QVector<int> vecOffline;   // 20261005 ZJH 掉线的位置
    QVector<int> vecTimeout;   // 20261005 ZJH 超时的位置
    QVector<int> vecNotReady;  // 20261005 ZJH 没在采集的位置
    QVector<int> vecOther;     // 20261005 ZJH 其它
    // 20261005 ZJH 逐位置看结局
    for (const PosResult& r : vecRes) {
        // 20261031 ZJH 按该位置的采图结局分组
        switch (r.eSnap) {
            case PosSnapStatus::Ok:       break;                              // 20261005 ZJH 这一位置拿到了
            case PosSnapStatus::Offline:  vecOffline << r.nPosition; break;   // 20261005 ZJH 掉线
            case PosSnapStatus::Timeout:  vecTimeout << r.nPosition; break;   // 20261005 ZJH 超时
            case PosSnapStatus::NotReady: vecNotReady << r.nPosition; break;  // 20261005 ZJH 没在采集
            case PosSnapStatus::Aborted:  vecOther << r.nPosition; break;     // 20261005 ZJH 被打断（工位重装等）
            case PosSnapStatus::Rejected: vecOther << r.nPosition; break;     // 20261005 ZJH 端口拒绝
        }
    }
    // 20261005 ZJH 记最严重的一类
    if (!vecOffline.isEmpty()) {
        setError(AlignErrCode::CameraOffline, vecOffline, strErr);       // 20261031 ZJH 记掉线
    } else if (!vecTimeout.isEmpty()) {  // 20261031 ZJH 次严重：超时
        setError(AlignErrCode::CameraGrabTimeOut, vecTimeout, strErr);   // 20261005 ZJH 3001 并列出未到图位置
    } else if (!vecNotReady.isEmpty()) {  // 20261031 ZJH 再次：没在采集
        setError(AlignErrCode::CameraNotGrab, vecNotReady, strErr);      // 20261031 ZJH 记相机没在采集
    } else {  // 20261031 ZJH 其它
        setError(AlignErrCode::CameraGrabFailed, vecOther, strErr);      // 20261031 ZJH 记采图失败
    }
}

// ============================================================================
// 20261005 ZJH FTGT / FTGC / FOBJ / FOBC：公共流程
// ============================================================================
// 20261031 ZJH FTGT、FTGC、FOBJ、FOBC 的公共流程：解码参数、拍照定位、写多目标槽、落盘、复核、回复或拍完即对位
void AlignEngine::snapCommand(const BvCommand& cmd, MarkSide eSide, bool bCandidate) {
    const BvCmd eCmd = cmd.eCmd;   // 20261005 ZJH 指令
    // 20261006 ZJH P2-2a 多目标号（分发器）：开着多目标时 FTGT 取 nP2−1、FTGC 取 nP3−1，越出 [0,8) 归 0（VA.cpp:1914-1958 / 2253-2302）
    if (eSide == MarkSide::Target && m_ws.options.bEnableMultiTarget) {
        m_nMultiTargetIndex = bvClampMultiTarget(bvParamIndex(bCandidate ? cmd.anP[2] : cmd.anP[1]));  // 20261031 ZJH 取并钳位多目标号
    }
    // 20261005 ZJH 入口预检：品种可用（BV 入口 CheckSysParamIsSafe + CheckProductIsSafe，失败回复失败；旗不动）
    if (!productAvailable(nullptr)) {
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束
    }
    // 20261006 ZJH P2-2a 目标侧扩展号（执行体，VA.cpp:14077-14093 / 15988-16008）：开着多标定扩展且 TargetSearchExProduct 时，扩展号必须在
    // [0, 扩展数 + 1]（BV 多放了一个，交给对位工具时再越界归 0），否则回失败。扩展号来源（寄存器协议）：FTGT 取 nP3−1；FTGC 只在
    // ExProtocolType = 1（Reserved1）时取 nP4−1，否则是 −1——PLC 写 0 或 FTGC 没配 Reserved1 时都会回失败（照抄）
    if (eSide == MarkSide::Target && extensionEnabled() && m_ws.options.bTargetSearchExProduct) {
        int nExArg = -1;   // 20261006 ZJH 分发器给执行体的扩展号（缺省 −1）
        // 20261006 ZJH FTGT：nP3−1
        if (!bCandidate) {
            nExArg = bvParamIndex(cmd.anP[2]);   // 20261031 ZJH FTGT 取 nP3 减 1
        } else if (m_ws.comm.nExProtocolType == 1) {  // 20261031 ZJH FTGC 且配了 Reserved1
            nExArg = bvParamIndex(cmd.anP[3]);   // 20261006 ZJH FTGC：nP4−1（要 Reserved1）
        }
        // 20261006 ZJH 越界：eCmdParamIsError「扩展号超出扩展数」，回失败
        if (nExArg < 0 || nExArg > m_ws.nCalibExtensionNum + 1) {
            // 20261031 ZJH 记参数错误
            setError(AlignErrCode::CmdParamIsError, {},
                     QCoreApplication::translate("AlignEngine", "扩展号 %1 超出扩展数 %2").arg(nExArg + 1).arg(m_ws.nCalibExtensionNum));
            replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束
        }
        m_nExProductIndex = clampExIndex(nExArg);   // 20261006 ZJH SetAlignExProductIndex（= 扩展数 + 1 时归 0）
    }
    BvPositionOptions po;              // 20261005 ZJH 位置码展开选项
    po.nPositionNum = positionNum();   // 20261005 ZJH N
    // 20261006 ZJH P2-3 码 11 的虚拟子集（03 §1.4、§1.7；FTGT VA:14185-14250、FTGC 16100-16170、FOBJ 20090-20150、FOBC 21570-21640）：
    // 系统总开关开且当前品种该侧开着位置虚拟时，码 11 只拍实拍的两个位置。只有这四条指令看（FCNO / FGTW / FGTP 不看，R-098）；
    // D-152：实拍子集越出位置数时按没开处理（positionVirtualPair 已挡）
    std::array<int, 2> arrPair{};   // 20261006 ZJH 实拍的两个位置（只用来判能不能用）
    po.nTargetVirtualMode = positionVirtualPair(MarkSide::Target, &arrPair) ? positionVirtualMode(MarkSide::Target) : -1;   // 20261006 ZJH 目标模式
    po.nObjectVirtualMode = positionVirtualPair(MarkSide::Object, &arrPair) ? positionVirtualMode(MarkSide::Object) : -1;   // 20261006 ZJH 对象模式
    BvPositionSet set;                 // 20261005 ZJH 展开结果
    // 20261005 ZJH 位置码（S-REG-06）：不支持的码 BV 只设错误码、不回复（X-55【兼】，修正开关打开时回失败）；「已拍好」旗不动
    if (bvDecodePositionCode(eCmd, cmd.anP[0], po, &set) != BvPositionError::Ok) {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
        replyDesignSilence(eCmd, QCoreApplication::translate("AlignEngine", "%1 的位置码 P1 = %2 不支持").arg(QString::fromLatin1(bvCommandName(eCmd))).arg(cmd.anP[0]));
        return;  // 20261031 ZJH 结束
    }
    // 20261005 ZJH 拍完即对位码（S-REG-07）：FTGT / FOBJ 的 P4，FTGC / FOBC 的 P5（单字模式没有 P5，恒不对位）
    const int nAasRaw = bCandidate ? (cmd.nParamCount >= 5 ? cmd.anP[4] : 0) : cmd.anP[3];
    // 20261031 ZJH 解出拍完即对位的类型与参数
    const BvAlignAfterSearch aas = bvDecodeAlignAfterSearch(nAasRaw, m_ws.options.bAlignAfterSearch);
    // 20261005 ZJH 分离时把另一半填成 (0,0,0)+OK，「全部 OK」判定才能通过
    if (eSide == MarkSide::Target) {
        m_nCheckTargetDistanceIndex = set.nDistanceIndex;   // 20261005 ZJH 码 19 / 20 影响填哪一段
        setDefaultTargetSlots();  // 20261031 ZJH 目标数组前半（对象那一半）按码填零点加 OK
    } else {                      // 20261031 ZJH 对象侧
        m_nCheckObjectDistanceIndex = set.nDistanceIndex;   // 20261006 ZJH P2-2b FOBJ 码 19 / 20 的局部尺寸复核（FOBC 不置，解码器已给 0）
        setDefaultObjectSlots();  // 20261031 ZJH 对象侧填后半缺省
    }
    SnapSpec spec;                                        // 20261005 ZJH 拍照规格
    spec.eCmd = eCmd;                                     // 20261005 ZJH 指令
    spec.eSide = eSide;                                   // 20261005 ZJH 侧
    spec.vecPos = set.vecPos;                             // 20261005 ZJH 位置
    spec.eRule = bCandidate ? CandidateRule::ProductFromStart : CandidateRule::SystemAndProduct;   // 20261005 ZJH 候补规则
    spec.nStartRaw = bCandidate ? bvParamIndex(cmd.anP[1]) : 0;                                     // 20261005 ZJH 起始候补原值 P2−1
    spec.start = bCandidate ? bvDecodeCandidateStart(cmd.anP[1]) : BvCandidateStart();               // 20261005 ZJH 规则 S
    spec.bExposureWithStart = bCandidate;                 // 20261005 ZJH 候补指令切曝光带起始候补
    spec.bCheckTargetTool = (eSide == MarkSide::Target);  // 20261005 ZJH 查该侧模板
    spec.bWriteExSlots = true;                            // 20261006 ZJH P2-2a FTGT / FTGC / FOBJ / FOBC 写扩展槽
    const SnapOutcome out = captureAndSearch(spec);       // 20261005 ZJH 拍照 + 定位
    // 20261006 ZJH P2-2b：距离索引留到指令结束再清（executeCommand 收尾，03 §3.1）——尺寸复核的局部检查还要用它
    // 20261006 ZJH P2-2a 多目标槽（S-SNP-13）：结果写进工作槽之后，第 k 槽 = 工作槽目标整份拷贝；OK = 这次全部定位成功
    //（BV FTGT 失败时反把 OK 置真，X-31【修】为置假，与 FTGC 一致）。采图前就失败的不动（BV 在写结果之前返回）
    if (eSide == MarkSide::Target && m_ws.options.bEnableMultiTarget && out.bPrecheckOk && out.bAxisOk && out.bSnapOk) {
        ensureP2Slots();  // 20261031 ZJH 补齐多目标槽
        AlignSearchMultiTarget& mt = m_vecMultiTarget[m_nMultiTargetIndex];   // 20261006 ZJH 当前多目标槽
        // 20261006 ZJH 逐位置拷（槽数与工作槽相同，ensureP2Slots 保证）
        for (int p = 0; p < m_search.vecTarget.size() && p < mt.vecTarget.size(); ++p) {
            const Axis3 axisKeep = mt.vecTarget[p].axisPlatform;   // 20261006 ZJH 槽自己的轴位（拍照时已同步写过）
            mt.vecTarget[p] = m_search.vecTarget[p];               // 20261006 ZJH 像点、OK、模板号
            mt.vecTarget[p].axisPlatform = axisKeep;               // 20261006 ZJH 轴位保留槽里的
        }
        mt.bOk = out.bSearchOk;   // 20261006 ZJH m_vbMutiTargetMarkOK[k]
    }
    // 20261005 ZJH 预检 / 取轴 / 采图失败：BV 在写结果槽之前返回——不落盘，回失败，「已拍好」= 假
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        setSideSucceed(eSide, false);  // 20261031 ZJH 已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 结束
    }
    // 20261005 ZJH 落盘（S-SNP-10）：目标侧成败都存（SaveTargetPosInfo）；对象侧只在非自动或第 1 轮
    persistSearch(eSide == MarkSide::Target, eSide == MarkSide::Object && objectPersistAllowed());
    // 20261005 ZJH 定位失败：失败结果已写进槽并落盘（S-SNP-06），回失败
    if (!out.bSearchOk) {
        setSideSucceed(eSide, false);  // 20261031 ZJH 已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                       // 20261031 ZJH 结束
    }
    setError(AlignErrCode::Ok);       // 20261005 ZJH 成功：清掉同步 / 重试途中记下的 2032
    // 20261006 ZJH P2-2b 尺寸复核（S-IN-04、S-SNP-12）：存完结果之后、回复之前；不过回失败、「已拍好」= 假（FTGT 距离 NG 无条件回失败）
    if (!snapSizeChecks(spec)) {
        setSideSucceed(eSide, false);  // 20261031 ZJH 已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                       // 20261031 ZJH 结束
    }
    setSideSucceed(eSide, true);      // 20261005 ZJH 已拍好（S-SNP-07）
    // 20261005 ZJH 拍完即对位：由它负责回复（返回值赋给「已拍好」旗）
    if (aas.eType != BvAlignAfterSearchType::None) {
        setSideSucceed(eSide, executeAlignAfterSearch(eCmd, aas));  // 20261031 ZJH 拍完即对位，结果赋给已拍好旗
        return;  // 20261031 ZJH 回复已由对位负责
    }
    replyResult(eCmd, BvResultKind::Ok);   // 20261005 ZJH 分体 B+52 [码, 0] → 触发；合帧 B+50 [1, 码, 0]（⟨R⟩）
}

// 20261031 ZJH FTGT：按位置码拍目标
void AlignEngine::cmdFtgt(const BvCommand& cmd) {
    // 20261005 ZJH FTGT（20/6）：P1 位置码、P2 多目标号（P2 期）、P3 扩展号（P2 期）、P4 拍完即对位；回复发往收到指令的口（X-21【修】：
    // Quartz 每个引擎只有一个口，BV 形参错位让回复恒发口 0 的问题不存在）
    // 20261031 ZJH 目标侧、不走候补起点
    snapCommand(cmd, MarkSide::Target, false);
}

// 20261031 ZJH FTGC：按位置码与起始候补拍目标
void AlignEngine::cmdFtgc(const BvCommand& cmd) {
    // 20261005 ZJH FTGC（21/17）：P1 位置码、P2 起始候补、P3 多目标号、P4 扩展号、P5 拍完即对位；寄存器协议不回候补号（C-02）
    snapCommand(cmd, MarkSide::Target, true);  // 20261031 ZJH 目标侧、带起始候补
}

// 20261031 ZJH FOBJ：按位置码拍对象，可带扩展号
void AlignEngine::cmdFobj(const BvCommand& cmd) {
    // 20261005 ZJH FOBJ（25/7）：P1 位置码、P2 已无作用、P3 扩展号、P4 拍完即对位；不做角度检查
    m_nExProductIndex = 0;   // 20261005 ZJH 分发器先 SetAlignExProductIndex(0)
    // 20261006 ZJH P2-2a：开着多扩展且 ObjectSearchExProduct 时，nP3−1 ∈ [0, 扩展数 + 1] 才设成它（再交对位工具越界归 0），否则仍是 0（VA.cpp:2692-2710）
    if (extensionEnabled() && m_ws.options.bObjectSearchExProduct) {
        const int nEx = bvParamIndex(cmd.anP[2]);   // 20261006 ZJH nP3−1
        // 20261006 ZJH 合法才设
        if (nEx >= 0 && nEx <= m_ws.nCalibExtensionNum + 1) {
            m_nExProductIndex = clampExIndex(nEx);  // 20261031 ZJH 设成钳位后的扩展号
        }
    }
    snapCommand(cmd, MarkSide::Object, false);      // 20261031 ZJH 对象侧、不带候补
}

// 20261031 ZJH FOBC：按位置码与起始候补拍对象，可带扩展号
void AlignEngine::cmdFobc(const BvCommand& cmd) {
    // 20261005 ZJH FOBC（26/18）：P1 位置码、P2 起始候补、P3 / P4 同 FTGC、P5 拍完即对位
    m_nExProductIndex = 0;   // 20261006 ZJH P2-2a 分发器先 SetAlignExProductIndex(0)（VA.cpp:2792）
    // 20261006 ZJH P2-2a：开着多扩展且 ObjectSearchExProduct 时取 nP4−1（寄存器协议不要 Reserved1，与 FTGC 不同），合法才设
    if (extensionEnabled() && m_ws.options.bObjectSearchExProduct) {
        const int nEx = bvParamIndex(cmd.anP[3]);   // 20261006 ZJH nP4−1
        // 20261006 ZJH 合法才设
        if (nEx >= 0 && nEx <= m_ws.nCalibExtensionNum + 1) {
            m_nExProductIndex = clampExIndex(nEx);  // 20261031 ZJH 设成钳位后的扩展号
        }
    }
    snapCommand(cmd, MarkSide::Object, true);       // 20261031 ZJH 对象侧、带起始候补
}

// ============================================================================
// 20261005 ZJH FCNT（51/15）对象拍照，目标设为图像中心（03 §2.23、S-SNP-08）
// ============================================================================
// 20261031 ZJH FCNT：拍对象，目标设为图像中心十字
void AlignEngine::cmdFcnt(const BvCommand& cmd) {
    m_bAutoAlign = true;   // 20261005 ZJH 分发器置「自动对位中」（BV 不复位，X-35；Quartz 在顶层指令结束统一复位，轮次仍是 1，故不影响本条）
    // 20261005 ZJH 入口预检：品种可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FCNT, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束
    }
    const int nN = positionNum();                    // 20261005 ZJH 位置数
    const int nCode = bvParamIndex(cmd.anP[0]);      // 20261005 ZJH 码 = P1−1
    enum class Variant { Single, All, Set };         // 20261005 ZJH 三种实现：单位置 / 全部位置 / 集合
    Variant eVariant = Variant::Single;              // 20261005 ZJH 用哪一种
    std::vector<int> vecPos;                         // 20261005 ZJH 要拍的位置
    // 20261005 ZJH 码：0–3 单位置；4 全部；11 前半；≥256 掩码；其它什么也不做、不回复（BV 返回旧旗）
    if (nCode >= 0 && nCode <= 3) {
        eVariant = Variant::Single;                  // 20261031 ZJH 单位置
        vecPos.push_back(nCode);                     // 20261031 ZJH 拍这一个位置
    } else if (nCode == 4) {  // 20261031 ZJH 码 4：全部位置
        eVariant = Variant::All;                     // 20261031 ZJH 全部版
        for (int p = 0; p < nN; ++p) vecPos.push_back(p);  // 20261031 ZJH 全部位置都拍
    } else if (nCode == 11) {                        // 20261031 ZJH 码 11：前半
        eVariant = Variant::Set;                     // 20261031 ZJH 集合版
        for (int p = 0; p < nN / 2; ++p) vecPos.push_back(p);  // 20261031 ZJH 拍前半位置
    } else if (nCode >= kBvPositionMaskBase) {                 // 20261031 ZJH 码 256 起：位置掩码
        eVariant = Variant::Set;                     // 20261031 ZJH 集合版
        const int nMask = nCode - (kBvPositionMaskBase - 1);   // 20261005 ZJH m = 码 − 255
        for (int p = 0; p < nN; ++p) {               // 20261031 ZJH 逐位看掩码
            if ((nMask & (1 << p)) != 0) vecPos.push_back(p);   // 20261005 ZJH 第 p 位为 1 就拍位置 p
        }
    } else {  // 20261031 ZJH 其它码
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
        replyDesignSilence(BvCmd::FCNT, QCoreApplication::translate("AlignEngine", "FCNT 的位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        return;  // 20261031 ZJH 结束
    }
    // 20261005 ZJH 入口：两侧缺省填充（VA.cpp:26905-26906）
    setDefaultObjectSlots();
    setDefaultTargetSlots();  // 20261031 ZJH 目标侧缺省填充
    const bool bSeparate = m_ws.bTargetObjectSeparate;   // 20261005 ZJH 分离
    // 20261005 ZJH 单位置与集合版：分离时目标槽用 p + N/2，越界报参数错误（VA.cpp:27200-27207）
    if (eVariant != Variant::All && bSeparate) {
        for (int p : vecPos) {              // 20261031 ZJH 逐个位置查目标槽
            if (p + nN / 2 >= nN) {         // 20261031 ZJH 目标槽越界
                // 20261031 ZJH 记参数错误
                setError(AlignErrCode::CmdParamIsError, {p}, QCoreApplication::translate("AlignEngine", "分离时目标位置超出范围"));
                m_bObjectSucceed = false;   // 20261005 ZJH 返回值赋给两个旗
                m_bTargetSucceed = false;   // 20261031 ZJH 目标旗同为假
                replyResult(BvCmd::FCNT, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;                     // 20261031 ZJH 结束
            }
        }
    }
    SnapSpec spec;                                                  // 20261005 ZJH 拍照规格
    spec.eCmd = BvCmd::FCNT;                                        // 20261005 ZJH 指令
    spec.eSide = MarkSide::Object;                                  // 20261005 ZJH 拍对象
    spec.vecPos = vecPos;                                           // 20261005 ZJH 位置
    spec.eRule = (eVariant == Variant::Single) ? CandidateRule::Fixed0 : CandidateRule::SystemAndProduct;   // 20261005 ZJH 单位置只搜模板 0
    spec.bRetryDelay2 = (eVariant == Variant::Single);              // 20261005 ZJH 单位置重采前等延时 2
    spec.eObjectCache = (eVariant == Variant::All) ? ObjectAxisCache::PositionZeroFullN : ObjectAxisCache::FirstPosition;   // 20261005 ZJH 位置一致取哪个缓存
    spec.bCheckTargetTool = false;                                  // 20261005 ZJH 查对象工具
    const SnapOutcome out = captureAndSearch(spec);                 // 20261005 ZJH 拍照 + 定位
    // 20261005 ZJH 预检 / 取轴 / 采图失败：回失败，两个旗都为假
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        m_bObjectSucceed = false;  // 20261031 ZJH 对象旗置假
        m_bTargetSucceed = false;  // 20261031 ZJH 目标旗置假
        replyResult(BvCmd::FCNT, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                    // 20261031 ZJH 结束
    }
    // 20261005 ZJH 目标轴位槽：全部版写同号的每个位置；单位置与集合版写 p + N/2（分离）或 p
    for (int p : vecPos) {
        const int t = (eVariant == Variant::All || !bSeparate) ? p : p + nN / 2;   // 20261005 ZJH 目标槽
        m_search.vecTarget[t].axisPlatform = out.axis;   // 20261005 ZJH 写
        m_vecTargetAxisKnown[t] = true;                  // 20261005 ZJH 有值了
    }
    // 20261005 ZJH 定位失败：回失败、不落盘（BV 在写结果之前返回）
    if (!out.bSearchOk) {
        m_bObjectSucceed = false;  // 20261031 ZJH 对象旗置假
        m_bTargetSucceed = false;  // 20261031 ZJH 目标旗置假
        replyResult(BvCmd::FCNT, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                    // 20261031 ZJH 结束
    }
    // 20261006 ZJH P2-2b 对象距离复核：全部位置版无条件（VA.cpp:28455，不看 CheckModeWhenAlign）；单位置版不查。
    // 20261006 ZJH 评审 M2：集合版同样无条件（VA:29368 直接 CheckObjectDistance，不看 ExeObjectCheckModeWhenAlign；修前按「看开关」推断）
    const bool bCheck = (eVariant == Variant::All) || (eVariant == Variant::Set);
    if (bCheck && !checkSizeDistance(MarkSide::Object, workingInput())) {  // 20261031 ZJH 复核不过
        m_bObjectSucceed = false;  // 20261031 ZJH 对象旗置假
        m_bTargetSucceed = false;  // 20261031 ZJH 目标旗置假
        replyResult(BvCmd::FCNT, BvResultKind::Fail);                      // 20261031 ZJH 回失败
        return;                    // 20261031 ZJH 结束
    }
    // 20261005 ZJH 目标十字（S-SNP-08）：坐标是图像宽高的整除（LONG / 2）
    for (std::size_t i = 0; i < vecPos.size(); ++i) {
        const int p = vecPos[i];                                                   // 20261005 ZJH 对象位置
        const PosResult& r = out.results[static_cast<qsizetype>(i)];              // 20261005 ZJH 该位置的结果（带图像尺寸）
        int t = p;                                                                 // 20261005 ZJH 目标槽
        int nW = r.nImageWidth;                                                    // 20261005 ZJH 宽
        int nH = r.nImageHeight;                                                   // 20261005 ZJH 高
        double dX = 0.0;                                                           // 20261005 ZJH 十字 x
        // 20261005 ZJH 全部版：N==2 且单相机时人为造一条水平基线——位置 0 = (W/2, H/2)，位置 1 = (W, H/2)（VA.cpp:28512-28532）
        if (eVariant == Variant::All) {
            dX = (nN == 2 && m_ws.nCameraNum == 1 && i == 1) ? static_cast<double>(nW) : static_cast<double>(nW / 2);  // 20261031 ZJH 两位置单相机时第二个位置取图宽，其余取半宽
        } else {  // 20261031 ZJH 单位置与集合版
            // 20261005 ZJH 单位置与集合版：分离时取目标相机（p + N/2）的图像中心；那个位置这次没拍，问端口要尺寸
            if (bSeparate) {
                t = p + nN / 2;   // 20261031 ZJH 目标槽换成后半对应位置
                QString strErr;   // 20261005 ZJH 端口给不出时的原因（给不出就用本次对象图的尺寸）
                int nTW = 0;      // 20261005 ZJH 目标相机宽
                int nTH = 0;      // 20261005 ZJH 目标相机高
                if (m_pPort->imageSize(positionStation(t), &nTW, &nTH, m_bStop, &strErr) && nTW > 0 && nTH > 0) {   // 20261006 ZJH 带停止标志（评审 F1）
                    nW = nTW;     // 20261031 ZJH 用目标相机宽
                    nH = nTH;     // 20261031 ZJH 用目标相机高
                }
            }
            dX = static_cast<double>(nW / 2);                // 20261031 ZJH 十字 x 取半宽
        }
        AlignSearchSlot& slot = m_search.vecTarget[t];       // 20261005 ZJH 目标槽
        slot.bValid = true;                                  // 20261005 ZJH OK
        slot.coord = CoordPos();                             // 20261005 ZJH 辅助点清零
        slot.coord.vPos = Vec2{dX, static_cast<double>(nH / 2)};   // 20261005 ZJH (x, ⌊H/2⌋)
        slot.coord.dAngle = 0.0;                             // 20261005 ZJH 角度 0
    }
    // 20261005 ZJH 落盘：对象按规则、目标总是（VA.cpp:27646-27656）
    persistSearch(true, objectPersistAllowed());             // 20261031 ZJH 目标总存，对象按规则存
    setError(AlignErrCode::Ok);         // 20261005 ZJH 成功
    m_bObjectSucceed = true;            // 20261005 ZJH 两个旗都为真
    m_bTargetSucceed = true;                      // 20261031 ZJH 目标旗置真
    replyResult(BvCmd::FCNT, BvResultKind::Ok);   // 20261005 ZJH 结果块不看合帧开关：B+52 [51, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FCNO（83/83）目标拍照，对象设为图像中心（03 §2.36、S-SNP-08）
// ============================================================================
// 20261031 ZJH FCNO：拍目标，对象设为图像中心
void AlignEngine::cmdFcno(const BvCommand& cmd) {
    // 20261005 ZJH 入口预检：品种可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FCNO, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束
    }
    const int nN = positionNum();                 // 20261005 ZJH 位置数
    const int nCode = bvParamIndex(cmd.anP[0]);   // 20261005 ZJH 码 = P1−1
    bool bSingle = false;                         // 20261005 ZJH 单位置实现
    std::vector<int> vecPos;                      // 20261005 ZJH 要拍的位置
    // 20261005 ZJH 码：0–3 单位置；4 全部；11 后半（注释写前一半、代码取后半）；≥256 掩码；其它不回复
    if (nCode >= 0 && nCode <= 3) {
        bSingle = true;  // 20261031 ZJH 单位置
        vecPos.push_back(nCode);  // 20261031 ZJH 拍这一个位置
    } else if (nCode == 4) {      // 20261031 ZJH 码 4：全部位置
        for (int p = 0; p < nN; ++p) vecPos.push_back(p);  // 20261031 ZJH 全部位置都拍
    } else if (nCode == 11) {     // 20261031 ZJH 码 11：后半
        for (int p = nN / 2; p < nN; ++p) vecPos.push_back(p);  // 20261031 ZJH 拍后半位置
    } else if (nCode >= kBvPositionMaskBase) {                 // 20261031 ZJH 码 256 起：位置掩码
        const int nMask = nCode - (kBvPositionMaskBase - 1);   // 20261005 ZJH m = 码 − 255
        for (int p = 0; p < nN; ++p) {  // 20261031 ZJH 逐位看掩码
            if ((nMask & (1 << p)) != 0) vecPos.push_back(p);   // 20261005 ZJH 第 p 位为 1 就拍位置 p
        }
    } else {  // 20261031 ZJH 其它码
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
        replyDesignSilence(BvCmd::FCNO, QCoreApplication::translate("AlignEngine", "FCNO 的位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        return;  // 20261031 ZJH 结束
    }
    // 20261005 ZJH 入口：两侧缺省填充（VA.cpp:17986-18053）
    setDefaultObjectSlots();
    setDefaultTargetSlots();  // 20261031 ZJH 目标侧缺省填充
    SnapSpec spec;                                   // 20261005 ZJH 拍照规格
    spec.eCmd = BvCmd::FCNO;                         // 20261005 ZJH 指令
    spec.eSide = MarkSide::Target;                   // 20261005 ZJH 拍目标
    spec.vecPos = vecPos;                            // 20261005 ZJH 位置
    spec.eRule = bSingle ? CandidateRule::SystemAndProductNoSync : CandidateRule::SystemAndProduct;   // 20261005 ZJH 单位置没有同步分支
    spec.bCheckTargetTool = true;                    // 20261005 ZJH 查目标工具（集合版 BV 误查对象工具，已修）
    const SnapOutcome out = captureAndSearch(spec);  // 20261005 ZJH 拍照 + 定位
    // 20261005 ZJH 预检 / 取轴 / 采图 / 定位失败：回失败、不落盘，两个旗都为假
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk || !out.bSearchOk) {
        m_bObjectSucceed = false;                    // 20261031 ZJH 对象旗置假
        m_bTargetSucceed = false;                    // 20261031 ZJH 目标旗置假
        replyResult(BvCmd::FCNO, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                   // 20261031 ZJH 结束
    }
    persistSearch(true, false);   // 20261005 ZJH 目标结果落盘（SaveTargetPosInfo）
    // 20261006 ZJH P2-2b 全部 / 集合版做目标距离与角度复核（VA.cpp:19158-19194、19843-19879），单位置版不查。
    // 20261006 ZJH 评审 M2：不看 ExeTargetCheckModeWhenAlign（BV 两处都直接 CheckTargetDistance / CheckTargetAngle；修前按「看开关」推断）
    if (!bSingle) {
        const AlignInput in = workingInput();   // 20261006 ZJH 对位工具里的目标（刚写过）
        if (!checkSizeDistance(MarkSide::Target, in) || !checkSizeAngle(MarkSide::Target, in)) {  // 20261031 ZJH 距离或角度复核不过
            m_bObjectSucceed = false;           // 20261031 ZJH 对象旗置假
            m_bTargetSucceed = false;           // 20261031 ZJH 目标旗置假
            replyResult(BvCmd::FCNO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束
        }
    }
    // 20261005 ZJH 对象 = 同号位置的图像中心 (⌊W/2⌋, ⌊H/2⌋, 0)、OK（S-SNP-08）
    for (std::size_t i = 0; i < vecPos.size(); ++i) {
        const int p = vecPos[i];                                       // 20261005 ZJH 位置
        const PosResult& r = out.results[static_cast<qsizetype>(i)];  // 20261005 ZJH 该位置的结果（带图像尺寸）
        AlignSearchSlot& slot = m_search.vecObject[p];                 // 20261005 ZJH 对象槽
        slot.bValid = true;                                            // 20261005 ZJH OK
        slot.coord = CoordPos();                                       // 20261005 ZJH 辅助点清零
        slot.coord.vPos = Vec2{static_cast<double>(r.nImageWidth / 2), static_cast<double>(r.nImageHeight / 2)};   // 20261005 ZJH 图像中心
        slot.coord.dAngle = 0.0;                                       // 20261005 ZJH 角度 0
    }
    persistSearch(false, objectPersistAllowed());   // 20261005 ZJH 对象按规则落盘
    setError(AlignErrCode::Ok);                     // 20261005 ZJH 成功
    m_bObjectSucceed = true;                        // 20261005 ZJH 两个旗都为真
    m_bTargetSucceed = true;                        // 20261031 ZJH 目标旗置真
    replyResult(BvCmd::FCNO, BvResultKind::Ok);     // 20261005 ZJH B+52 [83, 0] → 触发
}

}  // namespace quartz::align
