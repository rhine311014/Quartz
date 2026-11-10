#pragma once
// ============================================================================
// 20261103 ZJH P5（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §5）对位工位调机六步的纯逻辑层：
// 拍照位置 › 标定 › 产品 Mark › 闭环试对 › PLC 指令 › 运行——每一步此刻是什么状态、还差什么；左栏「对位主干」每张卡背后是哪些节点。
// 不碰 QWidget、不认识方案：调用方（AsmWizardPage）把要的几个数摘成 AsmStepFacts 递进来（同 SetupSteps 的做法），
// 判据因此能逐条断言（见 src/tests/TestAsmSteps.cpp），不靠看截图
// ============================================================================
#include "AssemblyDef.h"   // assembly::AssemblyDef：主干卡按定义有哪几张

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261103 ZJH 六步；枚举值的数字顺序即显示顺序（步骤条直接拿它当下标）
enum class AsmStep : int {
    Shots = 0,   // 20261103 ZJH ① 拍照位置：工艺模板、位置表、相机同步、采集序列
    Calib,       // 20261103 ZJH ② 标定：运控平台、标定方式、标定模板、标定表、全部开始
    Mark,        // 20261103 ZJH ③ 产品 Mark：每个拍照位置一张 Mark 卡、基准、一键调优
    Loop,        // 20261103 ZJH ④ 闭环试对：闭环 / 复检开关、试跑、拾取示教
    Plc,         // 20261103 ZJH ⑤ PLC 指令：触发来源、运动输出与各自的协议
    Run,         // 20261103 ZJH ⑥ 运行：阶段板、工步追踪、精度体检、还差什么
    Count        // 20261103 ZJH 哨兵，不是一步
};
constexpr int kAsmStepCount = static_cast<int>(AsmStep::Count);   // 20261103 ZJH 步数（6）

// 20261103 ZJH 一步在步骤条 / 主干卡上的三种样子：Todo 还没做（灰点）、Done 做完（打勾、绿点）、Warn 做了一半或有一项不对（黄点，提示写缺什么）
enum class AsmStepState { Todo, Done, Warn };

// 20261103 ZJH 判据要的全部输入（页面从方案现行那份定义与钩子摘；都是此刻的快照）
struct AsmStepFacts {
    bool bAttached = false;          // 有对位工位（读得到定义）；没有时六步都是 Todo
    int nShots = 0;                  // 拍照位置数（不含标定点）
    int nPoints = 0;                 // 配成的点数（目标与对象同点号算一个点；目标+对象自己算一个）
    int nCameras = 0;                // 用到的相机台数
    int nGrabbed = -1;               // 这一回开软件以来拍到过图的拍照位置数（-1 = 看不到：钩子没接上，或一个都还没拍过——重开软件、产线没起；只按表判）
    int nCalibCan = 0;               // 能标的标定行（「全部开始」标得到的相机 / 用途）
    int nCalibDone = 0;              // 其中已经标完的
    int nMarks = 0;                  // 要训的产品 Mark（不含标定点、不含找顶点）
    int nMarksTrained = -1;          // 其中训过的（-1 = 看不到：钩子没接上）
    QStringList lstRefMissing;       // 目标+对象还没设基准的位置名
    bool bRefUnknown = false;        // 20261104 ZJH 有目标+对象位置，但此刻读不到引擎变量（产线没装配上）：基准设没设看不到，③ 不打勾
    bool bHasCore = true;            // 有拍目标 / 拍对象 / 计算段（只拾取没有）
    // 20261106 ZJH 现场简化 P4（用户 11-06「试跑也撤掉」）：试跑次数 / 通过 / 不过的原因三项去掉——④ 只看这一回成功算过没有
    // 20261104 ZJH 这一回开软件以来这个工位成功算过一次（计算 / 全流程 / 拾取）：换工位清掉试跑记录后靠它认 ④；
    // 只看「有过」不看「最近一次」（PLC 轮流发拍照与计算，最近一次在两者间跳）。重开软件后两样都没了，④ 要重新试一次
    bool bAlignOkSeen = false;
    // 20261106 ZJH 现场走查（AlignSim：PLC 发了 11 次全流程都判 NG，④ 还一直说「让 PLC 发一次」，像是 PLC 没发）：
    // 最近一次完成是计算 / 全流程 / 拾取、但没成——「错误码 N 名称：原因」（空 = 没有）；成功算过之后不看它
    QString strAlignNg;
    QString strTriggerId;            // 触发来源：manual / plc / robot / io
    QString strMotionId;             // 运动输出：sim / plc / robot / cyclic / plugin
    QString strTriggerText;          // 触发来源的显示名（提示里用）
    QString strMotionText;           // 运动输出的显示名
};

// 20261103 ZJH 这一步此刻的状态
AsmStepState asmStepState(AsmStep eStep, const AsmStepFacts& f);
// 20261103 ZJH 这一步下面那句话：做完说已经有什么，没做完 / 有问题说还差什么（步骤条悬停、主干卡摘要、「下一步」提示都用它）
QString asmStepHint(AsmStep eStep, const AsmStepFacts& f);
// 20261103 ZJH 步骤签上的字，带圈号（「① 拍照位置」）：圈号是现场与电话那头对齐「点第几个」的凭据
QString asmStepTitle(AsmStep eStep);
// 20261106 ZJH 现场走查（加工位缺省触发是手动，② 却说「等 PLC 发标定」）：② 就绪时说等谁发标定——按方案里的触发来源：
// PLC 命令字 / 机器人请求 / 数字 I/O 说等它发；手动说去「⑥ 运行」阶段板点「标定」
QString asmCalibWaitText(const assembly::AssemblyDef& def);
// 20261106 ZJH 现场走查（对位2：触发改了 PLC、运动还是缺省的仿真）：有外部触发、运动却是仿真——标定走位只动虚拟平台，真机上 Mark 不动、九点求不出。
// 交回要接在状态后面的那句提醒（空 = 不用提醒：手动触发多半是演示方案，仿真是对的）
QString asmCalibSimMotionWarn(const assembly::AssemblyDef& def);
// 20261103 ZJH 第一个没做完的一步（全做完交回 Run）：步骤条右边「下一步：…」与打开工位时缺省停在哪一步
AsmStep asmNextStep(const AsmStepFacts& f);

// 20261103 ZJH 左栏「对位主干」的一张卡（照原型：拍照位置 / 标定 / 产品 Mark / 对位求解与闭环 / 复检 / 拾取 / PLC 指令）
enum class AsmTrunkCard { Shots, Calib, Marks, Solve, Recheck, Pick, Plc };

// 20261103 ZJH 一张主干卡要显示的全部
struct AsmTrunkCardRow {
    AsmTrunkCard eCard = AsmTrunkCard::Shots;   // 哪一张
    QString strTitle;                           // 卡名
    QString strSub;                             // 一行摘要（几个位置 / 标了几台 / 训了几个…）
    AsmStepState eState = AsmStepState::Todo;   // 状态点
    AsmStep eStep = AsmStep::Shots;             // 点它去哪一步
    QStringList lstNodes;                       // 背后是这个工位流程里的哪些节点（画布高亮、悬停说明用；产品 Mark 在位置工位里，这里空）
};

// 20261103 ZJH 按定义列出这个工位的主干卡（只拾取没有求解卡；复检 / 拾取段生成了才有那张卡），状态与摘要按事实算
QVector<AsmTrunkCardRow> asmTrunkCards(const assembly::AssemblyDef& def, const AsmStepFacts& f);

}  // namespace quartz::ui
