// 20261006 ZJH BetterVision 对位复刻 P2-2b：跨 PC 目标与其余 P2 指令——FGTW / FGTP、FGAP / FGTC、FTGG / FOBG、FWLD / FWDR / FGOW、FSPE、FCPI、
// FPEP / FPCP / FPRN。
// 规格：03 §1.7「目标来源」、§2.10 / §2.11 / §2.14 / §2.24 / §2.28–§2.30 / §2.34 / §2.35 / §2.39 / §2.41 / §2.43、§4.1；
//       05 §6.7（产品名字节串）、§10.1（临时区块布局）；10 章 S-CMD-16 / 17、S-SNP-11、03-AC-18、05-AC-28、QZ-20、X-22 / X-31 / X-55 / X-56 / X-57。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）41340-41662（读跨 PC 目标）、32625-33430（FGTW）、35144-35854（FGTP）、26153-26887（FGAP）、
//     17307-17810（FGTC）、17815-17982（FTGG）、25961-26149（FOBG）、63878-64468（FWLD / FWDR / FGOW）、50512-50758（FSPE）、
//     50760-50874（FCPI）、42393-43495（FPEP / FPCP / FPRN）；CommProtocolXYDFast.cpp（下称 P）15537-15715（41 / 33 双字的解析）。
//
// 临时区 T 的两种块（都按 N ≤ 4 设计，读方向固定长度，05 §10.1）：
//   · 图像坐标块 41 = 1 + 7·4 + 3·4：[n, (位置, x, y, 辅0x, 辅0y, 辅1x, 辅1y)×n, (位置, 轴X, 轴Y)×n]——FGTP 写、跨 PC 模式 2 读（轴 D 不传，读成 0）；
//   · 平台坐标块 33 = 1 + 4·4 + 4·4：[n, (位置, X, Y, D)×n, (位置, 轴X, 轴Y, 轴D)×n]——FGTW 写、跨 PC 模式 1 读。
//   位置号 0 起原样（03 §5 裁定 8）；计数与位置号用 e_U = 0，坐标与轴位按物理轴的指数；数据帧不排 YXD（K-19）。
//
// 已登记的偏离（差异登记表 P2-2b）：
//   · X-22【修】FTGG / FOBG / FWLD / FWDR / FGOW 的成功回复回到收到指令的口、字段不错位（BV 漏传口号：写口 1、R = (int)x、字段错位，FWDR 半径根本没写出）；
//   · X-31【修】FGOW 成功不把其它位置的对象 OK 置真；
//   · FGTW / FGTP 定位失败 T 不写（03 §2.41 / 05 §10.1 写的「失败时只写 [0]」与 BV 源码不符：失败分支直接返回、不调带数据的回复，订正规格）；
//   · 跨 PC 读回的个数超出临时区块（> 4 组）回失败（BV 越界读）；FAAL 模式 2 位置号越界回失败（X-57，BV 不回复）；
//   · FGTC / 单位置 FCHB 的候补终点 5（越界一格，D17）按 4；
//   · FCPI 工位号上限按实际工位数（QZ-20，BV 只认 0..4）；FPEP 小品种越界等被测试旗门控的不回复改回失败（X-56）；
//   · FWLD / FWDR / FGOW 的平台坐标换算不出时回失败（8015），不沿用 K-11 旧值；
//   · FPEP / FPCP 对定位模板的动作（BV 删 / 拷模板目录）只发事件，由组合根 / 界面接（P2-5）。
// 20261006 ZJH P2-2b 评审修正（差异登记表「P2-2b 评审修正」）：FXYA 不读跨 PC 目标、读平台坐标旗粘滞（M1）；FSPE 切曝光失败回失败（M4，D-145）；
//   FGTW / FGTP 扩展号照分发器、不做目标缺省填充、FGTP 不查目标工具（M5 / m2 / m3）；FGAP 切曝光候补 = P2−1 原值（M8）；FWDR 位置号 4 取均值（m1）；
//   FGOW 不切曝光、成功才落盘（m4）；FTGG / FOBG / FCPI 预检补齐（m5，D-146）；FAAC / FAFO 跨 PC 越界码照 BV（m6）；FGTW 的 8015 登记（m11，D-147）。
#include "AlignEngine.h"
#include "AlignPixelToPlatform.h"   // imageToPlatformSlot、objectPlatformPosForAlign：平台坐标
#include "BvNumeric.h"              // bvPackDouble、bvUnpack：数值整数化与还原
#include <QCoreApplication>         // QCoreApplication::translate：报错在产生处翻译
#include <QElapsedTimer>            // 20261007 ZJH P2 收口 M2：等品种动作回执的计时
#include <algorithm>                // 20261007 ZJH std::max
#include <cmath>                    // std::abs、std::hypot

namespace quartz::align {

namespace {

constexpr int kCrossPcImageBlock = 41;      // 20261006 ZJH 跨 PC 模式 2 读的双字数（目标图像坐标 + 轴位，P:15537）
constexpr int kCrossPcPlatformBlock = 33;   // 20261006 ZJH 跨 PC 模式 1 读的双字数（目标平台坐标 + 轴位，P:15581）
constexpr int kCrossPcMaxCount = 4;         // 20261006 ZJH 两种块都只放得下 4 组（N ≤ 4 设计）
constexpr int kProductNameMax = 20;         // 20261006 ZJH FPRN 名字最长 20 个字符（P3 = 0 视为 20）
constexpr int kProductOpPollMs = 20;        // 20261007 ZJH P2 收口 M2：等品种动作回执的查询间隔（同手动选点；也是停止标志的最长响应时间）

// 20261006 ZJH 一个物理量按指数整数化（失败 = 越界 / 非有限）
bool packValue(double dValue, int nExp, std::vector<std::int32_t>* pvec) {
    std::int32_t n = 0;   // 20261006 ZJH 结果
    // 20261006 ZJH 整数化失败
    if (bvPackDouble(dValue, nExp, &n) != AlignStatus::Ok) {
        return false;     // 20261031 ZJH 失败，不追加
    }
    pvec->push_back(n);   // 20261006 ZJH 追加
    return true;          // 20261006 ZJH 成功
}

}  // namespace

// ============================================================================
// 20261006 ZJH 跨 PC 目标（S-CMD-16、03 §1.7「目标来源」）
// ============================================================================

bool AlignEngine::targetPlatformOf(const AlignInput& in, int nPos, CoordPos* pOut) const {
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH 位置越界
    if (nPos < 0 || nPos >= nN || nPos >= in.vecTarget.size()) {
        // 20261031 ZJH 越界：换算不了
        return false;
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 当前品种的标定
    // 20261006 ZJH 没有标定
    if (!pRec) {
        return false;                  // 20261031 ZJH 没有标定：换算不了
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 结果槽
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 拷出全部标定槽结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收集该槽标定结果
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 拷出各位置的标定参数
        vecParam.push_back(pos.param);                   // 20261031 ZJH 收集该位置参数
    }
    SlotLayout sl;                                       // 20261006 ZJH 槽布局（同对位计算）
    sl.nMarkNum = nN;                                    // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();           // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;          // 20261006 ZJH 扩展最大号
    sl.bSeparate = m_ws.bTargetObjectSeparate;           // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;    // 20261006 ZJH 目标自标定模式
    const AlignSearchSlot& slot = in.vecTarget[nPos];    // 20261006 ZJH 该位置的目标像点与拍照轴位
    // 20261006 ZJH 槽 c = i + N·e（BV GetTargetMarkPlatformPos 的一个位置）
    return imageToPlatformSlot(vecCalib, vecParam, m_ws.platform, sl, nPos + nN * m_nExProductIndex, slot.coord, slot.axisPlatform, pOut) == AlignStatus::Ok;
}

// 20261031 ZJH 按跨 PC 目标来源读临时区：模式 2 写目标像点，模式 1 写目标平台坐标，本机或调用方不认该模式时直接返回本机
AlignEngine::CrossPcResult AlignEngine::loadCrossPcTarget(AlignInput* pIn, AlignErrCode eErrPlatform, AlignErrCode eErrImage, bool bPlatformModeOnly) {
    const int nMode = m_ws.options.nTarInfoCommModeInDiffPc;   // 20261006 ZJH 目标来源：0 本机 / 1 平台坐标 / 2 图像坐标
    // 20261006 ZJH P2-2b 评审 M1：对位工具的读平台坐标旗在读之前按模式置——模式 1 真（SetIsReadTargetPlatformPos(TRUE)），其余假（模式 2 与本机分支
    // 都调 FALSE；FAFO 计算步模式 2 走 else 分支同样置假）。读失败也不撤回（BV 同），之后不读的 FXYA 看到的就是它
    m_bToolReadTargetPlat = (nMode == 1);
    // 20261006 ZJH 本机目标（或调用方只认模式 1 而配置不是 1）：调用方自己查「目标已拍好」
    if (nMode == 0 || (bPlatformModeOnly && nMode != 1)) {
        return CrossPcResult::Local;  // 20261031 ZJH 本机目标
    }
    const bool bImage = (nMode == 2);                                        // 20261006 ZJH 模式 2：图像坐标
    const int nDwords = bImage ? kCrossPcImageBlock : kCrossPcPlatformBlock;  // 20261006 ZJH 读多少个双字
    const int nTemp = m_pLink->options().areas.nTempAddr;                    // 20261006 ZJH 临时区 T
    std::vector<std::int32_t> vecRaw;                                        // 20261006 ZJH 读回的整数
    BvIoReport rep;                                                          // 20261006 ZJH 读结果
    // 20261006 ZJH 读失败（不重试，BV 同）：按通信失败
    if (!m_pLink->readAbsoluteDwords(nTemp, nDwords, &vecRaw, &rep)) {
        noteIoError(rep);  // 20261031 ZJH 记通信状态
        // 20261031 ZJH 按通信错误种类记码并带临时区地址与原因
        setError(ioErrorCode(rep.eError), {}, QCoreApplication::translate("AlignEngine", "读跨 PC 目标（临时区 %1）失败：%2").arg(nTemp).arg(rep.strMsg));
        return CrossPcResult::Failed;  // 20261031 ZJH 读失败
    }
    // 20261006 ZJH 个数不对（端口实现错）：按解析失败
    if (static_cast<int>(vecRaw.size()) != nDwords) {
        // 20261031 ZJH 记解析失败
        setError(AlignErrCode::CommProRegAnalysizeReadDataErr, {}, QCoreApplication::translate("AlignEngine", "跨 PC 目标块长度不对"));
        return CrossPcResult::Failed;  // 20261031 ZJH 读失败
    }
    const int nCount = vecRaw[0];   // 20261006 ZJH 组数 n
    // 20261006 ZJH 组数超出块（> 4）或为负：BV 越界读（【修】回失败）
    if (nCount < 0 || nCount > kCrossPcMaxCount) {
        // 20261031 ZJH 记解析失败并带组数上限
        setError(AlignErrCode::CommProRegAnalysizeReadDataErr, {},
                 QCoreApplication::translate("AlignEngine", "跨 PC 目标组数 %1 超出临时区（最多 %2 组）").arg(nCount).arg(kCrossPcMaxCount));
        return CrossPcResult::Failed;                // 20261031 ZJH 读失败
    }
    const BvUnitExp& exp = m_pLink->options().exp;   // 20261006 ZJH 生效倍率指数
    const int nN = positionNum();                     // 20261006 ZJH 位置数
    // 20261031 ZJH 一组解出的跨 PC 目标
    struct Item {
        int nPos = -1;     // 20261006 ZJH 位置号（0 起原样）
        CoordPos coord;    // 20261006 ZJH 图像坐标（模式 2，含两个辅助点）或平台坐标（模式 1，角 = D）
        Axis3 axis;        // 20261006 ZJH 拍照轴位
    };
    std::vector<Item> vecItems;   // 20261006 ZJH 解出的各组
    // 20261006 ZJH 逐组解析（P:15626-15715 / 15717 起）
    for (int i = 0; i < nCount; ++i) {
        Item it;   // 20261006 ZJH 一组
        if (bImage) {  // 20261031 ZJH 模式 2：图像坐标块
            const int b = 1 + 7 * i;                    // 20261006 ZJH 第 i 点的起点（7 个值）
            const int a = 1 + 7 * nCount + 3 * i;       // 20261006 ZJH 第 i 点的轴位起点（3 个值：位置号不读）
            it.nPos = vecRaw[static_cast<std::size_t>(b)];                                                       // 20261006 ZJH 位置号
            it.coord.vPos = Vec2{bvUnpack(vecRaw[static_cast<std::size_t>(b + 1)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(b + 2)], exp.nY)};       // 20261006 ZJH x、y
            it.coord.arrAux[0] = Vec2{bvUnpack(vecRaw[static_cast<std::size_t>(b + 3)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(b + 4)], exp.nY)};  // 20261006 ZJH 辅助点 0
            it.coord.arrAux[1] = Vec2{bvUnpack(vecRaw[static_cast<std::size_t>(b + 5)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(b + 6)], exp.nY)};  // 20261006 ZJH 辅助点 1
            it.axis = Axis3{bvUnpack(vecRaw[static_cast<std::size_t>(a + 1)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(a + 2)], exp.nY), 0.0};       // 20261006 ZJH 轴 X、Y（D 不传）
        } else {  // 20261031 ZJH 模式 1：平台坐标块
            const int b = 1 + 4 * i;                    // 20261006 ZJH 第 i 点（位置, X, Y, D）
            const int a = 1 + 4 * nCount + 4 * i;       // 20261006 ZJH 第 i 点的轴位（位置, 轴X, 轴Y, 轴D）
            it.nPos = vecRaw[static_cast<std::size_t>(b)];                                                       // 20261006 ZJH 位置号
            it.coord.vPos = Vec2{bvUnpack(vecRaw[static_cast<std::size_t>(b + 1)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(b + 2)], exp.nY)};   // 20261006 ZJH 平台 X、Y
            it.coord.dAngle = bvUnpack(vecRaw[static_cast<std::size_t>(b + 3)], exp.nD);                                                                    // 20261006 ZJH 平台 D
            // 20261031 ZJH 解出轴 X、Y、D
            it.axis = Axis3{bvUnpack(vecRaw[static_cast<std::size_t>(a + 1)], exp.nX), bvUnpack(vecRaw[static_cast<std::size_t>(a + 2)], exp.nY),
                            bvUnpack(vecRaw[static_cast<std::size_t>(a + 3)], exp.nD)};                                                                     // 20261006 ZJH 轴位
        }
        // 20261006 ZJH 位置号必须在目标那一半 [N/2, N)；先全部核对再写（BV 逐个写、遇错返回，结局相同：回失败）
        if (it.nPos < nN / 2 || it.nPos >= nN) {
            const AlignErrCode eCode = bImage ? eErrImage : eErrPlatform;   // 20261006 ZJH 这条指令、这个模式记的码
            const QString strWhy = QCoreApplication::translate("AlignEngine", "跨 PC 读回的目标位置号 %1 不在 [%2, %3)").arg(it.nPos).arg(nN / 2).arg(nN);   // 20261006 ZJH 原因
            // 20261006 ZJH 评审 m6：码给 Ok = BV 不设码（FAAC 模式 1，VA:6003：错误码停在读临时区时置的 eOK）——只记日志
            if (eCode == AlignErrCode::Ok) {
                setError(AlignErrCode::Ok);  // 20261031 ZJH 只记成功并留日志
                logProcess(strWhy);          // 20261031 ZJH 日志记下原因
            } else {  // 20261031 ZJH 记该指令该模式的错误码
                setError(eCode, {it.nPos}, strWhy);  // 20261031 ZJH 带位置号与原因
            }
            return CrossPcResult::Failed;            // 20261031 ZJH 读失败
        }
        vecItems.push_back(it);   // 20261006 ZJH 收下
    }
    // 20261006 ZJH 模式 2：像点与轴位写进目标工作槽与对位输入（写目标轴位、临时轴位、m_mpTargetMarkImagePos，SetTargetMarkSearchResults）
    if (bImage) {
        pIn->bReadTargetPlatform = false;   // 20261006 ZJH SetIsReadTargetPlatformPos(FALSE)
        for (const Item& it : vecItems) {   // 20261031 ZJH 逐组写进工作槽
            AlignSearchSlot& slot = m_search.vecTarget[it.nPos];   // 20261006 ZJH 工作槽
            slot.coord = it.coord;                                 // 20261006 ZJH 像点（角 0、辅助点 0/1）
            slot.bValid = true;                                    // 20261006 ZJH OK
            slot.axisPlatform = it.axis;                           // 20261006 ZJH 轴位
            m_vecTargetAxisKnown[it.nPos] = true;                  // 20261006 ZJH 轴位槽有值了
            pIn->vecTarget[it.nPos] = slot;                        // 20261006 ZJH 对位输入同步
        }
        // 20261031 ZJH 日志记下读到几组图像坐标
        logProcess(QCoreApplication::translate("AlignEngine", "跨 PC：从临时区读到 %1 组目标图像坐标").arg(nCount));
        return CrossPcResult::Loaded;   // 20261006 ZJH 成功
    }
    // 20261006 ZJH 模式 1：对位输入改用平台坐标（SetIsReadTargetPlatformPos(TRUE)）。先按工作槽现算全部位置（BV 先把工具里旧平台坐标的 OK 全部置真），
    // 再用读回的覆盖；现算不出的位置标「没有值」（BV 拿旧值，Quartz 对位时报 −8）
    pIn->bReadTargetPlatform = true;
    pIn->vecTargetPlat = QVector<CoordPos>(nN);  // 20261031 ZJH 先建 N 个平台坐标
    pIn->vecTargetPlatOk = QVector<bool>(nN, false);  // 20261031 ZJH 先全部标成没有值
    for (int p = 0; p < nN; ++p) {                    // 20261031 ZJH 逐个位置按工作槽现算
        CoordPos c;   // 20261006 ZJH 现算的平台坐标
        pIn->vecTargetPlatOk[p] = targetPlatformOf(*pIn, p, &c);  // 20261031 ZJH 现算成功才有值
        pIn->vecTargetPlat[p] = c;                    // 20261031 ZJH 写入现算结果
    }
    // 20261006 ZJH 读回的覆盖（平台坐标 + 轴位；轴位同步写进工作槽，BV SetTargetPlatformPos）
    for (const Item& it : vecItems) {
        pIn->vecTargetPlat[it.nPos] = it.coord;                  // 20261006 ZJH 平台坐标（没有辅助点）
        pIn->vecTargetPlatOk[it.nPos] = true;                    // 20261006 ZJH 有值
        pIn->vecTarget[it.nPos].axisPlatform = it.axis;          // 20261006 ZJH 对位输入的目标轴位（轴修正用）
        m_search.vecTarget[it.nPos].axisPlatform = it.axis;      // 20261006 ZJH 工作槽轴位
        m_vecTargetAxisKnown[it.nPos] = true;                    // 20261006 ZJH 有值了
    }
    // 20261006 ZJH 评审 M1：读回后的整组坐标交给对位工具（BV SetTargetMarkPlatformPos）——之后不读临时区的 FXYA 在旗为真时沿用它们
    m_vecToolTargetPlat = pIn->vecTargetPlat;
    m_vecToolTargetPlatOk = pIn->vecTargetPlatOk;  // 20261031 ZJH 有没有值一并交给对位工具
    // 20261031 ZJH 日志记下读到几组平台坐标
    logProcess(QCoreApplication::translate("AlignEngine", "跨 PC：从临时区读到 %1 组目标平台坐标").arg(nCount));
    return CrossPcResult::Loaded;   // 20261006 ZJH 成功
}

// 20261031 ZJH FXYA 用：对位输入沿用对位工具里上一条对位指令留下的读平台坐标旗与坐标
void AlignEngine::applyStickyTargetPlatform(AlignInput* pIn) const {
    // 20261006 ZJH P2-2b 评审 M1：FXYA 不调 SetIsReadTargetPlatformPos，对位工具里的旗与坐标是上一条对位指令留下的
    pIn->bReadTargetPlatform = m_bToolReadTargetPlat;   // 20261006 ZJH 旗
    // 20261006 ZJH 旗为假：本机目标，坐标用不到
    if (!m_bToolReadTargetPlat) {
        return;  // 20261031 ZJH 不用平台坐标
    }
    const int nN = positionNum();                        // 20261006 ZJH 位置数
    pIn->vecTargetPlat = m_vecToolTargetPlat;            // 20261006 ZJH 上一次读回的坐标
    pIn->vecTargetPlatOk = m_vecToolTargetPlatOk;        // 20261006 ZJH 各点有没有值
    // 20261006 ZJH 旗为真却从没读成过（读临时区失败在先）：按 N 个「没有值」补齐（对位时报 −8；BV 用对位工具里更早的旧坐标，差异登记）
    if (pIn->vecTargetPlat.size() != nN || pIn->vecTargetPlatOk.size() != nN) {
        pIn->vecTargetPlat = QVector<CoordPos>(nN);      // 20261031 ZJH 按位置数重建
        pIn->vecTargetPlatOk = QVector<bool>(nN, false);  // 20261031 ZJH 全部标成没有值
    }
}

// ============================================================================
// 20261006 ZJH FGTW（91/91）/ FGTP（93/93）拍目标、写临时区（03 §2.41 / §2.43、05-AC-28）
// ============================================================================

void AlignEngine::cmdFgtw(const BvCommand& cmd) {
    crossPcTargetSnap(cmd, false);   // 20261006 ZJH 平台坐标版
}

// 20261031 ZJH FGTP：拍目标并把像素坐标写进临时区
void AlignEngine::cmdFgtp(const BvCommand& cmd) {
    crossPcTargetSnap(cmd, true);    // 20261006 ZJH 像素坐标版
}

// 20261031 ZJH FGTW 与 FGTP 共用：拍目标，按平台坐标或像素坐标写临时区供另一台 PC 读
void AlignEngine::crossPcTargetSnap(const BvCommand& cmd, bool bPixel) {
    const BvCmd eCmd = cmd.eCmd;   // 20261006 ZJH 指令
    // 20261006 ZJH 多目标号（nP3−1，开着多目标时；越出 [0,8) 归 0）
    if (m_ws.options.bEnableMultiTarget) {
        m_nMultiTargetIndex = bvClampMultiTarget(bvParamIndex(cmd.anP[2]));  // 20261031 ZJH 取并钳位多目标号
    }
    // 20261006 ZJH P2-2b 评审 M5：扩展号照分发器（寄存器协议分支 VA:4924-4952 FGTW、5100-5130 FGTP），在执行体之前、不看品种：开着多标定扩展时一定设——
    // 开 TargetSearchExProduct 且 nP4−1 ∈ [0, 扩展数 + 1] 用它（交对位工具时 = 扩展数 + 1 再归 0），越界设 0、不回失败；没开 TargetSearchExProduct 设 0。
    // 执行体不再校验（与 FTGT 不同，修前照 FTGT 越界回 5000）；没开多标定扩展时不动（粘滞）
    if (extensionEnabled()) {
        const int nEx = bvParamIndex(cmd.anP[3]);   // 20261006 ZJH nP4−1
        const bool bUse = m_ws.options.bTargetSearchExProduct && nEx >= 0 && nEx <= m_ws.nCalibExtensionNum + 1;   // 20261006 ZJH 号合法才用
        m_nExProductIndex = bUse ? clampExIndex(nEx) : 0;   // 20261006 ZJH SetAlignExProductIndex（否则「参数异常默认参数」0）
    }
    // 20261006 ZJH 入口预检：品种可用
    if (!productAvailable(nullptr)) {
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                        // 20261031 ZJH 结束本指令
    }
    BvPositionOptions po;              // 20261006 ZJH 位置码展开选项
    po.nPositionNum = positionNum();   // 20261006 ZJH N
    BvPositionSet set;                 // 20261006 ZJH 展开结果
    // 20261006 ZJH 位置码：FGTW 认 0–3 / 4 / 11 / 14–17，FGTP 不认 0–3（AC-11）；不认的码回失败（BV 两条都回）
    if (bvDecodePositionCode(eCmd, cmd.anP[0], po, &set) != BvPositionError::Ok) {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置码 P1 = %1 不支持").arg(cmd.anP[0]));
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                    // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH P2-2b 评审 m3：不做分离时的目标缺省填充——BV 只有 FTGT / FTGC / FCNO / FTOC / FCNT / FXYA 与手动目标搜索调
    // SetDefaultTargetSearchMarkPos，FGTW / FGTP 不调（修前照 FTGT 填，会把分离工位目标数组前半清成 (0,0,0)+OK）
    SnapSpec spec;                                         // 20261006 ZJH 拍照规格
    spec.eCmd = eCmd;                                      // 20261006 ZJH 指令
    spec.eSide = MarkSide::Target;                         // 20261006 ZJH 拍目标
    spec.vecPos = set.vecPos;                              // 20261006 ZJH 位置
    spec.eRule = CandidateRule::ProductFromStart;          // 20261006 ZJH 只看产品开关，起点按规则 S（03 §1.5 表）
    spec.nStartRaw = bvParamIndex(cmd.anP[1]);             // 20261006 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);       // 20261006 ZJH 规则 S
    spec.bExposureWithStart = true;                        // 20261006 ZJH 切曝光带候补号
    spec.bCheckTargetTool = true;                          // 20261006 ZJH 查目标工具（FGTW）
    spec.bCheckTool = !bPixel;                             // 20261006 ZJH P2-2b 评审 m2：FGTP 不查目标工具（VA:35207-35227 没有 CheckTargetSearchToolValid）
    spec.bWriteExSlots = true;                             // 20261006 ZJH 写扩展槽轴位
    spec.bDeferExImages = true;                            // 20261006 ZJH 扩展槽像点只在整次成功后拷（BV 失败分支直接返回）
    const SnapOutcome out = captureAndSearch(spec);        // 20261006 ZJH 拍照 + 定位（读一次轴，所有位置写同一个轴位）
    // 20261006 ZJH 预检 / 取轴 / 采图失败：回失败，T 不写
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                    // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 定位失败：只回 [码, −1]，T 不写、不落盘（BV 32678-33430 第 7 步「失败：回报 FALSE，返回」，回报函数「结果为真才写数据寄存器」；
    // 03 §2.41 的「失败写 [0]」已订正）
    if (!out.bSearchOk) {
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                   // 20261031 ZJH 结束本指令
    }
    setError(AlignErrCode::Ok);   // 20261006 ZJH 清掉同步 / 重试途中记下的 2032
    syncExImages(MarkSide::Target);   // 20261006 ZJH SetTempTargetMarkSearchResults_MultiEx（成功才拷）
    // 20261006 ZJH 多目标槽：第 k 槽 = 工作槽目标整份、OK（轴位已随拍照写过）
    if (m_ws.options.bEnableMultiTarget) {
        ensureP2Slots();              // 20261031 ZJH 补齐多目标槽
        AlignSearchMultiTarget& mt = m_vecMultiTarget[m_nMultiTargetIndex];   // 20261006 ZJH 当前多目标槽
        // 20261031 ZJH 逐个位置拷进多目标槽
        for (int p = 0; p < m_search.vecTarget.size() && p < mt.vecTarget.size(); ++p) {
            const Axis3 axisKeep = mt.vecTarget[p].axisPlatform;   // 20261006 ZJH 槽自己的轴位
            mt.vecTarget[p] = m_search.vecTarget[p];               // 20261006 ZJH 像点、OK、模板号
            mt.vecTarget[p].axisPlatform = axisKeep;               // 20261006 ZJH 轴位保留
        }
        mt.bOk = true;   // 20261006 ZJH m_vbMutiTargetMarkOK[k]
    }
    // 20261006 ZJH FGTW：一次搜齐全部目标位置时做距离 / 角度复核（FGTP 不做，03 §2.43）；不过回失败、不落盘
    if (!bPixel && !snapSizeChecks(spec)) {
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                   // 20261031 ZJH 结束本指令
    }
    persistSearch(true, false);   // 20261006 ZJH SaveTargetPosInfo（成功且复核通过之后，第 9 步；多目标槽随目标一起存）
    const BvUnitExp& exp = m_pLink->options().exp;   // 20261006 ZJH 生效倍率指数
    const int nCount = static_cast<int>(spec.vecPos.size());   // 20261006 ZJH 组数 n
    std::vector<std::int32_t> vecValues;   // 20261006 ZJH T 区数据
    vecValues.push_back(nCount);           // 20261006 ZJH [0] = n（e_U = 0）
    bool bPackOk = true;                   // 20261006 ZJH 整数化都成功
    if (bPixel) {  // 20261031 ZJH FGTP：像素坐标块
        // 20261006 ZJH FGTP：(位置, x, y, 辅0x, 辅0y, 辅1x, 辅1y)×n，像素乘 X / Y 倍率
        for (int p : spec.vecPos) {
            const CoordPos& c = m_search.vecTarget[p].coord;   // 20261006 ZJH 像点
            vecValues.push_back(p);                            // 20261006 ZJH 位置号 0 起原样
            // 20261031 ZJH 主点与两个辅助点逐项整数化追加
            bPackOk = bPackOk && packValue(c.vPos.dX, exp.nX, &vecValues) && packValue(c.vPos.dY, exp.nY, &vecValues) &&
                      packValue(c.arrAux[0].dX, exp.nX, &vecValues) && packValue(c.arrAux[0].dY, exp.nY, &vecValues) &&
                      packValue(c.arrAux[1].dX, exp.nX, &vecValues) && packValue(c.arrAux[1].dY, exp.nY, &vecValues);
        }
        // 20261006 ZJH (位置, 轴X, 轴Y)×n
        for (int p : spec.vecPos) {
            const Axis3& a = m_search.vecTarget[p].axisPlatform;   // 20261006 ZJH 拍照轴位
            vecValues.push_back(p);  // 20261031 ZJH 位置号原样
            // 20261031 ZJH 轴 X、Y 整数化追加
            bPackOk = bPackOk && packValue(a.dX, exp.nX, &vecValues) && packValue(a.dY, exp.nY, &vecValues);
        }
    } else {  // 20261031 ZJH FGTW：平台坐标块
        // 20261006 ZJH FGTW：取「检查用」平台坐标（BV GetTargetMarkPlatformPosForCheck），每个请求位置都要换算得出，否则 8015。
        // 20261006 ZJH P2-2b 评审 m11：BV ForCheck 换算不出也一律置 OK、沿用旧值，走不到 8015——Quartz 回失败不写 T（D-147【修】，§4.1 第 2 条）
        std::vector<CoordPos> vecPlat;   // 20261006 ZJH 全部位置的平台坐标
        std::vector<bool> vecOk;         // 20261006 ZJH 换算成功与否
        const bool bAny = targetPlatformAll(workingInput(), &vecPlat, &vecOk);   // 20261006 ZJH 现算
        for (int p : spec.vecPos) {      // 20261031 ZJH 先核每个位置都换算得出
            // 20261006 ZJH 换算不出
            if (!bAny || p < 0 || static_cast<std::size_t>(p) >= vecOk.size() || !vecOk[static_cast<std::size_t>(p)]) {
                // 20261031 ZJH 记 Mark 平台坐标无效并点名位置
                setError(AlignErrCode::GetIsMarkPlatformPosError, {p}, QCoreApplication::translate("AlignEngine", "目标位置 %1 的平台坐标换算不出").arg(p + 1));
                m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
                replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;                    // 20261031 ZJH 结束本指令
            }
        }
        // 20261006 ZJH (位置, X, Y, D)×n
        for (int p : spec.vecPos) {
            const CoordPos& c = vecPlat[static_cast<std::size_t>(p)];   // 20261006 ZJH 平台坐标
            vecValues.push_back(p);  // 20261031 ZJH 位置号原样
            // 20261031 ZJH 平台 X、Y、D 整数化追加
            bPackOk = bPackOk && packValue(c.vPos.dX, exp.nX, &vecValues) && packValue(c.vPos.dY, exp.nY, &vecValues) && packValue(c.dAngle, exp.nD, &vecValues);
        }
        // 20261006 ZJH (位置, 轴X, 轴Y, 轴D)×n
        for (int p : spec.vecPos) {
            const Axis3& a = m_search.vecTarget[p].axisPlatform;   // 20261006 ZJH 拍照轴位
            vecValues.push_back(p);  // 20261031 ZJH 位置号原样
            // 20261031 ZJH 轴 X、Y、D 整数化追加
            bPackOk = bPackOk && packValue(a.dX, exp.nX, &vecValues) && packValue(a.dY, exp.nY, &vecValues) && packValue(a.dD, exp.nD, &vecValues);
        }
    }
    // 20261006 ZJH 整数化越界（D-013）：回失败
    if (!bPackOk) {
        // 20261031 ZJH 记打包错误
        setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出临时区"));
        m_bTargetSucceed = false;  // 20261031 ZJH 目标已拍好置假
        replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                // 20261031 ZJH 结束本指令
    }
    m_bTargetSucceed = true;   // 20261006 ZJH 返回值赋给「目标已拍好」
    const std::vector<BvFrame> vecFrames = m_pLink->splitAbsoluteDwords(m_pLink->options().areas.nTempAddr, vecValues);   // 20261006 ZJH T 区（超长分包）
    replyResult(eCmd, BvResultKind::Ok, vecFrames);   // 20261006 ZJH T → [码, 0] → 触发
}

// ============================================================================
// 20261006 ZJH FGAP（24/16）/ FGTC（63/69）相对图像中心的偏差（03 §2.11 / §2.30、S-SNP-11、03-AC-18）
// ============================================================================

void AlignEngine::cmdFgap(const BvCommand& cmd) {
    imageCenterSnap(cmd, MarkSide::Object);   // 20261006 ZJH 对象
}

// 20261031 ZJH FGTC：拍目标，回相对图像中心的偏差
void AlignEngine::cmdFgtc(const BvCommand& cmd) {
    imageCenterSnap(cmd, MarkSide::Target);   // 20261006 ZJH 目标
}

// 20261031 ZJH FGAP 与 FGTC 共用：拍一个位置，回定位点相对图像中心的偏差
void AlignEngine::imageCenterSnap(const BvCommand& cmd, MarkSide eSide) {
    const BvCmd eCmd = cmd.eCmd;                          // 20261006 ZJH 指令
    const bool bTarget = (eSide == MarkSide::Target);     // 20261006 ZJH FGTC
    const int nPos = bvParamIndex(cmd.anP[0]);            // 20261006 ZJH P1−1 位置
    const int nTpl = bvParamIndex(cmd.anP[1]);            // 20261006 ZJH P2−1 模板
    // 20261006 ZJH 回复：先把 [dX, dY, 0] 按 X / Y / D 倍率写 B+64（像素也乘长度倍率、不排 YXD），再写结果、总是置触发
    auto reply = [&](BvResultKind eKind, const Axis3& d) {
        BvFrame frame;   // 20261006 ZJH MOVE_POS 帧
        // 20261006 ZJH 编不出（越界，D-013）：回失败、不带数据
        if (!m_pLink->frameMovePos(d, false, &frame)) {
            // 20261031 ZJH 记打包错误
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本次回复
        }
        replyResult(eCmd, eKind, {frame});          // 20261031 ZJH 带上 B+64 帧回复
    };
    // 20261006 ZJH 入口预检：品种可用
    if (!productAvailable(nullptr)) {
        reply(BvResultKind::Fail, Axis3());  // 20261031 ZJH 回失败、偏差 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 单位置，位置 ∈ [0, N)
    if (nPos < 0 || nPos >= positionNum()) {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置 P1 = %1 超出位置数").arg(cmd.anP[0]));
        reply(BvResultKind::Fail, Axis3());          // 20261031 ZJH 回失败、偏差 0
        return;  // 20261031 ZJH 结束本指令
    }
    SnapSpec spec;                                   // 20261006 ZJH 拍照规格
    spec.eCmd = eCmd;                                // 20261006 ZJH 指令
    spec.eSide = eSide;                              // 20261006 ZJH 侧
    spec.vecPos = {nPos};                            // 20261006 ZJH 单位置
    spec.bReadAxis = false;                          // 20261006 ZJH 不读轴位、不写轴位槽
    spec.bCheckTargetTool = bTarget;                 // 20261006 ZJH 查该侧工具
    if (bTarget) {  // 20261031 ZJH FGTC
        // 20261006 ZJH FGTC：只看产品候补开关，起点规则 S，有同步；终点 BV 是 5（D17【修】按 4）；重拍前再等目标延时
        spec.eRule = CandidateRule::ProductFromStart;  // 20261031 ZJH 只看产品候补开关
        spec.nStartRaw = nTpl;                       // 20261031 ZJH 起始候补原值 P2 减 1
        spec.start = bvDecodeCandidateStart(cmd.anP[1]);  // 20261031 ZJH 规则 S 解出的起点
        spec.bExposureWithStart = true;              // 20261006 ZJH 切曝光带起始候补（同 FTGC）
        spec.bRetryTargetDelay = true;               // 20261031 ZJH 重拍前再等目标延时
        spec.bWriteExSlots = true;                   // 20261006 ZJH 扩展槽像点（成功后拷；不写轴位槽、不写多目标槽）
        spec.bDeferExImages = true;                  // 20261031 ZJH 扩展槽像点整次成功后才拷
    } else {  // 20261031 ZJH FGAP
        // 20261006 ZJH FGAP（26490-26531）：产品候补关时 P2−1 只能是 0，否则参数错；开时 P2−1 ∈ [1,5) 只搜它，否则只搜 0
        const bool bCandidate = m_prodCmd.object.bCandidateEnable;   // 20261006 ZJH 产品候补开关
        if (!bCandidate && nTpl != 0) {  // 20261031 ZJH 候补没开却给了非零模板号
            // 20261031 ZJH 记参数错误并带收到的模板号
            setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "候补没开时模板 P2 只能是 1（收到 %1）").arg(cmd.anP[1]));
            reply(BvResultKind::Fail, Axis3());                      // 20261031 ZJH 回失败、偏差 0
            return;                      // 20261031 ZJH 结束本指令
        }
        spec.eRule = CandidateRule::FixedRange;      // 20261031 ZJH 固定区间
        spec.nFixedCand = (bCandidate && nTpl >= 1 && nTpl < kPosCandidateSlots) ? nTpl : 0;  // 20261031 ZJH 只搜这一个模板号
        spec.bRetryObjectDelay2 = true;              // 20261006 ZJH 重拍前再等延时 2（开着延时 2 时）
        // 20261006 ZJH P2-2b 评审 M8：切曝光的候补号是 P2−1 原值（CameraExposureSetting(…, nPatIndex)，VA:26312），与搜哪个模板无关：
        // P2 = 0（−1）参数错、整次不切；≥5 时 BV 取表外的开关全假 → 回到相机基准（applyTemplateExposure 同口径）
        spec.nStartRaw = nTpl;                       // 20261031 ZJH 切曝光用 P2 减 1 原值
        spec.bExposureRaw = true;                    // 20261031 ZJH 按原值切曝光
    }
    const SnapOutcome out = captureAndSearch(spec);  // 20261006 ZJH 采图 + 定位（含重试、手动选点）
    // 20261006 ZJH 预检 / 采图失败
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk || out.results.isEmpty()) {
        reply(BvResultKind::Fail, Axis3());          // 20261031 ZJH 回失败、偏差 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 定位失败（「第 n+1 个位置搜索失败」）
    if (!out.bSearchOk) {
        reply(BvResultKind::Fail, Axis3());  // 20261031 ZJH 回失败、偏差 0
        return;                   // 20261031 ZJH 结束本指令
    }
    setError(AlignErrCode::Ok);   // 20261006 ZJH 清掉途中的 2032
    // 20261006 ZJH 落盘：只在 SaveAlignPos 且（非自动对位或第 1 轮）时（26690-26694；FGTC 同）
    if (m_ws.options.bSaveAlignPos && objectPersistAllowed()) {
        persistSearch(bTarget, !bTarget);  // 20261031 ZJH FGTC 存目标、FGAP 存对象
    }
    // 20261006 ZJH FGTC 成功：工作槽目标拷进当前扩展槽
    if (bTarget) {
        syncExImages(MarkSide::Target);         // 20261031 ZJH 成功才拷
    }
    const PosResult& r = out.results.front();   // 20261006 ZJH 这个位置的结果（手动选点已写回）
    const int nCx = r.nImageWidth / 2;          // 20261006 ZJH ⌊W/2⌋（LONG 整除）
    const int nCy = r.nImageHeight / 2;         // 20261006 ZJH ⌊H/2⌋
    const Axis3 d{r.dX - nCx, r.dY - nCy, 0.0};  // 20261006 ZJH dX、dY、dD = 0
    // 20261006 ZJH 偏差超出图像：|dX| > 2⌊W/2⌋ 或 |dY| > 2⌊H/2⌋ → 2028（FGAP）/ 2030（FGTC），B+64 照写算出的偏差
    if (std::abs(d.dX) > 2.0 * nCx || std::abs(d.dY) > 2.0 * nCy) {
        // 20261031 ZJH 按侧记超出图像并带偏差
        setError(bTarget ? AlignErrCode::ImageCenterSizeWarn : AlignErrCode::ObjectImageSizeWarn, {nPos},
                 QCoreApplication::translate("AlignEngine", "相对图像中心的偏差 (%1, %2) 超出图像").arg(d.dX, 0, 'f', 3).arg(d.dY, 0, 'f', 3));
        reply(BvResultKind::Fail, d);  // 20261031 ZJH 回失败，B+64 照写偏差
        return;                        // 20261031 ZJH 结束本指令
    }
    reply(BvResultKind::Ok, d);   // 20261006 ZJH 成功
}

// ============================================================================
// 20261006 ZJH FTGG（23/33）/ FOBG（28/36）回读像点（03 §2.10 / §2.14、X-22【修】）
// ============================================================================

void AlignEngine::cmdFtgg(const BvCommand& cmd) {
    readBackImage(cmd, MarkSide::Target);   // 20261006 ZJH 目标
}

// 20261031 ZJH FOBG：回读对象像点
void AlignEngine::cmdFobg(const BvCommand& cmd) {
    readBackImage(cmd, MarkSide::Object);   // 20261006 ZJH 对象
}

// 20261031 ZJH 取某个位置的图像宽高：先用最近一次取到的，没有再问端口
bool AlignEngine::positionImageSize(int nPos, int* pnWidth, int* pnHeight) {
    ensureP2Slots();   // 20261006 ZJH 尺寸表形状
    // 20261006 ZJH 最近一次取到的帧
    if (nPos >= 0 && nPos < m_vecLastImageSize.size() && m_vecLastImageSize[nPos].dX > 0.0 && m_vecLastImageSize[nPos].dY > 0.0) {
        *pnWidth = static_cast<int>(m_vecLastImageSize[nPos].dX);    // 20261006 ZJH 宽
        *pnHeight = static_cast<int>(m_vecLastImageSize[nPos].dY);   // 20261006 ZJH 高
        return true;  // 20261031 ZJH 取到
    }
    QString strErr;   // 20261006 ZJH 端口给不出的原因
    // 20261006 ZJH 没取过：问端口（带停止标志）
    if (m_pPort->imageSize(positionStation(nPos), pnWidth, pnHeight, m_bStop, &strErr) && *pnWidth > 0 && *pnHeight > 0) {
        return true;  // 20261031 ZJH 问到了
    }
    // 20261031 ZJH 日志记下取不到的位置与原因
    logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]取不到图像尺寸：%2").arg(nPos + 1).arg(strErr));
    return false;   // 20261006 ZJH 取不到
}

// 20261031 ZJH FTGG 与 FOBG 共用：回读某个位置结果槽的像点，超出图像回失败
void AlignEngine::readBackImage(const BvCommand& cmd, MarkSide eSide) {
    const BvCmd eCmd = cmd.eCmd;                          // 20261006 ZJH 指令
    const bool bTarget = (eSide == MarkSide::Target);     // 20261006 ZJH FTGG
    const int nPos = bvParamIndex(cmd.anP[0]);            // 20261006 ZJH P1−1
    const BvUnitExp& exp = m_pLink->options().exp;        // 20261006 ZJH 生效倍率指数
    // 20261006 ZJH 回复：B+64 只写 [x, y]（D 不写、不排 YXD）→ [码, R] → 触发
    auto reply = [&](BvResultKind eKind, double dX, double dY) {
        std::vector<std::int32_t> vec;   // 20261006 ZJH 两个双字
        BvFrame frame;                   // 20261006 ZJH B+64 帧
        // 20261006 ZJH 编不出：回失败、不带数据
        if (!packValue(dX, exp.nX, &vec) || !packValue(dY, exp.nY, &vec) || !m_pLink->frameDwords(BvReg::MovePosX, vec, &frame)) {
            // 20261031 ZJH 记打包错误
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本次回复
        }
        replyResult(eCmd, eKind, {frame});          // 20261031 ZJH 带上 B+64 帧回复
    };
    // 20261006 ZJH P2-2b 评审 m5：预检照 BV 的顺序补齐（失败一律回失败、B+64 写 [0, 0]）——
    //   FTGG（VA:17815-17880）：品种 → 相机在采集 → 目标工具 → 位置号（BV 预检失败调的是 ReportGetTargetImagePosFTGG(TRUE, x, y, d)，
    //     按 X-22 的错参落到「口 1、结果 = (int)x」，等于失败报成功：D-146【修】回失败）；
    //   FOBG（VA:25967-25997）：位置号 → 品种 → 目标工具（BV 查的就是目标工具，照抄）
    const bool bPosOk = (nPos >= 0 && nPos < positionNum());   // 20261006 ZJH 位置号合法
    // 20261006 ZJH 位置越界的回复（参数错）
    auto failPosition = [&]() {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置 P1 = %1 超出位置数").arg(cmd.anP[0]));
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
    };
    // 20261006 ZJH FOBG 先查位置号
    if (!bTarget && !bPosOk) {
        failPosition();  // 20261031 ZJH 位置越界：回参数错
        return;          // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 品种（两条都查）；相机只有 FTGG 查
    if (!productAvailable(nullptr) || (bTarget && !camerasReady())) {
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 目标工具（两条都查）
    if (!targetToolsValid()) {
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH FTGG 最后查位置号
    if (bTarget && !bPosOk) {
        failPosition();  // 20261031 ZJH 位置越界：回参数错
        return;          // 20261031 ZJH 结束本指令
    }
    const AlignSearchSlot& slot = bTarget ? m_search.vecTarget[nPos] : m_search.vecObject[nPos];   // 20261006 ZJH 结果槽（不看 OK，BV 同）
    const AlignErrCode eSizeCode = bTarget ? AlignErrCode::TargetImageSizeWarn : AlignErrCode::ObjectImageSizeWarn;   // 20261006 ZJH 超出图像的码
    int nW = 0;   // 20261006 ZJH 图像宽
    int nH = 0;   // 20261006 ZJH 图像高
    // 20261006 ZJH 图像尺寸不知道：按超出图像（BV m_vImageSearch 没有图时宽高 0）
    if (!positionImageSize(nPos, &nW, &nH)) {
        // 20261031 ZJH 按侧记超出图像
        setError(eSizeCode, {nPos}, QCoreApplication::translate("AlignEngine", "位置 %1 没有图像尺寸").arg(nPos + 1));
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH |x| > W 或 |y| > H：失败
    if (std::abs(slot.coord.vPos.dX) > nW || std::abs(slot.coord.vPos.dY) > nH) {
        // 20261031 ZJH 按侧记超出图像并带像点与图像尺寸
        setError(eSizeCode, {nPos}, QCoreApplication::translate("AlignEngine", "像点 (%1, %2) 超出图像 %3 × %4")
                                        .arg(slot.coord.vPos.dX, 0, 'f', 3).arg(slot.coord.vPos.dY, 0, 'f', 3).arg(nW).arg(nH));
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;                   // 20261031 ZJH 结束本指令
    }
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功
    reply(BvResultKind::Ok, slot.coord.vPos.dX, slot.coord.vPos.dY);   // 20261006 ZJH X-22【修】回到收到指令的口、字段不错位
}

// ============================================================================
// 20261006 ZJH FWLD（53/38）/ FWDR（61/71）查 Mark 平台坐标 / 半径（03 §2.24 / §2.28、X-22【修】）
// ============================================================================

void AlignEngine::cmdFwld(const BvCommand& cmd) {
    platformPosQuery(cmd, false);   // 20261006 ZJH 坐标
}

// 20261031 ZJH FWDR：回某位置 Mark 到旋转中心的半径
void AlignEngine::cmdFwdr(const BvCommand& cmd) {
    platformPosQuery(cmd, true);    // 20261006 ZJH 半径
}

// 20261031 ZJH 现算对象某个位置的平台坐标，换算结果同时刷新旧值表
bool AlignEngine::objectPlatformOf(int nPos, CoordPos* pOut) {
    const int nN = positionNum();   // 20261006 ZJH 位置数
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 标定
    // 20261006 ZJH 没有标定或位置越界
    if (!pRec || nPos < 0 || nPos >= nN) {
        return false;                  // 20261031 ZJH 换算不了
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 结果槽
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 拷出全部标定槽结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收集该槽标定结果
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 拷出各位置的标定参数
        vecParam.push_back(pos.param);                   // 20261031 ZJH 收集该位置参数
    }
    SlotLayout sl;                                       // 20261006 ZJH 槽布局
    sl.nMarkNum = nN;                                    // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();           // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;          // 20261006 ZJH 扩展最大号
    sl.bSeparate = m_ws.bTargetObjectSeparate;           // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;    // 20261006 ZJH 目标自标定模式
    const AlignInput in = workingInput();                // 20261006 ZJH 对位工具里的对象（工作槽）
    std::vector<CoordPos> vecImg;    // 20261006 ZJH 像点
    std::vector<Axis3> vecAxis;      // 20261006 ZJH 轴位
    // 20261031 ZJH 收集全部位置的对象像点与轴位
    for (int i = 0; i < nN; ++i) {
        vecImg.push_back(in.vecObject[i].coord);  // 20261031 ZJH 对象像点
        vecAxis.push_back(in.vecObjectAxis[i]);   // 20261031 ZJH 对象拍照轴位
    }
    // 20261006 ZJH K-11 旧值表长度跟位置数
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(nN)) {
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(nN), CoordPos());  // 20261031 ZJH 按缺省 0 重建
    }
    std::vector<bool> vecOk;               // 20261006 ZJH 逐位置 OK（恒真）
    std::vector<AlignStatus> vecStatus;    // 20261006 ZJH 逐位置换算结果
    // 20261006 ZJH BV GetObjectMarkPlatformPos 原地写成员（换算成功的位置刷新旧值表）
    if (objectPlatformPosForAlign(vecCalib, vecParam, m_ws.platform, sl, m_nExProductIndex, vecImg, vecAxis, &m_vecObjectPlatCache, &vecOk, &vecStatus) != AlignStatus::Ok) {
        return false;                      // 20261031 ZJH 整体换算失败
    }
    // 20261006 ZJH 这个位置换算不出：回失败（BV 沿用旧值，差异登记）
    if (static_cast<std::size_t>(nPos) >= vecStatus.size() || vecStatus[static_cast<std::size_t>(nPos)] != AlignStatus::Ok) {
        return false;  // 20261031 ZJH 换算失败
    }
    *pOut = m_vecObjectPlatCache[static_cast<std::size_t>(nPos)];   // 20261006 ZJH 平台坐标
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH FWLD 与 FWDR 共用：取目标或对象某位置的平台坐标，回 XY 或到旋转中心的半径
void AlignEngine::platformPosQuery(const BvCommand& cmd, bool bRadius) {
    const BvCmd eCmd = cmd.eCmd;                        // 20261006 ZJH 指令
    const int nType = cmd.anP[0];                       // 20261006 ZJH P1 类型（不减 1）：0 目标 / 1 对象
    const int nPos = bvParamIndex(cmd.anP[1]);          // 20261006 ZJH P2−1 位置
    const BvUnitExp& exp = m_pLink->options().exp;      // 20261006 ZJH 生效倍率指数
    // 20261006 ZJH 回复：FWLD 写 [X, Y]（D 不写），FWDR 写 [r]，都在 B+64；然后 [码, R] → 触发
    auto reply = [&](BvResultKind eKind, double dA, double dB) {
        std::vector<std::int32_t> vec;   // 20261006 ZJH 数据
        bool bOk = packValue(dA, exp.nX, &vec);              // 20261006 ZJH X（或半径，按长度指数）
        if (!bRadius) {                  // 20261031 ZJH FWLD 才写 Y
            bOk = bOk && packValue(dB, exp.nY, &vec);        // 20261006 ZJH Y
        }
        BvFrame frame;   // 20261006 ZJH B+64 帧
        // 20261006 ZJH 编不出：回失败、不带数据
        if (!bOk || !m_pLink->frameDwords(BvReg::MovePosX, vec, &frame)) {
            // 20261031 ZJH 记打包错误
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyResult(eCmd, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本次回复
        }
        replyResult(eCmd, eKind, {frame});          // 20261031 ZJH 带上 B+64 帧回复
    };
    // 20261006 ZJH 类型不是 0 / 1 或位置越界：参数错，B+64 写 0
    if ((nType != 0 && nType != 1) || nPos < 0 || nPos >= positionNum()) {
        // 20261031 ZJH 记参数错误并点名类型与位置
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "类型 P1 = %1 或位置 P2 = %2 不对").arg(nType).arg(cmd.anP[1]));
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 品种不可用
    if (!productAvailable(nullptr)) {
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH P2-2b 评审 m1：FWDR 的位置号 4（P2 = 5）是均值分支——N ≥ 5 时位置号 4 过得了上面的越界检查，BV 取全部 N 个位置的平台坐标
    // 求均值再算半径（VA:64301-64314 目标、64334-64347 对象，03 §2.28）；N ≤ 4 时它已按越界拒掉。FWLD 没有这个分支
    std::vector<int> vecPos;   // 20261006 ZJH 参与的位置
    if (bRadius && nPos == 4) {  // 20261031 ZJH FWDR 的位置号 4：取全部位置
        for (int p = 0; p < positionNum(); ++p) {  // 20261031 ZJH 逐个位置
            vecPos.push_back(p);                   // 20261031 ZJH 收集位置号
        }
    } else {  // 20261031 ZJH 其余：只取这一个位置
        vecPos.push_back(nPos);             // 20261031 ZJH 收集位置号
    }
    const AlignInput in = workingInput();   // 20261006 ZJH 对位工具里的目标（工作槽）
    Vec2 vSum;                              // 20261006 ZJH 各位置平台坐标之和
    for (int p : vecPos) {                  // 20261031 ZJH 逐个参与的位置取平台坐标
        CoordPos c;   // 20261006 ZJH 该位置的平台坐标（不看该位置的 OK，BV 同）
        // 20261031 ZJH 按类型取目标或对象的平台坐标
        const bool bOk = (nType == 0) ? targetPlatformOf(in, p, &c) : objectPlatformOf(p, &c);
        // 20261006 ZJH 换算不出：8015（BV 沿用旧值，D-128）
        if (!bOk) {
            // 20261031 ZJH 记 Mark 平台坐标无效并点名位置
            setError(AlignErrCode::GetIsMarkPlatformPosError, {p}, QCoreApplication::translate("AlignEngine", "位置 %1 的平台坐标换算不出").arg(p + 1));
            reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
            return;             // 20261031 ZJH 结束本指令
        }
        vSum = vSum + c.vPos;   // 20261006 ZJH 累加
    }
    const Vec2 v = vSum * (1.0 / static_cast<double>(vecPos.size()));   // 20261006 ZJH 均值（单位置即它本身）
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功
    // 20261006 ZJH FWDR：r = √(X² + Y²)（平台坐标原点即旋转中心）
    if (bRadius) {
        reply(BvResultKind::Ok, std::hypot(v.dX, v.dY), 0.0);  // 20261031 ZJH 回半径
        return;  // 20261031 ZJH 结束本指令
    }
    reply(BvResultKind::Ok, v.dX, v.dY);   // 20261006 ZJH FWLD：[X, Y]
}

// ============================================================================
// 20261006 ZJH FGOW（62/72）拍对象取平台坐标（03 §2.29、X-22 / X-31【修】、X-55）
// ============================================================================

void AlignEngine::cmdFgow(const BvCommand& cmd) {
    const int nPos = bvParamIndex(cmd.anP[0]);       // 20261006 ZJH P1−1 位置
    const int nTpl = bvParamIndex(cmd.anP[1]);       // 20261006 ZJH P2−1 模板
    const BvUnitExp& exp = m_pLink->options().exp;   // 20261006 ZJH 生效倍率指数
    // 20261006 ZJH 回复：[X, Y] 写 B+64 → [62, R] → 触发
    auto reply = [&](BvResultKind eKind, double dX, double dY) {
        std::vector<std::int32_t> vec;   // 20261006 ZJH 两个双字
        BvFrame frame;                   // 20261006 ZJH B+64 帧
        // 20261031 ZJH 编 X、Y 两个双字成 B+64 帧，任一编不出就回失败
        if (!packValue(dX, exp.nX, &vec) || !packValue(dY, exp.nY, &vec) || !m_pLink->frameDwords(BvReg::MovePosX, vec, &frame)) {
            // 20261031 ZJH 记打包错误
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyResult(BvCmd::FGOW, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本次回复
        }
        replyResult(BvCmd::FGOW, eKind, {frame});          // 20261031 ZJH 带上 B+64 帧回复
    };
    // 20261006 ZJH 位置越界：BV 静默返回 FALSE（X-55【兼】，修正开关打开时回失败）
    if (nPos < 0 || nPos >= positionNum()) {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置 P1 = %1 超出位置数").arg(cmd.anP[0]));
        // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
        replyDesignSilence(BvCmd::FGOW, QCoreApplication::translate("AlignEngine", "FGOW 的位置 P1 = %1 超出位置数").arg(cmd.anP[0]));
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 前置检查：品种可用
    if (!productAvailable(nullptr)) {
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 候补：产品候补关时 P2−1 只能是 0，否则参数错
    if (!m_prodCmd.object.bCandidateEnable && nTpl != 0) {
        // 20261031 ZJH 记参数错误并带收到的模板号
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "候补没开时模板 P2 只能是 1（收到 %1）").arg(cmd.anP[1]));
        reply(BvResultKind::Fail, 0.0, 0.0);             // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    SnapSpec spec;                                       // 20261006 ZJH 拍照规格
    spec.eCmd = BvCmd::FGOW;                             // 20261006 ZJH 指令
    spec.eSide = MarkSide::Object;                       // 20261006 ZJH 拍对象
    spec.vecPos = {nPos};                                // 20261006 ZJH 单位置
    spec.eRule = CandidateRule::ProductFromStartNoSync;  // 20261006 ZJH 只看产品开关，[S, 4]
    spec.nStartRaw = nTpl;                               // 20261006 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);     // 20261006 ZJH 规则 S
    spec.bSwitchExposure = false;                        // 20261006 ZJH P2-2b 评审 m4：BV FGOW 整条没有 CameraExposureSetting（VA:64505-65220），不切曝光
    spec.bCheckTargetTool = false;                       // 20261006 ZJH 查对象工具
    spec.bRetryObjectDelay2 = true;                      // 20261006 ZJH 重拍前再等延时 2（开着时）
    const SnapOutcome out = captureAndSearch(spec);      // 20261006 ZJH 取轴（对象六档）→ 延时 → 采图 → 候补 → 重试 → 手动选点
    // 20261006 ZJH 预检 / 取轴 / 采图失败
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        reply(BvResultKind::Fail, 0.0, 0.0);             // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 定位失败：不落盘（评审 m4：BV 失败分支直接返回，SaveObjectPosInfo 只在成功之后）
    if (!out.bSearchOk) {
        reply(BvResultKind::Fail, 0.0, 0.0);  // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH P2-2b 评审 m4：成功才落盘，且要 SaveAlignPos 开、非自动对位或第 1 轮（VA:65083-65089）
    if (m_ws.options.bSaveAlignPos && objectPersistAllowed()) {
        persistSearch(false, true);  // 20261031 ZJH 只存对象侧结果槽
    }
    // 20261006 ZJH X-31【修】：BV 成功后把其它位置的对象 OK 置真去凑「全 OK」，污染对象缓存；Quartz 只换算这一个位置，不改其它位置
    CoordPos c;   // 20261006 ZJH 对象平台坐标
    if (!objectPlatformOf(nPos, &c)) {  // 20261031 ZJH 只换算这一个位置
        // 20261031 ZJH 记 Mark 平台坐标无效并点名位置
        setError(AlignErrCode::GetIsMarkPlatformPosError, {nPos}, QCoreApplication::translate("AlignEngine", "位置 %1 的平台坐标换算不出").arg(nPos + 1));
        reply(BvResultKind::Fail, 0.0, 0.0);                   // 20261031 ZJH 回失败、数据写 0
        return;  // 20261031 ZJH 结束本指令
    }
    const OutputReverseFlags& rev = m_prodCmd.outputReverse;   // 20261006 ZJH 产品 AlnOffsetReverseX / Y
    setError(AlignErrCode::Ok);                                // 20261006 ZJH 成功
    reply(BvResultKind::Ok, rev.bReverseX ? -c.vPos.dX : c.vPos.dX, rev.bReverseY ? -c.vPos.dY : c.vPos.dY);   // 20261006 ZJH 逐项取反后回复
}

// ============================================================================
// 20261006 ZJH FSPE（68/77）预切曝光（03 §2.34）
// ============================================================================

void AlignEngine::cmdFspe(const BvCommand& cmd) {
    const int nType = cmd.anP[0];                       // 20261006 ZJH P1 类型（不减 1）：0 目标 / 1 对象
    const int nCand = bvParamIndex(cmd.anP[2]);         // 20261006 ZJH P3−1 候补号
    BvPositionOptions po;                               // 20261006 ZJH 位置码展开选项
    po.nPositionNum = positionNum();                    // 20261006 ZJH N
    po.nFspeType = nType;                               // 20261006 ZJH 码 19 按类型取半
    BvPositionSet set;                                  // 20261006 ZJH 展开结果
    // 20261006 ZJH 码：0–3 / 4 / 19 / ≥256；其它码（含类型非法时的 19）BV 返回 FALSE、不回复（X-55【兼】）
    if (bvDecodePositionCode(BvCmd::FSPE, cmd.anP[1], po, &set) != BvPositionError::Ok) {
        // 20261031 ZJH 记参数错误
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "位置码 P2 = %1 不支持").arg(cmd.anP[1]));
        // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
        replyDesignSilence(BvCmd::FSPE, QCoreApplication::translate("AlignEngine", "FSPE 的位置码 P2 = %1 不支持").arg(cmd.anP[1]));
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 校验：品种、相机都在采集、类型 ∈ {0,1}、候补 ∈ [0,5)、位置数 ∈ [1, N]；不过报参数错
    if (!productAvailable(nullptr) || !camerasReady()) {
        replyResult(BvCmd::FSPE, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                     // 20261031 ZJH 结束本指令
    }
    const int nN = positionNum();   // 20261006 ZJH 位置数
    bool bPosOk = !set.vecPos.empty() && static_cast<int>(set.vecPos.size()) <= nN;   // 20261006 ZJH 位置数合法
    for (int p : set.vecPos) {                 // 20261031 ZJH 逐个位置查范围
        bPosOk = bPosOk && p >= 0 && p < nN;   // 20261006 ZJH 每个位置都在 [0, N)
    }
    if ((nType != 0 && nType != 1) || nCand < 0 || nCand >= kPosCandidateSlots || !bPosOk) {  // 20261031 ZJH 类型、候补或位置数不合法
        // 20261031 ZJH 记参数错误并列出三项
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "FSPE 参数不对：类型 %1、候补 %2、位置数 %3")
                                                        .arg(nType).arg(cmd.anP[2]).arg(set.vecPos.size()));
        replyResult(BvCmd::FSPE, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束本指令
    }
    const MarkSide eSide = (nType == 0) ? MarkSide::Target : MarkSide::Object;   // 20261006 ZJH 侧
    // 20261006 ZJH CameraExposureSetting(位置, 类型, 候补)：不看 EnableSearchShutter。
    // 20261006 ZJH P2-2b 评审 M4：BV 这里拿返回值决定回复（VA:50737-50744，假 → 回失败），不像拍照族切曝光只报警——每个位置都下发
    //（BV 各位置的曝光线程并行切，一个失败不挡别的），有失败就回失败
    QVector<int> vecFailed;   // 20261006 ZJH 切不成的位置
    for (int p : set.vecPos) {  // 20261031 ZJH 逐个位置切曝光
        // 20261006 ZJH 停止运行：不再切，停机中不回复
        if (stopRequested()) {
            setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 记停止
            return;  // 20261031 ZJH 结束，不回复
        }
        // 20261006 ZJH 端口切不成：记下
        if (!applyTemplateExposure(eSide, p, nCand, nullptr)) {
            vecFailed << p;  // 20261031 ZJH 记下切不成的位置
        }
    }
    // 20261006 ZJH 有位置切不成：按端口原因归类记码、回失败
    if (!vecFailed.isEmpty()) {
        QVector<int> vecOffline;   // 20261006 ZJH 相机不在线 / 不能拍的位置
        for (int p : vecFailed) {  // 20261031 ZJH 逐个失败位置问能否采图
            QString strWhy;   // 20261006 ZJH 端口说明（只用于判别）
            // 20261006 ZJH 位置工位此刻不能拍：BV 的掉线分支（IsPosCameraInitSuccess 假 → eCameraOffline 3002，B:40235-40262）
            if (!m_pPort->isReady(positionStation(p), m_bStop, &strWhy)) {
                vecOffline << p;  // 20261031 ZJH 记作掉线
            }
        }
        // 20261006 ZJH 归类途中停止运行：停机中不回复
        if (stopRequested()) {
            setError(AlignErrCode::EngineStopped);  // 20261031 ZJH 记停止
            return;  // 20261031 ZJH 结束，不回复
        }
        // 20261006 ZJH 掉线优先；其余（相机在线却写不进曝光 / 增益）记 3010。BV 的曝光线程不看切换结果，相机在线时一律算成功——
        // Quartz 回失败（D-145【修】：失败报成功，§4.1 第 2 条）
        if (!vecOffline.isEmpty()) {
            // 20261031 ZJH 记相机掉线
            setError(AlignErrCode::CameraOffline, vecOffline, QCoreApplication::translate("AlignEngine", "FSPE 切曝光时相机不在线"));
        } else {  // 20261031 ZJH 其余失败
            // 20261031 ZJH 记曝光设置失败
            setError(AlignErrCode::CameraExposureSetParamErr, vecFailed, QCoreApplication::translate("AlignEngine", "FSPE 切曝光失败"));
        }
        replyResult(BvCmd::FSPE, BvResultKind::Fail);   // 20261006 ZJH [68, −1] → 触发
        // 20261031 ZJH 结束本指令
        return;
    }
    setError(AlignErrCode::Ok);                       // 20261006 ZJH 成功
    replyResult(BvCmd::FSPE, BvResultKind::Ok);       // 20261006 ZJH [68, 0] → 触发
}

// ============================================================================
// 20261006 ZJH FCPI（81/81）切显示工位（03 §2.35、S-CMD-17、QZ-20）
// ============================================================================

void AlignEngine::cmdFcpi(const BvCommand& cmd) {
    const int nIndex = cmd.anP[0];   // 20261006 ZJH P1 原值：0 = 全部工位，k = 第 k 个工位
    // 20261006 ZJH P2-2b 评审 m5：预检照 BV（VA:50762-50785）——品种 → 对象工具（不查相机），失败回失败、不发事件
    if (!productAvailable(nullptr) || !objectToolsValid()) {
        replyResult(BvCmd::FCPI, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 工位号上限按实际工位数（QZ-20【修】：BV 只认 0..4）；负数或超出回失败、不发事件
    if (nIndex < 0 || nIndex > m_opts.nSystemPlatformNum) {
        // 20261031 ZJH 记参数错误并带工位号范围
        setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "工位号 %1 超出 0..%2").arg(nIndex).arg(m_opts.nSystemPlatformNum));
        replyResult(BvCmd::FCPI, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                // 20261031 ZJH 结束本指令
    }
    AlignDisplaySwitchFn fn;   // 20261006 ZJH 监听的副本（锁外调用，监听里不得阻塞）
    {
        std::lock_guard<std::mutex> lock(m_mutexEvents);  // 20261031 ZJH 加锁取监听副本
        fn = m_fnDisplaySwitch;  // 20261031 ZJH 拷出监听
    }
    // 20261006 ZJH 发「切显示工位」（BV PostMessage(WM_CHANGEPLATFORM)）；没接只记日志
    if (fn) {
        fn(nIndex);  // 20261031 ZJH 发切显示工位事件
    } else {         // 20261031 ZJH 没接监听
        // 20261031 ZJH 日志说明没有监听
        logProcess(QCoreApplication::translate("AlignEngine", "FCPI：没有接显示切换的监听（工位 %1）").arg(nIndex));
    }
    // 20261006 ZJH 等 500 ms 再回复（「成功」只表示已投递并等过）；停止运行打断时停机中不回复
    if (!sleepSliced(m_opts.nFcpiSettleMs)) {
        setError(AlignErrCode::EngineStopped);     // 20261031 ZJH 记停止
        return;  // 20261031 ZJH 结束，不回复
    }
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
    replyResult(BvCmd::FCPI, BvResultKind::Ok);    // 20261006 ZJH [81, 0] → 触发
}

// ============================================================================
// 20261006 ZJH FPEP（87）/ FPCP（88）/ FPRN（89）品种管理（03 §2.39、05 §6.7）
// ============================================================================

bool AlignEngine::resolveProductSet(int nFa, int nChd, std::vector<int>* pvecProducts) {
    pvecProducts->clear();   // 20261006 ZJH 清空输出
    const std::shared_ptr<const AlignProductTable> pTable = m_pStore->products();   // 20261006 ZJH 品种表快照
    // 20261006 ZJH 单层：大品种号就是品种号，每个大品种只有 1 个小品种（小品种号只认 −1 = 整个 / 0）
    if (!m_ws.bProductFaChd) {
        if (nFa < 0 || nFa >= pTable->vecProducts.size()) {  // 20261031 ZJH 大品种号越界
            // 20261031 ZJH 记大品种号越界并带品种数
            setError(AlignErrCode::ProductIndexFaOutOfRange, {}, QCoreApplication::translate("AlignEngine", "大品种号 %1 超出品种数 %2").arg(nFa + 1).arg(pTable->vecProducts.size()));
            return false;  // 20261031 ZJH 失败
        }
        if (nChd < -1 || nChd > 0) {  // 20261031 ZJH 单层只认整个或 0
            // 20261031 ZJH 记小品种号越界
            setError(AlignErrCode::ProductIndexChdOutOfRange, {}, QCoreApplication::translate("AlignEngine", "小品种号 %1 超出范围（单层只有 1 个）").arg(nChd + 1));
            return false;               // 20261031 ZJH 失败
        }
        pvecProducts->push_back(nFa);   // 20261006 ZJH 品种号
        return true;                    // 20261031 ZJH 成功
    }
    // 20261006 ZJH 大小品种：大品种号越界
    if (nFa < 0 || nFa >= pTable->vecFamilies.size()) {
        // 20261031 ZJH 记大品种号越界
        setError(AlignErrCode::ProductIndexFaOutOfRange, {}, QCoreApplication::translate("AlignEngine", "大品种号 %1 超出 %2").arg(nFa + 1).arg(pTable->vecFamilies.size()));
        return false;  // 20261031 ZJH 失败
    }
    const AlignProductFamily& fam = pTable->vecFamilies[nFa];   // 20261006 ZJH 大品种
    // 20261006 ZJH −1 = 整个大品种：全部小品种
    if (nChd == -1) {
        for (int n : fam.vecChildren) {  // 20261031 ZJH 逐个小品种
            pvecProducts->push_back(n);  // 20261031 ZJH 收集全局品种号
        }
        return true;                     // 20261031 ZJH 成功
    }
    // 20261006 ZJH 小品种号越界
    if (nChd < 0 || nChd >= fam.vecChildren.size()) {
        // 20261031 ZJH 记小品种号越界
        setError(AlignErrCode::ProductIndexChdOutOfRange, {}, QCoreApplication::translate("AlignEngine", "小品种号 %1 超出 %2").arg(nChd + 1).arg(fam.vecChildren.size()));
        return false;  // 20261031 ZJH 失败
    }
    pvecProducts->push_back(fam.vecChildren[nChd]);   // 20261006 ZJH 全局品种号
    return true;       // 20261031 ZJH 成功
}

// 20261031 ZJH 发品种模板动作事件，并等监听方回执模板已同步到运行实例
bool AlignEngine::emitProductOp(AlignProductOp eOp, int nSrc, int nDst, QString* pErr) {
    AlignProductOpListener fn;   // 20261006 ZJH 监听副本
    {
        std::lock_guard<std::mutex> lock(m_mutexEvents);  // 20261031 ZJH 加锁取监听副本
        fn = m_fnProductOp;      // 20261031 ZJH 拷出监听
    }
    // 20261006 ZJH 没接：只记日志（模板没跟着清 / 拷，界面接上之前由人处理）。20261007 ZJH P2 收口 M2：组合根界面与无头两条路都接了监听，
    // 走到这里只有单独驱动引擎的台架；照旧成功（品种数据已经改了），D-142 订正登记
    if (!fn) {
        logProcess(QCoreApplication::translate("AlignEngine", "品种模板动作（%1 → %2）没有监听，定位模板未同步").arg(nSrc + 1).arg(nDst + 1));   // 20261006 ZJH 留痕
        return true;   // 20261007 ZJH 照旧成功
    }
    auto pReceipt = std::make_shared<AlignProductOpReceipt>();   // 20261007 ZJH P2 收口 M2：回执（监听方处理完 complete）
    fn(AlignProductOpEvent{eOp, nSrc, nDst, pReceipt});           // 20261006 ZJH 发
    // ---- 20261007 ZJH P2 收口 M2：回复 PLC 之前等「定位模板已同步到运行实例」（BV 在指令里同步删 / 拷模板目录，回复时模板已经换好）----
    const int nLimitMs = std::max(0, m_opts.nProductOpAckTimeoutMs);   // 20261007 ZJH 上限（负数按 0）
    QElapsedTimer timer;                                               // 20261007 ZJH 计时
    timer.start();                                                     // 20261007 ZJH 从发出事件起算
    // 20261007 ZJH 轮询回执，直到应用 / 失败 / 超时 / 停止
    while (true) {
        QString strWhy;                                                // 20261007 ZJH 失败原因
        const AlignProductOpReceipt::State eState = pReceipt->poll(&strWhy);   // 20261007 ZJH 查一次（不阻塞）
        // 20261007 ZJH 已应用到运行实例：可以回复
        if (eState == AlignProductOpReceipt::State::Applied) {
            return true;   // 20261007 ZJH 模板已换好
        }
        // 20261007 ZJH 监听方说同步失败 / 应用失败：如实回失败
        if (eState == AlignProductOpReceipt::State::Failed) {
            if (pErr != nullptr) *pErr = QCoreApplication::translate("AlignEngine", "品种 %1 → %2 的定位模板没同步成：%3").arg(nSrc + 1).arg(nDst + 1).arg(strWhy);   // 20261007 ZJH 点名
            return false;   // 20261007 ZJH 失败
        }
        // 20261007 ZJH 超过上限：按失败回（不让 PLC 以为模板已经换好）
        if (timer.elapsed() >= nLimitMs) {
            if (pErr != nullptr) *pErr = QCoreApplication::translate("AlignEngine", "等品种 %1 → %2 的定位模板同步超过 %3 ms").arg(nSrc + 1).arg(nDst + 1).arg(nLimitMs);   // 20261007 ZJH 点名上限
            return false;   // 20261007 ZJH 超时按失败
        }
        // 20261007 ZJH 分片睡（喂看门狗、看停止标志）；停止运行：按停机收场（回复由 replyAllowed 拦下）
        if (!sleepSliced(kProductOpPollMs)) {
            if (pErr != nullptr) *pErr = QCoreApplication::translate("AlignEngine", "停止运行");   // 20261007 ZJH 原因
            return false;   // 20261007 ZJH 停机收场
        }
    }
}

// 20261031 ZJH 清空一个品种：参数、标定与结果槽回缺省，当前品种重载，模板同步清
bool AlignEngine::clearProduct(int nProduct, QString* pErr) {
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH 品种参数回缺省（名字 "------"）；大小品种时该小品种在大品种里的名字一并改
    const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString* pEditErr) {
        if (nProduct < 0 || nProduct >= pTable->vecProducts.size()) {  // 20261031 ZJH 品种号越界
            // 20261031 ZJH 写出原因
            if (pEditErr != nullptr) *pEditErr = QCoreApplication::translate("AlignEngine", "品种号 %1 不存在").arg(nProduct + 1);
            return false;  // 20261031 ZJH 编辑失败
        }
        pTable->vecProducts[nProduct] = AlignProduct::makeDefault(nN);   // 20261006 ZJH 缺省品种
        for (AlignProductFamily& fam : pTable->vecFamilies) {            // 20261031 ZJH 逐个大品种
            for (int j = 0; j < fam.vecChildren.size() && j < fam.lstChildNames.size(); ++j) {  // 20261031 ZJH 逐个小品种
                if (fam.vecChildren[j] == nProduct) {                   // 20261031 ZJH 这个小品种就是要清的品种
                    fam.lstChildNames[j] = alignDefaultProductName();   // 20261006 ZJH 小品种名
                }
            }
        }
        return true;  // 20261031 ZJH 编辑成功
    }, pErr);         // 20261031 ZJH 原因写进调用方
    if (!bOk) {       // 20261031 ZJH 品种表没改成
        return false;  // 20261031 ZJH 失败
    }
    const AlignStoreShape shape = m_ws.storeShape();   // 20261006 ZJH 工位形状
    // 20261006 ZJH 标定与 SearchData 回缺省
    if (!m_pStore->saveCalib(nProduct, AlignCalibRecord::makeDefault(shape), pErr) ||
        !m_pStore->saveSearchData(nProduct, AlignSearchData::makeDefault(shape), pErr)) {
        return false;                    // 20261031 ZJH 写盘失败
    }
    m_mapOverlay.remove(nProduct);       // 20261006 ZJH 内存改动作废
    m_mapOffsetIndex.remove(nProduct);   // 20261006 ZJH 粘滞号随品种参数回 0
    // 20261006 ZJH 清的是当前品种：对位工具换成清空后的数据（结果槽全无效）
    if (nProduct == m_nProduct && !loadRuntime(m_nProduct, pErr)) {
        return false;                    // 20261031 ZJH 重载失败
    }
    // 20261006 ZJH 模板一并清（事件）；20261007 ZJH P2 收口 M2：等它同步到运行实例，没同步成按清空失败
    return emitProductOp(AlignProductOp::Cleared, -1, nProduct, pErr);
}

// 20261031 ZJH 复制一个品种：参数、标定与结果槽整份拷到目的，目的是当前品种时重载，模板同步拷
bool AlignEngine::copyProduct(int nSrc, int nDst, QString* pErr) {
    bool bSrcOk = false;   // 20261006 ZJH 源品种取到没有
    const AlignProduct src = effectiveProduct(nSrc, &bSrcOk);   // 20261006 ZJH 源（含内存改动，BV 拷的是内存里的产品参数）
    if (!bSrcOk) {         // 20261031 ZJH 源品种取不到
        // 20261031 ZJH 写出原因
        if (pErr != nullptr) *pErr = QCoreApplication::translate("AlignEngine", "品种号 %1 不存在").arg(nSrc + 1);
        return false;      // 20261031 ZJH 失败
    }
    // 20261006 ZJH 参数（含名字）
    const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString* pEditErr) {
        if (nDst < 0 || nDst >= pTable->vecProducts.size()) {  // 20261031 ZJH 目的品种号越界
            // 20261031 ZJH 写出原因
            if (pEditErr != nullptr) *pEditErr = QCoreApplication::translate("AlignEngine", "品种号 %1 不存在").arg(nDst + 1);
            return false;                  // 20261031 ZJH 编辑失败
        }
        pTable->vecProducts[nDst] = src;   // 20261006 ZJH 整份拷
        return true;                       // 20261031 ZJH 编辑成功
    }, pErr);  // 20261031 ZJH 原因写进调用方
    if (!bOk) {  // 20261031 ZJH 品种表没改成
        return false;                      // 20261031 ZJH 失败
    }
    const AlignStoreShape shape = m_ws.storeShape();                                  // 20261006 ZJH 形状
    const std::shared_ptr<const AlignCalibRecord> pCalib = m_pStore->calib(nSrc);     // 20261006 ZJH 源标定
    const std::shared_ptr<const AlignSearchData> pSearch = m_pStore->searchData(nSrc);   // 20261006 ZJH 源 SearchData
    // 20261006 ZJH 标定与 SearchData（源没有就写缺省）
    if (!m_pStore->saveCalib(nDst, pCalib ? *pCalib : AlignCalibRecord::makeDefault(shape), pErr) ||
        !m_pStore->saveSearchData(nDst, pSearch ? *pSearch : AlignSearchData::makeDefault(shape), pErr)) {
        return false;            // 20261031 ZJH 写盘失败
    }
    m_mapOverlay.remove(nDst);   // 20261006 ZJH 目的品种的内存改动作废（已被源覆盖）
    // 20261006 ZJH 目的是当前品种：对位工具换成复制后的数据
    if (nDst == m_nProduct && !loadRuntime(m_nProduct, pErr)) {
        return false;            // 20261031 ZJH 重载失败
    }
    // 20261006 ZJH 模板一并拷（事件）；20261007 ZJH P2 收口 M2：等它同步到运行实例，没同步成按复制失败
    return emitProductOp(AlignProductOp::Copied, nSrc, nDst, pErr);
}

// 20261031 ZJH FPEP：清空大品种或其中一个小品种
void AlignEngine::cmdFpep(const BvCommand& cmd) {
    const int nFa = bvParamIndex(cmd.anP[0]);    // 20261006 ZJH P1−1 大品种
    const int nChd = bvParamIndex(cmd.anP[1]);   // 20261006 ZJH P2−1 小品种（0 → −1 = 整个大品种）
    std::vector<int> vecProducts;                // 20261006 ZJH 要清的品种
    // 20261006 ZJH 号越界：回失败（大品种越界 BV 无条件回；小品种越界被测试旗门控不回复，X-56【修】回失败）
    if (!resolveProductSet(nFa, nChd, &vecProducts)) {
        replyResult(BvCmd::FPEP, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;           // 20261031 ZJH 结束本指令
    }
    for (int n : vecProducts) {                        // 20261031 ZJH 逐个要清的品种
        QString strErr;   // 20261006 ZJH 失败原因
        // 20261006 ZJH 清空失败：大品种 2020 / 小品种 2021，回失败（BV 门控不回复且返回 TRUE，X-56【修】）
        if (!clearProduct(n, &strErr)) {
            // 20261007 ZJH P2 收口 M2：等模板同步时停止运行按停机记（回复由 replyAllowed 拦下）
            setError(stopRequested() ? AlignErrCode::EngineStopped : (nChd == -1 ? AlignErrCode::ProductEmptyFailed : AlignErrCode::ProductChdEmptyFailed), {}, strErr);
            // 20261031 ZJH 回失败
            replyResult(BvCmd::FPEP, BvResultKind::Fail);
            return;  // 20261031 ZJH 结束本指令
        }
    }
    // 20261006 ZJH 整个大品种清空：大品种名也设成 "------"（产品与标定两处，BV 42393-42558）
    if (m_ws.bProductFaChd && nChd == -1) {
        QString strErr;   // 20261006 ZJH 失败原因
        // 20261031 ZJH 改大品种名为缺省名
        const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString*) {
            if (nFa >= 0 && nFa < pTable->vecFamilies.size()) {  // 20261031 ZJH 大品种号有效才改
                pTable->vecFamilies[nFa].strName = alignDefaultProductName();  // 20261031 ZJH 换成缺省名
            }
            return true;  // 20261031 ZJH 编辑成功
        }, &strErr);      // 20261031 ZJH 原因写进它
        if (!bOk) {       // 20261031 ZJH 写盘失败
            setError(AlignErrCode::ProductEmptyFailed, {}, strErr);  // 20261031 ZJH 记大品种清空失败
            replyResult(BvCmd::FPEP, BvResultKind::Fail);            // 20261031 ZJH 回失败
            return;       // 20261031 ZJH 结束本指令
        }
    }
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
    replyResult(BvCmd::FPEP, BvResultKind::Ok);    // 20261006 ZJH [87, 0] → 触发
}

// 20261031 ZJH FPCP：复制大品种或小品种，整族复制时目的不够就新建、多了就清空
void AlignEngine::cmdFpcp(const BvCommand& cmd) {
    const int nSrcFa = bvParamIndex(cmd.anP[0]);    // 20261006 ZJH 源大品种
    const int nSrcChd = bvParamIndex(cmd.anP[1]);   // 20261006 ZJH 源小品种（−1 = 整个）
    const int nDstFa = bvParamIndex(cmd.anP[2]);    // 20261006 ZJH 目的大品种
    const int nDstChd = bvParamIndex(cmd.anP[3]);   // 20261006 ZJH 目的小品种
    // 20261006 ZJH 源与目的完全相同：直接成功
    if (nSrcFa == nDstFa && nSrcChd == nDstChd) {
        setError(AlignErrCode::Ok);                 // 20261031 ZJH 记成功
        replyResult(BvCmd::FPCP, BvResultKind::Ok);  // 20261031 ZJH 回成功
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 只有一边是整族：失败
    if ((nSrcChd == -1) != (nDstChd == -1)) {
        // 20261031 ZJH 记复制失败
        setError(AlignErrCode::ProductCopyFailed, {}, QCoreApplication::translate("AlignEngine", "复制品种：源与目的一边是整个大品种、一边是单个小品种"));
        replyResult(BvCmd::FPCP, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                // 20261031 ZJH 结束本指令
    }
    std::vector<int> vecSrc;   // 20261006 ZJH 源品种
    std::vector<int> vecDst;   // 20261006 ZJH 目的品种
    // 20261006 ZJH 号越界
    if (!resolveProductSet(nSrcFa, nSrcChd, &vecSrc) || !resolveProductSet(nDstFa, nDstChd, &vecDst)) {
        replyResult(BvCmd::FPCP, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 整个大品种复制（大小品种模式）：目的小品种不够就新建（追加到品种表末尾、挂进目的大品种），多了就清空
    if (m_ws.bProductFaChd && nSrcChd == -1 && vecDst.size() < vecSrc.size()) {
        const int nNeed = static_cast<int>(vecSrc.size() - vecDst.size());   // 20261006 ZJH 要新建几个
        const int nN = positionNum();                                         // 20261006 ZJH 位置数
        QString strErr;   // 20261006 ZJH 失败原因
        // 20261031 ZJH 新建不够的小品种并挂进目的大品种
        const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString* pEditErr) {
            if (nDstFa < 0 || nDstFa >= pTable->vecFamilies.size()) {         // 20261031 ZJH 目的大品种号越界
                // 20261031 ZJH 写出原因
                if (pEditErr != nullptr) *pEditErr = QCoreApplication::translate("AlignEngine", "大品种号 %1 不存在").arg(nDstFa + 1);
                return false;  // 20261031 ZJH 编辑失败
            }
            AlignProductFamily& fam = pTable->vecFamilies[nDstFa];   // 20261006 ZJH 目的大品种
            for (int k = 0; k < nNeed; ++k) {                        // 20261031 ZJH 逐个新建
                const int nNew = static_cast<int>(pTable->vecProducts.size());   // 20261006 ZJH 新品种号
                pTable->vecProducts.push_back(AlignProduct::makeDefault(nN));     // 20261006 ZJH 缺省品种
                fam.vecChildren.push_back(nNew);                                   // 20261006 ZJH 挂进大品种
                fam.lstChildNames.push_back(alignDefaultProductName());            // 20261006 ZJH 小品种名
            }
            return true;  // 20261031 ZJH 编辑成功
        }, &strErr);      // 20261031 ZJH 原因写进它
        // 20261006 ZJH 新建失败：2019
        if (!bOk || !resolveProductSet(nDstFa, nDstChd, &vecDst)) {
            setError(AlignErrCode::ProductNewFailed, {}, strErr);  // 20261031 ZJH 记新建品种失败
            replyResult(BvCmd::FPCP, BvResultKind::Fail);          // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
    }
    // 20261006 ZJH 逐个复制（源与目的一一对应）
    for (std::size_t k = 0; k < vecSrc.size() && k < vecDst.size(); ++k) {
        QString strErr;   // 20261006 ZJH 失败原因
        if (!copyProduct(vecSrc[k], vecDst[k], &strErr)) {  // 20261031 ZJH 复制失败
            setError(stopRequested() ? AlignErrCode::EngineStopped : AlignErrCode::ProductCopyFailed, {}, strErr);   // 20261007 ZJH P2 收口 M2：停止按停机记
            replyResult(BvCmd::FPCP, BvResultKind::Fail);   // 20261006 ZJH BV 小品种复制失败回两次（42844 / 42850），Quartz 回一次
            return;  // 20261031 ZJH 结束本指令
        }
    }
    // 20261006 ZJH 目的多出来的小品种清空
    for (std::size_t k = vecSrc.size(); k < vecDst.size(); ++k) {
        QString strErr;   // 20261006 ZJH 失败原因
        if (!clearProduct(vecDst[k], &strErr)) {  // 20261031 ZJH 清空失败
            setError(stopRequested() ? AlignErrCode::EngineStopped : AlignErrCode::ProductChdEmptyFailed, {}, strErr);   // 20261007 ZJH P2 收口 M2：停止按停机记
            replyResult(BvCmd::FPCP, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
    }
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功（当前品种号不变）
    replyResult(BvCmd::FPCP, BvResultKind::Ok);    // 20261006 ZJH [88, 0] → 触发
}

// 20261031 ZJH FPRN：从临时区读名字字符，改大品种或品种的名字
void AlignEngine::cmdFprn(const BvCommand& cmd) {
    const int nFa = bvParamIndex(cmd.anP[0]);    // 20261006 ZJH P1−1 大品种
    const int nChd = bvParamIndex(cmd.anP[1]);   // 20261006 ZJH P2−1 小品种
    int nLen = cmd.anP[2];                       // 20261006 ZJH P3 名字长度（0..20，0 视为 20）
    // 20261006 ZJH 长度越界：2023（BV 失败一律回 FALSE）
    if (nLen < 0 || nLen > kProductNameMax) {
        // 20261031 ZJH 记名字长度越界
        setError(AlignErrCode::ProductNameLengthOutOfRange, {}, QCoreApplication::translate("AlignEngine", "品种名长度 %1 超出 0..%2").arg(nLen).arg(kProductNameMax));
        replyResult(BvCmd::FPRN, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                   // 20261031 ZJH 结束本指令
    }
    if (nLen == 0) {              // 20261031 ZJH 长度 0
        nLen = kProductNameMax;   // 20261006 ZJH 0 视为 20
    }
    std::vector<int> vecProducts;   // 20261006 ZJH 要改名的品种
    if (!resolveProductSet(nFa, nChd, &vecProducts)) {  // 20261031 ZJH 号越界
        replyResult(BvCmd::FPRN, BvResultKind::Fail);   // 20261031 ZJH 回失败
        return;                     // 20261031 ZJH 结束本指令
    }
    const int nWords = (nLen + 1) / 2;   // 20261006 ZJH ⌈n/2⌉ 个字
    QVector<quint16> vecWords;           // 20261006 ZJH 读回的字
    BvIoReport rep;                      // 20261006 ZJH 读结果
    // 20261006 ZJH 从 T 强制按单字读（05 §6.7）；读失败按通信失败回
    if (!m_pLink->readAbsoluteWords(m_pLink->options().areas.nTempAddr, nWords, &vecWords, &rep) || vecWords.size() != nWords) {
        noteIoError(rep);                // 20261031 ZJH 记通信状态
        // 20261031 ZJH 按通信错误种类记码并带原因
        setError(ioErrorCode(rep.eError), {}, QCoreApplication::translate("AlignEngine", "读品种名失败：%1").arg(rep.strMsg));
        replyResult(BvCmd::FPRN, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;        // 20261031 ZJH 结束本指令
    }
    QString strName;   // 20261006 ZJH 新名字
    // 20261006 ZJH 每字高字节是第 1 个字符（没有开关）；32..127 以外记 ?；取前 n 个字符
    for (int i = 0; i < nLen; ++i) {
        const quint16 w = vecWords[i / 2];                                                  // 20261006 ZJH 第 i/2 个字
        const int c = (i % 2 == 0) ? ((w >> 8) & 0xFF) : (w & 0xFF);                       // 20261006 ZJH 高字节在前
        strName.append((c >= 32 && c < 128) ? QChar(static_cast<char16_t>(c)) : QLatin1Char('?'));   // 20261006 ZJH 不可打印换 ?
    }
    QString strErr;   // 20261006 ZJH 落盘失败原因
    // 20261006 ZJH 改名并保存总表（整个大品种时改大品种名，否则改品种名与所在大品种里的小品种名）
    const bool bOk = m_pStore->editProducts([&](AlignProductTable* pTable, QString*) {
        if (m_ws.bProductFaChd && nChd == -1) {               // 20261031 ZJH 整个大品种
            if (nFa >= 0 && nFa < pTable->vecFamilies.size()) {  // 20261031 ZJH 大品种号有效才改
                pTable->vecFamilies[nFa].strName = strName;   // 20261006 ZJH 大品种名
            }
            return true;  // 20261031 ZJH 编辑成功
        }
        for (int n : vecProducts) {  // 20261031 ZJH 逐个品种改名
            if (n >= 0 && n < pTable->vecProducts.size()) {   // 20261031 ZJH 品种号有效才改
                pTable->vecProducts[n].strName = strName;     // 20261006 ZJH 品种名
            }
            for (AlignProductFamily& fam : pTable->vecFamilies) {                  // 20261031 ZJH 逐个大品种
                for (int j = 0; j < fam.vecChildren.size() && j < fam.lstChildNames.size(); ++j) {  // 20261031 ZJH 逐个小品种名对上号就改
                    if (fam.vecChildren[j] == n) fam.lstChildNames[j] = strName;   // 20261006 ZJH 小品种名
                }
            }
        }
        return true;  // 20261031 ZJH 编辑成功
    }, &strErr);      // 20261031 ZJH 原因写进它
    if (!bOk) {       // 20261031 ZJH 写盘失败
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记品种保存失败
        replyResult(BvCmd::FPRN, BvResultKind::Fail);             // 20261031 ZJH 回失败
        return;       // 20261031 ZJH 结束本指令
    }
    // 20261031 ZJH 日志记下新名字
    logProcess(QCoreApplication::translate("AlignEngine", "品种改名：%1").arg(strName));
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
    replyResult(BvCmd::FPRN, BvResultKind::Ok);    // 20261006 ZJH [89, 0] → 触发
}

}  // namespace quartz::align
