#pragma once
// ============================================================================
// 20261103 ZJH S1b 检测工位调机态步骤条的纯模型（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P1「步骤条行」表；
// 效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 stepList / stepTarget / curStepId）。
// 六步：相机 › 定位 › 测量 › 判定 › 输出 › 运行。每步此刻的状态（未做 / 做完 / 标黄）、一句说明、点它去哪，全由这里按事实算出来；
// 部件（StepBar、运行步骤页）只画它交回的结果。本文件不碰部件、不认识 Solution——调用方把流程、简报与三个数递进来
// ============================================================================
#include "DisplayPack.h"   // 20261103 ZJH vision::NodeBrief（最近一次的结果）
#include "Flow.h"          // 20261103 ZJH vision::Flow（此刻的工具流程）
#include "ToolCatalog.h"   // 20261103 ZJH ToolCategory（步骤的类别取工具目录的分类）

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261103 ZJH 六步，枚举值的数字顺序即显示顺序（界面拿它当下标）；Count 是哨兵，也用作「不属于任何一步」
enum class InspectStep { Camera = 0, Locate, Measure, Judge, Output, Run, Count };
constexpr int kInspectStepCount = static_cast<int>(InspectStep::Count);   // 20261103 ZJH 步数（6）

// 20261103 ZJH 一步的三种状态：未做（次要色）/ 做完（绿勾）/ 标黄（有工具但最近一次没过、判定有项没过）
enum class InspectStepState { Todo, Done, Warn };

// 20261103 ZJH 点这一步去哪：编辑区选中一个工具 / 工具库按这一类展开（还没有这类工具）/ 中间那一格换成这一步的步骤页
enum class InspectStepGo { Tool, Library, Page };

// 20261103 ZJH 判定、输出两步要的、流程与简报里看不出来的三个数（调用方从上下限总表与开放项摘）
struct InspectStepFacts {
    int nLimitRows = 0;       // 20261103 ZJH 上下限总表里的项数（AI 工具自带判定的说明行不算：那一行没有限值可改）
    int nLimitFails = 0;      // 20261103 ZJH 其中最近一次没过的项数（20261104 ZJH P3 评审第 4 条：与总表判定列同一口径——量出来超差的才算；没量出来的另计在下面）
    int nRecipeResults = 0;   // 20261103 ZJH 开放的配方结果个数（每件跑完按位号送出去的那些）
    int nLimitMissing = 0;    // 20261104 ZJH P3 评审第 4 条：其中最近一次缺值的项数（判定列「缺值」：没量出来 / 这一轮没有这一项；不算没过、不标黄，说明里带一句）
};

// 20261103 ZJH 一步此刻的样子
struct InspectStepInfo {
    InspectStep step = InspectStep::Camera;             // 20261103 ZJH 哪一步
    InspectStepState state = InspectStepState::Todo;    // 20261103 ZJH 状态
    QString strWhy;                                     // 20261103 ZJH 一句说明（做完说「有什么」、未做 / 标黄说「还差什么 / 哪里没过」）
    InspectStepGo eGo = InspectStepGo::Page;            // 20261103 ZJH 点它去哪
    QString strTool;                                    // 20261103 ZJH eGo == Tool 时选中哪个工具（标黄时是没过的那个，否则是这一类第一个）
    bool operator==(const InspectStepInfo&) const = default;   // 20261104 ZJH P1 评审第 3 条：逐项比（步骤条 / 运行步骤页没变就不重摆、不重画、不重设样式）
};

// 20261103 ZJH 按事实算六步（顺序 = 枚举顺序，恒为 6 项）。判据（设计 P1 表）：
//   相机：有图像源且最近一次取到图 = 做完；有图像源还没跑过 = 未做「还没取到图」；取图失败 = 标黄（原因同「最近一次」那句）；没有图像源 = 未做、去工具库「采集」
//   定位：有定位 / 匹配类工具 = 做完（写第一个工具名）；有工具但最近一次没过 = 标黄（写「<工具> <结果>」）；没有 = 未做、去工具库那两类
//   测量：同上，类别是测量 / 读码识别 / AI（检测类）
//   判定：上下限总表有项 = 做完「N 项」；有项没过 = 标黄「N 项没过」；没有项 = 未做。去判定步骤页
//   输出：有配方结果或发送结果 / PLC 写工具 = 做完；这类工具最近一次没过 = 标黄；都没有 = 未做「还没配」。去输出步骤页
//   运行：前五步都做完 = 做完「可以开跑」；否则未做「还差 N 步」。去运行步骤页
// 停用的工具（bEnabled 假）不算「有这类工具」：它这一轮根本不跑。bHaveRun 假 = 还没跑过：简报一概不看
QVector<InspectStepInfo> inspectSteps(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun, const InspectStepFacts& facts);

// 20261103 ZJH 一个工具类型属于哪一步（步骤条「当前步」跟着选中的工具亮）：图像源 → 相机；定位 / 匹配 → 定位；测量 / 读码识别 / AI → 测量；
// 判定类 → 判定；发送结果 / PLC 写 → 输出；别的（预处理、逻辑、PLC 读…）不属于任何一步 = Count
InspectStep inspectStepOfType(const QString& strType);

// 20261103 ZJH 步骤名（相机 / 定位 / 测量 / 判定 / 输出 / 运行；Count = 空）
QString inspectStepName(InspectStep step);

// 20261103 ZJH 「还没有这类工具」时工具库展开哪几类（相机：采集；定位：匹配 + 定位；测量：测量 + 读码识别 + AI；别的步空）
QVector<ToolCategory> inspectStepCategories(InspectStep step);

}  // namespace quartz::ui
