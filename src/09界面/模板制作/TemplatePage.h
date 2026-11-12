#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T9：模板制作页（调机态「工作台 | 模板制作」的第二页；设计 §7，照原型第 7 版 pane-tpl 三栏）。
//   左：按工位分组的模板清单（右侧状态字）+ 新增 / 删除模板；
//   中：工具「模型框 | 掩模 | 原点」、图像来源、训练 / 放弃改动 / 停止；自己的一份预览条（不与编辑器那份共用、不换父）；状态行与回测进度；
//   右：标题与状态、用在 / 掩模 / 原点、查找期参数（改了就生效）、最近一次回测、版本（撤回到这一版）、训练集的专用按钮。
//   20261104 ZJH P3b：右栏键值 / 查找期 / 建模参数同一张三列网格（名称定宽不折行、值、「自动」勾一列）；工作台上就地做时图上工具收成「画模板」卡，
//   右栏整个交给整页右栏（运行画面摆在网格右 3 列；中间 6 列只剩画模板卡、图像来源、图、效果条）。
// 决策全在 TemplatePageController；本类只摆、只转发。掩模会话照节点设置那一套（新图形 → 加入 / 擦除 → 完成），完成时只进草稿。
// ============================================================================
#include "CavityPage.h"               // 20261111 ZJH S2：穴位部件（QPointer<CavityPage> 成员要完整类型；节点设置/CavityPage.h）
#include "MaskPaint.h"                // 20261104 ZJH P5-6 掩模三色涂抹（MaskColor / MaskLayers / MaskClip）
#include "RegionEditSession.h"        // 掩模会话（纯状态机）
#include "StandardShape.h"            // 20261111 ZJH S3：StandardShapeSpec（标准形状取参数的注入口；节点设置/StandardShape.h）
#include "TemplateExtrasPanel.h"       // 20261111 ZJH S3：右栏「更多」区部件（QPointer 成员要完整类型）
#include "TemplatePageController.h"   // TplTool / TplImageSource
#include "TouchSample.h"              // 20261021 ZJH Q16b-P3：匹配的模型框取样建议

#include <QHash>
#include <QPointer>
#include <functional>   // 20261106 ZJH 现场简化 P1a：工作台工位的查询函数
#include <QString>
#include <QVector>   // 20261104 ZJH P3b：建模参数一行摆进去的部件（「高级」开合）
#include <QWidget>

class QButtonGroup;  // 20261031 ZJH 前置声明：工具按钮组（几种图上工具互斥）
class QComboBox;     // 20261102 ZJH 前置声明：图像来源下拉、枚举参数编辑器
class QCheckBox;     // 20261111 ZJH S3 修 前置声明：多模板那一份的启用勾
class QFrame;        // 20261104 ZJH P3b 前置声明：「画模板」卡
class QGridLayout;   // 20261026 ZJH P2-t1：建模参数网格
class QHBoxLayout;   // 20261103 ZJH U4：增删模板那一行（就地做时挪到页顶）
class QLabel;        // 20261031 ZJH 前置声明：状态行、提示、右栏标题
class QLineEdit;     // 20261111 ZJH S3 修 前置声明：多模板那一份的名字框
class QProgressBar;  // 20261031 ZJH 前置声明：回测进度条
class QPushButton;   // 20261031 ZJH 前置声明：各按钮
class QScrollArea;   // 20261031 ZJH 前置声明：右栏滚动区
class QShortcut;     // 20261031 ZJH 前置声明：取样时的 Esc 快捷键
class QSpinBox;      // 20261104 ZJH P5-6 前置声明：掩模笔宽
class QTreeWidget;   // 20261031 ZJH 前置声明：左栏模板清单
class QTreeWidgetItem;  // 20261031 ZJH 前置声明：清单里的一行
class QVBoxLayout;      // 20261031 ZJH 前置声明：竖排布局

namespace quartz::ui {

class ElidedChip;          // 20261031 ZJH 前置声明：会省略的文字条（图的来历、精简态标题）
class PreviewStrip;        // 20261031 ZJH 前置声明：中栏自己的预览条（内含 HALCON 视图）
class TemplateEffectBar;   // 20261026 ZJH P2-t2

// 20261031 ZJH 模板制作页部件：三栏只摆控件、只转发，决策都交给 TemplatePageController
class TemplatePage : public QWidget {
    Q_OBJECT
public:
    explicit TemplatePage(TemplatePageController* pCtl, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建三栏、连控制器信号（控制器由宿主持有）
    ~TemplatePage() override;  // 20261031 ZJH 析构：控件都挂在本页下，随父子关系回收

    TemplatePageController* controller() const { return m_pCtl; }                     // 20261031 ZJH 取控制器（已被销毁时为空）
    void activate();   // 页面露面：重列清单；没选中就选第一条
    // 20261011 ZJH 统一入口（工作台的「训练 / 编辑掩模」、没建模卡片双击）：选中这个节点的条目（多模板选平键那份），按下对应工具
    bool focusEntry(const QString& strStation, const QString& strNode, TplTool eTool);
    // 20261011 ZJH Q3-T6 现场改模板（设计 §2.3）：生产精简态——清单只列这个工位、工具只留模型框、图像固定当前帧、训练叫「用当前帧重训」、页顶「收起」。
    // 关掉回到调机态那一页的样子（过滤清掉）
    void setProductionMode(bool bOn, const QString& strStation);
    bool productionMode() const { return m_bProduction; }  // 20261031 ZJH 此刻是不是生产精简态（现场改模板）
    QPushButton* collapseButton() const { return m_pBtnCollapse; }  // 20261031 ZJH 「收起」按钮（用例点它）
    bool toolButtonShown(TplTool eTool) const;   // 20261011 ZJH 用例读：这颗工具按钮露没露
    // 20261103 ZJH U4（11-02 裁定「模板就地」；用户 11-03「做粗定位模板要跳转模板制作界面，卡尺不用，应该统一」）：
    // 工作台上就地做——藏左栏清单（工具流程就在左边）；页顶一行：「模板 · 工具」、这个工具挂了几份时的下拉、增删模板、「工具面板」；
    // 选中时先看工位钉住的调机图。关掉回到整页的样子
    void setEmbedded(bool bOn);
    // 20261106 ZJH 现场简化 P1a：宿主给一个「工作台上此刻选的是哪个工位」的查询（就地做时是编辑区的工位，其余交空）。
    // 点「训练」时选中条目不在这个工位上就拒训并说原因——换了工位模板页没跟上时，不至于把上一个工位的模板改掉
    // 20261111 ZJH S3 修（评审 I9）：闸下沉到控制器的训练入口（页面的训练按钮、标准形状、装包自动训练统一走），这里只转交
    void setContextStationFn(std::function<QString()> fn) { if (m_pCtl) m_pCtl->setContextStationFn(std::move(fn)); }
    QString hintShown() const;   // 20261106 ZJH 用例读：提示行此刻的字
    // 20261106 ZJH 现场简化 P3：按位置切换（位置条 + 训好跳下一个）开不开。六步页从卡片打开时关（卡片本身就是位置导航，跳了卡还框着原来那张）
    void setPositionNavEnabled(bool bOn);
    bool embedded() const { return m_bEmbedded; }   // 20261103 ZJH 此刻是不是就地做
    // 20261103 ZJH 整页做（向导、工作台上就地不了的位置工位 Mark）时页顶的返回按钮：空 = 不露
    void setBackButton(const QString& strText);
    QPushButton* workspaceButton() const { return m_pBtnWorkspace; }   // 20261103 ZJH 用例点「工具面板」
    QPushButton* backButton() const { return m_pBtnBack; }             // 20261103 ZJH 用例点返回
    QComboBox* entryCombo() const { return m_pEntryCombo; }            // 20261103 ZJH 用例读：这个工具的几份模板
    bool listShown() const;   // 20261103 ZJH 用例读：左栏清单露没露（就地做时藏）
    // 20261104 ZJH P3b（设计 §4 P3「模板」：右栏放宽到 3 列；原型 paramsHtml 的 shape 分支在整页右栏）：本页右栏（标题、状态、键值、参数、建模参数、
    // 回测、版本——普通部件，不含 HALCON 窗口）交给宿主摆进整页右栏 / 收回。交出去：从本页滚动区里取出（父清空）、滚动区藏起，宿主随后
    // addWidget 换父、show；收回：放回本页滚动区、露出（宿主布局里那一项随换父自动摘掉）。就地做关掉（setEmbedded(false)）时自动收回
    void setSideHandedOut(bool bOut);
    bool sideHandedOut() const { return m_bSideOut; }        // 20261104 ZJH P3b：此刻交出去了没有
    QWidget* sidePanel() const { return m_pSideHost.data(); }   // 20261104 ZJH P3b：右栏内容的常驻容器（交出去的就是它；宿主先销毁时为空）
    // 20261104 ZJH P3b（设计 §4 P3「顶上一行工具按钮收成『画模板』卡」）：模型框 / 掩模 / 负区域 / 原点 / 擦边 + 重新框 / 取样都在这张卡里；
    // 就地做时露卡的标题与描边，整页 / 现场改模板照旧（「工具」字样 + 一排按钮）
    QFrame* drawCard() const { return m_pDrawCard; }
    QPushButton* toolButton(TplTool eTool) const;              // 20261104 ZJH P3b 用例：某个图上工具的按钮（没有 = 空）
    QPushButton* redrawButton() const { return m_pBtnRedraw; }   // 20261104 ZJH P3b 用例：「重新框」
    QComboBox* locatorRoiCombo() const { return m_pLocRoi; }    // 20261105 ZJH P6-2 用例：几何定位改哪个框
    CavityPage* cavityPage() const { return m_pCavityPage.data(); }    // 20261111 ZJH S2 用例：右栏的穴位部件（只三个匹配的条目露出）
    int levelView() const { return m_nLevelView; }                      // 20261111 ZJH S3 修 用例：此刻看的金字塔层（0 = 平常的画面）
    // 20261111 ZJH S3：「标准形状…」取参数的小对话框的注入口（用例交一个不弹框的取参函数；缺省 = 真弹 QDialog）。函数填好形状种类 / 尺寸 / 比例 / 极性，交回假 = 用户取消
    void setStandardShapeAsker(std::function<bool(StandardShapeSpec*)> fn) { m_fnAskShape = std::move(fn); }
    // 20261104 ZJH P3b：右栏此刻列着 / 管着的参数键（查找期、建模、框 / 掩模 / 负区域 / 原点 / 模板表）——交到整页右栏时宿主让参数面板别再列这些
    QStringList sideKeys() const;

    // ---- 测试口（界面子进程用例读）----
    QTreeWidget* listWidget() const { return m_pTree; }
    PreviewStrip* strip() const { return m_pStrip; }         // 20261031 ZJH 中栏预览条（用例读图上状态）
    QString statusShown() const;                     // 中栏状态行此刻的字
    QString imageShown() const;                      // 中栏「图：…」此刻的字（看的是哪张图）
    int versionRowCount() const { return m_nVersionRows; }   // 右栏版本行数
    QPushButton* trainButton() const { return m_pBtnTrain; }   // 20261031 ZJH 「训练」按钮（用例读字与可用性）
    QPushButton* discardButton() const { return m_pBtnDiscard; }  // 20261031 ZJH 「放弃改动」按钮
    QComboBox* sourceCombo() const { return m_pSource; }       // 20261031 ZJH 图像来源下拉
    QPushButton* openFileButton() const { return m_pBtnOpenFile; }    // 20261101 ZJH P1-2：「从文件打开…」
    QPushButton* prevImageButton() const { return m_pBtnPrevImage; }  // 20261101 ZJH P1-2：「上一张」
    QPushButton* nextImageButton() const { return m_pBtnNextImage; }  // 20261101 ZJH P1-2：「下一张」
    QPushButton* eraseButton() const { return m_pBtnErase; }   // 20261026 ZJH P2-t5
    TemplateEffectBar* effectBar() const { return m_pEffect; }   // 20261026 ZJH P2-t2：图下沿效果条（用例看结论）
    bool referenceContoursShown() const { return m_bRefContoursShown; }   // 20261026 ZJH P2-t2：此刻画着「没找到」的红色参考轮廓
    int  foundMarkCount() const { return m_nFoundMarks; }   // 20261111 ZJH 用例读：此刻图上补了几处「找到」的标记（查找个数 ≠ 1 时过门限的实例各一处）
    int  foundMarkCircleCount() const { return m_nFoundCircles; }   // 20261111 ZJH 用例读：「找到」标记里圆的个数（用户 11-11「外面这个圆」：只留文字，应为 0）
    QString sideTitle() const;                       // 右栏标题
    QWidget* liveEditor(const QString& strKey) const;   // 20261011 ZJH Q2c 评审 F2：右栏某个查找期参数的编辑器（没有空）
    QString sideText() const;                        // 20261011 ZJH Q2c 评审 F23：右栏全部文字（用例核键值）
    QPushButton* removeButton() const { return m_pBtnRemove; }   // 20261011 ZJH Q2c 评审 F22
    // 20261104 ZJH P5-6：在涂抹时颜色是「不关注但计分」= Clutter、其余 = Mask；没在涂 = None（原来是区域会话的种类）
    RegionEditSession::Kind regionSessionKind() const;
    QPushButton* touchButton() const { return m_pBtnTouch; }   // 20261021 ZJH Q16b-P3「取样」开关
    bool touchActive() const { return m_bTouch; }              // 20261021 ZJH 取样开着
    // 20261025 ZJH P2-b4b2：撤 / 重做那头（运行窗口）用——
    // 20261104 ZJH P5-6 改了口径：涂一笔就进草稿、记一步撤销（撤销栈管），页面手上只剩「没交出去的」——逐点画了一半的多边形、等落点的粘贴
    bool regionSessionActive() const { return m_bPainting; }   // 20261104 ZJH 掩模工具开着（在涂抹）
    bool regionSessionEmpty() const;    // 20261104 ZJH 在涂抹但手上没有没交出去的（此时撤销放行到撤销栈）
    bool undoStroke();                  // 20261104 ZJH 撤掉逐点画的多边形最后一个顶点 / 退出粘贴落点；没有交回假
    void closeRegionSessionForUndo();   // 20261025 ZJH 收掉一笔没画的会话（不提交；撤完 reapplyToolAfterUndo 按工具重开）
    void reapplyToolAfterUndo();        // 20261025 ZJH 撤 / 重做之后按当前工具重进图上编辑、重画叠加
    // 20261025 ZJH 点了「重新框」还没拖出来——退出画框态、手柄按草稿 / 线上那份重挂（真退了交回真；没在画 / 没有框交回假）
    bool cancelRoiDrawForUndo();

    // 20261104 ZJH P5-6（用户 11-04「掩膜功能不好用，搜索 visionpro 的掩膜功能和操作进行修改」）：照 VisionPro 掩模编辑器——
    // 颜色三选一（不关注红 / 不关注但计分黄 / 关注擦）、画法五选一（画笔 / 矩形 / 椭圆 / 多边形 / 选区），按住拖就涂、松手就进草稿（一步撤销、调机马上重训）
    enum class MaskMode { Brush, Rect, Ellipse, Polygon, Select };
    // ---- 20261104 ZJH P5-6 用例口子（与用户点同一条路）----
    bool setMaskColorUi(MaskColor eColor);   // 点调色板那一颗（涂抹条没露 / 那一颗灰着 = 假）
    bool setMaskModeUi(MaskMode eMode);      // 点画法那一颗
    bool setBrushSizeUi(int nPx);            // 改笔宽
    bool pressMaskFillAll();                 // 「全部设为当前颜色」
    bool pressMaskCopy();                    // 「复制」（没有选区 = 假）
    bool pressMaskCut();                     // 「剪切」
    bool pressMaskPaste();                   // 「粘贴」：进落点（没复制过 = 假）
    MaskColor maskColor() const { return m_eMaskColor; }       // 此刻的颜色
    MaskMode maskMode() const { return m_eMaskMode; }          // 此刻的画法
    bool maskBarShown() const;                                 // 涂抹条露着
    QString maskHint() const;                                  // 涂抹条上那一句
    bool maskLastShapeEditable() const { return m_bLastShape; }   // 最近一笔（矩形 / 椭圆 / 多边形）手柄挂着、可再调
    bool maskHasSelection() const { return m_bSelection; }     // 框了选区
    bool maskHasClip() const { return m_clip.bValid; }         // 复制过一块

signals:
    void pageMessage(const QString& strText, int nLevel);   // 提示（宿主转到底栏）
    void collapseRequested();   // 20261011 ZJH Q3-T6 精简态点了「收起」（宿主收回生产画面）
    void workspaceRequested();  // 20261103 ZJH U4 就地做时点了「工具面板」（宿主把那一格换回这个工具的工作区）
    void backRequested();       // 20261103 ZJH 整页做时点了返回（宿主回到来的那一页）
    void sideRebuilt();         // 20261104 ZJH P3b 右栏整份重建过（换了条目 / 结构变了；宿主据此重给参数面板跳过的键）
    // 20261106 ZJH 现场简化 P3：位置条上点了另一个位置 / 训练通过后跳到下一个没训好的——请宿主换过去（就地做时编辑区也要跟着换，
    // 宿主统一走打开模板页那条路；没接宿主时页面自己选中）
    void positionPicked(const QString& strStation, const QString& strNode);

protected:
    void hideEvent(QHideEvent* pEvent) override;   // 20261021 ZJH Q16b 评审 A-9 / B-6：离页收取样

private:
    void buildUi();              // 20261031 ZJH 建三栏控件与页内接线（控制器信号在构造函数里另接，构造时调一次）
    void rebuildList();          // 清单（按签名，不变不重建）
    void syncCenter();           // 中栏按钮与状态行
    void rebuildSide();          // 右栏（按签名，不变不重建）
    // 20261011 ZJH Q2c 评审 F2：清单与右栏推到下一轮重建（合并多次 changed），绝不在控件自己的信号里把它删掉；
    // 只是值变了不重建，原地把编辑器刷成新值（正在敲的那个不动）
    void scheduleRefresh();
    void syncLiveEditors();      // 20261031 ZJH 把右栏查找期参数编辑器原地刷成当前值
    void syncNumMatchesHint();   // 20261111 ZJH 「查找个数」下面那行提示（下游只量排第 1 的 + 「打开逐个检测」）按此刻的个数与逐个检测显隐
    // 20261026 ZJH P2-t1：右栏「建模参数」的一行（名称 | 值或自动值 | ☑自动）摆进网格第 nRow 行；bEditable = 能进草稿
    // 20261104 ZJH P3b：与键值、查找期参数同一张网格（名称一列定宽、「自动」一列对齐）；pvecAdded 非空时收下这一行摆进去的部件（「高级」开合用）
    void addModelRow(QGridLayout* pGrid, int nRow, const TplParamRow& row, bool bEditable, bool bBusy, QVector<QWidget*>* pvecAdded = nullptr);
    // 20261104 ZJH P3b：右栏网格第一列的参数名——定宽、不折行、放不下省略，悬停是全名（与整页右栏的参数行同一个宽：编辑器一列对齐）
    QLabel* nameLabel(const QString& strText, const QString& strKey, const QString& strTip);
    void applyDrawCardChrome();   // 20261104 ZJH P3b：「画模板」卡的标题与描边按就地做露 / 藏（整页照旧）
    void syncPosStrip();          // 20261106 ZJH 现场简化 P3：位置条按选中条目的组摆（条目集合变了才重建按钮，否则只改选中与状态字）
    void pickPosition(const QString& strKey);   // 20261106 ZJH 现场简化 P3：换到组里这一条（接了宿主发 positionPicked，没接自己选中）
    void syncSideWidth();         // 20261104 ZJH P5-6：右栏在本页时最窄 = 内容最窄 + 竖滚动条（参数行不折行，内容被裁 / 横着滚走）
    // 20261111 ZJH S2：右栏的「穴位」区（容器常驻在右栏容器里、排在按签名重建的那份内容后面，重建不动它）
    void syncCavity();            // 按选中条目露 / 藏，喂穴位部件（内容、忙态、结果行），核对叠加变了就重画大图
    void scheduleCavitySync();    // 推到下一轮再同步（穴位会话的 changed 可能正是穴位部件自己的信号：不在它里面重摆表格）
    // 20261111 ZJH S3：右栏「更多」区（存 / 装模板包、标准形状、金字塔层）按选中条目露 / 藏并喂内容；层次的主人（条目 + 模型文件）变了就复位到「全部」
    void syncExtras();
    void syncTemplateRow();            // 20261111 ZJH S3 修（评审 I5）：多模板那一份的名字 / 启用行按选中条目露 / 藏并喂内容
    void onLevelChanged(int nLevel);   // 20261111 ZJH S3：金字塔层滑块拖了：0 = 全部（回平常的画面），n = 只看第 n 层轮廓（手柄收起、只读）
    void leaveLevelView();             // 20261111 ZJH S3：退出看层（滑块已回 0 / 层次的主人变了）：手柄重挂、画面回平常
    void showLevelView();              // 20261111 ZJH S3：画第 m_nLevelView 层：垫线上模型的参考图，叠那一层的轮廓（同窗口的模板浏览窗；叠加按节点名过滤，所以填了节点名）
    void onStandardShape();            // 20261111 ZJH S3：点了「标准形状…」：取参数（小对话框 / 注入口）→ 合成、框、训练
    void onSuggestBox();               // 20261111 ZJH S3：点了「自动建议」：猜一个模型框放进草稿
    void disarmRemove();         // 20261011 ZJH Q2c 评审 F22：「删除模板」回到没按过的样子
    void syncEmbedRow();         // 20261103 ZJH U4：页顶那一行按选中条目刷新（标题、几份模板的下拉；签名不变不重灌）
    void showImage();            // 图 + 线上评估的叠加 + 草稿（掩模、原点）
    void applyTool();            // 按当前工具进 / 出图上编辑（模型框手柄、掩模会话）
    void endRoiUi();             // 收起模型框手柄
    // 20261104 ZJH P5-6 掩模涂抹（照 VisionPro；原来的「新图形 → 加入 → 完成」区域会话撤了）
    void beginRegionSession(RegionEditSession::Kind eKind);   // 进涂抹（Clutter = 颜色预选「不关注但计分」）
    void endRegionSession();     // 出涂抹（涂过的都已在草稿里；没交出去的多边形 / 粘贴丢掉）
    void refreshRegionOverlay();  // 两层叠加重画（不关注红、不关注但计分黄）
    void buildMaskBar(QVBoxLayout* pCenterLay);   // 涂抹条：颜色、画法、笔宽、全部设为当前颜色、复制 / 剪切 / 粘贴、一句说明
    void armMaskPaint();          // 按此刻的画法装好图上交互（画笔 / 拖框 / 逐点画 / 选区）
    void disarmMaskTransient();   // 收起手柄、拖框、逐点画、粘贴落点（不动草稿）
    void syncMaskBar();           // 涂抹条跟此刻的颜色、画法、能不能涂、有没有选区
    bool maskImageSize(int* pnW, int* pnH) const;   // 眼前这张图的宽高（没图交回假）
    MaskLayers currentMaskLayers() const;           // 此刻的两层（草稿的，否则线上的）
    void commitMaskLayers(const MaskLayers& layers, const QString& strStep, const QString& strMergeKey = QString());   // 两层交控制器进草稿，重画叠加
    void onMaskShapeDrawn(const QVariantMap& roi);   // 拖 / 点出一个形状：按颜色涂上（选区：记下选区）
    void onMaskBrushStroke(const QVariantMap& roi);  // 画笔一笔：涂上，接着刷
    void adjustMaskLastShape(const QVariantMap& roi);   // 拖手柄再调最近一笔：按这一笔之前的两层 + 新形状重涂
    void onMaskStampPlaced(double dRow, double dCol);   // 粘贴落点：块的左上角放这里
    QString maskModeShape() const;                    // 此刻画法对应的形状键（rect1 / ellipse / polygon / freehand）
    static QString maskFillColor(MaskColor eColor);   // 带 alpha 的叠加色（不关注 = 叠加红、不关注但计分 = 叠加黄）
    QString roiShapeOf() const;  // 选中条目的模型框形状（rect1 / rect2）
    void onRoiEdited(const QVariantMap& roi);                 // 20261031 ZJH 视图交回一笔图形（20261104 ZJH P5-6：涂抹时 = 画笔一笔或最近一笔手柄的终值）
    // 20261021 ZJH Q16b-P3 取样（设计 §3、取舍 B-b）：匹配条目、模型框工具下，鼠标停在件上看模型框建议，单击 = 手拖了一个草稿框（训练仍由用户点）
    bool touchable() const;                                   // 此刻能不能取样（匹配条目、模型框工具、rect1 的 modelRoi、有图、不忙；20261109 ZJH R1：rect2 也可）
    void startTouch();                                        // 开取样（先收模型框手柄：视图的取样与 ROI 编辑互斥）
    void endTouch();                                          // 退取样（预览清掉、按钮弹起、Esc 还回去）
    vision::touch::TouchProposal touchProposeAt(double dRow, double dCol) const;   // 在这条条目的图上按光标算建议（拾取半径按缩放）
    void onTouchHover(double dRow, double dCol);              // 视图停手：算建议、画预览
    void onTouchClicked(double dRow, double dCol, bool bCtrl);   // 视图单击：建议进草稿、退取样、挂手柄

    QPointer<TemplatePageController> m_pCtl;   // 控制器（宿主持有）
    // 左栏
    QTreeWidget*  m_pTree = nullptr;       // 清单
    QPushButton*  m_pBtnAdd = nullptr;     // 新增模板
    QPushButton*  m_pBtnRemove = nullptr;  // 删除模板
    bool          m_bProduction = false;   // 20261011 ZJH Q3-T6 生产精简态
    QString       m_strProdStation;        // 20261011 ZJH Q3-T6 精简态改的是哪个工位
    QPushButton*  m_pBtnCollapse = nullptr;   // 20261011 ZJH Q3-T6「收起」（只在精简态露）
    ElidedChip*   m_pProdTitle = nullptr;     // 20261011 ZJH Q3-T6「现场改模板 · 工位」（只在精简态露；工位名是运行时文字，会让路）
    QWidget*      m_pLeft = nullptr;          // 20261103 ZJH U4：左栏（就地做时藏）
    QHBoxLayout*  m_pTplRowLay = nullptr;     // 20261103 ZJH U4：左栏增删模板那一行（就地做时两颗按钮挪到页顶，关掉挪回）
    QWidget*      m_pEmbedRow = nullptr;      // 20261103 ZJH U4：页顶就地 / 返回那一行（整页且没有返回时藏）
    QHBoxLayout*  m_pEmbedRowLay = nullptr;   // 20261103 ZJH U4：那一行的布局
    ElidedChip*   m_pEmbedTitle = nullptr;    // 20261103 ZJH U4：「模板 · 工具名」（运行时文字，会让路）
    QComboBox*    m_pEntryCombo = nullptr;    // 20261103 ZJH U4：这个工具挂了两份以上模板时下拉选
    QPushButton*  m_pBtnWorkspace = nullptr;  // 20261103 ZJH U4：「工具面板」（就地做时露）
    QPushButton*  m_pBtnBack = nullptr;       // 20261103 ZJH 整页做时的返回（宿主给了字才露）
    bool          m_bEmbedded = false;        // 20261103 ZJH U4：就地做
    QString       m_strEmbedSig;              // 20261103 ZJH U4：页顶下拉的签名（不变不重灌，免得正点着的下拉被清掉）
    // 中栏
    QLabel*       m_pToolLabel = nullptr;  // 20261104 ZJH P3b：「工具」字样（整页做时露，就地做时卡有标题、它藏）
    QFrame*       m_pDrawCard = nullptr;   // 20261104 ZJH P3b：「画模板」卡（图上工具 + 重新框 + 取样都在里面）
    QWidget*      m_pDrawHead = nullptr;   // 20261104 ZJH P3b：卡的标题行「画模板 · 在图上拖；改了马上重训」（就地做才露）
    QButtonGroup* m_pToolGroup = nullptr;  // 模型框 / 掩模 / 负区域 / 原点（编号 = TplTool 的值）
    QPushButton*  m_pBtnBox = nullptr;     // 20261031 ZJH 「模型框」工具按钮
    QPushButton*  m_pBtnMask = nullptr;    // 20261031 ZJH 「掩模」工具按钮
    QPushButton*  m_pBtnClutter = nullptr;  // 20261011 ZJH Q2c-T10 负区域（只有形状匹配有）
    QPushButton*  m_pBtnOrigin = nullptr;  // 20261031 ZJH 「原点」工具按钮
    QPushButton*  m_pBtnSearch = nullptr;       // 20261106 ZJH 现场简化 P1c：「搜索框」工具按钮
    QPushButton*  m_pBtnOriginCenter = nullptr; // 20261106 ZJH 现场简化 P2：「放到图形中心」（定位点工具下露）
    QWidget*      m_pPosStrip = nullptr;        // 20261106 ZJH 现场简化 P3：位置条（同一装配工位的全部位置一排）
    QStringList   m_lstPosKeys;                 // 20261106 ZJH 位置条此刻摆的条目键（变了才重建按钮）
    QVector<QPushButton*> m_vecPosBtns;         // 20261106 ZJH 位置条的按钮（与 m_lstPosKeys 一一对应）
    bool          m_bPosNav = true;             // 20261106 ZJH 按位置切换开着（六步页从卡片打开时关）
    QPushButton*  m_pBtnSearchClear = nullptr;  // 20261106 ZJH 现场简化 P1c：「整幅图」（清掉搜索框）
    QPushButton*  m_pBtnErase = nullptr;   // 20261026 ZJH P2-t5：擦边（点模型轮廓去掉那一段）
    QPushButton*  m_pBtnRedraw = nullptr;  // 重新框（拖一个新框）
    QPushButton*  m_pBtnTouch = nullptr;   // 20261021 ZJH Q16b-P3「取样」开关（匹配条目才可点）
    QComboBox*    m_pLocRoi = nullptr;     // 20261105 ZJH P6-2 几何定位改哪个搜索框（找顶点两个框；单框不露）
    QLabel*       m_pDrawTitle = nullptr;  // 20261105 ZJH P6-2 画模板卡的标题（几何定位写「调定位」）
    QLabel*       m_pDrawHint = nullptr;   // 20261105 ZJH P6-2 画模板卡的一句说明
    void          refreshCharts();         // 20261110 ZJH 大图下面的卡尺波形 / 幅值曲线按这一轮评估摆（没有数据收起）
    bool          m_bTestViewShown = false;   // 20261110 ZJH 页面此刻是不是按测试显示摆的（控制器的 testView 变了就重摆）
    quint64       m_nRoiHungBase = 0;      // 20261110 ZJH Mark 工具链走查：手柄挂上时几何定位基准的换代号（基准换了要按新基准重挂）
    QString       m_strRoiHung;            // 20261105 ZJH P6-2 手柄此刻挂在几何定位的哪个框上（换框要重挂；不是几何定位为空）
    QShortcut*    m_pTouchEsc = nullptr;   // 20261021 ZJH 取样时 Esc 退出（平时关着，不抢别处的 Esc）
    bool          m_bTouch = false;        // 20261021 ZJH 取样开着
    QString       m_strTouchKey;           // 20261021 ZJH 开取样时选中的条目键（换了条目就收）
    vision::touch::TouchProposal m_touchLast;   // 20261021 ZJH 最近一次悬停的建议（单击落在那里就用它：预览里看到的就是写进去的）
    double        m_dTouchRow = 0.0;       // 20261021 ZJH 最近一次悬停的行
    double        m_dTouchCol = 0.0;       // 20261021 ZJH 列
    QComboBox*    m_pSource = nullptr;     // 图像来源
    QPushButton*  m_pBtnOpenFile = nullptr;    // 20261101 ZJH P1-2：「从文件打开…」（精简态灰）
    QPushButton*  m_pBtnPrevImage = nullptr;   // 20261101 ZJH P1-2：「上一张」（图来自某个文件才可点）
    QPushButton*  m_pBtnNextImage = nullptr;   // 20261101 ZJH P1-2：「下一张」（同上）
    QPushButton*  m_pBtnTrain = nullptr;   // 20261031 ZJH 「训练」（精简态叫「用当前帧重训」）
    QPushButton*  m_pBtnTest = nullptr;    // 20261106 ZJH 现场简化 P4「测试」：现拍一张、线上那份找一次
    QString       m_strHintKey;            // 20261106 ZJH 现场简化 P6：提示行那句是哪一条的（换了条目就清）
    QPushButton*  m_pBtnDiscard = nullptr;     // 20261031 ZJH 「放弃改动」：丢掉这一条的草稿
    QPushButton*  m_pBtnStop = nullptr;        // 20261031 ZJH 「停止」：忙时才露，停掉这次训练
    ElidedChip*   m_pImageCaption = nullptr;   // 看的是哪张图（训练图 vN / 当前帧 / 最近一张 NG 图；会让路，不撑宽中栏）
    PreviewStrip* m_pStrip = nullptr;      // 自己的预览条（原生 HALCON 窗口，只建一次、不换父）
    TemplateEffectBar* m_pEffect = nullptr;   // 20261026 ZJH P2-t2：图下沿效果条
    bool          m_bRefContoursShown = false;   // 20261026 ZJH P2-t2：画着红色参考轮廓
    int           m_nFoundMarks = 0;             // 20261111 ZJH 图上补的「找到」标记个数（用例读）
    int           m_nFoundCircles = 0;           // 20261111 ZJH 「找到」标记里圆的个数（用例读；只留文字后恒为 0）
    QLabel*       m_pStatus = nullptr;     // 状态行
    QLabel*       m_pHint = nullptr;       // 提示（控制器的 message）
    std::function<bool(StandardShapeSpec*)> m_fnAskShape;   // 20261111 ZJH S3：取标准形状参数的函数（空 = 真弹对话框）
    QProgressBar* m_pProgress = nullptr;   // 回测进度
    // 右栏
    QScrollArea*  m_pSideScroll = nullptr;
    // 20261104 ZJH P3b：右栏内容的常驻容器（滚动区里装的是它；交给整页右栏时整个换父）。守卫指针：交出去后宿主先销毁会连它一起删
    QPointer<QWidget> m_pSideHost;
    bool          m_bSideOut = false;      // 20261104 ZJH P3b：右栏交给宿主了
    int           m_nNameWidth = 0;        // 20261104 ZJH P3b：参数名一列的定宽（按字宽算一次，同整页右栏参数行）
    QPointer<QWidget> m_pSide;             // 右栏内容（按签名重建；20261104 ZJH P3b：住在 m_pSideHost 里，改守卫指针）
    QPointer<QWidget>     m_pCavityBox;      // 20261111 ZJH S2：穴位区容器（开关 + 穴位部件；不是三个匹配时整块藏）。守卫指针：右栏交给宿主后宿主先销毁会连它一起删
    QPointer<QPushButton> m_pCavityToggle;   // 20261111 ZJH S2：穴位区的开合开关（字里带穴数）
    QPointer<CavityPage>  m_pCavityPage;     // 20261111 ZJH S2：穴位部件（示教 / 补 / 归位 / 核对 / 表格 / 编号 / 容差；信号转给控制器的穴位会话）
    QPointer<TemplateExtrasPanel> m_pExtrasPanel;   // 20261111 ZJH S3：「更多」区部件（存 / 装模板包、标准形状、金字塔层滑块；住在右栏容器里、排在重建的那份内容后面）
    int                   m_nLevelView = 0;         // 20261111 ZJH S3：此刻看的金字塔层（0 = 平常的画面）
    // 20261111 ZJH S3 修（评审 I5）：多模板那一份的「名字框 + 产线启用」常驻控件（住在右栏容器最上面；不随右栏签名重建，只在内容变时 setText / setChecked）
    QPointer<QWidget>     m_pTplRow;                // 20261111 ZJH 整行（只多模板的某一份露）
    QPointer<QLineEdit>   m_pTplName;               // 20261111 ZJH 名字框
    QPointer<QCheckBox>   m_pTplOn;                 // 20261111 ZJH 产线启用勾
    QPointer<QLabel>      m_pTplWarn;               // 20261112 ZJH P1b I4：启用着却没训练的份的红字提示（平时藏着）
    static QString tplOnTip();                      // 20261112 ZJH 产线启用勾的悬停说明（一处文字）
    QString               m_strTplRowKey;           // 20261111 ZJH 这一行此刻对着哪条条目（槽里核对：不是这一条就不提交）
    bool                  m_bTplNameDirty = false;  // 20261111 ZJH 名字框里有用户敲了还没提交的字（同步时不冲掉）
    bool                  m_bTplRowSyncing = false; // 20261111 ZJH 程序化改这一行期间不回发
    QString               m_strLevelOwner;          // 20261111 ZJH S3：层次的主人（条目键 | 模型主干名 | 层数）——变了说明换了条目 / 重训过，层复位
    // 20261111 ZJH S2 修（评审建议 4）：用户点开关定下的展开 / 收起（按「工位/节点」记）；没点过的按有没有穴位——没有穴位默认收起、有穴位默认展开
    QHash<QString, bool>  m_mapCavityOpen;
    QString               m_strCavityNode;   // 20261111 ZJH S2：穴位区此刻对着的「工位/节点」（开关点的是它）
    bool                  m_bCavitySyncQueued = false;   // 20261111 ZJH S2：下一轮同步已排上（合并多次 changed）
    QLabel*       m_pSideTitle = nullptr;  // 20261031 ZJH 右栏标题（选中条目的名字）
    int           m_nVersionRows = 0;                     // 20261031 ZJH 右栏版本表的行数（用例读）
    QPointer<QWidget> m_pNumMatchesRow;   // 20261111 ZJH 「查找个数」下面的提示行（提示 + 按钮；没有这一行时为空；随右栏重建）
    QHash<QString, QPointer<QWidget>> m_mapLiveEditors;   // 20261011 ZJH Q2c 评审 F2：查找期参数的编辑器（值变了原地刷）
    bool          m_bAdvancedOpen = false;    // 20261026 ZJH P2-t1：建模参数的「高级」展开着（重建右栏时保持）
    bool          m_bRefreshQueued = false;   // 20261011 ZJH Q2c 评审 F2：下一轮重建已排上
    QString       m_strRemoveArmedKey;        // 20261011 ZJH Q2c 评审 F22：「删除模板」按过一下的那一条（空 = 没按过）
    int           m_nRemoveArmGen = 0;        // 20261011 ZJH 按过一下的代号（3 秒后只撤自己那一次）
    // 状态
    QString       m_strListSig;            // 清单签名
    QString       m_strSideSig;            // 右栏签名
    QString       m_strRoiKey;             // 模型框手柄此刻挂在哪条条目上（空 = 没挂）
    bool          m_bSyncing = false;      // 程序化改控件时不回发
    // 20261104 ZJH P5-6 掩模涂抹的状态（原来的区域会话账目撤了：每一笔直接进草稿）
    bool          m_bPainting = false;     // 掩模工具开着、涂抹装着
    MaskColor     m_eMaskColor = MaskColor::DontCare;   // 此刻的颜色
    MaskMode      m_eMaskMode = MaskMode::Brush;        // 此刻的画法
    int           m_nBrushPx = 30;         // 笔宽（像素，缺省 30 同原来）
    bool          m_bLastShape = false;    // 最近一笔的手柄挂着（可再调）
    QString       m_strLastShape;          // 最近一笔的形状键
    MaskColor     m_eLastColor = MaskColor::DontCare;   // 最近一笔的颜色
    MaskLayers    m_layersBeforeLast;      // 最近一笔之前的两层（再调时从它重涂）
    MaskLayers    m_layersAfterLast;       // 20261104 ZJH 评审 2：最近一笔涂完的两层（再调前核对：两层被别处改过——撤回、撤销——就不再按旧的重涂）
    QVariantMap   m_lastRoi;               // 最近一笔此刻的形状（手柄没动不重涂）
    QString       m_strLastEntry;          // 最近一笔涂在哪一条上（条目换了不再按它重涂）
    int           m_nStrokeSeq = 0;        // 第几笔（撤销步的合并键：同一笔再调合成一步）
    bool          m_bSelection = false;    // 框了选区
    QVariantMap   m_selRoi;                // 选区（rect1 r1 / c1 / r2 / c2）
    MaskClip      m_clip;                  // 复制的那一块
    QWidget*      m_pMaskBar = nullptr;    // 涂抹条
    QButtonGroup* m_pMaskColors = nullptr;   // 颜色三颗
    QButtonGroup* m_pMaskModes = nullptr;    // 画法五颗
    QSpinBox*     m_pBrushSpin = nullptr;    // 笔宽
    QPushButton*  m_pBtnFillAll = nullptr;   // 全部设为当前颜色
    QPushButton*  m_pBtnCopy = nullptr;      // 复制
    QPushButton*  m_pBtnCut = nullptr;       // 剪切
    QPushButton*  m_pBtnPaste = nullptr;     // 粘贴
    ElidedChip*   m_pMaskHint = nullptr;     // 一句说明（会让路，不撑宽中栏）
    QShortcut*    m_pMaskEsc = nullptr;      // Esc：不要正在画的多边形 / 粘贴 / 手柄
};

}   // namespace quartz::ui
