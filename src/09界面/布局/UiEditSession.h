#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R3 / R4 / R7 / R9 / R10）的编辑会话：一次打开设计页期间的全部编辑状态与操作——
// 文档、当前视图、选中（有序，最后一个是主控件：对齐以它为准）、剪贴板、撤销 / 重做历史、改动计数。
//
// 设计页（UiDesignerPage / UiDesignCanvas / UiPropertyPanel）只把鼠标与按键翻译成这里的调用，判据全在这里，于是「拖到这里行不行」
// 「粘贴之后编号是什么」「撤销回到哪」都能在 QCoreApplication 里被用例钉住（TestUiEditSession.cpp）。
//
// 撤销做成**整份快照**（文档 + 当前视图 + 选中）：一份画面不过几十个控件，快照便宜；比逐条命令可靠——不会有「宏里作废的子命令」那类坑。
// 每个操作：先拍快照 → 改 → 文档没变就把快照丢掉（不产生空的撤销步）→ 变了就进撤销栈、清重做栈、改动计数加一。
// 网格设置不进撤销（工具条上的开关，同 MERLIC），但照样计改动（要存盘）；撤销 / 重做时保留此刻的网格设置。
#include "UiDoc.h"
#include "UiGeometry.h"   // 20261019 ZJH UiAlign

#include <QHash>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// 20261019 ZJH 改重叠顺序的四种（右键菜单「上移一层 / 下移一层 / 置于顶层 / 置于底层」，R2）
enum class UiZOrder { Raise, Lower, Front, Back };

class UiEditSession {
public:
    // 20261019 ZJH 撤销栈上限：设计说「本次打开内不限步」，1000 步对一次打开就是不限；再多只为防失控（每步一份快照）
    static constexpr int kMaxUndo = 1000;

    // 20261019 ZJH bAssembly：方案有没有装配工位——「恢复出厂」取哪一套（同旧编辑器 setAssemblyDefault）
    explicit UiEditSession(const UiDoc& doc, bool bAssembly = false);

    const UiDoc& doc() const { return m_doc; }   // 20261019 ZJH 此刻的文档（存盘、交给运行画面用）
    int  changeCount() const { return m_nChanges; }   // 20261019 ZJH 每次真的改了（含撤销 / 重做 / 网格）加一：设计页据此停手存盘

    // ---- 当前视图 ----
    int  currentViewIndex() const { return m_nView; }
    const UiView& currentView() const;   // 20261019 ZJH 当前视图（只读）
    bool setCurrentView(int nIndex);   // 20261019 ZJH 换页签：越界拒；换了清选中（不进撤销）

    // ---- 选中（不进撤销）----
    const QStringList& selection() const { return m_lstSel; }   // 20261019 ZJH 有序：最后一个是主控件
    QString primary() const { return m_lstSel.isEmpty() ? QString() : m_lstSel.last(); }   // 20261019 ZJH 主控件编号（没选中为空）
    bool isSelected(const QString& strId) const { return m_lstSel.contains(strId); }   // 20261019 ZJH 选中里有没有它
    // 20261019 ZJH 点选：bToggle（按着 Ctrl）= 在选中里就去掉、不在就加上（加上的成为主控件）；否则只选它。编号不在当前视图里忽略
    void select(const QString& strId, bool bToggle = false);
    void selectOnly(const QStringList& lstIds);   // 20261019 ZJH 拉框的结果（按给的顺序；不在当前视图的丢掉）
    void selectAll();                             // 20261019 ZJH Ctrl+A：按 Z 顺序全选
    void clearSelection();   // 20261019 ZJH 点空白处：清选中
    // 20261019 ZJH 设计坐标上最上面那个控件（从后往前找：后画的在上，点击也先命中它）；空白处返回空串
    QString widgetAt(const QPoint& ptDesign) const;
    // 20261019 ZJH 与设计矩形相交的控件（拉框多选用；按 Z 顺序）
    QStringList widgetsIn(const QRect& rcDesign) const;

    // ---- 插入 / 删除 ----
    // 20261019 ZJH 本视图能不能再插这一种：未知种类、单例已在本视图里（控件库据此灰掉）返回假并说明
    bool canInsert(const QString& strKind, QString* pWhy = nullptr) const;
    // 20261019 ZJH 从控件库拖进来：左上角落在 ptDesign（吸网格开着就吸），取种类缺省尺寸与缺省属性，夹进工作区，放在最上层并单独选中。
    // 返回新编号；不能插返回空串（pWhy 说明）
    // 20261110 ZJH S1：bSnapGrid 假 = 落点已经由画布算好（贴边优先于网格，见 UiDesignCanvas::dropRectFor），这里不再吸网格、只夹进工作区
    QString insertWidget(const QString& strKind, const QPoint& ptDesign, QString* pWhy = nullptr, bool bSnapGrid = true);
    // 20261019 ZJH 双击控件库：插到工作区左上角（MERLIC 同）
    QString insertAtTopLeft(const QString& strKind, QString* pWhy = nullptr) { return insertWidget(strKind, QPoint(0, 0), pWhy); }
    bool removeSelected(QString* pWhy = nullptr);   // 20261019 ZJH Del：删全部选中；没选中返回假

    // ---- 位置与大小 ----
    // 20261019 ZJH 一次拖完（移动 / 改大小）的结果一起交：编号 → 新设计矩形。夹进工作区（最小尺寸由画布按 uiResizeRect 管）；一步撤销
    bool commitGeometry(const QHash<QString, QRect>& mapRects);
    // 20261019 ZJH 方向键：整群挪 ptDelta（设计像素，不吸网格——MERLIC 同；Shift 时调用方传一格）
    bool nudgeSelected(const QPoint& ptDelta);
    // 20261019 ZJH 属性面板改 X / Y / 宽 / 高：被改的那一边不小于种类最小尺寸（只挪位置不撑大比下限小的旧控件，评审 A-6）、夹进工作区
    bool setWidgetRect(const QString& strId, const QRect& rcDesign);
    // 20261019 ZJH 属性面板改 Z 顺序：挪到第 nIndex 位（0 = 最底下；越界钳）
    bool setWidgetZ(const QString& strId, int nIndex);
    bool zOrderSelected(UiZOrder eOp);      // 20261019 ZJH 右键四种，作用于全部选中（相对先后不变）
    bool alignSelected(UiAlign eAlign);     // 20261019 ZJH 群组对齐：至少两个选中，以主控件为准；对齐后夹进工作区
    // 20261110 ZJH S2：等宽 / 等高（至少两个选中，以主控件为准）、横向 / 纵向等距（至少三个，两端不动）。改过的那一边不小于种类最小尺寸、夹进工作区；一步撤销
    bool arrangeSelected(UiArrange eArrange);
    // 20261110 ZJH S3：一键整理当前视图的全部控件（uiTidyRects：差几像素的边拉齐、相邻的小缝 / 小重叠收成标准缝、靠近工作区边的贴上去）；一步撤销。
    // 没有可整理的返回假、pWhy 写「已经是齐的」；*pnChanged = 挪了几个控件
    bool tidyView(QString* pWhy = nullptr, int* pnChanged = nullptr);

    // ---- 剪贴（剪贴板只在本会话里，不碰系统剪贴板）----
    bool copySelected();                         // 20261019 ZJH 按 Z 顺序拷下选中的；没选中返回假
    bool cutSelected(QString* pWhy = nullptr);   // 20261019 ZJH 拷下再删（一步撤销）
    // 20261019 ZJH 粘贴到当前视图：实例换新编号，位置比上一次粘贴再错开一格（网格 < 10 时错 10 px），夹进工作区；
    // 内建面板在当前视图已有的跳过（pWhy 点名）；一个都没粘上返回假。粘上的成为选中
    bool paste(QString* pWhy = nullptr);
    bool canPaste() const { return !m_vecClip.isEmpty(); }   // 20261019 ZJH 剪贴板里有没有东西（粘贴按钮可不可点）

    // ---- 属性 ----
    // 20261019 ZJH 改种类属性：规格里没有的键拒；颜色写错拒（pWhy 说怎么写——不按规格收拾成「跟主题」把配好的颜色静默清掉，评审 A-4）；
    // 其余按规格收拾（钳位 / 取缺省）；没变返回假
    bool setProp(const QString& strId, const QString& strKey, const QVariant& v, QString* pWhy = nullptr);

    // ---- 视图 ----
    QString addView();                                                    // 20261019 ZJH 「+」：新视图（同当前工作区尺寸、空），切过去；返回编号
    bool renameView(int nIndex, const QString& strName, QString* pWhy = nullptr);   // 20261019 ZJH 空名、重名拒
    bool removeView(int nIndex, QString* pWhy = nullptr);                 // 20261019 ZJH 主视图拒；是谁的运行视图就改指主视图
    bool setViewSize(const QSize& sz);                                    // 20261019 ZJH 钳进合法范围；控件夹进新尺寸
    bool setViewBackground(const QString& strColor, QString* pWhy = nullptr);   // 20261019 ZJH #rrggbb 或空（跟主题）；格式不对拒（pWhy 说怎么写）
    bool setViewBackgroundImage(const QString& strRelPath);   // 20261019 ZJH Q14e：当前视图的背景图（相对 recipes 根；空 = 去掉）；没变不留空步
    bool setViewBackgroundOffset(const QPoint& pt);   // 20261019 ZJH Q14e：当前视图的背景图偏移（钳进 ±工作区上限）；没变不留空步
    bool setRunView(Role role, const QString& strViewId, QString* pWhy = nullptr);   // 20261019 ZJH 视图不存在拒；Q14d：该角色不能访问的拒（R10）
    // 20261019 ZJH Q14d（R1 / R10）：当前视图对某角色的访问权限；是该角色的运行视图时不能设成「不能访问」（拒并说原因）
    bool setViewAccess(Role role, UiAccess eAccess, QString* pWhy = nullptr);
    bool restoreFactory();                                                // 20261019 ZJH 当前视图换成出厂（按方案类型；20261104 ZJH 按文档的出厂代号取那一代）：一步撤销

    // ---- 翻译（Q14g，设计 docs/superpowers/specs/2026-10-19-quartz-q14g-translate-zoom-design.md R4 / R5）----
    // 20261019 ZJH 当前视图里某控件某键某语言的译文（去空白后空 = 去掉）；键此刻不可翻 / 源语言 / 没这个控件拒；没变不留空步
    bool setTranslation(const QString& strId, const QString& strKey, const QString& strLang, const QString& strText);
    // 20261019 ZJH 当前视图名某语言的译文（空 = 去掉）；源语言拒；没变不留空步
    bool setViewNameTranslation(const QString& strLang, const QString& strText);
    // 20261019 ZJH 导入 .ts：按对号写进整份文档，一步撤销；读不出 / 文件是别的语言的 / 语言不认得或是源语言：拒（pWhy 说原因、计数 0）；
    // *pnApplied / *pnUnmatched / *pnStale 写进 / 对不上 / 源文字变了没套的条数（评审 B-D6 / A-I1）。按字节的给设计页（XML 自己认编码）
    bool importTranslations(const QByteArray& baXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy = nullptr, int* pnStale = nullptr);
    bool importTranslations(const QString& strXml, const QString& strLang, int* pnApplied, int* pnUnmatched, QString* pWhy = nullptr, int* pnStale = nullptr);

    // ---- 网格（不进撤销，计改动）----
    bool setGrid(const UiGrid& grid);   // 20261019 ZJH 大小钳进 4–100

    // ---- 历史 ----
    bool canUndo() const { return !m_vecUndo.isEmpty(); }
    bool canRedo() const { return !m_vecRedo.isEmpty(); }   // 20261019 ZJH 有没有可重做的
    bool undo();   // 20261019 ZJH 撤销一步：回到改动发生的视图与当时的选中
    bool redo();   // 20261019 ZJH 重做一步：同上，反方向

    // ---- 提示（R2）----
    // 20261019 ZJH 当前视图的遮挡提示：① 数据类控件被上面的控件压住（压住多少）；② 盖在图像类控件上的控件（运行时被原生窗口挡住）。没有返回空表
    QStringList coverageWarnings() const;

private:
    // 20261019 ZJH 一步历史。视图按编号记（评审 A-M3：删 / 加视图之后下标会变，按下标落地会停到别的视图上）
    struct Snapshot {
        UiDoc       doc;              // 20261019 ZJH 整份文档
        QString     strViewId;        // 20261019 ZJH 落地时停在哪个视图
        QStringList lstSel;           // 20261019 ZJH 当时选中谁
        QString     strOtherViewId;   // 20261019 ZJH 反方向那一步落在哪：撤销栈里 = 改完停在哪（重做落在那里，加视图 → 新视图），重做栈里 = 改之前在哪
    };
    Snapshot snapshot() const { return Snapshot{m_doc, currentView().strId, m_lstSel, QString()}; }   // 20261019 ZJH 此刻的样子（文档 + 视图 + 选中）
    // 20261019 ZJH 撤销 / 重做时压进另一个栈的那一步：此刻的文档，落地视图记成 strLandViewId（此刻不在那个视图——用户中途换过页签——选中不带过去），
    // 再反方向时落在 strBackViewId
    Snapshot stepBack(const QString& strLandViewId, const QString& strBackViewId) const;
    // 20261019 ZJH 改完收尾：文档真变了就把改之前的快照进撤销栈、清重做栈、计改动，返回真；没变返回假（不留空步）
    bool finishEdit(const Snapshot& before);
    void restore(const Snapshot& snap);   // 20261019 ZJH 撤销 / 重做落地（保留此刻的网格设置）
    void pruneSelection();                // 20261019 ZJH 选中里去掉当前视图已没有的编号
    UiView& view() { return m_doc.vecViews[m_nView]; }   // 20261019 ZJH 当前视图（可写；一定在拍快照之后才调，见 finishEdit 上方说明）
    int primaryIndex(const QVector<int>& vecIdx) const;   // 20261019 ZJH 选中下标表里主控件排第几

    UiDoc             m_doc;   // 20261019 ZJH 会话里的文档
    bool              m_bAssembly = false;   // 20261019 ZJH 方案有没有装配工位（恢复出厂取哪一套）
    int               m_nView = 0;   // 20261019 ZJH 当前视图下标（换视图 / 删视图 / 撤销时都钳过，一直在范围里）
    QStringList       m_lstSel;   // 20261019 ZJH 选中（有序，最后一个是主控件）
    QVector<UiWidget> m_vecClip;      // 20261019 ZJH 剪贴板（按 Z 顺序；位置随每次粘贴往后错一格）
    QVector<Snapshot> m_vecUndo;   // 20261019 ZJH 撤销栈（改之前的样子）
    QVector<Snapshot> m_vecRedo;   // 20261019 ZJH 重做栈
    int               m_nChanges = 0;   // 20261019 ZJH 改动计数（设计页据此停手存盘）
};

}
