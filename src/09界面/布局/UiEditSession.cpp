// 20261019 ZJH Q14a：见 UiEditSession.h 头注
#include "UiEditSession.h"
#include "UiCatalog.h"   // 20261019 ZJH 种类规格（单例、缺省尺寸、最小尺寸、属性规格、显示名）
#include "UiI18n.h"      // 20261019 ZJH Q14g：可翻的键、设译文、导入 .ts
#include "I18n.h"        // 20261019 ZJH Q14g 评审 B-D6：程序认得的语言

#include <QCoreApplication>     // 20261019 ZJH 提示文字的翻译（本类不是 QObject）
#include <QDir>                 // 20261019 ZJH Q14e：背景图路径统一正斜杠

#include <algorithm>   // 20261019 ZJH std::max / std::stable_partition

namespace quartz::ui {

namespace {

// 20261019 ZJH 粘贴时错开的步长：一格；网格太细（< 10）时错 10 px，免得粘出来的与原来的几乎重合、看不出粘了
int pasteStep(const UiGrid& grid) {
    return std::max(grid.nSize, 10);   // 20261019 ZJH 返回步长（设计像素）
}

// 20261019 ZJH 颜色写错时的说法（视图背景色与控件颜色同一句，评审 A-4）
QString colorFormatHint() {
    return QCoreApplication::translate("quartz::ui::UiEditSession", "颜色要写成 #rrggbb（如 #1e88e5），或留空跟主题");   // 20261019 ZJH 返回提示
}

}   // namespace

// 20261019 ZJH 收一份文档开会话（见头文件）
UiEditSession::UiEditSession(const UiDoc& doc, bool bAssembly) : m_doc(doc), m_bAssembly(bAssembly) {
    if (m_doc.vecViews.isEmpty()) m_doc = UiDoc();   // 20261019 ZJH 一个视图都没有（fromJson 已兜过，这里再兜一次）：出厂
}

// 20261019 ZJH 当前视图（只读）
const UiView& UiEditSession::currentView() const {
    return m_doc.vecViews.at(m_nView);   // 20261019 ZJH m_nView 一直在范围里（换视图、删视图、撤销时都钳过）
}

// 20261019 ZJH 换页签（见头文件）
bool UiEditSession::setCurrentView(int nIndex) {
    if (nIndex < 0 || nIndex >= m_doc.vecViews.size() || nIndex == m_nView) return false;   // 20261019 ZJH 越界或没换
    m_nView = nIndex;   // 20261019 ZJH 换过去
    m_lstSel.clear();   // 20261019 ZJH 选中属于原来那个视图
    return true;        // 20261019 ZJH 换了
}

// ============================================================================ 选中

// 20261019 ZJH 点选（见头文件）
void UiEditSession::select(const QString& strId, bool bToggle) {
    if (currentView().indexOf(strId) < 0) return;   // 20261019 ZJH 不在当前视图：忽略
    if (!bToggle) {                                  // 20261019 ZJH 普通点选：只选它
        m_lstSel = QStringList{strId};   // 20261019 ZJH 只选它
        return;   // 20261019 ZJH 普通点选到此为止
    }
    if (m_lstSel.contains(strId)) m_lstSel.removeAll(strId);   // 20261019 ZJH Ctrl 点已选的：去掉
    else m_lstSel << strId;                                    // 20261019 ZJH Ctrl 点没选的：加上（成为主控件）
}

// 20261019 ZJH 拉框的结果（见头文件）
void UiEditSession::selectOnly(const QStringList& lstIds) {
    m_lstSel.clear();   // 20261019 ZJH 先清空
    for (const QString& strId : lstIds) {   // 20261019 ZJH 按给的顺序收，不在当前视图的、重复的丢掉
        if (currentView().indexOf(strId) >= 0 && !m_lstSel.contains(strId)) m_lstSel << strId;   // 20261019 ZJH 在当前视图、没收过才收
    }
}

// 20261019 ZJH Ctrl+A（见头文件）
void UiEditSession::selectAll() {
    m_lstSel.clear();   // 20261019 ZJH 先清空
    for (const UiWidget& w : currentView().vecWidgets) m_lstSel << w.strId;   // 20261019 ZJH 按 Z 顺序全选（最上面的是主控件）
}

// 20261019 ZJH 清选中
void UiEditSession::clearSelection() {
    m_lstSel.clear();   // 20261019 ZJH 点空白处
}

// 20261019 ZJH 设计坐标上最上面那个控件（见头文件）
QString UiEditSession::widgetAt(const QPoint& ptDesign) const {
    const QVector<UiWidget>& vec = currentView().vecWidgets;   // 20261019 ZJH 当前视图的控件表（先后 = Z 顺序）
    for (qsizetype i = vec.size() - 1; i >= 0; --i) {           // 20261019 ZJH 从最上面往下找
        if (vec.at(i).rc.contains(ptDesign)) return vec.at(i).strId;   // 20261019 ZJH 命中最上面那个
    }
    return QString();   // 20261019 ZJH 空白处
}

// 20261019 ZJH 与框相交的控件（见头文件）
QStringList UiEditSession::widgetsIn(const QRect& rcDesign) const {
    QStringList lst;   // 20261019 ZJH 与框相交的（按 Z 顺序）
    for (const UiWidget& w : currentView().vecWidgets) {   // 20261019 ZJH 按 Z 顺序看每个
        if (w.rc.intersects(rcDesign)) lst << w.strId;   // 20261019 ZJH 相交就收
    }
    return lst;   // 20261019 ZJH 返回编号表
}

// 20261019 ZJH 选中里去掉当前视图已没有的编号
void UiEditSession::pruneSelection() {
    QStringList lst;   // 20261019 ZJH 还在当前视图里的
    for (const QString& strId : m_lstSel) {   // 20261019 ZJH 原来选中的每一个
        if (currentView().indexOf(strId) >= 0) lst << strId;   // 20261019 ZJH 还在当前视图里才留
    }
    m_lstSel = lst;   // 20261019 ZJH 换成留下的
}

// 20261019 ZJH 选中下标表里主控件排第几
int UiEditSession::primaryIndex(const QVector<int>& vecIdx) const {
    return vecIdx.isEmpty() ? -1 : static_cast<int>(vecIdx.size()) - 1;   // 20261019 ZJH 选中下标表按选中顺序排，主控件在最后
}

// ============================================================================ 收尾与历史

// 20261019 ZJH **可写引用一律在拍快照之后才拿**：文档里的 QVector 是隐式共享的，快照一拷就与 m_doc 共用同一份数据；
// 快照之前拿到的元素引用指着那份共用数据，之后经它写会把快照也一起改掉——finishEdit 比出来「没变」，这一步改动既不进撤销也不计改动
// （T2 首跑三条红就是这样来的）。先用 currentView() 只读找下标，拍完快照再 view() / operator[] 拿引用（那一刻才分离出自己的一份）
bool UiEditSession::finishEdit(const Snapshot& before) {
    pruneSelection();                          // 20261019 ZJH 删掉的控件不再算选中
    if (m_doc == before.doc) return false;     // 20261019 ZJH 文档没变：不留空的撤销步
    Snapshot entry = before;                   // 20261019 ZJH 改之前的样子
    entry.strOtherViewId = currentView().strId;   // 20261019 ZJH 改完停在哪个视图：重做落在那里（加视图 → 新视图；删当前 → 前一个）
    m_vecUndo << entry;                        // 20261019 ZJH 进撤销栈
    if (m_vecUndo.size() > kMaxUndo) m_vecUndo.removeFirst();   // 20261019 ZJH 超上限丢最早的
    m_vecRedo.clear();                         // 20261019 ZJH 新改动之后不能再重做以前撤销的
    ++m_nChanges;                              // 20261019 ZJH 计一次改动（设计页据此存盘）
    return true;                               // 20261019 ZJH 改了
}

// 20261019 ZJH 撤销 / 重做落地（见头文件）
void UiEditSession::restore(const Snapshot& snap) {
    const UiGrid grid = m_doc.grid;   // 20261019 ZJH 网格设置不进撤销：保留此刻的
    m_doc = snap.doc;   // 20261019 ZJH 换成那一步的文档
    m_doc.grid = grid;   // 20261019 ZJH 网格设置用此刻的
    const int nIdx = m_doc.viewIndex(snap.strViewId);   // 20261019 ZJH 按编号找落地的视图（评审 A-M3）
    m_nView = nIdx >= 0 ? nIdx : 0;   // 20261019 ZJH 找不到（不该发生）停主视图
    m_lstSel = snap.lstSel;   // 20261019 ZJH 当时的选中
    pruneSelection();   // 20261019 ZJH 去掉已不在的
}

// 20261019 ZJH 撤销（见头文件）
bool UiEditSession::undo() {
    if (m_vecUndo.isEmpty()) return false;   // 20261019 ZJH 没有可撤销的
    const Snapshot prev = m_vecUndo.takeLast();   // 20261019 ZJH 改之前的样子（strOtherViewId = 改完停在哪）
    m_vecRedo << stepBack(prev.strOtherViewId, prev.strViewId);   // 20261019 ZJH 此刻的文档进重做栈：重做落在改完停的视图，再撤销落回改之前的视图
    restore(prev);                                // 20261019 ZJH 回到上一步（切到改动发生的视图、当时的选中）
    ++m_nChanges;                                 // 20261019 ZJH 撤销也是改动（要存盘）
    return true;   // 20261019 ZJH 撤销了
}

// 20261019 ZJH 重做（见头文件）
bool UiEditSession::redo() {
    if (m_vecRedo.isEmpty()) return false;   // 20261019 ZJH 没有可重做的
    const Snapshot next = m_vecRedo.takeLast();   // 20261019 ZJH 要重做的那一步（strViewId = 改完停在哪，strOtherViewId = 改之前在哪）
    m_vecUndo << stepBack(next.strOtherViewId, next.strViewId);   // 20261019 ZJH 同上，反方向
    restore(next);                           // 20261019 ZJH 重做落在改动发生的视图（用户撤销之后换过页签也一样）
    ++m_nChanges;   // 20261019 ZJH 重做也是改动（要存盘）
    return true;   // 20261019 ZJH 重做了
}

// 20261019 ZJH 撤销 / 重做时压进另一个栈的那一步（见头文件）
UiEditSession::Snapshot UiEditSession::stepBack(const QString& strLandViewId, const QString& strBackViewId) const {
    Snapshot cur = snapshot();              // 20261019 ZJH 此刻的文档
    if (cur.strViewId != strLandViewId) {   // 20261019 ZJH 此刻不在落地的那个视图（用户中途换了页签）：选中属于别的视图，不带过去
        cur.strViewId = strLandViewId;   // 20261019 ZJH 记成落地的那个视图
        cur.lstSel.clear();   // 20261019 ZJH 别的视图的选中不带过去
    }
    cur.strOtherViewId = strBackViewId;   // 20261019 ZJH 再反方向时落在哪
    return cur;   // 20261019 ZJH 返回要压进另一个栈的那一步
}

// ============================================================================ 插入 / 删除

// 20261019 ZJH 本视图能不能再插这一种（见头文件）
bool UiEditSession::canInsert(const QString& strKind, QString* pWhy) const {
    const UiKindSpec* pSpec = uiKindSpec(strKind);   // 20261019 ZJH 种类规格
    if (!pSpec) {                                    // 20261019 ZJH 未知种类：插不了
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "没有「%1」这种控件").arg(strKind);   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 插不了
    }
    if (pSpec->bSingleton && currentView().indexOf(strKind) >= 0) {   // 20261019 ZJH 内建面板已在本视图里（R4）
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "本视图已经有「%1」了（内建面板每个视图只能放一个）").arg(uiKindTitle(strKind));   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 插不了
    }
    return true;   // 20261019 ZJH 能插
}

// 20261019 ZJH 从控件库插入（见头文件）
QString UiEditSession::insertWidget(const QString& strKind, const QPoint& ptDesign, QString* pWhy, bool bSnapGrid) {
    if (!canInsert(strKind, pWhy)) return QString();   // 20261019 ZJH 插不了：原因已写
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子（快照之后才拿可写引用）
    const UiKindSpec* pSpec = uiKindSpec(strKind);   // 20261019 ZJH 种类规格（canInsert 已核过一定在）
    UiView& v = view();   // 20261019 ZJH 当前视图（可写：此刻才分离出自己的一份）
    QPoint ptTl = ptDesign;   // 20261019 ZJH 落点 = 左上角
    // 20261110 ZJH S1：画布已经算好落点（贴边 / 网格）的不再吸一遍——再吸会把贴好的边拉回网格上
    if (bSnapGrid && m_doc.grid.bSnap) ptTl = QPoint(uiSnap(ptDesign.x(), m_doc.grid.nSize), uiSnap(ptDesign.y(), m_doc.grid.nSize));   // 20261019 ZJH 吸网格
    UiWidget w;   // 20261019 ZJH 新控件
    w.strKind = strKind;   // 20261019 ZJH 种类
    w.strId = pSpec->bSingleton ? strKind : uiNewInstanceId(v, strKind);   // 20261019 ZJH 单例编号 = 种类；实例取新号
    w.rc = uiClampInto(QRect(ptTl, pSpec->szDefault), v.sz);               // 20261019 ZJH 缺省尺寸，夹进工作区（落在右下角也整块可见）
    w.mapProps = uiDefaultProps(strKind);                                  // 20261019 ZJH 缺省属性
    v.vecWidgets << w;                                                     // 20261019 ZJH 放最上层
    m_lstSel = QStringList{w.strId};                                       // 20261019 ZJH 单独选中它（属性面板接着就能改）
    finishEdit(before);   // 20261019 ZJH 插入一定改了文档：进撤销栈
    return w.strId;   // 20261019 ZJH 返回新编号
}

// 20261019 ZJH Del（见头文件）
bool UiEditSession::removeSelected(QString* pWhy) {
    if (m_lstSel.isEmpty()) {   // 20261019 ZJH 没选中
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "没有选中的控件");   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 没得删
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    QVector<UiWidget>& vec = view().vecWidgets;   // 20261019 ZJH 当前视图的控件表（可写）
    vec.erase(std::remove_if(vec.begin(), vec.end(), [this](const UiWidget& w) { return m_lstSel.contains(w.strId); }), vec.end());   // 20261019 ZJH 删全部选中
    m_lstSel.clear();   // 20261019 ZJH 删掉的不再选中
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// ============================================================================ 位置与大小

// 20261019 ZJH 一次拖完的结果一起交（见头文件）
bool UiEditSession::commitGeometry(const QHash<QString, QRect>& mapRects) {
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    for (auto it = mapRects.constBegin(); it != mapRects.constEnd(); ++it) {   // 20261019 ZJH 一次拖完的每个控件
        const int n = v.indexOf(it.key());   // 20261019 ZJH 这个编号在本视图的下标
        if (n < 0 || it.value().width() < 1 || it.value().height() < 1) continue;   // 20261019 ZJH 不在本视图 / 尺寸非法：跳过
        v.vecWidgets[n].rc = uiClampInto(it.value(), v.sz);                        // 20261019 ZJH 夹进工作区
    }
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// 20261019 ZJH 方向键（见头文件）
bool UiEditSession::nudgeSelected(const QPoint& ptDelta) {
    if (m_lstSel.isEmpty()) return false;   // 20261019 ZJH 没选中
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    QVector<int> vecIdx;     // 20261019 ZJH 选中的下标（按选中顺序：主控件在最后）
    QVector<QRect> vecRc;    // 20261019 ZJH 对应的矩形
    for (const QString& strId : m_lstSel) {   // 20261019 ZJH 按选中顺序（主控件在最后）
        const int n = v.indexOf(strId);   // 20261019 ZJH 下标
        if (n < 0) continue;   // 20261019 ZJH 不在本视图：跳过
        vecIdx << n;   // 20261019 ZJH 记下标
        vecRc << v.vecWidgets.at(n).rc;   // 20261019 ZJH 记矩形
    }
    const QVector<QRect> vecOut = uiMoveGroup(vecRc, primaryIndex(vecIdx), ptDelta, v.sz, 0);   // 20261019 ZJH 按像素挪、整群不出界
    for (int i = 0; i < vecIdx.size(); ++i) v.vecWidgets[vecIdx.at(i)].rc = vecOut.at(i);   // 20261019 ZJH 换上挪好的矩形
    return finishEdit(before);   // 20261019 ZJH 一步撤销（整群顶到边一动不动时不留空步）
}

// 20261019 ZJH 属性面板改 X / Y / 宽 / 高（见头文件）
bool UiEditSession::setWidgetRect(const QString& strId, const QRect& rcDesign) {
    const int n = currentView().indexOf(strId);   // 20261019 ZJH 先用只读访问找下标（可写引用要在拍快照之后才拿，见 finishEdit 上方说明）
    if (n < 0) return false;   // 20261019 ZJH 不在本视图
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();        // 20261019 ZJH 快照之后再拿：此刻容器与快照共享，拿可写引用时才分离出自己的一份
    const UiKindSpec* pSpec = uiKindSpec(v.vecWidgets.at(n).strKind);   // 20261019 ZJH 种类规格（取最小尺寸）
    const QSize szMin = pSpec ? pSpec->szMin : QSize(1, 1);   // 20261019 ZJH 编辑时不小于最小尺寸（取舍 T1-c：只管编辑）
    const QRect rcOld = v.vecWidgets.at(n).rc;   // 20261019 ZJH 改之前的矩形
    // 20261019 ZJH 评审 A-6：下限只管被改的那一边——只挪 X / Y 不把比下限小的旧控件撑大（旧布局 1 × 1 格的工位画面 96 × 96，下限 160 × 120）
    const int nW = rcDesign.width() == rcOld.width() ? rcDesign.width() : std::max(rcDesign.width(), szMin.width());       // 20261019 ZJH 宽改了才守下限
    const int nH = rcDesign.height() == rcOld.height() ? rcDesign.height() : std::max(rcDesign.height(), szMin.height());   // 20261019 ZJH 高改了才守下限
    const QRect rc(rcDesign.x(), rcDesign.y(), nW, nH);   // 20261019 ZJH 交给夹边
    v.vecWidgets[n].rc = uiClampInto(rc, v.sz);   // 20261019 ZJH 夹进工作区
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// 20261019 ZJH 属性面板改 Z 顺序（见头文件）
bool UiEditSession::setWidgetZ(const QString& strId, int nIndex) {
    const int n = currentView().indexOf(strId);   // 20261019 ZJH 只读找下标，快照之后再拿可写引用
    if (n < 0) return false;   // 20261019 ZJH 不在本视图
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    const int nTo = qBound(0, nIndex, static_cast<int>(v.vecWidgets.size()) - 1);   // 20261019 ZJH 越界钳
    v.vecWidgets.move(n, nTo);   // 20261019 ZJH 挪到第 nTo 位
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 右键改层次四种（见头文件）
bool UiEditSession::zOrderSelected(UiZOrder eOp) {
    if (m_lstSel.isEmpty()) return false;   // 20261019 ZJH 没选中
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    QVector<UiWidget>& vec = view().vecWidgets;   // 20261019 ZJH 当前视图的控件表（可写）
    const auto isSel = [this](const UiWidget& w) { return m_lstSel.contains(w.strId); };   // 20261019 ZJH 这个控件在不在选中里
    switch (eOp) {   // 20261019 ZJH 四种（选中的之间相对先后不变）
    case UiZOrder::Front:   // 20261019 ZJH 置于顶层：没选中的在前、选中的整体挪到最后
        std::stable_partition(vec.begin(), vec.end(), [&](const UiWidget& w) { return !isSel(w); });   // 20261019 ZJH 稳定分区：保持各自先后
        break;
    case UiZOrder::Back:    // 20261019 ZJH 置于底层：选中的整体挪到最前
        std::stable_partition(vec.begin(), vec.end(), isSel);   // 20261019 ZJH 选中的在前（稳定）
        break;
    case UiZOrder::Raise:   // 20261019 ZJH 上移一层：从上往下，每个选中的与它上面那个没选中的换（连成一块的整块上移一位）
        for (qsizetype i = vec.size() - 2; i >= 0; --i) {   // 20261019 ZJH 从倒数第二个往前
            if (isSel(vec.at(i)) && !isSel(vec.at(i + 1))) vec.swapItemsAt(i, i + 1);   // 20261019 ZJH 选中的上面是没选中的：换一下
        }
        break;
    case UiZOrder::Lower:   // 20261019 ZJH 下移一层：从下往上，每个选中的与它下面那个没选中的换
        for (qsizetype i = 1; i < vec.size(); ++i) {   // 20261019 ZJH 从第二个往后
            if (isSel(vec.at(i)) && !isSel(vec.at(i - 1))) vec.swapItemsAt(i, i - 1);   // 20261019 ZJH 选中的下面是没选中的：换一下
        }
        break;
    }
    return finishEdit(before);   // 20261019 ZJH 已在顶 / 底：文档没变，不留空步
}

// 20261019 ZJH 群组对齐（见头文件）
bool UiEditSession::alignSelected(UiAlign eAlign) {
    if (m_lstSel.size() < 2) return false;   // 20261019 ZJH 对齐至少要两个
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    QVector<int> vecIdx;   // 20261019 ZJH 选中的下标
    QVector<QRect> vecRc;   // 20261019 ZJH 对应的矩形
    for (const QString& strId : m_lstSel) {   // 20261019 ZJH 按选中顺序（主控件在最后）
        const int n = v.indexOf(strId);   // 20261019 ZJH 下标
        if (n < 0) continue;   // 20261019 ZJH 不在本视图：跳过
        vecIdx << n;   // 20261019 ZJH 记下标
        vecRc << v.vecWidgets.at(n).rc;   // 20261019 ZJH 记矩形
    }
    const QVector<QRect> vecOut = uiAlignRects(vecRc, primaryIndex(vecIdx), eAlign);   // 20261019 ZJH 以主控件为准对齐
    for (int i = 0; i < vecIdx.size(); ++i) v.vecWidgets[vecIdx.at(i)].rc = uiClampInto(vecOut.at(i), v.sz);   // 20261019 ZJH 对齐后可能出界：夹回
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// 20261110 ZJH S2 等宽 / 等高 / 等距（见头文件）
bool UiEditSession::arrangeSelected(UiArrange eArrange) {
    const bool bSpace = (eArrange == UiArrange::HSpace || eArrange == UiArrange::VSpace);   // 20261110 ZJH 是不是等距
    if (m_lstSel.size() < (bSpace ? 3 : 2)) return false;   // 20261110 ZJH 等距至少三个、等宽等高至少两个
    const Snapshot before = snapshot();   // 20261110 ZJH 改之前的样子（快照之后才拿可写引用）
    UiView& v = view();   // 20261110 ZJH 当前视图（可写）
    QVector<int> vecIdx;    // 20261110 ZJH 选中的下标（按选中顺序：主控件在最后）
    QVector<QRect> vecRc;   // 20261110 ZJH 对应的矩形
    for (const QString& strId : m_lstSel) {   // 20261110 ZJH 按选中顺序
        const int n = v.indexOf(strId);   // 20261110 ZJH 下标
        if (n < 0) continue;   // 20261110 ZJH 不在本视图：跳过
        vecIdx << n;   // 20261110 ZJH 记下标
        vecRc << v.vecWidgets.at(n).rc;   // 20261110 ZJH 记矩形
    }
    const QVector<QRect> vecOut = uiArrangeRects(vecRc, primaryIndex(vecIdx), eArrange);   // 20261110 ZJH 纯函数算好（个数不够原样）
    for (int i = 0; i < vecIdx.size() && i < vecOut.size(); ++i) {   // 20261110 ZJH 逐个换上
        UiWidget& w = v.vecWidgets[vecIdx.at(i)];   // 20261110 ZJH 这个控件
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261110 ZJH 种类规格（取最小尺寸）
        const QSize szMin = pSpec ? pSpec->szMin : QSize(1, 1);   // 20261110 ZJH 认不出的种类按 1 × 1
        QRect rc = vecOut.at(i);   // 20261110 ZJH 算出来的矩形
        // 20261110 ZJH 下限只管改过的那一边（同 setWidgetRect：没改的那一边不把比下限小的旧控件撑大）
        if (rc.width() != w.rc.width()) rc.setWidth(std::max(rc.width(), szMin.width()));       // 20261110 ZJH 宽改了才守下限
        if (rc.height() != w.rc.height()) rc.setHeight(std::max(rc.height(), szMin.height()));   // 20261110 ZJH 高改了才守下限
        w.rc = uiClampInto(rc, v.sz);   // 20261110 ZJH 夹进工作区
    }
    return finishEdit(before);   // 20261110 ZJH 一步撤销（本来就一样宽 / 等距时不留空步）
}

// 20261110 ZJH S3 一键整理（见头文件）
bool UiEditSession::tidyView(QString* pWhy, int* pnChanged) {
    if (pnChanged) *pnChanged = 0;   // 20261110 ZJH 先清
    const Snapshot before = snapshot();   // 20261110 ZJH 改之前的样子
    UiView& v = view();   // 20261110 ZJH 当前视图（可写）
    QVector<QRect> vecRc;    // 20261110 ZJH 全部控件的矩形（按 Z 顺序）
    QVector<QSize> vecMin;   // 20261110 ZJH 各自种类的最小尺寸
    for (const UiWidget& w : v.vecWidgets) {   // 20261110 ZJH 逐个取
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261110 ZJH 种类规格
        vecRc << w.rc;   // 20261110 ZJH 矩形
        vecMin << (pSpec ? pSpec->szMin : QSize(1, 1));   // 20261110 ZJH 最小尺寸（认不出的种类 1 × 1）
    }
    // 20261110 ZJH 阈值用设计像素的那个下限（不随此刻的缩放变：同一份布局整理出来的结果不该看窗口大小）
    const QVector<QRect> vecOut = uiTidyRects(vecRc, vecMin, v.sz, kUiSnapDesignPx, kUiPanelGap);
    int nChanged = 0;   // 20261110 ZJH 挪了几个
    for (int i = 0; i < v.vecWidgets.size() && i < vecOut.size(); ++i) {   // 20261110 ZJH 逐个换上
        if (v.vecWidgets.at(i).rc == vecOut.at(i)) continue;   // 20261110 ZJH 没动的不碰
        v.vecWidgets[i].rc = vecOut.at(i);   // 20261110 ZJH 换上整理好的（纯函数保证在工作区里、不小于下限）
        ++nChanged;   // 20261110 ZJH 计数
    }
    if (pnChanged) *pnChanged = nChanged;   // 20261110 ZJH 交出个数
    if (!finishEdit(before)) {   // 20261110 ZJH 一个都没动：不留空步，说一声
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "已经是齐的：没有差几像素的边、没有要收的小缝");   // 20261110 ZJH 说原因
        return false;   // 20261110 ZJH 没整理
    }
    return true;   // 20261110 ZJH 整理了（一步撤销）
}

// ============================================================================ 剪贴

// 20261019 ZJH 复制（见头文件）
bool UiEditSession::copySelected() {
    if (m_lstSel.isEmpty()) return false;   // 20261019 ZJH 没选中
    m_vecClip.clear();   // 20261019 ZJH 换掉上一次复制的
    for (const UiWidget& w : currentView().vecWidgets) {   // 20261019 ZJH 按 Z 顺序拷（粘贴后上下关系不变）
        if (m_lstSel.contains(w.strId)) m_vecClip << w;   // 20261019 ZJH 选中的才拷
    }
    return true;   // 20261019 ZJH 拷了
}

// 20261019 ZJH 剪切（见头文件）
bool UiEditSession::cutSelected(QString* pWhy) {
    if (!copySelected()) {   // 20261019 ZJH 先拷
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "没有选中的控件");   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 没得剪
    }
    return removeSelected(pWhy);   // 20261019 ZJH 再删（删是那一步撤销）
}

// 20261019 ZJH 粘贴（见头文件）
bool UiEditSession::paste(QString* pWhy) {
    if (m_vecClip.isEmpty()) {   // 20261019 ZJH 剪贴板空
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "还没有复制过控件");   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 没得粘
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    const int nStep = pasteStep(m_doc.grid);   // 20261019 ZJH 比上一次再错开一格
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    QStringList lstPasted;    // 20261019 ZJH 粘上的编号
    QStringList lstSkipped;   // 20261019 ZJH 跳过的（内建面板已有）
    for (const UiWidget& c : m_vecClip) {   // 20261019 ZJH 剪贴板里的每一个（按 Z 顺序）
        UiWidget w = c;   // 20261019 ZJH 拷一份来改
        w.rc.translate(nStep, nStep);   // 20261019 ZJH 比剪贴板里的位置再错一格
        const UiKindSpec* pSpec = uiKindSpec(c.strKind);   // 20261019 ZJH 种类规格
        if (pSpec && pSpec->bSingleton) {       // 20261019 ZJH 内建面板：本视图已有就跳过
            if (v.indexOf(c.strKind) >= 0) { lstSkipped << uiKindTitle(c.strKind); continue; }   // 20261019 ZJH 已有：跳过、记名字
            w.strId = c.strKind;   // 20261019 ZJH 单例编号 = 种类
        } else {
            w.strId = uiNewInstanceId(v, c.strKind);   // 20261019 ZJH 实例（含认不出的种类）换新号
        }
        w.rc = uiClampInto(w.rc, v.sz);   // 20261019 ZJH 夹进工作区
        v.vecWidgets << w;   // 20261019 ZJH 放最上层
        lstPasted << w.strId;   // 20261019 ZJH 记下粘上的编号
    }
    const QString strSkipped = lstSkipped.join(QCoreApplication::translate("quartz::ui::UiEditSession", "、"));   // 20261019 ZJH 跳过的名字连起来
    if (lstPasted.isEmpty()) {   // 20261019 ZJH 一个都没粘上：文档没动，剪贴板位置也不往后错
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」本视图已经有了，没有可粘贴的").arg(strSkipped);   // 20261019 ZJH 说哪些已有
        return false;   // 20261019 ZJH 没粘上
    }
    for (UiWidget& c : m_vecClip) c.rc.translate(nStep, nStep);   // 20261019 ZJH 下一次粘贴再错开一格
    if (pWhy) {   // 20261019 ZJH 要说明
        if (lstSkipped.isEmpty()) pWhy->clear();   // 20261019 ZJH 全粘上了：没话说
        else *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」本视图已经有了，没有粘贴").arg(strSkipped);   // 20261019 ZJH 部分跳过：说哪些
    }
    m_lstSel = lstPasted;   // 20261019 ZJH 粘上的成为选中（接着就能整体拖）
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// ============================================================================ 属性

// 20261019 ZJH 改种类属性（见头文件）
bool UiEditSession::setProp(const QString& strId, const QString& strKey, const QVariant& v, QString* pWhy) {
    const int n = currentView().indexOf(strId);   // 20261019 ZJH 只读找下标，快照之后再拿可写引用
    if (n < 0) return false;   // 20261019 ZJH 不在本视图
    const UiPropSpec* pSpec = uiPropSpec(currentView().vecWidgets.at(n).strKind, strKey);   // 20261019 ZJH 这个键的规格
    if (!pSpec) return false;  // 20261019 ZJH 规格里没有这个键：不许从属性面板写
    if (pSpec->eType == UiPropType::Color && !uiValidColor(v.toString())) {   // 20261019 ZJH 评审 A-4：颜色写错拒（收拾成缺省会把配好的颜色静默清掉）
        if (pWhy) *pWhy = colorFormatHint();   // 20261019 ZJH 说怎么写
        return false;   // 20261019 ZJH 不改
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子（快照之后才拿可写引用）
    UiView& vw = view();   // 20261019 ZJH 当前视图（可写）
    vw.vecWidgets[n].mapProps.insert(strKey, uiNormalizeProp(*pSpec, v));   // 20261019 ZJH 按规格收拾后写入
    // 20261019 ZJH Q14e 评审 A-I4 / B-D8：跨键的收拾（表格单元格按行列丢出界的）——改行列 / 单元格之后整份再收拾一遍（各键收拾是幂等的）
    vw.vecWidgets[n].mapProps = uiNormalizeProps(vw.vecWidgets[n].strKind, vw.vecWidgets[n].mapProps);
    return finishEdit(before);   // 20261019 ZJH 收拾后与原值一样：不留空步
}

// ============================================================================ 视图

// 20261019 ZJH 「+」新视图（见头文件）
QString UiEditSession::addView() {
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView nv;   // 20261019 ZJH 新视图
    nv.strId = m_doc.newViewId();      // 20261019 ZJH 新编号
    int nNo = static_cast<int>(m_doc.vecViews.size()) + 1;   // 20261019 ZJH 「视图 N」从视图个数 + 1 起，撞名就往后数
    const auto nameTaken = [this](const QString& str) {   // 20261019 ZJH 这个名字有没有视图用了
        for (const UiView& v : m_doc.vecViews) if (v.strName == str) return true;   // 20261019 ZJH 逐个比名字
        return false;   // 20261019 ZJH 没人用
    };
    QString strName = QCoreApplication::translate("quartz::ui::UiEditSession", "视图 %1").arg(nNo);   // 20261019 ZJH 先试「视图 N」
    while (nameTaken(strName)) strName = QCoreApplication::translate("quartz::ui::UiEditSession", "视图 %1").arg(++nNo);   // 20261019 ZJH 撞名就往后数
    nv.strName = strName;   // 20261019 ZJH 定名
    nv.sz = currentView().sz;          // 20261019 ZJH 同当前工作区尺寸
    m_doc.vecViews << nv;   // 20261019 ZJH 加到末尾
    m_nView = static_cast<int>(m_doc.vecViews.size()) - 1;   // 20261019 ZJH 切到新视图
    m_lstSel.clear();   // 20261019 ZJH 新视图没有选中
    finishEdit(before);   // 20261019 ZJH 加视图一定改了文档：进撤销栈
    return nv.strId;   // 20261019 ZJH 返回新编号
}

// 20261019 ZJH 视图改名（见头文件）
bool UiEditSession::renameView(int nIndex, const QString& strName, QString* pWhy) {
    if (nIndex < 0 || nIndex >= m_doc.vecViews.size()) return false;   // 20261019 ZJH 越界
    const QString strNew = strName.trimmed();   // 20261019 ZJH 去掉首尾空白
    if (strNew.isEmpty()) {   // 20261019 ZJH 空名：页签上什么都看不见
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "视图名不能为空");   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 不改
    }
    for (int i = 0; i < m_doc.vecViews.size(); ++i) {   // 20261019 ZJH 重名：运行视图下拉里分不清
        if (i != nIndex && m_doc.vecViews.at(i).strName == strNew) {   // 20261019 ZJH 别的视图用了这个名字
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "已经有叫「%1」的视图了").arg(strNew);   // 20261019 ZJH 说原因
            return false;   // 20261019 ZJH 不改
        }
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    m_doc.vecViews[nIndex].strName = strNew;   // 20261019 ZJH 改名
    return finishEdit(before);   // 20261019 ZJH 没改名：不留空步
}

// 20261019 ZJH 删视图（见头文件）
bool UiEditSession::removeView(int nIndex, QString* pWhy) {
    if (nIndex == 0) {   // 20261019 ZJH 主视图（R3）
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "主视图不能删");   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 不删
    }
    if (nIndex < 0 || nIndex >= m_doc.vecViews.size()) return false;   // 20261019 ZJH 越界
    const QString strId = m_doc.vecViews.at(nIndex).strId;   // 20261019 ZJH 要删的视图
    // 20261019 ZJH Q14d 评审 A-I3 / B-2：谁的运行视图是它，就改指该角色第一个能访问的别的视图（运行视图要看得到，R2）；一个都没有就拒
    std::array<QString, 3> arrRunNew = m_doc.arrRunViews;   // 20261019 ZJH 删之后各角色的运行视图（先算好：拒的话文档不动）
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色
        QString& strRun = arrRunNew[static_cast<int>(r)];   // 20261019 ZJH 这个角色的运行视图
        if (strRun != strId) continue;   // 20261019 ZJH 不是要删的这个：不动
        strRun.clear();   // 20261019 ZJH 先清，下面找替身
        for (int i = 0; i < m_doc.vecViews.size(); ++i) {   // 20261019 ZJH 按先后找（主视图在最前）
            if (i != nIndex && m_doc.vecViews.at(i).access(r) != UiAccess::None) { strRun = m_doc.vecViews.at(i).strId; break; }   // 20261019 ZJH 别的、能访问的：就它
        }
        if (strRun.isEmpty()) {   // 20261019 ZJH 一个都没有
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」是%2的运行视图，别的视图%2都不能访问：先给%2放开一个视图").arg(m_doc.vecViews.at(nIndex).strName, roleDisplayName(r));   // 20261019 ZJH 说怎么办
            return false;   // 20261019 ZJH 不删
        }
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    m_doc.vecViews.removeAt(nIndex);   // 20261019 ZJH 删掉
    m_doc.arrRunViews = arrRunNew;   // 20261019 ZJH 指着它的改指替身
    if (m_nView == nIndex) {          // 20261019 ZJH 删的就是当前视图：停到它前一个（主视图不能删，前一个一定在）
        m_nView = nIndex - 1;   // 20261019 ZJH 停到前一个
        m_lstSel.clear();             // 20261019 ZJH 选中属于删掉的视图
    } else if (m_nView > nIndex) {    // 20261019 ZJH 删的在当前前面：当前下标前移一位（还是同一个视图，选中留着）
        --m_nView;   // 20261019 ZJH 下标前移一位
    }
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// 20261019 ZJH 改工作区尺寸（见头文件）
bool UiEditSession::setViewSize(const QSize& sz) {
    const QSize szNew(qBound(kUiViewMinW, sz.width(), kUiViewMaxW), qBound(kUiViewMinH, sz.height(), kUiViewMaxH));   // 20261019 ZJH 钳进合法范围
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    v.sz = szNew;   // 20261019 ZJH 新尺寸
    for (UiWidget& w : v.vecWidgets) w.rc = uiClampInto(w.rc, szNew);   // 20261019 ZJH 缩小工作区：出界的控件夹回（文件一直合法）
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 改视图背景色（见头文件）
bool UiEditSession::setViewBackground(const QString& strColor, QString* pWhy) {
    const QString str = strColor.trimmed().toLower();   // 20261019 ZJH 去空白、统一小写
    if (!uiValidColor(str)) {   // 20261019 ZJH 格式不对拒
        if (pWhy) *pWhy = colorFormatHint();   // 20261019 ZJH 说怎么写
        return false;   // 20261019 ZJH 不改
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    view().strBg = str;   // 20261019 ZJH 空 = 跟主题
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH Q14e：改背景图（见头文件）
bool UiEditSession::setViewBackgroundImage(const QString& strRelPath) {
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    view().strBgImage = QDir::fromNativeSeparators(strRelPath.trimmed());   // 20261019 ZJH 可写引用在快照之后拿（隐式共享）
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// ============================================================================ 翻译（Q14g）

// 20261019 ZJH Q14g 评审 B-D6：译文的语言只认程序认得的非源语言（"fr" 写进去下次读盘才丢、导出导入出不认识的东西）
static bool isTargetLanguage(const QString& strLang) {
    return strLang != uiSourceLanguage() && i18n::languageCodes().contains(strLang);   // 20261019 ZJH 认得、且不是源语言
}

// 20261019 ZJH 设一个控件的译文（见头文件）
bool UiEditSession::setTranslation(const QString& strId, const QString& strKey, const QString& strLang, const QString& strText) {
    if (!isTargetLanguage(strLang)) return false;   // 20261019 ZJH 源语言就是属性本身、不认得的语言：拒
    const int n = currentView().indexOf(strId);   // 20261019 ZJH 只读找下标，快照之后再拿可写引用
    if (n < 0) return false;   // 20261019 ZJH 不在本视图
    {
        const UiWidget& wd = currentView().vecWidgets.at(n);   // 20261019 ZJH 只读（快照之前用完）
        if (!uiTranslatableKeys(wd.strKind, wd.mapProps).contains(strKey)) return false;   // 20261019 ZJH 此刻不可翻（值清单、没文字的格、认不出的键）
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子（快照之后才拿可写引用）
    UiWidget& w = view().vecWidgets[n];   // 20261019 ZJH 控件（可写）
    w.mapProps = uiWithTranslation(w.mapProps, strLang, strKey, strText);   // 20261019 ZJH 设 / 去掉
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 设视图名的译文（见头文件）
bool UiEditSession::setViewNameTranslation(const QString& strLang, const QString& strText) {
    if (!isTargetLanguage(strLang)) return false;   // 20261019 ZJH 源语言就是名字本身、不认得的语言：拒
    const QString str = strText.trimmed();   // 20261019 ZJH 去空白
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    if (str.isEmpty()) v.mapNames.remove(strLang);   // 20261019 ZJH 空 = 去掉
    else v.mapNames.insert(strLang, str);   // 20261019 ZJH 设
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 导入 .ts：按字（见头文件；转成 UTF-8 字节走同一条路）
bool UiEditSession::importTranslations(const QString& strXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy, int* pnStale) {
    return importTranslations(strXml.toUtf8(), strLang, pnApplied, pnUnmatched, pWhy, pnStale);   // 20261019 ZJH 同一条路
}

// 20261019 ZJH 导入 .ts：按字节（见头文件）
bool UiEditSession::importTranslations(const QByteArray& baXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy, int* pnStale) {
    if (pnApplied) *pnApplied = 0;   // 20261019 ZJH 先清零（拒时计数是 0，评审 B-D6）
    if (pnUnmatched) *pnUnmatched = 0;   // 20261019 ZJH 同上
    if (pnStale) *pnStale = 0;   // 20261019 ZJH 同上
    if (!isTargetLanguage(strLang)) {   // 20261019 ZJH 源语言 / 不认得的语言：拒并说原因
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "不能导入成「%1」的译文").arg(strLang);   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 不改
    }
    int nApplied = 0;   // 20261019 ZJH 写进的条数
    int nUnmatched = 0;   // 20261019 ZJH 对不上的条数
    int nStale = 0;   // 20261019 ZJH 源文字变了的条数
    QString strWhy;   // 20261019 ZJH 读不出的原因
    UiDoc docNew = uiImportTs(m_doc, baXml, strLang, &nApplied, &nUnmatched, &strWhy, &nStale);   // 20261019 ZJH 纯函数：算出写进译文的文档
    if (!strWhy.isEmpty()) {   // 20261019 ZJH 读不出 / 别的语言的：拒
        if (pWhy) *pWhy = strWhy;   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 不改
    }
    if (pnApplied) *pnApplied = nApplied;   // 20261019 ZJH 交回条数
    if (pnUnmatched) *pnUnmatched = nUnmatched;   // 20261019 ZJH 同上
    if (pnStale) *pnStale = nStale;   // 20261019 ZJH 同上
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    m_doc = std::move(docNew);   // 20261019 ZJH 整份换（只多了译文：视图、控件、选中都还在）
    return finishEdit(before);   // 20261019 ZJH 一步撤销（一条都没写进去：不留空步）
}

// 20261019 ZJH Q14e：改背景图偏移（见头文件）
bool UiEditSession::setViewBackgroundOffset(const QPoint& pt) {
    const QPoint ptNew(qBound(-kUiViewMaxW, pt.x(), kUiViewMaxW), qBound(-kUiViewMaxH, pt.y(), kUiViewMaxH));   // 20261019 ZJH 钳进 ±工作区上限（同读盘修复）
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    view().ptBgOffset = ptNew;   // 20261019 ZJH 可写引用在快照之后拿
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 改运行视图（见头文件）
bool UiEditSession::setRunView(Role role, const QString& strViewId, QString* pWhy) {
    if (m_doc.viewIndex(strViewId) < 0) return false;   // 20261019 ZJH 视图不存在
    if (uiViewAccess(m_doc, strViewId, role) == UiAccess::None) {   // 20261019 ZJH Q14d（R10）：这个角色不能访问它
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」对%2不能访问，不能做%2的运行视图").arg(m_doc.view(strViewId)->strName, roleDisplayName(role));   // 20261019 ZJH 说原因
        return false;   // 20261019 ZJH 拒
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    m_doc.setRunView(role, strViewId);   // 20261019 ZJH 记下
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH Q14d：当前视图对某角色的访问权限（见头文件）
bool UiEditSession::setViewAccess(Role role, UiAccess eAccess, QString* pWhy) {
    const QString strViewId = currentView().strId;   // 20261019 ZJH 当前视图（快照之前读编号：值拷贝）
    if (eAccess == UiAccess::None && m_doc.runViewId(role) == strViewId) {   // 20261019 ZJH 是这个角色的运行视图（R2：运行视图要看得到）
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」是%2的运行视图，不能设成不能访问（先给%2换一个运行视图）").arg(currentView().strName, roleDisplayName(role));   // 20261019 ZJH 说怎么办
        return false;   // 20261019 ZJH 拒
    }
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    view().arrAccess[static_cast<int>(role)] = eAccess;   // 20261019 ZJH 可写引用在快照之后拿（隐式共享）
    return finishEdit(before);   // 20261019 ZJH 一步撤销（没变不留空步）
}

// 20261019 ZJH 当前视图恢复出厂（见头文件）
bool UiEditSession::restoreFactory() {
    const Snapshot before = snapshot();   // 20261019 ZJH 改之前的样子
    // 20261019 ZJH 按方案类型取出厂（检测 / 装配）。20261104 ZJH P4 评审修复第 1 条：取这份文档那一代的出厂——老文件（带左栏那一代）恢复成带左栏的，
    // 新文档恢复成没有左栏的；同一份文档里不混两代（恢复出来的装配出厂回检测方案时，换成的也是这一代的检测出厂）
    const QVector<UiWidget> vecFactory = uiFactoryWidgets(m_bAssembly, m_doc.nFactoryGen);   // 20261104 ZJH 这一代、这种方案的出厂控件表
    UiView& v = view();   // 20261019 ZJH 当前视图（可写）
    v.vecWidgets = vecFactory;   // 20261019 ZJH 控件换成出厂
    v.sz = QSize(kUiDefaultViewW, kUiDefaultViewH);   // 20261019 ZJH 尺寸回 1200 × 800（出厂控件是按它摆的）；名字、背景不动
    m_lstSel.clear();   // 20261019 ZJH 控件全换了：清选中
    return finishEdit(before);   // 20261019 ZJH 一步撤销
}

// 20261019 ZJH 改网格设置（见头文件，取舍 T2-c）
bool UiEditSession::setGrid(const UiGrid& grid) {
    UiGrid g = grid;   // 20261019 ZJH 拷一份来钳
    g.nSize = qBound(kUiGridMin, g.nSize, kUiGridMax);   // 20261019 ZJH 钳进 4–100
    if (g == m_doc.grid) return false;                    // 20261019 ZJH 没变
    m_doc.grid = g;                                       // 20261019 ZJH 不进撤销（见头注）
    ++m_nChanges;                                         // 20261019 ZJH 但要存盘
    return true;   // 20261019 ZJH 改了
}

// ============================================================================ 提示

// 20261019 ZJH 当前视图的遮挡提示（见头文件，R2）
QStringList UiEditSession::coverageWarnings() const {
    QStringList lst;   // 20261019 ZJH 提示表
    const UiView& v = currentView();   // 20261019 ZJH 当前视图
    QVector<QRect> vecRc;   // 20261019 ZJH 按 Z 顺序的矩形
    for (const UiWidget& w : v.vecWidgets) vecRc << w.rc;   // 20261019 ZJH 按 Z 顺序收矩形
    for (int i = 0; i < v.vecWidgets.size(); ++i) {   // 20261019 ZJH 逐个看
        const UiWidget& w = v.vecWidgets.at(i);   // 20261019 ZJH 这一个
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261019 ZJH 种类规格
        if (!pSpec) continue;   // 20261019 ZJH 认不出的种类：不评
        const QString strTitle = uiWidgetTitle(w.strKind, w.mapProps);   // 20261019 ZJH 提示里叫它什么
        if (pSpec->bImage) {   // 20261019 ZJH 图像类
            // 20261019 ZJH ② 图像类：里面是原生 HALCON 窗口，运行时它画在上面的控件之上——点名盖在它上面的那些（R2）
            for (int j = i + 1; j < v.vecWidgets.size(); ++j) {
                if (!vecRc.at(j).intersects(vecRc.at(i))) continue;   // 20261019 ZJH 没盖在它上面：不算
                const UiWidget& wj = v.vecWidgets.at(j);   // 20261019 ZJH 盖在上面的那个
                lst << QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」盖在「%2」上：运行时会被图像挡住")   // 20261019 ZJH 点名盖在图像上的控件
                           .arg(uiWidgetTitle(wj.strKind, wj.mapProps), strTitle);   // 20261019 ZJH 它的名字、图像的名字
            }
            continue;   // 20261019 ZJH 图像类自己「被压住」在运行时不成立（图像在上），不再报 ①
        }
        if (!pSpec->bData) continue;   // 20261019 ZJH 只评数据类
        const double dFrac = uiCoveredFraction(vecRc, i);   // 20261019 ZJH ① 被上面的控件压住多少
        if (dFrac <= 0.0) continue;   // 20261019 ZJH 没被压：不报
        lst << QCoreApplication::translate("quartz::ui::UiEditSession", "「%1」被上面的控件压住了 %2%")   // 20261019 ZJH 点名被压住的数据类控件
                   .arg(strTitle).arg(std::max(1, qRound(dFrac * 100.0)));   // 20261019 ZJH 至少报 1%（压住一角也要说）
    }
    return lst;   // 20261019 ZJH 返回提示
}

}
