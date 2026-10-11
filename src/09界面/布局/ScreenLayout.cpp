#include "ScreenLayout.h"
#include <algorithm>   // 20260922 ZJH clampWindowMinimum 用 std::min

#include <QJsonArray>
#include <QJsonValue>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260922 ZJH 见头文件。两条边各自钳，互不影响——只在宽度上超标时不该连高度一起压
QSize clampWindowMinimum(QSize szWant, QSize szAvail) {
    // 20260922 ZJH 屏幕尺寸拿不到（无头 / 多屏拔掉了）时原样返回：
    // 宁可不钳，也不要凭一个非法的屏幕尺寸把窗口压成一条缝
    if (szAvail.width() <= 0 || szAvail.height() <= 0) return szWant;
    return QSize(std::min(szWant.width(),  szAvail.width()),
                 std::min(szWant.height(), szAvail.height()));
}


bool PanelPlacement::operator==(const PanelPlacement& o) const {
    return strId == o.strId && nCol == o.nCol && nRow == o.nRow
        && nColSpan == o.nColSpan && nRowSpan == o.nRowSpan && bVisible == o.bVisible
        && strKind == o.strKind && config == o.config;   // 20260915 ZJH M8-T3 第三刀
}

bool PanelPlacement::overlaps(const PanelPlacement& o) const {
    // 20260914 ZJH 矩形相交。用 <= 会把"边挨着"也算成重叠（12 列的屏幕上，第 0..5 列与第 6..11 列
    // 明明是严丝合缝的左右分栏，却会被判成冲突），必须是严格小于
    const bool bColSep = (nCol + nColSpan <= o.nCol) || (o.nCol + o.nColSpan <= nCol);
    const bool bRowSep = (nRow + nRowSpan <= o.nRow) || (o.nRow + o.nRowSpan <= nRow);
    return !bColSep && !bRowSep;
}

QString panelTitle(const QString& strId) {
    if (strId == QLatin1String(PanelId::kImage))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "工位画面");
    if (strId == QLatin1String(PanelId::kVerdict)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "判定块");
    if (strId == QLatin1String(PanelId::kChecks))  return QCoreApplication::translate("quartz::ui::ScreenLayout", "检查项");
    if (strId == QLatin1String(PanelId::kStats))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "统计");
    if (strId == QLatin1String(PanelId::kSpc))     return QCoreApplication::translate("quartz::ui::ScreenLayout", "SPC 图");
    if (strId == QLatin1String(PanelId::kProps))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "参数");
    if (strId == QLatin1String(PanelId::kRail))    return QCoreApplication::translate("quartz::ui::ScreenLayout", "工位节点栏");
    if (strId == QLatin1String(PanelId::kAlarm))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "报警");
    if (strId == QLatin1String(PanelId::kLog))     return QCoreApplication::translate("quartz::ui::ScreenLayout", "日志");
    if (strId == QLatin1String(PanelId::kHistory)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "历史");
    if (strId == QLatin1String(PanelId::kAlign))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "对位");   // 20261005 ZJH BV 对位 P1-6a
    if (strId == QLatin1String(PanelId::kAsmBoard))  return QCoreApplication::translate("quartz::ui::ScreenLayout", "装配看板");   // 20261011 ZJH Q3
    if (strId == QLatin1String(PanelId::kTplStatus)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "模板状态");   // 20261011 ZJH Q3
    // 20260914 ZJH 认不出就显示原始 id：布局文件可能来自更新版本，里面有本版还不认识的面板。
    // 显示 id 也比显示空白强——至少用户知道"这里有个我不认识的东西"，而不是以为界面坏了
    return strId;
}

QString kindOf(const QString& strId) {
    const int nHash = static_cast<int>(strId.indexOf(QLatin1Char('#')));
    return nHash < 0 ? strId : strId.left(nHash);
}

bool isInstanceId(const QString& strId) {
    return strId.contains(QLatin1Char('#'));
}

QString kindTitle(const QString& strKind) {
    if (strKind == QLatin1String(PanelId::kNumeric))   return QCoreApplication::translate("quartz::ui::ScreenLayout", "数值");
    if (strKind == QLatin1String(PanelId::kIndicator)) return QCoreApplication::translate("quartz::ui::ScreenLayout", "指示灯");
    if (strKind == QLatin1String(PanelId::kButton))    return QCoreApplication::translate("quartz::ui::ScreenLayout", "按钮");
    if (strKind == QLatin1String(PanelId::kView))      return QCoreApplication::translate("quartz::ui::ScreenLayout", "单工位画面");
    return panelTitle(strKind);
}

QString panelTitleOf(const PanelPlacement& p) {
    if (!isInstanceId(p.strId)) return panelTitle(p.strId);
    // 20260915 ZJH 实例：种类 · 绑定。有标题用标题；否则数值/指示灯给「工位/键」、按钮给动作键、画面给工位
    const QString strKind = p.strKind.isEmpty() ? kindOf(p.strId) : p.strKind;
    const QString strLabel = p.config.value(QStringLiteral("label")).toString();
    QString strBind = strLabel;
    if (strBind.isEmpty()) {
        const QString strStation = p.config.value(QStringLiteral("station")).toString();
        const QString strSource = p.config.value(QStringLiteral("source")).toString();
        const QString strAction = p.config.value(QStringLiteral("action")).toString();
        if (!strAction.isEmpty()) strBind = strAction;
        else if (!strSource.isEmpty()) strBind = strStation + QLatin1Char('/') + strSource;
        else strBind = strStation;
    }
    return strBind.isEmpty() ? kindTitle(strKind) : QStringLiteral("%1 · %2").arg(kindTitle(strKind), strBind);
}

QStringList instanceKinds() {
    return {QLatin1String(PanelId::kNumeric), QLatin1String(PanelId::kIndicator),
            QLatin1String(PanelId::kButton), QLatin1String(PanelId::kView)};
}

QStringList allPanelIds() {
    return {QLatin1String(PanelId::kImage), QLatin1String(PanelId::kVerdict),
            QLatin1String(PanelId::kChecks), QLatin1String(PanelId::kStats),
            QLatin1String(PanelId::kSpc),   QLatin1String(PanelId::kProps),
            QLatin1String(PanelId::kRail)};
}

ScreenLayout ScreenLayout::defaultLayout() {
    // 20260914 ZJH 出厂布局 = 今天 QSplitter 那一版的比例（左栏窄、中间画面吃满、右栏判定在上检查项在下）。
    // 第一次打开编辑器的人看到的就是他熟悉的屏幕，改动从"现状"出发而不是从一片空白出发——
    // 从空白开始的编辑器，现场十有八九是关掉走人
    ScreenLayout layout;
    layout.m_vecPanels = {
        // 左栏：工位节点栏，2 列宽、通高
        {QLatin1String(PanelId::kRail),    0, 0, 2, 8, true},
        // 中间：画面，7 列宽、通高（今天分割器给的是 180 : 1060 : 360，约 2 : 7 : 3）
        {QLatin1String(PanelId::kImage),   2, 0, 7, 8, true},
        // 右栏上：判定块，3 列宽、2 行高
        {QLatin1String(PanelId::kVerdict), 9, 0, 3, 2, true},
        // 右栏中：检查项，3 列宽、4 行高
        {QLatin1String(PanelId::kChecks),  9, 2, 3, 4, true},
        // 20261011 ZJH Q3-T3 右栏下：模板状态，3 列宽、2 行高（设计 §2.4：取代统计那一格——操作员最先要知道的是模板还找不找得到）
        {QLatin1String(PanelId::kTplStatus), 9, 6, 3, 2, true},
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
        // 20261005 ZJH BV 对位 P1-6a：对位面板同样缺省不上屏（没有对位工位的产线用不上）；出厂位置给右栏下 2 行，勾出来时自己拖开
        {QLatin1String(PanelId::kAlign),   9, 6, 3, 2, false},
        // 20261011 ZJH Q3-T3：装配看板在检测出厂不上屏，出厂位置是整条右栏（装配出厂就是把它亮出来）
        {QLatin1String(PanelId::kAsmBoard), 9, 0, 3, 8, false},
    };
    return layout;
}

ScreenLayout ScreenLayout::defaultAssemblyLayout() {
    // 20261011 ZJH Q3-T3：从检测出厂出发——面板集合、隐藏面板的出厂位置都一样，换来换去不丢面板；
    // 右栏三块（判定 / 检查项 / 模板状态）与统计藏起来，装配看板亮出来占满右栏
    ScreenLayout layout = defaultLayout();
    for (const char* szId : {PanelId::kVerdict, PanelId::kChecks, PanelId::kTplStatus, PanelId::kStats}) layout.setVisible(QLatin1String(szId), false);
    layout.setVisible(QLatin1String(PanelId::kAsmBoard), true);
    return layout;   // 20261011 ZJH 装配出厂
}

PanelPlacement* ScreenLayout::find(const QString& strId) {
    for (PanelPlacement& p : m_vecPanels) {
        if (p.strId == strId) return &p;
    }
    return nullptr;
}

const PanelPlacement* ScreenLayout::find(const QString& strId) const {
    for (const PanelPlacement& p : m_vecPanels) {
        if (p.strId == strId) return &p;
    }
    return nullptr;
}

bool ScreenLayout::canPlace(const QString& strId, int nCol, int nRow, int nColSpan, int nRowSpan, QString* pWhyNot) const {
    // ① 尺寸：至少一格。零/负尺寸的面板会**消失**，而用户不知道它去哪了
    if (nColSpan < 1 || nRowSpan < 1) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "面板至少要占 1 × 1 格");
        return false;
    }
    // ② 越界：拖出屏幕的那部分永远看不到
    if (nCol < 0 || nRow < 0 || nCol + nColSpan > kLayoutCols || nRow + nRowSpan > kLayoutRows) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "超出屏幕范围（%1 × %2 格）").arg(kLayoutCols).arg(kLayoutRows);
        return false;
    }
    // ③ 与别的**可见**面板重叠：被压住的那块只露一角，现场会报"软件显示不全"而不会想到是自己拖的
    const PanelPlacement probe{strId, nCol, nRow, nColSpan, nRowSpan, true};
    for (const PanelPlacement& p : m_vecPanels) {
        if (p.strId == strId) continue;   // ④ 与自己不算（拖动中的那块要先从占用图里摘掉）
        if (!p.bVisible) continue;        // 隐藏的不上屏，不占地方
        if (probe.overlaps(p)) {
            if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "与「%1」重叠了").arg(panelTitleOf(p));
            return false;
        }
    }
    return true;
}

bool ScreenLayout::place(const QString& strId, int nCol, int nRow, int nColSpan, int nRowSpan, QString* pWhyNot) {
    PanelPlacement* pPanel = find(strId);
    if (!pPanel) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "没有「%1」这块面板").arg(strId);
        return false;
    }
    if (!canPlace(strId, nCol, nRow, nColSpan, nRowSpan, pWhyNot)) return false;
    // 20260914 ZJH 校验通过才改。不合法时**一个字都不改**——拖拽被拒时面板弹回原位，
    // 比"尽量摆一个差不多的位置"可预测得多（现场最怕"我拖了一下，结果别的地方也变了"）
    pPanel->nCol = nCol;
    pPanel->nRow = nRow;
    pPanel->nColSpan = nColSpan;
    pPanel->nRowSpan = nRowSpan;
    return true;
}

void ScreenLayout::setVisible(const QString& strId, bool bVisible) {
    if (PanelPlacement* pPanel = find(strId)) pPanel->bVisible = bVisible;
}

void ScreenLayout::snapToCell(int nPxX, int nPxY, int nPxW, int nPxH, int* pCol, int* pRow) {
    // 20260914 ZJH 像素 → 最近的格子。拖拽时每动一下都调它，"自由拖 + 吸附落点"这件事因而是纯算术。
    // 画布尺寸为零时（部件还没 show 过）不做除零，落到 0 格
    const int nCellW = nPxW > 0 ? nPxW / kLayoutCols : 0;
    const int nCellH = nPxH > 0 ? nPxH / kLayoutRows : 0;
    int nCol = nCellW > 0 ? nPxX / nCellW : 0;
    int nRow = nCellH > 0 ? nPxY / nCellH : 0;
    // 20260914 ZJH 夹在合法范围内：鼠标拖出画布外时算出来的格号会越界，夹住比让调用方各夹各的稳
    nCol = qBound(0, nCol, kLayoutCols - 1);
    nRow = qBound(0, nRow, kLayoutRows - 1);
    if (pCol) *pCol = nCol;
    if (pRow) *pRow = nRow;
}

QJsonObject ScreenLayout::toJson() const {
    QJsonArray arr;
    for (const PanelPlacement& p : m_vecPanels) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), p.strId);
        o.insert(QStringLiteral("col"), p.nCol);
        o.insert(QStringLiteral("row"), p.nRow);
        o.insert(QStringLiteral("colSpan"), p.nColSpan);
        o.insert(QStringLiteral("rowSpan"), p.nRowSpan);
        o.insert(QStringLiteral("visible"), p.bVisible);
        if (!p.strKind.isEmpty()) o.insert(QStringLiteral("kind"), p.strKind);   // 20260915 ZJH M8-T3 第三刀
        if (!p.config.isEmpty()) o.insert(QStringLiteral("config"), QJsonObject::fromVariantMap(p.config));
        arr.append(o);
    }
    QJsonObject root;
    // 20260914 ZJH 把网格尺寸一起写进去：将来若改了 12×8，读老文件时才知道那些格号是按什么标度写的。
    // 现在还没有迁移逻辑（本版只认同一套尺寸），但不写的话将来连"能不能迁"都无从判断
    root.insert(QStringLiteral("cols"), kLayoutCols);
    root.insert(QStringLiteral("rows"), kLayoutRows);
    root.insert(QStringLiteral("panels"), arr);
    return root;
}

ScreenLayout ScreenLayout::fromJson(const QJsonObject& obj, QString* pErr) {
    ScreenLayout layout;
    const QJsonArray arr = obj.value(QStringLiteral("panels")).toArray();
    if (arr.isEmpty()) {
        if (pErr) *pErr = QStringLiteral("布局里一块面板都没有");   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return defaultLayout();
    }
    // 20260914 ZJH 网格尺寸对不上就整份拒绝。按 12 列写的格号拿到 24 列的屏上去用，位置全是错的，
    // 而错得"看起来像个布局"——那比直接回落出厂布局难查得多
    const int nCols = obj.value(QStringLiteral("cols")).toInt(kLayoutCols);
    const int nRows = obj.value(QStringLiteral("rows")).toInt(kLayoutRows);
    if (nCols != kLayoutCols || nRows != kLayoutRows) {
        if (pErr) *pErr = QStringLiteral("布局网格是 %1×%2，本版用的是 %3×%4，已回落到出厂布局")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                              .arg(nCols).arg(nRows).arg(kLayoutCols).arg(kLayoutRows);
        return defaultLayout();
    }
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        PanelPlacement p;
        p.strId = o.value(QStringLiteral("id")).toString();
        p.nCol = o.value(QStringLiteral("col")).toInt();
        p.nRow = o.value(QStringLiteral("row")).toInt();
        p.nColSpan = o.value(QStringLiteral("colSpan")).toInt(1);
        p.nRowSpan = o.value(QStringLiteral("rowSpan")).toInt(1);
        p.bVisible = o.value(QStringLiteral("visible")).toBool(true);
        if (p.strId.isEmpty()) continue;   // 没有 id 的条目无从对应任何部件，跳过
        // 20260915 ZJH M8-T3 第三刀：实例带种类与绑定；老文件没写 kind 的按 id 推
        p.strKind = o.value(QStringLiteral("kind")).toString();
        if (p.strKind.isEmpty() && isInstanceId(p.strId)) p.strKind = kindOf(p.strId);
        p.config = o.value(QStringLiteral("config")).toObject().toVariantMap();
        layout.m_vecPanels.push_back(p);
    }
    // 20260915 ZJH M3-T5 实测暴露：布局文件是用户保存那一刻的面板清单，本版之后新增的面板（报警/日志）不在里面，
    // 编辑器的"显示哪些面板"清单按布局表列，于是新面板永远列不出来、勾不到。补齐规则：出厂布局里有、这份文件里没有的
    // 面板，按出厂位置**补进来且不上屏**——用户摆好的那几块一个像素不动，新面板等他自己去勾
    const ScreenLayout def = defaultLayout();   // 先落到具名变量，别对着临时对象的成员遍历
    for (const PanelPlacement& d : def.m_vecPanels) {
        if (layout.find(d.strId)) continue;
        PanelPlacement added = d;
        added.bVisible = false;
        layout.m_vecPanels.push_back(added);
    }
    QString strErr;
    if (!layout.validate(&strErr)) {
        // 20260914 ZJH **坏布局不许上屏**：整份拒绝、回落出厂布局，而不是"能读几条算几条"。
        // 半份布局比出厂布局更难让人看懂发生了什么——屏幕上少了两块，用户既不知道少了什么，
        // 也不知道该去哪把它找回来
        if (pErr) *pErr = QStringLiteral("布局不合法（%1），已回落到出厂布局").arg(strErr);   // 20260930 ZJH P6e：只进日志（i18n: skip）
        return defaultLayout();
    }
    return layout;
}

bool ScreenLayout::showAnywhere(const QString& strId, QString* pWhyNot, bool* pMoved) {
    PanelPlacement* pPanel = find(strId);
    if (!pPanel) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "没有「%1」这块面板").arg(strId);
        return false;
    }
    if (pMoved) *pMoved = false;
    // ① 自己原来的位置还空着：最好的结果，一个像素不动
    if (canPlace(strId, pPanel->nCol, pPanel->nRow, pPanel->nColSpan, pPanel->nRowSpan)) {
        pPanel->bVisible = true;
        return true;
    }
    // ② 同尺寸找空地；③ 逐级缩小（先缩长边）直到 1×1。行优先扫描：靠上靠左的空地先用，与人眼找空位的顺序一致
    int nColSpan = pPanel->nColSpan, nRowSpan = pPanel->nRowSpan;
    while (nColSpan >= 1 && nRowSpan >= 1) {
        for (int nRow = 0; nRow + nRowSpan <= kLayoutRows; ++nRow) {
            for (int nCol = 0; nCol + nColSpan <= kLayoutCols; ++nCol) {
                if (!canPlace(strId, nCol, nRow, nColSpan, nRowSpan)) continue;
                pPanel->nCol = nCol; pPanel->nRow = nRow; pPanel->nColSpan = nColSpan; pPanel->nRowSpan = nRowSpan;
                pPanel->bVisible = true;
                if (pMoved) *pMoved = true;
                return true;
            }
        }
        if (nColSpan >= nRowSpan && nColSpan > 1) --nColSpan;
        else if (nRowSpan > 1) --nRowSpan;
        else break;
    }
    if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "屏幕上一格空地都没有了，先把别的面板缩小或隐藏");
    return false;
}

QString ScreenLayout::addPanel(const QString& strKind, const QVariantMap& config, int nColSpan, int nRowSpan, QString* pWhyNot) {
    if (!instanceKinds().contains(strKind)) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "没有「%1」这种控件").arg(strKind);
        return QString();
    }
    // 20260915 ZJH 序号取现有同种类实例的最大值 + 1，删掉中间一个也不复用它的号——布局文件里的 id 一旦出现过就不再指别的东西
    int nMax = 0;
    for (const PanelPlacement& p : m_vecPanels) {
        if (kindOf(p.strId) != strKind || !isInstanceId(p.strId)) continue;
        nMax = qMax(nMax, p.strId.mid(static_cast<int>(strKind.size()) + 1).toInt());
    }
    PanelPlacement p;
    p.strId = QStringLiteral("%1#%2").arg(strKind).arg(nMax + 1);
    p.strKind = strKind;
    p.config = config;
    p.nColSpan = qMax(1, nColSpan);
    p.nRowSpan = qMax(1, nRowSpan);
    p.bVisible = false;
    m_vecPanels.push_back(p);
    QString strWhy;
    if (!showAnywhere(p.strId, &strWhy)) {
        m_vecPanels.removeLast();   // 放不下就当没加过
        if (pWhyNot) *pWhyNot = strWhy;
        return QString();
    }
    return p.strId;
}

bool ScreenLayout::removePanel(const QString& strId, QString* pWhyNot) {
    if (!isInstanceId(strId)) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "「%1」是内建面板，只能隐藏不能删").arg(panelTitle(strId));
        return false;
    }
    for (int i = 0; i < m_vecPanels.size(); ++i) {
        if (m_vecPanels[i].strId != strId) continue;
        m_vecPanels.removeAt(i);
        return true;
    }
    if (pWhyNot) *pWhyNot = QCoreApplication::translate("quartz::ui::ScreenLayout", "没有「%1」这块面板").arg(strId);
    return false;
}

bool ScreenLayout::setConfig(const QString& strId, const QVariantMap& config) {
    PanelPlacement* pPanel = find(strId);
    if (!pPanel || !isInstanceId(strId)) return false;
    pPanel->config = config;
    return true;
}

bool ScreenLayout::validate(QString* pErr) const {
    for (int i = 0; i < m_vecPanels.size(); ++i) {
        const PanelPlacement& p = m_vecPanels[i];
        if (p.nColSpan < 1 || p.nRowSpan < 1) {
            if (pErr) *pErr = QStringLiteral("「%1」尺寸为零").arg(panelTitleOf(p));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;
        }
        if (p.nCol < 0 || p.nRow < 0 || p.nCol + p.nColSpan > kLayoutCols || p.nRow + p.nRowSpan > kLayoutRows) {
            if (pErr) *pErr = QStringLiteral("「%1」超出屏幕范围").arg(panelTitleOf(p));   // 20260930 ZJH P6e：只进日志（i18n: skip）
            return false;
        }
        if (!p.bVisible) continue;   // 隐藏的不上屏，不参与重叠
        for (int j = i + 1; j < m_vecPanels.size(); ++j) {
            if (!m_vecPanels[j].bVisible) continue;
            if (p.overlaps(m_vecPanels[j])) {
                if (pErr) *pErr = QStringLiteral("「%1」与「%2」重叠")   // 20260930 ZJH P6e：只进日志（i18n: skip）
                                      .arg(panelTitle(p.strId), panelTitle(m_vecPanels[j].strId));
                return false;
            }
        }
    }
    return true;
}

}
