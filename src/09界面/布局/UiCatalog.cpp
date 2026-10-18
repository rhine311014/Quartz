// 20261019 ZJH Q14a：见 UiCatalog.h 头注
#include "UiCatalog.h"
#include "BoundLookup.h"    // 20261019 ZJH 按钮动作的键与显示名（actionFromKey / actionTitle）
#include "ScreenLayout.h"   // 20261019 ZJH 内建面板与旧实例种类的键（PanelId），与旧布局同名、迁移不用换算

#include <QCoreApplication>     // 20261019 ZJH 显示名现翻（QCoreApplication::translate）
#include <QMetaType>            // 20261019 ZJH 判属性值的类型（typeId）
#include <QRegularExpression>   // 20261019 ZJH 颜色值 #rrggbb 的格式

#include <utility>   // 20261019 ZJH std::move（属性表移进种类规格）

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
    // ---- 运行面板（13 块内建，R4）：缺省尺寸按「插进 1200 × 800 的工作区里能看清」取，最小尺寸按「再小就显示不全」取 ----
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
    vec << builtin(PanelId::kAlign,   QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "对位"),       QSize(300, 200), QSize(160, 100), false, true);   // 20261019 ZJH 对位面板
    vec << builtin(PanelId::kAsmBoard,  QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "装配看板"), QSize(300, 600), QSize(200, 200), false, true);   // 20261019 ZJH 装配看板
    vec << builtin(PanelId::kTplStatus, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "模板状态"), QSize(300, 200), QSize(160, 100), false, true);   // 20261019 ZJH 模板状态

    // ---- 数据可视化 ----
    // 20261019 ZJH 数值：一个检查项的当前值放大显示（旧「数值」，同键同属性）
    vec << instance(PanelId::kNumeric, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "数值"),
                    QSize(300, 200), QSize(80, 50), false, true,   // 20261019 ZJH 缺省 300 × 200、最小 80 × 50；数据类
                    {stationProp(), sourceProp(QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "结果键")), labelProp()});   // 20261019 ZJH 属性：工位、结果键、标题
    // 20261019 ZJH 正常 / 异常：工位或某一项的 OK / NG 大灯（旧「指示灯」，MERLIC 叫「正常 / 异常」；结果键空 = 整个工位的判定）
    vec << instance(PanelId::kIndicator, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "正常 / 异常"),
                    QSize(200, 200), QSize(60, 60), false, true,   // 20261019 ZJH 缺省 200 × 200、最小 60 × 60（= IndicatorPanel 自己的下限，评审 A-5）；数据类
                    {stationProp(), sourceProp(QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "结果键")), labelProp()});   // 20261019 ZJH 属性：工位、结果键（空 = 整个工位）、标题
    // 20261019 ZJH 图像显示：只盯一个工位的画面（旧「单工位画面」，里面是一个 StationTile——原生 HALCON 窗口）
    vec << instance(PanelId::kView, UiCategory::DataViz, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "图像显示"),
                    QSize(400, 300), QSize(120, 90), true, true, {stationProp()});   // 20261019 ZJH 缺省 400 × 300、最小 120 × 90；图像类 + 数据类；属性：工位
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
                         colorProp("background", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "背景色"))});   // 20261019 ZJH 背景色（空 = 透明）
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
        vec << instance(PanelId::kButton, UiCategory::Interact, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "按钮"),   // 20261019 ZJH 按钮：交互一类
                        QSize(200, 80), QSize(60, 30), false, false, {action, labelProp()});   // 20261019 ZJH 缺省 200 × 80、最小 60 × 30；属性：动作、标题
    }

    // ---- 样式 ----
    // 20261019 ZJH 矩形：当底框 / 分区用（叠放在其它控件下面，R2）。填充、边框空 = 跟主题（面板色 / 边框色）
    vec << instance("rect", UiCategory::Style, QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "矩形"),
                    QSize(200, 120), QSize(4, 4), false, false,   // 20261019 ZJH 缺省 200 × 120、最小 4 × 4
                    {colorProp("fill", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "填充色")),   // 20261019 ZJH 填充色（空 = 主题面板色）
                     colorProp("border", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "边框色")),   // 20261019 ZJH 边框色（空 = 主题边框色）
                     intProp("borderPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "边框宽"), 1, 0, 20),   // 20261019 ZJH 边框宽 0–20，缺省 1
                     intProp("radiusPx", QT_TRANSLATE_NOOP("quartz::ui::UiCatalog", "圆角"), 6, 0, 100)});   // 20261019 ZJH 圆角 0–100，缺省 6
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
    for (const UiKindSpec& k : uiKinds()) {   // 20261019 ZJH 种类不到 20 个，线性找足够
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
    for (UiCategory c : {UiCategory::Panels, UiCategory::DataViz, UiCategory::Interact, UiCategory::Style}) {   // 20261019 ZJH 按枚举顺序（即控件库顺序）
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
    switch (eCategory) {   // 20261019 ZJH 四个类目的显示名
    case UiCategory::Panels:   return QCoreApplication::translate("quartz::ui::UiCatalog", "运行面板");   // 20261019 ZJH 运行面板
    case UiCategory::DataViz:  return QCoreApplication::translate("quartz::ui::UiCatalog", "数据可视化");   // 20261019 ZJH 数据可视化
    case UiCategory::Interact: return QCoreApplication::translate("quartz::ui::UiCatalog", "交互");   // 20261019 ZJH 交互
    case UiCategory::Style:    return QCoreApplication::translate("quartz::ui::UiCatalog", "样式");   // 20261019 ZJH 样式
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
        if (v.typeId() != QMetaType::QString) return spec.defVal;   // 20261019 ZJH 文字类：不是字符串取缺省
        return v.toString();                                        // 20261019 ZJH 原样（工位 / 结果键可以是手填的任意字）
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
    if (strBind.isEmpty() && strKind == QLatin1String("label")) strBind = mapProps.value(QStringLiteral("text")).toString();   // 20261019 ZJH 标签用它的文字
    if (strBind.isEmpty()) {   // 20261019 ZJH 没标题也没文字：按绑定起名
        const QString strStation = mapProps.value(QStringLiteral("station")).toString();   // 20261019 ZJH 绑的工位
        const QString strSource = mapProps.value(QStringLiteral("source")).toString();     // 20261019 ZJH 绑的结果键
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
