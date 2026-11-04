// 20261103 ZJH S1b 检测工位调机态步骤条的纯模型（见头文件）
#include "InspectSteps.h"
#include "FlowListRows.h"      // 20261103 ZJH flowListRows / flowRowResultTone：拓扑序的行与成没成（与流程清单同一份）
#include "SetupSideColumn.h"   // 20261103 ZJH recentRunRows：没过的那句原因与「最近一次」逐字一样

#include <QCoreApplication>    // 20261103 ZJH 纯函数里的界面文字走翻译

namespace quartz::ui {

namespace {

// 20261103 ZJH 一类工具在流程里的情形（按拓扑序摘出来）
struct ToolPick {
    QString strFirst;   // 20261103 ZJH 这一类第一个（启用的）工具
    int nCount = 0;     // 20261103 ZJH 这一类有几个（启用的）
    QString strBad;     // 20261103 ZJH 最近一次第一个没过的工具（没有 = 空）
    QString strBadWhy;  // 20261103 ZJH 它那一行结果（同「最近一次」：「未找到 · 没找到边」）
    bool bGrabbed = false;   // 20261103 ZJH 第一个工具最近一次跑成了（相机那一步认「取到图」）
};

// 20261103 ZJH 是不是输出类工具：发送结果 / PLC 写（PLC 读是取数，不是送出去）
bool isOutputType(const QString& strType) {
    return strType == QLatin1String("SendResult") || strType == QLatin1String("PlcWrite");   // 20261103 ZJH 只认这两种
}

// 20261103 ZJH 按「这一步认哪些工具」摘出流程里的情形（vecRows 与 vecRecent 同出 flowListRows，顺序一致；按名字对，不靠下标）
ToolPick pickTools(InspectStep step, const QVector<FlowListRow>& vecRows, const QVector<RecentRunRow>& vecRecent) {
    ToolPick pick;   // 20261103 ZJH 交回的情形
    for (const FlowListRow& r : vecRows) {   // 20261103 ZJH 拓扑序逐个工具
        if (!r.bEnabled) continue;           // 20261103 ZJH 停用的不算（这一轮根本不跑）
        // 20261103 ZJH 输出那一步按类型认；别的步按工具目录的分类认
        const bool bMine = (step == InspectStep::Output) ? isOutputType(r.strType) : inspectStepOfType(r.strType) == step;
        if (!bMine) continue;                // 20261103 ZJH 不是这一类
        ++pick.nCount;                       // 20261103 ZJH 数一个
        const ResultTone tone = flowRowResultTone(r);   // 20261103 ZJH 最近一次成没成（没结果 = 次要色）
        if (pick.strFirst.isEmpty()) {       // 20261103 ZJH 第一个
            pick.strFirst = r.strName;                  // 20261103 ZJH 记名字
            pick.bGrabbed = r.bHasResult && tone == ResultTone::Ok;   // 20261103 ZJH 跑成了（相机：取到图）
        }
        if (!pick.strBad.isEmpty()) continue;   // 20261103 ZJH 已经有一个没过的：只报第一个
        if (tone != ResultTone::Ng && tone != ResultTone::Warn) continue;   // 20261103 ZJH 没事（合格 / 没结果 / 沿用上次）
        pick.strBad = r.strName;                // 20261103 ZJH 这个没过
        for (const RecentRunRow& rr : vecRecent) {   // 20261103 ZJH 找「最近一次」里它那一行的结果字
            if (!rr.bStation && rr.strNode == r.strName) { pick.strBadWhy = rr.strResult; break; }   // 20261103 ZJH 逐字沿用
        }
    }
    return pick;   // 20261103 ZJH 交回
}

// 20261103 ZJH 「做完」时那句：一个工具写它的名字，多个写「X 等 N 个」
QString doneToolText(const ToolPick& pick) {
    if (pick.nCount <= 1) return pick.strFirst;   // 20261103 ZJH 只有一个
    // 20261103 ZJH 多个（20261104 ZJH P1 评审第 7 条：工具名是人起的、可能带「%1」——多参 arg 一次替换，个数先转成字）
    return QCoreApplication::translate("quartz::ui::InspectSteps", "%1 等 %2 个").arg(pick.strFirst, QString::number(pick.nCount));
}

// 20261103 ZJH 没过那句：「卡尺 2 未找到 · 没找到边」（工具名 + 「最近一次」那一行的结果）
QString badToolText(const ToolPick& pick) {
    return pick.strBadWhy.isEmpty() ? pick.strBad : pick.strBad + QLatin1Char(' ') + pick.strBadWhy;   // 20261103 ZJH 没找到那一行就只写名字
}

// 20261103 ZJH 定位 / 测量两步（同一套判据）：有工具没过 = 标黄、有工具 = 做完、没有 = 未做去工具库
InspectStepInfo toolStep(InspectStep step, const ToolPick& pick, const QString& strNone) {
    InspectStepInfo info;   // 20261103 ZJH 这一步
    info.step = step;       // 20261103 ZJH 哪一步
    if (pick.nCount == 0) {                     // 20261103 ZJH 还没有这类工具
        info.state = InspectStepState::Todo;    // 20261103 ZJH 未做
        info.strWhy = strNone;                  // 20261103 ZJH 「还没有定位工具」
        info.eGo = InspectStepGo::Library;      // 20261103 ZJH 点它 = 工具库展开这一类
        return info;                            // 20261103 ZJH 交回
    }
    info.eGo = InspectStepGo::Tool;             // 20261103 ZJH 点它 = 选中一个工具
    if (!pick.strBad.isEmpty()) {               // 20261103 ZJH 最近一次有一个没过
        info.state = InspectStepState::Warn;    // 20261103 ZJH 标黄
        info.strWhy = badToolText(pick);        // 20261103 ZJH 写哪个、为什么
        info.strTool = pick.strBad;             // 20261103 ZJH 点它直接去没过的那个（比去第一个省一步）
        return info;                            // 20261103 ZJH 交回
    }
    info.state = InspectStepState::Done;        // 20261103 ZJH 做完
    info.strWhy = doneToolText(pick);           // 20261103 ZJH 写有什么
    info.strTool = pick.strFirst;               // 20261103 ZJH 点它去这一类第一个
    return info;                                // 20261103 ZJH 交回
}

}  // namespace

// 20261103 ZJH 按事实算六步（判据见头文件）
QVector<InspectStepInfo> inspectSteps(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun, const InspectStepFacts& facts) {
    const QVector<vision::NodeBrief> vecUse = bHaveRun ? vecBriefs : QVector<vision::NodeBrief>{};   // 20261103 ZJH 没跑过：一份简报都不认
    const QVector<FlowListRow> vecRows = flowListRows(flow, vecUse);                 // 20261103 ZJH 拓扑序的行（类型、启用、成没成）
    const QVector<RecentRunRow> vecRecent = recentRunRows(flow, vecUse, bHaveRun);   // 20261103 ZJH 「最近一次」的行（没过那句原因）
    QVector<InspectStepInfo> vecOut;   // 20261103 ZJH 交回的六步
    vecOut.reserve(kInspectStepCount); // 20261103 ZJH 预留六个
    // ---- 20261103 ZJH 相机：有图像源且取到图 ----
    {
        const ToolPick pick = pickTools(InspectStep::Camera, vecRows, vecRecent);   // 20261103 ZJH 图像源
        InspectStepInfo info;              // 20261103 ZJH 这一步
        info.step = InspectStep::Camera;   // 20261103 ZJH 相机
        if (pick.nCount == 0) {            // 20261103 ZJH 没有图像源
            info.state = InspectStepState::Todo;   // 20261103 ZJH 未做
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "还没有图像源");   // 20261103 ZJH 说还差什么
            info.eGo = InspectStepGo::Library;     // 20261103 ZJH 去工具库「采集」
        } else {                           // 20261103 ZJH 有图像源
            info.eGo = InspectStepGo::Tool;        // 20261103 ZJH 点它 = 选中图像源
            if (!pick.strBad.isEmpty()) {          // 20261103 ZJH 取图失败
                info.state = InspectStepState::Warn;   // 20261103 ZJH 标黄
                info.strWhy = badToolText(pick);       // 20261103 ZJH 原因同「最近一次」
                info.strTool = pick.strBad;            // 20261103 ZJH 去没取到图的那个
            } else if (pick.bGrabbed) {            // 20261103 ZJH 取到图了
                info.state = InspectStepState::Done;   // 20261103 ZJH 做完
                info.strWhy = doneToolText(pick);      // 20261103 ZJH 写图像源的名字
                info.strTool = pick.strFirst;          // 20261103 ZJH 去第一个图像源
            } else {                               // 20261103 ZJH 有图像源，还没跑过（或这一轮没跑到它）
                info.state = InspectStepState::Todo;   // 20261103 ZJH 未做（判据要「取到图」）
                info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "还没取到图");   // 20261103 ZJH 说还差什么
                info.strTool = pick.strFirst;          // 20261103 ZJH 去第一个图像源
            }
        }
        vecOut.push_back(info);   // 20261103 ZJH 收下
    }
    // ---- 20261103 ZJH 定位、测量：同一套判据，类别不同 ----
    vecOut.push_back(toolStep(InspectStep::Locate, pickTools(InspectStep::Locate, vecRows, vecRecent),      // 20261103 ZJH 定位：匹配 + 定位两类
                              QCoreApplication::translate("quartz::ui::InspectSteps", "还没有定位工具")));   // 20261103 ZJH 没有时的那句
    vecOut.push_back(toolStep(InspectStep::Measure, pickTools(InspectStep::Measure, vecRows, vecRecent),    // 20261103 ZJH 测量：测量 + 读码识别 + AI
                              QCoreApplication::translate("quartz::ui::InspectSteps", "还没有测量工具")));   // 20261103 ZJH 没有时的那句
    // ---- 20261103 ZJH 判定：上下限总表里有项 ----
    {
        InspectStepInfo info;              // 20261103 ZJH 这一步
        info.step = InspectStep::Judge;    // 20261103 ZJH 判定
        info.eGo = InspectStepGo::Page;    // 20261103 ZJH 去判定步骤页
        if (facts.nLimitRows <= 0) {       // 20261103 ZJH 总表里没有项（还没跑过 / 没有带判定限的工具）
            info.state = InspectStepState::Todo;   // 20261103 ZJH 未做
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "还没有判定项");   // 20261103 ZJH 说还差什么
        } else if (facts.nLimitFails > 0) {   // 20261103 ZJH 有项没过
            info.state = InspectStepState::Warn;   // 20261103 ZJH 标黄
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "%1 项没过").arg(facts.nLimitFails);   // 20261103 ZJH 写几项没过
        } else {                           // 20261103 ZJH 都过了
            info.state = InspectStepState::Done;   // 20261103 ZJH 做完
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "%1 项").arg(facts.nLimitRows);   // 20261103 ZJH 写有几项
        }
        // 20261104 ZJH P3 评审第 4 条：与总表判定列同一口径——缺值不算没过（不因它标黄），说明后面另带一句，与表上的琥珀「缺值」对得上
        if (facts.nLimitRows > 0 && facts.nLimitMissing > 0) {
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "%1，%2 项缺值").arg(info.strWhy, QString::number(facts.nLimitMissing));   // 20261104 ZJH 「1 项没过，1 项缺值」（多参一次替换）
        }
        vecOut.push_back(info);   // 20261103 ZJH 收下
    }
    // ---- 20261103 ZJH 输出：有配方结果或发送结果 / PLC 写 ----
    {
        const ToolPick pick = pickTools(InspectStep::Output, vecRows, vecRecent);   // 20261103 ZJH 输出类工具
        InspectStepInfo info;              // 20261103 ZJH 这一步
        info.step = InspectStep::Output;   // 20261103 ZJH 输出
        info.eGo = InspectStepGo::Page;    // 20261103 ZJH 去输出步骤页（配方参数和结果在那里）
        if (!pick.strBad.isEmpty()) {      // 20261103 ZJH 送出去的工具最近一次没过
            info.state = InspectStepState::Warn;   // 20261103 ZJH 标黄
            info.strWhy = badToolText(pick);       // 20261103 ZJH 写哪个、为什么
        } else if (facts.nRecipeResults > 0) {   // 20261103 ZJH 有开放的配方结果
            info.state = InspectStepState::Done;   // 20261103 ZJH 做完
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "%1 个配方结果").arg(facts.nRecipeResults);   // 20261103 ZJH 写几个
        } else if (pick.nCount > 0) {      // 20261103 ZJH 有发送结果 / PLC 写
            info.state = InspectStepState::Done;   // 20261103 ZJH 做完
            info.strWhy = doneToolText(pick);      // 20261103 ZJH 写工具名
        } else {                           // 20261103 ZJH 都没有
            info.state = InspectStepState::Todo;   // 20261103 ZJH 未做
            info.strWhy = QCoreApplication::translate("quartz::ui::InspectSteps", "还没配");   // 20261103 ZJH 说还没配
        }
        vecOut.push_back(info);   // 20261103 ZJH 收下
    }
    // ---- 20261103 ZJH 运行：前面都做完 ----
    {
        int nLeft = 0;   // 20261103 ZJH 前五步里没做完的步数
        for (const InspectStepInfo& s : vecOut) {   // 20261103 ZJH 逐个看前五步
            if (s.state != InspectStepState::Done) ++nLeft;   // 20261103 ZJH 未做、标黄都算没做完
        }
        InspectStepInfo info;              // 20261103 ZJH 这一步
        info.step = InspectStep::Run;      // 20261103 ZJH 运行
        info.eGo = InspectStepGo::Page;    // 20261103 ZJH 去运行步骤页
        info.state = nLeft == 0 ? InspectStepState::Done : InspectStepState::Todo;   // 20261103 ZJH 都做完才算做完
        info.strWhy = nLeft == 0 ? QCoreApplication::translate("quartz::ui::InspectSteps", "可以开跑")      // 20261103 ZJH 都做完
                                 : QCoreApplication::translate("quartz::ui::InspectSteps", "还差 %1 步").arg(nLeft);   // 20261103 ZJH 还差几步
        vecOut.push_back(info);   // 20261103 ZJH 收下
    }
    return vecOut;   // 20261103 ZJH 交回六步
}

// 20261103 ZJH 工具类型属于哪一步（见头文件）
InspectStep inspectStepOfType(const QString& strType) {
    if (strType == QLatin1String("ImageSource")) return InspectStep::Camera;   // 20261103 ZJH 图像源：相机（采集类里的预处理不算）
    if (isOutputType(strType)) return InspectStep::Output;                     // 20261103 ZJH 发送结果 / PLC 写：输出
    switch (ToolCatalog::info(strType).category) {   // 20261103 ZJH 按工具目录的分类
    case ToolCategory::Locate:                       // 20261103 ZJH 定位
    case ToolCategory::Match:   return InspectStep::Locate;    // 20261103 ZJH 匹配也是定位那一步
    case ToolCategory::Measure:                      // 20261103 ZJH 测量
    case ToolCategory::Code:                         // 20261103 ZJH 读码识别（检测类）
    case ToolCategory::Ai:      return InspectStep::Measure;   // 20261103 ZJH AI 分类 / 缺陷（检测类）
    case ToolCategory::Judge:   return InspectStep::Judge;     // 20261103 ZJH 判定 / 计算 / 数据历史
    case ToolCategory::Acquire:                      // 20261103 ZJH 预处理之类：不属于任何一步
    case ToolCategory::Comm:                         // 20261103 ZJH PLC 读：取数，不是送出去
    case ToolCategory::Template:                     // 20261103 ZJH 模板
    case ToolCategory::Other:                        // 20261103 ZJH 其它
    case ToolCategory::Logic:   break;               // 20261103 ZJH 条件 / 触发工位
    }
    return InspectStep::Count;   // 20261103 ZJH 不属于任何一步
}

// 20261103 ZJH 步骤名
QString inspectStepName(InspectStep step) {
    switch (step) {   // 20261103 ZJH 按步分派
    case InspectStep::Camera:  return QCoreApplication::translate("quartz::ui::InspectSteps", "相机");   // 20261103 ZJH 第 1 步
    case InspectStep::Locate:  return QCoreApplication::translate("quartz::ui::InspectSteps", "定位");   // 20261103 ZJH 第 2 步
    case InspectStep::Measure: return QCoreApplication::translate("quartz::ui::InspectSteps", "测量");   // 20261103 ZJH 第 3 步
    case InspectStep::Judge:   return QCoreApplication::translate("quartz::ui::InspectSteps", "判定");   // 20261103 ZJH 第 4 步
    case InspectStep::Output:  return QCoreApplication::translate("quartz::ui::InspectSteps", "输出");   // 20261103 ZJH 第 5 步
    case InspectStep::Run:     return QCoreApplication::translate("quartz::ui::InspectSteps", "运行");   // 20261103 ZJH 第 6 步
    case InspectStep::Count:   break;   // 20261103 ZJH 哨兵不是一步
    }
    return QString();   // 20261103 ZJH 哨兵：空
}

// 20261103 ZJH 「还没有这类工具」时工具库展开哪几类
QVector<ToolCategory> inspectStepCategories(InspectStep step) {
    switch (step) {   // 20261103 ZJH 按步分派
    case InspectStep::Camera:  return {ToolCategory::Acquire};                                         // 20261103 ZJH 图像源在「采集」
    case InspectStep::Locate:  return {ToolCategory::Match, ToolCategory::Locate};                     // 20261103 ZJH 匹配在前（树上也是匹配在前）
    case InspectStep::Measure: return {ToolCategory::Measure, ToolCategory::Code, ToolCategory::Ai};   // 20261103 ZJH 检测三类
    case InspectStep::Judge:                                       // 20261103 ZJH 判定、输出、运行去步骤页
    case InspectStep::Output:                                      // 20261103 ZJH 去输出步骤页
    case InspectStep::Run:                                         // 20261103 ZJH 去运行步骤页
    case InspectStep::Count:   break;   // 20261103 ZJH 哨兵
    }
    return {};   // 20261103 ZJH 别的步不展开工具库
}

}  // namespace quartz::ui
