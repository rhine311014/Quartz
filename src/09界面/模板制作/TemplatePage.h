#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T9：模板制作页（调机态「工作台 | 模板制作」的第二页；设计 §7，照原型第 7 版 pane-tpl 三栏）。
//   左：品种下拉（只在有按品种的对位模板时出现）+ 按工位分组的模板清单（右侧状态字）+ 新增 / 删除模板；
//   中：工具「模型框 | 掩模 | 原点」、图像来源、训练 / 放弃改动 / 停止；自己的一份预览条（不与编辑器那份共用、不换父）；状态行与回测进度；
//   右：标题与状态、用在 / 掩模 / 原点、查找期参数（改了就生效）、最近一次回测、版本（撤回到这一版）、对位模板与训练集的专用按钮。
// 决策全在 TemplatePageController；本类只摆、只转发。掩模会话照节点设置那一套（新图形 → 加入 / 擦除 → 完成），完成时只进草稿。
// ============================================================================
#include "RegionEditSession.h"        // 掩模会话（纯状态机）
#include "TemplatePageController.h"   // TplTool / TplImageSource
#include "TouchSample.h"              // 20261021 ZJH Q16b-P3：匹配的模型框取样建议

#include <QHash>
#include <QPointer>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QFormLayout;
class QGridLayout;   // 20261026 ZJH P2-t1：建模参数网格
class QLabel;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QShortcut;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

namespace quartz::ui {

class ElidedChip;
class PreviewStrip;
class TemplateEffectBar;   // 20261026 ZJH P2-t2

class TemplatePage : public QWidget {
    Q_OBJECT
public:
    explicit TemplatePage(TemplatePageController* pCtl, QWidget* pParent = nullptr);
    ~TemplatePage() override;

    TemplatePageController* controller() const { return m_pCtl; }
    void activate();   // 页面露面：重列清单；没选中就选第一条
    // 20261011 ZJH 统一入口（工作台的「训练 / 编辑掩模」、没建模卡片双击）：选中这个节点的条目（多模板选平键那份），按下对应工具
    bool focusEntry(const QString& strStation, const QString& strNode, TplTool eTool);
    // 20261011 ZJH Q3-T6 现场改模板（设计 §2.3）：生产精简态——清单只列这个工位、工具只留模型框、图像固定当前帧、训练叫「用当前帧重训」、页顶「收起」。
    // 关掉回到调机态那一页的样子（过滤清掉）
    void setProductionMode(bool bOn, const QString& strStation);
    bool productionMode() const { return m_bProduction; }
    QPushButton* collapseButton() const { return m_pBtnCollapse; }
    bool toolButtonShown(TplTool eTool) const;   // 20261011 ZJH 用例读：这颗工具按钮露没露

    // ---- 测试口（界面子进程用例读）----
    QTreeWidget* listWidget() const { return m_pTree; }
    PreviewStrip* strip() const { return m_pStrip; }
    QString statusShown() const;                     // 中栏状态行此刻的字
    QString imageShown() const;                      // 中栏「图：…」此刻的字（看的是哪张图）
    int versionRowCount() const { return m_nVersionRows; }   // 右栏版本行数
    QPushButton* trainButton() const { return m_pBtnTrain; }
    QPushButton* discardButton() const { return m_pBtnDiscard; }
    QComboBox* sourceCombo() const { return m_pSource; }
    QPushButton* eraseButton() const { return m_pBtnErase; }   // 20261026 ZJH P2-t5
    TemplateEffectBar* effectBar() const { return m_pEffect; }   // 20261026 ZJH P2-t2：图下沿效果条（用例看结论）
    bool referenceContoursShown() const { return m_bRefContoursShown; }   // 20261026 ZJH P2-t2：此刻画着「没找到」的红色参考轮廓
    QString sideTitle() const;                       // 右栏标题
    QWidget* liveEditor(const QString& strKey) const;   // 20261011 ZJH Q2c 评审 F2：右栏某个查找期参数的编辑器（没有空）
    QString sideText() const;                        // 20261011 ZJH Q2c 评审 F23：右栏全部文字（用例核键值）
    QPushButton* removeButton() const { return m_pBtnRemove; }   // 20261011 ZJH Q2c 评审 F22
    RegionEditSession::Kind regionSessionKind() const { return m_session.kind(); }   // 20261011 ZJH Q2c-T10 此刻的区域会话（掩模 / 负区域 / 没有）
    QPushButton* touchButton() const { return m_pBtnTouch; }   // 20261021 ZJH Q16b-P3「取样」开关
    bool touchActive() const { return m_bTouch; }              // 20261021 ZJH 取样开着
    // 20261025 ZJH P2-b4b2：撤 / 重做那头（运行窗口）用——
    // 掩模 / 负区域会话开着没有、开着但一笔都没画（这时撤销放行到栈）、撤会话里的一笔（一笔都没有交回假）
    bool regionSessionActive() const { return m_session.active(); }
    bool regionSessionEmpty() const { return m_session.active() && m_session.shapeCount() == 0; }
    bool undoStroke();
    void closeRegionSessionForUndo();   // 20261025 ZJH 收掉一笔没画的会话（不提交；撤完 reapplyToolAfterUndo 按工具重开）
    void reapplyToolAfterUndo();        // 20261025 ZJH 撤 / 重做之后按当前工具重进图上编辑、重画叠加
    // 20261025 ZJH 点了「重新框」还没拖出来——退出画框态、手柄按草稿 / 线上那份重挂（真退了交回真；没在画 / 没有框交回假）
    bool cancelRoiDrawForUndo();

signals:
    void pageMessage(const QString& strText, int nLevel);   // 提示（宿主转到底栏）
    void collapseRequested();   // 20261011 ZJH Q3-T6 精简态点了「收起」（宿主收回生产画面）

protected:
    void hideEvent(QHideEvent* pEvent) override;   // 20261021 ZJH Q16b 评审 A-9 / B-6：离页收取样

private:
    void buildUi();
    void rebuildList();          // 清单（按签名，不变不重建）
    void syncCenter();           // 中栏按钮与状态行
    void rebuildSide();          // 右栏（按签名，不变不重建）
    // 20261011 ZJH Q2c 评审 F2：清单与右栏推到下一轮重建（合并多次 changed），绝不在控件自己的信号里把它删掉；
    // 只是值变了不重建，原地把编辑器刷成新值（正在敲的那个不动）
    void scheduleRefresh();
    void syncLiveEditors();
    // 20261026 ZJH P2-t1：右栏「建模参数」的一行（名称 | 值或自动值 | ☑自动）摆进网格第 nRow 行；bEditable = 能进草稿
    void addModelRow(QGridLayout* pGrid, int nRow, const TplParamRow& row, bool bEditable, bool bBusy);
    void disarmRemove();         // 20261011 ZJH Q2c 评审 F22：「删除模板」回到没按过的样子
    void showImage();            // 图 + 线上评估的叠加 + 草稿（掩模、原点）
    void applyTool();            // 按当前工具进 / 出图上编辑（模型框手柄、掩模会话）
    void endRoiUi();             // 收起模型框手柄
    void beginRegionSession(RegionEditSession::Kind eKind);   // 进区域会话（掩模 / 负区域；20261011 ZJH Q2c-T10 泛化）
    void endRegionSession();     // 出区域会话（不提交）
    void refreshRegionOverlay(); // 会话里的累计区域
    QString roiShapeOf() const;  // 选中条目的模型框形状（rect1 / rect2）
    // 掩模会话的几颗按钮
    void onRegionNewShape();
    void onRegionStroke(RegionEditSession::StrokeMode eMode);
    void onRegionFinish();
    void onRoiEdited(const QVariantMap& roi);
    // 20261021 ZJH Q16b-P3 取样（设计 §3、取舍 B-b）：匹配条目、模型框工具下，鼠标停在件上看模型框建议，单击 = 手拖了一个草稿框（训练仍由用户点）
    bool touchable() const;                                   // 此刻能不能取样（匹配条目、模型框工具、rect1 的 modelRoi、有图、不忙）
    void startTouch();                                        // 开取样（先收模型框手柄：视图的取样与 ROI 编辑互斥）
    void endTouch();                                          // 退取样（预览清掉、按钮弹起、Esc 还回去）
    vision::touch::TouchProposal touchProposeAt(double dRow, double dCol) const;   // 在这条条目的图上按光标算建议（拾取半径按缩放）
    void onTouchHover(double dRow, double dCol);              // 视图停手：算建议、画预览
    void onTouchClicked(double dRow, double dCol, bool bCtrl);   // 视图单击：建议进草稿、退取样、挂手柄

    QPointer<TemplatePageController> m_pCtl;   // 控制器（宿主持有）
    // 左栏
    QComboBox*    m_pProduct = nullptr;    // 品种下拉
    QTreeWidget*  m_pTree = nullptr;       // 清单
    QPushButton*  m_pBtnAdd = nullptr;     // 新增模板
    QPushButton*  m_pBtnRemove = nullptr;  // 删除模板
    bool          m_bProduction = false;   // 20261011 ZJH Q3-T6 生产精简态
    QString       m_strProdStation;        // 20261011 ZJH Q3-T6 精简态改的是哪个工位
    QPushButton*  m_pBtnCollapse = nullptr;   // 20261011 ZJH Q3-T6「收起」（只在精简态露）
    ElidedChip*   m_pProdTitle = nullptr;     // 20261011 ZJH Q3-T6「现场改模板 · 工位」（只在精简态露；工位名是运行时文字，会让路）
    // 中栏
    QButtonGroup* m_pToolGroup = nullptr;  // 模型框 / 掩模 / 负区域 / 原点（编号 = TplTool 的值）
    QPushButton*  m_pBtnBox = nullptr;
    QPushButton*  m_pBtnMask = nullptr;
    QPushButton*  m_pBtnClutter = nullptr; // 20261011 ZJH Q2c-T10 负区域（只有形状匹配有）
    QPushButton*  m_pBtnOrigin = nullptr;
    QPushButton*  m_pBtnErase = nullptr;   // 20261026 ZJH P2-t5：擦边（点模型轮廓去掉那一段）
    QPushButton*  m_pBtnRedraw = nullptr;  // 重新框（拖一个新框）
    QPushButton*  m_pBtnTouch = nullptr;   // 20261021 ZJH Q16b-P3「取样」开关（匹配条目才可点）
    QShortcut*    m_pTouchEsc = nullptr;   // 20261021 ZJH 取样时 Esc 退出（平时关着，不抢别处的 Esc）
    bool          m_bTouch = false;        // 20261021 ZJH 取样开着
    QString       m_strTouchKey;           // 20261021 ZJH 开取样时选中的条目键（换了条目就收）
    vision::touch::TouchProposal m_touchLast;   // 20261021 ZJH 最近一次悬停的建议（单击落在那里就用它：预览里看到的就是写进去的）
    double        m_dTouchRow = 0.0;       // 20261021 ZJH 最近一次悬停的行
    double        m_dTouchCol = 0.0;       // 20261021 ZJH 列
    QComboBox*    m_pSource = nullptr;     // 图像来源
    QPushButton*  m_pBtnTrain = nullptr;
    QPushButton*  m_pBtnDiscard = nullptr;
    QPushButton*  m_pBtnStop = nullptr;
    ElidedChip*   m_pImageCaption = nullptr;   // 看的是哪张图（训练图 vN / 当前帧 / 最近一张 NG 图；会让路，不撑宽中栏）
    PreviewStrip* m_pStrip = nullptr;      // 自己的预览条（原生 HALCON 窗口，只建一次、不换父）
    TemplateEffectBar* m_pEffect = nullptr;   // 20261026 ZJH P2-t2：图下沿效果条
    bool          m_bRefContoursShown = false;   // 20261026 ZJH P2-t2：画着红色参考轮廓
    QLabel*       m_pStatus = nullptr;     // 状态行
    QLabel*       m_pHint = nullptr;       // 提示（控制器的 message）
    QProgressBar* m_pProgress = nullptr;   // 回测进度
    // 右栏
    QScrollArea*  m_pSideScroll = nullptr;
    QWidget*      m_pSide = nullptr;       // 右栏内容（按签名重建）
    QLabel*       m_pSideTitle = nullptr;
    int           m_nVersionRows = 0;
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
    RegionEditSession m_session;           // 掩模会话
    QString       m_strSessionShape;       // 这一笔的形状
    RegionEditSession::StrokeMode m_eNextStroke = RegionEditSession::StrokeMode::Add;   // 下一笔加还是擦
    bool          m_bStaticPushed = false; // 会话铺了静态底图
};

}   // namespace quartz::ui
