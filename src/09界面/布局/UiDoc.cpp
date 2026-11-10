// 20261019 ZJH Q14a：见 UiDoc.h 头注
#include "UiDoc.h"
#include "UiCatalog.h"    // 20261019 ZJH 种类规格（单例、缺省尺寸、属性收拾）
#include "UiGeometry.h"   // 20261019 ZJH 夹进工作区（uiClampInto）
#include "UiI18n.h"       // 20261019 ZJH Q14g：视图名译文的收拾

#include <QCoreApplication>     // 20261019 ZJH 视图缺省名的翻译
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>   // 20261019 ZJH 背景色 #rrggbb、编号 view<n> / 种类#n 的格式
#include <QSaveFile>
#include <QSet>

#include <algorithm>   // 20261019 ZJH std::max
#include <cmath>       // 20261019 ZJH std::isfinite（读数时判非有限）

namespace quartz::ui {

namespace {

constexpr int kLegacyCell = 100;   // 20261019 ZJH 旧网格一格 = 100 设计像素（R11）
constexpr int kLegacyInset = 2;    // 20261019 ZJH 相邻两块之间各缩 2 px（旧 QGridLayout 间距 4 px）
// 20261110 ZJH S1：设计页贴边 / 整理用的标准缝（UiGeometry.h 的 kUiPanelGap）就是这里两边各缩的合计——改一个必须改另一个
static_assert(kUiPanelGap == 2 * kLegacyInset, "kUiPanelGap must equal the legacy inset on both sides");
static_assert(kUiDefaultViewW == kLayoutCols * kLegacyCell && kUiDefaultViewH == kLayoutRows * kLegacyCell,   // 20261019 ZJH 缺省工作区必须正好是 12 × 8 个 100 px 格
              "default view size must map the legacy 12 x 8 grid to 100 px cells");   // 20261019 ZJH 缺省工作区与旧网格对不上：编译期拦下

// 20261019 ZJH 读一个整数：手改文件里写成小数（10.5）的四舍五入收；不是数、非有限、超出 ±2e9 的取缺省
// （QJsonValue::toInt 对不是整数的数一律给缺省值，10.5 会静默变成 0，控件跑到左上角）
int jsonInt(const QJsonValue& v, int nDefault) {
    if (!v.isDouble()) return nDefault;   // 20261019 ZJH 没写 / 不是数：缺省
    const double d = v.toDouble();        // 20261019 ZJH 数值
    if (!std::isfinite(d) || d < -2.0e9 || d > 2.0e9) return nDefault;   // 20261019 ZJH 非有限 / 超范围：缺省（2e9 给 qRound 留出 int 余量）
    return qRound(d);   // 20261019 ZJH 返回四舍五入后的整数
}

// 20261019 ZJH 一块旧格子换算成像素：贴着中央区边缘的边不缩（旧网格边距 0），与邻居挨着的边缩 2 px（两边合起来 4 px 间距）
QRect legacyRect(const PanelPlacement& p) {
    const int nX0 = p.nCol * kLegacyCell + (p.nCol > 0 ? kLegacyInset : 0);   // 20261019 ZJH 左边：不贴左缘就缩
    const int nX1 = (p.nCol + p.nColSpan) * kLegacyCell - (p.nCol + p.nColSpan < kLayoutCols ? kLegacyInset : 0);   // 20261019 ZJH 右边：不贴右缘就缩
    const int nY0 = p.nRow * kLegacyCell + (p.nRow > 0 ? kLegacyInset : 0);   // 20261019 ZJH 上边
    const int nY1 = (p.nRow + p.nRowSpan) * kLegacyCell - (p.nRow + p.nRowSpan < kLayoutRows ? kLegacyInset : 0);   // 20261019 ZJH 下边
    return QRect(nX0, nY0, nX1 - nX0, nY1 - nY0);   // 20261019 ZJH 返回像素矩形
}

// 20261019 ZJH 角色 → 运行视图表下标（越界当操作员，不越界访问）
int roleIndex(Role role) {
    const int n = static_cast<int>(role);   // 20261019 ZJH 枚举值即下标（Operator 0 / Engineer 1 / Admin 2）
    return (n >= 0 && n < 3) ? n : 0;       // 20261019 ZJH 返回合法下标
}

// 20261019 ZJH 编号是不是「种类#n」（n 为正整数）：实例编号唯一合法的写法（评审 A-M6）
bool isInstanceIdOf(const QString& strId, const QString& strKind) {
    const QString strPrefix = strKind + QLatin1Char('#');   // 20261019 ZJH 「种类#」
    if (!strId.startsWith(strPrefix)) return false;          // 20261019 ZJH 前缀不对
    bool bOk = false;                                        // 20261019 ZJH 「#」后面是不是整数
    const int n = strId.mid(strPrefix.size()).toInt(&bOk);   // 20261019 ZJH 序号
    return bOk && n > 0;                                     // 20261019 ZJH 正整数才算
}

// 20261019 ZJH 两份控件表一样（顺序不论）：一样多、对方每一个都能按编号找到且逐字段相同
bool sameWidgets(const QVector<UiWidget>& vecA, const QVector<UiWidget>& vecB) {
    if (vecA.size() != vecB.size()) return false;   // 20261019 ZJH 个数不同：不一样
    for (const UiWidget& b : vecB) {                // 20261019 ZJH 对方的每一个
        bool bFound = false;   // 20261019 ZJH 对方这一个在本表里找到没有
        for (const UiWidget& a : vecA) {   // 20261019 ZJH 按编号找
            if (a.strId != b.strId) continue;       // 20261019 ZJH 按编号对上
            bFound = (a == b);                      // 20261019 ZJH 逐字段比
            break;
        }
        if (!bFound) return false;                  // 20261019 ZJH 缺一个或改过一个：不一样
    }
    return true;   // 20261019 ZJH 一个不差
}

// 20261019 ZJH 视图缺省名「视图 N」（用户在页签上双击可改）
QString defaultViewName(int nIndex) {
    return QCoreApplication::translate("quartz::ui::UiDoc", "视图 %1").arg(nIndex + 1);   // 20261019 ZJH 从 1 数
}

}   // namespace

// ============================================================================ UiWidget / UiView

// 20261019 ZJH 控件逐字段相等
bool UiWidget::operator==(const UiWidget& o) const {
    return strId == o.strId && strKind == o.strKind && rc == o.rc && mapProps == o.mapProps;   // 20261019 ZJH 逐字段
}

// 20261019 ZJH 按编号找下标（见头文件）
int UiView::indexOf(const QString& strWidgetId) const {
    for (int i = 0; i < vecWidgets.size(); ++i) {           // 20261019 ZJH 线性找（一个视图几十个控件）
        if (vecWidgets.at(i).strId == strWidgetId) return i;  // 20261019 ZJH 找到：返回下标
    }
    return -1;   // 20261019 ZJH 没有
}

// 20261019 ZJH 按编号找控件（只读）
const UiWidget* UiView::find(const QString& strWidgetId) const {
    const int n = indexOf(strWidgetId);               // 20261019 ZJH 先找下标
    return n < 0 ? nullptr : &vecWidgets.at(n);       // 20261019 ZJH 没有返回空指针
}

// 20261019 ZJH 按编号找控件（可写）
UiWidget* UiView::find(const QString& strWidgetId) {
    const int n = indexOf(strWidgetId);   // 20261019 ZJH 先找下标
    return n < 0 ? nullptr : &vecWidgets[n];   // 20261019 ZJH 没有返回空指针
}

// 20261019 ZJH 视图逐字段相等
bool UiView::operator==(const UiView& o) const {
    return strId == o.strId && strName == o.strName && sz == o.sz && strBg == o.strBg && vecWidgets == o.vecWidgets   // 20261019 ZJH 逐字段（控件按先后比：Z 顺序也是内容）
        && arrAccess == o.arrAccess   // 20261019 ZJH Q14d：访问权限也是内容
        && strBgImage == o.strBgImage && ptBgOffset == o.ptBgOffset   // 20261019 ZJH Q14e：背景图与偏移
        && mapNames == o.mapNames;   // 20261019 ZJH Q14g：视图名译文也是内容
}

// 20261019 ZJH Q14d：某角色对这个视图的访问权限
UiAccess UiView::access(Role role) const {
    return arrAccess.at(roleIndex(role));   // 20261019 ZJH 按角色下标取
}

// 20261019 ZJH Q14d：访问权限的存盘键（见头文件）
QString uiAccessKey(UiAccess eAccess) {
    switch (eAccess) {   // 20261019 ZJH 三档
    case UiAccess::None:  return QStringLiteral("none");    // 20261019 ZJH 不能访问
    case UiAccess::Read:  return QStringLiteral("read");    // 20261019 ZJH 只读
    case UiAccess::Write: return QStringLiteral("write");   // 20261019 ZJH 读写
    }
    return QStringLiteral("write");   // 20261019 ZJH 走不到（枚举全覆盖）
}

// 20261019 ZJH Q14d：存盘键 → 访问权限（见头文件）
bool uiAccessFromKey(const QString& strKey, UiAccess* pAccess) {
    for (UiAccess a : {UiAccess::None, UiAccess::Read, UiAccess::Write}) {   // 20261019 ZJH 逐档比
        if (strKey == uiAccessKey(a)) {   // 20261019 ZJH 对上
            *pAccess = a;   // 20261019 ZJH 交出
            return true;   // 20261019 ZJH 认得
        }
    }
    return false;   // 20261019 ZJH 认不出
}

// 20261019 ZJH Q14d：访问权限的显示名（见头文件）
QString uiAccessTitle(UiAccess eAccess) {
    switch (eAccess) {   // 20261019 ZJH 三档
    case UiAccess::None:  return QCoreApplication::translate("quartz::ui::UiDoc", "不能访问");   // 20261019 ZJH 同 MERLIC
    case UiAccess::Read:  return QCoreApplication::translate("quartz::ui::UiDoc", "只读");       // 20261019 ZJH 看得见、不能改
    case UiAccess::Write: return QCoreApplication::translate("quartz::ui::UiDoc", "读写");       // 20261019 ZJH 缺省
    }
    return QString();   // 20261019 ZJH 走不到（枚举全覆盖）
}

// ============================================================================ 自由函数

// 20261019 ZJH 一套旧布局换算成一个视图（见头文件，R11）
UiView uiViewFromLegacy(const ScreenLayout& layout, const QString& strViewId, const QString& strName) {
    UiView view;                       // 20261019 ZJH 换算出来的视图
    view.strId = strViewId;   // 20261019 ZJH 视图编号
    view.strName = strName;   // 20261019 ZJH 视图名
    view.sz = QSize(kUiDefaultViewW, kUiDefaultViewH);   // 20261019 ZJH 1200 × 800：一格 100 × 100
    for (const PanelPlacement& p : layout.panels()) {   // 20261019 ZJH 旧布局的每一块（旧布局不许重叠，先后无所谓，按文件顺序）
        if (!p.bVisible) continue;                       // 20261019 ZJH 隐藏的丢掉（R4：没有「隐藏」）
        UiWidget w;   // 20261019 ZJH 换算出来的控件
        w.strId = p.strId;                                                  // 20261019 ZJH 编号原样（内建 = 种类、实例「种类#n」）
        w.strKind = p.strKind.isEmpty() ? kindOf(p.strId) : p.strKind;      // 20261019 ZJH 种类：实例有 kind，内建按编号推
        w.rc = legacyRect(p);                                               // 20261019 ZJH 格子 → 像素
        w.mapProps = uiNormalizeProps(w.strKind, p.config);                 // 20261019 ZJH 实例的 config 原样成为属性，再按规格补缺省
        view.vecWidgets << w;   // 20261019 ZJH 收下
    }
    return view;   // 20261019 ZJH 返回视图
}

// 20261019 ZJH 视图里新实例的编号（见头文件）
QString uiNewInstanceId(const UiView& v, const QString& strKind) {
    const QString strPrefix = strKind + QLatin1Char('#');   // 20261019 ZJH 「种类#」
    int nMax = 0;                                            // 20261019 ZJH 本视图同种类的最大序号
    for (const UiWidget& w : v.vecWidgets) {   // 20261019 ZJH 本视图的每个控件
        if (!w.strId.startsWith(strPrefix)) continue;        // 20261019 ZJH 不是这一种
        bool bOk = false;   // 20261019 ZJH 「#」后面是不是整数
        const int n = w.strId.mid(strPrefix.size()).toInt(&bOk);   // 20261019 ZJH 「#」后面的序号
        if (bOk) nMax = std::max(nMax, n);   // 20261019 ZJH 是整数才算
    }
    return strPrefix + QString::number(nMax + 1);   // 20261019 ZJH 最大 + 1（删掉的号不复用）
}

// 20261019 ZJH 把一个视图收拾成合法的（见头文件，R11 / 取舍 T1-a）
void uiRepairView(UiView* pView, QStringList* pLstNotes) {
    if (!pView) return;   // 20261019 ZJH 空指针：无事可做
    const auto note = [&](const QString& str) {   // 20261019 ZJH 记一条修过的地方（只进日志）
        if (pLstNotes) *pLstNotes << str;   // 20261019 ZJH 要说明就收下这一条
    };
    UiView& v = *pView;   // 20261019 ZJH 要修的视图（引用：就地改）
    // 20261019 ZJH 工作区尺寸：没写 / 写成非正数取缺省；写了但越出合法范围的钳进范围（150 宽钳成 200 比改回 1200 更接近本意）
    QSize sz = v.sz;
    if (sz.width() <= 0 || sz.height() <= 0) sz = QSize(kUiDefaultViewW, kUiDefaultViewH);   // 20261019 ZJH 没写或非正数：缺省
    sz = QSize(qBound(kUiViewMinW, sz.width(), kUiViewMaxW), qBound(kUiViewMinH, sz.height(), kUiViewMaxH));   // 20261019 ZJH 钳进合法范围
    if (sz != v.sz) {   // 20261019 ZJH 变了才记一条
        note(QStringLiteral("视图「%1」的工作区尺寸 %2 × %3 不合，改成 %4 × %5")   // 20261019 ZJH 只进日志（i18n: skip）
                 .arg(v.strName).arg(v.sz.width()).arg(v.sz.height()).arg(sz.width()).arg(sz.height()));   // 20261019 ZJH 原尺寸 → 新尺寸
        v.sz = sz;   // 20261019 ZJH 换成修好的尺寸
    }
    if (!uiValidColor(v.strBg)) {   // 20261019 ZJH 背景色格式不对：改回跟主题
        note(QStringLiteral("视图「%1」的背景色「%2」不认得，改成跟主题").arg(v.strName, v.strBg));   // 20261019 ZJH 只进日志（i18n: skip）
        v.strBg.clear();   // 20261019 ZJH 清空 = 跟主题
    }
    v.strBg = v.strBg.trimmed().toLower();   // 20261019 ZJH 去空白、统一小写（存盘稳定）
    v.strBgImage = QDir::fromNativeSeparators(v.strBgImage.trimmed());   // 20261019 ZJH Q14e：背景图路径去空白、统一正斜杠
    v.mapNames = uiNormalizeViewNames(v.mapNames);   // 20261019 ZJH Q14g：视图名译文只留认得的语言、非空的
    const QPoint ptOff(qBound(-kUiViewMaxW, v.ptBgOffset.x(), kUiViewMaxW), qBound(-kUiViewMaxH, v.ptBgOffset.y(), kUiViewMaxH));   // 20261019 ZJH 偏移钳进 ±工作区上限
    if (ptOff != v.ptBgOffset) {   // 20261019 ZJH 钳了
        note(QStringLiteral("视图「%1」的背景图偏移超出范围，已夹回").arg(v.strName));   // 20261019 ZJH 只进日志（i18n: skip）
        v.ptBgOffset = ptOff;   // 20261019 ZJH 夹回
    }
    QSet<QString> setIds;          // 20261019 ZJH 已收下的编号
    QVector<UiWidget> vecOut;      // 20261019 ZJH 收下的控件（先后不变）
    for (UiWidget w : v.vecWidgets) {   // 20261019 ZJH 拷贝着收拾（丢掉的不进 vecOut）
        w.strKind = w.strKind.trimmed();   // 20261019 ZJH 去掉首尾空白
        w.strId = w.strId.trimmed();   // 20261019 ZJH 编号也去空白
        if (w.strKind.isEmpty()) {   // 20261019 ZJH 没有种类：无从对应任何部件
            note(QStringLiteral("视图「%1」里有一个控件没写种类，已丢掉").arg(v.strName));   // 20261019 ZJH 只进日志（i18n: skip）
            continue;   // 20261019 ZJH 丢掉这一个
        }
        if (isRetiredPanel(w.strKind)) continue;   // 20261102 ZJH 退役面板（BV 对位）：静默丢掉，不当认不出的种类留着、不记说明
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261019 ZJH 种类规格（认不出的保留）
        if (pSpec && pSpec->bSingleton && w.strId != w.strKind) {   // 20261019 ZJH 内建面板的编号必须是种类本身（运行画面按编号认部件）
            if (!w.strId.isEmpty()) note(QStringLiteral("视图「%1」里「%2」的编号「%3」改成「%2」").arg(v.strName, w.strKind, w.strId));   // 20261019 ZJH 只进日志（i18n: skip）
            w.strId = w.strKind;   // 20261019 ZJH 改成种类本身
        }
        // 20261019 ZJH 评审 A-M6：实例编号占了内建面板的名字（会把真的那块挤成「重复」丢掉、控件库误报已有），或已知种类却不是「种类#n」：
        // 清掉，等全部收下之后按最大 + 1 重新发号（认不出的种类只查前一条——它的编号规则本版不知道）
        if (!(pSpec && pSpec->bSingleton) && !w.strId.isEmpty()) {   // 20261019 ZJH 有编号的实例
            const UiKindSpec* pTaken = uiKindSpec(w.strId);   // 20261019 ZJH 这个编号是不是某种控件的种类键
            if ((pTaken && pTaken->bSingleton) || (pSpec && !isInstanceIdOf(w.strId, w.strKind))) {   // 20261019 ZJH 占了内建面板的名字 / 写法不对
                note(QStringLiteral("视图「%1」里一个「%2」的编号「%3」不合，重新发号").arg(v.strName, w.strKind, w.strId));   // 20261019 ZJH 只进日志（i18n: skip）
                w.strId.clear();   // 20261019 ZJH 清掉：下面补新号
            }
        }
        if (!w.strId.isEmpty() && setIds.contains(w.strId)) {   // 20261019 ZJH 编号重复（含单例重复）：丢后来那个
            note(QStringLiteral("视图「%1」里编号「%2」出现了不止一次，后面那个已丢掉").arg(v.strName, w.strId));   // 20261019 ZJH 只进日志（i18n: skip）
            continue;   // 20261019 ZJH 丢掉后来这一个
        }
        if (!w.strId.isEmpty()) setIds.insert(w.strId);   // 20261019 ZJH 记下（空编号的实例在下面补）
        if (w.rc.width() < 1 || w.rc.height() < 1) {       // 20261019 ZJH 宽高不到 1：取种类缺省尺寸（认不出的种类取 100 × 100）
            const QSize szDef = pSpec ? pSpec->szDefault : QSize(100, 100);   // 20261019 ZJH 缺省尺寸
            note(QStringLiteral("视图「%1」里「%2」的尺寸 %3 × %4 不合，改成 %5 × %6")   // 20261019 ZJH 只进日志（i18n: skip）
                     .arg(v.strName, w.strId.isEmpty() ? w.strKind : w.strId).arg(w.rc.width()).arg(w.rc.height()).arg(szDef.width()).arg(szDef.height()));   // 20261019 ZJH 原尺寸 → 缺省尺寸
            w.rc.setSize(szDef);   // 20261019 ZJH 换成缺省尺寸
        }
        const QRect rcIn = uiClampInto(w.rc, v.sz);   // 20261019 ZJH 越界的夹回工作区
        if (rcIn != w.rc) {   // 20261019 ZJH 真的出界了才记
            note(QStringLiteral("视图「%1」里「%2」超出工作区，已夹回").arg(v.strName, w.strId.isEmpty() ? w.strKind : w.strId));   // 20261019 ZJH 只进日志（i18n: skip）
            w.rc = rcIn;   // 20261019 ZJH 换成夹好的矩形
        }
        w.mapProps = uiNormalizeProps(w.strKind, w.mapProps);   // 20261019 ZJH 属性按规格收拾（补缺省不算「修」：文件可以只存与缺省不同的键）
        vecOut << w;   // 20261019 ZJH 收下
    }
    for (UiWidget& w : vecOut) {   // 20261019 ZJH 空编号的实例补编号（等全部收下之后补，序号才不与后面的撞）
        if (!w.strId.isEmpty()) continue;   // 20261019 ZJH 有编号的不动
        UiView tmp;                // 20261019 ZJH 按此刻收下的全部控件取最大序号
        tmp.vecWidgets = vecOut;   // 20261019 ZJH 此刻收下的全部控件
        w.strId = uiNewInstanceId(tmp, w.strKind);   // 20261019 ZJH 取最大 + 1
        note(QStringLiteral("视图「%1」里一个「%2」没写编号，补成「%3」").arg(v.strName, w.strKind, w.strId));   // 20261019 ZJH 只进日志（i18n: skip）
    }
    v.vecWidgets = vecOut;   // 20261019 ZJH 换上收拾好的控件表
}

// 20261022 ZJH 界面 P1-b：右栏页签收哪几页（见头文件）
QStringList uiSideTabsPages(const UiView& view) {
    QStringList lstPages;   // 20261022 ZJH 收下的页（面板编号 = 种类）
    // 20261102 ZJH 第 1 刀 A9：检查项也是候选（排最后）——装配出厂不单独摆它，混线时检测工位的检查项从页签里看
    // 20261109 ZJH CPK 统计 P1：过程能力表也是候选（排最后）——出厂不单独摆它，进页签
    for (const char* szId : {PanelId::kTplStatus, PanelId::kHistory, PanelId::kAlarm, PanelId::kChecks, PanelId::kCpk}) {   // 20261022 ZJH 固定先后：模板、历史、报警（20261102 ZJH 加检查项）
        const QString strId = QLatin1String(szId);   // 20261022 ZJH 这一页的面板编号
        bool bPlaced = false;                         // 20261022 ZJH 视图里是不是单独摆了它
        for (const UiWidget& w : view.vecWidgets) bPlaced = bPlaced || w.strKind == strId;   // 20261022 ZJH 按种类认（内建面板编号 = 种类）
        if (!bPlaced) lstPages << strId;              // 20261022 ZJH 没单独摆：进页签
    }
    return lstPages;   // 20261022 ZJH 收下的页
}

// 20261019 ZJH 没被人改过的出厂随方案类型换（见头文件，R12）
UiDoc adaptUiDocToSolution(const UiDoc& doc, bool bAssembly) {
    const QString strTmp = QStringLiteral("t");   // 20261019 ZJH 换算出厂视图时的临时编号（只取控件表）
    const QVector<UiWidget> vecInsp = uiViewFromLegacy(ScreenLayout::defaultLayout(), strTmp, strTmp).vecWidgets;           // 20261019 ZJH 检测出厂（20261104 ZJH P4 起不带左栏）
    const QVector<UiWidget> vecAsm = uiViewFromLegacy(ScreenLayout::defaultAssemblyLayout(), strTmp, strTmp).vecWidgets;    // 20261019 ZJH 装配出厂（带左栏，P4 没改）
    const QVector<UiWidget> vecRail = uiViewFromLegacy(ScreenLayout::railFactoryLayout(), strTmp, strTmp).vecWidgets;       // 20261104 ZJH P4：11-04 之前的检测出厂（带左栏）
    const QVector<UiWidget> vecLegacy = uiViewFromLegacy(legacyInspectionFactoryLayout(), strTmp, strTmp).vecWidgets;       // 20261019 ZJH Q3 之前的检测出厂
    const QVector<UiWidget> vecQ3 = uiViewFromLegacy(q3InspectionFactoryLayout(), strTmp, strTmp).vecWidgets;               // 20261022 ZJH 界面 P1-b：P1 之前的检测出厂（单独模板状态）
    const QVector<UiWidget> vecAsmP1 = uiViewFromLegacy(p1AssemblyFactoryLayout(), strTmp, strTmp).vecWidgets;           // 20261102 ZJH 第 1 刀 A9：11-02 之前的装配出厂（看板占满、没有页签）
    // 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4「已存过的布局不动」）：出厂分两代，只在自己那一代里换——
    // 新一代只有不带左栏的检测出厂（没存过布局的走它：UiDoc() / uiLoadDocFor 读不到文件时）；
    // 带左栏一代 = 11-04 之前的各套出厂 + 装配出厂（存过的布局都是这一代）。存过的那屏换来换去左栏照旧，只有没存过的才是新样子
    const QVector<UiWidget> vecToNew = uiFactoryWidgets(bAssembly, kUiFactoryGenNoRail);   // 20261019 ZJH 新一代换成的那套
    const QVector<UiWidget> vecToRail = uiFactoryWidgets(bAssembly, kUiFactoryGenRail);    // 20261104 ZJH 带左栏一代换成的那套
    // 20261104 ZJH P4 评审修复第 1 条：装配出厂两代共用——新代号的文档里它是新一代（没存过布局的出厂在装配方案里换成的，或本版存下的那份）；
    // 老代号（11-04 之前存的）里它是带左栏那一代
    const bool bNewGen = doc.nFactoryGen >= kUiFactoryGenNoRail;   // 20261104 ZJH 这份文档是不是新代号
    UiDoc out = doc;   // 20261019 ZJH 人改过的原样
    for (UiView& v : out.vecViews) {   // 20261019 ZJH 每个视图各自看
        // 20261104 ZJH 新一代（没存过布局的检测出厂；20261104 ZJH 评审修复第 1 条：新代号文档里的装配出厂也是）
        if (sameWidgets(v.vecWidgets, vecInsp) || (bNewGen && sameWidgets(v.vecWidgets, vecAsm))) {   // 20261104 ZJH 认出新一代的出厂
            v.vecWidgets = vecToNew;                // 20261104 ZJH 随方案换（有装配工位换装配出厂）
            continue;                               // 20261104 ZJH 这个视图看完了
        }
        // 20261022 ZJH 界面 P1-b：P1 之前没动过的出厂也认——升级后自动换成带右栏页签的出厂（操作员才看得到报警与历史）
        if (sameWidgets(v.vecWidgets, vecAsm) || sameWidgets(v.vecWidgets, vecRail) || sameWidgets(v.vecWidgets, vecLegacy)
            || sameWidgets(v.vecWidgets, vecQ3) || sameWidgets(v.vecWidgets, vecAsmP1)) v.vecWidgets = vecToRail;   // 20261019 ZJH 没被人改过：随方案换（20261102 ZJH 旧装配出厂也认；20261104 ZJH P4：换成带左栏那一代）
    }
    return out;   // 20261019 ZJH 返回适配后的文档（不落盘）
}

// 20261104 ZJH P4 评审修复第 1 条：某一代的出厂视图控件表（见头文件）
QVector<UiWidget> uiFactoryWidgets(bool bAssembly, int nFactoryGen) {
    const QString strTmp = QStringLiteral("t");   // 20261104 ZJH 换算时的临时编号（只取控件表）
    // 20261104 ZJH 装配出厂两代一样；检测出厂：新一代不带左栏，带左栏那一代（老代号）是 11-04 之前那一屏
    const ScreenLayout layout = bAssembly ? ScreenLayout::defaultAssemblyLayout()   // 20261104 ZJH 装配：两代共用那一套
                                          : (nFactoryGen >= kUiFactoryGenNoRail ? ScreenLayout::defaultLayout() : ScreenLayout::railFactoryLayout());   // 20261104 ZJH 检测：按代号挑
    return uiViewFromLegacy(layout, strTmp, strTmp).vecWidgets;   // 20261104 ZJH 换算成像素控件表
}

// ============================================================================ UiDoc

// 20261019 ZJH 缺省文档 = 检测出厂（见头文件）
UiDoc::UiDoc() {
    // 20261019 ZJH 缺省 = 检测出厂（两个视图都是旧检测出厂换算；不能在这里调 factoryDoc——它要构造 UiDoc，会递归）
    vecViews = {uiViewFromLegacy(ScreenLayout::defaultLayout(), QStringLiteral("view1"), screenTitle(Screen::Operator)),
                uiViewFromLegacy(ScreenLayout::defaultLayout(), QStringLiteral("view2"), screenTitle(Screen::Engineer))};   // 20261019 ZJH 工程师画面
    arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};   // 20261019 ZJH 操作员看第一个、工程师与管理员看第二个（同旧两套画面）
}

// 20261019 ZJH 按编号找视图下标（见头文件）
int UiDoc::viewIndex(const QString& strViewId) const {
    for (int i = 0; i < vecViews.size(); ++i) {               // 20261019 ZJH 线性找（视图不过几个）
        if (vecViews.at(i).strId == strViewId) return i;       // 20261019 ZJH 找到：返回下标
    }
    return -1;   // 20261019 ZJH 没有
}

// 20261019 ZJH 按编号找视图（只读）
const UiView* UiDoc::view(const QString& strViewId) const {
    const int n = viewIndex(strViewId);   // 20261019 ZJH 先找下标
    return n < 0 ? nullptr : &vecViews.at(n);   // 20261019 ZJH 没有返回空指针
}

// 20261019 ZJH 按编号找视图（可写）
UiView* UiDoc::view(const QString& strViewId) {
    const int n = viewIndex(strViewId);   // 20261019 ZJH 先找下标
    return n < 0 ? nullptr : &vecViews[n];   // 20261019 ZJH 没有返回空指针
}

// 20261019 ZJH 某角色的运行视图编号（见头文件）
QString UiDoc::runViewId(Role role) const {
    const QString& strId = arrRunViews.at(roleIndex(role));   // 20261019 ZJH 这个角色记的运行视图
    if (viewIndex(strId) >= 0) return strId;                  // 20261019 ZJH 指着存在的视图：就是它
    return vecViews.isEmpty() ? QString() : vecViews.first().strId;   // 20261019 ZJH 指空了：退主视图（fromJson 已修过，这里再兜一次）
}

// 20261019 ZJH 某角色的运行视图（见头文件）
const UiView& UiDoc::runViewFor(Role role) const {
    static const UiView s_empty;                     // 20261019 ZJH 一个视图都没有时（不该发生）给一个空视图，不越界
    const int n = viewIndex(runViewId(role));        // 20261019 ZJH 运行视图下标
    return n < 0 ? s_empty : vecViews.at(n);         // 20261019 ZJH 返回运行视图
}

// 20261019 ZJH 设某角色的运行视图（见头文件）
void UiDoc::setRunView(Role role, const QString& strViewId) {
    arrRunViews[roleIndex(role)] = strViewId;   // 20261019 ZJH 记下（指向不存在的视图时 runViewId 退主视图）
}

// 20261019 ZJH 新视图编号（见头文件）
QString UiDoc::newViewId() const {
    static const QRegularExpression s_re(QStringLiteral("^view(\\d+)$"));   // 20261019 ZJH 「view<n>」
    int nMax = 0;                                                            // 20261019 ZJH 现有最大序号
    for (const UiView& v : vecViews) {   // 20261019 ZJH 每个视图
        const QRegularExpressionMatch m = s_re.match(v.strId);   // 20261019 ZJH 编号是不是 view<n>
        if (m.hasMatch()) nMax = std::max(nMax, m.captured(1).toInt());   // 20261019 ZJH 是：记最大序号
    }
    return QStringLiteral("view%1").arg(nMax + 1);   // 20261019 ZJH 最大 + 1（删掉的号不复用）
}

// 20261019 ZJH 写成 version 2 的 JSON（见头文件）
QJsonObject UiDoc::toJson() const {
    QJsonArray arrViews;   // 20261019 ZJH 视图表
    for (const UiView& v : vecViews) {   // 20261019 ZJH 每个视图
        QJsonArray arrWidgets;   // 20261019 ZJH 这个视图的控件表（先后 = Z 顺序）
        for (const UiWidget& w : v.vecWidgets) {   // 20261019 ZJH 每个控件
            QJsonObject o;   // 20261019 ZJH 一个控件的 JSON
            o.insert(QStringLiteral("id"), w.strId);   // 20261019 ZJH 编号
            o.insert(QStringLiteral("kind"), w.strKind);   // 20261019 ZJH 种类
            o.insert(QStringLiteral("x"), w.rc.x());   // 20261019 ZJH X
            o.insert(QStringLiteral("y"), w.rc.y());   // 20261019 ZJH Y
            o.insert(QStringLiteral("w"), w.rc.width());   // 20261019 ZJH 宽
            o.insert(QStringLiteral("h"), w.rc.height());   // 20261019 ZJH 高
            if (!w.mapProps.isEmpty()) o.insert(QStringLiteral("props"), QJsonObject::fromVariantMap(w.mapProps));   // 20261019 ZJH 没属性的（内建面板）不写
            arrWidgets.append(o);   // 20261019 ZJH 收进控件表
        }
        QJsonObject ov;   // 20261019 ZJH 一个视图的 JSON
        ov.insert(QStringLiteral("id"), v.strId);   // 20261019 ZJH 编号
        ov.insert(QStringLiteral("name"), v.strName);   // 20261019 ZJH 名字
        ov.insert(QStringLiteral("width"), v.sz.width());   // 20261019 ZJH 工作区宽
        ov.insert(QStringLiteral("height"), v.sz.height());   // 20261019 ZJH 工作区高
        ov.insert(QStringLiteral("background"), v.strBg);   // 20261019 ZJH 背景色（空 = 跟主题）
        if (!v.strBgImage.isEmpty()) ov.insert(QStringLiteral("backgroundImage"), v.strBgImage);   // 20261019 ZJH Q14e：背景图（没有不写）
        if (!v.ptBgOffset.isNull()) {   // 20261019 ZJH Q14e：偏移（0, 0 不写）
            ov.insert(QStringLiteral("backgroundX"), v.ptBgOffset.x());   // 20261019 ZJH X
            ov.insert(QStringLiteral("backgroundY"), v.ptBgOffset.y());   // 20261019 ZJH Y
        }
        if (!v.mapNames.isEmpty()) {   // 20261019 ZJH Q14g（R2）：视图名译文（没有不写）
            QJsonObject oNames;   // 20261019 ZJH 语言 → 名字
            for (auto it = v.mapNames.constBegin(); it != v.mapNames.constEnd(); ++it) oNames.insert(it.key(), it.value());   // 20261019 ZJH 每种语言
            ov.insert(QStringLiteral("names"), oNames);   // 20261019 ZJH 写进视图
        }
        QJsonObject oAccess;   // 20261019 ZJH Q14d：访问权限（按角色键）
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) oAccess.insert(roleKey(r), uiAccessKey(v.access(r)));   // 20261019 ZJH 三种角色各一个
        ov.insert(QStringLiteral("access"), oAccess);   // 20261019 ZJH 写进视图
        ov.insert(QStringLiteral("widgets"), arrWidgets);   // 20261019 ZJH 控件表
        arrViews.append(ov);   // 20261019 ZJH 收进视图表
    }
    QJsonObject oRun;   // 20261019 ZJH 运行视图（按角色键）
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) oRun.insert(roleKey(r), arrRunViews.at(roleIndex(r)));   // 20261019 ZJH 三种角色各一个
    QJsonObject oGrid;  // 20261019 ZJH 网格
    oGrid.insert(QStringLiteral("size"), grid.nSize);   // 20261019 ZJH 网格大小
    oGrid.insert(QStringLiteral("show"), grid.bShow);   // 20261019 ZJH 显示网格
    oGrid.insert(QStringLiteral("snap"), grid.bSnap);   // 20261019 ZJH 吸附网格
    QJsonObject root;   // 20261019 ZJH 整份
    root.insert(QStringLiteral("version"), 2);   // 20261019 ZJH 只写 version 2（R11）
    root.insert(QStringLiteral("factoryGen"), nFactoryGen);   // 20261104 ZJH P4 评审修复第 1 条：出厂代号原样写（老文件读进来再存还是老一代）
    root.insert(QStringLiteral("views"), arrViews);   // 20261019 ZJH 视图表
    root.insert(QStringLiteral("runViews"), oRun);   // 20261019 ZJH 运行视图
    root.insert(QStringLiteral("grid"), oGrid);   // 20261019 ZJH 网格
    return root;   // 20261019 ZJH 返回整份 JSON
}

// 20261019 ZJH 读回来（见头文件，R11）
UiDoc UiDoc::fromJson(const QJsonObject& obj, QString* pErr) {
    QStringList lstNotes;   // 20261019 ZJH 修过 / 换算过的地方（只进日志）
    const int nVersion = obj.value(QStringLiteral("version")).toInt(0);   // 20261019 ZJH 没写 version 的是 09-14 的单份格式
    // 20261019 ZJH 旧格式：顶层直接是一套（有 panels），或 version ≤ 1 且没有 views——先按旧规则读成两套画面，再换算（R11）
    if (obj.contains(QStringLiteral("panels")) || (nVersion <= 1 && !obj.contains(QStringLiteral("views")))) {
        QString strErr;   // 20261019 ZJH 旧规则读的说明
        const LayoutSet set = LayoutSet::fromJson(obj, &strErr);   // 20261019 ZJH 旧规则：坏的一套回落出厂、缺的面板补成隐藏
        if (!strErr.isEmpty()) lstNotes << strErr;   // 20261019 ZJH 有说明就记下
        lstNotes << QStringLiteral("旧版布局（12 × 8 格）已换算成像素布局，下次保存写成 version 2");   // 20261019 ZJH 只进日志（i18n: skip）
        UiDoc docLegacy = fromLegacy(set);   // 20261019 ZJH 换算
        // 20261019 ZJH 评审 A-M5：换算出来的视图也过一遍修复——旧格式的校验不查编号重复，手改过的旧文件里同一块内建面板可能出现两次
        for (UiView& v : docLegacy.vecViews) uiRepairView(&v, &lstNotes);
        if (pErr) *pErr = lstNotes.join(QStringLiteral("；"));   // 20261019 ZJH 只进日志（i18n: skip）
        return docLegacy;   // 20261019 ZJH 返回换算结果
    }
    if (nVersion > 2) lstNotes << QStringLiteral("布局文件是 version %1（比本版新），按 version 2 读").arg(nVersion);   // 20261019 ZJH 只进日志（i18n: skip）
    UiDoc doc;              // 20261019 ZJH 读出来的文档
    doc.vecViews.clear();   // 20261019 ZJH 缺省构造带着出厂视图，先清空
    const QJsonArray arrViews = obj.value(QStringLiteral("views")).toArray();   // 20261019 ZJH 视图表
    for (const QJsonValue& vv : arrViews) {   // 20261019 ZJH 每个视图
        if (!vv.isObject()) {                 // 20261019 ZJH 不是对象：无从读起
            lstNotes << QStringLiteral("有一个视图不是对象，已丢掉");   // 20261019 ZJH 只进日志（i18n: skip）
            continue;   // 20261019 ZJH 跳过这一个
        }
        const QJsonObject ov = vv.toObject();   // 20261019 ZJH 这个视图的 JSON
        UiView v;   // 20261019 ZJH 读出来的视图
        v.strId = ov.value(QStringLiteral("id")).toString().trimmed();   // 20261019 ZJH 编号（空 / 重复的下面补）
        v.strName = ov.value(QStringLiteral("name")).toString();   // 20261019 ZJH 名字（空的下面补「视图 N」）
        v.sz = QSize(jsonInt(ov.value(QStringLiteral("width")), 0), jsonInt(ov.value(QStringLiteral("height")), 0));   // 20261019 ZJH 没写 = 0，修复时取缺省
        v.strBg = ov.value(QStringLiteral("background")).toString();   // 20261019 ZJH 背景色（格式不对的修复时改回跟主题）
        v.strBgImage = ov.value(QStringLiteral("backgroundImage")).toString();   // 20261019 ZJH Q14e：背景图（没写 = 没有）
        v.ptBgOffset = QPoint(jsonInt(ov.value(QStringLiteral("backgroundX")), 0), jsonInt(ov.value(QStringLiteral("backgroundY")), 0));   // 20261019 ZJH Q14e：偏移（没写 = 0；修复时夹回）
        const QJsonObject oNames = ov.value(QStringLiteral("names")).toObject();   // 20261019 ZJH Q14g：视图名译文（没写 / 不是对象 = 没有）
        for (auto it = oNames.constBegin(); it != oNames.constEnd(); ++it) {   // 20261019 ZJH 每种语言
            if (it.value().isString()) v.mapNames.insert(it.key(), it.value().toString());   // 20261019 ZJH 字符串才收（认不认得语言修复时再收拾）
        }
        const QJsonValue jAccess = ov.value(QStringLiteral("access"));   // 20261019 ZJH Q14d：访问权限（没写 = 都读写，老文件行为不变）
        if (!jAccess.isUndefined() && !jAccess.isObject()) lstNotes << QStringLiteral("视图「%1」的访问权限不是对象，按读写算").arg(v.strName);   // 20261019 ZJH 评审 B：写了但不是对象（只进日志，i18n: skip）
        const QJsonObject oAccess = jAccess.toObject();   // 20261019 ZJH 不是对象 = 空（都读写）
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色各看一次
            const QJsonValue jv = oAccess.value(roleKey(r));   // 20261019 ZJH 文件里写的
            const QString strKey = jv.isString() ? jv.toString() : QStringLiteral("?");   // 20261019 ZJH 评审 B：写了但不是文字记成「?」（认不出）
            UiAccess eAccess = UiAccess::Write;   // 20261019 ZJH 缺省读写
            if (!jv.isUndefined() && !strKey.isEmpty() && !uiAccessFromKey(strKey, &eAccess)) {   // 20261019 ZJH 写了但认不出
                eAccess = UiAccess::Write;   // 20261019 ZJH 回读写
                lstNotes << QStringLiteral("视图「%1」%2的访问权限「%3」认不出，改成读写").arg(v.strName, roleName(r), strKey);   // 20261019 ZJH 只进日志（i18n: skip）
            }
            v.arrAccess[roleIndex(r)] = eAccess;   // 20261019 ZJH 记下
        }
        for (const QJsonValue& wv : ov.value(QStringLiteral("widgets")).toArray()) {   // 20261019 ZJH 每个控件
            if (!wv.isObject()) {   // 20261019 ZJH 不是对象：无从读起
                lstNotes << QStringLiteral("视图「%1」里有一个控件不是对象，已丢掉").arg(v.strName);   // 20261019 ZJH 只进日志（i18n: skip）
                continue;   // 20261019 ZJH 跳过这一个
            }
            const QJsonObject ow = wv.toObject();   // 20261019 ZJH 这个控件的 JSON
            UiWidget w;   // 20261019 ZJH 读出来的控件
            w.strId = ow.value(QStringLiteral("id")).toString();   // 20261019 ZJH 编号
            w.strKind = ow.value(QStringLiteral("kind")).toString();   // 20261019 ZJH 种类
            w.rc = QRect(jsonInt(ow.value(QStringLiteral("x")), 0), jsonInt(ow.value(QStringLiteral("y")), 0),   // 20261019 ZJH 位置（小数四舍五入）
                         jsonInt(ow.value(QStringLiteral("w")), 0), jsonInt(ow.value(QStringLiteral("h")), 0));   // 20261019 ZJH 宽高没写 = 0，修复时取缺省
            w.mapProps = ow.value(QStringLiteral("props")).toObject().toVariantMap();   // 20261019 ZJH 属性（没写 = 空，修复时按规格补缺省）
            v.vecWidgets << w;   // 20261019 ZJH 收下
        }
        doc.vecViews << v;   // 20261019 ZJH 收下这个视图
    }
    // 20261019 ZJH 视图编号：空的、重复的换新号（先收下合法且不重复的，再给其余的发号——新号不与后面的撞）
    QSet<QString> setViewIds;   // 20261019 ZJH 已收下的视图编号
    QVector<int> vecNeedId;     // 20261019 ZJH 要换号的视图下标
    for (int i = 0; i < doc.vecViews.size(); ++i) {   // 20261019 ZJH 先收合法且不重复的
        const QString& strId = doc.vecViews.at(i).strId;   // 20261019 ZJH 这个视图的编号
        // 20261019 ZJH 空 / 重复 / 含 | / # :（Q14d 评审 A-M4：运行画面的实例键「dlg:<视图>#<序号>|<视图>/<控件>」按这几个字符切）：记下要换号
        if (strId.isEmpty() || setViewIds.contains(strId) || strId.contains(QRegularExpression(QStringLiteral("[|/#:]")))) { vecNeedId << i; continue; }
        setViewIds.insert(strId);   // 20261019 ZJH 收下
    }
    for (int i : vecNeedId) {   // 20261019 ZJH 再给要换号的发号
        UiView& v = doc.vecViews[i];   // 20261019 ZJH 要换号的视图（引用：就地改）
        const QString strOld = v.strId;   // 20261019 ZJH 原编号（日志用）
        v.strId.clear();                  // 20261019 ZJH 先清空，newViewId 才不把它自己算进去
        v.strId = doc.newViewId();   // 20261019 ZJH 最大 + 1
        lstNotes << QStringLiteral("视图「%1」的编号「%2」空、重复或含 | / # :，改成「%3」").arg(v.strName, strOld, v.strId);   // 20261019 ZJH 只进日志（i18n: skip）
    }
    for (int i = 0; i < doc.vecViews.size(); ++i) {   // 20261019 ZJH 每个视图收拾成合法的
        UiView& v = doc.vecViews[i];   // 20261019 ZJH 要收拾的视图（引用：就地改）
        if (v.strName.trimmed().isEmpty()) v.strName = defaultViewName(i);   // 20261019 ZJH 没名字：「视图 N」
        uiRepairView(&v, &lstNotes);   // 20261019 ZJH 修了什么记进说明
    }
    if (doc.vecViews.isEmpty()) {   // 20261019 ZJH 一个视图都没有：整份出厂
        lstNotes << QStringLiteral("布局里一个视图都没有，已回落出厂");   // 20261019 ZJH 只进日志（i18n: skip）
        doc = UiDoc();   // 20261019 ZJH 出厂（20261104 ZJH 出厂代号随出厂 = 本版：视图都是本版的出厂，不算「存过」）
    } else {
        // 20261104 ZJH P4 评审修复第 1 条：出厂代号——没写 = 11-04 之前存的（带左栏那一代）；写坏了（不是整数 / 小于 1）也按它（存过的布局不动）；
        // 比本版新的按本版读（本版只认得两代）。后两种记一条说明
        const QJsonValue jGen = obj.value(QStringLiteral("factoryGen"));   // 20261104 ZJH 文件里写的代号
        doc.nFactoryGen = kUiFactoryGenRail;                                // 20261104 ZJH 缺省：带左栏那一代
        if (!jGen.isUndefined()) {                                          // 20261104 ZJH 写了
            const int nGen = jsonInt(jGen, 0);                              // 20261104 ZJH 不是数的当 0
            if (nGen > kUiFactoryGenCurrent) {                              // 20261104 ZJH 比本版新
                doc.nFactoryGen = kUiFactoryGenCurrent;                     // 20261104 ZJH 按本版读
                lstNotes << QStringLiteral("布局的出厂代号 factoryGen = %1 比本版新，按 %2 读").arg(nGen).arg(kUiFactoryGenCurrent);   // 20261104 ZJH 只进日志（i18n: skip）
            } else if (nGen >= kUiFactoryGenRail) {                         // 20261104 ZJH 认得的
                doc.nFactoryGen = nGen;                                     // 20261104 ZJH 原样
            } else {                                                        // 20261104 ZJH 写坏了
                lstNotes << QStringLiteral("布局的出厂代号 factoryGen 认不出，按带左栏那一代（%1）读").arg(kUiFactoryGenRail);   // 20261104 ZJH 只进日志（i18n: skip）
            }
        }
        // 20261019 ZJH 运行视图：指向存在的视图才收；写了但指空了说一声；没写的静默退主视图
        const QJsonObject oRun = obj.value(QStringLiteral("runViews")).toObject();
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色各看一次
            QString strId = oRun.value(roleKey(r)).toString();   // 20261019 ZJH 文件里写的运行视图
            if (doc.viewIndex(strId) < 0) {   // 20261019 ZJH 指向不存在的视图
                if (!strId.isEmpty()) lstNotes << QStringLiteral("%1的运行视图「%2」不存在，改成主视图").arg(roleName(r), strId);   // 20261019 ZJH 只进日志（i18n: skip）
                strId = doc.vecViews.first().strId;   // 20261019 ZJH 退主视图
            }
            doc.arrRunViews[roleIndex(r)] = strId;   // 20261019 ZJH 记下
            // 20261019 ZJH Q14d（R2）：运行视图对这个角色不能访问——改成读写（打开就看得到；不改运行视图：那是用户指定的）
            UiView* pRun = doc.view(strId);   // 20261019 ZJH 运行视图本身
            if (pRun && pRun->access(r) == UiAccess::None) {   // 20261019 ZJH 不能访问
                pRun->arrAccess[roleIndex(r)] = UiAccess::Write;   // 20261019 ZJH 改成读写
                lstNotes << QStringLiteral("%1的运行视图「%2」对该角色不能访问，改成读写").arg(roleName(r), pRun->strName);   // 20261019 ZJH 只进日志（i18n: skip）
            }
        }
    }
    const QJsonObject oGrid = obj.value(QStringLiteral("grid")).toObject();   // 20261019 ZJH 网格（没写取缺省）
    doc.grid.nSize = qBound(kUiGridMin, jsonInt(oGrid.value(QStringLiteral("size")), kUiGridDefault), kUiGridMax);   // 20261019 ZJH 网格大小（钳进 4–100）
    doc.grid.bShow = oGrid.value(QStringLiteral("show")).toBool(true);   // 20261019 ZJH 显示网格（缺省开）
    doc.grid.bSnap = oGrid.value(QStringLiteral("snap")).toBool(true);   // 20261019 ZJH 吸附网格（缺省开）
    if (pErr) *pErr = lstNotes.join(QStringLiteral("；"));   // 20261019 ZJH 只进日志（i18n: skip）
    return doc;   // 20261019 ZJH 返回读好的文档
}

// 20261019 ZJH 两套画面换算成两个视图（见头文件，R11）
UiDoc UiDoc::fromLegacy(const LayoutSet& set) {
    UiDoc doc;   // 20261019 ZJH 换算出来的文档
    doc.vecViews = {uiViewFromLegacy(set.layoutFor(Screen::Operator), QStringLiteral("view1"), screenTitle(Screen::Operator)),   // 20261019 ZJH 操作员画面
                    uiViewFromLegacy(set.layoutFor(Screen::Engineer), QStringLiteral("view2"), screenTitle(Screen::Engineer))};   // 20261019 ZJH 工程师画面
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};   // 20261019 ZJH 同旧 screenForRole：工程师与管理员看同一屏
    doc.nFactoryGen = kUiFactoryGenRail;   // 20261104 ZJH P4 评审修复第 1 条：老格式都是 11-04 之前存的，带左栏那一代
    return doc;   // 20261019 ZJH 返回文档（网格取缺省）
}

// 20261019 ZJH 出厂文档（见头文件）
UiDoc UiDoc::factoryDoc(bool bAssembly) {
    LayoutSet set;   // 20261019 ZJH 两套都是对应的旧出厂
    const ScreenLayout layout = bAssembly ? ScreenLayout::defaultAssemblyLayout() : ScreenLayout::defaultLayout();   // 20261019 ZJH 按方案类型取旧出厂
    set.setLayout(Screen::Operator, layout);   // 20261019 ZJH 操作员一套
    set.setLayout(Screen::Engineer, layout);   // 20261019 ZJH 工程师一套
    UiDoc doc = fromLegacy(set);   // 20261019 ZJH 按 R11 换算
    doc.nFactoryGen = kUiFactoryGenCurrent;   // 20261104 ZJH P4 评审修复第 1 条：出厂是本版这一代（fromLegacy 记的是老格式那一代）
    return doc;   // 20261104 ZJH 返回出厂文档
}

// 20261019 ZJH 读文件（见头文件）
bool UiDoc::load(const QString& strPath, QString* pErr) {
    if (pErr) pErr->clear();   // 20261019 ZJH 先清说明
    QFile file(strPath);   // 20261019 ZJH 方案旁边那份
    if (!file.exists()) return false;   // 20261019 ZJH 这份方案还没自己的画面：不是错误
    if (!file.open(QIODevice::ReadOnly)) {   // 20261019 ZJH 打不开：说原因
        if (pErr) *pErr = QStringLiteral("打不开 %1：%2").arg(strPath, file.errorString());   // 20261019 ZJH 只进日志（i18n: skip）
        return false;   // 20261019 ZJH 没读到
    }
    QJsonParseError parseErr;   // 20261019 ZJH JSON 解析错误
    const QJsonDocument jd = QJsonDocument::fromJson(file.readAll(), &parseErr);   // 20261019 ZJH 整份读进来解析
    if (parseErr.error != QJsonParseError::NoError || !jd.isObject()) {   // 20261019 ZJH 不是合法的 JSON 对象
        if (pErr) *pErr = QStringLiteral("%1 不是合法的 JSON：%2").arg(strPath, parseErr.errorString());   // 20261019 ZJH 只进日志（i18n: skip）
        return false;   // 20261019 ZJH 没读到
    }
    QString strErr;   // 20261019 ZJH 修过的地方
    *this = fromJson(jd.object(), &strErr);   // 20261019 ZJH 读回来（修过的地方 strErr 说明）
    if (pErr) *pErr = strErr;   // 20261019 ZJH 交回说明
    return true;   // 20261019 ZJH 读到了
}

// 20261019 ZJH 写文件（见头文件）
bool UiDoc::save(const QString& strPath, QString* pErr) const {
    if (pErr) pErr->clear();   // 20261019 ZJH 先清说明
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261019 ZJH 目录不在先建
    // 20261019 ZJH QSaveFile：写临时文件再原子改名，断电不会留下半份布局
    QSaveFile file(strPath);
    if (!file.open(QIODevice::WriteOnly)) {   // 20261019 ZJH 打不开：说原因
        if (pErr) *pErr = QStringLiteral("写不了 %1：%2").arg(strPath, file.errorString());   // 20261019 ZJH 只进日志（i18n: skip）
        return false;   // 20261019 ZJH 没写成
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));   // 20261019 ZJH 写成缩进的 JSON（人能看）
    if (!file.commit()) {   // 20261019 ZJH 原子改名失败
        if (pErr) *pErr = QStringLiteral("写 %1 失败：%2").arg(strPath, file.errorString());   // 20261019 ZJH 只进日志（i18n: skip）
        return false;   // 20261019 ZJH 没写成
    }
    return true;   // 20261019 ZJH 写好了
}

// 20261019 ZJH 文档逐字段相等
bool UiDoc::operator==(const UiDoc& o) const {
    return vecViews == o.vecViews && arrRunViews == o.arrRunViews && grid == o.grid   // 20261019 ZJH 逐字段
        && nFactoryGen == o.nFactoryGen;   // 20261104 ZJH P4 评审修复第 1 条：出厂代号也是存盘内容
}

// ============================================================================ 组合根的读存（评审 B-3 / A-7）

// 20261019 ZJH 按方案读画面文档（见头文件）
UiDoc uiLoadDocFor(const QString& strLayoutPath, const QString& strGlobalJson, QString* pNote) {
    QStringList lstNotes;   // 20261019 ZJH 说明（只进日志）
    UiDoc doc;              // 20261019 ZJH 缺省 = 检测出厂（运行画面 setUiDoc 时再随方案类型换）
    if (!strLayoutPath.isEmpty() && QFileInfo::exists(strLayoutPath)) {   // 20261019 ZJH 方案旁边有自己那份：只认它
        QString strErr;   // 20261019 ZJH 读的说明
        if (!doc.load(strLayoutPath, &strErr)) doc = UiDoc();   // 20261019 ZJH 读坏了：出厂（不拿全局那份顶替——那是别的方案的）
        if (!strErr.isEmpty()) lstNotes << strErr;              // 20261019 ZJH 修过 / 读坏了都记下
    } else if (!strGlobalJson.isEmpty()) {   // 20261019 ZJH 方案旁边没有 / 内建缺省方案：全局那份（老用户升级后拖好的屏不丢）
        QJsonParseError parseErr;   // 20261019 ZJH 解析错误
        const QJsonDocument jd = QJsonDocument::fromJson(strGlobalJson.toUtf8(), &parseErr);   // 20261019 ZJH 全局设置里的字
        if (parseErr.error != QJsonParseError::NoError || !jd.isObject()) {   // 20261019 ZJH 坏了：出厂
            lstNotes << QStringLiteral("全局设置里的界面布局不是合法的 JSON：%1，用出厂").arg(parseErr.errorString());   // 20261019 ZJH 只进日志（i18n: skip）
        } else {
            QString strErr;   // 20261019 ZJH 修过的地方
            doc = UiDoc::fromJson(jd.object(), &strErr);   // 20261019 ZJH version 1 / 2 都认
            if (!strErr.isEmpty()) lstNotes << strErr;     // 20261019 ZJH 有说明就记下
        }
    }
    if (pNote) *pNote = lstNotes.join(QStringLiteral("；"));   // 20261019 ZJH 只进日志（i18n: skip）
    return doc;   // 20261019 ZJH 返回读到的文档
}

// 20261019 ZJH 存盘函数（见头文件）
UiDocSaveFn uiDocSaverFor(const QString& strLayoutPath, std::function<void(const QString& strJson)> fnSaveGlobal) {
    return [strLayoutPath, fnSaveGlobal = std::move(fnSaveGlobal)](const UiDoc& doc, bool) -> QString {   // 20261019 ZJH 路径此刻已定（按值捕获）
        if (strLayoutPath.isEmpty()) {   // 20261019 ZJH 内建缺省方案（没有方案文件）：存全局设置
            if (fnSaveGlobal) fnSaveGlobal(QString::fromUtf8(QJsonDocument(doc.toJson()).toJson(QJsonDocument::Compact)));   // 20261019 ZJH 紧凑的 version 2
            return QString();   // 20261019 ZJH 存好了
        }
        QString strErr;   // 20261019 ZJH 存不到的原因
        if (doc.save(strLayoutPath, &strErr)) return QString();   // 20261019 ZJH 存到方案旁边了
        return strErr.isEmpty() ? QStringLiteral("写不了 %1").arg(strLayoutPath) : strErr;   // 20261019 ZJH 返回原因（i18n: skip，同 save 的说明）
    };
}

// ---------------------------------------------------------------------------- Q14d 视图组织的纯判据

// 20261019 ZJH 某角色对某视图的访问权限（见头文件）
UiAccess uiViewAccess(const UiDoc& doc, const QString& strViewId, Role role) {
    const UiView* pView = doc.view(strViewId);   // 20261019 ZJH 找视图
    return pView ? pView->access(role) : UiAccess::None;   // 20261019 ZJH 不存在 = 不能访问
}

// 20261019 ZJH 选项卡视图此刻的页（见头文件）
QStringList uiTabViews(const UiDoc& doc, const QStringList& lstViews, Role role, const QString& strHostViewId) {
    QStringList lst;   // 20261019 ZJH 结果（按选定的先后）
    for (const QString& strId : lstViews) {   // 20261019 ZJH 逐个选定的视图
        if (strId == strHostViewId) continue;   // 20261019 ZJH 自己所在的视图：不嵌套自己
        if (lst.contains(strId)) continue;   // 20261019 ZJH 重复的：只留第一次
        if (uiViewAccess(doc, strId, role) == UiAccess::None) continue;   // 20261019 ZJH 不存在 / 不能访问：不显示（同 MERLIC）
        lst << strId;   // 20261019 ZJH 收下
    }
    return lst;   // 20261019 ZJH 交回
}

// 20261019 ZJH 对话框按钮此刻的样子（见头文件）
UiDialogTarget uiDialogTargetOf(const UiDoc& doc, const QString& strTarget, Role role, bool bInDialog, const QString& strLang) {
    UiDialogTarget t;   // 20261019 ZJH 结果
    const QString strId = strTarget.trimmed();   // 20261019 ZJH 目标视图编号
    if (strId.isEmpty()) {   // 20261019 ZJH 目标空：关闭它所在的对话框
        t.bClose = true;   // 20261019 ZJH 点了关闭
        t.bEnabled = bInDialog;   // 20261019 ZJH 只在对话框里有用
        t.strTip = bInDialog ? QCoreApplication::translate("quartz::ui::UiDoc", "关闭这个对话框")   // 20261019 ZJH 在对话框里：说关哪个
                             : QCoreApplication::translate("quartz::ui::UiDoc", "这个按钮关闭它所在的对话框：放在主画面里不起作用");   // 20261019 ZJH 说清楚
        return t;   // 20261019 ZJH 交回
    }
    t.strViewId = strId;   // 20261019 ZJH 要开的视图
    const UiView* pView = doc.view(strId);   // 20261019 ZJH 找视图
    if (!pView) {   // 20261019 ZJH 视图删掉了
        t.strTip = QCoreApplication::translate("quartz::ui::UiDoc", "找不到视图「%1」").arg(strId);   // 20261019 ZJH 点名
        return t;   // 20261019 ZJH 灰
    }
    if (pView->access(role) == UiAccess::None) {   // 20261019 ZJH 这个角色不能访问：灰（同 MERLIC 的「非活动」，不藏）
        t.strTip = QCoreApplication::translate("quartz::ui::UiDoc", "没有权限打开「%1」").arg(uiViewName(*pView, strLang));   // 20261019 ZJH 说原因（Q14g：视图名按语言）
        return t;   // 20261019 ZJH 灰
    }
    t.bEnabled = true;   // 20261019 ZJH 能开
    t.strTip = QCoreApplication::translate("quartz::ui::UiDoc", "打开「%1」").arg(uiViewName(*pView, strLang));   // 20261019 ZJH 说开哪个（Q14g：视图名按语言）
    return t;   // 20261019 ZJH 交回
}

// 20261019 ZJH 视图里内建面板的提醒（见头文件）
QStringList uiViewHints(const UiDoc& doc, const QString& strViewId) {
    QStringList lst;   // 20261019 ZJH 结果
    const UiView* pView = doc.view(strViewId);   // 20261019 ZJH 找视图
    if (!pView) return lst;   // 20261019 ZJH 不存在：没有提醒
    QStringList lstPanels;   // 20261019 ZJH 视图里内建面板的显示名
    for (const UiWidget& w : pView->vecWidgets) {   // 20261019 ZJH 逐个控件
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261019 ZJH 种类规格
        if (pSpec && pSpec->bSingleton) lstPanels << uiWidgetTitle(w.strKind, w.mapProps);   // 20261019 ZJH 内建面板：收名字
    }
    if (lstPanels.isEmpty()) return lst;   // 20261019 ZJH 没有内建面板：没有提醒
    const QString strPanels = lstPanels.join(QCoreApplication::translate("quartz::ui::UiDoc", "、"));   // 20261019 ZJH 名字连起来
    bool bReferenced = false;   // 20261019 ZJH 有没有对话框按钮 / 选项卡视图引用它
    for (const UiView& vw : doc.vecViews) {   // 20261019 ZJH 每个视图
        for (const UiWidget& w : vw.vecWidgets) {   // 20261019 ZJH 每个控件
            if (w.strKind == QLatin1String("dialogButton") && w.mapProps.value(QStringLiteral("target")).toString().trimmed() == strViewId) bReferenced = true;   // 20261019 ZJH 对话框按钮开它
            if (w.strKind == QLatin1String("tabView") && vw.strId != strViewId && w.mapProps.value(QStringLiteral("views")).toStringList().contains(strViewId)) bReferenced = true;   // 20261019 ZJH 别的视图的选项卡放它（自己的不展开）
        }
    }
    if (bReferenced) lst << QCoreApplication::translate("quartz::ui::UiDoc", "「%1」在对话框 / 选项卡里打开时不显示内建面板（%2）：内建面板只在主窗口").arg(pView->strName, strPanels);   // 20261019 ZJH ①
    bool bReadOnly = false;   // 20261019 ZJH 有没有角色只读
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) bReadOnly = bReadOnly || pView->access(r) == UiAccess::Read;   // 20261019 ZJH 三种角色各看一次
    if (bReadOnly) lst << QCoreApplication::translate("quartz::ui::UiDoc", "内建面板（%1）不受只读限制：它们的改动入口按角色权限把关").arg(strPanels);   // 20261019 ZJH ②
    return lst;   // 20261019 ZJH 交回
}

}
