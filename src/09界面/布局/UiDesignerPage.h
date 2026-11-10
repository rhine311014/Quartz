#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R6 / R7 / R9）的设计页：调机态顶栏「界面」打开、就地盖满中央区（与模板制作页、新建装配工位向导同一种「盖页」，
// 不弹窗——用户 09-30「就地做、不弹窗，后面都用这种模式」）。布局照 MERLIC Designer：
//   顶上工具条（撤销 / 重做 | 剪切 / 复制 / 粘贴 / 删除 | 显示网格、网格吸附、网格大小 | 对齐 ▾、层次 ▾ | 恢复出厂 …… 完成）；
//   左栏上半控件库（分类 + 图标，拖进工作区或双击插到左上角）、下半属性面板；右边视图页签（「+」新建、双击改名、新视图带关闭叉）+ 工作区 + 状态行。
// 本页持有一次打开期间的编辑会话（UiEditSession）；改了就生效（R7）：每次改动之后停手 0.5 s 调组合根给的存盘函数（路径在打开时已绑定），
// 「完成」/ 回生产态 / 换型 / 关窗之前先把没存的存完。不认识方案、不认识存盘路径——组合根经 UiDesignContext 交进来。
#include "UiDoc.h"
#include "ExposeBinding.h"   // 20261019 ZJH Q14c：开放项下拉的项（UiExposeEntry）
#include "UiEditSession.h"   // 20261019 ZJH UiZOrder / UiAlign

#include <QHash>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>

class QAction;    // 20261110 ZJH 前置声明：对齐菜单里补的四项（按选中个数开关）
class QCheckBox;  // 20261031 ZJH 前置声明：工具条上显示网格、网格吸附的勾选框
class QIcon;   // 20261028 ZJH P3-z：uiKindLibraryIcon 的返回类型
class QLineEdit;  // 20261031 ZJH 前置声明：改视图名用的编辑框
class QSpinBox;   // 20261031 ZJH 前置声明：网格大小数值框
class QTabBar;    // 20261031 ZJH 前置声明：视图页签条
class QToolButton;  // 20261031 ZJH 前置声明：工具条上撤销、对齐、层次等小按钮
class QTreeWidget;  // 20261031 ZJH 前置声明：控件库的分类树
class QPushButton;  // 20261031 ZJH 前置声明：完成等普通按钮

namespace quartz::ui {

class ElidedChip;    // 20261031 ZJH 前置声明：状态行用的省略文字条
class UiDesignCanvas;  // 20261031 ZJH 前置声明：工作区
class UiPropertyPanel;  // 20261031 ZJH 前置声明：属性面板
struct UiKindSpec;   // 20261028 ZJH P3-z：uiKindLibraryIcon 的形参

// 20261028 ZJH P3-z（设计 §2，审核 V15）：控件库的小图标（类目色圆角方块 + 显示名第一个字，逻辑 18×18），按 dDpr 建物理像素位图并记下缩放比——
// 高分屏不糊。用例直接调
QIcon uiKindLibraryIcon(const UiKindSpec& k, qreal dDpr);

// 20261019 ZJH 打开设计页时组合根给的东西
struct UiDesignContext {
    UiDoc doc;                                    // 20261019 ZJH 此刻的画面文档（运行画面那一份）
    bool  bAssembly = false;                      // 20261019 ZJH 方案有没有装配工位（「恢复出厂」取哪一套）
    QStringList lstStations;                      // 20261019 ZJH 本机工位（工位下拉、结果键下拉；20261109 ZJH G1：骨架抬头改看 lstGridTitles，空才退回它）
    // 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：生产网格此刻每一格的标题（RunWindow::gridTileTitles，网格顺序、跨页全部）——
    // 工位画面骨架照它分格（格数、标题、行列都同生产：装配工位不占格、同一台相机的位置工位一格）。空 = 老调用方没给，骨架退回按本机工位名一个一格
    QStringList lstGridTitles;
    // 20261110 ZJH R1（用户 11-10「界面页改了布局，生产画面没照着变」）：此刻登录的角色（RunWindow::openUiDesigner 按 PermGuard 填，同生产态挑运行视图的口径）。
    // 给了：打开时当前视图落在这个角色的运行视图（原来固定第 0 个——管理员改的是「操作员画面」，自己在生产态看的却是另一个）、
    // 正在改的视图不是它的运行视图时状态行明说。没给（bRoleKnown 假，不经运行画面直接开页的老调用方）：照旧第 0 个、不说
    bool bRoleKnown = false;                      // 20261110 ZJH 给没给角色
    Role eRole = Role::Operator;                  // 20261110 ZJH 哪个角色（bRoleKnown 真才看）
    QHash<QString, QStringList> mapSources;       // 20261019 ZJH 工位 → 见过的结果键（结果键下拉）
    QVector<UiExposeEntry> vecExposes;            // 20261019 ZJH Q14c：本机工位的开放项（开放项下拉，组合根按 uiExposeEntriesOf 给）
    QString strAssetPrefix;                       // 20261019 ZJH Q14e：方案资产前缀（选的图拷到 <recipes>/<前缀>/ui/；空 = assets）
    // 20261019 ZJH 存盘（路径在打开时已绑定：换型之后也写回打开时的方案旁边）。bFinal = 完成 / 关页那一次（组合根据此记一条日志）；
    // 返回空 = 存好，非空 = 存不到的原因（设计页在状态行与底栏说出来、不记成已存，下一次改动 / 收尾再试——评审 A-7）
    UiDocSaveFn fnSave;
};

// 20261031 ZJH 操作员界面设计页：工具条、控件库、属性面板、视图页签与工作区，持有一次打开期间的编辑会话
class UiDesignerPage : public QWidget {
    Q_OBJECT
public:
    // 20261019 ZJH 停手多久存盘（毫秒，R7）
    static constexpr int kSaveDelayMs = 500;

    explicit UiDesignerPage(QWidget* pParent = nullptr);   // 20261019 ZJH 建页（工具条、控件库、属性、页签、工作区、状态行）
    ~UiDesignerPage() override;   // 20261019 ZJH 两块部件先放手再丢会话（评审 A-M15：成员会话先于子部件销毁）

    void open(const UiDesignContext& ctx);     // 20261019 ZJH 开一次新的编辑（新会话：撤销历史从这里起）
    bool isOpen() const { return m_pSession != nullptr; }   // 20261019 ZJH 有没有开着的会话
    UiDoc doc() const;                         // 20261019 ZJH 会话此刻的文档（没打开返回缺省）
    // 20261019 ZJH 没存的立刻存（bFinal 透传给存盘函数）；什么都没改过就不写（只开了一下就关不碰文件，取舍 T4-d）；存不到：说出来、下次再试。
    // bFinal 时先把打了没交的字、开着的改名框交掉（交文档 / 关页 / 关窗之前都走这里）
    void flushSave(bool bFinal = false);
    void close();                              // 20261019 ZJH 收尾：存完、丢掉会话（下次打开重新开始）
    // 20261019 ZJH 打了没交的字（属性面板里拿着焦点的编辑器）、开着的改名框先交掉：运行画面拷走文档之前调（回生产态也是——
    // 页面藏起来时编辑器才失焦交值，那时文档已经拷走了）
    void commitEdits();
    // 20261110 ZJH R1：开着的时候换了人（换成同样能改界面的角色，设计页不关）——状态行那一句按新角色重算。打开时没给角色的（老调用方）不理
    void setRole(Role role);

    // ---- 工具条上的动作（按钮与用例共用）----
    void undo();
    void redo();   // 20261019 ZJH 重做（Ctrl+Y）
    void cut();   // 20261019 ZJH 剪切（Ctrl+X）
    void copy();   // 20261019 ZJH 复制（Ctrl+C）
    void paste();   // 20261019 ZJH 粘贴（Ctrl+V）
    void removeSelected();   // 20261019 ZJH 删除（Del）
    void restoreFactory();   // 20261019 ZJH 当前视图恢复出厂（可撤销）
    void align(UiAlign eAlign);   // 20261019 ZJH 群组对齐（至少两个）
    void zOrder(UiZOrder eOp);   // 20261019 ZJH 改层次（右键菜单也有）
    void arrange(UiArrange eArrange);   // 20261110 ZJH S2：对齐菜单补的四项——等宽 / 等高（至少两个）、横向 / 纵向等距（至少三个）
    void tidy();                        // 20261110 ZJH S3：一键整理当前视图（一步撤销；没有可整理的在状态行说一声）
    void setGridShown(bool bShow);   // 20261019 ZJH 显示网格开关
    void setGridSnap(bool bSnap);   // 20261019 ZJH 吸附网格开关
    void setGridSize(int nSize);   // 20261019 ZJH 网格大小（4–100）
    void addView();   // 20261019 ZJH 「+」新视图
    void insertFromLibrary(const QString& strKind);   // 20261019 ZJH 双击控件库：插到工作区左上角
    void beginRenameView(int nIndex);                 // 20261019 ZJH 双击页签：就地改名（页签上盖一个文字框）
    void exportTranslations();   // 20261019 ZJH Q14g（R5）：「导出翻译…」——整份文档可翻的文字写成 Qt 的 .ts（每种非源语言一份：本版只有 en）
    void importTranslations();   // 20261019 ZJH Q14g（R5）：「导入翻译…」——读 .ts 按对号写进文档（一步撤销），对不上的计数说一声
    void setActualSize(bool bActual);   // 20261019 ZJH Q14g（R8）：工作区缩放档位（假 = 适应窗口、真 = 100%）
    // 20261019 ZJH Q14g：只给用例——导出 / 导入不弹文件框，改调它拿路径（bSave 真 = 导出；空函数 = 恢复弹框；返回空 = 取消）
    static void setTsFilePickerForTests(std::function<QString(QWidget*, bool bSave, const QString& strSuggested)> fn);

    // ---- 用例看 ----
    UiEditSession* session() const { return m_pSession.get(); }
    UiDesignCanvas* canvas() const { return m_pCanvas; }   // 20261019 ZJH 工作区（用例看）
    UiPropertyPanel* properties() const { return m_pProps; }   // 20261019 ZJH 属性面板（用例看）
    QTreeWidget* library() const { return m_pLibrary; }   // 20261019 ZJH 控件库（用例看）
    QTabBar* viewTabs() const { return m_pTabs; }   // 20261019 ZJH 视图页签（用例看）
    QToolButton* alignButton() const { return m_pBtnAlign; }   // 20261110 ZJH S2：「对齐」按钮（用例看菜单项可不可点）
    QToolButton* tidyButton() const { return m_pBtnTidy; }     // 20261110 ZJH S3：「整理」按钮（用例点）
    QLineEdit* renameEditor() const { return m_pRename; }   // 20261019 ZJH 就地改名的文字框（不在改名时为空）
    QString statusText() const;   // 20261019 ZJH 状态行此刻的字
    int savedChangeCount() const { return m_nSavedChanges; }   // 20261019 ZJH 已存到第几次改动（用例核停手存盘）

signals:
    void finishRequested();                        // 20261019 ZJH 点了「完成」（运行画面收页、应用文档）
    void pageMessage(const QString& strText);      // 20261019 ZJH 提示也进底栏

private:
    void onEdited();                 // 20261019 ZJH 会话被改过（任何一处）：全部部件跟上、排存盘
    void onSelectionChanged();       // 20261019 ZJH 只改了选中：画布选择层、属性面板、工具条
    void syncAll();                  // 20261019 ZJH 画布、属性、页签、控件库、工具条、状态行
    void syncTabs();   // 20261019 ZJH 页签跟文档（名字与个数变了才重建；20261110 ZJH R1：页签上的字 = tabLabel，运行视图换了也算变了）
    // 20261110 ZJH R1：第 nIndex 个视图页签上的字——视图名，有角色把它当运行视图时后面接「 · 操作员 / 工程师」（没有角色用的不加）；越界返回空
    QString tabLabel(int nIndex) const;
    // 20261110 ZJH R1：正在改的视图不是当前角色的运行视图时的那一句（是 / 没给角色 / 没会话：空）
    QString roleViewHint() const;
    void syncLibrary();   // 20261019 ZJH 控件库按「能不能插」灰掉
    void syncToolbar();   // 20261019 ZJH 工具条按钮可不可点、网格三件跟文档
    void showStatus(const QString& strText);   // 20261019 ZJH 一次操作的说明（被拒原因等）；下一次操作前一直显示
    void refreshStatusLine();                  // 20261019 ZJH 没有说明时显示遮挡提示
    void buildLibrary();   // 20261019 ZJH 按种类表建控件库
    // 20261019 ZJH 收起就地改名框（评审 A-S1 / A-M1）：先摘指针再藏——hide() 时它若有焦点，Qt 会同步转焦点、改过的字同步发 editingFinished；
    // bCommit = 交名（按打开时记下的视图编号现查下标，视图已经没了就丢弃）
    void finishRename(bool bCommit);
    // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3：工具条按钮、页签不抢焦点，挂着的值会落到换上来的视图 / 控件上）
    void commitPending();

    std::unique_ptr<UiEditSession> m_pSession;   // 20261019 ZJH 一次打开期间的编辑会话（关页时丢掉）
    UiDesignContext   m_ctx;   // 20261019 ZJH 打开时组合根给的上下文（存盘函数在这里）
    QTimer            m_saveTimer;           // 20261019 ZJH 停手存盘
    int               m_nSavedChanges = 0;   // 20261019 ZJH 存到了会话的第几次改动
    QString           m_strStatus;           // 20261019 ZJH 最近一次操作的说明
    // ---- 部件 ----
    QToolButton*      m_pBtnUndo = nullptr;
    QToolButton*      m_pBtnRedo = nullptr;   // 20261019 ZJH 重做
    QToolButton*      m_pBtnCut = nullptr;   // 20261019 ZJH 剪切
    QToolButton*      m_pBtnCopy = nullptr;   // 20261019 ZJH 复制
    QToolButton*      m_pBtnPaste = nullptr;   // 20261019 ZJH 粘贴
    QToolButton*      m_pBtnDelete = nullptr;   // 20261019 ZJH 删除
    QCheckBox*        m_pChkGrid = nullptr;   // 20261019 ZJH 显示网格
    QCheckBox*        m_pChkSnap = nullptr;   // 20261019 ZJH 吸附网格
    QSpinBox*         m_pSpinGrid = nullptr;   // 20261019 ZJH 网格大小
    QToolButton*      m_pBtnAlign = nullptr;   // 20261019 ZJH 对齐 ▾
    QToolButton*      m_pBtnZ = nullptr;   // 20261019 ZJH 层次 ▾
    QToolButton*      m_pBtnTidy = nullptr;   // 20261110 ZJH S3：整理
    QVector<QAction*> m_vecActSameSize;       // 20261110 ZJH S2：菜单里的「等宽」「等高」（至少两个选中才可点）
    QVector<QAction*> m_vecActSpace;          // 20261110 ZJH S2：菜单里的「横向等距」「纵向等距」（至少三个选中才可点）
    QToolButton*      m_pBtnFactory = nullptr;   // 20261019 ZJH 恢复出厂
    QToolButton*      m_pBtnZoom = nullptr;   // 20261019 ZJH Q14g：100%（按下 = 1:1）
    QToolButton*      m_pBtnExportTr = nullptr;   // 20261019 ZJH Q14g：导出翻译…
    QToolButton*      m_pBtnImportTr = nullptr;   // 20261019 ZJH Q14g：导入翻译…
    quint64           m_nSessionSerial = 0;   // 20261019 ZJH Q14g 评审 A-S1：第几次打开（文件框开着时会话可能被关了又开：回来核序号，不拿指针地址比）
    QPushButton*      m_pBtnFinish = nullptr;   // 20261019 ZJH 完成
    QTreeWidget*      m_pLibrary = nullptr;   // 20261019 ZJH 控件库
    UiPropertyPanel*  m_pProps = nullptr;   // 20261019 ZJH 属性面板
    QTabBar*          m_pTabs = nullptr;   // 20261019 ZJH 视图页签
    QToolButton*      m_pBtnAddView = nullptr;   // 20261019 ZJH 「+」新视图
    QLineEdit*        m_pRename = nullptr;   // 20261019 ZJH 就地改名的文字框（不在改名时为空）
    UiDesignCanvas*   m_pCanvas = nullptr;   // 20261019 ZJH 工作区
    ElidedChip*       m_pStatus = nullptr;   // 20261019 ZJH 状态行
};

}
