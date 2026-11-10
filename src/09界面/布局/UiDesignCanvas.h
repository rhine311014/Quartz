#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R6 / R8 / R9）的工作区：把编辑会话（UiEditSession）当前视图画出来，把鼠标与按键翻译成会话调用。
//
// 画法（所见即所得的边界，R8）：
//   - 工作区按尺寸等比缩到能整块放进本部件（最大 1 : 1，居中；uiFitScale），底色 = 视图背景色（空 = 主题底色），点阵网格可开关；
//   - 每个控件一个预览部件（本部件的孩子，WA_TransparentForMouseEvents：不收鼠标）——可多实例的种类用运行时同一个类（真控件），
//     内建面板与图像显示画骨架（不在设计页里建第二个实例、不开 HALCON 窗口）；
//   - 最上面一层「选择层」只画不收（选择框、主控件的 8 个手柄、拉框、拖放落点），鼠标与按键全由本部件收。
// 交互（R9）：点选 / Ctrl 加减选 / 空白处拉框；拖体移动（整群、吸网格）；拖主控件的手柄改大小（吸网格、最小尺寸、不出界）；
// 方向键按 1 px 挪（Shift 一格）；Del 删；Ctrl+Z / Y / X / C / V / A；Esc 清选中；从控件库拖进来落在落点（吸网格）。
// 拖动过程中只动预览部件，松手时一次交给会话（一步撤销）。所有判据都在 UiEditSession / UiGeometry 里，本类只翻译。
#include "UiGeometry.h"   // 20261019 ZJH UiHandle（20261109 ZJH G1：UiGridCell）

#include <QHash>
#include <QPixmap>   // 20261019 ZJH Q14e：背景图
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QWidget>

class QMenu;  // 20261031 ZJH 右键菜单类型前置声明，头文件只用指针

namespace quartz::ui {

class UiEditSession;  // 20261031 ZJH 编辑会话前置声明，本类只持有指针不持有对象

// 20261019 ZJH 从控件库拖出来的 MIME 类型（数据 = 种类键 UTF-8）
inline constexpr const char* kUiKindMime = "application/x-quartz-ui-kind";

// 20261031 ZJH 设计页的工作区：画会话当前视图，把鼠标按键翻译成会话调用
class UiDesignCanvas : public QWidget {
    Q_OBJECT
public:
    explicit UiDesignCanvas(QWidget* pParent = nullptr);   // 20261019 ZJH 建工作区（建选择层、接主题）

    // 20261019 ZJH 接上编辑会话（不持有：设计页持有）；工位表给工位画面骨架画抬头用
    void setSession(UiEditSession* pSession);
    void setStations(const QStringList& lstStations) { m_lstStations = lstStations; }   // 20261019 ZJH 工位表（工位画面骨架画抬头用；20261109 ZJH G1：网格标题为空时才用）
    // 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：生产网格每一格的标题（UiDesignContext::lstGridTitles）。下一次对齐预览时生效
    void setGridTitles(const QStringList& lstTitles) { m_lstGridTitles = lstTitles; }
    // 20261109 ZJH G1：工位画面骨架此刻按哪张标题表分格——有生产网格标题就用它（格数、标题同生产），没有（老调用方）退回本机工位名一个一格
    QStringList stationGridTitles() const;
    // 20261109 ZJH G1：某个控件的骨架预览此刻画的格子（骨架部件坐标、与它的 paintEvent 同一份算法）；不是工位画面 / 图像显示骨架、没有这个编号 = 空（用例核）
    QVector<UiGridCell> skeletonCells(const QString& strWidgetId) const;
    // 20261019 ZJH 会话变了（任何一步之后）：对齐预览部件（新增的建、删掉的拆、留下的按属性重配与重摆）、重画选择层
    void syncFromSession();

    // ---- 坐标换算（设计像素 ⇄ 本部件像素）；用例与设计页都用 ----
    double scale() const { return m_dScale; }
    // 20261019 ZJH Q14g（R8）：缩放档位——假 = 适应窗口（只缩不放）；真 = 100%（设计像素 1:1，本部件按工作区撑大、放不下由外面的滚动区出滚动条）
    void setActualSize(bool bActual);
    bool actualSize() const { return m_bActualSize; }  // 20261031 ZJH 真为百分之百档，假为适应窗口档
    QRect toScreen(const QRect& rcDesign) const;   // 20261019 ZJH 设计矩形 → 本部件像素（按边映射）
    QPoint toDesign(const QPoint& ptScreen) const;   // 20261019 ZJH 本部件像素 → 设计坐标
    QRect workspaceRect() const;   // 20261019 ZJH 工作区在本部件里的矩形
    QRectF backgroundImageRect() const;   // 20261019 ZJH Q14e 变异 V01：背景图此刻画在哪（按原尺寸贴在偏移处 × 缩放；没读到图是空——图在画的时候读）

    // 20261019 ZJH 编号 → 预览部件（用例核预览的几何与种类）
    QWidget* previewOf(const QString& strWidgetId) const { return m_mapPreviews.value(strWidgetId); }
    // 20261019 ZJH 右键菜单（不 exec：用例看动作可不可点，真右键时 exec）
    QMenu* buildContextMenu(QWidget* pParent);
    // 20261110 ZJH S1：此刻画着的贴边参考线（设计坐标；拖动 / 改大小 / 从控件库拖进来时贴上了才有，松手即清；用例核）
    const QVector<UiSnapGuide>& snapGuides() const { return m_vecGuides; }

signals:
    void changed();                            // 20261019 ZJH 会话被本部件改过（设计页据此刷属性面板、排存盘）
    void selectionChanged();                   // 20261019 ZJH 只改了选中
    void statusMessage(const QString& strText);   // 20261019 ZJH 被拒原因等，设计页放进状态行
    void copied();                                // 20261019 ZJH 复制成了（设计页让「粘贴」可点，评审 A-3）
    void zoomChanged(bool bActual);               // 20261019 ZJH Q14g：缩放档位换了（Ctrl+0 / setActualSize；设计页让「100%」按钮跟上）

protected:
    bool event(QEvent* pEvent) override;              // 20261019 ZJH 接住快捷键覆盖（方向键 / Del 等先给本部件）
    void paintEvent(QPaintEvent* pEvent) override;    // 20261019 ZJH 底色 + 工作区 + 网格
    void resizeEvent(QResizeEvent* pEvent) override;  // 20261019 ZJH 重算缩放、重摆预览
    void mousePressEvent(QMouseEvent* pEvent) override;   // 20261019 ZJH 按下：抓手柄 / 点选 / 开始拉框
    void mouseMoveEvent(QMouseEvent* pEvent) override;   // 20261019 ZJH 移动：悬停换光标；拖动中只动预览
    void mouseReleaseEvent(QMouseEvent* pEvent) override;   // 20261019 ZJH 松手：一次交会话
    void contextMenuEvent(QContextMenuEvent* pEvent) override;   // 20261019 ZJH 右键菜单
    void keyPressEvent(QKeyEvent* pEvent) override;   // 20261019 ZJH 方向键 / Del / 编辑快捷键
    void dragEnterEvent(QDragEnterEvent* pEvent) override;   // 20261019 ZJH 控件库拖进来：认种类 MIME
    void dragMoveEvent(QDragMoveEvent* pEvent) override;   // 20261019 ZJH 拖动中：预示落点
    void dragLeaveEvent(QDragLeaveEvent* pEvent) override;   // 20261019 ZJH 拖出去：不再预示
    void dropEvent(QDropEvent* pEvent) override;   // 20261019 ZJH 落下：插入

private:
    friend class UiSelectionLayer;   // 20261019 ZJH 选择层要读拖动中的状态
    enum class Drag { None, Move, Resize, Band };   // 20261019 ZJH 正在做的拖动

    void recomputeScale();                 // 20261019 ZJH 按本部件尺寸与工作区尺寸重算缩放与原点
    void syncMinimumForZoom();             // 20261019 ZJH Q14g：100% 时下限 = 工作区 + 留白（滚动区据此出滚动条）；适应窗口时回到很小的下限
    void placePreviews();                  // 20261019 ZJH 按会话里的设计矩形摆预览部件、按先后叠放
    void applyLiveRects(const QHash<QString, QRect>& mapRects);   // 20261019 ZJH 拖动中：只动预览部件（不进会话）
    bool handleKey(QKeyEvent* pEvent);     // 20261019 ZJH 快捷键与方向键；处理了返回真
    void emitEdited(bool bChanged, const QString& strWhyNot = QString());   // 20261019 ZJH 改成了发 changed、没改成说原因
    int  gridForDrag() const;              // 20261019 ZJH 拖动时吸的网格（吸附关着 = 0）
    // 20261110 ZJH S1：这一下拖动的贴边阈值（设计像素）——按住 Alt 返回 0（临时不贴边），否则 uiSnapThreshold(此刻的缩放)
    int  snapThresholdFor(Qt::KeyboardModifiers eMods) const;
    // 20261110 ZJH S1：当前视图里不在 lstMoving 里的控件的矩形（贴边的参照物：正在挪的那一群自己不算）
    QVector<QRect> otherRects(const QStringList& lstMoving) const;
    // 20261110 ZJH S1：从控件库拖到 ptScreen 落下后的设计矩形（缺省尺寸；贴边优先于网格；夹进工作区）。预示与真落下用同一份，顺带更新参考线
    QRect dropRectFor(const QString& strKind, const QPoint& ptScreen, Qt::KeyboardModifiers eMods);

    UiEditSession*            m_pSession = nullptr;   // 20261019 ZJH 编辑会话（不持有，设计页持有）
    QStringList               m_lstStations;   // 20261019 ZJH 方案里的本机工位
    QStringList               m_lstGridTitles;   // 20261109 ZJH G1：生产网格每一格的标题（空 = 没给，骨架退回工位名）
    QString                   m_strBgPath;     // 20261019 ZJH Q14e：读进来的背景图路径（同一个不重读）
    QPixmap                   m_pixBg;         // 20261019 ZJH Q14e：背景图
    double                    m_dScale = 1.0;   // 20261019 ZJH 设计像素 → 本部件像素
    bool                      m_bActualSize = false;   // 20261019 ZJH Q14g：100% 档位（缺省适应窗口；不存盘）
    QPoint                    m_ptOrigin;       // 20261019 ZJH 工作区左上角在本部件里的位置
    QHash<QString, QWidget*>  m_mapPreviews;    // 20261019 ZJH 编号 → 预览部件
    QHash<QString, QString>   m_mapPreviewKey;  // 20261019 ZJH 编号 → 建它时的种类（种类变了要重建）
    QWidget*                  m_pLayer = nullptr;   // 20261019 ZJH 选择层（最上面，只画）
    // ---- 拖动中的状态 ----
    Drag                      m_eDrag = Drag::None;
    UiHandle                  m_eHandle = UiHandle::None;   // 20261019 ZJH 正在拖的手柄
    QPoint                    m_ptPress;        // 20261019 ZJH 按下点（本部件像素）
    bool                      m_bDragStarted = false;   // 20261019 ZJH 超过拖动距离才算拖（点一下不挪）
    QString                   m_strPressHit;    // 20261019 ZJH 按下时命中的控件（松手没拖过时改成只选它）
    QString                   m_strGrab;        // 20261019 ZJH 整群拖时抓的那个（吸网格以它为准）
    QHash<QString, QRect>     m_mapStart;       // 20261019 ZJH 拖动开始时各选中控件的设计矩形
    QHash<QString, QRect>     m_mapLive;        // 20261019 ZJH 拖动中的设计矩形（松手时交会话）
    QRect                     m_rcBand;         // 20261019 ZJH 拉框（本部件像素）
    QRect                     m_rcDrop;         // 20261019 ZJH 拖放落点预示（本部件像素；空 = 没有）
    QVector<UiSnapGuide>      m_vecGuides;      // 20261110 ZJH S1：此刻的贴边参考线（设计坐标；选择层画，松手 / 拖出去清）
    QPointer<QMenu>           m_pMenu;          // 20261019 ZJH 最近建的右键菜单（会话换了就关掉它：菜单开着时闲置降权 / 换型会关会话，评审 A-I1）
};

}
