#pragma once
// ============================================================================
// 20261011 ZJH Q2e-T6 调机态第三页「新建装配工位」4 步向导（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §4）。
// 20261103 ZJH P5（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §5）改成对位工位调机的六步页：
//   不再盖满全屏、不再新建——对位工位在左栏「加工位」里建（主干、位置工位、标定点一起生成），选中它就进这一页；
//   顶上一条六步步骤条（AsmStepStrip，P1 的步骤条行落地后挪过去），下面一步一页：
//   ① 拍照位置：工艺模板芯片、拍照位置 1–16（滑块 + 表）、相机同步、采集序列
//   ② 标定：运控平台与轴向（UVW / 机械手参数）、标定方式、标定表、标定基准位、标定用的 Mark、全部开始
//   ③ 产品 Mark：一键调优、每个位置去训练 Mark、目标+对象的基准面板
//   ④ 闭环试对：闭环对位 / 复检开关、拾取示教、试跑 N 次与汇总
//   ⑤ PLC 指令：触发来源与通道、机器人请求、数字 I/O、运动输出与通道、机械手文本协议、周期交换映射、运动插件
//   ⑥ 运行：还差什么、精度体检（阶段板与工步追踪由运行画面摆在这一页下面）
//   左栏「对位主干」（AsmTrunkRail）由宿主建、交给本页驱动：每张卡的状态与摘要跟六步同一份事实。
// 每一步改了就生效（停手 0.8 s 合一次，经 fnApplyDef 写进方案、整份重装），没有「应用」按钮（用户 10-04）。
// 逻辑在 AsmWizardModel / AsmSteps（纯函数有用例），本类只管摆与接线。控件信号里不重摆自己：表格的单元格回调只改模型，重摆都推到定时器 / 下一拍
// ============================================================================
#include "AsmSteps.h"         // 20261103 ZJH P5 六步与事实
#include "AsmWizardHooks.h"   // AsmWizardHooks
#include "AsmWizardModel.h"   // AsmWizardModel

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>
#include <functional>   // editPosition 的改法

class QButtonGroup;     // 20261031 ZJH 前置声明：只用指针的 Qt 控件类，免得头文件拖进整套部件头
class QCheckBox;        // 20261031 ZJH 勾选框（闭环对位、复检、单独基准位）
class QComboBox;        // 20261031 ZJH 下拉框（触发来源、运动输出、相机等）
class QDoubleSpinBox;   // 20261011 ZJH Q4-T6 UVW 参数
class QLabel;           // 20261031 ZJH 文字标签（行标签、汇总）
class QLineEdit;        // 20261031 ZJH 单行输入框（MOVE 模板）
class QPushButton;      // 20261031 ZJH 按钮（训练、全部开始、试跑等）
class QSlider;          // 20261031 ZJH 滑块（拍照位置数）
class QSpinBox;         // 20261031 ZJH 整数框（试跑次数、线号、基址）
class QStackedWidget;   // 20261031 ZJH 各步页面的翻页容器
class QTableWidget;     // 20261031 ZJH 表格（拍照位置表、标定表）
class QTimer;           // 20261031 ZJH 定时器（停手应用、轮询、待确认自清）
class QVBoxLayout;      // 20261031 ZJH 竖排布局（训练按钮、基准行）

namespace quartz::ui {

class AsmRefPanel;    // 20261102 ZJH 第 2 刀 P1：第 4 步的基准面板（与检查器共用），只用指针故前置声明
class AsmStepStrip;   // 20261103 ZJH P5 六步步骤条
class AsmTrunkRail;   // 20261103 ZJH P5 左栏对位主干（宿主建、交给本页驱动）
class AsmMarkCards;   // 20261104 ZJH P5-2 一排 Mark 卡（② 标定模板、③ 产品 Mark）
class AsmMarkChainBar;   // 20261109 ZJH 对位 Mark 工具链条（② / ③ 开着的卡下面）
struct AsmChainView;     // 20261109 ZJH 一条链要显示的全部
class AsmKeyParams;   // 20261104 ZJH P5-3 ④ 关键参数卡
struct AsmMarkCardRow;   // 20261104 ZJH P5-2 一张卡的内容
class ElidedChip;     // 20261031 ZJH 会让路的提示行，只用指针故前置声明
class InfoTip;   // 20261028 ZJH P3-h：口径说明收进 ⓘ

// 20261103 ZJH 对位工位调机的六步页：只管摆控件与接线，判断全在 AsmWizardModel / AsmSteps
class AsmWizardPage : public QWidget {
    Q_OBJECT
public:
    explicit AsmWizardPage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建好各步页面与停手、自清、轮询定时器
    ~AsmWizardPage() override;  // 20261031 ZJH 析构：子控件与定时器都挂在本页下，随本页一起删

    // 20261011 ZJH 组合根的钩子（为空的功能如实说「没接上」）
    void setHooks(AsmWizardHooks hooks);
    // 20261025 ZJH P2-b5a：改设置包成撤销栈里的一步（宿主给：动手前取改前、做完登记；空 = 不登记）
    void setUndoStepFns(std::function<QByteArray()> fnBegin, std::function<void(const QString&, const QByteArray&)> fnEnd);
    void flushPendingForUndo();   // 20261025 ZJH P2-b5a：撤销之前叫——停手里的草稿当场生效
    // 20261103 ZJH P5：左栏对位主干（宿主建、摆进左栏；本页按事实刷它、接它的点击。空 = 不驱动）
    void setTrunkRail(AsmTrunkRail* pRail);
    AsmTrunkRail* trunkRail() const;   // 20261103 ZJH 交给本页的那块主干栏（QPointer 取裸指针要完整类型，定义在 cpp）
    AsmStepStrip* stepStrip() const;   // 20261103 ZJH 六步步骤条（本页建的；20261104 ZJH P5-3 宿主挂进编辑器顶栏行首；QPointer 取裸指针要完整类型，定义在 cpp）
    // 20261103 ZJH P5：对着方案里这个对位工位（选中左栏那一行时宿主调）。同一个工位：只读回、不换步；
    // 换了工位：上一个的停手改动先生效、页面复位、停在第一个没做完的一步；读不到（不是对位工位 / 不在方案里）= 不对着任何工位
    void openStation(const QString& strStation);
    QString station() const { return m_model.created() ? m_model.createdName() : QString(); }   // 20261103 ZJH 对着的工位（没有为空）
    // 20261011 ZJH 方案变了（重铺之后宿主调）：对着的工位读回方案里那份；工位没了就不再对着它
    void solutionChanged();
    // 20261014 ZJH Q10c 评审 B-m4：方案里的设备 / 序列候选变了（设备窗口导入了序列）：只重取候选、刷相关几行，不读回草稿。
    // 20261107 ZJH 通道候选也重取（编辑器写了 comm 段时运行画面也叫它）
    void contextChanged();
    const AsmWizardModel& model() const { return m_model; }  // 20261031 ZJH 只读交出向导模型（界面用例核草稿状态用）
    // 20261103 ZJH P5 六步
    AsmStep currentStep() const { return m_eStep; }   // 20261103 ZJH 此刻在哪一步
    void goToStep(AsmStep eStep);                     // 20261103 ZJH 去某一步（步骤条 / 主干卡 / 宿主都走这里；停手里的改动先生效）
    AsmStepFacts stepFacts() const { return m_facts; }   // 20261103 ZJH 此刻六步的事实（步骤条与主干卡同一份）
    void refreshFacts();                              // 20261103 ZJH 重算事实（训没训、标没标也重问）并刷步骤条与主干卡；宿主在模板训完回来时调
    // 20261104 ZJH P5-2：宿主说下面就地开着哪一条模板（位置工位 + Mark 节点；空 = 收了）——两排 Mark 卡里对得上的那张框出来、按钮写「收起」
    void setTemplateOpen(const QString& strStation, const QString& strNode);
    const assembly::AssemblyDef& appliedDef() const { return m_defApplied; }   // 20261103 ZJH 方案里现行那份定义（运行画面摆第 ⑥ 步的阶段板用）
    // 20261109 ZJH CPK 统计 P2：「④ 闭环试对」页底一块（宿主给 CPK 设置：可折叠，收起时只占一行）——换父进来、摆在拾取示教下面、末尾弹簧之上。
    // 同检测工位「判定」页的 JudgeStepPage::setFootBlock：对位结果（产品偏差 / 复检偏差 / 贴合残差）就出在这一步的计算与复检；空 = 摘下藏起
    void setLoopFootBlock(QWidget* pFoot);
    QWidget* loopFootBlock() const { return m_pLoopFoot; }   // 20261109 ZJH 用例：④ 页底那一块

    // ---- 20261011 ZJH 用例与截图夹具（与用户点控件同一条路）----
    int step() const { return static_cast<int>(m_eStep) + 1; }   // 20261103 ZJH P5：第几步（1–6，与圈号一致）
    bool pressStep(int nStep);                             // 点步骤条第几步（1–6；越界 = 假）
    bool setPositionCountUi(int n);                        // 拖位置数滑块
    // 20261107 ZJH S1 ① 对位方式一行的用例口子（与用户点控件同一条路；改方式推到下一拍做，调完 pump 再看）
    bool pickAlignModeUi(assembly::AsmAlignMode eMode);    // 选对位方式下拉的一项（灰着 / 自定义 / 没有这一项 = 假）
    bool setMarkCountUi(int n);                            // 改 Mark 数（灰着 / 越界 = 假）
    QString alignModeText() const;                         // 下拉此刻显示的方式（认不出写「自定义」）
    int markCountUi() const;                               // Mark 数框此刻的值
    QString alignNoteText() const;                         // 方式旁那一句（上膛时点名要删的位置工位）
    QComboBox* alignModeCombo() const { return m_pAlignMode; }   // 20261107 ZJH 对位方式下拉（用例核灰没灰、悬停）
    QSpinBox* markCountSpin() const { return m_pMarkCount; }     // 20261107 ZJH Mark 数框
    bool setLoopUi(bool bOn);                              // 第 ④ 步「闭环对位」勾选
    bool setRecheckUi(bool bOn);                           // 20261103 ZJH P5 第 ④ 步「复检」勾选（与 ① 的复检芯片同一处）
    QString problemText() const;                           // 改动没生效的原因行（草稿不合法时露）
    QString messageText() const;                           // 页面提示行
    // 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始」）：标定由 PLC 发命令字 6，② 页只剩参数与状态行
    bool calibReady() const;                               // 第 ② 步：PLC 发标定之前的条件都齐了（产线在跑、有能标的相机、标定 Mark 都训过）
    QString calibStatusText() const;                       // 第 ② 步状态行（等 PLC 发 / 标定中第几步 / 上次结果 / 还差什么）
    bool setCalibStepUi(int nAxis, double dValue);         // 第 ② 步走位步长框（0 X、1 Y、2 θ；灰着 / 越界 = 假）
    double calibStepUi(int nAxis) const;                   // 第 ② 步走位步长框此刻的值
    bool setPlcIntExpUi(int nExp);                         // 第 ② 步 PLC 整数倍率框（×10^n 的 n；被钳 = 假）
    QString plcIntExpHint() const;                         // 它旁边那句换算提示
    // 20261106 ZJH 现场简化 P5：④ 超限上下限、⑤ 命令字 / 运动输出基址的用例口子（与用户敲完离开同一条路）
    bool setLimitUi(int nAxis, double dMin, double dMax);  // nAxis 0 X、1 Y、2 θ（被钳 = 假）
    double limitUi(int nAxis, bool bMax) const;            // 框里此刻的值
    bool setPlcBaseUi(int nBase);                          // ⑤ 命令字基址（藏着 / 被钳 = 假）
    bool setMotionBaseUi(int nBase);                       // ⑤ 运动输出基址（藏着 / 被钳 = 假）
    QString baseClashText() const;                         // ⑤ 基址撞车的提示（空 = 没撞）
    QStringList calibRowTexts() const;                     // 标定表逐行「标题 | 状态」
    // 20261012 ZJH Q9b-T3 标定点与标定基准位的用例口子（与用户点控件同一条路）
    bool setRoleUi(int nRow, assembly::AsmRole eRole);     // 第 ① 步某一行的用途下拉
    bool setMountUi(int nRow, assembly::AsmMount eMount);  // 20261014 ZJH Q10b-T6 第 ① 步某一行的安装下拉（按相机联动）
    assembly::AsmMount mountUi(int nRow) const;            // 20261014 ZJH Q10b-T6 第 ① 步某一行安装下拉此刻选的
    bool pointSpinEnabled(int nRow) const;                 // 第 ① 步某一行的点号框能不能改
    QStringList calibBaseTexts() const;                    // 第 ② 步标定表逐行「标题 | 基准位」
    bool selectBaseCameraUi(const QString& strCamera);     // 基准位编辑区选相机（没有这台 = 假）
    bool setOwnBaseUi(bool bOn);                           // 「单独基准位」勾选
    bool setBaseUi(double dX, double dY, double dDeg);     // 在三个数框里改数（勾着才行）
    bool pressReadPoseUi();                                // 按「读当前」（灰着 = 假）
    QString baseWhyText() const;                           // 基准位编辑区的说明 / 原因
    bool autoTuneEnabled() const;                          // 第 ③ 步「一键调优」
    QString autoTuneTip() const;  // 20261031 ZJH 「一键调优」的悬停说明（不能按的原因或出处）
    bool pressAutoTune();                                  // 20261012 ZJH Q5-T7：按「一键调优」（灰着 = 假）
    QString autoTuneResultText() const;                    // 20261012 ZJH Q5-T7：按完之后的汇总（按钮下面那段）
    bool pressTrainMark(const QString& strPosition);       // 20261104 ZJH P5-2 按 ③ 某个位置 Mark 卡的按钮（训练 / 开着时收起；没有 / 灰着 = 假）
    // 20261026 ZJH P2-g3 第 ③ 步基准行的用例口子（与点按钮同一条路）
    // 20261102 ZJH 第 2 刀 P1（A8）：基准行挪进共用面板 AsmRefPanel（检查器也用它），去掉「填入」——数框改完离开就生效
    QString refRowText(const QString& strPosition) const;  // 那一行的说法（没有这一行 = 空）
    bool pressRefUi(const QString& strPosition, int nMode);  // 按「设为基准（当前这件）」0 /「用图像中心」1（灰着或没有 = 假）
    bool typeRefSpinsUi(const QString& strPosition, double dX, double dY, double dDeg);   // 20261102 ZJH 在那一行三个数框里敲数再离开（改了就写进去）
    bool setLookAtUi(int nRow, const QString& strLookAt);  // 20261026 ZJH P2-g3 第 ① 步某一行「看哪个 Mark」格里打字
    bool setTargetEveryUi(int nRow, bool bEvery);          // 20261026 ZJH P2-g3 第 ① 步某一行「目标从哪来」（只目标行能选）
    bool setLocatorUi(int nRow, const QString& strLocator);  // 20261027 ZJH A2-a2b 第 ① 步某一行「定位方式」（空 = Mark 模板，corner = 找顶点）
    QStringList calibMarkPositions() const;                // 20261104 ZJH P5-2 ② 标定模板卡的位置名（每个标定来源一张）
    bool pressCalibMark(const QString& strPosition);       // 20261104 ZJH P5-2 按 ② 某张标定模板卡的按钮（训练 / 收起）
    AsmMarkCards* markCards() const { return m_pMarkCards; }     // 20261104 ZJH P5-2 ③ 那排产品 Mark 卡（用例读状态、小图、换定位方式）
    AsmMarkCards* calibCards() const { return m_pCalibCards; }   // 20261104 ZJH P5-2 ② 那排标定模板卡
    AsmMarkChainBar* markChainBar() const { return m_pChainMark; }    // 20261109 ZJH ③ 的 Mark 工具链条（用例点芯片、加工具、改取数）
    AsmMarkChainBar* calibChainBar() const { return m_pChainCalib; }  // 20261109 ZJH ② 的 Mark 工具链条
    AsmMarkCards* shotCards() const { return m_pShotCards; }     // 20261104 ZJH P5-4 ① 那排拍照位置卡（用例读拍没拍到、点「拍」）
    bool pressGrabAll();                                         // 20261104 ZJH P5-4 点「全部位置一起拍」（藏着 / 灰着 = 假）
    QPushButton* stopGrabButton() const { return m_pStopGrab; }  // 20261106 ZJH 现场简化 P6 ①「停线并拍」（产线在跑时才露）
    QSpinBox* exposureSpin() const { return m_pExpo; }           // 20261104 ZJH P5-4 ① 曝光框（用例改值、看露没露）
    bool grabbing() const { return !m_strGrabbing.isEmpty(); }   // 20261104 ZJH P5-4 有一张在拍
    QVector<QStringList> shotGroupsUi() const { return shotGroups(); }   // 20261107 ZJH S2 用例核一拍组（与卡片、「拍」同一份）
    void refreshCardImages();                                    // 20261104 ZJH P5-4 宿主叫：位置工位换了调机图——三排卡换图、步骤条跟上（不重问训没训）
    void refreshMarkChain();
    void scrollOpenCardIntoView();   // 20261110 ZJH 开着的那排卡滚进视口（下面露着链条就滚到链条）；下一拍做                                     // 20261109 ZJH 宿主叫：名下位置工位的 Mark 工具链改了（含撤销 / 重做）——两条链条、卡片上的一句话跟上
    // 20261104 ZJH P5-4 评审 M4：宿主装的拍照闸——给位置工位名，交回不能拍的原因（空 = 能拍）。就地模板正画着笔的那一条不拍（拍了配方里的调机图换了、模板还在旧图上训）
    void setGrabGate(std::function<QString(const QString& strPositionStation)> fn) { m_fnGrabGate = std::move(fn); }
    // 20261104 ZJH P5-5 ① 卡上选图片文件夹 / 单张图片时怎么选路径（bFolder 真 = 选目录；strStart = 起始路径；交回绝对路径，取消交回空）。缺省弹系统文件框；用例注入，不弹
    void setPickImagePathFn(std::function<QString(bool bFolder, const QString& strStart)> fn) { m_fnPickImagePath = std::move(fn); }
    QString shotNote() const;                                    // 20261104 ZJH P5-4 ① 拍照那一行的说明 / 结果
    AsmKeyParams* keyParams() const { return m_pKeyParams; }     // 20261104 ZJH P5-3 ④ 那排关键参数卡
    QWidget* positionCellWidget(int nRow, int nCol) const;  // 拍照位置表某一格的部件（相机 / 用途 / 点号；用例核「没整张重摆」）
    QString teachWhyText() const;                          // 20261013 ZJH Q9c-T6 拾取示教一行的说明 / 结果
    QString templateNoteText() const;                      // 20261013 ZJH Q9c 评审 B-I1：模板芯片旁那一句（上膛时点名要删的位置工位）
    QString runReadyText() const;                          // 20261103 ZJH P5 第 ⑥ 步「还差什么 / 全部就绪」那一句
    bool pressPrecision();                                 // 20261103 ZJH P5 第 ⑥ 步「精度体检」（灰着 = 假）
    // 20261011 ZJH Q4-T6 运控平台的用例口子
    bool pressPlatformUi(const QString& strId);            // 点某个平台按钮（xyd / uvw / dxy / robot）
    bool setUvwLayoutUi(align::UvwLayout eLayout);         // 选 UVW 构型下拉
    bool setUvwAxisUi(int nAxis, double dX, double dY);    // 在 UVW 某根轴的连接点框里改数
    bool uvwBoxVisible() const;                            // UVW 参数区露着没有
    bool uvwSpinsTrackKeys() const;                        // 20261012 ZJH Q4 评审 B-7：UVW 数值框有没有哪个每敲一个键就算一次改动
    QString signButtonText(int nAxis) const;               // 轴向按钮的字（藏着时返回空）
    bool pressSignUi(int nAxis);                           // 20261012 ZJH Q9a 评审 B-T2：点一颗轴向按钮（0 X / 1 Y / 2 第三根；藏着或灰着 = 假）
    // 20261012 ZJH Q9a-T1 机械手参数区的用例口子（与在框里改数同一条路）
    bool robotBoxVisible() const;                          // 20261012 ZJH 机械手参数区露着没有
    bool setRobotBaseUi(double dX, double dY);             // 20261012 ZJH 基座 X / Y 框里改数
    bool setRobotRangeUi(double dRMin, double dRMax);      // 20261012 ZJH 内 / 外半径框里改数
    // 20261012 ZJH Q9a-T3 机械手运动输出的用例口子（与点控件同一条路）
    bool pickMotionUi(const QString& strId);               // 20261012 ZJH 选运动输出下拉（sim / plc / robot；灰着或没有 = 假）
    QStringList motionChannelItems() const;                // 20261012 ZJH 运动通道下拉的项（藏着时返回空）
    bool robotProtoVisible() const;                        // 20261012 ZJH 机械手文本协议区露着没有
    bool setRobotMoveUi(const QString& strTemplate);       // 20261012 ZJH MOVE 模板框里改字（回车生效）
    bool setRobotWaitUi(bool bWaitDone);                   // 20261012 ZJH 到位方式下拉（等到位行 / 轮询到位）
    bool pickMotionChannelUi(const QString& strName);      // 20261012 ZJH Q9a-T4 选运动通道下拉的一项
    bool cyclicBoxVisible() const;                         // 20261014 ZJH Q11a-T5 周期交换映射区露着没有
    bool setCyclicUi(int nOutBase, int nInBase, assembly::AsmWordFormat eFormat, assembly::AsmWordOrder eOrder);   // 20261014 ZJH 在四格里改（藏着 = 假）
    QString cyclicNoteText() const;                        // 20261014 ZJH 映射约定说明的字
    bool pluginNoteVisible() const;                        // 20261014 ZJH Q11b-T4 运动插件说明行露着没有
    QString pluginNoteText() const;                        // 20261014 ZJH Q11b-T4 运动插件说明行的字（轴映射）
    // 20261012 ZJH Q9a-T4 触发「机器人请求」的用例口子（与点控件同一条路）
    bool pickTriggerUi(const QString& strId);              // 20261012 ZJH 选触发来源下拉（manual / plc / robot；灰着或没有 = 假）
    // 20261013 ZJH Q10a-T6 相机同步一行的用例口子（与点控件同一条路）
    bool pickSyncUi(const QString& strId);                 // 选相机同步（soft / io；灰着或没有 = 假）
    bool setSyncFieldsUi(const QString& strDevice, int nLine, int nPulseMs);   // 在设备下拉、线号、脉宽三格里改（藏着 = 假）
    bool syncFieldsVisible() const;                        // 设备 / 线号 / 脉宽露着没有
    // 20261014 ZJH Q10c-T4 采集序列一行的用例口子（与点控件同一条路）
    bool pickAcqUi(assembly::AsmShot eShot, const QString& strId);   // 选阶段、再选它的序列（空 = 基本；灰着 / 没有 / 整行灰 = 假）
    QString acqNoteText() const;                                     // 各阶段用了什么的那一句
    bool acqRowEnabled() const;                                      // 整行能不能点（硬触发同步时灰）
    QStringList triggerChannelItems() const;               // 20261012 ZJH 触发通道下拉的项（藏着时返回空）
    bool pickTriggerChannelUi(const QString& strName);     // 20261012 ZJH 选触发通道下拉的一项（按当前来源核那一个字段）
    bool robotReqNoteVisible() const;                      // 20261012 ZJH 机器人请求的口径说明露着没有
    bool ioLinesVisible() const;                           // 20261018 ZJH Q13e-T5 数字 I/O 一行露着没有
    // 20261018 ZJH Q13e-T5 照用户改格子那条路写数字 I/O 一整行（输入线、动作码、忙 / 完成 / OK / NG）；藏着返回假，写完按草稿核
    bool setIoLinesUi(int nIn, int nAction, int nBusy, int nDone, int nOk, int nNg);
    QString robotReqNoteText() const;                      // 20261013 ZJH Q9c 评审 B-M1：那段说明的全文
    // 20261107 ZJH ⑤「新建 PLC 通道…」的用例口子（与用户点控件同一条路；开框推到下一拍，调完 pump 再看）
    bool pickNewPlcChannelUi(bool bMotion);                // 选触发来源（假）/ 运动输出（真）下拉末项「新建 PLC 通道…」（没有 / 灰着 = 假）
    bool pressNewPlcButtonUi();                            // 点说明行的「新建 PLC 通道…」按钮（藏着 / 灰着 = 假；同触发来源那一条）
    bool plcNoteVisible() const;                           // 说明行里「方案里还没有 PLC 通道」那一句露着没有
    QString channelNoteText() const;                       // 说明行此刻露着的那几句（换行隔开；整行藏着 = 空）
    QWidget* channelNoteWidget() const { return m_pChanNote; }   // 说明行（用例核它在网格里的格子）
    QComboBox* triggerCombo() const { return m_pTrigger; }       // 触发来源下拉（用例核取消后显示回到原来那项）
    // 20261012 ZJH Q9a 评审 B-S1 / B-I1：控件本身（滚轮守卫、正在输入不回填的用例要对它发事件、给焦点）
    QDoubleSpinBox* robotZSpin() const { return m_pRobotZ; }      // 20261012 ZJH 恒定 Z 框
    QComboBox* motionCombo() const { return m_pMotion; }          // 20261012 ZJH 运动输出下拉
    QLineEdit* robotMoveEdit() const { return m_pRobotMove; }     // 20261012 ZJH MOVE 模板框
    QSlider* positionCountSlider() const { return m_pCount; }     // 20261012 ZJH 位置数滑块

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261011 ZJH 上屏：起轮询（标定 / 试跑的门与完成）
    void hideEvent(QHideEvent* pEvent) override;   // 20261011 ZJH 下屏：停轮询（在等的完成照旧记着，回来接着等）

signals:
    void templateRequested(const QString& strStation, const QString& strNode);    // 去训练 Mark：宿主让模板页对准这一条（位置工位 + Mark 节点）
    void templateClosed();                                                        // 20261104 ZJH P5-2 开着的那张 Mark 卡点了「收起」（宿主收起下面的模板页）
    void nodeRequested(const QString& strNode);                                   // 20261104 ZJH P5-3 ④ 关键参数卡点了「打开」（宿主把中间换成这个主干节点的工作区）
    void pageMessage(const QString& strText, int nLevel);                         // 提示（也进底栏；0 普通 / 1 成功 / 2 警告 / 3 错误）
    void stepChanged(AsmStep eStep);                                              // 20261103 ZJH P5 换了一步（宿主按步重摆中间：⑥ 摆阶段板）
    void factsChanged();                                                          // 20261103 ZJH P5 六步的事实变了
    void precisionRequested();                                                    // 20261103 ZJH P5 第 ⑥ 步点了「精度体检」

private:
    void buildUi();  // 20261031 ZJH 建整页：步骤条、原因行、提示行、六步页栈
    // 20261103 ZJH P5：原第 1 步那张大表单拆到三页（① 拍照位置、② 标定上半的运控平台、⑤ PLC 指令），控件与接线照旧
    void buildFormPages(QWidget** ppShots, QWidget** ppCalibForm, QWidget** ppPlc);
    QWidget* buildCalibPage(QWidget* pPlatformForm);   // 20261103 ZJH ② 标定：上面运控平台表单，下面原第 3 步
    QWidget* buildMarkPage();   // 20261103 ZJH ③ 产品 Mark（原第 4 步：一键调优、去训练、基准行）
    QWidget* buildLoopPage();   // 20261103 ZJH ④ 闭环试对（原第 2 步的工段开关 + 原第 5 步）
    QWidget* buildRunPage();    // 20261103 ZJH ⑥ 运行：还差什么、精度体检
    void detach();                           // 20261103 ZJH 不再对着任何工位（页面复位成空白：重取上下文、清掉上一个工位留下的状态）
    void syncAll();                          // 按模型把六页的控件都刷一遍（不在控件自己的信号里调）
    void syncStrip();                        // 20261103 ZJH P5 步骤条、主干卡、⑥ 那一句按事实刷（不重算事实）
    void computeFacts(bool bHeavy);          // 20261103 ZJH P5 重算事实（bHeavy = 训没训、标没标也重问；轮询只算轻的）
    void syncStep1();                        // 表单三页的控件（表格只在行数 / 方案那份变了时重摆）
    void rebuildPositionTable();             // 拍照位置表按模型重摆
    void syncAlignRow();                     // 20261107 ZJH S1 ① 对位方式一行按草稿摆（认出的方式与 Mark 数、灰不灰、悬停；不发改动）
    // 20261107 ZJH S1 选了 / 改了对位方式与 Mark 数（下一拍才进来）：权限、产线忙、停手里的改动先核；会丢训好的 Mark / 卡槽先上膛说一句，
    // 再选一次才改；改 = 按新方式重排位置表、当场写进方案（一步撤销）
    void onAlignLayoutPicked(assembly::AsmAlignMode eMode, int nMarks);
    void syncSignButtons();                  // 三颗轴向按钮的字
    void syncPlatform();                     // 20261011 ZJH Q4-T6 平台按钮的按下态、轴向按钮的轴名与显隐、UVW 参数区（只改字与值，不重摆）
    void onPlatformClicked(const QString& strId);   // 20261011 ZJH Q4-T6 点了某个平台按钮
    void syncStep1Problem();                 // 原因行（草稿不合法才露）
    void syncMotionRow();                    // 20261012 ZJH Q9a-T3 运动输出下拉、运动通道（候选按输出种类）、机械手协议区（不在它们自己的信号里重填）
    QString motionChannelFor(const QString& strId) const;   // 20261012 ZJH Q9a-T3 换到这种运动输出时用哪条通道（草稿里的是候选就留着，否则第一条）
    void syncTriggerRow();                   // 20261012 ZJH Q9a-T4 触发来源下拉、触发通道（候选按来源种类）、机器人请求说明
    void syncSyncRow();                      // 20261013 ZJH Q10a-T6 相机同步一行（选项、设备 / 线号 / 脉宽只在硬触发同步时露）
    void onSyncEdited();                     // 20261013 ZJH Q10a-T6 相机同步一行任一格改了：写进草稿
    void onIoEdited();                       // 20261018 ZJH Q13e-T5 数字 I/O 一行任一格改了：整行写进草稿
    void loadIoDevices();                    // 20261014 ZJH Q10a 评审 B-S1 从钩子取 IO 设备名与输出路数给模型（20261014 ZJH Q10c-T4 连采集序列、Q11b-T4 连运动设备一起）
    void syncAcqRow();                       // 20261014 ZJH Q10c-T4 采集序列一行（阶段下拉按工段有的列、序列下拉跟着阶段、一句汇总；硬触发同步整行灰）
    void onAcqEdited();                      // 20261014 ZJH Q10c-T4 选了某阶段的序列：写进草稿
    QString triggerChannelFor(const QString& strId) const;  // 20261012 ZJH Q9a-T4 换到这种来源时用哪条通道（机器人请求避开机械手运动输出那条）
    // 20261107 ZJH ⑤「新建 PLC 通道…」（用户 11-07「这里改不了」）
    QVector<assembly::AsmChoice> withNewPlcChoice(QVector<assembly::AsmChoice> vec) const;   // 选项目录末尾加一项「新建 PLC 通道…」（不是来源：选它 = 开框）
    void syncChannelNote();                  // 两个下拉下面那一行说明：缺什么说什么（PLC 通道那一句带按钮、有了就藏）
    void onNewPlcChannel(bool bMotion);      // 开框建通道，建成把点的那个下拉（假 = 触发来源、真 = 运动输出）切到 PLC、通道选新的
    // 20261107 ZJH 宿主写好 comm 段之后叫：点的那个下拉切到 PLC、通道选 strChannel，当场经 fnApplyDef 写进方案（不登记撤销：宿主合成一步）；
    // 成了 *pWarn = 附带的告警（可空），不成交回假、*pWhy 说原因
    bool useNewPlcChannel(bool bMotion, const QString& strChannel, QString* pWarn, QString* pWhy);
    // 20261012 ZJH Q9a-T3 选项下拉：目录（键、显示名、能不能选）变了才重填，没变只对当前项（重填会收起展开着的下拉）
    static void fillChoiceCombo(QComboBox* pCombo, const QVector<assembly::AsmChoice>& vec, const QString& strCur);
    static void fillChannelCombo(QComboBox* pCombo, QStringList lstCand, const QString& strCur);   // 通道下拉：候选 + 方案里没有了的照实显示
    void syncSections();                     // 20261103 ZJH P5 第 ④ 步闭环 / 复检开关（原第 2 步那一行）
    void onLimitsEdited();                   // 20261106 ZJH 现场简化 P5 ④ 超限框改了：写进草稿（停手生效）
    void refreshBaseClash();                 // 20261106 ZJH 现场简化 P5 ⑤ 基址跟方案里别的装配工位撞没撞（同通道地址交叠就警告色点名）
    void syncKeyParams();                    // 20261104 ZJH P5-3 第 ④ 步关键参数卡（按方案里那份：有哪些段就列哪些节点）
    void syncStep3();                        // 标定表与状态行
    void syncCalibParams();                  // 20261106 ZJH 现场简化 P4 ② 走位步长与 PLC 整数倍率跟方案（正在敲时不覆盖）
    void onCalibStepEdited(int nAxis);       // 20261106 ZJH 走位步长框改了：写进「标定走位」节点参数（进撤销栈）
    void onIntExpEdited(int nExp);           // 20261106 ZJH PLC 整数倍率改了：写进草稿（停手生效）
    void pollCalibOutcome(const AsmStatusView& v);   // 20261106 ZJH 看最近一次标定变没变：变了说结果、刷标定表与步骤条
    void syncPointSpin(int nRow);            // 20261012 ZJH Q9b-T3 某一行的点号框跟用途（标定点固定 0、灰掉；不发改动）
    void syncMountCombos();                  // 20261014 ZJH Q10b-T6 各行安装下拉按模型摆（按相机联动之后；不发改动、不重摆）
    void onTemplateChip(const QString& strId, bool bChecked);   // 20261013 ZJH Q9c-T6 点了一个模板芯片（引导 / 贴装互斥、拾取 / 复检叠加）
    void syncTemplateChips();                // 20261013 ZJH Q9c-T6 芯片按草稿摆（按下、能不能点、悬停说明）
    void onRecordGrip();                     // 20261013 ZJH Q9c-T6 第 ④ 步「记抓取位」
    void onPickTeach();                      // 20261013 ZJH Q9c-T6 第 ④ 步「拾取示教」（发动作 7、等完成）
    void onTeachTick();                      // 20261013 ZJH Q9c-T6 示教轮询
    void onPickTry();                        // 20261013 ZJH Q9c 评审 B-I2 第 ④ 步「拾取」（发动作 8、等完成，抓取位姿写进示教那一行）
    void onPickTryTick();                    // 20261013 ZJH Q9c 评审 B-I2 拾取轮询
    void disarmTemplateChip();               // 20261013 ZJH Q9c 评审 B-I1 模板芯片退出待确认
    void syncBaseEditor();                   // 20261012 ZJH Q9b-T3 基准位编辑区跟当前选的相机（不发改动）
    void onBaseEdited();                     // 20261012 ZJH Q9b-T3 勾选 / 数框改了：写进草稿
    void onReadPose();                       // 20261012 ZJH Q9b-T3 「读当前」
    void onBaseOwnToggled(bool bOn);         // 20261013 ZJH Q9b 评审 B-I2：勾 / 取消「单独基准位」
    bool readCurrentPose(align::Axis3* pOut, QString* pErr);   // 20261013 ZJH Q9b 评审 B-M1：读当前位姿（产线发不了时不读；读的时候忙光标）
    void syncStep4();                        // 去训练 Mark、基准行与示教一行
    void syncRefRows();                      // 20261026 ZJH P2-g3 第 ③ 步目标+对象的基准行（20261102 ZJH 交给共用面板：换定义、忙不忙、刷字）
    void onDraftChanged();                   // 草稿改了：原因行跟上；对着工位就起停手定时器
    void applyDraft();                       // 停手定时器到点：合法就经 fnApplyDef 写进方案
    void reloadFromSolution();               // 对着工位时：读回方案里那份（带位置工位名）
    void onAutoTune();                       // 20261012 ZJH Q5-T7 第 ③ 步「一键调优」：调钩子、汇总写在按钮下面（Q5 评审：异步，跑完经 onAutoTuneDone 回来）
    void onAutoTuneDone(const QString& strStation, const assembly::AsmAutoTuneReport& r);   // 20261012 ZJH Q5 评审：一键调优交回汇总
    void refreshTuneGate();                  // 20261012 ZJH Q5 评审 B-8：「一键调优」的可用与原因（试跑 / 标定 / 装配工位动作进行中不调）
    void showMessage(const QString& strText, int nLevel);   // 提示行（按级别上色）+ 发信号
    void editPosition(int nRow, const std::function<void(assembly::AsmPosition&)>& fn);   // 改一行（单元格回调用：只改模型、不重摆）
    void refreshCalibGate();                 // ② 标定的前提（还差什么）与状态行
    // 20261104 ZJH P5-2 重问各位置的 Mark 训没训（重：每问一个要重列全方案模板清单），顺带算没训的标定来源（fnMarkTrained 没接上 = 空，不核）
    void refreshTrainedCache(const assembly::AssemblyDef& def);
    int trainedOf(const assembly::AsmPosition& p) const;   // 20261104 ZJH P5-2 缓存里这个位置的 Mark：1 训过 / 0 没训 / -1 看不到（钩子没接上、还没问过）
    AsmMarkCardRow cardRowOf(const assembly::AsmPosition& p, bool bProduct) const;   // 20261104 ZJH P5-2 一张卡的内容（bProduct：③ 的产品 Mark 卡七种定位方式；否则标定卡三种匹配）
    // 20261105 ZJH P6-1 卡上换了定位方式（③ 产品 Mark 卡、② 标定卡同一处）：草稿里按位置名改那一行，开着它的模板先请宿主收起
    void pickCardLocator(const QString& strPos, const QString& strLoc);
    // 20261105 ZJH P6 评审 7：位置挂着卡槽工具、换成不发基准的定位方式（找圆 / 找矩形 / Blob）——提示行说一句（卡槽工具的框不跟着件走）
    void warnLocatorWithoutBase(const QString& strPos, const QString& strLoc);
    void syncCalibCards();                   // 20261104 ZJH P5-2 ② 标定模板卡（每个标定来源一张；位置没变只改字）
    void syncMarkCards();                    // 20261104 ZJH P5-2 ③ 产品 Mark 卡（每个拍照位置一张；位置没变只改字）
    void syncCardsOpen();                    // 20261104 ZJH P5-2 两排卡里开着的那张跟宿主说的对齐
    // 20261109 ZJH 对位 Mark 工具链：两条链条按开着的卡摆（没开 = 藏）；一条链的内容按方案里的流程算；链条发来的请求交钩子写
    void syncChainBars();
    bool chainViewOf(const assembly::AsmPosition& p, bool bCalib, AsmChainView* pOut) const;
    void wireChainBar(AsmMarkChainBar* pBar, AsmMarkCards* pCards);
    const assembly::AsmPosition* openChainPosition(AsmMarkCards* pCards) const;   // 20261109 ZJH 这排卡开着的那张对应的位置（方案那份；没开 = 空）
    void syncCardsBusy();                    // 20261104 ZJH P5-2 评审 4：忙态变了两排卡的「训练」都跟上（标定 / 试跑 / 一键调优 / 示教在跑时灰；20261104 ZJH P5-4 在拍时「拍」「训练」也灰）
    // ---- 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」）：① 拍照一行与位置卡、三排卡上的「拍」 ----
    void syncShotCards();                    // 20261104 ZJH ① 拍照位置卡（每个位置一张：图、「拍」、拍没拍到）
    void syncExposureRow();                  // 20261104 ZJH ① 曝光框跟方案（位置用到的相机；正在敲时不覆盖）
    void onExposureEdited(int nUs);          // 20261104 ZJH ① 改了曝光：位置用到的每台相机都下发、写方案
    // 20261104 ZJH 排队拍这些位置（一个一个来：几个位置可能共用一台相机）。20261107 ZJH S2：按一拍组排——点到的位置换成它所在的整组，一组拍一次
    void startGrabs(const QStringList& lstPositions);
    void grabNext();                         // 20261104 ZJH 拍队列里下一组（空了收尾说一句）
    void onGrabDone(const QString& strGroupKey, bool bOk, const QString& strMsg);   // 20261104 ZJH 一张拍回来了（20261107 ZJH S2 一组：键 = 组里位置名用「、」连起来）
    // 20261107 ZJH S2 此刻方案里那份位置表的一拍组（assembly::asmShotGroups：同相机、同一侧、同安装、同取图来源；来源经 fnPositionSourceOf 问）
    QVector<QStringList> shotGroups() const;
    // 20261107 ZJH S2 ②③ 卡上「与 X 同一拍」那半句（这个位置所在组的别的位置；自己一组 = 空）
    QString sameShotText(const QVector<QStringList>& vecGroups, const QString& strPosition) const;
    void refreshAllThumbs();                 // 20261104 ZJH 三排卡都换图（拍了新的一张）
    QStringList positionCameras() const;     // 20261104 ZJH 位置用到的相机（去重、按表顺序）
    bool refuseWhileGrabbing();              // 20261104 ZJH 评审 M5：在拍 / 排着要拍时不开标定、试跑、调优、示教——说一句，交回真
    // 20261104 ZJH P5-5 ① 卡上换了图像来源：下一拍再选路径、交组合根写（不在下拉自己的信号里弹模态框）。参数按值：信号的实参是卡片回调里捕获的那份，
    // 弹框的嵌套事件循环里卡排可能重建、旧卡被删（评审 M2）
    void onSourcePicked(QString strPosition, QString strSource);
    void onSourceBrowse(QString strPosition);   // 20261104 ZJH P5-5 ① 卡上点了「选…」：按此刻的来源重选路径（同上：下一拍做、按值）
    void applyPositionSource(QString strPosition, QString strSource, QString strStart);   // 20261104 ZJH P5-5 上面两个共用：选路径（读盘时）→ 写 → 说结果、刷卡（按值，同上）
    void requestTemplateFor(const QString& strPosition);   // 20261104 ZJH P5-2 卡片点了「训练」：按位置名找到位置工位与 Mark 节点，请宿主就地开
    QString positionStationOf(const assembly::AsmPosition& p) const;   // 20261023 ZJH P2-f1 位置工位名（没写按装配工位名拼；三处共用）
    void refreshTeachGate();                 // 拾取示教一行的可用与原因（20261106 ZJH 现场简化 P4：试跑撤了，原 refreshTrialGate 只剩这一半）
    void onPoll();                           // 轮询：在等完成就等，否则刷门
    void doSolutionChanged();                // solutionChanged 推到下一拍之后真去做
    QString lineBlockedWhy() const;          // 产线发不了动作的原因（没接上 / 没装配 / 没启动 / 忙；空 = 能发）
    QString stationName() const;             // 此刻的工位名（对着的；没有为草稿名）

    AsmWizardHooks m_hooks;                  // 组合根的钩子
    AsmWizardModel m_model;                  // 模型
    bool m_bSyncing = false;                 // 程序化刷控件（不当成用户改动）
    AsmStep m_eStep = AsmStep::Shots;        // 20261103 ZJH P5 此刻在哪一步
    AsmStepFacts m_facts;                    // 20261103 ZJH P5 此刻六步的事实
    QHash<QString, bool> m_mapTrained;       // 20261104 ZJH P5-2 「位置工位|Mark 节点」→ 训过没有（问一次要重列全方案模板清单：只在重的那一回问）
    QString m_strTplOpenStation;             // 20261104 ZJH P5-2 宿主说下面开着的模板：位置工位（空 = 没开）
    QString m_strTplOpenNode;                // 20261104 ZJH P5-2 同上：Mark 节点
    int m_nCalibDoneCache = 0;               // 20261103 ZJH P5 标完的标定行（读标定库：只在重的那一回读）
    int m_nCalibCanCache = 0;                // 20261103 ZJH P5 能标的标定行
    int m_nPollTicks = 0;                    // 20261103 ZJH P5 轮询跳数（每 5 跳 = 1 s 算一次轻的事实）
    // 20261104 ZJH P5 评审 2：易失的事实本次运行内记住——重铺会清掉最近一帧、PLC 轮流发拍照与计算，按「此刻」判会让 ① ④ 来回倒退
    QSet<QString> m_setShotSeen;             // 20261104 ZJH 拍到过图的位置工位名
    QSet<QString> m_setAlignOkSeen;          // 20261104 ZJH 成功算过一次的对位工位名
    QHash<QString, AsmStep> m_mapStepOf;     // 20261104 ZJH 评审：各工位离开时在哪一步（A → B → A 回到 A 原来那一步）
    bool m_bShowRefreshQueued = false;       // 20261104 ZJH 评审 3：露面后的那次重算已排上（同一拍多次露面只算一回）
    QString m_strApplyWhy;                   // 20261104 ZJH 上一次 applyDraft 没生效的原因（换工位时说上一个工位的改动为什么丢了）
    QPointer<AsmTrunkRail> m_pRail;          // 20261103 ZJH P5 左栏对位主干（宿主建，可能先于本页没了）

    // ---- 头 ----
    QPointer<AsmStepStrip> m_pStrip;         // 20261103 ZJH P5 六步步骤条（20261104 ZJH P5-3 评审：挂进编辑器顶栏后归顶栏所有，顶栏可能先没）
    ElidedChip* m_pMsg = nullptr;            // 提示行（会让路）
    QStackedWidget* m_pPages = nullptr;      // 六页（下标 = AsmStep）

    // ---- ① ----
    QVector<QPushButton*> m_vecTplBtn;       // 工艺模板芯片（按目录顺序）
    QVector<QPushButton*> m_vecPlatBtn;      // 运控平台
    QPushButton* m_pSignBtn[3] = {nullptr, nullptr, nullptr};   // 平台轴向 X / Y / D（20261011 ZJH Q4-T6 θXY 时为物理轴向 X / Y / θ；UVW 时藏起来；20261012 ZJH Q9a 机械手时为控制器 X / Y / Rz 的方向）
    QLabel* m_pSignLbl = nullptr;            // 20261011 ZJH Q4-T6 「轴向」两个字（UVW 时一起藏）
    // ---- 20261011 ZJH Q4-T6 UVW 参数区（只在 UVW 时露）----
    QLabel* m_pUvwLbl = nullptr;             // 行标签「UVW 参数」
    QWidget* m_pUvwBox = nullptr;            // 参数区
    QComboBox* m_pUvwLayout = nullptr;       // 构型
    QComboBox* m_pUvwSlider = nullptr;       // 滑块
    QDoubleSpinBox* m_pUvwMaxDeg = nullptr;  // 允许转角
    QLabel* m_pUvwAxisName[4] = {nullptr, nullptr, nullptr, nullptr};               // 轴名
    QDoubleSpinBox* m_pUvwAxisX[4] = {nullptr, nullptr, nullptr, nullptr};          // 连接点 x
    QDoubleSpinBox* m_pUvwAxisY[4] = {nullptr, nullptr, nullptr, nullptr};          // 连接点 y
    QPushButton* m_pUvwAxisSign[4] = {nullptr, nullptr, nullptr, nullptr};          // 方向 σ
    // ---- 20261012 ZJH Q9a-T1 机械手参数区（只在机械手时露）：基座（控制器坐标）、工作范围（TCP 到基座的平面距离）----
    QLabel* m_pRobotLbl = nullptr;           // 20261012 ZJH 行标签「机械手参数」
    QWidget* m_pRobotBox = nullptr;          // 20261012 ZJH 参数区
    QDoubleSpinBox* m_pRobotBaseX = nullptr;  // 20261012 ZJH 基座 X（mm）
    QDoubleSpinBox* m_pRobotBaseY = nullptr;  // 20261012 ZJH 基座 Y（mm）
    QDoubleSpinBox* m_pRobotRMin = nullptr;  // 20261012 ZJH 内半径（mm）
    QDoubleSpinBox* m_pRobotRMax = nullptr;  // 20261012 ZJH 外半径（mm）
    // ---- 20261107 ZJH S1 ① 对位方式一行 ----
    QComboBox* m_pAlignMode = nullptr;       // 20261107 ZJH 对位方式（三种 + 灰着的「自定义」：认不出时显示它）
    QSpinBox* m_pMarkCount = nullptr;        // 20261107 ZJH Mark 数
    ElidedChip* m_pAlignNote = nullptr;      // 20261107 ZJH 方式旁一句（上膛时点名要删的位置工位）
    QString m_strLayoutArmed;                // 20261107 ZJH 上膛的改法（「方式:Mark 数」；空 = 没上膛）
    QTimer* m_pLayoutDisarm = nullptr;       // 20261107 ZJH 上膛 3 s 自清
    QSlider* m_pCount = nullptr;             // 位置数
    QLabel* m_pCountLbl = nullptr;           // 「4 个」
    QTableWidget* m_pTable = nullptr;        // 拍照位置表
    // 20261104 ZJH P5-4 ① 拍照一行（原型：曝光、「全部位置一起拍」、每个位置一张图与「拍」）
    AsmMarkCards* m_pShotCards = nullptr;    // 20261104 ZJH 拍照位置卡
    QPushButton* m_pGrabAll = nullptr;       // 20261104 ZJH 全部位置一起拍
    QSpinBox* m_pExpo = nullptr;             // 20261104 ZJH 曝光（µs；0 = 读不到）
    ElidedChip* m_pShotWhy = nullptr;        // 20261104 ZJH 这一行的说明 / 结果
    QVector<QStringList> m_vecGrabQueue;     // 20261104 ZJH 排着要拍的位置（20261107 ZJH S2 一组一项：同一拍组的位置名）
    QString m_strGrabbing;                   // 20261104 ZJH 正在拍的位置（空 = 没在拍；20261107 ZJH S2 一组时是组里位置名用「、」连起来）
    int m_nGrabbingCount = 0;                // 20261107 ZJH S2 正在拍的那一组有几个位置
    QStringList m_lstGrabFails;              // 20261104 ZJH 这一轮没拍到的（原因）
    int m_nGrabOk = 0;                       // 20261104 ZJH 这一轮拍到的个数（位置数）
    int m_nGrabShots = 0;                    // 20261107 ZJH S2 这一轮拍了几次（一组一次）
    QString m_strGrabLastMsg;                // 20261104 ZJH 这一轮最后拍到的那张的说明（只拍一个时原样说）
    std::function<QString(const QString&)> m_fnGrabGate;   // 20261104 ZJH 评审 M4 宿主装的拍照闸（空 = 不拦）
    std::function<QString(bool, const QString&)> m_fnPickImagePath;   // 20261104 ZJH P5-5 选图片路径（空 = 弹系统文件框）
    QComboBox* m_pTrigger = nullptr;         // 触发来源
    QComboBox* m_pTrigChannel = nullptr;     // 触发通道
    QLabel* m_pPlcBaseLbl = nullptr;         // 20261106 ZJH 现场简化 P5「基址」字样（PLC 命令字时露）
    QSpinBox* m_pPlcBase = nullptr;          // 20261106 ZJH 现场简化 P5 命令字基址
    QComboBox* m_pSync = nullptr;            // 20261013 ZJH Q10a-T6 相机同步（软触发并行 / IO 硬触发同步）
    QComboBox* m_pSyncDev = nullptr;         // 20261013 ZJH 同步线的 IO 设备
    QSpinBox* m_pSyncLine = nullptr;         // 20261013 ZJH 输出线号
    QSpinBox* m_pSyncPulse = nullptr;        // 20261013 ZJH 脉宽 ms
    QWidget* m_pSyncFields = nullptr;        // 20261013 ZJH 上面三格的容器（只在硬触发同步时露）
    QComboBox* m_pAcqShot = nullptr;         // 20261014 ZJH Q10c-T4 采集序列一行：拍照阶段
    QComboBox* m_pAcqSeq = nullptr;          // 20261014 ZJH 这一阶段的序列（基本 + 方案里的）
    ElidedChip* m_pAcqNote = nullptr;        // 20261014 ZJH 各阶段用了什么的一句（会让路，不撑宽）
    QComboBox* m_pMotion = nullptr;          // 运动输出
    QComboBox* m_pMotionChannel = nullptr;   // 运动通道
    QLabel* m_pMotionBaseLbl = nullptr;      // 20261106 ZJH 现场简化 P5「基址」字样（运动输出走 PLC 时露）
    QSpinBox* m_pMotionBase = nullptr;       // 20261106 ZJH 现场简化 P5 运动输出基址
    ElidedChip* m_pBaseClash = nullptr;      // 20261106 ZJH 现场简化 P5 基址撞车提示（没撞藏着）
    // ---- 20261107 ZJH ⑤ 两个下拉下面的说明行（方案里缺什么说什么；都不缺整行藏）----
    QWidget* m_pChanNote = nullptr;          // 20261107 ZJH 说明行（网格第 1 列、自己占一行，与撞车提示分开）
    QWidget* m_pNoPlcRow = nullptr;          // 20261107 ZJH 「还没有 PLC 通道」那一句 + 按钮（有通道藏）
    QLabel* m_pNoPlcLbl = nullptr;           // 20261107 ZJH 那一句
    QPushButton* m_pNewPlcBtn = nullptr;     // 20261107 ZJH 「新建 PLC 通道…」（同触发来源下拉末项）
    QLabel* m_pNoTextLbl = nullptr;          // 20261107 ZJH 「还没有文本通道」（机器人请求、机械手）
    QLabel* m_pNoIoLbl = nullptr;            // 20261107 ZJH 「还没有 IO 设备」（数字 I/O）
    bool m_bNewPlcBusy = false;              // 20261107 ZJH 正开着「新建 PLC 通道」框（连点两下不叠第二个）
    QLabel* m_pRobotProtoLbl = nullptr;      // 20261012 ZJH Q9a-T3 行标签「机械手文本协议」
    QWidget* m_pRobotProtoBox = nullptr;     // 20261012 ZJH 协议区（只在运动输出走机械手时露）
    QLineEdit* m_pRobotMove = nullptr;       // 20261012 ZJH MOVE 模板
    QComboBox* m_pRobotWait = nullptr;       // 到位方式：等到位行 / 轮询到位
    QDoubleSpinBox* m_pRobotZ = nullptr;     // 20261012 ZJH 恒定 Z（mm）
    QDoubleSpinBox* m_pRobotRx = nullptr;    // 20261012 ZJH 恒定 Rx（度）
    QDoubleSpinBox* m_pRobotRy = nullptr;    // 20261012 ZJH 恒定 Ry（度）
    InfoTip* m_pRobotProtoNote = nullptr;    // 20261012 ZJH 应答口径说明（按方案里的关键字；20261028 ZJH P3-h：ⓘ，说明在提示里）
    // ---- 20261014 ZJH Q11a-T5 周期交换的映射（只在运动输出走周期交换时露）----
    QLabel* m_pCyclicLbl = nullptr;          // 20261014 ZJH 行标签「周期交换映射」
    QWidget* m_pCyclicBox = nullptr;         // 20261014 ZJH 设置框
    QSpinBox* m_pCyclicOut = nullptr;        // 20261014 ZJH 输出块基址
    QSpinBox* m_pCyclicIn = nullptr;         // 20261014 ZJH 输入块基址
    QComboBox* m_pCyclicFormat = nullptr;    // 20261014 ZJH 数值格式（32 位浮点 / × 1000 整数）
    QComboBox* m_pCyclicOrder = nullptr;     // 20261014 ZJH 字序（低字在前 / 高字在前）
    InfoTip* m_pCyclicNote = nullptr;        // 20261014 ZJH 映射约定说明（两块的地址范围；20261028 ZJH P3-h：ⓘ，说明在提示里）
    QLabel* m_pPluginLbl = nullptr;          // 20261014 ZJH Q11b-T4 「运动插件」行标签（只在运动输出走运动插件时露）
    InfoTip* m_pPluginNote = nullptr;        // 20261014 ZJH Q11b-T4 轴映射说明（实轴 ← 设备轴；在方案 motion.axisMap 里改；20261028 ZJH P3-h：ⓘ，说明在提示里）
    void commitCyclic();                     // 20261014 ZJH 四格的当前值写进草稿（改了一格就整份写）
    QLabel* m_pReqLbl = nullptr;             // 20261012 ZJH Q9a-T4 行标签「机器人请求」
    InfoTip* m_pReqNote = nullptr;           // 20261012 ZJH Q9a-T4 请求与回复的口径说明（只在触发来源是机器人请求时露；20261028 ZJH P3-h：ⓘ，说明在提示里）
    // ---- 20261018 ZJH Q13e-T5 数字 I/O 一行（只在触发来源是数字 I/O 时露）----
    QLabel* m_pIoLbl = nullptr;              // 20261018 ZJH 行标签「数字 I/O」
    QWidget* m_pIoBox = nullptr;             // 20261018 ZJH 一行的容器
    QSpinBox* m_pIoIn = nullptr;             // 20261018 ZJH 第一根动作线的输入线号
    QComboBox* m_pIoAction = nullptr;        // 20261018 ZJH 它要的动作（按工段：发不了的灰）
    QSpinBox* m_pIoBusy = nullptr;           // 20261018 ZJH 忙（-1 = 不接）
    QSpinBox* m_pIoDone = nullptr;           // 20261018 ZJH 完成（-1 = 不接）
    QSpinBox* m_pIoOk = nullptr;             // 20261018 ZJH OK（-1 = 不接）
    QSpinBox* m_pIoNg = nullptr;             // 20261018 ZJH NG（-1 = 不接）
    ElidedChip* m_pProblem = nullptr;        // 原因行（草稿不合法、改动没生效时露）

    // ---- ④（原第 2 步的工段开关）----
    QCheckBox* m_pLoop = nullptr;            // 闭环对位（可选）
    QCheckBox* m_pRecheck = nullptr;         // 复检（20261103 ZJH P5 这里也能改，与 ① 的复检芯片同一处）
    AsmKeyParams* m_pKeyParams = nullptr;    // 20261104 ZJH P5-3 ④ 关键参数卡
    QWidget* m_pKeyTitle = nullptr;          // 20261104 ZJH P5-3 评审：「关键参数」标题与 ⓘ（没有卡时一起藏）
    QVBoxLayout* m_pLoopLay = nullptr;       // 20261109 ZJH CPK 统计 P2：④ 页的竖排（页底那一块插在末尾弹簧之前）
    QWidget* m_pLoopFoot = nullptr;          // 20261109 ZJH CPK 统计 P2：④ 页底那一块（宿主给的 CPK 设置；没给 = 空）

    // ---- ② ----
    QTableWidget* m_pCalib = nullptr;        // 标定表
    ElidedChip* m_pCalibWhy = nullptr;       // 状态行（20261106 ZJH 现场简化 P4：等 PLC 发 / 标定中第几步 / 上次结果 / 还差什么）
    QDoubleSpinBox* m_arrStepSpin[3] = {};   // 20261106 ZJH 走位步长 X / Y（mm）、θ（°）——「标定走位」节点的 stepX / stepY / stepD
    QSpinBox* m_pIntExp = nullptr;           // 20261106 ZJH PLC 整数倍率 ×10^n 的 n（1–4）
    QLabel* m_pIntExpHint = nullptr;         // 20261106 ZJH 它旁边的换算提示（「寄存器里的 1 = 0.001 mm」）
    bool m_bCalibReady = false;              // 20261106 ZJH 前提都齐了（状态行不说「还差」）
    bool m_bCalibRunning = false;            // 20261106 ZJH PLC 发的标定正在跑（两排卡的「训练」灰、一键调优不调）
    qint64 m_nCalibSeenTs = 0;               // 20261106 ZJH 看到过的最近一次标定的时刻
    QString m_strCalibSeenSt;                // 20261106 ZJH 是哪个工位的（换了 = 头一次看：只记下、不报）
    AsmMarkCards* m_pCalibCards = nullptr;   // 20261104 ZJH P5-2 标定模板卡（每个标定来源一张：训没训、小图、就地训练）
    QVector<assembly::AsmPosition> m_vecUntrainedCache;   // 20261023 ZJH P2-f1 评审 A-2：没训的标定来源（问一次要重列全方案模板清单，轮询不重算）
    bool m_bUntrainedDirty = true;           // 20261023 ZJH P2-f1 要重算：进第 ② 步、页面露面、点「全部开始」时置上
    QComboBox*   m_pCalibMethod = nullptr;   // 20261026 ZJH P2-f2c 第 ② 步「标定方式」（只有模板可选，其余灰「P6」）
    // 20261012 ZJH Q9b-T3 标定基准位编辑区（设计 §1.2）：选相机 → 勾「单独基准位」→ 三个数手填或「读当前」
    QComboBox* m_pBaseCam = nullptr;              // 相机（能标的相机；数据 = 标定用的位置名）
    QCheckBox* m_pBaseOwn = nullptr;              // 单独基准位（不勾 = 共用走位前的当前位姿）
    QDoubleSpinBox* m_arrBaseSpin[3] = {};        // X / Y（mm）、θ（°）
    QPushButton* m_pBaseRead = nullptr;           // 读当前
    ElidedChip* m_pBaseWhy = nullptr;             // 说明 / 原因
    QString m_strBaseShownPos;                    // 20261013 ZJH Q9b 评审 B-I1：编辑区三个数是哪个位置的（换了才强制回填）
    bool m_bBaseOwnPending = false;               // 20261013 ZJH Q9b 评审 B-I2：界面上勾着、草稿还没写（读不到当前、也没填过数）
    bool m_bBaseSpinsFilled = false;              // 20261013 ZJH Q9b 评审 B-I2：三个数是填过 / 读过的（取消勾选留下的，再勾上照它写）

    // ---- ③ ----
    QPushButton* m_pAutoTune = nullptr;      // 一键调优
    QLabel* m_pAutoTuneWhy = nullptr;        // 它的出处
    QLabel* m_pAutoTuneResult = nullptr;     // 20261012 ZJH Q5-T7：按完之后的汇总（逐个工具一行）
    AsmMarkCards* m_pMarkCards = nullptr;    // 20261104 ZJH P5-2 产品 Mark 卡（每个拍照位置一张：训没训、小图、定位方式、就地训练）
    AsmMarkChainBar* m_pChainMark = nullptr;    // 20261109 ZJH ③ 开着的卡下面的 Mark 工具链条
    AsmMarkChainBar* m_pChainCalib = nullptr;   // 20261109 ZJH ② 开着的卡下面的 Mark 工具链条
    AsmRefPanel* m_pRefPanel = nullptr;      // 20261102 ZJH 第 2 刀 P1：目标+对象的基准面板（与检查器共用；原来的基准行容器、布局、位置表都在它里面）

    // ---- ④ ----
    QWidget* m_pTeachRow = nullptr;          // 20261013 ZJH Q9c-T6 拾取示教一行（有拾取段才露）
    QPushButton* m_pStopGrab = nullptr;      // 20261106 ZJH 现场简化 P6 ①「停线并拍」（产线在跑、接了停线钩子才露）
    bool m_bStoppingForGrab = false;         // 20261106 ZJH 现场简化 P6 已发停线、在等停稳
    QDoubleSpinBox* m_arrLimitSpin[3][2] = {};   // 20261106 ZJH 现场简化 P5 超限：[X / Y / θ][下限 / 上限]
    QPushButton* m_pGripBtn = nullptr;       // 20261013 ZJH Q9c-T6 记抓取位
    QPushButton* m_pTeachBtn = nullptr;      // 20261013 ZJH Q9c-T6 拾取示教
    QPushButton* m_pPickTryBtn = nullptr;    // 20261013 ZJH Q9c 评审 B-I2 拾取（示教完看抓取位姿）
    ElidedChip* m_pTeachWhy = nullptr;       // 20261013 ZJH Q9c-T6 示教的说明 / 结果

    // ---- ⑥ ----
    ElidedChip* m_pRunReady = nullptr;       // 20261103 ZJH P5 「还差：…」/「全部就绪」
    QPushButton* m_pPrecision = nullptr;     // 20261103 ZJH P5 精度体检（原编辑器顶栏那一颗，设计 §4 P1 挪进「运行」）

    // ---- 定时器 ----
    QTimer* m_pDebounce = nullptr;           // 停手 0.8 s 应用
    std::function<QByteArray()> m_fnUndoBegin;                             // 20261025 ZJH P2-b5a：撤销步的改前（空 = 不登记）
    std::function<void(const QString&, const QByteArray&)> m_fnUndoEnd;    // 20261025 ZJH P2-b5a：登记一步
    ElidedChip* m_pTplNote = nullptr;        // 20261013 ZJH Q9c 评审 B-I1 模板芯片旁一句（上膛时点名要删的位置工位）
    QString m_strTplArmed;                   // 20261013 ZJH Q9c 评审 B-I1 上膛的切换（「芯片 id + 按下 / 弹起」；空 = 没上膛）
    QTimer* m_pTplDisarm = nullptr;          // 20261013 ZJH Q9c 评审 B-I1 上膛 3 s 自清
    QTimer* m_pPoll = nullptr;               // 标定 / 试跑轮询（200 ms）
    bool m_bApplyPending = false;            // 有没应用的改动
    bool m_bReloadQueued = false;            // solutionChanged 已排到下一拍
    QVector<assembly::AsmPosition> m_vecTableRows;   // 20261011 ZJH Q2e 评审 B-I3：表格此刻显示的行（名 / 相机 / 用途 / 点号没变就不整张重摆）
    QStringList m_lstTableCameras;                    // 20261011 ZJH 表格此刻相机下拉的候选（变了才重摆）
    assembly::AssemblyDef m_defApplied;               // 20261011 ZJH Q2e 评审 B-I5：方案里现行那份（②–⑥ 按它摆：草稿没生效前不动标定表）

    // ---- 标定 / 试跑的进行状态 ----
    // 20261013 ZJH Q9c 评审 B-I2：PickTry = 第 ④ 步「拾取」在等完成
    // 20261106 ZJH 现场简化 P4：标定改由 PLC 发、试跑撤了，Calib / Trial 两种忙随之去掉（PLC 标定在跑看 m_bCalibRunning）
    enum class Busy { None, Tune, Teach, PickTry };   // 20261012 ZJH Q5 评审 B-8：Tune = 一键调优在跑；20261013 ZJH Q9c-T6 Teach = 拾取示教在等完成
    Busy m_eBusy = Busy::None;               // 此刻在等哪种完成
    quint64 m_nWaitReq = 0;                  // 20261011 ZJH Q2e 评审 B-M5：在等的那一发的请求号（最近一次完成的请求号 == 它 = 完成了）
    qint64 m_nSentMs = 0;                    // 这一发发出的时刻（墙钟毫秒）
};

}  // namespace quartz::ui
