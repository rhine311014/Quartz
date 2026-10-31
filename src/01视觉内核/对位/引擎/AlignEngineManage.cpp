// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段 第 3 条）：管理族指令执行体——FRST / FCHK / FSPC / FGSP / FSSV / FGAL / FALL /
// FGAC / FALC / FGOF / FOFS / FGPO（03 §2.1、§2.3、§2.7、§2.22、§2.33；10 章 S-CMD-11…13；05 §4.1 回复形状）。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）60890-62151（OnlineSetProductIndex … SendCommResultFCHK）、回复 62489-62914。
//
// 已登记的偏离（差异登记表 P1-4B）：
//   · X-56【修】FALL 读备用轴位失败：BV 的回复包在 m_bObjectSearchTest 里（FALL 不置它）→ 不回复；Quartz 回 FALL 失败；
//   · X-57【修】FGAC / FALC 品种为空、FALC 次数越界：BV 同样被测试旗门控 → 不回复；Quartz 回失败；
//   · X-22【修】大小品种模式下 FGSP 漏传通信口（写到口 1、字段错位）：Quartz 回 [码, 0, 大品种+1, 小品种+1]。
// 与规格文字的出入（按源码，裁定 R-009）：FALC 的范围 BV 源码是 1..50（VA.cpp:61645 `nAlignTime<1 || nAlignTime>50`），05 §4.1 表写的 1–10 是
//   参数说明而非判定；S-CMD-12「FALC 的 P1∈1..10」按源码改读为 1..50。
#include "AlignEngine.h"
#include "AlignOutput.h"      // 20261006 ZJH P2-2b 评审 m9 productOffsetOutput：FGPO 现取产品偏差
#include <QCoreApplication>   // QCoreApplication::translate：报错在产生处翻译
#include <cmath>              // std::fabs：补偿上限比较

namespace quartz::align {

// ============================================================================
// 20261005 ZJH FRST（1/1）复位：只写 [码] + 触发；不清任何缓存、成功旗、补偿号（S-CMD-13，VA.cpp:62097-62120）
// ============================================================================
void AlignEngine::cmdFrst(const BvCommand&) {
    setError(AlignErrCode::Ok);       // 20261005 ZJH BV 置 eOK
    replyCodeOnly(BvCmd::FRST);       // 20261005 ZJH B+52 [1]（单字 B+21）→ 触发
}

// ============================================================================
// 20261005 ZJH FCHK（50/31）握手：P1 == 10 回 [码] + 触发；P1 ≠ 10 照 BV 不回（X-55 开关打开时回失败，由 BvLink 处理）
// ============================================================================
void AlignEngine::cmdFchk(const BvCommand& cmd) {
    // 20261005 ZJH 停机中不回
    if (!replyAllowed()) {
        return;  // 20261031 ZJH 停机中不回复，直接结束
    }
    bool bReplied = false;                                        // 20261005 ZJH 回了没有
    const BvIoReport rep = m_pLink->handleFchk(cmd, &bReplied);   // 20261005 ZJH 判 P1、置握手旗、回复
    // 20261005 ZJH 回了：记。20261006 ZJH P2-2c D-144：P1 == 10 回的是 [码]（没有 R），状态按本模式的成功码记（双字 0、单字 1）
    if (bReplied) {
        // 20261031 ZJH 按 P1 是否为握手值记成功或失败码
        noteReply(rep, m_pLink->resultCode(cmd.anP[0] == kBvFchkHandshakeP1 ? BvResultKind::Ok : BvResultKind::Fail));
    } else {  // 20261031 ZJH 没回复：P1 不是握手值
        // 20261031 ZJH 过程日志记下这次不回复的原因
        logProcess(QCoreApplication::translate("AlignEngine", "FCHK 的 P1 = %1（不是 10）：按 BetterVision 不回复").arg(cmd.anP[0]));
    }
}

// ============================================================================
// 20261005 ZJH 大小品种的号换算（Jobs.xml FaJob<i>.ChdJob<j> 是全局品种号）
// ============================================================================
int AlignEngine::familyProductIndex(int nFamily, int nChild) const {
    const std::shared_ptr<const AlignProductTable> pTable = m_pStore->products();   // 20261005 ZJH 品种表快照
    // 20261005 ZJH 大品种越界
    if (!pTable || nFamily < 0 || nFamily >= pTable->vecFamilies.size()) {
        return -1;  // 20261031 ZJH 返回负 1 表示大品种不存在
    }
    const AlignProductFamily& fam = pTable->vecFamilies[nFamily];   // 20261005 ZJH 大品种
    // 20261005 ZJH 小品种越界
    if (nChild < 0 || nChild >= fam.vecChildren.size()) {
        return -1;                    // 20261031 ZJH 返回负 1 表示小品种不存在
    }
    return fam.vecChildren[nChild];   // 20261005 ZJH 全局品种号
}

// 20261031 ZJH 由全局品种号反查所在的大品种与小品种序号，找不到返回假
bool AlignEngine::familyOf(int nProduct, int* pnFamily, int* pnChild) const {
    const std::shared_ptr<const AlignProductTable> pTable = m_pStore->products();   // 20261005 ZJH 品种表快照
    // 20261005 ZJH 没有品种表
    if (!pTable) {
        return false;  // 20261031 ZJH 无从查起
    }
    // 20261005 ZJH 逐个大品种找这个全局号
    for (int f = 0; f < pTable->vecFamilies.size(); ++f) {
        const AlignProductFamily& fam = pTable->vecFamilies[f];   // 20261005 ZJH 大品种
        // 20261005 ZJH 逐个小品种
        for (int c = 0; c < fam.vecChildren.size(); ++c) {
            // 20261005 ZJH 找到
            if (fam.vecChildren[c] == nProduct) {
                *pnFamily = f;   // 20261005 ZJH 大品种
                *pnChild = c;    // 20261005 ZJH 小品种
                return true;     // 20261005 ZJH 找到
            }
        }
    }
    return false;   // 20261005 ZJH 不在任何大品种里
}

// ============================================================================
// 20261005 ZJH FSPC（5/4）切品种（S-CMD-11、C-04、S-CFG-13 / 16）
// ============================================================================
bool AlignEngine::switchProduct(int nTarget, QString* pErr) {
    const std::shared_ptr<const AlignProductTable> pTable = m_pStore->products();   // 20261005 ZJH 品种表快照
    const AlignProduct* pProduct = pTable ? pTable->product(nTarget) : nullptr;     // 20261005 ZJH 目标品种
    // 20261005 ZJH 越界（含 P1 = 0 → −1）：BV SetCurCalibDataAndProductIndex 失败
    if (pProduct == nullptr) {
        // 20261031 ZJH 记错误码：品种号越界，报给 PLC 的号按 1 起
        setError(AlignErrCode::ProductIndexOutOfRange, {}, QCoreApplication::translate("AlignEngine", "品种号 %1 不存在").arg(nTarget + 1));
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH 目标品种带 P1 不支持的功能（导入时放行的标记）：拒绝切过去
    if (!pProduct->extra.value(QStringLiteral("bvUnsupported")).toArray().isEmpty()) {
        // 20261031 ZJH 记错误码：品种数据含暂不支持的功能
        setError(AlignErrCode::ProductDataErr, {}, QCoreApplication::translate("AlignEngine", "品种 %1 含暂不支持的功能，不能切换").arg(nTarget + 1));
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH 存当前号（品种与标定同号，S-CFG-16）
    if (!m_pStore->setCurrentIndex(nTarget, pErr)) {
        setError(AlignErrCode::SaveProductDataFail, {}, pErr ? *pErr : QString());  // 20261031 ZJH 记错误码：存当前号失败，原因取存盘层
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH 重建对位状态：先清全部 OK 再从目标品种的 SearchData 恢复（C-04 / InitAlignTool）
    if (!loadRuntime(nTarget, pErr)) {
        setError(AlignErrCode::ProductDataErr, {}, pErr ? *pErr : QString());  // 20261031 ZJH 记错误码：品种数据装不起来
        return false;   // 20261005 ZJH 失败
    }
    // 20261031 ZJH 过程日志记下切换成功，品种号按 1 起
    logProcess(QCoreApplication::translate("AlignEngine", "切换到品种 %1").arg(nTarget + 1));
    return true;   // 20261005 ZJH 切好
}

// 20261031 ZJH 把品种级相机参数逐台下发到对应位置的工位相机，作为该相机的新基准
bool AlignEngine::applyProductCameras(int nProduct, QString* pErr) {
    bool bOk = false;                                                  // 20261005 ZJH 取到没有
    const AlignProduct product = effectiveProduct(nProduct, &bOk);     // 20261005 ZJH 品种
    // 20261005 ZJH 品种不存在：没东西可下发（调用方在此之前已检查过品种）
    if (!bOk) {
        return true;  // 20261031 ZJH 不算失败
    }
    // 20261005 ZJH S-CFG-13：Camera.xml 不存在视为成功（vecCameras 为空）；逐台下发曝光与增益（必需键），作为相机的新基准
    for (const AlignProductCamera& cam : product.vecCameras) {
        // 20261006 ZJH 评审 F1：相机之间看停止标志（每台在控制锁忙时最多等两份锁），停了就不再下发
        if (stopRequested()) {
            if (pErr != nullptr) *pErr = QCoreApplication::translate("AlignEngine", "停止运行，品种相机参数没有下发完");   // 20261006 ZJH 原因
            return false;   // 20261006 ZJH 按下发失败收场（停机中不回复）
        }
        QString strStation;   // 20261005 ZJH 这台相机服务的第一个位置工位
        int nPos = -1;        // 20261005 ZJH 那个位置号
        // 20261005 ZJH 位置 → 相机号反查
        for (const AlignPositionConfig& pos : m_ws.vecPositions) {
            // 20261005 ZJH 找到第一个用这台相机的位置
            if (pos.nCamIndex == cam.nCamIndex && !pos.strStation.isEmpty()) {
                strStation = pos.strStation;   // 20261005 ZJH 工位
                nPos = pos.nIndex;             // 20261005 ZJH 位置
                break;
            }
        }
        // 20261005 ZJH 没有位置用这台相机：跳过（结构配置里的相机多于映射的位置）
        if (strStation.isEmpty()) {
            // 20261031 ZJH 过程日志记下跳过的相机号
            logProcess(QCoreApplication::translate("AlignEngine", "品种相机参数：相机 %1 没有映射到任何位置，跳过").arg(cam.nCamIndex));
            continue;
        }
        PosExposure exp;                    // 20261005 ZJH 下发内容
        exp.nPosition = nPos;               // 20261005 ZJH 位置（日志）
        exp.strStation = strStation;        // 20261005 ZJH 工位
        exp.bShutter = true;                // 20261005 ZJH 曝光必下发
        exp.dShutterMs = cam.dShutterMs;    // 20261005 ZJH 曝光（ms）
        exp.bGain = true;                   // 20261005 ZJH 增益必下发
        exp.dGain = cam.dGain;              // 20261005 ZJH 增益
        exp.bBaseline = true;               // 20261005 ZJH 品种级：之后「回到基准」就回到它
        // 20261005 ZJH 下发失败：整次失败（BV SetProductCameraShutter 失败 → FSPC 回失败）。20261006 ZJH 带停止标志（评审 F1）
        if (!m_pPort->setExposure(exp, m_bStop, pErr)) {
            return false;                   // 20261031 ZJH 下发失败，原因已由端口写进出参
        }
    }
    return true;   // 20261005 ZJH 全部下发
}

// 20261031 ZJH FSPC 切品种指令：校验、切换、下发品种相机参数，回成功或失败
void AlignEngine::cmdFspc(const BvCommand& cmd) {
    // 20261005 ZJH BV CheckProductIsSafe：当前品种可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FSPC, BvResultKind::Fail);   // 20261005 ZJH 回失败
        return;  // 20261031 ZJH 当前品种不可用，回了失败就结束
    }
    // 20261005 ZJH 目标品种号：大小品种模式取 GetProductIndex(P1−1, P2−1)，否则 P1−1（0 起；PLC 写 0 得 −1，下面切换失败）
    const int nTarget = m_ws.bProductFaChd ? familyProductIndex(bvParamIndex(cmd.anP[0]), bvParamIndex(cmd.anP[1]))
                                           : bvParamIndex(cmd.anP[0]);
    // 20261005 ZJH VA.cpp:60993：当前标定号与当前品种号都不等于目标才切换（Quartz 二者同号，S-CFG-16）；
    // 已是目标品种直接回成功、不切（QF-06 待现场确认这是现场预期）
    if (nTarget != m_nProduct) {
        QString strErr;   // 20261005 ZJH 原因
        // 20261005 ZJH 切品种（存当前号 + 重建对位状态）
        if (!switchProduct(nTarget, &strErr)) {
            replyResult(BvCmd::FSPC, BvResultKind::Fail);   // 20261005 ZJH 回失败
            return;  // 20261031 ZJH 切换失败，原因已记进错误码
        }
        // 20261005 ZJH 下发品种级相机参数（SetProductCameraShutter）
        if (!applyProductCameras(nTarget, &strErr)) {
            setError(AlignErrCode::CameraExposureSetParamErr, {}, strErr);   // 20261005 ZJH 记
            replyResult(BvCmd::FSPC, BvResultKind::Fail);                    // 20261005 ZJH 回失败
            return;  // 20261031 ZJH 相机参数下发失败，结束
        }
    }
    setError(AlignErrCode::Ok);                    // 20261005 ZJH BV SetErrCodeType(eOK)
    replyResult(BvCmd::FSPC, BvResultKind::Ok);   // 20261005 ZJH B+52 [5, 0] → 触发（⟨R⟩s）
}

// ============================================================================
// 20261005 ZJH FGSP（6/20）取品种号：[码, R, 品种号+1, 辅助号]（PackRePlcGetProductIndexFGSP，辅助号缺省 1）
// ============================================================================
void AlignEngine::cmdFgsp(const BvCommand&) {
    // 20261005 ZJH 品种不可用：[6, −1, 0, 1]
    if (!productAvailable(nullptr) || m_pStore->productCount() <= 0) {
        // 20261031 ZJH 回失败，品种号字段填 0、辅助号填 1
        replyResult(BvCmd::FGSP, BvResultKind::Fail, {}, {0, 1});
        return;        // 20261031 ZJH 回完结束
    }
    int nFamily = 0;   // 20261005 ZJH 大品种
    int nChild = 0;    // 20261005 ZJH 小品种
    // 20261005 ZJH X-22【修】大小品种：BV 漏传通信口、字段错位；Quartz 回 [码, 0, 大+1, 小+1]
    if (m_ws.bProductFaChd && familyOf(m_nProduct, &nFamily, &nChild)) {
        // 20261031 ZJH 回成功，带大品种号与小品种号（都按 1 起）
        replyResult(BvCmd::FGSP, BvResultKind::Ok, {}, {nFamily + 1, nChild + 1});
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FGSP, BvResultKind::Ok, {}, {m_nProduct + 1, 1});   // 20261005 ZJH 单层：[6, 0, 当前+1, 1]
}

// ============================================================================
// 20261005 ZJH 把内存里的改动（FALL / FALC）连同一组补偿落盘（BV SaveProductDataInfo 整份写 Job.xml）
// ============================================================================
bool AlignEngine::persistProduct(int nProduct, const OffsetEntry* pOffset, int nOffsetGroup, QString* pErr) {
    const OffsetEntry entry = pOffset ? *pOffset : OffsetEntry();  // 20261005 ZJH 要写的补偿（拷进回调）
    const bool bOffset = (pOffset != nullptr);                     // 20261005 ZJH 要不要写补偿
    // 20261006 ZJH P2-2a：叠内存改动、原子落盘的部分抽到 persistProductEdit（FAFO 写目标固定补偿共用），这里只给「补偿」这一项改法
    return persistProductEdit(nProduct, [&](AlignProduct& product) {
        // 20261005 ZJH 补偿：−1 = 基础补偿，0..24 = 补偿表
        if (bOffset) {
            if (nOffsetGroup == -1) {         // 20261031 ZJH 负 1 表示基础补偿
                product.baseOffset = entry;   // 20261005 ZJH 基础补偿
            } else {  // 20261031 ZJH 否则写补偿表的某一组
                product.arrOffset[static_cast<std::size_t>(nOffsetGroup)] = entry;   // 20261005 ZJH 第 n 组（调用方已校验范围）
            }
        }
    }, pErr);  // 20261031 ZJH 传入落盘失败原因的出参
}

// 20261031 ZJH 在品种表副本上叠加未存盘改动与调用方的改法并原子落盘，成功后清掉该品种的未存盘改动
bool AlignEngine::persistProductEdit(int nProduct, const std::function<void(AlignProduct&)>& fnEdit, QString* pErr) {
    const ProductOverlay overlay = m_mapOverlay.value(nProduct);   // 20261005 ZJH 该品种未存盘的改动（没有就是空改动）
    // 20261005 ZJH 在品种表副本上改：叠上未存盘改动 + 调用方的改法；越界拒绝（写锁里，原子落盘，失败内存与盘都不变）
    const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString* pEditErr) {
        // 20261005 ZJH 品种号越界
        if (nProduct < 0 || nProduct >= pTable->vecProducts.size()) {
            // 20261031 ZJH 越界时写出原因
            if (pEditErr != nullptr) *pEditErr = QCoreApplication::translate("AlignEngine", "品种号 %1 不存在").arg(nProduct + 1);
            return false;  // 20261031 ZJH 拒绝这次修改，存档与内存都不变
        }
        AlignProduct& product = pTable->vecProducts[nProduct];   // 20261005 ZJH 该品种
        // 20261005 ZJH 精度
        if (overlay.bPrecision) {
            product.precision.dX = overlay.dX;                   // 20261031 ZJH 精度 X
            product.precision.dY = overlay.dY;                   // 20261031 ZJH 精度 Y
            product.precision.dD = overlay.dD;                   // 20261031 ZJH 精度 D
        }
        // 20261005 ZJH 最多次数
        if (overlay.bMaxTimes) {
            product.precision.nMaxTimes = overlay.nMaxTimes;  // 20261031 ZJH 最多对位次数
        }
        // 20261006 ZJH 调用方的改法（可空）
        if (fnEdit) {
            fnEdit(product);  // 20261031 ZJH 套用调用方的改法
        }
        return true;   // 20261005 ZJH 接受
    }, pErr);          // 20261031 ZJH 存档层的失败原因写进出参
    // 20261005 ZJH 落盘成功：内存改动已进存档
    if (bOk) {
        m_mapOverlay.remove(nProduct);  // 20261031 ZJH 未存盘改动已落盘，清掉
    }
    return bOk;   // 20261005 ZJH 结果
}

// ============================================================================
// 20261005 ZJH FSSV（7/58）存品种：P1−1，−1 = 当前品种（VA.cpp:61096-61212）
// ============================================================================
void AlignEngine::cmdFssv(const BvCommand& cmd) {
    // 20261005 ZJH 品种不可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FSSV, BvResultKind::Fail);  // 20261031 ZJH 品种不可用，回失败
        return;  // 20261031 ZJH 回完结束
    }
    const int nCount = m_pStore->productCount();       // 20261005 ZJH 品种数
    // 20261006 ZJH 评审 F3：大小品种模式同 FSPC——分发器先 GetProductIndex(P1−1, P2−1) 换成全局品种号（VA.cpp:5269-5292）；
    // 大 / 小品种号越界时它返回 −1，于是落到「−1 = 当前品种」（照抄）。单层模式取 P1−1
    const int nIndex = m_ws.bProductFaChd ? familyProductIndex(bvParamIndex(cmd.anP[0]), bvParamIndex(cmd.anP[1]))
                                          : bvParamIndex(cmd.anP[0]);
    // 20261005 ZJH 越界：eCmdParamIsError
    if (nIndex < -1 || nIndex >= nCount) {
        // 20261031 ZJH 记错误码：指令参数错，带上 PLC 写来的原值
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "FSSV 的品种号 %1 超出范围").arg(cmd.anP[0]));
        replyResult(BvCmd::FSSV, BvResultKind::Fail);            // 20261031 ZJH 回失败
        return;       // 20261031 ZJH 回完结束
    }
    const int nProduct = (nIndex == -1) ? m_nProduct : nIndex;   // 20261005 ZJH −1 = 当前
    QString strErr;   // 20261005 ZJH 落盘失败原因
    // 20261005 ZJH 落盘（含 FALL / FALC 的内存改动）
    if (!persistProduct(nProduct, nullptr, -1, &strErr)) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记错误码：存品种失败，带上原因
        replyResult(BvCmd::FSSV, BvResultKind::Fail);             // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FSSV, BvResultKind::Ok);   // 20261005 ZJH [7, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FGAL（14/39）取精度：BK [X, Y, D]（不排 YXD）→ [码, R] → 触发；失败也写 BK（值为 0）
// ============================================================================
void AlignEngine::cmdFgal(const BvCommand&) {
    AlignProduct product;   // 20261005 ZJH 当前品种
    // 20261005 ZJH 品种不可用：BK 写 0、回失败（ReportGetAlignPrecisionFGAL(FALSE, 0)）
    if (!productAvailable(&product)) {
        // 20261031 ZJH 回失败，BK 区写全 0
        replyResult(BvCmd::FGAL, BvResultKind::Fail, backupFrame(Axis3{}));
        return;  // 20261031 ZJH 回完结束
    }
    const std::vector<BvFrame> vecBk = backupFrame(Axis3{product.precision.dX, product.precision.dY, product.precision.dD});   // 20261005 ZJH BK 区
    // 20261005 ZJH 整数化越界编不出（D-013）：不写数据、回失败
    if (vecBk.empty()) {
        replyResult(BvCmd::FGAL, BvResultKind::Fail);    // 20261031 ZJH 回失败，不写 BK 区
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FGAL, BvResultKind::Ok, vecBk);   // 20261005 ZJH BK → [14, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FALL（15/40）设精度：寄存器版读备用轴位 B+22 当 [X, Y, D]，三项都 > 0 才写入，**不落盘**（FSSV 才存）
// ============================================================================
void AlignEngine::cmdFall(const BvCommand&) {
    // 20261005 ZJH 品种不可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FALL, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;       // 20261031 ZJH 回完结束
    }
    Axis3 v;          // 20261005 ZJH 读到的设定值
    BvIoReport rep;   // 20261005 ZJH 读的结果
    // 20261005 ZJH 读备用轴位（MPSB，不排 YXD，K-19）。失败：BV 文案借「设置补偿失败」；X-56【修】回失败（BV 测试旗门控不回）
    if (!m_pLink->readBackupAxis(&v, &rep)) {
        noteIoError(rep);  // 20261031 ZJH 记下这次通信错误
        // 20261031 ZJH 记错误码：读备用轴位失败，带上通信层原因
        setError(AlignErrCode::SetAlignOffSetFail, {}, QCoreApplication::translate("AlignEngine", "读备用轴位失败：%1").arg(rep.strMsg));
        replyResult(BvCmd::FALL, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;            // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 有非正值：eAlignPrecisionIsNegative
    if (v.dX <= 0.0 || v.dY <= 0.0 || v.dD <= 0.0) {
        // 20261031 ZJH 记错误码：精度有非正值，带上读到的三项
        setError(AlignErrCode::AlignPrecisionIsNegative, {},
                 QCoreApplication::translate("AlignEngine", "精度 X/Y/D = %1 / %2 / %3").arg(v.dX).arg(v.dY).arg(v.dD));
        replyResult(BvCmd::FALL, BvResultKind::Fail);     // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    ProductOverlay& overlay = m_mapOverlay[m_nProduct];   // 20261005 ZJH 当前品种的内存改动
    overlay.bPrecision = true;                            // 20261005 ZJH 改了精度
    overlay.dX = v.dX;                                    // 20261005 ZJH X
    overlay.dY = v.dY;                                    // 20261005 ZJH Y
    overlay.dD = v.dD;                                    // 20261005 ZJH D
    replyResult(BvCmd::FALL, BvResultKind::Ok);           // 20261005 ZJH [15, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FGAC（16/41）取最多次数：[码, R, 次数] → 触发
// ============================================================================
void AlignEngine::cmdFgac(const BvCommand&) {
    AlignProduct product;   // 20261005 ZJH 当前品种
    // 20261005 ZJH 品种不可用：X-57【修】回 [16, −1, 0]（BV 品种为空时不回）
    if (!productAvailable(&product)) {
        replyResult(BvCmd::FGAC, BvResultKind::Fail, {}, {0});                       // 20261031 ZJH 回失败，次数字段填 0
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FGAC, BvResultKind::Ok, {}, {product.precision.nMaxTimes});   // 20261005 ZJH [16, 0, 次数]
}

// ============================================================================
// 20261005 ZJH FALC（17/42）设最多次数：P1 原值（不减 1，S-REG-05），1..50 才写入，**不落盘**
// ============================================================================
void AlignEngine::cmdFalc(const BvCommand& cmd) {
    // 20261005 ZJH 品种不可用：X-57【修】回失败
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FALC, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                      // 20261031 ZJH 回完结束
    }
    const int nTimes = cmd.anP[0];   // 20261005 ZJH 次数（原值）
    // 20261005 ZJH 越界：eSetAlignerMaxTimeFail；X-57【修】回失败（BV 测试旗门控不回）
    if (nTimes < 1 || nTimes > kAlignMaxAlignTimes) {
        // 20261031 ZJH 记错误码：次数越界，带上允许范围
        setError(AlignErrCode::SetAlignerMaxTimeFail, {}, QCoreApplication::translate("AlignEngine", "次数 %1 不在 1..%2").arg(nTimes).arg(kAlignMaxAlignTimes));
        replyResult(BvCmd::FALC, BvResultKind::Fail);     // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    ProductOverlay& overlay = m_mapOverlay[m_nProduct];   // 20261005 ZJH 当前品种的内存改动
    overlay.bMaxTimes = true;                             // 20261005 ZJH 改了次数
    overlay.nMaxTimes = nTimes;                           // 20261005 ZJH 次数
    replyResult(BvCmd::FALC, BvResultKind::Ok);           // 20261005 ZJH [17, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FGOF（18/50）取补偿：P1−1，−1 = 基础补偿，0..24 = 补偿表；越界 eAlignOffsetIndexIsErr，BK 写 0
// ============================================================================
void AlignEngine::cmdFgof(const BvCommand& cmd) {
    AlignProduct product;   // 20261005 ZJH 当前品种
    // 20261005 ZJH 品种不可用
    if (!productAvailable(&product)) {
        // 20261031 ZJH 回失败，BK 区写全 0
        replyResult(BvCmd::FGOF, BvResultKind::Fail, backupFrame(Axis3{}));
        return;  // 20261031 ZJH 回完结束
    }
    const int nIndex = bvParamIndex(cmd.anP[0]);   // 20261005 ZJH 补偿号
    // 20261005 ZJH 越界
    if (nIndex < -1 || nIndex >= kOffsetGroupCount) {
        // 20261031 ZJH 记错误码：补偿号越界，带上 PLC 写来的原值
        setError(AlignErrCode::AlignOffsetIndexErr, {}, QCoreApplication::translate("AlignEngine", "补偿号 %1 超出范围").arg(cmd.anP[0]));
        // 20261031 ZJH 回失败，BK 区写全 0
        replyResult(BvCmd::FGOF, BvResultKind::Fail, backupFrame(Axis3{}));
        return;  // 20261031 ZJH 回完结束
    }
    const OffsetEntry entry = (nIndex == -1) ? product.baseOffset : product.arrOffset[static_cast<std::size_t>(nIndex)];   // 20261005 ZJH 取值
    const std::vector<BvFrame> vecBk = backupFrame(Axis3{entry.dX, entry.dY, entry.dD});   // 20261005 ZJH BK 区
    // 20261005 ZJH 编不出（D-013）
    if (vecBk.empty()) {
        replyResult(BvCmd::FGOF, BvResultKind::Fail);    // 20261031 ZJH 回失败，不写 BK 区
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FGOF, BvResultKind::Ok, vecBk);   // 20261005 ZJH BK → [18, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FOFS（19/51）设补偿：P1−1；寄存器版读备用轴位 B+22 当 [X, Y, D]；|v| 超上限拒；**落盘**
// ============================================================================
void AlignEngine::cmdFofs(const BvCommand& cmd) {
    // 20261005 ZJH 品种不可用
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FOFS, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;       // 20261031 ZJH 回完结束
    }
    const int nIndex = bvParamIndex(cmd.anP[0]);   // 20261005 ZJH 补偿号
    Axis3 v;          // 20261005 ZJH 读到的补偿
    BvIoReport rep;   // 20261005 ZJH 读的结果
    // 20261005 ZJH 读备用轴位失败：BV 这里直接回失败（不门控）
    if (!m_pLink->readBackupAxis(&v, &rep)) {
        noteIoError(rep);  // 20261031 ZJH 记下这次通信错误
        // 20261031 ZJH 记错误码：读备用轴位失败，带上通信层原因
        setError(AlignErrCode::SetAlignOffSetFail, {}, QCoreApplication::translate("AlignEngine", "读备用轴位失败：%1").arg(rep.strMsg));
        replyResult(BvCmd::FOFS, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;            // 20261031 ZJH 回完结束
    }
    const OffsetEntry& lim = m_ws.options.offsetMax;   // 20261005 ZJH 补偿上限（OffsetMaxX/Y/D）
    // 20261005 ZJH |v| > 上限即拒（严格大于；上限为负时恒拒，照收，见 AlignPlatformOptions 注释）
    if (std::fabs(v.dX) > lim.dX || std::fabs(v.dY) > lim.dY || std::fabs(v.dD) > lim.dD) {
        // 20261031 ZJH 记错误码：补偿超出上限，带上读到的值与上限
        setError(AlignErrCode::BeyondAlignOffSetRange, {},
                 QCoreApplication::translate("AlignEngine", "补偿 %1 / %2 / %3 超出上限 %4 / %5 / %6").arg(v.dX).arg(v.dY).arg(v.dD).arg(lim.dX).arg(lim.dY).arg(lim.dD));
        replyResult(BvCmd::FOFS, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 补偿号非法（−1 以外的负数或 ≥ 25）：BV SetAlignerOffset 返回假 → eSetAlignOffSetFail
    if (nIndex != -1 && (nIndex < 0 || nIndex >= kOffsetGroupCount)) {
        // 20261031 ZJH 记错误码：设补偿失败，补偿号越界
        setError(AlignErrCode::SetAlignOffSetFail, {}, QCoreApplication::translate("AlignEngine", "补偿号 %1 超出范围").arg(cmd.anP[0]));
        replyResult(BvCmd::FOFS, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    const OffsetEntry entry{v.dX, v.dY, v.dD};   // 20261005 ZJH 新补偿
    QString strErr;                              // 20261005 ZJH 落盘失败原因
    // 20261005 ZJH 写入并落盘（BV SaveProductDataInfo 整份写：连同 FALL / FALC 的内存改动一起）
    if (!persistProduct(m_nProduct, &entry, nIndex, &strErr)) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记错误码：存品种失败，带上原因
        replyResult(BvCmd::FOFS, BvResultKind::Fail);             // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FOFS, BvResultKind::Ok);   // 20261005 ZJH [19, 0] → 触发
}

// ============================================================================
// 20261005 ZJH FGPO（67/76）取最近一次产品偏差 P：无检查、恒成功（VA.cpp:62077-62095）；BK [X, Y, D] → [码, 0] → 触发
// ============================================================================
void AlignEngine::cmdFgpo(const BvCommand&) {
    // 20261005 ZJH 没对过位：对位工具里的初值 0。
    // 20261006 ZJH P2-2b 评审 m9：照 BV GetAlignProductOffset（BAT:31917-31940）现取对位工具里的产品偏差、按轴向取反——对位求解前它被清 0
    //（求解失败就保持 0），FAFO 计算步用它的求解结果覆盖；不再取「最近一次成功对位的 P」（两者只在这两种情形下不同）
    const Pose p = productOffsetOutput(m_poseRawProduct, m_ws.platform);
    const std::vector<BvFrame> vecBk = backupFrame(Axis3{p.dX, p.dY, p.dDeg});   // 20261005 ZJH BK 区
    // 20261005 ZJH 编不出（D-013）
    if (vecBk.empty()) {
        replyResult(BvCmd::FGPO, BvResultKind::Fail);    // 20261031 ZJH 回失败，不写 BK 区
        return;  // 20261031 ZJH 回完结束
    }
    replyResult(BvCmd::FGPO, BvResultKind::Ok, vecBk);   // 20261005 ZJH BK → [67, 0] → 触发
}

}  // namespace quartz::align
