#pragma once
// 20260914 ZJH 用户 09-14 要求：「增加 UI 编辑按钮可以给现场自定义 UI 界面」，并在追问时选了
// **自由拖拽布局（画布式）**。本文件是它的**纯逻辑层**——有哪些面板、各占屏幕哪一块、怎么落点、
// 怎么存取。不含 QWidget，因而"拖到这里合不合法"这件事可以整片被单测钉住。
//
// **一条设计立场，写在最前面**：拖拽是自由的，**落点是网格的**。
// 用户要的是"像组态软件那样拖"，但真正的画布式（任意像素位置 + 可重叠）在 HMI 上是有害的：
// 面板一旦互相压住，被压住的那块要么看不见、要么只露一角，而现场没人会想到"是我自己拖坏的"，
// 只会报"软件显示不全"。更糟的是判定块被压住——那是操作员唯一要看的东西。
// 所以这里用 12 × 8 的网格：手感上你随便拖，松手时吸到最近的格子，**且绝不允许重叠**（见 canPlace）。
// 代价是拖不出 1 像素级的微调，换来的是任何一次拖拽的结果都是"能用的屏幕"。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md
//
// 20261019 ZJH Q14a（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md R1 / R2 / R11）：画面改成像素布局的画面文档（UiDoc），
// 允许重叠、Z 顺序可调——上面「绝不允许重叠」的立场在设计页所见即所得之后让位（压住当场看得见，矩形 / 标签当底框本来就要叠）。
// 本文件**只剩**：旧格式（12 × 8 格）读入与校验（迁移用，UiDoc::fromJson 经 LayoutSet 调它）、两套出厂（换算成像素出厂）、面板 id 表、窗口最小尺寸兜底。
// 拖拽判定（canPlace / place / showAnywhere / addPanel / removePanel / setConfig / snapToCell）随旧「界面编辑」对话框一起删了
#include <QSize>   // 20260922 ZJH clampWindowMinimum 的参数与返回值
#include <QJsonObject>
#include <QString>
#include <QVariantMap>   // 20260915 ZJH M8-T3 第三刀：控件绑定
#include <QVector>

namespace quartz::ui {

// 20260922 ZJH **窗口最小尺寸的兜底判据**（用户 09-22：「退出按钮不见了」）。
//
// 这是一整类故障的通用防线，不是某一处的补丁。症状每次都一样：某个子部件的
// minimumSizeHint 变大（一个不省略的 QLabel、一个要显示 1000000000.000 的数值框、
// 一条新加的长文案），经布局层层上传，把**窗口的最小尺寸顶到比屏幕还大**。
// Qt 会老老实实满足那个最小值——于是无边框全屏窗口比屏幕更宽，
// 右侧那段（恰好是「系统设置 / 主题 / **退出**」）被推到屏幕外，用户连退出都点不到，
// 而窗口没有标题栏可拖、也拖不回来。这个坑 09-20 踩过一次（那次是不省略的 QLabel），
// 09-22 窗口收敛之后又踩一次（这次是 varMax=1e9 的数值框）。
//
// 与其每次去追是谁把最小值顶大的，不如立一条硬规矩：**窗口的最小尺寸永远不许超过屏幕可用区**。
// 超了就钳掉——代价是某些内容会被挤或需要滚动，而收益是"界面还能用、退出还点得到"。
// 任何时候这个交换都划算。
//
// 抽成纯函数是为了能被单元用例钉住：宿主是 QWidget，测试进程只有 QCoreApplication，
// 建部件会当场中止，而这条判断只是两个尺寸相比。
//   szWant  —— 布局算出来的最小尺寸（QWidget::minimumSizeHint）
//   szAvail —— 屏幕**可用**区（QScreen::availableGeometry，已扣掉任务栏）
QSize clampWindowMinimum(QSize szWant, QSize szAvail);

// 20260914 ZJH 网格尺寸。12 列是抄 CSS 栅格的老习惯（能被 2/3/4/6 整除，二等分三等分四等分都不留零头）；
// 8 行配 16:10 的屏幕，每格接近正方形，拖起来的手感与看到的比例一致
constexpr int kLayoutCols = 12;
constexpr int kLayoutRows = 8;  // 20261031 ZJH 网格行数

// 20260914 ZJH 一块面板占的格子矩形 + 显不显示。
// **用格子不用像素**：换一台分辨率不同的机器，像素坐标全废，格子比例照样成立——
// 现场换屏是常事（19" 换 24"），不该让他们重拖一遍
struct PanelPlacement {
    QString strId;        // 面板标识，见 kPanelIds
    int  nCol = 0;        // 左上角所在列（0 起）
    int  nRow = 0;        // 左上角所在行（0 起）
    int  nColSpan = 1;    // 占几列
    int  nRowSpan = 1;    // 占几行
    bool bVisible = true;  // 20260914 ZJH 隐藏而不是删除：现场关掉「统计」之后还要找得回来，删了就找不回来了
    // 20260915 ZJH M8-T3 第三刀（U-01 控件库）：种类与绑定。内建面板 strKind 为空（种类就是 id 本身）；可多实例的控件
    // （数值 / 指示灯 / 按钮 / 单工位画面）id 形如 "numeric#3"、strKind="numeric"，config 是它绑到哪（工位 / 结果键 / 动作 / 标题）
    QString     strKind;
    QVariantMap config;  // 20261031 ZJH 控件绑定的参数，如工位、结果键、动作、标题

    bool operator==(const PanelPlacement& o) const;  // 20261031 ZJH 逐字段比较，含种类与绑定
    // 20260914 ZJH 两块面板占的格子有没有重叠。矩形相交的标准判法，单独成函数是因为 canPlace 与
    // 用例都要用，且"边挨着不算重叠"这条边界很容易写错（用 < 还是 <=）
    bool overlaps(const PanelPlacement& o) const;
};

// 20260914 ZJH 可以摆上屏的面板。**这张表是唯一出处**：布局编辑器列出来给用户拖的是它，
// 主窗口按它认领各自的部件，存盘时写的也是它的 strId
namespace PanelId {
constexpr const char* kImage   = "image";    // 工位画面（网格）
constexpr const char* kVerdict = "verdict";  // 判定块
constexpr const char* kChecks  = "checks";   // 检查项表
constexpr const char* kStats   = "stats";    // 统计
constexpr const char* kSpc     = "spc";      // SPC 图
constexpr const char* kProps   = "props";    // 参数（只读）
constexpr const char* kRail    = "rail";     // 工位/节点栏
constexpr const char* kAlarm   = "alarm";    // 20260915 ZJH M3-T5：报警面板（缺省不上屏）
constexpr const char* kLog     = "log";      // 20260915 ZJH M3-T5：日志面板（缺省不上屏）
constexpr const char* kHistory = "history";  // 20260915 ZJH M3-T4：历史与 NG 墙（缺省不上屏）
constexpr const char* kAsmBoard  = "asmBoard";   // 20261011 ZJH Q3：装配看板（装配出厂占满右栏；检测出厂不上屏）
constexpr const char* kTplStatus = "tplStatus";  // 20261011 ZJH Q3：模板状态（检测出厂右下，取代统计那一格）
constexpr const char* kSideTabs  = "sideTabs";   // 20261022 ZJH 界面 P1-b：右栏页签（模板状态 / 历史 / 报警 收进一块页签；检测出厂右下，取代单独的模板状态）
constexpr const char* kCpk       = "cpk";        // 20261109 ZJH CPK 统计 P1：过程能力表（出厂不单独摆，进右栏页签最后一页）
// 20260915 ZJH M8-T3 第三刀：可多实例的控件种类（id = 种类#序号）
constexpr const char* kNumeric   = "numeric";    // 数值：一个检查项的当前值放大显示
constexpr const char* kIndicator = "indicator";  // 指示灯：工位 / 某项的 OK-NG 大灯
constexpr const char* kButton    = "button";     // 按钮：启停 / 下一帧 / 确认报警
constexpr const char* kView      = "view";       // 单工位画面：只盯一个工位的格子（双图画面的第二块）
}

// 20261102 ZJH 决定 U2（删 BV）：本版已删的内建面板（目前只有 BV 对位面板 "align"）。现场存过的布局文件里可能还列着它——
// 读旧格式（ScreenLayout::fromJson）与画面文档（uiRepairView）时**静默丢掉**：不当「认不出的面板」显示原始 id、不记修复说明，
// 旧格式里它也不参与越界 / 重叠校验（否则一块已经不存在的面板会把整份布局拒掉、回落出厂）
bool isRetiredPanel(const QString& strKind);

// 20260915 ZJH M8-T3 第三刀：id → 种类（"numeric#3" → "numeric"；内建 id 原样）；是不是控件实例（带 #）；种类中文名；
// 一块面板的显示名（内建：面板名；实例：种类 · 绑定，如「数值 · 工位1/找圆.diameter」）；可添加的种类表
QString     kindOf(const QString& strId);
// 20261031 ZJH 带井号的 id 是控件实例，内建面板不带
bool        isInstanceId(const QString& strId);
QString     kindTitle(const QString& strKind);  // 20261031 ZJH 种类的中文名，认不出时按面板名取
QString     panelTitleOf(const PanelPlacement& p);  // 20261031 ZJH 一块面板的显示名，实例带上绑定

// 20260914 ZJH 面板的中文名（编辑器里显示）。认不出的 id 返回它自己——布局文件可能来自更新版本，
// 里面有本版还不认识的面板；显示原始 id 也比显示空白强，至少用户知道"这里有个我不认识的东西"
QString panelTitle(const QString& strId);

// 20260914 ZJH 一整屏的布局。
class ScreenLayout {
public:
    // 20260914 ZJH 出厂布局：左边工位栏、中间画面、右边判定 + 检查项。与今天 QSplitter 那一版的比例一致，
    // 这样第一次打开编辑器的人看到的就是他熟悉的屏幕，改动是从"现状"出发而不是从一片空白出发
    // 20261104 ZJH 调机界面重排 P4（原型对照块 13）：工位栏不上屏（隐藏留在原格），画面 0–8 列通高、多工位并排，右栏不变
    static ScreenLayout defaultLayout();
    // 20261011 ZJH Q3-T3：装配出厂布局——工位栏、画面同检测出厂，右栏整条是装配看板，判定 / 检查项 / 模板状态 / 统计隐藏。
    // 面板集合与检测出厂一样（换来换去不丢面板）。方案里有装配工位时用它（20261019 ZJH Q14a：现在经 UiDoc::factoryDoc / adaptUiDocToSolution 换算成像素视图用；原来的 adaptLayoutSetToSolution 与旧编辑器「恢复出厂布局」已删）
    // 20261104 ZJH 调机界面重排 P4：工位栏、画面改同 railFactoryLayout（左栏照旧上屏）——检测出厂去掉了左栏，装配不跟着去
    static ScreenLayout defaultAssemblyLayout();
    // 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4）：带左栏的出厂——
    // 11-04 之前的检测出厂（左栏工位节点栏 0–1 列通高上屏、画面 2–8 列，其余同 defaultLayout）。P4 起 defaultLayout 去掉了左栏，这一屏留作两用：
    // ① 装配出厂从它出发（装配工位在生产网格里没有格子，只能从左栏选，左栏照旧）；② 老现场存下来的布局就是它，adaptUiDocToSolution 认它、
    // 不换成新出厂（「已存过的布局不动」）
    static ScreenLayout railFactoryLayout();

    const QVector<PanelPlacement>& panels() const { return m_vecPanels; }  // 20261031 ZJH 全部面板，按存盘顺序
    // 20260914 ZJH 按 id 找。返回指针而不是下标：调用方拿到就改，不必再回头 operator[] 一次
    PanelPlacement* find(const QString& strId);
    const PanelPlacement* find(const QString& strId) const;                // 20261031 ZJH 只读版本，找不到返回空指针


    void setVisible(const QString& strId, bool bVisible);                  // 20261031 ZJH 按 id 显示或隐藏一块面板，找不到时不做事

    QJsonObject toJson() const;  // 20261031 ZJH 写成旧格式 JSON，带网格尺寸
    // 20260914 ZJH 读回来。**坏布局不许上屏**：任何一条不合法（越界/零尺寸/重叠）就整份拒绝并回落出厂布局，
    // 而不是"能读几条算几条"——半份布局比出厂布局更难让人看懂发生了什么
    static ScreenLayout fromJson(const QJsonObject& obj, QString* pErr = nullptr);

    // 20260914 ZJH 整份布局合不合法。fromJson 与编辑器保存前各调一次
    bool validate(QString* pErr) const;

private:
    QVector<PanelPlacement> m_vecPanels;  // 20261031 ZJH 全部面板的摆放，含隐藏的
};

}
