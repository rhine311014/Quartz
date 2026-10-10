#pragma once
// 20261010 ZJH Q1 装配工位定义（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.1）。
// 装配工位就是一个普通工位：定义存在 StationDef::extra["assembly"]，StationDef 已把未知键原样往返，不改它的序列化。
// 读入（fromJson）只管类型与写法认不认得；规则（拍照位置表 1–16、点号配对、随动 Q10……）归 validate，错误文字点名到位置或点号
#include "AsmTypes.h"
#include "AlignOutput.h"  // align::AxisMoveLimit（超限上下限）
#include "AlignTypes.h"   // align::PlatformParam、Axis3（对位数学库的类型，装配直接复用）
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
struct StationDef;
class Solution;   // 20261010 ZJH 评审 I2：setAssemblyProduct 写回方案
}

namespace quartz::assembly {

// 20261010 ZJH 拍照位置表的一行（CONTEXT.md「拍照位置」）
struct AsmPosition {
    QString  strName;                                // 位置名（表里唯一，如「位置1」）
    QString  strCamera;                              // 相机名（方案 cameras 段的键；一台相机可以管几个位置）
    AsmRole  eRole = AsmRole::Target;                // 用途：目标 / 对象
    int      nPoint = 1;                             // 点号 1–8：同点号的目标与对象配成一对
    AsmMount eMount = AsmMount::Fixed;               // 安装方式（Q1 只收固定）
    QString  strStation;                             // 这个位置的位置工位名（替它取图定位）
    QString  strMarkNode = QStringLiteral("Mark");   // 位置工位里定位 Mark 的节点名（端口读它的 x / y / angle）
};

// 20261010 ZJH 仿真平台的设置（运动方式为 sim 时用）
struct AsmSimDef {
    double       dGain = 1.0;   // 走到率：1 = 一步到位，0.9 = 每次只走九成（模拟欠冲）
    int          nDelayMs = 0;  // 每次运动的耗时（毫秒，模拟机构动作）
    align::Axis3 axisStart;     // 起始轴位（演示的起始偏差由它给）
    QJsonObject  scene;         // 虚拟场景（AsmSceneRenderer 读；空 = 不画）
};

// 20261010 ZJH 运动输出适配器的设置（设计 §5.7）
struct AsmMotionDef {
    AsmMotionKind eKind = AsmMotionKind::None;   // 种类
    QString       strChannel;                    // PLC 通道名（种类为 plc 时必填）
    int           nBase = 100;                   // PLC 通用映射基址 B
    int           nTimeoutMs = 10000;            // 等到位的超时
    AsmSimDef     sim;                           // 仿真平台设置
};

// 20261010 ZJH PLC 命令字触发的设置（设计 §5.5）
struct AsmPlcDef {
    bool    bEnabled = false;   // 开关
    QString strChannel;         // 通道名
    int     nBase = 100;        // 基址 B
    int     nPollMs = 20;       // 轮询周期
};

// 20261010 ZJH 装配工位定义
struct AssemblyDef {
    int                    nVersion = 1;                               // 格式版本
    QString                strTemplate = QStringLiteral("guidePlace");   // 工艺模板（Q1 只有「引导贴装」）
    QStringList            lstProducts{QStringLiteral("品种1")};        // 品种表   // i18n: skip（缺省品种名是数据）
    int                    nProduct = 0;                               // 当前品种下标
    QVector<AsmPosition>   vecPositions;                               // 拍照位置表
    align::PlatformParam   platform;                                   // 平台（Q1 只收 XYD）
    align::AxisMoveLimit   limits;                                     // 超限（mm / 度）
    AsmMotionDef           motion;                                     // 运动输出
    AsmPlcDef              plc;                                        // PLC 命令字触发
    QJsonObject            extra;                                      // 顶层不认识的键（原样往返）

    // 20261010 ZJH 读：缺键取缺省；类型不对、写法认不出时返回 false 并点名键
    static bool fromJson(const QJsonObject& o, AssemblyDef* pOut, QString* pErr);
    // 20261010 ZJH 写：从 extra 起，认识的键覆盖
    QJsonObject toJson() const;
    // 20261010 ZJH 规则校验（设计 §3.1）：违反时返回 false，错误文字点名到位置名或点号
    bool validate(QString* pErr) const;
    // 20261010 ZJH 用到的点号（升序、去重）
    QVector<int> points() const;
    // 20261010 ZJH 按用途与点号取位置（没有返回 nullptr）
    const AsmPosition* position(AsmRole eRole, int nPoint) const;
    // 20261010 ZJH 当前品种名（下标越界时返回空串）
    QString productName() const;
};

// 20261010 ZJH 从工位取装配定义：工位不是装配工位或段读不进来时返回 false
bool assemblyDefOf(const vision::StationDef& def, AssemblyDef* pOut, QString* pErr);
// 20261010 ZJH 把装配定义写进工位的 extra（工位因此成为装配工位）
void storeAssemblyDef(vision::StationDef* pDef, const AssemblyDef& def);
// 20261010 ZJH 评审 I2：把当前品种写回方案（置脏，随方案存盘）。工位不在、不是装配工位、品种号越界返回 false 且方案不动。
// 运行时换了品种（界面 / PLC）由组合根在界面线程上调它——否则重装 / 重启之后又回到方案里的旧品种
bool setAssemblyProduct(vision::Solution* pSol, const QString& strStation, int nProduct, QString* pErr);

}   // namespace quartz::assembly
