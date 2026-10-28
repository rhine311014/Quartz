#pragma once
// 20261011 ZJH Q2a-T5 装配标定的纯函数（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.2、§4.3、
// 裁定 Q2a-4 / Q2a-5）。走位序列、九点求解、φ、求精、评价都在这里；拍照、动平台归「标定走位」节点（AsmToolsCalib）。
// 数学全部复用对位库（AlignCalib / AlignHomography），本文件只做装配侧的编排与口径：
//   · φ = H 左上 2×2 极分解 R·S 的旋转角（BV 九点标定恒 0；装配的单点求解要它）。H 带镜像（行列式 < 0）时报出来，
//     像素 → 世界那一步把图里的角度取反再加 φ（AsmPipeline::asmPixelToWorld）；
//   · 逐点残差 = 九宫格 9 个点上 ‖H(Δu_k) − 步长_k‖（mm）——H 拟合得好不好；最大残差是它的最大值；
//   · 只标「对象」用途（平台带着走的 Mark）：每台有对象位置的相机取它点号最小的对象位置拍；没有对象位置的相机标不了（Q9 / Q10 另有办法）
//     （20261014 ZJH Q10b 更正：Q9b 加了标定点、Q10b 随动相机看世界里固定的 Mark——见下面两条）
//     20261012 ZJH Q9b-T2：有标定点（平台 / 机械手带进视野的 Mark）先用标定点，其次对象位置；结果按相机的生产用途存（asmCalibSaveRoles）
//     20261014 ZJH Q10b-T4（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §2、裁定 Q10b-R3–R6）：随动相机看世界里固定的 Mark——
//     标定点 > 目标 > 料；随 XY 的 D± 另拍随平台走的 Mark（点号最小的对象位置）。求解一律读回口径，先把读回运动换成「等效固定相机」的走位，不求精
#include "AlignCalib.h"      // align::CalibParam / CalibEvaluation / generateCalibMovePositions …
#include "AlignTypes.h"      // align::Homography / CalibInfo / Axis3 / Vec2 / PlatformParam
#include "AsmCalibStore.h"   // AsmCalibExtra
#include "AsmTypes.h"        // AsmErr
#include "AssemblyDef.h"     // AsmPosition
#include <QHash>     // 20261026 ZJH P2-f2b：相机 → 标定指纹
#include <QString>
#include <QVector>
#include <functional>   // 20261023 ZJH P2-f1 std::function：问位置的 Mark 训没训
#include <vector>

namespace quartz::assembly {

// 20261026 ZJH P2-f2b（设计 docs/superpowers/specs/2026-10-26-quartz-p2f2-calib-first-design.md 裁定 P2f2-5）：一台相机的标定指纹——
// 相机名 | 安装方式 | 平台段（构型、轴向、UVW 连接点、机械手基座…，即装配定义 JSON 的 platform）| 标定方式，取 MD5 前 16 位。
// 配方、品种、产品 Mark 都不进（换配方 / 重训产品 Mark 不作废标定）
QString asmCalibFingerprint(const AssemblyDef& def, const QString& strCamera);
// 20261026 ZJH 位置表里每台相机的指纹（相机 → 指纹）
QHash<QString, QString> asmCalibFingerprints(const AssemblyDef& def);

// 20261011 ZJH φ 与镜像
struct AsmPhi {
    double dDeg = 0.0;       // φ（度）
    bool   bMirror = false;  // H 带镜像（左上 2×2 行列式 < 0）
};
// 20261011 ZJH 由 H 求 φ：左上 2×2 = R·S（极分解，S 对称正定），φ = atan2(R10, R00)。
// 不镜像：φ = atan2(c − b, a + d)；镜像：R 是反射，φ = atan2(b + c, a − d)。非有限、行列式≈0 返回 false
bool asmPhiFromH(const align::Homography& h, AsmPhi* pOut);
// 20261011 ZJH 这份标定的 H 带不带镜像（行列式 < 0；像素 → 世界据此给图里的角度取反）
bool asmCalibMirrored(const align::CalibInfo& info);

// 20261011 ZJH 标定走位的设置（「标定走位」节点参数）
struct AsmCalibWalkSettings {
    double dStepX = 0.2;       // X 步长（mm）
    double dStepY = 0.2;       // Y 步长（mm）
    double dStepD = 0.5;       // D 步长（度）
    double dRefineDeg = 0.5;   // 求精角（度，(0, 180)）
    int    nRefineTimes = 0;   // 求精次数（0 = 不求精）
    int    nSettleMs = 100;    // 每步到位后等多久再拍（ms）
    int    nCaptureMs = 3000;  // 拍照超时（ms）
    int    nMoveMs = 10000;    // 到位超时（ms）
};
// 20261011 ZJH 设置 → 对位库的标定参数（步长、求精角、求精次数）
align::CalibParam asmCalibParamOf(const AsmCalibWalkSettings& s);

// 20261012 ZJH Q9b-T1 拟合用的轴位（「标定求解」参数 fitAxes；设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.3、裁定 Q9b-R6）
enum class AsmCalibFit : int {
    Auto = 0,       // 自动：机械手平台用读回，别的用命令
    Command = 1,    // 命令步长（BV 口径：拟合用未带符号的走位步长）
    Measured = 2,   // 读回轴位（每步拍照前读回的轴位；机械手重复性 ±10–20 µm 不混进 H）
};
// 20261012 ZJH 参数值 + 平台构型 → 实际口径：1 / 2 照选；0 与越界值按自动（机械手读回，别的命令）
AsmCalibFit asmCalibFitResolve(int nParam, const align::StageParam& stage);
// 20261012 ZJH 口径的显示（「自动」「命令步长」「读回轴位」）
QString asmCalibFitText(AsmCalibFit eFit);
// 20261012 ZJH 求解用的拟合口径与逻辑平台（读回位移 = s⊙(a_k − a_0) 要轴向；D 轴直线驱动的读数是行程，不能用读回）
struct AsmCalibFitOpt {
    AsmCalibFit          eFit = AsmCalibFit::Command;   // 只取命令 / 读回（自动先经 asmCalibFitResolve 定下；传了自动按命令）
    align::PlatformParam plat;                          // 逻辑平台（轴向、D 驱动方式）
};

// 20261011 ZJH 一台相机要用哪个对象位置标（点号最小的那个）
struct AsmCalibTarget {
    QString     strCamera;   // 相机
    AsmPosition pos;         // 用来拍的对象位置（20261014 ZJH Q10b-T4 随动相机：世界里固定的 Mark——标定点 / 目标 / 料）
    // 20261014 ZJH Q10b-T4 随 XY 的相机：D± 两步拍的随平台走的 Mark（点号最小的对象位置）——它不随转角，世界里固定的 Mark 转 D 时在图里不动
    bool        bHasD = false;
    AsmPosition posD;
};
// 20261011 ZJH 按拍照位置表分组：每台相机一项（按相机在表里第一次出现的顺序）。有相机没有对象位置时报配置错并点名；表空也报
// 20261012 ZJH Q9b-T2：有标定点用标定点（优先），其次点号最小的对象位置；都没有报配置错并说加标定点
AsmErr asmCalibTargets(const AssemblyDef& def, QVector<AsmCalibTarget>* pOut, QString* pWhy);
// 20261012 ZJH Q9b-T4 标定走位的一组（设计 §1.2）：基准位相同的相机一次并行拍；共用组的基准 = 走位前的当前位姿
struct AsmCalibGroup {
    bool                    bOwnBase = false;   // 设了单独基准位（false = 共用走位前的当前位姿）
    align::Axis3            axisBase;           // 单独基准位（bOwnBase 时有效）
    QVector<AsmCalibTarget> vecTargets;         // 这一组的相机（位置表顺序）
};
// 20261012 ZJH Q9b-T4 按标定基准位分组：标定来源同 asmCalibTargets；共用组在前，设了基准位的按位置表顺序，
// 基准位相同（XY 差 < 1 µm、θ 差 < 0.001°）的并成一组。asmCalibTargets 报错时原样报
AsmErr asmCalibGroups(const AssemblyDef& def, QVector<AsmCalibGroup>* pOut, QString* pWhy);
// 20261013 ZJH Q9b 评审 B-M2：标定基准位跟着标定来源走——同一台相机别的位置上挂着的基准位搬到它标定用的那个位置上（标定点优先，其次点号最小的对象位置），
// 别处清掉；标不了的相机不动。改表（applyPositionTable）时调：加了 / 删了标定点之后不留看不见、不起作用的基准位
void asmCalibBaseFollowSource(AssemblyDef* pDef);
// 20261014 ZJH Q10b-T6 一台相机标定来源在位置表里的下标（-1 = 没有；规则同 asmCalibTargets：固定 标定点 > 对象；随动 标定点 > 目标 > 料）
int asmCalibSourceIndex(const AssemblyDef& def, const QString& strCamera);
// 20261014 ZJH Q10b-T6 随 XY 的相机 D± 的来源：点号最小的对象位置（-1 = 没有）
int asmCalibSourceDIndex(const AssemblyDef& def, const QString& strCamera);
// 20261023 ZJH P2-f1 标定开始门的 Mark 一关（设计 docs/superpowers/specs/2026-10-22-quartz-p2-zero-commission-design.md §3 P2-f1）：
// 标定走位拍的是每台相机标定来源位置的 Mark（随 XY 另拍 D± 来源），没训过就拍不到、整次标定作废（AsmToolsCalib 拍照失败）。
// 按标定的同一套来源规则逐台问 fnTrained，交回没训过的来源位置（相机按表里第一次出现的顺序）；
// 没有来源的相机不在里面（标得了标不了是门的另一关、走位按 asmCalibTargets 报）；fnTrained 为空 = 不核，交回空
QVector<AsmPosition> asmCalibUntrainedSources(const AssemblyDef& def, const std::function<bool(const AsmPosition&)>& fnTrained);
// 20261012 ZJH Q9b-T2 这个位置换平台坐标用哪份标定：标定点不单独存——这台相机有对象位置用对象那份，否则目标那份；目标 / 对象原样
AsmRole asmCalibRoleOf(const AssemblyDef& def, const AsmPosition& pos);
// 20261012 ZJH Q9b-T2 存标定时这台相机写哪几份（按生产用途，先对象后目标）：有对象位置写对象；有目标位置时——没有对象位置（只拍目标）
// 或「目标沿用对象」开着——再写目标。两种位置都没有给空
QVector<AsmRole> asmCalibSaveRoles(const AssemblyDef& def, const QString& strCamera, bool bTargetFollowsObject);

// 20261011 ZJH 一台相机的走位记录（「标定走位」写、「标定求解」读）
struct AsmCalibCamWalk {
    QString                               strCamera;     // 相机
    QString                               strPosition;   // 用哪个位置拍的（20261012 ZJH Q9b-T2 标定点优先，其次对象位置）
    align::Axis3                          axisBase;      // 20261012 ZJH Q9b-T1 / T4 这台相机那一组的基准轴位 Q（命令口径的 Q：共用组 = 走位前读的当前位姿；单独基准位的组 = 它的基准位）
    std::vector<align::Vec2>              vecImg;        // 12 个走位像点
    std::vector<align::Axis3>             vecAxes;       // 12 个走位轴位（拍照时读回的）
    std::vector<std::vector<align::Vec2>> vecRefine;     // 每次求精 3 个像点（+θ、−θ、基准）
    std::vector<std::vector<align::Axis3>> vecRefineAxes;   // 20261012 ZJH Q9b-T1 每次求精 3 步拍照时读回的轴位（读回口径的求精用）
    int                                   nImageW = 0;   // 图宽（评价算视野用；0 = 不知道）
    int                                   nImageH = 0;   // 图高
    AsmMount                              eMount = AsmMount::Fixed;   // 20261014 ZJH Q10b-T4 这台相机的安装方式（求解按它换等效走位，存标定带它）
    bool                                  bStartD = false;            // 20261014 ZJH Q10b-T4 随 XY：基准位另拍到了随平台走的 Mark
    align::Vec2                           vStartImgD;                 // 20261014 ZJH Q10b-T4 它在基准位的像（D± 两步的起点）
};
// 20261011 ZJH 一次走位（本轮上下文里交给「标定求解」）
struct AsmCalibWalk {
    align::Axis3             axisBase;   // 基准轴位 Q（走位前的当前轴位；20261012 ZJH Q9b-T4 = 共用组的基准，走完回到这里。每台相机的 Q 看 AsmCalibCamWalk::axisBase）
    AsmCalibWalkSettings     settings;   // 用的设置
    QVector<AsmCalibCamWalk> vecCams;    // 各相机
};

// 20261011 ZJH 12 个走位轴位（基准 = 当前轴位；九点 + 正反转 + 回基准）。平台不是 XYD、直线驱动越界等报配置错
AsmErr asmCalibWalkPlan(const align::Axis3& axisBase, const AsmCalibWalkSettings& s, const align::PlatformParam& plat,
                        std::vector<align::Axis3>* pOut, QString* pWhy);
// 20261011 ZJH 一次求精的 3 个轴位（按当前 B 估计让 Mark 绕旋转中心转 ±θr 时留在视野里，最后回基准）
AsmErr asmCalibRefinePlan(const align::Axis3& axisBase, const align::Vec2& vBench, const AsmCalibWalkSettings& s,
                          const align::PlatformParam& plat, std::vector<align::Axis3>* pOut, QString* pWhy);

// 20261011 ZJH 一台相机的求解结果
struct AsmCalibCamResult {
    QString                strCamera;          // 相机
    align::CalibInfo       info;               // H / B / m / Q / φ / 有效 / 走位像点 / 求精增量
    AsmCalibExtra          extra;              // 走位轴位、逐点残差、最大残差、时刻、来源位置
    align::CalibEvaluation eval;               // 评价表（只提示，不拦）
    bool                   bEvalOk = false;    // 评价全 OK
    bool                   bMirror = false;    // H 带镜像
    AsmCalibFit            eFit = AsmCalibFit::Command;   // 20261012 ZJH Q9b-T1 实际用的拟合口径（命令 / 读回）
};
// 20261011 ZJH 一台相机的九点求解：calibrateNinePoint → φ → 逐次求精 → 评价 → 逐点残差。
// 只用到前 nRefineUsed 次求精（走位节点的 B 估计也是这样一次次滚出来的；-1 = 全部）。eDof = H 自由度；nTsMs = 标定时刻
// 20261012 ZJH Q9b-T1：基准轴位取 walk.axisBase（每台相机自己的）；fit = 拟合口径——读回口径用 walk.vecAxes 的读回位移、转角与平移残量
// （calibrateNinePointMeasured，Q = 第 0 步读回），求精一步一解（裁定 Q9b-R9），逐点残差按读回位移算
// 20261014 ZJH Q10b-T4：随动相机（walk.eMount 不是固定）不看 fit，一律读回口径——读回运动先经 followEquivalentWalk 换成等效走位，
// 随 XY 再带 D± 起点像点；不求精（求精的走位按 Mark 随平台走写）；结果的附带信息记安装方式
AsmErr asmSolveCalibCam(const AsmCalibCamWalk& walk, const AsmCalibWalkSettings& s, align::HomographyDof eDof, qint64 nTsMs,
                        AsmCalibCamResult* pOut, QString* pWhy, int nRefineUsed = -1, const AsmCalibFitOpt& fit = AsmCalibFitOpt());

}   // namespace quartz::assembly
