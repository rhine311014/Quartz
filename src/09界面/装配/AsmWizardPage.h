#pragma once
// ============================================================================
// 20261011 ZJH Q2e-T6 调机态第三页「新建装配工位」4 步向导（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §4）。
//
// 照原型第 7 版：顶上四个步骤签（做完的打勾、当前的高亮、走到过的能点回）+「回工作台」；中间一步一页；底部「删除这个工位」（页内确认，不弹框）。
//   ① 选模板与平台：工位名、工艺模板芯片、运控平台与轴向、拍照位置 1–16（滑块 + 表）、安装方式、触发来源、运动输出；「下一步：生成主干」= 建工位
//     （20261014 ZJH Q10b 更正：安装方式进了拍照位置表的「安装」列，按相机联动；工位级的一排按钮去掉了）
//   ② 生成主干：可选工段开关（闭环可点、复检随第 1 步）+ 一块真阶段板（工步按阶段、卡槽「＋」与工作台同一套规则）
//   ③ 标定：「相机 / 用途」状态表 +「全部开始」（动作 6；产线没启动 / 忙时灰并说原因）
//   ④ 一键调优与试跑：一键调优灰（Q5）、每个位置「去训练 Mark」、试跑 N 次（只拍照与计算）与汇总、「完成，出现在工作台」（试跑过才亮）
// 建过之后每一步改了就生效（停手 0.8 s 合一次，经 fnApplyDef 写进方案、整份重装），没有「应用」按钮（用户 10-04）。
// 逻辑在 AsmWizardModel（纯函数有用例），本类只管摆与接线。控件信号里不重摆自己：表格的单元格回调只改模型，重摆都推到定时器 / 下一拍
// ============================================================================
#include "AsmWizardHooks.h"   // AsmWizardHooks
#include "AsmWizardModel.h"   // AsmWizardModel

#include <QPointer>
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
class QLineEdit;        // 20261031 ZJH 单行输入框（工位名、MOVE 模板）
class QPushButton;      // 20261031 ZJH 按钮（步骤签、下一步、删除等）
class QSlider;          // 20261031 ZJH 滑块（拍照位置数）
class QSpinBox;         // 20261031 ZJH 整数框（试跑次数、线号、基址）
class QStackedWidget;   // 20261031 ZJH 各步页面的翻页容器
class QTableWidget;     // 20261031 ZJH 表格（拍照位置表、标定表）
class QTimer;           // 20261031 ZJH 定时器（停手应用、轮询、待确认自清）
class QVBoxLayout;      // 20261031 ZJH 竖排布局（训练按钮、基准行）

namespace quartz::ui {

class AsmStageBoard;  // 20261031 ZJH 第 2 步的阶段板，只用指针故前置声明
class ElidedChip;     // 20261031 ZJH 会让路的提示行，只用指针故前置声明
class InfoTip;   // 20261028 ZJH P3-h：口径说明收进 ⓘ

// 20261031 ZJH 新建装配工位的分步向导页：只管摆控件与接线，判断全在 AsmWizardModel
class AsmWizardPage : public QWidget {
    Q_OBJECT
public:
    explicit AsmWizardPage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：建好各步页面与停手、自清、轮询定时器
    ~AsmWizardPage() override;  // 20261031 ZJH 析构：子控件与定时器都挂在本页下，随本页一起删

    // 20261011 ZJH 组合根的钩子（为空的功能如实说「没接上」）
    void setHooks(AsmWizardHooks hooks);
    // 20261025 ZJH P2-b5a：新建 / 删除 / 改设置包成撤销栈里的一步（宿主给：动手前取改前、做完登记；空 = 不登记）
    void setUndoStepFns(std::function<QByteArray()> fnBegin, std::function<void(const QString&, const QByteArray&)> fnEnd);
    void flushPendingForUndo();   // 20261025 ZJH P2-b5a：撤销之前叫——停手里的草稿当场生效、第 2 步阶段板的拍照位置表也生效
    // 20261011 ZJH 第 2 步那块阶段板（宿主给它装配钩子、卡槽卡片的简报、可用工具）
    AsmStageBoard* board() const { return m_pBoard; }
    // 20261011 ZJH 进向导：bNew = 开一张空白；否则有进行中的就接着（工位已不在方案里也开空白）
    void enter(bool bNew);
    // 20261011 ZJH 方案变了（重铺之后宿主调）：建过的工位读回方案里那份，阶段板跟上；工位没了就回空白
    void solutionChanged();
    // 20261014 ZJH Q10c 评审 B-m4：方案里的设备 / 序列候选变了（设备窗口导入了序列）：只重取候选、刷相关几行，不读回草稿
    void contextChanged();
    bool inProgress() const;            // 建了、还没完成 / 删除
    QString progressName() const;       // 进行中的工位名（没有为空）
    const AsmWizardModel& model() const { return m_model; }  // 20261031 ZJH 只读交出向导模型（界面用例核草稿状态用）

    // ---- 20261011 ZJH 用例与截图夹具（与用户点控件同一条路）----
    int step() const { return m_model.step(); }
    QString nameText() const;                              // 工位名框里的字
    bool setPositionCountUi(int n);                        // 拖位置数滑块
    bool setLoopUi(bool bOn);                              // 第 2 步「闭环对位」勾选
    bool nextEnabled() const;                              // 当前步的「下一步」能不能按
    bool pressNext();                                      // 按当前步的「下一步」（第 1 步 = 生成主干）
    QString problemText() const;                           // 第 1 步的原因行
    QString messageText() const;                           // 页面提示行
    bool calibStartEnabled() const;                        // 第 3 步「全部开始」能不能按
    QString calibStartTip() const;                         // 它的原因 / 说明
    QStringList calibRowTexts() const;                     // 标定表逐行「标题 | 状态」
    // 20261012 ZJH Q9b-T3 标定点与标定基准位的用例口子（与用户点控件同一条路）
    bool setRoleUi(int nRow, assembly::AsmRole eRole);     // 第 1 步某一行的用途下拉
    bool setMountUi(int nRow, assembly::AsmMount eMount);  // 20261014 ZJH Q10b-T6 第 1 步某一行的安装下拉（按相机联动）
    assembly::AsmMount mountUi(int nRow) const;            // 20261014 ZJH Q10b-T6 第 1 步某一行安装下拉此刻选的
    bool pointSpinEnabled(int nRow) const;                 // 第 1 步某一行的点号框能不能改
    QStringList calibBaseTexts() const;                    // 第 3 步标定表逐行「标题 | 基准位」
    bool selectBaseCameraUi(const QString& strCamera);     // 基准位编辑区选相机（没有这台 = 假）
    bool setOwnBaseUi(bool bOn);                           // 「单独基准位」勾选
    bool setBaseUi(double dX, double dY, double dDeg);     // 在三个数框里改数（勾着才行）
    bool pressReadPoseUi();                                // 按「读当前」（灰着 = 假）
    QString baseWhyText() const;                           // 基准位编辑区的说明 / 原因
    bool autoTuneEnabled() const;                          // 第 4 步「一键调优」
    QString autoTuneTip() const;  // 20261031 ZJH 「一键调优」的悬停说明（不能按的原因或出处）
    bool pressAutoTune();                                  // 20261012 ZJH Q5-T7：按「一键调优」（灰着 = 假）
    QString autoTuneResultText() const;                    // 20261012 ZJH Q5-T7：按完之后的汇总（按钮下面那段）
    bool trialEnabled() const;                             // 第 4 步「试跑」
    QString trialTip() const;  // 20261031 ZJH 「试跑」不能按的原因或进度
    bool finishEnabled() const;                            // 「完成，出现在工作台」
    bool pressTrainMark(const QString& strPosition);       // 按某个位置的「去训练 Mark」
    // 20261026 ZJH P2-g3 第 4 步基准行的用例口子（与点按钮同一条路）
    QString refRowText(const QString& strPosition) const;  // 那一行的说法（没有这一行 = 空）
    bool pressRefUi(const QString& strPosition, int nMode);  // 按「设为基准（当前这件）」0 /「用图像中心」1 /「填入」2（灰着或没有 = 假）
    bool setRefSpinsUi(const QString& strPosition, double dX, double dY, double dDeg);   // 在那一行三个数框里填数
    bool setLookAtUi(int nRow, const QString& strLookAt);  // 20261026 ZJH P2-g3 第 1 步某一行「看哪个 Mark」格里打字
    bool setTargetEveryUi(int nRow, bool bEvery);          // 20261026 ZJH P2-g3 第 1 步某一行「目标从哪来」（只目标行能选）
    bool setLocatorUi(int nRow, const QString& strLocator);  // 20261027 ZJH A2-a2b 第 1 步某一行「定位方式」（空 = Mark 模板，corner = 找顶点）
    QStringList calibMarkPositions() const;                // 20261023 ZJH P2-f1 第 3 步「训练标定要拍的 Mark」按钮对应的位置名（行露着时）
    bool pressCalibMark(const QString& strPosition);       // 20261023 ZJH P2-f1 按第 3 步某个位置的「训练」
    bool pressDelete();                                    // 按「删除这个工位」（第一下待确认、3 秒内再按才删）
    bool deleteArmed() const;                              // 「删除」正待确认
    bool pressLeave();                                     // 按「回工作台」
    // 20261011 ZJH Q2e 评审修正的用例口子
    bool pressStep(int nStep);                             // 点一个步骤签
    QWidget* positionCellWidget(int nRow, int nCol) const;  // 拍照位置表某一格的部件（相机 / 用途 / 点号；用例核「没整张重摆」）
    bool setNameUi(const QString& strName);                // 在工位名框里打字
    bool setTrialCountUi(int n);                           // 改试跑次数
    bool pressTrial();                                     // 按「试跑」
    QString trialText() const;                             // 20261013 ZJH Q9c-T6 「试跑」按钮上的字（按模板换）
    QString teachWhyText() const;                          // 20261013 ZJH Q9c-T6 拾取示教一行的说明 / 结果
    QString templateNoteText() const;                      // 20261013 ZJH Q9c 评审 B-I1：模板芯片旁那一句（上膛时点名要删的位置工位）
    bool pressCalibStart();                                // 按「全部开始」
    QString trialSummaryText() const;                      // 试跑汇总全文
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
    // 20261012 ZJH Q9a 评审 B-S1 / B-I1：控件本身（滚轮守卫、正在输入不回填的用例要对它发事件、给焦点）
    QDoubleSpinBox* robotZSpin() const { return m_pRobotZ; }      // 20261012 ZJH 恒定 Z 框
    QComboBox* motionCombo() const { return m_pMotion; }          // 20261012 ZJH 运动输出下拉
    QLineEdit* robotMoveEdit() const { return m_pRobotMove; }     // 20261012 ZJH MOVE 模板框
    QSlider* positionCountSlider() const { return m_pCount; }     // 20261012 ZJH 位置数滑块

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261011 ZJH 上屏：起轮询（标定 / 试跑的门与完成）
    void hideEvent(QHideEvent* pEvent) override;   // 20261011 ZJH 下屏：停轮询（在等的完成照旧记着，回来接着等）

signals:
    void leaveRequested();                                                         // 回工作台
    void finished(const QString& strStation);                                      // 完成：回工作台并选中它
    void templateRequested(const QString& strStation, const QString& strNode);    // 去训练 Mark：跳模板制作页选中这一条
    void progressChanged();                                                        // 进行中的工位变了（编辑器顶栏工位下拉旁那个入口的字跟着变）
    void pageMessage(const QString& strText, int nLevel);                         // 提示（也进底栏；0 普通 / 1 成功 / 2 警告 / 3 错误）

private:
    void buildUi();  // 20261031 ZJH 建整页：头部步骤签、提示行、各步页栈、底部删除条
    QWidget* buildStep1();  // 20261031 ZJH 建第 1 步「选模板与平台」那一页
    QWidget* buildStep2();  // 20261031 ZJH 建第 2 步「生成主干」那一页
    QWidget* buildStep3();  // 20261031 ZJH 建第 3 步「标定」那一页
    QWidget* buildStep4();   // 20261031 ZJH 建第 4 步「产品 Mark」那一页（一键调优、去训练、基准行）
    QWidget* buildStep5();   // 20261026 ZJH P2-f2c：第 5 步试跑（原第 4 步的下半：拾取示教、试跑、完成）
    void startNew();                         // 开一张空白（钩子取工位名、相机、通道）
    void goToStep(int nStep);                // 换页（模型说能去才去）
    void syncAll();                          // 按模型把四页的控件都刷一遍（不在控件自己的信号里调）
    void syncHeader();                       // 步骤签、删除条、「另建一个」
    void syncStep1();                        // 第 1 步控件（表格只在行数 / 方案那份变了时重摆）
    void rebuildPositionTable();             // 拍照位置表按模型重摆
    void syncSignButtons();                  // 三颗轴向按钮的字
    void syncPlatform();                     // 20261011 ZJH Q4-T6 平台按钮的按下态、轴向按钮的轴名与显隐、UVW 参数区（只改字与值，不重摆）
    void onPlatformClicked(const QString& strId);   // 20261011 ZJH Q4-T6 点了某个平台按钮
    void syncStep1Problem();                 // 第 1 步原因行与「下一步」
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
    // 20261012 ZJH Q9a-T3 选项下拉：目录（键、显示名、能不能选）变了才重填，没变只对当前项（重填会收起展开着的下拉）
    static void fillChoiceCombo(QComboBox* pCombo, const QVector<assembly::AsmChoice>& vec, const QString& strCur);
    static void fillChannelCombo(QComboBox* pCombo, QStringList lstCand, const QString& strCur);   // 通道下拉：候选 + 方案里没有了的照实显示
    void syncStep2();                        // 可选工段勾选与阶段板
    void syncStep3();                        // 标定表与「全部开始」
    void syncPointSpin(int nRow);            // 20261012 ZJH Q9b-T3 某一行的点号框跟用途（标定点固定 0、灰掉；不发改动）
    void syncMountCombos();                  // 20261014 ZJH Q10b-T6 各行安装下拉按模型摆（按相机联动之后；不发改动、不重摆）
    void onTemplateChip(const QString& strId, bool bChecked);   // 20261013 ZJH Q9c-T6 点了一个模板芯片（引导 / 贴装互斥、拾取 / 复检叠加）
    void syncTemplateChips();                // 20261013 ZJH Q9c-T6 芯片按草稿摆（按下、能不能点、悬停说明）
    QVector<assembly::AsmAction> trialPhases() const;   // 20261013 ZJH Q9c-T6 一次试跑发哪几发：有核心段 = 拍目标 → 拍对象 → 计算；只拾取 = 拾取
    void onRecordGrip();                     // 20261013 ZJH Q9c-T6 第 4 步「记抓取位」
    void onPickTeach();                      // 20261013 ZJH Q9c-T6 第 4 步「拾取示教」（发动作 7、等完成）
    void onTeachTick();                      // 20261013 ZJH Q9c-T6 示教轮询
    void onPickTry();                        // 20261013 ZJH Q9c 评审 B-I2 第 4 步「拾取」（发动作 8、等完成，抓取位姿写进示教那一行）
    void onPickTryTick();                    // 20261013 ZJH Q9c 评审 B-I2 拾取轮询
    void disarmTemplateChip();               // 20261013 ZJH Q9c 评审 B-I1 模板芯片退出待确认
    void syncBaseEditor();                   // 20261012 ZJH Q9b-T3 基准位编辑区跟当前选的相机（不发改动）
    void onBaseEdited();                     // 20261012 ZJH Q9b-T3 勾选 / 数框改了：写进草稿
    void onReadPose();                       // 20261012 ZJH Q9b-T3 「读当前」
    void onBaseOwnToggled(bool bOn);         // 20261013 ZJH Q9b 评审 B-I2：勾 / 取消「单独基准位」
    bool readCurrentPose(align::Axis3* pOut, QString* pErr);   // 20261013 ZJH Q9b 评审 B-M1：读当前位姿（产线发不了时不读；读的时候忙光标）
    void syncStep4();                        // 去训练 Mark、试跑、完成
    void syncRefRows();                      // 20261026 ZJH P2-g3 第 4 步目标+对象的基准行（位置变了重摆；字与能不能点每次刷）
    // 20261026 ZJH P2-g3 设基准：nMode 0 = 当前这件（最近一拍的对象位姿）/ 1 = 图像中心 / 2 = 填的数
    void onSetReference(const QString& strPosition, int nMode);
    void onDraftChanged();                   // 草稿改了：原因行跟上；建过就起停手定时器
    void applyDraft();                       // 停手定时器到点：合法就经 fnApplyDef 写进方案
    void reloadFromSolution();               // 建过之后：读回方案里那份（带位置工位名）
    void onGenerate();                       // 第 1 步「下一步」：没建就建、建了就去第 2 步
    void onCalibStart();                     // 第 3 步「全部开始」
    void onTrialStart();                     // 第 4 步「试跑」
    void onAutoTune();                       // 20261012 ZJH Q5-T7 第 4 步「一键调优」：调钩子、汇总写在按钮下面（Q5 评审：异步，跑完经 onAutoTuneDone 回来）
    void onAutoTuneDone(const QString& strStation, const assembly::AsmAutoTuneReport& r);   // 20261012 ZJH Q5 评审：一键调优交回汇总
    void refreshTuneGate();                  // 20261012 ZJH Q5 评审 B-8：「一键调优」的可用与原因（试跑 / 标定 / 装配工位动作进行中不调）
    void onTrialTick();                      // 试跑轮询：等完成、记一次、发下一次
    void onCalibTick();                      // 标定轮询：等完成、刷表
    void onFinish();                         // 完成
    void onDeletePressed();                  // 删除：待确认 / 删
    void setDeleteArmed(bool bArmed);        // 删除按钮的待确认态
    void showMessage(const QString& strText, int nLevel);   // 提示行（按级别上色）+ 发信号
    void editPosition(int nRow, const std::function<void(assembly::AsmPosition&)>& fn);   // 改一行（单元格回调用：只改模型、不重摆）
    void refreshCalibGate();                 // 「全部开始」的可用与原因
    // 20261023 ZJH P2-f1 标定来源里 Mark 还没训的位置（按标定同一套来源规则；fnMarkTrained 没接上 = 空，不核）
    QVector<assembly::AsmPosition> untrainedCalibSources(const assembly::AssemblyDef& def) const;
    void syncCalibMarkRow(const QVector<assembly::AsmPosition>& vecUntrained);   // 20261023 ZJH P2-f1 第 3 步「标定用的 Mark」一行（没训的才列，列表没变不重摆）
    QString positionStationOf(const assembly::AsmPosition& p) const;   // 20261023 ZJH P2-f1 位置工位名（没写按装配工位名拼；三处共用）
    void refreshTrialGate();                 // 「试跑」「完成」的可用与原因
    void startTrialRun();                    // 20261011 ZJH Q2e 评审 B-S1：开始一次试跑（从「拍目标」起）
    void firePhase();                        // 20261011 ZJH 发这一次试跑当前这一发（拍目标 / 拍对象 / 计算）
    void finishTrialRun(const AsmTrialRun& run);   // 20261011 ZJH 记下一次试跑，接着下一次或收尾
    void onPoll();                           // 轮询：在等完成就等，否则刷门
    void doSolutionChanged();                // solutionChanged 推到下一拍之后真去做
    QPushButton* nextButton() const;         // 当前步的「下一步」（最后一步没有；20261026 ZJH P2-f2c 第 5 步）
    QString lineBlockedWhy() const;          // 产线发不了动作的原因（没接上 / 没装配 / 没启动 / 忙；空 = 能发）
    QString stationName() const;             // 此刻的工位名（建过 = 已建的；否则草稿名）

    AsmWizardHooks m_hooks;                  // 组合根的钩子
    AsmWizardModel m_model;                  // 模型
    bool m_bFinished = false;                // 按过「完成」（不再算进行中）
    bool m_bSyncing = false;                 // 程序化刷控件（不当成用户改动）

    // ---- 头 ----
    QVector<QPushButton*> m_vecStepBtn;      // 四个步骤签
    QPushButton* m_pNewAnother = nullptr;    // 「＋ 另建一个」（建过之后露）
    QPushButton* m_pLeave = nullptr;         // 「回工作台」
    ElidedChip* m_pMsg = nullptr;            // 提示行（会让路）
    QStackedWidget* m_pPages = nullptr;      // 四页

    // ---- ① ----
    QLineEdit* m_pName = nullptr;            // 工位名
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
    QSlider* m_pCount = nullptr;             // 位置数
    QLabel* m_pCountLbl = nullptr;           // 「4 个」
    QTableWidget* m_pTable = nullptr;        // 拍照位置表
    QComboBox* m_pTrigger = nullptr;         // 触发来源
    QComboBox* m_pTrigChannel = nullptr;     // 触发通道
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
    ElidedChip* m_pProblem = nullptr;        // 原因行
    QPushButton* m_pNext1 = nullptr;         // 下一步：生成主干

    // ---- ② ----
    QCheckBox* m_pLoop = nullptr;            // 闭环对位（可选）
    QCheckBox* m_pRecheck = nullptr;         // 复检（只显示）
    AsmStageBoard* m_pBoard = nullptr;       // 阶段板
    QPushButton* m_pNext2 = nullptr;         // 下一步：标定

    // ---- ③ ----
    QTableWidget* m_pCalib = nullptr;        // 标定表
    QPushButton* m_pCalibStart = nullptr;    // 全部开始
    ElidedChip* m_pCalibWhy = nullptr;       // 它的原因 / 进度
    QWidget* m_pCalibMarkRow = nullptr;      // 20261023 ZJH P2-f1「标定用的 Mark」一行（全训过时藏起来）
    QVBoxLayout* m_pCalibMarkLay = nullptr;  // 20261023 ZJH P2-f1 它的布局（竖排：相机多时不撑宽，同第 4 步；训练按钮挂在这里）
    QVector<assembly::AsmPosition> m_vecUntrainedCache;   // 20261023 ZJH P2-f1 评审 A-2：没训的标定来源（问一次要重列全方案模板清单，轮询不重算）
    bool m_bUntrainedDirty = true;           // 20261023 ZJH P2-f1 要重算：进第 3 步、页面露面、点「全部开始」时置上
    QStringList m_lstCalibMarkKeys;          // 20261023 ZJH P2-f1 按钮对应的「位置名|位置工位」（重摆时比对，没变不重摆）
    QPushButton* m_pNext3 = nullptr;         // 下一步：产品 Mark（20261026 ZJH P2-f2c）
    QPushButton* m_pNext4 = nullptr;         // 20261026 ZJH P2-f2c 下一步：试跑
    QComboBox*   m_pCalibMethod = nullptr;   // 20261026 ZJH P2-f2c 第 3 步「标定方式」（只有模板可选，其余灰「P6」）
    // 20261012 ZJH Q9b-T3 标定基准位编辑区（设计 §1.2）：选相机 → 勾「单独基准位」→ 三个数手填或「读当前」
    QComboBox* m_pBaseCam = nullptr;              // 相机（能标的相机；数据 = 标定用的位置名）
    QCheckBox* m_pBaseOwn = nullptr;              // 单独基准位（不勾 = 共用走位前的当前位姿）
    QDoubleSpinBox* m_arrBaseSpin[3] = {};        // X / Y（mm）、θ（°）
    QPushButton* m_pBaseRead = nullptr;           // 读当前
    ElidedChip* m_pBaseWhy = nullptr;             // 说明 / 原因
    QString m_strBaseShownPos;                    // 20261013 ZJH Q9b 评审 B-I1：编辑区三个数是哪个位置的（换了才强制回填）
    bool m_bBaseOwnPending = false;               // 20261013 ZJH Q9b 评审 B-I2：界面上勾着、草稿还没写（读不到当前、也没填过数）
    bool m_bBaseSpinsFilled = false;              // 20261013 ZJH Q9b 评审 B-I2：三个数是填过 / 读过的（取消勾选留下的，再勾上照它写）

    // ---- ④ ----
    QPushButton* m_pAutoTune = nullptr;      // 一键调优（灰）
    QLabel* m_pAutoTuneWhy = nullptr;        // 它的出处
    QLabel* m_pAutoTuneResult = nullptr;     // 20261012 ZJH Q5-T7：按完之后的汇总（逐个工具一行）
    QWidget* m_pTrainBox = nullptr;          // 「去训练 Mark」按钮们的容器
    QVBoxLayout* m_pTrainLay = nullptr;      // 它的布局
    QStringList m_lstTrainPositions;         // 按钮对应的位置名（重摆按钮时比对，没变不重摆）
    QWidget* m_pRefBox = nullptr;            // 20261026 ZJH P2-g3 目标+对象的基准行们的容器
    QVBoxLayout* m_pRefLay = nullptr;        // 20261026 ZJH 它的布局
    QStringList m_lstRefRows;                // 20261026 ZJH 基准行对应的位置（名|位置工位；没变不重摆）
    QSpinBox* m_pTrialN = nullptr;           // 试跑次数
    QPushButton* m_pTrial = nullptr;         // 试跑
    ElidedChip* m_pTrialWhy = nullptr;       // 试跑不能按的原因 / 进度
    QLabel* m_pTrialSummary = nullptr;       // 汇总
    QWidget* m_pTeachRow = nullptr;          // 20261013 ZJH Q9c-T6 拾取示教一行（有拾取段才露）
    QPushButton* m_pGripBtn = nullptr;       // 20261013 ZJH Q9c-T6 记抓取位
    QPushButton* m_pTeachBtn = nullptr;      // 20261013 ZJH Q9c-T6 拾取示教
    QPushButton* m_pPickTryBtn = nullptr;    // 20261013 ZJH Q9c 评审 B-I2 拾取（示教完看抓取位姿）
    ElidedChip* m_pTeachWhy = nullptr;       // 20261013 ZJH Q9c-T6 示教的说明 / 结果
    QPushButton* m_pFinish = nullptr;        // 完成，出现在工作台

    // ---- 底 ----
    QWidget* m_pDeleteBar = nullptr;         // 删除条（建过之后露）
    QPushButton* m_pDelete = nullptr;        // 删除这个工位
    bool m_bDeleteArmed = false;             // 正待确认

    // ---- 定时器 ----
    QTimer* m_pDebounce = nullptr;           // 停手 0.8 s 应用
    std::function<QByteArray()> m_fnUndoBegin;                             // 20261025 ZJH P2-b5a：撤销步的改前（空 = 不登记）
    std::function<void(const QString&, const QByteArray&)> m_fnUndoEnd;    // 20261025 ZJH P2-b5a：登记一步
    QTimer* m_pDeleteDisarm = nullptr;       // 删除待确认 3 s 自清
    ElidedChip* m_pTplNote = nullptr;        // 20261013 ZJH Q9c 评审 B-I1 模板芯片旁一句（上膛时点名要删的位置工位）
    QString m_strTplArmed;                   // 20261013 ZJH Q9c 评审 B-I1 上膛的切换（「芯片 id + 按下 / 弹起」；空 = 没上膛）
    QTimer* m_pTplDisarm = nullptr;          // 20261013 ZJH Q9c 评审 B-I1 上膛 3 s 自清
    QTimer* m_pPoll = nullptr;               // 标定 / 试跑轮询（200 ms）
    bool m_bApplyPending = false;            // 有没应用的改动
    bool m_bReloadQueued = false;            // solutionChanged 已排到下一拍
    QString m_strBoardKey;                   // 阶段板上次摆的「工位名 + 定义」（没变不重排卡片）
    QVector<assembly::AsmPosition> m_vecTableRows;   // 20261011 ZJH Q2e 评审 B-I3：表格此刻显示的行（名 / 相机 / 用途 / 点号没变就不整张重摆）
    QStringList m_lstTableCameras;                    // 20261011 ZJH 表格此刻相机下拉的候选（变了才重摆）
    assembly::AssemblyDef m_defApplied;               // 20261011 ZJH Q2e 评审 B-I5：方案里现行那份（第 2–4 步按它摆：草稿没生效前不动阶段板与标定表）

    // ---- 标定 / 试跑的进行状态 ----
    // 20261013 ZJH Q9c 评审 B-I2：PickTry = 第 4 步「拾取」在等完成
    enum class Busy { None, Calib, Trial, Tune, Teach, PickTry };   // 20261012 ZJH Q5 评审 B-8：Tune = 一键调优在跑（试跑、标定、完成都灰着）；20261013 ZJH Q9c-T6 Teach = 拾取示教在等完成
    Busy m_eBusy = Busy::None;               // 此刻在等哪种完成
    quint64 m_nWaitReq = 0;                  // 20261011 ZJH Q2e 评审 B-M5：在等的那一发的请求号（最近一次完成的请求号 == 它 = 完成了）
    qint64 m_nSentMs = 0;                    // 这一发发出的时刻（墙钟毫秒）
    qint64 m_nRunStartMs = 0;                // 20261011 ZJH 这一次试跑开始的时刻（用时从拍目标算到计算完成）
    int m_nTrialPhase = 0;                   // 20261011 ZJH 这一次试跑走到第几发：0 拍目标 / 1 拍对象 / 2 计算
    int m_nTrialLeft = 0;                    // 试跑还剩几次
};

}  // namespace quartz::ui
