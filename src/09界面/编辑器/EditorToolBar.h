#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 3）：流程编辑器顶栏——与运行画面 TopBar 同高（44px）、同 chip 风格，
// 但按钮集不同（试跑一帧/保存/主题；「应用到运行」20261004 已删，没有 TopBar 的启停/冻结/编辑流程）。同 TopBar 的既有分层
// 原则：本类不认识 Solution/FlowCanvasModel 这些内核/模型类型，只认字符串、布尔值和信号——FlowEditController
// （Task 5）从各自的数据源摘出标量喂给 setXxx，四个按钮点击只转发信号，本类不判断"该不该真的应用/是否有
// 未保存改动"这类业务逻辑，那是 FlowEditController 的事
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>   // 20261021 ZJH Q17-P1：提示区的动作按钮

class QComboBox;        // 20261031 ZJH 前置声明，工位下拉
class QLabel;           // 20261031 ZJH 前置声明，产品名与芯片
class QPushButton;      // 20261031 ZJH 前置声明，各动作按钮
class QTimer;        // 20261031 ZJH 前置声明，提示区自清计时器
class QToolButton;   // 20261021 ZJH Q17-P1：提示区动作按钮

namespace quartz::ui {

class ElidedChip;   // 20260930 ZJH 提示区改用会让路的 chip（见 m_pHint）

// 20261031 ZJH 流程编辑器顶栏：方案名、工位下拉、动作按钮与提示区，只摆部件和转发信号
class EditorToolBar : public QWidget {
    Q_OBJECT
public:
    explicit EditorToolBar(QWidget* pParent = nullptr);  // 20261031 ZJH 构造时摆好全部部件并按当前主题上色

    // 20260907 ZJH 工位下拉；单工位时禁用（简报原话——只有一个选项的下拉点了也换不出别的工位，禁用比留着
    // 一个"看起来能点、点了却什么都不会发生"的控件更诚实，同 TopBar::setRunControlAvailable 的既有取舍思路）。
    // 清空重建期间信号阻塞，重建完成后若非空显式补发一次 stationChanged（首项）——做法与 RailBar::setStations
    // 对首项的处理一致：调用方须先连好 stationChanged 再调本方法，否则这一次补发会被错过
    void setStations(const QStringList& lstStations);
    QString currentStation() const;  // 20261031 ZJH 下拉当前选中的工位名
    // 20261007 ZJH P1-收尾 B7：方案换过（换型 / 导入 / 增删工位）之后重填工位表并定位到 strSelect，**不**发 stationChanged——
    // 与 setStations 的差别就在这：那个是构造时用的，重建完补发一次首项；这里是宿主已经决定好看哪个工位，只把下拉掰过去
    void replaceStations(const QStringList& lstStations, const QString& strSelect);
    // 20261007 ZJH P2-5a 复审 Minor 11：按最长的工位名给下拉定宽（有上限，再长中间省略、悬停看全名）；每次重填后调。
    // 原来交给 QComboBox 缺省的「第一次露面时按内容定宽」，之后导入出长名下拉还是那么窄（截图只剩「WS0-」）
    void fitStationWidth();
    QStringList stations() const;   // 20261007 ZJH B7：下拉此刻列着的工位（按顺序）
    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：工位下拉的可用性，供 FlowEditController 在 ROI 编辑期禁掉
    // 「换工位」这个入口（换了工位画布与面板都会重载，正在编辑的那个 ROI 就提交无门了）。原先 FlowEditController
    // 靠 findChild<QComboBox*> 从外面摸这个下拉，是绕过公开接口的脆弱做法，改成正式方法。
    // **与 setStations 的「工位数 > 1」规则合并**而不是各管各的：两条规则都想说"这个下拉现在能不能点"，
    // 分别 setEnabled 会互相覆盖——单工位方案里外部调一次 setStationEnabled(true) 就会凭空多出一个点了
    // 也换不出别的工位的下拉。本类记住外部的意愿（m_bStationUserEnabled），两条规则取与。
    // 20260909 ZJH U1-d Task 6 修复轮 1（M1）：ROI 编辑期禁「换工位」那个唯一的调用方（FlowEditController::
    // lockEditorUiForSetup）随图上交互一起搬走了，本接口**当前没有生产调用方**。保留而不删：它是"外部能不能
    // 临时禁掉换工位"这个能力本身，将来的锁定场景照样需要（评审裁定：保留接口）。核实过：本仓库当前**没有**
    // 任何调用方，用例也没有（界面部件类没有自动化用例，测试进程只有 QCoreApplication）——如实记着，
    // 免得下一个人按"有用例兜着"去改它的行为
    void setStationEnabled(bool bEnabled);
    // 20260907 ZJH 评审修复轮 1（I3）：程序化把下拉定位到某个工位，**不**发 stationChanged。宿主有两处要
    // 用它——带工位打开编辑器（openStation）、以及"用户切了工位但被草稿三选一挡回来"时把下拉退回原工位；
    // 两处都不是"用户选择"，转发出去会让宿主的 onStationChanged 被自己的还原动作再触发一次（三选一连弹两遍）。
    // 表里没有这个工位时什么都不改，不把下拉定位到一个不相干的项
    void setCurrentStation(const QString& strStation);
    // 20260907 ZJH 评审修复轮 1（M3）：方案名 chip。Task 4 按版面把这颗 chip 摆出来了但没给 setter
    // （当时 Produces 接口与 Task 5 消费清单都没列），于是它一直显示占位文案——T7 截图会看到一颗空 chip。
    // 本方法把它填上；名字为空时显示「未命名」，不留空 chip
    void setSolutionName(const QString& strName);
    // 20261004 ZJH setApplyPending（「应用到运行」高亮）随按钮一起删了：画布改了就自动同步进方案
    // 20260909 ZJH U1-d Task 3：「试跑一帧」按钮的可用性。为什么需要它——试跑改成本地执行（LocalFlowRunner
    // 派工作线程跑一遍草稿）之后，一次试跑从点下去到出结果之间有一段真实的等待（instantiate 可能触发形状匹配
    // 训练，秒级起步）。这段时间按钮必须禁用：本地执行器忙则忽略新请求，按钮还亮着只会让用户连点几次却毫无
    // 反应，以为程序死了
    void setTrialRunEnabled(bool bEnabled);
    // 20260907 ZJH 右侧提示区；bError 真时用 colorNg 显示，5 秒后自动清空（QTimer 单次触发，每次调用本方法重置计时）
    void setHint(const QString& strText, bool bError);
    // 20260909 ZJH U1-d 终审修复波（I3）：bSticky 重载。本地执行改造后「试跑中…」/「运行到「X」…」这类提示
    // 可能要挂几十秒（形状匹配训练秒级起步），原先一律 5 秒自清，用户还没等到结果提示已经先没了，只剩一个
    // 灰按钮，像卡死。bSticky 为真时不启动 5 秒计时器（并停掉可能已在跑的那个），提示会一直挂着，直到下一次
    // setHint 调用换掉它——调用方（FlowEditController::runLocal）负责在结果回来后再调一次两参版本，把行为交还给
    // 自动清空；本类不替调用方猜"这次是不是该恢复自动清空"
    void setHint(const QString& strText, bool bError, bool bSticky);
    // 20260926 ZJH P3 复查 R16：提示区此刻挂的是不是一条 sticky 提示（还没被任何一次 setHint 换掉）。
    // 全项目只有「运行中」那一句是 sticky，所以它为真 = 运行提示还挂着。在途结果被作废时，调用方靠它判断
    // 要不要自己说一句结论——换工位 / 换型这类作废不写提示区，不说的话「运行到「X」…」会一直挂着
    bool hintSticky() const { return m_bHintSticky; }
    // 20261010 ZJH Q1-13：提示区此刻的全文（用例核对「装配主干锁定」那句用；没有提示时为空）
    QString hintText() const;
    bool hintIsError() const { return m_bHintError; }   // 20261101 ZJH P1-3：用例看此刻挂的是不是红字（拒绝 / 失败）
    const QLabel* hintLabel() const;                    // 20261101 ZJH P1-4：用例看提示区实际摆出来的字（换没换行、省没省略）与尺寸
    // 20261021 ZJH Q17-P1（设计 R1）：提示区右边挂一个动作按钮（如引用闸拦下后的「仍然写入」）。挂上的这条提示不再 5 秒自清；
    // 任何一次 setHint 都会摘掉按钮（按钮只属于它旁边那句话）。点了先摘按钮再调 fn
    void setHintAction(const QString& strText, std::function<void()> fn);
    QString hintActionText() const;    // 20261021 ZJH 用例看：此刻挂着的动作按钮文字（没有 = 空）
    bool triggerHintAction();          // 20261021 ZJH 用例口：点动作按钮（没有 = 假）
    void clearHintAction();            // 20261021 ZJH Q17 评审 A-4：只摘动作按钮（提示字留着）——换工位 / 换型 / 撤销时作废
    void addTrailingWidget(QWidget* pWidget);   // 20261021 ZJH Q17-P3：行尾（主题按钮左边）挂宿主的部件（调机态的判定小块）；换父到本条
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1「步骤条行」）：行首挂宿主的部件（检测工位调机态的步骤条）；换父到本条。
    // 露不露归宿主（装配排法藏着：那一行照旧）
    void addLeadingWidget(QWidget* pWidget);
    // 20261103 ZJH S1b：检测模式——这一行改成「步骤条 + 右端按钮」：藏方案标签、工位下拉（顶栏与左栏已有）、「＋ 新建装配工位」（并进工位列表「加工位 ▾」）、
    // 精度体检（进「运行」步骤页）、添加工具…（挪到工具库标题条）。提示区留着（编辑器的反馈通道：被钳值、拒绝原因都走它；本来就省略 + 悬停全文、不撑最小宽）。
    // 缺省假 = 旧样子（装配排法照旧）；切回假时各按钮按自己原来的规则回来（新建装配 / 精度体检照 setNewAssemblyEntry / setPrecisionEntry 最近一次的意愿）
    void setInspectionMode(bool bOn);
    bool inspectionMode() const { return m_bInspectionMode; }   // 20261103 ZJH 用例看
    // 20261103 ZJH S1b：「运行」步骤页的「试跑一帧」走这里——与点顶栏那颗同一条路（按钮灰着 / 藏着时 click 不做事，同快捷键的规则）
    void requestTrialRun();
    bool trialRunEnabled() const;   // 20261103 ZJH 「试跑一帧」此刻可不可点（步骤页那颗跟着）
    QString trialRunText() const;   // 20261103 ZJH 「试跑一帧」此刻的字（真发开着是「试跑一帧（真发）」）

    // 20260922 ZJH **嵌入模式**（窗口收敛 D1 第②步）：本工具栏不再是一个独立窗口的顶栏，
    // 而是摆在运行画面调机态中央区的一条。此时两样东西是重复的，要收掉：
    //   · 「Quartz 编辑器」品牌字——主窗口顶栏左上角已经有「Quartz」了，同屏两个品牌只会让人以为开了两个程序；
    //   · 主题切换按钮——主顶栏右侧那颗 ☾ 已经管着全局主题，同屏两颗管同一件事，点哪颗都对但看着像坏了。
    // 其余（方案 chip / 工位下拉 / 四颗动作键 / 提示区）原样留着——提示区尤其要留，
    // 主顶栏没有提示区，编辑器那一整套人话反馈（成环拒绝、重名、正在应用…）全靠它
    void setEmbedded(bool bEmbedded);

    // 20260927 ZJH ③ P3（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：「试跑真发」开关。
    // 按下去只发 liveToggleRequested（想打开 / 想关闭），**按钮自己不改自己的按下态**——打开要过口令复核、确认框，
    // 起池还可能失败，真正的状态由控制器 setLiveState 回写，界面永远与「试跑池在不在」一致。
    // 不可用时（从机进程 / 组合根没接通）置灰，提示说原因
    void setLiveSwitchAvailable(bool bAvailable, const QString& strWhyNot);
    // 开着：按钮按下 + 红色芯片「真发已开 · 主站 N 条 / 已连 M 条」+ 试跑按钮字样「试跑一帧（真发）」；关着：全部收起。
    // 芯片用 ElidedChip（运行时文字会变长，普通 QLabel 会把全屏主窗口撑出屏幕——项目已踩过两次）
    void setLiveState(bool bOn, const QString& strStatus);
    // 20261021 ZJH Q17 交测后用户 21:31：装配节点工作区不试跑——藏掉「试跑一帧」「试跑真发」（真发开着时的红色芯片照常显示：那是警告）
    void setTrialButtonsVisible(bool bVisible);
    bool trialButtonsShown() const;   // 20261021 ZJH 用例看
    // 20261102 ZJH 钉图 P4a（用户 11-02「调机画面放个可见开关」）：「试跑一帧」旁的「改了就跑」开关——与系统设置「改参后自动重跑」同一个设置。
    // 按下去只发 autoRunToggled（想开 / 想关），按下态由宿主 setAutoRunState 回写（同「试跑真发」：界面永远与设置一致）
    void setAutoRunState(bool bOn);
    bool autoRunChecked() const;      // 20261102 ZJH 用例看
    // 20261011 ZJH Q2e-T6：工位下拉旁「＋ 新建装配工位」（调机态的工位清单就是这个下拉——设计 §4.1「左栏工位清单底下」在调机态的落点）。
    // bVisible = 接了向导页且有「编辑流程」能力；strResume 非空 = 有进行中的向导（字改成「装配向导：<名>」，点了接着做）
    void setNewAssemblyEntry(bool bVisible, const QString& strResume);
    // 20261012 ZJH Q6-T7：「精度体检」入口（紧跟「＋ 新建装配工位」；接了体检页且有「做标定」能力才露）。顶栏本身已满，入口放这里
    void setPrecisionEntry(bool bVisible);

signals:
    void stationChanged(const QString& strStation);  // 20261031 ZJH 用户在下拉里换了工位、或 setStations 补发首项时发，带工位名
    // 20260914 ZJH M1-T3（学基恩士 K3）：「添加工具」——按目的选工具的对话框入口。工具箱树照旧可拖，
    // 这颗按钮是给不知道该拖哪个的人用的
    void addToolClicked();
    void trialRunClicked();                 // 20261031 ZJH 点「试跑一帧」或按快捷键时发
    void saveClicked();                     // 20261031 ZJH 点「保存」或按快捷键时发
    void themeClicked();                    // 20261031 ZJH 点「主题」按钮时发，是否切换由宿主决定
    void liveToggleRequested(bool bWant);   // 20260927 ZJH ③ P3：用户点了「试跑真发」：想打开（真）/ 想关闭（假）
    void autoRunToggled(bool bWant);        // 20261102 ZJH 钉图 P4a：用户点了「改了就跑」：想开（真）/ 想关（假）
    void newAssemblyRequested();            // 20261011 ZJH Q2e-T6：用户点了「＋ 新建装配工位」/「装配向导：<名>」
    void precisionCheckRequested();         // 20261012 ZJH Q6-T7：用户点了「精度体检」
    // 20261103 ZJH S1b：「试跑一帧」的可点 / 字变了（试跑中灰、真发开着改字）——「运行」步骤页那颗跟着
    void trialStateChanged(bool bEnabled, const QString& strText);

private:
    void refreshLiveLook();       // 20260927 ZJH ③ P3：开关与芯片的红色随主题换（令牌取色，不写死）
    void refreshTitleColor();     // 产品名用 colorAccent，主题切换要跟着换（同 TopBar::refreshTitleColor）
    void refreshHintColor();      // 提示文字色：bError 时 colorNg，否则回退默认次文字色
    void refreshThemeGlyph();     // 「主题」按钮的 ☾/☀ 字样，依赖当前令牌的 kind（同 TopBar::refreshThemeGlyph）

    QLabel*      m_pTitle        = nullptr;   // 产品名「Quartz 编辑器」
    // 20260907 ZJH 方案名 chip：简报 Step 3 版面元素之一。Task 4 当时只把版面位置摆出来、没给 setter
    // （Produces 接口与 Task 5 消费清单都没列），一直显示占位文案。
    // 20260907 ZJH 终审 m（注释订正）：这段原文还写着"等以后哪个任务确实需要……再补一个 setSolutionName 之类的
    // 公开方法"，但修复轮 1（M3）已经把 setSolutionName 补上了（见上方公开区），FlowEditController 构造时就会调它。
    // 与代码脱节的旧措辞在此订正：本 chip 现在由 setSolutionName 填写，占位文案只在没人调过它时才看得到
    ElidedChip*  m_pSolutionChip = nullptr;   // 20261011 ZJH Q2c 评审 F19：方案名长度不可控（还带「（已保护）」）——会让路，不撑宽窗口
    QComboBox*   m_pStations     = nullptr;   // 20261031 ZJH 工位下拉
    // 20260907 ZJH 外部（FlowEditController）最近一次 setStationEnabled 的意愿；与「工位数 > 1」取与才是下拉的
    // 真实可用性。缺省真：没人调过 setStationEnabled 时行为与本方法加进来之前完全一致
    bool         m_bStationUserEnabled = true;
    QPushButton* m_pBtnNewAsm    = nullptr;   // 20261011 ZJH Q2e-T6：工位下拉旁「＋ 新建装配工位」（缺省藏）
    QPushButton* m_pBtnPrecision = nullptr;   // 20261012 ZJH Q6-T7：「精度体检」入口（缺省藏）
    QPushButton* m_pBtnAddTool   = nullptr;   // 20260914 ZJH M1-T3：「添加工具」，摆在「试跑一帧」左边
    QPushButton* m_pBtnTrial     = nullptr;   // 20261031 ZJH 「试跑一帧」按钮
    QPushButton* m_pBtnAutoRun   = nullptr;   // 20261102 ZJH 钉图 P4a：「改了就跑」开关（按下态只由 setAutoRunState 改）
    QPushButton* m_pBtnSave      = nullptr;   // 20261031 ZJH 「保存」按钮
    QPushButton* m_pBtnTheme     = nullptr;   // 20261031 ZJH 「主题」按钮，嵌入主窗口时藏起
    ElidedChip*  m_pHint         = nullptr;   // 20260930 ZJH 提示区：住在工位下拉与按钮之间吃伸缩空间，长句省略，不撑宽工具条
    QTimer*      m_pHintTimer    = nullptr;   // 提示区 5 秒自清（单次触发）
    QToolButton* m_pHintAction = nullptr;   // 20261021 ZJH Q17-P1：提示区右边的动作按钮（没有动作时藏着）
    std::function<void()> m_fnHintAction;         // 20261021 ZJH Q17-P1：动作
    bool         m_bHintError    = false;   // 20261031 ZJH 当前提示是否按错误色显示
    bool         m_bHintSticky   = false;   // 20260926 ZJH R16：当前提示是 sticky 版写的（见 hintSticky）
    QPushButton* m_pBtnLive      = nullptr;   // 20260927 ZJH ③ P3：「试跑真发」开关（可按下，按下态只由 setLiveState 改）
    QLabel*      m_pLiveChip     = nullptr;   // 20260927 ZJH ③ P3：开着时的红色芯片（ElidedChip，这里只存基类指针）
    bool         m_bLiveOn       = false;     // 20260927 ZJH ③ P3：控制器回写的真实状态（按钮被点后恢复成它）
    bool         m_bInspectionMode = false;   // 20261103 ZJH S1b：检测模式（藏方案标签、工位下拉、新建装配、精度体检、添加工具）
    bool         m_bNewAsmWanted = false;     // 20261103 ZJH S1b：宿主最近一次 setNewAssemblyEntry 要不要露（退出检测模式时照它回来）
    bool         m_bPrecisionWanted = false;  // 20261103 ZJH S1b：宿主最近一次 setPrecisionEntry 要不要露（同上）
    void emitTrialState();                    // 20261103 ZJH S1b：「试跑一帧」的可点 / 字变了，发 trialStateChanged
};

}
