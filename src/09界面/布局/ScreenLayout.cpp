#include "ScreenLayout.h"
#include <algorithm>   // 20260922 ZJH clampWindowMinimum 用 std::min

#include <QJsonArray>
#include <QJsonValue>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <QStringList>        // 20261102 ZJH 退役面板表（isRetiredPanel）

namespace quartz::ui {

// 20260922 ZJH 见头文件。两条边各自钳，互不影响——只在宽度上超标时不该连高度一起压
QSize clampWindowMinimum(QSize szWant, QSize szAvail) {
    // 20260922 ZJH 屏幕尺寸拿不到（无头 / 多屏拔掉了）时原样返回：
    // 宁可不钳，也不要凭一个非法的屏幕尺寸把窗口压成一条缝
    if (szAvail.width() <= 0 || szAvail.height() <= 0) return szWant;
    // 20261031 ZJH 宽高各自钳到屏幕可用区以内
    return QSize(std::min(szWant.width(),  szAvail.width()),
                 std::min(szWant.height(), szAvail.height()));
}


// 20261031 ZJH 两块面板摆放完全相同才算相等
bool PanelPlacement::operator==(const PanelPlacement& o) const {
    // 20261031 ZJH 位置、尺寸、可见、种类、绑定全部相同才返回真
    return strId == o.strId && nCol == o.nCol && nRow == o.nRow
        && nColSpan == o.nColSpan && nRowSpan == o.nRowSpan && bVisible == o.bVisible
        && strKind == o.strKind && config == o.config;   // 20260915 ZJH M8-T3 第三刀
}

// 20261031 ZJH 判断两块面板的格子矩形是否相交，边挨着不算
bool PanelPlacement::overlaps(const PanelPlacement& o) const {
    // 20260914 ZJH 矩形相交。用 <= 会把"边挨着"也算成重叠（12 列的屏幕上，第 0..5 列与第 6..11 列
    // 明明是严丝合缝的左右分栏，却会被判成冲突），必须是严格小于
    const bool bColSep = (nCol + nColSpan <= o.nCol) || (o.nCol + o.nColSpan <= nCol);
    const bool bRowSep = (nRow + nRowSpan <= o.nRow) || (o.nRow + o.nRowSpan <= nRow);  // 20261031 ZJH 上下完全分开
    return !bColSep && !bRowSep;  // 20261031 ZJH 左右与上下都没分开才算重叠
}

// 20261031 ZJH 内建面板 id 转中文名，经翻译表取当前语言
QString panelTitle(const QString& strId) {
    // 20261031 ZJH 工位画面网格
    if (strId == QLatin1String(PanelId::kImage))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "工位画面");
    // 20261031 ZJH 判定块
    if (strId == QLatin1String(PanelId::kVerdict)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "判定块");
    // 20261031 ZJH 检查项表
    if (strId == QLatin1String(PanelId::kChecks))  return QCoreApplication::translate("quartz::ui::ScreenLayout", "检查项");
    // 20261031 ZJH 统计面板
    if (strId == QLatin1String(PanelId::kStats))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "统计");
    // 20261031 ZJH SPC 图
    if (strId == QLatin1String(PanelId::kSpc))     return QCoreApplication::translate("quartz::ui::ScreenLayout", "SPC 图");
    // 20261031 ZJH 只读参数面板
    if (strId == QLatin1String(PanelId::kProps))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "参数");
    // 20261031 ZJH 工位节点栏
    if (strId == QLatin1String(PanelId::kRail))    return QCoreApplication::translate("quartz::ui::ScreenLayout", "工位节点栏");
    // 20261031 ZJH 报警面板
    if (strId == QLatin1String(PanelId::kAlarm))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "报警");
    // 20261031 ZJH 日志面板
    if (strId == QLatin1String(PanelId::kLog))     return QCoreApplication::translate("quartz::ui::ScreenLayout", "日志");
    // 20261031 ZJH 历史与 NG 墙
    if (strId == QLatin1String(PanelId::kHistory)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "历史");
    if (strId == QLatin1String(PanelId::kAsmBoard))  return QCoreApplication::translate("quartz::ui::ScreenLayout", "装配看板");   // 20261011 ZJH Q3
    if (strId == QLatin1String(PanelId::kTplStatus)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "模板状态");   // 20261011 ZJH Q3
    if (strId == QLatin1String(PanelId::kSideTabs))  return QCoreApplication::translate("quartz::ui::ScreenLayout", "右栏页签");   // 20261022 ZJH 界面 P1-b
    if (strId == QLatin1String(PanelId::kCpk))       return QCoreApplication::translate("quartz::ui::ScreenLayout", "CPK");        // 20261109 ZJH CPK 统计 P1（页签名）
    // 20260914 ZJH 认不出就显示原始 id：布局文件可能来自更新版本，里面有本版还不认识的面板。
    // 显示 id 也比显示空白强——至少用户知道"这里有个我不认识的东西"，而不是以为界面坏了
    return strId;
}

// 20261102 ZJH 退役的内建面板（见头文件）：决定 U2 删 BV，原 PanelId::kAlign = "align"
bool isRetiredPanel(const QString& strKind) {
    static const QStringList s_lstRetired{QStringLiteral("align")};   // 20261102 ZJH 退役种类表（以后再删内建面板就加在这里）
    return s_lstRetired.contains(strKind);                            // 20261102 ZJH 在表里 = 退役
}

// 20261031 ZJH 从 id 取种类：井号前那段，内建 id 原样返回
QString kindOf(const QString& strId) {
    const int nHash = static_cast<int>(strId.indexOf(QLatin1Char('#')));  // 20261031 ZJH 井号的位置，没有时为负
    return nHash < 0 ? strId : strId.left(nHash);  // 20261031 ZJH 没有井号就是内建 id，本身即种类
}

// 20261031 ZJH id 带井号就是控件实例
bool isInstanceId(const QString& strId) {
    return strId.contains(QLatin1Char('#'));  // 20261031 ZJH 带井号返回真
}

// 20261031 ZJH 控件种类转中文名，不是控件种类时按面板名取
QString kindTitle(const QString& strKind) {
    // 20261031 ZJH 数值控件
    if (strKind == QLatin1String(PanelId::kNumeric))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "数值");
    // 20261031 ZJH 指示灯控件
    if (strKind == QLatin1String(PanelId::kIndicator)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "指示灯");
    // 20261031 ZJH 按钮控件
    if (strKind == QLatin1String(PanelId::kButton))    return QCoreApplication::translate("quartz::ui::ScreenLayout", "按钮");
    // 20261031 ZJH 单工位画面控件
    if (strKind == QLatin1String(PanelId::kView))      return QCoreApplication::translate("quartz::ui::ScreenLayout", "单工位画面");
    return panelTitle(strKind);  // 20261031 ZJH 不是可多实例的种类，按内建面板名取
}

// 20261031 ZJH 面板显示名：内建取面板名，实例拼成种类加绑定
QString panelTitleOf(const PanelPlacement& p) {
    if (!isInstanceId(p.strId)) return panelTitle(p.strId);  // 20261031 ZJH 内建面板直接取面板名
    // 20260915 ZJH 实例：种类 · 绑定。有标题用标题；否则数值/指示灯给「工位/键」、按钮给动作键、画面给工位
    const QString strKind = p.strKind.isEmpty() ? kindOf(p.strId) : p.strKind;
    const QString strLabel = p.config.value(QStringLiteral("label")).toString();  // 20261031 ZJH 用户自填的标题，优先用它
    QString strBind = strLabel;  // 20261031 ZJH 先拿标题当绑定说明
    if (strBind.isEmpty()) {     // 20261031 ZJH 没填标题时按绑定拼一句
        const QString strStation = p.config.value(QStringLiteral("station")).toString();  // 20261031 ZJH 绑定的工位
        const QString strSource = p.config.value(QStringLiteral("source")).toString();    // 20261031 ZJH 绑定的结果键
        const QString strAction = p.config.value(QStringLiteral("action")).toString();    // 20261031 ZJH 按钮绑定的动作
        if (!strAction.isEmpty()) strBind = strAction;  // 20261031 ZJH 按钮显示动作名
        else if (!strSource.isEmpty()) strBind = strStation + QLatin1Char('/') + strSource;  // 20261031 ZJH 数值和指示灯显示工位斜杠结果键
        else strBind = strStation;                      // 20261031 ZJH 单工位画面只显示工位
    }
    return strBind.isEmpty() ? kindTitle(strKind) : QStringLiteral("%1 · %2").arg(kindTitle(strKind), strBind);  // 20261031 ZJH 没有绑定说明就只显示种类名
}

// 20261031 ZJH 检测出厂布局：工位栏、画面、判定、检查项与右栏页签上屏，其余隐藏
// 20261104 ZJH 调机界面重排 P4：工位栏改成不上屏、画面铺满左边 9 列（判定、检查项与右栏页签照旧）；11-04 之前那一屏见 railFactoryLayout
ScreenLayout ScreenLayout::defaultLayout() {
    // 20260914 ZJH 出厂布局 = 今天 QSplitter 那一版的比例（左栏窄、中间画面吃满、右栏判定在上检查项在下）。
    // 第一次打开编辑器的人看到的就是他熟悉的屏幕，改动从"现状"出发而不是从一片空白出发——
    // 从空白开始的编辑器，现场十有八九是关掉走人
    ScreenLayout layout;
    // 20261031 ZJH 逐块列出出厂摆放：id、列、行、列宽、行高、是否上屏
    layout.m_vecPanels = {
        // 左栏：工位节点栏，2 列宽、通高
        // 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 13）：
        // 生产出厂不摆左栏——隐藏留在原格（隐藏不是删除），现场要就在「界面」里从控件库放回来；生产网格点格子照样切工位
        {QLatin1String(PanelId::kRail),    0, 0, 2, 8, false},
        // 中间：画面，7 列宽、通高（今天分割器给的是 180 : 1060 : 360，约 2 : 7 : 3）
        // 20261104 ZJH P4：画面从第 0 列起占 9 列，吃掉原来的左栏——多工位按 gridShape 左右并排（两个工位 = 1 × 2）
        {QLatin1String(PanelId::kImage),   0, 0, 9, 8, true},
        // 右栏上：判定块，3 列宽、2 行高
        {QLatin1String(PanelId::kVerdict), 9, 0, 3, 2, true},
        // 右栏中：检查项，3 列宽、4 行高
        {QLatin1String(PanelId::kChecks),  9, 2, 3, 4, true},
        // 20261011 ZJH Q3-T3 右栏下：模板状态，3 列宽、2 行高（设计 §2.4：取代统计那一格——操作员最先要知道的是模板还找不找得到）
        // 20261022 ZJH 界面 P1-b（docs/界面审核-2026-10-22.md）：模板状态改成隐藏，由下面的右栏页签代它上屏（页签第一页就是它）
        {QLatin1String(PanelId::kTplStatus), 9, 6, 3, 2, false},
        // 20261022 ZJH 界面 P1-b：右栏页签——模板 / 历史 / 报警三页。原来出厂报警与历史都不上屏，操作员确认不了报警、看不到 NG；
        // 用户 10-22 选「顶栏报警徽标 + 右栏页签」：占模板状态原来那一格，判定块与检查项不缩小
        {QLatin1String(PanelId::kSideTabs),  9, 6, 3, 2, true},
        // 20261011 ZJH Q3-T3：统计改成隐藏，留在原格（勾出来与模板状态同格，自己拖开或换下模板状态）
        {QLatin1String(PanelId::kStats),   9, 6, 3, 2, false},
        // 20260914 ZJH SPC 与参数缺省**不上屏**（bVisible=false）：它们今天是右栏的页签，
        // 摊平到网格上会把判定块与检查项挤小。现场要就自己在编辑器里勾出来——
        // 这也正是"隐藏而不是删除"这条设计的用处（见 PanelPlacement::bVisible 注释）
        {QLatin1String(PanelId::kSpc),     9, 6, 3, 2, false},
        {QLatin1String(PanelId::kProps),   9, 6, 3, 2, false},
        // 20260915 ZJH M3-T5：报警与日志同样缺省不上屏——报警有底栏一句提示兜着，日志是排障用的；现场要看就在
        // 编辑器里勾出来。出厂位置放右栏下，与统计同格（勾出来时自己拖开）
        {QLatin1String(PanelId::kAlarm),   9, 6, 3, 2, false},
        {QLatin1String(PanelId::kLog),     9, 6, 3, 2, false},
        // 20260915 ZJH M3-T4：历史与 NG 墙，同样缺省不上屏；它要的地方大（列表 + 回看图 + 检查项），出厂位置给右栏下 4 行
        {QLatin1String(PanelId::kHistory), 9, 4, 3, 4, false},
        // 20261011 ZJH Q3-T3：装配看板在检测出厂不上屏，出厂位置是整条右栏（装配出厂就是把它亮出来）
        {QLatin1String(PanelId::kAsmBoard), 9, 0, 3, 8, false},
    };
    return layout;  // 20261031 ZJH 返回出厂布局
}

// 20261104 ZJH P4：带左栏的出厂（见头文件）——11-04 之前的检测出厂：从新检测出厂出发，只把左栏放回、画面让回 2–8 列（其余一块不动，面板集合一样）
ScreenLayout ScreenLayout::railFactoryLayout() {
    ScreenLayout layout = defaultLayout();   // 20261104 ZJH 从新检测出厂出发
    if (PanelPlacement* pRail = layout.find(QLatin1String(PanelId::kRail))) pRail->bVisible = true;   // 20261104 ZJH 左栏上屏（出厂位置本来就是 0–1 列通高）
    if (PanelPlacement* pImage = layout.find(QLatin1String(PanelId::kImage))) {   // 20261104 ZJH 画面
        pImage->nCol = 2;       // 20261104 ZJH 从第 2 列起（让出左栏）
        pImage->nColSpan = 7;   // 20261104 ZJH 7 列宽，右边照旧挨着右栏
    }
    return layout;   // 20261104 ZJH 带左栏的出厂
}

// 20261031 ZJH 装配出厂布局：右栏换成装配看板
ScreenLayout ScreenLayout::defaultAssemblyLayout() {
    // 20261011 ZJH Q3-T3：从检测出厂出发——面板集合、隐藏面板的出厂位置都一样，换来换去不丢面板；
    // 右栏三块（判定 / 检查项 / 模板状态）与统计藏起来，装配看板亮出来占满右栏
    // 20261104 ZJH 调机界面重排 P4：改从带左栏的出厂出发——装配工位在生产网格里没有格子（planGridTiles 只摆有图的格），只能从左栏选，
    // 左栏照旧（检测出厂 P4 起去掉了左栏；对位工位的画面另一会话改）
    ScreenLayout layout = railFactoryLayout();
    // 20261022 ZJH 界面 P1-b：右栏页签与模板状态同一格，装配出厂一起藏（装配看板占满右栏）
    // 20261102 ZJH 第 1 刀 A9（docs/界面与原型操作对照-2026-11-02.md）：页签不再藏——原来方案里有一个装配工位，报警、历史、
    // 检测工位的检查项就全看不到了（原型的生产画面不论怎么组合都有）。判定块、检查项、模板状态、统计照旧不单独摆（检查项进页签）
    for (const char* szId : {PanelId::kVerdict, PanelId::kChecks, PanelId::kTplStatus, PanelId::kStats}) layout.setVisible(QLatin1String(szId), false);
    if (PanelPlacement* pBoard = layout.find(QLatin1String(PanelId::kAsmBoard))) {   // 20261102 ZJH 装配看板
        pBoard->nRowSpan = 6;     // 20261102 ZJH 让出右栏下 2 行给页签（页签在检测出厂的同一格：第 6–8 行）
        pBoard->bVisible = true;  // 20261031 ZJH 装配看板亮出来
    }
    return layout;   // 20261011 ZJH 装配出厂
}

// 20261031 ZJH 按 id 找面板，返回可改的指针，找不到返回空指针
PanelPlacement* ScreenLayout::find(const QString& strId) {
    for (PanelPlacement& p : m_vecPanels) {  // 20261031 ZJH 逐块线性找
        if (p.strId == strId) return &p;     // 20261031 ZJH 找到即返回它的地址
    }
    return nullptr;  // 20261031 ZJH 没找到
}

// 20261031 ZJH 按 id 找面板的只读版本
const PanelPlacement* ScreenLayout::find(const QString& strId) const {
    for (const PanelPlacement& p : m_vecPanels) {  // 20261031 ZJH 线性找
        if (p.strId == strId) return &p;           // 20261031 ZJH 找到即返回它的地址
    }
    return nullptr;  // 20261031 ZJH 没找到
}

// 20261031 ZJH 按 id 显示或隐藏一块面板
void ScreenLayout::setVisible(const QString& strId, bool bVisible) {
    if (PanelPlacement* pPanel = find(strId)) pPanel->bVisible = bVisible;  // 20261031 ZJH 找到才改，找不到的 id 不做事
}

// 20261031 ZJH 写成旧格式 JSON：网格尺寸加面板数组
QJsonObject ScreenLayout::toJson() const {
    QJsonArray arr;  // 20261031 ZJH 面板数组
    for (const PanelPlacement& p : m_vecPanels) {  // 20261031 ZJH 每块面板写一个对象
        QJsonObject o;  // 20261031 ZJH 一块面板的对象
        o.insert(QStringLiteral("id"), p.strId);   // 20261031 ZJH 面板 id
        o.insert(QStringLiteral("col"), p.nCol);   // 20261031 ZJH 左上角列
        o.insert(QStringLiteral("row"), p.nRow);   // 20261031 ZJH 左上角行
        o.insert(QStringLiteral("colSpan"), p.nColSpan);  // 20261031 ZJH 占几列
        o.insert(QStringLiteral("rowSpan"), p.nRowSpan);  // 20261031 ZJH 占几行
        o.insert(QStringLiteral("visible"), p.bVisible);  // 20261031 ZJH 是否上屏
        if (!p.strKind.isEmpty()) o.insert(QStringLiteral("kind"), p.strKind);   // 20260915 ZJH M8-T3 第三刀
        if (!p.config.isEmpty()) o.insert(QStringLiteral("config"), QJsonObject::fromVariantMap(p.config));  // 20261031 ZJH 有绑定才写 config
        arr.append(o);  // 20261031 ZJH 加进数组
    }
    QJsonObject root;   // 20261031 ZJH 顶层对象
    // 20260914 ZJH 把网格尺寸一起写进去：将来若改了 12×8，读老文件时才知道那些格号是按什么标度写的。
    // 现在还没有迁移逻辑（本版只认同一套尺寸），但不写的话将来连"能不能迁"都无从判断
    root.insert(QStringLiteral("cols"), kLayoutCols);
    root.insert(QStringLiteral("rows"), kLayoutRows);  // 20261031 ZJH 网格行数
    root.insert(QStringLiteral("panels"), arr);        // 20261031 ZJH 面板数组
    return root;  // 20261031 ZJH 返回整份 JSON
}

// 20261031 ZJH 读旧格式 JSON，坏布局整份回落出厂并在出错说明里说原因
ScreenLayout ScreenLayout::fromJson(const QJsonObject& obj, QString* pErr) {
    ScreenLayout layout;  // 20261031 ZJH 逐条读进来的布局
    const QJsonArray arr = obj.value(QStringLiteral("panels")).toArray();  // 20261031 ZJH 面板数组，缺键时为空
    if (arr.isEmpty()) {  // 20261031 ZJH 一块面板都没有
        if (pErr) *pErr = QStringLiteral("布局里一块面板都没有");   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return defaultLayout();  // 20261031 ZJH 回落出厂布局
    }
    // 20260914 ZJH 网格尺寸对不上就整份拒绝。按 12 列写的格号拿到 24 列的屏上去用，位置全是错的，
    // 而错得"看起来像个布局"——那比直接回落出厂布局难查得多
    const int nCols = obj.value(QStringLiteral("cols")).toInt(kLayoutCols);
    const int nRows = obj.value(QStringLiteral("rows")).toInt(kLayoutRows);    // 20261031 ZJH 文件里写的行数，缺键按本版
    if (nCols != kLayoutCols || nRows != kLayoutRows) {                        // 20261031 ZJH 网格尺寸与本版不同
        if (pErr) *pErr = QStringLiteral("布局网格是 %1×%2，本版用的是 %3×%4，已回落到出厂布局")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                              .arg(nCols).arg(nRows).arg(kLayoutCols).arg(kLayoutRows);
        return defaultLayout();  // 20261031 ZJH 回落出厂布局
    }
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 逐条读面板
        const QJsonObject o = v.toObject();  // 20261031 ZJH 一条面板的对象
        PanelPlacement p;                    // 20261031 ZJH 这一条读成的摆放
        p.strId = o.value(QStringLiteral("id")).toString();  // 20261031 ZJH 面板 id
        p.nCol = o.value(QStringLiteral("col")).toInt();     // 20261031 ZJH 左上角列，缺键为 0
        p.nRow = o.value(QStringLiteral("row")).toInt();     // 20261031 ZJH 左上角行，缺键为 0
        p.nColSpan = o.value(QStringLiteral("colSpan")).toInt(1);  // 20261031 ZJH 占几列，缺键为 1
        p.nRowSpan = o.value(QStringLiteral("rowSpan")).toInt(1);  // 20261031 ZJH 占几行，缺键为 1
        p.bVisible = o.value(QStringLiteral("visible")).toBool(true);  // 20261031 ZJH 是否上屏，缺键为显示
        if (p.strId.isEmpty()) continue;   // 没有 id 的条目无从对应任何部件，跳过
        // 20260915 ZJH M8-T3 第三刀：实例带种类与绑定；老文件没写 kind 的按 id 推
        p.strKind = o.value(QStringLiteral("kind")).toString();
        if (p.strKind.isEmpty() && isInstanceId(p.strId)) p.strKind = kindOf(p.strId);  // 20261031 ZJH 实例却没写种类，从 id 推
        p.config = o.value(QStringLiteral("config")).toObject().toVariantMap();         // 20261031 ZJH 控件绑定，缺键为空
        if (isRetiredPanel(p.strKind.isEmpty() ? p.strId : p.strKind)) continue;        // 20261102 ZJH 退役面板（BV 对位）：静默丢掉，不参与校验
        layout.m_vecPanels.push_back(p);  // 20261031 ZJH 收下这一条
    }
    // 20260915 ZJH M3-T5 实测暴露：布局文件是用户保存那一刻的面板清单，本版之后新增的面板（报警/日志）不在里面，
    // 编辑器的"显示哪些面板"清单按布局表列，于是新面板永远列不出来、勾不到。补齐规则：出厂布局里有、这份文件里没有的
    // 面板，按出厂位置**补进来且不上屏**——用户摆好的那几块一个像素不动，新面板等他自己去勾
    const ScreenLayout def = defaultLayout();   // 先落到具名变量，别对着临时对象的成员遍历
    for (const PanelPlacement& d : def.m_vecPanels) {  // 20261031 ZJH 逐块对照出厂布局补缺
        if (layout.find(d.strId)) continue;            // 20261031 ZJH 文件里已有的不动
        PanelPlacement added = d;                      // 20261031 ZJH 按出厂位置复制一份
        added.bVisible = false;                        // 20261031 ZJH 补进来的一律不上屏
        layout.m_vecPanels.push_back(added);           // 20261031 ZJH 追加到布局末尾
    }
    QString strErr;  // 20261031 ZJH 校验失败的原因
    if (!layout.validate(&strErr)) {                   // 20261031 ZJH 整份校验不通过
        // 20260914 ZJH **坏布局不许上屏**：整份拒绝、回落出厂布局，而不是"能读几条算几条"。
        // 半份布局比出厂布局更难让人看懂发生了什么——屏幕上少了两块，用户既不知道少了什么，
        // 也不知道该去哪把它找回来
        if (pErr) *pErr = QStringLiteral("布局不合法（%1），已回落到出厂布局").arg(strErr);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return defaultLayout();  // 20261031 ZJH 回落出厂布局
    }
    return layout;               // 20261031 ZJH 返回读好且合法的布局
}

// 20261031 ZJH 整份布局是否合法：尺寸非零、不越界、上屏的不重叠
bool ScreenLayout::validate(QString* pErr) const {
    for (int i = 0; i < m_vecPanels.size(); ++i) {  // 20261031 ZJH 逐块检查
        const PanelPlacement& p = m_vecPanels[i];   // 20261031 ZJH 当前检查的这一块
        if (p.nColSpan < 1 || p.nRowSpan < 1) {     // 20261031 ZJH 宽或高小于一格
            if (pErr) *pErr = QStringLiteral("「%1」尺寸为零").arg(panelTitleOf(p));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;  // 20261031 ZJH 尺寸为零即不合法
        }
        if (p.nCol < 0 || p.nRow < 0 || p.nCol + p.nColSpan > kLayoutCols || p.nRow + p.nRowSpan > kLayoutRows) {  // 20261031 ZJH 左上角为负或右下角超出网格
            if (pErr) *pErr = QStringLiteral("「%1」超出屏幕范围").arg(panelTitleOf(p));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;            // 20261031 ZJH 越界即不合法
        }
        if (!p.bVisible) continue;   // 隐藏的不上屏，不参与重叠
        for (int j = i + 1; j < m_vecPanels.size(); ++j) {        // 20261031 ZJH 只和后面的比，每一对只比一次
            if (!m_vecPanels[j].bVisible) continue;               // 20261031 ZJH 隐藏的那块不参与重叠判断
            if (p.overlaps(m_vecPanels[j])) {                     // 20261031 ZJH 两块上屏面板压在一起
                if (pErr) *pErr = QStringLiteral("「%1」与「%2」重叠")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                                      .arg(panelTitle(p.strId), panelTitle(m_vecPanels[j].strId));
                return false;  // 20261031 ZJH 重叠即不合法
            }
        }
    }
    return true;  // 20261031 ZJH 全部通过
}

}
