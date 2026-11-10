// 20261019 ZJH Q14a：见 UiCatalog.h 头注
#include "UiCatalog.h"
#include "BoundLookup.h"    // 20261019 ZJH 按钮动作的键与显示名（actionFromKey / actionTitle）
#include "ScreenLayout.h"   // 20261019 ZJH 内建面板与旧实例种类的键（PanelId），与旧布局同名、迁移不用换算
#include "DataVizModel.h"   // 20261019 ZJH Q14e：表格单元格属性的收拾（uiTableCellsFromProp / uiTableCellsToProp；纯逻辑、无部件）
#include "UiI18n.h"         // 20261019 ZJH Q14g：控件译文 i18n 跟着收拾（uiNormalizeI18n）

#include <QCoreApplication>     // 20261019 ZJH 显示名现翻（QCoreApplication::translate）
#include <QMetaType>            // 20261019 ZJH 判属性值的类型（typeId）
#include <QRegularExpression>   // 20261019 ZJH 颜色值 #rrggbb 的格式

#include <utility>   // 20261019 ZJH std::move（属性表移进种类规格）
#include <QDir>        // 20261019 ZJH Q14e：图片路径统一正斜杠
#include <algorithm>   // 20261019 ZJH Q14e：std::clamp（小数属性钳位）
#include <cmath>       // 20261019 ZJH Q14e：std::isfinite

namespace quartz::ui {

namespace {

constexpr const char* kCtx = "quartz::ui::UiCatalog";   // 20261019 ZJH 本文件全部显示名的翻译上下文

// 20261019 ZJH 几个反复用到的属性规格。分组：「绑定」= 接到哪个工位 / 哪一项 / 哪个动作；「文字」= 显示什么字；「样式」= 长什么样
UiPropSpec stationProp() {
    UiPropSpec s;                                                   // 20261019 ZJH 工位（下拉 + 可手填）
    s.szKey = "station";                                            // 20261019 ZJH 与旧布局 config 同键（迁移原样带过来）
    s.eType = UiPropType::Station;   // 20261019 ZJH 类型：工位下拉
    s.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "工位");   // 20261019 ZJH 显示名「工位」
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空：没绑工位（控件显示「—」）
    return s;                                                       // 20261019 ZJH 返回工位属性规格
}

// 20261019 ZJH 结果键属性：按同一控件的工位换下拉列表
UiPropSpec sourceProp(const char* szTitle) {
    UiPropSpec s;                                                   // 20261019 ZJH 结果键（下拉随工位换 + 可手填）
    s.szKey = "source";                                             // 20261019 ZJH 与旧布局 config 同键
    s.eType = UiPropType::Source;   // 20261019 ZJH 类型：结果键下拉
    s.szTitle = szTitle;                                            // 20261019 ZJH 数值叫「结果键」，灯也叫「结果键」（空 = 整个工位的判定）
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空
    return s;                                                       // 20261019 ZJH 返回结果键属性规格
}

// 20261019 ZJH 标题属性：数值 / 灯 / 按钮共用
UiPropSpec labelProp() {
    UiPropSpec s;                                                   // 20261019 ZJH 标题（空 = 按绑定自动起名）
    s.szKey = "label";                                              // 20261019 ZJH 与旧布局 config 同键
    s.eType = UiPropType::Text;   // 20261019 ZJH 类型：单行文字
    s.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "标题");   // 20261019 ZJH 显示名「标题」
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字");   // 20261019 ZJH 归「文字」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空
    return s;                                                       // 20261019 ZJH 返回标题属性规格
}

// 20261019 ZJH Q14c（设计 R1 / R8）：开放项属性——连方案里的一项开放参数 / 结果（存名字：全方案唯一、节点改名不断）
UiPropSpec exposeProp() {
    UiPropSpec s;                                                   // 20261019 ZJH 开放项（下拉按控件种类过滤 + 可手填）
    s.szKey = "expose";                                             // 20261019 ZJH 存盘键
    s.eType = UiPropType::Expose;   // 20261019 ZJH 类型：开放项下拉
    s.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "开放项");   // 20261019 ZJH 显示名「开放项」
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空：不连
    return s;                                                       // 20261019 ZJH 返回开放项属性规格
}

// 20261019 ZJH Q14d（设计 R5）：对话框按钮的目标视图（空 = 关闭本对话框）
UiPropSpec viewProp(const char* szKey, const char* szTitle) {
    UiPropSpec s;                                                   // 20261019 ZJH 视图下拉
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::View;   // 20261019 ZJH 类型：视图
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空：关闭本对话框
    return s;                                                       // 20261019 ZJH 返回视图属性规格
}

// 20261019 ZJH Q14d（设计 R6）：选项卡视图的选定的视图（有序）
UiPropSpec viewListProp(const char* szKey, const char* szTitle) {
    UiPropSpec s;                                                   // 20261019 ZJH 视图清单
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::ViewList;   // 20261019 ZJH 类型：视图清单
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
    s.defVal = QStringList();                                       // 20261019 ZJH 缺省空：一页都没有
    return s;                                                       // 20261019 ZJH 返回视图清单属性规格
}

// 20261019 ZJH 整数属性（带范围）
UiPropSpec intProp(const char* szKey, const char* szTitle, int nDef, int nMin, int nMax) {
    UiPropSpec s;                                                   // 20261019 ZJH 整数属性（字号、边框宽、圆角）
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Int;   // 20261019 ZJH 类型：整数
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
    s.defVal = nDef;                                                // 20261019 ZJH 缺省值
    s.nMin = nMin;                                                  // 20261019 ZJH 下限（读文件、属性面板都按它钳）
    s.nMax = nMax;                                                  // 20261019 ZJH 上限
    return s;                                                       // 20261019 ZJH 返回整数属性规格
}

// 20261019 ZJH 颜色属性
UiPropSpec colorProp(const char* szKey, const char* szTitle) {
    UiPropSpec s;                                                   // 20261019 ZJH 颜色属性（空 = 跟主题，深浅主题切换不用重配，R10）
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Color;   // 20261019 ZJH 类型：颜色
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省跟主题
    return s;                                                       // 20261019 ZJH 返回颜色属性规格
}

// 20261019 ZJH Q14b：带缺省颜色的颜色属性（执行状态、接管开关照 MERLIC 的缺省色；清空 = 跟主题）
// 20261028 ZJH P3-e（审核 V8）：colorPropDef 删掉——执行状态、接管开关的缺省色改成空（= 跟主题：运行 OK 绿 / 停止面板色 /
// 接管 OK 绿 / 未接管次要字色 / 句柄彩底白字，控件里 colorOr 早就按空取令牌），不再写死 MERLIC 的 #008000 / #78cc00 这一套。
// 已存盘的画面里显式存着的颜色照旧（那是存下来的值，不是缺省）

// 20261019 ZJH Q14b：文字属性（缺省空——执行状态里空 = 用状态字）
UiPropSpec textProp(const char* szKey, const char* szTitle) {
    UiPropSpec s;                                                   // 20261019 ZJH 单行文字
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Text;   // 20261019 ZJH 类型：单行文字
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字");   // 20261019 ZJH 归「文字」组
    s.defVal = QString();                                           // 20261019 ZJH 缺省空
    return s;                                                       // 20261019 ZJH 返回文字属性规格
}

// 20261019 ZJH Q14b：勾选属性
UiPropSpec boolProp(const char* szKey, const char* szTitle, bool bDef) {
    UiPropSpec s;                                                   // 20261019 ZJH 勾选
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Bool;   // 20261019 ZJH 类型：勾选
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
    s.defVal = bDef;                                                // 20261019 ZJH 缺省值
    return s;                                                       // 20261019 ZJH 返回勾选属性规格
}

// 20261019 ZJH Q14b：对齐属性（三项枚举，缺省居中——同 MERLIC 执行状态）。水平：left / center / right；垂直：top / center / bottom
UiPropSpec alignProp(const char* szKey, const char* szTitle, bool bVertical) {
    UiPropSpec s;                                                   // 20261019 ZJH 对齐
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Enum;   // 20261019 ZJH 类型：枚举
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
    s.defVal = QStringLiteral("center");                            // 20261019 ZJH 缺省居中
    if (bVertical) {   // 20261019 ZJH 垂直对齐：上 / 中 / 下
        s.lstEnumKeys = {QStringLiteral("top"), QStringLiteral("center"), QStringLiteral("bottom")};   // 20261019 ZJH 存盘值
        s.vecEnumTitles = {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠上"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "居中"),   // 20261019 ZJH 显示名
                           QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠下")};   // 20261019 ZJH 第三项：靠下
    } else {   // 20261019 ZJH 水平对齐：左 / 中 / 右（显示名与标签的对齐同一套）
        s.lstEnumKeys = {QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right")};   // 20261019 ZJH 存盘值
        s.vecEnumTitles = {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠左"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "居中"),   // 20261019 ZJH 显示名
                           QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠右")};   // 20261019 ZJH 第三项：靠右
    }
    return s;                                                       // 20261019 ZJH 返回对齐属性规格
}

// 20261019 ZJH Q14e：小数属性（带范围与小数位）
UiPropSpec realProp(const char* szKey, const char* szTitle, const char* szGroup, double dDef, double dMin, double dMax, int nDecimals) {
    UiPropSpec s;   // 20261019 ZJH 小数属性（函数图的量程、边界）
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Real;   // 20261019 ZJH 类型：小数
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = szGroup;   // 20261019 ZJH 分组（原文）
    s.defVal = dDef;   // 20261019 ZJH 缺省值
    s.dMin = dMin;   // 20261019 ZJH 下限
    s.dMax = dMax;   // 20261019 ZJH 上限
    s.nDecimals = nDecimals;   // 20261019 ZJH 小数位
    return s;   // 20261019 ZJH 返回小数属性规格
}

// 20261019 ZJH Q14e：枚举属性（存盘值与显示名原文一一对应；缺省取第一项）
UiPropSpec enumProp(const char* szKey, const char* szTitle, const char* szGroup, const QStringList& lstKeys, const QVector<const char*>& vecTitles) {
    UiPropSpec s;   // 20261019 ZJH 枚举属性
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.eType = UiPropType::Enum;   // 20261019 ZJH 类型：枚举
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    s.szGroup = szGroup;   // 20261019 ZJH 分组（原文）
    s.defVal = lstKeys.value(0);   // 20261019 ZJH 缺省第一项
    s.lstEnumKeys = lstKeys;   // 20261019 ZJH 存盘值
    s.vecEnumTitles = vecTitles;   // 20261019 ZJH 显示名原文
    return s;   // 20261019 ZJH 返回枚举属性规格
}

// 20261019 ZJH Q14e：开放项属性（指定键与显示名：函数图的曲线 1–4）
UiPropSpec exposePropAs(const char* szKey, const char* szTitle) {
    UiPropSpec s = exposeProp();   // 20261019 ZJH 同开放项（归「绑定」组）
    s.szKey = szKey;   // 20261019 ZJH 存盘键
    s.szTitle = szTitle;   // 20261019 ZJH 显示名
    return s;   // 20261019 ZJH 返回开放项属性规格
}

// 20261019 ZJH 一种内建面板：单例、没有种类属性（只有位置）。尺寸是从控件库拖进来时的缺省与编辑下限
UiKindSpec builtin(const char* szKind, const char* szTitle, QSize szDef, QSize szMin, bool bImage, bool bData) {
    UiKindSpec k;   // 20261019 ZJH 这一种内建面板的规格
    k.strKind = QLatin1String(szKind);                              // 20261019 ZJH 种类键 = 旧 PanelId（迁移不用换算）
    k.eCategory = UiCategory::Panels;                               // 20261019 ZJH 归「运行面板」一类
    k.szTitle = szTitle;   // 20261019 ZJH 显示名原文
    k.strIcon = QLatin1String(szKind);                              // 20261019 ZJH 图标键与种类同名
    k.szDefault = szDef;   // 20261019 ZJH 缺省尺寸
    k.szMin = szMin;   // 20261019 ZJH 编辑下限
    k.bSingleton = true;                                            // 20261019 ZJH 运行画面里只有一个实例（R4）
    k.bImage = bImage;   // 20261019 ZJH 图像类（里面是原生 HALCON 窗口）
    k.bData = bData;   // 20261019 ZJH 数据类（被压住要提示）
    return k;                                                       // 20261019 ZJH 返回内建面板规格
}

// 20261019 ZJH 一种可多实例的控件
UiKindSpec instance(const char* szKind, UiCategory eCat, const char* szTitle, QSize szDef, QSize szMin, bool bImage, bool bData,
                    QVector<UiPropSpec> vecProps) {   // 20261019 ZJH 属性表（按值收，下面移进规格）
    UiKindSpec k;   // 20261019 ZJH 这一种实例控件的规格
    k.strKind = QLatin1String(szKind);                              // 20261019 ZJH 种类键（数值 / 灯 / 按钮 / 图像显示与旧实例同名）
    k.eCategory = eCat;   // 20261019 ZJH 类目
    k.szTitle = szTitle;   // 20261019 ZJH 显示名原文
    k.strIcon = QLatin1String(szKind);                              // 20261019 ZJH 图标键与种类同名
    k.szDefault = szDef;   // 20261019 ZJH 缺省尺寸
    k.szMin = szMin;   // 20261019 ZJH 编辑下限
    k.bSingleton = false;                                           // 20261019 ZJH 编号 = 种类#n
    k.bImage = bImage;   // 20261019 ZJH 图像类
    k.bData = bData;   // 20261019 ZJH 数据类
    k.vecProps = std::move(vecProps);                               // 20261019 ZJH 属性表
    return k;                                                       // 20261019 ZJH 返回实例种类规格
}

// 20261019 ZJH 建整张种类表（只在第一次用时建一次）
QVector<UiKindSpec> buildKinds() {
    QVector<UiKindSpec> vec;   // 20261019 ZJH 全部种类，顺序即控件库里的顺序
    // ---- 运行面板（13 块内建，R4；20261022 ZJH 界面 P1-b 加右栏页签；20261102 ZJH 删 BV 去掉对位面板）：缺省尺寸按「插进 1200 × 800 的工作区里能看清」取，最小尺寸按「再小就显示不全」取 ----
    vec << builtin(PanelId::kImage,   QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "工位画面"),   QSize(600, 500), QSize(160, 120), true,  true);
    vec << builtin(PanelId::kVerdict, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "判定块"),     QSize(300, 200), QSize(100, 60),  false, true);   // 20261019 ZJH 判定块：大字 OK / NG
    vec << builtin(PanelId::kChecks,  QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "检查项"),     QSize(300, 400), QSize(160, 100), false, true);   // 20261019 ZJH 检查项表
    vec << builtin(PanelId::kStats,   QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "统计"),       QSize(300, 200), QSize(160, 100), false, true);   // 20261019 ZJH 统计
    vec << builtin(PanelId::kSpc,     QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "SPC 图"),     QSize(400, 300), QSize(200, 150), false, true);   // 20261019 ZJH SPC 图
    vec << builtin(PanelId::kProps,   QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "参数"),       QSize(300, 400), QSize(160, 100), false, false);   // 20261019 ZJH 参数（只读）
    vec << builtin(PanelId::kRail,    QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "工位节点栏"), QSize(200, 600), QSize(140, 100), false, false);   // 20261019 ZJH 工位节点栏（最小宽 140 = RailBar 自己的下限，评审 A-5：比部件下限小时运行时会被撑开压到邻居）
    vec << builtin(PanelId::kAlarm,   QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "报警"),       QSize(400, 200), QSize(200, 80),  false, true);   // 20261019 ZJH 报警
    vec << builtin(PanelId::kLog,     QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "日志"),       QSize(400, 200), QSize(200, 80),  false, false);   // 20261019 ZJH 日志
    vec << builtin(PanelId::kHistory, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "历史"),       QSize(300, 400), QSize(200, 150), false, true);   // 20261019 ZJH 历史与 NG 墙
    vec << builtin(PanelId::kAsmBoard,  QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "装配看板"), QSize(300, 600), QSize(200, 200), false, true);   // 20261019 ZJH 装配看板
    vec << builtin(PanelId::kTplStatus, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "模板状态"), QSize(300, 200), QSize(160, 100), false, true);   // 20261019 ZJH 模板状态
    // 20261022 ZJH 界面 P1-b：右栏页签——把模板状态 / 历史 / 报警里**这个视图没单独摆**的几块收成页签（单独摆了的不进页签）
    vec << builtin(PanelId::kSideTabs,  QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "右栏页签"), QSize(300, 200), QSize(200, 120), false, true);
    // 20261109 ZJH CPK 统计 P1：过程能力表（出厂不单独摆、进右栏页签最后一页；现场要就从控件库单独摆出来）
    vec << builtin(PanelId::kCpk,       QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "CPK"),      QSize(400, 300), QSize(240, 120), false, true);

    // ---- 数据可视化 ----
    // 20261019 ZJH 数值：一个检查项的当前值放大显示（旧「数值」，同键同属性）
    vec << instance(PanelId::kNumeric, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "数值"),
                    QSize(300, 200), QSize(80, 50), false, true,   // 20261019 ZJH 缺省 300 × 200、最小 80 × 50；数据类
                    {stationProp(), sourceProp(QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "结果键")), labelProp()});   // 20261019 ZJH 属性：工位、结果键、标题
    // 20261019 ZJH 正常 / 异常：工位或某一项的 OK / NG 大灯（旧「指示灯」，MERLIC 叫「正常 / 异常」；结果键空 = 整个工位的判定）
    vec << instance(PanelId::kIndicator, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "正常 / 异常"),
                    QSize(200, 200), QSize(60, 60), false, true,   // 20261019 ZJH 缺省 200 × 200、最小 60 × 60（= IndicatorPanel 自己的下限，评审 A-5）；数据类
                    {stationProp(), sourceProp(QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "结果键")), labelProp(),   // 20261019 ZJH 属性：工位、结果键（空 = 整个工位）、标题
                     exposeProp()});   // 20261019 ZJH Q14c：开放项（非空时盖过工位 / 结果键：真 / 非 0 绿、假 / 0 红）
    // 20261019 ZJH 图像显示：只盯一个工位的画面（旧「单工位画面」，里面是一个 StationTile——原生 HALCON 窗口）
    vec << instance(PanelId::kView, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "图像显示"),
                    QSize(400, 300), QSize(120, 90), true, true, {stationProp()});   // 20261019 ZJH 缺省 400 × 300、最小 120 × 90；图像类 + 数据类；属性：工位
    // ---- Q14e（设计 docs/superpowers/specs/2026-10-19-quartz-q14e-dataviz-design.md R2 / R3，照 MERLIC）----
    // 20261019 ZJH 表格：行 × 列；每格可写固定文字、可连开放项（多值从这一格起往后铺）；首行表头一套色
    {
        UiPropSpec cells;   // 20261019 ZJH 单元格清单
        cells.szKey = "cells";   // 20261019 ZJH 存盘键
        cells.eType = UiPropType::Cells;   // 20261019 ZJH 类型：表格单元格
        cells.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "单元格");   // 20261019 ZJH 显示名
        cells.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
        cells.defVal = QVariantList();   // 20261019 ZJH 缺省一格都没写
        UiPropSpec rows = intProp("rows", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "行数"), 2, 1, 50);   // 20261019 ZJH 行数 1–50，缺省 2
        rows.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 行列跟单元格放一组
        UiPropSpec cols = intProp("cols", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "列数"), 3, 1, 20);   // 20261019 ZJH 列数 1–20，缺省 3
        cols.szGroup = rows.szGroup;   // 20261019 ZJH 同上
        vec << instance("table", UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "表格"),   // 20261019 ZJH 表格：数据可视化一类
                        QSize(360, 100), QSize(60, 20), false, true,   // 20261019 ZJH 缺省 360 × 100、最小 60 × 20（同 MERLIC）；数据类
                        {rows, cols, cells,   // 20261019 ZJH 行数、列数、单元格（单元格按行列收拾，行列要排在前面）
                         enumProp("orientation", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "排列"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定"),   // 20261019 ZJH 多值往哪铺
                                  {QStringLiteral("horizontal"), QStringLiteral("vertical")},   // 20261019 ZJH 存盘值
                                  {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "水平"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "垂直")}),   // 20261019 ZJH 显示名（同执行控制的排列）
                         intProp("decimals", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "小数位数"), 2, 0, 6),   // 20261019 ZJH 小数位 0–6，缺省 2（同 MERLIC 固定两位）
                         boolProp("header", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "首行为表头"), true),   // 20261019 ZJH 首行表头（缺省是）
                         intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72),   // 20261019 ZJH 字号 6–72，缺省 12
                         [] { UiPropSpec a = alignProp("align", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对齐"), false); a.defVal = QStringLiteral("left"); return a; }(),   // 20261019 ZJH 对齐（缺省靠左，同 MERLIC）
                         colorProp("headerBg", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "表头底色")),   // 20261019 ZJH 表头底色（空 = 主题主色）
                         colorProp("headerColor", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "表头字色")),   // 20261019 ZJH 表头字色（空 = 主色上的字色）
                         colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色")),   // 20261019 ZJH 表体底色（空 = 主题面板色）
                         colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 表体字色（空 = 主题文字色）
                         colorProp("gridColor", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "格线色"))});   // 20261019 ZJH 格线色（空 = 主题边框色）
    }
    // 20261019 ZJH 函数图：最多 4 条曲线（开放结果）；数据来源最近 N 件 / 本件的多个值；Y 自动 / 固定；上下边界
    {
        const char* szData = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "数据");   // 20261019 ZJH 「数据」组
        const char* szAxis = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "坐标");   // 20261019 ZJH 「坐标」组
        UiPropSpec count = intProp("count", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "件数"), 100, 10, 2000);   // 20261019 ZJH 最近 N 件的 N
        count.szGroup = szData;   // 20261019 ZJH 归「数据」组
        UiPropSpec autoY = boolProp("autoY", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "自动量程"), true);   // 20261019 ZJH 自动量程（缺省是）
        autoY.szGroup = szAxis;   // 20261019 ZJH 归「坐标」组
        UiPropSpec limits = boolProp("limits", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "显示边界"), false);   // 20261019 ZJH 显示上下边界（缺省否）
        limits.szGroup = szAxis;   // 20261019 ZJH 归「坐标」组
        UiPropSpec title = textProp("title", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "标题"));   // 20261019 ZJH 标题
        UiPropSpec xLabel = textProp("xLabel", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "X 轴标签"));   // 20261019 ZJH X 轴标签
        UiPropSpec yLabel = textProp("yLabel", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "Y 轴标签"));   // 20261019 ZJH Y 轴标签
        UiPropSpec lowerLabel = textProp("lowerLabel", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "下边界标签"));   // 20261019 ZJH 下边界标签
        UiPropSpec upperLabel = textProp("upperLabel", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "上边界标签"));   // 20261019 ZJH 上边界标签
        lowerLabel.szGroup = upperLabel.szGroup = szAxis;   // 20261019 ZJH 边界标签归「坐标」组
        vec << instance("functionPlot", UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "函数图"),   // 20261019 ZJH 函数图：数据可视化一类
                        QSize(500, 250), QSize(280, 180), false, true,   // 20261019 ZJH 缺省 500 × 250、最小 280 × 180（同 MERLIC）；数据类
                        {exposePropAs("curve1", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 1")), colorProp("color1", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 1 颜色")),
                         exposePropAs("curve2", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 2")), colorProp("color2", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 2 颜色")),
                         exposePropAs("curve3", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 3")), colorProp("color3", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 3 颜色")),
                         exposePropAs("curve4", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 4")), colorProp("color4", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "曲线 4 颜色")),
                         enumProp("source", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "数据来源"), szData,   // 20261019 ZJH 数据来源
                                  {QStringLiteral("history"), QStringLiteral("values")},   // 20261019 ZJH 存盘值
                                  {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "最近 N 件"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "本件的多个值")}),   // 20261019 ZJH 显示名
                         count, autoY,   // 20261019 ZJH 件数、自动量程
                         realProp("yMin", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "Y 下限"), szAxis, 0.0, -1e9, 1e9, 3),   // 20261019 ZJH 固定量程下
                         realProp("yMax", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "Y 上限"), szAxis, 100.0, -1e9, 1e9, 3),   // 20261019 ZJH 固定量程上
                         limits,   // 20261019 ZJH 显示边界
                         realProp("lower", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "下边界"), szAxis, 0.0, -1e9, 1e9, 3),   // 20261019 ZJH 下边界
                         realProp("upper", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "上边界"), szAxis, 100.0, -1e9, 1e9, 3),   // 20261019 ZJH 上边界
                         lowerLabel, upperLabel, title, xLabel, yLabel,   // 20261019 ZJH 标签与标题
                         intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 10, 6, 40)});   // 20261019 ZJH 字号 6–40，缺省 10
    }
    // 20261019 ZJH 标签：一段静态文字（标注、分区标题）。背景空 = 透明（不像矩形那样跟主题填面板色：标签多半是叠在矩形或面板上的字）
    {
        UiPropSpec text;                                            // 20261019 ZJH 显示的文字
        text.szKey = "text";   // 20261019 ZJH 存盘键
        text.eType = UiPropType::Text;   // 20261019 ZJH 类型：单行文字
        text.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字");   // 20261019 ZJH 显示名「文字」
        text.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字");   // 20261019 ZJH 归「文字」组
        text.defVal = QCoreApplication::translate("quartz::ui::UiCatalog", "标签");   // 20261019 ZJH 新插入的标签先显示「标签」两个字（空白的标签在工作区里找不着）
        UiPropSpec bold;                                            // 20261019 ZJH 加粗
        bold.szKey = "bold";   // 20261019 ZJH 存盘键
        bold.eType = UiPropType::Bool;   // 20261019 ZJH 类型：勾选
        bold.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "加粗");   // 20261019 ZJH 显示名「加粗」
        bold.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
        bold.defVal = false;                                        // 20261019 ZJH 缺省不加粗
        UiPropSpec align;                                           // 20261019 ZJH 水平对齐
        align.szKey = "align";   // 20261019 ZJH 存盘键
        align.eType = UiPropType::Enum;   // 20261019 ZJH 类型：枚举
        align.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对齐");   // 20261019 ZJH 显示名「对齐」
        align.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
        align.defVal = QStringLiteral("left");                      // 20261019 ZJH 缺省靠左
        align.lstEnumKeys = {QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right")};   // 20261019 ZJH 存盘值：左 / 中 / 右
        align.vecEnumTitles = {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠左"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "居中"),   // 20261019 ZJH 显示名（与存盘值一一对应）
                               QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "靠右")};   // 20261019 ZJH 第三项：靠右
        vec << instance("label", UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "标签"),   // 20261019 ZJH 标签：数据可视化一类
                        QSize(160, 40), QSize(16, 12), false, false,   // 20261019 ZJH 缺省 160 × 40、最小 16 × 12
                        {text, intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72), bold,   // 20261019 ZJH 属性：文字、字号（6–72，缺省 12）、加粗
                         colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")), align,   // 20261019 ZJH 文字色、对齐
                         colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色")),   // 20261019 ZJH 背景色（空 = 透明）
                         exposeProp(),   // 20261019 ZJH Q14c：连开放项（空 = 静态文字；连了显示此刻的值）
                         intProp("decimals", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "小数位数"), 3, 0, 8)});   // 20261019 ZJH Q14c：小数的位数 0–8（缺省 3）
    }

    // ---- 交互 ----
    // 20261019 ZJH 按钮：顶栏里本来就有的动作放大摆到画面里（旧「按钮」，同键同属性）
    {
        UiPropSpec action;                                          // 20261019 ZJH 按下去做什么
        action.szKey = "action";                                    // 20261019 ZJH 与旧布局 config 同键
        action.eType = UiPropType::Action;   // 20261019 ZJH 类型：动作下拉
        action.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "动作");   // 20261019 ZJH 显示名「动作」
        action.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
        action.defVal = actionKey(BoundAction::ToggleRun);          // 20261019 ZJH 缺省启停（现场最常放大的那个）
        // 20261019 ZJH Q14b（设计 R6）：金标巡检巡哪个工位——只有动作是「金标巡检」时用；空 = 精度体检工位表里的第一个
        UiPropSpec patrol = stationProp();   // 20261019 ZJH 工位下拉（与数值 / 灯的工位同一种编辑器，同键 station）
        patrol.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "巡检工位");   // 20261019 ZJH 显示名写明只给巡检用
        vec << instance(PanelId::kButton, UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "按钮"),   // 20261019 ZJH 按钮：交互一类
                        QSize(200, 80), QSize(60, 30), false, false, {action, labelProp(), patrol});   // 20261019 ZJH 缺省 200 × 80、最小 60 × 30；属性：动作、标题、巡检工位
    }
    // 20261019 ZJH Q14b（设计 R4）：接管开关——拨动开关，开 = 已接管（照 MERLIC「写入权限」；产线受控时才能拨）
    vec << instance("takeOver", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "接管"),
                    QSize(80, 40), QSize(40, 20), false, false,   // 20261019 ZJH 缺省 80 × 40、最小 40 × 20（同 MERLIC）
                    {colorProp("bgOn", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "接管时底色")),   // 20261019 ZJH 开（已接管）的底色（20261028 ZJH P3-e：缺省空 = 主题 OK 色）
                     colorProp("bgOff", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "未接管时底色")),   // 20261019 ZJH 关的底色（20261028 ZJH P3-e：缺省空 = 主题次要字色）
                     colorProp("handle", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "句柄色"))});   // 20261019 ZJH 句柄色（20261028 ZJH P3-e：缺省空 = 彩底白字）
    // 20261019 ZJH Q14c（设计 R1 / §2，照 MERLIC 同名控件）：改开放参数的三种控件
    // 20261019 ZJH 数字调整框：开放参数（INT / DINT / REAL 且规格是数）；范围取参数规格
    vec << instance("paramSpin", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "数字调整框"),
                    QSize(200, 50), QSize(80, 40), false, false,   // 20261019 ZJH 缺省 200 × 50、最小 80 × 40（同 MERLIC）
                    {exposeProp(), intProp("decimals", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "小数位数"), 4, 0, 8),   // 20261019 ZJH 开放项、小数位数（只对小数，缺省 4）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 14, 6, 72),   // 20261019 ZJH 字号 6–72，缺省 14
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 文字色（空 = 主题）
                     colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色"))});   // 20261019 ZJH 背景色（空 = 主题）
    // 20261019 ZJH 复选框：开放参数 BOOL；文字空 = 开放项名
    vec << instance("paramCheck", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "复选框"),
                    QSize(180, 40), QSize(32, 32), false, false,   // 20261019 ZJH 缺省 180 × 40、最小 32 × 32（同 MERLIC）
                    {exposeProp(), textProp("text", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字")),   // 20261019 ZJH 开放项、文字（空 = 开放项名）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72),   // 20261019 ZJH 字号 6–72，缺省 12
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色"))});   // 20261019 ZJH 文字色（空 = 主题）
    // 20261019 ZJH 组合框：开放参数（BOOL 以外）；值清单 = 自定义（值=显示;…）优先、空 = 参数的选项表
    vec << instance("paramCombo", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "组合框"),
                    QSize(180, 50), QSize(80, 40), false, false,   // 20261019 ZJH 缺省 180 × 50、最小 80 × 40（同 MERLIC）
                    {exposeProp(), textProp("items", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "值清单")),   // 20261019 ZJH 开放项、自定义值清单
                     boolProp("readOnly", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "只读"), false),   // 20261019 ZJH 只读（缺省可选）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72)});   // 20261019 ZJH 字号 6–72，缺省 12
    // ---- Q14f（设计 docs/superpowers/specs/2026-10-19-quartz-q14f-interact-design.md R1–R6，照 MERLIC 同名控件）----
    // 20261019 ZJH 单选按钮组：开放参数（BOOL 以外）；值清单同组合框（自定义优先）；一项一行
    vec << instance("paramRadio", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "单选按钮组"),
                    QSize(200, 78), QSize(38, 38), false, false,   // 20261019 ZJH 缺省 200 × 78、最小 38 × 38（同 MERLIC）
                    {exposeProp(), textProp("items", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "值清单")),   // 20261019 ZJH 开放项、自定义值清单
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72),   // 20261019 ZJH 字号
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 文字色（空 = 主题）
                     intProp("rowPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "行高"), 30, 10, 200),   // 20261019 ZJH 一项的高（同 MERLIC 标签高 30）
                     intProp("gapPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "行间隔"), 10, 0, 100),   // 20261019 ZJH 项之间（同 MERLIC 10）
                     [] { UiPropSpec a = alignProp("align", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对齐"), false); a.defVal = QStringLiteral("left"); return a; }()});   // 20261019 ZJH 对齐（缺省靠左）
    // 20261019 ZJH 滑动条：开放参数（同调整框：数字、规格有上下限）；量程取规格
    vec << instance("paramSlider", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "滑动条"),
                    QSize(240, 28), QSize(40, 20), false, false,   // 20261019 ZJH 缺省 240 × 28、最小 40 × 20（同 MERLIC）
                    {exposeProp(), colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色")),   // 20261019 ZJH 开放项、槽的底色（空 = 主题）
                     colorProp("handleColor", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "句柄色"))});   // 20261019 ZJH 句柄色（空 = 主题）
    // 20261019 ZJH 文本框：开放参数（文字、或数字）；显示方案值、打字回车 / 离开交；编辑时活动底色
    vec << instance("paramText", UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文本框"),
                    QSize(200, 40), QSize(30, 30), false, false,   // 20261019 ZJH 缺省 200 × 40、最小 30 × 30（同 MERLIC）
                    {exposeProp(), intProp("decimals", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "小数位数"), 4, 0, 8),   // 20261019 ZJH 开放项、小数位（缺省 4，同 MERLIC）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72),   // 20261019 ZJH 字号
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 文字色
                     colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色")),   // 20261019 ZJH 平时的底色
                     colorProp("activeBackground", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "编辑时底色")),   // 20261019 ZJH 编辑时的底色（同 MERLIC 活动背景色）
                     [] { UiPropSpec a = alignProp("align", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对齐"), false); a.defVal = QStringLiteral("left"); return a; }()});   // 20261019 ZJH 对齐（缺省靠左）

    // ---- 视图选择（Q14d，设计 docs/superpowers/specs/2026-10-19-quartz-q14d-views-design.md R5 / R6，照 MERLIC）----
    // 20261019 ZJH 对话框按钮：把另一个视图弹成对话框（标题 = 视图名、尺寸 = 视图工作区）；目标空 = 关闭它所在的对话框
    {
        UiPropSpec text = textProp("text", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字"));   // 20261019 ZJH 按钮上的字
        text.defVal = QCoreApplication::translate("quartz::ui::UiCatalog", "对话框");   // 20261019 ZJH 新插入的先写「对话框」（空白按钮找不着）
        vec << instance("dialogButton", UiCategory::ViewSelect, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对话框按钮"),   // 20261019 ZJH 对话框按钮：视图选择一类
                        QSize(150, 50), QSize(20, 20), false, false,   // 20261019 ZJH 缺省 150 × 50、最小 20 × 20（同 MERLIC）
                        {text, viewProp("target", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "目标视图")),   // 20261019 ZJH 文字、目标视图（空 = 关闭本对话框）
                         boolProp("modal", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "模态"), true),   // 20261019 ZJH 模态（缺省是，同 MERLIC）
                         intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 14, 6, 72),   // 20261019 ZJH 字号 6–72，缺省 14
                         colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 文字色（空 = 主题）
                         colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色"))});   // 20261019 ZJH 背景色（空 = 跟主题的按钮样式）
    }
    // 20261019 ZJH 选项卡视图：几个视图做成页签（页签名 = 视图名，不能访问的不显示，启动显示第一个）
    vec << instance("tabView", UiCategory::ViewSelect, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "选项卡视图"),
                    QSize(600, 400), QSize(60, 20), false, false,   // 20261019 ZJH 缺省 600 × 400、最小 60 × 20（MERLIC 最小同）
                    {viewListProp("views", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "选定的视图")),   // 20261019 ZJH 选定的视图（有序）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 12, 6, 72),   // 20261019 ZJH 页签字号
                     colorProp("activeColor", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "活动页签色"))});   // 20261019 ZJH 活动页签底色（空 = 主题主色）
    // 20261019 ZJH Q14g（R6）：语言选择——一个下拉列程序认得的语言；选了用户文字当场换、程序文字下次启动换（同 MERLIC 视图选择类）
    vec << instance("languageSelect", UiCategory::ViewSelect, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "语言选择"),
                    QSize(180, 50), QSize(80, 40), false, false,   // 20261019 ZJH 缺省 180 × 50、最小 80 × 40（同 MERLIC）
                    {intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 14, 6, 72),   // 20261019 ZJH 字号
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 文字色（空 = 主题）
                     colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色"))});   // 20261019 ZJH 背景色（空 = 主题）；不做对齐（取舍 T1-h）

    // ---- 样式 ----
    // 20261019 ZJH 矩形：当底框 / 分区用（叠放在其它控件下面，R2）。填充、边框空 = 跟主题（面板色 / 边框色）
    vec << instance("rect", UiCategory::Style, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "矩形"),
                    QSize(200, 120), QSize(4, 4), false, false,   // 20261019 ZJH 缺省 200 × 120、最小 4 × 4
                    {colorProp("fill", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "填充色")),   // 20261019 ZJH 填充色（空 = 主题面板色）
                     colorProp("border", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "边框色")),   // 20261019 ZJH 边框色（空 = 主题边框色）
                     intProp("borderPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "边框宽"), 1, 0, 20),   // 20261019 ZJH 边框宽 0–20，缺省 1
                     intProp("radiusPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "圆角"), 6, 0, 100)});   // 20261019 ZJH 圆角 0–100，缺省 6
    // 20261019 ZJH Q14e（R6）：图片框——一张静态图（徽标等）；图拷进方案资产目录、存相对路径
    {
        UiPropSpec image;   // 20261019 ZJH 图片
        image.szKey = "image";   // 20261019 ZJH 存盘键
        image.eType = UiPropType::Image;   // 20261019 ZJH 类型：图片
        image.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "图片");   // 20261019 ZJH 显示名
        image.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "绑定");   // 20261019 ZJH 归「绑定」组
        image.defVal = QString();   // 20261019 ZJH 缺省没有图
        vec << instance("pictureBox", UiCategory::Style, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "图片框"),   // 20261019 ZJH 图片框：样式一类（同 MERLIC）
                        QSize(150, 150), QSize(1, 1), false, false,   // 20261019 ZJH 缺省 150 × 150、最小 1 × 1（同 MERLIC）
                        {image, enumProp("fit", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "缩放方式"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式"),   // 20261019 ZJH 缩放方式
                                         {QStringLiteral("keep"), QStringLiteral("stretch"), QStringLiteral("original")},   // 20261019 ZJH 存盘值
                                         {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "保持比例"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "拉伸"),   // 20261019 ZJH 显示名
                                          QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "原尺寸")})});   // 20261019 ZJH 第三项：原尺寸
    }

    // ---- 系统（Q14b，设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R1–R3）：产线运行时的控制与状态 ----
    // 20261019 ZJH 执行控制：两颗圆按钮——单次运行、连续运行（运行中变停止、出错 / 停机变复位，与顶栏启停同一份规则）
    {
        UiPropSpec layout;                                          // 20261019 ZJH 两颗按钮怎么排
        layout.szKey = "layout";   // 20261019 ZJH 存盘键
        layout.eType = UiPropType::Enum;   // 20261019 ZJH 类型：枚举
        layout.szTitle = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "排列");   // 20261019 ZJH 显示名「排列」
        layout.szGroup = QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 归「样式」组
        layout.defVal = QStringLiteral("horizontal");               // 20261019 ZJH 缺省水平（同 MERLIC）
        layout.lstEnumKeys = {QStringLiteral("horizontal"), QStringLiteral("vertical")};   // 20261019 ZJH 存盘值：水平 / 垂直
        layout.vecEnumTitles = {QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "水平"), QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "垂直")};   // 20261019 ZJH 显示名
        vec << instance("runControl", UiCategory::System, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "执行控制"),   // 20261019 ZJH 执行控制：系统一类
                        QSize(180, 80), QSize(50, 20), false, false,   // 20261019 ZJH 缺省 180 × 80、最小 50 × 20（同 MERLIC）
                        {layout, boolProp("showSingle", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "显示运行一次"), true),   // 20261019 ZJH 属性：排列、显示运行一次（缺省显示）
                         colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色"))});   // 20261019 ZJH 背景色（空 = 主题面板色）
    }
    // 20261019 ZJH 执行状态：圆角字块。运行 / 停止两套字与底色可配；出错 / 停机 / 忙用主题色、不给配（R3：配了可能把出错配成绿色）
    vec << instance("lineState", UiCategory::System, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "执行状态"),
                    QSize(180, 55), QSize(60, 40), false, false,   // 20261019 ZJH 缺省 180 × 55、最小 60 × 40（同 MERLIC）
                    {textProp("textRunning", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "运行时文字")),   // 20261019 ZJH 运行中 / 单次运行时显示的字（空 = 状态字）
                     textProp("textStopped", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "停止时文字")),   // 20261019 ZJH 就绪 / 未装配时显示的字（空 = 状态字）
                     colorProp("bgRunning", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "运行时底色")),   // 20261019 ZJH 运行那套的底色（20261028 ZJH P3-e：缺省空 = 主题 OK 色，原 MERLIC 绿）
                     colorProp("bgStopped", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "停止时底色")),   // 20261019 ZJH 停止那套的底色（20261028 ZJH P3-e：缺省空 = 主题面板色，原 MERLIC 灰）
                     colorProp("color", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "文字色")),   // 20261019 ZJH 运行 / 停止两套的字色（空 = 跟底色：彩底白字、面板底主题字色）
                     intProp("fontPt", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "字号"), 20, 6, 72),   // 20261019 ZJH 字号 6–72，缺省 20（同 MERLIC）
                     boolProp("bold", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "加粗"), false),   // 20261019 ZJH 加粗（缺省不加粗）
                     alignProp("align", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "水平对齐"), false),   // 20261019 ZJH 水平对齐（缺省居中）
                     alignProp("valign", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "垂直对齐"), true)});   // 20261019 ZJH 垂直对齐（缺省居中）
    return vec;   // 20261019 ZJH 返回整张种类表
}

// 20261019 ZJH 值是不是数（JSON 读回来的整数是 double，界面写进来的是 int）
bool isNumber(const QVariant& v) {
    const int nType = v.typeId();   // 20261019 ZJH 值的元类型
    return nType == QMetaType::Int || nType == QMetaType::LongLong || nType == QMetaType::UInt   // 20261019 ZJH 整型几种
        || nType == QMetaType::ULongLong || nType == QMetaType::Double || nType == QMetaType::Float;   // 20261019 ZJH 几种数值类型都认
}

}   // namespace

// 20261019 ZJH 全部种类（见头文件）
const QVector<UiKindSpec>& uiKinds() {
    static const QVector<UiKindSpec> s_vecKinds = buildKinds();   // 20261019 ZJH 第一次用时建好，之后只读（函数内静态，线程安全初始化）
    return s_vecKinds;                                            // 20261019 ZJH 返回种类表
}

// 20261019 ZJH 按种类键找规格（见头文件）
const UiKindSpec* uiKindSpec(const QString& strKind) {
    for (const UiKindSpec& k : uiKinds()) {   // 20261019 ZJH 种类二三十个，线性找足够
        if (k.strKind == strKind) return &k;  // 20261019 ZJH 找到：返回规格
    }
    return nullptr;   // 20261019 ZJH 认不出：未知种类
}

// 20261019 ZJH 种类的属性规格（见头文件）
const UiPropSpec* uiPropSpec(const QString& strKind, const QString& strKey) {
    const UiKindSpec* pKind = uiKindSpec(strKind);   // 20261019 ZJH 先找种类
    if (!pKind) return nullptr;                      // 20261019 ZJH 未知种类：没有属性规格
    for (const UiPropSpec& p : pKind->vecProps) {    // 20261019 ZJH 在它的属性表里按键找
        if (strKey == QLatin1String(p.szKey)) return &p;   // 20261019 ZJH 找到：返回属性规格
    }
    return nullptr;   // 20261019 ZJH 规格里没有这个键（比本版新的键）
}

// 20261019 ZJH 有控件的类目（见头文件）
QVector<UiCategory> uiCategories() {
    QVector<UiCategory> vec;   // 20261019 ZJH 有控件的类目
    // 20261019 ZJH 控件库顺序（Q14b 设计 R1：系统排第一，同 MERLIC；枚举值追加在末尾，顺序在这里另定）
    // 20261019 ZJH Q14d：视图选择排在交互之后、样式之前（同 MERLIC）
    for (UiCategory c : {UiCategory::System, UiCategory::Panels, UiCategory::DataViz, UiCategory::Interact, UiCategory::ViewSelect, UiCategory::Style}) {
        for (const UiKindSpec& k : uiKinds()) {   // 20261019 ZJH 这一类有没有控件
            if (k.eCategory != c) continue;   // 20261019 ZJH 不是这一类
            vec << c;                         // 20261019 ZJH 这一类至少有一个控件：列出来
            break;                            // 20261019 ZJH 一类只列一次
        }
    }
    return vec;   // 20261019 ZJH 返回类目表
}

// 20261019 ZJH 种类显示名（见头文件）
QString uiKindTitle(const QString& strKind) {
    if (const UiKindSpec* pKind = uiKindSpec(strKind)) return QCoreApplication::translate(kCtx, pKind->szTitle);   // 20261019 ZJH 认得：现翻
    return strKind;   // 20261019 ZJH 认不出：返回键本身（见头注）
}

// 20261019 ZJH 类目显示名（见头文件）
QString uiCategoryTitle(UiCategory eCategory) {
    switch (eCategory) {   // 20261019 ZJH 六个类目的显示名
    case UiCategory::System:   return QCoreApplication::translate("quartz::ui::UiCatalog", "系统");   // 20261019 ZJH Q14b：系统（执行控制、执行状态）
    case UiCategory::Panels:   return QCoreApplication::translate("quartz::ui::UiCatalog", "运行面板");   // 20261019 ZJH 运行面板
    case UiCategory::DataViz:  return QCoreApplication::translate("quartz::ui::UiCatalog", "数据可视化");   // 20261019 ZJH 数据可视化
    case UiCategory::Interact: return QCoreApplication::translate("quartz::ui::UiCatalog", "交互");   // 20261019 ZJH 交互
    case UiCategory::Style:    return QCoreApplication::translate("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 样式
    case UiCategory::ViewSelect: return QCoreApplication::translate("quartz::ui::UiCatalog", "视图选择");   // 20261019 ZJH Q14d：视图选择（对话框按钮、选项卡视图）
    }
    return QString();   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261019 ZJH 属性显示名（见头文件）
QString uiPropTitle(const UiPropSpec& spec) {
    return QCoreApplication::translate(kCtx, spec.szTitle);   // 20261019 ZJH 属性显示名现翻
}

// 20261019 ZJH 属性分组显示名（见头文件）
QString uiPropGroupTitle(const UiPropSpec& spec) {
    return QCoreApplication::translate(kCtx, spec.szGroup);   // 20261019 ZJH 分组显示名现翻
}

// 20261019 ZJH 枚举项显示名（见头文件）
QString uiEnumTitle(const UiPropSpec& spec, int nIndex) {
    if (nIndex < 0 || nIndex >= spec.vecEnumTitles.size()) return QString();   // 20261019 ZJH 越界：空串
    return QCoreApplication::translate(kCtx, spec.vecEnumTitles.at(nIndex));     // 20261019 ZJH 第 nIndex 项的显示名
}

// 20261019 ZJH 颜色字合不合法（见头文件）
bool uiValidColor(const QString& str) {
    static const QRegularExpression s_reColor(QStringLiteral("^#[0-9a-f]{6}$"));   // 20261019 ZJH 只认 #rrggbb（先统一成小写再比）
    const QString strNorm = str.trimmed().toLower();                               // 20261019 ZJH 去空白、统一小写
    return strNorm.isEmpty() || s_reColor.match(strNorm).hasMatch();               // 20261019 ZJH 空 = 跟主题，也合法
}

// 20261019 ZJH 收拾一个属性值（见头文件）
QVariant uiNormalizeProp(const UiPropSpec& spec, const QVariant& v) {
    switch (spec.eType) {   // 20261019 ZJH 按类型收拾
    case UiPropType::Int:   // 20261019 ZJH 整数
        // 20261019 ZJH 数：四舍五入取整再钳进范围（JSON 读回来是 double）；不是数取缺省
        if (!isNumber(v)) return spec.defVal;
        return qBound(spec.nMin, qRound(v.toDouble()), spec.nMax);   // 20261019 ZJH 钳进 [nMin, nMax]
    case UiPropType::Bool:   // 20261019 ZJH 布尔
        if (v.typeId() != QMetaType::Bool) return spec.defVal;   // 20261019 ZJH 不是布尔取缺省（不把 "false" 字符串当真）
        return v.toBool();                                        // 20261019 ZJH 返回布尔值
    case UiPropType::Color: {   // 20261019 ZJH 颜色
        if (v.typeId() != QMetaType::QString) return spec.defVal;   // 20261019 ZJH 不是字符串取缺省
        const QString str = v.toString().trimmed().toLower();       // 20261019 ZJH 统一成小写（存盘稳定）
        if (str.isEmpty()) return QString();                         // 20261019 ZJH 空 = 跟主题
        return uiValidColor(str) ? QVariant(str) : spec.defVal;   // 20261019 ZJH 格式不对取缺省（判据与编辑时拒写同一个）
    }
    case UiPropType::Enum:   // 20261019 ZJH 枚举
        // 20261019 ZJH 枚举：存盘值在表里才认
        if (v.typeId() != QMetaType::QString || !spec.lstEnumKeys.contains(v.toString())) return spec.defVal;
        return v.toString();   // 20261019 ZJH 在表里：原样
    case UiPropType::Action: {   // 20261019 ZJH 按钮动作
        BoundAction a;   // 20261019 ZJH 认得的动作键才收
        if (v.typeId() != QMetaType::QString || !actionFromKey(v.toString(), &a)) return spec.defVal;   // 20261019 ZJH 不是字符串或认不出：取缺省
        return v.toString();   // 20261019 ZJH 认得：原样
    }
    case UiPropType::Text:   // 20261019 ZJH 文字
    case UiPropType::Station:   // 20261019 ZJH 工位
    case UiPropType::Source:   // 20261019 ZJH 结果键
    case UiPropType::Expose:   // 20261019 ZJH Q14c：开放项名
    case UiPropType::View:     // 20261019 ZJH Q14d：视图编号（指向不存在的视图时运行画面灰着说找不到）
        if (v.typeId() != QMetaType::QString) return spec.defVal;   // 20261019 ZJH 文字类：不是字符串取缺省
        return v.toString();                                        // 20261019 ZJH 原样（工位 / 结果键可以是手填的任意字）
    case UiPropType::Real: {   // 20261019 ZJH Q14e：小数——数值、有限才收，钳进范围
        bool bOk = false;   // 20261019 ZJH 转得成数
        const double d = v.toDouble(&bOk);   // 20261019 ZJH 转
        const bool bNumber = v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Int || v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Float;   // 20261019 ZJH 是数（不收文字里的数）
        if (!bNumber || !bOk || !std::isfinite(d)) return spec.defVal;   // 20261019 ZJH 不是数 / 非有限：取缺省
        return std::clamp(d, spec.dMin, spec.dMax);   // 20261019 ZJH 钳进范围
    }
    case UiPropType::Image: {   // 20261019 ZJH Q14e：图片路径——字符串、去空白、统一正斜杠
        if (v.typeId() != QMetaType::QString) return spec.defVal;   // 20261019 ZJH 不是字符串取缺省
        return QDir::fromNativeSeparators(v.toString().trimmed());   // 20261019 ZJH 收拾
    }
    case UiPropType::Cells: {   // 20261019 ZJH Q14e：表格单元格——这里只认列表；行列范围在 uiNormalizeProps 里按同一控件的 rows / cols 收拾
        if (v.typeId() != QMetaType::QVariantList) return spec.defVal;   // 20261019 ZJH 不是列表取缺省
        return uiTableCellsToProp(uiTableCellsFromProp(v, 1000, 1000));   // 20261019 ZJH 先按大范围收拾（丢读不出 / 重复 / 空格）
    }
    case UiPropType::ViewList: {   // 20261019 ZJH Q14d：视图清单——只留字符串、去空白、去空、去重（先后不动）
        if (v.typeId() != QMetaType::QStringList && v.typeId() != QMetaType::QVariantList) return spec.defVal;   // 20261019 ZJH 不是列表取缺省
        QStringList lst;   // 20261019 ZJH 收拾好的
        for (const QVariant& e : v.toList()) {   // 20261019 ZJH 逐项（JSON 读回来是 QVariantList）
            if (e.typeId() != QMetaType::QString) continue;   // 20261019 ZJH 不是字符串：丢
            const QString str = e.toString().trimmed();   // 20261019 ZJH 去空白
            if (!str.isEmpty() && !lst.contains(str)) lst << str;   // 20261019 ZJH 非空且第一次出现才收
        }
        return lst;   // 20261019 ZJH 交回
    }
    }
    return spec.defVal;   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261019 ZJH 收拾一个控件的整份属性（见头文件）
QVariantMap uiNormalizeProps(const QString& strKind, const QVariantMap& mapProps) {
    const UiKindSpec* pKind = uiKindSpec(strKind);   // 20261019 ZJH 种类规格
    if (!pKind) return mapProps;                     // 20261019 ZJH 未知种类：整份原样（比本版新的控件写回文件不丢）
    QVariantMap out = mapProps;                      // 20261019 ZJH 先整份拷贝：规格里没有的键原样保留
    for (const UiPropSpec& p : pKind->vecProps) {    // 20261019 ZJH 规格里的每个键都收拾一遍（缺的补缺省）
        const QString strKey = QLatin1String(p.szKey);   // 20261019 ZJH 存盘键
        out.insert(strKey, uiNormalizeProp(p, mapProps.value(strKey)));   // 20261019 ZJH 缺键时 value() 是无效值 → 取缺省
    }
    for (const UiPropSpec& p : pKind->vecProps) {   // 20261019 ZJH Q14e：跨键收拾——表格单元格按同一控件的行列丢出界的
        if (p.eType != UiPropType::Cells) continue;   // 20261019 ZJH 只有单元格
        const QString strKey = QLatin1String(p.szKey);   // 20261019 ZJH 存盘键
        out.insert(strKey, uiTableCellsToProp(uiTableCellsFromProp(out.value(strKey), out.value(QStringLiteral("rows"), 1).toInt(), out.value(QStringLiteral("cols"), 1).toInt())));   // 20261019 ZJH 行列已收拾过
    }
    out = uiNormalizeI18n(strKind, out);   // 20261019 ZJH Q14g（R2 / R11）：译文只留认得的语言与此刻可翻的键（出界单元格、改没了的属性的译文跟着丢）
    return out;   // 20261019 ZJH 返回收拾好的属性
}

// 20261019 ZJH 新控件的缺省属性（见头文件）
QVariantMap uiDefaultProps(const QString& strKind) {
    return uiNormalizeProps(strKind, QVariantMap());   // 20261019 ZJH 空表收拾一遍 = 每个键取缺省
}

// 20261019 ZJH 控件的显示名（见头文件）
QString uiWidgetTitle(const QString& strKind, const QVariantMap& mapProps) {
    const UiKindSpec* pKind = uiKindSpec(strKind);   // 20261019 ZJH 种类规格
    const QString strKindTitle = uiKindTitle(strKind);   // 20261019 ZJH 种类显示名（认不出 = 键本身）
    if (!pKind || pKind->bSingleton) return strKindTitle;   // 20261019 ZJH 内建面板与未知种类：就叫种类名
    QString strBind = mapProps.value(QStringLiteral("label")).toString();   // 20261019 ZJH 有标题用标题
    if (strBind.isEmpty() && (strKind == QLatin1String("label") || strKind == QLatin1String("dialogButton")))   // 20261019 ZJH 标签、Q14d 对话框按钮用它的文字
        strBind = mapProps.value(QStringLiteral("text")).toString();   // 20261019 ZJH 续行：用它的文字
    const QString strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH Q14c：连的开放项
    // 20261019 ZJH Q14c：连了开放项的用开放项名（标签连了就不显示文字；有标题的灯照旧用标题）
    if (!strExpose.isEmpty() && (strBind.isEmpty() || strKind == QLatin1String("label"))) strBind = strExpose;
    if (strBind.isEmpty() && strKind == QLatin1String("functionPlot")) {   // 20261019 ZJH Q14e 评审 A-I5 / B-D1：函数图有标题用标题、没有用第一条曲线
        const QString strTitle = mapProps.value(QStringLiteral("title")).toString();   // 20261019 ZJH 标题
        strBind = strTitle.isEmpty() ? mapProps.value(QStringLiteral("curve1")).toString() : strTitle;   // 20261019 ZJH 标题 / 第一条曲线
    }
    if (strBind.isEmpty()) {   // 20261019 ZJH 没标题也没文字：按绑定起名
        const QString strStation = mapProps.value(QStringLiteral("station")).toString();   // 20261019 ZJH 绑的工位
        // 20261019 ZJH 绑的结果键——Q14e 评审 A-I5 / B-D1：只有规格里 source 是「结果键」的才算（函数图的 source 是数据来源枚举，拼出来是「/history」）
        const UiPropSpec* pSourceSpec = uiPropSpec(strKind, QStringLiteral("source"));   // 20261019 ZJH 这个种类 source 键的规格
        const QString strSource = (pSourceSpec && pSourceSpec->eType == UiPropType::Source) ? mapProps.value(QStringLiteral("source")).toString() : QString();   // 20261019 ZJH 是结果键才用
        const QString strAction = mapProps.value(QStringLiteral("action")).toString();     // 20261019 ZJH 绑的动作
        BoundAction a;   // 20261019 ZJH 动作键解出来的值
        if (!strAction.isEmpty() && actionFromKey(strAction, &a)) strBind = actionTitle(a);     // 20261019 ZJH 按钮：动作名
        else if (!strSource.isEmpty()) strBind = strStation + QLatin1Char('/') + strSource;      // 20261019 ZJH 数值 / 灯：工位/键
        else strBind = strStation;                                                              // 20261019 ZJH 只绑了工位
    }
    // 20261019 ZJH 「种类 · 绑定」；什么都没绑就只叫种类名
    return strBind.isEmpty() ? strKindTitle : QStringLiteral("%1 · %2").arg(strKindTitle, strBind);
}

}
