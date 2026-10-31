#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位界面的「字段表」与 JSON 路径读写（纯逻辑，不含 QWidget，测试进程里直接跑）。
//
// 为什么按 JSON 路径改：结构配置（方案 align 段）与品种表（products.json）本身就是 JSON，P1-3 的 fromJson 已经把类型、范围、
// 组合约束全部点名校验过（报错带完整路径）。界面只要「在 JSON 的某个路径上换一个值 → 交给 fromJson 校验」，
// 就不必为几十个字段各写一个 setter，未知键（P2 字段）也原样留着。审计 what 直接用路径（如 对位 WS0.comm.regAddress）——
// 与盘上文件里的键一一对应，事后好查。
//
// 路径语法：段之间用「.」，段可带一个或多个下标「[n]」。例：comm.regAddress、offsets[3][1]、target.candidateValid[2]、cameras[0].shutter
// 字段表只描述界面怎么摆（分组、显示名、编辑器种类、范围、单位、说明）；值的最终裁决在 P1-3 的 fromJson。
// ============================================================================
#include <QJsonObject>   // 被改的 JSON 对象
#include <QJsonValue>    // 路径上的值
#include <QPair>         // 枚举项（值, 显示名）
#include <QString>       // 路径、显示名
#include <QVector>       // 字段表

namespace quartz::ui {

// 20261005 ZJH 字段的编辑器种类
enum class AlignFieldKind {
    Int,      // 20261005 ZJH 整数框（dMin..dMax）
    Double,   // 20261005 ZJH 小数框（dMin..dMax，nDecimals 位）
    Bool,     // 20261005 ZJH 勾选框
    Enum,     // 20261005 ZJH 下拉（vecEnum：值 → 显示名）
    Text,     // 20261005 ZJH 文本框
    Channel,  // 20261005 ZJH PLC 通道下拉（方案 comm 段里的通道名，可手填）
    ReadOnly,  // 20261005 ZJH 只读显示（工位名、BV 序号这类改了会让数据目录对不上的键）
};

// 20261005 ZJH 一个字段怎么摆
struct AlignFieldSpec {
    QString strPath;                       // 20261005 ZJH JSON 路径（相对工位对象 / 系统对象 / 品种对象）
    QString strGroup;                      // 20261005 ZJH 分组标题（已翻译）
    QString strLabel;                      // 20261005 ZJH 显示名（已翻译）
    AlignFieldKind eKind = AlignFieldKind::Int;   // 20261005 ZJH 编辑器种类
    double dMin = 0.0;                     // 20261005 ZJH 数值下限（Int / Double）
    double dMax = 0.0;                     // 20261005 ZJH 数值上限（Int / Double）
    int nDecimals = 3;                     // 20261005 ZJH 小数位（Double）
    QVector<QPair<int, QString>> vecEnum;  // 20261005 ZJH 枚举项（Enum：存进 JSON 的整数值 → 显示名）
    QString strUnit;                       // 20261005 ZJH 单位（显示在数值框后缀；空 = 无）
    QString strHint;                       // 20261005 ZJH 说明（悬停提示：取值含义、BV 原键名、P1 支持范围）
    // 20261007 ZJH P2-5b 专家级：Quartz 自己加的修正开关这类（如 D-149 applyVirtualParamsNow）缺省不摆，工位页勾「显示专家项」才出来
    bool bExpert = false;
};

// 20261005 ZJH 系统级字段（align.system：通信倍率、发送延时、品种数、强制检查模式）
QVector<AlignFieldSpec> alignSystemFieldSpecs();
// 20261005 ZJH 一个 BV 工位的结构字段（align.workstations[i]：平台、位置数与分离、PLC 形态、兼容开关、平台选项）
QVector<AlignFieldSpec> alignWorkstationFieldSpecs();
// 20261005 ZJH 一个品种的即时字段（products.json 的 products[i]：名称、精度与次数、延时、求解、候补、目标补偿）
QVector<AlignFieldSpec> alignProductFieldSpecs();

// 20261005 ZJH 位置映射表的列（每个位置 k 一行；路径相对 positions 里 index == k 的那个对象）
enum class AlignPosCol {
    Station = 0,       // 20261005 ZJH station：Quartz 工位名
    CamIndex,          // 20261005 ZJH camIndex：相机号
    Enabled,           // 20261005 ZJH enabled：位置使能
    TargetNode,        // 20261005 ZJH target.node：目标 Mark 节点
    TargetCand,        // 20261005 ZJH target.candidates：目标候补数
    ObjectNode,        // 20261005 ZJH object.node：对象 Mark 节点
    ObjectCand,        // 20261005 ZJH object.candidates：对象候补数
    CalibNode,         // 20261005 ZJH calib.node：标定 Mark 节点
    CalibCand,         // 20261005 ZJH calib.candidates：标定候补数
    Count,             // 20261005 ZJH 列数（不是一列）
};
// 20261005 ZJH 某一列在位置对象里的路径
QString alignPositionColumnPath(AlignPosCol eCol);
// 20261005 ZJH 某一列的表头（已翻译）
QString alignPositionColumnTitle(AlignPosCol eCol);

// 20261005 ZJH 补偿表的种类（品种页的三张 25 组表 + 基础补偿）
enum class AlignOffsetTable {
    Offset,      // 20261005 ZJH offsets：补偿值 1..25（PLC 用补偿号选）
    Bench,       // 20261005 ZJH benchOffsets：下料补偿 1..25
    TargetFix,   // 20261005 ZJH targetFixOffsets：目标固定补偿 1..25（分离平台，P2 求取）
};
// 20261005 ZJH 补偿表一格的路径：nGroup ∈ [0, 25)、nAxis ∈ {0 X, 1 Y, 2 D}（基础补偿用 alignBaseOffsetPath）
QString alignOffsetPath(AlignOffsetTable eTable, int nGroup, int nAxis);
// 20261005 ZJH 基础补偿（补偿值 0）一格的路径
QString alignBaseOffsetPath(int nAxis);
// 20261005 ZJH 这个路径是不是「受补偿上限约束」的补偿值（基础补偿与补偿值 1..25；下料 / 目标固定补偿不受，07 §8.4）；
// 是则 *pnAxis（可空）给出轴号 0 X / 1 Y / 2 D
bool alignIsLimitedOffsetPath(const QString& strPath, int* pnAxis);

// ---------------------------------------------------------------------------
// 20261007 ZJH P2-5b μm 显示（系统级 Change2um，07 §8.4、R-39、08 UI-17）：精度、基础补偿、补偿 1..25 的 X / Y 以 μm 显示（= mm × 1000，2 位小数），
// θ 仍为度、4 位小数；下料补偿、目标固定补偿等不换算。**存储始终是 mm**：界面显示时乘、提交时除，模型（含补偿上限判定）只见 mm——
// BV 的三个已知缺陷（08 §9 Q9：+X/+Y/+θ 未换算、上限拿 μm 比 mm、产品信息页角度 ×1000）在这一口径下不会出现（差异登记表 P2-5b 节）
// ---------------------------------------------------------------------------
// 20261007 ZJH 这个路径在 μm 模式下要不要换算（precision[0/1]、baseOffset[0/1]、offsets[g][0/1]；θ 轴与别的表一律不换）
bool alignUmScaledPath(const QString& strPath);
// 20261026 ZJH P2-c4：这个路径是品种级相机表的曝光（cameras[i].shutter）——显示 µs、存 ms（下面三个换算都认它，不看 μm 开关）。
// 只经相机表的格子（AlignWindow::fillOffsetTables 的 fnNumItem）显示；品种字段规格里没有它（alignFieldForDisplay 不管它）——将来给它加规格要两边一起换算
bool alignShutterPath(const QString& strPath);
// 20261007 ZJH 存储值（mm）→ 显示值：μm 模式且要换算的路径 × 1000，否则原样（20261026 ZJH 曝光路径无条件 ms → µs）
double alignToDisplay(const QString& strPath, double dStore, bool bUm);
// 20261007 ZJH 显示值 → 存储值（mm）：μm 模式且要换算的路径 ÷ 1000，否则原样（20261026 ZJH 曝光路径无条件 µs → ms）
double alignFromDisplay(const QString& strPath, double dDisplay, bool bUm);
// 20261007 ZJH 显示的小数位：μm 模式下要换算的 2 位、精度 / 补偿的 θ 4 位（BV %.4f）；其余 nDefault（20261026 ZJH 曝光 µs 1 位）
int alignDisplayDecimals(const QString& strPath, bool bUm, int nDefault);
// 20261007 ZJH 字段表的一项按显示模式改写：μm 模式下要换算的范围 × 1000、2 位小数、单位 μm；精度 θ 4 位小数。不换算的原样
AlignFieldSpec alignFieldForDisplay(const AlignFieldSpec& spec, bool bUm);

// ---------------------------------------------------------------------------
// 20261005 ZJH JSON 路径读写
// ---------------------------------------------------------------------------
// 20261005 ZJH 取路径上的值；路径不通（键不在、不是对象 / 数组、下标越界、路径写错）返回 Undefined
QJsonValue alignJsonGet(const QJsonObject& root, const QString& strPath);
// 20261005 ZJH 在路径上写值：中间的对象键不在会新建（数组不会自动加长：下标越界报错）；失败返回假并说明，*pRoot 不动
bool alignJsonSet(QJsonObject* pRoot, const QString& strPath, const QJsonValue& value, QString* pErr);
// 20261005 ZJH 值的审计 / 比对文本：数字按 %.10g、布尔 true / false、串原样、对象 / 数组紧凑 JSON、不存在写「（未设）」
QString alignJsonValueText(const QJsonValue& value);
// 20261005 ZJH 两个 JSON 值逐叶比较，列出不同的叶子路径（前缀 strBase；对象按键、数组按下标；长度不同的数组按整段算一处）。
// 结构改动写审计用：一条叶子一条审计
QVector<QString> alignJsonDiffPaths(const QJsonValue& a, const QJsonValue& b, const QString& strBase);

}  // namespace quartz::ui
