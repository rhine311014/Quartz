#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md R1 / R3 / R4 / R11 / R12）的文档模型：
// 一份方案的画面 = 一串视图（每个视图一块工作区：宽高按设计像素、背景色、控件表），每种角色指定一个运行视图，外加网格设置。
//
// 取代 M8-T3 的「12 × 8 格、两套画面、不许重叠」（ScreenLayout / LayoutSet——它们只留下读旧文件与出厂两件事）：
//   - 控件按 X / Y / 宽 / 高（设计像素）摆，允许重叠，Z 顺序 = 在视图里的先后（后面的在上）；生产态按比例铺满中央区（UiGeometry::uiMapRect）。
//   - 内建面板每个视图至多一个（单例，编号 = 种类）；可多实例的编号「种类#n」视图内唯一。
//   - 没有「隐藏」：不要的删掉。
// 存盘仍是 `<方案>.layout.json`（version 2）；读到 version 1 / 09-14 的单份格式先按旧规则读成两套画面再换算（fromLegacy）。
// 读 version 2 能修就修、修了什么进 pErr（取舍 T1-a），不整视图回落。
// 20261104 ZJH 调机界面重排 P4 评审修复第 1 条：version 2 顶层多一个键 factoryGen（出厂代号，见 kUiFactoryGenRail）——版本号不升：
// 老版本读到不认的键照样按 version 2 读（它只有带左栏那一代，读成那一代本来就对）；没写这个键的文件（11-04 之前存的）按带左栏那一代读
// 不含 QWidget——用例在 QCoreApplication 里跑（TestUiDoc.cpp）。
#include "LayoutSet.h"   // 20261019 ZJH 旧格式读入（迁移）与 Role

#include <QJsonObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include <array>
#include <functional>   // 20261019 ZJH 存盘函数（UiDocSaveFn）

namespace quartz::ui {

// 20261019 ZJH 工作区缺省尺寸：1200 × 800——旧 12 × 8 格一格正好 100 × 100（迁移逐像素精确，R11），3 : 2 接近常见中央区的宽高比
constexpr int kUiDefaultViewW = 1200;
constexpr int kUiDefaultViewH = 800;   // 20261019 ZJH 缺省工作区高（8 行 × 100）
// 20261019 ZJH 工作区尺寸的合法范围（属性面板与读文件都按它钳）。下限：再小摆不下一个判定块；上限：8K 屏
constexpr int kUiViewMinW = 200;
constexpr int kUiViewMinH = 150;   // 20261019 ZJH 工作区高下限
constexpr int kUiViewMaxW = 7680;   // 20261019 ZJH 工作区宽上限（8K）
constexpr int kUiViewMaxH = 4320;   // 20261019 ZJH 工作区高上限（8K）
// 20261019 ZJH 网格大小的合法范围与缺省（R9）
constexpr int kUiGridMin = 4;
constexpr int kUiGridMax = 100;   // 20261019 ZJH 网格大小上限
constexpr int kUiGridDefault = 10;   // 20261019 ZJH 网格大小缺省
// 20261104 ZJH 调机界面重排 P4 评审修复第 1 条：出厂代号——一份画面文档里没被人改过的视图属于哪一代出厂（adaptUiDocToSolution 只在同一代里换）。
// 装配出厂两代共用，只有看文档的代号才分得清它回检测方案时该换成哪一套检测出厂
constexpr int kUiFactoryGenRail = 1;     // 20261104 ZJH 带左栏那一代：11-04 之前存的文件（没写代号）、09-14 / version 1 的老格式
constexpr int kUiFactoryGenNoRail = 2;   // 20261104 ZJH 11-04 起：检测出厂不带左栏（没存过布局的出厂文档、本版存的文件）
constexpr int kUiFactoryGenCurrent = kUiFactoryGenNoRail;   // 20261104 ZJH 本版的出厂是哪一代（UiDoc() / factoryDoc 用它）

// 20261019 ZJH 一个控件
struct UiWidget {
    QString     strId;      // 20261019 ZJH 视图内唯一：内建面板 = 种类本身；实例 = 「种类#n」
    QString     strKind;    // 20261019 ZJH 种类键（UiCatalog；认不出的保留、上屏跳过）
    QRect       rc;         // 20261019 ZJH 设计像素，相对工作区左上角
    QVariantMap mapProps;   // 20261019 ZJH 种类属性（按 UiCatalog 规格收拾过；规格外的键原样保留）

    bool operator==(const UiWidget& o) const;   // 20261019 ZJH 逐字段相等
};

// 20261019 ZJH Q14d（设计 docs/superpowers/specs/2026-10-19-quartz-q14d-views-design.md R1–R3）：视图对一种角色的访问权限
// （照 MERLIC「群组 × 视图」三档；Quartz 用三种固定角色代替群组）
//   None  —— 不能访问：选项卡里不显示、对话框按钮灰、不能是该角色的运行视图
//   Read  —— 只读：控件照样显示与刷新，改参数 / 控制执行的灰（确认报警、对话框按钮、选项卡照常）
//   Write —— 读写（缺省：老文件读出来行为不变）
enum class UiAccess { None, Read, Write };
QString uiAccessKey(UiAccess eAccess);   // 20261019 ZJH 存盘键：none / read / write
bool uiAccessFromKey(const QString& strKey, UiAccess* pAccess);   // 20261019 ZJH 认不出返回假
QString uiAccessTitle(UiAccess eAccess);   // 20261019 ZJH 显示名：不能访问 / 只读 / 读写（按界面语言）

// 20261019 ZJH 一个视图（MERLIC「视图」：每个视图一块工作区，R3）
struct UiView {
    QString strId;                  // 20261019 ZJH 文档内唯一：view<n>
    QString strName;                // 20261019 ZJH 页签上的名字（用户起的、源语言那一份；20261019 ZJH Q14g：别的语言的在 mapNames）
    QSize   sz{kUiDefaultViewW, kUiDefaultViewH};   // 20261019 ZJH 工作区尺寸（设计像素）
    QString strBg;                  // 20261019 ZJH 背景色 "#rrggbb"；空 = 跟主题
    QString strBgImage;             // 20261019 ZJH Q14e（R7）：背景图（相对 recipes 根的路径；空 = 没有）
    QPoint  ptBgOffset;             // 20261019 ZJH Q14e（R7）：背景图偏移（设计像素，背景图按原尺寸贴在这里）
    QMap<QString, QString> mapNames;   // 20261019 ZJH Q14g（R2）：视图名的译文（语言代码 → 名字；空 = 没译，用 strName）
    QVector<UiWidget> vecWidgets;   // 20261019 ZJH 先后 = Z 顺序（后面的在上，R2）
    // 20261019 ZJH Q14d（R1）：按 Role 下标（操作员 / 工程师 / 管理员）的访问权限；缺省都是读写
    std::array<UiAccess, 3> arrAccess{UiAccess::Write, UiAccess::Write, UiAccess::Write};

    UiAccess access(Role role) const;   // 20261019 ZJH Q14d：某角色对这个视图的访问权限
    int indexOf(const QString& strWidgetId) const;   // 20261019 ZJH 按编号找下标；没有返回 -1
    const UiWidget* find(const QString& strWidgetId) const;   // 20261019 ZJH 按编号找控件（只读）；没有返回空指针
    UiWidget* find(const QString& strWidgetId);   // 20261019 ZJH 按编号找控件（可写）
    bool operator==(const UiView& o) const;   // 20261019 ZJH 逐字段相等（控件按先后比：Z 顺序也是内容）
};

// 20261019 ZJH 网格设置（跟着文档走：换机器打开同一份方案，网格不变）
struct UiGrid {
    int  nSize = kUiGridDefault;   // 20261019 ZJH 网格大小（设计像素）
    bool bShow = true;             // 20261019 ZJH 工作区里画不画点阵
    bool bSnap = true;             // 20261019 ZJH 拖动、改大小吸不吸网格
    bool operator==(const UiGrid& o) const { return nSize == o.nSize && bShow == o.bShow && bSnap == o.bSnap; }   // 20261019 ZJH 三项都相等
};

// 20261019 ZJH 一份方案的画面
struct UiDoc {
    QVector<UiView> vecViews;            // 20261019 ZJH 第一个是主视图（不能删，R3）
    std::array<QString, 3> arrRunViews;  // 20261019 ZJH 按 Role 下标（操作员 / 工程师 / 管理员）各自的运行视图编号
    UiGrid grid;   // 20261019 ZJH 网格设置
    // 20261104 ZJH P4 评审修复第 1 条：出厂代号（存盘键 factoryGen）。缺省 = 本版（新建的、出厂的文档）；读文件按文件里写的（没写 = 带左栏那一代）；
    // 存盘原样写回——老文件读进来再存还是老一代（已存过的布局不动），不因为本版存过一次就换代
    int nFactoryGen = kUiFactoryGenCurrent;   // 20261104 ZJH 出厂代号（kUiFactoryGenRail / kUiFactoryGenNoRail）

    UiDoc();   // 20261019 ZJH 缺省 = 检测出厂（factoryDoc(false)）

    int viewIndex(const QString& strViewId) const;   // 20261019 ZJH 按编号找下标；没有返回 -1
    const UiView* view(const QString& strViewId) const;   // 20261019 ZJH 按编号找视图（只读）；没有返回空指针
    UiView* view(const QString& strViewId);   // 20261019 ZJH 按编号找视图（可写）
    // 20261019 ZJH 某角色的运行视图编号 / 视图本身。指向不存在的视图时退主视图（fromJson 已修过，这里再兜一次）
    QString runViewId(Role role) const;
    const UiView& runViewFor(Role role) const;   // 20261019 ZJH 某角色的运行视图本身（一个视图都没有时给空视图，不越界）
    void setRunView(Role role, const QString& strViewId);   // 20261019 ZJH 设某角色的运行视图
    // 20261019 ZJH 新视图编号：view<n>，n 取现有最大 + 1（删掉的若正是最大号，下一个会再用它——见 uiNewInstanceId 的说明）
    QString newViewId() const;

    QJsonObject toJson() const;   // 20261019 ZJH version 2
    // 20261019 ZJH 读回来：version 2 按 R11 能修就修；version 1 / 单份旧格式（顶层有 operator / panels，或没有 version）走 fromLegacy。
    // 修了什么、回落了什么写进 pErr（只进日志）
    static UiDoc fromJson(const QJsonObject& obj, QString* pErr = nullptr);
    // 20261019 ZJH 两套画面 → 两个视图（「操作员画面」= 操作员的运行视图，「工程师画面」= 工程师、管理员的运行视图），格子 → 像素（R11）
    // 20261104 ZJH P4 评审修复第 1 条：老格式都是 11-04 之前存的——出厂代号 = 带左栏那一代
    static UiDoc fromLegacy(const LayoutSet& set);
    // 20261019 ZJH 出厂：两个视图都是旧出厂（检测 / 装配）按 R11 换算（20261104 ZJH 出厂代号 = 本版）
    static UiDoc factoryDoc(bool bAssembly);

    // 20261019 ZJH 文件不存在返回假且 pErr 为空（这份方案还没自己的画面，不是错误）；不是合法 JSON 返回假且 pErr 说明；
    // 读到了返回真（修过的地方 pErr 说明）
    bool load(const QString& strPath, QString* pErr);
    bool save(const QString& strPath, QString* pErr) const;   // 20261019 ZJH QSaveFile 原子写

    bool operator==(const UiDoc& o) const;   // 20261019 ZJH 逐字段相等
};

// 20261019 ZJH 一套旧布局（12 × 8 格）换算成一个视图：工作区 1200 × 800、一格 100 × 100，相邻两块之间各缩 2 px、贴边不缩。
// 不是逐像素一致（评审 C-1）：旧网格是等分列宽 + 固定 4 px 缝，换算后按比例显示，缝随屏宽等比，内部边界差 1–2 px；
// 隐藏的丢掉；实例的 config 原样成为属性（再按规格收拾）
UiView uiViewFromLegacy(const ScreenLayout& layout, const QString& strViewId, const QString& strName);

// 20261019 ZJH 视图里新实例的编号：「种类#n」，n 取本视图同种类最大 + 1。删掉的若正是最大号，下一个会再用它（评审 C-9 / A-M4）：
// 编号只在一份文档里区分控件，运行画面每换一份文档就整批重建实例，复用无害；以后要跨文档按编号记东西的，先改成记高水位号
QString uiNewInstanceId(const UiView& v, const QString& strKind);

// 20261019 ZJH 把一个视图收拾成合法的（R11；评审 C-4 / A-9 / A-M6 补全）：工作区尺寸没写或非正数取缺省、写了但越界的钳进合法范围；
// 背景色不认得的改回跟主题；控件种类空的丢掉；单例编号与种类对不上的改成种类；实例编号占了内建面板的名字、或已知种类却不是「种类#n」的重新发号；
// 编号重复、单例重复的丢后来那个；编号空的补「种类#n」；宽高不到 1 的取种类缺省尺寸（认不出的种类 100 × 100）；越界的夹回工作区
// （比工作区还大的缩到工作区）；属性按规格收拾。修了什么追加进 pLstNotes（只进日志）。旧格式换算出来的视图也过它（评审 A-M5）
// 20261102 ZJH 决定 U2：退役的内建面板（isRetiredPanel，BV 对位面板 "align"）静默丢掉——不当认不出的种类留着、不记说明
void uiRepairView(UiView* pView, QStringList* pLstNotes);

// 20261022 ZJH 界面 P1-b：右栏页签收哪几页——模板状态 / 历史 / 报警（固定先后）里**这个视图没单独摆**的那几块（单独摆了的归它自己那一格，
// 一个内建面板同一时刻只能在一处）。视图里没有右栏页签也照样算（调用方只在有页签时用）。纯函数
// 20261102 ZJH 第 1 刀 A9：候选加检查项（排最后）——装配出厂不单独摆它，混线时检测工位的检查项从页签里看
// 20261109 ZJH CPK 统计 P1：候选再加过程能力表 cpk（排最后）——出厂不单独摆它，进页签最后一页
QStringList uiSideTabsPages(const UiView& view);

// 20261019 ZJH Q3-R5 延续（R12）：某个视图的控件与某套出厂（检测 / 装配 / Q3 之前的检测）一模一样（顺序不论）→ 换成方案类型对应的那套；
// 人改过的原样。纯函数，不落盘
// 20261104 ZJH 调机界面重排 P4：出厂分两代、只在自己那一代里换——没有左栏的检测出厂（新一代，没存过布局的走它）↔ 装配出厂；
// 带左栏的各套（ScreenLayout::railFactoryLayout、更老的三套、装配出厂）↔ 带左栏的检测出厂 / 装配出厂。存过的布局都是带左栏那一代，换来换去左栏照旧
// 20261104 ZJH P4 评审修复第 1 条：装配出厂两代共用，归哪一代看文档的出厂代号（doc.nFactoryGen）——新代号的文档里它归新一代（回检测方案是没有左栏的新出厂），
// 老代号的文档里它归带左栏那一代。别的几套不看代号（各自只属于一代：新检测出厂总是新一代，带左栏的各套总是带左栏那一代）
UiDoc adaptUiDocToSolution(const UiDoc& doc, bool bAssembly);

// 20261104 ZJH P4 评审修复第 1 条：某一代的出厂视图控件表（检测 / 装配）——检测出厂：新一代不带左栏（ScreenLayout::defaultLayout）、
// 带左栏那一代 = ScreenLayout::railFactoryLayout；装配出厂两代一样。adaptUiDocToSolution 换成的那套、「恢复出厂」恢复出来的那套都是它
QVector<UiWidget> uiFactoryWidgets(bool bAssembly, int nFactoryGen);

// 20261019 ZJH 存盘函数（评审 B-3 / A-7 / A-M10）：返回空 = 存好；非空 = 存不到的原因（设计页说出来，不记成已存，下一次再试）。bFinal = 完成 / 关页那一次
using UiDocSaveFn = std::function<QString(const UiDoc& doc, bool bFinal)>;

// 20261019 ZJH 按方案读画面文档（组合根开机与换型时用；抽出来可测）。strLayoutPath = 方案旁边那份（空 = 内建缺省方案，没有方案文件）；
// strGlobalJson = 全局设置里那份（09-14 老格式、内建缺省方案存的）。方案旁那份在就读它（读坏了回落出厂，不拿全局那份顶替——那是别的方案的）；
// 不在（或没有方案文件）才用全局那份；都没有就出厂。修过 / 换算过 / 读坏了的说明进 pNote（只进日志）
UiDoc uiLoadDocFor(const QString& strLayoutPath, const QString& strGlobalJson, QString* pNote = nullptr);

// 20261019 ZJH 存盘函数：路径在调用这一刻定下（R7：换型之后最后一次存盘仍写回打开时那份方案旁边）。有方案文件的只存方案旁边，
// 存不到就返回原因——**不改存全局**：全局那份会被别的没有自己画面的方案读走，而本方案下次照样读它旁边的旧文件，改动等于丢了（评审 A-7）。
// 内建缺省方案（路径空）存全局（fnSaveGlobal 收 version 2 的紧凑 JSON 字）
UiDocSaveFn uiDocSaverFor(const QString& strLayoutPath, std::function<void(const QString& strJson)> fnSaveGlobal);

// ---------------------------------------------------------------------------- Q14d 视图组织的纯判据（设计 R2 / R5 / R6）

// 20261019 ZJH 某角色对某视图的访问权限；视图不存在 = 不能访问
UiAccess uiViewAccess(const UiDoc& doc, const QString& strViewId, Role role);
// 20261019 ZJH 选项卡视图此刻显示哪些页（按「选定的视图」的先后）：去掉不存在的、重复的、它自己所在的视图（strHostViewId）、该角色不能访问的
QStringList uiTabViews(const UiDoc& doc, const QStringList& lstViews, Role role, const QString& strHostViewId);
// 20261019 ZJH 对话框按钮此刻的样子与点了做什么
struct UiDialogTarget {
    bool    bEnabled = false;   // 20261019 ZJH 可点
    bool    bClose = false;     // 20261019 ZJH 点了关闭它所在的对话框（目标空）
    QString strViewId;          // 20261019 ZJH 点了打开的视图（bClose 时空）
    QString strTip;             // 20261019 ZJH 悬停：做什么 / 为什么不能点
    bool operator==(const UiDialogTarget&) const = default;   // 20261019 ZJH 逐项比（没变不重设）
};
// 20261019 ZJH strTarget = 属性「目标视图」（空 = 关闭本对话框）；bInDialog = 按钮在不在对话框里
// 20261019 ZJH Q14g 评审 A-M2：strLang = 界面文字语言（悬停里的视图名按它取译名；空 = 源文字）
UiDialogTarget uiDialogTargetOf(const UiDoc& doc, const QString& strTarget, Role role, bool bInDialog, const QString& strLang = QString());
// 20261019 ZJH Q14d 评审 A-M5 / A-I2（R7）：视图里有内建面板时的提醒（设计页状态行）——
//   ① 被对话框按钮 / 选项卡视图引用：在那里打开时不显示内建面板（内建面板只在主窗口）
//   ② 对某角色只读：内建面板不受只读限制（它们的改动入口按角色权限把关）
// 没有内建面板 / 视图不存在：空
QStringList uiViewHints(const UiDoc& doc, const QString& strViewId);

}
