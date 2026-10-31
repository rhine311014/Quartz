// 20261006 ZJH BetterVision 对位复刻 P2-2b：尺寸复核（CheckMode）与手动选点的引擎侧。
// 规格：10 章 S-IN-04（边编号、判据、点未齐或位置数不支持视为通过、角度检查缺省禁用）、S-SNP-12 / 03-AC-19（Exe*CheckModeWhenAlign）、
//       K-24、X-47、C-10（CheckModeOnly 导入兼容）、QU-08；04 §8.3、§4.6；03 §1.5 第 8 / 11 步；05 §7.7；S-HSK-12、QU-10、S-RT-02。
// 源：vsXYDVisionAlignCheck.cpp（下称 C）14-6701（四个复核函数）、vsBaseAlignTool.cpp（下称 BAT）18359-18650 / 21662-21995
//     （GetTarget/ObjectMarkPlatformPosForCheck）、vsBaseVisionAlign.cpp（下称 B）49243-49303（ExcuteManualSearch）、VA.cpp:42199（SetPlcManualSearch）。
//
// 尺寸复核（BV 的四个函数在这里是 checkSizeDistance / checkSizeAngle / checkSizeAngleTwoPos，纯数学在 AlignSizeCheck）：
//   ① 检查组号：目标看 TargetSearchExProduct、对象看 ObjectSearchExProduct，开着取当前扩展号、否则 0（C:76-81）；
//   ② CheckModeOnly（系统，导入 BV 配置时键在即真，C-10）：距离检查按「检查模式 + 总开关 + 该侧开关」强制（C:83-88）；
//   ③ 两个开关有一个关 → 通过；该侧参与的位置有一个不 OK → 通过（K-24，C:96-132）；位置数不在支持表 → 通过；
//   ④ 平台坐标按「检查用」口径现算（目标随平台移动时归一到标定轴位、需要时重构）；
//   ⑤ 输入模式（CheckMode = 0）把实测写成标准、恒通过；检查模式比 |d − Std| ≤ Thr（含等号、共用一个阈值），超差记 2025 / 2024（X-47【修】：
//      BV 有几处 NG 分支漏设错误码，这里一律设）；两种模式都把最近实测写进 New*Dis 并落盘（BV 每次整份重写 Job.xml，这里只在值变了才写）；
//   ⑥ 角度与两位置角度：BV 四个函数首行 return TRUE（X-47【兼】），缺省同样不查；平台选项 bSizeCheckAngleEnable 打开时按原设计查，超差记 2027 / 2026。
// 已登记的偏离（差异登记表 P2-2b）：某个参与位置换算不出平台坐标时不复核（BV 沿用 K-11 旧值去比）；CheckModeOnly 强制的开关不写回品种
//（BV 随 New*Dis 一起写进 Job.xml）；跨 PC 模式 1 的目标复核用读回的平台坐标（BV ForCheck 拿本机旧像点现算）。
//
// 20261006 ZJH P2-2b 评审修正：FGTW / FCNO / FCNT 集合版的复核不看 Exe*CheckModeWhenAlign（M2）；局部检查不含分离 10 位置（m7）；
//   两位置角度不在拾取 / 点胶工位上查（m10）；手动选点整点（含辅助点）写进结果槽（m8）。
// 手动选点（BV ExcuteManualSearch 是同步 SendMessage、没有超时、停止打断不了）：Quartz 经 IManualPickPort 发起 → 每 ≤20 ms 查一次 → 到点或停止就撤销，
// 「通知 PLC」打开时弹框前写 B+56 = 1、全部结束写 0（单字 B+23）。任一位置取消 / 超时 / 界面不可用 → 整体失败（9102），后面的位置不再问。
#include "AlignEngine.h"
#include "AlignPixelToPlatform.h"   // imageToPlatformSlot、objectPlatformPosForAlign、applyTargetAxisCorrection：检查用平台坐标
#include "AlignSizeCheck.h"         // sizeCheckEdges、sizeCheckPass、sizeCheckAngles、sizeCheckTwoPosAngle：复核的纯数学
#include "AlignSolve.h"             // restructPoints：检查用平台坐标的辅助点重构
#include "AlignVirtual.h"           // 20261006 ZJH P2-3 positionVirtualRealPair：检查用平台坐标的位置虚拟补角点
#include <QCoreApplication>         // QCoreApplication::translate：报错在产生处翻译
#include <QElapsedTimer>            // 手动选点的超时计时
#include <QJsonObject>              // 20261006 ZJH P2-2b 评审 m10：平台表原值（拾取 / 点胶开关）
#include <QJsonValue>               // 20261006 ZJH 原值的类型判别
#include <algorithm>                // std::max：位置数取非负
#include <cmath>                    // std::abs

namespace quartz::align {

namespace {

constexpr int kManualPickPollMs = 20;   // 20261006 ZJH 手动选点查询间隔（同时是停止标志的最长响应时间，S-RT-02）

// 20261006 ZJH 一组边长 / 角度的日志文本（3 位小数，与 BV ProductSize.txt 同精度）
QString edgesText(const std::array<double, kSizeCheckMaxEdges>& arr, int nCount) {
    QStringList lst;   // 20261006 ZJH 各项
    // 20261006 ZJH 只打有效项
    for (int i = 0; i < nCount && i < kSizeCheckMaxEdges; ++i) {
        lst << QString::number(arr[static_cast<std::size_t>(i)], 'f', 3);  // 20261031 ZJH 第 i 项按 3 位小数转文本
    }
    return lst.join(QStringLiteral(", "));   // 20261006 ZJH 逗号分隔
}

// 20261006 ZJH 4v4 自选点置零（C:1401-1428 目标、C:3721-3747 对象）：分离 8 位置、4v4 方式 12（自选点）且该侧「只用选中的点」时，
// 未启用的位置 k 让与它相关的边置 0——k = 0 → d0、d2；1 → d0、d3；2 → d1、d2；3 → d1、d3（发生在写 New*Dis 之前）
void applyCustomPosZero(const std::array<bool, kMaxPosNum>& arrEnable, SizeCheckEdges* pEdges) {
    static constexpr int s_arrEdgeA[4] = {0, 0, 1, 1};   // 20261006 ZJH 位置 k 的第一条相关边
    static constexpr int s_arrEdgeB[4] = {2, 3, 2, 3};   // 20261006 ZJH 位置 k 的第二条相关边
    // 20261006 ZJH 逐个位置看启用
    for (int k = 0; k < 4; ++k) {
        // 20261006 ZJH 启用的位置不动
        if (arrEnable[static_cast<std::size_t>(k)]) {
            continue;
        }
        pEdges->arrValue[static_cast<std::size_t>(s_arrEdgeA[k])] = 0.0;   // 20261006 ZJH 第一条边置 0
        pEdges->arrValue[static_cast<std::size_t>(s_arrEdgeB[k])] = 0.0;   // 20261006 ZJH 第二条边置 0
    }
}

}  // namespace

// ============================================================================
// 20261006 ZJH 检查用平台坐标（BAT GetTarget/ObjectMarkPlatformPosForCheck）
// ============================================================================

bool AlignEngine::targetPlatformAll(const AlignInput& in, std::vector<CoordPos>* pvecOut, std::vector<bool>* pvecOk) {
    const int nN = positionNum();   // 20261006 ZJH 位置数
    pvecOut->assign(static_cast<std::size_t>(std::max(0, nN)), CoordPos());   // 20261006 ZJH N 个，缺省 0
    pvecOk->assign(static_cast<std::size_t>(std::max(0, nN)), false);         // 20261006 ZJH 先都当换算不出
    // 20261006 ZJH 跨 PC 模式 1（只在分离工位生效）：目标就是读回的平台坐标，不再换算、不归一、不重构
    if (in.bReadTargetPlatform && m_ws.bTargetObjectSeparate) {
        // 20261006 ZJH 逐位置拷（输入形状由 loadCrossPcTarget 保证；防御越界）
        for (int i = 0; i < nN && i < in.vecTargetPlat.size() && i < in.vecTargetPlatOk.size(); ++i) {
            (*pvecOut)[static_cast<std::size_t>(i)] = in.vecTargetPlat[i];  // 20261031 ZJH 读回的平台坐标
            (*pvecOk)[static_cast<std::size_t>(i)] = in.vecTargetPlatOk[i];  // 20261031 ZJH 读回时这一位置有没有值
        }
        return true;   // 20261006 ZJH 成功
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 当前品种的标定
    // 20261006 ZJH 没有标定：一个都换算不出
    if (!pRec || in.vecTarget.size() != nN) {
        return false;                  // 20261031 ZJH 返回假，表示没有标定可用
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 全部结果槽
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 逐槽收下标定结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收下该槽的标定信息
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 每个位置的标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 逐位置收下标定参数
        vecParam.push_back(pos.param);                   // 20261031 ZJH 收下该位置的标定参数
    }
    SlotLayout sl;                                       // 20261006 ZJH 槽布局（同对位计算）
    sl.nMarkNum = nN;                                    // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();           // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;          // 20261006 ZJH 扩展最大号
    sl.bSeparate = m_ws.bTargetObjectSeparate;           // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;    // 20261006 ZJH 目标自标定模式
    const bool bNormalize = m_ws.bTargetObjectSeparate && m_ws.eTargetMove == TargetMoveType::MoveByPlatform;   // 20261006 ZJH 要不要归一到标定轴位
    const AxisSign& sign = m_ws.platform.sign;           // 20261006 ZJH 轴方向
    // 20261006 ZJH 逐位置换算（BV 循环 [0, N)，槽 c = i + N·e）
    for (int i = 0; i < nN; ++i) {
        const int c = i + nN * m_nExProductIndex;                 // 20261006 ZJH 槽号
        const AlignSearchSlot& slot = in.vecTarget[i];            // 20261006 ZJH 该位置的目标像点与拍照轴位
        CoordPos tp;                                              // 20261006 ZJH 平台坐标
        // 20261006 ZJH 换算不出：该位置不 OK（BV 照样置 OK、沿用旧值；复核这里按换算不出处理，调用方跳过）
        if (imageToPlatformSlot(vecCalib, vecParam, m_ws.platform, sl, c, slot.coord, slot.axisPlatform, &tp) != AlignStatus::Ok) {
            continue;
        }
        // 20261006 ZJH ForCheck 归一（BAT:18406-18445）：分离且目标随平台移动时 Δ = s⊙(Q_{i mod N/2} − A_tar,i)，主点与辅助点都减 Δ；
        // 标定轴位取基础槽 i mod (N/2)（BV 没加 N·扩展号，照抄）
        if (bNormalize && nN >= 2) {
            const std::size_t uCalib = static_cast<std::size_t>(i % (nN / 2));   // 20261006 ZJH 标定槽
            const Axis3 axisCalib = (uCalib < vecCalib.size()) ? vecCalib[uCalib].axisBench : Axis3();   // 20261006 ZJH Q
            const Vec2 vDelta{sign.nX * (axisCalib.dX - slot.axisPlatform.dX), sign.nY * (axisCalib.dY - slot.axisPlatform.dY)};   // 20261006 ZJH Δ
            tp = applyTargetAxisCorrection(tp, vDelta);   // 20261006 ZJH 主点与辅助点一起平移 −Δ
        }
        (*pvecOut)[static_cast<std::size_t>(i)] = tp;     // 20261006 ZJH 记下
        (*pvecOk)[static_cast<std::size_t>(i)] = true;    // 20261006 ZJH 换算成功
    }
    // 20261006 ZJH 需要重构时（IsTargetReConstruct）对目标那一侧的点重构（ExecuteTargetPlatformPosRestruct）；有点换算不出就不重构（复核会跳过）
    const std::vector<int> vecTarPos = targetPositions();   // 20261006 ZJH 目标侧位置
    // 20261006 ZJH P2-3 目标位置虚拟（分离 8 位，BAT:18453-18660）：重构之后按产品尺寸补角点；没拍的两个虚拟位置换算不出不算缺（随后被补出）
    const int nVm = sideVirtualMode(MarkSide::Target);       // 20261006 ZJH 目标侧位置虚拟模式（−1 = 不虚拟）
    std::array<int, 2> arrPair{-1, -1};                      // 20261006 ZJH 实拍两位置
    const bool bPair = (nVm >= 0) && positionVirtualRealPair(true, nVm, &arrPair);   // 20261006 ZJH 补角点生效
    std::vector<int> vecPlaceholder;                         // 20261006 ZJH 换算不出、只能等补角点的虚拟位置
    std::vector<CoordPos> vecSide;                           // 20261006 ZJH 目标侧的点（下标 0 起）
    for (int p : vecTarPos) {  // 20261031 ZJH 逐个目标侧位置收点
        // 20261006 ZJH 有一个换算不出：整侧不重构（20261006 ZJH P2-3 没拍的虚拟位置除外：占位 0，记下等补角点）
        if (!(*pvecOk)[static_cast<std::size_t>(p)]) {
            if (bPair && p != arrPair[0] && p != arrPair[1]) {  // 20261031 ZJH 没拍的虚拟位置可以等补角点
                vecPlaceholder.push_back(p);   // 20261006 ZJH 占位
            } else {  // 20261031 ZJH 实拍位置换算不出
                return true;                   // 20261031 ZJH 不重构，按已换算的结果返回
            }
        }
        // 20261031 ZJH 收下该位置的平台坐标，没换算出的是占位 0
        vecSide.push_back((*pvecOut)[static_cast<std::size_t>(p)]);
    }
    // 20261006 ZJH 重构（不需要时原样返回 Ok；P2-3 位置虚拟时 4v4 改投影版）；失败（点数不足等）按换算不出处理
    if (restructPoints(&vecSide, m_ws.layout(), m_prodCmd.solve, nVm) != AlignStatus::Ok) {
        for (int p : vecTarPos) {  // 20261031 ZJH 整侧都标成换算不出
            (*pvecOk)[static_cast<std::size_t>(p)] = false;  // 20261031 ZJH 该位置不可用于复核
        }
        return true;               // 20261031 ZJH 有标定，只是这一侧不可用
    }
    // 20261006 ZJH P2-3 补角点（尺寸 ≤ 0 时 BV 原样返回不补，BAT:18472-18476）：补成功则占位位置有了值
    if (bPair && completeSideCorners(MarkSide::Target, nVm, &vecSide)) {
        for (int p : vecPlaceholder) {                       // 20261031 ZJH 逐个占位位置
            (*pvecOk)[static_cast<std::size_t>(p)] = true;   // 20261006 ZJH 补出来了
        }
    }
    // 20261006 ZJH 写回重构（与补角点）后的点
    for (std::size_t k = 0; k < vecTarPos.size() && k < vecSide.size(); ++k) {
        (*pvecOut)[static_cast<std::size_t>(vecTarPos[k])] = vecSide[k];  // 20261031 ZJH 按目标侧位置号写回
    }
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 取某一侧参与复核的各位置平台坐标主点，有位置换算不出或没有标定时返回假
bool AlignEngine::platformForCheck(MarkSide eSide, const AlignInput& in, std::vector<Vec2>* pvecPts) {
    pvecPts->clear();   // 20261006 ZJH 清空输出
    // 20261006 ZJH 目标侧：全部位置现算后取目标那一侧
    if (eSide == MarkSide::Target) {
        std::vector<CoordPos> vecAll;   // 20261006 ZJH 全部位置的平台坐标
        std::vector<bool> vecOk;        // 20261006 ZJH 各位置换算成功与否
        // 20261006 ZJH 没有标定
        if (!targetPlatformAll(in, &vecAll, &vecOk)) {
            return false;               // 20261031 ZJH 返回假，不复核
        }
        for (int p : targetPositions()) {  // 20261031 ZJH 逐个目标侧位置
            // 20261006 ZJH 有一个换算不出：不复核
            if (!vecOk[static_cast<std::size_t>(p)]) {
                return false;              // 20261031 ZJH 返回假，不复核
            }
            pvecPts->push_back(vecAll[static_cast<std::size_t>(p)].vPos);   // 20261006 ZJH 主点
        }
        return true;   // 20261006 ZJH 成功
    }
    // 20261006 ZJH 对象侧（GetObjectMarkPlatformPosForCheck）：按对位同口径换算；用 K-11 旧值表的**副本**，复核不改对位用的旧值
    const int nN = positionNum();   // 20261006 ZJH 位置数
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 标定
    // 20261006 ZJH 没有标定或输入形状不对
    if (!pRec || in.vecObject.size() != nN || in.vecObjectAxis.size() != nN) {
        return false;                  // 20261031 ZJH 返回假，不复核
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 结果槽
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 逐槽收下标定结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收下该槽的标定信息
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 逐位置收下标定参数
        vecParam.push_back(pos.param);                   // 20261031 ZJH 收下该位置的标定参数
    }
    SlotLayout sl;                                       // 20261006 ZJH 槽布局
    sl.nMarkNum = nN;                                    // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();           // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;          // 20261006 ZJH 扩展最大号
    sl.bSeparate = m_ws.bTargetObjectSeparate;           // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;    // 20261006 ZJH 目标自标定模式
    std::vector<CoordPos> vecImg;    // 20261006 ZJH 对象像点
    std::vector<Axis3> vecAxis;      // 20261006 ZJH 对象轴位
    for (int i = 0; i < nN; ++i) {   // 20261031 ZJH 逐位置收集对象像点与拍照轴位
        vecImg.push_back(in.vecObject[i].coord);            // 20261031 ZJH 对象像点
        vecAxis.push_back(in.vecObjectAxis[i]);             // 20261031 ZJH 拍照时的轴位
    }
    std::vector<CoordPos> vecPlat = m_vecObjectPlatCache;   // 20261006 ZJH 旧值表副本
    vecPlat.resize(static_cast<std::size_t>(nN));           // 20261006 ZJH 长度跟位置数
    std::vector<bool> vecOk;                                // 20261006 ZJH 逐位置 OK（K-11 恒真）
    std::vector<AlignStatus> vecStatus;                     // 20261006 ZJH 逐位置换算结果
    // 20261006 ZJH 整体失败（非 XYD 等）
    if (objectPlatformPosForAlign(vecCalib, vecParam, m_ws.platform, sl, m_nExProductIndex, vecImg, vecAxis, &vecPlat, &vecOk, &vecStatus) != AlignStatus::Ok) {
        return false;  // 20261031 ZJH 返回假，不复核
    }
    // 20261006 ZJH P2-3 对象位置虚拟（分离 8 位，BAT:21760-21990）：重构之后按产品尺寸补角点；没拍的两个虚拟位置换算不出不算缺
    const int nVm = sideVirtualMode(MarkSide::Object);   // 20261006 ZJH 对象侧位置虚拟模式（−1 = 不虚拟）
    std::array<int, 2> arrPair{-1, -1};                  // 20261006 ZJH 实拍两位置
    const bool bPair = (nVm >= 0) && positionVirtualRealPair(false, nVm, &arrPair);   // 20261006 ZJH 补角点生效
    bool bPlaceholder = false;                           // 20261006 ZJH 有没拍的虚拟位置换算不出（要靠补角点）
    std::vector<CoordPos> vecSide;   // 20261006 ZJH 对象侧的点（下标 0 起）
    for (int p : objectPositions()) {                    // 20261031 ZJH 逐个对象侧位置
        // 20261006 ZJH 有一个换算不出：不复核（BV 沿用旧值，差异登记）；20261006 ZJH P2-3 没拍的虚拟位置除外（沿用旧值副本占位、等补角点）
        if (static_cast<std::size_t>(p) >= vecStatus.size() || vecStatus[static_cast<std::size_t>(p)] != AlignStatus::Ok) {
            if (bPair && p != arrPair[0] && p != arrPair[1]) {  // 20261031 ZJH 没拍的虚拟位置可以等补角点
                bPlaceholder = true;   // 20261006 ZJH 占位
            } else {                   // 20261031 ZJH 实拍位置换算不出
                return false;          // 20261031 ZJH 返回假，不复核
            }
        }
        vecSide.push_back(vecPlat[static_cast<std::size_t>(p)]);  // 20261031 ZJH 收下该位置的平台坐标
    }
    // 20261006 ZJH 需要时重构（IsObjectReConstruct，BAT:21752-21755；P2-3 位置虚拟时 4v4 改投影版）
    if (restructPoints(&vecSide, m_ws.layout(), m_prodCmd.solve, nVm) != AlignStatus::Ok) {
        return false;  // 20261031 ZJH 重构失败，不复核
    }
    // 20261006 ZJH P2-3 补角点；补不出（尺寸 ≤ 0，BV 原样返回）而又有占位位置：点没到齐，不复核
    if (bPair && !completeSideCorners(MarkSide::Object, nVm, &vecSide) && bPlaceholder) {
        return false;                 // 20261031 ZJH 返回假，不复核
    }
    for (const CoordPos& c : vecSide) {  // 20261031 ZJH 逐个点只取主点
        pvecPts->push_back(c.vPos);   // 20261006 ZJH 主点
    }
    return true;   // 20261006 ZJH 成功
}

// ============================================================================
// 20261006 ZJH 复核的公共件
// ============================================================================

int AlignEngine::checkInfoIndex(MarkSide eSide) const {
    // 20261006 ZJH C:76-81：目标看 TargetSearchExProduct、对象看 ObjectSearchExProduct，开着取对位工具里的扩展号，否则 0
    const bool bByEx = (eSide == MarkSide::Target) ? m_ws.options.bTargetSearchExProduct : m_ws.options.bObjectSearchExProduct;
    return bByEx ? m_nExProductIndex : 0;   // 20261006 ZJH 检查组号
}

// 20261031 ZJH 某一侧参与的位置是否全部拍好，跨 PC 模式下看读回的平台坐标
bool AlignEngine::sideMarksReady(MarkSide eSide, const AlignInput& in) const {
    // 20261006 ZJH K-24（C:96-132）：参与的位置（分离时只看本侧半区）全部 OK 才复核
    if (eSide == MarkSide::Target) {
        for (int p : targetPositions()) {  // 20261031 ZJH 逐个目标侧位置
            // 20261006 ZJH 跨 PC 模式 1：看读回的平台坐标有没有值
            const bool bOk = (in.bReadTargetPlatform && m_ws.bTargetObjectSeparate)
                                 ? (p < in.vecTargetPlatOk.size() && in.vecTargetPlatOk[p])
                                 : (p < in.vecTarget.size() && in.vecTarget[p].bValid);
            // 20261006 ZJH 有一个不 OK：点未到齐
            if (!bOk) {
                return false;  // 20261031 ZJH 点未到齐
            }
        }
        return true;   // 20261006 ZJH 到齐
    }
    // 20261006 ZJH 对象侧
    for (int p : objectPositions()) {
        if (p >= in.vecObject.size() || !in.vecObject[p].bValid) {  // 20261031 ZJH 位置越界或该位置没拍好
            return false;  // 20261031 ZJH 点未到齐
        }
    }
    return true;   // 20261006 ZJH 到齐
}

// 20261031 ZJH 改写一个检查组：同步改本条指令用的品种副本，再把同样的改动落盘到当前品种，失败只记日志
void AlignEngine::saveCheckInfo(int nIdx, const std::function<void(AlignCheckInfo&)>& fnEdit) {
    // 20261006 ZJH 本条指令用的品种副本同步改（同一条指令里后面的复核看到新标准）
    if (nIdx >= 0 && nIdx < m_prodCmd.vecChecks.size()) {
        fnEdit(m_prodCmd.vecChecks[nIdx]);  // 20261031 ZJH 套用改法到品种副本
    }
    QString strErr;   // 20261006 ZJH 落盘失败原因
    // 20261006 ZJH 落盘（BV SaveProductDataInfo 整份写，连同 FALL / FALC 的内存改动；失败只记日志，BV 不看返回值）
    const bool bOk = persistProductEdit(m_nProduct, [&](AlignProduct& product) {
        // 20261006 ZJH 盘上品种的检查组在才改
        if (nIdx >= 0 && nIdx < product.vecChecks.size()) {
            fnEdit(product.vecChecks[nIdx]);  // 20261031 ZJH 套用改法到盘上的品种
        }
    }, &strErr);  // 20261031 ZJH 落盘失败原因写到这里
    if (!bOk) {  // 20261031 ZJH 落盘失败
        // 20261031 ZJH 过程日志记下失败原因
        logProcess(QCoreApplication::translate("AlignEngine", "尺寸复核结果落盘失败：%1").arg(strErr));
    }
}

// ============================================================================
// 20261006 ZJH 距离复核（C:14-2337 CheckTargetDistance、2338-4630 CheckObjectDistance）
// ============================================================================

bool AlignEngine::checkSizeDistance(MarkSide eSide, const AlignInput& in) {
    const bool bTarget = (eSide == MarkSide::Target);   // 20261006 ZJH 侧
    const QString strSide = bTarget ? QCoreApplication::translate("AlignEngine", "目标") : QCoreApplication::translate("AlignEngine", "对象");   // 20261006 ZJH 日志用
    const int nIdx = checkInfoIndex(eSide);              // 20261006 ZJH 检查组号
    // 20261006 ZJH 检查组不存在（品种只有 CheckInfo_0 而扩展号 > 0）：按缺省（开关全关）通过
    if (nIdx < 0 || nIdx >= m_prodCmd.vecChecks.size()) {
        // 20261006 ZJH CheckModeOnly 会强制检查，但没有标准可比：记日志后通过
        if (m_sys.bCheckModeOnly) {
            // 20261031 ZJH 过程日志记下检查组不存在
            logProcess(QCoreApplication::translate("AlignEngine", "%1尺寸复核：检查组 %2 不存在，不执行检查").arg(strSide).arg(nIdx));
        }
        return true;  // 20261031 ZJH 没有标准可比，算通过
    }
    AlignCheckInfo info = m_prodCmd.vecChecks[nIdx];   // 20261006 ZJH 拷一份（强制只改副本）
    bool bSideSwitch = bTarget ? info.bCheckTargetDis : info.bCheckObjectDis;   // 20261006 ZJH 该侧开关
    // 20261006 ZJH C-10：CheckModeOnly 强制检查模式、总开关与该侧开关（C:83-88）；强制值不写回品种（差异登记）
    if (m_sys.bCheckModeOnly) {
        info.nCheckMode = 1;  // 20261031 ZJH 强制检查模式
        info.bCheckDistanceValid = true;  // 20261031 ZJH 强制打开距离检查总开关
        bSideSwitch = true;               // 20261031 ZJH 强制打开该侧开关
    }
    // 20261006 ZJH 两个开关有一个关：不检查、算通过（C:90-93）
    if (!info.bCheckDistanceValid || !bSideSwitch) {
        return true;  // 20261031 ZJH 算通过
    }
    // 20261006 ZJH 点未到齐：不检查、算通过，New*Dis 不写（K-24）
    if (!sideMarksReady(eSide, in)) {
        // 20261031 ZJH 过程日志记下点未到齐
        logProcess(QCoreApplication::translate("AlignEngine", "%1点未全部拍照完成，不执行尺寸检查").arg(strSide));
        return true;            // 20261031 ZJH 算通过
    }
    std::vector<Vec2> vecPts;   // 20261006 ZJH 该侧的平台坐标
    // 20261006 ZJH 有位置换算不出：不检查（差异登记）
    if (!platformForCheck(eSide, in, &vecPts)) {
        // 20261031 ZJH 过程日志记下换算不出
        logProcess(QCoreApplication::translate("AlignEngine", "%1尺寸复核：平台坐标换算不出，不执行检查").arg(strSide));
        return true;        // 20261031 ZJH 算通过
    }
    SizeCheckEdges edges;   // 20261006 ZJH 实测边长
    // 20261006 ZJH 位置数不在支持表：通过（C:1056-1062 default）
    if (!sizeCheckEdges(vecPts, m_ws.bTargetObjectSeparate, m_prodCmd.solve.nCirclePos, &edges)) {
        return true;        // 20261031 ZJH 算通过
    }
    // 20261006 ZJH 4v4 自选点置零（分离 8 位置、方式 12、该侧「只用选中的点」）
    const AlignPosSet& ps = m_prodCmd.solve.posSet;   // 20261006 ZJH 自选点设置
    // 20261031 ZJH 分离 8 位置、4v4 自选点方式、且该侧只用选中的点
    if (m_ws.bTargetObjectSeparate && positionNum() == 8 && m_prodCmd.solve.e4v4 == Align4v4Mode::Custom &&
        (bTarget ? ps.bOnlyUsedTarget : ps.bOnlyUsedObject)) {
        applyCustomPosZero(bTarget ? ps.arrEnableTarget : ps.arrEnableObject, &edges);  // 20261031 ZJH 把未启用位置相关的边置 0
    }
    std::array<double, kSizeCheckMaxEdges> arrNew{};   // 20261006 ZJH 最近实测（多余项 0，C:154-166）
    for (int i = 0; i < edges.nCount && i < kSizeCheckMaxEdges; ++i) {                  // 20261031 ZJH 只拷有效边数
        arrNew[static_cast<std::size_t>(i)] = edges.arrValue[static_cast<std::size_t>(i)];                   // 20261031 ZJH 第 i 条实测边长
    }
    const std::array<double, kSizeCheckMaxEdges> arrStd = bTarget ? info.arrTargetDis : info.arrObjectDis;   // 20261006 ZJH 标准
    const double dThr = bTarget ? info.dTargetDisThreshold : info.dObjectDisThreshold;                       // 20261006 ZJH 阈值
    bool bPass = true;   // 20261006 ZJH 结果
    // 20261006 ZJH 检查模式：比对（位置码 19 / 20 的局部检查只在 4 边的矩形类判 d0 / d1，C:559-645）
    if (info.nCheckMode != 0) {
        const int nIndex = bTarget ? m_nCheckTargetDistanceIndex : m_nCheckObjectDistanceIndex;   // 20261006 ZJH 局部检查索引
        // 20261006 ZJH P2-2b 评审 m7：BV 的局部检查只写在不分离 4 / 5 位置与分离 8 位置三个分支里（目标 C:560 / 864 / 1529、对象 2880 / 3189 / 3841），
        // 分离 10 位置（5v5，去掉圆位置后同样是 4 条边）没有——照 BV 全判
        const bool bLocalBranch = (edges.nCount == 4) && !(m_ws.bTargetObjectSeparate && positionNum() == 10);
        int nOnly = -1;   // 20261006 ZJH −1 = 全判
        if (bLocalBranch && nIndex == 19) {  // 20261031 ZJH 局部检查索引 19
            nOnly = 0;    // 20261006 ZJH 只判上边
        } else if (bLocalBranch && nIndex == 20) {  // 20261031 ZJH 局部检查索引 20
            nOnly = 1;    // 20261006 ZJH 只判下边
        }
        // 20261031 ZJH 逐边比实测与标准，nOnly 限定只判某一边
        bPass = sizeCheckPass(edges, arrStd, dThr, nOnly);
    }
    // 20261006 ZJH 产品尺寸日志（BV ProductSize.txt 一行：模式、标准、实测、结果）
    logProcess(QCoreApplication::translate("AlignEngine", "%1产品尺寸信息 模式:%2, 标准:[%3], 实测:[%4], 阈值:%5, 结果:%6")
                   .arg(strSide).arg(info.nCheckMode).arg(edgesText(arrStd, edges.nCount), edgesText(arrNew, edges.nCount))
                   .arg(dThr, 0, 'f', 3).arg(bPass ? 1 : 0));
    // 20261006 ZJH 写回：最近实测每次都写；输入模式再把实测写成标准（C:154-216）。值没变就不落盘（BV 每次整份重写，这里省掉无变化的写）
    const bool bInput = (info.nCheckMode == 0);   // 20261006 ZJH 输入模式
    const AlignCheckInfo& cur = m_prodCmd.vecChecks[nIdx];   // 20261006 ZJH 当前存档值
    // 20261031 ZJH 最近实测有变，或输入模式下标准要改
    const bool bChanged = (bTarget ? cur.arrNewTargetDis : cur.arrNewObjectDis) != arrNew ||
                          (bInput && (bTarget ? cur.arrTargetDis : cur.arrObjectDis) != arrNew);   // 20261006 ZJH 有没有变化
    if (bChanged) {  // 20261031 ZJH 有变化才落盘
        // 20261031 ZJH 写回检查组：最近实测，输入模式时连标准一起写
        saveCheckInfo(nIdx, [&](AlignCheckInfo& c) {
            // 20261006 ZJH 目标侧
            if (bTarget) {
                c.arrNewTargetDis = arrNew;  // 20261031 ZJH 目标最近实测
                if (bInput) c.arrTargetDis = arrNew;  // 20261031 ZJH 输入模式：实测即标准
            } else {  // 20261031 ZJH 对象侧
                c.arrNewObjectDis = arrNew;           // 20261031 ZJH 对象最近实测
                if (bInput) c.arrObjectDis = arrNew;  // 20261031 ZJH 输入模式：实测即标准
            }
        });
    }
    // 20261006 ZJH 超差：记 2025 / 2024（X-47【修】：BV 部分分支漏设）
    if (!bPass) {
        // 20261031 ZJH 记错误码：目标或对象尺寸超差，带上实测、标准与阈值
        setError(bTarget ? AlignErrCode::TargetProductSizeWarn : AlignErrCode::ObjectProductSizeWarn, {},
                 QCoreApplication::translate("AlignEngine", "%1尺寸超差：实测 [%2]，标准 [%3]，阈值 %4")
                     .arg(strSide, edgesText(arrNew, edges.nCount), edgesText(arrStd, edges.nCount)).arg(dThr, 0, 'f', 3));
        return false;  // 20261031 ZJH 复核不通过
    }
    return true;   // 20261006 ZJH 通过
}

// ============================================================================
// 20261006 ZJH 角度复核（C:4631-6312；X-47 修正开关打开才查）
// ============================================================================

bool AlignEngine::checkSizeAngle(MarkSide eSide, const AlignInput& in) {
    // 20261006 ZJH X-47【兼】：BV 首行 return TRUE，缺省不查
    if (!m_ws.options.bSizeCheckAngleEnable) {
        return true;  // 20261031 ZJH 不查，算通过
    }
    const bool bTarget = (eSide == MarkSide::Target);   // 20261006 ZJH 侧
    const int nIdx = checkInfoIndex(eSide);              // 20261006 ZJH 检查组号
    // 20261006 ZJH 检查组不存在：通过
    if (nIdx < 0 || nIdx >= m_prodCmd.vecChecks.size()) {
        return true;  // 20261031 ZJH 算通过
    }
    const AlignCheckInfo info = m_prodCmd.vecChecks[nIdx];   // 20261006 ZJH 检查组
    // 20261006 ZJH 总开关或该侧角度开关关：通过
    if (!info.bCheckDistanceValid || !(bTarget ? info.bCheckTargetAngle : info.bCheckObjectAngle)) {
        return true;            // 20261031 ZJH 算通过
    }
    std::vector<Vec2> vecPts;   // 20261006 ZJH 该侧的平台坐标
    // 20261006 ZJH 点未到齐或换算不出：通过
    if (!sideMarksReady(eSide, in) || !platformForCheck(eSide, in, &vecPts)) {
        return true;      // 20261031 ZJH 算通过
    }
    SizeCheckEdges ang;   // 20261006 ZJH 四个相邻边夹角差
    // 20261006 ZJH 只支持 4 点（不分离 4 / 分离 8）；其余通过
    if (!sizeCheckAngles(vecPts, &ang)) {
        return true;      // 20261031 ZJH 算通过
    }
    // 20261006 ZJH 输入模式：实测写成标准，恒通过
    if (info.nCheckMode == 0) {
        std::array<double, kSizeCheckMaxEdges> arrNew{};   // 20261006 ZJH 新标准（多余项 0）
        for (int i = 0; i < ang.nCount && i < kSizeCheckMaxEdges; ++i) {  // 20261031 ZJH 只拷有效项
            arrNew[static_cast<std::size_t>(i)] = ang.arrValue[static_cast<std::size_t>(i)];  // 20261031 ZJH 第 i 个实测角
        }
        // 20261006 ZJH 值变了才落盘
        if ((bTarget ? info.arrTargetAngle : info.arrObjectAngle) != arrNew) {
            // 20261031 ZJH 实测角写成该侧的标准角
            saveCheckInfo(nIdx, [&](AlignCheckInfo& c) { (bTarget ? c.arrTargetAngle : c.arrObjectAngle) = arrNew; });
        }
        return true;  // 20261031 ZJH 输入模式恒通过
    }
    const std::array<double, kSizeCheckMaxEdges>& arrStd = bTarget ? info.arrTargetAngle : info.arrObjectAngle;   // 20261006 ZJH 标准角
    const double dThr = bTarget ? info.dTargetAngleThreshold : info.dObjectAngleThreshold;                       // 20261006 ZJH 阈值（度）
    // 20261006 ZJH 超差：记 2027 / 2026
    if (!sizeCheckPass(ang, arrStd, dThr, -1)) {
        // 20261031 ZJH 记错误码：目标或对象角度超差，带上实测、标准与阈值
        setError(bTarget ? AlignErrCode::TargetProductAngleWarn : AlignErrCode::ObjectProductAngleWarn, {},
                 QCoreApplication::translate("AlignEngine", "角度超差：实测 [%1]，标准 [%2]，阈值 %3")
                     .arg(edgesText(ang.arrValue, ang.nCount), edgesText(arrStd, ang.nCount)).arg(dThr, 0, 'f', 3));
        return false;  // 20261031 ZJH 复核不通过
    }
    return true;   // 20261006 ZJH 通过
}

// 20261031 ZJH 两位置连线角度复核，只在不分离 2 位或分离 4 位、且不是拾取点胶工位时查
bool AlignEngine::checkSizeAngleTwoPos(MarkSide eSide, const AlignInput& in) {
    // 20261006 ZJH X-47【兼】：缺省不查
    if (!m_ws.options.bSizeCheckAngleEnable) {
        return true;  // 20261031 ZJH 不查，算通过
    }
    const int nN = positionNum();                         // 20261006 ZJH 位置数
    const bool bSep = m_ws.bTargetObjectSeparate;         // 20261006 ZJH 分离
    // 20261006 ZJH 只在「不分离 N = 2」或「分离 N = 4」时生效（C:6335-6342）；20261006 ZJH P2-2b 评审 m10：而且不是拾取 / 点胶工位（同一条件里的
    // m_bPlatformPick == FALSE && m_bPlatformGlue == FALSE，「仅支持上料应用」）
    if (!((nN == 2 && !bSep) || (nN == 4 && bSep)) || platformPickOrGlue()) {
        return true;  // 20261031 ZJH 不查，算通过
    }
    const bool bTarget = (eSide == MarkSide::Target);   // 20261006 ZJH 侧
    const int nIdx = checkInfoIndex(eSide);              // 20261006 ZJH 检查组号
    if (nIdx < 0 || nIdx >= m_prodCmd.vecChecks.size()) {    // 20261031 ZJH 检查组不存在
        return true;  // 20261031 ZJH 算通过
    }
    const AlignCheckInfo info = m_prodCmd.vecChecks[nIdx];   // 20261006 ZJH 检查组
    // 20261006 ZJH 开关关：通过
    if (!info.bCheckDistanceValid || !(bTarget ? info.bCheckTargetAngle : info.bCheckObjectAngle)) {
        return true;            // 20261031 ZJH 算通过
    }
    std::vector<Vec2> vecPts;   // 20261006 ZJH 两个点：分离时目标是 P2→P3，对象恒 P0→P1
    // 20261031 ZJH 点未到齐、换算不出或不是恰好两点都算通过
    if (!sideMarksReady(eSide, in) || !platformForCheck(eSide, in, &vecPts) || vecPts.size() != 2) {
        return true;            // 20261031 ZJH 算通过
    }
    const double dAngle = sizeCheckTwoPosAngle(vecPts[0], vecPts[1]);   // 20261006 ZJH 连线方向 [−180,180)
    // 20261006 ZJH 输入模式：写成标准 0
    if (info.nCheckMode == 0) {
        if ((bTarget ? info.arrTargetAngle[0] : info.arrObjectAngle[0]) != dAngle) {  // 20261031 ZJH 值变了才落盘
            // 20261031 ZJH 实测角写成该侧第 0 个标准角
            saveCheckInfo(nIdx, [&](AlignCheckInfo& c) { (bTarget ? c.arrTargetAngle : c.arrObjectAngle)[0] = dAngle; });
        }
        return true;  // 20261031 ZJH 输入模式恒通过
    }
    const double dStd = bTarget ? info.arrTargetAngle[0] : info.arrObjectAngle[0];               // 20261006 ZJH 标准
    const double dThr = bTarget ? info.dTargetAngleThreshold : info.dObjectAngleThreshold;       // 20261006 ZJH 阈值
    // 20261006 ZJH 超差（含等号为通过）
    if (std::abs(dAngle - dStd) > dThr) {
        // 20261031 ZJH 记错误码：两位置角度超差，带上实测、标准与阈值
        setError(bTarget ? AlignErrCode::TargetProductAngleWarn : AlignErrCode::ObjectProductAngleWarn, {},
                 QCoreApplication::translate("AlignEngine", "两位置角度超差：实测 %1°，标准 %2°，阈值 %3°")
                     .arg(dAngle, 0, 'f', 3).arg(dStd, 0, 'f', 3).arg(dThr, 0, 'f', 3));
        return false;  // 20261031 ZJH 复核不通过
    }
    return true;   // 20261006 ZJH 通过
}

// 20261031 ZJH 工位是否为拾取或点胶工位，读平台表原值里的两个开关
bool AlignEngine::platformPickOrGlue() const {
    // 20261006 ZJH P2-2b 评审 m10：平台表的 PlatformPick / EnableGlue 没有类型化字段（拾取归 P3、点胶归 P4，导入时开着就报不支持），
    // 原值在工位 extra 的 bvPlatformTable 里（叶子是文本，也兼容数值）
    const QJsonObject oRaw = m_ws.extra.value(QStringLiteral("bvPlatformTable")).toObject();   // 20261006 ZJH 平台表原值
    // 20261006 ZJH 一个开关非 0 即算开
    auto isOn = [&oRaw](const char* szKey) {
        const QJsonValue v = oRaw.value(QString::fromLatin1(szKey));   // 20261006 ZJH 原值
        // 20261006 ZJH 文本按整数读（"1"），读不出按 0
        if (v.isString()) {
            return v.toString().trimmed().toInt() != 0;                // 20261031 ZJH 非 0 即开
        }
        // 20261006 ZJH 布尔
        if (v.isBool()) {
            return v.toBool();           // 20261031 ZJH 布尔原值
        }
        return v.toDouble(0.0) != 0.0;   // 20261006 ZJH 数值；缺键 / 其它类型取 0
    };
    return isOn("PlatformPick") || isOn("EnableGlue");   // 20261006 ZJH 拾取或点胶
}

// 20261031 ZJH 拍照指令执行完后的尺寸复核：按指令种类决定查哪一侧、查哪几项，不通过返回假
bool AlignEngine::snapSizeChecks(const SnapSpec& spec) {
    const AlignInput in = workingInput();   // 20261006 ZJH 拍照阶段对位工具里就是工作槽（SetTarget/ObjectMarkSearchResults 刚写过）
    const int nN = positionNum();           // 20261006 ZJH 位置数
    // 20261006 ZJH FTGT / FTGC（VA.cpp:14926-14946、16914-16937）：不在对位时检查时，目标距离 → 角度 → 两位置角度（系统位置数为 2）
    if (spec.eCmd == BvCmd::FTGT || spec.eCmd == BvCmd::FTGC) {
        if (m_ws.options.bExeTargetCheckWhenAlign) {  // 20261031 ZJH 设为对位时检查
            return true;   // 20261006 ZJH S-SNP-12：留到对位指令做
        }
        // 20261031 ZJH 依次查距离、角度，位置数为 2 时再查两位置角度
        return checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in) &&
               (nN != 2 || checkSizeAngleTwoPos(MarkSide::Target, in));
    }
    // 20261006 ZJH FOBJ（VA.cpp:20825）：只查对象距离，不查角度
    if (spec.eCmd == BvCmd::FOBJ) {
        return m_ws.options.bExeObjectCheckWhenAlign || checkSizeDistance(MarkSide::Object, in);  // 20261031 ZJH 对位时检查就留给对位指令，否则查距离
    }
    // 20261006 ZJH FOBC（VA.cpp:22379-22412）：本次拍的位置多于 1 个才查距离与角度，恰 2 个再查两位置角度
    if (spec.eCmd == BvCmd::FOBC) {
        if (m_ws.options.bExeObjectCheckWhenAlign) {     // 20261031 ZJH 设为对位时检查
            return true;  // 20261031 ZJH 留给对位指令做
        }
        const std::size_t uCount = spec.vecPos.size();   // 20261006 ZJH 本次位置数
        // 20261031 ZJH 多于 1 个位置查距离与角度，恰 2 个再查两位置角度
        return (uCount <= 1 || (checkSizeDistance(MarkSide::Object, in) && checkSizeAngle(MarkSide::Object, in))) &&
               (uCount != 2 || checkSizeAngleTwoPos(MarkSide::Object, in));
    }
    // 20261006 ZJH FGTW（VA.cpp:33287-33328）：一次搜齐了全部目标位置才查距离与角度。
    // 20261006 ZJH 评审 M2：不看 ExeTargetCheckModeWhenAlign（BV 这一段直接 CheckTargetDistance / CheckTargetAngle）
    if (spec.eCmd == BvCmd::FGTW) {
        if (spec.vecPos.size() != targetPositions().size()) {  // 20261031 ZJH 没搜齐全部目标位置
            return true;  // 20261031 ZJH 不查
        }
        return checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in);  // 20261031 ZJH 查目标距离与角度
    }
    return true;   // 20261006 ZJH 其它指令拍照阶段不复核（FCNT / FCNO 在各自执行体里调）
}

// ============================================================================
// 20261006 ZJH 手动选点（04 §4.6、S-HSK-12、QU-10）
// ============================================================================

ManualPickState AlignEngine::waitManualPick(const ManualPickRequest& req, ManualPickResult* pOut, QString* pWhy) {
    QElapsedTimer timer;   // 20261006 ZJH 超时计时（QU-10：BV 没有超时，Quartz 可配）
    timer.start();         // 20261031 ZJH 开始计时
    // 20261006 ZJH 轮询：每 ≤20 ms 查一次状态、看停止标志与超时
    while (true) {
        const ManualPickState eState = m_pManualPick->pollPick(req.nRequestId, pOut);   // 20261006 ZJH 查状态（不阻塞）
        // 20261006 ZJH 有结局（点好 / 取消）：返回
        if (eState != ManualPickState::Pending) {
            if (eState == ManualPickState::Cancelled) {  // 20261031 ZJH 取消：写明原因
                *pWhy = QCoreApplication::translate("AlignEngine", "操作员取消");  // 20261031 ZJH 原因是操作员取消
            }
            return eState;  // 20261031 ZJH 返回点好或取消
        }
        // 20261006 ZJH 超时：撤销界面上的请求，按没选成
        if (timer.elapsed() >= req.nTimeoutMs) {
            m_pManualPick->cancelPick(req.nRequestId);  // 20261031 ZJH 撤销界面上的请求
            *pWhy = QCoreApplication::translate("AlignEngine", "等待超过 %1 ms").arg(req.nTimeoutMs);  // 20261031 ZJH 写明超时原因
            return ManualPickState::Cancelled;          // 20261031 ZJH 按取消返回
        }
        // 20261006 ZJH 分片睡（看停止标志、喂看门狗）；停止运行：撤销请求（S-RT-02）
        if (!sleepSliced(kManualPickPollMs)) {
            m_pManualPick->cancelPick(req.nRequestId);  // 20261031 ZJH 撤销界面上的请求
            *pWhy = QCoreApplication::translate("AlignEngine", "停止运行");  // 20261031 ZJH 写明原因是停止运行
            return ManualPickState::Cancelled;          // 20261031 ZJH 按取消返回
        }
    }
}

// 20261031 ZJH 对仍失败的位置逐个请界面手动选点，选成的点写进结果槽与本次结果，全部选成返回真
bool AlignEngine::manualPickFailed(const SnapSpec& spec, SnapOutcome* pOut) {
    // 20261029 ZJH 全仓审核 A1-1（S5）：结果表为空 = 这次一个位置都没搜，不是「都选成了」——按没选成返回假
    //（不弹框、不写手动搜索标志；原因由调用方记过）。修前空表时循环一次不进、bAllPicked 保持真，拿槽里上一次的像点回 OK
    if (pOut->results.isEmpty()) {
        return false;   // 20261029 ZJH 没选成
    }
    const bool bTarget = (spec.eSide == MarkSide::Target);   // 20261006 ZJH 侧
    // 20261006 ZJH 「通知 PLC」：弹框前写 B+56 = 1（单字 B+23）；内部指令（固定目标验证）期间 PLC 不在轮询，不写
    const bool bNotify = m_ws.options.bSetVisionManualSearchToPlc && !m_bInternalCmd;
    if (bNotify) {  // 20261031 ZJH 要通知 PLC
        const BvIoReport rep = m_pLink->writeManualSearchFlag(true);   // 20261006 ZJH 写 1
        // 20261006 ZJH 写失败只记（BV 不检查 SetPlcManualSearch 的返回值）
        if (rep.eError != BvIoError::None) {
            noteIoError(rep);  // 20261031 ZJH 记下这次通信错误
            // 20261031 ZJH 过程日志记下写失败的原因
            logProcess(QCoreApplication::translate("AlignEngine", "写手动搜索标志失败：%1").arg(rep.strMsg));
        }
    }
    QVector<AlignSearchSlot>& vecSlots = bTarget ? m_search.vecTarget : m_search.vecObject;   // 20261006 ZJH 该侧的结果槽
    bool bAllPicked = true;   // 20261006 ZJH 全部选成
    // 20261006 ZJH 对每个**仍失败**的位置逐个请界面选点（B:49243-49303）；任一没选成整体失败、后面的不再问
    for (qsizetype i = 0; i < pOut->results.size(); ++i) {
        PosResult& r = pOut->results[i];   // 20261006 ZJH 该位置的结果
        // 20261006 ZJH 已成功或没拿到帧的位置不问
        if (r.bOk || r.eSnap != PosSnapStatus::Ok) {
            continue;
        }
        const int p = r.nPosition;   // 20261006 ZJH 位置号
        // 20261006 ZJH 没接界面端口：按没选成（04 §4.6：界面不可用）
        if (m_pManualPick == nullptr) {
            // 20261031 ZJH 记错误码：手动选点失败，界面没接上
            setError(AlignErrCode::ManualPickFailed, {p}, QCoreApplication::translate("AlignEngine", "手动选点界面没有接上"));
            bAllPicked = false;  // 20261031 ZJH 整体失败，后面的位置不再问
            break;
        }
        ManualPickRequest req;                                       // 20261006 ZJH 请求
        req.nRequestId = ++m_nManualPickSeq;                         // 20261006 ZJH 请求号（单调递增）
        req.strWorkstation = m_ws.strName;                           // 20261006 ZJH BV 工位名
        req.nMarkType = bTarget ? 0 : 1;                             // 20261006 ZJH 0 目标 / 1 对象
        req.nPosition = p;                                           // 20261006 ZJH 位置
        req.strStation = positionStation(p);                         // 20261006 ZJH 位置工位（界面取它最近一帧当底图）
        req.strMarkNode = positionNode(p, spec.eSide);               // 20261006 ZJH 定位节点
        req.nProduct = m_nProduct;                                   // 20261006 ZJH 当前品种
        req.nFrameTsUs = r.nFrameTsUs;                               // 20261006 ZJH 失败那一帧的时刻
        req.nImageWidth = r.nImageWidth;                             // 20261006 ZJH 帧宽
        req.nImageHeight = r.nImageHeight;                           // 20261006 ZJH 帧高
        req.nTimeoutMs = m_ws.options.nManualPickTimeoutMs;          // 20261006 ZJH 上限（QU-10）
        QString strErr;   // 20261006 ZJH 发起失败的原因
        // 20261006 ZJH 界面不可用：按没选成
        if (!m_pManualPick->beginPick(req, &strErr)) {
            // 20261031 ZJH 记错误码：手动选点失败，带上界面给的原因
            setError(AlignErrCode::ManualPickFailed, {p}, QCoreApplication::translate("AlignEngine", "手动选点界面不可用：%1").arg(strErr));
            bAllPicked = false;  // 20261031 ZJH 整体失败，后面的位置不再问
            break;
        }
        // 20261031 ZJH 过程日志记下请求选点的位置与请求号
        logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]定位失败，请求手动选点（请求号 %2）").arg(p + 1).arg(req.nRequestId));
        ManualPickResult res;   // 20261006 ZJH 选出的点
        QString strWhy;         // 20261006 ZJH 没选成的原因
        // 20261006 ZJH 没选成：取消 / 超时记 9102，停止运行记 9100
        if (waitManualPick(req, &res, &strWhy) != ManualPickState::Picked) {
            // 20261031 ZJH 记错误码：停止运行或手动选点失败，带上原因
            setError(stopRequested() ? AlignErrCode::EngineStopped : AlignErrCode::ManualPickFailed, {p},
                     QCoreApplication::translate("AlignEngine", "手动选点没选成：%1").arg(strWhy));
            bAllPicked = false;  // 20261031 ZJH 整体失败，后面的位置不再问
            break;
        }
        // 20261006 ZJH 选成：写进结果槽并置 OK（BV 对话框直接改 m_mp*MarkImagePos），本次结果同步改（下游 FGAP / FGTC 用它）。
        // 20261006 ZJH P2-2b 评审 m8：BV 把对话框的整个 CCoordPos 赋进结果槽（B:53729-53730 / 53771-53772）——主点、角度连同辅助点一起换掉；
        // 对话框给不出辅助点就是 0，失败那一拍残留的辅助点不会被带进重构
        if (p >= 0 && p < vecSlots.size()) {
            AlignSearchSlot& slot = vecSlots[p];          // 20261006 ZJH 槽
            slot.bValid = true;                           // 20261006 ZJH OK
            slot.coord = CoordPos();                      // 20261006 ZJH 整点换掉（先清）
            slot.coord.vPos = Vec2{res.dX, res.dY};       // 20261006 ZJH 主点
            slot.coord.dAngle = res.dAngleDeg;            // 20261006 ZJH 角度
            // 20261006 ZJH 辅助点逐个拷（坐标与角度）
            for (std::size_t a = 0; a < slot.coord.arrAux.size() && a < res.arrAux.size(); ++a) {
                slot.coord.arrAux[a] = Vec2{res.arrAux[a].dX, res.arrAux[a].dY};   // 20261006 ZJH 坐标
                slot.coord.arrAuxAngle[a] = res.arrAux[a].dAngle;                  // 20261006 ZJH 角度
            }
        }
        r.bOk = true;                // 20261006 ZJH 本次结果：成功
        r.dX = res.dX;               // 20261006 ZJH 主点 x
        r.dY = res.dY;               // 20261006 ZJH 主点 y
        r.dAngleDeg = res.dAngleDeg;  // 20261006 ZJH 角度
        r.arrAux = res.arrAux;       // 20261006 ZJH 评审 m8：辅助点同步（对话框给的）
        // 20261031 ZJH 过程日志记下选出的点
        logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]手动选点 (%2, %3)").arg(p + 1).arg(res.dX, 0, 'f', 3).arg(res.dY, 0, 'f', 3));
    }
    // 20261006 ZJH 结束写 0（无论成败；停止运行时同样复位，PLC 不会一直以为视觉在等人）
    if (bNotify) {
        const BvIoReport rep = m_pLink->writeManualSearchFlag(false);   // 20261006 ZJH 写 0
        if (rep.eError != BvIoError::None) {  // 20261031 ZJH 写失败只记
            noteIoError(rep);                 // 20261031 ZJH 记下这次通信错误
            // 20261031 ZJH 过程日志记下写失败的原因
            logProcess(QCoreApplication::translate("AlignEngine", "写手动搜索标志失败：%1").arg(rep.strMsg));
        }
    }
    // 20261006 ZJH 选成的点同步进当前扩展槽（与拍照写扩展槽同口径；推迟到整次成功的指令由执行体自己拷）
    if (spec.bWriteExSlots && !spec.bDeferExImages) {
        syncExImages(spec.eSide);  // 20261031 ZJH 把该侧工作槽同步进当前扩展槽
    }
    // 20261006 ZJH 全部选成：错误码回 OK（B:54018-54034 每补一个清一位，清空即 eOK）
    if (bAllPicked) {
        setError(AlignErrCode::Ok);  // 20261031 ZJH 错误码回到正常
    }
    return bAllPicked;   // 20261006 ZJH 结果
}

}  // namespace quartz::align
