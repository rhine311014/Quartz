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
//
// 已登记的偏离（差异登记表 P1-4C）：
//   · 目标平台坐标换算失败：BV 照样置 OK、沿用上一次的旧坐标（BAT:18245），Quartz 报 −8 回失败（对象侧 K-11 照抄）；
//   · FAAL / FAAC / FXYA 的 M < 0：BV 循环一轮不跑就回成功（没对位报成功），Quartz 回失败（§4.1 第 2 条）；
//   · FXYA 次数用尽：BV 只回失败不记 8016，Quartz 记 8016（只影响状态栏）；
//   · 拍完即对位失败时带回的轴位：BV 现算 GetAlignPlatformMovementResults（a0 + 工具里残留的平台偏差），Quartz 带上一次对位的绝对位 / 相对偏差（没对过为 0）；
//   · 拍完即对位的补偿号（X-23）做成开关 bAlignAfterSearchUseOffsetIndex，缺省照 BV 传 −1（D-011 规则下即沿用粘滞号）。
// 照抄（看着像缺陷）：K-21 FACO 超限分支写「O + 原始补偿」；K-22 目标补偿叠加口径；拍完即对位回的轴位不含目标补偿
//   （BV 叠完补偿后又重新取了一次 GetAlignPlatformMovementResults，成员缓冲被刷新）；X-49 M=0 动一次即回成功；X-60 MMVA 超时不清 B+0。
#include "AlignEngine.h"
#include "AlignIterate.h"     // decideIterateRound、currentAxisAfterMove：迭代决策
#include "AlignOffset.h"      // 补偿号、补偿合成与应用、目标补偿
#include "AlignOutput.h"      // computeAlignOutputs、absoluteBaseAxisIndex、isAxisMoveOverRun
#include "AlignPixelToPlatform.h"   // 像素→平台、目标轴修正、错误号前缀
#include "AlignSolve.h"       // 重构、求解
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
    return QStringLiteral("(%1, %2, %3)").arg(p.dX, 0, 'f', 6).arg(p.dY, 0, 'f', 6).arg(p.dDeg, 0, 'f', 6);
}

// 20261005 ZJH 一个轴位的日志文本
QString axisText(const Axis3& a) {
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
        vec.push_back(p);
    }
    return vec;   // 20261005 ZJH 返回
}

std::vector<int> AlignEngine::targetPositions() const {
    const int nN = positionNum();                                  // 20261005 ZJH 位置数
    const int nBegin = m_ws.bTargetObjectSeparate ? nN / 2 : 0;    // 20261005 ZJH 分离只取后半（目标相机）
    std::vector<int> vec;                                          // 20261005 ZJH 结果
    // 20261005 ZJH [nBegin, N)
    for (int p = nBegin; p < nN; ++p) {
        vec.push_back(p);
    }
    return vec;   // 20261005 ZJH 返回
}

Vec2 AlignEngine::targetOffset() const {
    // 20261005 ZJH 产品「对位目标补偿」（EnableAlnTargetOffset）关闭时为 0，打开时取 AlnTargetOffsetX / Y（mm，03 §1.7）
    return m_prodCmd.bTargetOffsetEnable ? m_prodCmd.vTargetOffset : Vec2{};
}

bool AlignEngine::objectToolsValid() {
    // 20261005 ZJH BV CheckObjectSearchToolValid：对象各位置的定位工具有效；Quartz = 位置映射了工位与对象节点
    for (int p : objectPositions()) {
        // 20261005 ZJH 没映射：对象模板无效
        if (positionStation(p).isEmpty() || positionNode(p, MarkSide::Object).isEmpty()) {
            setError(AlignErrCode::ObjectSearchToolInvalid, {p}, QCoreApplication::translate("AlignEngine", "位置没有映射工位或对象定位节点"));
            return false;   // 20261005 ZJH 无效
        }
        // 20261006 ZJH P1-5b 当前品种的对象模板没装进位置工位：同样无效（已记错误码与说明）
        if (templatesMissing(kAlignTplKindObject, p, AlignErrCode::ObjectSearchToolInvalid)) {
            return false;
        }
    }
    return true;   // 20261005 ZJH 有效
}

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
            setError(AlignErrCode::CameraNotGrab, {pos.nIndex}, strErr);
            return false;   // 20261005 ZJH 不能拍
        }
    }
    return true;   // 20261005 ZJH 都能拍
}

bool AlignEngine::alignPrecheck(bool bToolCheckFirst) {
    // 20261005 ZJH CheckSysParamIsSafe（平台信息、相机数、位置数、通信对象、对位工具）在 start() 已整体校验过，这里恒通过。
    // FACO / FALG：对象工具 → 相机 → 品种；FAAL / FAAC / FXYA：品种 → 相机 → 对象工具（只影响先报哪一条）
    if (bToolCheckFirst) {
        return objectToolsValid() && camerasReady() && productAvailable(nullptr);
    }
    return productAvailable(nullptr) && camerasReady() && objectToolsValid();
}

void AlignEngine::applyOffsetIndices(int nOffset, int nBench, int nTarFix, bool bSetBench, bool bSetTarFix) {
    // 20261005 ZJH BV 在 m_csAlignerOffset 里把三个号同时写进产品参数与对位工具（VA.cpp:34262-34287）；
    // 调用方从不检查返回值：拒收的号保持上一次的值（粘滞，03 §1.3.2、S-CMD-08）
    setCurOffsetIndex(nOffset, kOffsetGroupCount, &m_nOffsetIndex, m_opts.eOffsetIndexRule);
    // 20261005 ZJH 下料补偿号（FXYA 解析出来又丢掉，不设）
    if (bSetBench) {
        setCurOffsetIndex(nBench, kBenchOffsetGroupCount, &m_nBenchOffsetIndex, m_opts.eOffsetIndexRule);
    }
    // 20261005 ZJH 目标固定补偿号：只收 [0,25)，负数与越界保持旧号
    if (bSetTarFix) {
        setCurTarFixOffsetIndex(nTarFix, kOffsetGroupCount, &m_nTarFixOffsetIndex);
    }
    // 20261006 ZJH 评审 F2：BV 同时写进当前品种的产品参数（pCurProductData->m_pAlignerParam）——记进当前品种那一格，
    // 切走再切回来时取回的是这个品种自己的号，切到别的品种用别的品种的号
    m_mapOffsetIndex.insert(m_nProduct, OffsetIndexSet{m_nOffsetIndex, m_nBenchOffsetIndex, m_nTarFixOffsetIndex});
}

void AlignEngine::recomputeSucceedFlags(bool bTarget, bool bObject) {
    // 20261005 ZJH S-RT-07：FACO / FALG / FAAL / 拍完即对位按逐位置的 OK 重算「已拍好」（IsAllMarkImagePosOK；虚拟模式的实拍子集归 P2）
    if (bTarget) {
        bool bAll = !m_search.vecTarget.isEmpty();   // 20261005 ZJH 全 OK（空槽表不算）
        for (const AlignSearchSlot& slot : m_search.vecTarget) {
            bAll = bAll && slot.bValid;
        }
        m_bTargetSucceed = bAll;   // 20261005 ZJH 目标已拍好
    }
    // 20261005 ZJH 对象同理
    if (bObject) {
        bool bAll = !m_search.vecObject.isEmpty();   // 20261005 ZJH 全 OK
        for (const AlignSearchSlot& slot : m_search.vecObject) {
            bAll = bAll && slot.bValid;
        }
        m_bObjectSucceed = bAll;   // 20261005 ZJH 对象已拍好
    }
}

void AlignEngine::consumeSnapState() {
    // 20261005 ZJH S-CMD-09 / 04-D3（VA.cpp:35105-35117、55636-55646）：BenchObject = 0（缺省）清对象全部 OK 并落盘；BenchTarget = 0 清目标。
    // 只清 OK（坐标与轴位保留，ResetAllMarkImagePosState(FALSE)），所以 PLC 下一次对位前必须重拍这一侧。
    // 20261006 ZJH 评审 F6：只清逐位置的 OK，**不动**「目标 / 对象已拍好」两个旗——BV 这两处只调 ResetAllMarkImagePosState + Save*PosInfo，
    // 旗不碰（分发器也不拿返回值赋旗）。FACO / FALG / FAAL / 拍完即对位的入口本来就按逐位置 OK 重算旗；FAAC / FXYA 直接用旗（照抄），
    // 于是 BenchTarget = 0 时 FACO → FAAC 照 BV 过目标门、拍对象、在对位计算里报 −4（7103），而不是在门口报 7000
    if (!m_ws.options.bBenchObject) {
        for (AlignSearchSlot& slot : m_search.vecObject) {
            slot.bValid = false;   // 20261005 ZJH 作废
        }
        persistSearch(false, true);    // 20261005 ZJH SaveObjectPosInfo（不受自动对位落盘规则限制）
    }
    // 20261005 ZJH 目标侧（缺省 BenchTarget = 1：目标长期复用，含重启后）
    if (!m_ws.options.bBenchTarget) {
        for (AlignSearchSlot& slot : m_search.vecTarget) {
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

bool AlignEngine::runAlignment(int nAlnIndex) {
    const int nN = positionNum();                                  // 20261005 ZJH 位置数 N
    const bool bSep = m_ws.bTargetObjectSeparate;                  // 20261005 ZJH 目标对象分离（Case2）
    const AlignLayout layout = m_ws.layout();                      // 20261005 ZJH 对位形态
    const int nPairs = alignPairCount(layout);                     // 20261005 ZJH 每侧点数（几 v 几）
    const std::vector<int> vecObjPos = objectPositions();          // 20261005 ZJH 对象位置
    const std::vector<int> vecTarPos = targetPositions();          // 20261005 ZJH 目标位置
    const PlatformParam& plat = m_ws.platform;                     // 20261005 ZJH 平台本体（轴方向 s；QF-03 待真机核对 D 的方向）
    // 20261005 ZJH N 与分离的组合没有对应的 NvsN（BV 分派 default 返回 FALSE）
    if (nPairs <= 0 || static_cast<int>(vecObjPos.size()) != nPairs || static_cast<int>(vecTarPos.size()) != nPairs) {
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "位置数 %1 与目标对象分离的组合没有对应的对位方式").arg(nN));
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261005 ZJH 当前品种的标定（品种与标定同号，S-CFG-16）
    // 20261005 ZJH 没有标定记录：标定结果为空（−1）
    if (!pRec) {
        return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
    }
    std::vector<CalibInfo> vecCalib;   // 20261005 ZJH 全部结果槽（槽 c = i + N·e）
    for (const AlignCalibSlot& slot : pRec->vecSlots) {
        vecCalib.push_back(slot.info);
    }
    std::vector<CalibParam> vecParam;  // 20261005 ZJH 每个位置的标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {
        vecParam.push_back(pos.param);
    }
    const int nEx = m_nExProductIndex;   // 20261005 ZJH 扩展号（P1 不支持多扩展，恒 0）
    // 20261005 ZJH ① 标定槽（BAT:33237-33251 Case1 检 [0,N)、34085-34113 Case2 检对象半与目标半）：没有 −1、无效 −2
    auto checkSlot = [&](int i) -> bool {
        const int c = i + nN * nEx;   // 20261005 ZJH 槽号
        // 20261005 ZJH 槽不存在
        if (c < 0 || c >= static_cast<int>(vecCalib.size())) {
            return alignFailed(AlignError::CalibEmpty, QCoreApplication::translate("AlignEngine", "标定槽 %1 不存在").arg(c + 1));
        }
        // 20261005 ZJH 槽无效（还没标定）
        if (!vecCalib[static_cast<std::size_t>(c)].bValid) {
            return alignFailed(AlignError::CalibInvalid, QCoreApplication::translate("AlignEngine", "标定槽 %1 还没有有效的标定结果").arg(c + 1));
        }
        return true;   // 20261005 ZJH 有效
    };
    // 20261005 ZJH 对象位置的槽（Case1 即全部位置）
    for (int i : vecObjPos) {
        if (!checkSlot(i)) return false;
    }
    // 20261005 ZJH Case2 另查目标位置的槽
    if (bSep) {
        for (int i : vecTarPos) {
            if (!checkSlot(i)) return false;
        }
    }
    // 20261005 ZJH ② 两侧结果槽全 OK（−3 / −4）
    for (int i : vecObjPos) {
        if (!m_search.vecObject[i].bValid) {
            return alignFailed(AlignError::ObjectSearchNotAllOk, QCoreApplication::translate("AlignEngine", "对象位置 %1 没有定位成功").arg(i + 1));
        }
    }
    for (int i : vecTarPos) {
        if (!m_search.vecTarget[i].bValid) {
            return alignFailed(AlignError::TargetSearchNotAllOk, QCoreApplication::translate("AlignEngine", "目标位置 %1 没有定位成功").arg(i + 1));
        }
    }
    // 20261005 ZJH 槽布局（S-PIX-04）
    SlotLayout sl;                                              // 20261005 ZJH 布局
    sl.nMarkNum = nN;                                           // 20261005 ZJH N
    sl.bExtensionEnabled = (m_ws.nCalibExtensionNum > 0);       // 20261005 ZJH 多扩展（P1 不支持，start 已拒绝）
    sl.nExtensionMax = m_ws.nCalibExtensionNum;                 // 20261005 ZJH 扩展最大号
    sl.bSeparate = bSep;                                        // 20261005 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;           // 20261005 ZJH 目标自标定模式（eAlignOnObject 时目标槽用对象槽 Q）
    // 20261005 ZJH ③ 对象像素 → 平台（BAT:21387-21535，BV 循环 [0,N)；K-11：换算失败也置 OK，旧值留在 m_vecObjectPlatCache）
    std::vector<CoordPos> vecObjImg;    // 20261005 ZJH 对象像点
    std::vector<Axis3> vecObjAxis;      // 20261005 ZJH 对象拍照轴位（交给对位库的那一份）
    for (int i = 0; i < nN; ++i) {
        vecObjImg.push_back(m_search.vecObject[i].coord);
        vecObjAxis.push_back(i < m_vecObjectAxisAlign.size() ? m_vecObjectAxisAlign[i] : Axis3());
    }
    // 20261005 ZJH 旧值表长度不对（位置数变过）：按缺省 0 重建
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(nN)) {
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(nN), CoordPos());
    }
    std::vector<bool> vecOk;               // 20261005 ZJH 逐位置 OK（恒真，K-11）
    std::vector<AlignStatus> vecStatus;    // 20261005 ZJH 逐位置换算结果
    AlignStatus eSt = objectPlatformPosForAlign(vecCalib, vecParam, plat, sl, nEx, vecObjImg, vecObjAxis, &m_vecObjectPlatCache, &vecOk, &vecStatus);
    // 20261005 ZJH 整体失败（非 XYD / 相机不是 SepFix / 个数不足）：−5
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::ObjectPlatformCalcFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH 单个位置换算失败：照抄 K-11 沿用旧值，只记日志（BV「图像坐标转平台坐标完成：NG」）
    for (std::size_t i = 0; i < vecStatus.size(); ++i) {
        if (vecStatus[i] != AlignStatus::Ok) {
            logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]对象图像坐标转平台坐标失败（%2），按 BetterVision 沿用旧值")
                           .arg(static_cast<int>(i) + 1).arg(QString::fromLatin1(statusName(vecStatus[i]))));
        }
    }
    std::vector<CoordPos> vecObj;   // 20261005 ZJH 对象点（下标 0 起，nPairs 个）
    for (int i : vecObjPos) {
        vecObj.push_back(m_vecObjectPlatCache[static_cast<std::size_t>(i)]);
    }
    // 20261005 ZJH ④ R-002 时点 1：对象在像素→平台之后、补偿之前重构（2v2 方式 7/8；其余原样，BAT:33295 / 34190）
    eSt = restructPoints(&vecObj, layout, m_prodCmd.solve);
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::ObjectRestructFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH ⑤ 补偿（S-OFS-01…03）：当前组 + 基础补偿，方向开关，坐标系类型；非内部基准对位（居中基准归 P2）
    OffsetCompensationParam ocp;                                                         // 20261005 ZJH 补偿参数
    ocp.cur = offsetEntryAt(toVector(m_prodCmd.arrOffset), m_nOffsetIndex);              // 20261005 ZJH 当前组（号 −1 / 越界 → 零）
    ocp.base = m_prodCmd.baseOffset;                                                     // 20261005 ZJH 基础补偿
    ocp.bench = offsetEntryAt(toVector(m_prodCmd.arrBenchOffset), m_nBenchOffsetIndex);  // 20261005 ZJH 下料补偿（只在内部基准对位用）
    ocp.flags = m_prodCmd.offsetFlags;                                                   // 20261005 ZJH 取反 / 对调
    ocp.eCoord = m_prodCmd.eOffsetCoord;                                                 // 20261005 ZJH 坐标系类型
    ocp.bInnerAlignBench = false;                                                        // 20261005 ZJH 非内部基准对位
    std::vector<CoordPos> vecObjComp;   // 20261005 ZJH 补偿后的对象点
    bool bApplied = false;              // 20261005 ZJH 真的做了补偿
    eSt = applyOffsetCompensation(vecObj, layout, m_prodCmd.solve.e2v2, ocp, &vecObjComp, &bApplied);
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::ObjectOffsetFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH ⑥ 目标像素 → 平台（用目标自己的拍照轴位）+ 目标轴修正 T' = T − s⊙(A_obj − A_tar,i)（S-PIX-06）
    TargetAxisRule rule;                                                                  // 20261005 ZJH 轴修正规则
    rule.eCase = bSep ? AlignCase::Separate : AlignCase::NotSeparate;                     // 20261005 ZJH Case1 / Case2
    rule.eType = plat.eType;                                                              // 20261005 ZJH 平台类型
    rule.eTargetMove = m_ws.eTargetMove;                                                  // 20261005 ZJH 目标是否随平台移动
    std::vector<CoordPos> vecTar;   // 20261005 ZJH 目标点（下标 0 起，nPairs 个；Case2 即把后半从 0 排起，BV Case2 即如此组装）
    for (int i : vecTarPos) {
        const int c = i + nN * nEx;                                     // 20261005 ZJH 槽号
        const AlignSearchSlot& slot = m_search.vecTarget[i];            // 20261005 ZJH 目标结果槽（像点 + 轴位槽）
        CoordPos tp;                                                    // 20261005 ZJH 目标平台坐标
        eSt = imageToPlatformSlot(vecCalib, vecParam, plat, sl, c, slot.coord, slot.axisPlatform, &tp);
        // 20261005 ZJH 换算失败：BV 照样置 OK、沿用旧坐标（BAT:18245）；Quartz 报 −8（【修】，差异登记）
        if (eSt != AlignStatus::Ok) {
            return alignFailed(AlignError::TargetPlatformCalcFailed,
                               QCoreApplication::translate("AlignEngine", "目标位置 %1：%2").arg(i + 1).arg(QString::fromLatin1(statusName(eSt))));
        }
        const std::size_t uRem = static_cast<std::size_t>(i % nN);   // 20261005 ZJH 位置余数（标定参数按它取）
        const CalibMarkPatternMode eMode = (uRem < vecParam.size()) ? vecParam[uRem].eMarkPattern : CalibMarkPatternMode::Traditional;   // 20261005 ZJH 该位置标定方式
        rule.bManualCalibMode = (eMode == CalibMarkPatternMode::ManualDmCode || eMode == CalibMarkPatternMode::ManualBoard);   // 20261005 ZJH 手动标定不修
        Vec2 vDelta;   // 20261005 ZJH 修正量 Δ
        eSt = targetAxisCorrection(vecObjAxis, slot.axisPlatform, i, nN, plat.sign, rule, &vDelta);
        // 20261005 ZJH 对象轴位下标越界（BV 会越界访问，D-009）：按目标平台坐标计算失败
        if (eSt != AlignStatus::Ok) {
            return alignFailed(AlignError::TargetPlatformCalcFailed, QString::fromLatin1(statusName(eSt)));
        }
        vecTar.push_back(applyTargetAxisCorrection(tp, vDelta));   // 20261005 ZJH 主点与辅助点一起平移 −Δ
    }
    // 20261005 ZJH ⑦ R-002 时点 2：目标在轴修正之后、目标补偿之前重构（BAT:33674 / 34606）
    eSt = restructPoints(&vecTar, layout, m_prodCmd.solve);
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::TargetRestructFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH ⑧ 目标补偿（02 §2.6.5「功能应用3」）：开关开且 (dx,dy) 非零时目标点平移 −(dx,dy)，让求解对准「目标 − 补偿」
    vecTar = applyTargetOffsetToTargets(vecTar, m_prodCmd.bTargetOffsetEnable, false, m_prodCmd.vTargetOffset.dX, m_prodCmd.vTargetOffset.dY);
    // 20261005 ZJH ⑨ 求解（S-SOL-01…03）：1v1 与 2v2 九种方式，几何法
    AlignSolveResult res;   // 20261005 ZJH 结果
    eSt = solveAlign(vecObjComp, vecTar, layout, m_prodCmd.solve, plat.eType, false, &res);
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QString::fromLatin1(statusName(eSt)));
    }
    // 20261005 ZJH ⑩ 四个输出量（S-OUT-01…04）：a0 = 对象最后一个拍照轴位（分离取前半最后一个，S-OUT-02）
    AbsoluteBaseRule abr;               // 20261005 ZJH a0 规则（位置虚拟归 P2）
    abr.bSeparate = bSep;               // 20261005 ZJH 分离
    const int nBase = absoluteBaseAxisIndex(abr, nN);   // 20261005 ZJH a0 下标
    // 20261005 ZJH 下标越界（BV .at() 抛异常）
    if (nBase < 0 || nBase >= static_cast<int>(vecObjAxis.size())) {
        return alignFailed(AlignError::PlatformOffsetCalcFailed, QCoreApplication::translate("AlignEngine", "绝对目标基准轴位的下标越界"));
    }
    OutputContext ctx;                                   // 20261005 ZJH 换算上下文
    ctx.plat = plat;                                     // 20261005 ZJH 平台
    ctx.reverse = m_prodCmd.outputReverse;               // 20261005 ZJH 运动输出反向开关（只作用于 O 与 A）
    ctx.axisBase = vecObjAxis[static_cast<std::size_t>(nBase)];   // 20261005 ZJH a0
    AlignOutputs out;                                    // 20261005 ZJH P / C / O / A
    eSt = computeAlignOutputs(res.poseProduct, res.posePlatform, ctx, &out);
    // 20261005 ZJH 直线驱动越界（X-05【修】，D-002）：BV 下发 NaN / 发散值，Quartz 回失败
    if (eSt != AlignStatus::Ok) {
        return alignFailed(AlignError::PlatformOffsetCalcFailed,
                           QCoreApplication::translate("AlignEngine", "输出换算失败（%1）").arg(QString::fromLatin1(statusName(eSt))));
    }
    m_poseRawProduct = res.poseProduct;   // 20261005 ZJH 原始产品偏差（判定用）
    m_poseRawPlatform = res.posePlatform; // 20261005 ZJH 原始平台偏差
    m_lastOutputs = out;                  // 20261005 ZJH 输出量（FGPO、拍完即对位、失败带轴）
    m_bHasOutputs = true;                 // 20261005 ZJH 算过
    // 20261005 ZJH 过程日志：轮次、产品偏差 P、平台偏差 C、运动版 O、绝对目标 A（BV 对位日志的同一组量）
    logProcess(QCoreApplication::translate("AlignEngine", "对位计算[%1]：P=%2 C=%3 O=%4 A=%5%6")
                   .arg(nAlnIndex).arg(poseText(out.poseProduct), poseText(out.posePlatformDisplay), poseText(out.posePlatformMotion),
                        axisText(out.axisAbsolute), bApplied ? QCoreApplication::translate("AlignEngine", "（已补偿）") : QString()));
    return true;   // 20261005 ZJH 成功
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
            noteIoError(wait.report);
        }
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
        case BvMmvaState::Arrived:
            logProcess(QStringLiteral("MMVA %1").arg(signedText(0)));   // 20261005 ZJH 到位译文（BV PackReceTranslateInfo 记 0）
            return true;                                                 // 20261005 ZJH 到位
        case BvMmvaState::Rejected:
            logProcess(QStringLiteral("MMVA %1").arg(signedText(-1)));  // 20261005 ZJH 失败译文（记 −1）
            setError(AlignErrCode::CommProRegAnalysizeReadDataErr, {}, QCoreApplication::translate("AlignEngine", "PLC 回复走位失败"));
            return false;
        case BvMmvaState::TimedOut:
            setError(AlignErrCode::CommRecvDataTimeOut, {},
                     QCoreApplication::translate("AlignEngine", "等待平台到位超时（%1 ms）").arg(m_pLink->options().nMmvaTimeoutMs));
            return false;
        case BvMmvaState::Stopped:
            setError(AlignErrCode::EngineStopped, {}, QCoreApplication::translate("AlignEngine", "等待平台到位时停止运行"));
            return false;
        case BvMmvaState::ClearFailed:
        case BvMmvaState::SendFailed:
        case BvMmvaState::LinkDown:
            noteIoError(wait.report);   // 20261005 ZJH 通信状态
            setError(ioErrorCode(wait.report.eError), {}, QCoreApplication::translate("AlignEngine", "等待平台到位时通信失败：%1").arg(wait.report.strMsg));
            return false;
        case BvMmvaState::Idle:
        case BvMmvaState::Waiting:
            break;   // 20261005 ZJH 不会到这里（循环只在非 Waiting 时退出，Idle 只在 startMmva 之前）
    }
    setError(AlignErrCode::CommRecvDataTimeOut, {}, QString::fromLatin1(bvMmvaStateName(eState)));   // 20261005 ZJH 兜底：按超时记
    return false;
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
    const SnapOutcome out = captureAndSearch(ss);                    // 20261005 ZJH 预检 → 切曝光 → 取轴位（S-ITR-06）→ 延时 → 采图搜索 → 重试
    // 20261005 ZJH 预检 / 取轴 / 采图失败：不落盘，「对象已拍好」= 假
    if (!out.bPrecheckOk || !out.bAxisOk || !out.bSnapOk) {
        m_bObjectSucceed = false;
        return false;
    }
    persistSearch(false, objectPersistAllowed());   // 20261005 ZJH S-SNP-10：只在非自动或第 1 轮落盘
    // 20261005 ZJH 定位失败：失败结果已写进槽（S-SNP-06）
    if (!out.bSearchOk) {
        m_bObjectSucceed = false;
        return false;
    }
    setError(AlignErrCode::Ok);   // 20261005 ZJH 清掉同步 / 重试途中记下的 2032
    m_bObjectSucceed = true;      // 20261005 ZJH 对象已拍好
    return true;                  // 20261005 ZJH 成功
}

// ============================================================================
// 20261005 ZJH FACO（30/13）只算偏差（03 §2.15、S-CMD-01…03、S-HSK-10）
// ============================================================================

void AlignEngine::cmdFaco(const BvCommand& cmd) {
    BvAlignFamilyOptions fo;                                     // 20261005 ZJH 复用字段的解码选项（多目标 / 多扩展归 P2，导入器已拒）
    fo.bMultiCalibExtension = (m_ws.nCalibExtensionNum > 0);     // 20261005 ZJH 多扩展
    fo.bAlignExProduct = m_ws.options.bAlignExProduct;           // 20261005 ZJH AlignExProduct
    fo.nPrevMultiTargetIndex = m_nMultiTargetIndex;              // 20261005 ZJH 多目标号沿用
    BvAlignFamilyParams fam;                                     // 20261005 ZJH P1−1 补偿号、nP2 / nP3（03 §1.3.5）
    bvDecodeAlignFamily(BvCmd::FACO, cmd.anP, fo, &fam);
    m_nExProductIndex = 0;                                       // 20261005 ZJH SetAlignExProductIndex：P1 无多扩展，越界钳 0
    recomputeSucceedFlags(true, true);                           // 20261005 ZJH 按逐位置 OK 重算两个旗（VA.cpp:34116-34198）
    const Axis3 axisZero;                                        // 20261005 ZJH 失败回复的偏差 (0,0,0)
    // 20261005 ZJH 预检（对象工具 → 相机 → 品种）：失败回 (0,0,0) + 失败
    if (!alignPrecheck(true)) {
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, axisZero);
        return;
    }
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, true, true);   // 20261005 ZJH 三个号（粘滞）
    // 20261005 ZJH 目标来源 0（本机）：目标必须已拍好（跨 PC 模式 1 / 2 归 P2）
    if (!m_bTargetSucceed) {
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, axisZero);
        return;
    }
    // 20261005 ZJH 对象必须已拍好
    if (!m_bObjectSucceed) {
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, axisZero);
        return;
    }
    // 20261005 ZJH 对位计算（失败回 (0,0,0) + 失败，错误码 7100…7109）
    if (!runAlignment(0)) {
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, axisZero);
        return;
    }
    m_nLastReportTimes = 1;                                   // 20261005 ZJH 过程信息次数记 1（m_apAlignerProcesInfo.nTimes = 1）
    const Vec2 vOff = targetOffset();                         // 20261005 ZJH 目标补偿（关 = 0）
    const AxisSign& sign = m_ws.platform.sign;                // 20261005 ZJH 轴方向
    // 20261005 ZJH 超限判定量 = C + 按轴向取反的补偿（VA.cpp:34721-34750，S-OUT-05）
    const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);
    // 20261005 ZJH 超限：回 O + 原始补偿（K-21：不按轴向取反），R = 失败，不清拍照状态（S-CMD-02）
    if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
        const Pose poseOver = addTargetOffsetToDelta(m_lastOutputs.posePlatformMotion, vOff.dX, vOff.dY, TargetOffsetSign::Direct, sign);
        setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
        replyWithAxis(BvCmd::FACO, BvResultKind::Fail, poseAsAxis(poseOver));
        return;
    }
    const Pose poseSend = addTargetOffsetToDelta(m_lastOutputs.posePlatformMotion, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);   // 20261005 ZJH O'
    // 20261005 ZJH 一次对位精度（系统选项 OneAlignPrecision，S-CMD-03 / S-ITR-03）：未达标回「精度未达」码、偏差照写、不清拍照状态
    if (m_ws.options.bOneAlignPrecision && !isAlignPrecisionFinished(m_poseRawProduct, m_poseRawPlatform, m_prodCmd.precision)) {
        BvFrame frame;   // 20261005 ZJH MOVE_POS 帧（FACOAxisPos：偏差按 YXD 排）
        // 20261005 ZJH 编不出（整数化越界，D-013）：回失败
        if (!m_pLink->frameMovePos(poseAsAxis(poseSend), true, &frame)) {
            setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出 MOVE_POS"));
            replyResult(BvCmd::FACO, BvResultKind::Fail);
            return;
        }
        setError(AlignErrCode::Ok);   // 20261005 ZJH BV 只在状态栏写「对位成功需再移动」，不设错误码
        logProcess(QCoreApplication::translate("AlignEngine", "对位成功需再移动：一次对位精度未达"));
        replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {frame});   // 20261005 ZJH MOVE_POS → [30, RePlcSymbol]（合帧 [1,30,R]）→ 触发
        return;
    }
    setError(AlignErrCode::Ok);                                  // 20261005 ZJH 成功
    replyWithAxis(BvCmd::FACO, BvResultKind::Ok, poseAsAxis(poseSend));   // 20261005 ZJH 分体 MOVE_POS → [30,0] → 触发；合帧一帧
    consumeSnapState();                                          // 20261005 ZJH 消耗拍照状态（S-CMD-01 / S-CMD-09）
}

// ============================================================================
// 20261005 ZJH FALG（31/14）一次对位，回绝对位（03 §2.16、S-CMD-04、S-HSK-10）
// ============================================================================

void AlignEngine::cmdFalg(const BvCommand& cmd) {
    // 20261005 ZJH 入口先取一次 A_prev，失败回复写它（PLC 必须以 R 为准）。
    // 20261006 ZJH 评审 F4：照 BV 入口现算 GetAlignPlatformMovementResults（VA.cpp:55239-55240 → BAT:26581）——当前对象轴位 a0（最近一次
    // FOBJ 写进的）+ 工具里残留的平台偏差；不是「上一次对位存下的 A」。从没对过位时残留偏差为 0，于是 A_prev = a0 = 平台当前位
    //（原来带 (0,0,0)，PLC 不按 R 门控时会把平台开回原点）
    const Axis3 axisPrev = currentMovementAxis();
    BvAlignFamilyOptions fo;                                     // 20261005 ZJH 复用字段的解码选项
    fo.bMultiCalibExtension = (m_ws.nCalibExtensionNum > 0);     // 20261005 ZJH 多扩展
    fo.bAlignExProduct = m_ws.options.bAlignExProduct;           // 20261005 ZJH AlignExProduct
    fo.nPrevMultiTargetIndex = m_nMultiTargetIndex;              // 20261005 ZJH 多目标号沿用
    BvAlignFamilyParams fam;                                     // 20261005 ZJH 同 FACO
    bvDecodeAlignFamily(BvCmd::FALG, cmd.anP, fo, &fam);
    m_nExProductIndex = 0;                                       // 20261005 ZJH P1 无多扩展
    recomputeSucceedFlags(true, true);                           // 20261005 ZJH 按逐位置 OK 重算
    // 20261005 ZJH 预检（对象工具 → 相机 → 品种）
    if (!alignPrecheck(true)) {
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev);
        return;
    }
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, true, true);   // 20261005 ZJH 三个号（粘滞）
    // 20261005 ZJH 目标必须已拍好
    if (!m_bTargetSucceed) {
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev);
        return;
    }
    // 20261005 ZJH 对象必须已拍好
    if (!m_bObjectSucceed) {
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev);
        return;
    }
    // 20261005 ZJH 对位计算（失败带 A_prev：BV 的成员缓冲没被刷新——入口那一次现算的值）
    if (!runAlignment(0)) {
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, axisPrev);
        return;
    }
    m_nLastReportTimes = 1;                                   // 20261005 ZJH 过程信息次数记 1
    const Vec2 vOff = targetOffset();                         // 20261005 ZJH 目标补偿
    const AxisSign& sign = m_ws.platform.sign;                // 20261005 ZJH 轴方向
    // 20261005 ZJH 超限判定量 = C + 按轴向取反的补偿（VA.cpp:55552-55578）；超限回本次 A（不叠补偿）+ 失败
    const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::AxisSigned, sign);
    if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
        setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
        replyWithAxis(BvCmd::FALG, BvResultKind::Fail, m_lastOutputs.axisAbsolute);
        return;
    }
    Axis3 axisSend = m_lastOutputs.axisAbsolute;   // 20261005 ZJH 绝对目标 A
    // 20261005 ZJH 目标补偿开：AddLastTargetOffsetForAln（按轴向取反、XDPY 再翻 Y）
    if (m_prodCmd.bTargetOffsetEnable) {
        axisSend = addTargetOffsetToAbsolute(axisSend, vOff.dX, vOff.dY, sign, m_ws.platform.eType);
    }
    setError(AlignErrCode::Ok);                               // 20261005 ZJH 成功
    replyWithAxis(BvCmd::FALG, BvResultKind::Ok, axisSend);   // 20261005 ZJH B+64 写 A（按 YXD 排）→ [31,0] → 触发
    consumeSnapState();                                       // 20261005 ZJH 消耗拍照状态（规则同 FACO）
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
    loopAlignCommand(cmd, spec);
}

void AlignEngine::cmdFaac(const BvCommand& cmd) {
    LoopSpec spec;                                           // 20261005 ZJH FAAC：FOBC 候补拍对象，起始候补 P2−1
    spec.eCmd = BvCmd::FAAC;                                 // 20261005 ZJH 回复码 33
    spec.bCandidate = true;                                  // 20261005 ZJH 候补
    spec.nStartRaw = bvParamIndex(cmd.anP[1]);               // 20261005 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);         // 20261005 ZJH 规则 S
    spec.bAllowSendOffsetToPlc = true;                       // 20261005 ZJH 有「发 PLC」
    spec.bRecomputeTargetOk = false;                         // 20261005 ZJH 直接用「目标已拍好」旗（VA.cpp:6080）
    loopAlignCommand(cmd, spec);
}

void AlignEngine::cmdFxya(const BvCommand& cmd) {
    LoopSpec spec;                                           // 20261005 ZJH FXYA：FOBC 候补拍对象；目标补偿总是叠进运动量
    spec.eCmd = BvCmd::FXYA;                                 // 20261005 ZJH 回复码 37
    spec.bCandidate = true;                                  // 20261005 ZJH 候补
    spec.nStartRaw = bvParamIndex(cmd.anP[1]);               // 20261005 ZJH P2−1
    spec.start = bvDecodeCandidateStart(cmd.anP[1]);         // 20261005 ZJH 规则 S
    spec.bAllowSendOffsetToPlc = false;                      // 20261005 ZJH 没有「发 PLC」选项（03 §2.20）
    spec.bRecomputeTargetOk = false;                         // 20261005 ZJH 直接用旗
    loopAlignCommand(cmd, spec);
}

void AlignEngine::loopAlignCommand(const BvCommand& cmd, const LoopSpec& spec) {
    const BvCmd eCmd = spec.eCmd;   // 20261005 ZJH 指令
    m_bAutoAlign = true;            // 20261005 ZJH 分发器置「自动对位中」（VA.cpp:3318 / 3577 / 3747），顶层指令结束统一复位（D-035）
    BvAlignFamilyOptions fo;                                     // 20261005 ZJH 复用字段的解码选项
    fo.bMultiCalibExtension = (m_ws.nCalibExtensionNum > 0);     // 20261005 ZJH 多扩展
    fo.bAlignExProduct = m_ws.options.bAlignExProduct;           // 20261005 ZJH AlignExProduct
    fo.nPrevMultiTargetIndex = m_nMultiTargetIndex;              // 20261005 ZJH 多目标号沿用
    BvAlignFamilyParams fam;                                     // 20261005 ZJH 03 §1.3.5（FAAC / FXYA 后移一位、下料缺省 −1）
    bvDecodeAlignFamily(eCmd, cmd.anP, fo, &fam);
    m_nExProductIndex = 0;                                       // 20261005 ZJH P1 无多扩展
    // 20261005 ZJH FAAL：按逐位置 OK 重算「目标已拍好」（FAAC / FXYA 直接用旗）
    if (spec.bRecomputeTargetOk) {
        recomputeSucceedFlags(true, false);
    }
    // 20261005 ZJH 预检（品种 → 相机 → 对象工具）
    if (!alignPrecheck(false)) {
        replyResult(eCmd, BvResultKind::Fail);
        return;
    }
    // 20261005 ZJH 补偿号：FAAL / FAAC 三个都设，FXYA 只设对位补偿号（下料与目标固定号被丢弃，03 §2.20）
    applyOffsetIndices(fam.nOffsetIndex, fam.nBenchOffsetIndex, fam.nTarFixOffsetIndex, fam.bBenchAndTarFixUsed, fam.bBenchAndTarFixUsed);
    // 20261005 ZJH 目标来源 0：目标必须已拍好（FAAL / FAAC / FXYA 不拍目标）
    if (!m_bTargetSucceed) {
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        replyResult(eCmd, BvResultKind::Fail);
        return;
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
        setError(AlignErrCode::SetAlignerMaxTimeFail, {}, QCoreApplication::translate("AlignEngine", "最多对位次数 %1 小于 0").arg(nMax));
        replyResult(eCmd, BvResultKind::Fail);
        return;
    }
    const Vec2 vOff = targetOffset();                     // 20261005 ZJH 目标补偿（关 = 0）
    const AxisSign& sign = m_ws.platform.sign;            // 20261005 ZJH 轴方向
    const std::vector<int> vecObjPos = objectPositions(); // 20261005 ZJH 拍对象的位置：分离取前半（虚拟模式归 P2），否则全部
    // 20261005 ZJH for i = 0 … M（共 M+1 轮，04 §6.3）
    for (int i = 0; i <= nMax; ++i) {
        m_nAlignTime = i + 1;          // 20261005 ZJH 第几次拍对象（取轴位、对象延时、落盘规则都看它）
        m_nLastAlignTime = i + 1;      // 20261005 ZJH 显示用
        // 20261005 ZJH 分离：先把对象数组后半填成 (0,0,0)+OK（SetDefaultObjectSearchMarkPos）
        if (m_ws.bTargetObjectSeparate) {
            setDefaultObjectSlots();
        }
        // 20261005 ZJH ① 拍对象（内部调用不回复，S-SNP-09）；失败回本指令失败
        if (!snapObjectsInternal(vecObjPos, spec)) {
            replyResult(eCmd, BvResultKind::Fail);
            return;
        }
        // 20261005 ZJH ② 对位计算（居中基准归 P2）
        if (!runAlignment(i)) {
            replyResult(eCmd, BvResultKind::Fail);
            return;
        }
        IterateDecision dec;   // 20261005 ZJH 本轮决策（S-ITR-01…05）
        // 20261005 ZJH 决策（参数已校验，不会失败；兜底按失败回）
        if (decideIterateRound(cfg, i, m_poseRawProduct, m_poseRawPlatform, &dec) != AlignStatus::Ok) {
            setError(AlignErrCode::AlignDeviationFailed, {}, QCoreApplication::translate("AlignEngine", "迭代决策失败"));
            replyResult(eCmd, BvResultKind::Fail);
            return;
        }
        m_nLastReportTimes = dec.nReportTimes;   // 20261005 ZJH 过程信息的次数（结束时 = i，其余 = i+1）
        const Axis3 axisAbs = m_lastOutputs.axisAbsolute;   // 20261005 ZJH 本轮的绝对目标 A（不含补偿）
        // 20261005 ZJH ③ 超限判定（S-MV-05 / R-005：在下发 MMVA 之前）：判 C（+ 原始补偿，直接相加），超限报 7002、不动、回失败
        if (dec.bCheckOverRun) {
            Pose poseCheck = m_lastOutputs.posePlatformDisplay;   // 20261005 ZJH C
            // 20261005 ZJH 一次对位 / 末步补偿 / 补偿发 PLC 时判 C + 补偿
            if (dec.bOverRunAddsTargetOffset) {
                poseCheck = addTargetOffsetToDelta(poseCheck, vOff.dX, vOff.dY, TargetOffsetSign::Direct, sign);
            }
            // 20261005 ZJH 超限
            if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
                setError(AlignErrCode::PlatformMoveOverFlow, {},
                         QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位，不下发").arg(poseText(poseCheck)));
                replyResult(eCmd, BvResultKind::Fail);
                return;
            }
        }
        // 20261005 ZJH ④ 下发并等到位（S-MV-04：XYD 发绝对目标）；到位后视觉记下当前平台位（S-MV-07）
        if (dec.bMove) {
            Axis3 axisMove = axisAbs;   // 20261005 ZJH 下发量
            // 20261005 ZJH 补偿叠进运动量（不发 PLC 的一次对位 / 末步「残差 + 补偿」；FXYA 总是）
            if (dec.bMoveAddsTargetOffset) {
                axisMove = addTargetOffsetToAbsolute(axisMove, vOff.dX, vOff.dY, sign, m_ws.platform.eType);
            }
            // 20261005 ZJH 驱动失败（下发失败 / PLC 判失败 / 超时 / 停止）：回失败（停止中 replyAllowed 不回）
            if (!driveMmva(axisMove)) {
                replyResult(eCmd, BvResultKind::Fail);
                return;
            }
            const int nBase = absoluteBaseAxisIndex(AbsoluteBaseRule{m_ws.bTargetObjectSeparate}, positionNum());   // 20261005 ZJH 对象拍照轴位里的 a0
            const Axis3 axisObjSnap = (nBase >= 0 && nBase < m_vecObjectAxisAlign.size()) ? m_vecObjectAxisAlign[nBase] : Axis3();   // 20261005 ZJH XYPD 的 D 用它
            m_axisCurPlatform = currentAxisAfterMove(axisMove, axisObjSnap, m_ws.platform.eType);   // 20261005 ZJH 当前平台位
            m_bHasCurPlatform = true;                                                              // 20261005 ZJH 有效
            publishStatus();                                                                       // 20261005 ZJH 走一步刷一次快照（长闭环里界面能看到进度）
        }
        // 20261005 ZJH ⑤ 回复（结束、一次对位、M=0 的循环外）
        if (dec.bReply) {
            // 20261005 ZJH 成功
            if (dec.bReplySuccess) {
                std::vector<BvFrame> vecPre;   // 20261005 ZJH 数据块（Bench 区归 P2）
                // 20261005 ZJH 目标补偿「发 PLC」：补偿后的绝对位随成功回复写 B+72（S-ITR-05、PackPlcWriteDrivePlatformMoveToAbsPosBackup，按 YXD 排）
                if (dec.bReplyWithBackupAbs) {
                    const Axis3 axisBk = addTargetOffsetToAbsolute(axisAbs, vOff.dX, vOff.dY, sign, m_ws.platform.eType);   // 20261005 ZJH A + 补偿
                    BvFrame frame;   // 20261005 ZJH 备份区帧
                    // 20261005 ZJH 编不出（D-013）：回失败
                    if (!m_pLink->frameBackup(axisBk, true, &frame)) {
                        setError(AlignErrCode::CommProRegPackErr, {}, QCoreApplication::translate("AlignEngine", "数据超出整数化范围，编不出备份区"));
                        replyResult(eCmd, BvResultKind::Fail);
                        return;
                    }
                    vecPre.push_back(frame);   // 20261005 ZJH B+72
                }
                setError(AlignErrCode::Ok);                         // 20261005 ZJH 成功
                logProcess(QCoreApplication::translate("AlignEngine", "对位成功，次数 %1").arg(dec.nReportTimes));
                replyResult(eCmd, BvResultKind::Ok, vecPre);        // 20261005 ZJH [B+72] → [码, 0] → 触发（合帧 [1, 码, 0]）
            } else {
                // 20261005 ZJH 次数用尽仍不达标：eMulAlignNumOver（FXYA 在 BV 里不记这个码，Quartz 统一记，只影响状态栏）
                setError(AlignErrCode::MulAlignNumOver, {}, QCoreApplication::translate("AlignEngine", "%1 次内未达到对位精度").arg(nMax));
                replyResult(eCmd, BvResultKind::Fail);
            }
            return;   // 20261005 ZJH 本条结束（不清拍照状态，03 §3.2 第 2 条）
        }
    }
    // 20261005 ZJH 走不到：M ≥ 1 时第 M 轮必结束，M = 0 时第 0 轮必回复；兜底回失败
    setError(AlignErrCode::AlignDeviationFailed, {}, QCoreApplication::translate("AlignEngine", "闭环对位没有结束"));
    replyResult(eCmd, BvResultKind::Fail);
}

// ============================================================================
// 20261005 ZJH 拍完即对位（S-REG-07；VA.cpp:43603-43764 → FACOAfterSearch 33433-34095）
// ============================================================================

bool AlignEngine::executeAlignAfterSearch(BvCmd eCmd, const BvAlignAfterSearch& aas) {
    recomputeSucceedFlags(true, true);   // 20261005 ZJH m_bObject/TargetMarkSearchSucceed = IsAllMarkImagePosOK()
    // 20261005 ZJH 补偿号（X-23 / QU-05）：BV 的实参错位让补偿号与下料补偿号都传 −1（D-011 规则下缺省拒收 → 沿用粘滞号），目标固定号传 0；
    // 修正开关打开时按意图用 P4 / P5 解出的号
    const int nIndex = m_opts.bAlignAfterSearchUseOffsetIndex ? aas.nOffsetIndex : -1;   // 20261005 ZJH 用哪个号
    applyOffsetIndices(nIndex, nIndex, 0, true, true);
    m_nExProductIndex = 0;   // 20261005 ZJH 扩展号 = 补偿号（越界钳 0；P1 无多扩展，恒 0）
    bool bOk = true;         // 20261005 ZJH 结果
    // 20261005 ZJH 目标必须已拍好
    if (!m_bTargetSucceed) {
        setError(AlignErrCode::TargetSearchErr, {}, QCoreApplication::translate("AlignEngine", "请先保证目标搜索成功"));
        bOk = false;
    } else if (!m_bObjectSucceed) {
        // 20261005 ZJH 对象必须已拍好
        setError(AlignErrCode::ObjectSearchErr, {}, QCoreApplication::translate("AlignEngine", "请确认对象搜索成功"));
        bOk = false;
    } else if (!runAlignment(0)) {
        bOk = false;   // 20261005 ZJH 对位计算失败（错误码已记）
    } else {
        m_nLastReportTimes = 1;                    // 20261005 ZJH 次数记 1
        const Vec2 vOff = targetOffset();          // 20261005 ZJH 目标补偿（直接相加，K-22）
        const Pose poseCheck = addTargetOffsetToDelta(m_lastOutputs.posePlatformDisplay, vOff.dX, vOff.dY, TargetOffsetSign::Direct, m_ws.platform.sign);
        // 20261005 ZJH 超限：失败（带的轴位照样是本次算出的量）
        if (isAxisMoveOverRun(poseCheck, m_ws.options.moveLimit)) {
            setError(AlignErrCode::PlatformMoveOverFlow, {}, QCoreApplication::translate("AlignEngine", "平台偏差 %1 超出防撞限位").arg(poseText(poseCheck)));
            bOk = false;
        }
    }
    // 20261005 ZJH 回的轴位：绝对（1..99）= A，相对（>100）= O；都**不含**目标补偿（BV 叠完补偿后又重新取了一次 A，成员缓冲被刷新，照抄）。
    // 失败时同样带轴（S-HSK-10）：本次没算出来就带上一次对位的量（没对过为 0，差异登记）
    Axis3 axisReply;   // 20261005 ZJH 带的轴位
    if (m_bHasOutputs) {
        axisReply = (aas.eType == BvAlignAfterSearchType::Relative) ? poseAsAxis(m_lastOutputs.posePlatformMotion) : m_lastOutputs.axisAbsolute;
    }
    // 20261005 ZJH 成功清掉途中记下的错误
    if (bOk) {
        setError(AlignErrCode::Ok);
    }
    replyWithAxis(eCmd, bOk ? BvResultKind::Ok : BvResultKind::Fail, axisReply);   // 20261005 ZJH 分体 MOVE_POS → [码,R] → 触发；合帧一帧（FOBJ 少 1，X-28）
    return bOk;   // 20261005 ZJH 返回值赋给「已拍好」旗（不清拍照状态）
}

}  // namespace quartz::align
