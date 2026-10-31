#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md R4 / R5 / R10）的控件种类表。
//
// 每种控件：在控件库里归哪一类、叫什么、图标键、缺省多大、最小多大、是不是单例（内建面板：每个视图至多一个、编号就是种类本身）、
// 是不是图像类 / 数据类（设计页的遮挡提示按它点名，R2）、属性面板里列哪些属性（键 / 类型 / 显示名 / 分组 / 缺省 / 范围 / 枚举项）。
// **这张表是唯一出处**：控件库按它列、属性面板按它建编辑器、读文件按它补缺省与钳位、运行画面按它认种类。
// 不含 QWidget——用例在 QCoreApplication 里跑（TestUiDoc.cpp）。
//
// 显示名不存成翻译好的字：表在第一次用时建好就不再变，而界面语言在程序起来时才装（且切语言要重启）。
// 表里只存原文（QT_TRANSLATE_NOOP 让抽取脚本认得），取显示名的函数每次现翻。
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20261019 ZJH 控件库的类目（R5）。MERLIC 是五类（系统 / 数据可视化 / 交互 / 视图选择 / 样式）。
// **枚举值只追加在末尾**（Q14b 加「系统」）；控件库里的顺序由 uiCategories() 另定（Q14b 设计 R1：系统排第一，同 MERLIC）——
// 存盘不存类目，顺序随时可改、不破坏文件
enum class UiCategory { Panels, DataViz, Interact, Style, System, ViewSelect };   // 20261019 ZJH Q14d：视图选择（对话框按钮、选项卡视图），追加在末尾

// 20261019 ZJH 属性的类型，决定属性面板给什么编辑器、读文件时怎么钳位：
//   Int     —— 数值框（nMin..nMax）
//   Text    —— 单行文字
//   Color   —— 颜色（"#rrggbb"；空串 = 跟主题）
//   Enum    —— 固定下拉（lstEnumKeys 是存盘值）
//   Bool    —— 勾选
//   Station —— 工位下拉（组合根喂的工位表，可手填）
//   Source  —— 结果键下拉（按同一控件的 station 属性换列表，可手填）
//   Action  —— 按钮动作（BoundAction 的键）
//   Expose  —— 开放项（20261019 ZJH Q14c：方案里开放参数 / 结果的名字；下拉按控件种类过滤，可手填）
//   View     —— 视图（20261019 ZJH Q14d：文档里的一个视图编号；对话框按钮的目标，空 = 关闭本对话框）
//   ViewList —— 视图清单（20261019 ZJH Q14d：有序的视图编号；选项卡视图的选定的视图）
//   Real     —— 小数（20261019 ZJH Q14e：dMin..dMax、nDecimals 位；函数图的量程与边界）
//   Image    —— 图片（20261019 ZJH Q14e：相对 recipes 根的路径；设计页「选图…」拷进方案资产目录）
//   Cells    —— 表格单元格（20261019 ZJH Q14e：[{r, c, text, expose}]，按同一控件的 rows / cols 收拾）
enum class UiPropType { Int, Text, Color, Enum, Bool, Station, Source, Action, Expose, View, ViewList, Real, Image, Cells };

// 20261019 ZJH 一条属性的规格。显示名与分组存原文（取时现翻，见文件头注）
struct UiPropSpec {
    const char* szKey = "";         // 20261019 ZJH 存盘键（英文、不翻译）
    UiPropType  eType = UiPropType::Text;   // 20261019 ZJH 类型
    const char* szTitle = "";       // 20261019 ZJH 显示名原文（QT_TRANSLATE_NOOP，上下文 quartz::ui::UiCatalog）
    const char* szGroup = "";       // 20261019 ZJH 分组原文（同上）
    QVariant    defVal;             // 20261019 ZJH 缺省值（类型与 eType 对应：Int → int、Bool → bool、其余 → QString）
    int         nMin = 0;           // 20261019 ZJH Int 的下限
    int         nMax = 0;           // 20261019 ZJH Int 的上限
    QStringList lstEnumKeys;        // 20261019 ZJH Enum 的存盘值
    QVector<const char*> vecEnumTitles;   // 20261019 ZJH Enum 的显示名原文（与 lstEnumKeys 一一对应）
    double      dMin = 0;           // 20261019 ZJH Q14e：Real 的下限
    double      dMax = 0;           // 20261019 ZJH Q14e：Real 的上限
    int         nDecimals = 2;      // 20261019 ZJH Q14e：Real 的小数位（属性面板的数字框）
};

// 20261019 ZJH 一种控件的规格
struct UiKindSpec {
    QString     strKind;            // 20261019 ZJH 种类键（存盘值；内建面板与 PanelId 同名，迁移不用换算）
    UiCategory  eCategory = UiCategory::Panels;   // 20261019 ZJH 控件库里归哪一类
    const char* szTitle = "";       // 20261019 ZJH 显示名原文（QT_TRANSLATE_NOOP）
    QString     strIcon;            // 20261019 ZJH 图标键（设计页按它画小图标；运行时不用）
    QSize       szDefault;          // 20261019 ZJH 从控件库插入时的尺寸（设计像素）
    QSize       szMin;              // 20261019 ZJH 编辑时不许小于它（读文件不按它拒，见取舍 T1-c）
    bool        bSingleton = false;  // 20261019 ZJH 内建面板：每个视图至多一个，编号 = 种类
    bool        bImage = false;     // 20261019 ZJH 图像类：里面是原生 HALCON 窗口，盖在上面的控件运行时被挡（R2 ②）
    bool        bData = false;      // 20261019 ZJH 数据类：被上面的控件压住要提示（R2 ①）
    QVector<UiPropSpec> vecProps;   // 20261019 ZJH 属性表（顺序即属性面板里的顺序）
};

// 20261019 ZJH 全部种类，顺序即控件库里的顺序（同一类目内）
const QVector<UiKindSpec>& uiKinds();
// 20261019 ZJH 按种类键找规格；认不出（比本版新的种类、手改坏的）返回 nullptr——调用方按「未知种类」处理（保留、上屏跳过）
const UiKindSpec* uiKindSpec(const QString& strKind);
// 20261019 ZJH 种类的属性规格；没有这个键返回 nullptr
const UiPropSpec* uiPropSpec(const QString& strKind, const QString& strKey);
// 20261019 ZJH 有控件的类目，顺序即控件库里的顺序（空类目不列）
QVector<UiCategory> uiCategories();

// 20261019 ZJH 显示名（现翻）。认不出的种类返回种类键本身——至少让人知道「这里有个本版不认识的东西」（同旧 panelTitle 的口径）
QString uiKindTitle(const QString& strKind);
QString uiCategoryTitle(UiCategory eCategory);   // 20261019 ZJH 类目显示名（现翻）
QString uiPropTitle(const UiPropSpec& spec);   // 20261019 ZJH 属性显示名（现翻）
QString uiPropGroupTitle(const UiPropSpec& spec);   // 20261019 ZJH 属性分组显示名（现翻）
QString uiEnumTitle(const UiPropSpec& spec, int nIndex);   // 20261019 ZJH 枚举第 nIndex 项的显示名；越界返回空串

// 20261019 ZJH 按规格把一个属性值收拾干净：类型不对取缺省、整数钳进范围、枚举不在表里取缺省、颜色不是 #rrggbb 取缺省
QVariant uiNormalizeProp(const UiPropSpec& spec, const QVariant& v);
// 20261019 ZJH 颜色字合不合法：空 = 跟主题（合法）；否则只认 #rrggbb（大小写都认、前后空白不算）。
// 读文件按它取缺省；编辑会话按它拒写错的颜色并说怎么写（评审 A-4：控件颜色与视图背景色同一口径）
bool uiValidColor(const QString& str);
// 20261019 ZJH 一个控件的整份属性：规格里有的键按 uiNormalizeProp 收拾（缺的补缺省），规格里没有的键原样保留（比本版新的键写回文件不丢）。
// 认不出的种类整份原样返回
QVariantMap uiNormalizeProps(const QString& strKind, const QVariantMap& mapProps);
// 20261019 ZJH 新控件的缺省属性（规格里每个键的缺省值）
QVariantMap uiDefaultProps(const QString& strKind);

// 20261019 ZJH 控件在设计页、状态行里的名字：内建面板 = 面板名；实例 = 「种类 · 绑定」（有标题用标题；数值 / 灯给「工位/键」、按钮给动作名、
// 图像显示给工位、标签给文字）——与旧 panelTitleOf 同一口径，现场在两个版本里认得的是同一个名字
QString uiWidgetTitle(const QString& strKind, const QVariantMap& mapProps);

}
