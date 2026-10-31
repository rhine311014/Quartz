// 20261006 ZJH BetterVision 对位复刻 P2-2a：引擎的 P2 增强——扩展槽与多目标槽、居中基准、分区域补偿、FMCO、FAFO。
// 规格：03 §1.3.5（对位族复用字段）、§1.7（目标来源 / 居中基准 / 分区域补偿 / 多目标）、§2.42（FAFO）、§2.44（FMCO）、§3（跨指令状态）、§6.4 AC-25 / 26；
//       04 §5.2–§5.4（结果槽、扩展号与多目标的装载）；10 章 S-SNP-13、S-PIX-04（扩展部分）、S-ITR-07、S-OFS-08 / 09、S-CMD-14 / 15。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）67296-67915（FMCO）、48323-48656 / 47546-48321（FAFO）、31437-31525（居中十字）、
//     34480-34560（分区域补偿与居中基准）；vsBaseVisionAlign.cpp（下称 B）37888-38420（扩展槽 / 多目标槽的写入与装载）、45457（对象拍照附带十字）。
//
// 模型（与 BV 的对应，04 §5.2）：
//   · 工作槽 m_search（BV m_mpTarget/ObjectMarkImagePos + m_vpTarget/ObjectPlatformAxisPos）——拍照指令写、FACO 等按它重算「已拍好」；
//   · 扩展槽 m_vecEx[e]（BV *_MultiEx[e]）——拍照时整侧拷像点、按位置写轴位；开着扩展时对位指令按扩展号把它装进「对位输入」；
//   · 多目标槽 m_vecMultiTarget[k]（BV m_vMutiTarget*[k]）——FTGT / FTGC 写当前槽；对位指令用第 k 槽覆盖目标，工作槽的目标也被覆盖（照抄）；
//   · 居中十字 m_vecCrossBench（BV m_mpCrossBenchMarkImagePos）——对象拍照附带图像中心；分离工位在居中计算时按目标位置最近的图像尺寸另生成；
//   · 「对位输入」AlignInput 就是 BV 对位工具里的那一份：每条对位指令按上面的规则现拼，算完不留（R-048）。
#include "AlignEngine.h"
#include "AlignOffset.h"            // offsetEntryAt、addTargetOffsetToDelta：FMCO 的 C + 补偿
#include "AlignOutput.h"            // isAxisMoveOverRun：FMCO 每组超限
#include "AlignPixelToPlatform.h"   // imageToPlatformSlot、objectPlatformPosForAlign：FAFO 计算步
#include "AlignSolve.h"             // alignPairCount：几 v 几
#include "AlignVirtual.h"           // 20261006 ZJH P2-3 kPositionVirtualMarkNum：FAFO 求取的位置虚拟只在分离 8 位
#include <QCoreApplication>         // QCoreApplication::translate：报错在产生处翻译
#include <algorithm>                // std::min、std::max
#include <array>                    // packXyd 的三个整数
#include <utility>                  // std::pair：FMCO 每组（偏差, 组号）
#include <vector>                   // 点列与 T 区数据

namespace quartz::align {

namespace {

// 20261006 ZJH 位姿 → 轴位形状（Bench 区与 FMCO 的 T 区写的是偏差量，帧形与轴位相同）
Axis3 asAxis(const Pose& p) {
    return Axis3{p.dX, p.dY, p.dDeg};   // 20261006 ZJH X、Y、角
}

// 20261006 ZJH 一个位姿的日志文本（6 位小数，与 BV 的 %f 一致）
QString poseLog(const Pose& p) {
    // 20261031 ZJH 三个分量各保留 6 位小数
    return QStringLiteral("(%1, %2, %3)").arg(p.dX, 0, 'f', 6).arg(p.dY, 0, 'f', 6).arg(p.dDeg, 0, 'f', 6);
}

// 20261006 ZJH BV 的「%.6f 格式化再 atof」：四舍五入到 6 位小数（FAFO 求出的目标固定补偿写进品种之前，VA.cpp:48444-48452）
double roundBv6(double dValue) {
    return QString::asprintf("%.6f", dValue).toDouble();   // 20261006 ZJH 与 BV 同一条 printf 路径
}

}  // namespace

// ============================================================================
// 20261006 ZJH 扩展号、复用字段、对位输入
// ============================================================================

int AlignEngine::clampExIndex(int nEx) const {
    // 20261006 ZJH vcBaseAlignTool::SetAlignExProductIndex（T:24896-24906）：越出 [0, MaxNum] 一律归 0（没开扩展时 MaxNum = 0，恒 0）
    if (nEx < 0 || nEx >= m_ws.nCalibExtensionNum + 1) {
        return 0;  // 20261031 ZJH 越界归 0
    }
    return nEx;   // 20261006 ZJH 合法
}

// 20261031 ZJH 组装对位族复用字段的解码选项，供解析指令参数用
BvAlignFamilyOptions AlignEngine::familyOptions() const {
    BvAlignFamilyOptions fo;                                     // 20261006 ZJH 对位族复用字段的解码选项（03 §1.3.5）
    fo.bMultiTarget = m_ws.options.bEnableMultiTarget;           // 20261006 ZJH P2-2a 多目标开：nP2（FAAC / FXYA 为 nP3）当多目标号
    fo.bMultiCalibExtension = extensionEnabled();                // 20261006 ZJH 多扩展开：nP3（FAAC / FXYA 为 nP4）当扩展号
    fo.bAlignExProduct = m_ws.options.bAlignExProduct;           // 20261006 ZJH FAAL / FVAL / FAAC / FXYA 取扩展号还要它
    fo.nPrevMultiTargetIndex = m_nMultiTargetIndex;              // 20261006 ZJH 多目标关时沿用（粘滞，S-CMD-08）
    return fo;                                                   // 20261006 ZJH 返回
}

// 20261031 ZJH 拼工作槽版的对位输入：目标、对象像点与对象轴位
AlignEngine::AlignInput AlignEngine::workingInput() const {
    AlignInput in;                               // 20261006 ZJH 结果
    in.vecTarget = m_search.vecTarget;           // 20261006 ZJH 目标像点 + OK + 轴位槽
    in.vecObject = m_search.vecObject;           // 20261006 ZJH 对象像点 + OK
    in.vecObjectAxis = m_vecObjectAxisAlign;     // 20261006 ZJH 对象交给对位库的轴位（每轮都写的那一份）
    // 20261006 ZJH 防御：对象轴位表长度跟着位置数（loadRuntime 已建好，这里只补不删）
    if (in.vecObjectAxis.size() < in.vecObject.size()) {
        in.vecObjectAxis.resize(in.vecObject.size());  // 20261031 ZJH 补齐缺的轴位
    }
    return in;   // 20261006 ZJH 返回
}

// 20261031 ZJH 按扩展号拼对位输入：开着扩展时用扩展槽，否则用工作槽
AlignEngine::AlignInput AlignEngine::loadAlignInput(int nEx) const {
    AlignInput in = workingInput();   // 20261006 ZJH 没开扩展：直接用工作槽（BV 未启用扩展时不装，用 Set*PlatformPos 已设好的）
    // 20261006 ZJH 开着扩展：把扩展槽 nEx 装进对位输入（SetObject/TargetInfoToAlignTool_MultiEx，B:38101-38108、38209-38217）
    if (extensionEnabled() && nEx >= 0 && nEx < m_vecEx.size()) {
        const AlignSearchExSlots& g = m_vecEx[nEx];   // 20261006 ZJH 该扩展号的槽
        in.vecTarget = g.vecTarget;                   // 20261006 ZJH 目标（像点 + OK + 轴位）
        in.vecObject = g.vecObject;                   // 20261006 ZJH 对象（像点 + OK）
        in.vecObjectAxis.clear();                     // 20261006 ZJH 对象轴位改取扩展槽里存的「每轮」轴位
        // 20261031 ZJH 逐个位置取扩展槽存的对象轴位
        for (const AlignSearchSlot& slot : g.vecObject) {
            in.vecObjectAxis.push_back(slot.axisPlatform);  // 20261031 ZJH 按位置顺序收集
        }
    }
    return in;   // 20261006 ZJH 返回
}

// 20261031 ZJH 当前工作槽里的目标，居中基准之后恢复实时目标用
QVector<AlignSearchSlot> AlignEngine::workingTargets() const {
    return m_search.vecTarget;   // 20261006 ZJH BV「设置实时的目标」= m_vpTargetPlatformAxisPos + m_mpTargetMarkImagePos，即工作槽
}

// 20261031 ZJH 开着多目标时，用当前多目标号那一组覆盖对位输入与工作槽的目标
void AlignEngine::applyMultiTargetOverride(AlignInput* pIn) {
    // 20261006 ZJH 没开多目标：什么都不做（VA.cpp:34204 等「if (optionInfo.m_bEnableMutiTarget)」）
    if (!m_ws.options.bEnableMultiTarget || pIn == nullptr) {
        return;        // 20261031 ZJH 不覆盖
    }
    ensureP2Slots();   // 20261006 ZJH 8 组槽在
    const AlignSearchMultiTarget& mt = m_vecMultiTarget[m_nMultiTargetIndex];   // 20261006 ZJH 第 k 组（号已钳在 [0,8)）
    m_bTargetSucceed = mt.bOk;   // 20261006 ZJH 「目标已拍好」= m_vbMutiTargetMarkOK[k]
    // 20261006 ZJH 这一组没拍好：不覆盖（随后的「请先保证目标搜索成功」会挡住）
    if (!mt.bOk) {
        return;                      // 20261031 ZJH 不覆盖
    }
    pIn->vecTarget = mt.vecTarget;   // 20261006 ZJH 对位输入的目标换成第 k 组（SetTargetMarkSearchResults / SetTargetPlatformPos）
    // 20261006 ZJH 副作用照抄：工作槽目标也被第 k 组覆盖（m_mpTargetMarkImagePos = …、SetTempTargetPlatformAxisPos），之后的拍照与落盘都看到它
    for (int p = 0; p < m_search.vecTarget.size() && p < mt.vecTarget.size(); ++p) {
        // 20261006 ZJH 评审 m2：「上次成功的模板号」不跟着覆盖——BV 存在独立数组 m_vnTargetSearchSuccessPatIndex（VA.cpp:34201-34211 不碰它），
        // FTGC / FOBC 的 P2 = 10 取的是最近一次真拍目标时成功的模板号，而不是第 k 组拍照时的
        const int nKeepCandidate = m_search.vecTarget[p].nCandidate;   // 20261006 ZJH 工作槽原有的模板号
        m_search.vecTarget[p] = mt.vecTarget[p];   // 20261006 ZJH 像点、OK、轴位
        m_search.vecTarget[p].nCandidate = nKeepCandidate;   // 20261006 ZJH 模板号保留工作槽自己的
        if (p < m_vecTargetAxisKnown.size()) {     // 20261031 ZJH 防御越界
            m_vecTargetAxisKnown[p] = true;        // 20261006 ZJH 轴位槽有值了
        }
    }
    // 20261031 ZJH 日志记下用的是第几组目标
    logProcess(QCoreApplication::translate("AlignEngine", "多目标：用第 %1 组目标").arg(m_nMultiTargetIndex + 1));
}

// 20261031 ZJH 按位置数与开关补齐扩展槽、多目标槽、居中十字与图像尺寸表
void AlignEngine::ensureP2Slots() {
    const int nN = std::max(0, positionNum());   // 20261006 ZJH 位置数
    // 20261006 ZJH 扩展槽：开着扩展时 1 + 扩展数 组，否则没有
    const int nExGroups = extensionEnabled() ? 1 + m_ws.nCalibExtensionNum : 0;
    if (m_vecEx.size() != nExGroups) {           // 20261031 ZJH 组数与配置不符
        m_vecEx.resize(nExGroups);   // 20261006 ZJH 组数跟配置（多出来的丢、少的补空组）
    }
    // 20261006 ZJH 每组两侧各 N 个槽
    for (AlignSearchExSlots& g : m_vecEx) {
        if (g.vecTarget.size() != nN) g.vecTarget.resize(nN);  // 20261031 ZJH 目标槽数跟位置数
        if (g.vecObject.size() != nN) g.vecObject.resize(nN);  // 20261031 ZJH 对象槽数跟位置数
    }
    // 20261006 ZJH 多目标槽：开着多目标时 8 组，否则没有
    const int nMtGroups = m_ws.options.bEnableMultiTarget ? kBvMultiTargetMax : 0;
    if (m_vecMultiTarget.size() != nMtGroups) {  // 20261031 ZJH 组数与配置不符
        m_vecMultiTarget.resize(nMtGroups);      // 20261031 ZJH 补齐或截掉到配置组数
    }
    // 20261006 ZJH 每组 N 个目标槽
    for (AlignSearchMultiTarget& g : m_vecMultiTarget) {
        if (g.vecTarget.size() != nN) g.vecTarget.resize(nN);  // 20261031 ZJH 目标槽数跟位置数
    }
    // 20261006 ZJH 居中十字与图像尺寸：N 个（缺省无效 / 0）
    if (m_vecCrossBench.size() != nN) {
        m_vecCrossBench = QVector<AlignSearchSlot>(nN);  // 20261031 ZJH 按位置数重建
    }
    if (m_vecLastImageSize.size() != nN) {               // 20261031 ZJH 尺寸表长度不对
        m_vecLastImageSize = QVector<Vec2>(nN);          // 20261031 ZJH 按位置数重建，宽高为 0
    }
}

// 20261031 ZJH 记下某个位置最近一次拿到的图像宽高，供居中十字使用
void AlignEngine::noteImageSize(int nPos, int nWidth, int nHeight) {
    ensureP2Slots();   // 20261006 ZJH 尺寸表按位置数补齐
    // 20261006 ZJH 位置越界或宽高非正（端口没给出尺寸）：不记（BV m_vImageSearch 只在真拿到帧时更新）
    if (nPos < 0 || nPos >= m_vecLastImageSize.size() || nWidth <= 0 || nHeight <= 0) {
        return;        // 20261031 ZJH 不记
    }
    m_vecLastImageSize[nPos] = Vec2{static_cast<double>(nWidth), static_cast<double>(nHeight)};   // 20261006 ZJH 宽、高
}

// 20261031 ZJH 拍照取到轴位后，同步写进扩展槽与多目标槽
void AlignEngine::syncExAxis(const SnapSpec& spec, const Axis3& axis) {
    // 20261006 ZJH 只有 FTGT / FTGC / FOBJ / FOBC 与闭环内部拍对象写（FCNT / FCNO 不写，BV 同）
    if (!spec.bWriteExSlots) {
        return;        // 20261031 ZJH 本指令不写扩展槽
    }
    ensureP2Slots();   // 20261006 ZJH 形状
    const bool bTarget = (spec.eSide == MarkSide::Target);   // 20261006 ZJH 侧
    // 20261031 ZJH 逐个本次拍照的位置
    for (int p : spec.vecPos) {
        // 20261006 ZJH 扩展槽（开着扩展且扩展号合法）：目标 SetTempTargetPlatformAxisPos_MultiEx、对象 SetTempObjectPlatformAxisPos_MultiEx（对象每轮都写）
        if (extensionEnabled() && m_nExProductIndex >= 0 && m_nExProductIndex < m_vecEx.size()) {
            AlignSearchExSlots& g = m_vecEx[m_nExProductIndex];   // 20261006 ZJH 当前扩展组
            QVector<AlignSearchSlot>& vec = bTarget ? g.vecTarget : g.vecObject;   // 20261006 ZJH 该侧
            if (p >= 0 && p < vec.size()) {   // 20261031 ZJH 位置在槽范围内才写
                vec[p].axisPlatform = axis;   // 20261006 ZJH 写轴位
            }
        }
        // 20261006 ZJH 多目标槽（只目标侧、开着多目标）：SetTempMutiTargetPlatformPos（B:37888）
        if (bTarget && m_ws.options.bEnableMultiTarget) {
            AlignSearchMultiTarget& mt = m_vecMultiTarget[m_nMultiTargetIndex];   // 20261006 ZJH 当前多目标组
            if (p >= 0 && p < mt.vecTarget.size()) {   // 20261031 ZJH 位置在槽范围内才写
                mt.vecTarget[p].axisPlatform = axis;   // 20261006 ZJH 写轴位
            }
        }
    }
}

// 20261031 ZJH 拍照后把工作槽这一侧的像点整侧拷进当前扩展组
void AlignEngine::syncExImages(MarkSide eSide) {
    // 20261006 ZJH 没开扩展：不维护扩展槽（BV 关着扩展时写的是槽 0，但对位从不装载它）
    if (!extensionEnabled()) {
        return;        // 20261031 ZJH 不维护
    }
    ensureP2Slots();   // 20261006 ZJH 形状
    // 20261006 ZJH 扩展号不合法（防御；clampExIndex 保证合法）
    if (m_nExProductIndex < 0 || m_nExProductIndex >= m_vecEx.size()) {
        return;        // 20261031 ZJH 不写
    }
    const QVector<AlignSearchSlot>& vecSrc = (eSide == MarkSide::Target) ? m_search.vecTarget : m_search.vecObject;   // 20261006 ZJH 工作槽
    AlignSearchExSlots& g = m_vecEx[m_nExProductIndex];                                                                // 20261006 ZJH 当前扩展组
    QVector<AlignSearchSlot>& vecDst = (eSide == MarkSide::Target) ? g.vecTarget : g.vecObject;                        // 20261006 ZJH 该侧
    // 20261006 ZJH 整侧拷像点（BV SetTemp*MarkSearchResults_MultiEx 是 CMarkImagePos 整体赋值），轴位保留扩展槽自己的
    for (int p = 0; p < vecSrc.size() && p < vecDst.size(); ++p) {
        const Axis3 axisKeep = vecDst[p].axisPlatform;   // 20261006 ZJH 扩展槽的轴位（按位置单独写）
        vecDst[p] = vecSrc[p];                           // 20261006 ZJH 像点、OK、模板号
        vecDst[p].axisPlatform = axisKeep;               // 20261006 ZJH 轴位不跟工作槽
    }
}

// ============================================================================
// 20261006 ZJH 分区域补偿与居中基准
// ============================================================================

bool AlignEngine::applyRegionOffset(int nCmdOffsetIndex, int nTarFixOffsetIndex) {
    const AlignOffsetByArea& cfg = m_prodCmd.regionOffset;   // 20261006 ZJH 当前品种的分区域补偿
    // 20261006 ZJH 没启用：什么都不改
    if (!cfg.bEnable) {
        return true;                // 20261031 ZJH 视为成功
    }
    int nIndex = nCmdOffsetIndex;   // 20261006 ZJH 条件不成立时用指令自带的号（BV 照样把它同时设给下料补偿号，副作用照抄）
    // 20261006 ZJH 条件成立（不分离 ∧ N = 2 ∧ 中点来源 0 / 1）：取两 Mark **图像**坐标的中点查区号（工作槽，多目标覆盖之后的）
    if (isRegionOffsetApplicable(cfg, m_ws.layout())) {
        const QVector<AlignSearchSlot>& vecSrc = (cfg.nSearchType == 0) ? m_search.vecObject : m_search.vecTarget;   // 20261006 ZJH 0 对象 / 1 目标
        // 20261006 ZJH 防御：N = 2 时两侧各 2 个槽
        if (vecSrc.size() < 2) {
            // 20261031 ZJH 槽不够两个：记参数错误
            setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "分区域补偿：结果槽不足两个"));
            return false;  // 20261031 ZJH 回失败
        }
        const Vec2 vMid = regionOffsetMidpoint(vecSrc[0].coord, vecSrc[1].coord);   // 20261006 ZJH 中点（像素）
        // 20261006 ZJH 查区号（配置非法时 BV 除零，D-113：Quartz 回失败）
        if (regionOffsetIndex(cfg, vMid, &nIndex) != AlignStatus::Ok) {
            // 20261031 ZJH 区号算不出：记参数错误并带上行列数
            setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "分区域补偿配置非法（行 %1 × 列 %2）").arg(cfg.nRows).arg(cfg.nCols));
            return false;  // 20261031 ZJH 回失败
        }
        // 20261031 ZJH 日志记下中点与查到的组号
        logProcess(QCoreApplication::translate("AlignEngine", "分区域补偿：中点 (%1, %2) → 第 %3 组")
                       .arg(vMid.dX, 0, 'f', 3).arg(vMid.dY, 0, 'f', 3).arg(nIndex + 1));
    }
    // 20261006 ZJH 补偿号与下料补偿号都设成这个号，目标固定补偿号照指令的（VA.cpp:34502-34509）
    applyOffsetIndices(nIndex, nIndex, nTarFixOffsetIndex, true, true);
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 拼居中基准用的目标：各位置换成图像中心十字，轴位一律为 0
QVector<AlignSearchSlot> AlignEngine::crossBenchTargets() const {
    const int nN = positionNum();                                     // 20261006 ZJH 位置数
    QVector<AlignSearchSlot> vec = m_vecCrossBench;                   // 20261006 ZJH 对象拍照附带的那份（不分离工位就用它，R-046 处置见差异登记）
    // 20261006 ZJH 防御：长度跟位置数
    if (vec.size() != nN) {
        vec = QVector<AlignSearchSlot>(nN);  // 20261031 ZJH 按位置数重建
    }
    // 20261006 ZJH 分离工位：目标位置 [N/2, N) 按最近一次取到的图像尺寸生成 (W/2, H/2)（BV SetDefaultCrossBenchTargetSearchMarkPos 的分离分支，
    // m_vImageSearch 无效 = 这个位置从没取过图 → 十字 NG，居中计算报 −4）
    if (m_ws.bTargetObjectSeparate) {
        // 20261031 ZJH 逐个目标位置生成十字
        for (int p = nN / 2; p < nN; ++p) {
            const Vec2 vSize = (p < m_vecLastImageSize.size()) ? m_vecLastImageSize[p] : Vec2{};   // 20261006 ZJH 宽、高
            AlignSearchSlot& slot = vec[p];                                                          // 20261006 ZJH 该位置
            slot.bValid = (vSize.dX > 0.0 && vSize.dY > 0.0);                                        // 20261006 ZJH 取过图才 OK
            slot.coord = slot.bValid ? crossBenchImagePoint(static_cast<int>(vSize.dX), static_cast<int>(vSize.dY)) : CoordPos();   // 20261006 ZJH 图像中心
        }
    }
    // 20261006 ZJH 十字的轴位一律 (0,0,0)（m_vpCrossBenchPlatformAxisPos 缺省构造、只被写成缺省构造）
    for (AlignSearchSlot& slot : vec) {
        slot.axisPlatform = Axis3();  // 20261031 ZJH 轴位清零
    }
    return vec;   // 20261006 ZJH 返回
}

// 20261031 ZJH 用图像中心十字当目标跑一次内部基准对位，取基准偏差与基准绝对位
bool AlignEngine::runBenchCenter(int nAlnIndex, const AlignInput& in, BenchOffsetSource eSource, Pose* pBench, Axis3* pBenchAxis) {
    AlignInput benchIn = in;                    // 20261006 ZJH 对象照旧
    benchIn.vecTarget = crossBenchTargets();    // 20261006 ZJH 目标换成图像中心十字（轴位 0）
    // 20261006 ZJH P2-2b 评审 M6（主会话裁定照 BV）：读平台坐标旗与读回的坐标保留——BV 只换目标像点与目标轴位（SetTargetMarkSearchResults /
    // SetTargetPlatformPos 十字），读旗为真时 ExecuteAlign 不重算 m_TargetMarkPlatformPos（BAT:34436-34439），Case2 取 [N/2, N) 的读回坐标
    //（BAT:34935-34941），目标轴位是十字的 0（加回量与轴修正都按 0 算，VA:34526-34560）。修前换成十字像点
    benchIn.bReadTargetPlatform = in.bReadTargetPlatform;
    // 20261006 ZJH 内部基准对位：补偿走基准补偿表、不做目标补偿与目标固定补偿（SetInnerAlignBench(TRUE)）；失败时错误码已记
    if (!runAlignment(nAlnIndex, benchIn, true)) {
        logProcess(QCoreApplication::translate("AlignEngine", "居中基准对位失败"));  // 20261031 ZJH 日志说明失败，错误码已在对位里记
        return false;  // 20261031 ZJH 回失败
    }
    *pBench = selectBenchOffset(m_lastOutputs, eSource);   // 20261006 ZJH FAAL / FAAC / FXYA 取 C，FACO / FALG 取 O（S-ITR-07）
    *pBenchAxis = m_lastOutputs.axisAbsolute;              // 20261006 ZJH 基准绝对位（XYD 下 Bench 区不写它，只进日志）
    // 20261031 ZJH 日志记下基准偏差与基准绝对位
    logProcess(QCoreApplication::translate("AlignEngine", "居中基准：基准偏差 %1，基准绝对位 (%2, %3, %4)")
                   .arg(poseLog(*pBench)).arg(pBenchAxis->dX, 0, 'f', 6).arg(pBenchAxis->dY, 0, 'f', 6).arg(pBenchAxis->dD, 0, 'f', 6));
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 开着居中基准时，把基准偏差编成 Bench 区帧追加到回复数据
bool AlignEngine::benchFrames(const Pose& poseBench, std::vector<BvFrame>* pvecOut) {
    // 20261006 ZJH 没开居中基准：没有 Bench 区（什么都不加）
    if (!m_ws.options.bEnableAlignBenchCenter) {
        return true;  // 20261031 ZJH 不加帧也算成功
    }
    BvFrame frame;   // 20261006 ZJH B+72（单字 B+34）三个双字，按 YXD 排（PackRePlcAlignResultInfo*BenchAxisPos 的 XYD 分支）
    // 20261006 ZJH 编不出（整数化越界 / 非有限，D-013）
    if (!m_pLink->frameBackup(asAxis(poseBench), true, &frame)) {
        // 20261031 ZJH 编不出：记打包错误
        setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 Bench 区"));
        return false;            // 20261031 ZJH 回失败
    }
    pvecOut->push_back(frame);   // 20261006 ZJH 追加在调用方已有的数据块之后
    return true;                 // 20261006 ZJH 成功
}

// ============================================================================
// 20261006 ZJH FMCO（94/94）一次算 N 组补偿（03 §2.44、S-CMD-14、03-AC-25）
// ============================================================================

void AlignEngine::cmdFmco(const BvCommand& cmd) {
    const int nCount = bvFmcoCount(cmd.anP[0]);   // 20261006 ZJH N = P1（不减 1，< 1 取绝对值）
    // 20261006 ZJH 预检（CheckSysParamIsSafe → CheckProductIsSafe → CheckAllCameraIsGrabing → CheckObjectSearchToolValid）
    if (!alignPrecheck(false)) {
        replyResult(BvCmd::FMCO, BvResultKind::Fail);   // 20261006 ZJH 只写结果再置触发
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH BV FMCO 不改扩展号、不灌扩展槽（沿用对位工具里的：最近拍照写的工作槽 + 粘滞扩展号），也不重算「已拍好」旗
    AlignInput in = workingInput();
    m_bToolReadTargetPlat = false;   // 20261006 ZJH P2-2b 评审 M1：SetIsReadTargetPlatformPos(FALSE)（VA:67449，预检之后、无条件）
    const bool bMultiTarget = m_ws.options.bEnableMultiTarget;   // 20261006 ZJH 多目标开
    // 20261006 ZJH 没开多目标：目标必须已拍好（FMCO 不看跨 PC，SetIsReadTargetPlatformPos(FALSE)，VA.cpp:67449）
    if (!bMultiTarget && !m_bTargetSucceed) {
        // 20261031 ZJH 记目标定位错误
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回 FMCO 失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH P2-2b 没开多目标：目标距离与角度复核（VA.cpp:67454-67502；不看 CheckModeWhenAlign）
    if (!bMultiTarget && !(checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in))) {
        replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 复核不过回失败，错误码复核里已记
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 对象必须已拍好
    if (!m_bObjectSucceed) {
        // 20261031 ZJH 记对象定位错误
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回 FMCO 失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH P2-2b 对象距离复核（VA.cpp:67507-67538；不查对象角度）
    if (!checkSizeDistance(MarkSide::Object, in)) {
        replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 复核不过回失败
        return;  // 20261031 ZJH 结束本指令
    }
    const int nLoop = std::min(nCount, std::min(kOffsetGroupCount, kBenchOffsetGroupCount));   // 20261006 ZJH i < N ∧ i < 25 ∧ i < 25
    const Vec2 vOff = targetOffset();                         // 20261006 ZJH 目标补偿（关 = 0）
    const AxisSign& sign = m_ws.platform.sign;                // 20261006 ZJH 轴方向（Direct 口径用不到，形参要）
    std::vector<std::pair<Pose, int>> vecGroups;              // 20261006 ZJH 每组（C + 补偿, 组号 i）
    bool bOverflowInLoop = false;                             // 20261006 ZJH 某组超限（BV bPlatformMoveOverflow 在循环里置真后 break）
    // 20261006 ZJH 逐组：多目标覆盖 → 补偿号 / 下料补偿号 = i → [居中基准] → 对位 → C + 补偿入表 → 判超限
    for (int i = 0; i < nLoop; ++i) {
        // 20261006 ZJH 开着多目标且 i < 8：第 i 组目标覆盖（该组没拍好整条失败，VA.cpp:67547-67609）
        if (bMultiTarget && i < kBvMultiTargetMax) {
            m_nMultiTargetIndex = i;          // 20261006 ZJH 多目标号逐组改（结束后停在最后一组，03 §3.1）
            applyMultiTargetOverride(&in);    // 20261006 ZJH 覆盖并置「目标已拍好」= 该组 OK
            // 20261031 ZJH 该组目标没拍好：整条失败
            if (!m_bTargetSucceed) {
                // 20261031 ZJH 记目标定位错误并带组号
                setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "多目标第 %1 组目标没有定位成功").arg(i + 1));
                replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;  // 20261031 ZJH 结束本指令
            }
            // 20261006 ZJH P2-2b 这一组目标的距离与角度复核（VA.cpp:67565-67579）
            if (!(checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in))) {
                replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 复核不过回失败
                return;  // 20261031 ZJH 结束本指令
            }
        }
        applyOffsetIndices(i, i, 0, true, false);   // 20261006 ZJH 补偿号与下料补偿号都设成 i（i ∈ [0,25) 必收；结束后停在最后一组，粘滞）
        // 20261006 ZJH 居中基准：算了但结果不用（VA.cpp:67659-67660）；失败整条失败
        if (m_ws.options.bEnableAlignBenchCenter) {
            Pose poseBench;    // 20261006 ZJH 不用
            Axis3 axisBench;   // 20261006 ZJH 不用
            // 20261031 ZJH 居中基准对位，算出的基准不用
            if (!runBenchCenter(0, in, BenchOffsetSource::PlatformMotion, &poseBench, &axisBench)) {
                replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回失败
                return;                        // 20261031 ZJH 结束本指令
            }
            in.vecTarget = workingTargets();   // 20261006 ZJH 设置实时的目标
        }
        // 20261006 ZJH 对位计算（失败整条失败，错误码 7100…7109 已记）
        if (!runAlignment(0, in)) {
            replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;               // 20261031 ZJH 结束本指令
        }
        m_nLastReportTimes = 1;   // 20261006 ZJH 过程信息次数 1
        // 20261006 ZJH 回给 PLC 的是 C + 目标补偿（直接相加，不受「补偿取反」开关影响，K-22 / X08 §5）
        const Pose poseC = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::Direct, sign);
        vecGroups.emplace_back(poseC, i);   // 20261006 ZJH 先压入再判超限（BV 顺序）
        // 20261006 ZJH 超限：整条失败、不写 T（03-AC-25「第 2 组超限 R=−1 且不写 T」）
        if (isAxisMoveOverRun(poseC, m_ws.options.moveLimit)) {
            // 20261031 ZJH 记超限错误，带组号与偏差
            setError(AlignErrCode::PlatformMoveOverFlow, {},
                     QCoreApplication::translate("AlignEngine", "第 %1 组平台偏差 %2 超出防撞限位").arg(i + 1).arg(poseLog(poseC)));
            bOverflowInLoop = true;  // 20261031 ZJH 标记超限，循环外统一回失败
            break;
        }
    }
    // 20261006 ZJH 某组超限：只写结果 [94, −1] 再置触发
    if (bOverflowInLoop) {
        replyResult(BvCmd::FMCO, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 一组都没算（P1 = 0）：BV 的超限旗初值为真、状态栏显示超限，但错误码没设、回复「成功、0 组」（X08 疑点 9，03-D19 原样）
    if (nLoop == 0) {
        // 20261031 ZJH 日志说明零组按 BV 回成功
        logProcess(QCoreApplication::translate("AlignEngine", "FMCO 组数为 0：按 BetterVision 回复成功、0 组"));
    }
    // 20261006 ZJH 成功：T 写 [n, (i+1, X, Y, D)×n]（YXD 时组内换成 (i+1, Y, X, D)；计数与组号用 e_U = 0 原样写）
    std::vector<std::int32_t> vecValues;                                   // 20261006 ZJH T 区整数
    vecValues.push_back(static_cast<std::int32_t>(vecGroups.size()));      // 20261006 ZJH 组数
    // 20261031 ZJH 逐组编成组号加 XYD 三个整数
    for (const auto& grp : vecGroups) {
        std::array<std::int32_t, 3> anXyd{};   // 20261006 ZJH 三个整数（按 YXD 排）
        // 20261006 ZJH 编不出（整数化越界，D-013）：回失败
        if (!m_pLink->packXyd(asAxis(grp.first), true, &anXyd)) {
            // 20261031 ZJH 记打包错误
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 FMCO 的临时区"));
            replyResult(BvCmd::FMCO, BvResultKind::Fail);                 // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        vecValues.push_back(static_cast<std::int32_t>(grp.second + 1));   // 20261006 ZJH 组号 1 起（i+1）
        vecValues.insert(vecValues.end(), anXyd.begin(), anXyd.end());     // 20261006 ZJH X、Y、D
    }
    const std::vector<BvFrame> vecFrames = m_pLink->splitAbsoluteDwords(m_pLink->options().areas.nTempAddr, vecValues);   // 20261006 ZJH T 区（绝对地址，超长分包）
    setError(AlignErrCode::Ok);                                            // 20261006 ZJH 成功
    // 20261031 ZJH 日志记组数与补偿号最终停在哪组
    logProcess(QCoreApplication::translate("AlignEngine", "FMCO：%1 组，补偿号停在 %2").arg(vecGroups.size()).arg(m_nOffsetIndex + 1));
    replyResult(BvCmd::FMCO, BvResultKind::Ok, vecFrames);                 // 20261006 ZJH T → [94, 0] → 触发
}

// ============================================================================
// 20261006 ZJH FAFO（92/92）目标固定补偿（03 §2.42、S-OFS-08）
// ============================================================================

bool AlignEngine::computeTargetFixOffsetNow(const AlignInput& in, OffsetEntry* pFix) {
    const int nN = positionNum();                         // 20261006 ZJH 位置数
    const AlignLayout layout = m_ws.layout();             // 20261006 ZJH 形态
    const PlatformParam& plat = m_ws.platform;            // 20261006 ZJH 平台
    // 20261006 ZJH 只在目标对象分离的工位有定义（BV ForProduct / ForDmCode 不分离直接 FALSE）
    if (!m_ws.bTargetObjectSeparate || alignPairCount(layout) <= 0) {
        // 20261031 ZJH 不分离或形态无效：记负 10 并回失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "目标固定补偿只在目标对象分离的工位上求取"));
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 当前品种的标定
    // 20261006 ZJH 没有标定（−1）
    if (!pRec) {
        // 20261031 ZJH 没有标定：记负 1 并回失败
        return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 全部结果槽
    // 20261031 ZJH 拷出全部标定槽结果
    for (const AlignCalibSlot& slot : pRec->vecSlots) {
        vecCalib.push_back(slot.info);  // 20261031 ZJH 收集该槽标定结果
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 每个位置的标定参数
    // 20261031 ZJH 拷出各位置的标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {
        vecParam.push_back(pos.param);  // 20261031 ZJH 收集该位置参数
    }
    // 20261006 ZJH 目标标定轴位 Q_{N/2}（BV m_vAlignerCalibInfos.at(N/2)，基础槽，不按扩展号偏移）
    if (static_cast<std::size_t>(nN / 2) >= vecCalib.size()) {
        // 20261031 ZJH 目标标定槽不存在：记负 1 并回失败
        return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "标定槽 %1 不存在").arg(nN / 2 + 1));
    }
    const Axis3 axisTarCalibHalf = vecCalib[static_cast<std::size_t>(nN / 2)].axisBench;   // 20261006 ZJH Q_{N/2}
    const bool bReadTar = in.bReadTargetPlatform;   // 20261006 ZJH P2-2b 跨 PC 模式 1：目标用读回的平台坐标（不查目标槽、不查目标 OK、不换算）
    // 20261006 ZJH P2-3 位置虚拟（BAT:25300-25375）：总开关开时，品种开着位置虚拟的一侧只要求实拍两位置（OK 检查、标定槽、换算）；
    // 补角点只在分离 8 位（BAT:25513「m_bTargetObjectCamSeparate && m_iMarkNum == 8」）。实拍子集越出位置数时按没开处理（D-152）；
    // 20261007 ZJH 评审 m5：位置数不是 8 时两侧都按没开（BV 子集检查不看位置数，分离 4 位开对象侧时对象半一个都不查就拿陈旧点求取、写进品种）
    std::array<int, 2> arrObjPair{};   // 20261006 ZJH 对象实拍两位置
    std::array<int, 2> arrTarPair{};   // 20261006 ZJH 目标实拍两位置
    const bool bObjPv = positionVirtualPair(MarkSide::Object, &arrObjPair);   // 20261006 ZJH 对象侧位置虚拟生效
    const bool bTarPv = positionVirtualPair(MarkSide::Target, &arrTarPair);   // 20261006 ZJH 目标侧位置虚拟生效
    // 20261006 ZJH 位置 p 是不是必须有值：虚拟的一侧只有实拍两位置，否则整半
    auto isNeeded = [&](int p) -> bool {
        if (p < nN / 2) {  // 20261031 ZJH 位置属于对象半
            return !bObjPv || p == arrObjPair[0] || p == arrObjPair[1];   // 20261006 ZJH 对象半
        }
        return !bTarPv || p == arrTarPair[0] || p == arrTarPair[1];       // 20261006 ZJH 目标半
    };
    // 20261006 ZJH 用到的标定槽（c = i + N·e）都要存在且有效（−1 / −2，与对位计算同口径）
    for (int i = 0; i < nN; ++i) {
        // 20261006 ZJH 读目标平台坐标时目标半不查
        if (bReadTar && i >= nN / 2) {
            continue;
        }
        // 20261006 ZJH P2-3 位置虚拟没拍的位置不查（D-156：BV 求取根本不查标定槽，Quartz 只查参与的）
        if (!isNeeded(i)) {
            continue;
        }
        const int c = i + nN * m_nExProductIndex;   // 20261006 ZJH 槽号
        // 20261006 ZJH 槽不存在
        if (c < 0 || c >= static_cast<int>(vecCalib.size())) {
            // 20261031 ZJH 槽不存在：记负 1 并回失败
            return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "标定槽 %1 不存在").arg(c + 1));
        }
        // 20261006 ZJH 槽无效
        if (!vecCalib[static_cast<std::size_t>(c)].bValid) {
            // 20261031 ZJH 槽无效：记负 2 并回失败
            return alignFailed(AlignError::CalibInvalid, QCoreApplication::translate("AlignEngine", "标定槽 %1 还没有有效的标定结果").arg(c + 1));
        }
    }
    // 20261006 ZJH 对象前半、目标后半都要 OK（IsAllMarkImagePosOK，BAT:25288 起；−3 / −4）；20261006 ZJH P2-3 虚拟的一侧只看实拍两位置
    for (int p = 0; p < nN; ++p) {
        // 20261006 ZJH 没拍的虚拟位置不查
        if (!isNeeded(p)) {
            continue;
        }
        // 20261006 ZJH 对象半
        if (p < nN / 2 && !in.vecObject[p].bValid) {
            // 20261031 ZJH 对象没定位成功：记负 3 并回失败
            return alignFailed(AlignError::ObjectSearchNotAllOk, QCoreApplication::translate("AlignEngine", "对象位置 %1 没有定位成功").arg(p + 1));
        }
        // 20261006 ZJH 目标半（读目标平台坐标时不查）
        if (p >= nN / 2 && !bReadTar && !in.vecTarget[p].bValid) {
            // 20261031 ZJH 目标没定位成功：记负 4 并回失败
            return alignFailed(AlignError::TargetSearchNotAllOk, QCoreApplication::translate("AlignEngine", "目标位置 %1 没有定位成功").arg(p + 1));
        }
    }
    SlotLayout sl;                                              // 20261006 ZJH 槽布局
    sl.nMarkNum = nN;                                           // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();                  // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;                 // 20261006 ZJH 扩展最大号
    sl.bSeparate = true;                                        // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;           // 20261006 ZJH 目标自标定模式
    sl.bReadTargetPlatformPos = bReadTar;                       // 20261006 ZJH P2-2b 读目标平台坐标时目标槽不要求有效
    const int nEx = m_nExProductIndex;                          // 20261006 ZJH 当前扩展号（槽 c = i + N·e）
    // 20261006 ZJH 对象像素 → 平台（全部 N 个照 BV 循环；换算失败的位置照 BV GetObjectMarkPlatformPos 的「全 OK」判定回失败）
    std::vector<CoordPos> vecObjImg;      // 20261006 ZJH 对象像点
    std::vector<Axis3> vecObjAxis;        // 20261006 ZJH 对象轴位
    // 20261031 ZJH 收集全部位置的对象像点与轴位
    for (int i = 0; i < nN; ++i) {
        vecObjImg.push_back(in.vecObject[i].coord);  // 20261031 ZJH 对象像点
        vecObjAxis.push_back(in.vecObjectAxis[i]);   // 20261031 ZJH 对象拍照轴位
    }
    // 20261006 ZJH P2-2a 评审 m6：换算结果写进 K-11 旧值表本身（BV 求取里 m_ObjectMarkPlatformPos = GetObjectMarkPlatformPos()，BAT:25473，
    // 同样原地写成员：换算成功的位置被刷新、失败的保留旧值）——之后对位遇到换算失败沿用的就是这里刷新过的点。不重构（R-045）
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(nN)) {
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(nN), CoordPos());   // 20261006 ZJH 表长不对（位置数变过）：按缺省 0 重建
    }
    std::vector<bool> vecOk;                                          // 20261006 ZJH 逐位置 OK
    std::vector<AlignStatus> vecStatus;                               // 20261006 ZJH 逐位置换算结果
    // 20261031 ZJH 全部位置像素换平台坐标，结果原地刷新旧值表
    AlignStatus eSt = objectPlatformPosForAlign(vecCalib, vecParam, plat, sl, nEx, vecObjImg, vecObjAxis, &m_vecObjectPlatCache, &vecOk, &vecStatus);
    const std::vector<CoordPos>& vecObjPlat = m_vecObjectPlatCache;   // 20261006 ZJH 下面取对象点用的别名
    // 20261006 ZJH 整体失败
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::ObjectPlatformCalcFailed, QStringLiteral("status=%1").arg(static_cast<int>(eSt)));  // 20261031 ZJH 记负 5 并回失败
    }
    std::vector<CoordPos> vecObj;   // 20261006 ZJH 对象点（前半，下标 0 起）
    // 20261031 ZJH 取对象半的平台坐标
    for (int i = 0; i < nN / 2; ++i) {
        // 20261006 ZJH 对象位置换算失败：求取失败（20261006 ZJH P2-3 没拍的虚拟位置不要求，随后被补角点盖掉）
        if (isNeeded(i) && static_cast<std::size_t>(i) < vecStatus.size() && vecStatus[static_cast<std::size_t>(i)] != AlignStatus::Ok) {
            // 20261031 ZJH 记负 5 并带位置号回失败
            return alignFailed(AlignError::ObjectPlatformCalcFailed, QCoreApplication::translate("AlignEngine", "对象位置 %1 换算失败").arg(i + 1));
        }
        vecObj.push_back(vecObjPlat[static_cast<std::size_t>(i)]);  // 20261031 ZJH 收集该对象点
    }
    // 20261006 ZJH P2-3 对象位置虚拟（BAT:25513-25777）：分离 8 位时按产品尺寸由实拍两角补另两角，原地写成员（K-11 旧值表）；尺寸 ≤ 0 求取失败
    //（BV 返回 FALSE 不设码，Quartz 记 −10）。R-045：求取不重构、不补偿
    const int nObjFill = (nN == kPositionVirtualMarkNum && bObjPv) ? positionVirtualMode(MarkSide::Object) : -1;   // 20261006 ZJH 补角点的模式
    if (nObjFill >= 0) {  // 20261031 ZJH 需要补角点
        if (!completeSideCorners(MarkSide::Object, nObjFill, &vecObj)) {  // 20261031 ZJH 补角点失败，尺寸非正
            // 20261031 ZJH 记负 10 并回失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed,
                               QCoreApplication::translate("AlignEngine", "对象产品尺寸 L1 / W1 必须为正（%1 / %2）").arg(m_prodCmd.size.dObjectL1).arg(m_prodCmd.size.dObjectW1));
        }
        // 20261006 ZJH 补过角的点写回旧值表（BAT:25560-25565 等原地写 m_ObjectMarkPlatformPos）
        for (std::size_t k = 0; k < vecObj.size() && k < m_vecObjectPlatCache.size(); ++k) {
            m_vecObjectPlatCache[k] = vecObj[k];  // 20261031 ZJH 写回旧值表
        }
    }
    // 20261006 ZJH P2-3 虚拟对象 Mark（BAT:25789-25799）：品种开着时对象点换成回放的虚拟点；回放不成记 −7
    if (!applyVirtualObject(&vecObj)) {
        return false;               // 20261031 ZJH 回放不成，错误码已记
    }
    std::vector<CoordPos> vecTar;   // 20261006 ZJH 目标点（后半，下标 0 起；已退回目标标定轴位坐标系）
    // 20261031 ZJH 逐个目标位置取平台坐标
    for (int i = nN / 2; i < nN; ++i) {
        const int c = i + nN * nEx;   // 20261006 ZJH 槽号
        CoordPos tp;                  // 20261006 ZJH 目标平台坐标（P2-3 虚拟占位缺省 0）
        if (bReadTar) {               // 20261031 ZJH 跨 PC 读目标平台坐标
            // 20261006 ZJH P2-2b 读回的平台坐标（BV 先把目标 OK 全部置真再逐个写）；没有值：−8（20261006 ZJH P2-3 没拍的虚拟位置不要求）
            if (i >= in.vecTargetPlat.size() || i >= in.vecTargetPlatOk.size() || !in.vecTargetPlatOk[i]) {
                if (isNeeded(i)) {    // 20261031 ZJH 必须有值的位置
                    // 20261031 ZJH 记负 8 并回失败
                    return alignFailed(AlignError::TargetPlatformCalcFailed, QCoreApplication::translate("AlignEngine", "目标位置 %1：跨 PC 读回的平台坐标缺失").arg(i + 1));
                }
            } else {                  // 20261031 ZJH 有读回值
                tp = in.vecTargetPlat[i];  // 20261031 ZJH 先取读回的平台坐标
                // 20261006 ZJH P2-2b 评审 M3：先把读回的点平移回各自拍照轴位的口径（BAT:25835-25863：非随平台移动、非 XYPD 时 +s⊙(A[N−1] − A_i)），
                // 再走下面的「退回目标标定轴位」——两段合起来 t' = t + s⊙(A[N−1] − Q_{N/2})，与各点自己的读回轴位无关（修前漏了这一段）
                tp = readTargetAddBack(in, i, tp);
            }
        } else {  // 20261031 ZJH 本机换算
            // 20261031 ZJH 目标像素按槽号换成平台坐标
            eSt = imageToPlatformSlot(vecCalib, vecParam, plat, sl, c, in.vecTarget[i].coord, in.vecTarget[i].axisPlatform, &tp);
            // 20261006 ZJH 换算失败：求取失败（20261006 ZJH P2-3 没拍的虚拟位置不要求，占位 0、随后被补角点盖掉）
            if (eSt != AlignStatus::Ok) {
                if (isNeeded(i)) {  // 20261031 ZJH 必须有值的位置
                    // 20261031 ZJH 记负 8 并回失败
                    return alignFailed(AlignError::TargetPlatformCalcFailed, QCoreApplication::translate("AlignEngine", "目标位置 %1 换算失败").arg(i + 1));
                }
                tp = CoordPos();   // 20261006 ZJH 占位
            }
        }
        // 20261006 ZJH t' = t + s⊙(A_tar,i − Q_{N/2})（BAT:25856-25990 两段平移合起来；R-045 不重构、不补偿）。
        // 20261006 ZJH P2-3：对象虚拟时 BV 的 A_obj 换成实拍对的最后一个（BAT:25880-25925、25962-25985），两段里的 A_obj 相减抵消，XYD 下结果不变
        vecTar.push_back(targetFixOffsetSourcePoint(tp, in.vecTarget[i].axisPlatform, axisTarCalibHalf, plat.sign));
    }
    // 20261006 ZJH P2-3 目标位置虚拟（BAT:26017-26180）：在退回目标标定轴位**之后**补角点（对位 Case3 是修正之前补，R-102 照抄）
    const int nTarFill = (nN == kPositionVirtualMarkNum && bTarPv) ? positionVirtualMode(MarkSide::Target) : -1;   // 20261006 ZJH 补角点的模式
    // 20261031 ZJH 需要补角点但补不成
    if (nTarFill >= 0 && !completeSideCorners(MarkSide::Target, nTarFill, &vecTar)) {
        // 20261031 ZJH 记负 10 并回失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "目标产品尺寸 L2 / W2 必须为正（%1 / %2）").arg(m_prodCmd.size.dTargetL2).arg(m_prodCmd.size.dTargetW2));
    }
    // 20261006 ZJH P2-2b 评审 m9：BV 求取前把对位工具里的产品 / 平台偏差清 0、再用这次求解的结果覆盖（BAT:26219-26304 GetAlginOffset 直接写
    // m_ProductOffset / m_PlatformOffset）——之后 FGPO 回的、FALG 失败回复的 A 都跟着它；求解失败保持 0
    m_poseRawProduct = Pose();    // 20261006 ZJH 产品偏差清 0
    m_poseRawPlatform = Pose();   // 20261006 ZJH 平台偏差清 0
    AlignSolveResult solveRes;    // 20261006 ZJH 这次求解的偏差
    // 20261006 ZJH 求取：用当前对位方式完整求解一次得 θp，f = (ō − t̄, −θp)
    eSt = computeTargetFixOffset(vecObj, vecTar, layout, m_prodCmd.solve, plat.eType, pFix, &solveRes);
    if (eSt != AlignStatus::Ok) {                // 20261031 ZJH 求解失败
        // 20261031 ZJH 记负 10 并带状态回失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QStringLiteral("status=%1").arg(static_cast<int>(eSt)));
    }
    m_poseRawProduct = solveRes.poseProduct;     // 20261006 ZJH 评审 m9：对位工具里的产品偏差 = 这次求解的
    m_poseRawPlatform = solveRes.posePlatform;   // 20261006 ZJH 平台偏差同
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH FAFO 目标固定补偿：步骤 0、1 取轴写槽后按关联标定没开回失败，步骤 2 求取并写进品种
void AlignEngine::cmdFafo(const BvCommand& cmd) {
    const int nType = cmd.anP[0];                     // 20261006 ZJH P1 = 步骤（不减 1）：0 目标 / 1 对象 / 2 计算
    const int nPosCode = bvParamIndex(cmd.anP[1]);    // 20261006 ZJH P2−1 = 位置码（只认 11）
    const int nOffset = bvParamIndex(cmd.anP[2]);     // 20261006 ZJH P3−1 = 目标固定补偿组号
    // 20261006 ZJH nP4−1 扩展号：BV 解析了但执行体形参未使用（VA.cpp:4980-5064）
    // 20261006 ZJH 预检（CheckSysParamIsSafe → CheckProductIsSafe → CheckAllCameraIsGrabing），失败回 [92, −1]
    if (!productAvailable(nullptr) || !camerasReady()) {
        replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;                     // 20261031 ZJH 结束本指令
    }
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH 步骤 0（目标）/ 1（对象）：取轴写轴位槽 → 采图 → 用二维码标定板求「图像 ↔ 板」映射。二维码关联标定（CalibTargetMarkEnable）
    // 归 P6、导入时已按不支持拒绝，能用的品种必然没开，BV 走的就是「请开启二维码关联标定」失败分支（VA.cpp:47785-47800 / 48210-48222）。
    // 20261007 ZJH 评审 m7：导入只在分离工位判它（BV 只在分离时读这个键），不分离工位 BV 不读、按缺省没开，走的是同一个失败分支。
    // 采图（SnapSearchImage）不做：结局只有这一种失败、PLC 看到的回复相同（R-050）
    if (nType == 0 || nType == 1) {
        const bool bTarget = (nType == 0);   // 20261006 ZJH 目标步
        std::vector<int> vecPos;             // 20261006 ZJH 位置：码 11 时目标步取后半、对象步取前半，其它码为空
        if (nPosCode == 11) {                // 20261031 ZJH 只认位置码 11
            // 20261031 ZJH 目标步取后半位置，对象步取前半
            for (int p = bTarget ? nN / 2 : 0; p < (bTarget ? nN : nN / 2); ++p) {
                vecPos.push_back(p);         // 20261031 ZJH 收集位置
            }
        }
        Axis3 axis;   // 20261006 ZJH 平台当前轴位（指令自带轴位的分支被注释，一律读 PLC）
        // 20261006 ZJH 读轴失败：回失败（对象步 BV 被测试旗门控不回复，X-56【修】回失败）
        if (!readPlcAxis(&axis)) {
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        // 20261006 ZJH 写轴位槽：目标 SetTargetPlatformPos + SetTempTargetPlatformAxisPos（+ 多目标槽）；对象 SetObjectPlatformPos + SetTempObjectPlatformAxisPos
        for (int p : vecPos) {
            if (bTarget) {  // 20261031 ZJH 目标步
                m_search.vecTarget[p].axisPlatform = axis;   // 20261006 ZJH 目标轴位槽
                m_vecTargetAxisKnown[p] = true;              // 20261006 ZJH 有值了
                if (m_ws.options.bEnableMultiTarget) {       // 20261031 ZJH 开着多目标
                    ensureP2Slots();  // 20261031 ZJH 补齐多目标槽
                    m_vecMultiTarget[m_nMultiTargetIndex].vecTarget[p].axisPlatform = axis;   // 20261006 ZJH SetTempMutiTargetPlatformPos
                }
            } else {                  // 20261031 ZJH 对象步
                m_vecObjectAxisAlign[p] = axis;              // 20261006 ZJH 交给对位库的
                m_search.vecObject[p].axisPlatform = axis;   // 20261006 ZJH Temp 槽
                m_vecObjectAxisKnown[p] = true;              // 20261006 ZJH 有值了
            }
        }
        // 20261006 ZJH P2-2a 评审 m7：BV 写完轴位就 SnapSearchImage（VA.cpp:47723），拿到帧即刷新 m_vImageSearch；Quartz 这一步不采图（R-050），
        // 按端口报告的这个位置工位的图像宽高记下（端口优先给最近一帧的尺寸，没拍过才问相机）——分离工位的居中十字因此与 BV 同样可用。
        // 问不到只记日志（BV 采不到图时 m_vImageSearch 同样不更新；回复不受影响）
        for (int p : vecPos) {
            int nW = 0;          // 20261006 ZJH 宽
            int nH = 0;          // 20261006 ZJH 高
            QString strSizeErr;  // 20261006 ZJH 问不到的原因
            // 20261006 ZJH 带停止标志（端口里的等待片间看它）
            if (m_pPort->imageSize(positionStation(p), &nW, &nH, m_bStop, &strSizeErr)) {
                noteImageSize(p, nW, nH);   // 20261006 ZJH 记下
            } else {                        // 20261031 ZJH 问不到尺寸
                // 20261031 ZJH 日志记下哪个位置问不到尺寸及原因
                logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]取不到图像尺寸：%2").arg(p + 1).arg(strSizeErr));
            }
        }
        // 20261006 ZJH 关联标定没开：目标步 eCalibWholeDmcodeFailed（6000）、对象步 eCalibTargetMarkEnable（6008），回失败
        setError(bTarget ? AlignErrCode::CalibWholeDmcodeFailed : AlignErrCode::CalibTargetMarkEnable, {},
                 QCoreApplication::translate("AlignEngine", "请开启二维码关联标定（关联标定归 P6）"));
        replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 步骤 2（计算，CaculateTarFixOffset VA.cpp:48323-48481）
    if (nType == 2) {
        // 20261006 ZJH 品种没开目标固定补偿：eTargetFixOffsetError
        if (!m_prodCmd.bTargetFixOffsetEnable) {
            // 20261031 ZJH 记目标固定补偿未开
            setError(AlignErrCode::TargetFixOffsetError, {}, QCoreApplication::translate("AlignEngine", "当前品种没有开启目标固定补偿"));
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;                       // 20261031 ZJH 结束本指令
        }
        AlignInput in = workingInput();   // 20261006 ZJH 对位工具里的数据（工作槽）
        // 20261006 ZJH P2-2b 跨 PC 模式 1（VA.cpp:48323-48481）：读远端目标平台坐标；模式 2 在这里按本机处理（BV 只判模式 1）。
        // 20261006 ZJH 评审 m6：位置号越界记 eCmdParamIsError 5000（VA:48380；修前记 4021）
        const CrossPcResult eSrc = loadCrossPcTarget(&in, AlignErrCode::CmdParamIsError, AlignErrCode::CmdParamIsError, true);
        if (eSrc == CrossPcResult::Failed) {  // 20261031 ZJH 读远端失败
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        // 20261006 ZJH 目标来源 0：目标必须已拍好；不重算旗
        if (eSrc == CrossPcResult::Local && !m_bTargetSucceed) {
            // 20261031 ZJH 记目标定位错误
            setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        // 20261006 ZJH 对象必须已拍好
        if (!m_bObjectSucceed) {
            // 20261031 ZJH 记对象定位错误
            setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;        // 20261031 ZJH 结束本指令
        }
        OffsetEntry fix;   // 20261006 ZJH 求出的目标固定补偿
        // 20261006 ZJH 求取失败（错误码已记）
        if (!computeTargetFixOffsetNow(in, &fix)) {
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        fix = OffsetEntry{roundBv6(fix.dX), roundBv6(fix.dY), roundBv6(fix.dD)};   // 20261006 ZJH %.6f 再转回（四舍五入到 6 位小数）
        // 20261006 ZJH 组号越界：BV SetAlnTargetFixOffset 拒收、不检查返回值、照样存盘回成功（失败报成功）→ Quartz 回失败（§4.1 第 2 条，D-117）
        if (nOffset < 0 || nOffset >= kOffsetGroupCount) {
            // 20261031 ZJH 记补偿号错误并带组号与范围
            setError(AlignErrCode::AlignOffsetIndexErr, {}, QCoreApplication::translate("AlignEngine", "目标固定补偿组号 %1 不在 1..%2").arg(nOffset + 1).arg(kOffsetGroupCount));
            replyResult(BvCmd::FAFO, BvResultKind::Fail);  // 20261031 ZJH 回失败
            return;       // 20261031 ZJH 结束本指令
        }
        QString strErr;   // 20261006 ZJH 落盘失败原因
        // 20261006 ZJH 写进品种（连同内存里未存盘的改动一起落盘，BV SaveProductDataInfo 整份写）；落盘失败内存也没改 → 回失败（D-117）
        // 20261031 ZJH 写进品种指定组并落盘
        if (!persistProductEdit(m_nProduct, [&](AlignProduct& product) { product.arrTargetFixOffset[static_cast<std::size_t>(nOffset)] = fix; }, &strErr)) {
            setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记落盘失败原因
            replyResult(BvCmd::FAFO, BvResultKind::Fail);             // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 结束本指令
        }
        // 20261031 ZJH 日志记下写进哪组和补偿值
        logProcess(QCoreApplication::translate("AlignEngine", "目标固定补偿第 %1 组 = (%2, %3, %4)")
                       .arg(nOffset + 1).arg(fix.dX, 0, 'f', 6).arg(fix.dY, 0, 'f', 6).arg(fix.dD, 0, 'f', 6));
        setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
        replyResult(BvCmd::FAFO, BvResultKind::Ok);    // 20261006 ZJH [92, 0] → 触发（只带结果的版本）
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH 其它步骤号：BV 返回 FALSE 不回复（设计内不回复，X-55【兼】；修正开关打开时回失败）
    setError(AlignErrCode::CmdParamIsError, {}, QCoreApplication::translate("AlignEngine", "FAFO 的步骤 P1 = %1 不支持").arg(nType));
    // 20261031 ZJH 按 BV 设计不回复并记日志，修正开关打开时改回失败
    replyDesignSilence(BvCmd::FAFO, QCoreApplication::translate("AlignEngine", "FAFO 的步骤 P1 = %1 不支持").arg(nType));
}

}  // namespace quartz::align
