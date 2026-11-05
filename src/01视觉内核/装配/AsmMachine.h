#pragma once
// ============================================================================
// 20261012 ZJH Q8 机台示意的几何（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.1）。
//
// 机台系（CONTEXT.md「机台系」）= 逻辑平台在零位（逻辑轴位全 0）时的平台坐标：原点 = 零位时的旋转中心，X 右、Y 下、mm。
// 相机固定时它就是世界坐标平移一个常量：平台走到哪，视野与目标 Mark 都不漂。
// 换算：像点 u 在拍照轴位 a 时的平台坐标 P(a) = B − s⊙(a − Q) + H(u − m)（相对「轴位 a 时的旋转中心」），旋转中心在机台系里在 s⊙a，
// 所以机台系位置 = P(a) + s⊙a = B + s⊙Q + H(u − m)，与 a 无关——等于按 axisCur = 0 调 align::imageToPlatform。
// 20261014 ZJH Q10b（裁定 Q10b-R9）：随动 / 眼在手上的相机与 a 有关——Mark 按它自己的拍照轴位换（P(a) + s⊙a），视野按这台相机最近一次拍照时的轴位画，
// 平台一动随动相机的视野就跟着跳；还没拍过按零位画并在说明里点名。
//
// 本文件只做数：输入装配定义、标定库、引擎变量、工件外形，输出机台系里的点与线（视野四角、Mark、基线、旋转中心、运控平台、
// 机械手范围、工件外形）与「缺了什么」的说明。只用 Qt Core 与对位数学，不碰 HALCON、不碰界面（09 层按它画）。
// ============================================================================
#include "AlignStage.h"   // align::StageKind：运控平台构型
#include "AlignTypes.h"   // align::Vec2 / Axis3 / CalibInfo
#include "AsmTypes.h"     // AsmRole：目标 / 对象
#include "AssemblyDef.h"  // 20261012 ZJH T5 AsmMachineDef：示意带回算它时的机台设置

#include <QString>
#include <QStringList>
#include <QVector>
#include <array>

namespace quartz::assembly {

struct AsmVarsData;
struct AsmDxfShape;
class AsmCalibStore;

// 20261012 ZJH 一台相机一份标定的视野（机台系 mm）
struct AsmMachineFov {
    QString                    strCamera;                   // 20261012 ZJH 相机名
    AsmRole                    eRole = AsmRole::Object;     // 20261012 ZJH 用的哪一份标定（对象；只有目标那份、或目标那份与对象不同时为目标）
    bool                       bHasSize = false;            // 20261012 ZJH 标定里有图幅（假 = 四角没算，中心取基准点）
    std::array<align::Vec2, 4> arrCorner{};                 // 20261012 ZJH 四角：图像左上 → 右上 → 右下 → 左下（像素外沿，HALCON 口径）
    align::Vec2                vCenter;                     // 20261012 ZJH 视野中心（四角平均；没图幅 = 基准点）
    align::Vec2                vBench;                      // 20261012 ZJH 基准 Mark（标定的 m 点）
    QStringList                lstPositions;                // 20261012 ZJH 用这台相机这一份标定的位置名（位置表顺序）

    bool operator==(const AsmMachineFov&) const = default;   // 20261012 ZJH Q8 评审 B 次要 3：逐字段相等（编译器生成，加字段不漏比）
};

// 20261012 ZJH 一个 Mark（机台系）
struct AsmMachineMark {
    AsmRole     eRole = AsmRole::Target;   // 20261012 ZJH 目标 / 对象
    int         nPoint = 1;                // 20261012 ZJH 点号
    align::Vec2 vPos;                      // 20261012 ZJH 位置（mm）
    double      dDeg = 0.0;                // 20261012 ZJH 角度（度，平台口径：顺时针为正）
    QString     strPosition;               // 20261012 ZJH 拍照位置名

    bool operator==(const AsmMachineMark&) const = default;   // 20261012 ZJH Q8 评审 B 次要 3：逐字段相等
};

// 20261012 ZJH 一条基线：同用途的两个 Mark 相连
struct AsmMachineBaseline {
    AsmRole     eRole = AsmRole::Target;   // 20261012 ZJH 目标 / 对象
    int         nFrom = 0;                 // 20261012 ZJH 起点点号
    int         nTo = 0;                   // 20261012 ZJH 终点点号
    align::Vec2 vA;                        // 20261012 ZJH 起点位置
    align::Vec2 vB;                        // 20261012 ZJH 终点位置
    double      dLengthMm = 0.0;           // 20261012 ZJH 长度（mm）

    bool operator==(const AsmMachineBaseline&) const = default;   // 20261012 ZJH Q8 评审 B 次要 3：逐字段相等
};

// 20261012 ZJH 运控平台的一根轴（零位）
struct AsmMachineAxis {
    QString     strName;        // 20261012 ZJH 轴名（数据，不译）
    align::Vec2 vAt;            // 20261012 ZJH 画在哪（XYθ / θXY：原点；UVW：连接点）
    align::Vec2 vDir;           // 20261012 ZJH 正向（单位向量；角度轴为零向量）
    bool        bAngle = false;  // 20261012 ZJH 角度轴（画转向弧）
    int         nSign = 1;      // 20261012 ZJH 角度轴的转向：+1 = 正向顺时针，−1 = 逆时针

    bool operator==(const AsmMachineAxis&) const = default;   // 20261012 ZJH Q8 评审 B 次要 3：逐字段相等
};

// 20261012 ZJH 一个装配工位的机台示意
struct AsmMachineScene {
    QVector<AsmMachineFov>        vecFov;                          // 20261012 ZJH 相机视野
    QVector<AsmMachineMark>       vecMarks;                        // 20261012 ZJH Mark（目标在前、对象在后，各按点号升序）
    QVector<AsmMachineBaseline>   vecBaselines;                    // 20261012 ZJH 基线（目标在前）
    bool                          bHasRotNow = false;              // 20261012 ZJH 最近一次拍照的轴位不在零位（另画一个旋转中心）
    align::Vec2                   vRotNow;                         // 20261012 ZJH 那时的旋转中心（零位的恒为原点）
    align::StageKind              eStage = align::StageKind::Xyd;  // 20261012 ZJH 运控平台构型
    QVector<AsmMachineAxis>       vecAxes;                         // 20261012 ZJH 运控平台的轴
    QVector<align::Vec2>          vecTable;                        // 20261012 ZJH UVW 台面框四角（不是 UVW 为空）
    bool                          bRobot = false;                  // 20261012 ZJH 画机械手工作范围
    align::Vec2                   vRobot;                          // 20261012 ZJH 机械手基座
    double                        dRobotRMin = 0.0;                // 20261012 ZJH 内半径（mm；Q8 评审 B-I3：是半径不是直径）
    double                        dRobotRMax = 0.0;                // 20261012 ZJH 外半径（mm）
    QVector<QVector<align::Vec2>> vecOutline;                      // 20261012 ZJH 工件外形折线（机台系）
    QStringList                   lstNotes;                        // 20261012 ZJH 说明：缺了什么（逐条点名）
    AsmMachineDef                 machine;                         // 20261012 ZJH T5 算这份示意时的机台设置（界面设置栏据此回填）

    // 20261012 ZJH Q8 评审 B 次要 3：逐字段相等（视图「没变不重画」用；原先手写逐项比较，漏比一项就不重画且没有用例护着）
    bool operator==(const AsmMachineScene&) const = default;
};

// 20261012 ZJH 算示意要的输入（指针可空：没有就不画那一类，说明里写清）
struct AsmMachineInput {
    const AssemblyDef*   pDef = nullptr;     // 20261012 ZJH 装配定义（必给；空 = 只出一条说明）
    const AsmCalibStore* pCalib = nullptr;   // 20261012 ZJH 标定库（空 = 没有标定）
    const AsmVarsData*   pVars = nullptr;    // 20261012 ZJH 引擎变量（空 = 没拍过）
    const AsmDxfShape*   pDxf = nullptr;     // 20261012 ZJH 工件外形（空 = 没导入或读不出）
    QString              strDxfErr;          // 20261012 ZJH 工件外形读不出的原因（非空时写进说明）
};

// 20261012 ZJH 算一个装配工位的机台示意（纯函数）
AsmMachineScene asmMachineScene(const AsmMachineInput& in);

// 20261012 ZJH 示意里全部要画的东西的包围盒（适配视图用）；什么都没有返回 false、不写输出
bool asmMachineBounds(const AsmMachineScene& scene, align::Vec2* pMin, align::Vec2* pMax);

// 20261012 ZJH 目标 Mark 的质心（「跟随目标 Mark 质心」时工件外形的锚点；Q8 评审 B 次要 9：机台页取消跟随时用它预填 X / Y，外形不跳）。
// 没有目标 Mark 返回 false、不写输出
bool asmMachineTargetCentroid(const AsmMachineScene& scene, align::Vec2* pOut);

}   // namespace quartz::assembly
