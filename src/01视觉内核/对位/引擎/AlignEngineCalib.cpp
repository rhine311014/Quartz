// 20261005 ZJH BetterVision 对位复刻 P1-4（C 阶段 第 2 条）：标定族指令执行体——FCLB（nMarkType=1 九点 + 求精）与 FCCI。
// 规格：02 §2.3.2（FCLB 状态机）、§2.3.3–§2.3.7（走位、九点 H、旋转中心、求精）、§2.3.12（后处理）、§2.3.13（评价与诊断）；
//       03 §2.4、§2.50；10 章 S-CAL-02、S-CAL-08、S-CAL-10、S-CAL-11、S-CAL-12、S-CMD-10、C-15。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）7721-7992（入口）、7994-8818（单位置标定）、9608-9968（求精）、13762-13875（对象基准位）、
//     62191-62251（FCCI）；vsBaseVisionAlign.cpp（下称 B）37512-37563（自动拷贝）。
//
// FCLB 单位置（S-CAL-02）：校验 → 基准轴位（指令带则用，否则读 B+14）→ 12 个走位逐个 MMVA（载荷 = 走位生成器输出，C-15）
//   → 到位后 Sleep(100) + 标定搜索延时 → 拍标定 Mark（模板区间 [0,0]）→ 九点 H + 旋转中心 → [求精 RefineTime 次：每次 3 个走位，
//   到位后 Sleep(500) + 延时] → 评价与诊断（只提示，QZ-28）→ 采纳 → 后处理（对象基准位、自动拷贝）→ 落盘 → 作废该位置目标 → 回复。
// P1 只做 nMarkType = 1（对象 / 平台标定）；0（目标平面）与 5（全局二维码先算后采）归 P6；同时标定、轴移动验证、二维码标定、畸变校正都归 P6。
//
// 已登记的偏离（差异登记表 P1-4C）：
//   · S-RT-06 标定相机临时切连续采集、结束恢复：Quartz 位置工位由端口按请求软触发取图，不需要切（适配，PLC 不可见）；
//   · 求精走位驱动失败 BV 回两次失败（X-27：内层一次、外层一次），Quartz 只回一次；
//   · 标定落盘失败：BV 不检查 SaveCalibratedInfoToCurProduct、内存里已采纳并回成功；Quartz 原子落盘失败则内存也不采纳、回失败；
//   · nMarkType = 0 / 5：BV 执行目标平面 / 二维码整板，P1 回失败并报「未实现」（9101）。
// 照抄：自动拷贝的源是扩展块首槽（不是刚标定的槽，B:37527-37539）；BV 不检查自动拷贝的结果，Quartz 槽号必然合法、失败不会发生。
#include "AlignEngine.h"
#include "AlignCalib.h"       // 走位生成、九点、求精、评价、后处理
#include "AlignVirtual.h"     // 20261006 ZJH P2-3 positionVirtualCalibCopyDest：标定后的虚拟位置拷贝
#include <QCoreApplication>   // QCoreApplication::translate：报错在产生处翻译
#include <QJsonValue>         // 工位 extra 里的对象基准位键
#include <vector>             // 走位与像点

namespace quartz::align {

namespace {

// 20261005 ZJH 数学库返回状态的名字（英文标识符，只进说明与日志）
const char* calibStatusName(AlignStatus eStatus) {
    switch (eStatus) {                                                   // 20261005 ZJH 枚举全覆盖、不写 default
        case AlignStatus::Ok:              return "Ok";                  // 20261005 ZJH 成功
        case AlignStatus::NotSupported:    return "NotSupported";        // 20261005 ZJH P1 不支持
        case AlignStatus::InvalidArgument: return "InvalidArgument";     // 20261005 ZJH 参数非法
        case AlignStatus::NotEnoughPoints: return "NotEnoughPoints";     // 20261005 ZJH 点数不足
        case AlignStatus::Singular:        return "Singular";            // 20261005 ZJH 奇异
        case AlignStatus::CalibInvalid:    return "CalibInvalid";        // 20261005 ZJH 标定无效
        case AlignStatus::NonFinite:       return "NonFinite";           // 20261005 ZJH 非有限
        case AlignStatus::OutOfRange:      return "OutOfRange";          // 20261005 ZJH 越界
        case AlignStatus::NoSolution:      return "NoSolution";          // 20261011 ZJH Q4 平台正解无实根
        case AlignStatus::Inconsistent:    return "Inconsistent";        // 20261011 ZJH Q4 四轴读数矛盾
    }
    return "?";   // 20261005 ZJH 兜底（已全覆盖）
}

}  // namespace

// ============================================================================
// 20261005 ZJH 走位到位后拍一张标定 Mark
// ============================================================================

bool AlignEngine::calibSnap(int nPos, int k, Vec2* pImg, Vec2* pImageSize) {
    const AlignPositionConfig* pPos = m_ws.position(nPos);   // 20261005 ZJH 位置映射（调用方已校验存在）
    PosRequest req;                                          // 20261005 ZJH 请求
    req.nPosition = nPos;                                    // 20261005 ZJH 位置号
    req.strStation = pPos ? pPos->strStation : QString();    // 20261005 ZJH 工位
    req.strMarkNode = pPos ? pPos->calib.strNode : QString();   // 20261005 ZJH 标定 Mark 节点（eCalibSearch）
    req.nCandStart = 0;                                      // 20261005 ZJH 模板区间 [0,0]（VA.cpp:8432-8433）
    req.nCandEnd = 0;                                        // 20261005 ZJH 同上
    req.nProduct = m_nProduct;                               // 20261006 ZJH P1-7 当前品种（= 标定号同号的品种）：用它自己的标定模板（BV JobCalibs/NNN）
    QVector<PosResult> vecRes;                               // 20261005 ZJH 结果
    QString strErr;                                          // 20261005 ZJH 端口给的原因
    const bool bSnap = m_pPort->snapAndSearch({req}, &vecRes, m_bStop, m_opts.nSnapTimeoutMs, &strErr);   // 20261005 ZJH 采图 + 搜索
    feedWatchdog();                                          // 20261005 ZJH 端口可能阻塞到上限
    // 20261005 ZJH 结果个数不对：端口实现错，按采图失败
    if (vecRes.size() != 1) {
        // 20261031 ZJH 记错误码：采图失败，原因是端口回的结果个数不对
        setError(AlignErrCode::CameraGrabFailed, {nPos}, QCoreApplication::translate("AlignEngine", "位置端口回的结果个数不对"));
        return false;  // 20261031 ZJH 拍照失败
    }
    // 20261006 ZJH P2-2a 评审 m7：拿到帧就记下图像尺寸（BV m_vImageSearch 任何采图都更新，标定走位的拍照也算；定位成不成都记）——
    // 分离工位目标自标定时，目标位置的居中十字靠它生成
    if (vecRes.front().eSnap == PosSnapStatus::Ok) {
        noteImageSize(nPos, vecRes.front().nImageWidth, vecRes.front().nImageHeight);  // 20261031 ZJH 记下该位置的图像宽高
    }
    // 20261005 ZJH 采图失败（IDS_SB_GRAB_FAILED）：按结局归类
    if (!bSnap) {
        noteSnapFailure(vecRes, strErr);   // 20261031 ZJH 按端口给的结局记错误码与原因
        return false;                      // 20261031 ZJH 拍照失败
    }
    const PosResult& r = vecRes.front();   // 20261005 ZJH 唯一的结果
    // 20261006 ZJH P1-7 标定节点报未训练（这个品种的标定模板训不成）：照 BV 报标定模板无效 2015（不是搜索失败）
    if (noteUntrained(vecRes, AlignErrCode::CalibSearchToolInvalid)) {
        return false;                      // 20261031 ZJH 未训练，错误码已记
    }
    // 20261005 ZJH 定位失败：「第 k 个移动 / 旋转位置搜索失败」（IDS_SB_MOVE_ROTATE_POS_SEARCH_FAILED）
    if (!r.bOk) {
        // 20261031 ZJH 记错误码：标定搜索失败，带上第几个走位
        setError(AlignErrCode::CalibSearchErr, {nPos}, QCoreApplication::translate("AlignEngine", "第 %1 个移动 / 旋转位置搜索失败").arg(k));
        return false;  // 20261031 ZJH 定位失败
    }
    *pImg = Vec2{r.dX, r.dY};                                                                       // 20261005 ZJH 像点
    *pImageSize = Vec2{static_cast<double>(r.nImageWidth), static_cast<double>(r.nImageHeight)};   // 20261005 ZJH 图像尺寸（评价第 16 行视野）
    return true;                                                                                    // 20261005 ZJH 拿到
}

// ============================================================================
// 20261005 ZJH FCLB（10/5）标定
// ============================================================================

void AlignEngine::cmdFclb(const BvCommand& cmd) {
    const int nMarkType = cmd.anP[0];                 // 20261005 ZJH P1 = nMarkType，不减 1（0 目标 / 1 对象 / 5 二维码整板）
    const int nCalibPos = bvParamIndex(cmd.anP[1]);   // 20261005 ZJH P2−1 = 标定号（位置 + 扩展 × N）
    const int nN = positionNum();                     // 20261005 ZJH 位置数
    // 20261005 ZJH 前置检查（VA.cpp:7996-8027）：品种 → 相机（X-16 一律查）→ 标定工具（在下面位置校验之后按位置查）
    if (!productAvailable(nullptr) || !camerasReady()) {
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 品种或相机不可用，回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH nMarkType ∉ {0,1,5}：eCmdParamIsError（VA.cpp:8029-8037）
    if ((nMarkType < 0 || nMarkType > 1) && nMarkType != 5) {
        // 20261031 ZJH 记错误码：标定类型不在可选范围
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "标定类型 %1 不支持").arg(nMarkType));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 0 / 5 归 P6（目标平面标定、全局二维码）：回失败、注明未实现（差异登记）
    if (nMarkType != 1) {
        // 20261031 ZJH 记错误码：该标定类型暂未实现
        setError(AlignErrCode::AlignNotImplemented, {}, QCoreApplication::translate("AlignEngine", "标定类型 %1 归 P6，P1 未实现").arg(nMarkType));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 标定号越界：eCmdParamIsError（20261006 ZJH P2-2a 多标定扩展已放行：上界 N ×（1 + 扩展数），扩展槽 c = i + N·e）
    if (nCalibPos < 0 || nCalibPos >= nN * (1 + m_ws.nCalibExtensionNum)) {
        // 20261031 ZJH 记错误码：标定号越界，带上 PLC 写来的原值
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "标定号 %1 超出范围").arg(cmd.anP[1]));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 回完结束
    }
    const int nRem = nCalibPos % nN;   // 20261005 ZJH 位置号 r
    // 20261005 ZJH 分离且目标不自标定（eAlignDefort）：只能标对象半（VA.cpp:8067-8079）
    if (m_ws.bTargetObjectSeparate && m_ws.options.eTargetAutoCalib == TargetAutoCalibAlignMode::Default && nRem >= nN / 2) {
        // 20261031 ZJH 记错误码：分离工位不自标定目标时只能标对象相机
        setError(AlignErrCode::CmdParamIsError, {nRem}, QCoreApplication::translate("AlignEngine", "分离工位只能标定对象相机的位置"));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);        // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    const AlignPositionConfig* pPos = m_ws.position(nRem);   // 20261005 ZJH 位置映射
    // 20261005 ZJH 标定定位工具有效（CheckCalibrateSearchToolValid）：映射了工位与标定节点
    if (pPos == nullptr || pPos->strStation.isEmpty() || pPos->calib.strNode.isEmpty()) {
        // 20261031 ZJH 记错误码：标定定位工具无效
        setError(AlignErrCode::CalibSearchToolInvalid, {nRem}, QCoreApplication::translate("AlignEngine", "位置没有映射工位或标定定位节点"));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261006 ZJH P1-7 当前品种（= 标定号同号）在这个位置没有标定模板时**不**预查、不拦（差异登记表 D-103 / R-037，主会话 10-06 裁定照 BV，
    // 按 10 章 §4.1 第 4 条）：BV 的 CheckCalibrateSearchToolValid 只看标定模板库整体加载成没成，单个位置缺标定模板时照样发 MMVA 走第 1 点、
    // 到位后拍照，ExecuteCalibTargetSearch 拿到空工具返回 FALSE 才回失败。Quartz 同样照常走位、拍照，由标定节点报未训练，
    // calibSnap 里 noteUntrained 记 2015 并点名品种与位置（撤销 P1-5b 按导入登记拒标定 D-084，也去掉了 P1-7 曾加的走位前端口查询）
    // 20261005 ZJH 基准轴位 Q：指令带轴位用指令值（合帧），否则读 PLC B+14（VA.cpp:8155-8180）
    Axis3 axisBase;   // 20261005 ZJH Q
    if (m_cmd.cmd.bHasAxis) {        // 20261031 ZJH 指令自带轴位（合帧）
        axisBase = m_cmd.cmd.axis;   // 20261005 ZJH 指令参数
    } else if (!readPlcAxis(&axisBase)) {               // 20261031 ZJH 否则从 PLC 读当前轴位，读失败就回失败
        replyResult(BvCmd::FCLB, BvResultKind::Fail);   // 20261005 ZJH 读轴失败（错误码已记）
        return;                      // 20261031 ZJH 回完结束
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261005 ZJH 当前品种的标定（品种与标定同号）
    // 20261005 ZJH 标定数据为空（eCalibDataIsNull）
    if (!pRec) {
        // 20261031 ZJH 记错误码：当前品种没有标定数据
        setError(AlignErrCode::CalibDataNull, {}, QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                     // 20261031 ZJH 回完结束
    }
    AlignCalibRecord rec = *pRec;   // 20261005 ZJH 工作副本（BV 先深拷贝产品副本、再只覆写当前槽）
    // 20261005 ZJH 该位置没有标定参数（eCalibParamIsNull）或槽不存在（eCalibIndexIsErr）
    if (nRem >= rec.vecPositions.size()) {
        setError(AlignErrCode::CalibParamNull, {nRem});  // 20261031 ZJH 记错误码：该位置没有标定参数
        replyResult(BvCmd::FCLB, BvResultKind::Fail);    // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    if (nCalibPos >= rec.vecSlots.size()) {              // 20261031 ZJH 标定槽不存在
        setError(AlignErrCode::CalibIndexErr, {nRem});   // 20261031 ZJH 记错误码：标定号错
        replyResult(BvCmd::FCLB, BvResultKind::Fail);    // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    const CalibParam param = rec.vecPositions[nRem].param;   // 20261005 ZJH 本位置标定参数
    AlignStatus eSt = checkCalibParamP1Support(param);       // 20261005 ZJH 畸变 / 二维码 / 棋盘格标定归 P6（S-CAL-13）
    // 20261005 ZJH P1 不支持：不静默跳过
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 记错误码：标定参数含暂不支持的功能
        setError(AlignErrCode::AlignNotImplemented, {nRem}, QCoreApplication::translate("AlignEngine", "标定参数含暂不支持的功能（畸变校正或非模板标定）"));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 回完结束
    }
    eSt = validateCalibParam(param);   // 20261005 ZJH 步长 / 求精角非负、求精角 < 180°（S-CAL-01）
    if (eSt != AlignStatus::Ok) {      // 20261031 ZJH 参数非法
        // 20261031 ZJH 记错误码：标定参数非法，带上数学库的状态名
        setError(AlignErrCode::CmdParamIsError, {nRem}, QCoreApplication::translate("AlignEngine", "标定参数非法（%1）").arg(QString::fromLatin1(calibStatusName(eSt))));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);        // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 回完结束
    }
    const PlatformParam& plat = m_ws.platform;               // 20261005 ZJH 平台（轴符号、D 驱动）
    const CalibMoveOption& opt = m_ws.options.calibMove;     // 20261005 ZJH 相对量模式与标定方向取反
    std::vector<Axis3> vecMoves;                             // 20261005 ZJH 12 个走位（C-15：XYD 原样下发生成值，相对模式下即增量）
    // 20261031 ZJH 按基准轴位、标定参数、平台与方向选项生成 12 个走位
    eSt = generateCalibMovePositions(axisBase, param, plat, opt, &vecMoves);
    // 20261005 ZJH 走位生成失败或个数不是 12（eGetCalibPlatformAxisMovePosFailed）
    if (eSt != AlignStatus::Ok || static_cast<int>(vecMoves.size()) != kCalibMovePointCount) {
        // 20261031 ZJH 记错误码：走位生成失败，带上数学库的状态名
        setError(AlignErrCode::GetCalibPlatformAxisMovePosFailed, {nRem}, QString::fromLatin1(calibStatusName(eSt)));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261031 ZJH 过程日志记下开始标定的位置与基准轴位
    logProcess(QCoreApplication::translate("AlignEngine", "开始标定：位置 %1，基准轴位 (%2, %3, %4)").arg(nRem + 1)
                   .arg(axisBase.dX, 0, 'f', 6).arg(axisBase.dY, 0, 'f', 6).arg(axisBase.dD, 0, 'f', 6));
    std::vector<Vec2> vecImages;   // 20261005 ZJH 12 个走位像点
    Vec2 vImageSize;               // 20261005 ZJH 图像尺寸
    // 20261005 ZJH 逐点：MMVA → 到位 → Sleep(100) + 延时 → 拍（VA.cpp:8262-8530）；任一点失败回失败
    for (int k = 0; k < kCalibMovePointCount; ++k) {
        // 20261005 ZJH 驱动失败（IDS_SB_DRIVE_PLATFORM_TO_AXIS_POS_FAILED）
        if (!driveMmva(vecMoves[static_cast<std::size_t>(k)])) {
            replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 驱动失败，错误码已记，回失败
            return;  // 20261031 ZJH 回完结束
        }
        // 20261005 ZJH 到位后等（分片，停止即打断）
        if (!sleepSliced(m_opts.nCalibMoveSettleMs + param.nSearchDelayMs)) {
            setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 等待中被停止
            replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 回完结束
        }
        Vec2 vImg;   // 20261005 ZJH 这一点的像点
        // 20261005 ZJH 拍标定 Mark（失败已记错误码）
        if (!calibSnap(nRem, k, &vImg, &vImageSize)) {
            replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 拍照失败，错误码已记，回失败
            return;                  // 20261031 ZJH 回完结束
        }
        vecImages.push_back(vImg);   // 20261005 ZJH 记像点
    }
    CalibInfo info = rec.vecSlots[nCalibPos].info;   // 20261005 ZJH 当前槽的工作副本（只覆写九点算出的字段，求精增量等保留）
    eSt = calibrateNinePoint(vecImages, param, axisBase, rec.eDof, &info);   // 20261005 ZJH 九点 H + 旋转中心（S-CAL-06 / 07）
    // 20261005 ZJH 计算失败（IDS_SB_EXCUTE_SYS_CALIB_FAILED）
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 记错误码：标定计算失败，带上数学库的状态名
        setError(AlignErrCode::CalibExecuteFailed, {nRem}, QString::fromLatin1(calibStatusName(eSt)));
        replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 求精（S-CAL-08）：只在 nMarkType = 1 且 XYD 类平台时，循环 RefineTime 次
    if (isRefineApplicable(nMarkType, plat.eType, false)) {
        // 20261031 ZJH 求精 RefineTime 轮，每轮走 3 个点
        for (int r = 0; r < param.nRefineTimes; ++r) {
            std::vector<Axis3> vecRefine;   // 20261005 ZJH 3 个求精走位：+θr、−θr、基准（XY 跟随 (I − R(±θr))·B_F）
            // 20261031 ZJH 按当前旋转中心与求精角生成 3 个求精走位
            eSt = generateRefineMovePositions(axisBase, info.vBenchPlatform, param.dRefineMoveDeg, plat, opt, &vecRefine);
            // 20261005 ZJH 生成失败或个数不是 3（eCalibPlatformRefineMovePosErr）
            if (eSt != AlignStatus::Ok || static_cast<int>(vecRefine.size()) != kRefineMovePointCount) {
                // 20261031 ZJH 记错误码：求精走位生成失败
                setError(AlignErrCode::CalibPlatformRefineMovePosErr, {nRem}, QString::fromLatin1(calibStatusName(eSt)));
                replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;                       // 20261031 ZJH 回完结束
            }
            std::vector<Vec2> vecRefineImg;   // 20261005 ZJH 3 个求精像点
            // 20261005 ZJH 逐点：MMVA → Sleep(500) + 延时 → 拍（VA.cpp:9680-9880）；驱动失败只回一次（X-27【修】）
            for (int k = 0; k < kRefineMovePointCount; ++k) {
                // 20261031 ZJH 驱动到第 k 个求精走位，失败错误码已记
                if (!driveMmva(vecRefine[static_cast<std::size_t>(k)])) {
                    replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
                    return;  // 20261031 ZJH 回完结束
                }
                // 20261005 ZJH 到位后等
                if (!sleepSliced(m_opts.nCalibRefineSettleMs + param.nSearchDelayMs)) {
                    setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 等待中被停止
                    replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
                    return;  // 20261031 ZJH 回完结束
                }
                Vec2 vImg;   // 20261005 ZJH 像点
                // 20261005 ZJH 拍（失败：「第 %d 号相机基准位置旋转求精失败」）
                if (!calibSnap(nRem, k, &vImg, &vImageSize)) {
                    replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 拍照失败，错误码已记，回失败
                    return;                     // 20261031 ZJH 回完结束
                }
                vecRefineImg.push_back(vImg);   // 20261005 ZJH 记
            }
            eSt = executeRefine(vecRefineImg, param.dRefineMoveDeg, &info);   // 20261005 ZJH B_new = B_F + g，RefineOffset = g
            if (eSt != AlignStatus::Ok) {       // 20261031 ZJH 求精计算失败
                // 20261031 ZJH 记错误码：标定计算失败，注明是旋转中心求精
                setError(AlignErrCode::CalibExecuteFailed, {nRem}, QCoreApplication::translate("AlignEngine", "旋转中心求精失败（%1）").arg(QString::fromLatin1(calibStatusName(eSt))));
                replyResult(BvCmd::FCLB, BvResultKind::Fail);                 // 20261031 ZJH 回失败
                return;  // 20261031 ZJH 回完结束
            }
            // 20261031 ZJH 过程日志记下本轮求精后的旋转中心与增量
            logProcess(QCoreApplication::translate("AlignEngine", "旋转中心求精 %1：B = (%2, %3)，增量 (%4, %5)").arg(r + 1)
                           .arg(info.vBenchPlatform.dX, 0, 'f', 6).arg(info.vBenchPlatform.dY, 0, 'f', 6)
                           .arg(info.vRefineOffset.dX, 0, 'f', 6).arg(info.vRefineOffset.dY, 0, 'f', 6));
        }
    }
    // 20261005 ZJH 采纳（SetCurCalibratedInfo）：本槽写回工作副本
    AlignCalibSlot& slot = rec.vecSlots[nCalibPos];   // 20261005 ZJH 本槽
    slot.info = info;                                 // 20261005 ZJH 新结果
    rec.vecPositions[nRem].vImageSize = vImageSize;   // 20261005 ZJH 图像尺寸（CalibMoveImagePos.xml 的 ImageSize_<k>）
    // 20261005 ZJH 评价与诊断（S-CAL-11 / QZ-28）：自动给出、只提示，不拦截 PLC 回复
    CalibEvaluation eval;   // 20261005 ZJH 评价表
    // 20261031 ZJH 评价成功才存档并记日志
    if (evaluateCalibXyd(info, param.poseStep, &vImageSize, &eval) == AlignStatus::Ok) {
        slot.bHasEvaluation = true;   // 20261005 ZJH 有评价
        slot.evaluation = eval;       // 20261005 ZJH 存档（界面「标定结果查看」直接显示）
        // 20261031 ZJH 过程日志记评价总体结论
        logProcess(QCoreApplication::translate("AlignEngine", "标定评价：%1").arg(calibEvaluationAllOk(eval) ? QStringLiteral("OK") : QStringLiteral("NG")));
    }
    CalibDiagnosis diag;   // 20261005 ZJH 诊断
    // 20261031 ZJH 诊断成功且有关键异常才记日志
    if (diagnoseCalibXyd(info, param.poseStep.dDeg, &vImageSize, false, &diag) == AlignStatus::Ok && diag.nKeyProblems > 0) {
        // 20261031 ZJH 过程日志记异常项数
        logProcess(QCoreApplication::translate("AlignEngine", "标定诊断：共发现 %1 项异常").arg(diag.nKeyProblems));
    }
    // 20261005 ZJH 后处理 ①：对象基准位（S-CAL-10、R-003：只处理刚标定的槽）。BV 的开关是系统平台信息里「仅导出格式」的两项、
    // 正常配置恒 0 / 0（07 §4.2）；结构配置里还没有有类型字段，先读工位 extra 的同名键，缺省关
    ObjectBenchContext ctx;                                                                    // 20261005 ZJH 上下文
    ctx.bEnable = m_ws.extra.value(QStringLiteral("enableObjectCalibBench")).toBool(false);    // 20261005 ZJH 开关
    ctx.nBenchIndex = m_ws.extra.value(QStringLiteral("objectCalibBenchIndex")).toInt(0);      // 20261005 ZJH 基准位置号
    ctx.nPosNum = nN;                                                                          // 20261005 ZJH N
    ctx.bSeparate = m_ws.bTargetObjectSeparate;                                                // 20261005 ZJH 分离
    ctx.eType = plat.eType;                                                                    // 20261005 ZJH 平台类型
    ctx.eTarAutoCalib = m_ws.options.eTargetAutoCalib;                                         // 20261005 ZJH 目标自标定模式
    const int nBenchSlot = objectCalibBenchSlot(ctx, nCalibPos);                               // 20261005 ZJH 基准槽（−1 = 不处理）
    // 20261005 ZJH 有基准槽：B_cur ← B_bench + s⊙(Q_cur − Q_bench)、Q_cur ← Q_bench（基准槽无效时 BV 什么都不改，同样不改）
    if (nBenchSlot >= 0 && nBenchSlot < rec.vecSlots.size()) {
        // 20261031 ZJH 把刚标定槽的旋转中心按基准槽的旋转中心与轴位差修正
        eSt = applyObjectCalibBench(rec.vecSlots[nBenchSlot].info, plat.sign, &slot.info);
        if (eSt != AlignStatus::Ok && eSt != AlignStatus::CalibInvalid) {  // 20261031 ZJH 只有基准槽无效以外的失败才算错
            // 20261031 ZJH 记错误码：对象基准位处理失败
            setError(AlignErrCode::ExecuteCalibrateForObjectBenchFailed, {nRem}, QString::fromLatin1(calibStatusName(eSt)));
            replyResult(BvCmd::FCLB, BvResultKind::Fail);                  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 回完结束
        }
    }
    // 20261006 ZJH P2-3 后处理 ①'：虚拟位置拷贝（02 §2.3.12；XVA:13920-14047 ExecuteCalibrate_CopyInfo_VirtualMode，FCLB 在对象基准位之后调，
    // XVA:8776）。系统总开关开且当前品种对象侧开着位置虚拟时，按模式把刚标定的槽拷给配对的虚拟位置（0：0→2、1→3；1：2→0、3→1；
    // 2：0→1、2→3；3：1→0、3→2，都加 N·e）。只拷对象侧（R-103，照抄）；模式非法时 BV 回失败（Quartz 模式只收 0..3，不可达）。
    // 20261007 ZJH 评审 m5（R-103 订正）：BV 不看位置数，分离 4 位开对象侧时把对象槽 0 / 1 盖到目标标定槽 2 / 3 并落盘；Quartz 位置虚拟只在 8 位生效
    //（positionVirtualMode 已含这一条），其余位置数按没开、不拷
    if (m_ws.options.bPositionVirtualMode) {
        const int nObjMode = positionVirtualMode(MarkSide::Object);   // 20261006 ZJH BV 读 pCurProductData（品种数据，现取）；−1 = 没开（20261007 ZJH 含位置数不是 8）
        // 20261006 ZJH 品种对象侧开着位置虚拟才拷
        if (nObjMode >= 0) {
            const int nDst = positionVirtualCalibCopyDest(nObjMode, nCalibPos, nN);   // 20261006 ZJH 目的槽（−1 不拷、−2 模式非法）
            // 20261006 ZJH 模式非法：BV return FALSE → ReportCalibResult(FALSE)
            if (nDst == -2) {
                // 20261031 ZJH 记错误码：拷贝失败，模式非法
                setError(AlignErrCode::CalibCopyPosDataErr, {nRem}, QCoreApplication::translate("AlignEngine", "对象位置虚拟模式 %1 非法").arg(nObjMode));
                replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;  // 20261031 ZJH 回完结束
            }
            // 20261006 ZJH 有目的槽：SetSameCalibrateInfo（目的槽越出表时 copyCalibInfo 拒，按拷贝失败回失败）
            if (nDst >= 0) {
                std::vector<CalibInfo> vecInfo;   // 20261006 ZJH 全部槽（拷贝在它上面做）
                for (const AlignCalibSlot& s : rec.vecSlots) {  // 20261031 ZJH 先把全部槽拷进工作表
                    vecInfo.push_back(s.info);                  // 20261031 ZJH 逐槽收下标定信息
                }
                // 20261006 ZJH 拷不了（目的槽越界，防御）：BV 不检查，Quartz 记 6013 回失败（同自动拷贝）
                if (copyCalibInfo(nCalibPos, {nDst}, &vecInfo) != AlignStatus::Ok) {
                    // 20261031 ZJH 记错误码：拷贝失败，目的槽不存在
                    setError(AlignErrCode::CalibCopyPosDataErr, {nRem}, QCoreApplication::translate("AlignEngine", "虚拟位置拷贝的目的槽 %1 不存在").arg(nDst + 1));
                    replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
                    return;  // 20261031 ZJH 回完结束
                }
                rec.vecSlots[nDst].info = vecInfo[static_cast<std::size_t>(nDst)];                // 20261006 ZJH 写回
                rec.vecSlots[nDst].bHasEvaluation = rec.vecSlots[nCalibPos].bHasEvaluation;     // 20261006 ZJH 评价跟着源槽走
                rec.vecSlots[nDst].evaluation = rec.vecSlots[nCalibPos].evaluation;             // 20261031 ZJH 评价跟着源槽走
                // 20261031 ZJH 过程日志记下源槽与目的槽号
                logProcess(QCoreApplication::translate("AlignEngine", "标定虚拟位置拷贝：槽 %1 → 槽 %2").arg(nCalibPos + 1).arg(nDst + 1));
            }
        }
    }
    // 20261005 ZJH 后处理 ②：自动拷贝（AutoCopyCalibData）：ExecuteCopyCalibrateData(1, ex)——源是扩展块首槽（照抄）。
    // 20261006 ZJH P2-3：系统开着位置虚拟总开关时不做（XVA:8789「m_bAutoCopyCalibData && !m_bEnableTargetAndObjectPositionVirtualMode」）
    if (m_ws.options.bAutoCopyCalibData && !m_ws.options.bPositionVirtualMode) {
        int nSrc = 0;                 // 20261005 ZJH 源槽
        std::vector<int> vecDst;      // 20261005 ZJH 目标槽
        std::vector<CalibInfo> vecInfo;   // 20261005 ZJH 全部槽（拷贝在它上面做，失败一个都不改）
        for (const AlignCalibSlot& s : rec.vecSlots) {  // 20261031 ZJH 先把全部槽拷进工作表
            vecInfo.push_back(s.info);                  // 20261031 ZJH 逐槽收下标定信息
        }
        // 20261031 ZJH 算出自动拷贝的源槽与目的槽表
        eSt = autoCopySlots(1, m_ws.bTargetObjectSeparate, nN, nCalibPos / nN, &nSrc, &vecDst);
        if (eSt == AlignStatus::Ok) {                      // 20261031 ZJH 算出来了才拷
            eSt = copyCalibInfo(nSrc, vecDst, &vecInfo);   // 20261005 ZJH SetSameCalibrateInfo
        }
        // 20261005 ZJH BV 不检查拷贝结果（槽号由公式给出，不会越界）；Quartz 失败记 6013 并回失败（防御）
        if (eSt != AlignStatus::Ok) {
            // 20261031 ZJH 记错误码：拷贝失败，带上数学库的状态名
            setError(AlignErrCode::CalibCopyPosDataErr, {nRem}, QString::fromLatin1(calibStatusName(eSt)));
            replyResult(BvCmd::FCLB, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 回完结束
        }
        // 20261005 ZJH 写回各槽，评价跟着源槽走（界面看到的与结果一致）
        for (int d : vecDst) {
            rec.vecSlots[d].info = vecInfo[static_cast<std::size_t>(d)];  // 20261031 ZJH 写回目的槽的标定信息
            rec.vecSlots[d].bHasEvaluation = rec.vecSlots[nSrc].bHasEvaluation;  // 20261031 ZJH 评价有无跟着源槽
            rec.vecSlots[d].evaluation = rec.vecSlots[nSrc].evaluation;          // 20261031 ZJH 评价内容跟着源槽
        }
    }
    QString strErr;   // 20261005 ZJH 落盘失败原因
    // 20261005 ZJH 采纳落盘（SaveCalibratedInfoToCurProduct）：原子写，失败内存与盘都不变 → 回失败（差异登记：BV 不检查、照样回成功）
    if (!m_pStore->saveCalib(m_nProduct, rec, &strErr)) {
        setError(AlignErrCode::SaveProductDataFail, {nRem}, strErr);  // 20261031 ZJH 记错误码：存标定失败，带上原因
        replyResult(BvCmd::FCLB, BvResultKind::Fail);                 // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261031 ZJH 过程日志记下标定完成的位置与新的旋转中心
    logProcess(QCoreApplication::translate("AlignEngine", "标定完成：位置 %1，B = (%2, %3)").arg(nRem + 1)
                   .arg(rec.vecSlots[nCalibPos].info.vBenchPlatform.dX, 0, 'f', 6).arg(rec.vecSlots[nCalibPos].info.vBenchPlatform.dY, 0, 'f', 6));
    // 20261005 ZJH 作废目标缓存（S-CMD-10，VA.cpp:8803-8806）：「目标已拍好」= 假，目标 [r] 置 NG，SaveTargetPosInfo——标定之后必须重拍目标
    m_bTargetSucceed = false;
    if (nRem < m_search.vecTarget.size()) {  // 20261031 ZJH 该位置有目标槽才作废
        m_search.vecTarget[nRem].bValid = false;     // 20261031 ZJH 目标槽置无效，必须重拍
    }
    persistSearch(true, false);                      // 20261031 ZJH 落盘目标缓存
    setError(AlignErrCode::Ok);                      // 20261005 ZJH 成功
    replyResult(BvCmd::FCLB, BvResultKind::Ok);      // 20261005 ZJH 分体 [10, 0] → 触发；合帧 [1, 10, 0]
}

// ============================================================================
// 20261005 ZJH FCCI（200/200）复制标定（S-CAL-12、03 §2.50）
// ============================================================================

void AlignEngine::cmdFcci(const BvCommand& cmd) {
    const int nSrc = bvParamIndex(cmd.anP[0]);   // 20261005 ZJH P1−1 源槽
    const int nDst = bvParamIndex(cmd.anP[1]);   // 20261005 ZJH P2−1 目的槽
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261005 ZJH 当前品种的标定
    // 20261005 ZJH 没有标定数据
    if (!pRec) {
        // 20261031 ZJH 记错误码：当前品种没有标定数据
        setError(AlignErrCode::CalibDataNull, {}, QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
        replyResult(BvCmd::FCCI, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 回完结束
    }
    AlignCalibRecord rec = *pRec;      // 20261005 ZJH 工作副本
    std::vector<CalibInfo> vecInfo;    // 20261005 ZJH 全部槽
    for (const AlignCalibSlot& s : rec.vecSlots) {                   // 20261031 ZJH 先把全部槽拷进工作表
        vecInfo.push_back(s.info);     // 20261031 ZJH 逐槽收下标定信息
    }
    const AlignStatus eSt = copyCalibInfo(nSrc, {nDst}, &vecInfo);   // 20261005 ZJH SetSameCalibrateInfo（先全量校验，越界一个都不拷）
    // 20261005 ZJH 槽号越界：eCmdParamIsError（BV 「复制标定信息失败」）
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 记错误码：参数错，带上 PLC 写来的源与目的号
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "复制标定信息失败：%1 → %2").arg(cmd.anP[0]).arg(cmd.anP[1]));
        replyResult(BvCmd::FCCI, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    rec.vecSlots[nDst].info = vecInfo[static_cast<std::size_t>(nDst)];        // 20261005 ZJH 写回目的槽
    rec.vecSlots[nDst].bHasEvaluation = rec.vecSlots[nSrc].bHasEvaluation;  // 20261005 ZJH 评价跟着走
    rec.vecSlots[nDst].evaluation = rec.vecSlots[nSrc].evaluation;          // 20261031 ZJH 评价内容跟着走
    QString strErr;   // 20261005 ZJH 落盘失败原因
    // 20261005 ZJH 落盘（SaveCalibratedInfoToCurProduct）
    if (!m_pStore->saveCalib(m_nProduct, rec, &strErr)) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记错误码：存标定失败，带上原因
        replyResult(BvCmd::FCCI, BvResultKind::Fail);             // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261031 ZJH 过程日志记下源槽与目的槽号，按 1 起
    logProcess(QCoreApplication::translate("AlignEngine", "复制标定信息：%1 → %2").arg(nSrc + 1).arg(nDst + 1));
    setError(AlignErrCode::Ok);                    // 20261005 ZJH 成功
    replyResult(BvCmd::FCCI, BvResultKind::Ok);    // 20261005 ZJH [200, 0] → 触发（总是置触发）
}

}  // namespace quartz::align
