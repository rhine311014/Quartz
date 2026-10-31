// 20261005 ZJH BetterVision 对位复刻 P1-4（C 阶段 第 1 条）：对位族指令执行体——FACO / FALG / FAAL / FAAC / FXYA 与拍完即对位。
// 规格：03 §1.7（对位计算公共件）、§1.8（MMVA）、§2.15–§2.18、§2.20、§3.2；02 §2.5–§2.9；04 §5.5、§6；
//       10 章 S-PIX-01…07、S-OFS-01…06、S-SOL-01…03、S-OUT-01…05、S-ITR-01…06、S-MV-01…07、S-CMD-01…09、S-REG-07、S-HSK-10。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）33433-34095（FACOAfterSearch）、34097-35142（FACO）、55122-55649（FALG）、
//     57424-58885（FAAL）、5750-6803（FAAC）、58887-60049（FXYA）、39959-40289（MMVA）、43603-43764（拍完即对位）；
//     vsBaseAlignTool.cpp（下称 BAT）33107-34620（ExecuteAlign Case1 / Case2）。
//
// 一次对位计算（runAlignment = BV ExecuteAlign 的 Case1 / Case2）按 BV 的顺序串数学库：
//   标定槽检查（−1/−2）→ 两侧结果槽全 OK（−3/−4）→ 对象像素→平台（K-11：失败也置 OK、沿用旧值）→ **对象重构（R-002 时点 1）**
//   → 补偿合成与应用（−7）→ 目标像素→平台（−8）→ 目标轴修正 → **目标重构（R-002 时点 2）** → 目标补偿 → 求解（−10）→ P / C / O / A。
// 闭环（FAAL / FAAC / FXYA）每一轮的「动 / 拍 / 回复」由数学库 decideIterateRound 决定（S-ITR-01…05），超限判定在下发 MMVA 之前（S-MV-05 / R-005），
// MMVA 到位后视觉记下当前平台位（S-MV-07），第 2 轮起是否读 PLC 轴位由 AskStagePosEachMove 决定（S-ITR-06，取轴位在拍照族里）。
//
// P1 不做（规格归 P2 / P3 / P6，导入器已对用到它们的品种打不支持标记，引擎据此回 2006）：跨 PC 目标（S-CMD-16）、多目标、多扩展、
//   虚拟位置模式、距离 / 角度复核（S-SNP-12）、分区域补偿（S-OFS-09）、居中基准对位与 Bench 区（S-ITR-07）、AOI 在线补偿、
//   目标固定补偿（S-OFS-08）、贴合轴（P6）、XYPD 专属分支（P6）、FACO 的 CSV（S-LOG-03，尚无存放目录配置）。
// 20261006 ZJH P2-2a 接上：3v3 / 4v4 / 5v5 全部方式（最优化、权重、自选点）、4v4 / 5v5 重构、对角补偿（2v2）、八字、目标固定补偿、
//   分区域补偿、居中基准与 Bench 区、多目标槽与多标定扩展槽、固定目标验证中 FACO 不回复（S-CMD-15）。
// 20261006 ZJH P2-2b 接上：跨 PC 目标（S-CMD-16：FACO / FALG / FAAL / FAAC / 拍完即对位从临时区读目标，模式 1 时 Case2 直接用读回的平台坐标；
//   20261006 ZJH 评审 M1：FXYA 不读，沿用对位工具里粘滞的读平台坐标旗与上一次读回的坐标）、
//   对位阶段的尺寸复核（S-IN-04 / S-SNP-12：FACO 不看 CheckModeWhenAlign、按「对象距离 → 对象角度 → 对象两位置 → 目标距离 → 目标角度 → 目标两位置」；
//   FALG 按「对象距离 → 目标距离 → 目标角度 → 对象两位置」；拍完即对位按「对象距离 → 目标距离 → 目标角度」；FAAC 跨 PC 读完查目标距离）。
//   仍不做：AOI 在线补偿（P5）、贴合轴与 XYPD（P6）、FACO 的 CSV。
// 20261006 ZJH P2-3 接上：分派（不分离开总开关回 −10；分离开总开关且品种任一侧位置虚拟 → Case3）、Case3（实拍子集的标定 / OK 检查、
//   对象重构后补角点、目标轴修正前补角点、Case3 轴修正、没有八字）、虚拟对象 Mark（补偿之前把对象点换成回放出的虚拟点）、
//   a0 的位置虚拟取法、FACO / FALG / FAAL 判「已拍好」按实拍子集、FAAL / FAAC 闭环拍对象按实拍子集（X-33【修】）。
//   执行顺序与各步的取舍见 runAlignment 与各执行体的注释；差异登记表「P2-2a」节登记了全部偏离。
//
// 已登记的偏离（差异登记表 P1-4C）：
//   · 目标平台坐标换算失败：BV 照样置 OK、沿用上一次的旧坐标（BAT:18245），Quartz 报 −8 回失败（对象侧 K-11 照抄）；
//   · FAAL / FAAC / FXYA 的 M < 0：BV 循环一轮不跑就回成功（没对位报成功），Quartz 回失败（§4.1 第 2 条）；
//   · FXYA 次数用尽：BV 只回失败不记 8016，Quartz 记 8016（只影响状态栏）；
//   · 拍完即对位失败时带回的轴位：BV 现算 GetAlignPlatformMovementResults（a0 + 工具里残留的平台偏差），Quartz 带上一次对位的绝对位 / 相对偏差（没对过为 0；20261006 ZJH P2-2b R-067：「上一次」跨停 / 起与 FSPC 保留）；
//   · 拍完即对位的补偿号（X-23）做成开关 bAlignAfterSearchUseOffsetIndex，缺省照 BV 传 −1（D-011 规则下即沿用粘滞号）。
// 照抄（看着像缺陷）：K-21 FACO 超限分支写「O + 原始补偿」；K-22 目标补偿叠加口径；拍完即对位回的轴位不含目标补偿
//   （BV 叠完补偿后又重新取了一次 GetAlignPlatformMovementResults，成员缓冲被刷新）；X-49 M=0 动一次即回成功；X-60 MMVA 超时不清 B+0。
#include "AlignEngine.h"
#include "AlignIterate.h"     // decideIterateRound、currentAxisAfterMove：迭代决策
#include "AlignOffset.h"      // 补偿号、补偿合成与应用、目标补偿
#include "AlignOutput.h"      // computeAlignOutputs、absoluteBaseAxisIndex、isAxisMoveOverRun
#include "AlignPixelToPlatform.h"   // 像素→平台、目标轴修正、错误号前缀
#include "AlignSolve.h"       // 重构、求解
#include "AlignVirtual.h"     // 20261006 ZJH P2-3 位置虚拟的实拍子集、轴位下标
#include <QCoreApplication>   // QCoreApplication::translate：报错在产生处翻译
#include <algorithm>          // std::max
#include <array>              // MMVA 载荷整数
#include <vector>             // 点列

namespace quartz::align {

namespace {

// 20261005 ZJH 数学库返回状态的名字（英文标识符，只进说明与日志）
const char* statusName(AlignStatus eStatus) {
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

// 20261005 ZJH 定长补偿表 → 数学库要的 vector（offsetEntryAt 按号取组，号越界含 −1 得零补偿）
template <std::size_t N>
std::vector<OffsetEntry> toVector(const std::array<OffsetEntry, N>& arr) {
    return std::vector<OffsetEntry>(arr.begin(), arr.end());   // 20261005 ZJH 原样拷
}

// 20261005 ZJH 位姿 → 轴位形状（FACO 写 MOVE_POS 的是偏差量，帧形与轴位相同）
Axis3 poseAsAxis(const Pose& p) {
    return Axis3{p.dX, p.dY, p.dDeg};   // 20261005 ZJH X、Y、角
}

// 20261005 ZJH 一个位姿的日志文本（6 位小数，与 BV 的 %f 一致）
QString poseText(const Pose& p) {
    // 20261031 ZJH 三个分量各按 6 位小数拼成括号文本
    return QStringLiteral("(%1, %2, %3)").arg(p.dX, 0, 'f', 6).arg(p.dY, 0, 'f', 6).arg(p.dDeg, 0, 'f', 6);
}

// 20261005 ZJH 一个轴位的日志文本
QString axisText(const Axis3& a) {
    // 20261031 ZJH 三轴各按 6 位小数拼成括号文本
    return QStringLiteral("(%1, %2, %3)").arg(a.dX, 0, 'f', 6).arg(a.dY, 0, 'f', 6).arg(a.dD, 0, 'f', 6);
}

}  // namespace

// ============================================================================
// 20261005 ZJH 位置集合、目标补偿、预检
// ============================================================================

std::vector<int> AlignEngine::objectPositions() const {
    const int nN = positionNum();                                  // 20261005 ZJH 位置数
    const int nEnd = m_ws.bTargetObjectSeparate ? nN / 2 : nN;     // 20261005 ZJH 分离只取前半（对象相机）
    std::vector<int> vec;                                          // 20261005 ZJH 结果
    // 20261005 ZJH [0, nEnd)
    for (int p = 0; p < nEnd; ++p) {
        vec.push_back(p);  // 20261031 ZJH 收下对象位置号
    }
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 目标侧参与对位的位置号：分离时取后半，不分离时取全部
std::vector<int> AlignEngine::targetPositions() const {
    const int nN = positionNum();                                  // 20261005 ZJH 位置数
    const int nBegin = m_ws.bTargetObjectSeparate ? nN / 2 : 0;    // 20261005 ZJH 分离只取后半（目标相机）
    std::vector<int> vec;                                          // 20261005 ZJH 结果
    // 20261005 ZJH [nBegin, N)
    for (int p = nBegin; p < nN; ++p) {
        vec.push_back(p);  // 20261031 ZJH 收下目标位置号
    }
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 当前品种的对位目标补偿量
Vec2 AlignEngine::targetOffset() const {
    // 20261005 ZJH 产品「对位目标补偿」（EnableAlnTargetOffset）关闭时为 0，打开时取 AlnTargetOffsetX / Y（mm，03 §1.7）
    return m_prodCmd.bTargetOffsetEnable ? m_prodCmd.vTargetOffset : Vec2{};
}

// 20261031 ZJH 对象侧各位置是否映射了工位与对象定位节点，没有就记错误码返回假
bool AlignEngine::objectToolsValid() {
    // 20261005 ZJH BV CheckObjectSearchToolValid：对象各位置的定位工具有效；Quartz = 位置映射了工位与对象节点
    for (int p : objectPositions()) {
        // 20261005 ZJH 没映射：对象模板无效
        if (positionStation(p).isEmpty() || positionNode(p, MarkSide::Object).isEmpty()) {
            // 20261031 ZJH 记错误码：对象模板无效，带上位置
            setError(AlignErrCode::ObjectSearchToolInvalid, {p}, QCoreApplication::translate("AlignEngine", "位置没有映射工位或对象定位节点"));
            return false;   // 20261005 ZJH 无效
        }
        // 20261006 ZJH P1-7 撤销 P1-5b 的「对象模板没装进位置工位」拒对位（D-084 已撤销）：当前品种没有对象模板时，
        // 拍对象那一拍由定位节点报未训练、按对象模板无效 2010 记码（D-102）
    }
    return true;   // 20261005 ZJH 有效
}

// 20261031 ZJH 目标侧各位置是否映射了工位与目标定位节点，没有就记错误码返回假
bool AlignEngine::targetToolsValid() {
    // 20261006 ZJH P2-2b 评审 m5：BV CheckTargetSearchToolValid（m_bValidTargetSearchTool，FOBG / FTGG 的预检）；Quartz = 目标位置映射了工位与目标节点
    for (int p : targetPositions()) {
        // 20261006 ZJH 没映射：目标模板无效
        if (positionStation(p).isEmpty() || positionNode(p, MarkSide::Target).isEmpty()) {
            // 20261031 ZJH 记错误码：目标模板无效，带上位置
            setError(AlignErrCode::TargetSearchToolInvalid, {p}, QCoreApplication::translate("AlignEngine", "位置没有映射工位或目标定位节点"));
            return false;   // 20261006 ZJH 无效
        }
    }
    return true;   // 20261006 ZJH 有效
}

// 20261031 ZJH 各位置工位的相机是否都能拍，逐个工位问端口，被停止或不能拍时记错误码返回假
bool AlignEngine::camerasReady() {
    QStringList lstChecked;   // 20261005 ZJH 已查过的工位（多个位置共用一个工位时只查一次）
    // 20261005 ZJH BV CheckAllCameraIsGrabing（X-16【修】：一律检查，不分 Debug / Release）
    for (const AlignPositionConfig& pos : m_ws.vecPositions) {
        // 20261005 ZJH 没映射工位或已查过：跳过
        if (pos.strStation.isEmpty() || lstChecked.contains(pos.strStation)) {
            continue;
        }
        lstChecked << pos.strStation;   // 20261005 ZJH 记下
        // 20261006 ZJH 评审 F1：停止运行了就不再挨个问（每问一个最多等一片进门 + 一片控制锁）
        if (stopRequested()) {
            setError(AlignErrCode::EngineStopped);   // 20261006 ZJH 9100：停止打断
            return false;                            // 20261006 ZJH 按不能拍收场（停机中不回复）
        }
        QString strErr;                 // 20261005 ZJH 原因
        // 20261005 ZJH 不能拍：eCameraNotGrab（20261006 ZJH 带停止标志：端口里的等待片间看它）
        if (!m_pPort->isReady(pos.strStation, m_bStop, &strErr)) {
            setError(AlignErrCode::CameraNotGrab, {pos.nIndex}, strErr);  // 20261031 ZJH 记错误码：相机不能采集，带上端口给的原因
            return false;   // 20261005 ZJH 不能拍
        }
    }
    return true;   // 20261005 ZJH 都能拍
}

// 20261031 ZJH 对位指令的预检：对象工具、相机、品种三项，参数决定先查哪一项
bool AlignEngine::alignPrecheck(bool bToolCheckFirst) {
    // 20261005 ZJH CheckSysParamIsSafe（平台信息、相机数、位置数、通信对象、对位工具）在 start() 已整体校验过，这里恒通过。
    // FACO / FALG：对象工具 → 相机 → 品种；FAAL / FAAC / FXYA：品种 → 相机 → 对象工具（只影响先报哪一条）
    if (bToolCheckFirst) {
        return objectToolsValid() && camerasReady() && productAvailable(nullptr);  // 20261031 ZJH 工具先查的顺序
    }
    return productAvailable(nullptr) && camerasReady() && objectToolsValid();      // 20261031 ZJH 品种先查的顺序
}

// 20261031 ZJH 设置补偿号、下料补偿号与目标固定补偿号，非法的号保持旧值，结果记进当前品种
void AlignEngine::applyOffsetIndices(int nOffset, int nBench, int nTarFix, bool bSetBench, bool bSetTarFix) {
    // 20261005 ZJH BV 在 m_csAlignerOffset 里把三个号同时写进产品参数与对位工具（VA.cpp:34262-34287）；
    // 调用方从不检查返回值：拒收的号保持上一次的值（粘滞，03 §1.3.2、S-CMD-08）
    setCurOffsetIndex(nOffset, kOffsetGroupCount, &m_nOffsetIndex, m_opts.eOffsetIndexRule);
    // 20261005 ZJH 下料补偿号（FXYA 解析出来又丢掉，不设）
    if (bSetBench) {
        setCurOffsetIndex(nBench, kBenchOffsetGroupCount, &m_nBenchOffsetIndex, m_opts.eOffsetIndexRule);  // 20261031 ZJH 按规则收下料补偿号，非法保持旧号
    }
    // 20261005 ZJH 目标固定补偿号：只收 [0,25)，负数与越界保持旧号
    if (bSetTarFix) {
        setCurTarFixOffsetIndex(nTarFix, kOffsetGroupCount, &m_nTarFixOffsetIndex);  // 20261031 ZJH 收目标固定补偿号
    }
    // 20261006 ZJH 评审 F2：BV 同时写进当前品种的产品参数（pCurProductData->m_pAlignerParam）——记进当前品种那一格，
    // 切走再切回来时取回的是这个品种自己的号，切到别的品种用别的品种的号
    m_mapOffsetIndex.insert(m_nProduct, OffsetIndexSet{m_nOffsetIndex, m_nBenchOffsetIndex, m_nTarFixOffsetIndex});
}

// 20261031 ZJH 按逐位置的 OK 重算目标与对象两个「已拍好」旗，位置虚拟时只看实拍的两个位置
void AlignEngine::recomputeSucceedFlags(bool bTarget, bool bObject, bool bVirtualSubset) {
    // 20261005 ZJH S-RT-07：FACO / FALG / FAAL / 拍完即对位按逐位置的 OK 重算「已拍好」（IsAllMarkImagePosOK）。
    // 20261006 ZJH P2-3（03 §1.7「虚拟位置模式」）：bVirtualSubset 且该侧开着位置虚拟时只看实拍的两个位置（IsAllMarkImagePosOK(子集)），
    // 没拍的虚拟位置从来不拍也算「已拍好」
    auto sideOk = [&](const QVector<AlignSearchSlot>& vecSlots, MarkSide eSide) -> bool {
        std::array<int, 2> arrPair{};   // 20261006 ZJH 实拍的两个位置
        // 20261006 ZJH 位置虚拟：只看这两个（positionVirtualPair 已保证都在 [0, N)；槽表短于 N 时防御按没拍好）
        if (bVirtualSubset && positionVirtualPair(eSide, &arrPair)) {
            bool bPairOk = true;   // 20261006 ZJH 两个都 OK
            for (int p : arrPair) {  // 20261031 ZJH 两个实拍位置逐个看
                bPairOk = bPairOk && p < vecSlots.size() && vecSlots[p].bValid;  // 20261031 ZJH 都在槽表内且都 OK 才算
            }
            return bPairOk;   // 20261006 ZJH 子集结果
        }
        bool bAll = !vecSlots.isEmpty();   // 20261005 ZJH 全 OK（空槽表不算）
        for (const AlignSearchSlot& slot : vecSlots) {  // 20261031 ZJH 逐槽看
            bAll = bAll && slot.bValid;                 // 20261031 ZJH 有一个不 OK 就不算全 OK
        }
        return bAll;   // 20261005 ZJH 全部结果
    };
    // 20261005 ZJH 目标已拍好
    if (bTarget) {
        m_bTargetSucceed = sideOk(m_search.vecTarget, MarkSide::Target);  // 20261031 ZJH 重算目标侧
    }
    // 20261005 ZJH 对象已拍好
    if (bObject) {
        m_bObjectSucceed = sideOk(m_search.vecObject, MarkSide::Object);  // 20261031 ZJH 重算对象侧
    }
}

// 20261031 ZJH 对位指令结束后按基准开关清掉对象或目标的逐位置 OK 并落盘，下次对位前必须重拍
void AlignEngine::consumeSnapState() {
    // 20261005 ZJH S-CMD-09 / 04-D3（VA.cpp:35105-35117、55636-55646）：BenchObject = 0（缺省）清对象全部 OK 并落盘；BenchTarget = 0 清目标。
    // 只清 OK（坐标与轴位保留，ResetAllMarkImagePosState(FALSE)），所以 PLC 下一次对位前必须重拍这一侧。
    // 20261006 ZJH 评审 F6：只清逐位置的 OK，**不动**「目标 / 对象已拍好」两个旗——BV 这两处只调 ResetAllMarkImagePosState + Save*PosInfo，
    // 旗不碰（分发器也不拿返回值赋旗）。FACO / FALG / FAAL / 拍完即对位的入口本来就按逐位置 OK 重算旗；FAAC / FXYA 直接用旗（照抄），
    // 于是 BenchTarget = 0 时 FACO → FAAC 照 BV 过目标门、拍对象、在对位计算里报 −4（7103），而不是在门口报 7000
    if (!m_ws.options.bBenchObject) {
        for (AlignSearchSlot& slot : m_search.vecObject) {  // 20261031 ZJH 逐个对象槽
            slot.bValid = false;   // 20261005 ZJH 作废
        }
        persistSearch(false, true);    // 20261005 ZJH SaveObjectPosInfo（不受自动对位落盘规则限制）
    }
    // 20261005 ZJH 目标侧（缺省 BenchTarget = 1：目标长期复用，含重启后）
    if (!m_ws.options.bBenchTarget) {
        for (AlignSearchSlot& slot : m_search.vecTarget) {  // 20261031 ZJH 逐个目标槽
            slot.bValid = false;   // 20261005 ZJH 作废
        }
        persistSearch(true, false);    // 20261005 ZJH SaveTargetPosInfo
    }
}

// ============================================================================
// 20261005 ZJH 对位计算（BV ExecuteAlign Case1 / Case2）
// ============================================================================

bool AlignEngine::alignFailed(AlignError eErr, const QString& strDetail) {
    // 20261005 ZJH S-PIX-10：「Err:%d 」+ 描述；只进状态栏与日志（S-HSK-11）
    setError(alignErrCodeOf(eErr), {}, QString::fromStdString(alignErrorPrefix(eErr)) + strDetail);
    return false;   // 20261005 ZJH 恒假
}

// 20261031 ZJH 对位计算：查标定与拍照结果，对象与目标像素转平台、重构、补偿、八字与目标固定补偿后求解，写出对位输出，失败记码返回假
bool AlignEngine::runAlignment(int nAlnIndex, const AlignInput& in, bool bInnerBench) {
    const int nN = positionNum();                                  // 20261005 ZJH 位置数 N
    const bool bSep = m_ws.bTargetObjectSeparate;                  // 20261005 ZJH 目标对象分离（Case2）
    const AlignLayout layout = m_ws.layout();                      // 20261005 ZJH 对位形态
    const int nPairs = alignPairCount(layout);                     // 20261005 ZJH 每侧点数（几 v 几）
    const std::vector<int> vecObjPos = objectPositions();          // 20261005 ZJH 对象位置
    const std::vector<int> vecTarPos = targetPositions();          // 20261005 ZJH 目标位置
    const PlatformParam& plat = m_ws.platform;                     // 20261005 ZJH 平台本体（轴方向 s；QF-03 待真机核对 D 的方向）
    const AlignSolveParam& solve = m_prodCmd.solve;                // 20261006 ZJH P2-2a 求解参数（各 NvsN 方式、权重、圆位置、自选点、K-12 开关）
    // 20261006 ZJH P2-2b 跨 PC 模式 1（SetIsReadTargetPlatformPos(TRUE)）：只在 Case2 生效（BV Case1 不看这个旗）——不查目标标定与目标 OK、
    // 不换算、不重构目标，直接用读回的平台坐标（BAT:34085-34113、34494-34516）
    const bool bReadTar = bSep && in.bReadTargetPlatform;
    // 20261005 ZJH N 与分离的组合没有对应的 NvsN（BV 分派 default 返回 FALSE）
    if (nPairs <= 0 || static_cast<int>(vecObjPos.size()) != nPairs || static_cast<int>(vecTarPos.size()) != nPairs) {
        // 20261031 ZJH 位置数与分离的组合无对应对位方式，按平台偏差计算失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "位置数 %1 与目标对象分离的组合没有对应的对位方式").arg(nN));
    }
    // 20261006 ZJH P2-2a 输入形状：三张表都是 N 个（调用方从工作槽 / 扩展槽 / 多目标槽拼出来，形状由 ensureP2Slots 保证；防御）
    if (in.vecTarget.size() != nN || in.vecObject.size() != nN || in.vecObjectAxis.size() != nN) {
        // 20261031 ZJH 输入槽数不对，按平台偏差计算失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "对位输入的槽数与位置数 %1 不一致").arg(nN));
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261005 ZJH 当前品种的标定（品种与标定同号，S-CFG-16）
    // 20261005 ZJH 没有标定记录：标定结果为空（−1）
    if (!pRec) {
        // 20261031 ZJH 当前品种没有标定数据
        return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
    }
    std::vector<CalibInfo> vecCalib;   // 20261005 ZJH 全部结果槽（槽 c = i + N·e）
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 逐槽收下标定结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收下该槽的标定信息
    }
    std::vector<CalibParam> vecParam;  // 20261005 ZJH 每个位置的标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 逐位置收下标定参数
        vecParam.push_back(pos.param);   // 20261031 ZJH 收下该位置的标定参数
    }
    const int nEx = m_nExProductIndex;   // 20261005 ZJH 扩展号（20261006 ZJH P2-2a：对位指令按 SetAlignExProductIndex 设好、越界已归 0）
    // 20261006 ZJH P2-3 ⓪ 分派（BAT:33107-33156 ExecuteAlign）：不分离且未开总开关 → Case1；分离且未开 → Case2；分离且开总开关、品种对象或目标
    // 任一侧虚拟 → Case3（只支持 4VS4 八相机）；分离且开总开关、品种两侧都没开 → Case2；不分离却开总开关 → BV 没有对应情形、返回 FALSE（不设码）
    const bool bSysPv = m_ws.options.bPositionVirtualMode;   // 20261006 ZJH 系统级「目标与对象位置虚拟模式」总开关
    // 20261006 ZJH 不分离 + 总开关：Quartz 记 −10（BV 只返回 FALSE，D-153）
    if (!bSep && bSysPv) {
        // 20261031 ZJH 不分离却开着位置虚拟总开关，按平台偏差计算失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "不分离工位开着位置虚拟总开关：BetterVision 对位分派没有对应的情形"));
    }
    const PositionVirtualInfo& pv = m_prodCmd.positionVirtual;                           // 20261006 ZJH 品种的位置虚拟（对位工具里的那份，FVPC 同步写）
    const int nObjPv = (bSep && bSysPv && pv.bObjectEnable) ? pv.nObjectMode : -1;       // 20261006 ZJH 对象侧位置虚拟模式（−1 = 不虚拟）
    const int nTarPv = (bSep && bSysPv && pv.bTargetEnable) ? pv.nTargetMode : -1;       // 20261006 ZJH 目标侧位置虚拟模式
    const bool bCase3 = (nObjPv >= 0 || nTarPv >= 0);                                    // 20261006 ZJH 走 Case3（BAT:35036-36553）
    std::vector<int> vecObjNeed = vecObjPos;   // 20261006 ZJH 对象侧必须有值的位置（Case3 对象虚拟时 = 实拍两位置）
    std::vector<int> vecTarNeed = vecTarPos;   // 20261006 ZJH 目标侧必须有值的位置（Case3 目标虚拟时 = 实拍两位置）
    if (bCase3) {  // 20261031 ZJH 走 Case3 时先核形态、尺寸与模式
        // 20261006 ZJH D-152：Case3 的下标写死 0..7（4VS4 八相机），位置数不是 8 时 BV 越界；Quartz 记 −10
        if (nN != kPositionVirtualMarkNum) {
            // 20261031 ZJH 位置数不是 8，按平台偏差计算失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed,
                               QCoreApplication::translate("AlignEngine", "位置虚拟只支持目标对象分离 8 位置（当前 %1 位）").arg(nN));
        }
        // 20261006 ZJH 产品尺寸必须为正（BAT:35066-35086；BV 返回 FALSE 不设码，Quartz 记 −10）。尺寸取对位工具里锁存的那份（D-149）
        if (nObjPv >= 0 && (m_prodCmd.size.dObjectL1 <= 0.0 || m_prodCmd.size.dObjectW1 <= 0.0)) {
            // 20261031 ZJH 对象产品尺寸非正，按平台偏差计算失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed,
                               QCoreApplication::translate("AlignEngine", "对象产品尺寸 L1 / W1 必须为正（%1 / %2）").arg(m_prodCmd.size.dObjectL1).arg(m_prodCmd.size.dObjectW1));
        }
        if (nTarPv >= 0 && (m_prodCmd.size.dTargetL2 <= 0.0 || m_prodCmd.size.dTargetW2 <= 0.0)) {  // 20261031 ZJH 目标侧虚拟时目标尺寸也必须为正
            // 20261031 ZJH 目标产品尺寸非正，按平台偏差计算失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed,
                               QCoreApplication::translate("AlignEngine", "目标产品尺寸 L2 / W2 必须为正（%1 / %2）").arg(m_prodCmd.size.dTargetL2).arg(m_prodCmd.size.dTargetW2));
        }
        std::array<int, 2> arrPair{};   // 20261006 ZJH 实拍的两个位置
        // 20261006 ZJH 对象虚拟：只查实拍两位置（模式只收 0..3，取不到即模式非法，BV default return FALSE）
        if (nObjPv >= 0) {
            if (!positionVirtualRealPair(false, nObjPv, &arrPair)) {  // 20261031 ZJH 取对象侧实拍两位置
                // 20261031 ZJH 对象侧模式非法，按平台偏差计算失败
                return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "对象位置虚拟模式 %1 非法").arg(nObjPv));
            }
            vecObjNeed.assign(arrPair.begin(), arrPair.end());   // 20261006 ZJH 实拍两位置
        }
        // 20261006 ZJH 目标虚拟同理
        if (nTarPv >= 0) {
            if (!positionVirtualRealPair(true, nTarPv, &arrPair)) {  // 20261031 ZJH 取目标侧实拍两位置
                // 20261031 ZJH 目标侧模式非法，按平台偏差计算失败
                return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "目标位置虚拟模式 %1 非法").arg(nTarPv));
            }
            vecTarNeed.assign(arrPair.begin(), arrPair.end());   // 20261006 ZJH 实拍两位置
        }
        // 20261031 ZJH 过程日志记下走 Case3 及两侧模式
        logProcess(QCoreApplication::translate("AlignEngine", "对位分派 Case3（位置虚拟）：对象模式 %1、目标模式 %2").arg(nObjPv).arg(nTarPv));
    }
    // 20261006 ZJH 位置是不是必须有值的那几个
    auto isNeeded = [](const std::vector<int>& vec, int p) -> bool { return std::find(vec.begin(), vec.end(), p) != vec.end(); };
    // 20261005 ZJH ① 标定槽（BAT:33237-33251 Case1 检 [0,N)、34085-34113 Case2 检对象半与目标半）：没有 −1、无效 −2。
    // 20261006 ZJH P2-3 Case3（BAT:35090-35230）：虚拟的一侧只查实拍两位置、另一侧查整半；目标侧不看读平台坐标旗
    auto checkSlot = [&](int i) -> bool {
        const int c = i + nN * nEx;   // 20261005 ZJH 槽号
        // 20261005 ZJH 槽不存在
        if (c < 0 || c >= static_cast<int>(vecCalib.size())) {
            // 20261031 ZJH 记标定为空，带上槽号
            return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "标定槽 %1 不存在").arg(c + 1));
        }
        // 20261005 ZJH 槽无效（还没标定）
        if (!vecCalib[static_cast<std::size_t>(c)].bValid) {
            // 20261031 ZJH 记标定无效，带上槽号
            return alignFailed(AlignError::CalibInvalid, QCoreApplication::translate("AlignEngine", "标定槽 %1 还没有有效的标定结果").arg(c + 1));
        }
        return true;   // 20261005 ZJH 有效
    };
    // 20261005 ZJH 对象位置的槽（Case1 即全部位置；20261006 ZJH Case3 对象虚拟时只查实拍两位置）
    for (int i : vecObjNeed) {
        if (!checkSlot(i)) return false;  // 20261031 ZJH 有一个槽不行就失败，原因已记
    }
    // 20261005 ZJH Case2 另查目标位置的槽（20261006 ZJH P2-2b 读目标平台坐标时不查；P2-3 Case3 不看这个旗，BAT:35152-35230）
    if (bSep && (bCase3 || !bReadTar)) {
        for (int i : vecTarNeed) {  // 20261031 ZJH 逐个目标位置
            if (!checkSlot(i)) return false;  // 20261031 ZJH 有一个槽不行就失败，原因已记
        }
    }
    // 20261005 ZJH ② 两侧结果槽全 OK（−3 / −4）。20261006 ZJH P2-3 Case3：虚拟的一侧只查实拍两位置（IsAllMarkImagePosOK(子集)，BAT:35236-35249）；
    // D-151【修】没虚拟的一侧 BV 传空子集、一个都不查，Quartz 照 Case2 查整半
    for (int i : vecObjNeed) {
        if (!in.vecObject[i].bValid) {  // 20261031 ZJH 该对象位置没拍好
            // 20261031 ZJH 记对象定位未全部成功，带上位置号
            return alignFailed(AlignError::ObjectSearchNotAllOk, QCoreApplication::translate("AlignEngine", "对象位置 %1 没有定位成功").arg(i + 1));
        }
    }
    for (int i : vecTarNeed) {  // 20261031 ZJH 逐个目标位置
        // 20261006 ZJH P2-2b 读目标平台坐标时不查目标图像 OK（BAT:34102）
        if (!bReadTar && !in.vecTarget[i].bValid) {
            // 20261031 ZJH 记目标定位未全部成功，带上位置号
            return alignFailed(AlignError::TargetSearchNotAllOk, QCoreApplication::translate("AlignEngine", "目标位置 %1 没有定位成功").arg(i + 1));
        }
    }
    // 20261005 ZJH 槽布局（S-PIX-04）
    SlotLayout sl;                                              // 20261005 ZJH 布局
    sl.nMarkNum = nN;                                           // 20261005 ZJH N
    sl.bExtensionEnabled = extensionEnabled();                  // 20261005 ZJH 多扩展（20261006 ZJH P2-2a 起放开）
    sl.nExtensionMax = m_ws.nCalibExtensionNum;                 // 20261005 ZJH 扩展最大号
    sl.bSeparate = bSep;                                        // 20261005 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;           // 20261005 ZJH 目标自标定模式（eAlignOnObject 时目标槽用对象槽 Q）
    sl.bReadTargetPlatformPos = bReadTar;                       // 20261006 ZJH P2-2b 读目标平台坐标时目标槽不要求有效（BAT:38152）
    // 20261005 ZJH ③ 对象像素 → 平台（BAT:21387-21535，BV 循环 [0,N)；K-11：换算失败也置 OK，旧值留在 m_vecObjectPlatCache）
    std::vector<CoordPos> vecObjImg;    // 20261005 ZJH 对象像点
    std::vector<Axis3> vecObjAxis;      // 20261005 ZJH 对象拍照轴位（交给对位库的那一份）
    for (int i = 0; i < nN; ++i) {      // 20261031 ZJH 逐位置收集对象像点与拍照轴位
        vecObjImg.push_back(in.vecObject[i].coord);  // 20261031 ZJH 对象像点
        vecObjAxis.push_back(in.vecObjectAxis[i]);   // 20261031 ZJH 拍照时的轴位
    }
    // 20261005 ZJH 旧值表长度不对（位置数变过）：按缺省 0 重建
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(nN)) {
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(nN), CoordPos());  // 20261031 ZJH 按位置数重建，全 0
    }
    std::vector<bool> vecOk;               // 20261005 ZJH 逐位置 OK（恒真，K-11）
    std::vector<AlignStatus> vecStatus;    // 20261005 ZJH 逐位置换算结果
    // 20261031 ZJH 对象像点按标定换算成平台坐标，写进旧值表，并给出逐位置结果
    AlignStatus eSt = objectPlatformPosForAlign(vecCalib, vecParam, plat, sl, nEx, vecObjImg, vecObjAxis, &m_vecObjectPlatCache, &vecOk, &vecStatus);
    // 20261005 ZJH 整体失败（非 XYD / 相机不是 SepFix / 个数不足）：−5
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 记对象平台坐标计算失败，带上状态名
        return alignFailed(AlignError::ObjectPlatformCalcFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH 单个位置换算失败：照抄 K-11 沿用旧值，只记日志（BV「图像坐标转平台坐标完成：NG」）
    for (std::size_t i = 0; i < vecStatus.size(); ++i) {
        if (vecStatus[i] != AlignStatus::Ok) {  // 20261031 ZJH 这一位置换算失败
            // 20261031 ZJH 过程日志记下位置号与失败原因，说明沿用旧值
            logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]对象图像坐标转平台坐标失败（%2），按 BetterVision 沿用旧值")
                           .arg(static_cast<int>(i) + 1).arg(QString::fromLatin1(statusName(vecStatus[i]))));
        }
    }
    std::vector<CoordPos> vecObj;   // 20261005 ZJH 对象点（下标 0 起，nPairs 个）
    for (int i : vecObjPos) {       // 20261031 ZJH 逐个对象位置
        vecObj.push_back(m_vecObjectPlatCache[static_cast<std::size_t>(i)]);  // 20261031 ZJH 从旧值表取该位置的平台坐标
    }
    // 20261005 ZJH ④ R-002 时点 1：对象在像素→平台之后、补偿之前重构（BAT:33295 / 34190）。
    // 20261006 ZJH P2-2a：2v2 方式 7/8、4v4 方式 1/3/9/11、5v5 方式 2/4 都在这里做；20261006 ZJH P2-3 第 4 参：对象开着位置虚拟（N = 8）时
    // 4v4 改为把辅助点投影到已知边上（BAT:23030，Case3 同样先重构再补角点，BAT:35296-35303）
    int nObjUnresolved = 0;   // 20261006 ZJH D-122：对象侧交点求不出、保持原主点的个数
    // 20261031 ZJH 对象侧按求解方式重构辅助点，位置虚拟时改投影版，并数出求不出交点的个数
    eSt = restructPoints(&vecObj, layout, solve, sideVirtualMode(MarkSide::Object), &nObjUnresolved);
    if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 重构失败
        // 20261031 ZJH 记对象重构失败，带上状态名
        return alignFailed(AlignError::ObjectRestructFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261006 ZJH P2-3 Case3 对象虚拟：按产品尺寸由实拍两角补出另两角（02 §2.5.5，BAT:35306-35488；只改补出两点的主点，角度与辅助点原样）
    if (nObjPv >= 0) {
        // 20261006 ZJH 尺寸与模式已在上面核过，补不出只可能是点数不够（防御）
        if (!completeSideCorners(MarkSide::Object, nObjPv, &vecObj)) {
            // 20261031 ZJH 补角点失败，按平台偏差计算失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "对象按产品尺寸补角点失败"));
        }
        // 20261031 ZJH 过程日志记下对象侧模式与所用尺寸
        logProcess(QCoreApplication::translate("AlignEngine", "对象位置虚拟：模式 %1，按 L1 = %2、W1 = %3 补出另两角")
                       .arg(nObjPv).arg(m_prodCmd.size.dObjectL1, 0, 'f', 6).arg(m_prodCmd.size.dObjectW1, 0, 'f', 6));
    }
    // 20261006 ZJH D-122：辅助线重合 / 平行时 BV 照样求交写垃圾值，Quartz 保持原主点——照常往下算，只记日志让现场看得见
    if (nObjUnresolved > 0) {
        // 20261031 ZJH 过程日志记下求不出交点的个数
        logProcess(QCoreApplication::translate("AlignEngine", "对象辅助点重构：%1 个交点求不出（辅助线重合或平行），这些位置保持原主点")
                       .arg(nObjUnresolved));
    }
    // 20261006 ZJH P2-2a 评审 m6：重构后的点写回 K-11 旧值表——BV 在成员 m_ObjectMarkPlatformPos 上原地重构（BAT:33295 / 34190），
    // 下一次某位置换算失败时沿用的旧值是**重构之后**的点（2v2 方式 7/8 的公共边方向由主点连线判，旧值是否重构过会改变判定）。
    // 20261006 ZJH P2-3 Case3 的补角点同样原地写成员（BAT:35335-35340 等），旧值表里是补过角的点
    for (std::size_t k = 0; k < vecObjPos.size() && k < vecObj.size(); ++k) {
        const int i = vecObjPos[k];   // 20261006 ZJH 第 k 个对象点对应的位置
        // 20261006 ZJH 位置在旧值表范围内才写（表长 = N，上面已按 N 建好；防御）
        if (i >= 0 && static_cast<std::size_t>(i) < m_vecObjectPlatCache.size()) {
            m_vecObjectPlatCache[static_cast<std::size_t>(i)] = vecObj[k];   // 20261006 ZJH 重构后的主点（辅助点不变）
        }
    }
    const std::vector<CoordPos> vecObjRestructed = vecObj;   // 20261006 ZJH 八字的对象距离用「重构之后、补偿之前」的点（BV 读成员 m_ObjectMarkPlatformPos）
    // 20261006 ZJH P2-3 ④' 虚拟对象 Mark（02 §2.5.6；BAT:33343-33352 Case1、34237-34246 Case2、35532-35541 Case3）：品种开着虚拟对象时，
    // 参与对位的对象点换成按偏移表回放出的虚拟点（只有 X / Y，角度与辅助点 0）；补偿也作用在虚拟点上（ExecuteCoordinateCompensation 开着虚拟时
    // 用虚拟点求补偿位姿）。K-11 旧值表与八字仍是实点。回放不成（位置数组合不支持、偏移表越界）：Quartz 记 −7（BV 返回 FALSE 不设码）
    if (!applyVirtualObject(&vecObj)) {
        return false;   // 20261006 ZJH 错误码已记
    }
    // 20261005 ZJH ⑤ 补偿（S-OFS-01…03）：当前组 + 基础补偿，方向开关，坐标系类型
    OffsetCompensationParam ocp;                                                         // 20261005 ZJH 补偿参数
    ocp.cur = offsetEntryAt(toVector(m_prodCmd.arrOffset), m_nOffsetIndex);              // 20261005 ZJH 当前组（号 −1 / 越界 → 零）
    ocp.base = m_prodCmd.baseOffset;                                                     // 20261005 ZJH 基础补偿
    ocp.bench = offsetEntryAt(toVector(m_prodCmd.arrBenchOffset), m_nBenchOffsetIndex);  // 20261005 ZJH 下料补偿（只在内部基准对位用）
    ocp.flags = m_prodCmd.offsetFlags;                                                   // 20261005 ZJH 取反 / 对调
    ocp.eCoord = m_prodCmd.eOffsetCoord;                                                 // 20261005 ZJH 坐标系类型（20261006 ZJH 对角 3/4 只在 2v2 有定义，D-106）
    ocp.bInnerAlignBench = bInnerBench;                                                  // 20261006 ZJH P2-2a 居中基准那一次走基准补偿表、按 Mark 坐标系
    ocp.size = m_prodCmd.size;                                                           // 20261006 ZJH P2-2a 对角补偿的产品尺寸
    ocp.nPositionMode = m_prodCmd.nPositionMode;                                         // 20261006 ZJH P2-2a 对角补偿模式
    std::vector<CoordPos> vecObjComp;   // 20261005 ZJH 补偿后的对象点
    bool bApplied = false;              // 20261005 ZJH 真的做了补偿
    // 20261006 ZJH P2-2a：完整重载（补偿用位姿按各 NvsN 方式求，1.1 倍取向规则；K-12 两个开关在 solve 里）
    eSt = applyOffsetCompensation(vecObj, layout, solve, ocp, &vecObjComp, &bApplied);
    if (eSt != AlignStatus::Ok) {       // 20261031 ZJH 补偿失败
        // 20261031 ZJH 记对象补偿失败，带上状态名
        return alignFailed(AlignError::ObjectOffsetFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH ⑥ 目标像素 → 平台（用目标自己的拍照轴位）+ 目标轴修正 T' = T − s⊙(A_obj − A_tar,i)（S-PIX-06）
    TargetAxisRule rule;                                                                  // 20261005 ZJH 轴修正规则
    rule.eCase = bSep ? AlignCase::Separate : AlignCase::NotSeparate;                     // 20261005 ZJH Case1 / Case2
    rule.eType = plat.eType;                                                              // 20261005 ZJH 平台类型
    rule.eTargetMove = m_ws.eTargetMove;                                                  // 20261005 ZJH 目标是否随平台移动
    // 20261006 ZJH P2-2a：Case2 开着目标固定补偿时再扣 s⊙(Q_obj,0 − Q_tar,N/2)（BAT:34569-34583；内部基准那一次也扣，BV 不看基准旗）。
    // 两个标定轴位取基础槽 0 与 N/2（BV m_vAlignerCalibInfos.at(0) / at(N/2)，不按扩展号偏移，照抄）
    rule.bEnableTargetFixOffset = m_prodCmd.bTargetFixOffsetEnable;
    rule.axisObjCalib0 = vecCalib.empty() ? Axis3() : vecCalib[0].axisBench;  // 20261031 ZJH 对象侧基础槽 0 的标定轴位，没有标定就取 0
    // 20261031 ZJH 目标侧基础槽 N/2 的标定轴位，越出槽表就取 0
    rule.axisTarCalibHalf = (static_cast<std::size_t>(nN / 2) < vecCalib.size()) ? vecCalib[static_cast<std::size_t>(nN / 2)].axisBench : Axis3();
    // 20261006 ZJH P2-3 Case3 的轴修正（BAT:36021-36114）：A_obj 恒取 [i mod N/2]、对象虚拟时取模式对应的轴位；A_tar 目标虚拟时取模式对应的
    // 目标轴位（下面逐点给），不看目标是否随平台；平台规则与目标固定补偿同 Case2
    if (bCase3) {
        rule.eCase = AlignCase::SeparateVirtual;   // 20261006 ZJH Case3
        rule.nObjectVirtualMode = nObjPv;          // 20261006 ZJH 对象虚拟模式（−1 = 对象不虚拟）
    }
    std::vector<CoordPos> vecTar;      // 20261005 ZJH 目标点（下标 0 起，nPairs 个；Case2 即把后半从 0 排起，BV Case2 即如此组装）
    std::vector<CoordPos> vecTarRaw;   // 20261006 ZJH P2-2a 八字的目标距离用「轴修正与重构之前」的点（BV 读成员 m_TargetMarkPlatformPos）
    // 20261006 ZJH P2-3 第一遍：各目标位置的平台坐标（换算或读回），Case3 目标虚拟时只要求实拍两位置有值，其余是要被补角点盖掉的占位
    for (int i : vecTarPos) {
        const int c = i + nN * nEx;                                     // 20261005 ZJH 槽号
        const AlignSearchSlot& slot = in.vecTarget[i];                  // 20261005 ZJH 目标结果槽（像点 + 轴位槽）
        const bool bNeed = isNeeded(vecTarNeed, i);                     // 20261006 ZJH P2-3 这个位置必须有值
        CoordPos tp;                                                    // 20261005 ZJH 目标平台坐标（占位缺省 0）
        if (bReadTar) {  // 20261031 ZJH 跨 PC 读回目标平台坐标
            // 20261006 ZJH P2-2b 读回的平台坐标；这个位置没有值（现算也算不出）：−8（20261006 ZJH P2-3 虚拟占位位置不要求）
            if (i >= in.vecTargetPlat.size() || i >= in.vecTargetPlatOk.size() || !in.vecTargetPlatOk[i]) {
                if (bNeed) {  // 20261031 ZJH 必须有值的位置缺了就失败
                    // 20261031 ZJH 记目标平台坐标计算失败，说明读回值缺失
                    return alignFailed(AlignError::TargetPlatformCalcFailed,
                                       QCoreApplication::translate("AlignEngine", "目标位置 %1：跨 PC 读回的平台坐标缺失").arg(i + 1));
                }
            } else {                        // 20261031 ZJH 有读回值
                tp = in.vecTargetPlat[i];   // 20261006 ZJH 读回的
            }
        } else {  // 20261031 ZJH 本机换算
            // 20261031 ZJH 目标像点按该槽标定与拍照轴位换算成平台坐标
            eSt = imageToPlatformSlot(vecCalib, vecParam, plat, sl, c, slot.coord, slot.axisPlatform, &tp);
            // 20261005 ZJH 换算失败：BV 照样置 OK、沿用旧坐标（BAT:18245）；Quartz 报 −8（【修】，差异登记）。
            // 20261006 ZJH P2-3 D-155：Case3 目标虚拟时没拍的两个位置换算不出不报（随后被补角点盖掉；占位 0）
            if (eSt != AlignStatus::Ok) {
                if (bNeed) {  // 20261031 ZJH 必须有值的位置换算不出就失败
                    // 20261031 ZJH 记目标平台坐标计算失败，带上位置与状态名
                    return alignFailed(AlignError::TargetPlatformCalcFailed,
                                       QCoreApplication::translate("AlignEngine", "目标位置 %1：%2").arg(i + 1).arg(QString::fromLatin1(statusName(eSt))));
                }
                tp = CoordPos();   // 20261006 ZJH 占位
            }
        }
        vecTarRaw.push_back(tp);   // 20261006 ZJH 记下未修正的（读回时是读回值本身，八字用；BV 成员 m_TargetMarkPlatformPos）
    }
    // 20261006 ZJH P2-3 Case3 目标虚拟：在轴修正**之前**按产品尺寸补角点（BAT:35650-35860；FAFO 求取是修正之后补，两处顺序不同，照抄）
    if (nTarPv >= 0) {
        // 20261006 ZJH 尺寸与模式已核过，补不出只可能是点数不够（防御）
        if (!completeSideCorners(MarkSide::Target, nTarPv, &vecTarRaw)) {
            // 20261031 ZJH 补角点失败，按平台偏差计算失败
            return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "目标按产品尺寸补角点失败"));
        }
        // 20261031 ZJH 过程日志记下目标侧模式与所用尺寸
        logProcess(QCoreApplication::translate("AlignEngine", "目标位置虚拟：模式 %1，按 L2 = %2、W2 = %3 补出另两角")
                       .arg(nTarPv).arg(m_prodCmd.size.dTargetL2, 0, 'f', 6).arg(m_prodCmd.size.dTargetW2, 0, 'f', 6));
    }
    // 20261006 ZJH P2-3 Case3 目标虚拟时 A_tar 统一取模式对应的目标轴位（0→[4]、1→[6]、2→[4]、3→[5]，BAT:36067-36101）
    const int nTarAxisIdx = (nTarPv >= 0) ? positionVirtualAxisIndex(true, nTarPv) : -1;
    // 20261006 ZJH 第二遍：读回时加回轴偏移 → 轴修正（Case1 / Case2 与原来逐点做的完全相同）
    for (std::size_t k = 0; k < vecTarPos.size() && k < vecTarRaw.size(); ++k) {
        const int i = vecTarPos[k];                      // 20261006 ZJH 目标位置
        CoordPos tp = vecTarRaw[k];                      // 20261006 ZJH 未修正的平台坐标
        // 20261006 ZJH P2-2b 读回时先把重构时的轴偏移加回（BAT:34494-34516）：非随平台移动时 T += s⊙(A_tar[N−1] − A_tar,i)，XYPD 为 0。
        // 20261006 ZJH 评审 M3：抽成 readTargetAddBack，FAFO 计算步共用（BAT:25835-25863 同一段）
        if (bReadTar) {
            tp = readTargetAddBack(in, i, tp);                       // 20261031 ZJH 读回时把轴偏移加回
        }
        const std::size_t uRem = static_cast<std::size_t>(i % nN);   // 20261005 ZJH 位置余数（标定参数按它取）
        const CalibMarkPatternMode eMode = (uRem < vecParam.size()) ? vecParam[uRem].eMarkPattern : CalibMarkPatternMode::Traditional;   // 20261005 ZJH 该位置标定方式
        rule.bManualCalibMode = (eMode == CalibMarkPatternMode::ManualDmCode || eMode == CalibMarkPatternMode::ManualBoard);   // 20261005 ZJH 手动标定不修
        // 20261006 ZJH A_tar：缺省本位置的拍照轴位；Case3 目标虚拟时换成模式对应的那个（下标在 [N/2, N)，N = 8 已核）
        const Axis3 axisTar = (nTarAxisIdx >= 0 && nTarAxisIdx < in.vecTarget.size()) ? in.vecTarget[nTarAxisIdx].axisPlatform : in.vecTarget[i].axisPlatform;
        Vec2 vDelta;   // 20261005 ZJH 修正量 Δ
        // 20261031 ZJH 算目标轴修正量 Δ，对象轴位、目标轴位、位置号与平台方向都参与
        eSt = targetAxisCorrection(vecObjAxis, axisTar, i, nN, plat.sign, rule, &vDelta);
        // 20261005 ZJH 对象轴位下标越界（BV 会越界访问，D-009）：按目标平台坐标计算失败
        if (eSt != AlignStatus::Ok) {
            // 20261031 ZJH 记目标平台坐标计算失败，带上状态名
            return alignFailed(AlignError::TargetPlatformCalcFailed, QString::fromLatin1(statusName(eSt)));
        }
        vecTar.push_back(applyTargetAxisCorrection(tp, vDelta));   // 20261005 ZJH 主点与辅助点一起平移 −Δ
    }
    // 20261005 ZJH ⑦ R-002 时点 2：目标在轴修正之后、目标补偿之前重构（BAT:33674 / 34606；20261006 ZJH Case3 同样在补角点之后，BAT:36116-36124）。
    // 20261006 ZJH P2-3 第 4 参：目标开着位置虚拟（N = 8）时 4v4 改为把辅助点投影到已知边上（BAT:20269）
    int nTarUnresolved = 0;   // 20261006 ZJH D-122：目标侧交点求不出、保持原主点的个数
    // 20261006 ZJH P2-2b 读目标平台坐标时不重构目标（读回的点没有辅助点）
    eSt = bReadTar ? AlignStatus::Ok : restructPoints(&vecTar, layout, solve, sideVirtualMode(MarkSide::Target), &nTarUnresolved);
    if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 重构失败
        // 20261031 ZJH 记目标重构失败，带上状态名
        return alignFailed(AlignError::TargetRestructFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261006 ZJH D-122：同对象侧，只记日志
    if (nTarUnresolved > 0) {
        // 20261031 ZJH 过程日志记下求不出交点的个数
        logProcess(QCoreApplication::translate("AlignEngine", "目标辅助点重构：%1 个交点求不出（辅助线重合或平行），这些位置保持原主点")
                       .arg(nTarUnresolved));
    }
    // 20261006 ZJH ⑧ P2-2a 八字（S-OFS-07；BAT:33684-33776 Case1、34617-34709 Case2）：ΔY 由两侧两 Mark 距离算出，补偿后的对象沿产品角平移 (0, −ΔY)。
    // BV 不看内部基准旗（居中那一次也做）；距离取不到（位置数组合不支持，BV 返回 FALSE 不设错误号）或 ΔY 非有限、位姿求不出：Quartz 记 −7
    double dEightDeltaY = 0.0;   // 20261006 ZJH 八字 ΔY（日志用）
    // 20261006 ZJH P2-3 R-105：Case3 没有八字这一段（BAT:35036-36553 通篇没有），位置虚拟时不做
    if (m_prodCmd.eightShape.bEnable && !bCase3) {
        double dTarDis = 0.0;   // 20261006 ZJH 目标两 Mark 距离
        double dObjDis = 0.0;   // 20261006 ZJH 对象两 Mark 距离
        eSt = eightShapeMarkDistance(vecTarRaw, layout, &dTarDis);  // 20261031 ZJH 用修正前的目标点算两 Mark 距离
        // 20261006 ZJH 目标距离取不到
        if (eSt == AlignStatus::Ok) {
            eSt = eightShapeMarkDistance(vecObjRestructed, layout, &dObjDis);  // 20261031 ZJH 用重构后、补偿前的对象点算两 Mark 距离
        }
        // 20261006 ZJH ΔY（角度精确为 0 时为 0）
        if (eSt == AlignStatus::Ok) {
            eSt = eightShapeDeltaY(dTarDis, dObjDis, m_prodCmd.eightShape, &dEightDeltaY);  // 20261031 ZJH 由两侧距离与八字参数算 ΔY
        }
        // 20261006 ZJH 平移（ΔY 精确为 0 时原样）
        if (eSt == AlignStatus::Ok) {
            eSt = applyEightShape(vecObjComp, layout, solve, dEightDeltaY, &vecObjComp);  // 20261031 ZJH 补偿后的对象沿产品角平移
        }
        // 20261006 ZJH 任一步失败：按对象补偿失败（−7）
        if (eSt != AlignStatus::Ok) {
            // 20261031 ZJH 记对象补偿失败，注明是八字补偿
            return alignFailed(AlignError::ObjectOffsetFailed,
                               QCoreApplication::translate("AlignEngine", "八字补偿：%1").arg(QString::fromLatin1(statusName(eSt))));
        }
        // 20261031 ZJH 过程日志记下两侧距离与 ΔY
        logProcess(QCoreApplication::translate("AlignEngine", "八字补偿：目标距离 %1、对象距离 %2、ΔY %3")
                       .arg(dTarDis, 0, 'f', 6).arg(dObjDis, 0, 'f', 6).arg(dEightDeltaY, 0, 'f', 6));
    }
    // 20261005 ZJH ⑨ 目标补偿（02 §2.6.5「功能应用3」）：开关开且 (dx,dy) 非零时目标点平移 −(dx,dy)，让求解对准「目标 − 补偿」；
    // 20261006 ZJH 内部基准（居中）那一次不做
    vecTar = applyTargetOffsetToTargets(vecTar, m_prodCmd.bTargetOffsetEnable, bInnerBench, m_prodCmd.vTargetOffset.dX, m_prodCmd.vTargetOffset.dY);
    // 20261006 ZJH ⑩ P2-2a 目标固定补偿（S-OFS-08；BAT:34738-34772，只在 Case2）：开启 ∧ 非内部基准 ∧ 当前组非零时 T' = R(f_D)T + f_XY。
    // 当前组 = 粘滞的目标固定补偿号（越界取零，GetAlnTargetFixOffset）
    if (bSep) {
        const OffsetEntry fix = offsetEntryAt(toVector(m_prodCmd.arrTargetFixOffset), m_nTarFixOffsetIndex);   // 20261006 ZJH 当前组
        vecTar = applyTargetFixOffset(vecTar, m_prodCmd.bTargetFixOffsetEnable, bInnerBench, fix);             // 20261031 ZJH 按开关与内部基准旗套用当前组
    }
    // 20261005 ZJH ⑪ 求解（S-SOL-01…06）：20261006 ZJH P2-2a 起 1v1…5v5 全部方式（几何、最优化、权重、自选点）
    // 20261006 ZJH P2-2b 评审 m9（R-067 细节）：BV 在求解之前把对位工具里的产品 / 平台偏差清 0（BAT:33914-33920 Case1、34901-34907 Case2），
    // 求解失败就保持 0——FGPO 回的产品偏差、FALG 失败回复的 A（a0 + 残留平台偏差）都随之为 0；此前各步失败的不清（BV 在那之前就返回了）
    m_poseRawProduct = Pose();    // 20261006 ZJH 产品偏差清 0
    m_poseRawPlatform = Pose();   // 20261006 ZJH 平台偏差清 0
    AlignSolveResult res;   // 20261005 ZJH 结果
    // 20261031 ZJH 由补偿后的对象点与目标点求解产品偏差与平台偏差
    eSt = solveAlign(vecObjComp, vecTar, layout, solve, plat.eType, bInnerBench, &res);
    if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 求解失败
        // 20261031 ZJH 按平台偏差计算失败，带上状态名
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261006 ZJH 评审 m9：求解一成功就写进对位工具（BV GetAlginOffset 直接写成员），与下面的输出换算成没成无关（换算失败是 Quartz 独有的 D-002）
    m_poseRawProduct = res.poseProduct;    // 20261006 ZJH 原始产品偏差（判定用）
    m_poseRawPlatform = res.posePlatform;  // 20261006 ZJH 原始平台偏差
    // 20261005 ZJH ⑫ 四个输出量（S-OUT-01…04）：a0 = 对象最后一个拍照轴位（分离取前半最后一个，S-OUT-02）；
    // 20261006 ZJH P2-3 分离 ∧ 总开关 ∧ 品种对象虚拟时按模式取（0→0、1→2、2→0、3→1，BAT:26585-26624）
    const int nBase = absoluteBaseIndexNow();   // 20261005 ZJH a0 下标
    // 20261005 ZJH 下标越界（BV .at() 抛异常）
    if (nBase < 0 || nBase >= static_cast<int>(vecObjAxis.size())) {
        // 20261031 ZJH 按平台偏差计算失败，说明 a0 下标越界
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "绝对目标基准轴位的下标越界"));
    }
    OutputContext ctx;                                   // 20261005 ZJH 换算上下文
    ctx.plat = plat;                                     // 20261005 ZJH 平台
    ctx.reverse = m_prodCmd.outputReverse;               // 20261005 ZJH 运动输出反向开关（只作用于 O 与 A）
    ctx.axisBase = vecObjAxis[static_cast<std::size_t>(nBase)];   // 20261005 ZJH a0
    AlignOutputs out;                                    // 20261005 ZJH P / C / O / A
    // 20261031 ZJH 由两个偏差与上下文算出 P、C、O、A 四个输出量
    eSt = computeAlignOutputs(res.poseProduct, res.posePlatform, ctx, &out);
    // 20261005 ZJH 直线驱动越界（X-05【修】，D-002）：BV 下发 NaN / 发散值，Quartz 回失败
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 按平台偏差计算失败，说明输出换算失败
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "输出换算失败（%1）").arg(QString::fromLatin1(statusName(eSt))));
    }
    // 20261005 ZJH 原始产品 / 平台偏差已在求解成功时写过（20261006 ZJH 评审 m9 前移）
    m_lastOutputs = out;                  // 20261005 ZJH 输出量（拍完即对位、失败带轴；居中那一次也写，BV 对位工具同样被覆盖）
    m_bHasOutputs = true;                 // 20261005 ZJH 算过
    // 20261005 ZJH 过程日志：轮次、产品偏差 P、平台偏差 C、运动版 O、绝对目标 A（BV 对位日志的同一组量）；
    // 20261006 ZJH 加求解分支号（SolveBranch 整数值）与「居中」标记
    logProcess(QCoreApplication::translate("AlignEngine", "对位计算[%1]：P=%2 C=%3 O=%4 A=%5%6%7（分支 %8）")
                   .arg(nAlnIndex).arg(poseText(out.poseProduct), poseText(out.posePlatformDisplay), poseText(out.posePlatformMotion),
                        axisText(out.axisAbsolute), bApplied ? QCoreApplication::translate("AlignEngine", "（已补偿）") : QString(),
                        bInnerBench ? QCoreApplication::translate("AlignEngine", "（居中基准）") : QString())
                   .arg(static_cast<int>(res.eBranch)));
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 跨 PC 读回目标平台坐标时把重构时扣掉的轴偏移加回，目标随平台或 XYPD 时原样返回
CoordPos AlignEngine::readTargetAddBack(const AlignInput& in, int nPos, const CoordPos& tp) const {
    const PlatformParam& plat = m_ws.platform;   // 20261006 ZJH 平台（轴方向 s、平台类型）
    const int nN = positionNum();                // 20261006 ZJH 位置数 N
    // 20261006 ZJH 目标随平台移动（BV 偏移量 0）或 XYPD（BV 再清 0）：原样
    if (m_ws.eTargetMove == TargetMoveType::MoveByPlatform || plat.eType == PlatformType::XYPD) {
        return tp;  // 20261031 ZJH 不用加回
    }
    // 20261006 ZJH 防御：位置或最后一个目标位置不在对位输入里（形状由调用方保证）
    if (nN <= 0 || nPos < 0 || nPos >= in.vecTarget.size() || nN - 1 >= in.vecTarget.size()) {
        return tp;  // 20261031 ZJH 防御，原样返回
    }
    const Axis3& aLast = in.vecTarget[nN - 1].axisPlatform;   // 20261006 ZJH 最后一个目标位置的轴位（BV m_pTargetPlatformAxisPos 末项）
    const Axis3& aPos = in.vecTarget[nPos].axisPlatform;      // 20261006 ZJH 这个位置的轴位
    const Vec2 vBack{plat.sign.nX * (aLast.dX - aPos.dX), plat.sign.nY * (aLast.dY - aPos.dY)};   // 20261006 ZJH 加回量（轴向为负时取反）
    return applyTargetAxisCorrection(tp, Vec2{-vBack.dX, -vBack.dY});   // 20261006 ZJH 平移 +加回量（函数平移的是 −Δ），主点与辅助点一起
}

// ============================================================================
// 20261005 ZJH MMVA：下发绝对目标并等到位（03 §1.8、S-MV-01…06）
// ============================================================================

bool AlignEngine::driveMmva(const Axis3& axisAbs, const Axis3* pPrev) {
    BvMmvaWait wait;   // 20261005 ZJH 子握手上下文
    // 20261005 ZJH 下发（分体三帧 / 合帧一帧）；任一帧写失败或编不出（越界 / 非有限，D-013）：指令按失败回复
    if (!m_pLink->startMmva(axisAbs, pPrev, &wait)) {
        // 20261005 ZJH 写失败：记通信状态
        if (wait.report.eError != BvIoError::None) {
            noteIoError(wait.report);  // 20261031 ZJH 记下通信错误
        }
        // 20261031 ZJH 记错误码：按通信分类，带上目标轴位与原因
        setError(ioErrorCode(wait.report.eError), {},
                 QCoreApplication::translate("AlignEngine", "下发目标轴位 %1 失败：%2").arg(axisText(axisAbs), wait.report.strMsg));
        return false;   // 20261005 ZJH 失败
    }
    ++m_nMmvaCount;   // 20261005 ZJH 已下发一次
    // 20261005 ZJH S-LOG-02 译文：MMVA + 载荷整数（如 "MMVA +5000 -5000 +0"，05 §12 G1）
    logProcess(QStringLiteral("MMVA %1 %2 %3").arg(signedText(wait.anPayload[0]), signedText(wait.anPayload[1]), signedText(wait.anPayload[2])));
    BvMmvaState eState = BvMmvaState::Waiting;   // 20261005 ZJH 当前状态
    // 20261005 ZJH 等到位：每次最多一个 ≤50 ms 的分片（看停止标志），之间喂看门狗；30 s 上限由协议层计（X-60：超时不清 B+0）
    while (eState == BvMmvaState::Waiting) {
        eState = m_pLink->waitMmva(&wait, &m_bStop);   // 20261005 ZJH 推进一个分片
        feedWatchdog();                                // 20261005 ZJH 长等待里喂狗
    }
    // 20261005 ZJH 按结局记错误码（VA.cpp:40060-40180）；枚举全覆盖、不写 default
    switch (eState) {
        case BvMmvaState::Arrived:  // 20261031 ZJH 到位
            logProcess(QStringLiteral("MMVA %1").arg(signedText(0)));   // 20261005 ZJH 到位译文（BV PackReceTranslateInfo 记 0）
            return true;                                                 // 20261005 ZJH 到位
        case BvMmvaState::Rejected:  // 20261031 ZJH PLC 回走位失败
            logProcess(QStringLiteral("MMVA %1").arg(signedText(-1)));  // 20261005 ZJH 失败译文（记 −1）
            // 20261031 ZJH 记错误码：PLC 拒绝了这次走位
            setError(AlignErrCode::CommProRegAnalysizeReadDataErr, {}, QCoreApplication::translate("AlignEngine", "PLC 回复走位失败"));
            return false;            // 20261031 ZJH 走位失败
        case BvMmvaState::TimedOut:  // 20261031 ZJH 等到位超时
            // 20261031 ZJH 记错误码：接收超时，带上时限
            setError(AlignErrCode::CommRecvDataTimeOut, {},
                     QCoreApplication::translate("AlignEngine", "等待平台到位超时（%1 ms）").arg(m_pLink->options().nMmvaTimeoutMs));
            return false;            // 20261031 ZJH 走位失败
        case BvMmvaState::Stopped:   // 20261031 ZJH 等待中被停止
            // 20261031 ZJH 记错误码：停止运行打断
            setError(AlignErrCode::EngineStopped, {}, QCoreApplication::translate("AlignEngine", "等待平台到位时停止运行"));
            return false;            // 20261031 ZJH 走位失败
        case BvMmvaState::ClearFailed:  // 20261031 ZJH 清触发失败
        case BvMmvaState::SendFailed:   // 20261031 ZJH 发送失败
        case BvMmvaState::LinkDown:     // 20261031 ZJH 链路断开
            noteIoError(wait.report);   // 20261005 ZJH 通信状态
            // 20261031 ZJH 记错误码：按通信分类，带上原因
            setError(ioErrorCode(wait.report.eError), {}, QCoreApplication::translate("AlignEngine", "等待平台到位时通信失败：%1").arg(wait.report.strMsg));
            return false;               // 20261031 ZJH 走位失败
        case BvMmvaState::Idle:         // 20261031 ZJH 尚未开始
        case BvMmvaState::Waiting:      // 20261031 ZJH 仍在等
            break;   // 20261005 ZJH 不会到这里（循环只在非 Waiting 时退出，Idle 只在 startMmva 之前）
    }
    setError(AlignErrCode::CommRecvDataTimeOut, {}, QString::fromLatin1(bvMmvaStateName(eState)));   // 20261005 ZJH 兜底：按超时记
    return false;    // 20261031 ZJH 兜底按失败返回
}

// ============================================================================
// 20261005 ZJH 闭环内部拍对象（FOBJ / FOBC 的执行体，不回复）
// ============================================================================

bool AlignEngine::snapObjectsInternal(const std::vector<int>& vecPos, const LoopSpec& spec) {
    SnapSpec ss;                                                     // 20261005 ZJH 拍照规格
    ss.eCmd = spec.bCandidate ? BvCmd::FOBC : BvCmd::FOBJ;           // 20261005 ZJH FAAL 走 FOBJ、FAAC / FXYA 走 FOBC 的执行体（03 §1.5 表末行）
    ss.eSide = MarkSide::Object;                                     // 20261005 ZJH 拍对象
    ss.vecPos = vecPos;                                              // 20261005 ZJH 位置
    ss.eRule = spec.bCandidate ? CandidateRule::ProductFromStart : CandidateRule::SystemAndProduct;   // 20261005 ZJH 候补规则
    ss.nStartRaw = spec.nStartRaw;                                   // 20261005 ZJH 起始候补原值
    ss.start = spec.start;                                           // 20261005 ZJH 规则 S
    ss.bExposureWithStart = spec.bCandidate;                         // 20261005 ZJH FOBC 切曝光带起始候补
    ss.bCheckTargetTool = false;                                     // 20261005 ZJH 查对象工具
    ss.bWriteExSlots = true;                                         // 20261006 ZJH P2-2a BV 内部 FOBJ / FOBC 同样写扩展槽（SetTempObject*_MultiEx）
    const SnapOutcome out = captureAndSearch(ss);                    // 20261005 ZJH 预检 → 切曝光 → 取轴位（S-ITR-06）→ 延时 → 采图搜索 → 重试
    // 20261005 ZJH 预检 / 取轴 / 采图失败：不落盘，「对象已拍好」= 假
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        m_bObjectSucceed = false;                   // 20261031 ZJH 对象没拍好
        return false;  // 20261031 ZJH 内部拍对象失败
    }
    persistSearch(false, objectPersistAllowed());   // 20261005 ZJH S-SNP-10：只在非自动或第 1 轮落盘
    // 20261005 ZJH 定位失败：失败结果已写进槽（S-SNP-06）
    if (!out.bSearchOk) {
        m_bObjectSucceed = false;                   // 20261031 ZJH 对象没拍好
        return false;             // 20261031 ZJH 内部拍对象失败
    }
    setError(AlignErrCode::Ok);   // 20261005 ZJH 清掉同步 / 重试途中记下的 2032
    m_bObjectSucceed = true;      // 20261005 ZJH 对象已拍好
    return true;                  // 20261005 ZJH 成功
}

// ============================================================================
// 20261005 ZJH FACO（30/13）只算偏差（03 §2.15、S-CMD-01…03、S-HSK-10）
// 20261006 ZJH P2-2a：扩展号与扩展槽装载、多目标覆盖、分区域补偿、居中基准（Bench 区取 O）、固定目标验证中不回复（S-CMD-15）
// ============================================================================

void AlignEngine::cmdFaco(const BvCommand& cmd) {
    // 20261006 ZJH 固定目标验证中（BV m_bIsExecuteFixTargetCheck）。评审 m5【修】：只认内部指令——BV 按全局旗判，旗在 PLC 的 FACO 收下之后、
    // 执行之前被界面置上时，那条 PLC FACO 也不查、不回复，PLC 只能干等自己的超时；Quartz 只对界面投进来的内部 FACO 生效
    const bool bFixCheck = m_bInternalCmd && m_bFixTargetCheck.load();
    BvAlignFamilyParams fam;                                     // 20261005 ZJH P1−1 补偿号、nP2 / nP3（03 §1.3.5）
    // 20261031 ZJH 解出补偿号、下料补偿号、目标固定补偿号、多目标号与扩展号
    bvDecodeAlignFamily(BvCmd::FACO, cmd.anP, familyOptions(), &fam);
    m_nMultiTargetIndex = fam.nMultiTargetIndex;                 // 20261006 ZJH 分发器：多目标开时改成 nP2−1（钳 [0,8)），否则沿用
    m_nExProductIndex = clampExIndex(fam.nExProductIndex);       // 20261006 ZJH SetAlignExProductIndex（越界归 0）
    AlignInput in = loadAlignInput(m_nExProductIndex);           // 20261006 ZJH SetObject/TargetInfoToAlignTool_MultiEx（VA.cpp:34110-34112）
    recomputeSucceedFlags(true, true, true);                     // 20261005 ZJH 按逐位置 OK 重算两个旗（VA.cpp:34116-34198；看工作槽；20261006 ZJH P2-3 位置虚拟只看实拍子集）
    applyMultiTargetOverride(&in);                               // 20261006 ZJH 多目标覆盖（VA.cpp:34204-34214）
    const Axis3 axisZero;                                        // 20261005 ZJH 失败回复的偏差 (0,0,0)
    std::vector<BvFrame> vecZeroBench;                           // 20261006 ZJH 失败回复的 Bench 区：开着居中基准时写 (0,0,0)（BV 缺省参数 CCoordPos(0,0,0)）
    benchFrames(Pose(), &vecZeroBench);                          // 20261006 ZJH 零值必编得出
    // 20261006 ZJH 失败回复：固定目标验证中不回复（S-CMD-15），否则 [Bench 0] → MOVE_POS → [30, −1] → 触发
    auto replyFail = [&](const Axis3& axis) {
        if (bFixCheck) {  // 20261031 ZJH 固定目标验证中
            // 20261031 ZJH 过程日志记下不回复
            logProcess(QCoreApplication::translate("AlignEngine", "固定目标验证中，FACO 不回复"));
            return;       // 20261031 ZJH 不回复
        }
        // 20261031 ZJH 回失败，带上给定的偏差与零值 Bench 区
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, axis, vecZeroBench);
    };
    // 20261005 ZJH 预检（对象工具 → 相机 → 品种）：失败回 (0,0,0) + 失败
    if (!alignPrecheck(true)) {
        replyFail(axisZero);  // 20261031 ZJH 预检失败，回零偏差加失败
        return;               // 20261031 ZJH 回完结束
    }
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, true, true);   // 20261005 ZJH 三个号（粘滞）
    // 20261006 ZJH P2-2b 目标来源（S-CMD-16）：模式 1 / 2 从临时区读，位置号越界回失败（5000）
    const CrossPcResult eSrc = loadCrossPcTarget(&in, AlignErrCode::CmdParamIsError, AlignErrCode::CmdParamIsError);
    if (eSrc == CrossPcResult::Failed) {  // 20261031 ZJH 跨 PC 目标位置号越界
        replyFail(axisZero);              // 20261031 ZJH 回零偏差加失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 目标来源 0（本机）：目标必须已拍好；20261006 ZJH 固定目标验证中不查（VA.cpp:34384）
    if (eSrc == CrossPcResult::Local && !bFixCheck && !m_bTargetSucceed) {
        // 20261031 ZJH 记错误码：目标未拍好
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyFail(axisZero);  // 20261031 ZJH 回零偏差加失败
        return;               // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 对象必须已拍好；20261006 ZJH 固定目标验证中不查（VA.cpp:34400）
    if (!bFixCheck && !m_bObjectSucceed) {
        // 20261031 ZJH 记错误码：对象未拍好
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        replyFail(axisZero);  // 20261031 ZJH 回零偏差加失败
        return;               // 20261031 ZJH 回完结束
    }
    // 20261006 ZJH P2-2b 尺寸复核（VA.cpp:34413-34476）：不看 CheckModeWhenAlign、只在非固定目标验证时；任一不过回 (0,0,0) + 失败
    if (!bFixCheck) {
        // 20261031 ZJH 对象距离、角度、两位置角度，再目标距离、角度，位置数为 2 时加目标两位置角度
        const bool bChecks = checkSizeDistance(MarkSide::Object, in) && checkSizeAngle(MarkSide::Object, in) &&
                             checkSizeAngleTwoPos(MarkSide::Object, in) && checkSizeDistance(MarkSide::Target, in) &&
                             checkSizeAngle(MarkSide::Target, in) && (positionNum() != 2 || checkSizeAngleTwoPos(MarkSide::Target, in));
        if (!bChecks) {  // 20261031 ZJH 任一项不过
            replyFail(axisZero);  // 20261031 ZJH 回零偏差加失败
            return;               // 20261031 ZJH 回完结束
        }
    }
    // 20261006 ZJH 分区域补偿（S-OFS-09）：启用时补偿号与下料补偿号都换成区号（区号查不出已记码）
    if (!applyRegionOffset(fam.nOffsetIndex, fam.nTarFixOffsetIndex)) {
        replyFail(axisZero);  // 20261031 ZJH 区号查不出，回零偏差加失败
        return;               // 20261031 ZJH 回完结束
    }
    Pose poseBench;     // 20261006 ZJH 居中基准偏差（O，FACO 口径）
    Axis3 axisBench;    // 20261006 ZJH 居中基准绝对位（只进日志）
    // 20261006 ZJH 居中基准对位（S-ITR-07）：先按十字算一次，再把目标换回工作槽的「实时目标」（BV 从 m_vpTargetPlatformAxisPos / m_mpTargetMarkImagePos 恢复）
    if (m_ws.options.bEnableAlignBenchCenter) {
        if (!runBenchCenter(0, in, BenchOffsetSource::PlatformMotion, &poseBench, &axisBench)) {  // 20261031 ZJH 居中基准算不成
            replyFail(axisZero);           // 20261031 ZJH 回零偏差加失败
            return;                        // 20261031 ZJH 回完结束
        }
        in.vecTarget = workingTargets();   // 20261006 ZJH 设置实时的目标（扩展开着时这里换成工作槽，照抄 BV）
    }
    // 20261005 ZJH 对位计算（失败回 (0,0,0) + 失败，错误码 7100…7109）
    if (!runAlignment(0, in)) {
        replyFail(axisZero);  // 20261031 ZJH 对位计算失败，回零偏差加失败
        return;               // 20261031 ZJH 回完结束
    }
    m_nLastReportTimes = 1;                                   // 20261005 ZJH 过程信息次数记 1（m_apAlignerProcesInfo.nTimes = 1）
    const Vec2 vOff = targetOffset();                         // 20261005 ZJH 目标补偿（关 = 0）
    const AxisSign& sign = m_ws.platform.sign;                // 20261005 ZJH 轴方向
    // 20261005 ZJH 超限判定量 = C + 按轴向取反的补偿（VA.cpp:34721-34750，S-OUT-05）
    const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);
    // 20261005 ZJH 超限：回 O + 原始补偿（K-21：不按轴向取反），R = 失败，不清拍照状态（S-CMD-02）；Bench 区写 0（BV 超限分支不传基准）
    if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
        // 20261031 ZJH 超限回复用的偏差：运动版 O 加原始目标补偿
        const Pose poseOver = addTargetOffsetToDelta(m_lastOutputs.posePlatformMotion, vOff.dX, vOff.dY, TargetOffsetSign::Direct, sign);
        // 20261031 ZJH 记错误码：平台超出防撞限位，带上判定量
        setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
        replyFail(poseAsAxis(poseOver));  // 20261031 ZJH 回该偏差加失败
        return;                      // 20261031 ZJH 回完结束
    }
    const Pose poseSend = addTargetOffsetToDelta(m_lastOutputs.posePlatformMotion, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);   // 20261005 ZJH O'
    std::vector<BvFrame> vecBench;   // 20261006 ZJH 成功类回复的 Bench 区（居中基准偏差 O；没开居中为空）
    // 20261006 ZJH 编不出（D-013）：回失败
    if (!benchFrames(poseBench, &vecBench)) {
        replyFail(axisZero);         // 20261031 ZJH 回零偏差加失败
        return;                      // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 一次对位精度（系统选项 OneAlignPrecision，S-CMD-03 / S-ITR-03）：未达标回「精度未达」码、偏差照写、不清拍照状态
    if (m_ws.options.bOneAlignPrecision && !isAlignPrecisionFinished(m_poseRawProduct, m_poseRawPlatform, m_prodCmd.precision)) {
        BvFrame frame;   // 20261005 ZJH MOVE_POS 帧（FACOAxisPos：偏差按 YXD 排）
        // 20261005 ZJH 编不出（整数化越界，D-013）：回失败
        if (!m_pLink->frameMovePos(poseAsAxis(poseSend), true, &frame)) {
            // 20261031 ZJH 记错误码：打包失败
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyFail(axisZero);      // 20261031 ZJH 回零偏差加失败
            return;                   // 20261031 ZJH 回完结束
        }
        setError(AlignErrCode::Ok);   // 20261005 ZJH BV 只在状态栏写「对位成功需再移动」，不设错误码
        // 20261031 ZJH 过程日志记下精度未达、需再移动
        logProcess(QCoreApplication::translate("AlignEngine", "对位成功需再移动：一次对位精度未达"));
        // 20261006 ZJH 固定目标验证中 FACOOver 同样不回复（VA.cpp:44876）
        if (bFixCheck) {
            // 20261031 ZJH 过程日志记下不回复
            logProcess(QCoreApplication::translate("AlignEngine", "固定目标验证中，FACO 不回复"));
            return;  // 20261031 ZJH 不回复
        }
        std::vector<BvFrame> vecPre = vecBench;   // 20261006 ZJH [Bench] → MOVE_POS
        vecPre.push_back(frame);                  // 20261031 ZJH 再接上 MOVE_POS 帧
        replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, vecPre);   // 20261005 ZJH [Bench] → MOVE_POS → [30, RePlcSymbol]（合帧 [1,30,R]）→ 触发
        return;                   // 20261031 ZJH 回完结束
    }
    setError(AlignErrCode::Ok);   // 20261005 ZJH 成功
    // 20261006 ZJH 固定目标验证中不回复（S-CMD-15、03-AC-23），拍照状态照常消耗（BV 清状态那一段不看这个旗）
    if (bFixCheck) {
        // 20261031 ZJH 过程日志记下不回复
        logProcess(QCoreApplication::translate("AlignEngine", "固定目标验证中，FACO 不回复"));
    } else {              // 20261031 ZJH 正常时回成功
        replyWithAxis(BvCmd::FACO, BvResultKind::Ok, poseAsAxis(poseSend), vecBench);   // 20261005 ZJH [Bench] → 分体 MOVE_POS → [30,0] → 触发；合帧一帧
    }
    consumeSnapState();   // 20261005 ZJH 消耗拍照状态（S-CMD-01 / S-CMD-09）
}

// ============================================================================
// 20261005 ZJH FALG（31/14）一次对位，回绝对位（03 §2.16、S-CMD-04、S-HSK-10）
// 20261006 ZJH P2-2a：扩展号与扩展槽、多目标、分区域补偿、居中基准（Bench 区取 O）
// ============================================================================

void AlignEngine::cmdFalg(const BvCommand& cmd) {
    // 20261005 ZJH 入口先取一次 A_prev，失败回复写它（PLC 必须以 R 为准）。
    // 20261006 ZJH 评审 F4：照 BV 入口现算 GetAlignPlatformMovementResults（VA.cpp:55239-55240 → BAT:26581）——当前对象轴位 a0（最近一次
    // FOBJ 写进的）+ 工具里残留的平台偏差；不是「上一次对位存下的 A」。从没对过位时残留偏差为 0，于是 A_prev = a0 = 平台当前位
    //（原来带 (0,0,0)，PLC 不按 R 门控时会把平台开回原点）
    // 20261006 ZJH P2-2a 评审 m1：BV 入口取到的是指向成员缓冲 m_AlignPlatformMovementAxisPos 的指针（B:39386-39396），之后每调一次
    // GetAlignPlatformMovementResults 它就被刷新——居中基准算成后刷成居中的 A（VA.cpp:55518），所以主对位失败的回复（55529-55531）带的是居中的 A。
    // 这里用一个变量跟着这块缓冲走：入口现算 → 居中成功后 = 居中的 A → 主对位成功后 = 本次 A；失败回复一律带它
    Axis3 axisPrev = currentMovementAxis();
    BvAlignFamilyParams fam;                                     // 20261005 ZJH 同 FACO
    // 20261031 ZJH 解出补偿号、下料补偿号、目标固定补偿号、多目标号与扩展号
    bvDecodeAlignFamily(BvCmd::FALG, cmd.anP, familyOptions(), &fam);
    m_nMultiTargetIndex = fam.nMultiTargetIndex;                 // 20261006 ZJH 多目标号
    m_nExProductIndex = clampExIndex(fam.nExProductIndex);       // 20261006 ZJH 扩展号（越界归 0）
    AlignInput in = loadAlignInput(m_nExProductIndex);           // 20261006 ZJH 按扩展号装载
    recomputeSucceedFlags(true, true, true);                     // 20261005 ZJH 按逐位置 OK 重算（20261006 ZJH P2-3 位置虚拟只看实拍子集，VA.cpp:55139-55216）
    applyMultiTargetOverride(&in);                               // 20261006 ZJH 多目标覆盖
    std::vector<BvFrame> vecZeroBench;                           // 20261006 ZJH 失败回复的 Bench 区（开着居中时写 0）
    benchFrames(Pose(), &vecZeroBench);                          // 20261006 ZJH 零值必编得出
    // 20261005 ZJH 预检（对象工具 → 相机 → 品种）
    if (!alignPrecheck(true)) {
        // 20261031 ZJH 回失败，带上入口现算的 A
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, true, true);   // 20261005 ZJH 三个号（粘滞）
    // 20261006 ZJH P2-2b 目标来源（VA.cpp:55301-55398）：模式 1 位置号越界 4021、模式 2 越界 5000
    const CrossPcResult eSrc = loadCrossPcTarget(&in, AlignErrCode::GetTargetMarkPlatformPosIndexErr, AlignErrCode::CmdParamIsError);
    if (eSrc == CrossPcResult::Failed) {  // 20261031 ZJH 跨 PC 目标读取失败
        // 20261031 ZJH 回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 目标来源 0：目标必须已拍好
    if (eSrc == CrossPcResult::Local && !m_bTargetSucceed) {
        // 20261031 ZJH 记错误码：目标未拍好
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        // 20261031 ZJH 回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 对象必须已拍好
    if (!m_bObjectSucceed) {
        // 20261031 ZJH 记错误码：对象未拍好
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        // 20261031 ZJH 回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    // 20261006 ZJH P2-2b 尺寸复核（VA.cpp:55400-55449）：对象距离 → 目标距离 → 目标角度 → 对象两位置角度（后两者 BV 报同一句「目标角度超限」）
    if (!(checkSizeDistance(MarkSide::Object, in) && checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in) &&
          checkSizeAngleTwoPos(MarkSide::Object, in))) {
        // 20261031 ZJH 复核不过，回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    // 20261006 ZJH 分区域补偿（VA.cpp:55452-55482：条件不成立时下料补偿号也被设成指令自带的补偿号）
    if (!applyRegionOffset(fam.nOffsetIndex, fam.nTarFixOffsetIndex)) {
        // 20261031 ZJH 区号查不出，回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;         // 20261031 ZJH 回完结束
    }
    Pose poseBench;     // 20261006 ZJH 居中基准偏差（O）
    Axis3 axisBench;    // 20261006 ZJH 居中基准绝对位
    // 20261006 ZJH 居中基准对位：失败回失败（带 A_prev：居中失败时 BV 没刷新成员缓冲），成功后目标换回工作槽
    if (m_ws.options.bEnableAlignBenchCenter) {
        if (!runBenchCenter(0, in, BenchOffsetSource::PlatformMotion, &poseBench, &axisBench)) {  // 20261031 ZJH 居中基准算不成
            // 20261031 ZJH 回失败，带上 A_prev
            replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
            return;                        // 20261031 ZJH 回完结束
        }
        axisPrev = axisBench;              // 20261006 ZJH 评审 m1：成员缓冲被刷成居中的 A（benchPlatformXYDAxisPos = *GetAlignPlatformMovementResults()）
        in.vecTarget = workingTargets();   // 20261006 ZJH 设置实时的目标
    }
    // 20261005 ZJH 对位计算（失败带成员缓冲：没开居中 = 入口现算的值；开着居中 = 居中的 A，评审 m1）
    if (!runAlignment(0, in)) {
        // 20261031 ZJH 对位计算失败，回失败，带上 A_prev
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    axisPrev = m_lastOutputs.axisAbsolute;   // 20261006 ZJH 评审 m1：主对位成功后 BV 再取一次，成员缓冲 = 本次 A（下面 Bench 区编不出时的失败回复带它）
    m_nLastReportTimes = 1;                                   // 20261005 ZJH 过程信息次数记 1
    const Vec2 vOff = targetOffset();                         // 20261005 ZJH 目标补偿
    const AxisSign& sign = m_ws.platform.sign;                // 20261005 ZJH 轴方向
    // 20261005 ZJH 超限判定量 = C + 按轴向取反的补偿（VA.cpp:55552-55578）；超限回本次 A（不叠补偿）+ 失败
    const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);
    if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {  // 20261031 ZJH 超限
        // 20261031 ZJH 记错误码：平台超出防撞限位，带上判定量
        setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
        // 20261031 ZJH 回失败，带上本次算出的 A
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, m_lastOutputs.axisAbsolute, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    Axis3 axisSend = m_lastOutputs.axisAbsolute;   // 20261005 ZJH 绝对目标 A
    // 20261005 ZJH 目标补偿开：AddLastTargetOffsetForAln（按轴向取反、XDPY 再翻 Y）
    if (m_prodCmd.bTargetOffsetEnable) {
        // 20261031 ZJH 按轴向叠加目标补偿
        axisSend = addTargetOffsetToAbsolute(axisSend, vOff.dX, vOff.dY, sign, m_ws.platform.eType);
    }
    std::vector<BvFrame> vecBench;   // 20261006 ZJH 成功回复的 Bench 区（居中基准偏差 O）
    // 20261006 ZJH 编不出（D-013）：回失败
    if (!benchFrames(poseBench, &vecBench)) {
        // 20261031 ZJH 回失败，带上本次 A
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev, vecZeroBench);
        return;  // 20261031 ZJH 回完结束
    }
    setError(AlignErrCode::Ok);                                         // 20261005 ZJH 成功
    replyWithAxis(BvCmd::FALG, BvResultKind::Ok, axisSend, vecBench);   // 20261005 ZJH [Bench] → B+64 写 A（按 YXD 排）→ [31,0] → 触发
    consumeSnapState();                                                 // 20261005 ZJH 消耗拍照状态（规则同 FACO）
}

// ============================================================================
// 20261005 ZJH 闭环对位：FAAL（32/8）/ FAAC（33/19）/ FXYA（37/23）
// ============================================================================

void AlignEngine::cmdFaal(const BvCommand& cmd) {
    LoopSpec spec;                           // 20261005 ZJH FAAL：FOBJ 规则拍对象、目标补偿可发 PLC、入口重算目标旗
    spec.eCmd = BvCmd::FAAL;                 // 20261005 ZJH 回复码 32
    spec.bCandidate = false;                 // 20261005 ZJH 单模板规则（FOBJ）
    spec.bAllowSendOffsetToPlc = true;       // 20261005 ZJH 有「发 PLC」
    spec.bRecomputeTargetOk = true;          // 20261005 ZJH VA.cpp:57571-57617
    loopAlignCommand(cmd, spec);             // 20261031 ZJH 交给闭环对位的公共流程
}

// 20261031 ZJH FAAC 候补闭环：用候补规则拍对象，从 P2 指定的候补起
void AlignEngine::cmdFaac(const BvCommand& cmd) {
    LoopSpec spec;                                           // 20261005 ZJH FAAC：FOBC 候补拍对象，起始候补 P2−1
    spec.eCmd = BvCmd::FAAC;                                 // 20261005 ZJH 回复码 33
    spec.bCandidate = true;                                  // 20261005 ZJH 候补
    spec.nStartRaw = bvParamIndex(cmd.anP[1]);               // 20261005 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);         // 20261005 ZJH 规则 S
    spec.bAllowSendOffsetToPlc = true;                       // 20261005 ZJH 有「发 PLC」
    spec.bRecomputeTargetOk = false;                         // 20261005 ZJH 直接用「目标已拍好」旗（VA.cpp:6080）
    // 20261006 ZJH P2-2b 评审 m6：跨 PC 位置号越界——模式 1 BV 不设码（VA:6003，只回失败），模式 2 记 ePlatformPosNumError 1004（VA:5947）
    spec.eCrossPcErrPlatform = AlignErrCode::Ok;
    spec.eCrossPcErrImage = AlignErrCode::PlatformPosNumError;  // 20261031 ZJH 模式 2 位置号越界记位置数错误
    loopAlignCommand(cmd, spec);  // 20261031 ZJH 交给闭环对位的公共流程
}

// 20261031 ZJH FXYA 对象候补闭环：候补规则拍对象，目标补偿总是叠进运动量
void AlignEngine::cmdFxya(const BvCommand& cmd) {
    LoopSpec spec;                                           // 20261005 ZJH FXYA：FOBC 候补拍对象；目标补偿总是叠进运动量
    spec.eCmd = BvCmd::FXYA;                                 // 20261005 ZJH 回复码 37
    spec.bCandidate = true;                                  // 20261005 ZJH 候补
    spec.nStartRaw = bvParamIndex(cmd.anP[1]);               // 20261005 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);         // 20261005 ZJH 规则 S
    spec.bAllowSendOffsetToPlc = false;                      // 20261005 ZJH 没有「发 PLC」选项（03 §2.20）
    spec.bRecomputeTargetOk = false;                         // 20261005 ZJH 直接用旗
    spec.bReadCrossPcTarget = false;                         // 20261006 ZJH P2-2b 评审 M1：不读跨 PC 目标、不改读平台坐标旗（VA:58887-60049）
    loopAlignCommand(cmd, spec);  // 20261031 ZJH 交给闭环对位的公共流程
}

// 20261031 ZJH 闭环对位的公共流程：预检、目标来源、逐轮拍对象、对位、判超限、走位，到位或次数用尽时回复
void AlignEngine::loopAlignCommand(const BvCommand& cmd, const LoopSpec& spec) {
    const BvCmd eCmd = spec.eCmd;   // 20261005 ZJH 指令
    m_bAutoAlign = true;            // 20261005 ZJH 分发器置「自动对位中」（VA.cpp:3318 / 3577 / 3747），顶层指令结束统一复位（D-035）
    BvAlignFamilyParams fam;                                     // 20261005 ZJH 03 §1.3.5（FAAC / FXYA 后移一位、下料缺省 −1）
    // 20261031 ZJH 按指令解出补偿号、下料补偿号、目标固定补偿号、多目标号与扩展号
    bvDecodeAlignFamily(eCmd, cmd.anP, familyOptions(), &fam);
    m_nMultiTargetIndex = fam.nMultiTargetIndex;                 // 20261006 ZJH P2-2a 多目标号（FAAL nP2 / FAAC、FXYA nP3）
    m_nExProductIndex = clampExIndex(fam.nExProductIndex);       // 20261006 ZJH P2-2a 扩展号（FXYA 调两次，同值）
    AlignInput in = loadAlignInput(m_nExProductIndex);           // 20261006 ZJH 按扩展号装载（VA.cpp:57463-57465 / 5804-5806 / 58901-58904）
    // 20261005 ZJH FAAL：按逐位置 OK 重算「目标已拍好」（FAAC / FXYA 直接用旗）
    if (spec.bRecomputeTargetOk) {
        recomputeSucceedFlags(true, false, true);   // 20261006 ZJH P2-3 位置虚拟只看实拍子集（VA.cpp:57582-57617）
    }
    applyMultiTargetOverride(&in);                               // 20261006 ZJH P2-2a 多目标覆盖（三条闭环都有，VA.cpp:57620 / 5881 / 58975）
    std::vector<BvFrame> vecZeroBench;                           // 20261006 ZJH 失败回复的 Bench 区（开着居中时写 0，BV ReportAlignResultFAAL(n, FALSE) 的缺省参数）
    benchFrames(Pose(), &vecZeroBench);                          // 20261006 ZJH 零值必编得出
    // 20261005 ZJH 预检（品种 → 相机 → 对象工具）
    if (!alignPrecheck(false)) {
        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);     // 20261031 ZJH 预检失败，回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 补偿号：FAAL / FAAC 三个都设，FXYA 只设对位补偿号（下料与目标固定号被丢弃，03 §2.20）
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, fam.bBenchAndTarFixUsed, fam.bBenchAndTarFixUsed);
    // 20261006 ZJH P2-2b 目标来源（FAAL VA.cpp:57842-57857、FAAC 5925-6056）：位置号越界 FAAL 记 4021（模式 2 BV 不回复，X-57【修】回失败）；
    // 20261006 ZJH 评审 m6：FAAC 模式 1 不设码、模式 2 记 1004（码由 LoopSpec 给）。
    // 20261006 ZJH 评审 M1：FXYA 不读跨 PC 目标（VA:58887-60049 没有 CommuciateGetTarget* / SetIsReadTargetPlatformPos）——对位工具里的读平台坐标旗
    // 是上一条对位指令留下的（粘滞）：旗为真时 Case2 沿用上一次读回的目标平台坐标；入口无条件要求「目标已拍好」（VA:59159）
    CrossPcResult eSrc = CrossPcResult::Local;   // 20261006 ZJH 目标来源（FXYA 恒按本机查旗）
    if (spec.bReadCrossPcTarget) {               // 20261031 ZJH 读跨 PC 目标
        eSrc = loadCrossPcTarget(&in, spec.eCrossPcErrPlatform, spec.eCrossPcErrImage);  // 20261031 ZJH 位置号越界的错误码由规格给
    } else {  // 20261031 ZJH FXYA 不读跨 PC 目标
        applyStickyTargetPlatform(&in);          // 20261031 ZJH 沿用上一条对位指令留下的读回目标
    }
    if (eSrc == CrossPcResult::Failed) {         // 20261031 ZJH 跨 PC 目标读取失败
        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261005 ZJH 目标来源 0：目标必须已拍好（FAAL / FAAC / FXYA 不拍目标）
    if (eSrc == CrossPcResult::Local && !m_bTargetSucceed) {
        // 20261031 ZJH 记错误码：目标未拍好
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    // 20261006 ZJH P2-2b FAAC：跨 PC 读完目标后查目标距离（VA.cpp:5967 / 6026；固定目标验证只走 FACO，这里恒做）
    if (eSrc == CrossPcResult::Loaded && eCmd == BvCmd::FAAC && !checkSizeDistance(MarkSide::Target, in)) {
        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);             // 20261031 ZJH 目标距离复核不过，回失败
        return;  // 20261031 ZJH 回完结束
    }
    IterateConfig cfg;                                                   // 20261005 ZJH 迭代配置
    cfg.prec = m_prodCmd.precision;                                      // 20261005 ZJH 精度与最多次数 M
    cfg.eType = m_ws.platform.eType;                                     // 20261005 ZJH 平台类型（XYD 判产品偏差）
    cfg.bMul = false;                                                    // 20261005 ZJH XYPD 角度多次对位归 P6
    cfg.bAlignOneTime = m_ws.options.bAlignOneTime;                      // 20261005 ZJH 一次对位（S-ITR-04）
    cfg.bTargetOffsetEnabled = m_prodCmd.bTargetOffsetEnable;            // 20261005 ZJH 目标补偿开
    cfg.bSendTargetOffsetToPlc = spec.bAllowSendOffsetToPlc && m_prodCmd.bTargetOffsetToPlc;   // 20261005 ZJH 发 PLC（FXYA 没有）
    const int nMax = cfg.prec.nMaxTimes;                                 // 20261005 ZJH M
    // 20261005 ZJH M < 0：BV 循环一轮不跑就回成功（没对位却报成功），Quartz 回失败（【修】，§4.1 第 2 条）
    if (nMax < 0) {
        // 20261031 ZJH 记错误码：最多对位次数小于 0
        setError(AlignErrCode::SetAlignerMaxTimeFail, {}, QCoreApplication::translate("AlignEngine", "最多对位次数 %1 小于 0").arg(nMax));
        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
        return;  // 20261031 ZJH 回完结束
    }
    const Vec2 vOff = targetOffset();                     // 20261005 ZJH 目标补偿（关 = 0）
    const AxisSign& sign = m_ws.platform.sign;            // 20261005 ZJH 轴方向
    // 20261005 ZJH 拍对象的位置：分离取前半，否则全部。20261006 ZJH P2-3：FAAL / FAAC 分离 ∧ 系统开 ∧ 品种对象虚拟开时只拍实拍两位置
    //（VA.cpp:58031-58088、6097-6168；X-33【修】系统开、品种没开时一律前半）；FXYA 不看位置虚拟，恒前半（VA.cpp:59235-59251）
    const std::vector<int> vecObjPos = (eCmd == BvCmd::FXYA) ? objectPositions() : loopObjectPositions();
    Pose poseBench;                                       // 20261006 ZJH 居中基准偏差（C，闭环口径；第 0 轮算一次）
    Axis3 axisBench;                                      // 20261006 ZJH 居中基准绝对位（日志）
    // 20261005 ZJH for i = 0 … M（共 M+1 轮，04 §6.3）
    for (int i = 0; i <= nMax; ++i) {
        m_nAlignTime = i + 1;          // 20261005 ZJH 第几次拍对象（取轴位、对象延时、落盘规则都看它）
        m_nLastAlignTime = i + 1;      // 20261005 ZJH 显示用
        // 20261005 ZJH 分离：先把对象数组后半填成 (0,0,0)+OK（SetDefaultObjectSearchMarkPos）
        if (m_ws.bTargetObjectSeparate) {
            setDefaultObjectSlots();   // 20261031 ZJH 对象数组后半填缺省并置 OK
        }
        // 20261005 ZJH ① 拍对象（内部调用不回复，S-SNP-09）；失败回本指令失败
        if (!snapObjectsInternal(vecObjPos, spec)) {
            replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 拍对象失败，回失败
            return;  // 20261031 ZJH 回完结束
        }
        // 20261006 ZJH 内部拍对象后对位工具里的对象就是工作槽（BV SetObjectMarkSearchResults / SetObjectPlatformPos）
        in.vecObject = m_search.vecObject;
        in.vecObjectAxis = m_vecObjectAxisAlign;  // 20261031 ZJH 对象拍照轴位同样换成工作槽
        // 20261006 ZJH ② 第 0 轮开着居中基准：按十字算一次取 C（VA.cpp:58160-58208 / 6205-6244 / 59348-59395），然后目标换回工作槽
        if (i == 0 && m_ws.options.bEnableAlignBenchCenter) {
            // 20261031 ZJH 按十字算一次居中基准，取 C
            if (!runBenchCenter(i, in, BenchOffsetSource::PlatformDisplay, &poseBench, &axisBench)) {
                replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 居中基准算不成，回失败
                return;                        // 20261031 ZJH 回完结束
            }
            in.vecTarget = workingTargets();   // 20261006 ZJH 设置实时的目标
        }
        // 20261005 ZJH ③ 对位计算
        if (!runAlignment(i, in)) {
            replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 对位计算失败，回失败
            return;            // 20261031 ZJH 回完结束
        }
        IterateDecision dec;   // 20261005 ZJH 本轮决策（S-ITR-01…05）
        // 20261005 ZJH 决策（参数已校验，不会失败；兜底按失败回）
        if (decideIterateRound(cfg, i, m_poseRawProduct, m_poseRawPlatform, &dec) != AlignStatus::Ok) {
            // 20261031 ZJH 记错误码：对位偏差判定失败
            setError(AlignErrCode::AlignDeviationFailed, {}, QCoreApplication::translate("AlignEngine", "迭代决策失败"));
            replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
            return;  // 20261031 ZJH 回完结束
        }
        m_nLastReportTimes = dec.nReportTimes;   // 20261005 ZJH 过程信息的次数（结束时 = i，其余 = i+1）
        const Axis3 axisAbs = m_lastOutputs.axisAbsolute;   // 20261005 ZJH 本轮的绝对目标 A（不含补偿）
        // 20261005 ZJH ④ 超限判定（S-MV-05 / R-005：在下发 MMVA 之前）：判 C（+ 原始补偿，直接相加），超限报 7002、不动、回失败
        if (dec.bCheckOverRun) {
            Pose poseCheck = m_lastOutputs.posePlatformDisplay;   // 20261005 ZJH C
            // 20261005 ZJH 一次对位 / 末步补偿 / 补偿发 PLC 时判 C + 补偿
            if (dec.bOverRunAddsTargetOffset) {
                // 20261031 ZJH 叠加原始目标补偿，直接相加
                poseCheck = addTargetOffsetToDelta(poseCheck, vOff.dX, vOff.dY, TargetOffsetSign::Direct, sign);
            }
            // 20261005 ZJH 超限
            if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
                // 20261031 ZJH 记错误码：平台超出防撞限位，不下发
                setError(AlignErrCode::PlatformMoveOverFlow, {},
                         QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位，不下发").arg(poseText(poseCheck)));
                replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
                return;  // 20261031 ZJH 回完结束
            }
        }
        // 20261005 ZJH ⑤ 下发并等到位（S-MV-04：XYD 发绝对目标）；到位后视觉记下当前平台位（S-MV-07）
        if (dec.bMove) {
            Axis3 axisMove = axisAbs;   // 20261005 ZJH 下发量
            // 20261005 ZJH 补偿叠进运动量（不发 PLC 的一次对位 / 末步「残差 + 补偿」；FXYA 总是）
            if (dec.bMoveAddsTargetOffset) {
                // 20261031 ZJH 按轴向叠加目标补偿
                axisMove = addTargetOffsetToAbsolute(axisMove, vOff.dX, vOff.dY, sign, m_ws.platform.eType);
            }
            // 20261005 ZJH 驱动失败（下发失败 / PLC 判失败 / 超时 / 停止）：回失败（停止中 replyAllowed 不回）
            if (!driveMmva(axisMove)) {
                replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 走位失败，回失败
                return;  // 20261031 ZJH 回完结束
            }
            const int nBase = absoluteBaseIndexNow();   // 20261005 ZJH 对象拍照轴位里的 a0（20261006 ZJH P2-3 含位置虚拟的取法）
            const Axis3 axisObjSnap = (nBase >= 0 && nBase < m_vecObjectAxisAlign.size()) ? m_vecObjectAxisAlign[nBase] : Axis3();   // 20261005 ZJH XYPD 的 D 用它
            m_axisCurPlatform = currentAxisAfterMove(axisMove, axisObjSnap, m_ws.platform.eType);   // 20261005 ZJH 当前平台位
            m_bHasCurPlatform = true;                                                              // 20261005 ZJH 有效
            publishStatus();                                                                       // 20261005 ZJH 走一步刷一次快照（长闭环里界面能看到进度）
        }
        // 20261005 ZJH ⑥ 回复（结束、一次对位、M=0 的循环外）
        if (dec.bReply) {
            // 20261005 ZJH 成功
            if (dec.bReplySuccess) {
                std::vector<BvFrame> vecPre;   // 20261005 ZJH 数据块：[Bench（居中基准 C）] → [补偿后绝对位]，都写 B+72（D-14 后者覆盖前者，照抄）
                // 20261006 ZJH Bench 区编不出（D-013）：回失败
                if (!benchFrames(poseBench, &vecPre)) {
                    replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
                    return;  // 20261031 ZJH 回完结束
                }
                // 20261005 ZJH 目标补偿「发 PLC」：补偿后的绝对位随成功回复写 B+72（S-ITR-05、PackPlcWriteDrivePlatformMoveToAbsPosBackup，按 YXD 排）
                if (dec.bReplyWithBackupAbs) {
                    const Axis3 axisBk = addTargetOffsetToAbsolute(axisAbs, vOff.dX, vOff.dY, sign, m_ws.platform.eType);   // 20261005 ZJH A + 补偿
                    BvFrame frame;   // 20261005 ZJH 备份区帧
                    // 20261005 ZJH 编不出（D-013）：回失败
                    if (!m_pLink->frameBackup(axisBk, true, &frame)) {
                        // 20261031 ZJH 记错误码：打包失败
                        setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出备份区"));
                        replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
                        return;                // 20261031 ZJH 回完结束
                    }
                    vecPre.push_back(frame);   // 20261005 ZJH B+72
                }
                setError(AlignErrCode::Ok);                         // 20261005 ZJH 成功
                // 20261031 ZJH 过程日志记下对位成功与次数
                logProcess(QCoreApplication::translate("AlignEngine", "对位成功，次数 %1").arg(dec.nReportTimes));
                replyResult(eCmd, BvResultKind::Ok, vecPre);        // 20261005 ZJH [B+72] → [码, 0] → 触发（合帧 [1, 码, 0]）
            } else {  // 20261031 ZJH 次数用尽仍不达标
                // 20261005 ZJH 次数用尽仍不达标：eMulAlignNumOver（FXYA 在 BV 里不记这个码，Quartz 统一记，只影响状态栏）
                setError(AlignErrCode::MulAlignNumOver, {}, QCoreApplication::translate("AlignEngine", "%1 次内未达到对位精度").arg(nMax));
                replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 回失败
            }
            return;   // 20261005 ZJH 本条结束（不清拍照状态，03 §3.2 第 2 条）
        }
    }
    // 20261005 ZJH 走不到：M ≥ 1 时第 M 轮必结束，M = 0 时第 0 轮必回复；兜底回失败
    setError(AlignErrCode::AlignDeviationFailed, {}, QCoreApplication::translate("AlignEngine", "闭环对位没有结束"));
    replyResult(eCmd, BvResultKind::Fail, vecZeroBench);  // 20261031 ZJH 兜底回失败
}

// ============================================================================
// 20261005 ZJH 拍完即对位（S-REG-07；VA.cpp:43603-43764 → FACOAfterSearch 33433-34095）
// 20261006 ZJH P2-2a：扩展号（X-23：BV 实参错位让扩展号 = 补偿号）、扩展槽装载、多目标覆盖、分区域补偿、居中基准（结果不用）
// ============================================================================

bool AlignEngine::executeAlignAfterSearch(BvCmd eCmd, const BvAlignAfterSearch& aas) {
    recomputeSucceedFlags(true, true);   // 20261005 ZJH m_bObject/TargetMarkSearchSucceed = IsAllMarkImagePosOK()
    // 20261005 ZJH 补偿号（X-23 / QU-05）：BV 的实参错位让补偿号与下料补偿号都传 −1（D-011 规则下缺省拒收 → 沿用粘滞号），目标固定号传 0；
    // 修正开关打开时按意图用 P4 / P5 解出的号
    const int nIndex = m_opts.bAlignAfterSearchUseOffsetIndex ? aas.nOffsetIndex : -1;   // 20261005 ZJH 用哪个号
    // 20261006 ZJH P2-2a 扩展号：BV 实参错位让扩展号 = 解出的补偿号（越界归 0，X-23）；修正开关打开时沿用拍照指令刚设的扩展号
    m_nExProductIndex = m_opts.bAlignAfterSearchUseOffsetIndex ? m_nExProductIndex : clampExIndex(aas.nOffsetIndex);
    AlignInput in = loadAlignInput(m_nExProductIndex);   // 20261006 ZJH 按扩展号装载（VA.cpp:33447-33449）
    applyMultiTargetOverride(&in);                       // 20261006 ZJH 多目标覆盖（VA.cpp:33524-33538）
    applyOffsetIndices(nIndex, nIndex, 0, true, true);   // 20261031 ZJH 补偿号与下料补偿号都用上面算出的号，目标固定号给 0
    bool bOk = true;         // 20261005 ZJH 结果
    // 20261006 ZJH P2-2b 目标来源（同 FACO：位置号越界 5000）
    const CrossPcResult eSrc = loadCrossPcTarget(&in, AlignErrCode::CmdParamIsError, AlignErrCode::CmdParamIsError);
    // 20261005 ZJH 目标必须已拍好（跨 PC 读失败时错误码已记）
    if (eSrc == CrossPcResult::Failed) {
        bOk = false;  // 20261031 ZJH 跨 PC 目标读取失败
    } else if (eSrc == CrossPcResult::Local && !m_bTargetSucceed) {  // 20261031 ZJH 本机目标没拍好
        // 20261031 ZJH 记错误码：目标未拍好
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        bOk = false;  // 20261031 ZJH 判失败
    } else if (!m_bObjectSucceed) {  // 20261031 ZJH 对象没拍好
        // 20261005 ZJH 对象必须已拍好
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        bOk = false;   // 20261031 ZJH 判失败
    } else if (!(checkSizeDistance(MarkSide::Object, in) && checkSizeDistance(MarkSide::Target, in) && checkSizeAngle(MarkSide::Target, in))) {  // 20261031 ZJH 尺寸复核不过
        bOk = false;   // 20261006 ZJH P2-2b 尺寸复核（VA.cpp:33813-33837：不查对象角度与两位置角度），错误码已记
    } else if (!applyRegionOffset(nIndex, 0)) {  // 20261031 ZJH 分区域补偿查不出区号
        bOk = false;   // 20261006 ZJH 分区域补偿查不出区号（错误码已记）
    } else {           // 20261031 ZJH 前置都过：可选居中基准后做对位计算
        // 20261006 ZJH 居中基准对位（VA.cpp:33890-33929）：算了但拍完即对位的回复不带 Bench 区（结果不用）；失败整条失败
        if (m_ws.options.bEnableAlignBenchCenter) {
            Pose poseBench;    // 20261006 ZJH 基准偏差（不用）
            Axis3 axisBench;   // 20261006 ZJH 基准绝对位（不用）
            // 20261031 ZJH 按十字算一次居中基准，结果不用
            bOk = runBenchCenter(0, in, BenchOffsetSource::PlatformMotion, &poseBench, &axisBench);
            in.vecTarget = workingTargets();   // 20261006 ZJH 设置实时的目标
        }
        // 20261005 ZJH 对位计算失败（错误码已记）
        if (bOk && !runAlignment(0, in)) {
            bOk = false;  // 20261031 ZJH 判失败
        }
        // 20261005 ZJH 算出来了：超限判定
        if (bOk) {
            m_nLastReportTimes = 1;                    // 20261005 ZJH 次数记 1
            const Vec2 vOff = targetOffset();          // 20261005 ZJH 目标补偿（直接相加，K-22）
            // 20261031 ZJH 超限判定量：C 加原始目标补偿，直接相加
            const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::Direct, m_ws.platform.sign);
            // 20261005 ZJH 超限：失败（带的轴位照样是本次算出的量）
            if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
                // 20261031 ZJH 记错误码：平台超出防撞限位
                setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
                bOk = false;  // 20261031 ZJH 判失败
            }
        }
    }
    // 20261005 ZJH 回的轴位：绝对（1..99）= A，相对（>100）= O；都**不含**目标补偿（BV 叠完补偿后又重新取了一次 A，成员缓冲被刷新，照抄）。
    // 失败时同样带轴（S-HSK-10）：本次没算出来就带上一次对位的量（没对过为 0，差异登记；20261006 ZJH P2-2b R-067：跨停 / 起与 FSPC 保留）
    Axis3 axisReply;   // 20261005 ZJH 带的轴位
    if (m_bHasOutputs) {  // 20261031 ZJH 算过对位才有量可带
        // 20261031 ZJH 相对型带运动版 O，绝对型带 A
        axisReply = (aas.eType == BvAlignAfterSearchType::Relative) ? poseAsAxis(m_lastOutputs.posePlatformMotion) : m_lastOutputs.axisAbsolute;
    }
    // 20261005 ZJH 成功清掉途中记下的错误
    if (bOk) {
        setError(AlignErrCode::Ok);  // 20261031 ZJH 错误码回到正常
    }
    replyWithAxis(eCmd, bOk ? BvResultKind::Ok : BvResultKind::Fail, axisReply);   // 20261005 ZJH 分体 MOVE_POS → [码,R] → 触发；合帧一帧（FOBJ 少 1，X-28）
    return bOk;   // 20261005 ZJH 返回值赋给「已拍好」旗（不清拍照状态）
}

}  // namespace quartz::align
