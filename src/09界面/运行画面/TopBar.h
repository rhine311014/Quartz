#pragma once
#include "LineStateView.h"   // 20261015 ZJH Q13a-T5：运行态 chip 与启停按钮的显示（setLineView 的参数类型）
#include <QString>
#include "StepGate.h"   // 20260914 ZJH 三态轮换：setViewMode 的参数类型
#include <QVector>      // 20261029 ZJH P3 终审修 F1：能收字的按钮表
#include <QWidget>

class QLabel;           // 20261031 ZJH 前向声明：产品名标签
namespace quartz::ui { class ElidedChip; }   // 20260920 ZJH 会让路的 chip（见 ElidedChip.h 的头注）
class QPushButton;      // 20261031 ZJH 前向声明：顶栏各个动作按钮
class QButtonGroup;     // 20261031 ZJH 前向声明：生产 / 调机两态的互斥分组
class QComboBox;   // 20260914 ZJH M1-T2：换型下拉，只在 .cpp 里 new
class QTimer;      // 20261031 ZJH 前向声明：本类成员里已没有定时器，留着不影响编译

namespace quartz::ui {

// 20260907 ZJH 顶栏（U1 设计 §6.1 五区布局之一，Task 4 里固定高 44）：产品名/方案名/工位/运行态/相机链路这些
// 状态展示 + 启停/实时·单帧/下一帧/编辑流程/主题几个动作按钮。本类不认识 Solution/RecordView 这些内核类型，
// 只认字符串和布尔值——外层（RunWindow）从各自的数据源摘出标量喂给 setXxx，各动作只转发信号，不自己执行
// 任何业务逻辑（连"主题"按钮点了都不直接调 Theme::toggle()，交给外层接线，本类只负责喊一声"有人点了"）
// 20260907 ZJH U1-c Task 2（简报 §Produces）：原「冻结」单按钮换成「实时/单帧」两段互斥开关 + 「下一帧」，
// 支持逐帧步进这个新工作流。
// 20260907 ZJH U1-c Task 3：Task 2 期间为过渡而保留的旧 setFrozen()/freezeToggled() 已按计划删除——RunWindow
// 这一侧改接 setViewMode()/viewModeToggled()（"实时/单帧"是模式，不是"冻不冻"这个布尔；09-14 两段开关并成一个三态轮换按钮后，
// 信号换成 viewModeCycleClicked()，viewModeToggled() 已删），两套接口并存只会让
// 读代码的人分不清哪一套才是真的在驱动画面
class TopBar : public QWidget {
    Q_OBJECT
public:
    explicit TopBar(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建顶栏全部 chip 与按钮
    // 20260907 ZJH U1-a Task 4：strTooltip 缺省空串——旧版状态栏基串里的"插件 已加载 N 跳过 M"在五区布局里
    // 没有单独的地方摆一整张插件表，改挂在这颗方案 chip 的 tooltip 上（决议原文）。放进 setSolutionName 而不是
    // 另开一个 setSolutionTooltip：名字和提示是同一次"这是哪份方案"更新一起发生的，没有必要拆成两次调用
    void setSolutionName(const QString& strName, const QString& strTooltip = QString());
    // 20261011 ZJH Q2c-T11 方案保护：方案名后的「已保护」小标签（会让路）；bUnlocked = 本会话解过锁（提示里说）
    void setProtectedMark(bool bProtected, bool bUnlocked);
    QString protectedMarkText() const;   // 用例：此刻露面的小标签文字（藏着交回空）
    void setStation(const QString& strStation, const QString& strTriggerMode);  // 20261031 ZJH 工位 chip：「工位名 · 触发模式」
    void setRunning(bool bRunning);                              // 同步「启动/停止」按钮文字与运行态 chip
    // 20261015 ZJH Q13a-T5：按产线运行时的状态摆运行态 chip（圆点、文字、控制方后缀、色调、tooltip）与启停按钮（字样、可用、提示）。
    // 设过之后 setRunning 不再改它们（运行时是唯一事实来源，见 LineStateView）
    void setLineView(const LineViewState& view);
    QString runChipText() const;                                 // 20261015 ZJH 用例：运行态 chip 此刻的纯文字（去掉富文本）
    QWidget* runChipWidget() const;                              // 20261015 ZJH RunWindow 在它下面弹菜单
    QComboBox* recipeCombo() const { return m_pRecipeCombo; }    // 20261015 ZJH Q13b 用例：配方下拉（远程换型后选中项跟上）
    QPushButton* runButton() const { return m_pBtnRun; }         // 20261015 ZJH 用例：启停按钮（字样、可用）
    // 20261022 ZJH 界面 P1-d（docs/界面审核-2026-10-22.md）：「单次」按钮——运行态菜单里的「运行一次」原来藏在像标签的 chip 里，提到顶栏一键可达。
    // 能不能按、悬停说明由 RunWindow 按 lineWidgetStateOf 给（与运行态菜单、绑定控件「单次」同一份规则）
    void setSingleRunState(bool bEnabled, const QString& strTip);
    QPushButton* singleRunButton() const { return m_pBtnSingle; }   // 20261022 ZJH 用例：「单次」按钮（可用、可见）
    // 20261022 ZJH 界面 P1-b：顶栏报警徽标「⚠ 报警 N」——N = 未确认条数；0 时藏起；有错误级的用红、只有警告用黄。点它 RunWindow 切到右栏报警页
    // （画面上没有报警页时弹一个小菜单：最近几条 + 全部确认）
    void setAlarmState(int nUnacked, bool bError);
    QString alarmChipText() const;                                  // 20261022 ZJH 用例：徽标此刻的文字（藏着交回空）
    QWidget* alarmChipWidget() const;                               // 20261022 ZJH RunWindow 在它下面弹菜单
    // 20261028 ZJH P3-c：相机链路 chip 与 SPC 判异提示挪到状态栏（StatusFooter::setCameraLink / showSpcHint），顶栏只放能点的
    void setRunControlAvailable(bool);                            // false 隐藏启动/停止按钮
    // 20260907 ZJH 简报 §Produces：程序化设置视图模式按钮的外观（09-14 起是一个按钮轮换三态，参数是 StepGate::Mode，见下一段），
    // 只摆外观、不发信号（原两段开关的 viewModeToggled 已删）；单帧态时一并显示「下一帧」，
    // 其余态隐藏（不是禁用——同 setRunControlAvailable 隐藏启动按钮那处注释同一条道理：实时态下"下一帧"
    // 这个动作压根不该存在，不是暂时不能点）
    // 20260914 ZJH 用户 09-14 反馈重做：原来是「实时/单帧」互斥两段，改成**一个按钮轮换三态**。
    // 本方法只摆外观、不发信号——"按了"与"切成了"必须分开（预览要抢相机，可能切不成）
    void setViewMode(StepGate::Mode mode);
    static QString viewModeLabel(StepGate::Mode mode);   // 按钮上的字：**当前是什么态**，不是"按下去变成什么"
    static QString viewModeHint(StepGate::Mode mode);    // tooltip：当前态 + 按下去变成什么 + 代价

    // 20260914 ZJH M1-T1（D1：三窗口收敛为一主窗口）：程序化同步「运行 / 设置」两段的按下态。
    // **不回发 appModeToggled**，同 setViewMode 的既有约定——回发会让"界面在同步自己"与"用户点了"
    // 在槽里分不开，接线方只能加标志位去猜
    void setAppMode(bool bSetup);

    // 20260914 ZJH M1-T2（D4）：换型下拉的内容。**只收一串显示文字与一个下标**，不收 vision::RecipeInfo——
    // 顶栏的职责是"把这些字摆出来、报告用户点了第几个"，把方案库的数据结构拖进来会让它跟着内核一起变动。
    // 编号与路径的对应由 RunWindow 那一侧按同一个下标查表，两边共用的只有"顺序"这一个约定
    // 20261024 ZJH P2-a4：配方下拉现在只列当前方案（流程）的配方——没打开方案时列全部；调机态且开着方案时末尾多一项「＋ 新建配方…」（setNewRecipeAvailable）
    void setRecipes(const QStringList& lstLabels, int nCurrentIndex);
    // 20261024 ZJH P2-a4「方案 ▾」：方案库里的方案（流程；老格式单文件方案归成一项）+ 末尾「＋ 新建方案…」；nCurrentIndex = 开着的那个（-1 = 没打开方案）。
    // 方案库空 = 不摆（那时 a2 的「新建方案…」按钮占这个位置）；也是「方案库空不空」的唯一来源（配方管理、新建方案按钮都看它）
    void setSolutions(const QStringList& lstLabels, int nCurrentIndex);
    void setNewRecipeAvailable(bool bAvailable);   // 20261024 ZJH P2-a4：开着方案才能新建配方（临时空方案没有流程可挂）；露面还要调机态
    QComboBox* solutionCombo() const { return m_pSolutionCombo; }   // 20261024 ZJH 用例：方案下拉
    void setRecipeSwitchEnabled(bool bEnabled);   // 换型进行中禁掉，防连点撞进上一次的停机/装配中间
    // 20261024 ZJH P2-a2：「新建方案…」入口有没有（RunWindow 接上方案库才有）。露面 = 有入口 **且** 方案库是空的——
    // 这台机器上还没有方案时它占下拉与「配方…」的位置（两态都露：没有方案时生产态也无事可做）；有了方案库它让开（a4 收进顶栏「方案」菜单）
    void setNewSolutionAvailable(bool bAvailable);
    // 20261102 ZJH P4-1（用户 11-01 现场走查第 1 条「新建方案入口藏着」）：有没有方案库可落文件（RunWindow 接上方案库才有）。
    // 有了它，调机态顶栏一直露「新建方案…」（开着方案时也露）；生产态照旧只在「没打开方案且方案库空」时露
    void setNewSolutionEntry(bool bEntry);
    QPushButton* newSolutionButton() const { return m_pBtnNewSolution; }   // 20261024 ZJH 用例：「新建方案…」（可见、点）
    // 20260914 ZJH Run 态"一个改参入口都没有"那条硬约束的**第一道**闸：把「编辑流程」「模板设置」
    // 整个藏起来（setVisible 而不是 setEnabled——禁用的按钮还看得见、还能被程序化 click()）。
    // 第二道闸在各入口函数自己那里再判一次 AppMode，两道都要：按钮不是唯一的入口
    // 20260930 ZJH P2 订正：「模板设置」已移出这道闸——用户 09-30 要求生产界面能直接改模板，它两态都在，只靠权限门（「改参数」）
    void setEditEntriesVisible(bool bVisible);
    // 20260922 ZJH **窗口收敛 D1 第②步：收掉「编辑流程」那颗按钮**。
    // 它原来的作用是"弹出编辑器窗口"，而编辑器现在就摆在调机态的中央区——
    // 用户按下「调机」的同一刻就已经看着它了，再留一颗按钮只会让人问"那这颗是干嘛的"。
    // 做成开关而不是直接删，是为了第②步随时能退回去（组合根没调用 setFlowEditor 时它照旧有用）
    void setEditFlowEntryVisible(bool bVisible);
    // 20260915 ZJH M8-T1：当前用户 chip（"工程师 · eng"）与登录/注销按钮的文字。缺省操作员时按钮写「登录」，否则「注销」
    void setUser(const QString& strName, const QString& strRole, bool bLoggedIn);
    void setVersionText(const QString& strText);   // 20260915 ZJH M8-T4：产品名旁的版本 chip「v0.1 · 哈希」，点它开关于框
    void setNextFrameEnabled(bool bEnabled);   // 「下一帧」按钮可用性；可见性由 setViewMode 单独控制，两者是两件事
    // 20260909 ZJH U1-d Task 6（设计 §5.3）：「模板设置」按钮的可用性。**禁用而不是隐藏**——与
    // setRunControlAvailable/setViewMode 那两处"隐藏"的场景不同：那两处说的是"这个动作在这个场景压根不存在"，
    // 而这里的动作一直存在，只是**此刻还没选中节点**、无从知道要设置哪一个。灰着的按钮正好告诉操作员
    // "点一个节点就能用"，藏起来反而让人找不到这个功能。缺省禁用（构造完还没有任何选中）
    void setNodeSetupEnabled(bool bEnabled);
    // 20261011 ZJH Q2c-T9：调机态子页「工作台 | 模板制作」两段切换。有模板制作页才露面（setSetupPagesAvailable），
    // 露面时调机态把「模板设置」藏起来（模板制作页取代它）；生产态照旧只有「模板设置」（Q3 换成 A 面就地改）
    void setSetupPagesAvailable(bool bAvailable);
    void setSetupPage(int nPage);   // 程序化同步两段的按下态（不发信号）；20261102 ZJH 按 RunWindow 的页号（0 工作台、1 模板制作、4 界面、6 设备）
    // 20261025 ZJH P2-b（设计 2026-10-25-quartz-p2b-undo-design.md P2b-5 / P2b-7）：「↶ 撤销」「↷ 重做」。露面 = 有方案会话（RunWindow 接上才有）**且** 调机态；
    // 生产态藏起（栈不清，回到调机态还能撤）。能不能按、悬停写哪一步由 RunWindow 按会话给
    void setUndoAvailable(bool bAvailable);
    void setUndoState(bool bCanUndo, const QString& strUndoText, bool bCanRedo, const QString& strRedoText);  // 20261031 ZJH 两颗按钮能不能按、悬停里写撤销 / 重做的是哪一步
    QPushButton* statsButton() const { return m_pBtnStats; }   // 20261109 ZJH CPK 统计 P3 用例：「统计」入口
    QPushButton* undoButton() const { return m_pBtnUndo; }   // 20261025 ZJH 用例
    QPushButton* redoButton() const { return m_pBtnRedo; }   // 20261025 ZJH 用例
    // 20261029 ZJH P3 终审修 F1（用户 10-29「退出键出屏幕了」）：顶栏按宽度让路。宽度够时保持「图标加字」（用户 10-28 选的原型 A）；
    // 不够时先让会让路的条（方案 / 工位 / 用户…）省略到 kChipComfortPx，还不够再按级收字：
    // 20261102 ZJH P4-5（用户 11-01 现场走查第 14 条）：1 级 = 其余带字按钮（生产 / 调机 / 单次 / 下一帧 / 新建方案）只留图标，
    // 2 级 = 调机态页面入口与「编辑流程」「模板设置」缩短字（长名截成开头加省略号），不收成只有图标（原来 1 级就收成图标，不认识图标就点错）；
    // 3 级（P4-5 补）= 挤紧：项间隔 8 → 4、「新建方案…」并进「方案 ▾」下拉、版本只写号、藏产品名（页面入口的字不动；两个下拉的宽由样式下限定，收不窄）。
    // 收了字的名字一直在悬停提示与无障碍名里
    QSize minimumSizeHint() const override;   // 顶栏能让到的最窄：各条省略到最短、能收的字全收（窗口最小宽按它算，不按「全带字」）
    int compactLevel() const { return m_nCompact; }   // 20261029 ZJH 用例：此刻收到第几级（0 = 全带字）

protected:
    bool event(QEvent* pEvent) override;               // 20261029 ZJH 布局重算之后重选收字级别（按钮显隐、条换字都会走到这里）
    void resizeEvent(QResizeEvent* pEvent) override;   // 20261029 ZJH 宽度变了重选收字级别

signals:
    void runToggleClicked();   // 20261031 ZJH 用户点了「启动 / 停止」（启停由 RunWindow 裁决）
    void runChipClicked();   // 20261015 ZJH Q13a-T5：点了运行态 chip（RunWindow 弹接管 / 交还 / 复位 / 停机菜单）
    void singleRunClicked();   // 20261022 ZJH 界面 P1-d：点了「单次」（RunWindow 走 requestSingleRun，与运行态菜单「运行一次」同一条路）
    void alarmChipClicked();   // 20261022 ZJH 界面 P1-b：点了报警徽标（RunWindow 切到右栏报警页 / 弹小菜单）
    // 20260914 ZJH 用户点了那个轮换按钮。**不带目标态**：切成哪一态由 RunWindow 按 StepGate::nextMode 算，
    // 而且它还要裁决"切得成切不成"（预览要抢相机）。顶栏若自己算好目标态发出来，就等于替它做了一半决定
    void viewModeCycleClicked();
    void uiEditClicked();   // 20260914 ZJH 用户 09-14 要求的「界面」入口：现场自定义画面布局
    void calibClicked();    // 20260915 ZJH M5-T2：「标定」入口，为当前工位开标定向导；只在调机态出现
    void deviceClicked();   // 20260929 ZJH M9 C4b：「设备」入口（相机参数、预览、工位的相机与触发）；只在调机态出现
    // 20260914 ZJH 用户真的点了「运行」/「设置」某一段时发；setAppMode() 程序化调用不发
    void appModeToggled(bool bSetup);
    // 20260914 ZJH 用户在换型下拉里**亲手选了**第 nIndex 项。程序化 setCurrentIndex 不发
    // （本类订阅的是 QComboBox::activated，它只由用户选择触发）——换型会停产线，
    // 绝不能被一次界面自我同步误触发
    void recipeIndexSelected(int nIndex);
    // 20260922 ZJH 用户点了「配方…」：打开配方管理（新建 / 另存为 / 重命名 / 删除）。
    // 顶栏只负责报「点了」，具体干什么是 RunWindow 的事——它才认识 RecipeManager 与权限闸
    void recipeManageClicked();
    void newSolutionClicked();   // 20261024 ZJH P2-a2：点了「新建方案…」（RunWindow 过权限闸后开「新建方案」框）；P2-a4 方案下拉的「＋ 新建方案…」也发它
    void solutionIndexSelected(int nIndex);   // 20261024 ZJH P2-a4：用户在方案下拉里亲手选了第 nIndex 个方案（RunWindow 换到它的第一份配方）
    void newRecipeClicked();                  // 20261024 ZJH P2-a4：用户选了配方下拉末尾的「＋ 新建配方…」
    void nextFrameClicked();                  // 20261031 ZJH 用户点了「下一帧」（只在单帧态可见）
    void editFlowClicked();                   // 20261031 ZJH 用户点了「编辑流程」
    // 20260909 ZJH U1-d Task 6：「模板设置」——为当前选中的工位/节点做模板（20261111 ZJH S5：原来写「打开独立的节点设置窗口」，窗口已撤，
    // 现在 RunWindow 进调机态、把这个节点摆到模板页或工作台）。本类不知道
    // 当前选中的是谁（那是 RailBar 的事实），只喊一声"有人点了"，由 RunWindow 补上工位/节点再转发出去，
    // 同 editFlowClicked 的既有分层
    void nodeSetupClicked();
    void setupPageSelected(int nPage);   // 20261011 ZJH Q2c-T9：用户点了「工作台」(0) /「模板制作」(1)
    void themeToggleClicked();           // 20261031 ZJH 用户点了「主题」（深浅切换由外层接线做）
    void exitClicked();       // 20260916 ZJH 用户要求：主窗口去掉系统标题栏、开机全屏，退出改由顶栏这颗按钮发起
    void settingsClicked();   // 20260909 ZJH 「设置」按钮：打开系统设置对话框（启动后自动运行等），RunWindow 转发给 main.cpp
    void statsClicked();      // 20261109 ZJH CPK 统计 P3：「统计」按钮：RunWindow 开统计页
    void loginClicked();      // 20260915 ZJH M8-T1：「登录 / 注销」按钮：RunWindow 转发给 main.cpp（它认识用户表）
    void aboutClicked();      // 20260915 ZJH M8-T4：版本 chip 被点：RunWindow 开关于框
    void undoClicked();       // 20261025 ZJH P2-b：点了「↶ 撤销」（闸与执行在 RunWindow / 会话）
    void redoClicked();       // 20261025 ZJH P2-b：点了「↷ 重做」

protected:
    // 20260925 ZJH A1：吞掉配方下拉**未展开**时的滚轮。Qt 的 QComboBox::wheelEvent 在未展开时会换项
    // 并 emitActivated——鼠标划过顶栏滚一格就停线换型。理由详见构造函数里配方下拉那段注释
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;

private:
    // 20260922 ZJH 配方管理按钮的可见性 = 调机态 **且** 方案库非空。两个条件各自在不同时机确定，
    // 所以抽成一处、两边各调一次——谁后到谁把结论补齐，不依赖调用顺序
    void syncRecipeManageVisible();
    void refreshTitleColor();     // 产品名用 colorAccent，主题切换要跟着换
    void refreshRunChip();        // 运行态 chip 的圆点颜色 + 「启动/停止」按钮文字，依赖 m_bRunning 与当前令牌
    void refreshThemeGlyph();     // 「主题」按钮的图标（月亮 / 太阳），依赖当前令牌的 kind（20261028 ZJH P3-c：原 ☾/☀ 字形）
    void refreshRunButtonLook(vision::LineCommand eCmd);   // 20261028 ZJH P3-c：启停按钮按要发的命令换图标与语气（启动绿、停止红、其余普通）
    void refreshPageChecks();     // 20261102 ZJH 调机态页面入口按当前页按下（工作台 / 模板制作 / 界面 / 设备）
    void syncSegments();          // 20261028 ZJH P3-c：分段组里只给露面的按钮排首 / 中 / 尾（圆角接缝）
    // 20260907 ZJH 「实时/单帧」两段谁选中就给谁 QSS 的 [primary="true"]（QPushButton:checked 已经会把底色
    // 变成 colorPrimary，但文字色不会跟着变，primary 属性额外把文字钉成 colorOnAccent，同 EditorToolBar::
    // setApplyPending 的既有 unpolish/polish 手法）；setViewMode() 与用户点击两条路径都要调，两个按钮都要过一遍
    void refreshViewModeStyle();
    void refreshAppModeStyle();   // 20260914 ZJH 两段谁选中给谁 [primary="true"]，同 refreshViewModeStyle

    QLabel*      m_pTitle       = nullptr;   // 产品名「Quartz」
    ElidedChip*  m_pSolutionChip = nullptr;  // 方案名（只读，tooltip 上挂着插件加载明细）
    ElidedChip*  m_pProtectChip = nullptr;   // 20261011 ZJH Q2c-T11「已保护」（方案受口令保护时露面）
    QComboBox*   m_pRecipeCombo  = nullptr;         // 20261031 ZJH 换型用的配方下拉
    QPushButton*    m_pBtnRecipeManage = nullptr;   // 20260922 ZJH 配方管理入口，调机态才可见
    // 20260922 ZJH 方案库里有没有东西。**不能用 m_pRecipeCombo->isVisible() 代替**：
    // 部件在窗口 show() 之前 isVisible() 一律为假，而 setEditEntriesVisible 在构造期就会被调一次，
    // 于是那颗按钮从头到尾没露过面——复审查出来的真缺陷，整个配方管理功能因此压根点不开
    bool            m_bHasRecipes = false;
    QPushButton*    m_pBtnNewSolution = nullptr;          // 20261024 ZJH P2-a2：「新建方案…」（方案库空时露面）
    QComboBox*      m_pSolutionCombo = nullptr;           // 20261024 ZJH P2-a4：「方案 ▾」
    QStringList     m_lstSolutionLabels;                  // 20261024 ZJH P2-a4：方案下拉的方案（不含末尾「＋ 新建方案…」）
    int             m_nSolutionCur = -1;                  // 20261024 ZJH P2-a4：开着的方案（-1 = 没打开）
    QStringList     m_lstRecipeLabels;                    // 20261024 ZJH P2-a4：配方下拉的配方（不含末尾「＋ 新建配方…」）
    int             m_nRecipeCur = -1;                    // 20261024 ZJH P2-a4：开着的配方（-1 = 不在列表里）
    bool            m_bNewRecipeAvailable = false;        // 20261024 ZJH P2-a4：开着方案（能新建配方）
    void refillSolutionCombo();                           // 20261024 ZJH P2-a4：按记下的表重灌方案下拉（不发信号）
    void refillRecipeCombo();                             // 20261024 ZJH P2-a4：按记下的表重灌配方下拉（调机态且开着方案时末尾加「＋ 新建配方…」；不发信号）
    bool            m_bNewSolutionAvailable = false;      // 20261024 ZJH P2-a2：有没有「新建方案」入口（RunWindow 接上方案库才有）
    bool            m_bNewSolutionEntry = false;          // 20261102 ZJH P4-1：接上了方案库（调机态就一直露「新建方案…」）
    bool            m_bEditEntriesVisible = false;   // 上一次 setEditEntriesVisible 的值，两处共用  // 20260914 ZJH M1-T2：换型下拉，两态都在（换型是生产时的动作）
    ElidedChip*  m_pStationChip  = nullptr;  // 工位 · 触发模式
    // 20260920 ZJH 运行态 chip 留作普通 QLabel：它是富文本（圆点要单独上色），而省略富文本会把
    // 标签切坏；它的文案也是有限的几种（●运行中 / ○已停止），长度本来就不会失控
    ElidedChip*  m_pRunChip      = nullptr;  // 运行态：●/○ + 运行中/已停止（20261015 ZJH Q13a 评审 B-I7：会让路，英文长说法不撑宽顶栏）
    // 20261028 ZJH P3-z：●/○ 字已换成左边的状态图标、「▾」换成右边的 chevron-down 图标，字里只剩状态与控制方
    QWidget*     m_pPageGroup    = nullptr;  // 20261102 ZJH 调机态页面入口的分段组（工作台 / 模板制作 / 设备 / 标定 / 界面，按钮之间无缝）
    int          m_nSetupPage    = 0;        // 20261028 ZJH P3-c：RunWindow 报来的当前调机页（入口按下态以它为准）
    QPushButton* m_pBtnVersion   = nullptr;   // 20260915 ZJH M8-T4：版本 chip（扁平按钮）
    QPushButton* m_pBtnRun       = nullptr;   // 20261031 ZJH 「启动 / 停止」按钮
    QPushButton* m_pBtnSingle    = nullptr;   // 20261022 ZJH 界面 P1-d：「单次」（启停按钮右边；与它同显隐）
    ElidedChip*  m_pAlarmChip    = nullptr;   // 20261022 ZJH 界面 P1-b：报警徽标（运行态 chip 左边；没有未确认报警时藏起）
    int          m_nAlarmCount   = 0;         // 20261022 ZJH 未确认报警条数（徽标上的 N）
    bool         m_bAlarmError   = false;     // 20261022 ZJH 未确认里有没有错误级（红 / 黄）
    bool         m_bRunAvail     = true;      // 20261022 ZJH 有没有启停能力（setRunControlAvailable；「单次」与启停按钮同显隐）
    void refreshAlarmChip();                  // 20261022 ZJH 界面 P1-b：按条数与级别摆徽标（换主题时重摆配色）
    void refreshSingleVisible();              // 20261022 ZJH 界面 P1-d：「单次」显不显（有启停能力且设过产线显示）
    // 20260914 ZJH 三态轮换按钮（替掉原来的 m_pBtnLive/m_pBtnStep 两段 + m_pViewModeGroup）
    QPushButton* m_pBtnViewMode  = nullptr;
    StepGate::Mode m_viewMode = StepGate::Mode::Live;   // 按钮当前显示的是哪一态，refreshViewModeStyle 要用
    QPushButton* m_pBtnNextFrame = nullptr;   // 「下一帧」，缺省隐藏，仅单帧态显示
    QPushButton* m_pBtnRunMode   = nullptr;     // 20260914 ZJH M1-T1：「生产」态，与 m_pBtnSetupMode 互斥
    QPushButton* m_pBtnSetupMode = nullptr;     // 「调机」态
    QButtonGroup* m_pAppModeGroup = nullptr;    // 两态互斥分组
    QPushButton* m_pBtnUndo = nullptr;          // 20261025 ZJH P2-b：「↶ 撤销」
    QPushButton* m_pBtnRedo = nullptr;          // 20261025 ZJH P2-b：「↷ 重做」
    bool         m_bUndoAvail = false;          // 20261025 ZJH P2-b：有方案会话（RunWindow 接上了）
    void         syncUndoVisible();             // 20261025 ZJH P2-b：两颗的显隐 = 有会话且调机态
    // 20260922 ZJH 窗口收敛第②步：「编辑流程」入口还要不要。缺省真（没接管编辑器时它仍是唯一入口）
    bool         m_bEditFlowEntry = true;
    QPushButton* m_pBtnEditFlow  = nullptr;   // 20261031 ZJH 「编辑流程」入口
    QPushButton* m_pBtnNodeSetup = nullptr;   // 20260909 ZJH U1-d Task 6：「模板设置」，摆在「编辑流程」旁边（两者都是"从看跳到改"的入口）
    QPushButton* m_pBtnPageWork = nullptr;    // 20261011 ZJH Q2c-T9：调机态子页「工作台」
    QPushButton* m_pBtnPageTpl  = nullptr;    // 20261011 ZJH Q2c-T9：调机态子页「模板制作」
    bool         m_bSetupPagesAvail = false;  // 20261011 ZJH Q2c-T9：有模板制作页（组合根接了）
    bool         m_bSetupMode = false;        // 20261011 ZJH Q2c-T9：此刻是调机态（setEditEntriesVisible 记下）
    void         syncSetupPageButtons();      // 20261011 ZJH Q2c-T9：两段与「模板设置」的显隐
    QPushButton* m_pBtnUiEdit    = nullptr;   // 20260914 ZJH 用户 09-14 要求的「界面」入口：现场自定义画面布局；与上面两个一样只在调机态出现
    QPushButton* m_pBtnCalib     = nullptr;   // 20260915 ZJH M5-T2：「标定」，同上只在调机态出现
    QPushButton* m_pBtnDevice    = nullptr;   // 20260929 ZJH M9 C4b：「设备」，同上只在调机态出现
    QPushButton* m_pBtnTheme     = nullptr;   // 20261031 ZJH 「主题」深浅切换按钮
    QPushButton* m_pBtnExit      = nullptr;   // 20260916 ZJH 「退出」：顶栏最右
    QPushButton* m_pBtnSettings  = nullptr;   // 20260909 ZJH 「设置」，摆在主题键旁（都是"与画面无关的全局开关"）
    QPushButton* m_pBtnStats     = nullptr;   // 20261109 ZJH CPK 统计 P3：「统计」（两态都露）
    ElidedChip*  m_pUserChip     = nullptr;   // 20260915 ZJH M8-T1：当前用户（20261028 ZJH P3-c：改 ElidedChip，左边挂用户图标）
    QPushButton* m_pBtnLogin     = nullptr;   // 20260915 ZJH M8-T1：「登录 / 注销」

    // ---- 20261029 ZJH P3 终审修 F1：按宽度收字 ----
    struct Collapsible {
        QPushButton* pBtn = nullptr;   // 能收字的按钮（图标加字）
        QString strName;               // 按钮上的字（收了以后进悬停与无障碍名）
        int nStage = 1;                // 第几级收它（20261102 ZJH P4-5：1 = 其余带字按钮，2 = 页面入口那一批）
        bool bKeepText = false;        // 20261102 ZJH P4-5：收的时候留字（缩短加省略号）还是只留图标
        int nTextW = -1;               // 带字时实测的宽（-1 = 还没量过）
        int nIconW = -1;               // 收了以后实测的宽（只留图标 / 缩短的字；-1 = 还没量过）
    };
    QVector<Collapsible> m_vecCollapsible;   // 能收字的按钮（构造末尾登记）
    int  m_nCompact = 0;                     // 此刻收到第几级（0 = 全带字，最多 kMaxCompact）
    bool m_bApplyingCompact = false;         // 正在换字（换字引起的重排不再重选，防重入）
    void addCollapsible(QPushButton* pBtn, int nStage, bool bKeepText);   // 登记一颗（名字取此刻按钮上的字；bKeepText = 收了也留缩短的字）
    QString compactText(const Collapsible& c) const;      // 20261102 ZJH P4-5：这一颗收了以后写什么（只留图标 = 空）
    int  textSaving(const Collapsible& c) const;           // 这颗收字省下的宽（量过的用实测，没量过的按字宽估）
    int  comfortWidth() const;                             // 此刻这一级下，会让路的条不让到 kChipComfortPx 以下要的宽
    // ---- 20261102 ZJH P4-5 补（主控 11-02：开着方案、1280 / 1366 宽也要排得下）：第 3 级「挤紧」，不碰页面入口的字 ----
    bool newSolutionWanted() const;                        // 「新建方案…」该不该露（不看挤紧）
    bool collapsibleShown(const Collapsible& c) const;     // 收字计算用的「露没露」（「新建方案」按该不该露算）
    QString versionShort() const;                          // 版本只写号（「v0.1 · 哈希」→「v0.1」）
    int  flatButtonW(const QPushButton* pBtn, const QString& strText) const;   // 按钮写这串字时要的宽（照 QPushButton::sizeHint，交样式算）
    int  squeezeSaving() const;                            // 第 3 级省下的宽（与此刻挤没挤无关）
    int  m_nSpacingWide = 8;                               // 平时项与项的间隔（构造时记下）
    QString m_strVersionFull;                              // 版本 chip 的全文
    void updateCompact();                                  // 按此刻的宽重选级别（宽够就放字、不够就收）
    void applyCompact(int nLevel);                         // 摆成第 nLevel 级（换字）

    bool    m_bRunning   = false;   // 20260907 ZJH 缺省已停止：与「进程刚起来、还没调 setRunning 之前」这个真实状态一致，不编造"运行中"
    bool          m_bHasLineView = false;   // 20261015 ZJH Q13a-T5 设过产线显示（之后按它摆，不按 m_bRunning）
    LineViewState m_lineView;               // 20261015 ZJH Q13a-T5 产线显示
};

}
