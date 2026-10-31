#pragma once
// ============================================================================
// 20261011 ZJH Q2e-T5 新建装配工位向导的模型（纯逻辑，不碰 QWidget；见 TestAsmWizardModel.cpp；设计 §4）。
//
// 管：四步的走法（能不能往下走、原因）、工位名、草稿定义（位置表增减、选项）、第 2 步的工步预览与可选工段、
// 第 3 步的标定行、第 4 步的试跑汇总。不管：真去建 / 改 / 删（那是钩子，页面调）。
// 建过之后草稿以方案为准：页面每次改成功后经 fnDefOf 读回来 setDef（带位置工位名——位置改名时靠它认出是同一个位置工位）
// ============================================================================
#include "AsmBoardRows.h"     // AsmBoardColumn：工步预览与阶段板同一套列
#include "AsmCreate.h"        // assembly::AsmChoice、选项目录、缺省定义
#include "AsmTrunk.h"         // assembly::AsmSection
#include "AsmWizardHooks.h"   // AsmWizardCalibKey
#include "AlignTypes.h"       // align::Pose：试跑偏差

#include <QHash>         // 20261012 ZJH Q9a 评审 B-M1：运动通道按种类的记忆
#include <QString>       // 文字
#include <QStringList>   // 工位名、相机名、通道名
#include <QVector>       // 行

namespace quartz::ui {

// 20261011 ZJH 第 2 步的一个可选工段开关
struct AsmWizardSection {
    assembly::AsmSection eSection = assembly::AsmSection::Loop;   // 哪一段
    QString strLabel;                                             // 「闭环对位」「复检」
    bool bOn = true;                                              // 生成了没有
    bool bEditable = true;                                        // 这里能不能点（复检随第 1 步的勾选，这里只显示）
    QString strNote;                                              // 说明（关掉的后果 / 在哪里改）
};

// 20261011 ZJH 第 3 步标定表的一行
struct AsmWizardCalibRow {
    QString strTitle;        // 「相机1 · 对象」「旋转中心」「手眼标定」
    QString strStatus;       // 状态文字（已标定带残差与时刻 / 未做 / 不能这样标的原因）
    bool bDone = false;      // 已标定
    bool bCanCalib = true;   // 「全部开始」（动作 6）能不能标它
    // 20261012 ZJH Q9b-T3 标定基准位（设计 §1.2）：这一行代表的相机用哪个位置标定（基准位挂在它上面；空 = 这一行不管基准位）
    QString strCamera;            // 相机（空 = 旋转中心 / 手眼行）
    QString strBasePosition;      // 标定用的位置名（标定点优先，其次点号最小的对象位置）
    bool bBase = false;           // 那个位置设了标定基准位
    align::Axis3 axisBase;        // 标定基准位（bBase 时有效）
};

// 20261011 ZJH 第 4 步试跑一次的结果（页面发「计算」、等完成后记）
struct AsmTrialRun {
    bool bOk = false;        // 判定
    double dMs = 0.0;        // 用时（发出到完成，毫秒）
    bool bHasDev = false;    // 有产品偏差
    align::Pose dev;         // 产品偏差（X / Y mm、角度 °）
    QString strErr;          // 不过的原因
};

// 20261011 ZJH 试跑汇总
struct AsmTrialSummary {
    int nRuns = 0;              // 次数
    int nPassed = 0;            // 通过几次
    double dAvgMs = 0.0;        // 平均用时
    double dMaxAbsX = 0.0;      // 最大偏差 X（绝对值，mm）
    double dMaxAbsY = 0.0;      // 最大偏差 Y（绝对值，mm）
    double dMaxAbsDeg = 0.0;    // 最大偏差角度（绝对值，°）
    QStringList lstFailures;    // 不过的：「第 2 次：原因」
};
// 20261011 ZJH 汇总与一句话
AsmTrialSummary asmTrialSummary(const QVector<AsmTrialRun>& vecRuns);
QString asmTrialSummaryText(const AsmTrialSummary& s);  // 20261031 ZJH 汇总成一句话，不过的逐行接在后面

// 20261031 ZJH 新建装配工位向导的模型：草稿定义、步骤走法与各步要显示的行
class AsmWizardModel {
public:
    // 20261026 ZJH P2-f2c（设计 docs/superpowers/specs/2026-10-26-quartz-p2f2-calib-first-design.md §1 f2c）：五步——先标定再做产品 Mark
    static constexpr int kSteps = 5;
    // 20261026 ZJH P2-g4 上料定位预设：开 = 引导对位 + 1 行目标+对象（相机跟原来第一行）+ 关闭环 / 复检 / 拾取（原来的目标 / 对象行收进记忆）；
    // 关 = 目标+对象行换回记忆里的目标 / 对象（没有按缺省一对）、闭环 / 复检开回来
    void setFeed(bool bOn);
    // 20261026 ZJH P2-g4 草稿此刻是不是上料定位（引导对位、有目标+对象、没有目标 / 对象行）
    bool isFeed() const;

    // 20261011 ZJH 开一张空白新建：方案里的工位名（起缺省名、查撞名）、相机名、通道名；回第 1 步
    void reset(const QStringList& lstStations, const QStringList& lstCameras, const QStringList& lstChannels);
    // 20261011 ZJH 方案变了：只换工位名、相机名、通道名（草稿、步骤、名字都不动）
    void setContext(const QStringList& lstStations, const QStringList& lstCameras, const QStringList& lstChannels);

    // ---- 名字 ----
    QString name() const { return m_strName; }
    void setName(const QString& strName);   // 去掉首尾空白；建过之后不改（Q2e-R8）

    // ---- 草稿定义 ----
    const assembly::AssemblyDef& def() const { return m_def; }
    void setDef(const assembly::AssemblyDef& def);   // 建过之后宿主从方案读回来那份
    int positionCount() const { return static_cast<int>(m_def.vecPositions.size()); }  // 20261031 ZJH 位置表行数
    void setPositionCount(int n);                                     // 夹到 1–16；加的行按点号起名，减的从尾部减，已填的保留
    void setPosition(int nRow, const assembly::AsmPosition& pos);     // 改一行（下标越界忽略；20261014 ZJH Q10b-T6 换了相机就跟那台相机的安装方式）
    // 20261014 ZJH Q10b-T6 第 nRow 行那台相机的全部位置换成这种安装方式（一台相机只能一种）；交回改了几行（越界 0）
    int setCameraMount(int nRow, assembly::AsmMount eMount);
    // 20261012 ZJH Q9b-T3 标定基准位（挂在位置上，设计 §1.2）：按位置名设 / 清；没有这个位置返回假、不改
    bool setCalibBase(const QString& strPosition, const align::Axis3& axis);
    bool clearCalibBase(const QString& strPosition);  // 20261031 ZJH 清基准位，规则同上
    // 20261013 ZJH Q9b 评审 B-I4：第 nRow 行换成 eRole（点号 nPoint）后的缺省名字——现在的名字是缺省的（目标N / 对象N / 标定点k / 位置k）才换，
    // 用户起过的名字不动（交回空）；新名字同 newRow 的规则（标定点按「标定点k」第一个空着的）
    QString defaultNameAfterRole(int nRow, assembly::AsmRole eRole, int nPoint) const;
    void setRecheck(bool bOn);                                        // 第 1 步「复检」芯片 = 复检段
    // ---- 20261013 ZJH Q9c-T6 工艺模板（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、§7）----
    QString templateId() const;                                       // guide（引导对位）/ place（贴装）/ pick（只拾取）
    // 换核心：guide / place / pick（只拾取时拾取段恒在）；行跟着调（见 adaptRows）。认不出返回假并说原因
    bool setTemplate(const QString& strId, QString* pWhy);
    void setPick(bool bOn);                                           // 拾取段（只拾取时关不掉：不理）；行跟着调
    void setLoop(bool bOn);                                           // 第 2 步「闭环对位」开关 = 闭环段
    void setSign(int nAxis, int nSign);                               // 平台轴向：0 X / 1 Y / 2 D；±1（20261011 ZJH Q4-T6 θXY 时改物理轴向，UVW 时不理；20261012 ZJH Q9a 机械手改控制器 X / Y / Rz 的方向）
    align::AxisSign shownSign() const;                                // 20261012 ZJH Q9a 轴向按钮显示的那份：XYθ 逻辑轴向、θXY / 机械手物理轴向（UVW 没有，返回逻辑轴向）
    // ---- 20261011 ZJH Q4-T6 运控平台（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §3）----
    QString platformId() const;                                       // xyd / uvw / dxy / 20261012 ZJH Q9a robot
    // 换构型：UVW / θXY / 机械手逻辑轴向 +1；换回 XYθ 恢复记下的轴向；不可用的拒并说出处。
    // 20261012 ZJH Q9a 离开机械手平台时运动输出若走机械手就回仿真（机械手文本协议只配机械手平台）
    bool setPlatform(const QString& strId, QString* pWhy);
    void setUvwLayout(align::UvwLayout eLayout);                      // UVW 构型：连接点回那个构型的 BV 缺省（滑块、允许转角、四轴门限保留）
    void setUvwSlider(align::UvwSlider eSlider);                      // UVW 滑块
    void setUvwAxis(int nAxis, double dX, double dY, int nSigma);     // UVW 第 nAxis 根轴的连接点（mm，Y 向上）与方向 σ（越界忽略）
    void setUvwMaxDeg(double dMaxDeg);                                // UVW 允许转角（度）
    // ---- 20261012 ZJH Q9a 机械手（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.3）：不是机械手时不理 ----
    void setRobotBase(double dX, double dY);                          // 基座在控制器坐标里的位置（mm）
    void setRobotRange(double dRMin, double dRMax);                   // 工作范围：TCP 到基座的平面距离（mm；合法与否交给第 1 步的校验）
    // ---- 20261012 ZJH Q9a-T3 机械手运动输出（文本协议）：不走机械手时也照写（换回来还在），合法与否交给第 1 步的校验 ----
    void setTextChannels(const QStringList& lst);                     // 20261012 ZJH 方案里的文本通道（机械手运动输出与机器人请求的候选；reset / setContext 之前给）
    QStringList textChannels() const { return m_lstTextChannels; }    // 20261031 ZJH 文本通道名
    void setRobotMove(const QString& strTemplate);                    // MOVE 模板（去首尾空白）
    void setRobotWaitDone(bool bWaitDone);                            // 20261012 ZJH 真 = 等到位行；假 = 轮询到位
    void setRobotConst(double dZ, double dRx, double dRy);            // 恒定的 Z（mm）/ Rx / Ry（度）
    // 20261014 ZJH Q11a-T5 周期交换的映射（输出块基址、输入块基址、数值格式、字序）：不走周期交换时也照写（换回来还在），合法与否交给第 1 步的校验
    void setCyclic(int nOutBase, int nInBase, assembly::AsmWordFormat eFormat, assembly::AsmWordOrder eOrder);
    // manual / plc（字读写通道）/ 20261012 ZJH Q9a-T4 robot（文本通道：机器人请求）/ 20261018 ZJH Q13e-T5 io（第二个参数是 IO 设备名）；
    // 一个来源（向导里单选）；其余拒并说出处
    bool setTrigger(const QString& strId, const QString& strChannel, QString* pWhy);
    // 20261018 ZJH Q13e-T5 数字 I/O 一行（设计 R11）：第一根动作线（输入线号、动作码）与握手输出（忙 / 完成 / OK / NG，-1 = 不接）。
    // 触发来源不是数字 I/O、输入线为负、动作发不了（工段没生成）、输出小于 -1 / 重号 / 超出已知路数、忙与完成都不接、输入线撞方案里别的动作线：拒并说原因
    bool setIoLines(int nInLine, int nAction, int nBusy, int nDone, int nOk, int nNg, QString* pWhy);
    // 20261018 ZJH Q13e-T5 第一根动作线能选的动作（1–8，按草稿的工段：发不了的灰并说原因）
    QVector<assembly::AsmChoice> ioActionChoices() const;
    // sim / plc（字读写通道）/ 20261012 ZJH robot（文本通道）/ 20261014 ZJH cyclic（字读写通道）/ plugin（第二个参数是运动设备名）
    bool setMotion(const QString& strId, const QString& strChannel, QString* pWhy);
    QString triggerId() const;   // manual / plc / robot / 20261018 ZJH Q13e-T5 io
    // ---- 20261013 ZJH Q10a-T6 相机同步（设计 §5、裁定 Q10a-R8）：soft = 软触发并行；io = IO 硬触发同步（设备要在方案里、线号 ≥ 0、脉宽 1–1000 ms）；其余拒并说出处 ----
    void setIoDevices(const QStringList& lst);                          // 方案里的 IO 设备名（reset / setContext 之前给）
    void setMotionDevices(const QStringList& lst);                      // 20261014 ZJH Q11b-T4 方案里的运动设备名（「运动插件」的候选；reset / setContext 之前给）
    QStringList motionDevices() const { return m_lstMotionDevices; }    // 20261014 ZJH Q11b-T4
    QStringList ioDevices() const { return m_lstIoDevices; }            // 20261031 ZJH IO 设备名
    // 20261014 ZJH Q10a 评审 B-S1：各 IO 设备的输出路数（装配好的才知道；不知道 = 不在表里或 −1，不核线号）
    void setIoOutputCounts(const QHash<QString, int>& map) { m_mapIoOutputs = map; }
    // 20261031 ZJH 某台 IO 设备的输出路数，不知道交回 -1
    int ioOutputCount(const QString& strDevice) const { return m_mapIoOutputs.value(strDevice, -1); }
    // 20261018 ZJH Q13e 评审 B-M9：各 IO 设备的输入路数（同输出路数：装配好的才知道；不知道 = 不在表里或 −1，不核数字 I/O 的动作线）
    void setIoInputCounts(const QHash<QString, int>& map) { m_mapIoInputs = map; }
    // 20261031 ZJH 某台 IO 设备的输入路数，不知道交回 -1
    int ioInputCount(const QString& strDevice) const { return m_mapIoInputs.value(strDevice, -1); }
    // 20261031 ZJH 相机同步：soft / io，io 要设备在方案里、线号不越界、脉宽 1–1000 ms，否则拒并说原因
    bool setSync(const QString& strId, const QString& strDevice, int nLine, int nPulseMs, QString* pWhy);
    QString syncId() const;      // soft / io
    // ---- 20261014 ZJH Q10c-T4 采集序列（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R7 / R11）----
    void setAcqSequences(const QMap<QString, QStringList>& map) { m_mapAcqSeq = map; }   // 方案里的序列 → 问题（空 = 可用；reset / setContext 之前给）
    QMap<QString, QStringList> acqSequences() const { return m_mapAcqSeq; }              // 20261031 ZJH 方案里的序列与各自的问题
    QVector<assembly::AsmChoice> acqSequenceChoices() const;            // 基本 + 方案里的序列（有问题的 / 硬触发同步时灰）
    QVector<assembly::AsmShot> acqShots() const;                        // 草稿有的拍照阶段
    QString acqSequenceId(assembly::AsmShot eShot) const;               // 这个阶段用的序列（空 = 基本）
    // 选一个阶段的序列（空 = 基本）：灰着的拒并说出处；没有这条拒
    bool setAcqSequence(assembly::AsmShot eShot, const QString& strId, QString* pWhy);
    QString motionId() const;    // sim / plc / robot / cyclic / plugin（none 读进来的老定义按 sim 显示）
    // 20261012 ZJH Q9a 评审 B-M1：换到这种运动输出（plc / robot / cyclic / plugin）时优先用的通道——就是现在这种：草稿里的；别的种类：上次用过的（没用过 = 空）。
    // 20261014 ZJH Q11b：plugin 的「通道」是运动设备名
    QString motionChannelMemo(const QString& strId) const;

    // ---- 选项目录（带能不能选与出处）----
    QVector<assembly::AsmChoice> templateChoices() const;
    QVector<assembly::AsmChoice> platformChoices() const;  // 20261031 ZJH 运控平台目录
    QVector<assembly::AsmChoice> mountChoices() const;   // 20261014 ZJH Q10b 评审 B-M8：工位级按钮删了之后只给用例核目录（安装下拉直接用 mountText / mountTip）
    QVector<assembly::AsmChoice> triggerChoices() const;   // 20261031 ZJH 触发来源目录
    QVector<assembly::AsmChoice> motionChoices() const;    // 20261031 ZJH 运动输出目录
    QVector<assembly::AsmChoice> syncChoices() const;   // 20261013 ZJH Q10a-T6
    // 20261012 ZJH Q5-T7 第 4 步「一键调优」（裁定 Q5-R8）：lstTunable = 宿主数出来的能调的工具（「工位 · 工具」）；bHooked = 组合根接了钩子。
    // 没接 / 没建 / 一个都没有 → 灰并说原因；能用时 strWhyNot 写调哪几个（按钮提示与旁边那行）
    assembly::AsmChoice autoTuneChoice(const QStringList& lstTunable, bool bHooked) const;
    QStringList cameras() const { return m_lstCameras; }  // 20261031 ZJH 方案里的相机名
    QStringList channels() const { return m_lstChannels; }  // 20261031 ZJH 方案里能字读写的通道名

    // ---- 建了没有 ----
    bool created() const { return !m_strCreated.isEmpty(); }
    QString createdName() const { return m_strCreated; }  // 20261031 ZJH 已建的名字，空 = 还没建
    void markCreated(const QString& strName);   // fnCreate 成功后（名字锁住）

    // ---- 步骤 ----
    int step() const { return m_nStep; }
    int reachedStep() const { return m_nReached; }     // 20261031 ZJH 走到过的最远步骤
    bool canAdvance(int nStep, QString* pWhy) const;   // 从第 nStep 步往下走行不行（第 1 步 = 「下一步：生成主干」能不能按）
    bool goTo(int nStep);                              // 走到过的步骤随时去；下一步要 canAdvance 且（去第 2 步起）已建

    // ---- 第 2 步 ----
    QVector<AsmBoardColumn> previewColumns() const;    // 生成的工步按阶段排（与阶段板同一套列）
    QVector<AsmWizardSection> sections() const;        // 可选工段（闭环、复检）

    // ---- 第 3 步 ----
    QVector<AsmWizardCalibRow> calibRows(const QVector<AsmWizardCalibKey>& vecHave) const;   // 按草稿
    // 20261011 ZJH Q2e 评审 B-I5：按给定的定义出标定行（页面用方案里那份：草稿没生效前，标定看的是方案）
    static QVector<AsmWizardCalibRow> calibRowsOf(const assembly::AssemblyDef& def, const QVector<AsmWizardCalibKey>& vecHave);

    // ---- 第 4 步 ----
    void clearTrial() { m_vecTrial.clear(); }
    void addTrialRun(const AsmTrialRun& run) { m_vecTrial.push_back(run); }  // 20261031 ZJH 记一次试跑
    QVector<AsmTrialRun> trialRuns() const { return m_vecTrial; }            // 20261031 ZJH 全部试跑记录
    bool canFinish(QString* pWhy) const;   // 「完成」：试跑过之后才亮

private:
    assembly::AsmPosition newRow(int nIndex) const;   // 第 nIndex 行（0 起）的缺省
    // 20261013 ZJH Q9c-T6 行随模板与拾取段调整：没有核心段时目标 / 对象行挪进记忆、有核心段却一行没有时还回来（没记忆按缺省加一对）；
    // 拾取段开着没有料加「料1」、关着料行挪进记忆（再开时还回来）——来回切换不丢用户填的行
    void adaptRows();
    assembly::AsmPosition partRow(int nMark) const;   // 20261013 ZJH Q9c-T6 一行料（Mark 序号、缺省名「料k」、相机挑一台没被用的）
    QVector<assembly::AsmPosition> m_vecCoreMemo;     // 20261013 ZJH Q9c-T6 换成只拾取时收起来的目标 / 对象行
    QVector<assembly::AsmPosition> m_vecPartMemo;     // 20261013 ZJH Q9c-T6 关掉拾取段时收起来的料行

    QStringList m_lstStations;             // 方案里的工位名
    QStringList m_lstCameras;              // 相机名
    QStringList m_lstChannels;             // 通道名（能字读写的）
    QStringList m_lstTextChannels;         // 20261012 ZJH Q9a-T3 文本通道名
    QStringList m_lstIoDevices;            // 20261013 ZJH Q10a-T6 IO 设备名（硬触发同步的候选）
    QStringList m_lstMotionDevices;        // 20261014 ZJH Q11b-T4 运动设备名（「运动插件」运动输出的候选）
    QHash<QString, int> m_mapIoOutputs;    // 20261014 ZJH Q10a 评审 B-S1：IO 设备 → 输出路数（不在表里 = 不知道）
    QHash<QString, int> m_mapIoInputs;     // 20261018 ZJH Q13e 评审 B-M9：IO 设备 → 输入路数（不在表里 = 不知道）
    QMap<QString, QStringList> m_mapAcqSeq;   // 20261014 ZJH Q10c-T4 方案里的采集序列 → 问题（空 = 可用）
    assembly::AsmSyncDef m_syncMemo;       // 20261014 ZJH Q10a 评审 B-I3：上一次用过的同步线（设备 / 线号 / 脉宽；切回软触发生效读回后靠它还原三格）
    QString m_strName;                     // 工位名（草稿；建过之后 = 已建的名字）
    QString m_strCreated;                  // 已建的名字（空 = 还没建）
    assembly::AssemblyDef m_def;           // 草稿定义
    void rememberPlatform();               // 20261012 ZJH Q4 评审 B-5 / B-6：把草稿当前这种平台的参数记进对应的记忆
    align::AxisSign m_signXyd;             // 20261011 ZJH Q4-T6 记下的 XYθ 轴向（换到 UVW / θXY 再换回来时恢复；缺省 XYθ 出厂口径）
    // 20261012 ZJH Q4 评审 B-6：UVW 参数与 θXY 物理轴向也各留一份记忆（连接点是现场量的、最费工；误点别的平台再点回来不能回 BV 缺省）
    align::UvwParam m_uvwMemo = align::uvwDefaultParam(align::UvwLayout::X1X2Y);
    align::AxisSign m_dxyMemo;             // 20261012 ZJH 缺省 XYθ 出厂口径
    align::RobotParam m_robotMemo;         // 20261012 ZJH Q9a 机械手参数的记忆（轴向、基座、工作范围：现场量的，误点别的平台再点回来不能回缺省）
    // 20261012 ZJH Q9a-T3 机械手协议的记忆（MOVE 模板、关键字、恒定值：照机器人程序改过的；JSON 只在走机械手时存协议，
    // 切到仿真 / PLC 停手生效读回之后再切回来，不能回缺省）
    assembly::AsmRobotMotionDef m_robotMotionMemo;
    // 20261012 ZJH Q9a-T4 机器人请求设置的记忆（关键字、回复模板：JSON 只在开着时存，换成手动 / PLC 读回之后再换回来不能回缺省）
    assembly::AsmRobotReqDef m_robotReqMemo;
    assembly::AsmIoDef m_ioMemo;           // 20261018 ZJH Q13e-T5 上一次用过的数字 I/O 设置（切走再切回来线号还在）
    void fitIoAction();                    // 20261018 ZJH Q13e-T5 换了模板 / 工段：第一根动作线的动作发不了就换成缺省动作
    // 20261014 ZJH Q11a-T5 周期交换映射的记忆（JSON 只在走周期交换时存映射：切到别的输出停手生效读回之后再切回来，不能回缺省）
    assembly::AsmCyclicDef m_cyclicMemo;
    // 20261012 ZJH Q9a 评审 B-M1：运动通道按种类的记忆（plc / robot → 通道名；PLC 与机械手共用 motion.strChannel，绕一圈回来不能丢）
    QHash<QString, QString> m_mapMotionChannel;
    void rememberMotionChannel();          // 20261012 ZJH 把草稿当前这种运动输出的通道记进对应的记忆
    int m_nStep = 1;                       // 当前步骤 1–5（20261026 ZJH P2-f2c）
    int m_nReached = 1;                    // 走到过的最远步骤
    QVector<AsmTrialRun> m_vecTrial;       // 试跑记录
};

}  // namespace quartz::ui
