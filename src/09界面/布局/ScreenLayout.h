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
constexpr int kLayoutRows = 8;

// 20260914 ZJH 一块面板占的格子矩形 + 显不显示。
// **用格子不用像素**：换一台分辨率不同的机器，像素坐标全废，格子比例照样成立——
// 现场换屏是常事（19" 换 24"），不该让他们重拖一遍
struct PanelPlacement {
    QString strId;        // 面板标识，见 kPanelIds
    int  nCol = 0;        // 左上角所在列（0 起）
    int  nRow = 0;        // 左上角所在行（0 起）
    int  nColSpan = 1;    // 占几列
    int  nRowSpan = 1;    // 占几行
    bool bVisible = true; // 20260914 ZJH 隐藏而不是删除：现场关掉「统计」之后还要找得回来，删了就找不回来了
    // 20260915 ZJH M8-T3 第三刀（U-01 控件库）：种类与绑定。内建面板 strKind 为空（种类就是 id 本身）；可多实例的控件
    // （数值 / 指示灯 / 按钮 / 单工位画面）id 形如 "numeric#3"、strKind="numeric"，config 是它绑到哪（工位 / 结果键 / 动作 / 标题）
    QString     strKind;
    QVariantMap config;

    bool operator==(const PanelPlacement& o) const;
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
constexpr const char* kAlign   = "align";    // 20261005 ZJH BV 对位 P1-6a：对位面板（每个 BV 工位的最近指令 / 结果 / 偏差 / 轮次 / 通信，缺省不上屏）
constexpr const char* kAsmBoard  = "asmBoard";   // 20261011 ZJH Q3：装配看板（装配出厂占满右栏；检测出厂不上屏）
constexpr const char* kTplStatus = "tplStatus";  // 20261011 ZJH Q3：模板状态（检测出厂右下，取代统计那一格）
// 20260915 ZJH M8-T3 第三刀：可多实例的控件种类（id = 种类#序号）
constexpr const char* kNumeric   = "numeric";    // 数值：一个检查项的当前值放大显示
constexpr const char* kIndicator = "indicator";  // 指示灯：工位 / 某项的 OK-NG 大灯
constexpr const char* kButton    = "button";     // 按钮：启停 / 下一帧 / 确认报警
constexpr const char* kView      = "view";       // 单工位画面：只盯一个工位的格子（双图画面的第二块）
}

// 20260915 ZJH M8-T3 第三刀：id → 种类（"numeric#3" → "numeric"；内建 id 原样）；是不是控件实例（带 #）；种类中文名；
// 一块面板的显示名（内建：面板名；实例：种类 · 绑定，如「数值 · 工位1/找圆.diameter」）；可添加的种类表
QString     kindOf(const QString& strId);
bool        isInstanceId(const QString& strId);
QString     kindTitle(const QString& strKind);
QString     panelTitleOf(const PanelPlacement& p);
QStringList instanceKinds();

// 20260914 ZJH 面板的中文名（编辑器里显示）。认不出的 id 返回它自己——布局文件可能来自更新版本，
// 里面有本版还不认识的面板；显示原始 id 也比显示空白强，至少用户知道"这里有个我不认识的东西"
QString panelTitle(const QString& strId);

// 20260914 ZJH 全部可摆面板的 id，顺序即编辑器里的列举顺序
QStringList allPanelIds();

// 20260914 ZJH 一整屏的布局。
class ScreenLayout {
public:
    // 20260914 ZJH 出厂布局：左边工位栏、中间画面、右边判定 + 检查项。与今天 QSplitter 那一版的比例一致，
    // 这样第一次打开编辑器的人看到的就是他熟悉的屏幕，改动是从"现状"出发而不是从一片空白出发
    static ScreenLayout defaultLayout();
    // 20261011 ZJH Q3-T3：装配出厂布局——工位栏、画面同检测出厂，右栏整条是装配看板，判定 / 检查项 / 模板状态 / 统计隐藏。
    // 面板集合与检测出厂一样（换来换去不丢面板）。方案里有装配工位时用它（adaptLayoutSetToSolution / 编辑器「恢复出厂布局」）
    static ScreenLayout defaultAssemblyLayout();

    const QVector<PanelPlacement>& panels() const { return m_vecPanels; }
    // 20260914 ZJH 按 id 找。返回指针而不是下标：调用方拿到就改，不必再回头 operator[] 一次
    PanelPlacement* find(const QString& strId);
    const PanelPlacement* find(const QString& strId) const;

    // 20260914 ZJH 这块面板能不能摆到这个位置。四条判据，每条都对应一种"拖坏了"的现场后果：
    //   ① 越界 → 拖出屏幕的那部分永远看不到；
    //   ② 尺寸为零/负 → 面板消失，且用户不知道它去哪了；
    //   ③ 与**别的**面板重叠 → 被压住的那块只露一角，现场会报"软件显示不全"而不会想到是自己拖的；
    //   ④ 与自己重叠不算数（拖动中的那块要先从占用图里摘掉）。
    // **隐藏的面板不参与重叠判定**：它不上屏，不占地方
    bool canPlace(const QString& strId, int nCol, int nRow, int nColSpan, int nRowSpan, QString* pWhyNot = nullptr) const;
    // 20260914 ZJH 摆过去。canPlace 为假时**一个字都不改**并返回假——拖拽被拒时面板弹回原位，
    // 这比"尽量摆一个差不多的位置"可预测得多（现场最怕的是"我拖了一下，结果别的地方也变了"）
    bool place(const QString& strId, int nCol, int nRow, int nColSpan, int nRowSpan, QString* pWhyNot = nullptr);

    void setVisible(const QString& strId, bool bVisible);
    // 20260915 ZJH M8-T3 第三刀：加一个控件实例——分配 "种类#序号"，按给的尺寸找空地摆上（showAnywhere 同款：放不下就缩，
    // 整屏没空地才失败）。返回新 id（失败空串，pWhyNot 说明）。removePanel 只许删实例，内建面板只能隐藏
    QString addPanel(const QString& strKind, const QVariantMap& config, int nColSpan, int nRowSpan, QString* pWhyNot = nullptr);
    bool    removePanel(const QString& strId, QString* pWhyNot = nullptr);
    bool    setConfig(const QString& strId, const QVariantMap& config);
    // 20260915 ZJH 真机实测修正：勾回一块隐藏面板时它原来的格子可能已被别人占了，原先的做法是拒绝并让用户"先拖到空处"——
    // 可它还没上屏根本拖不了，于是这块面板永远勾不出来（SPC 图就这样丢了）。改成**找空位摆**：先试它自己原来的位置，
    // 不行就按行优先扫整张网格找一块同尺寸的空地，还不行就逐级缩小尺寸（最小 1×1）。找到就置可见并挪过去，返回真；
    // 整屏一格空地都没有才返回假（pWhyNot 说明）。pMoved 告诉调用方它有没有被挪离原位（好提示用户"去拖一下"）
    bool showAnywhere(const QString& strId, QString* pWhyNot = nullptr, bool* pMoved = nullptr);

    // 20260914 ZJH 任意像素点 → 最近的格子。拖拽时每动一下都调它，于是"自由拖 + 吸附落点"这件事
    // 是纯算术，可以离开界面单测（编辑器那边只负责把鼠标位置递进来）
    static void snapToCell(int nPxX, int nPxY, int nPxW, int nPxH, int* pCol, int* pRow);

    QJsonObject toJson() const;
    // 20260914 ZJH 读回来。**坏布局不许上屏**：任何一条不合法（越界/零尺寸/重叠）就整份拒绝并回落出厂布局，
    // 而不是"能读几条算几条"——半份布局比出厂布局更难让人看懂发生了什么
    static ScreenLayout fromJson(const QJsonObject& obj, QString* pErr = nullptr);

    // 20260914 ZJH 整份布局合不合法。fromJson 与编辑器保存前各调一次
    bool validate(QString* pErr) const;

private:
    QVector<PanelPlacement> m_vecPanels;
};

}
