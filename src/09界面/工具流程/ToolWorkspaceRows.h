#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T5 工具工作区的显示模型（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §4.1）：
// 选中工具四周的连接器页签（参数在上：图像 / 引用 / 常用数值；结果在下）、前序与后续卡片（数据、基准、触发 / 条件门）、「+」菜单还能加的。
// 纯函数（QCoreApplication 里测），部件（ToolWorkspace）只拿它去摆
// ============================================================================
#include "Flow.h"
#include "NodeRefs.h"           // NodeRefFormat
#include "ToolFlowGeometry.h"   // ToolEdgeKind
#include "ToolRegistry.h"

#include <QHash>
#include <QSet>       // 20261104 ZJH P2b：markWsResultNg 的检查项来源集合
#include <QString>
#include <QStringList>
#include <QVariant>   // 20261021 ZJH Q17-P1：下拉 / 开关 / 文字 / 路径页签的值
#include <QVector>
#include <functional>

namespace quartz::ui {

inline constexpr int kWsBasicParams = 3;    // 20261021 ZJH Q17-P1（取舍 D-d）：缺省露出的可编辑参数个数（数值 / 下拉 / 开关 / 文字 / 路径；其余用「+」加）。20261104 ZJH P2b：只在旧样子（WsLayout::Classic）里封顶
inline constexpr int kWsBasicNumbers = kWsBasicParams;   // 20261011 ZJH 老名字（Q2b 用例在用）
inline constexpr int kWsBasicResults = 4;   // 20261011 ZJH 缺省露出的结果个数（其余用「+」加）。20261104 ZJH P2b：检测排法里就是图下大读数的那几项

// 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2）：工作区模型的两种出法——共用部件给装配排法与独立编辑器留旧样子，缺省是旧样子
enum class WsLayout {
    Classic,   // 20261104 ZJH 旧样子（装配节点工作区、独立编辑器）：现场档前 kWsBasicParams 个缺省露，其余进「+」候选
    Field      // 20261104 ZJH 检测排法（宿主接管、说明栏交到右栏）：现场档全部上卡（依赖链此刻满足的）；判定 / 专家 / 显示档在整页右栏、不上卡
               //（「+」加过的、开放了的照样上卡），只留在候选里给卡片右键「加到卡片上」
};

// 20261011 ZJH 参数页签的种类
enum class WsTabKind {
    Image,    // 输入图（图标页签）
    Ref,      // 引用（整节点 / 点名 / 单字段）
    Number,   // 数值（「↳ ‹ 值 ›」步进）
    Enum,     // 20261021 ZJH Q17-P1 下拉（‹ › 步过选项，点值弹选项）
    Bool,     // 20261021 ZJH Q17-P1 开关（点一下切换）
    Text,     // 20261021 ZJH Q17-P1 文字（点值行内输入；多行 / JSON 弹编辑框）
    Path,     // 20261021 ZJH Q17-P1 文件 / 文件夹（点值弹选择框）
    Roi,      // 20261021 ZJH Q17-P1 区域（右上训练区：点了进图上框选）
    Button    // 20261021 ZJH Q17-P1 按钮（右上训练区：训练、编辑掩模……）
};

// 20261024 ZJH P2-a5（设计 §1 a5，原型 v13）：页签上的参数存在哪一层——小标「方案 / 配方」。
// 规则与合成同一口径（composeSolution）：连线键（connectionKeysFor）随方案、所有配方共用；其余参数随配方，换型自动换；按钮不是参数不标
enum class WsScope {
    None,       // 不标（按钮；老的单文件方案不分层）
    Solution,   // 方案
    Recipe      // 配方
};

// 20261011 ZJH 一个参数页签
struct WsParamTab {
    QString strKey;                                                  // 参数键
    QString strLabel;                                                // 参数显示名（插件原文）
    WsTabKind eKind = WsTabKind::Ref;                                // 种类
    vision::NodeRefFormat format = vision::NodeRefFormat::FieldRef;  // 引用格式（图像 / 引用页签）
    QString strValue;                                                // 引用：此刻的值（空 = 没连）；数值：显示文字
    bool bUnset = false;                                             // 必填没连上 / 连的不在（标黄）
    double dValue = 0.0;                                             // 数值：此刻的值
    double dStep = 1.0;                                              // 数值：步长（整数 1；小数 10^-小数位）
    bool bHasRange = false;                                          // 数值：有没有上下限
    double dMin = 0.0;                                               // 数值：下限
    double dMax = 0.0;                                               // 数值：上限
    int nDecimals = 0;                                               // 数值：小数位
    bool bInt = false;                                               // 数值：整数
    bool bExtra = false;                                             // 「+」加出来的
    QString strOwner;                                                // 20261011 ZJH Q2d-T11：群组里这个页签属于哪个成员（空 = 本工具）
    QString strExposed;                                              // 20261015 ZJH Q13c-T3：开放成配方参数时的名字（空 = 没开放；开放了的数值参数一律露成页签）
    // ---- 20261021 ZJH Q17-P1：新种类页签的内容 ----
    QVariant varValue;                                               // 下拉 / 开关 / 文字 / 路径 / 区域：此刻的有效值（写了取写的，没写取缺省）
    QStringList lstEnumValues;                                       // 下拉：取值（按规格顺序）
    QStringList lstEnumTexts;                                        // 下拉：显示文字（插件原文；部件按界面语言翻）
    bool bFolder = false;                                            // 路径：选文件夹（假 = 选文件）
    QString strFileFilter;                                           // 路径：文件框的过滤器
    bool bMultiLine = false;                                         // 文字：多行 / JSON 表（弹编辑框，不行内输入）
    bool bMultiKey = false;                                          // 20261021 ZJH Q17：输入图要多张（景深融合、光度立体）——右键按顺序选，不一项项连
    QVariantList lstEnumRaw;                                         // 20261021 ZJH Q17 评审 A-5：下拉的规格原值（与 lstEnumValues 同序；写回用它，整数枚举不写成字符串）
    QString strHover;                                                // 20261021 ZJH Q17 评审 B-F5：悬停全文（说明 + 键名 · 范围 · 缺省，同属性面板）
    int nRefFormat = -1;                                             // 20261021 ZJH Q17 评审 B-F3：文字页签是引用（发送模板等）时的格式（vision::NodeRefFormat；-1 = 不是）
    bool bOddOnly = false;                                           // 20261021 ZJH Q17 评审 B-F6：只收奇数（步长 2）
    bool bTraining = false;                                          // 区域 / 按钮：画在右上训练区（不在左边参数行）
    QString strTier;                                                 // 档：现场 / 判定 / 专家 / 显示（插件原文写法；悬停与「+」分组用）
    QString strTip;                                                  // 悬停提示（插件原文）
    QString strSuffix;                                               // 数值单位后缀（°、px、% ……）
    WsScope eScope = WsScope::None;                                  // 20261024 ZJH P2-a5：存在哪一层（小标；编辑器开着老的单文件方案时清成不标）
    // 20261104 ZJH P3 评审第 3 条：下拉里列着但点不了的取值（右栏「图像源读」相机锁住 / 没权限时「加进本工位」「新增一台相机…」；为什么写在 strHover 里）。**尾部追加**
    QStringList lstEnumOff;
    QString strEnumOffWhy;   // 20261111 ZJH 灰掉的那几项的悬停说明（几何运算「取卡尺的边」：所选卡尺是单边模式；空 = 没有逐项说明）。**尾部追加**
    // 20261011 ZJH Q2d-T11：页签的标识——普通工具 = 参数键；群组 = 「成员.参数键」（部件按它认页签、发信号时拆回成员与键）
    QString tabId() const { return strOwner.isEmpty() ? strKey : strOwner + QLatin1Char('.') + strKey; }
};

// 20261021 ZJH Q17-P1：「+」里的一项（还能加成页签的参数）
struct WsMoreItem {
    QString strKey;     // 参数键
    QString strLabel;   // 显示名（插件原文；部件按界面语言翻）
    QString strTier;    // 档：现场 / 判定 / 专家 / 显示（分组）
    QString strValue;   // 此刻的值（文字；菜单里写在名字右边）
};
// 20261031 ZJH 加号候选项逐字段相等，模型比较时用
inline bool operator==(const WsMoreItem& a, const WsMoreItem& b) {
    return a.strKey == b.strKey && a.strLabel == b.strLabel && a.strTier == b.strTier && a.strValue == b.strValue;  // 20261031 ZJH 键、显示名、档与此刻的值全部相同才相等
}

// 20261011 ZJH 一个结果页签
struct WsResultTab {
    QString strField;      // 字段名
    QString strLabel;      // 显示名（插件原文）
    bool bImage = false;   // 图（图标页签）
    QString strValue;      // 上次的值（文字；没有 = 空）
    bool bExtra = false;   // 「+」加出来的
    QString strOwner;      // 20261011 ZJH Q2d-T11：群组里这个结果属于哪个成员（空 = 本工具）
    QString strExposed;    // 20261015 ZJH Q13c-T3：开放成配方结果时的名字（空 = 没开放；开放了的一律露成页签）
    QString strUnit;       // 20261102 ZJH P3-2：字段描述里的单位（abi::FieldDesc::strUnit 原样；没有单位 = 空）——「未标定」提示按它认像素结果
    bool bNg = false;      // 20261104 ZJH P2b：上次这一项没过（检查项判不合格；图下大读数标红）——出模型之后由宿主按检查项打（markWsResultNg）
    QString tabId() const { return strOwner.isEmpty() ? strField : strOwner + QLatin1Char('.') + strField; }   // 20261011 ZJH Q2d-T11：同参数页签
};

// 20261104 ZJH P3c（设计 §4 P3「卡尺」：图下读数补「可选的边几条、位置跟着谁走」）：图下读数末尾的说明项——不是结果字段（不进结果页签 / 输出端口条，
// 没有「连接至 / 设上下限」），只给人看；宿主出完模型之后填（卡尺：caliperReadoutNotes）。值算「值」（wsSameShape 只换字），标识与名算样子
struct WsReadoutNote {
    QString strId;        // 20261104 ZJH 标识（部件对象名「readnote:」+ 它；用例按它认）
    QString strValue;     // 20261104 ZJH 大字（界面语言；没有 = 「—」）
    QString strCaption;   // 20261104 ZJH 下面一行小字（名）
    QString strTip;       // 20261104 ZJH 悬停全文
};
// 20261104 ZJH 一项逐字段相等（模型比较用）
inline bool operator==(const WsReadoutNote& a, const WsReadoutNote& b) {
    return a.strId == b.strId && a.strValue == b.strValue && a.strCaption == b.strCaption && a.strTip == b.strTip;   // 20261104 ZJH 四样都相同才相等
}

// 20261011 ZJH 一张卡片（前序 / 后续 / 触发）
struct WsCard {
    QString strNode;                           // 另一头的工具
    QString strType;                           // 它的类型名（部件按目录取显示名）
    QString strLabel;                          // 前序：结果名；后续：参数名；基准：「基准」；触发：「触发」/「条件」
    QString strTabKey;                         // 落到 / 出自本工具的哪个页签（参数键 / 结果字段；空 = 基准 / 触发）
    ToolEdgeKind eKind = ToolEdgeKind::Data;   // 连线种类
    QString strOtherKey;                       // 另一头的键：前序 = 源的字段（整节点 / 点名为空）；后续 = 读它的那个参数键（基准 / 触发为空）
    QString strOwner;                          // 20261011 ZJH Q2d-T11：群组里这一头是哪个成员（空 = 本工具；断开后续时用）
};

// 20261011 ZJH 整个工作区
struct WsModel {
    bool bValid = false;              // 假 = 没选工具 / 工具不在
    QString strNode;                  // 选中的工具
    QString strType;                  // 它的类型名
    bool bCondition = false;          // 条件节点（输出写「条件」触发）
    bool bEnabled = true;             // 启用
    QVector<WsParamTab> vecParams;    // 参数页签（图像、引用、数值；按这个顺序）
    QVector<WsResultTab> vecResults;  // 结果页签
    QVector<WsCard> vecPred;          // 前序卡片（数据与基准）
    QVector<WsCard> vecSucc;          // 后续卡片（数据与基准）
    QVector<WsCard> vecTrigIn;        // 输入触发（触发 / 条件门连进来的）
    QVector<WsCard> vecTrigOut;       // 输出触发（它触发的 / 它门控的；条件节点 = 「条件」支）
    QVector<WsCard> vecElseOut;       // 20261011 ZJH Q2d：条件节点的「默认」支（不是条件 = 空）
    QStringList lstMoreParams;        // 「+」还能加的参数键（20261021 ZJH Q17-P1：不只数值，按档分组顺序；与 vecMoreParams 同序同数）
    QVector<WsMoreItem> vecMoreParams;   // 20261021 ZJH Q17-P1：「+」的候选项（带档、显示名、此刻的值）
    QStringList lstMoreResults;       // 「+」还能加的结果字段
    bool bGroup = false;              // 20261011 ZJH Q2d-T11：这是一个群组（strNode = 群组名；不能加触发、不能加参数、不显示耗时）
    QStringList lstMembers;           // 20261011 ZJH Q2d-T11：群组的成员（流程顺序；不是群组 = 空）
    QString strFollowBase;            // 20261101 ZJH F2：这个工具跟随谁的基准（实际的提供者，NodeRefs::baseProducerOf；不跟随 / 没有 = 空）
    QVector<WsReadoutNote> vecNotes;  // 20261104 ZJH P3c：图下读数末尾的说明项（buildWorkspace 不填，宿主按工具补；检测排法才摆）
};


// 20261011 ZJH Q2b 评审 C2：逐字段相等（工作区拿它判「模型没变就不重建」）
inline bool operator==(const WsParamTab& a, const WsParamTab& b) {
    // 20261031 ZJH 逐字段比较参数页签，任何一项变了都要重建
    return a.strKey == b.strKey && a.strLabel == b.strLabel && a.eKind == b.eKind && a.format == b.format && a.strValue == b.strValue && a.bUnset == b.bUnset
        && a.dValue == b.dValue && a.dStep == b.dStep && a.bHasRange == b.bHasRange && a.dMin == b.dMin && a.dMax == b.dMax && a.nDecimals == b.nDecimals
        && a.bInt == b.bInt && a.bExtra == b.bExtra && a.strOwner == b.strOwner && a.strExposed == b.strExposed   // 20261015 ZJH Q13c-T3：开放了 / 改名要重建
        && a.varValue == b.varValue && a.lstEnumValues == b.lstEnumValues && a.lstEnumTexts == b.lstEnumTexts && a.bFolder == b.bFolder   // 20261021 ZJH Q17-P1
        && a.strFileFilter == b.strFileFilter && a.bMultiLine == b.bMultiLine && a.bTraining == b.bTraining && a.strTier == b.strTier
        && a.strTip == b.strTip && a.strSuffix == b.strSuffix && a.bMultiKey == b.bMultiKey
        && a.lstEnumRaw == b.lstEnumRaw && a.strHover == b.strHover && a.nRefFormat == b.nRefFormat && a.bOddOnly == b.bOddOnly   // 20261021 ZJH Q17 评审
        && a.eScope == b.eScope    // 20261024 ZJH P2-a5：小标变了要重建
        && a.lstEnumOff == b.lstEnumOff     // 20261104 ZJH P3 评审第 3 条：灰掉的选项变了要重建
        && a.strEnumOffWhy == b.strEnumOffWhy;   // 20261111 ZJH 灰项的说明变了也要重建
}
// 20261031 ZJH 结果页签逐字段相等
inline bool operator==(const WsResultTab& a, const WsResultTab& b) {
    // 20261031 ZJH 字段、显示名、是否图像、值、是否加号加的、成员与开放名全部相同才相等
    return a.strField == b.strField && a.strLabel == b.strLabel && a.bImage == b.bImage && a.strValue == b.strValue && a.bExtra == b.bExtra
        && a.strOwner == b.strOwner && a.strExposed == b.strExposed   // 20261015 ZJH Q13c-T3：同参数页签
        && a.strUnit == b.strUnit                                     // 20261102 ZJH P3-2：单位也算
        && a.bNg == b.bNg;                                            // 20261104 ZJH P2b：过没过变了要重摆读数的颜色
}
// 20261031 ZJH 卡片逐字段相等
inline bool operator==(const WsCard& a, const WsCard& b) {
    // 20261031 ZJH 另一头的工具、类型、显示名、页签键、连线种类、另一头键与成员全部相同才相等
    return a.strNode == b.strNode && a.strType == b.strType && a.strLabel == b.strLabel && a.strTabKey == b.strTabKey && a.eKind == b.eKind
        && a.strOtherKey == b.strOtherKey && a.strOwner == b.strOwner;
}
// 20261031 ZJH 整个工作区模型逐字段相等，相等时面板不重建
inline bool operator==(const WsModel& a, const WsModel& b) {
    // 20261031 ZJH 选中工具的各项属性与所有页签、卡片、加号候选全部相同才相等
    return a.bValid == b.bValid && a.strNode == b.strNode && a.strType == b.strType && a.bCondition == b.bCondition && a.bEnabled == b.bEnabled
        && a.vecParams == b.vecParams && a.vecResults == b.vecResults && a.vecPred == b.vecPred && a.vecSucc == b.vecSucc && a.vecTrigIn == b.vecTrigIn
        && a.vecTrigOut == b.vecTrigOut && a.vecElseOut == b.vecElseOut && a.lstMoreParams == b.lstMoreParams && a.lstMoreResults == b.lstMoreResults
        && a.bGroup == b.bGroup && a.lstMembers == b.lstMembers && a.vecMoreParams == b.vecMoreParams   // 20261021 ZJH Q17-P1
        && a.strFollowBase == b.strFollowBase   // 20261101 ZJH F2：跟随谁变了要重摆标题旁那一句
        && a.vecNotes == b.vecNotes;            // 20261104 ZJH P3c：图下说明项变了要重摆（只有字变了 wsSameShape 判样子一样、原地改字）
}

// 20261021 ZJH Q17-P1：参数此刻显不显示——沿依赖链往上走（依赖键那一行自己藏了，它也藏；限深 8 防规格写成环）。与属性面板同一口径
bool wsParamVisible(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& filled);
// 20261021 ZJH Q17-P1：档的写法（插件原文：现场 / 判定 / 专家 / 显示 / 隐藏）
QString wsTierName(abi::ParamTier eTier);

// 20261024 ZJH P2-a5：这个类型的这个页签存在哪一层（见 WsScope）。两个出模型的函数都用它
WsScope wsScopeOf(const QString& strType, const WsParamTab& tab);
// 20261024 ZJH P2-a5：不分层的方案（老的单文件方案：一份文件就是全部）不标——把每个页签清成不标
void clearWsScopes(WsModel& model);

// 20261102 ZJH P3-2：工作区露着的结果里有没有像素单位的。口径 = 字段描述的单位（abi::FieldDesc::strUnit，插件统一写「px」；面积类写「px²」也算）；
// 图像结果不算（没有单位）
bool wsHasPixelResult(const WsModel& model);
// 20261104 ZJH P2a：「未标定：结果是像素（px）」该不该露——选了工具、不是装配工步（装配有自己的标定）、工位没标定、露着的结果里有像素单位的。
// 工作区快速信息页与整页右栏上块共用这一个判据（不另算）
bool wsCalibHintDue(const WsModel& model, bool bAsmMode, bool bStationCalibrated);

// ============================================================================
// 20261104 ZJH P2a（设计 2026-11-03-quartz-field-layout-design §4 P2「判定档、专家档进右栏，按分组一行一项」，原型 paramsHtml 的 prow / pgrp）：
// 整页右栏上块的参数行——选中工具的判定 / 专家 / 显示档参数按档分组、组内规格顺序；现场档（工作区卡片）、隐藏档、连接器（输入图 / 引用）、
// 区域与按钮（训练区）不列；依赖链此刻不满足的不列（与工作区同一个 wsParamVisible）。行就是工作区页签那一份 WsParamTab（值、范围、下拉、单位、悬停、开放名、小标）
// ============================================================================
struct WsSideGroup {
    abi::ParamTier eTier = abi::ParamTier::Judge;   // 20261104 ZJH 这一组的档（判定 / 专家 / 显示）
    QString strTier;                                 // 20261104 ZJH 档名（插件原文写法，同 wsTierName；部件按界面语言翻成组标题）
    QVector<WsParamTab> vecRows;                     // 20261104 ZJH 这一组的行（规格顺序）
    QString strTitle;                                // 20261104 ZJH P3a：组标题（已按界面语言；空 = 按档名翻）——图像源的「采集」「工位 · 改了与设备页同一处」两组由编辑器出
};
// 20261104 ZJH 一组逐字段相等（右栏拿它判「模型没变不动」）
inline bool operator==(const WsSideGroup& a, const WsSideGroup& b) {
    return a.eTier == b.eTier && a.strTier == b.strTier && a.vecRows == b.vecRows && a.strTitle == b.strTitle;   // 20261104 ZJH 档、档名、每一行、标题都相同才相等
}

// 20261104 ZJH P3a（设计 §4 P3「帧率、帧序号、等帧超时、图像源读哪台进右栏」）：右栏行的键以它打头 = 工位的属性（不是工具参数）——
// 改值由编辑器接走（写工位、整份重装、一步撤销），右键不给开放菜单（工位属性不能开放成配方参数）
inline constexpr const char* kWsStationKeyPrefix = "@";
// 20261104 ZJH P3a：右栏「等帧超时」那一行的键（工位 nTriggerTimeoutMs；与设备页工位表写同一处）
inline constexpr const char* kWsStationTimeoutKey = "@timeoutMs";

// 20261104 ZJH 右栏上块的整份模型
struct WsSideModel {
    bool bValid = false;              // 20261104 ZJH 假 = 没选工具 / 工具不在（上块露「还没选工具」）
    bool bGroup = false;              // 20261104 ZJH 选的是群组（群组没有自己的参数：一组都没有）
    QString strNode;                  // 20261104 ZJH 选中的工具（群组 = 群组名）
    QString strType;                  // 20261104 ZJH 它的类型名（群组 = 群组的专用类型名）
    QVector<WsSideGroup> vecGroups;   // 20261104 ZJH 各组（判定 → 专家 → 显示；空组不列）
};
// 20261104 ZJH 整份逐字段相等
inline bool operator==(const WsSideModel& a, const WsSideModel& b) {
    return a.bValid == b.bValid && a.bGroup == b.bGroup && a.strNode == b.strNode && a.strType == b.strType && a.vecGroups == b.vecGroups;   // 20261104 ZJH 全部相同才相等
}

// 20261104 ZJH 出单个工具的右栏模型（flowEff 同 buildWorkspace：草稿拓扑 + 方案参数）；工具不在 = 无效
WsSideModel buildSideParams(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode);
// 20261104 ZJH 群组的右栏模型：有效、bGroup 真、一组都没有（群组只露连到组外的连接器与成员的常用数值，都在工作区卡片上）；不成群组（成员不足两个）= 无效
WsSideModel buildSideGroupParams(const QString& strGroup, const QStringList& lstMembers);
// 20261104 ZJH 不分层的方案（老的单文件方案）不标「方案 / 配方」——把每一行清成不标（同 clearWsScopes）
void clearWsSideScopes(WsSideModel& model);
// 20261104 ZJH 右栏所有行的键（组的顺序、组内顺序；用例与部件认行用）
QStringList wsSideKeys(const WsSideModel& model);

// 20261104 ZJH P3c（设计 §4 P3「卡尺」：图下读数 = 量测值、边 1 的行列、边 2 若有）：检测排法里某一类工具缺省露哪几项结果（按此刻的有效参数）——
// 卡尺：单边找位 value / edge1Row / edge1Col（没有第二条边），边对量宽再加 edge2Row / edge2Col；别的工具 = 空（照旧取前 kWsBasicResults 项）。
// 旧样子（WsLayout::Classic）不看它；「+」加过的、开放了的照旧排在后面
QStringList wsFieldBasicResults(const QString& strType, const abi::ParamSet& filled);

// 20261011 ZJH 出工作区模型。flowEff = 草稿拓扑 + 方案参数；lstExtra* = 「+」加过的（会话内）；fnValue(「节点.字段」) 给上次的值文字（空 = 没有）。
// 20261021 ZJH Q17-P1：节点附加键 wsTabs 里存的页签（取舍 D-b）与 lstExtra* 合起来算（存的在前）
// 20261015 ZJH Q13c-T3：节点上开放了的数值参数 / 结果一律露成页签（同「+」加的，跨会话也在）并带开放名（flowEff 里已有节点的附加键取方案的）
// 20261104 ZJH P2b：eLayout = 出法（缺省旧样子；检测排法见 WsLayout::Field）
WsModel buildWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode,
                       const QStringList& lstExtraParams, const QStringList& lstExtraResults,
                       const std::function<QString(const QString& strKey)>& fnValue, WsLayout eLayout = WsLayout::Classic);

// 20261011 ZJH Q2d-T11：群组的工作区模型（MERLIC《创建和配置群组》「群组中的可用参数」：只显示连到群组外的参数与结果，名字写「工具名.参数名」）——
//   参数：成员的输入图 / 引用里读组外工具的、或标黄的（必填没连 / 连的不在）；外加成员自己工作区露着的常用数值（MERLIC 组合前加成 MVApp 参数的那一类）；
//         图像页签排最前（MERLIC 图标参数在左），其后引用、数值；
//   结果：组外工具在读的成员结果，外加组合前在成员上用「+」加过的；
//   卡片：只连组外的（前序、后续、触发），同一组外工具连到同一页签的只留一张（MERLIC：箭头只表示至少有一条连接）；
//   「+」候选一律空（群组不能加参数）；strNode = 群组名、bGroup 真；页签与卡片的 strOwner = 成员。mapExtra* 按成员给「+」加过的
// 20261104 ZJH P2b：eLayout 同 buildWorkspace（成员的常用数值按它出：检测排法下成员的现场档全部露）
WsModel buildGroupWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strGroup, const QStringList& lstMembers,
                            const QHash<QString, QStringList>& mapExtraParams, const QHash<QString, QStringList>& mapExtraResults,
                            const std::function<QString(const QString& strKey)>& fnValue, WsLayout eLayout = WsLayout::Classic);

// ============================================================================
// 20261104 ZJH P2b（设计 §4 P2「输入连接收成工具页标题里的一句『← 接在「X」后面』」，原型 head()）：检测排法里输入图 / 引用的连接器页签不再上屏，
// 收成标题条上的一句。一个连接器一段（只有一个时不写参数名）：
//   连着 = 「接在「A」「B」后面」（引用了几个工具写几个，按引用里出现的先后、去重）；连着但连不上（工具不在 / 字段不在 / 还是占位缺省）= 「「A」连不上」，标黄；
//   没连且必填 = 「必填，还没连」，标黄；没连、可不连 = 「没连」，不标黄（与原来页签的标黄同一个口径：WsParamTab::bUnset）。
// 第一段前面带「← 」。一个连接器都没有：有前序 / 输入触发卡片 = 「← 接在「X」后面」（卡片上的工具），都没有 = 「工位的第一个工具」；群组没有连到组外的 = 一段都没有
// ============================================================================
struct WsInputSeg {
    QString strTabId;     // 20261104 ZJH 这一段是哪个连接器（页签标识，群组里「成员.键」；不是连接器那一句 = 空）——点开改连接按它认
    QString strText;      // 20261104 ZJH 这一段的字（界面语言）
    bool bWarn = false;   // 20261104 ZJH 标黄：必填没连 / 连不上
};
// 20261104 ZJH 一段逐字段相等（用例与部件比较用）
inline bool operator==(const WsInputSeg& a, const WsInputSeg& b) { return a.strTabId == b.strTabId && a.strText == b.strText && a.bWarn == b.bWarn; }
// 20261104 ZJH 出标题那一句的各段（口径见上）
QVector<WsInputSeg> wsInputSegments(const WsModel& model);
// 20261104 ZJH 各段的字拼成一句（段间「 · 」；用例与悬停用）
QString wsInputLine(const QVector<WsInputSeg>& vecSegs);

// 20261104 ZJH P2b（设计 §4 P2「结果前 4 项做成图下的大读数，带单位」）：读数上的大字——上次的值，没有 = 「—」
QString wsReadoutText(const WsResultTab& r);
// 20261104 ZJH P2b：按上次的检查项打「没过」——setNgSources 里是判不合格的检查项来源「工具.字段」（草稿名；群组里是成员名）；图像结果不打。
// 宿主出完模型、交给工作区之前调（buildWorkspace 不看检查项）
void markWsResultNg(WsModel& model, const QSet<QString>& setNgSources);

// ============================================================================
// 20261104 ZJH P2 评审第 5 条（性能）：两份工作区模型「样子」一样不一样——只有值变了算一样。值 = 可编辑参数（数值 / 下拉 / 开关 / 文字 / 路径 / 区域 / 按钮）的
// strValue / dValue / varValue、结果的上次值与「没过」标记、「+」候选右列此刻的值、图下说明项的大字（20261104 ZJH P3c）；其余全算样子：工具、卡片 / 读数集合与顺序、依赖链露藏、开放名、单位、小标、
// 卡片（前后 / 触发）、跟随谁；连接器（输入图 / 引用）的值就是连线，也算样子。检测排法拿它判「卡片 / 读数原地改值、不整块重建」
// ============================================================================
bool wsSameShape(const WsModel& a, const WsModel& b);
// 20261104 ZJH P2 评审第 4 条：这一行显示的是摘要、不是原值（文字行、不按多行弹框、显示的字与原值不同——PLC 写的输出分配表）。
// 整页右栏拿它把框设成只读（摘要不能当原文写回）、悬停说去哪改
bool wsRowShowsSummary(const WsParamTab& t);

}  // namespace quartz::ui
