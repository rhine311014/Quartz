#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T4 工具流程面板（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §2）：
// 照 MERLIC 的工具流程——顶上页签「工具流程 |（图像源，T6 加）」与右上放大镜搜索；中间按连接自动排布的方框与系统画的直角箭头
// （数据实线、触发灰虚线、条件门橙虚线；选中工具的入线出线变蓝；本轮没执行的打斜纹；右下角状态角标）；底下缩放条、「100%」读数、「1:1」。
// 只读视图：用户不摆位置、不拉线。所有写动作只发信号，由编辑器（FlowEditController）经现有守卫执行；排布与连线全来自 ToolFlowGeometry 的纯函数
// 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：顶上改成「工具流程」标题条，右侧「列表 / 画布」两段 + 放大镜；
// 列表 = 宿主交进来的流程清单（setListView，宿主接管时缺省看它），画布 = 上面说的方框图；页签条只在多于一页时露
// ============================================================================
#include "DisplayPack.h"        // vision::NodeBrief
#include "Flow.h"
#include "ToolFlowGeometry.h"   // 排布、连线、分类、搜索、斜纹

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>

class QButtonGroup;  // 20261104 ZJH S2 前向声明：「列表 / 画布」两段互斥
class QLabel;  // 20261031 ZJH 前向声明：标签
class QLineEdit;  // 20261031 ZJH 前向声明：搜索框
class QPushButton;   // 20261104 ZJH S2 前向声明：「列表 / 画布」两段
class QScrollArea;  // 20261031 ZJH 前向声明：工具流程的滚动区
class QSlider;      // 20261031 ZJH 前向声明：缩放滑块
class QStackedWidget;  // 20261031 ZJH 前向声明：页签内容栈
class QTabBar;         // 20261031 ZJH 前向声明：顶上页签条
class QToolButton;     // 20261031 ZJH 前向声明：放大镜与「1:1」这类工具按钮

namespace quartz::vision {
class ToolRegistry;    // 20261031 ZJH 前向声明：算子注册表
}

namespace quartz::ui {

class ToolFlowCanvas;   // 内部画布（只在 .cpp 里定义）
class RegionHeader;     // 20261104 ZJH S2：顶上的「工具流程」标题条

// 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：工具流程区的两种看法——
// 列表 = 宿主交进来的流程清单（一行一个工具）；画布 = 本区自己的方框图（照连线自动排布）。只是看法：不进撤销栈、不落盘
enum class ToolFlowMode { List, Canvas };

// 20261031 ZJH 工具流程面板：只读视图，写动作一律发信号交给编辑器
class ToolFlowView : public QWidget {
    Q_OBJECT
public:
    explicit ToolFlowView(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建页签、搜索条、画布与缩放条

    void setRegistry(const vision::ToolRegistry* pRegistry);                    // 注册表（连线分类、插入菜单只列装了的工具）
    void setFlow(const vision::Flow& flow);                                     // 换流程（每次都重排：便宜）
    void setBriefs(const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun);  // 上次的结果（状态角标、斜纹）；bHaveRun 假 = 还没跑过
    void setRunFooter(const QString& strText, const QColor& color);              // 20261021 ZJH Q17 评审 B-F9：底部那句本地试跑合计（空 = 收掉）
    // 20261026 ZJH P2-c2：多相机工位里各工具读哪台相机（节点 → 相机；空表 = 单相机工位不写）——框上第二行写「读 CamB」
    void setNodeCameras(const QHash<QString, QString>& mapNodeCam);
    QString cameraNote(const QString& strNode) const;   // 20261026 ZJH 框上那句（没有 = 空；群组框不写；用例看）
    // 20261026 ZJH P2-d2：这一轮这个工具没成的原因（框上第二行最前、红字：没找到边 / 没套住…）——算子写的那句的第一行；没跑过 / 成了 / 没写原因 = 空；群组框不写
    QString failNote(const QString& strNode) const;
    QString runFooterText() const;                                              // 20261021 ZJH 用例看
    // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」）：整页右栏「最近一次」与流程框上的状态 / 耗时同一份数据——
    // 宿主读这三样，runStateChanged 一响就重排
    const vision::Flow& flow() const { return m_flow; }                         // 20261103 ZJH 此刻画着的流程（有效值：草稿拓扑 + 方案参数）
    QVector<vision::NodeBrief> briefs() const { return m_vecBriefs; }           // 20261103 ZJH 上次的结果（setBriefs 给的原样，按拓扑序）
    bool haveRun() const { return m_bHaveRun; }                                 // 20261103 ZJH 跑过没有
    void setSelectedNode(const QString& strNode);                               // 程序化选中（不回发 nodeClicked）
    void setNodeLockFn(std::function<QString(const QString& strNode)> fn);      // 锁着的工具：菜单里删除 / 改名 / 停用灰掉
    void setGroupCheckFn(std::function<QString(const QStringList& lstNodes)> fn);   // 20261011 ZJH Q2d-T10：能不能组（空 = 能；否则原因）——右键「组合」灰掉并说原因
    void addPage(QWidget* pPage, const QString& strTitle);                      // 顶上加一个页签（配方参数和结果、上下限；20261103 ZJH S1a：图像源页挪进整页右栏，不再是页签；20261103 ZJH S1b：那两页也进了步骤页，眼下没有调用方，留着给以后的页）
    void setPageTitle(QWidget* pPage, const QString& strTitle);                 // 20261021 ZJH Q17-P3：改某页的页签字（图像源 → 图像源 · 图集）
    QStringList pageTitles() const;                                             // 20261021 ZJH Q17-P3：页签字（顺序；用例看）
    bool showPage(QWidget* pPage);                                              // 20261021 ZJH Q17-P3：切到这一页（没有这页 = 假）
    bool tabsShown() const;                                                     // 20261104 ZJH S2：页签条露没露（只剩「工具流程」一页时藏，标题条已经写了它）
    RegionHeader* regionHeader() const { return m_pHeader; }                    // 20261104 ZJH S2：顶上的「工具流程」标题条（挂「列表 / 画布」与搜索；用例看）
    // ---- 20261104 ZJH S2：「列表 / 画布」----
    // 宿主交进来的清单（编辑器的流程清单；空 = 收回：从本区摘下、不删、退回画布，调用方自己再摆）。交了才露两段切换
    void setListView(QWidget* pList);
    QWidget* listView() const { return m_pListView; }                           // 20261104 ZJH 交进来的清单（没有 = 空）
    void setFlowMode(ToolFlowMode eMode);                                       // 20261104 ZJH 切看法（没有清单时只认画布；与点那一段同一条路）
    ToolFlowMode flowMode() const { return m_eFlowMode; }                        // 20261104 ZJH 此刻的看法
    QPushButton* flowModeButton(ToolFlowMode eMode) const;                      // 20261104 ZJH 用例：标题条上那一段（与人点同一颗）
    // 20261104 ZJH 清单里点了一行 = 在工具流程上点它：方框跟着高亮、发 nodeClicked（点的就是已选中的那个时编辑器没有选中信号，宿主靠它换回工作区）
    void clickFromList(const QString& strNode);

    // ---- 20261011 ZJH 用例（与用户操作同一条路）----
    QStringList shownNodes() const;              // 画着的工具（排布顺序）
    QString selectedNode() const { return m_strSelected; }  // 20261031 ZJH 用例：当前选中的工具（没有 = 空）
    QRectF boxOf(const QString& strNode) const;  // 某工具的方框（场景坐标，100% 缩放）
    bool notExecuted(const QString& strNode) const;   // 这个工具画了斜纹没有
    QString timeText(const QString& strNode) const;   // 20261021 ZJH Q17-P2：框上写的本轮耗时（没跑 / 跳过 / 群组 = 空）
    bool exposeMarked(const QString& strShown) const;   // 20261015 ZJH Q13c-T3：这个方框带不带开放标记（开放了参数 / 结果；群组 = 有成员开放了）
    bool hasEdge(const QString& strFrom, const QString& strTo) const;   // 20261011 ZJH Q2b 评审：画着这条线没有
    int edgeKindOf(const QString& strFrom, const QString& strTo) const;   // 20261011 ZJH Q2d：画着的这条线是哪种（ToolEdgeKind 的值；没画 = -1）
    // 20261011 ZJH Q2d-T8：本工位被别的工位的「触发工位」触发（工位, 节点），顶上一行写出来、点了切过去
    void setIncomingTriggers(const QVector<QPair<QString, QString>>& vecFrom);
    QString incomingTriggerText() const;              // 顶上那行的字（没有 = 空）
    bool activateIncomingTrigger(int nIndex);         // 点第 nIndex 个来源（用例口，与点链接同一条路）
    bool clickNode(const QString& strNode);      // 点一个工具（不在 = 假）
    // 20261011 ZJH Q2d-T10：群组（用例口，与 Ctrl+点 / Ctrl+G / Ctrl+U 同一条路）
    bool ctrlClickNode(const QString& strNode);   // Ctrl+点：加进 / 移出多选
    QStringList multiSelection() const;           // 多选的工具（没有多选 = 空）
    bool groupSelection();                        // Ctrl+G：多选的组成一个群组（不能组 = 假）
    bool ungroupSelected();                       // Ctrl+U：选中的群组拆开（选中的不是群组 = 假）
    bool isGroup(const QString& strName) const;   // 这个方框是不是群组
    QString groupRefusal() const;                 // 当前多选为什么不能组（能组 = 空；与右键菜单灰掉时的原因同一句）
    bool deleteSelection();                       // 20261011 ZJH Q2d 评审 B-I3：Del（多选着 = 全删；否则删单选的）
    bool doubleClickNode(const QString& strNode);   // 20261011 ZJH Q2c-T10 双击一个工具（同鼠标：先选中再发双击；不在 = 假）
    void dropTool(const QString& strType, const QString& strAnchor);   // 从工具库拖来落在 strAnchor 上（空 = 空白处）
    // 20261029 ZJH P3 终审修 F2（用户 10-29「新加工具只能在末尾，不能在中插入」）：拖放落点（场景坐标，100% 缩放）→ 插到哪个工具下面。
    // 落在工具上 = 它；落在两个工具之间的空隙 = 上面那个（MERLIC 那样插在两者之间）；上方没有工具的空白（最上面、旁边）= 空（插到最后）
    QString insertAnchorAt(const QPointF& ptScene) const;
    void dropToolAt(const QString& strType, const QPointF& ptScene);   // 20261029 ZJH 用例口：与松手落下同一条路（场景坐标）
    QString dropIndicatorAnchor() const { return m_strDropAnchor; }   // 20261029 ZJH 用例：拖动中插入线画在哪个方框下面（空 = 没在拖）
    bool search(const QString& strQuery);        // 搜索（展开搜索条、填词）；有命中选中第一个
    bool searchStep(int nDelta);                 // ↑ / ↓：上一个 / 下一个命中（循环）
    QString searchCountText() const;             // 「n/m」计数
    double zoom() const { return m_dZoom; }      // 20261031 ZJH 当前缩放（1.0 = 100%）
    void setZoom(double dZoom);                  // 缩放（钳到 50%–200%）
    void resetZoom();                            // 「1:1」

signals:
    void pageShown(QWidget* pPage);                                                                  // 20261021 ZJH Q17 评审 A-2：切到了这一页（宿主挂的页露出来时重建内容）
    void runStateChanged();                                                                          // 20261103 ZJH S1a：流程换了（真重排那一次）或上次的结果换了（宿主的「最近一次」跟着重排）
    void nodeClicked(const QString& strNode);                                                        // 用户点了一个工具（空 = 点了空白）
    void nodeDoubleClicked(const QString& strNode);                                                  // 20261011 ZJH Q2c-T10 用户双击了一个工具（编辑器按卡片双击处理）
    void insertRequested(const QString& strType, const QString& strDisplay, const QString& strAnchor);   // 右键插入 / 拖放：插到 strAnchor 下方（空 = 最后）；20261029 ZJH P3 终审修 F2 起接进链里
    void insertBranchRequested(const QString& strType, const QString& strDisplay, const QString& strAnchor);   // 20261029 ZJH 右键「插入并列分支」：从 strAnchor 再拉一支（不接管它原来的后继）
    void renameRequested(const QString& strNode);                                                    // F2 / 右键「重命名」
    void deleteRequested(const QString& strNode);                                                    // Del / 右键「删除」
    void enableRequested(const QString& strNode, bool bEnabled);                                     // 右键「停用 / 启用」
    void moveRequested(const QString& strNode, bool bUp);                                            // 右键「上移 / 下移」
    void runToRequested(const QString& strNode);                                                     // 右键「运行到此」
    void runOnlyRequested(const QString& strNode);                                                   // 右键「只跑这一个」
    void undoRedoRequested(bool bUndo);                                                              // Ctrl+Z / Ctrl+Y（画布藏着，快捷键挂这里）
    void incomingTriggerActivated(const QString& strStation, const QString& strNode);               // 20261011 ZJH Q2d-T8：点了顶上「由…触发」的某个来源
    void groupRequested(const QStringList& lstNodes);                                                // 20261011 ZJH Q2d-T10：Ctrl+G / 右键「组合」（多选的工具）
    void ungroupRequested(const QString& strGroup);                                                  // 20261011 ZJH Q2d-T10：Ctrl+U / 右键「取消组合」
    void deleteManyRequested(const QStringList& lstNodes);                                           // 20261011 ZJH Q2d 评审 B-I3：多选着按 Del / 右键「删除选中的」
    void flowModeChanged(ToolFlowMode eMode);                                                        // 20261104 ZJH P2b：此刻露着的看法变了（列表 / 画布；没交清单时一直是画布）——宿主让工具页的连接部件跟着露 / 藏

private:
    friend class ToolFlowCanvas;                       // 20261031 ZJH 内部画布要读排布与状态，开放私有成员给它
    void relayout();                                   // 重算排布、连线、外接矩形，画布改尺寸并重画
    void applyZoom();                                  // 缩放变了：画布改尺寸、读数跟上
    void openFindBar(bool bOpen);                      // 展开 / 收起搜索条
    void runSearch();                                  // 按搜索框的词重算命中并选第一个
    void refreshHits();                                // 20261011 ZJH Q2b 评审 C1：流程变了只重算命中、按名字保住当前下标；不选中、不发信号
    void selectHit();                                  // 选中当前命中并滚到可见
    void ensureVisible(const QString& strNode);        // 把某工具滚到可见
    QString nodeAt(const QPointF& ptWidget) const;     // 画布坐标下的工具（没有 = 空）
    void showContextMenu(const QString& strNode, const QPoint& ptGlobal);   // 右键菜单
    QString lockOf(const QString& strNode) const { return m_fnLock ? m_fnLock(strNode) : QString(); }                    // 20261031 ZJH 这个工具锁着的原因（空 = 没锁）
    // ---- 20261011 ZJH Q2d-T10：群组 ----
    QString shownNameOf(const QString& strNode) const { return m_collapsed.mapMemberToGroup.value(strNode, strNode); }   // 收在群组里的成员 = 它的群组框
    QStringList membersOf(const QString& strGroup) const { return m_collapsed.mapGroupMembers.value(strGroup); }       // 群组的成员（不是群组 = 空）
    QString anchorOf(const QString& strShown) const;     // 插入 / 拖放的锚点：群组 = 它最下游的成员（插在群组之后，群组照样凸）
    bool isHighlighted(const QString& strShown) const;   // 画成选中的：多选着按多选，否则按单选
    void toggleMulti(const QString& strShown);           // Ctrl+点：加进 / 移出多选（第一次把单选的那个也带进来）
    bool shownNotExecuted(const QString& strShown) const;   // 斜纹：群组要全部成员都没执行
    QStringList searchHits() const;                      // 搜索命中（成员命中算它的群组；按画着的顺序）
    bool groupExists(const QString& strGroup) const;     // 20261011 ZJH Q2d 评审 B-I1：这个群组还在（收起的或收不起来的）

    const vision::ToolRegistry* m_pRegistry = nullptr;      // 注册表（不拥有）
    vision::Flow m_flow;                                    // 流程（原样；画的是收起群组之后的 m_collapsed.flow）
    CollapsedFlow m_collapsed;                              // 20261011 ZJH Q2d-T10：群组收成一个点之后的流程（排布、连线、命中都按它）
    QStringList m_lstMulti;                                 // 20261011 ZJH Q2d-T10：多选（Ctrl+点；空 = 没有多选）
    std::function<QString(const QStringList&)> m_fnGroupCheck;   // 20261011 ZJH Q2d-T10：能不能组（空 = 能）
    ToolFlowLayout m_layout;                                // 排布
    QVector<RoutedEdge> m_vecEdges;                         // 连线
    QRectF m_rcBounds;                                      // 外接矩形（场景坐标）
    ToolFlowMetrics m_metrics;                              // 尺寸
    QHash<QString, vision::NodeBrief> m_mapBriefs;          // 上次的结果（按节点名）
    QVector<vision::NodeBrief> m_vecBriefs;                 // 20261103 ZJH S1a：上次的结果原样（按拓扑序；宿主的「最近一次」读它）
    QHash<QString, QString> m_mapNodeCam;                   // 20261026 ZJH P2-c2：节点 → 读哪台相机（多相机工位才有）
    bool m_bHaveRun = false;                                // 跑过没有
    QString m_strSelected;                                  // 选中的工具
    std::function<QString(const QString&)> m_fnLock;        // 锁的原因（空 = 没锁）
    double m_dZoom = 1.0;                                   // 缩放
    QStringList m_lstHits;                                  // 搜索命中
    int m_nHit = -1;                                        // 当前命中下标
    QString m_strDropAnchor;                                // 20261029 ZJH P3 终审修 F2：拖动中插入线画在哪个方框下面（空 = 没在拖）
    QPointF sceneOf(const QPointF& ptWidget) const;         // 20261029 ZJH 画布坐标 → 场景坐标（nodeAt / 拖放共用）

    QVector<QPair<QString, QString>> m_vecIncoming;   // 20261011 ZJH Q2d-T8：触发本工位的（工位, 节点）
    QLabel* m_pIncoming = nullptr;                    // 20261011 ZJH Q2d-T8：顶上「由…触发」那行（没有来源时藏起来）
    void applyFlowMode();                  // 20261104 ZJH S2：按看法切内容、两段按下态、缩放控件露藏
    void refreshTabsShown();               // 20261104 ZJH S2：页签条只在多于一页时露
    RegionHeader* m_pHeader = nullptr;     // 20261104 ZJH S2：顶上「工具流程」标题条（原来顶上一行是页签条）
    QWidget* m_pModeSeg = nullptr;         // 20261104 ZJH S2：「列表 / 画布」两段的小容器（交了清单才露）
    QPushButton* m_pBtnList = nullptr;     // 20261104 ZJH S2：「列表」段
    QPushButton* m_pBtnCanvas = nullptr;   // 20261104 ZJH S2：「画布」段
    QButtonGroup* m_pModeGroup = nullptr;  // 20261104 ZJH S2：两段互斥
    QStackedWidget* m_pFlowStack = nullptr;   // 20261104 ZJH S2：「工具流程」页里的两种看法（0 画布滚动区、1 清单）
    QWidget* m_pListView = nullptr;        // 20261104 ZJH S2：宿主交进来的清单（不拥有：收回时摘下交还）
    ToolFlowMode m_eFlowMode = ToolFlowMode::Canvas;   // 20261104 ZJH S2：此刻的看法（没有清单只有画布）
    ToolFlowMode m_eShownMode = ToolFlowMode::Canvas;  // 20261104 ZJH P2b：上一次摆出来的看法（变了才发 flowModeChanged）
    QWidget* m_pZoomCtl = nullptr;         // 20261104 ZJH S2：缩放条里的缩放控件（「缩放」、滑块、读数、1:1；列表看法下藏，试跑合计照旧露）
    QTabBar* m_pTabs = nullptr;            // 顶上页签
    QToolButton* m_pBtnFind = nullptr;     // 右上放大镜
    QWidget* m_pFindBar = nullptr;         // 搜索条（↑ ↓ 输入框 n/m ×）
    QLineEdit* m_pFindEdit = nullptr;      // 搜索框
    QLabel* m_pFindCount = nullptr;        // 「n/m」
    QStackedWidget* m_pStack = nullptr;    // 页签内容
    QScrollArea* m_pScroll = nullptr;      // 工具流程的滚动区
    ToolFlowCanvas* m_pCanvas = nullptr;   // 工具流程画布
    QWidget* m_pZoomBar = nullptr;         // 缩放条（只在工具流程页露出）
    QSlider* m_pZoomSlider = nullptr;      // 缩放滑块（50–200）
    QLabel* m_pZoomLabel = nullptr;        // 「100%」
    QLabel* m_pRunFooter = nullptr;        // 20261021 ZJH Q17 评审 B-F9：本地试跑合计（缩放条左边；原来写在不上屏的流程清单底部）
};

}  // namespace quartz::ui
